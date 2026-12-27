// Host-only JNI ABI probe. Mirrors exactly the production constructor
// signature, without Android Bitmap dependencies. GPL-3.0-or-later.
package com.argentroom.libraw

import java.io.FileDescriptor
import java.io.FileInputStream
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.file.Files

class RawDecodeException(message:String,val status:Int,val librawCode:Int): RuntimeException(message)

object RawDecoder {
    class NativeResult(
        val data:ByteBuffer,val width:Int,val height:Int,val colorSpace:String,
        val allocationToken:Long,val descriptorWords:IntArray,descriptorReals:FloatArray,
    ) {
        val precisionDescriptor=RawPrecisionDescriptor.fromNative(descriptorWords,descriptorReals)
    }
    private external fun nativeDecodeFd(fd:Int,wbMode:Int,temperatureK:Double,tint:Double,
        halfSize:Boolean,maxLongEdge:Int,hotPixels:Boolean,chromaNoise:Float,
        cancellationToken:Long,scratchFd:Int,admittedBytes:Long):NativeResult
    private external fun nativeRelease(allocationToken:Long,buffer:ByteBuffer):Int
    private val number=FileDescriptor::class.java.getDeclaredField("fd").apply{isAccessible=true}
    private fun fd(f:FileDescriptor)=number.getInt(f)

    fun probe(path:String,companded:Boolean){
        val temp=Files.createTempFile("argentroom-jni-raw-",".scratch")
        FileInputStream(path).use { source ->
            RandomAccessFile(temp.toFile(),"rw").use { scratch ->
                Files.delete(temp)
                val result=nativeDecodeFd(fd(source.fd),0,6504.0,1.0,true,1700,false,0f,0,fd(scratch.fd),1400L*1024*1024)
                try{
                    val d=result.precisionDescriptor
                    check(result.data.isDirect)
                    check(result.data.capacity()==result.width*result.height*3*Float.SIZE_BYTES)
                    check(result.data.order(ByteOrder.nativeOrder()).asFloatBuffer().get(0).isFinite())
                    if(companded){
                        check(result.descriptorWords.size==138)
                        check(d.version==2 && d.isCompanded && d.declaredBitsPerSample==12)
                        check(d.effectiveBitsPerSample==11 && d.processedBitsPerSample==16)
                        check(d.linearizedMaximum==65535L && d.linearizationDistinctValues==1455)
                    }else{
                        check(result.descriptorWords.size==136)
                        check(d.version==1 && !d.isCompanded && d.declaredBitsPerSample==16)
                        check(d.effectiveBitsPerSample==12 && d.processedBitsPerSample==16)
                    }
                    println("PASS actual JNI v${d.version} ${result.width}x${result.height} words=${result.descriptorWords.size} stored=${d.declaredBitsPerSample} effective=${d.effectiveBitsPerSample} processed=${d.processedBitsPerSample}")
                }finally{
                    check(nativeRelease(result.allocationToken,result.data)==0)
                    check(nativeRelease(result.allocationToken,result.data)!=0)
                }
            }
        }
    }
}
fun main(args:Array<String>){
    require(args.size==3)
    System.load(args[0])
    RawDecoder.probe(args[1],false)
    RawDecoder.probe(args[2],true)
}
