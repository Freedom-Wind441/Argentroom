// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app

import android.graphics.Bitmap
import android.graphics.ColorSpace
import android.graphics.Gainmap
import android.net.Uri
import com.argentroom.app.render.*
import com.argentroom.engine.LinearImage
import com.argentroom.engine.SpektraParams
import com.argentroom.libraw.WhiteBalance
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.security.MessageDigest
import org.junit.Assert.*
import org.junit.Assume.assumeTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

@RunWith(RobolectricTestRunner::class)
@Config(sdk=[35])
@GraphicsMode(GraphicsMode.Mode.NATIVE)
class JpegHdrInputEvidenceTest {
    private fun digest(f:File)=MessageDigest.getInstance("SHA-256").digest(f.readBytes())
        .joinToString(""){"%02x".format(it)}
    private fun words(img:LinearImage)=img.acquireDataLease().use{
        val floats=it.data.duplicate().order(ByteOrder.nativeOrder()).asFloatBuffer()
        FloatArray(floats.remaining()){floats.get()}
    }

    /** These are actual camera JPEG_R files, not a mocked Gainmap property.
     * The dated CC-BY 4.0 fixture is fetched by the isolated CI workflow. */
    @Test fun realPixelP3JpegCanSelectBothSourcesWithoutChangingOriginal(){
        val fixture=System.getenv("ARGENTROOM_JPEG_HDR_FIXTURES")
        assumeTrue("external licensed original fixtures not requested",fixture!=null)
        val ctx=RuntimeEnvironment.getApplication()
        for((name,sha) in listOf(
            "ultrahdr-01.jpg" to "b52c5f4b9f7c8e831ebe78c3338d6ed1b9a4d3aa4b6c30be7a1851294e094403",
            "ultrahdr-05.jpg" to "9db9e5476c9075dfcdb2ba88843c3f81ceba1b515db2ad7cef415828026ba852",
        )){
            val f=File(fixture,name)
            assertEquals(sha,digest(f))
            val a=DecodeTimings();val b=DecodeTimings()
            val hdr=decodeToLinearProPhoto(ctx,Uri.fromFile(f),512,timings=a)
            try{
                val sdr=decodeToLinearProPhoto(ctx,Uri.fromFile(f),512,timings=b,jpegBaseOnly=true)
                try{
                    assertEquals("genuine actual HDR reconstruction",JpegHdrInputEvidence.RECONSTRUCTED,a.jpegHdrEvidence)
                    assertEquals(JpegHdrInputEvidence.VERIFIED_SDR_BASE,b.jpegHdrEvidence)
                    assertTrue(a.preservedWideGamut);assertTrue(b.preservedWideGamut)
                    assertTrue(a.reconstructedHdrGainMap);assertFalse(b.reconstructedHdrGainMap)
                    assertEquals(hdr.width,sdr.width);assertEquals(hdr.height,sdr.height)
                    val hv=words(hdr);val sv=words(sdr)
                    assertTrue(hv.all{it.isFinite()}&&sv.all{it.isFinite()})
                    assertTrue("actual HDR adds meaningful headroom",hv.indices.any{sv[it]>.05f&&hv[it]>sv[it]*1.1f})
                    println("$name ${hdr.width}x${hdr.height} HDR max=${hv.max()} SDR max=${sv.max()} distinct=${hv.indices.count{hv[it].toRawBits()!=sv[it].toRawBits()}}")
                }finally{sdr.close()}
            }finally{hdr.close()}
            assertEquals("original unchanged",sha,digest(f))
        }
    }

    @Test fun ordinaryJpegNeverAdvertisesGainMapChoiceAndBothModesAgree(){
        val ctx=RuntimeEnvironment.getApplication()
        val f=File.createTempFile("ordinary-sdr",".jpg",ctx.cacheDir)
        val bitmap=Bitmap.createBitmap(31,25,Bitmap.Config.ARGB_8888,false,ColorSpace.get(ColorSpace.Named.SRGB))
        try{
            bitmap.eraseColor(0xff9d7462.toInt());assertTrue(f.outputStream().use{bitmap.compress(Bitmap.CompressFormat.JPEG,100,it)})
            val sha=digest(f);val a=DecodeTimings();val b=DecodeTimings()
            decodeToLinearProPhoto(ctx,Uri.fromFile(f),512,timings=a).use{hdr->
                decodeToLinearProPhoto(ctx,Uri.fromFile(f),512,timings=b,jpegBaseOnly=true).use{base->
                    assertArrayEquals(words(hdr),words(base),0f)
                }
            }
            assertEquals(JpegHdrInputEvidence.NO_GAIN_MAP,a.jpegHdrEvidence)
            assertEquals(JpegHdrInputEvidence.NO_GAIN_MAP,b.jpegHdrEvidence)
            assertFalse(a.jpegHdrEvidence.canChoose);assertFalse(b.jpegHdrEvidence.canChoose)
            assertEquals(sha,digest(f))
        }finally{bitmap.recycle();f.delete()}
    }

