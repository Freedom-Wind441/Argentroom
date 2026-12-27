// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera

import android.content.Context
import android.graphics.ImageFormat
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraManager
import android.os.Build
import android.util.Size
import androidx.camera.camera2.interop.Camera2CameraInfo
import androidx.camera.camera2.interop.ExperimentalCamera2Interop
import androidx.camera.core.CameraSelector
import androidx.camera.lifecycle.ProcessCameraProvider
import kotlin.math.hypot
import kotlin.math.roundToInt

/** An opt-in physical/standalone lens exposed by Android, not a guessed telephoto.
 * A logical camera remains available for devices that reject individual outputs. */
internal data class CameraHardwareLens(
    val id: String,
    val logicalId: String,
    val physicalId: String?,
    val front: Boolean,
    val equivalentMm: Int?,
    val actualFocalMm: Float?,
    val rawSizes: List<Size>,
    val jpegSizes: List<Size>,
    /** Camera2 maximum-mode streams are separate from the normal CameraX session. */
    val maximumModeRaw: Size?,
    val maximumReadout: MaximumReadout? = null,
    /** Exact match to the default logical camera optics, not a focal-length guess. */
    val mainMatch: Boolean = false,
) {
    val largestRaw: Long get() = rawSizes.maxOfOrNull { it.width.toLong() * it.height } ?: 0
    val largestJpeg: Long get() = jpegSizes.maxOfOrNull { it.width.toLong() * it.height } ?: 0

    @androidx.annotation.OptIn(markerClass = [ExperimentalCamera2Interop::class])
    fun selector(): CameraSelector = CameraSelector.Builder()
        .requireLensFacing(if (front) CameraSelector.LENS_FACING_FRONT else CameraSelector.LENS_FACING_BACK)
        .addCameraFilter { cameras -> cameras.filter {
            runCatching { Camera2CameraInfo.from(it).cameraId == logicalId }.getOrDefault(false)
        } }
        .apply { physicalId?.let { setPhysicalCameraId(it) } }
        .build()
}

