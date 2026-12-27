package com.argentroom.app.render;

import org.junit.Test;
import java.io.*;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.Random;
import java.util.zip.Deflater;
import static org.junit.Assert.*;

public class PackedSkinModelTest {
    private static String sha(byte[] data)throws Exception{
        StringBuilder b=new StringBuilder();
        for(byte x:MessageDigest.getInstance("SHA-256").digest(data))b.append(String.format("%02x",x&255));
        return b.toString();
    }
    private static void le(ByteArrayOutputStream b,int value){for(int i=0;i<4;i++)b.write((value>>>(i*8))&255);}
    private static byte[] pack(byte[] data,boolean shuffle)throws Exception{
        ByteArrayOutputStream out=new ByteArrayOutputStream();
        out.write(new byte[]{'A','R','M','L'});le(out,4096);le(out,data.length);
        out.write(MessageDigest.getInstance("SHA-256").digest(data));
        for(int i=0;i<data.length;i+=4096){
            byte[] d=Arrays.copyOfRange(data,i,Math.min(i+4096,data.length));
            if(shuffle){
                byte[] t=d.clone();int a=d.length/4;
                for(int j=0;j<a;j++)for(int k=0;k<4;k++)t[k*a+j]=d[j*4+k];d=t;
            }
            Deflater zip=new Deflater(9,true);
            byte[] b=new byte[d.length+1024];zip.setInput(d);zip.finish();int n=zip.deflate(b);
            assertTrue(zip.finished());zip.end();
            out.write(shuffle?1:0);le(out,d.length);le(out,n);out.write(b,0,n);
        }
        return out.toByteArray();
    }
    private static byte[] decode(byte[] packed,byte[] original)throws Exception{
        try(InputStream in=PackedSkinModel.open(new ByteArrayInputStream(packed),original.length,sha(original))){
            ByteArrayOutputStream out=new ByteArrayOutputStream();byte[] b=new byte[173];
            for(int n;(n=in.read(b))>=0;)out.write(b,0,n);
            return out.toByteArray();
        }
    }
    @Test public void bothModesAndOddTailRestoreExactly() throws Exception {
        byte[] data=new byte[13343];new Random(147).nextBytes(data);
        assertArrayEquals(data,decode(pack(data,false),data));
        assertArrayEquals(data,decode(pack(data,true),data));
    }
    @Test public void malformedAndTrailingFailClosed()throws Exception{
        byte[] data=new byte[13343];new Random(147).nextBytes(data);
        byte[] packed=pack(data,true);
        for(int n:new int[]{0,3,43,44,49,packed.length-1}){
            byte[] bad=Arrays.copyOf(packed,n);
            assertThrows(IOException.class,()->decode(bad,data));
        }
        byte[] tail=Arrays.copyOf(packed,packed.length+1);
        assertThrows(IOException.class,()->decode(tail,data));
        for(int i:new int[]{0,4,11,12,44,48,52}){
            byte[] bad=packed.clone();bad[i]^=0x7F;
            assertThrows(IOException.class,()->decode(bad,data));
        }
    }
    @Test public void restoredHashRemainsAnIndependentGate()throws Exception{
        byte[] data=new byte[8193];new Random(17).nextBytes(data);
        byte[] packed=pack(data,false);
        byte[] bad=packed.clone();bad[13]^=1;
        assertThrows(IOException.class,()->decode(bad,data));
        assertThrows(IOException.class,()->PackedSkinModel.open(new ByteArrayInputStream(packed),data.length+1,sha(data)));
    }
}
