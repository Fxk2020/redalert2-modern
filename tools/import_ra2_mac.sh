#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Chinese Mac fork, Fxk2020, 2026-12-19.
# One-command macOS (Apple Silicon) setup & Windows Red Alert 2 / Yuri's Revenge importer.
# Designed for both end users and AI coding agents (Antigravity, Claude Code, Codex, Cursor, etc.).
# Strictly read-only on USB drives / external volumes: copies ONLY allowlisted RA2/YR game assets.
set -euo pipefail

APP_NAME="红色警戒2 尤里的复仇.app"
APP_DEST="/Applications/${APP_NAME}"
RELEASE_ZIP_URL="https://github.com/Fxk2020/redalert2-modern/releases/latest/download/RedAlert2-YR-Mac-arm64.zip"
SUPPORT_DIR="${HOME}/Library/Application Support/RA2Native"
RESOLUTION="1920x1200"
SCALING="superhd"
SOURCE_ARG=""
DO_DOWNLOAD=1
DO_LAUNCH=1
DRY_RUN=0
KEEP_SETTINGS=0

usage() {
    cat <<'EOF'
Usage: import_ra2_mac.sh [options]

Options:
  --source <path>       Windows RA2/YR folder or .zip archive (default: auto-scan USB drives & local folders)
  --res <WxH>           Resolution to configure (default: 1920x1200; e.g. 2560x1600)
  --scaling <mode>      Super-resolution mode: superhd | ultra | sharp | smooth | nearest (default: superhd)
  --support-dir <dir>   Override RA2Native data folder (default: ~/Library/Application Support/RA2Native)
  --app-dest <path>     Override app install path (default: /Applications/红色警戒2 尤里的复仇.app)
  --no-download         Do not download the Mac app from GitHub Releases if missing
  --no-launch           Do not open the app after import
  --keep-settings       Keep existing resolution/enhancement settings, only update data_dir
  --dry-run             Detect app & Windows source without copying or modifying anything
  -h, --help            Show this help
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --source) SOURCE_ARG="$2"; shift 2 ;;
        --res) RESOLUTION="$2"; shift 2 ;;
        --scaling) SCALING="$2"; shift 2 ;;
        --support-dir) SUPPORT_DIR="$2"; shift 2 ;;
        --app-dest) APP_DEST="$2"; shift 2 ;;
        --no-download) DO_DOWNLOAD=0; shift ;;
        --no-launch) DO_LAUNCH=0; shift ;;
        --keep-settings) KEEP_SETTINGS=1; shift ;;
        --dry-run) DRY_RUN=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "import_ra2_mac: unknown option: $1" >&2; usage >&2; exit 64 ;;
    esac
done

fail() { printf 'import_ra2_mac: ERROR: %s\n' "$*" >&2; exit 1; }
say()  { printf 'import_ra2_mac: %s\n' "$*"; }

[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] || fail "Apple Silicon Mac (arm64, macOS 13.0+) is required."
for tool in python3 ditto codesign xattr curl; do
    command -v "$tool" >/dev/null 2>&1 || fail "Missing required macOS tool: $tool"
done

TMP_ROOT="$(mktemp -d "${TMPDIR:-/tmp}/ra2-agent-import.XXXXXX")"
trap 'rm -rf "$TMP_ROOT"' EXIT

# ---- Step 1: Locate Windows RA2/YR source (USB drives first, then Downloads/Desktop/Documents/Games) ----
RESOLVED_INFO="$(python3 - "$SOURCE_ARG" "$TMP_ROOT" <<'PY'
import os, subprocess, sys
from pathlib import Path

source_arg = sys.argv[1].strip()
tmp_root = Path(sys.argv[2])

RA2_REQ = ("ra2.mix", "language.mix", "multi.mix", "theme.mix")
YR_REQ = ("ra2md.mix", "langmd.mix", "multimd.mix", "thememd.mix")

def list_lower(d: Path):
    try:
        return {p.name.lower(): p for p in d.iterdir() if p.is_file() and not p.name.startswith("._")}
    except OSError:
        return {}

def check_dir(d: Path):
    files = list_lower(d)
    has_ra2 = all(k in files for k in RA2_REQ) and "game.exe" in files and "binkw32.dll" in files
    has_yr = has_ra2 and all(k in files for k in YR_REQ) and "gamemd.exe" in files
    return has_ra2, has_yr

