#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Chinese Mac fork, Fxk2020, 2026-12-19.
# Build and package a distributable Apple Silicon (arm64, macOS 13.0+) release of
# Red Alert 2 + Yuri's Revenge into dist/ (DMG, ZIP, SHA256SUMS.txt, RELEASE_NOTES.md).
# Works identically on a local Apple Silicon Mac and on GitHub Actions (macos-15).
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"

SDL_VERSION="${RA2_SDL_VERSION:-3.4.2}"
SDL_SHA256="${RA2_SDL_SHA256:-ef39a2e3f9a8a78296c40da701967dd1b0d0d6e267e483863ce70f8a03b4050c}"
SDL_URL="${RA2_SDL_URL:-https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VERSION}/SDL3-${SDL_VERSION}.tar.gz}"
MAC_MIN="${RA2_MAC_MIN:-13.0}"
BUILD_DIR="${RA2_RELEASE_BUILD:-build/release-mac}"
DIST_DIR="${RA2_DIST_DIR:-dist}"
APP_DISPLAY_NAME="红色警戒2 尤里的复仇"
ASSET_BASE="RedAlert2-YR-Mac-arm64"

NO_BUILD=0
ALLOW_DIRTY=0
TAG_LABEL="${RA2_RELEASE_TAG:-}"
while [[ $# -gt 0 ]]; do
    case "$1" in
        --no-build) NO_BUILD=1; shift ;;
        --allow-dirty) ALLOW_DIRTY=1; shift ;;
        --tag) TAG_LABEL="$2"; shift 2 ;;
        *) echo "usage: $0 [--no-build] [--allow-dirty] [--tag <vX.Y.Z>]" >&2; exit 64 ;;
    esac
done

fail() { printf 'make_mac_release: %s\n' "$*" >&2; exit 1; }
say()  { printf 'make_mac_release: %s\n' "$*"; }

[[ "$(uname -s)" == Darwin && "$(uname -m)" == arm64 ]] || fail "Apple Silicon macOS (arm64) required."
for tool in cmake ninja python3 clang codesign otool lipo ditto hdiutil shasum curl; do
    command -v "$tool" >/dev/null 2>&1 || fail "Missing required tool: $tool"
done

if [[ -n "$(git status --porcelain --untracked-files=no)" ]]; then
    [[ "$ALLOW_DIRTY" == 1 ]] || fail "Working tree has uncommitted changes; commit first or pass --allow-dirty."
    say "WARNING: building from a dirty working tree (--allow-dirty)."
fi

# 1. Prepare SDL3 source tarball (cached under toolchains/, SHA-256 verified)
mkdir -p toolchains
SDL_SRC="${RA2_SDL_SOURCE:-$root/toolchains/SDL3-${SDL_VERSION}}"
if [[ ! -f "$SDL_SRC/CMakeLists.txt" ]]; then
    tarball="$root/toolchains/SDL3-${SDL_VERSION}.tar.gz"
    if [[ ! -f "$tarball" ]]; then
        say "Downloading SDL ${SDL_VERSION} source..."
        curl -fL --retry 3 --retry-delay 2 -o "${tarball}.part" "$SDL_URL"
        mv "${tarball}.part" "$tarball"
    fi
    got_sha="$(shasum -a 256 "$tarball" | awk '{print $1}')"
    [[ "$got_sha" == "$SDL_SHA256" ]] || fail "SDL3 tarball SHA-256 mismatch: expected $SDL_SHA256, got $got_sha"
    say "Extracting SDL ${SDL_VERSION}..."
    tar -xzf "$tarball" -C "$root/toolchains"
fi
[[ -f "$SDL_SRC/CMakeLists.txt" ]] || fail "SDL3 source not found at $SDL_SRC"

