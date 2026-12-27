// GPL-3.0-or-later. Legacy recipe classification only; no semantic inference.
package com.argentroom.app.masks

/** A retired AI mask is preserved but never produces coverage. */
val Mask.hasSemantic: Boolean
    get() = components.any { it.shape is MaskComponent.Semantic }

/** Keep established recipe/preset transfer semantics without applying AI corrections. */
val Mask.isSemanticOnly: Boolean
    get() = components.isNotEmpty() && components.all { it.shape is MaskComponent.Semantic }
