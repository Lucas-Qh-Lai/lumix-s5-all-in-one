<p align="center">
  <img src="public/logo.svg" width="84" height="84" alt="LumiPrism Logo" />
</p>

<h1 align="center">LumiPrism <code>v1.1.0</code></h1>

<p align="center">
  <b>简体中文</b> | <a href="README.en.md">English</a>
</p>

<p align="center">
  松下 Lumix DC-S5 / DC-S5D 配套原生桌面客户端 — 首次安装引导、旧版一键升级、机内同款配置与素材管理（macOS / Windows）
</p>

---

## 核心功能

1. **清晰分步引导（首次安装 / 日常更新）**：
   - **首次安装**：先将统一底座 `S5___V30.bin` 与插件写入 SD 卡并插回卡槽 1，再按内置实拍动画指引进入相机 USB 服务模式完成一次解锁，保持开机在机内「设置 → 版本显示 → 版本更新」完成刷入；
   - **日常更新 / 旧版升级**：支持自动识别 SD 卡版本，无损增量更新 `S5_MOD.BIN` 与 8 个独立 `.S5P` 插件，保留既有设置，无需再连电脑。
2. **机内控制中心同款配置**：8 大分类页面与相机内 LumiPrism 控制中心完全一一对应，每项附带简明功能说明，直接读写 SD 卡根目录的 128 字节 `S5_CC.CFG` 并支持 JSON 导入导出。
3. **素材管理与操作速查**：内置 `.cube` LUT、自定义壁纸、开机音效与 AI 对焦模型包管理，并附「操作速查与免责声明」与手动复制 SD 卡备用指引。
4. **跨平台开箱即用**：macOS (Apple Silicon `arm64`) 与 Windows (`x64`) 均无需外装 Python 环境，内置 Windows WinUSB 驱动检测、SD 卡写入校验与安全弹出确认。

## 下载与使用（面向摄影师）

从本仓库 [Releases](../../releases) 下载对应安装包：
- **macOS (Apple Silicon)**: `LumiPrism-1.1.0-mac-arm64.dmg`
- **Windows (x64)**: `LumiPrism-1.1.0-win-x64-Setup.exe`

## 开发者本地构建

```bash
npm install
npm run typecheck
npm test
npm run build
# macOS Apple Silicon (arm64)
npm run dist:mac
# Windows (x64)
npm run dist:win
```

## 相关文档

- [配套发布契约](RELEASE_CONTRACT.md) | [English](RELEASE_CONTRACT.en.md)
- [更新日志](CHANGELOG.md) | [English](CHANGELOG.en.md)
- 配套固件仓库：[`Lucas-Qh-Lai/lumix-s5-all-in-one`](https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one)
- 开源 AI 对焦模型仓：[`Lucas-Qh-Lai/lumix-s5-ai-af-models`](https://github.com/Lucas-Qh-Lai/lumix-s5-ai-af-models)

> **兼容与实机说明**：支持松下 Lumix DC-S5 与 DC-S5D（V2.90）。已通过实机安装与启动测试，按正确步骤操作不会变砖，但不保证所有功能在所有环境下均正常可用。
