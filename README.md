# 红色警戒 2 · Mac 中文版

在 Apple 芯片 Mac 上原生运行《红色警戒 2》和《尤里的复仇》。一个中文启动器，可以切换两款游戏，也可以调整分辨率、侧边栏大小和触控板操作。

本分支基于 [meastes/redalert2-modern](https://github.com/meastes/redalert2-modern/tree/f94dd5b19484d2bc6df8466c6ab603965c70b114)，原生引擎和跨平台移植来自上游。这里公开的是 **Mac 中文适配与高清显示改动**。本项目为非官方移植，与 Electronic Arts 无关联，未获其背书。

> **请自备合法取得的 Windows 版游戏文件。** 仓库仅提供源代码和构建依赖说明。游戏程序、地图、音乐、过场、汉化包及存档均需自行准备。游戏内语言取决于你提供的资源。
>
> **新手必看**：详细保姆级教程（下载安装、解除 macOS 安全提示、Windows 文件与存档导入、画质超分调节、快捷键与常见报错排查）请查阅 👉 **[Mac 中文版完整使用指南（docs/USAGE-Mac-ZH.md）](docs/USAGE-Mac-ZH.md)**。

## 🤖 交给 AI Agent 一句话自动安装并导入 U 盘红警（最省事）

如果你在用 **Antigravity / Claude Code / Codex / Cursor / OpenClaw** 等 AI Agent，插上存有 Windows 红警 2 的 U 盘或移动硬盘，**直接复制下面一句话发给 Agent 即可全自动装好并打开**：

> 请按 https://github.com/Fxk2020/redalert2-modern/blob/mac-zh/docs/AGENT-SETUP-ZH.md 执行：帮我下载安装 Mac 原生《红色警戒2：尤里的复仇》，自动扫描我插着的 U 盘/移动硬盘里的 Windows 红警文件，只复制游戏必备文件与旧存档到本机（绝不要修改或删除 U 盘里的任何内容），配好 Metal FSR 超清画质后直接帮我打开游戏。

也可以自己直接打开 Mac「终端」运行同一行一键命令：
```sh
curl -fsSL https://raw.githubusercontent.com/Fxk2020/redalert2-modern/mac-zh/tools/import_ra2_mac.sh | bash
```
完整 Agent 规范、参数（如 `--source` / `--res 2560x1600` / `--scaling ultra` / `--dry-run`）与安全守则见 👉 **[AI Agent 自动部署指南（docs/AGENT-SETUP-ZH.md）](docs/AGENT-SETUP-ZH.md)**。

## 直接下载安装（推荐）

前往本仓库的 [Releases 页面](https://github.com/Fxk2020/redalert2-modern/releases) 下载最新版 **`RedAlert2-YR-Mac-arm64.dmg`**（支持 Apple Silicon M1–M5、**macOS 13.0+**，无需安装 Homebrew 或自行编译）：

1. 打开 DMG，将「红色警戒2 尤里的复仇.app」拖入「应用程序」文件夹。
2. 首次打开若 macOS 提示“无法验证开发者/已损坏”（开源免费构建未经过 Apple 付费公证），在终端执行一次解除下载隔离即可：
   ```sh
   xattr -cr "/Applications/红色警戒2 尤里的复仇.app"
   ```
3. 打开应用，**直接把你的 Windows 红警 2 / 尤里的复仇文件夹（或 `.zip` 压缩包）拖进启动器窗口**即可自动导入开玩！

## 如何将 Windows 本地红警 2 文件导入 macOS 直接使用

无需在 Mac 上装虚拟机或 Wine，只要把 Windows 上的原版游戏目录带到 Mac 即可，全程 **3 步完成**：

### 第 1 步：在 Windows 上找到游戏文件夹
- **Steam 正版（《Command & Conquer: The Ultimate Collection》）**：
  - 在 Steam 库中右键游戏 → **管理 → 浏览本地文件**，默认路径类似：
    `C:\Program Files (x86)\Steam\steamapps\common\Command & Conquer Red Alert II`
- **EA App / 光盘 / 本地硬盘版**：
  - 找到直接包含以下核心文件的文件夹即可（**不需要**带任何 Windows 修改器或私人目录）：
    - 《红色警戒 2（1.006）》必备：`game.exe`、`ra2.mix`、`language.mix`、`multi.mix`、`theme.mix`、`BINKW32.DLL`
    - 《尤里的复仇（1.001）》额外需要：`gamemd.exe`、`ra2md.mix`、`langmd.mix`、`multimd.mix`、`thememd.mix`
    - 如目录里有原版汉化文件（`.csf`、`GAME.FNT`）、自定义地图（`.yrm` / `.mpr`）和 Windows 存档（`SAVE*.SAV`），一并保留即可自动兼容。

### 第 2 步：把文件夹传到 Mac（任选一种）
- **U 盘 / 移动硬盘（最省事）**：直接把整个文件夹拷进 U 盘或移动硬盘，插到 Mac 上。
- **压缩为 `.zip` 传输**：在 Windows 上右键游戏文件夹 → **压缩为 ZIP 文件**，通过网盘 / 局域网 / 微信 / AirDrop 传到 Mac，**到 Mac 后不用手动解压**。

### 第 3 步：在 Mac 启动器一键导入（3 种方式任选）
打开「红色警戒2 尤里的复仇.app」后，支持以下任意一种方式导入：
1. **直接拖拽（最快）**：把文件夹、文件夹内的 `game.exe` / `ra2.mix`，或者整包 **`.zip` 压缩包** 直接拖进启动器窗口松手即可。
   - 即使文件夹多套了一两层子目录（例如 `红警2合集/RA2YR/`），启动器也会自动向内探测定位，不会报错。
   - 拖入 `.zip` 时会在后台自动解压并导入到本机应用目录，完成后原压缩包可直接删除。
2. **插着 U 盘 / 移动硬盘点「自动扫描」**：启动器会自动扫描下载、桌面、文稿及外接磁盘，识别后点击 **「复制到本机」** 即可将必备资源永久复制到 `~/Library/Application Support/RA2Native/GameData`——**之后拔掉 U 盘/移动硬盘也能一直玩，且原盘文件全程只读绝不被修改**。
3. **手动选择**：点击 **「选择目录…」** 或 **「导入 ZIP…」** 选取本地路径。

> **关于 Windows 旧存档**：使用「导入 ZIP…」或「复制到本机」时，启动器会自动将目录里的 `SAVE*.SAV` 同步迁移到 `~/Library/Application Support/RA2Native/Game/YR/`（或 `Game/`），进游戏即可直接读档。

## 在 Mac 上自行编译

使用 Apple 芯片和原生 arm64 终端。先安装 [Xcode 命令行工具](https://developer.apple.com/xcode/resources/) 与 [Homebrew](https://brew.sh/zh-cn/)。如果终端中还没有编译器，先运行 `xcode-select --install` 并完成安装。

```sh
brew install cmake ninja mingw-w64 sdl3
git clone --branch mac-zh https://github.com/Fxk2020/redalert2-modern.git
cd redalert2-modern
./rebuild-mac.sh
open build/mac/RA2YR.app
```

脚本使用 Python 3 和 Homebrew 的 MinGW-w64 头文件，生成 arm64 应用，将 SDL3 打包进应用并验证本地临时签名。构建无需游戏文件，也不会替换「应用程序」里的旧版本。内存紧张时可用 `CMAKE_BUILD_PARALLEL_LEVEL=4 ./rebuild-mac.sh` 限制并行任务数。

## 第一次进入游戏

1. 把完整的游戏安装目录复制到 Mac，放在源码仓库之外。启动应用，点击「选择游戏目录…」，选中直接包含 `game.exe` 和 `ra2.mix` 的文件夹。运行资料片还要有 `gamemd.exe`、`ra2md.mix` 等配套文件。
2. 打开「增强设置」，选择「Mac 推荐超清」可应用 **1920 × 1200**、**Metal FSR 超清**实时 GPU 超分辨率着色器（支持切换「Metal 极致锐化」）、1.5 倍侧边栏和 3 倍载具渲染设置，也可以切换至 **2560 × 1600 Retina** 或原版经典预设。所有画质增强均在渲染阶段实时完成，不改动原版游戏素材与规则。
3. 返回主面板，选择「红色警戒 2」或「尤里的复仇」。本分支新增对一种 1.006 中文环境下的 `game.exe` 数据布局的识别，并修复部分自定义地图名乱码。其他发行版和模组能否运行，请以[版本检查](port/include/ra2port/game_builds.hpp)和实际测试为准。

| Mac 操作 | 效果 |
| --- | --- |
| ⌘ + Return 或 ⌘ + F | 切换全屏 |
| ⌘ + 加号、减号、0 | 放大、缩小、恢复地图缩放 |
| 按住 ⌥ 并双指上下滑动 | 围绕指针位置缩放地图 |
| ⌘ + 单击 | 模拟鼠标右键 |
| ⌘ + M | 最小化窗口 |

配置与存档保存在 `~/Library/Application Support/RA2Native/`，日志在 `~/Library/Logs/RA2Native/`。用过上游版本的玩家会共用这些设置，切换版本前建议备份存档。

## 兼容性、源码及许可

本分支在 Apple M5、macOS 27.2.1 上构建和验证。其他平台的构建方式与已知问题见下方上游说明及[游玩指南](docs/PLAYING.md)。首次构建后得到的是供本机使用的应用，未经过 Apple 公证。

- 中文启动器与输入处理在 [platform/sdl](platform/sdl)，程序版本识别和字符转换在 [port](port)。
- 资料片的地图名修正在 [yr/fixups.json](yr/fixups.json) 中应用，保留上游固定版本的第三方源码及校验清单。
- 代码按 [GPL-3.0-or-later](LICENSE) 发布。第三方项目的署名和授权见 [THIRD_PARTY.md](THIRD_PARTY.md)。Command & Conquer 和 Red Alert 为 Electronic Arts Inc. 的商标。游戏资源不在代码许可证授权范围内。

---

## 上游原始说明 · Upstream README

以下保留上游的构建、测试和移植记录。使用此分支在 Mac 上构建中文版本时，请按照本文开头的步骤操作。

# redalert2-modern

Red Alert 2 and Yuri's Revenge as native apps for the Mac (Apple silicon), iPhone/iPad and Windows (x86_64). Red Alert 2
is built from the **rebuild tree** of
redalert2-decomp: C++ reconstructed from the base Red Alert 2 executable (1.006) and checked there against it
function by function, here compiled by modern clang for arm64 on an SDL3 platform layer. No emulation, Wine,
Rosetta or original code runs.

**You need your own copy of the game.** Nothing of the game is in this repository or in the apps it builds: no
executables, mix files, movies, maps, tables or saves. The apps open with a launcher (Red Alert 2 or Yuri's Revenge, the game folder,
an option to skip it next time) that asks for your installed Red Alert 2 folder the first time (the Mac and Windows:
a folder; iPhone/iPad: the Files picker, copied once into the app) and read the
game's files and the data the original executables store from your own `game.exe` (and `gamemd.exe` for Yuri's Revenge)
at run time. Supported
`game.exe` builds are listed in `port/include/ra2port/game_builds.hpp` (the base 1.006 executable of 4,485,392
bytes, and copies whose data is unchanged, such as the signed 4,489,184-byte no-CD build). The CD check is skipped.

**Playing it:** see [docs/PLAYING.md](docs/PLAYING.md). **Installing on iPhone/iPad:** see [docs/INSTALL-iOS.md](docs/INSTALL-iOS.md).

## What is here

| Path | What |
| --- | --- |
| `vendor/ra2-rebuild/` | the rebuild's `src/` and `include/` at a pinned commit of redalert2-decomp, unchanged, with its `LICENSE.md`, `adopted.csv` (per-file origin), `symbols.tsv` (names and addresses) and `PIN` (commit and SHA-256 of every file) |
| `ra2/` | the Red Alert 2 build on that tree: the generator (`tools/ra2_units.py`), the clang fixups (`fixups.json`, each with its VC6 meaning), native glue for what the rebuild carries neither exact nor as a draft (`glue/`), data binding, the checks (`tests/`) and `ra2.cmake` |
| `port/` | the platform seams: Win32, DirectDraw, DirectSound, Winsock, OLE and the VC6 C runtime the game imports, on POSIX and SDL3 |
| `platform/` | the SDL host (window, input, touch, the first-run setup, the combined app's launcher `platform/sdl/launcher.cpp`, the Enhancements page); `platform/win` is the Windows host (built by `./build.sh windows`, `yr-windows` and `windows-one`; played on Windows 10/11) |
| `vendor/launcher-assets/` | the combined app's launcher fonts (Oxanium, IBM Plex; SIL OFL 1.1, their licences beside them) and `stb_truetype.h`, unchanged, with a `PIN` (upstream URLs at pinned commits, the SHA-256 of every file; `tools/fetch_launcher_assets.sh`) |
| `vendor/ra2-decomp/`, `vendor/tibsun/` | the Yuri's Revenge tree (gibbo101/ra2-decomp) and the TibSun headers it falls back on, at pinned commits, unchanged, each with its `PIN` (`tools/update_yr_vendor.sh`) |
| `yr/` | the Yuri's Revenge port on that tree (`yr.cmake`: generated units, `fixups.json`, `glue/`, data binding, `tests/`), which uses none of Red Alert 2's game code, and the combined app (`combined.cmake`, `combined/`: both games behind one thin host, a toggle in each main menu); also the SDK headers and tools the Red Alert 2 build shares. Notes: `docs/yr-port-notes.md` |
| `cmake/` | the Windows cross-build (llvm-mingw toolchain file, `windows.cmake`) |
| `tools/` | link closure, data binding and layout tools, `update_rebuild.sh` (re-vendor), `check_tree.py` (hygiene) |
| `tests/` | the feature tests the played checks run (scripted input through the real menus) |
| `packaging/` | the Mac app bundle, the iOS bundle audit and device signing, the placeholder icon |
| `docs/ra2-port-notes.md` | the lane-by-lane record of the move onto the rebuild (from the decompilation repository; its paths name that layout; see History) |

Where everything came from, and the licences: `THIRD_PARTY.md`.

Internal names in the Red Alert 2 build keep an `rb`/`RB_` prefix (CMake variables and options such as `RB_DATA_DIR`
and `RB_IDENTITY_SRC`, environment variables such as `RB_IOS_UDID`, the glue files `ra2/glue/rb_*.cpp`, generated
files and the `__rb_init_func` section): it means "built from the rebuild tree". Targets, test names and labels use
`ra2-` (`ra2-native`, `ra2-quick`), as Yuri's Revenge uses `yr-`.

## Building

On a Mac with Apple silicon:

| Command | Result |
| --- | --- |
| `./build.sh mac` | `build/mac/RA2.app`: Red Alert 2 for the Mac |
| `./build.sh ios simulator` | `build/ios-simulator/RA2YR.app`: the iPhone/iPad app, both games in one executable, for the Simulator (home-screen name "RA2"; bundle id `io.github.ra2native.RA2`, the old app's, so its saves, settings and imported files carry over; `-DRA2_ONE_BUNDLE_ID=` names another). `./build.sh ios simulator --ra2`: Red Alert 2 alone, `RA2.app` (bundle id `io.github.ra2native.RA2Single`) |
| `RA2_IOS_TEAM=<team id> ./build.sh ios device` | `build/ios-device/RA2YR.app`, signed for your devices |
| `./build.sh mac-one` | `build/mac/RA2YR.app`: Red Alert 2 and Yuri's Revenge in one Mac app |
| `./build.sh windows` / `yr-windows` | `build/windows/RA2Native.exe` / `YRNative.exe` (each self-contained) |
| `./build.sh windows-one` | `build/windows-one/RA2/`: both games for Windows, `RA2.exe` (the folder is the app) |
| `./build.sh linux` / `linux-one` | on an x86_64 Linux host: `build/linux/ra2-native` / `build/linux-one/ra2yr-native` with `ra2-engine.so` and `yr-engine.so` (needs libc++ and lld; packages and notes: `docs/linux-port-notes.md`; playing: `docs/PLAYING.md` section 7) |
| `./build.sh all` | mac, mac-one, ios simulator, windows, yr-windows and windows-one in turn |
| `packaging/make_release.sh` | `dist/`: the binary release (Mac zip, Windows zip, unsigned iOS .ipa, notes, SHA-256 sums; players: `docs/PLAYING.md`) |

**Linux (x86_64) is built and tested by contributors. The maintainer has not tested it.** It is built from source
with clang, libc++ and lld, and there is no Linux download yet. Its automated checks reach the menus, play skirmishes
and a two-player LAN game, and save and load games. Red Alert 2 saves have gone both ways between Linux and the Mac
and Windows builds, and Yuri's Revenge saves between Linux and the Mac. Some Yuri's Revenge checks still fail on
Linux; `docs/linux-port-notes.md` lists them.

Prerequisites (the script downloads and installs nothing):

- Xcode (for iOS; the command line tools are enough for the Mac), CMake 3.24 or later, Ninja and Python 3
  (`brew install cmake ninja`).
- All builds: the llvm-mingw 20261020 macOS release (`llvm-mingw-20261020-ucrt-macos-universal`,
  github.com/mstorsjo/llvm-mingw) extracted, at `RA2_LLVM_MINGW` or under `toolchains/`. The game's Win32 and
  DirectX headers come from it at build time; nothing of it is copied or linked.
- All builds: the SDL 3.4.2 source, `RA2_SDL_SOURCE` or `toolchains/SDL3-3.4.2.tar.gz` (SHA-256 checked). iOS builds
  it statically into the app; windows-one as the one `SDL3.dll` beside the thin host and the two engine DLLs; the Mac
  as `libSDL3.0.dylib` in the app's Frameworks, with the deployment target `RA2_MAC_MIN` (default 13.0), so the Mac
  app runs on macOS 13 and later (lane P98). `RA2_MAC_SDL=system` uses Homebrew's SDL3 instead (`brew install sdl3`;
  the app then needs the build Mac's macOS).
- Nothing to fetch for the combined apps' launcher: its fonts (Oxanium, IBM Plex Sans and Mono; SIL OFL 1.1) and
  `stb_truetype.h` are vendored in `vendor/launcher-assets` (upstreams and digests in its `PIN`;
  `tools/fetch_launcher_assets.sh` re-pins them or, with `--verify`, checks them against upstream).
- Windows: llvm-mingw (above) is also the cross compiler (`cmake/llvm-mingw-x86_64.cmake`); the executables link libc++
  statically and need only Windows 10 or later. The Windows build's checks (`ctest --test-dir build/windows`, label
  `ra2-wine`, and the YR and one-game rows) run the .exe under Wine when `RA2_NATIVE_WINE` names one, else skip.
- iOS device: your Apple team id in `RA2_IOS_TEAM` (never stored in Git) and a development profile Xcode has made
  that covers the app's bundle id (`io.github.ra2native.RA2` for the combined app,
  `io.github.ra2native.RA2Single` for `--ra2`'s RA2.app; a wildcard profile covers both);
  `packaging/ios_sign.py` signs. Install with `xcrun devicectl device install app --device <udid> build/ios-device/RA2YR.app`.

The Mac and Simulator apps are signed ad hoc; nothing is notarised or signed with a developer identity. The release
(`packaging/make_release.sh`) ships the Mac app ad-hoc signed and the iOS app unsigned, for players to sign with
their own Apple ID (`docs/PLAYING.md`).

### Building on a Windows PC

The Windows targets (`windows`, `yr-windows`, `windows-one`) also build on a Windows 10/11 PC (x86_64). The Mac cross
build above is the one the checks run; a Windows host build makes the same programs. You need:

- llvm-mingw 20261020's Windows release, `llvm-mingw-20261020-ucrt-x86_64` (github.com/mstorsjo/llvm-mingw), extracted;
- the SDL 3.4.2 source, extracted;
- CMake 3.24 or later, Ninja and Python 3 on PATH;
- Git Bash (from Git for Windows) or MSYS2 for `build.sh`; or a plain shell and the CMake commands below.
- Developer Mode on (Settings, System, For developers), or an administrator shell: one build step (the save-layout
  dumps, `ra2/tools/ra2_original_layouts.py`) makes symbolic links in the build folder.

No macOS SDK is needed: where the Mac build asks it which C library headers to leave out of the rewritten Win32 headers,
a Windows host reads the same list from `yr/data/host_c_headers.txt` (`tests/host_paths.py` checks it against the Mac's
SDK). The build's tools find `llvm-nm`, `llvm-cxxfilt` and `clang++` in llvm-mingw's `bin` (`tools/host_tools.py`;
`RA2_NM` and `RA2_CXXFILT` name others).

In Git Bash or MSYS2, from the checkout:

```
export RA2_LLVM_MINGW=C:/ra2/llvm-mingw-20261020-ucrt-x86_64
export RA2_SDL_SOURCE=C:/ra2/SDL3-3.4.2
./build.sh windows-one        # build/windows-one/RA2/
```

Without bash (PowerShell; the same steps `build.sh windows-one` takes):

```
$env:RA2_LLVM_MINGW = "C:/ra2/llvm-mingw-20261020-ucrt-x86_64"
$env:PATH = "$env:RA2_LLVM_MINGW/bin;$env:PATH"
cmake -S . -B build/windows-one -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/llvm-mingw-x86_64.cmake `
      -DRA2_LLVM_MINGW="$env:RA2_LLVM_MINGW" -DRA2_SDL_SOURCE=C:/ra2/SDL3-3.4.2 -DRA2_NATIVE_YR=ON -DRA2_NATIVE_COMBINED=ON
cmake --build build/windows-one --target RA2YRNative ra2yr-native ra2-engine yr-engine
```

The game is `RA2.exe` (target `RA2YRNative`) with `ra2-engine.dll`, `yr-engine.dll` and `SDL3.dll` beside it in `build/windows-one`
(`build.sh` also copies the four, and the licence and source notices, into `build/windows-one/RA2/`). For Red Alert 2 alone:
the same configure without the two `RA2_NATIVE_` options and `--target RA2Native ra2-native` (`build/windows`).
Use forward slashes in the paths given to CMake. The Wine checks do not apply on Windows.

## Running from a build folder

```
RA2_DATA_DIR=<your game folder> ra2/tools/ra2_run.sh --bin build/mac/ra2-native menu 60    # to the main menu
RA2_DATA_DIR=<your game folder> ra2/tools/ra2_ios.sh run <simulator udid> 90                # the Simulator app
RA2_DATA_DIR=<your game folder> ra2/tools/ra2_ios.sh run-imported <simulator udid>          # the device's import path
```

The game never writes to your installation: a test run writes to `--write-dir`; the app keeps its own files in
`~/Library/Application Support/RA2Native` (Mac) or its container (iOS).

## Checks

```
ctest --test-dir build/mac -L static                       # hygiene (no game needed)
ctest --test-dir build/mac -R ra2-native-original-layouts  # save-format field maps (no game needed)
cmake -S . -B build/mac -DRB_DATA_DIR=<your game folder> && ctest --test-dir build/mac -L ra2-quick
```

The played checks (labels `ra2-quick`, `ra2-main`, `ra2-campaign`, `ra2-campaign-won`, `ra2-resaves`, `ra2-chain`; `ra2-ios` with
`-DRB_IOS_UDID=<simulator>`) run the game through its real menus with scripted input and skip (77) without your
game. Frame identity against the decompilation's src-based port (`ra2-identity`, and the differential gate `ra2-gate`:
campaign missions, skirmish set-ups, order scripts, saves both ways; `ra2/tests/ra2_gate.py`) is added only with
`-DRB_IDENTITY_SRC=<its ra2-native>`. What is not the same code as that port, by game area: `docs/differences.md`;
the user's own bug reports checked here: `docs/regressions.md`. `ra2-campaign-won` replays campaign missions won through the step server (the game paused and advanced by ticks for a
scripted or agent player, `ra2/tools/ra2_step.py`, `ra2/glue/stepserver_native.inc`): the recorded inputs and ticks in
`ra2/tests/campaign/`, the win and score screen as the pass. An AddressSanitizer build (`-DRA2_NATIVE_ASAN=ON`, in its own build folder) adds `ra2-asan`: two of those replays,
which must also run with no AddressSanitizer report. A float-cast-overflow build (`-DRA2_NATIVE_UBSAN_FLOAT=ON`, its own folder) adds `ra2-ubsan` (every won replay) and `yr-ubsan` (the YR mission soaks and won replays), which must run with no out-of-range floating-to-integer conversion reported. Yuri's Revenge and the combined app (configure with `-DRA2_NATIVE_YR=ON -DRA2_NATIVE_COMBINED=ON`, as `./build.sh mac-one`
does) add `yr-native-*` (YR alone, all automated runs rather than played: skirmishes, saves in gamemd.exe's format, the start of both campaigns, the enhancements, LAN) and
`one-game-*` (the toggle both ways, saves after a swap, the menus' backdrop); `-DRA2_ONE_IOS_SIM=ON` adds `one-game-ios-*`
(label `one-ios`: the iOS app in the "RA2 Duo Validation" Simulator; any Simulator name works). They read the same installation, which needs
Yuri's Revenge installed. `python3 tools/check_tree.py --game-exe <your game.exe>` also proves that no
piece of the executable's code or resources is in the tree.

## History

The port began on 2026-11-23 as a trial on redalert2-decomp's `ports-on-rebuild` branch (lanes P1 to
P11): the native ports moved from the decompilation's `src/` tree onto its rebuild tree, checked frame for frame
against the src-based port that had been played until then. It moved to this repository at lane P11 and is now the
port; the src-based port (the old port) matters here only for history and for the optional identity checks
(`RB_IDENTITY_SRC`). `docs/ra2-port-notes.md` is that branch's record, kept as written under a short preface.

## Updating the rebuild

`tools/update_rebuild.sh <redalert2-decomp checkout> <commit>` re-vendors `vendor/ra2-rebuild` and rewrites its
`PIN`. Fixups that no longer match stop the configure; fix them, build, and run the played checks before
committing the new pin.

## Licence

GPL-3.0-or-later (`LICENSE`). The vendored rebuild keeps its own notices and `LICENSE.md` (the GPL plus Electronic
Arts' section 7 terms, which grant no right to EA's trademarks). Red Alert 2 is Electronic Arts' game; this
project is not affiliated with or endorsed by Electronic Arts.
