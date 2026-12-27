/* Argentroom — a local camera roll finder, only built when explicitly opened. GPL-3.0-or-later. */
package com.argentroom.app.camera

import android.content.Context
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.key
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalFocusManager
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import com.argentroom.app.R
import com.argentroom.app.ProcessDispatchers
import com.argentroom.app.look.LcPreset
import com.argentroom.app.look.StockCatalog
import com.argentroom.app.silverphase.LC_ART
import com.argentroom.app.silverphase.SpChromeButton
import com.argentroom.app.silverphase.SpCover
import com.argentroom.app.silverphase.SpGlyph
import com.argentroom.app.silverphase.SpStock
import com.argentroom.app.silverphase.SpStockSearch
import com.argentroom.app.silverphase.StockNoteButton
import com.argentroom.app.silverphase.StockNoteDialog
import com.argentroom.app.silverphase.spPressable
import kotlinx.coroutines.withContext

internal data class IndexedCameraRoll(val stock: SpStock, val search: SpStockSearch)

/** Same local metadata and normalized query vocabulary as the editor; no engine or camera reads. */
internal fun indexCameraRolls(ctx: Context, stocks: List<SpStock>): List<IndexedCameraRoll> {
    val catalog = StockCatalog.stocks(ctx)
    return stocks.map { stock ->
        val entry = catalog[stock.id]
        IndexedCameraRoll(stock, SpStockSearch(stock.id, stock.name, stock.speedLabel,
            stock.isPaper, stock.isPositive, stock.isMonochrome, entry?.balance,
            printFilm = entry?.kind == "print_film", motion = entry?.groupId == "motion_picture_negative"))
    }
}

internal fun matchesCameraLook(tokens: List<String>): Boolean {
    // Preset is not an emulsion, only explicit look-related terms match.
    val aliases = listOf("lc", "lcstandard", "leica", "leicalook", "徕卡", "莱卡", "仿色", "预设", "preset")
    return tokens.all { it.isNotEmpty() && aliases.any { alias -> it in alias } }
}

