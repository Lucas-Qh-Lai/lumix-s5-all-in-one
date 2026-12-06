[中文](README.md) | [English](README.en.md)

# LUMIX DC-S5 Open Companion App V2

Cross-platform desktop companion wizard (**macOS Apple Silicon/Intel** with adaptive light/dark UI + **Windows x64**) for **Panasonic Lumix DC-S5 (`MC801` / FW V2.90)** All-in-One Open Firmware V2.

## Highlights

- **Official V2.90 SHA-256 Verifier**: Zero embedded Panasonic binaries; hashes user-supplied `S5___V29.bin` (`b2ec4aee...0827e1`) locally.
- **Interactive SVG Camera Diagrams**: Clear top/rear illustrations guiding `P` mode + `Single` drive + `PLAY + AF ON` USB service mode (`04DA:2370`).
- **Real-Hardware Verified No-Reboot Bypass Alert**: Highlights the mandatory unplug-without-reboot sequence before running menu firmware update.
- **Feature Pruning & Verified SD Deployment**: Encodes byte-exact 128-byte `S5_CC.CFG` v5 (`CcDiskCfg`), trims unselected optional assets (`MENU_BG.BIN`, `LUT/`, `SOUNDS/`), purges macOS `._*` AppleDouble files, and verifies every written file via SHA-256 readback.
- **Always-On 4-Tier Rescue Toolbox**: Generates SHA-256 verified `MC801.upd` SD recovery cards plus Channel-4 cold-battery blind-flash instructions.

## Build & Test (Human & Agent)

```bash
cd desktop-app
npm install --no-audit --no-fund
npm run typecheck
npm test
npm run build
```

## Upstream Credits

Built atop the Panasonic Lumix open firmware research of `LumiMod`, `williamwu1234`, `rileydeacon`, `huaimin233`, `CeciliaSong`, `shejicat`, `yis2014`, and `Siegfried82`.
