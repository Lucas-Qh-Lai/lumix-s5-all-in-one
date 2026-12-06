[中文](README.md) | [English](README.en.md)

# LumiDeck（「光匣」）— LUMIX DC-S5 原生桌面应用

面向初代松下 **Panasonic Lumix DC-S5 (`MC801` / FW V2.90)** 全能开源固件的跨平台桌面端管理向导，遵循 **Apple Design（macOS Sequoia 半透磨砂与系统自适应标题栏）** 规范，支持 **macOS（Apple Silicon / Intel）** 与 **Windows（x64）**，提供 **简体中文 / English** 与 **深色 / 浅色 / 跟随系统** 实时切换。

> [!WARNING]
> **免责声明**：本软件为开源社区技术研究工具，按「现状（AS-IS）」提供，与松下官方无任何关联。严禁分发官方版权固件 `S5___V29.bin`；任何刷机及第 7 页实验性功能操作风险均由用户自行承担。

---

## 核心功能与新版亮点

1. **官方 V2.90 固件一键直达 & 本地 SHA-256 核验**：
   - 零内嵌版权二进制，第 1 页与应急救砖页内置 **[松下官方 V2.90 固件下载直达 (`s5_dl.html`)](https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/ff/dl/s5_dl.html)**，下载解压后本地流式校验用户自备 `S5___V29.bin`（`b2ec4aee...0827e1`）。
   - **Lumix Tool 风格实机图 + 动画按键环指引**：采用实拍机背真机图配脉冲按键环演示（`回放 ▶ + AF-ON`、`Single + P` 档），清晰直观无复杂专业黑话。
2. **无重启安全跳签引导**：醒目红框提示「断开 USB → 拔线 → **切勿关机重启** → 直接进相机菜单更新」。
3. **第 1–6 页稳健模块裁剪 & SD/相册卡顿修复写入**：
   - 使用 Apple 风格滑块开关管理 1–6 页稳健功能（含开机热升级 `0x08AF6018` + 盲探 `0x41->0x21` 缓存修复），自动生成 bit-exact `128 B` `S5_CC.CFG v5` 与 `S5_MODS.LST`，macOS 下自动清理 `._*` 边车文件并做写后 SHA-256 全文件回读校验。
4. **独立「第 7 页 · 实验性功能」隔离菜单（含风险确认锁）**：
   - 将 `AI 追焦增强`、`DJI LiDAR 跟焦`、`Wi-Fi 保持 UHS-II` 独立隔离至专门侧栏页面，默认全关；需先拨开**风险免责确认锁**才可解锁切换，并提供 **一键安全关闭全部实验项** 与 **松下 S9 vs 初代 S5（3K 120fps / Multi-Res Open Gate）硬件边界说明**。
5. **常驻四级「应急救砖工具箱」、独立「技术说明」与 7 页 42 项纯可调控制中心预览**：支持制备 `MC801.upd` 通道 4 冷插电池急救盘，并将晦涩技术说明与未纳入功能边界收纳到独立分页。
6. **「关于与检查更新」页面**：内置作者 `@Lucas-Qh-Lai` 与仓库直达链接、9 个参考上游项目及贡献者致谢卡片，支持一键 **刷新查询 GitHub Release** 并匹配 `.dmg`/`.exe` 直链一键下载更新。

---

## 一键安装包与源码构建（macOS `.dmg` & Windows `.exe`）

### 一键安装包输出（`desktop-app/release/`）
- **macOS (Apple Silicon arm64)**：`LumiDeck-1.0.0-mac-arm64.dmg`（`hdiutil verify` 有效，内含原创 `S5_MOD.BIN` + `MENU_BG.BIN`，零版权原厂镜像残留）。
- **Windows (x64 NSIS 一键安装)**：`LumiDeck-1.0.0-win-x64-Setup.exe`（Windows PE32 NSIS 自解压安装程序）。

### 从源码安装、校验与重新打包（Human & Agent）

```bash
cd desktop-app
npm install --no-audit --no-fund
npm run typecheck
npm test
npm run build

# 打包本机安装程序：
npx electron-builder --mac dmg --arm64
npx electron-builder --win nsis --x64
```

### AI Agent 开发约束

- 纯 TypeScript 核心逻辑位于 `src/core/`（零 Electron 运行时依赖），全部可直接通过 `npm test` 验证：
  - `ccConfigV5.ts` 必须始终保持与主仓 [control_center.c](../src/control_center.c) 完全一致的 128 字节布局和 `cc_cfg_checksum_words` 算法。
  - `electron-builder.yml` 中的 `extraResources` 仅允许打包开源运行库 `S5_MOD.BIN` / `MENU_BG.BIN` / `SHA256SUMS.txt`，严禁把 `S5___V30*.bin` 整包打进桌面安装包。

---

## 致谢

本桌面工具配套主仓 **[Lucas-Qh-Lai/lumix-s5-all-in-one](https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one)**（维护者 **[@Lucas-Qh-Lai](https://github.com/Lucas-Qh-Lai)**），诚挚致谢上游开源社区先驱：`LumiMod/Luminol`、`LumiMod/Lumix_Tool`、`CeciliaSong/Luminol-S5D`、`shejicat/Luminol-FormatFactory`、`zhy-666-6/luminol-lut-binding`、`huaimin233/DC-S5-Flash-Delay-Fix`、`rileydeacon/s5-unlocker`、`williamwu1234/S5-reverse-engineering-core`、`yis2014/Lumix_Tool`，以及 `Siegfried82`、`qh7574`、`ybh8341`、`a2972693369-cloud`、`lhsheung`。
