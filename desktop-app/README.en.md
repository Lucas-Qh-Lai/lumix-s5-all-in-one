<p align="center">
  <img src="public/logo.svg" width="84" height="84" alt="LumiPrism Logo" />
</p>

<h1 align="center">LumiPrism <code>v1.2.0-beta</code></h1>

<p align="center">
  <a href="README.md">简体中文</a> | <b>English</b>
</p>

<p align="center">
  Native macOS &amp; Windows Companion App for Panasonic Lumix DC-S5 &amp; DC-S5D — Guided First-Time Install, One-Click Upgrades, Camera-Mirrored Config &amp; Media Manager
</p>

> ⚠️ **Beta Prerelease Notice (Limited Testing — Use with Caution)**: Companion firmware and `v1.2.0-beta` have **not** undergone exhaustive real-camera testing. Known bugs remain and certain scenarios **may cause freezes, stutter, or unexpected reboots** (recoverable via battery pull or official V2.90 restore). Use with caution and keep an official V2.90 restore card ready. **Experienced developers are warmly welcome to fork, debug, and submit PRs.**

---

## Key Features

1. **Guided First-Time Install & Routine Upgrades**:
   - **First-Time Install**: Writes the unified `S5___V30.bin` base + modular plugins to SD (Slot 1), guides you into USB Service Mode with an animated rear-button photo for the one-time unlock, and flashes via **Setup → Version Disp. → Version Up** while powered on;
   - **Routine / Legacy Upgrade**: Detects the SD card state and updates `S5_MOD.BIN`, 8 core `.S5P` plugins, and optional `MODS/*.S5P` (Luminol ABI v3) without touching existing settings or needing a USB-C connection.
2. **Camera-Mirrored Control Center Config (ZH / EN)**: All 8 tabs mirror the in-camera LumiPrism Control Center item-for-item with bilingual toggle, reading/writing the 128-byte `S5_CC.CFG` directly with JSON import/export.
3. **Media Manager & Quick Reference**: Manage `.cube` LUTs (17³/33³/65³ & Dual-LUT), custom wallpapers, boot sounds, and 5 `v1.2` AI AF model packs, with built-in **Quick Reference & Disclaimer** and manual SD copy fallback.
4. **Zero-Setup Cross-Platform Packaging**: Native macOS (Apple Silicon `arm64`) and Windows (`x64`) installers with no external Python requirement, WinUSB driver diagnostics, write verification, and safe SD eject checks.

## Download (For Photographers)

Download the installer from [Releases](https://github.com/Lucas-Qh-Lai/lumiprism/releases):
- **macOS (Apple Silicon)**: `LumiPrism-1.2.0-mac-arm64.dmg`
- **Windows (x64)**: `LumiPrism-1.2.0-win-x64-Setup.exe`

## Local Development & Packaging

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

## Documentation

- [Release & Pairing Contract](RELEASE_CONTRACT.en.md) | [简体中文](RELEASE_CONTRACT.md)
- [Changelog](CHANGELOG.en.md) | [简体中文](CHANGELOG.md)
- Companion Firmware Repo: [`Lucas-Qh-Lai/lumix-s5-all-in-one`](https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one)
- Open AI AF Models Repo: [`Lucas-Qh-Lai/lumix-s5-ai-af-models`](https://github.com/Lucas-Qh-Lai/lumix-s5-ai-af-models)

> **Beta Notice & License**: `v1.2.0-beta` has **not** undergone exhaustive real-camera testing — **known bugs remain and certain scenarios may cause freezes, stutter, or unexpected reboots**. Please use with caution and keep an official V2.90 restore card ready. Released under the permissive [**MIT License**](LICENSE) (free commercial use, modification, and redistribution permitted, provided "as is" without warranty or liability); **experienced developers are warmly welcome to fork, debug, and submit PRs.** Supports Panasonic Lumix DC-S5 & DC-S5D (V2.90); not affiliated with Panasonic Corporation.
