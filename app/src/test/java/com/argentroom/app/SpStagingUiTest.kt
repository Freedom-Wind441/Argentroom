// SPDX-License-Identifier: GPL-3.0-only
package com.argentroom.app

import androidx.compose.foundation.layout.Column
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.getUnclippedBoundsInRoot
import androidx.compose.ui.test.junit4.v2.createComposeRule
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.unit.dp
import com.argentroom.app.silverphase.LocalSpReduceMotion
import com.argentroom.app.silverphase.SpLiveRows
import com.argentroom.app.silverphase.SpReveal
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** Content that is leaving is never reachable, and the list always settles on the live rows. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [35], qualifiers = "w360dp-h640dp-mdpi")
class SpStagingUiTest {
    @get:Rule(order = 0) val host = ComposeHostActivityRule()
    @get:Rule(order = 1) val compose = createComposeRule()

    @Test fun aClosingPanelLeavesTheTreeAtOnceAndReopensWithTheNewValue() {
        var value by mutableStateOf<String?>("first")
        compose.setContent {
            MaterialTheme { Column { SpReveal(value) { Text(it) }; Text("after") } }
        }
        compose.onNodeWithText("first").assertIsDisplayed()
        val open = compose.onNodeWithText("after").getUnclippedBoundsInRoot().top
        compose.mainClock.autoAdvance = false
        compose.runOnUiThread { value = null; Snapshot.sendApplyNotifications() }
        compose.mainClock.advanceTimeBy(64)
        // Still folding on screen, but already gone for accessibility services.
        compose.onNodeWithText("first").assertDoesNotExist()
        val folding = compose.onNodeWithText("after").getUnclippedBoundsInRoot().top
        assertTrue("$folding of $open", folding > 0.dp && folding < open)
        compose.mainClock.autoAdvance = true
        compose.waitForIdle()
        assertEquals(0f, compose.onNodeWithText("after").getUnclippedBoundsInRoot().top.value, .01f)
        compose.runOnUiThread { value = "second" }
        compose.onNodeWithText("second").assertIsDisplayed()
        compose.onNodeWithText("first").assertDoesNotExist()
    }

    private fun rows(reduce: Boolean) {
        var items by mutableStateOf(listOf("a", "b", "c"))
        var clicked = ""
        compose.setContent {
            CompositionLocalProvider(LocalSpReduceMotion provides reduce) {
                MaterialTheme {
                    SpLiveRows(items, key = { it.take(1) }) { i, item ->
                        TextButton(onClick = { clicked = item }) { Text("$i $item") }
                    }
                }
            }
        }
        compose.onNodeWithText("1 b").assertIsDisplayed()
        compose.runOnUiThread { items = listOf("a", "c2", "d") }
        compose.waitForIdle()
        compose.onNodeWithText("1 b").assertDoesNotExist()
        compose.onNodeWithText("0 a").assertIsDisplayed()
        // The same row with new content is updated in place.
        compose.onNodeWithText("1 c2").assertIsDisplayed().performClick()
        compose.runOnIdle { assertEquals("c2", clicked) }
        compose.onNodeWithText("2 d").assertIsDisplayed()
        // Removed and put back (Undo).
        compose.runOnUiThread { items = listOf("a", "b", "c2", "d") }
        compose.onNodeWithText("1 b").assertIsDisplayed()
        val a = compose.onNodeWithText("0 a").getUnclippedBoundsInRoot().top
        val b = compose.onNodeWithText("1 b").getUnclippedBoundsInRoot().top
        val c = compose.onNodeWithText("2 c2").getUnclippedBoundsInRoot().top
        assertTrue(a < b && b < c)
        compose.runOnUiThread { items = emptyList() }
        compose.waitForIdle()
        compose.onNodeWithText("0 a").assertDoesNotExist()
    }

    @Test fun rowsSettleOnTheLiveList() = rows(reduce = false)

    @Test fun rowsSettleOnTheLiveListWithReducedMotion() = rows(reduce = true)
}