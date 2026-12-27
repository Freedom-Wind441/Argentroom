#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Public OpenHarmony 7 SDK, original official archive. No proprietary SDK
# substitution, no unauthorized download and no signing or deployment.
set -euo pipefail
: "${OHOS_PUBLIC_WORK:?set a dedicated empty directory}"
mkdir -p "$OHOS_PUBLIC_WORK"; cd "$OHOS_PUBLIC_WORK"
mkdir -p evidence sdk tools
# Known exact official package root and integrity from the public vendor
# registry, same no-secret run. Resolve normal transitive dependencies through
# npm without arbitrary lifecycle scripts; keep the resolved lock as evidence.
cd tools
cat > package.json <<'JSON'
{"name":"argentroom-oh7-engineering","version":"0.0.0","private":true,"dependencies":{"@ohos/hvigor":"6.26.20","@ohos/hvigor-ohos-plugin":"6.26.20"}}
JSON
cat > .npmrc <<'NPM'
registry=https://registry.npmjs.org/
@ohos:registry=https://repo.harmonyos.com/npm/
strict-ssl=true
ignore-scripts=true
NPM
export NPM_CONFIG_USERCONFIG="$PWD/.npmrc" NPM_CONFIG_FETCH_RETRIES=2 NPM_CONFIG_FETCH_TIMEOUT=60000
npm install --package-lock-only --ignore-scripts --no-audit --no-fund | tee ../evidence/hvigor-resolution.log
cp package-lock.json ../evidence/hvigor-package-lock.json
python3 - <<'PY'
import json,urllib.parse,base64,hashlib,pathlib,subprocess,tarfile,tempfile
d=json.load(open("package-lock.json"))["packages"]
expected={
 "node_modules/@ohos/hvigor":"sha512-UfUhz5q0EbL5JcQBGCD14glDW0J6eCPCWJ/l/WZx+hUsh0NPK6XcrYkkDm+fsd60zEn3rMkXq/B2J431+Nastw==",
 "node_modules/@ohos/hvigor-ohos-plugin":"sha512-gUkKTA+RS7W/33PdJOyqpMD2YuJkZXxEg2jHzh23XPEqDeQdXoVCJIzlthWTDQd41YeABHh5HqP9JguQadsSTw==",
}
for name,value in expected.items():
    assert d[name]["version"]=="6.26.20" and d[name]["integrity"]==value,name
def external(entry):
    url=urllib.parse.urlparse(entry.get("resolved",""))
    return (url.scheme=="https" and url.hostname in {"registry.npmjs.org","repo.harmonyos.com"}
            and entry.get("integrity","").startswith(("sha512-","sha256-")))
bundled=0
parents={}
for name,entry in d.items():
    if not name:continue
    if external(entry):continue
    # Bundled packages are physically included in the integrity-covered
    # parent tarball, not fetched from an independent registry URL.
    assert entry.get("inBundle") is True and not entry.get("resolved"),(name,entry)
    ancestor=name
    while "/node_modules/" in ancestor:
        ancestor=ancestor.rsplit("/node_modules/",1)[0]
        parent=d.get(ancestor,{})
        if external(parent):break
        assert parent.get("inBundle") is True,(name,ancestor,parent)
    else:raise AssertionError(("bundle lacks integrity-covered ancestor",name))
    parents.setdefault(ancestor,[]).append(name)
    bundled+=1
