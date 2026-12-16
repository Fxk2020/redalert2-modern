#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Downloads the combined app's launcher assets (lane P106 round 2: two Oxanium and two IBM Plex fonts, SIL OFL 1.1, and
# stb_truetype.h) from their upstream repositories at the commits cmake/launcher_assets.txt pins, and checks each
# SHA-256. Run it once, by hand (build.sh downloads nothing), then build with RA2_LAUNCHER_ASSETS=<folder>
# (default toolchains/launcher-assets).
#   tools/fetch_launcher_assets.sh [<folder>]
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$root/toolchains/launcher-assets}
mkdir -p "$out"
grep -v '^#' "$root/cmake/launcher_assets.txt" | while read -r name sha url; do
    [ -n "$name" ] || continue
    if [ ! -f "$out/$name" ]; then
        echo "fetch: $name"
        curl -sfL -o "$out/$name.part" "$url"
        mv "$out/$name.part" "$out/$name"
    fi
    got=$( { if command -v shasum >/dev/null 2>&1; then shasum -a 256 "$out/$name"; else sha256sum "$out/$name"; fi; } | awk '{print $1}')
    [ "$got" = "$sha" ] || { echo "fetch: $out/$name has SHA-256 $got, not $sha" >&2; exit 1; }
done
echo "launcher assets in $out"
