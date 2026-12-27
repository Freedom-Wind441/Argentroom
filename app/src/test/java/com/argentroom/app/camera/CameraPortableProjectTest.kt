// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera

import android.graphics.Bitmap
import android.net.Uri
import androidx.core.content.FileProvider
import androidx.exifinterface.media.ExifInterface
import com.argentroom.app.editor.prepareIncomingImage
import com.argentroom.app.export.ExportCache
import com.argentroom.app.look.ParamsState
import com.argentroom.app.look.Presets
import com.argentroom.app.look.Recipes
import com.argentroom.app.source.SharedSourceCopies
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.io.File
import java.nio.ByteBuffer
import java.security.MessageDigest
import org.junit.Assert.*
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.RuntimeEnvironment
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

@RunWith(RobolectricTestRunner::class)
@Config(sdk=[35])
@GraphicsMode(GraphicsMode.Mode.NATIVE)
class CameraPortableProjectTest {
    private val app get()=RuntimeEnvironment.getApplication()
    @Before fun providers()=bindCameraTestProviders(app)

    private fun digest(bytes:ByteArray)=ExportCache.hex(MessageDigest.getInstance("SHA-256").digest(bytes))
    private fun file(uri:Uri)=File(SpCameraStorage.directory(app),checkNotNull(uri.lastPathSegment))
    private fun destination(name:String="saved.argentroom"):Pair<File,Uri> {
        val f=File(app.filesDir,"shared-sources/$name").apply { parentFile!!.mkdirs(); createNewFile() }
        return f to FileProvider.getUriForFile(app,SharedSourceCopies.authority(app),f)
    }
    // Storage contract fixture, not an image-decoder accuracy test.
    private fun raw():Uri {
        val shot=SpCameraStorage.newCapture(app,1720000000000L)
        val bytes=ByteArray(131072) { (it%251).toByte() }
        byteArrayOf(73,73,42,0).copyInto(bytes)
        shot.dng.writeBytes(bytes)
        return SpCameraStorage.uriFor(app,shot.retainDngOnly())
    }
    private fun jpeg():Uri {
        val shot=SpCameraStorage.newCapture(app,1720000000100L)
        val bitmap=Bitmap.createBitmap(19,31,Bitmap.Config.ARGB_8888)
        bitmap.eraseColor(0xff327ba3.toInt())
        try { shot.jpeg.outputStream().use { assertTrue(bitmap.compress(Bitmap.CompressFormat.JPEG,95,it)) } }
        finally { bitmap.recycle() }
        ExifInterface(shot.jpeg).apply {
            setAttribute(ExifInterface.TAG_ORIENTATION,ExifInterface.ORIENTATION_ROTATE_90.toString())
            saveAttributes()
        }
        return SpCameraStorage.uriFor(app,checkNotNull(shot.retainCompleted(false)))
    }
    private fun params(ev:Float)=Presets.toJsonString(ParamsState().apply {
        filmProfile="cinestill_800t"; crop=true; cropCenter=.4f to .6f; cropSize=.32f to .41f
        exposureCompensationEv=ev; rawTemperature=3430f; creativeWbTint=7f; straightenDegrees=2.5f
    })

    @Test fun retainedDngOriginalAndExactCurrentRecipeRoundTripAndDistinctReimport() {
        val source=raw(); val original=file(source).readBytes(); val sourceKey=checkNotNull(Recipes.keyFor(source))
        val saved=params(.6f)
        assertTrue(Recipes.saveJson(app,sourceKey,saved,file(source).name,270))
        SpCaptureShotExif.restorePortable(SpCameraStorage.directory(app),file(source),
            mapOf(ExifInterface.TAG_MAKE to "Camera Lab",ExifInterface.TAG_FOCAL_LENGTH to "65/10"))
        val (pack,uri)=destination()
        assertEquals(CameraProjectCodec.RecipeState.EDITED,CameraPortableProject.export(app,source,uri))
        val packageHash=digest(pack.readBytes())
        val imported=CameraPortableProject.restore(app,uri)
        assertNotEquals(source,imported)
        assertArrayEquals(original,file(imported).readBytes())
        val prepared=prepareIncomingImage(app,imported,false){true}
        assertFalse(prepared.copied)
        assertEquals(imported,prepared.source)
        val newKey=checkNotNull(Recipes.keyFor(imported))
        val restored=checkNotNull(Recipes.peek(app,newKey))
        assertEquals(270,restored.manualRotationDeg)
        val live=ParamsState()
        assertTrue(Recipes.load(app,newKey,live))
        assertEquals(saved,Presets.toJsonString(live))
        assertEquals("65/10",SpCaptureShotExif.resolve(app,imported,emptyMap())[ExifInterface.TAG_FOCAL_LENGTH])
        assertEquals(SpCameraStorage.shutterDate(app,source),SpCameraStorage.shutterDate(app,imported))
        assertNull(CameraPrintLedger(app).latestPublishedForOriginal(imported))
        // Later editing must win over the archive's immutable recovery snapshot.
        assertTrue(Recipes.saveJson(app,newKey,params(1.25f),file(imported).name,90))
        assertTrue(CameraPortableProject.restoreMissing(app,imported))
        assertEquals(90,Recipes.peek(app,newKey)?.manualRotationDeg)
        val again=CameraPortableProject.restore(app,uri)
        assertNotEquals(imported,again)
        assertEquals(270,Recipes.peek(app,Recipes.keyFor(again))?.manualRotationDeg)
        assertEquals(90,Recipes.peek(app,newKey)?.manualRotationDeg)
        assertArrayEquals(original,file(source).readBytes())
        assertEquals(packageHash,digest(pack.readBytes()))
    }

