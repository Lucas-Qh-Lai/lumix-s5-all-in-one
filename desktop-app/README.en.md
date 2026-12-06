[中文](README.md) | [English](README.en.md)

# LumiDeck ("光匣") — Native Desktop App for LUMIX DC-S5

Cross-platform Apple-styled desktop firmware wizard (**macOS Apple Silicon/Intel** with adaptive vibrancy + **Windows x64** `titleBarOverlay`) for **Panasonic Lumix DC-S5 (`MC801` / FW V2.90)** All-in-One Open Firmware V2.

> [!WARNING]
> **Disclaimer**: Independent open-source research software provided AS-IS with zero Panasonic affiliation. Never bundles official copyrighted `S5___V29.bin`. Flashing firmware or enabling Page 7 experimental toggles is strictly at your own risk.

## Highlights

- **1-Click Official V2.90 Download & Lumix Tool-Style Button Ring Guide**: Includes a direct link button to Panasonic's official V2.90 support page (`s5_dl.html`) plus local SHA-256 verification (`b2ec4aee...0827e1`), paired with real Lumix DC-S5 photos and animated button ring callouts (`PLAY + AF ON`, `Single + P`).
- **Consumer-Friendly Language + Dedicated Tech Notes Tab**: Keeps daily setup steps clean without hex jargon, moving hardware ceilings and omitted community patches into a dedicated `Tech Notes & Exclusions` tab.
- **About & GitHub Release Updater Tab**: Shows maintainer `@Lucas-Qh-Lai` and repository links, clickable upstream project/contributor cards, and one-click **Check for Updates** against GitHub Releases (auto-picking `.dmg` / `.exe`).
- **Isolated Dedicated Experimental Tab (Page 7) + Disclaimers**: Physically separates uncalibrated toggles (`af_boost`, `lidareye`, `wifi_uhs2`) behind an explicit risk-acknowledgement lock switch, includes a 1-click **Disable All Experimental** action, and documents the **Lumix S9 3K 120fps / Multi-Res Open Gate vs Original S5 hardware limits**.
- **Apple Design Polish**: Inset Grouped Cards, animated iOS/macOS toggle switches, Lucide icons, immediate pointer-down tactile feedback, full Light/Dark/System & ZH/EN support, and accessible `prefers-reduced-motion` / `prefers-reduced-transparency` rules.
- **Stable Feature Pruning & Verified SD Deployment**: Generates byte-exact 128B `S5_CC.CFG` v5, trims unselected optional assets, strips macOS `._*` sidecars, and verifies every file on SD with SHA-256 readback.
- **One-Click Installers (`desktop-app/release/`)**:
  - `LumiDeck-1.0.0-mac-arm64.dmg` (macOS Apple Silicon DMG, `hdiutil verify` clean)
  - `LumiDeck-1.0.0-win-x64-Setup.exe` (Windows x64 NSIS one-click installer)
  - Strictly copyright-clean (`extraResources` packages only `S5_MOD.BIN`, `MENU_BG.BIN`, and `SHA256SUMS.txt`).

## Build & Package (Human & Agent)

```bash
cd desktop-app
npm install --no-audit --no-fund
npm run typecheck
npm test
npm run build

# Build one-click installers:
npx electron-builder --mac dmg --arm64
npx electron-builder --win nsis --x64
```

## Upstream Credits

Maintained by **[@Lucas-Qh-Lai](https://github.com/Lucas-Qh-Lai)** in **[Lucas-Qh-Lai/lumix-s5-all-in-one](https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one)**. Sincere thanks to `LumiMod`, `williamwu1234`, `rileydeacon`, `huaimin233`, `CeciliaSong`, `shejicat`, `zhy-666-6`, `yis2014`, `Siegfried82`, `qh7574`, `ybh8341`, `a2972693369-cloud`, and `lhsheung`.