@androidx.annotation.OptIn(markerClass = [ExperimentalCamera2Interop::class])
internal fun cameraHardwareCatalog(context: Context, provider: ProcessCameraProvider): List<CameraHardwareLens> {
    val manager = context.getSystemService(CameraManager::class.java) ?: return emptyList()
    fun characteristics(id: String): CameraCharacteristics? =
        runCatching { manager.getCameraCharacteristics(id) }.getOrNull()

    fun make(logicalId: String, physicalId: String?, c: CameraCharacteristics, front: Boolean): CameraHardwareLens {
        val map = c.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP)
        fun ordinary(format: Int): List<Size> = buildList {
            addAll(runCatching { map?.getOutputSizes(format)?.toList().orEmpty() }.getOrDefault(emptyList()))
            addAll(runCatching { map?.getHighResolutionOutputSizes(format)?.toList().orEmpty() }.getOrDefault(emptyList()))
        }.filter { it.width > 0 && it.height > 0 }.distinct()
        val focal = c.get(CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS)?.firstOrNull()
        val sensor = c.get(CameraCharacteristics.SENSOR_INFO_PHYSICAL_SIZE)
        val mm = if (focal != null && sensor != null && focal > 0f && sensor.width > 0f && sensor.height > 0f)
            (focal * hypot(36.0, 24.0) / hypot(sensor.width.toDouble(), sensor.height.toDouble()))
                .takeIf { it.isFinite() && it in 1.0..1200.0 }?.roundToInt() else null
        val maxRaw = if (Build.VERSION.SDK_INT >= 31 &&
            c.get(CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES)?.contains(
                CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES_ULTRA_HIGH_RESOLUTION_SENSOR) == true
        ) runCatching {
            val maximum = c.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP_MAXIMUM_RESOLUTION)
            // The slow high-resolution list can be separate on BURST_CAPTURE devices.
            // Neither list belongs to CameraX's ordinary-pixel-mode session.
            buildList {
                addAll(runCatching { maximum?.getOutputSizes(ImageFormat.RAW_SENSOR)?.toList().orEmpty() }.getOrDefault(emptyList()))
                addAll(runCatching { maximum?.getHighResolutionOutputSizes(ImageFormat.RAW_SENSOR)?.toList().orEmpty() }.getOrDefault(emptyList()))
            }.filter { it.width > 0 && it.height > 0 }.maxByOrNull { it.width.toLong() * it.height }
        }.getOrNull() else null
        return CameraHardwareLens(
            id = if (physicalId == null) "camera:$logicalId" else "camera:$logicalId/physical:$physicalId",
            logicalId = logicalId, physicalId = physicalId, front = front, equivalentMm = mm,
            actualFocalMm = focal?.takeIf { it.isFinite() && it > 0f },
            rawSizes = if (c.get(CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES)?.contains(
                    CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES_RAW) == true) ordinary(ImageFormat.RAW_SENSOR)
                else emptyList(),
            jpegSizes = ordinary(ImageFormat.JPEG),
            maximumModeRaw = maxRaw,
            maximumReadout = if (Build.VERSION.SDK_INT >= 31 && maxRaw != null) {
                maximumReadout(c, maxRaw)
            } else null,
        )
    }

    return buildList {
        val defaultBackId = runCatching {
            Camera2CameraInfo.from(provider.getCameraInfo(CameraSelector.DEFAULT_BACK_CAMERA)).cameraId
        }.getOrNull()
        for (info in provider.availableCameraInfos) {
            val id = runCatching { Camera2CameraInfo.from(info).cameraId }.getOrNull() ?: continue
            val c = characteristics(id) ?: continue
            val facing = c.get(CameraCharacteristics.LENS_FACING)
            if (facing !in setOf(CameraCharacteristics.LENS_FACING_FRONT, CameraCharacteristics.LENS_FACING_BACK)) continue
            val front = facing == CameraCharacteristics.LENS_FACING_FRONT
            val children = if (Build.VERSION.SDK_INT >= 28) c.physicalCameraIds else emptySet()
            if (children.isEmpty()) add(make(id, null, c, front))
            else {
                val logicalFocal = c.get(CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS)?.firstOrNull()
                val logicalSize = c.get(CameraCharacteristics.SENSOR_INFO_PHYSICAL_SIZE)
                val entries = children.sorted().mapNotNull { physical ->
                    // Some physical metadata is deliberately inaccessible. Don't invent entries.
                    val child = characteristics(physical) ?: return@mapNotNull null
                    val lens = make(id, physical, child, front)
                    val childSize = child.get(CameraCharacteristics.SENSOR_INFO_PHYSICAL_SIZE)
                    val main = id == defaultBackId && !front && logicalFocal != null &&
                        lens.actualFocalMm != null && kotlin.math.abs(logicalFocal - lens.actualFocalMm) < .05f &&
                        logicalSize != null && childSize != null &&
                        kotlin.math.abs(logicalSize.width - childSize.width) < .05f &&
                        kotlin.math.abs(logicalSize.height - childSize.height) < .05f && lens.rawSizes.isNotEmpty()
                    lens.copy(mainMatch = main)
                }
                // Never auto-pin when the metadata cannot uniquely identify the native optics.
                val matches = entries.count { it.mainMatch }
                addAll(if (matches == 1) entries else entries.map { it.copy(mainMatch = false) })
            }
        }
    }.distinctBy { it.id }.sortedWith(compareBy({ it.front }, { it.equivalentMm ?: Int.MAX_VALUE }, { it.id }))
}

/** A normal RAW_SENSOR stream has full field of view unless a different RAW use case
 * is explicitly requested (we don't request CROPPED_RAW). A logical multi-camera at
 * non-unity may change lens, so it must not use this assumption. */
