# 🤖 交给 AI Agent 一句话自动部署与导入指南

如果你正在使用 **Antigravity、Claude Code、Codex、Cursor、Gemini CLI、OpenClaw** 等具备终端能力的 AI Agent，**不需要自己手动找路径、输命令或拖文件**——插上存有 Windows 红警 2 的 U 盘/移动硬盘，直接复制下面一句话发给你的 Agent 即可自动搞定！

---

## 一、给用户：直接复制的一句话指令

### 场景 1：U 盘 / 移动硬盘已经插在 Mac 上（最推荐）
> 请按 https://github.com/Fxk2020/redalert2-modern/blob/mac-zh/docs/AGENT-SETUP-ZH.md 执行：帮我下载安装 Mac 原生《红色警戒2：尤里的复仇》，自动扫描我插着的 U 盘/移动硬盘里的 Windows 红警文件，只复制游戏必备文件与旧存档到本机（绝不要修改或删除 U 盘里的任何内容），配好 Metal FSR 超清画质后直接帮我打开游戏。

### 场景 2：你已经把 Windows 游戏文件夹或 `.zip` 拷到 Mac 的下载/桌面目录
> 请按 https://github.com/Fxk2020/redalert2-modern/blob/mac-zh/docs/AGENT-SETUP-ZH.md 执行：帮我装好 Mac 原生红警 2，自动导入我本机下载/桌面目录里的红警文件夹（或 ZIP 压缩包）及旧存档，配好 1920×1200 + Metal FSR 超清后直接帮我启动。

### 场景 3：你只想用现成的 2560×1600 Retina 极致锐化模式
> 请按 https://github.com/Fxk2020/redalert2-modern/blob/mac-zh/docs/AGENT-SETUP-ZH.md 帮我装好红警 2 并从 U 盘导入游戏文件到本机，分辨率设为 2560x1600、画质设为 ultra（Metal 极致锐化），完成后直接启动并告诉我何时可以安全拔掉 U 盘。

---

## 二、给 AI Agent 的标准执行规范（Agent Runbook）

> **Agent Instructions**: Follow these exact steps when a user asks you to install Red Alert 2 / Yuri's Revenge on Apple Silicon macOS and import their Windows files from a USB drive, external SSD, local folder, or `.zip` archive.

### 1. 硬性安全守则（必须遵守）
1. **源目录 / U 盘严格只读**：绝不向用户 U 盘或外接磁盘写入、重命名或删除任何文件。
2. **仅复制白名单游戏文件**：外接硬盘常与照片、文档混放；只允许复制红警 2 / 尤里的复仇游戏文件（`.mix`、`.mmx`、`game.exe`、`gamemd.exe`、`binkw32.dll`、`.csf`、`.fnt`、`.yrm`、`.yro`、`.mpr`、`.map`、`.ini`、`.pkt`、`subtitle*.txt` 与 `*.sav`），**绝不复制无关私人目录或文件**。
3. **验证后再汇报可拔盘**：确认 `codesign --verify --deep --strict`、文件导入完整、应用进程正常启动后，明确告知用户 **现在可以安全弹出 U 盘/移动硬盘**。
4. **合法资源原则**：绝不主动从网络盗版站点下载原版游戏资源；若未检测到 U 盘/本机游戏文件，直接提示用户插好 U 盘或提供路径。

### 2. 一键标准执行命令（推荐直接运行）

本仓库内置了经实测的幂等脚本 [`tools/import_ra2_mac.sh`](../tools/import_ra2_mac.sh)，它会自动完成：**检查并下载最新 macOS Release → 解除下载隔离 (`xattr -cr`) → 扫描 U 盘与常见目录 → 仅复制白名单游戏文件到 `~/Library/Application Support/RA2Native/GameData` → 迁移 Windows `SAVE*.SAV` 存档 → 写入 `1920×1200` + `Metal FSR 超清` 预设 → 启动应用**。

- **从远程一键执行（无需克隆仓库）**：
  ```sh
  curl -fsSL https://raw.githubusercontent.com/Fxk2020/redalert2-modern/mac-zh/tools/import_ra2_mac.sh | bash
  ```
- **或已克隆仓库后本地执行**：
  ```sh
  bash tools/import_ra2_mac.sh
  ```

### 3. 常用参数（按用户要求透传即可）
- 指定目录或 `.zip` 路径：`--source "<path>"`
- 自定义分辨率：`--res 2560x1600`（默认 `1920x1200`）
- 自定义超分档位：`--scaling ultra`（可选 `superhd` / `ultra` / `sharp` / `smooth` / `nearest`，默认 `superhd`）
- 仅先探测 U 盘路径不改动本机：`--dry-run`
- 不自动打开应用：`--no-launch`

示例（远程脚本透传参数）：
```sh
curl -fsSL https://raw.githubusercontent.com/Fxk2020/redalert2-modern/mac-zh/tools/import_ra2_mac.sh | bash -s -- --res 2560x1600 --scaling ultra
```

### 4. 执行后验证与回复模板
运行完成后，Agent 应检查应用是否正常启动：
```sh
ps -axo pid,stat,command | grep '/Applications/红色警戒2 尤里的复仇.app/Contents/MacOS/RA2' | grep -v grep
```
然后向用户简明汇报：
1. 识别到的源目录（含《红警 2》还是双版本《红警 2 + 尤里的复仇》）
2. 导入到本机的文件数、迁移的旧存档数量
3. 当前生效的分辨率与画质模式（如 `1920×1200` + `Metal FSR 超清`）
4. 明确告知：**原 U 盘/移动硬盘全程只读未改动，现在可以安全弹出，应用已打开可直接游玩**。

### 5. 异常情况处理
- **脚本提示未找到有效游戏目录**：列出当前 `/Volumes` 下已挂载磁盘，询问用户 U 盘是否已插稳或让用户告知游戏目录名，再用 `--source` 指定重跑。
- **存在多个红警目录**：先用 `--dry-run` 或检查候选列表，确认优先含《尤里的复仇》的完整版本，或询问用户选哪一个。
- **用户想自己从源码编译而非下载 Release**：改用仓库根目录的 `./rebuild-mac.sh` 编译后再加 `--no-download` 运行 `tools/import_ra2_mac.sh`。