    @Test fun sourceOnlyAndResetHaveDifferentDurableStateAndKeepJpegExif() {
        val source=jpeg(); val bytes=file(source).readBytes(); val key=checkNotNull(Recipes.keyFor(source))
        val (_,uri)=destination()
        assertEquals(CameraProjectCodec.RecipeState.ORIGINAL_ONLY,CameraPortableProject.export(app,source,uri))
        val restored=CameraPortableProject.restore(app,uri)
        assertFalse(Recipes.exists(app,Recipes.keyFor(restored)))
        assertFalse(Recipes.wasCleared(app,checkNotNull(Recipes.keyFor(restored))))
        assertArrayEquals(bytes,file(restored).readBytes())
        assertEquals(6,ExifInterface(file(restored)).getAttributeInt(ExifInterface.TAG_ORIENTATION,-1))
        Recipes.delete(app,key)
        assertEquals(CameraProjectCodec.RecipeState.RESET,CameraPortableProject.export(app,source,uri))
        val reset=CameraPortableProject.restore(app,uri)
        assertTrue(Recipes.wasCleared(app,checkNotNull(Recipes.keyFor(reset))))
        assertFalse(Recipes.exists(app,Recipes.keyFor(reset)))
        assertArrayEquals(bytes,file(reset).readBytes())
    }

    @Test fun processInterruptionAfterVisibilityRecoversMissingEditWithoutRepublishing() {
        val source=raw(); val key=checkNotNull(Recipes.keyFor(source))
        Recipes.saveJson(app,key,params(.8f),file(source).name,180)
        val (_,dest)=destination()
        CameraPortableProject.export(app,source,dest)
        val existing=CameraOriginalArchive.list(app).originals.map{it.uri}.toSet()
        // Cut precisely after the no-replace link but before Recipes.saveJson.
        assertTrue(runCatching { CameraPortableProject.restore(app,dest,afterPublish={error("interruption")}) }.isFailure)
        val imported=CameraOriginalArchive.list(app).originals.map{it.uri}.toSet().minus(existing).single()
        assertFalse(Recipes.exists(app,Recipes.keyFor(imported)))
        assertArrayEquals(file(source).readBytes(),file(imported).readBytes())
        val opened=prepareIncomingImage(app,imported,false){true}
        assertEquals(imported,opened.source)
        assertEquals(180,Recipes.peek(app,Recipes.keyFor(imported))?.manualRotationDeg)
        Recipes.delete(app,Recipes.keyFor(imported))
        assertTrue(CameraPortableProject.restoreMissing(app,imported))
        assertFalse(Recipes.exists(app,Recipes.keyFor(imported)))
        assertNull(CameraPrintLedger(app).latestPublishedForOriginal(imported))
    }

    @Test fun corruptTruncatedTrailingAndCancelledPackagesNeverPublishASource() {
        val source=raw(); val (pack,uri)=destination()
        Recipes.saveJson(app,checkNotNull(Recipes.keyFor(source)),params(.25f),file(source).name)
        CameraPortableProject.export(app,source,uri)
        val correct=pack.readBytes()
        val archived=CameraOriginalArchive.list(app).originals.map{it.uri}.toSet()
        val changed=correct.copyOf().apply { this[size-100]=(this[size-100].toInt() xor 1).toByte() }
        for(bad in listOf(correct.copyOf(correct.size-1),changed,correct+1.toByte(),correct.copyOf(11))) {
            pack.writeBytes(bad)
            assertTrue(runCatching { CameraPortableProject.restore(app,uri) }.isFailure)
            assertEquals(archived,CameraOriginalArchive.list(app).originals.map{it.uri}.toSet())
        }
        // Cancel during transfer, not merely before opening the provider.
        pack.writeBytes(correct); var polls=0
        assertTrue(runCatching { CameraPortableProject.restore(app,uri,isCurrent={++polls<3}) }.isFailure)
        assertEquals(archived,CameraOriginalArchive.list(app).originals.map{it.uri}.toSet())
        assertTrue(File(SpCameraStorage.directory(app),"portable-import").listFiles().orEmpty().isEmpty())
    }

