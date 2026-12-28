// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera.maxraw

import android.annotation.SuppressLint
import android.annotation.TargetApi
import android.graphics.ImageFormat
import android.hardware.camera2.*
import android.hardware.camera2.CameraCharacteristics as C
import android.hardware.camera2.CameraMetadata as M
import android.hardware.camera2.CaptureRequest as Q
import android.hardware.camera2.CaptureResult as R
import android.hardware.camera2.params.OutputConfiguration
import android.hardware.camera2.params.SessionConfiguration
import android.hardware.camera2.params.StreamConfigurationMap
import android.media.Image
import android.media.ImageReader
import android.os.Build
import android.os.Handler
import android.os.HandlerThread
import android.os.Looper
import android.system.Os
import android.system.OsConstants
import java.io.File
import java.io.FileOutputStream
import java.security.DigestOutputStream
import java.security.MessageDigest
import java.util.concurrent.Executor
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.math.abs

/** Shared ownership lane. MAX retains its API 31+ admission; normal uses API 28+ sessions. */
@TargetApi(28)
internal object MaxRawCapture {
    data class Catalog(
        val ordinary: List<RawSize>,
        val maximum: List<RawSize>,
        val choices: List<RawSize>,
        val reason: String?,
        val mixed: Map<RawSize, MaxRawAuxiliary> = emptyMap(),
        val grouped: Boolean = false,
    ) {
        fun reserveBytes(size: RawSize): Long = size.reserveBytes + (mixed[size]?.reserveBytes ?: 0L)
    }
    data class Request(
        val cameraId: String,
        val size: RawSize,
        val destination: File, // fresh DNG in an existing private directory
        val exifOrientation: Int,
        val reservedBytes: Long,
        val confirmedZoom: Float,
        val expectedFocalMm: Float,
        val expectedActiveId: String? = null, // required for a logical camera
        val mode: NativeRawMode = NativeRawMode.Maximum,
        val exposureIntent: NativeExposureIntent = NativeExposureIntent.Neutral,
    )
    data class Outcome(val saved: File?, val reason: String?, val size: RawSize,
        val receipt: NativeRawReceipt? = null)
    fun interface Handle { fun cancel() }

    private val occupied = AtomicBoolean()
    private const val RAW = ImageFormat.RAW_SENSOR
    private const val MAX = M.SENSOR_PIXEL_MODE_MAXIMUM_RESOLUTION
    private const val DEFAULT = M.SENSOR_PIXEL_MODE_DEFAULT

    internal fun sizes(map: StreamConfigurationMap?): List<RawSize> = buildList {
        map?.getOutputSizes(RAW)?.forEach { add(RawSize(it.width, it.height)) }
        runCatching { map?.getHighResolutionOutputSizes(RAW) }.getOrNull()
            ?.forEach { add(RawSize(it.width, it.height)) }
    }.distinct()

    internal fun meterSize(map: StreamConfigurationMap?) =
        map?.getOutputSizes(ImageFormat.YUV_420_888)?.filter {
            it.width in 320..1280 && it.height in 240..720
        }?.minByOrNull { abs(it.width * it.height - 640 * 480) }

    /** Public mandatory combos are not a device test, but they are stronger
     * than advertised independent sizes. A regular Bayer remosaic candidate
     * must have a RAW + non-RAW pair in the SAME maximum-mode combination.
     * Do not confuse normal preview stream sizes with maximum-mode sizes. */
    @TargetApi(31)
    private fun mixedOptions(c: C, mode: StreamConfigurationMap?, raws: List<RawSize>): Map<RawSize, MaxRawAuxiliary> {
        val supported = setOf(ImageFormat.YUV_420_888, ImageFormat.JPEG)
        val available = supported.associateWith { format ->
            buildList {
                addAll(runCatching { mode?.getOutputSizes(format)?.toList().orEmpty() }.getOrDefault(emptyList()))
                addAll(runCatching { mode?.getHighResolutionOutputSizes(format)?.toList().orEmpty() }.getOrDefault(emptyList()))
            }.map { RawSize(it.width,it.height) }.filter { it.valid }.toSet()
        }
        val combos = runCatching { c.get(C.SCALER_MANDATORY_MAXIMUM_RESOLUTION_STREAM_COMBINATIONS)?.toList().orEmpty() }
            .getOrDefault(emptyList())
        return raws.mapNotNull { raw ->
            val partners = combos.filter { !it.isReprocessable }.flatMap { combination ->
                val streams = combination.streamsInformation.filter { !it.isInput && it.isUltraHighResolution }
                if (streams.none { it.format == RAW && it.availableSizes.any { z -> z.width == raw.width && z.height == raw.height } })
                    emptyList()
                else streams.filter { it.format in supported }.flatMap { stream ->
                    stream.availableSizes.map { RawSize(it.width,it.height) }
                        .filter { it in available[stream.format].orEmpty() }.map { MaxRawAuxiliary(stream.format,it) }
                }
            }
            chooseMaxRawAuxiliary(partners)?.let { raw to it }
        }.toMap()
    }