def find_in_root(root: Path, max_depth: int = 3):
    if root.is_file():
        root = root.parent
    if not root.is_dir():
        return None
    ra2, yr = check_dir(root)
    if yr:
        return (root, True)
    best_ra2 = (root, False) if ra2 else None
    queue = [(root, 0)]
    while queue:
        cur, depth = queue.pop(0)
        if depth >= max_depth:
            continue
        try:
            entries = sorted(cur.iterdir(), key=lambda x: x.name.lower())
        except OSError:
            continue
        for sub in entries:
            if sub.name.startswith(".") or sub.name in ("__MACOSX", "node_modules"):
                continue
            if sub.name.lower().endswith(".app"):
                continue
            try:
                if sub.is_symlink() or not sub.is_dir():
                    continue
            except OSError:
                continue
            ra2, yr = check_dir(sub)
            if yr:
                return (sub, True)
            if best_ra2 is None and ra2:
                best_ra2 = (sub, False)
            if depth + 1 < max_depth:
                queue.append((sub, depth + 1))
    return best_ra2

def unpack_zip(zip_path: Path):
    out = tmp_root / "zip_unpacked"
    out.mkdir(parents=True, exist_ok=True)
    r = subprocess.run(["/usr/bin/ditto", "-x", "-k", str(zip_path), str(out)],
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if r.returncode != 0:
        raise SystemExit(f"ZIP_EXTRACT_FAILED:{r.stderr.strip()}")
    return out

if source_arg:
    p = Path(source_arg).expanduser()
    if not p.exists():
        raise SystemExit(f"SOURCE_NOT_FOUND:{p}")
    if p.is_file() and p.suffix.lower() == ".zip":
        search_root = unpack_zip(p)
        found = find_in_root(search_root, 3)
        kind = "zip"
    else:
        found = find_in_root(p, 3)
        kind = "dir"
    if not found:
        raise SystemExit(f"INVALID_GAME_DIR:{p}")
    print(f"OK\t{kind}\t{'yr' if found[1] else 'ra2'}\t{found[0]}")
    raise SystemExit(0)

# Auto-scan: external volumes under /Volumes first, then common Mac folders.
roots = []
vol_root = Path("/Volumes")
root_dev = os.stat("/").st_dev
if vol_root.is_dir():
    try:
        for entry in sorted(vol_root.iterdir(), key=lambda x: x.name.lower()):
            if entry.name.startswith("."):
                continue
            try:
                st = entry.stat()
                if entry.is_dir() and st.st_dev != root_dev:
                    roots.append(("usb", entry))
            except OSError:
                continue
    except OSError:
        pass

home = Path.home()
for rel in ("Downloads", "Desktop", "Documents", "Games"):
    d = home / rel
    if d.is_dir():
        roots.append(("local", d))

fallback = None
for kind, r in roots:
    found = find_in_root(r, 3)
    if not found:
        continue
    if found[1]:
        print(f"OK\t{kind}\tyr\t{found[0]}")
        raise SystemExit(0)
    if fallback is None:
        fallback = (kind, found[0])

# Also check if a .zip sits directly on a USB drive or ~/Downloads
for kind, r in roots:
    try:
        zips = sorted(p for p in r.iterdir() if p.is_file() and p.suffix.lower() == ".zip"
                      and any(k in p.name.lower() for k in ("ra2", "redalert", "red alert", "yuri", "红警", "尤里")))
    except OSError:
        zips = []
    for z in zips:
        try:
            unpacked = unpack_zip(z)
            found = find_in_root(unpacked, 3)
            if found:
                print(f"OK\t{kind}-zip\t{'yr' if found[1] else 'ra2'}\t{found[0]}")
                raise SystemExit(0)
        except SystemExit:
            continue

if fallback:
    print(f"OK\t{fallback[0]}\tra2\t{fallback[1]}")
    raise SystemExit(0)

raise SystemExit("NOT_FOUND")
PY
)" || {
    rc=$?
    fail "Could not locate a valid Windows Red Alert 2 / Yuri's Revenge folder (requires ra2.mix, language.mix, multi.mix, theme.mix, game.exe, BINKW32.DLL). Plug in the USB drive or pass --source <path>."
}

IFS=$'\t' read -r _status SRC_KIND GAME_EDITION SRC_DIR <<< "$RESOLVED_INFO"
say "Found Windows game folder ($SRC_KIND, edition=$GAME_EDITION): $SRC_DIR"

if [[ "$DRY_RUN" == 1 ]]; then
    say "[dry-run] App target: $APP_DEST (exists=$([[ -d "$APP_DEST" ]] && echo yes || echo no))"
    say "[dry-run] Support dir: $SUPPORT_DIR"
    say "[dry-run] Would import allowlisted RA2/YR files from: $SRC_DIR"
    exit 0
fi

