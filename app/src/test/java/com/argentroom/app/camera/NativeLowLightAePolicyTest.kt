// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera

import android.hardware.camera2.CameraMetadata as M
import com.argentroom.app.camera.maxraw.*
import org.junit.Assert.*
import org.junit.Test

class NativeLowLightAePolicyTest {
    private val dark=NativeAeObservation(M.CONTROL_AE_MODE_ON,M.CONTROL_AE_STATE_FLASH_REQUIRED,
        M.FLASH_MODE_OFF,M.FLASH_MODE_OFF,M.FLASH_STATE_READY,true)

    @Test fun genuineFlashRequiredSettlesOnlyWithPositiveNoFlashEvidence(){
        for(ok in listOf(dark,dark.copy(actualFlashMode=null),dark.copy(flashState=null),
            dark.copy(requestedFlashMode=null),
            dark.copy(flashAvailable=false,actualFlashMode=null,requestedFlashMode=null,flashState=null))){
            assertTrue(ok.toString(),ok.settled);assertTrue(ok.confirmedAutoExposure)
            assertTrue(ok.flashRecommendedWithoutFlash);assertFalse(ok.holdPrivate)
        }
        for(bad in listOf(dark.copy(aeMode=M.CONTROL_AE_MODE_ON_AUTO_FLASH),
            dark.copy(aeMode=M.CONTROL_AE_MODE_OFF),dark.copy(aeMode=null),
            dark.copy(requestedFlashMode=null,actualFlashMode=null,flashState=M.FLASH_STATE_READY),
            dark.copy(actualFlashMode=null,flashState=null),
            dark.copy(flashAvailable=null,actualFlashMode=null,requestedFlashMode=null,flashState=null),
            dark.copy(flashState=99))){
            assertFalse(bad.toString(),bad.settled);assertFalse(bad.confirmedAutoExposure)
            assertFalse(bad.flashRecommendedWithoutFlash);assertTrue(bad.holdPrivate)
        }
    }

    @Test fun noFiredPartialTorchOrConflictingRequestCanBeIgnoredOnAnyAeState(){
        for(state in listOf(M.CONTROL_AE_STATE_CONVERGED,M.CONTROL_AE_STATE_LOCKED,
            M.CONTROL_AE_STATE_FLASH_REQUIRED,null)){
            for(bad in listOf(dark.copy(flashState=M.FLASH_STATE_FIRED),
                dark.copy(flashState=M.FLASH_STATE_PARTIAL),dark.copy(requestedFlashMode=M.FLASH_MODE_SINGLE),
                dark.copy(actualFlashMode=M.FLASH_MODE_TORCH),dark.copy(flashAvailable=false,flashState=M.FLASH_STATE_FIRED))){
                val observation=bad.copy(aeState=state)
                assertTrue(observation.contradictsFlashOff);assertFalse(observation.settled)
                assertFalse(observation.confirmedAutoExposure);assertTrue(observation.holdPrivate)
            }
        }
    }

    @Test fun oldNeutralConvergenceAndRealInProgressStatesKeepTheirMeaning(){
        for(state in listOf(M.CONTROL_AE_STATE_CONVERGED,M.CONTROL_AE_STATE_LOCKED)){
            val legacy=NativeAeObservation(null,state,null,null,null,null)
            assertTrue(legacy.settled);assertFalse(legacy.confirmedAutoExposure)
            assertFalse(legacy.flashRecommendedWithoutFlash);assertFalse(legacy.holdPrivate)
            assertTrue(legacy.copy(aeMode=M.CONTROL_AE_MODE_ON).confirmedAutoExposure)
        }
        for(state in listOf(M.CONTROL_AE_STATE_INACTIVE,M.CONTROL_AE_STATE_SEARCHING,M.CONTROL_AE_STATE_PRECAPTURE,null)){
            val actual=dark.copy(aeState=state)
            assertFalse(actual.settled);assertFalse(actual.confirmedAutoExposure)
            assertFalse(actual.flashRecommendedWithoutFlash)
        }
    }

    @Test fun aSettledLowLightMeterCannotSubstituteForSameStillFlashEvidence(){
        assertFalse(holdNativeLowLightStill(true,dark,dark))
        val converged=dark.copy(aeState=M.CONTROL_AE_STATE_CONVERGED)
        assertFalse(holdNativeLowLightStill(true,dark,converged))
        // Old neutral capture is not newly rejected just because an ordinary
        // HAL lacks a diagnostic; the NEW low-light path cannot guess.
        val uncertain=NativeAeObservation(null,null,null,null,null,null)
        assertFalse(holdNativeLowLightStill(false,uncertain,uncertain))
        assertTrue(holdNativeLowLightStill(true,dark,uncertain))
        assertTrue(holdNativeLowLightStill(true,dark,converged.copy(actualFlashMode=null,flashState=null)))
        assertTrue(holdNativeLowLightStill(true,dark,converged.copy(aeMode=null)))
        assertTrue(holdNativeLowLightStill(true,dark.copy(flashState=M.FLASH_STATE_PARTIAL),converged))
    }

    @Test fun actualNonzeroLogicalAndPhysicalExposureStillRequireTheirOwnExactIndices(){
        val wanted=NativeExposureIntent(3,1,3)
        val plan=checkNotNull(planNativeExposure(wanted,NativeExposureRange(-6,6,1,3),
            NativeExposureRange(-4,4,1,2),true,false))
        assertTrue(plan.metered(3,dark.confirmedAutoExposure))
        assertFalse(plan.metered(2,dark.confirmedAutoExposure))
        assertEquals(NativeExposureIntent(2,1,2),plan.verified(3,dark.confirmedAutoExposure,true,2,dark.confirmedAutoExposure))
        val conflicting=dark.copy(flashState=M.FLASH_STATE_FIRED)
        assertNull(plan.verified(3,dark.confirmedAutoExposure,true,2,conflicting.confirmedAutoExposure))
        assertFalse(nativeExposureAllowsDevelop(wanted,wanted,"flash_unconfirmed_retained"))
        assertFalse(nativeExposureAllowsDevelop(NativeExposureIntent.Neutral,null,"flash_unconfirmed_retained"))
    }
}
