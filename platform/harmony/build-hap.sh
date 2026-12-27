#!/usr/bin/env bash
# Native HarmonyOS NEXT HAP (ARM64 only). Nothing in this script signs or uploads.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
: "${HARMONY_CLT_ROOT:?Set to the official DevEco Command Line Tools extraction directory}"
test -d "$HARMONY_CLT_ROOT/sdk/default" || { echo 'Official HarmonyOS SDK is absent' >&2; exit 2; }
export DEVECO_SDK_HOME="$HARMONY_CLT_ROOT/sdk"
export PATH="$HARMONY_CLT_ROOT/bin:$HARMONY_CLT_ROOT/node/bin:$HARMONY_CLT_ROOT/ohpm/bin:$HARMONY_CLT_ROOT/tools/ohpm/bin:$HARMONY_CLT_ROOT/tools/hvigor/bin:$HARMONY_CLT_ROOT/hvigor/bin:$PATH"
command -v hvigorw || { echo 'Official hvigorw not found in installed CLI; verify the release layout' >&2;exit 2; }
command -v ohpm || { echo 'Official ohpm not found' >&2;exit 2; }
java -version
node --version
hvigorw --version
cd "$ROOT"
python3 prepare-assets.py
ohpm install --all
hvigorw --mode module -p product=default -p module=entry@default -p buildMode=release assembleHap --no-daemon
find entry/build/default/outputs -type f -name '*.hap' -print
HAP="$(find entry/build/default/outputs -type f -name '*unsigned*.hap' | head -1)"
test -n "$HAP" || { echo 'Expected unsigned HAP was not produced; no installable claim' >&2; exit 3; }
python3 - "$HAP" <<'PY'
from pathlib import Path
import zipfile,hashlib,sys
p=Path(sys.argv[1])
with zipfile.ZipFile(p) as z:
    names=z.namelist()
    native=[x for x in names if x.endswith('.so')]
    assert any('/arm64-v8a/' in x and x.endswith('libentry.so') for x in native), native
    assert all('/arm64-v8a/' in x for x in native), native
    assert any(x.endswith('asset-manifest.json') for x in names)
print('UNSIGNED HAP',p,p.stat().st_size,hashlib.sha256(p.read_bytes()).hexdigest())
print('Valid device provisioning and signature required before installation.')
PY
