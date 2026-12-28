#!/usr/bin/env python3
"""Verify the frozen native preview artifacts against the exact original source."""
import argparse,hashlib,json,plistlib,struct,subprocess,zipfile
from pathlib import Path,PurePosixPath
SHA="8dc0ab89e8bba8a867f19f80aa2cbc4e4be0662f"
TREE="2d54f6eefb12e9634501fefb3b9caa5899d980ac"
RUN=52229433422
SPECS={
 "apple":dict(artifact=18024836563,archive_size=15555770,archive_sha="115516c52ab638f4088030bd84b9e42d1e9fbf9d87a561d592fcfc8a4ed1ed75",entry="Argentroom-v1.4.8-UNSIGNED.ipa",size=15531471,sha="1e1fa1f5331b7f61b1eb5bfc3fab7532ea25029e229d4d0cb9c2058a61a0fd4b",output="Argentroom-Apple-native-v1.4.8-beta.1-UNSIGNED.ipa"),
 "openharmony":dict(artifact=18023682683,archive_size=15076359,archive_sha="cf0dc39e1a785cf4610bd9c171a3efc7c7afec3c138837d5db5b7970db325b4e",entry="Argentroom-OpenHarmony-API26-UNSIGNED.hap",size=34646053,sha="042872baeb5fc51fb9e0bc2197cc412140c8d85a7915222c094f74a141bb5c5c",output="Argentroom-OpenHarmony-API26-native-v1.4.8-beta.1-UNSIGNED.hap")}
def digest(b): return hashlib.sha256(b).hexdigest()
def require(ok,what):
    if not ok: raise ValueError(what)
def valid_zip(z):
    names=z.namelist()
    require(len(names)==len(set(names)),"duplicate ZIP members")
    require(all(not PurePosixPath(n).is_absolute() and ".." not in PurePosixPath(n).parts for n in names),"invalid ZIP paths")
    require(z.testzip() is None,"ZIP CRC failure")
def files(z,prefix):
    return {n[len(prefix):]:digest(z.read(n)) for n in z.namelist() if n.startswith(prefix) and not n.endswith("/")}
def source_files(root):
    return {p.relative_to(root).as_posix():digest(p.read_bytes()) for p in root.rglob("*") if p.is_file()}
def compare(z,prefix,source):
    a,b=files(z,prefix),source_files(source)
    require(a==b,"source resource mismatch: "+prefix)
    return len(a)
def archive_extract(path,out,kind):
    s=SPECS[kind]
    require(path.stat().st_size==s["archive_size"] and digest(path.read_bytes())==s["archive_sha"],kind+" CI archive identity mismatch")
    with zipfile.ZipFile(path) as z:
        valid_zip(z)
        raw=z.read(s["entry"])
        if kind=="apple":
            receipt=z.read("device-ipa.sha256.txt").decode().split()[0]
            require(receipt==s["sha"],"Apple producer SHA receipt")
            log=z.read("memo-render-tests.log").decode(errors="replace")
            require("Executed 2 tests, with 0 failures" in log and "** TEST SUCCEEDED **" in log,"Apple producer tests absent")
        else:
            sdk=json.loads(z.read("native-sdk.json"))
            require(sdk["apiVersion"]=="26" and sdk["releaseType"]=="Beta" and sdk["version"]=="26.0.0.38","OpenHarmony producer SDK mismatch")
    require(len(raw)==s["size"] and digest(raw)==s["sha"],kind+" package identity mismatch")
    f=out/s["output"];f.write_bytes(raw)
    return f
def apple_identity(z,root):
    valid_zip(z)
    prefix="Payload/Argentroom.app/"
    require(all(n.startswith(prefix) or n=="Payload/" for n in z.namelist()),"unexpected IPA payload")
    require(not any("_CodeSignature/" in n or n.endswith("embedded.mobileprovision") for n in z.namelist()),"unexpected Apple signing profile")
    p=plistlib.loads(z.read(prefix+"Info.plist"))
    require(p["CFBundleIdentifier"]=="com.argentroom.app" and p["CFBundleShortVersionString"]=="1.4.8" and p["CFBundleVersion"]=="47","Apple package identity")
    require(p["MinimumOSVersion"]=="17.0" and sorted(p["UIDeviceFamily"])==[1,2] and len(p["UISupportedInterfaceOrientations~ipad"])==4 and p["UIFileSharingEnabled"] and p["LSSupportsOpeningDocumentsInPlace"],"Apple device families/document sharing")
    m=z.read(prefix+"Argentroom");magic,cpu,sub,ft,n,size,flags,res=struct.unpack_from("<8I",m)
    require(magic==0xfeedfacf and cpu==0x0100000c and ft==2 and 32+size<=len(m),"not ARM64 device executable")
    i=32; platforms=[]
    for _ in range(n):
        cmd,sz=struct.unpack_from("<2I",m,i);require(sz>=8 and i+sz<=32+size,"Mach command bound")
        require(cmd!=0x1d,"unexpected LC_CODE_SIGNATURE")
        if cmd==0x32: platforms.append(struct.unpack_from("<I",m,i+8)[0])
        i+=sz
    require(i==32+size and platforms==[2],"not iOS device Mach-O platform")
    counts={x:compare(z,prefix+x+"/",root/y) for x,y in {
        "spektra":"engine/spektra-core/src/main/assets/spektra","covers":"app/src/main/assets/silverphase/covers","package-studies":"app/src/main/assets/silverphase/package-studies","legal":"app/src/main/assets/legal","licenses":"app/src/main/assets/licenses"}.items()}
    require(z.read(prefix+"stock_field_notes.json")== (root/"app/src/main/assets/silverphase/stock_field_notes.json").read_bytes(),"stock note mismatch")
    return {"minimum_iOS":"17.0","device_families":[1,2],"architecture":"ARM64","unsigned":True,"matched_source_assets":counts}
