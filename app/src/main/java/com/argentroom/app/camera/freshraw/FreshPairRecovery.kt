// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera.freshraw

import com.argentroom.app.camera.SpCameraCaptureFiles
import java.io.File

/** Future app integration must use the existing durable shutter admission,
 * not simply the existence of a completed-looking DNG or JPEG. This source
 * is independent research; no startup/production camera caller uses it. */
internal object FreshPairRecovery {
    private fun admitted(files:SpCameraCaptureFiles):Boolean{
        val request=files.readShutter()?:return false
        val shot=request.shotSettings?.shutterEvidence?:return false
        return request.useDng&&!request.dedicatedRawOnly&&shot.requestedRaw&&!shot.quickJpeg&&shot.plan.raw
    }
    fun forAdmittedCapture(files:SpCameraCaptureFiles):FreshPairIntake?{
        if(!admitted(files))return null
        val dir=checkNotNull(files.dng.parentFile)
        return FreshPairIntake(FreshPairStage(files.jpeg,FreshPairStage.Kind.JPEG),
            FreshPairStage(files.dng,FreshPairStage.Kind.RAW),dir)
    }
    /** A valid seal's bytes are re-read under the caller's recovered, no-live-
     * writer state. We do not enqueue or publish a print; the existing archive
     * owns that decision and already preserves the original shutter recipe. */
    fun recoverAdmitted(files:SpCameraCaptureFiles):Map<FreshPairStage.Kind,FreshPairStage.Proof>{
        if(!admitted(files))return emptyMap()
        return buildMap{
            for(kind in FreshPairStage.Kind.entries){
                val raw=kind==FreshPairStage.Kind.RAW
                val stage=FreshPairStage(if(raw)files.dng else files.jpeg,kind)
                if(stage.seal.isFile)stage.recover(files.original(raw))?.let{put(kind,it)}
            }
        }
    }
    /** Only recognizable own completion markers are enumerated. A partial
     * with no receipt is NOT claimed or deleted. Every candidate still needs
     * the existing exact shutter admission. */
    fun discover(cameraDirectory:File):List<SpCameraCaptureFiles>{
        val dir=File(cameraDirectory,"staging")
        val entries=dir.listFiles()?:return emptyList()
        require(entries.size<=32768){"too many camera stage entries"}
        val pattern=Regex("(Argentroom_\\d{8}_\\d{6}_\\d{3}(?:_\\d+)?)\\.(?:dng|jpg)\\.fresh-seal")
        return entries.asSequence().filter{it.isFile}.mapNotNull{pattern.matchEntire(it.name)?.groupValues?.get(1)}
            .distinct().map{SpCameraCaptureFiles(cameraDirectory,it)}.filter(::admitted).toList()
    }
}
