<p align="center">
  <img src="public/logo.svg" width="84" height="84" alt="LumiPrism Logo" />
</p>

<h1 align="center">LumiPrism <code>v1.1.0</code></h1>

<p align="center">
  <a href="README.md">简体中文</a> | <b>English</b>
</p>

<p align="center">
  Native macOS &amp; Windows Companion App for Panasonic Lumix DC-S5 &amp; DC-S5D — Guided First-Time Install, One-Click Upgrades, Camera-Mirrored Config &amp; Media Manager
</p>

---

## Key Features

1. **Guided First-Time Install & Routine Upgrades**:
   - **First-Time Install**: Writes the unified `S5___V30.bin` base + modular plugins to SD (Slot 1), guides you into USB Service Mode with an animated rear-button photo for the one-time unlock, and flashes via **Setup → Version Disp. → Version Up** while powered on;
   - **Routine / Legacy Upgrade**: Detects the SD card state and updates `S5_MOD.BIN` plus 8 independent `.S5P` plugins without touching existing settings or needing a USB-C connection.
2. **Camera-Mirrored Control Center Config**: All 8 tabs mirror the in-camera LumiPrism Control Center item-for-item with inline descriptions, reading/writing the 128-byte `S5_CC.CFG` directly with JSON import/export.
3. **Media Manager & Quick Reference**: Manage `.cube` LUTs, custom wallpapers, boot sounds, and AI AF model packs, with built-in **Quick Reference & Disclaimer** and manual SD copy fallback.
4. **Zero-Setup Cross-Platform Packaging**: Native macOS (Apple Silicon `arm64`) and Windows (`x64`) installers with no external Python requirement, WinUSB driver diagnostics, write verification, and safe SD eject checks.

## Download (For Photographers)

Download the installer from [Releases](../../releases):
- **macOS (Apple Silicon)**: `LumiPrism-1.1.0-mac-arm64.dmg`
- **Windows (x64)**: `LumiPrism-1.1.0-win-x64-Setup.exe`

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

> **Compatibility & Real-Camera Note**: Supports Panasonic Lumix DC-S5 & DC-S5D (V2.90). Verified on real hardware that following the instructions properly will not brick your camera; individual features are not guaranteed to work identically in every setup.
