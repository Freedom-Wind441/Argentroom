#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# This explicitly reviewed Beta is not a stable release and never moves main.
set -euo pipefail
cd "$(dirname "$0")/../.."
: "${VERSION:?missing tag}" "${RELEASE_SHA:?missing source}" "${PUBLISH:?missing mode}"
branch=refs/heads/release-candidate/v1.5.0-beta.1-reviewed
[[ "$VERSION" == v1.5.0-beta.1 && "$GITHUB_REF" == "$branch" ]]
[[ "$PUBLISH" == true || "$PUBLISH" == false ]]
[[ "$RELEASE_SHA" =~ ^[0-9a-f]{40}$ ]]
python3 tools/release/check_candidate.py --beta --tag "$VERSION"
test "$(git rev-parse HEAD)" = "$RELEASE_SHA"
test "$RELEASE_SHA" = "${GITHUB_SHA:?}"
tag="refs/tags/$VERSION"
refs="$(git ls-remote origin refs/heads/main "$branch" "$tag" "$tag^{}")"
main="$(awk '$2=="refs/heads/main" {print $1}' <<<"$refs")"
head="$(awk -v ref="$branch" '$2==ref {print $1}' <<<"$refs")"
raw="$(awk -v ref="$tag" '$2==ref {print $1}' <<<"$refs")"
peeled="$(awk -v ref="$tag^{}" '$2==ref {print $1}' <<<"$refs")"
test "$main" = 89edfddeeca7ec0d8362cb693882141b8ecf4e09
test "$head" = "$RELEASE_SHA"
if [[ -z "$raw" && "$PUBLISH" == false ]]; then
  echo "Beta preflight: tag not yet created."
elif [[ -z "$raw" || "${peeled:-$raw}" != "$RELEASE_SHA" ]]; then
  echo "::error::Exact reviewed Beta tag missing or moved."
  exit 1
fi
