// SPDX-License-Identifier: GPL-3.0-or-later
package com.argentroom.app.source

import com.argentroom.app.export.ExportSourceChangedException
import java.util.concurrent.CancellationException

/**
 * A live editor remembers the complete, confirmed byte identity of its
 * first source decode. Unlike a cache key, the binding must not follow a
 * changed provider URI during the same editing generation.
 *
 * A provider whose identity cannot be confirmed on its first decode keeps
 * the existing uncached compatibility route; a later known digest is not
 * evidence of the pixels originally shown. No hashes are requested by this
 * gate itself or by ordinary look-only slider/lease reuses.
 *
 * This is a fence around observed revisions, not a lock on external files.
 * A provider swapping A to B and back to A between probes is not detectable.
 */
internal class EditorSourceRevisionGate {
    private data class Source(val uri:String,val kind:SourceKind)
    private sealed interface State{
        data object Unseen:State
        data object Unverified:State
        data class Confirmed(val digest:Pair<String,Long>):State
    }
    private val lock=Any()
    private var source:Source?=null
    private var epoch=0L
    private var state:State=State.Unseen

    internal class Binding internal constructor(
        internal val owner:EditorSourceRevisionGate,internal val epoch:Long,
    ){
        /** Check before any decode or disk-cache read; never pin an unfinished decode. */
        fun checkBefore(digest:Pair<String,Long>?)=owner.check(this,digest,false)
        /** Called only after an actual decode/hit and its source check succeeded. */
        fun confirm(digest:Pair<String,Long>?)=owner.check(this,digest,true)
    }

    fun begin(uri:String?,kind:SourceKind):Binding?=synchronized(lock){
        val next=uri?.takeIf{kind!=SourceKind.DEMO}?.let{Source(it,kind)}
        if(next!=source){source=next;epoch++;state=State.Unseen}
        if(next==null)null else Binding(this,epoch)
    }

    private fun check(ticket:Binding,digest:Pair<String,Long>?,finish:Boolean)=synchronized(lock){
        if(ticket.owner!==this||ticket.epoch!=epoch||source==null)
            throw CancellationException("Editor source generation retired")
        when(val current=state){
            is State.Confirmed -> if(current.digest!=digest)throw ExportSourceChangedException()
            State.Unseen -> if(finish) state=if(digest==null)State.Unverified else State.Confirmed(digest)
            State.Unverified -> Unit
        }
        Unit
    }

    /** Main-thread export admission freezes this immutable value for the worker. */
    fun expected(uri:String?,kind:SourceKind):Pair<String,Long>?=synchronized(lock){
        if(uri==null||source!=Source(uri,kind))null else (state as? State.Confirmed)?.digest
    }

    fun retire()=synchronized(lock){source=null;epoch++;state=State.Unseen}
}
