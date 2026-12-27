#!/usr/bin/env python3
"""Exact spectral-asset container prototype; never modifies the original NPY.
The original SHA is fixed to the audited v1.4.6 source. Standard library only.
"""
import array
import hashlib
import struct
import sys
import zlib
from pathlib import Path

MAGIC = b"SPKLUT1\0"
SHAPE = (192,192,81)
HEADER = 128
WORDS = 192*192*81
SHA = "52f90c724811f5fab80769f8548bf24d08a521eb09e65ab6e016893258d2a783"

def pack(data):
    if len(data) != HEADER + 2*WORDS or hashlib.sha256(data).hexdigest() != SHA:
        raise ValueError("Input must be the exact audited NPY, no silent profile replacement")
    a = array.array("H")
    a.frombytes(data[HEADER:])
    if a.itemsize != 2: raise ValueError("Host uint16 unsupported")
    if sys.byteorder != "little": a.byteswap()
    # Differences modulo 2**16 on exact half-float bit patterns, not float arithmetic.
    for y in range(191,0,-1):
        base = y*192*81
        for i in range(base,base+192*81):
            a[i] = (a[i] - a[i-192*81]) & 65535
    for y in range(192):
        for x in range(191,0,-1):
            base = (y*192+x)*81
            for i in range(base,base+81):
                a[i] = (a[i] - a[i-81]) & 65535
    for i in range(WORDS-1,0,-1):
        if i % 81: a[i] = (a[i] - a[i-1]) & 65535
    if sys.byteorder != "little": a.byteswap()
    z=zlib.compressobj(9,zlib.DEFLATED,-15)
    payload=z.compress(a.tobytes())+z.flush()
    return struct.pack("<8s4I",MAGIC,*SHAPE,HEADER)+bytes.fromhex(SHA)+data[:HEADER]+payload

def main():
    if len(sys.argv)!=3: raise SystemExit("Usage: pack_lut.py ORIGINAL.npy OUTPUT.spklut")
    src,dst=map(Path,sys.argv[1:])
    if dst.exists(): raise SystemExit("Output exists; choose a separate scratch file")
    data=src.read_bytes()
    blob=pack(data)
    with dst.open("xb") as f: f.write(blob)
    print(f"{len(data)} -> {len(blob)} bytes, input_sha256={SHA}, pack_sha256={hashlib.sha256(blob).hexdigest()}")
if __name__=="__main__": main()
