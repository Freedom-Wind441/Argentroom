// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.camera

import android.content.Context
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.*
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import com.argentroom.app.ProcessDispatchers
import com.argentroom.app.R
import com.argentroom.app.diagnostics.Diag
import com.argentroom.app.export.EXPORT_BRAND
import com.argentroom.app.export.ExportCache
import com.argentroom.app.silverphase.SpDesign
import com.argentroom.app.silverphase.SpStyle
import com.argentroom.app.silverphase.spPressable
import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.security.MessageDigest
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

internal data class CameraOriginalEntry(
    val uri: Uri, val name: String, val raw: Boolean, val bytes: Long, val shutter: String, val modifiedMs: Long,
)
internal data class CameraArchive(val originals: List<CameraOriginalEntry>, val bytes: Long, val freeBytes: Long)

internal object CameraOriginalArchive {
    /** Private folder only, no MediaStore enumeration or image decoding. Both
     * same-shutter DNG and JPEG fallback are visible as separate real sources. */
    fun list(context: Context): CameraArchive {
        val app = context.applicationContext
        val originals = SpCameraCaptureFiles.retainedOriginals(SpCameraStorage.directory(app), EXPORT_BRAND)
            .mapNotNull { file ->
                runCatching {
                    val uri = SpCameraStorage.uriFor(app, file)
                    if (!SpCameraStorage.isRetainedOriginal(app, uri)) return@runCatching null
                    CameraOriginalEntry(uri, file.name, SpCameraStorage.isDng(app, uri), file.length(),
                        SpCameraStorage.shutterDate(app, uri).orEmpty(),file.lastModified())
                }.getOrNull()
            }
            .sortedWith(compareByDescending<CameraOriginalEntry> { it.name.substringBeforeLast('.') }.thenByDescending { it.raw })
        return CameraArchive(originals, originals.sumOf { it.bytes }, app.filesDir.usableSpace)
    }

    /**
     * ACTION_CREATE_DOCUMENT creates a user-authorized new destination. Stream
     * the untouched sensor file (including its original metadata), never into
     * a managed full-file ByteArray. Close and verify the exact copied bytes.
     * No local negative or recipe can be deleted by this operation.
     */
    fun copyToNewDocument(context: Context, original: Uri, destination: Uri) {
        val app = context.applicationContext
        require(destination.scheme == "content" && !SpCameraStorage.isCapture(app, destination))
        require(SpCameraStorage.isRetainedOriginal(app, original) && destination != original)
        val file = File(SpCameraStorage.directory(app), checkNotNull(original.lastPathSegment))
        val size = file.length()
        check(size > 0)
        val resolver = app.contentResolver
        // Documents providers may be unusual: never automatically remove a
        // user-selected destination on error. A failed verification is shown
        // explicitly and the private original remains available to retry.
        run {
            val digest = MessageDigest.getInstance("SHA-256")
            var remaining = size
            file.inputStream().use { src ->
                val output = resolver.openOutputStream(destination, "rwt")
                    ?: throw IOException("cannot open new original-copy document")
                output.use { dst ->
                    val buffer = ByteArray(64 * 1024)
                    while (remaining > 0L) {
                        val n = src.read(buffer, 0, minOf(remaining, buffer.size.toLong()).toInt())
                        if (n <= 0) throw IOException("original copy ended early")
                        dst.write(buffer, 0, n)
                        digest.update(buffer, 0, n)
                        remaining -= n
                    }
                    check(src.read() == -1)
                    dst.flush()
                    if (dst is FileOutputStream && runCatching {
                        android.system.OsConstants.S_ISREG(android.system.Os.fstat(dst.fd).st_mode)
                    }.getOrDefault(false)) dst.fd.sync()
                }
            }
            val hash = ExportCache.hex(digest.digest())
            val verified = resolver.openInputStream(destination)?.use { cameraPayloadSha256(it, size) { true } }
            if (verified != hash || file.length() != size) throw IOException("original copy failed verification")
        }
    }
}

