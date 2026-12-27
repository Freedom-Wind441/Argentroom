// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.engine

import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.ColorSpace
import android.os.Build
import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import java.nio.ByteOrder

/** Actual on-device NDK Bitmap locking, source JPEG bytes and Float output
 * contract. On API<30 product code deliberately keeps the old path.
 */
internal object OpaqueOrientationInstrumentationChecks{
    fun run(){
        if(Build.VERSION.SDK_INT<30)return
        val w=37;val h=29
        for(name in arrayOf(ColorSpace.Named.SRGB,ColorSpace.Named.DISPLAY_P3)){
            val cs=ColorSpace.get(name)
            val source=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888,false,cs)
            var bitmap:Bitmap?=null
            try{
                val storage=ByteBuffer.allocate(source.byteCount).order(ByteOrder.nativeOrder())
                for(y in 0 until h)for(x in 0 until w)
                    storage.putInt((0xff shl 24) or ((x*17+y*9 and 255) shl 16) or
                        ((x*11+y*21 and 255) shl 8) or (x*3+y*5 and 255))
                storage.rewind();source.copyPixelsFromBuffer(storage)
                val jpeg=ByteArrayOutputStream().use{
                    check(source.compress(Bitmap.CompressFormat.JPEG,100,it));it.toByteArray()
                }
                val options=BitmapFactory.Options().apply{
                    inPreferredConfig=Bitmap.Config.ARGB_8888;inPreferredColorSpace=cs
                }
                val actual=checkNotNull(BitmapFactory.decodeByteArray(jpeg,0,jpeg.size,options))
                bitmap=actual
                check(!actual.hasAlpha()&&actual.width==w&&actual.height==h)
                if(name==ColorSpace.Named.DISPLAY_P3)check(actual.colorSpace?.isWideGamut == true)
                val m=if(name==ColorSpace.Named.SRGB)floatArrayOf(.5290825f,.3303437f,.1405738f,
                    .0982640f,.8734031f,.0283329f,.0167029f,.1176946f,.8656026f)
                else floatArrayOf(.645f,.2139f,.1411f,.097f,.8858f,.0172f,-.0013f,.0507f,.9506f)
                val terms=FloatArray(3*256*3){i->
                    val v=(i/3%256)/255f
                    val lin=if(v<=.04045f)v/12.92f else Math.pow((v+.055)/1.055,2.4).toFloat()
                    m[(i%3)*3+i/(3*256)]*lin
                }
                val input=ByteBuffer.allocateDirect(w*h*12).order(ByteOrder.nativeOrder())
                check(SpektraEngine.unpackSrgbBand(actual,input,w,h,0,h,terms)){"real legacy NDK path rejected $name"}
                val inputWords=input.asIntBuffer()
                val output=ByteBuffer.allocateDirect(w*h*12).order(ByteOrder.nativeOrder())
                val outputWords=output.asIntBuffer()
                for(degrees in intArrayOf(0,90,180,270))for(flip in booleanArrayOf(false,true)){
                    for(y in 0 until h step 7){
                        check(SpektraEngine.unpackOrientedSrgbBand(actual,output,w,h,y,minOf(7,h-y),terms,degrees,flip)){
                            "real NDK fused path rejected $name $degrees $flip"
                        }
                    }
                    val rotatedWidth=if(degrees==90||degrees==270)h else w
                    val rotatedHeight=if(degrees==90||degrees==270)w else h
                    for(y in 0 until rotatedHeight)for(x in 0 until rotatedWidth){
                        var sx=when(degrees){90->y;180->w-1-x;270->w-1-y;else->x}
                        val sy=when(degrees){90->h-1-x;180->h-1-y;270->x;else->y}
                        if(flip)sx=w-1-sx
                        for(c in 0..2)check(outputWords.get((y*rotatedWidth+x)*3+c)==inputWords.get((sy*w+sx)*3+c)){
                            "different actual native FP32 word"
                        }
                    }
                }
                check(!SpektraEngine.unpackOrientedSrgbBand(actual,output,w,h,0,h,terms,45,false))
                val truncated=ByteBuffer.allocateDirect(w*h*12-4).order(ByteOrder.nativeOrder())
                check(!SpektraEngine.unpackOrientedSrgbBand(actual,truncated,w,h,0,h,terms,90,false))
            }finally{bitmap?.recycle();source.recycle()}
        }
        val alpha=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888,true)
        try{
            val output=ByteBuffer.allocateDirect(w*h*12).order(ByteOrder.nativeOrder())
            check(!SpektraEngine.unpackOrientedSrgbBand(alpha,output,w,h,0,h,FloatArray(2304),90,true))
        }finally{alpha.recycle()}
    }
}
