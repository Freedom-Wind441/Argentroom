// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera

import com.argentroom.app.camera.CameraCaptureTiming.End
import com.argentroom.app.camera.CameraCaptureTiming.Event
import com.argentroom.app.camera.CameraCaptureTiming.Route
import java.util.concurrent.CountDownLatch
import java.util.concurrent.atomic.AtomicLong
import org.junit.Assert.*
import org.junit.Test

class CameraCaptureTimingTest {
    private fun fields(line:String) = line.split(' ').drop(1).associate { token ->
        token.substringBefore('=') to token.substringAfter('=')
    }
    @Test fun firstActualObservationsAreRelativeAndMissingStagesAreUnknown() {
        var now=1000L
        val lines=ArrayList<String>()
        val trace=CameraCaptureTiming(7,Route.CAMERAX_RAW_PAIR,{now},{lines.add(it)})
        now+=3;trace.mark(Event.PRIVATE_ADMISSION)
        now+=7;trace.mark(Event.CAMERA_REQUEST)
        trace.mark(Event.STARTED_CALLBACK) // measured same monotonic ms, not unknown
        now+=30;trace.mark(Event.RAW_SAVED_CALLBACK)
        now+=12;trace.mark(Event.JPEG_SAVED_CALLBACK)
        trace.mark(Event.PAIR_SETTLED)
        now+=1;trace.mark(Event.QUEUE_JOURNAL)
        now+=11;trace.mark(Event.DEQUEUED)
        now+=90;trace.mark(Event.DEVELOP_STARTED)
        now+=6;trace.mark(Event.DNG_DECODED)
        now+=3;trace.mark(Event.DNG_DECODED) // neither duplicate nor later attempt overwrites
        now+=8;trace.mark(Event.FRAME_PREPARED)
        now+=4;trace.mark(Event.JPEG_PREPARED)
        now+=5;trace.mark(Event.MEDIA_COMMITTED)
        now+=2;trace.mark(Event.DEVELOP_RETURNED)
        now+=6;trace.mark(Event.ORIGINAL_RETAINED)
        now+=4;trace.complete(End.DEVELOP_SUCCESS)
        now+=100;trace.mark(Event.JPEG_DECODED);trace.complete(End.DEVELOP_FAILED)
        val f=fields(lines.single())
        assertEquals("live",f["origin"]);assertEquals("7",f["seq"])
        assertEquals("CAMERAX_RAW_PAIR",f["route"]);assertEquals("DEVELOP_SUCCESS",f["end"])
        assertEquals("elapsed_ms",f["unit"]);assertEquals("3",f["private_admission"])
        assertEquals("10",f["camera_request"]);assertEquals("10",f["started_callback"])
        assertEquals("40",f["raw_saved_callback"]);assertEquals("52",f["jpeg_saved_callback"])
        assertEquals("53",f["queue_journal"]);assertEquals("64",f["dequeued"])
        assertEquals("154",f["develop_started"]);assertEquals("160",f["dng_decoded"])
        assertEquals("171",f["frame_prepared"]);assertEquals("175",f["jpeg_prepared"])
        assertEquals("180",f["media_committed"]);assertEquals("188",f["original_retained"])
        assertEquals("192",f["terminal"]);assertEquals("?",f["jpeg_decoded"])
        assertEquals("?",f["camerax_closed"]);assertEquals("?",f["native_writer_closed"])
        assertTrue(lines.single().length<1024);assertFalse(lines.single().contains('/'))
    }
    @Test fun failedOrInterruptedCallbacksNeverInventPublicationOrDecode() {
        var now=100L;val lines=ArrayList<String>()
        val trace=CameraCaptureTiming(8,Route.CAMERA2_MAXIMUM_RAW,{now},{lines.add(it)})
        now=90;trace.mark(Event.CAMERA_X_CLOSED) // impossible backwards clock is not a fabricated stage
        now=100;trace.mark(Event.PRIVATE_ADMISSION)
        now=108;trace.mark(Event.CAMERA_REQUEST)
        now=150;trace.mark(Event.NATIVE_WRITER_CLOSED)
        trace.complete(End.DEDICATED_SESSION_WITHOUT_QUEUE)
        val f=fields(lines.single())
        assertEquals("0",f["private_admission"]);assertEquals("8",f["camera_request"])
        assertEquals("50",f["native_writer_closed"]);assertEquals("?",f["camerax_closed"])
        for(key in listOf("raw_saved_callback","queue_journal","dequeued","develop_started","dng_decoded","media_committed","original_retained"))assertEquals(key,"?",f[key])
        assertEquals("50",f["terminal"])
    }
    @Test fun concurrentCompletionLogsOnlyOnceAndTelemetrySinkErrorsAreHarmless() {
        val now=AtomicLong(0);val lines=java.util.Collections.synchronizedList(ArrayList<String>())
        val trace=CameraCaptureTiming(12,Route.CAMERAX_JPEG,{now.getAndIncrement()},{lines.add(it)})
        val go=CountDownLatch(1)
        val workers=(0 until 16).map { Thread {
            go.await();trace.mark(Event.CAMERA_REQUEST);trace.complete(End.DEVELOP_CANCELLED)
        }.also{it.start()} }
        go.countDown();workers.forEach{it.join(3000);assertFalse(it.isAlive)}
        val f=fields(lines.single());assertEquals("DEVELOP_CANCELLED",f["end"])
        assertEquals("?",f["media_committed"])
        assertTrue(f.getValue("camera_request").toLong()<=f.getValue("terminal").toLong())
        CameraCaptureTiming(13,Route.CAMERAX_JPEG,{now.getAndIncrement()},{error("diagnostic sink failed")}).apply{
            complete(End.REQUEST_ERROR);mark(Event.CAMERA_REQUEST);complete(End.DEVELOP_SUCCESS)
        }
    }
}
