/* SPDX-License-Identifier: GPL-3.0-only
 * Host-only prototype: preserve bytes, never quantize or fetch another model.
 * Output is usable only after decode returns success; callers must write a partial
 * private file and rename atomically (as SkinModelStore already does).
 */
import java.io.InputStream
import java.io.OutputStream
import java.io.File
import java.security.MessageDigest
import java.util.zip.Inflater
import kotlin.system.measureNanoTime

private const val size = 16_371_837
private const val block = 262_144
private const val sha = "c6748b1253a99067ef71f7e26ca71096cd449baefa8f101900ea23016507e0e0"
private fun ByteArray.hex() = joinToString("") { "%02x".format(it) }
private fun InputStream.exact(out: ByteArray, n: Int) {
    var at=0
    while (at<n) {
        val count=read(out, at, n-at)
        require(count>0) { "truncated/non-progressing stream" }
        at+=count
    }
}
private fun le(data:ByteArray, start:Int):Int =
    (data[start].toInt() and 255) or ((data[start+1].toInt() and 255) shl 8) or
        ((data[start+2].toInt() and 255) shl 16) or ((data[start+3].toInt() and 255) shl 24)

internal fun decodeModel(input: InputStream, output: OutputStream, active: () -> Boolean = { true }) {
    val header=ByteArray(44); input.exact(header,44)
    require(header.copyOfRange(0,4).decodeToString()=="ARML")
    require(le(header,4)==block && le(header,8)==size && header.copyOfRange(12,44).hex()==sha)
    val chunkHeader=ByteArray(9)
    // Three reused bounded buffers (<= 832 KiB) + inflater. Never hold the full model.
    val compressed=ByteArray(block+65536)
    val decoded=ByteArray(block)
    val unshuffled=ByteArray(block)
    val md=MessageDigest.getInstance("SHA-256")
    val inflater=Inflater(true)
    var written=0
    try {
        while(written<size) {
            require(active()) {"cancelled"}
            input.exact(chunkHeader,9)
            val mode=chunkHeader[0].toInt() and 255
            val plain=le(chunkHeader,1)
            val packed=le(chunkHeader,5)
            require(mode==0 || mode==1)
            require(plain==minOf(block,size-written) && packed in 1..compressed.size)
            input.exact(compressed,packed)
            inflater.reset(); inflater.setInput(compressed,0,packed)
            var produced=0
            while(produced<plain) {
                require(active()) {"cancelled"}
                val n=inflater.inflate(decoded,produced,plain-produced)
                require(n>0) {"short/invalid deflate"}
                produced+=n
            }
            // Consume final deflate marker with room for at most one byte. Extra
            // decompressed data or unused compressed suffix is forbidden.
            if(!inflater.finished()) require(inflater.inflate(unshuffled,0,1)==0)
            require(inflater.finished() && inflater.remaining==0 && inflater.bytesWritten==plain.toLong())
            val data=if(mode==0) decoded else {
                val cells=plain/4
                for(c in 0..3) for(i in 0 until cells) unshuffled[4*i+c]=decoded[c*cells+i]
                decoded.copyInto(unshuffled,cells*4,cells*4,plain)
                unshuffled
            }
            output.write(data,0,plain);md.update(data,0,plain);written+=plain
        }
        require(input.read()==-1 && md.digest().hex()==sha) {"trailing bytes / SHA mismatch"}
    } finally { inflater.end() }
}

private class HashSink:OutputStream() {
    val md=MessageDigest.getInstance("SHA-256")
    var n=0L
    override fun write(b:Int) {md.update(b.toByte());n++}
    override fun write(b:ByteArray, off:Int, len:Int){md.update(b,off,len);n+=len}
}
fun main(args:Array<String>) {
    val p=File(args[0]);val orig=File(args[1]);val dst=File(args[2])
    require(!dst.exists())
    dst.outputStream().buffered().use { out -> p.inputStream().buffered().use { decodeModel(it,out) } }
    require(dst.length()==orig.length())
    // SHA output and byte-for-byte via external cmp. Real model is not written to repo.
    val rawTimes=mutableListOf<Double>();val packedTimes=mutableListOf<Double>()
    repeat(9) {
        val raw=HashSink(); val a=measureNanoTime { orig.inputStream().buffered().use {it.copyTo(raw,65536)} }
        val packed=HashSink();val b=measureNanoTime { p.inputStream().buffered().use {decodeModel(it,packed)} }
        require(raw.n==size.toLong() && packed.n==size.toLong() && raw.md.digest().contentEquals(packed.md.digest()))
        rawTimes+=a/1e6;packedTimes+=b/1e6
    }
    val data=p.readBytes() // testing only, never in the decoder
    val fixtures=listOf(
        data.copyOf().apply { this[0]=0 },
        data.copyOf().apply { this[4]=0x55 },
        data.copyOf().apply {this[44]=2},
        data.copyOf().apply {this[45]=0x7f},
        data.copyOf().apply {this[49]=0xff.toByte();this[50]=0xff.toByte();this[51]=0xff.toByte();this[52]=0x7f},
        data.copyOf(data.size-1),
        data+byteArrayOf(0),
    )
    for(f in fixtures) {
        require(runCatching { decodeModel(f.inputStream(),HashSink()) }.isFailure) {"malformed model accepted"}
    }
    require(runCatching { decodeModel(data.inputStream(),HashSink()){false} }.isFailure)
    println("Decoded ${dst.length()} exact bytes; 7 malformed + cancellation rejected; raw copy+SHA ms median ${rawTimes.sorted()[4]}, unpack+SHA ms median ${packedTimes.sorted()[4]}")
}