@androidx.annotation.OptIn(markerClass = [ExperimentalCamera2Interop::class])
internal fun cameraFixedRawGeometry(context: Context, provider: ProcessCameraProvider, selector: CameraSelector,
    explicit: CameraHardwareLens?): Pair<List<Pair<Int, Int>>, Float?>? = runCatching {
    fun sizes(ordinary: List<Size>): List<Pair<Int, Int>> =
        ordinary.filter { it.width in 1..32768 && it.height in 1..32768 }
            .map { it.width to it.height }.distinct().take(64)
    if (explicit != null) return@runCatching sizes(explicit.rawSizes).takeIf { it.isNotEmpty() }
        ?.let { it to explicit.actualFocalMm }
    val id = Camera2CameraInfo.from(provider.getCameraInfo(selector)).cameraId
    val c = context.getSystemService(CameraManager::class.java)?.getCameraCharacteristics(id)
        ?: return@runCatching null
    if (Build.VERSION.SDK_INT >= 28 && c.physicalCameraIds.isNotEmpty()) return@runCatching null
    val map = c.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP) ?: return@runCatching null
    val ordinary = map.getOutputSizes(ImageFormat.RAW_SENSOR)?.toList().orEmpty() +
        runCatching { map.getHighResolutionOutputSizes(ImageFormat.RAW_SENSOR)?.toList().orEmpty() }
            .getOrDefault(emptyList())
    sizes(ordinary).takeIf { it.isNotEmpty() }?.let {
        it to c.get(CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS)?.singleOrNull()
            ?.takeIf { it.isFinite() && it > 0f }
    }
}.getOrNull()

/** Evidence for a separate Camera2 session. A reported combination count never
 * proves that a given physical RAW + JPEG pair can be opened or delivered. */
internal data class MaximumReadout(
    val pixels: Size?,
    val active: String?,
    val preCorrection: String?,
    val frameNs: Long?,
    val stallNs: Long?,
    val combinations: Int?,
    val pixelModeKey: Boolean?,
    val rawCapability: Boolean?,
)

@androidx.annotation.RequiresApi(31)
private fun maximumReadout(c: CameraCharacteristics, raw: Size): MaximumReadout {
    // Read optional characteristics independently. One broken vendor key must
    // not remove otherwise working ordinary lenses from the catalogue.
    val map = runCatching { c.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP_MAXIMUM_RESOLUTION) }.getOrNull()
    return MaximumReadout(
        pixels = runCatching { c.get(CameraCharacteristics.SENSOR_INFO_PIXEL_ARRAY_SIZE_MAXIMUM_RESOLUTION) }.getOrNull(),
        active = runCatching { c.get(CameraCharacteristics.SENSOR_INFO_ACTIVE_ARRAY_SIZE_MAXIMUM_RESOLUTION)?.toShortString() }.getOrNull(),
        preCorrection = runCatching {
            c.get(CameraCharacteristics.SENSOR_INFO_PRE_CORRECTION_ACTIVE_ARRAY_SIZE_MAXIMUM_RESOLUTION)?.toShortString()
        }.getOrNull(),
        frameNs = runCatching { map?.getOutputMinFrameDuration(ImageFormat.RAW_SENSOR, raw) }.getOrNull(),
        stallNs = runCatching { map?.getOutputStallDuration(ImageFormat.RAW_SENSOR, raw) }.getOrNull(),
        combinations = runCatching { c.get(CameraCharacteristics.SCALER_MANDATORY_MAXIMUM_RESOLUTION_STREAM_COMBINATIONS)?.size }.getOrNull(),
        pixelModeKey = runCatching {
            android.hardware.camera2.CaptureRequest.SENSOR_PIXEL_MODE in c.availableCaptureRequestKeys
        }.getOrNull(),
        rawCapability = runCatching {
            c.get(CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES)?.contains(CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES_RAW)
        }.getOrNull(),
    )
}