# 2. Prepare MinGW-w64 C/Win32 headers (no libstdc++ shadowing Apple libc++)
if [[ -z "${RA2_LLVM_MINGW:-}" ]]; then
    command -v brew >/dev/null 2>&1 || fail "Install Homebrew mingw-w64 or set RA2_LLVM_MINGW."
    headers="$(brew --prefix)/opt/mingw-w64/toolchain-x86_64/x86_64-w64-mingw32/include"
    [[ -f "$headers/windows.h" ]] || fail "Missing MinGW-w64 headers. Run: brew install mingw-w64"
    export RA2_LLVM_MINGW="$root/toolchains/homebrew-mingw-$(basename "$(cd "$headers/../../.." && pwd -P)")"
    python3 - "$headers" "$RA2_LLVM_MINGW" <<'PY'
from pathlib import Path
import sys
src = Path(sys.argv[1]).resolve()
dest = Path(sys.argv[2]) / 'generic-w64-mingw32' / 'include'
for header in sorted(src.rglob('*')):
    relative = header.relative_to(src)
    if 'c++' in relative.parts or not header.is_file():
        continue
    link = dest / relative
    link.parent.mkdir(parents=True, exist_ok=True)
    if link.is_symlink() and link.resolve() == header.resolve():
        continue
    if link.exists() or link.is_symlink():
        raise SystemExit('Unexpected file in generated SDK: ' + str(link))
    link.symlink_to(header)
PY
fi

# 3. Configure and build arm64 Release targeting macOS 13.0+ with source-built SDL3
if [[ "$NO_BUILD" == 0 ]]; then
    say "Configuring CMake (macOS ${MAC_MIN}+, arm64, SDL ${SDL_VERSION} from source)..."
    cmake -S . -B "$BUILD_DIR" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_OSX_ARCHITECTURES=arm64 \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="$MAC_MIN" \
        -DRA2_NATIVE_YR=ON \
        -DRA2_NATIVE_COMBINED=ON \
        -DRA2_SDL_SOURCE="$SDL_SRC" \
        -DRA2_NATIVE_YR_MINGW="$RA2_LLVM_MINGW/generic-w64-mingw32/include"

    say "Building ra2yr-native, ra2-engine, yr-engine..."
    cmake --build "$BUILD_DIR" --target ra2yr-native ra2-engine yr-engine

    say "Packaging RA2YR.app..."
    sh packaging/make_app.sh --one-game "$BUILD_DIR/ra2yr-native" "$BUILD_DIR"
fi

APP_SRC="$BUILD_DIR/RA2YR.app"
[[ -d "$APP_SRC" ]] || fail "Built app not found: $APP_SRC"

# 4. Strict release audit: arch, minos, external dylibs, signature, notices, zero game data
say "Auditing bundle ($APP_SRC)..."
codesign --verify --deep --strict "$APP_SRC"

for bin in \
    "$APP_SRC/Contents/MacOS/RA2" \
    "$APP_SRC/Contents/MacOS/ra2-engine.so" \
    "$APP_SRC/Contents/MacOS/yr-engine.so" \
    "$APP_SRC/Contents/Frameworks/libSDL3.0.dylib"; do
    [[ -f "$bin" ]] || fail "Missing Mach-O in bundle: $bin"
    arch="$(lipo -archs "$bin")"
    [[ "$arch" == "arm64" ]] || fail "Expected arm64 for $bin, got $arch"
    minos="$(otool -l "$bin" | awk '/LC_BUILD_VERSION/{f=1} f&&/minos/{print $2; exit}')"
    [[ "$minos" == "$MAC_MIN" ]] || fail "Expected minos=$MAC_MIN for $bin, got ${minos:-none}"
    bad_deps="$(otool -L "$bin" | tail -n +2 | awk '{print $1}' | grep -Ev '^(/usr/lib/|/System/|@executable_path/|@loader_path/|@rpath/libSDL3)' || true)"
    [[ -z "$bad_deps" ]] || fail "Non-system library linked in $bin:\n$bad_deps"
    printf '  OK  %-24s arch=%s  minos=%s\n' "$(basename "$bin")" "$arch" "$minos"
done

for notice in LICENSE SOURCE.txt THIRD_PARTY.md SDL3-LICENSE.txt; do
    [[ -f "$APP_SRC/Contents/Resources/licenses/$notice" ]] || fail "Missing licence/provenance file: $notice"
done

