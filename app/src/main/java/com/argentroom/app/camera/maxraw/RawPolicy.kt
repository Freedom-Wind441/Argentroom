// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera.maxraw

internal data class RawSize(val width: Int, val height: Int) {
    val pixels: Long get() = width.toLong() * height
    val valid: Boolean get() = width in 1..65535 && height in 1..65535
    val reserveBytes: Long get() = pixels * 6 + 32L * 1024 * 1024
    val diskBytes: Long get() = pixels * 2 + 64L * 1024 * 1024
}

internal fun rawChoices(defaults: Collection<RawSize>, maximum: Collection<RawSize>): List<RawSize> {
    val floor = defaults.filter { it.valid }.maxOfOrNull { it.pixels } ?: 0L
    return maximum.distinct().filter { it.valid && it.pixels > floor }
        .sortedWith(compareByDescending<RawSize> { it.pixels }.thenByDescending { it.width })
}

// Single use. All state mutations on one Handler. No restore before both owners release.
internal class RawBarrier {
    var opening = false
        private set
    var device = false
        private set
    var writing = false
        private set
    var stopping = false
        private set
    var delivered = false
        private set
    fun beginOpen() { check(!opening && !device && !stopping); opening = true }
    fun rejected() { opening = false; stopping = true }
    fun connected() { opening = false; device = true }
    fun closed() { opening = false; device = false; stopping = true }
    fun stop() { stopping = true }
    fun write() { check(device && !stopping && !writing); writing = true; stopping = true }
    fun written() { check(writing); writing = false }
    fun takeCompletion(): Boolean {
        if (!stopping || delivered || opening || device || writing) return false
        delivered = true
        return true
    }
}

internal fun rawMatches(imageNs: Long, resultNs: Long?, maximum: Boolean, sameOptics: Boolean) =
    imageNs >= 0 && imageNs == resultNs && maximum && sameOptics

internal fun rawFramingAllowed(zoom: Float, focal: Float, orientation: Int) =
    zoom == 1f && focal.isFinite() && focal > 0f && orientation in setOf(1, 3, 6, 8)
