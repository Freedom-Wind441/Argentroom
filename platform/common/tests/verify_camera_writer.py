# SPDX-License-Identifier: GPL-3.0-or-later
"""Host proof. Pass actual Android CI package and a new directory outside git."""
from pathlib import Path
import hashlib, json, os, resource, signal, struct, subprocess, sys, tempfile

if not __debug__:
    raise RuntimeError("requires Python assertions")
COMMON = Path(__file__).resolve().parents[1]
PIN = "a2716529da4bdf3af5db8841a112a9f76b17e8603969259cc5be2366f5f7dec7"
DNG = "50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6"
parent, out = map(lambda s: Path(s).resolve(), sys.argv[1:])
out.mkdir()
binary = out/"probe"
subprocess.run([sys.executable, COMMON/"generate-project-catalog.py",out/"ARProjectCatalog.inc"],check=True)
subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-Wall", "-Wextra", "-Werror",
                "-O2", "-fno-fast-math", "-I", out, "-I", COMMON/"include", "-I",
                COMMON.parents[1]/"engine/spektra-core/src/main/cpp", COMMON/"ARCameraProject.cpp",
                COMMON/"ARCameraProjectWriter.cpp", COMMON/"ARCameraProjectEdits.cpp",COMMON/"ARToneCurve.cpp", COMMON/"tests/camera_writer_test.cpp",
                "-o", binary] + ([] if sys.platform=="darwin" else ["-lcrypto"]), check=True)

def sha(b):
    return hashlib.sha256(b).hexdigest()

def parse(b):
    assert b[:8]==b"ARGPROJ\x01" and sha(b[:-32])==b[-32:].hex()
    n = struct.unpack(">I", b[8:12])[0]
    doc, raw = b[12:12+n], b[12+n:-32]
    m = json.loads(doc)
    assert len(raw)==m["sourceBytes"] and sha(raw)==m["sourceSha256"]
    return doc, raw, m

def pack(doc, data):
    b = b"ARGPROJ\x01"+struct.pack(">I",len(doc))+doc+data
    return b+hashlib.sha256(b).digest()

p = parent.read_bytes()
assert len(p)==10295546 and sha(p)==PIN
doc, raw, original = parse(p)
assert sha(raw)==DNG and len(raw)==10290665
manifest = out/"parent.json"
manifest.write_bytes(doc)
negative = out/"source.dng"
negative.write_bytes(raw)
print("PASS parent",PIN, len(p), "DNG",DNG,len(raw))

def derive(name, mode, src=parent, split=False):
    target = out/(name+".argentroom")
    package = src.read_bytes()
    old, data, m = parse(package)
    cmd = [binary,negative if split else src,sha(old if split else package),target,mode]
    if split:
        cmd.append(manifest)
    meta, retained = subprocess.check_output(cmd).split(b"\n",1)
    b = target.read_bytes()
    fresh, payload, child = parse(b)
    assert retained==old and data==payload and src.read_bytes()==package
    assert meta.decode().split()==[sha(package),sha(data),str(len(data)),sha(b),b[-32:].hex(),str(len(b))]
    assert {k:v for k,v in child.items() if k!="recipe"}=={k:v for k,v in m.items() if k!="recipe"}
    (out/(name+".json")).write_bytes(fresh)
    print("PASS",name,meta.decode())
    return child["recipe"]

a = derive("a","a")
b = derive("b","b",split=True)
assert a["camera"]["exposureCompensationEv"]==1.25 and a["raw"]["temperature"]==4900
assert b["camera"]["exposureCompensationEv"]==-.75 and b["raw"]==original["recipe"]["raw"]
assert a["input"]["cropSize"]==[.5,.375] and b["input"]["cropSize"]==[.35,.25]
assert a["enlarger"]["printExposure"]==.5 and b["enlarger"]["printExposure"]==2
for r in (a,b):
    for k in original["recipe"]:
        if k not in ["camera","input","enlarger","grain","halation","raw"]:
            assert r[k]==original["recipe"][k]
assert not derive("uncropped","off",out/"a.argentroom")["input"]["crop"]

# Real JPEG embedded in this DNG, including its existing EXIF. This envelope
# is a constructed v1 test vector, not an Android shutter or an Android export.
lo = raw.index(b"\xff\xd8\xff")
jpeg = raw[lo:raw.index(b"\xff\xd9",lo)+2]
assert len(jpeg)==222426
m = dict(original,source=original["source"][:-3]+"jpg",sourceBytes=len(jpeg),sourceSha256=sha(jpeg))
jp = out/"jpeg-parent.argentroom"
jp.write_bytes(pack(json.dumps(m,separators=(",",":")).encode(),jpeg))
assert derive("jpeg","jpeg",jp)["raw"]==original["recipe"]["raw"]

# Escaped key + nested lookalike + large integer + scientific notation.
ext = (b'"research":{"exposureCompensationEv":99,"n":9007199254740993,'
       b'"data":[ 1.234567890123456789e-4, null, "\\u6697\\u623f" ]},')
