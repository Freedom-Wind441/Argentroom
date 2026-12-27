#!/usr/bin/env python3
"""Lossless storage experiment for the existing offline FP32 skin model."""
import hashlib
import struct
import sys
import zlib
from pathlib import Path

SHA = "c6748b1253a99067ef71f7e26ca71096cd449baefa8f101900ea23016507e0e0"
SIZE = 16_371_837
BLOCK = 262_144

def compress(data):
    c = zlib.compressobj(9,zlib.DEFLATED,-15)
    return c.compress(data)+c.flush()

def shuffle(data):
    n = len(data)//4*4
    return b"".join(data[x:n:4] for x in range(4)) + data[n:]

def pack(data):
    if len(data)!=SIZE or hashlib.sha256(data).hexdigest()!=SHA:
        raise ValueError("The exact audited FP32 model is required")
    out=bytearray(b"ARML"+struct.pack("<II",BLOCK,SIZE)+bytes.fromhex(SHA))
    for start in range(0,SIZE,BLOCK):
        part=data[start:start+BLOCK]
        mode, compressed=min(enumerate((compress(part),compress(shuffle(part)))),key=lambda x: len(x[1]))
        out.extend(struct.pack("<BII",mode,len(part),len(compressed)))
        out.extend(compressed)
    return out

if __name__=="__main__":
    if len(sys.argv)!=3: raise SystemExit("usage: pack_model.py ORIGINAL.tflite OUTPUT.arml")
    src,dst=map(Path,sys.argv[1:])
    if dst.exists(): raise SystemExit("Choose a new scratch output")
    blob=pack(src.read_bytes())
    with dst.open("xb") as f: f.write(blob)
    print(len(blob),hashlib.sha256(blob).hexdigest())