python3 - "$APP_SRC" <<'PY'
import ast, sys
from pathlib import Path

root = Path.cwd()
src = (root / "tools" / "check_tree.py").read_text(encoding="utf-8")
tree = ast.parse(src)
game_ext, game_names = set(), set()
for node in tree.body:
    if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name):
        if node.targets[0].id == "GAME_EXTENSIONS":
            game_ext = set(ast.literal_eval(node.value))
        elif node.targets[0].id == "GAME_NAMES":
            game_names = set(ast.literal_eval(node.value))

app = Path(sys.argv[1])
bad = []
for p in app.rglob("*"):
    if not p.is_file():
        continue
    low = p.name.lower()
    if low in game_names or p.suffix.lower() in game_ext:
        bad.append(str(p))
if bad:
    raise SystemExit("Game files found in bundle:\n" + "\n".join(bad))
print("  OK  zero game assets in bundle")
PY

# 5. Stage user-friendly DMG + ZIP in dist/
STAGE="$(mktemp -d "${TMPDIR:-/tmp}/ra2-mac-release.XXXXXX")"
trap 'rm -rf "$STAGE"' EXIT

rm -rf "$DIST_DIR"
mkdir -p "$DIST_DIR" "$STAGE/dmg" "$STAGE/zip"

ditto "$APP_SRC" "$STAGE/dmg/${APP_DISPLAY_NAME}.app"
ln -s /Applications "$STAGE/dmg/Applications"

cat > "$STAGE/dmg/安装与使用说明.txt" <<'EOF'
红色警戒 2：尤里的复仇（Mac Apple Silicon 原生中文版）
========================================================

一、安装步骤
1. 将「红色警戒2 尤里的复仇.app」拖入「Applications（应用程序）」文件夹。
2. 由于本应用采用开源社区免费构建、未经 Apple 付费开发者证书公证，首次从网上下载后打开时，
   若 macOS 提示“已损坏”或“无法验证开发者”，请打开「终端」执行下面这一行命令解除下载隔离属性：

   xattr -cr "/Applications/红色警戒2 尤里的复仇.app"

   执行后再双击打开即可（或在「系统设置 → 隐私与安全性」中点击“仍要打开”）。

二、导入你的 Windows 游戏文件（3 种极简方式，任选一种）
本应用仅为开源原生游戏引擎，不包含任何原版游戏数据（.mix / .exe 等版权资源）。
1. 在 Windows 电脑找到红警 2（1.006）/ 尤里的复仇（1.001）安装目录：
   - Steam 版：右键游戏 → 管理 → 浏览本地文件（通常在 steamapps\common\Command & Conquer Red Alert II）
   - 硬盘版：直接包含 game.exe 与 ra2.mix（含尤里则还有 gamemd.exe、ra2md.mix）的文件夹
2. 把整个文件夹拷到 U 盘/移动硬盘，或直接压成 .zip 传到 Mac（无需手动解压）。
3. 打开本应用，任选以下方式导入即可开玩：
   - 方式 A（最快）：直接把游戏文件夹或 .zip 压缩包「拖进启动器窗口」松手！
   - 方式 B：点击启动器里的「导入 ZIP…」或「选择目录…」（支持自动识别嵌套子目录）。
   - 方式 C：插上 U 盘/移动硬盘后点「自动扫描」，识别后点「复制到本机」即可拔盘永久游玩！
   * 使用「导入 ZIP…」或「复制到本机」时，还会自动迁移目录内的 Windows 存档（SAVE*.SAV），原目录全程只读不改动。

三、推荐画质与 Mac 快捷键
- 默认已开启 Mac 超清预设：1920×1200 + Metal FSR 超清实时 GPU 超分着色器 + 3× 高清 3D 载具 + 1.5× 侧边栏。
- 可在启动器「增强设置」中切换 2560×1600 Retina 分辨率或「Metal 极致锐化」模式。
- 双指滑动：平移战场 ｜ 双指捏合 / Option + 滚轮：视野缩放 (0.5x–3x)
- Cmd + 左键：等效右键 ｜ Cmd + F 或 Cmd + 回车：切换全屏 ｜ Cmd + M：最小化

