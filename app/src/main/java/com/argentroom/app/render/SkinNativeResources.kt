/* Argentroom — lifetime-safe skin runtime ownership. GPL-3.0-or-later. */
package com.argentroom.app.render

/** Register each owned native resource immediately; failure at any later stage still frees
 * earlier allocations. LIFO ensures the model is closed after its buffers. */
internal class SkinNativeResources(private val warn: (Throwable) -> Unit) {
    private val closes = ArrayDeque<() -> Unit>()
    fun own(close: () -> Unit) { closes.addFirst(close) }
    fun close() {
        while (closes.isNotEmpty()) {
            val cleanup = closes.removeFirst()
            runCatching(cleanup).onFailure { runCatching { warn(it) } }
        }
    }
}