    @TargetApi(31)
    private fun inspect(c: C): Catalog {
        val normal = c.get(C.SCALER_STREAM_CONFIGURATION_MAP)
        val ordinary = sizes(normal)
        val maxMap = c.get(C.SCALER_STREAM_CONFIGURATION_MAP_MAXIMUM_RESOLUTION)
        val maximum = sizes(maxMap)
        val options = rawChoices(ordinary, maximum)
        val caps = c.get(C.REQUEST_AVAILABLE_CAPABILITIES) ?: intArrayOf()
        val group = c.get(C.SENSOR_INFO_BINNING_FACTOR)
        val remosaic = M.REQUEST_AVAILABLE_CAPABILITIES_REMOSAIC_REPROCESSING in caps
        val grouped = remosaic || (group != null && (group.width != 1 || group.height != 1))
        val mixed = if (grouped && remosaic && R.SENSOR_RAW_BINNING_FACTOR_USED in c.availableCaptureResultKeys)
            mixedOptions(c,maxMap,options) else emptyMap()
        val reason = when {
            c.get(C.LENS_FACING) != M.LENS_FACING_BACK -> "back_only"
            M.REQUEST_AVAILABLE_CAPABILITIES_RAW !in caps -> "no_raw"
            M.REQUEST_AVAILABLE_CAPABILITIES_ULTRA_HIGH_RESOLUTION_SENSOR !in caps -> "no_uhr"
            maximum.isEmpty() -> "no_max_raw"
            options.isEmpty() -> "no_gain"
            grouped && mixed.isEmpty() -> "grouped_cfa"
            c.get(C.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT) !in setOf(
                M.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_RGGB, M.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_GRBG,
                M.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_GBRG, M.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_BGGR
            ) -> "unsupported_cfa"
            Q.SENSOR_PIXEL_MODE !in c.availableCaptureRequestKeys ||
                R.SENSOR_PIXEL_MODE !in c.availableCaptureResultKeys -> "no_pixel_mode"
            meterSize(normal) == null -> "no_meter"
            else -> null
        }
        return Catalog(ordinary, maximum, if (reason == null) options.filter { !grouped || it in mixed } else emptyList(),
            reason, mixed, grouped)
    }

    fun probe(manager: CameraManager, id: String): Catalog {
        fun unavailable(why: String) = Catalog(emptyList(), emptyList(), emptyList(), why)
        if (Build.VERSION.SDK_INT < 31) return unavailable("api")
        return try {
            if (id !in manager.cameraIdList) unavailable("not_public")
            else inspect(manager.getCameraCharacteristics(id))
        } catch (e: Exception) { unavailable("probe_" + e.javaClass.simpleName) }
    }

    /** Actual target capability, deliberately independent of the old app's
     * software film-EV slider. Never clamp an unsupported value. */
    fun exposurePlan(manager: CameraManager, id: String, physicalId: String?,
        mode: NativeRawMode, intent: NativeExposureIntent): NativeExposurePlan? = runCatching {
        if (intent.index == 0) return NativeExposurePlan.Neutral
        if (id !in manager.cameraIdList) return null
        exposurePlan(manager,manager.getCameraCharacteristics(id),physicalId,mode,intent)
    }.getOrNull()

    private fun exposurePlan(manager: CameraManager, c: C, physicalId: String?,
        mode: NativeRawMode, intent: NativeExposureIntent): NativeExposurePlan? {
        if (intent.index == 0) return NativeExposurePlan.Neutral
        if (mode is NativeRawMode.Normal && physicalId != null) return null
        fun range(source: C, requireRequest: Boolean): NativeExposureRange? {
            if (requireRequest && Q.CONTROL_AE_EXPOSURE_COMPENSATION !in source.availableCaptureRequestKeys) return null
            if (R.CONTROL_AE_EXPOSURE_COMPENSATION !in source.availableCaptureResultKeys ||
                R.CONTROL_AE_MODE !in source.availableCaptureResultKeys ||
                R.CONTROL_AE_STATE !in source.availableCaptureResultKeys) return null
            val limits = source.get(C.CONTROL_AE_COMPENSATION_RANGE) ?: return null
            val step = source.get(C.CONTROL_AE_COMPENSATION_STEP) ?: return null
            return NativeExposureRange(limits.lower,limits.upper,step.numerator,step.denominator)
        }
        if (physicalId != null && physicalId !in c.physicalCameraIds) return null
        val physical = physicalId?.let { range(manager.getCameraCharacteristics(it),false) }
        return planNativeExposure(intent,range(c,true),physical,physicalId != null,
            mode is NativeRawMode.Normal && physicalId != null)
    }