# Do not let lockfile annotations alone stand in for proof that a bundled
# dependency belongs to a verified external ancestor. Inspect those exact
# tarballs without executing or extracting their code.
assert {name for name,entry in d.items() if name and external(entry)}==set(expected), "unexpected separately fetched dependency"
assert set(parents)==set(expected), "a vendor root lacks its expected physical bundle"
for owner,names in parents.items():
    entry=d[owner]
    with tempfile.TemporaryDirectory() as work:
        archive=pathlib.Path(work)/"parent.tgz"
        subprocess.run(["curl","-fsSL","--retry","2","--connect-timeout","20","--max-time","180",
                        "--max-filesize","268435456",entry["resolved"],"-o",str(archive)],check=True)
        algorithm,expected=entry["integrity"].split("-",1)
        assert algorithm in {"sha256","sha512"} and " " not in expected
        digest=hashlib.new(algorithm)
        with archive.open("rb") as stream:
            for part in iter(lambda:stream.read(1024*1024),b""):digest.update(part)
        assert base64.b64encode(digest.digest()).decode()==expected,(owner,"tarball integrity")
        with tarfile.open(archive,"r:gz") as tar:
            members={}
            for member in tar:
                if member.name.endswith("/package.json"):
                    assert member.name not in members,(owner,member.name)
                    members[member.name]=member
            for name in names:
                suffix=name[len(owner)+1:]
                wanted="package/"+suffix+"/package.json"
                member=members.get(wanted)
                assert member and member.isfile() and 0<member.size<1024*1024,(name,"missing bundled manifest")
                with tar.extractfile(member) as f: actual=json.load(f)
                assert actual["version"]==d[name]["version"],(name,actual.get("version"),d[name]["version"])
        print(owner,"verified actual bundle members",len(names))
        # Every node in the actual lock is physically present in these two
        # pinned official archives. npm ci's newer resolver incorrectly
        # asks for a different version of bundled magic-string. Preserve the
        # vendor-published complete dependency layout instead of mutating it.
        install=pathlib.Path(owner)
        assert not install.exists(),install
        with tarfile.open(archive,"r:gz") as tar:
            extracted=pathlib.Path(work)/"verified"
            extracted.mkdir()
            for member in tar.getmembers():
                rel=pathlib.PurePosixPath(member.name)
                assert rel.parts and rel.parts[0]=="package" and ".." not in rel.parts and not rel.is_absolute(),member.name
            # Python data filter rejects devices and symlinks outside tree.
            tar.extractall(extracted,filter="data")
        base=extracted/"package"
        assert base.is_dir() and not base.is_symlink()
        install.parent.mkdir(parents=True,exist_ok=True)
        import shutil
        shutil.move(str(base),str(install))
# Check the actual installed tree against the lock again. No npm install
# scripts, no replacement dependencies, no unsigned dynamic package code.
for name,entry in d.items():
    if not name:continue
    path=pathlib.Path(name)/"package.json"
    assert path.is_file(),(name,"not installed")
    actual=json.loads(path.read_text())
    assert actual["version"]==entry["version"],(name,actual["version"],entry["version"])
    # Npm normally creates these benign local executable links. Recreate
    # only declared bin paths pointing at an actual file in the same package.
    bins=actual.get("bin",{})
    if isinstance(bins,str):bins={actual["name"].rsplit("/",1)[-1]:bins}
    if isinstance(bins,dict):
        package=path.parent.resolve()
        modules=pathlib.Path(name.rsplit("/node_modules/",1)[0])/"node_modules" if "/node_modules/" in name else pathlib.Path("node_modules")
        dest=modules/".bin";dest.mkdir(parents=True,exist_ok=True)
        for executable,relative in bins.items():
            assert executable and "/" not in executable and executable not in {".",".."}
            target=(package/relative).resolve()
            assert target.is_relative_to(package),(name,executable,target)
            # The official rollup-lite bundle is stripped of its standalone
            # CLI; it still contains its locked library. Do not fabricate or
            # substitute an absent CLI. Only create links to shipped files;
            # actual Hvigor execution must succeed using precisely this tree.
            if not target.is_file():
                print("vendor bundle has no standalone bin",name,executable,relative)
                continue
            link=dest/executable
            if not link.exists() and not link.is_symlink():
                link.symlink_to(target)
print("Installed exact vendor-published dependency tree",len(d)-1)
print("bundled entries covered by their verified parent tarball:",bundled)
print("Official Hvigor roots and registry-only locked dependency integrity verified",len(d)-1)
PY
# The verified archive extraction above installs exactly the locked vendor
# tree. Test its CLI itself before downloading the multi-gigabyte SDK.
CLI="$(python3 - <<'PYBIN'
import pathlib,json
root=pathlib.Path("node_modules/@ohos/hvigor")
m=json.loads((root/"package.json").read_text())
p=m.get("bin")
if isinstance(p,dict):p=p.get("hvigorw") or p.get("hvigor")
if not p:
    p=next((x for x in ["bin/hvigor.js","bin/hvigorw.js","bin/hvigorw"] if (root/x).is_file()),None)
