#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Public OpenHarmony 7 SDK, original official archive. No proprietary SDK
# substitution, no unauthorized download and no signing or deployment.
set -euo pipefail
: "${OHOS_PUBLIC_WORK:?set a dedicated empty directory}"
mkdir -p "$OHOS_PUBLIC_WORK"; cd "$OHOS_PUBLIC_WORK"
mkdir -p evidence sdk tools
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
python3 - <<'PY'
import json,urllib.parse
d=json.load(open("package-lock.json"))["packages"]
expected={
 "node_modules/@ohos/hvigor":"sha512-UfUhz5q0EbL5JcQBGCD14glDW0J6eCPCWJ/l/WZx+hUsh0NPK6XcrYkkDm+fsd60zEn3rMkXq/B2J431+Nastw==",
 "node_modules/@ohos/hvigor-ohos-plugin":"sha512-gUkKTA+RS7W/33PdJOyqpMD2YuJkZXxEg2jHzh23XPEqDeQdXoVCJIzlthWTDQd41YeABHh5HqP9JguQadsSTw==",
}
for name,value in expected.items():
    assert d[name]["version"]=="6.26.20" and d[name]["integrity"]==value,name
for name,entry in d.items():
    if not name:continue
    url=urllib.parse.urlparse(entry.get("resolved",""))
    assert url.scheme=="https" and url.hostname in {"registry.npmjs.org","repo.harmonyos.com"},(name,url)
    assert entry.get("integrity","").startswith(("sha512-","sha256-")),(name,entry.get("integrity"))
print("Official Hvigor roots and registry-only locked dependency integrity verified",len(d)-1)
PY
cp package-lock.json ../evidence/hvigor-package-lock.json
npm ci --ignore-scripts --no-audit --no-fund | tee ../evidence/hvigor-install.log
