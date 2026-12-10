#!/usr/bin/env bash
# Copies the latest PageMind and official CrossPoint X4 Pro firmware next to the site,
# because browsers cannot download GitHub release files directly (no CORS).
# Writes site/firmware/latest.json. Used by the Pages workflow and for local tests.
# Needs: gh (authenticated, or GH_TOKEN), jq, sha256sum or shasum.
set -euo pipefail

cd "$(dirname "$0")"
out=firmware
rm -rf "$out"
mkdir -p "$out"

sha() { if command -v sha256sum >/dev/null; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }
size() { wc -c <"$1" | tr -d ' '; }

# fetch <repo> <asset regex> <key>: newest non-prerelease release with a matching asset
fetch() {
  local repo=$1 pattern=$2 key=$3 tag asset
  tag=$(gh release list -R "$repo" --exclude-pre-releases --exclude-drafts --limit 1 --json tagName -q '.[0].tagName')
  asset=$(gh release view "$tag" -R "$repo" --json assets -q ".assets[].name | select(test(\"$pattern\"))" | head -n1)
  if [ -z "$asset" ]; then echo "no asset matching $pattern in $repo $tag" >&2; exit 1; fi
  gh release download "$tag" -R "$repo" -p "$asset" -D "$out" --clobber
  jq -n --arg v "${tag#v}" --arg f "$asset" --arg s "$(sha "$out/$asset")" --argjson n "$(size "$out/$asset")" \
    '{version: $v, file: $f, size: $n, sha256: $s}' >"$out/$key.json"
  echo "$key: $asset ($tag)"
}

fetch nadeemcite/pagemind '^pagemind-.*-x4pro[.]bin$' pagemind
fetch crosspoint-reader/crosspoint-reader '^crosspoint-.*-x4pro[.]bin$' crosspoint

jq -n --slurpfile p "$out/pagemind.json" --slurpfile c "$out/crosspoint.json" \
  '{pagemind: $p[0], crosspoint: $c[0]}' >"$out/latest.json"
rm "$out/pagemind.json" "$out/crosspoint.json"
cat "$out/latest.json"
