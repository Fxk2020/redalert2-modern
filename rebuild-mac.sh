#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Chinese Mac fork, Fxk2020, 2026-12-19.
# Prepare Homebrew's C/Win32 headers for the existing combined-app build.
set -euo pipefail
cd "$(dirname "$0")"
fail() { printf 'rebuild-mac: %s\n' "$*" >&2; exit 1; }
[[ $(uname -s) == Darwin && $(uname -m) == arm64 ]] || fail "Use an Apple silicon Mac and an arm64 terminal."
for tool in cmake ninja python3 clang codesign; do
    command -v "$tool" >/dev/null || fail "Missing $tool. Check the prerequisites in README.md."
done
if [[ -z "${RA2_LLVM_MINGW:-}" ]]; then
    command -v brew >/dev/null || fail "Install Homebrew mingw-w64 or set RA2_LLVM_MINGW."
    headers="$(brew --prefix)/opt/mingw-w64/toolchain-x86_64/x86_64-w64-mingw32/include"
    [[ -f "$headers/windows.h" ]] || fail "Missing MinGW-w64 headers. Run brew install mingw-w64."
    # Use a path keyed by the installed version. An upgrade must not leave stale symlinks.
    export RA2_LLVM_MINGW="$PWD/toolchains/homebrew-mingw-$(basename "$(cd "$headers/../../.." && pwd -P)")"
    python3 - "$headers" "$RA2_LLVM_MINGW" <<'PY'
from pathlib import Path
import sys
src = Path(sys.argv[1]).resolve()
dest = Path(sys.argv[2]) / 'generic-w64-mingw32' / 'include'
# The SDK generator consumes C headers. MinGW's libstdc++ tree would shadow Apple's libc++.
for header in sorted(src.rglob('*')):
    relative = header.relative_to(src)
    if 'c++' in relative.parts or not header.is_file():
        continue
    link = dest / relative
    link.parent.mkdir(parents=True, exist_ok=True)
    if link.is_symlink() and link.resolve() == header.resolve():
        continue
    if link.exists() or link.is_symlink():
        raise SystemExit('Unexpected file in the generated SDK: ' + str(link))
    link.symlink_to(header)
PY
fi
if [[ -z "${SDL3_DIR:-}" ]]; then
    command -v brew >/dev/null || fail "Install SDL3 or set SDL3_DIR."
    export SDL3_DIR="$(brew --prefix)/opt/sdl3/lib/cmake/SDL3"
fi
[[ -f "$SDL3_DIR/SDL3Config.cmake" ]] || fail "Run brew install sdl3 or set SDL3_DIR."
# Match build.sh mac-one with system SDL3. The fully qualified paths keep this build offline.
out="${RA2_BUILD_DIR:-build/mac}"
options=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DRA2_NATIVE_YR=ON -DRA2_NATIVE_COMBINED=ON
         -DRA2_SDL_SOURCE= "-DSDL3_DIR=$SDL3_DIR" "-DRA2_NATIVE_YR_MINGW=$RA2_LLVM_MINGW/generic-w64-mingw32/include")
if [[ -n "${RA2_MAC_MIN:-}" ]]; then
    options+=("-DCMAKE_OSX_DEPLOYMENT_TARGET=$RA2_MAC_MIN")
fi
cmake -S . -B "$out" "${options[@]}" "$@"
cmake --build "$out" --target ra2yr-native ra2-engine yr-engine
sh packaging/make_app.sh --one-game "$out/ra2yr-native" "$out"
app="$out/RA2YR.app"
codesign --verify --strict --deep "$app"
printf 'Built and verified: %s\n' "$app"
