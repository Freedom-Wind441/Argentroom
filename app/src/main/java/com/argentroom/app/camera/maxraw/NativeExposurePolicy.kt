// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera.maxraw

/** Camera2 AE compensation is a discrete, rational hardware target. It is
 * NOT film exposure, manual shutter/ISO, or a software brightness correction. */
internal data class NativeExposureIntent(val index: Int, val numerator: Int, val denominator: Int) {
    init {
        require(numerator > 0 && denominator > 0)
        // More than ±32 stops of AE compensation is not useful physical
        // control and is rejected as an implausible external receipt/metadata.
        require(kotlin.math.abs(ev) <= 32.0)
    }
    val ev: Double get() = index.toDouble() * numerator / denominator
    fun equivalent(other: NativeExposureIntent): Boolean = runCatching {
        Math.multiplyExact(Math.multiplyExact(index.toLong(),numerator.toLong()),other.denominator.toLong()) ==
            Math.multiplyExact(Math.multiplyExact(other.index.toLong(),other.numerator.toLong()),denominator.toLong())
    }.getOrDefault(false)
    companion object {
        val Neutral = NativeExposureIntent(0, 1, 1)
        fun from(index: Int, numerator: Int, denominator: Int): NativeExposureIntent? =
            if (index == 0) Neutral else runCatching { NativeExposureIntent(index,numerator,denominator) }.getOrNull()
    }
}

internal data class NativeExposureRange(val low: Int, val high: Int, val numerator: Int, val denominator: Int) {
    /** Exact conversion to the new device's integer compensation index.
     * No rounding/clamping, including thirds versus halves. */
    fun exact(intent: NativeExposureIntent): NativeExposureIntent? = runCatching {
        if (low >= high || 0 !in low..high || numerator <= 0 || denominator <= 0) return null
        val top = Math.multiplyExact(Math.multiplyExact(intent.index.toLong(),intent.numerator.toLong()),denominator.toLong())
        val bottom = Math.multiplyExact(intent.denominator.toLong(),numerator.toLong())
        if (top % bottom != 0L) return null
        val index = top / bottom
        if (index < low.toLong() || index > high.toLong()) return null
        NativeExposureIntent(index.toInt(),numerator,denominator)
    }.getOrNull()
}

internal data class NativeExposurePlan(val logical: NativeExposureIntent?, val physical: NativeExposureIntent?) {
    companion object { val Neutral = NativeExposurePlan(null,null) }

    // Only a nonzero explicitly requested hardware compensation needs a new
    // strict result gate. Old neutral capture behaviour stays unchanged.
    fun metered(index: Int?, aeOn: Boolean): Boolean = logical?.let { index == it.index && aeOn } ?: true

    /** Verify the actual same-frame result used for DNG calibration. A
     * physical result is not interchangeable with a logical AE index. */
    fun verified(logicalIndex: Int?, logicalAeOn: Boolean, physicalResultUsed: Boolean,
                 physicalIndex: Int?, physicalAeOn: Boolean): NativeExposureIntent? {
        val expected = logical ?: return null
        if (!metered(logicalIndex,logicalAeOn)) return null
        if (!physicalResultUsed) return expected
        return physical?.takeIf { physicalIndex == it.index && physicalAeOn }
    }
}

/** The neutral legacy path does not ask new questions of old HALs. Nonzero
 * pinned physical Normal mode requires a future explicit physical AE request
 * contract: do not use logical compensation to imply physical support. The
 * maximum logical path already verifies the active camera and actual paired
 * result; if physical calibration is used, its rational index must also agree. */
internal fun planNativeExposure(intent: NativeExposureIntent, logical: NativeExposureRange?,
    physical: NativeExposureRange?, hasPhysical: Boolean, pinnedNormal: Boolean): NativeExposurePlan? {
    if (intent.index == 0) return NativeExposurePlan.Neutral
    if (pinnedNormal) return null
    val logicalTarget = logical?.exact(intent) ?: return null
    val physicalTarget = if (hasPhysical) physical?.exact(intent) ?: return null else null
    return NativeExposurePlan(logicalTarget,physicalTarget)
}

/** The CameraX UI index must match an actual session frame before transfer. */
internal fun freezeNativeExposure(acknowledged: Int?, actualControl: Int?,
    previewIndex: Int?, numerator: Int?, denominator: Int?): NativeExposureIntent? {
    if (actualControl == null) return if (acknowledged == null || acknowledged == 0) NativeExposureIntent.Neutral else null
    if (actualControl == 0 && (acknowledged == null || acknowledged == 0))
        return if (previewIndex == null || previewIndex == 0) NativeExposureIntent.Neutral else null
    if (actualControl != acknowledged || actualControl != previewIndex || numerator == null || denominator == null) return null
    return NativeExposureIntent.from(actualControl,numerator,denominator)
}

/** A valid original can be retained without granting a publication queue.
 * An explicit nonzero target requires verified same-shutter evidence, not a
 * callback success flag alone. Neutral legacy captures keep their old route. */
internal fun nativeExposureAllowsDevelop(requested: NativeExposureIntent, actual: NativeExposureIntent?, reason: String?): Boolean =
    reason == null && (requested.index == 0 || actual?.equivalent(requested) == true)