# ---- Step 2: Ensure Mac App is installed in /Applications (download latest Release if missing) ----
if [[ ! -d "$APP_DEST" ]]; then
    if [[ "$DO_DOWNLOAD" == 0 ]]; then
        fail "App not installed at '$APP_DEST' and --no-download was specified."
    fi
    say "Downloading latest macOS Release from GitHub..."
    DL_ZIP="$TMP_ROOT/RedAlert2-YR-Mac-arm64.zip"
    curl -fL --retry 3 --retry-delay 2 -o "$DL_ZIP" "$RELEASE_ZIP_URL"
    DL_STAGE="$TMP_ROOT/app_stage"
    mkdir -p "$DL_STAGE"
    ditto -x -k "$DL_ZIP" "$DL_STAGE"
    APP_CAND="$(find "$DL_STAGE" -maxdepth 2 -name '*.app' -type d | head -n 1)"
    [[ -n "$APP_CAND" && -d "$APP_CAND" ]] || fail "No .app bundle found inside downloaded archive."
    rm -rf "$APP_DEST"
    ditto "$APP_CAND" "$APP_DEST"
    xattr -cr "$APP_DEST" || true
    codesign --verify --deep --strict "$APP_DEST"
    /System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f "$APP_DEST" >/dev/null 2>&1 || true
    say "Installed & verified: $APP_DEST"
else
    xattr -cr "$APP_DEST" 2>/dev/null || true
    codesign --verify --deep --strict "$APP_DEST"
    say "App already installed & verified: $APP_DEST"
fi

# ---- Step 3: Safely copy ONLY allowlisted RA2/YR files & migrate Windows saves (read-only on source) ----
IMPORT_SUMMARY="$(python3 - "$SRC_DIR" "$SUPPORT_DIR" "$RESOLUTION" "$SCALING" "$KEEP_SETTINGS" <<'PY'
import os, re, shutil, sys
from pathlib import Path

src_dir = Path(sys.argv[1]).resolve()
support_dir = Path(sys.argv[2]).expanduser()
resolution = sys.argv[3]
scaling = sys.argv[4]
keep_settings = sys.argv[5] == "1"

dest_dir = support_dir / "GameData"
staging = support_dir / "GameData.importing"
previous = support_dir / "GameData.previous"

EXACT = {
    "game.exe", "gamemd.exe", "binkw32.dll",
    "ra2.mix", "language.mix", "multi.mix", "theme.mix", "wdt.mix",
    "ra2md.mix", "langmd.mix", "multimd.mix", "thememd.mix",
    "subtitle.txt", "subtitlemd.txt",
}
NUMBERED_RE = re.compile(r"^(maps|movies|expand|ecache|elocal|expandmd|mapsmd|movmd|ecachemd|elocalmd)[0-9]+\.mix$")
EXTS = {".mmx", ".map", ".mpr", ".yrm", ".yro", ".fnt", ".ini", ".csf", ".pkt"}

def wanted(name: str) -> bool:
    low = name.lower()
    if low.startswith("._"):
        return False
    if low in EXACT or NUMBERED_RE.match(low):
        return True
    return Path(low).suffix in EXTS

support_dir.mkdir(parents=True, exist_ok=True)
if staging.exists():
    shutil.rmtree(staging)
staging.mkdir(parents=True, exist_ok=True)

# Guard against source inside support_dir/GameData
try:
    src_dir.relative_to(dest_dir.resolve())
    same_dest = True
except ValueError:
    same_dest = False

copied_files = 0
copied_bytes = 0
linked_files = 0
has_yr = False

if same_dest:
    # Already in GameData: just inspect
    for p in dest_dir.iterdir():
        if p.is_file():
            copied_files += 1
            if p.name.lower() == "ra2md.mix":
                has_yr = True
    shutil.rmtree(staging)
else:
    seen = set()
    for p in sorted(src_dir.iterdir(), key=lambda x: x.name.lower()):
        if not p.is_file() or p.is_symlink():
            continue
        if not wanted(p.name):
            continue
        low = p.name.lower()
        if low in seen:
            continue
        seen.add(low)
        if low == "ra2md.mix":
            has_yr = True
        # Preserve original Unicode filename for custom maps (.yrm/.mpr), lowercase core assets
        out_name = p.name if Path(low).suffix in (".yrm", ".mpr") and any(ord(c) >= 128 for c in p.name) else low
        dst_file = staging / out_name
        old_file = dest_dir / out_name
        if old_file.is_file() and old_file.stat().st_size == p.stat().st_size and old_file.stat().st_size > (16 << 20):
            try:
                os.link(old_file, dst_file)
                linked_files += 1
                copied_files += 1
                continue
            except OSError:
                pass
        shutil.copy2(p, dst_file)
        copied_files += 1
        copied_bytes += dst_file.stat().st_size

    if previous.exists():
        shutil.rmtree(previous)
    if dest_dir.exists():
        dest_dir.rename(previous)
    try:
        staging.rename(dest_dir)
    except Exception:
        if previous.exists() and not dest_dir.exists():
            previous.rename(dest_dir)
        raise
    if previous.exists():
        shutil.rmtree(previous)