@Composable
internal fun CameraRollSearchDialog(stocks: List<SpStock>, selectedId: String, offerLook: Boolean,
    onDismiss: () -> Unit, onPick: (SpStock) -> Unit, onLook: (() -> Unit)?) {
    val colors = MaterialTheme.colorScheme
    val context = LocalContext.current.applicationContext
    val index by produceState<List<IndexedCameraRoll>?>(null, context, stocks) {
        // No catalogue I/O or normalization on the camera's frame-critical path.
        value = withContext(ProcessDispatchers.io) { indexCameraRolls(context, stocks) }
    }
    var query by rememberSaveable { mutableStateOf("") }
    var noteId by rememberSaveable { mutableStateOf<String?>(null) }
    val words = remember(query) { SpStockSearch.tokens(query) }
    val matches = remember(index, words) {
        if (words.isEmpty()) emptyList() else index.orEmpty().filter { it.search.matches(words) }.map { it.stock }
    }
    val showLook = words.isNotEmpty() && offerLook && onLook != null && matchesCameraLook(words)
    noteId?.let { id -> stocks.firstOrNull { it.id == id }?.let { StockNoteDialog(it) { noteId = null } } }
    Dialog(onDismissRequest = onDismiss) {
        val focusManager = LocalFocusManager.current
        Surface(shape = RoundedCornerShape(26.dp), color = colors.surfaceContainerHigh,
            modifier = Modifier.fillMaxWidth().heightIn(max = (LocalConfiguration.current.screenHeightDp.dp * .85f).coerceAtLeast(180.dp))) {
            Column(Modifier.fillMaxWidth().imePadding().padding(horizontal=16.dp,vertical=12.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Row(Modifier.fillMaxWidth(), verticalAlignment=Alignment.CenterVertically) {
                    Text(stringResource(R.string.camera_roll_search_title), Modifier.weight(1f),
                        style=MaterialTheme.typography.titleLarge)
                    SpChromeButton(stringResource(R.string.editor_cancel), SpGlyph.CLOSE, onClick=onDismiss)
                }
                OutlinedTextField(query,{ query=it.take(120) },
                    modifier=Modifier.fillMaxWidth().testTag("camera.roll.query"),
                    label={ Text(stringResource(R.string.camera_roll_search_hint)) },
                    singleLine=true,
                    trailingIcon={
                        if(query.isNotEmpty()) SpChromeButton(stringResource(R.string.sp_clear_search),SpGlyph.CLOSE) { query="" }
                    })
                val resultCount = matches.size + if (showLook) 1 else 0
                if (query.isBlank()) {
                    // The regular drawer already browses all rolls. Do not mount a large
                    // lazy result list or start dozens of cover requests for blank search.
                    Text(stringResource(R.string.camera_roll_search_empty),style=MaterialTheme.typography.bodyMedium,
                        color=colors.onSurfaceVariant,modifier=Modifier.padding(vertical=10.dp))
                } else if (index == null) {
                    // Local initialization should be brief. A static status avoids
                    // spinning forever if I/O is delayed and keeps the field usable.
                    Text(stringResource(R.string.camera_roll_search_loading),style=MaterialTheme.typography.bodyMedium,
                        color=colors.onSurfaceVariant,modifier=Modifier.padding(vertical=10.dp))
                } else {
                    Text(stringResource(R.string.studio_shown_count,resultCount),
                        style=MaterialTheme.typography.labelMedium,color=colors.onSurfaceVariant)
                    if (resultCount == 0) {
                        Text(stringResource(R.string.sp_no_materials_match), style=MaterialTheme.typography.bodyMedium,
                            modifier=Modifier.padding(vertical=12.dp))
                    } else key(words) {
                      // Re-key only when the normalized query changes. The new results
                      // start at the top without a scroll coroutine waiting on an unmounted list.
                      LazyColumn(modifier=Modifier.fillMaxWidth().weight(1f,fill=false),
                        verticalArrangement=Arrangement.spacedBy(3.dp)) {
                        if (showLook) item(key=LcPreset.CARD) {
                            CameraSearchResult(stringResource(R.string.camera_drive_lc), stringResource(R.string.lab_lc_recipe),
                                LC_ART, selectedId==LcPreset.CARD,"camera.roll.${LcPreset.CARD}", onPick={
                                    focusManager.clearFocus(); if(selectedId != LcPreset.CARD) onLook?.invoke(); onDismiss()
                                })
                        }
                        items(matches,key={it.id}) { stock ->
                            Row(verticalAlignment=Alignment.CenterVertically) {
                                CameraSearchResult(stock.name, stock.subtitle, stock.coverAsset,
                                    stock.id==selectedId,"camera.roll.${stock.id}", Modifier.weight(1f), onPick={
                                        focusManager.clearFocus(); if(selectedId != stock.id) onPick(stock); onDismiss()
                                    })
                                StockNoteButton(stock) { noteId=stock.id }
                            }
                        }
                      }
                    }
                }
                // Stay in the camera: no render, selection, or shutter action until a result is tapped.
                Text(stringResource(R.string.camera_roll_search_note),style=MaterialTheme.typography.labelSmall,color=colors.onSurfaceVariant)
            }
        }
        // Open the keyboard only through an explicit tap in search; focus enables IME
        // interaction without accidentally covering the finder while browsing rolls.
    }
}

@Composable
private fun CameraSearchResult(name: String, detail: String, cover: String, active: Boolean,
    tag: String, modifier: Modifier = Modifier, onPick: () -> Unit) {
    val colors=MaterialTheme.colorScheme
    Surface(color=if(active)colors.secondaryContainer else colors.surface,
        shape=RoundedCornerShape(12.dp), modifier=modifier) {
        Row(Modifier.fillMaxWidth().heightIn(min=64.dp)
            .spPressable(role=Role.RadioButton, onClick=onPick)
            .semantics{selected=active}.testTag(tag).padding(8.dp),
            verticalAlignment=Alignment.CenterVertically,horizontalArrangement=Arrangement.spacedBy(8.dp)) {
            SpCover(cover, SpGlyph.FILM,Modifier.width(64.dp).height(36.dp).clip(RoundedCornerShape(4.dp)),
                reqWidth=64.dp)
            Column(Modifier.weight(1f),verticalArrangement=Arrangement.spacedBy(2.dp)) {
                Text(name,style=MaterialTheme.typography.bodyMedium,color=if(active)colors.onSecondaryContainer else colors.onSurface)
                Text(detail,style=MaterialTheme.typography.bodySmall,color=if(active)colors.onSecondaryContainer else colors.onSurfaceVariant)
            }
        }
    }
}