def harmony_identity(z,root):
    valid_zip(z)
    p=json.loads(z.read("module.json"))["app"]
    require(p["bundleName"]=="com.argentroom.app" and p["versionName"]=="1.4.8" and p["versionCode"]==47,"HAP package identity")
    require(p["compileSdkType"]=="OpenHarmony" and p["compileSdkVersion"]=="26.0.0.38" and p["apiReleaseType"]=="Beta" and p["minAPIVersion"]==26 and p["targetAPIVersion"]==26,"HAP SDK contract")
    libs=[n for n in z.namelist() if n.endswith(".so")]
    require(set(libs)=={"libs/arm64-v8a/libentry.so","libs/arm64-v8a/libc++_shared.so"},"HAP ABI inventory")
    for n in libs:
        elf=z.read(n)
        require(elf[:6]==b"\x7fELF\x02\x01" and struct.unpack_from("<H",elf,18)[0]==183,"HAP wrong ELF architecture")
    require(z.getinfo("ets/modules.abc").file_size>0,"HAP ArkTS absent")
    prefix="resources/rawfile/"
    counts={x:compare(z,prefix+x+"/",root/y) for x,y in {
        "spektra":"engine/spektra-core/src/main/assets/spektra","legal":"app/src/main/assets/legal","licenses":"app/src/main/assets/licenses"}.items()}
    covers=source_files(root/"app/src/main/assets/silverphase/covers")
    for name,sha in source_files(root/"app/src/main/assets/silverphase/package-studies").items(): covers.setdefault(name,sha)
    require(files(z,prefix+"covers/")==covers,"HAP adopted artwork differs")
    counts["covers"]=len(covers)
    assets=json.loads(z.read(prefix+"asset-manifest.json"))
    expected=[{"path":key,"size":z.getinfo(prefix+"spektra/"+key).file_size,"sha256":sha} for key,sha in sorted(files(z,prefix+"spektra/").items())]
    require(assets["assets"]==expected and assets["identity"]==digest(json.dumps(expected,separators=(",",":"),sort_keys=True).encode()),"HAP generated asset manifest mismatch")
    catalog=json.loads(z.read(prefix+"films.json"))
    require(len(catalog["films"])==125 and len(catalog["papers"])==13 and all(f["cover"] for f in catalog["films"]+catalog["papers"]),"HAP catalog counts")
    return {"sdk":"OpenHarmony API26 Beta 26.0.0.38","architecture":"ARM64","unsigned_producer":True,"film_count":125,"paper_count":13,"matched_source_assets":counts}
def main():
    p=argparse.ArgumentParser();p.add_argument("--source",type=Path,required=True);p.add_argument("--apple",type=Path,required=True);p.add_argument("--openharmony",type=Path,required=True);p.add_argument("--out",type=Path,required=True);a=p.parse_args()
    root=a.source.resolve();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
    require(subprocess.check_output(["git","-C",str(root),"rev-parse","HEAD^{tree}"],text=True).strip()==TREE,"wrong corresponding source tree")
    result={"source_commit":SHA,"source_tree":TREE,"producer_run":RUN,"platforms":{}}
    for kind,checker in (("apple",apple_identity),("openharmony",harmony_identity)):
        f=archive_extract(getattr(a,kind),out,kind)
        with zipfile.ZipFile(f) as z: actual=checker(z,root)
        result["platforms"][kind]={**SPECS[kind],**actual}
    (out/"NATIVE-BETA-PROVENANCE.json").write_text(json.dumps(result,indent=2)+"\n")
    print(json.dumps(result,indent=2))
if __name__=="__main__":main()