    @Test fun manifestBoundsAndExactFramingRejectBeforeAllocatingOriginalOutput() {
        val bytes=byteArrayOf(73,73,42,0,5,6,7)
        val m=CameraProjectCodec.Manifest("Argentroom_20260102_030405_006.dng",bytes.size.toLong(),digest(bytes),
            CameraProjectCodec.Edit(CameraProjectCodec.RecipeState.EDITED,params(.4f)),emptyMap())
        val out=ByteArrayOutputStream()
        val sha=CameraProjectCodec.write(out,m,ByteArrayInputStream(bytes)){true}
        val data=out.toByteArray()
        assertEquals(sha,CameraProjectCodec.read(ByteArrayInputStream(data),{CameraProjectCodec.discardOutput()}){true}.containerSha)
        fun malicious(text:String):ByteArray {
            val header=text.toByteArray()
            return data.copyOfRange(0,8)+ByteBuffer.allocate(4).putInt(header.size).array()+header+bytes+ByteArray(32)
        }
        val text=CameraProjectCodec.encode(m).toString(Charsets.UTF_8)
        val variants=listOf(
            malicious(text.replace(m.name,"../"+m.name)),malicious(text.replace("\"version\":1","\"version\":2")),
            malicious(text.replace("\"sourceBytes\":7","\"sourceBytes\":536870913")),
            malicious(text.replace("\"sourceBytes\":7","\"sourceBytes\":7.5")),
            data.copyOfRange(0,8)+ByteBuffer.allocate(4).putInt(Int.MAX_VALUE).array(),
        )
        for(bad in variants) {
            var allocated=false
            assertTrue(runCatching { CameraProjectCodec.read(ByteArrayInputStream(bad),{
                allocated=true;CameraProjectCodec.discardOutput()
            }){true} }.isFailure)
            assertFalse(allocated)
        }
    }

    @Test fun cameraProviderCanReadButCannotTruncateOrDeleteAnyOriginal() {
        val original=raw();val bytes=file(original).readBytes()
        assertArrayEquals(bytes,app.contentResolver.openInputStream(original)!!.use{it.readBytes()})
        assertTrue(runCatching { app.contentResolver.openFileDescriptor(original,"rwt")?.close() }.isFailure)
        assertTrue(runCatching { app.contentResolver.delete(original,null,null) }.isFailure)
        assertArrayEquals(bytes,file(original).readBytes())
    }
    /** CI supplies a pinned real CC0 camera DNG, not a generated TIFF header.
     * The artifact is the actual Android export path's output; other platforms
     * consume these bytes, not a locally reconstructed imitation. */
    @Test fun actualAndroidPortableArtifactFromLicensedCameraDng() {
        val input=System.getenv("ARGENTROOM_PROJECT_DNG")
        val result=System.getenv("ARGENTROOM_PROJECT_PROOF")
        org.junit.Assume.assumeTrue("external licensed proof not supplied",input!=null&&result!=null)
        val fixture=File(checkNotNull(input))
        val expect="50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6"
        fun fileDigest(f:File)=f.inputStream().use { checkNotNull(cameraPayloadSha256(it,f.length()) {true}) }
        assertEquals(expect,fileDigest(fixture))
        val capture=SpCameraStorage.newCapture(app,1720000123456L)
        fixture.inputStream().use { i -> capture.dng.outputStream().use { o -> i.copyTo(o,65536) } }
        val source=SpCameraStorage.uriFor(app,capture.retainDngOnly())
        val state=ParamsState().apply {
            filmProfile="kodak_portra_400"; printProfile="kodak_2383"
            exposureCompensationEv=.5f; cameraToneShadows=25f; cameraToneHighlights=-15f
            grainActive=false; halHalationAmount=.75f; halationHeadroomEv=3f
            rawWhiteBalance=com.argentroom.libraw.WhiteBalance.CUSTOM
            rawTemperature=4200f;rawTint=1.15f
        }
        val saved=Presets.toJsonString(state)
        assertTrue(Recipes.saveJson(app,checkNotNull(Recipes.keyFor(source)),saved,file(source).name,0))
        val (packageFile,uri)=destination("actual-android-cc0.argentroom")
        assertEquals(CameraProjectCodec.RecipeState.EDITED,CameraPortableProject.export(app,source,uri))
        val restored=CameraPortableProject.restore(app,uri)
        val loaded=ParamsState()
        assertTrue(Recipes.load(app,Recipes.keyFor(restored),loaded))
        assertEquals(saved,Presets.toJsonString(loaded))
        assertEquals(expect,fileDigest(file(restored)))
        val out=File(checkNotNull(result)).apply {mkdirs()}
        val project=File(out,"android-actual-cc0.argentroom")
        packageFile.copyTo(project,overwrite=false)
        assertEquals(fileDigest(packageFile),fileDigest(project))
        File(out,"android-project-evidence.json").writeText(org.json.JSONObject()
            .put("sourceLicence","CC0-1.0").put("sourceSha256",expect)
            .put("sourceBytes",fixture.length()).put("packageSha256",fileDigest(project))
            .put("packageBytes",project.length()).put("savedRecipe",Presets.parseImportJson(saved))
            .put("manualRotationDeg",0).toString(2))
        assertEquals(expect,fileDigest(fixture))
    }

}