# Migrate Windows SAVE*.SAV without overwriting existing saves
save_dst = support_dir / ("Game/YR" if has_yr else "Game")
saves_migrated = 0
for p in sorted(src_dir.iterdir(), key=lambda x: x.name.lower()):
    if not p.is_file() or p.is_symlink() or p.name.startswith("._"):
        continue
    if p.suffix.lower() != ".sav":
        continue
    save_dst.mkdir(parents=True, exist_ok=True)
    target = save_dst / p.name
    if not target.exists():
        shutil.copy2(p, target)
        saves_migrated += 1

# Update RA2.INI & YR/RA2MD.INI resolution
m = re.match(r"^(\d+)x(\d+)$", resolution)
res_w, res_h = (int(m.group(1)), int(m.group(2))) if m else (1920, 1200)

def update_ini(ini_path: Path, fallback_name: str):
    ini_path.parent.mkdir(parents=True, exist_ok=True)
    src_lines = []
    if ini_path.is_file():
        src_lines = ini_path.read_text(encoding="latin-1", errors="ignore").splitlines()
    else:
        fb = dest_dir / fallback_name
        if fb.is_file():
            src_lines = fb.read_text(encoding="latin-1", errors="ignore").splitlines()
    out = []
    in_video = have_video = wrote_w = wrote_h = wrote_hi = False
    def flush():
        nonlocal wrote_w, wrote_h, wrote_hi
        if not wrote_w: out.append(f"ScreenWidth={res_w}")
        if not wrote_h: out.append(f"ScreenHeight={res_h}")
        if not wrote_hi: out.append("AllowHiResModes=yes")
        wrote_w = wrote_h = wrote_hi = True
    for line in src_lines:
        s = line.strip()
        if s.startswith("[") and s.endswith("]"):
            if in_video:
                flush()
            in_video = (s.lower() == "[video]")
            have_video = have_video or in_video
            out.append(line)
        elif in_video and s.lower().startswith("screenwidth="):
            out.append(f"ScreenWidth={res_w}"); wrote_w = True
        elif in_video and s.lower().startswith("screenheight="):
            out.append(f"ScreenHeight={res_h}"); wrote_h = True
        elif in_video and s.lower().startswith("allowhiresmodes="):
            out.append("AllowHiResModes=yes"); wrote_hi = True
        else:
            out.append(line)
    if in_video:
        flush()
    if not have_video:
        out.append("[Video]")
        flush()
    ini_path.write_bytes(("\r\n".join(out) + "\r\n").encode("latin-1", errors="ignore"))

if not keep_settings:
    update_ini(support_dir / "Game" / "RA2.INI", "ra2.ini")
    if has_yr:
        update_ini(support_dir / "Game" / "YR" / "RA2MD.INI", "ra2md.ini")

# Update settings file cleanly
settings_path = support_dir / "settings"
kv = {}
order = []
if settings_path.is_file():
    for raw in settings_path.read_text(encoding="utf-8", errors="ignore").splitlines():
        if not raw or raw.startswith("#") or "=" not in raw:
            continue
        k, v = raw.split("=", 1)
        if k not in kv:
            order.append(k)
        kv[k] = v

def set_k(k, v):
    if k not in kv:
        order.append(k)
    kv[k] = v

set_k("data_dir", str(dest_dir))
if not keep_settings:
    set_k("resolution", f"{res_w}x{res_h}")
    set_k("enh_scaling", scaling)
    set_k("enh_hdvehicles", "3")
    set_k("enh_uisize", "1.5")
    set_k("enh_menufill", "fit")
    set_k("enh_controls", "modern")
    set_k("enh_zoomgestures", "on")
    set_k("enh_queuefive", "on")
    set_k("enh_vsync", "on")
    set_k("mac_preset_init", "3")
    set_k("game", "yr" if has_yr else "ra2")
    set_k("fullscreen", "0")
    set_k("launcher", "1")

lines = ['# RA2 settings: key=value lines (docs/PLAYING.md, "The settings file"). Edit with the app closed.']
for k in order:
    lines.append(f"{k}={kv[k]}")
settings_path.write_text("\n".join(lines) + "\n", encoding="utf-8")

mb = copied_bytes / (1024 * 1024)
print(f"files={copied_files} linked={linked_files} copied_mb={mb:.1f} saves={saves_migrated} yr={'yes' if has_yr else 'no'} dest={dest_dir}")
PY
)"
say "Import complete: $IMPORT_SUMMARY"

# ---- Step 4: Launch the Mac App ----
if [[ "$DO_LAUNCH" == 1 ]]; then
    say "Launching $APP_DEST..."
    open "$APP_DEST"
fi

say "ALL DONE! Your USB drive / original folder was never modified and can now be safely ejected."