weird = doc.replace(b'"camera":{',b'"camera":{'+ext).replace(
    b'"exposureCompensationEv":0.5',b'"exposureCompensation\\u0045v":0.5')
weird = weird.replace(b'"rotation":0',b'"rotation":90').replace(b'"straighten":0',b'"straighten":2.5')
wp = out/"extended-parent.argentroom"
wp.write_bytes(pack(weird,raw))
derive("extended","ev",wp)
assert (out/"extended.json").read_bytes()==weird.replace(b'\\u0045v":0.5',b'\\u0045v":-1.5')
print("PASS byte-exact unknown tokens, original rotation and straighten retained")

def limit_output():
    signal.signal(signal.SIGXFSZ,signal.SIG_IGN)
    resource.setrlimit(resource.RLIMIT_FSIZE,(90000,90000))

def reject(case, src=parent, mode="a", pin=None, dst=None, split=None, error=None, short=False):
    target = dst or out/"rejected.argentroom"
    before = target.read_bytes() if target.exists() else None
    result = subprocess.run([binary,src,pin or sha(src.read_bytes()),target,mode]+([split] if split else []),
                            capture_output=True,preexec_fn=limit_output if short else None)
    message = result.stderr.decode().strip()
    assert result.returncode==1 and (not error or error==message),(case,result.returncode,message)
    assert target.read_bytes()==before if before is not None else not target.exists()
    assert not list(out.glob("*.part-*"))
    print("PASS rejected",case,message)

for mode,reason in [("cancel","cancelled"),("readback","cancelled"),("space","insufficient space"),
                    ("bad","edit out of bounds"),("invalidCrop","edit out of bounds")]:
    reject(mode,mode=mode,error=reason)
reject("short write",short=True,error="write")
reject("existing derivative",dst=out/"a.argentroom",error="no-replace publish")
reject("parent",src=out/"b.argentroom",dst=out/"b.argentroom",error="no-replace publish")
alias=out/"alias.argentroom"
alias.symlink_to(negative)
reject("negative alias",dst=alias,error="no-replace publish")
alias.unlink()
reject("RAW WB JPEG",src=jp,error="RAW WB on JPEG")
reject("foreign crop axes",src=wp,error="unsupported crop space")
reject("other source recipe",pin="0"*64,error="wrong parent")
with tempfile.TemporaryDirectory(dir=out) as tmp:
    bad = Path(tmp)/"bad"
    bad.write_bytes(doc.replace(b'"rotation":0',b'"rotation":180'))
    reject("detached manifest changed",negative,mode="ev",pin=sha(doc),split=bad,error="wrong manifest")
    bad.write_bytes(raw[:-1]+bytes([raw[-1]^1]))
    reject("detached source changed",bad,mode="ev",pin=sha(doc),split=manifest,error="source SHA")
    unedited = {k:v for k,v in original.items() if k!="recipe"}
    for state in ("RESET","ORIGINAL_ONLY"):
        unedited["recipeState"]=state
        bad.write_bytes(pack(json.dumps(unedited).encode(),raw))
        reject(state,bad,error="requires an edited Android recipe")
    race = Path(tmp)/"race.argentroom"
    jobs = [subprocess.Popen([binary,parent,PIN,race,mode], stdout=subprocess.DEVNULL,
                             stderr=subprocess.PIPE) for mode in ["a","b"]]
    errors = [job.communicate()[1].strip() for job in jobs]
    assert sorted(job.returncode for job in jobs)==[0,1]
    assert sorted(errors)==[b"",b"no-replace publish"]
    assert race.read_bytes() in [(out/(i+".argentroom")).read_bytes() for i in ("a","b")]
    assert not list(Path(tmp).glob("*.part-*"))
    print("PASS concurrent writers publish one intact winner")
    for case, blob in [
            ("trailer",p[:-1]+bytes([p[-1]^1])),("truncated",p[:-1]),("trailing",p+b"x"),
            ("oversize",p[:8]+b"\xff"*4),("version",p[:7]+b"\2"+p[8:]),
            ("mutated payload valid footer",pack(doc,raw[:-1]+bytes([raw[-1]^1]))),
            ("duplicate",pack(b'{"rotation":0,'+doc[1:],raw)),
            ("utf8",pack(doc.replace(b"portra",b"\xff"),raw)),
            ("future",pack(doc.replace(b'"version":2',b'"version":3'),raw)),
            ("reset-with-recipe",pack(doc.replace(b"EDITED",b"RESET"),raw)),
            ("wrong signature",pack(doc.replace(DNG.encode(),sha(b"xxxx"+raw[4:]).encode()),b"xxxx"+raw[4:]))]:
        bad.write_bytes(blob)
        reject(case,bad)
assert sha(parent.read_bytes())==PIN and sha(negative.read_bytes())==DNG
print("PASS original hashes unchanged, no abandoned parts")