@Composable
internal fun CameraOriginalArchiveDialog(onClose: () -> Unit, onOpenInEditor: (Uri) -> Unit,
    onOpenRoll: ((Uri,List<CameraOriginalEntry>) -> Unit)? = null) {
    val app = LocalContext.current.applicationContext
    val worker = rememberCoroutineScope()
    val archive by produceState<CameraArchive?>(null, app) {
        value = withContext(ProcessDispatchers.io) { CameraOriginalArchive.list(app) }
    }
    var pendingCopy by rememberSaveable { mutableStateOf<String?>(null) }
    var format by rememberSaveable { mutableStateOf("ALL") }
    var copying by remember { mutableStateOf(false) }
    var status by remember { mutableStateOf<Int?>(null) }
    val save = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/octet-stream")) { target ->
        val source = pendingCopy?.let(Uri::parse)
        pendingCopy = null
        if (target != null && source != null) {
            copying = true; status = null
            worker.launch {
                try {
                    withContext(ProcessDispatchers.io) {
                        CameraOriginalArchive.copyToNewDocument(app, source, target)
                    }
                    status = R.string.camera_archive_copy_done
                } catch (failure: Exception) {
                    Diag.w("camera original copy failed: ${failure.javaClass.simpleName}")
                    status = R.string.camera_archive_copy_failed
                } finally { copying = false }
            }
        }
    }
    Dialog(onDismissRequest = { if (!copying) onClose() }, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Column(
            Modifier.padding(14.dp).widthIn(max = 520.dp).fillMaxWidth()
                .heightIn(max = 620.dp).clip(RoundedCornerShape(24.dp)).background(SpStyle.canvas).padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            Text(stringResource(R.string.camera_archive_title), style = SpDesign.panelTitle, color = SpStyle.primary)
            val known = archive
            if (known != null) {
                Text(stringResource(R.string.camera_archive_size, known.originals.size,
                    android.text.format.Formatter.formatFileSize(app, known.bytes),
                    android.text.format.Formatter.formatFileSize(app, known.freeBytes)),
                    style = SpDesign.label, color = SpStyle.accent)
                Text(stringResource(R.string.camera_archive_privacy), style = SpDesign.help, color = SpStyle.secondaryText)
                val shown=remember(known,format) { known.originals.filter {
                    format == "ALL" || (format == "RAW") == it.raw
                } }
                if(known.originals.isNotEmpty()) Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    for((kind,label) in listOf("ALL" to R.string.camera_archive_all,"RAW" to R.string.camera_archive_raw,"JPEG" to R.string.camera_archive_jpeg)) {
                        ArchiveAction(label,!copying,Modifier.weight(1f),selected=kind==format) { format=kind }
                    }
                }
                if (shown.isEmpty()) {
                    Text(stringResource(R.string.camera_archive_empty), style = SpDesign.label, color = SpStyle.secondaryText)
                } else LazyColumn(
                    Modifier.weight(1f, fill = false).fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    items(shown, key = { it.uri.toString() }) { original ->
                        Column(Modifier.fillMaxWidth().clip(RoundedCornerShape(14.dp))
                            .background(SpStyle.well).padding(10.dp),
                            verticalArrangement = Arrangement.spacedBy(4.dp)) {
                            Row(verticalAlignment = Alignment.CenterVertically) {
                                Text(if (original.raw) "RAW" else "JPEG", style = SpDesign.label,
                                    color = if (original.raw) SpStyle.accent else SpStyle.primary)
                                Spacer(Modifier.width(8.dp))
                                Text(original.shutter, Modifier.weight(1f), style = SpDesign.label,
                                    color = SpStyle.primary, maxLines = 1, overflow = TextOverflow.Ellipsis)
                                Text(android.text.format.Formatter.formatFileSize(app, original.bytes),
                                    style = SpDesign.caption, color = SpStyle.secondaryText)
                            }
                            Text(original.name, style = SpDesign.caption, color = SpStyle.secondaryText,
                                maxLines = 1, overflow = TextOverflow.Ellipsis)
                            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                ArchiveAction(R.string.camera_proof_edit, !copying, Modifier.weight(1f)) {
                                    if(onOpenRoll!=null) onOpenRoll(original.uri,shown) else onOpenInEditor(original.uri)
                                }
                                ArchiveAction(R.string.camera_archive_copy, !copying && pendingCopy == null, Modifier.weight(1f)) {
                                    pendingCopy = original.uri.toString()
                                    runCatching { save.launch(original.name) }.onFailure {
                                        pendingCopy = null; status = R.string.camera_archive_copy_failed
                                    }
                                }
                            }
                        }
                    }
                }
            } else Text(stringResource(R.string.editor_loading), style = SpDesign.label, color = SpStyle.secondaryText)
            if (copying) Text(stringResource(R.string.camera_archive_copying), style = SpDesign.label, color = SpStyle.accent)
            status?.let { Text(stringResource(it), style = SpDesign.label, color = SpStyle.primary) }
            ArchiveAction(R.string.spcam_back, !copying, Modifier.fillMaxWidth(), onClick=onClose)
        }
    }
}

@Composable
private fun ArchiveAction(label: Int, enabled: Boolean, modifier: Modifier, selected: Boolean = false, onClick: () -> Unit) {
    Box(modifier.heightIn(min = SpDesign.hitSize).clip(RoundedCornerShape(12.dp))
        .background(if(selected) SpStyle.accent else SpStyle.ink.copy(alpha = .5f)).spPressable(enabled = enabled, onClick = onClick)
        .then(if(selected) Modifier.semantics { this.selected=true } else Modifier)
        .padding(7.dp), contentAlignment = Alignment.Center) {
        val tint=if(selected) SpStyle.ink else SpStyle.primary
        Text(stringResource(label), style = SpDesign.label, color = tint.copy(alpha = if (enabled) 1f else .45f))
    }
}