assert p,"verified vendor package lacks Hvigor CLI"
target=(root/p).resolve()
assert target.is_relative_to(root.resolve()) and target.is_file()
print(target)
PYBIN
)"
if [[ "$CLI" = *.js || "$CLI" = *.mjs || "$CLI" = *.cjs ]]; then
  node "$CLI" --version | tee ../evidence/hvigor-version-preflight.log
else
  bash "$CLI" --version | tee ../evidence/hvigor-version-preflight.log
fi

cd "$OHOS_PUBLIC_WORK"
NAME=ohos-sdk-windows_linux-public.tar.gz
BASE=https://github.com/openharmony-rs/ohos-sdk/releases/download/v7.0
OFFICIAL=https://repo.huaweicloud.com/openharmony/os/7.0-Release/$NAME.sha256
EXPECTED=130a438cbcddd46a2a5b09ee9925339cddf4cca99223329b860f96a5c72f338f
# Exact independently retrieved official checksum, from the public metadata
# run 52102099783. Also check the official site again when reachable.
if curl -fsSL --connect-timeout 10 --max-time 35 "$OFFICIAL" -o official-checksum.txt; then
  test "$(tr -d '\r\n' < official-checksum.txt)" = "$EXPECTED"
fi
# Mirror splits the unchanged public vendor archive before publishing.
for suffix in aa ab sha256; do
  curl -fL --retry 2 --retry-delay 4 --connect-timeout 30 --max-time 900 "$BASE/$NAME.$suffix" -o "$NAME.$suffix"
done
echo "e75e3c63e62bc0ca696f44205566fbd9b55f7cac34cd2e697e2c55a7d0a69621  $NAME.aa" | sha256sum -c
echo "ec4457844ae794487078050cfd5ac3d3d5ff56da638fbae5c7220e1b98697436  $NAME.ab" | sha256sum -c
echo "b4c36bfc8c35fe56dbd232dbf92895509841086a3905a45605c2df2713462608  $NAME.sha256" | sha256sum -c
test "$(tr -d '\r\n' < "$NAME.sha256")" = "$EXPECTED"
test "$(cat "$NAME.aa" "$NAME.ab" | sha256sum | awk '{print $1}')" = "$EXPECTED"
printf '%s\n' "$EXPECTED" > evidence/original-public-sdk.sha256
# Extract only Linux SDK components from verified archive (not a system image).
cat "$NAME.aa" "$NAME.ab" | python3 -c '
import pathlib,sys,tarfile,shutil
wanted={"ets","js","native","previewer","toolchains"}; found=set()
with tarfile.open(fileobj=sys.stdin.buffer,mode="r|gz") as t:
    for m in t:
        p=pathlib.PurePosixPath(m.name)
        name=p.name.split("-")[0]
        if m.isfile() and "linux" in p.parts and name in wanted and p.name.endswith(".zip") and "-linux-x64-" in p.name:
            assert name not in found and 0<m.size<3_000_000_000,(m.name,m.size)
            with t.extractfile(m) as source,open(name+".zip","xb") as out:
                shutil.copyfileobj(source,out,1024*1024)
            found.add(name);print(m.name,m.size)
assert found==wanted,found
'
rm "$NAME.aa" "$NAME.ab" "$NAME.sha256"
for part in ets js native previewer toolchains; do
  python3 - "$part.zip" <<'PY'
import pathlib,stat,sys,zipfile
with zipfile.ZipFile(sys.argv[1]) as z:
    for i in z.infolist():
        p=pathlib.PurePosixPath(i.filename)
        assert not p.is_absolute() and ".." not in p.parts and "\\" not in i.filename,i.filename
        if stat.S_ISLNK(i.external_attr>>16):
            target=pathlib.PurePosixPath(z.read(i).decode())
            assert not target.is_absolute()
            depth=len(p.parent.parts)
            for piece in target.parts:
                if piece=="..":depth-=1
                elif piece!=".":depth+=1
                assert depth>=0,(i.filename,target)
PY
  sha256sum "$part.zip" >> evidence/sdk-components.sha256
  unzip -q "$part.zip" -d sdk/26.0.0
  rm "$part.zip"
  test -f "sdk/26.0.0/$part/oh-uni-package.json"
  cat "sdk/26.0.0/$part/oh-uni-package.json" | tee "evidence/$part-sdk.json"
done
