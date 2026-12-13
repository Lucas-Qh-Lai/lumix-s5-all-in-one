<p align="center">
  <img src="public/logo.svg" width="84" height="84" alt="LumiPrism Logo" />
</p>

<h1 align="center">LumiPrism <code>v1.1.0</code></h1>

<p align="center">
  <a href="README.md">简体中文</a> | <b>English</b>
</p>

<p align="center">
  Native macOS &amp; Windows Companion App for Original Panasonic Lumix DC-S5 — Guided First-Time Install, One-Click Upgrades, Camera-Mirrored Config &amp; Media Manager
</p>

---

## Key Features

1. **Guided First-Time Install & Routine Upgrades**:
   - **First-Time Install**: Walks through Step 1 USB-C service unlock on stock V2.90, writing the unified `S5___V30.bin` base + modular plugins to SD, and flashing via Playback;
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
- Companion Firmware Repo: `lumix-s5-all-in-one`
