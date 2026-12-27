/* Argentroom — reversible bounded block storage for the exact offline model.
 * GPL-3.0-or-later. The original model is Apache-2.0 and remains unchanged.
 */
package com.argentroom.app.render;

import java.io.EOFException;
import java.io.IOException;
import java.io.InputStream;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.zip.DataFormatException;
import java.util.zip.Inflater;

/** ARML v1: LE header + bounded raw-deflate blocks, optional four-byte lane shuffle.
 * The consumer (SkinModelStore) independently verifies all restored bytes and SHA.
 */
public final class PackedSkinModel extends InputStream {
    private final InputStream source;
    private final Inflater inflater = new Inflater(true);
    private final int blockSize, size;
    private final byte[] compressed, decoded, reordered;
    private byte[] current;
    private int written, offset, available;
    private boolean eof,closed;

    public static InputStream open(InputStream source, long expectedSize, String expectedSha256) throws IOException {
        try { return new PackedSkinModel(source,expectedSize,expectedSha256); }
        catch(IOException | RuntimeException e){try{source.close();}catch(IOException ignored){} throw e;}
    }
    private PackedSkinModel(InputStream source,long expectedSize,String expectedSha256) throws IOException {
        this.source=source;
        try {
            final byte[] header=new byte[44];readFully(header,header.length);
            if(header[0]!='A'||header[1]!='R'||header[2]!='M'||header[3]!='L')throw new IOException("invalid model packed magic");
            blockSize=le32(header,4);size=le32(header,8);
            if(blockSize<4096||blockSize>262144||size<=0||size!=expectedSize||expectedSize>512L*1024*1024)
                throw new IOException("invalid model pack bounds");
            if(expectedSha256.length()!=64)throw new IOException("invalid pinned digest");
            byte[] pin=new byte[32];
            for(int i=0;i<32;i++){
                int a=Character.digit(expectedSha256.charAt(i*2),16),b=Character.digit(expectedSha256.charAt(i*2+1),16);
                if(a<0||b<0)throw new IOException("invalid digest digit");
                pin[i]=(byte)((a<<4)|b);
            }
            if(!MessageDigest.isEqual(pin,Arrays.copyOfRange(header,12,44)))throw new IOException("packed model pin mismatch");
            compressed=new byte[blockSize+1024];decoded=new byte[blockSize];reordered=new byte[blockSize];
        }catch(IOException | RuntimeException e){inflater.end();throw e;}
    }
    private static int le32(byte[] b,int i){
        return (b[i]&255)|((b[i+1]&255)<<8)|((b[i+2]&255)<<16)|(b[i+3]<<24);
    }
    private void readFully(byte[] buffer,int count)throws IOException{
        for(int i=0;i<count;){
            int got=source.read(buffer,i,count-i);
            if(got<0)throw new EOFException("truncated packed model");
            if(got==0){int b=source.read();if(b<0)throw new EOFException("truncated packed model");buffer[i++]=(byte)b;}
            else i+=got;
        }
    }
    private boolean next()throws IOException{
        if(closed)throw new IOException("model stream closed");
        if(written==size){
            if(!eof){if(source.read()!=-1)throw new IOException("unexpected packed tail");eof=true;}
            return false;
        }
        byte[] header=new byte[9];readFully(header,9);
        int mode=header[0]&255,unpacked=le32(header,1),packed=le32(header,5);
        if(mode>1 || unpacked!=Math.min(blockSize,size-written) || packed<=0 || packed>compressed.length)
            throw new IOException("invalid packed model block");
        readFully(compressed,packed);
        inflater.reset();inflater.setInput(compressed,0,packed);
        int produced=0;
        try{
            while(!inflater.finished() && produced<unpacked){
                int n=inflater.inflate(decoded,produced,unpacked-produced);
                if(n==0){
                    if(inflater.finished())break;
                    throw new IOException("incomplete model block");
                }
                produced+=n;
            }
            // A stream that fills the intended bytes but has additional output
            // is malformed. The extra byte also permits the end marker to be consumed.
            if(produced==unpacked && !inflater.finished()){
                if(inflater.inflate(reordered,0,1)!=0 || !inflater.finished())
                    throw new IOException("oversized model block");
            }
        }catch(DataFormatException e){throw new IOException("invalid model compression",e);}
        if(produced!=unpacked || !inflater.finished() || inflater.getRemaining()!=0)
            throw new IOException("packed model block size mismatch");
        if(mode==1){
            final int lanes=unpacked/4,n=lanes*4;
            for(int j=0;j<lanes;j++){
                final int i=j*4;
                reordered[i]=decoded[j];reordered[i+1]=decoded[j+lanes];
                reordered[i+2]=decoded[j+2*lanes];reordered[i+3]=decoded[j+3*lanes];
            }
            System.arraycopy(decoded,n,reordered,n,unpacked-n);
            current=reordered;
        }else current=decoded;
        written+=unpacked;available=unpacked;offset=0;return true;
    }
    @Override public int read()throws IOException{
        if(closed)throw new IOException("model stream closed");
        if(offset==available&&!next())return -1;
        return current[offset++]&255;
    }
    @Override public int read(byte[] output,int from,int length)throws IOException{
        if(output==null)throw new NullPointerException();
        if(from<0||length<0||length>output.length-from)throw new IndexOutOfBoundsException();
        if(closed)throw new IOException("model stream closed");
        if(length==0)return 0;
        if(offset==available&&!next())return -1;
        int n=Math.min(length,available-offset);
        System.arraycopy(current,offset,output,from,n);offset+=n;return n;
    }
    @Override public void close()throws IOException{
        if(!closed){closed=true;inflater.end();source.close();}
    }
}
