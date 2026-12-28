// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera.freshraw

import android.graphics.ImageFormat
import androidx.camera.core.ImageProxy
import androidx.exifinterface.media.ExifInterface
import java.io.File
import java.io.FileOutputStream
import java.io.RandomAccessFile
import java.nio.ByteBuffer

internal object FreshCompanionJpeg {
    sealed interface Outcome{
        data class Complete(val file:File,val proof:FreshPairStage.Proof):Outcome
        data class Refused(val reason:String,val part:File?=null):Outcome
    }
    /** Caller owns ImageProxy and must close exactly once. No arbitrary
     * decode/re-encode, no front mirror or non-full crop in this proof.
     * CameraX 1.6.2's disk writer crops/recompresses a non-full JPEG packet;
     * refuse that subset rather than silently changing visible framing. */
    fun write(image:ImageProxy,stage:FreshPairStage,cancelled:()->Boolean):Outcome{
        if(image.format!=ImageFormat.JPEG||image.planes.size!=1)return Outcome.Refused("format")
        val crop=image.cropRect
        if(crop.left!=0||crop.top!=0||crop.right!=image.width||crop.bottom!=image.height)
            return Outcome.Refused("non-full-crop")
        val time=image.imageInfo.timestamp;val rotation=image.imageInfo.rotationDegrees
        return writeEncoded(image.planes[0].buffer,image.width,image.height,time,rotation,stage,cancelled)
    }
    /** The pure envelope is compared again after public ExifInterface's
     * metadata-only rotation update. Any coding or non-Exif metadata change
     * refuses the candidate; the original RAW remains independent. */
    internal fun writeEncoded(input:ByteBuffer,width:Int,height:Int,timestamp:Long,rotation:Int,
        stage:FreshPairStage,cancelled:()->Boolean={false}):Outcome{
        var part:File?=null
        return try{
            require(rotation in listOf(0,90,180,270)&&timestamp>0)
            val before=FreshJpegEnvelope.inspect(input,cancelled)?:return Outcome.Refused("jpeg-envelope")
            if(before.width!=width||before.height!=height)return Outcome.Refused("jpeg-geometry")
            val file=stage.begin();part=file
            val source=input.asReadOnlyBuffer().apply{rewind();limit(before.bytes)}
            FileOutputStream(file).use{out->
                val b=ByteArray(65536)
                while(source.hasRemaining()){
                    if(cancelled())throw java.util.concurrent.CancellationException()
                    val n=minOf(source.remaining(),b.size);source.get(b,0,n);out.write(b,0,n)
                }
                out.fd.sync()
            }
            val exif=ExifInterface(file)
            // Same orientation rule as locked CameraX FileUtil: take actual
            // HAL Exif rotation if present, otherwise use packet rotation.
            // This proof rejects a contradictory nonzero orientation and all
            // mirrored input (the product's front path is untouched).
            require(!exif.isFlipped)
            val old=exif.rotationDegrees
            require(old in listOf(0,90,180,270)&& (old==0||old==rotation))
            if(old==0&&rotation!=0){exif.rotate(rotation);exif.saveAttributes()}
            RandomAccessFile(file,"rw").use{it.fd.sync()}
            if(cancelled())throw java.util.concurrent.CancellationException()
            val finalExif=ExifInterface(file)
            require(!finalExif.isFlipped&&finalExif.rotationDegrees==rotation)
            val after=java.io.FileInputStream(file).use{stream->
                val len=stream.channel.size();require(len in 4..128L*1024*1024)
                FreshJpegEnvelope.inspect(stream.channel.map(java.nio.channels.FileChannel.MapMode.READ_ONLY,0,len),cancelled)
            }?:return Outcome.Refused("final-envelope",file)
            require(after.width==before.width&&after.height==before.height&&
                after.codingSha==before.codingSha&&after.nonExifMetadataSha==before.nonExifMetadataSha&&
                after.bytes.toLong()==file.length())
            val proof=FreshPairStage.Proof(timestamp,width,height,
                when(rotation){0->1;90->6;180->3;else->8},file.length(),
                FreshPairStage.digest(file,file.length(),cancelled))
            Outcome.Complete(file,proof)
        }catch(e:Exception){Outcome.Refused(e.javaClass.simpleName,part)}
    }
}
