#!/usr/bin/env python3
"""Verify actual experimental APK contains the losslessly packed pinned model only."""
import argparse, hashlib, json, struct, zipfile, zlib
from pathlib import Path
PIN="c6748b1253a99067ef71f7e26ca71096cd449baefa8f101900ea23016507e0e0"
NAME="models/selfie_multiclass_256x256.tflite"
def restore(b):
    assert b[:4]==b"ARML"
    block,size=struct.unpack_from("<II",b,4)
    assert 4096<=block<=262144 and size==16371837 and b[12:44].hex()==PIN
    i=44;out=bytearray()
    while len(out)<size:
        mode,u,v=struct.unpack_from("<BII",b,i);i+=9
        assert mode in (0,1) and u==min(block,size-len(out)) and 0<v<=block+1024
        assert i+v<=len(b)
        d=zlib.decompressobj(-15);x=d.decompress(b[i:i+v],u+1)
        assert len(x)==u and d.eof and not d.unused_data and not d.unconsumed_tail
        if mode:
            lanes=u//4;unshuffle=bytearray(u)
            n=4*lanes
            for k in range(4):unshuffle[k:n:4]=x[k*lanes:(k+1)*lanes]
            unshuffle[n:]=x[n:];x=unshuffle
        out.extend(x);i+=v
    assert i==len(b) and hashlib.sha256(out).hexdigest()==PIN
    return out
def main():
    p=argparse.ArgumentParser();p.add_argument("--apk",type=Path,required=True);p.add_argument("--asset-dir",type=Path,required=True);p.add_argument("--out",type=Path,required=True)
    a=p.parse_args()
    with zipfile.ZipFile(a.apk) as z:
        model="assets/"+NAME;packed=model.removesuffix(".tflite")+".arml"
        assert model not in z.namelist()
        b=z.read(packed)
        assert restore(b)==a.asset_dir.joinpath(NAME).read_bytes()
        count=0
        for path in a.asset_dir.rglob("*"):
            if path.is_file() and path.relative_to(a.asset_dir).as_posix()!=NAME:
                assert z.read("assets/"+path.relative_to(a.asset_dir).as_posix())==path.read_bytes(),path
                count+=1
        d={"apkBytes":a.apk.stat().st_size,"packedEntryBytes":z.getinfo(packed).compress_size,"packBytes":len(b),"restoredModelSha256":PIN,"otherAppAssetsBitExact":count,"rawDuplicate":False}
    a.out.write_text(json.dumps(d,indent=2)+"\n")
    print(json.dumps(d,indent=2))
if __name__=="__main__":main()
