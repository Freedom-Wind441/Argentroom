#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT/platform/apple"
target=Argentroom/Assets.xcassets/AppIcon.appiconset
mkdir -p "$target"
# Existing Argentroom artwork; do not invent a new logo or import upstream images.
sips -z 1024 1024 "$ROOT/site/icon.png" --out "$target/AppIcon.png" >/dev/null
cat > "$target/Contents.json" <<'JSON'
{"images":[{"filename":"AppIcon.png","idiom":"universal","platform":"ios","size":"1024x1024"}],"info":{"author":"xcode","version":1}}
JSON
printf '{"info":{"author":"xcode","version":1}}\n' > Argentroom/Assets.xcassets/Contents.json