四、开源与免责声明
- 源码仓库：https://github.com/Fxk2020/redalert2-modern (分支 mac-zh)
- 上游项目：https://github.com/meastes/redalert2-modern
- 许可协议：GPL-3.0-or-later（完整许可与第三方声明位于应用包 Contents/Resources/licenses/ 目录）
- 本项目为非官方开源移植，与 Electronic Arts Inc. 无关联。Command & Conquer 与 Red Alert 为 EA 商标。
EOF

ditto "$STAGE/dmg/${APP_DISPLAY_NAME}.app" "$STAGE/zip/${APP_DISPLAY_NAME}.app"
cp "$STAGE/dmg/安装与使用说明.txt" "$STAGE/zip/安装与使用说明.txt"

DMG_OUT="$DIST_DIR/${ASSET_BASE}.dmg"
ZIP_OUT="$DIST_DIR/${ASSET_BASE}.zip"

say "Creating DMG ($DMG_OUT)..."
hdiutil create \
    -volname "$APP_DISPLAY_NAME" \
    -srcfolder "$STAGE/dmg" \
    -ov -format UDZO \
    -imagekey zlib-level=9 \
    "$DMG_OUT" >/dev/null

say "Creating ZIP ($ZIP_OUT)..."
ditto -c -k --sequesterRsrc "$STAGE/zip" "$ZIP_OUT"

say "Generating SHA256SUMS.txt..."
(
    cd "$DIST_DIR"
    shasum -a 256 "${ASSET_BASE}.dmg" "${ASSET_BASE}.zip" > SHA256SUMS.txt
)

COMMIT_SHORT="$(git rev-parse --short HEAD 2>/dev/null || echo unknown)"
COMMIT_FULL="$(git rev-parse HEAD 2>/dev/null || echo mac-zh)"
DMG_SHA="$(awk -v f="${ASSET_BASE}.dmg" '$2==f {print $1}' "$DIST_DIR/SHA256SUMS.txt")"
ZIP_SHA="$(awk -v f="${ASSET_BASE}.zip" '$2==f {print $1}' "$DIST_DIR/SHA256SUMS.txt")"
DMG_SIZE="$(du -h "$DMG_OUT" | awk '{print $1}')"
ZIP_SIZE="$(du -h "$ZIP_OUT" | awk '{print $1}')"

python3 - "$DIST_DIR/RELEASE_NOTES.md" \
    "$MAC_MIN" "$ASSET_BASE" "$APP_DISPLAY_NAME" "$DMG_SIZE" "$ZIP_SIZE" \
    "$SDL_VERSION" "$COMMIT_SHORT" "$COMMIT_FULL" "$TAG_LABEL" "$DMG_SHA" "$ZIP_SHA" <<'PY'
import sys
from pathlib import Path

(
    out_path,
    mac_min,
    asset_base,
    app_name,
    dmg_size,
    zip_size,
    sdl_ver,
    commit_short,
    commit_full,
    tag_label,
    dmg_sha,
    zip_sha,
) = sys.argv[1:]

