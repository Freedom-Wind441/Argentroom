// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app

import com.argentroom.app.diagnostics.CameraCapabilityFormat
import com.argentroom.app.diagnostics.CameraCapabilityFormat.Dimensions
import com.argentroom.app.diagnostics.CameraCapabilityFormat.Row
import com.argentroom.app.diagnostics.CameraCapabilityFormat.Choice
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class CameraCapabilityReportTest {
    @Test fun reportsActualAdvertisedModesSeparatelyFromPolicyAndPhysicalChildren() {
        val low=Dimensions(4032,3024); val high=Dimensions(8160,6144)
        val rows=listOf(
            Row(publicIndex=0,facing=1,hardwareLevel=3,children=2,raw=true,ultraHighResolution=true,
                remosaic=true,normalRaw=listOf(low),maximumRaw=listOf(high),normalArray=low,maximumArray=high,
                normalActive=Dimensions(4028,2978),maximumActive=Dimensions(8000,6000),binning=Dimensions(2,2),
                focalLengths=listOf(5.42f),sensorWidthMm=8.4f,sensorHeightMm=6.3f,
                policyChoices=listOf(Choice(high,Dimensions(640,480),35))),
            Row(publicIndex=0,physicalIndex=0,facing=1,raw=false,normalRaw=emptyList(),maximumRaw=null),
            Row(publicIndex=0,physicalIndex=1,readable=false),
            Row(publicIndex=1,facing=0,raw=false,policyReason="back_only")
        )
        val report=CameraCapabilityFormat.format(35,true,rows)
        for (expected in listOf("camera_permission=already_granted","C0: facing=back","children=2","normal RAW=4032x3024",
            "maximum RAW=8160x6144","metadata_eligible_only 8160x6144(+YUV_420_888 640x480)","binning=2x2",
            "active=4028x2978","focal_mm=5.420","sensor_mm=8.400x6.300","C0/P0:","normal RAW=none_reported",
            "maximum RAW=not_exposed","physical_characteristics_only","C0/P1: characteristics_unavailable","back_only",
            "do not prove a successful still capture")) assertTrue(expected,report.contains(expected))
    }

    @Test fun unknownAndInvalidFactsRemainUnknownOrOmitted() {
        val report=CameraCapabilityFormat.format(29,false,listOf(
            Row(publicIndex=0,normalRaw=listOf(Dimensions(0,2),Dimensions(640,480),Dimensions(640,480)),
                focalLengths=listOf(Float.NaN,Float.POSITIVE_INFINITY,-1f),policyReason="private/path=external")
        ))
        assertTrue(report.contains("camera_permission=not_granted"))
        assertTrue(report.contains("RAW=not_exposed UHR=not_exposed"))
        assertTrue(report.contains("normal RAW=640x480; JPEG=not_exposed"))
        assertTrue(report.contains("focal_mm=not_exposed"))
        assertTrue(report.contains("Argentroom maximum RAW policy: probe_unavailable"))
        assertFalse(report.contains("private/path"))
        assertFalse(report.contains("NaN"))
        assertFalse(report.contains("0x2"))
    }

    @Test fun rowsAndDimensionListsAreBoundedAndSortedByActualPixels() {
        val dim=(1..25).map { Dimensions(it*100,it*100) }
        val row=Row(publicIndex=0,normalJpeg=dim)
        val report=CameraCapabilityFormat.format(36,true,listOf(row)+List(80){Row(publicIndex=it+1)})
        assertTrue(report.contains("normal RAW=not_exposed; JPEG=2500x2500,2400x2400"))
        assertTrue(report.contains("(+17)"))
        assertTrue(report.contains("[additional camera characteristics omitted]"))
        assertFalse(report.contains("C64:"))
        assertFalse(report.contains("100x100"))
    }
}
