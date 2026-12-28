// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera

import android.os.SystemClock
import com.argentroom.app.diagnostics.Diag
import java.util.concurrent.atomic.AtomicLong

/**
 * Process-local, bounded shutter timing. It carries no path, URI, EXIF,
 * recipe, pixels or hardware identifier. Elapsed time from admission, not
 * exposure duration or a sensor-clock reading. A missing observation is
 * explicitly unknown; a reboot/recovery cannot invent the old request time.
 */
internal class CameraCaptureTiming(
    private val sequence: Long,
    private val route: Route,
    private val clock: () -> Long = SystemClock::elapsedRealtime,
    private val sink: (String) -> Unit = Diag::i,
) {
    enum class Route { CAMERAX_JPEG, CAMERAX_RAW_PAIR, CAMERA2_NORMAL_RAW, CAMERA2_MAXIMUM_RAW }
    enum class Event(val label: String) {
        PRIVATE_ADMISSION("private_admission"),
        CAMERA_REQUEST("camera_request"),
        STARTED_CALLBACK("started_callback"),
        CAMERA_X_CLOSED("camerax_closed"),
        JPEG_SAVED_CALLBACK("jpeg_saved_callback"),
        RAW_SAVED_CALLBACK("raw_saved_callback"),
        NATIVE_WRITER_CLOSED("native_writer_closed"),
        PAIR_SETTLED("pair_settled"),
        QUEUE_JOURNAL("queue_journal"),
        DEQUEUED("dequeued"),
        DEVELOP_STARTED("develop_started"),
        DNG_DECODED("dng_decoded"),
        JPEG_DECODED("jpeg_decoded"),
        FRAME_PREPARED("frame_prepared"),
        JPEG_PREPARED("jpeg_prepared"),
        MEDIA_COMMITTED("media_committed"),
        DEVELOP_RETURNED("develop_returned"),
        ORIGINAL_RETAINED("original_retained"),
    }
    enum class End {
        REQUEST_ERROR, ABANDONED, FILE_CALLBACKS_SETTLED_WITHOUT_QUEUE,
        DEDICATED_SESSION_WITHOUT_QUEUE, ORIGINAL_PRIVATE, ORIGINAL_PRIVATE_FAILED,
        DEVELOP_SUCCESS, DEVELOP_FAILED, DEVELOP_CANCELLED, DEVELOP_INTERRUPTED,
    }
    private val start = clock()
    private val times = LongArray(Event.entries.size) { -1L }
    private var terminal = false

    @Synchronized fun mark(event: Event) {
        if (terminal || times[event.ordinal] >= 0L) return
        val elapsed = clock() - start
        if (elapsed >= 0L) times[event.ordinal] = elapsed
    }

    fun complete(outcome: End) {
        val line = synchronized(this) {
            if (terminal) return
            terminal = true
            val finish = (clock() - start).takeIf { it >= 0L }
            buildString {
                append("camera_timing_v1 origin=live seq=").append(sequence)
                append(" route=").append(route.name).append(" end=").append(outcome.name)
                append(" unit=elapsed_ms")
                for (event in Event.entries) {
                    append(' ').append(event.label).append('=')
                    val t = times[event.ordinal]
                    if (t < 0L) append('?') else append(t)
                }
                append(" terminal=").append(finish?.toString() ?: "?")
            }
        }
        // Diagnostic failure must never affect a capture or its transaction.
        runCatching { sink(line) }
    }

    companion object {
        private val ids = AtomicLong(0L)
        fun begin(route: Route) = CameraCaptureTiming(ids.incrementAndGet(), route)
        fun unknownEnd(outcome: End) {
            runCatching { Diag.i("camera_timing_v1 origin=unknown end=${outcome.name} unit=elapsed_ms terminal=?") }
        }
    }
}