tag_suffix = f"，标签 `{tag_label}`" if tag_label else ""
notes = f"""## 红色警戒 2 & 尤里的复仇 · Mac 原生中文超清版（Apple Silicon）

原生 ARM64 双引擎合并应用，支持在 **Apple Silicon Mac（M1 / M2 / M3 / M4 / M5，macOS {mac_min}+）** 上以 1:1 逻辑流畅运行《红色警戒 2（1.006）》与《尤里的复仇（1.001）》，并支持在主菜单内一键热切换。

> **重要说明（版权与资源）**：本发布包**仅包含开源原生程序（不含任何原版游戏数据）**。请自备合法取得的 Windows 版《红色警戒 2》/《尤里的复仇》完整文件夹，首次打开应用后选择该目录即可游玩，原文件夹不会被修改。

---

### 核心亮点
- **傻瓜化 Windows 游戏文件导入**：启动器支持 **全窗口拖拽导入**（直接拖入 Windows 游戏文件夹、`game.exe` / `ra2.mix` 或 `.zip` 压缩包免解压自动导入）、**嵌套子目录自动识别**、**一键自动扫描下载/桌面/外接硬盘**、**外接盘一键「复制到本机」**（拔盘也能玩，同步迁移 `SAVE*.SAV` 旧存档），并内置图文《Windows 导入教程》。
- **Apple Silicon Metal FSR1 实时超分引擎**：基于 SDL3 Metal GPU 管线内置 AMD FSR 1.0（EASU 12 点边缘定向各向异性超分 + RCAS 无光晕自适应锐化 + 胶片微对比），并加入 **1px 中文点阵细笔画保护** 与 **3× 体素载具透明通道安全锐化**；启动器内支持在「Metal FSR 超清 / Metal 极致锐化 / 锐利像素 / 柔和抗锯齿 / 邻近像素」间一键切换。
- **高分辨率与大屏优化**：默认 `1920×1200`（支持一键切换至 `2560×1600 Retina`），`1.5×` 侧边栏、`3×` 高清 3D 载具渲染，以及无黑边光晕填充菜单。
- **全中文 Retina 启动器 & 乱码修复**：内置分辨率、超分引擎、操作模式与触控板设置面板；新增兼容 1.006 中文环境 `game.exe` 数据布局，修复 GB18030/UTF-8 自定义地图名乱码。
- **Mac 触控板原生体验**：双指平移、双指捏合缩放（`0.5×–3×`）、`Cmd+左键` 等效右键、`Cmd+F / 回车` 无边框全屏。

---

### 下载与安装（3 步开玩）
1. 下载下方 **`{asset_base}.dmg`**（推荐，{dmg_size}）或 **`{asset_base}.zip`**（{zip_size}）。
2. 双击打开 DMG，将 **「{app_name}.app」** 拖入 **Applications（应用程序）** 文件夹。
3. **首次打开解除 macOS 隔离提示**（因未使用付费 Apple 开发者证书公证，从网络下载后首次打开可能提示“已损坏”或“无法验证开发者”）：打开「终端」粘贴运行下面一行命令即可正常打开：
   ```sh
   xattr -cr "/Applications/{app_name}.app"
   ```
4. **导入 Windows 游戏文件（3 选 1）**：
   - **直接拖拽**：把从 Windows 拷来的红警 2 / 尤里的复仇文件夹，或未解压的 `.zip` 压缩包**直接拖进启动器窗口**即可自动导入。
   - **自动扫描**：插上存有游戏的 U 盘/移动硬盘，点击 **「自动扫描」** → **「复制到本机」**，复制后拔盘也能永久游玩（自动迁移目录内 `SAVE*.SAV` 旧存档）。
   - **手动选择**：点 **「选择目录…」** 或 **「导入 ZIP…」**（详情可随时在启动器内点 **「Windows 导入教程」** 查看）。

---

### 兼容性与校验信息
- **系统要求**：Apple Silicon Mac（arm64），macOS {mac_min} 及以上（内置从源码编译的 SDL {sdl_ver}，无外部 Homebrew 依赖）。
- **构建提交**：[`{commit_short}`](https://github.com/Fxk2020/redalert2-modern/tree/{commit_full})（分支 `mac-zh`{tag_suffix}）
- **SHA-256 校验**：
  - `{asset_base}.dmg`: `{dmg_sha}`
  - `{asset_base}.zip`: `{zip_sha}`

---

### 开源许可与免责声明
- 本分支基于 [meastes/redalert2-modern](https://github.com/meastes/redalert2-modern) 按 **GPL-3.0-or-later** 发布；完整许可、第三方署名与源码版本说明均随附于应用包内 `Contents/Resources/licenses/`。
- 本项目为非官方开源移植，与 Electronic Arts Inc. 无关联。Command & Conquer 和 Red Alert 为 Electronic Arts Inc. 的商标。
"""
Path(out_path).write_text(notes, encoding="utf-8")
PY

say "Release artifacts ready in $DIST_DIR/:"
ls -lh "$DIST_DIR"
cat "$DIST_DIR/SHA256SUMS.txt"
