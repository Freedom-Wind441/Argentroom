// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera.maxraw

import android.hardware.camera2.CameraMetadata as M

/**
 * Native full-sensor RAW always requires the photographer's flash-off choice.
 * Camera2 FLASH_REQUIRED is a *settled* AE solution, not an unfinished search.
 * It is acceptable only with affirmative flash-off evidence and no contrary
 * mode/flash result. Never switch flash on automatically or turn a dark frame
 * into an assertion of good exposure.
 *
 * Converged/locked neutral legacy metering keeps its old policy. A nonzero
 * exposure intent still requires reported AE_MODE_ON and exact same-frame
 * logical/physical rational compensation, checked separately.
 */
internal data class NativeAeObservation(
    val aeMode:Int?,val aeState:Int?,val requestedFlashMode:Int?,val actualFlashMode:Int?,
    val flashState:Int?,val flashAvailable:Boolean?,
){
    val contradictsFlashOff:Boolean get()=
        (requestedFlashMode!=null && requestedFlashMode!=M.FLASH_MODE_OFF) ||
        (actualFlashMode!=null && actualFlashMode!=M.FLASH_MODE_OFF) ||
        flashState==M.FLASH_STATE_FIRED || flashState==M.FLASH_STATE_PARTIAL

    val flashOffConfirmed:Boolean get(){
        if(contradictsFlashOff)return false
        // Unknown future states cannot authorize the new path.
        if(flashState!=null && flashState!=M.FLASH_STATE_UNAVAILABLE &&
            flashState!=M.FLASH_STATE_CHARGING && flashState!=M.FLASH_STATE_READY)return false
        return flashAvailable==false || actualFlashMode==M.FLASH_MODE_OFF ||
            (requestedFlashMode==M.FLASH_MODE_OFF && flashState!=null)
    }
    val flashRecommendedWithoutFlash:Boolean get()=
        aeMode==M.CONTROL_AE_MODE_ON && aeState==M.CONTROL_AE_STATE_FLASH_REQUIRED && flashOffConfirmed

    val settled:Boolean get()=!contradictsFlashOff && (
        aeState==M.CONTROL_AE_STATE_CONVERGED || aeState==M.CONTROL_AE_STATE_LOCKED || flashRecommendedWithoutFlash)

    val confirmedAutoExposure:Boolean get()=aeMode==M.CONTROL_AE_MODE_ON && settled

    // The still already belongs to the photographer. A conflict/uncertain
    // newly accepted low-light state retains the real DNG, not a publication.
    val holdPrivate:Boolean get()=contradictsFlashOff ||
        (aeState==M.CONTROL_AE_STATE_FLASH_REQUIRED && !flashRecommendedWithoutFlash)
}


/** After accepting a FLASH_REQUIRED meter frame, the still must independently
 * verify the calibrated image's actual settled AE/flash-off state. A newer
 * CONVERGED frame is fine; an absent/ambiguous same-frame result is not. */
internal fun holdNativeLowLightStill(meteredLowLight:Boolean,logical:NativeAeObservation,
    calibrated:NativeAeObservation):Boolean =
    logical.holdPrivate || calibrated.holdPrivate ||
        (meteredLowLight && (!calibrated.confirmedAutoExposure || !calibrated.flashOffConfirmed))
