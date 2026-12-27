/* Argentroom — partial native initialization cleanup. GPL-3.0-or-later. */
package com.argentroom.app

import com.argentroom.app.render.SkinNativeResources
import org.junit.Assert.*
import org.junit.Test

class SkinNativeResourcesTest {
    @Test fun partialConstructionAndThrowingCleanupStillFreeEveryOwnedResourceInReverseOrder() {
        val closed=mutableListOf<String>()
        val warnings=mutableListOf<Throwable>()
        val lease=SkinNativeResources{ warnings+=it }
        lease.own{ closed+="model" }
        lease.own{ closed+="input" }
        lease.own{ closed+="output"; error("native close failed") }
        lease.close()
        lease.close()
        assertEquals(listOf("output","input","model"),closed)
        assertEquals(1,warnings.size)
    }
}