    /** Call after CLOSED, in foreground with CAMERA permission and a memory lease.
     * Null means rejected synchronously. Otherwise onFinished is the only rebind fence.
     * onStalled is diagnostic only, never rebind from it. Both callbacks on main. */
    fun start(
        manager: CameraManager, request: Request,
        onStalled: (String) -> Unit,
        onFinished: (Outcome) -> Unit,
    ): Handle? {
        val minApi = if (request.mode is NativeRawMode.Normal) 28 else 31
        if (Build.VERSION.SDK_INT < minApi || !occupied.compareAndSet(false, true)) return null
        return try {
            Run(manager, request, onStalled, onFinished).also { it.launch() }
        } catch (e: Exception) { occupied.set(false); null }
    }

    private class Run(
        val manager: CameraManager, val spec: Request,
        val stalled: (String) -> Unit, val finished: (Outcome) -> Unit,
    ) : Handle {
        val normal = spec.mode as? NativeRawMode.Normal
        val main = Handler(Looper.getMainLooper())
        val thread = HandlerThread("ArgentNativeRaw")
        lateinit var lane: Handler
        val executor = Executor { task -> lane.post(task) }
        val gate = RawBarrier()
        val cancelled = AtomicBoolean()
        lateinit var chars: C
        var physicalChars: C? = null
        var camera: CameraDevice? = null
        var session: CameraCaptureSession? = null
        var raw: ImageReader? = null
        var meter: ImageReader? = null
        var auxiliary: ImageReader? = null
        var mixed: MaxRawAuxiliary? = null
        var grouped = false
        var image: Image? = null
        var result: TotalCaptureResult? = null
        var shooting = false
        var meteredLowLight = false
        var saved: File? = null
        var receipt: NativeRawReceipt? = null
        var exposurePlan = NativeExposurePlan.Neutral
        var retainReason: String? = null
        var failure: String? = null
        var deadline = 0
        val tag = Any()
        var afMode = M.CONTROL_AF_MODE_OFF
        var logical = false

        fun launch() {
            thread.start()
            lane = Handler(thread.looper)
            lane.post { guarded { open() } }
        }
        override fun cancel() {
            cancelled.set(true)
            lane.post { stop("cancelled") }
        }
        private inline fun guarded(block: () -> Unit) {
            if (gate.stopping) return
            if (cancelled.get()) return stop("cancelled")
            try { block() }
            catch (e: NormalRawRejected) { stop(e.reason) }
            catch (e: Exception) { stop(e.javaClass.simpleName) }
            catch (_: OutOfMemoryError) { stop("memory") }
        }
        private fun watch(name: String, ms: Long) {
            val token = ++deadline
            lane.postDelayed({
                if (token == deadline && !gate.delivered) {
                    if (!gate.stopping) stop("timeout_$name")
                    if (!gate.delivered) main.post { stalled(name) }
                }
            }, ms)
        }

        @SuppressLint("MissingPermission")
        private fun open() {
            if (!rawFramingAllowed(spec.confirmedZoom, spec.expectedFocalMm, spec.exifOrientation)) return stop("framing")
            if (spec.cameraId !in manager.cameraIdList) return stop("not_public")
            chars = manager.getCameraCharacteristics(spec.cameraId)
            // Revalidate after CameraX has actually closed and before creating
            // any independent session. The earlier preflight is not a HAL proof.
            exposurePlan = MaxRawCapture.exposurePlan(manager,chars,spec.expectedActiveId,spec.mode,spec.exposureIntent)
                ?: return stop("exposure_unavailable")
            if (normal != null) {
                val id = spec.expectedActiveId
                val source = NormalRawCamera.source(manager, chars, id) ?: return stop("physical_metadata")
                if (normal.lens !in NormalRawCamera.inspect(spec.cameraId, id, chars, source) ||
                    normal.lens.size != spec.size || normal.lens.focalMm != spec.expectedFocalMm ||
                    normal.exif != spec.exifOrientation) return stop("normal_lens")
                physicalChars = source
                if (spec.reservedBytes < spec.size.reserveBytes) return stop("budget")
            } else {
                admitMaximum()
                if (gate.stopping) return
            }
            if (!spec.destination.isAbsolute || !spec.destination.name.endsWith(".dng", true)) return stop("path")
            val dir = spec.destination.parentFile
            if (dir == null || !dir.isDirectory || dir.usableSpace < spec.size.diskBytes ||
                spec.destination.exists()) return stop("storage")
            val focusCamera = if (normal != null) requireNotNull(physicalChars) else chars
            val af = focusCamera.get(C.CONTROL_AF_AVAILABLE_MODES) ?: intArrayOf()
            afMode = when {
                M.CONTROL_AF_MODE_AUTO in af -> M.CONTROL_AF_MODE_AUTO
                M.CONTROL_AF_MODE_CONTINUOUS_PICTURE in af -> M.CONTROL_AF_MODE_CONTINUOUS_PICTURE
                focusCamera.get(C.LENS_INFO_MINIMUM_FOCUS_DISTANCE) == 0f -> M.CONTROL_AF_MODE_OFF
                else -> return stop("af")
            }
            watch("open", 4000)
            gate.beginOpen()
            try { manager.openCamera(spec.cameraId, executor, deviceEvents) }
            catch (e: Exception) { gate.rejected(); stop(e.javaClass.simpleName) }
            catch (_: OutOfMemoryError) { gate.rejected(); stop("open_memory") }
        }

        @TargetApi(31)
        private fun admitMaximum() {
            val catalog = inspect(chars)
            if (spec.size !in catalog.choices) return stop(catalog.reason ?: "size")
            mixed = catalog.mixed[spec.size]
            grouped = catalog.grouped
            logical = M.REQUEST_AVAILABLE_CAPABILITIES_LOGICAL_MULTI_CAMERA in
                (chars.get(C.REQUEST_AVAILABLE_CAPABILITIES) ?: intArrayOf())
            if (logical && spec.expectedActiveId !in chars.physicalCameraIds) return stop("active_id")
            if (logical && grouped) {
                val active = spec.expectedActiveId ?: return stop("active_id")
                val pc = runCatching { manager.getCameraCharacteristics(active) }.getOrNull()
                    ?: return stop("physical_metadata")
                if (spec.size !in sizes(pc.get(C.SCALER_STREAM_CONFIGURATION_MAP_MAXIMUM_RESOLUTION)))
                    return stop("physical_max_size")
                physicalChars = pc
            }
            if (spec.reservedBytes < catalog.reserveBytes(spec.size)) return stop("budget")
        }

        private val deviceEvents = object : CameraDevice.StateCallback() {
            override fun onOpened(d: CameraDevice) {
                gate.connected()
                camera = d
                if (gate.stopping) d.close() else guarded { configure(d) }
            }
            override fun onDisconnected(d: CameraDevice) = lost(d, "disconnect")
            override fun onError(d: CameraDevice, error: Int) = lost(d, "device_$error")
            override fun onClosed(d: CameraDevice) {
                camera = null
                gate.closed()
                stop("closed")
            }
        }
        private fun lost(d: CameraDevice, why: String) {
            camera = d
            gate.connected()
            stop(why)
        }
        private fun configure(d: CameraDevice) {
            watch("configure", 4000)
            val source = if (normal == null) chars else requireNotNull(physicalChars)
            val y = requireNotNull(meterSize(source.get(C.SCALER_STREAM_CONFIGURATION_MAP)))
            val a = ImageReader.newInstance(y.width, y.height, ImageFormat.YUV_420_888, 2)
            meter = a
            a.setOnImageAvailableListener({ r -> guarded { r.acquireLatestImage()?.close() } }, lane)
            val b = ImageReader.newInstance(spec.size.width, spec.size.height, RAW, 1)
            raw = b
            b.setOnImageAvailableListener({ r -> guarded {
                if (image == null) {
                    image = r.acquireNextImage()
                    pair()
                }
            } }, lane)
            fun output(reader: ImageReader, mode: Int) = OutputConfiguration(reader.surface).apply {
                normal?.lens?.physicalId?.let { setPhysicalCameraId(it) }
                if (Build.VERSION.SDK_INT >= 31 && (normal == null ||
                        Q.SENSOR_PIXEL_MODE in chars.availableCaptureRequestKeys)) addSensorPixelModeUsed(mode)
            }
            val outputs = mutableListOf(output(a, DEFAULT), output(b, if (normal == null) MAX else DEFAULT))
            mixed?.let { companion ->
                val reader = ImageReader.newInstance(companion.size.width,companion.size.height,companion.format,1)
                auxiliary = reader
                // No extra shutter, decoding, image storage, or advertising
                // the auxiliary image as a RAW. Consume immediately to keep HAL free.
                reader.setOnImageAvailableListener({ r -> guarded { r.acquireNextImage()?.close() } },lane)
                outputs += output(reader, MAX)
            }
            val config = SessionConfiguration(SessionConfiguration.SESSION_REGULAR, outputs, executor,
                object : CameraCaptureSession.StateCallback() {
                    override fun onConfigured(s: CameraCaptureSession) {
                        if (gate.stopping) { s.close(); return }
                        session = s
                        guarded { focus(s) }
                    }
                    override fun onConfigureFailed(s: CameraCaptureSession) { stop("configuration") }
                })
            val supported = try { d.isSessionConfigurationSupported(config) }
                catch (_: UnsupportedOperationException) { true } // attempt the documented YUV+RAW pair
            if (!supported) return stop("combination")
            d.createCaptureSession(config)
        }

        private fun request(still: Boolean, trigger: Boolean = false): Q {
            val d = requireNotNull(camera)
            val template = if (still) CameraDevice.TEMPLATE_STILL_CAPTURE else CameraDevice.TEMPLATE_PREVIEW
            val physical = normal?.lens?.physicalId
            val source = if (normal == null) chars else requireNotNull(physicalChars)
            val variable = normal != null && (source.get(C.LENS_INFO_AVAILABLE_FOCAL_LENGTHS)?.size ?: 0) > 1
            val builder = if (physical != null && variable) d.createCaptureRequest(template, setOf(physical))
                else d.createCaptureRequest(template)
            return builder.apply {
                addTarget(requireNotNull(if (still) raw else meter).surface)
                val keys = chars.availableCaptureRequestKeys
                if (Build.VERSION.SDK_INT >= 31 && (normal == null || Q.SENSOR_PIXEL_MODE in keys))
                    set(Q.SENSOR_PIXEL_MODE, if (still && normal == null) MAX else DEFAULT)
                if (normal != null) {
                    set(Q.CONTROL_AWB_MODE, M.CONTROL_AWB_MODE_AUTO)
                    if (Q.DISTORTION_CORRECTION_MODE in keys &&
                        M.DISTORTION_CORRECTION_MODE_OFF in
                            (chars.get(C.DISTORTION_CORRECTION_AVAILABLE_MODES) ?: intArrayOf()))
                        set(Q.DISTORTION_CORRECTION_MODE, M.DISTORTION_CORRECTION_MODE_OFF)
                    if (variable) {
                        if (physical == null) set(Q.LENS_FOCAL_LENGTH, spec.expectedFocalMm)
                        else setPhysicalCameraKey(Q.LENS_FOCAL_LENGTH, spec.expectedFocalMm, physical)
                    }
                    if (Q.CONTROL_VIDEO_STABILIZATION_MODE in keys)
                        set(Q.CONTROL_VIDEO_STABILIZATION_MODE, M.CONTROL_VIDEO_STABILIZATION_MODE_OFF)
                    if (Build.VERSION.SDK_INT >= 31 && Q.SCALER_ROTATE_AND_CROP in keys)
                        set(Q.SCALER_ROTATE_AND_CROP, M.SCALER_ROTATE_AND_CROP_NONE)
                }
                set(Q.CONTROL_MODE, M.CONTROL_MODE_AUTO)
                set(Q.CONTROL_AE_MODE, M.CONTROL_AE_MODE_ON)
                // Native full-sensor capture is only admitted with flash OFF.
                // Do not rely on OEM capture-template flash defaults.
                if(Q.FLASH_MODE in keys)set(Q.FLASH_MODE,M.FLASH_MODE_OFF)
                exposurePlan.logical?.let { set(Q.CONTROL_AE_EXPOSURE_COMPENSATION,it.index) }
                set(Q.CONTROL_AF_MODE, afMode)
                if (trigger) set(Q.CONTROL_AF_TRIGGER, M.CONTROL_AF_TRIGGER_START)
                if (Build.VERSION.SDK_INT >= 30 && Q.CONTROL_ZOOM_RATIO in keys) set(Q.CONTROL_ZOOM_RATIO, 1f)
                if (still) {
                    auxiliary?.let { addTarget(it.surface) }
                    // DngCreator uses the reported lens shading map for accurate
                    // raw sensor calibration whenever the HAL offers it.
                    if (Q.STATISTICS_LENS_SHADING_MAP_MODE in chars.availableCaptureRequestKeys &&
                        M.STATISTICS_LENS_SHADING_MAP_MODE_ON in (chars.get(C.STATISTICS_INFO_AVAILABLE_LENS_SHADING_MAP_MODES) ?: intArrayOf()))
                        set(Q.STATISTICS_LENS_SHADING_MAP_MODE,M.STATISTICS_LENS_SHADING_MAP_MODE_ON)
                    setTag(tag)
                    if (Q.CONTROL_ENABLE_ZSL in chars.availableCaptureRequestKeys) set(Q.CONTROL_ENABLE_ZSL, false)
                }
            }.build()
        }
        private fun focus(s: CameraCaptureSession) {
            watch("3a", 3500)
            s.setRepeatingRequest(request(false), captures, lane)
            if (afMode != M.CONTROL_AF_MODE_OFF) s.capture(request(false, true), captures, lane)
        }
        @TargetApi(31)
        private fun optics(r: TotalCaptureResult): Boolean {
            if (logical && r.get(R.LOGICAL_MULTI_CAMERA_ACTIVE_PHYSICAL_ID) != spec.expectedActiveId) return false
            val physical = spec.expectedActiveId?.let { r.physicalCameraTotalResults[it] }
            val focal = (physical ?: r).get(R.LENS_FOCAL_LENGTH) ?: return false
            return abs(focal - spec.expectedFocalMm) < 0.05f && (r.get(R.CONTROL_ZOOM_RATIO) ?: 1f) == 1f
        }

        /** A hidden physical RAW's calibration is not interchangeable with
         * another camera. Prefer its same-frame result if available; otherwise
         * permit the logical active-camera metadata only when the static raw
         * calibration/geometry agree exactly. No guessing a colour matrix. */
        @TargetApi(31)
        private fun rawMetadata(r: TotalCaptureResult, timestamp:Long): Pair<C,R>? {
            val pc=physicalChars ?: return chars to r
            val pr=spec.expectedActiveId?.let { r.physicalCameraTotalResults[it] }
            if(pr!=null && pr.get(R.SENSOR_TIMESTAMP)==timestamp && pr.get(R.SENSOR_PIXEL_MODE)==MAX &&
                pr.get(R.SENSOR_RAW_BINNING_FACTOR_USED)==false &&
                pr.get(R.LENS_FOCAL_LENGTH)?.let { abs(it-spec.expectedFocalMm)<.05f }==true) return pc to pr
            val same = chars.get(C.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT)==pc.get(C.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT) &&
                chars.get(C.SENSOR_INFO_PIXEL_ARRAY_SIZE_MAXIMUM_RESOLUTION)==pc.get(C.SENSOR_INFO_PIXEL_ARRAY_SIZE_MAXIMUM_RESOLUTION) &&
                chars.get(C.SENSOR_INFO_PRE_CORRECTION_ACTIVE_ARRAY_SIZE_MAXIMUM_RESOLUTION)==pc.get(C.SENSOR_INFO_PRE_CORRECTION_ACTIVE_ARRAY_SIZE_MAXIMUM_RESOLUTION) &&
                chars.get(C.SENSOR_INFO_WHITE_LEVEL)==pc.get(C.SENSOR_INFO_WHITE_LEVEL) &&
                chars.get(C.SENSOR_BLACK_LEVEL_PATTERN)==pc.get(C.SENSOR_BLACK_LEVEL_PATTERN) &&
                chars.get(C.SENSOR_REFERENCE_ILLUMINANT1)==pc.get(C.SENSOR_REFERENCE_ILLUMINANT1) &&
                chars.get(C.SENSOR_REFERENCE_ILLUMINANT2)==pc.get(C.SENSOR_REFERENCE_ILLUMINANT2) &&
                chars.get(C.SENSOR_COLOR_TRANSFORM1)==pc.get(C.SENSOR_COLOR_TRANSFORM1) &&
                chars.get(C.SENSOR_COLOR_TRANSFORM2)==pc.get(C.SENSOR_COLOR_TRANSFORM2) &&
                chars.get(C.SENSOR_CALIBRATION_TRANSFORM1)==pc.get(C.SENSOR_CALIBRATION_TRANSFORM1) &&
                chars.get(C.SENSOR_CALIBRATION_TRANSFORM2)==pc.get(C.SENSOR_CALIBRATION_TRANSFORM2) &&
                chars.get(C.SENSOR_FORWARD_MATRIX1)==pc.get(C.SENSOR_FORWARD_MATRIX1) &&
                chars.get(C.SENSOR_FORWARD_MATRIX2)==pc.get(C.SENSOR_FORWARD_MATRIX2) &&
                chars.get(C.SENSOR_COLOR_TRANSFORM1)!=null && chars.get(C.SENSOR_INFO_PIXEL_ARRAY_SIZE_MAXIMUM_RESOLUTION)!=null
            return if(same) chars to r else null
        }
        private fun aeObservation(r: R,source:C)=NativeAeObservation(
            runCatching{r.get(R.CONTROL_AE_MODE)}.getOrNull(),
            runCatching{r.get(R.CONTROL_AE_STATE)}.getOrNull(),
            runCatching{r.request.get(Q.FLASH_MODE)}.getOrNull(),
            runCatching{r.get(R.FLASH_MODE)}.getOrNull(),
            runCatching{r.get(R.FLASH_STATE)}.getOrNull(),
            runCatching{source.get(C.FLASH_INFO_AVAILABLE)}.getOrNull())

        private val captures = object : CameraCaptureSession.CaptureCallback() {
            override fun onCaptureCompleted(s: CameraCaptureSession, q: Q, r: TotalCaptureResult) = guarded {
                if (q.tag === tag) {
                    result = r
                    pair()
                } else if (!shooting) {
                    val meterResult = if (normal == null) r else
                        NormalRawCamera.result(r,spec.expectedActiveId) ?: return@guarded stop("physical_meter")
                    if (normal != null) {
                        val awb = meterResult.get(R.CONTROL_AWB_STATE)
                        if (awb != M.CONTROL_AWB_STATE_CONVERGED && awb != M.CONTROL_AWB_STATE_LOCKED)
                            return@guarded
                        if (meterResult.get(R.LENS_STATE) == M.LENS_STATE_MOVING ||
                            meterResult.get(R.LENS_FOCAL_LENGTH)?.let { abs(it-spec.expectedFocalMm) < .05f } != true)
                            return@guarded
                    }
                    val logicalAe=aeObservation(r,chars)
                    val meterAe=if(meterResult===r)logicalAe else aeObservation(meterResult,requireNotNull(physicalChars))
                    if(logicalAe.contradictsFlashOff||meterAe.contradictsFlashOff)return@guarded stop("flash_policy")
                    if (exposurePlan.logical != null && !exposurePlan.metered(r.get(R.CONTROL_AE_EXPOSURE_COMPENSATION),
                            logicalAe.confirmedAutoExposure)) return@guarded
                    val af = meterResult.get(R.CONTROL_AF_STATE)
                    if ((afMode == M.CONTROL_AF_MODE_OFF || af == M.CONTROL_AF_STATE_FOCUSED_LOCKED) && meterAe.settled) {
                        if (normal == null && !optics(r)) return@guarded stop("meter_optics")
                        meteredLowLight=meterAe.flashRecommendedWithoutFlash||logicalAe.flashRecommendedWithoutFlash
                        shooting = true
                        watch("pair", 12000)
                        s.stopRepeating()
                        s.capture(request(true), this, lane)
                    }
                }
            }
            override fun onCaptureBufferLost(s: CameraCaptureSession, q: Q, target: android.view.Surface, n: Long) {
                if (q.tag === tag) stop("buffer_lost")
            }
            override fun onCaptureFailed(s: CameraCaptureSession, q: Q, f: CaptureFailure) {
                if (q.tag === tag || !shooting) stop("capture_" + f.reason)
            }
        }

        private fun pair() {
            val i = image ?: return
            val r = result ?: return
            val metadata = if (normal != null) {
                val source = requireNotNull(physicalChars)
                val still = NormalRawCamera.checkStill(normal, source, r, i)
                source to still
            } else {
                val used = runCatching { r.get(R.SENSOR_RAW_BINNING_FACTOR_USED) }.getOrNull()
                if (!regularMaximumBayer(grouped,mixed != null,used)) return stop("grouped_raw_result")
                if (i.format != RAW || i.width != spec.size.width || i.height != spec.size.height ||
                    !rawMatches(i.timestamp, r.get(R.SENSOR_TIMESTAMP), r.get(R.SENSOR_PIXEL_MODE) == MAX, optics(r)))
                    return stop("frame_mismatch")
                rawMetadata(r,i.timestamp) ?: return stop("physical_calibration")
            }
            if (cancelled.get()) return stop("cancelled")
            val reported = metadata.second
            val logicalAe=aeObservation(r,chars)
            val reportedAe=if(reported===r)logicalAe else aeObservation(reported,metadata.first)
            val actualExposure = if (exposurePlan.logical == null) null else exposurePlan.verified(r.get(R.CONTROL_AE_EXPOSURE_COMPENSATION),
                logicalAe.confirmedAutoExposure,reported !== r,reported.get(R.CONTROL_AE_EXPOSURE_COMPENSATION),
                reportedAe.confirmedAutoExposure)
            // A genuine captured RAW still belongs to its photographer. A
            // missing/mismatched nonzero AE result blocks automatic develop,
            // not the lossless private DNG write. Its admission journal is
            // never a publication queue, including after process death.
            if (exposurePlan.logical != null && actualExposure == null) retainReason = "exposure_unconfirmed_retained"
            // A genuine still with uncertain/contradictory flash-off evidence
            // is also privately retained, never silently rendered/published.
            if(holdNativeLowLightStill(meteredLowLight,logicalAe,reportedAe))retainReason="flash_unconfirmed_retained"
            // Diagnostic fields cannot invalidate a verified maximum capture.
            runCatching { reported.get(R.LENS_FOCAL_LENGTH) }.getOrNull()?.let { focal ->
                receipt = NativeRawReceipt(RawSize(i.width,i.height), spec.cameraId,
                    if (normal != null) spec.expectedActiveId else if (logical) r.get(R.LOGICAL_MULTI_CAMERA_ACTIVE_PHYSICAL_ID) else null,
                    i.timestamp, focal, if (Build.VERSION.SDK_INT >= 31) reported.get(R.SENSOR_PIXEL_MODE) else null,
                    maximum = normal == null, orientation = spec.exifOrientation, sensorExposure = actualExposure,
                    flashRecommendedWithoutFlash = reportedAe.flashRecommendedWithoutFlash)
            }
            val writer = Thread({
                var out: File? = null
                var error: String? = null
                try { out = writeDng(i, metadata.first, metadata.second) }
                catch (e: Exception) { error = "write_" + e.javaClass.simpleName }
                catch (_: OutOfMemoryError) { error = "write_memory" }
                catch (_: AssertionError) { error = "dng_metadata" }
                finally {
                    runCatching { i.close() }
                    lane.post {
                        saved = out
                        failure = error
                        gate.written()
                        complete()
                    }
                }
            }, "ArgentDng")
            gate.write()
            image = null
            try { writer.start() }
            catch (e: Throwable) {
                gate.written()
                image = i
                return stop("writer_start")
            }
            watch("write_or_close", 15000)
            release()
        }

        private fun writeDng(i: Image, calibration: C, r: R): File {
            val staging = MaxRawStaging(spec.destination, ::syncMaximumRawDirectory)
            staging.begin()
            val tmp = staging.part
            val digest = MessageDigest.getInstance("SHA-256")
            var completeFile = false
            try {
                FileOutputStream(tmp).use { stream ->
                    val hashing = DigestOutputStream(stream, digest)
                    DngCreator(calibration, r).use { creator ->
                        creator.setOrientation(spec.exifOrientation)
                        creator.writeImage(hashing, i)
                    }
                    hashing.flush()
                    stream.fd.sync()
                }
                check(tmp.length() >= spec.size.pixels * 2)
                if (grouped || normal != null) {
                    // Never seal or retain an invalid 2x2 CFA masquerade. The
                    // real result already proved regular Bayer; independently
                    // inspect the DNG writer's actual raw IFD, dimensions, pattern.
                    val pattern = when(calibration.get(C.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT)) {
                        M.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_RGGB -> listOf(0,1,1,2)
                        M.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_GRBG -> listOf(1,0,2,1)
                        M.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_GBRG -> listOf(1,2,0,1)
                        M.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_BGGR -> listOf(2,1,1,0)
                        else -> error("CFA")
                    }
                    check(verifyMaximumBayerDng(tmp,spec.size,pattern,normal)) { "DNG metadata mismatch" }
                }
                completeFile = true
                staging.sealVerified(spec.size, digest.digest().rawDigestHex())
                val sealed = staging.publish()
                return sealed
            } finally {
                if (!completeFile) tmp.delete()
            }
        }
        private fun stop(why: String) {
            if (gate.delivered) return
            if (!gate.writing && saved == null && failure == null) failure = why
            gate.stop()
            release()
            if (!gate.delivered && !gate.writing) watch("close", 5000)
        }
        private fun release() {
            runCatching { image?.close() }
            image = null
            runCatching { session?.close() }
            session = null
            runCatching { camera?.close() }
            runCatching { meter?.close() }
            meter = null
            runCatching { auxiliary?.close() }
            auxiliary = null
            complete()
        }
        private fun complete() {
            if (!gate.takeCompletion()) return
            ++deadline
            runCatching { raw?.close() }
            raw = null
            val outcome = Outcome(saved, if (saved == null) failure ?: "failed" else retainReason, spec.size,
                receipt.takeIf { saved != null })
            thread.quitSafely()
            main.post {
                occupied.set(false)
                finished(outcome)
            }
        }
    }
}

/** Android's actual private directory descriptor; retain the proof on fsync failure. */
internal fun syncMaximumRawDirectory(directory: File) {
    val fd = Os.open(directory.absolutePath, OsConstants.O_RDONLY, 0)
    try { Os.fsync(fd) } finally { Os.close(fd) }
}
