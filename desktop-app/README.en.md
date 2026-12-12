<p align="center">
  <img src="public/logo.svg" width="84" height="84" alt="LumiPrism Logo" />
</p>

<h1 align="center">LumiPrism <code>v1.1.0</code></h1>

<p align="center">
  <a href="README.md">简体中文</a> | <b>English</b>
</p>

<p align="center">
  Native macOS &amp; Windows Companion App for Original Panasonic Lumix DC-S5 Modular Plugins, Incremental SD Deployment, Version Detection &amp; Config Sync
</p>

---

## Highlights

1. **Automatic Base & Plugin Version Detection**: Detects whether your camera/SD card is running Stock firmware, legacy `v1.0.x`, or `v1.1.0` (Standard Safe or Permanent Bypass), guiding you to either a full base install or a fast single-plugin update.
2. **8 Independent `.S5P` Plugin Management**: Selectively deploy or replace individual plugins without reflashing the camera. Ships with all feature toggles OFF by default and supports reading back `S5_CC.CFG` from SD cards to export/import JSON presets.
3. **Hardened Windows Experience**:
   - Zero external Python dependency required for end users;
   - Built-in WinUSB driver diagnostics & Zadig quick guide;
   - Reliable SD write verification, genuine safe-eject checking, and clean Windows title-bar spacing.
4. **Media & Rescue Kit**: Manage `.cube` LUTs, custom wallpapers, and sounds alongside read-only health checks and offline recovery guidance.
5. **Complete Community Credits**: Dedicated in-app About & Credits view acknowledging every upstream open-source project and contributor.

## Local Development & Packaging

```bash
npm install
npm run typecheck
npm test
npm run build
# macOS Apple Silicon (arm64 only) DMG:
npm run dist:mac
# Windows x64 NSIS Setup EXE:
npm run dist:win
```

See [RELEASE_CONTRACT.md](RELEASE_CONTRACT.md) for the companion-repository pairing contract with `lumix-s5-all-in-one`.
