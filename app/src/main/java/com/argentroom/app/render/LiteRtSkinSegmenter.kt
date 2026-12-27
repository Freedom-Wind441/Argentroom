/*
 * Argentroom for Android — the on-device skin finder, on Google's LiteRT runtime. GPLv3.
 * Film modeling powered by spektrafilm.
 *
 * Runs the Selfie Multiclass model (fetched by [SkinModelStore]) on the CPU. On the test phone a run
 * takes ~50 ms in a release build; the GPU delegate is faster per run but costs over a second to set
 * up, so it is not shipped (docs/MASKING_SPEC.md §5). Everything around the model call lives in
 * [SkinSegmentation] and is tested on the JVM; this class only moves buffers in and out of LiteRT.
 *
 * Any failure (model not downloadable, runtime missing for this ABI, inference error) returns null,
 * which leaves every skin mask inert instead of wrong.
 */
package com.argentroom.app.render

import com.argentroom.app.diagnostics.*
import com.argentroom.app.look.*
import com.google.ai.edge.litert.Accelerator
import com.google.ai.edge.litert.CompiledModel
import com.google.ai.edge.litert.TensorBuffer
import com.argentroom.app.masks.Letterbox
import com.argentroom.app.masks.SemanticField
import com.argentroom.app.masks.SkinModelSpec
import com.argentroom.app.masks.SkinSegmentation
import com.argentroom.app.masks.SkinSegmenter
import kotlinx.coroutines.CoroutineDispatcher
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withContext

internal class LiteRtSkinSegmenter(
    private val store: SkinModelStore,
    private val dispatcher: CoroutineDispatcher,
) : SkinSegmenter {

    private class Loaded(
        val model: CompiledModel,
        val inputs: List<TensorBuffer>,
        val outputs: List<TensorBuffer>,
        val lease: SkinNativeResources,
    ) {
        val input = FloatArray(SkinModelSpec.INPUT_SIZE * SkinModelSpec.INPUT_SIZE * 3)
    }

    private val lock = Mutex()
    private var loaded: Loaded? = null

    override suspend fun segment(argb: IntArray, width: Int, height: Int): SemanticField? =
        withContext(dispatcher) {
            lock.withLock {
                runCatching {
                    val model = load() ?: return@runCatching null
                    coroutineContext.ensureActive()
                    val box = Letterbox.fit(width, height)
                    SkinSegmentation.fillInput(argb, box, model.input)
                    model.inputs[0].writeFloat(model.input)
                    model.model.run(model.inputs, model.outputs)
                    val coarse = SkinSegmentation.toSkinField(model.outputs[0].readFloat(), box)
                    coroutineContext.ensureActive()
                    val (guide, gw, gh) = SkinSegmentation.boundedLumaGuide(argb, width, height, MAX_GUIDE)
                    SkinSegmentation.refine(coarse, guide, gw, gh)
                }.onFailure { t ->
                    if (t is kotlinx.coroutines.CancellationException) throw t
                    Diag.w("skin segmentation failed: ${t.javaClass.simpleName}")
                }.getOrNull()
            }
        }

    /**
     * Release the model and its buffers. Takes the same lock as [segment], so it waits for a running
     * inference to finish instead of freeing native memory under it. A later [segment] loads them again.
     */
    suspend fun close() = withContext(dispatcher) { lock.withLock { releaseLoaded() } }

    /** Memory pressure must not free an in-flight inference or wait for it. */
    suspend fun closeIfIdle(): Boolean = withContext(dispatcher) {
        if (!lock.tryLock()) return@withContext false
        try {
            releaseLoaded()
            true
        } finally {
            lock.unlock()
        }
    }

    private fun releaseLoaded() {
        val l = loaded ?: return
        loaded = null
        l.lease.close()
    }

    private suspend fun load(): Loaded? {
        loaded?.let { return it }
        val file = store.ensure() ?: return null
        val lease = SkinNativeResources { Diag.w("skin runtime close failed: ${it.javaClass.simpleName}") }
        try {
            val model = CompiledModel.create(file.absolutePath, CompiledModel.Options(Accelerator.CPU), null)
            lease.own { model.close() }
            val inputs = model.createInputBuffers()
            inputs.forEach { buffer -> lease.own { buffer.close() } }
            val outputs = model.createOutputBuffers()
            outputs.forEach { buffer -> lease.own { buffer.close() } }
            return Loaded(model, inputs, outputs, lease).also { loaded = it }
        } catch (t: Throwable) {
            // A failed input/output allocation must not retain an already compiled model.
            lease.close()
            throw t
        }
    }

    private companion object {
        const val MAX_GUIDE = 1024
    }
}
