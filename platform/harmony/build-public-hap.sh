#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Experimental public OpenHarmony compatibility build (API 26 only);
# never declared as an installable HarmonyOS NEXT package.
set -euo pipefail
: "${OHOS_PUBLIC_WORK:?set the verified public toolchain root}"
ROOT="$(cd "$(dirname "$0")" && pwd)"
export OHOS_BASE_SDK_HOME="$OHOS_PUBLIC_WORK/sdk"
export OHOS_SDK_HOME="$OHOS_PUBLIC_WORK/sdk"
export NODE_PATH="$OHOS_PUBLIC_WORK/tools/node_modules"
export PATH="$OHOS_PUBLIC_WORK/tools/node_modules/.bin:$PATH"
export NPM_CONFIG_USERCONFIG="$OHOS_PUBLIC_WORK/tools/.npmrc"
test -d "$OHOS_BASE_SDK_HOME/26.0.0/native"
cd "$ROOT"
# Local N-API declaration package only, not a network dependency.
mkdir -p entry/oh_modules
ln -sfn ../src/main/cpp/types/libentry entry/oh_modules/libentry.so
ln -sfn "$NODE_PATH" node_modules
python3 prepare-assets.py
node --version;java --version
# Discover only a CLI shipped inside the verified installed package.
CLI="$(python3 - "$NODE_PATH/@ohos/hvigor" <<'PY'
import json,pathlib,sys
root=pathlib.Path(sys.argv[1]); d=json.loads((root/"package.json").read_text())
entry=d.get("bin")
if isinstance(entry,dict):
    entry=entry.get("hvigorw") or entry.get("hvigor")
if not entry:
    for p in ["bin/hvigor.js","bin/hvigorw.js","bin/hvigorw"]:
        if (root/p).is_file(): entry=p;break
assert entry,"no vendor Hvigor CLI in package"
p=(root/entry).resolve()
assert p.is_relative_to(root.resolve()) and p.is_file(),p
print(p)
PY
)"
case "$CLI" in
  *.js|*.mjs|*.cjs) cmd=(node "$CLI");;
  *) cmd=(bash "$CLI");;
esac
"${cmd[@]}" --version | tee "$OHOS_PUBLIC_WORK/evidence/hvigor-version.log"
"${cmd[@]}" --mode module -p product=default -p module=entry@default -p buildMode=release assembleHap --no-daemon 2>&1 | tee "$OHOS_PUBLIC_WORK/evidence/hvigor-build.log"
HAP="$(find entry/build/default/outputs -name '*unsigned*.hap' -type f | head -1)"
test -n "$HAP"
# Prove bytecode, ARM64 shared library, real bundled assets, and module name.
python3 - "$HAP" <<'PY'
import zipfile,pathlib,sys,struct,json,hashlib
p=pathlib.Path(sys.argv[1])
with zipfile.ZipFile(p) as z:
    n=z.namelist()
    assert "ets/modules.abc" in n
    native=[x for x in n if x.endswith(".so")]
    assert native and all("/arm64-v8a/" in x or x.startswith("libs/arm64-v8a/") for x in native),native
    entry=next(x for x in native if x.endswith("/libentry.so"))
    data=z.read(entry);assert data[:5]==b"\x7fELF\x02" and struct.unpack_from("<H",data,18)[0]==183
    assert any(x.endswith("asset-manifest.json") for x in n)
    assert any(x.endswith("catalog.json") for x in n)
    m=json.loads(z.read("module.json"))
    print("Module",m.get("app",{}).get("bundleName"),"ARM64 libentry",len(data),"ABC",z.getinfo("ets/modules.abc").file_size)
print("UNSIGNED OpenHarmony compatibility HAP",p.stat().st_size,hashlib.sha256(p.read_bytes()).hexdigest())
PY
cp "$HAP" "$OHOS_PUBLIC_WORK/evidence/Argentroom-OpenHarmony-API26-UNSIGNED.hap"
