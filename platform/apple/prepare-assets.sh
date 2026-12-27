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
# Match the darkroom's initial view and opt into the modern screen geometry.
launch=Argentroom/Assets.xcassets/LaunchBackground.colorset
mkdir -p "$launch"
cat > "$launch/Contents.json" <<'JSON'
{"colors":[{"idiom":"universal","color":{"color-space":"srgb","components":{"red":"0.055","green":"0.053","blue":"0.052","alpha":"1.000"}}}],"info":{"author":"xcode","version":1}}
JSON