/** A live Camera2 result, not the requested physical ID. CameraX remains the
 * sole session owner; the callback only observes capture metadata. */
internal data class CameraOpticsObservation(val physicalId: String?, val focalMm: Float?, val zoomRatio: Float?)

@androidx.annotation.OptIn(markerClass = [ExperimentalCamera2Interop::class])
internal fun observeCameraOptics(
    builder: androidx.camera.core.Preview.Builder,
    onOptics: (CameraOpticsObservation) -> Unit,
) {
    androidx.camera.camera2.interop.Camera2Interop.Extender(builder)
        .setSessionCaptureCallback(object : android.hardware.camera2.CameraCaptureSession.CaptureCallback() {
            override fun onCaptureCompleted(
                session: android.hardware.camera2.CameraCaptureSession,
                request: android.hardware.camera2.CaptureRequest,
                result: android.hardware.camera2.TotalCaptureResult,
            ) {
                val id = if (Build.VERSION.SDK_INT >= 28) runCatching {
                    result.get(android.hardware.camera2.CaptureResult.LOGICAL_MULTI_CAMERA_ACTIVE_PHYSICAL_ID)
                }.getOrNull() else null
                val focal = runCatching {
                    val physical = if (Build.VERSION.SDK_INT >= 28 && id != null)
                        result.physicalCameraResults[id] else null
                    (physical ?: result).get(android.hardware.camera2.CaptureResult.LENS_FOCAL_LENGTH)
                }.getOrNull()?.takeIf { it.isFinite() && it > 0f }
                val zoom = if (Build.VERSION.SDK_INT >= 30) runCatching {
                    result.get(android.hardware.camera2.CaptureResult.CONTROL_ZOOM_RATIO)
                }.getOrNull()?.takeIf { it.isFinite() && it > 0f } else null
                onOptics(CameraOpticsObservation(id, focal, zoom))
            }
        })
}

internal fun resolveActiveCameraOptics(
    choices: List<CameraHardwareLens>, observation: CameraOpticsObservation?,
): CameraHardwareLens? {
    observation ?: return null
    val byId = observation.physicalId?.let { id ->
        choices.singleOrNull { it.physicalId == id || (it.physicalId == null && it.logicalId == id) }
    }
    if (byId != null) {
        val focal = observation.focalMm
        // An observed active physical ID and contradictory focal metadata do
        // not prove a safe RAW crop. The caller uses the JPEG in that case.
        if (focal != null && byId.actualFocalMm != null &&
            kotlin.math.abs(focal - byId.actualFocalMm) > maxOf(.1f, byId.actualFocalMm * .05f)) return null
        return byId
    }
    val focal = observation.focalMm ?: return null
    return choices.singleOrNull {
        it.actualFocalMm?.let { known -> kotlin.math.abs(known - focal) <= maxOf(.1f, known * .05f) } == true
    }
}

internal fun CameraHardwareLens.rawGeometry(): Pair<List<Pair<Int, Int>>, Float?>? =
    rawSizes.filter { it.width in 1..32768 && it.height in 1..32768 }
        .map { it.width to it.height }.distinct().take(64)
        .takeIf { it.isNotEmpty() }?.let { it to actualFocalMm }

internal fun maximumRawExifOrientation(manager: CameraManager, cameraId: String, rotation: Int): Int? =
    runCatching {
        val sensor = manager.getCameraCharacteristics(cameraId).get(CameraCharacteristics.SENSOR_ORIENTATION)
            ?: return null
        val displayDegrees = when (rotation) {
            android.view.Surface.ROTATION_0 -> 0
            android.view.Surface.ROTATION_90 -> 90
            android.view.Surface.ROTATION_180 -> 180
            android.view.Surface.ROTATION_270 -> 270
            else -> return null
        }
        when ((sensor - displayDegrees + 360) % 360) {
            0 -> 1
            90 -> 6
            180 -> 3
            270 -> 8
            else -> null
        }
    }.getOrNull()