    @Test fun incompatibleTransparentBaseAndTooLargeProbeCannotPromiseHdr(){
        val srgb=ColorSpace.get(ColorSpace.Named.SRGB)
        val unsupported=Bitmap.createBitmap(30,20,Bitmap.Config.ARGB_8888,true,srgb)
        val opaque=Bitmap.createBitmap(30,20,Bitmap.Config.ARGB_8888,false,srgb)
        val gain=Bitmap.createBitmap(5,4,Bitmap.Config.ARGB_8888,false,srgb)
        try{
            gain.eraseColor(0xffdddddd.toInt())
            val gm=Gainmap(gain)
            gm.setRatioMin(1f,1f,1f);gm.setRatioMax(4f,4f,4f)
            gm.setGamma(1f,1f,1f);gm.setEpsilonSdr(0f,0f,0f);gm.setEpsilonHdr(0f,0f,0f)
            gm.displayRatioForFullHdr=4f;gm.minDisplayRatioForHdrTransition=1f
            opaque.gainmap=gm;unsupported.gainmap=gm
            assertNotNull(tryExtractGainMap(opaque))
            assertNull(tryExtractGainMap(opaque,maxScratchBytes=1))
            assertNull(tryExtractGainMap(unsupported))
            val t=DecodeTimings()
            bitmapToLinearProPhoto(unsupported,timings=t).close()
            assertEquals(JpegHdrInputEvidence.UNSUPPORTED_GAIN_MAP,t.jpegHdrEvidence)
            assertFalse(t.reconstructedHdrGainMap)
        }finally{opaque.recycle();unsupported.recycle();gain.recycle()}
    }

    @Test fun cacheEvidenceBelongsOnlyToExactSettledSourceAndSourceIntent(){
        val cache=DecodedSourceCache()
        val request=DecodedSourceCache.Request("content://sample/a","PHOTO",false,WhiteBalance.AS_SHOT,
            5500f,1f,0f,0f,"",0,512)
        val ticket=cache.beginRequest(request)
        val bytes=ByteBuffer.allocateDirect(4*5*12).order(ByteOrder.nativeOrder())
        val f=bytes.asFloatBuffer();while(f.hasRemaining())f.put(.184f)
        assertTrue(cache.publish(ticket,LinearImage(bytes,4,5),inputHdr=JpegHdrInputEvidence.RECONSTRUCTED))
        val decode=GradeCache.DecodeKey(request.uri,request.kind,request.whiteBalance,request.temperature,
            request.tint,0f,0f,"",0,512)
        val key=GradeCache.Key(SpektraParams(filmProfile="fujifilm_velvia_100",printProfile="kodak_2383"),decode)
        val before=checkNotNull(cache.acquire(ticket)).use{OriginalPreview.prepare(it,key,null)}
        try{
            assertEquals(JpegHdrInputEvidence.UNKNOWN,before.jpegHdrEvidence(request.uri,request.kind,false))
            before.markSettled(1)
            assertEquals(JpegHdrInputEvidence.RECONSTRUCTED,before.jpegHdrEvidence(request.uri,request.kind,false))
            assertEquals(JpegHdrInputEvidence.UNKNOWN,before.jpegHdrEvidence("content://sample/b","PHOTO",false))
            assertEquals(JpegHdrInputEvidence.UNKNOWN,before.jpegHdrEvidence(request.uri,request.kind,true))
            cache.beginRequest(request.copy(jpegBaseOnly=true))
            assertEquals(JpegHdrInputEvidence.UNKNOWN,before.jpegHdrEvidence(request.uri,request.kind,false))
        }finally{cache.invalidate();before.bitmap.recycle()}
    }
}
