> [简体中文](./CHANGELOG.md) | **English**

# Changelog

All notable changes to **LUMIX S5 All-in-One** (for Panasonic Lumix DC-S5 & DC-S5D · V2.90) are documented here.

---

## [1.1.0] — 2026-12-13

### Architecture & Installation
- **Multi-File Modular Plugin Architecture (ABI v4)**: Split into a unified base `S5___V30.bin` + Core `S5_MOD.BIN` + 8 independent `.S5P` plugins (`S5_MODS/S5_{VID,AF,PHOTO,COLOR,LIVE,FLASH,MON,SYS}.S5P`) so individual modules can be updated without reflashing.
- **Single Unified Base (`S5___V30.bin`)**: After a one-time USB-C unlock during first-time setup, all future routine and base upgrades run directly in-camera via SD card with no PC required.
- **Recommended Default Config & Auto-Save**: Control Center auto-saves to `S5_CC.CFG` (128 B) on exit and auto-loads on boot; ships with 1080p 120p w/ audio and popular 6K/5.9K/3K OG formats unlocked and starred by default.
- **Companion Open-Source Repositories**:
  - Desktop App: [`Lucas-Qh-Lai/lumiprism`](https://github.com/Lucas-Qh-Lai/lumiprism) (macOS Apple Silicon `arm64` + Windows `x64`)
  - AI AF Models: [`Lucas-Qh-Lai/lumix-s5-ai-af-models`](https://github.com/Lucas-Qh-Lai/lumix-s5-ai-af-models)

### Core Features & Hardware Fixes
- **Video & Audio (`S5_VID.S5P`)**:
  - Unlocks 6K OG 3:2, 5.9K Full, 3K OG 3:2 48/50/60p, 4K-A APS-C 4:3, C4K 60p 10-bit, True 24.00p, 400M/200M ALL-I, and 10-bit S&Q;
  - Adds native **1080p Full 119.88p / 100.00p PAL 10-bit HEVC with 48 kHz LPCM audio**;
  - Standalone **Unlimited Video Recording Time** toggle; all 44 MOV modes labeled with sensor area tags (`OG 3:2`, `Full`, `APS-C`, `APS-C 4:3`) and in-camera Favorites filtering.
- **AF Enhancement & Open AI Subject Detection (`S5_AF.S5P`)**:
  - AF-C video anti-pulsing damping and AF-S speed/precision micro-stepping;
  - Hot-swappable v4 36-layer CEVA-XM4 DSP models (`ALL_SUBJECTS`, `VEHICLE`, `WILDLIFE`, `SMALL_EYE`) with 11 selectable categories, direct AF area takeover, multi-subject touch selection, Tap-to-Track, and automatic box hiding in menus/playback.
- **Photo & Burst (`S5_PHOTO.S5P`)**:
  - Drive Dial II dedicated `H+` high-speed E-Shutter, independent E-Shutter / AF-C / Bracketing burst toggles, audible E-Shutter burst SFX, and fix for post-burst screen color striping;
  - Handheld 96MP & 60s exposure, 6K Photo 260M boost, 14-bit Live ND (ND2–ND16), 30s Time-Lapse AE, Dual Native ISO lock, and Hybrid Zoom.
- **Color, Film & Live Photo (`S5_COLOR.S5P` / `S5_LIVE.S5P`)**:
  - 15 built-in LUTs (incl. ARRI LogC3 / K1S1) + up to 100 SD `.cube` LUTs, 4×4 dithering, Dual-LUT chaining, PhotoStyle binding, playback guard, 81-wavelength film sim, Polaroid frames, and **Portrait Face Beauty** under Color & Film;
  - Still-only True Live Photo (completely isolated from video recording, auto-resets on reboot) and HLG `.HSP` → 10-bit `.HEIC`.
- **Flash, Monitoring & System (`S5_FLASH` / `S5_MON` / `S5_SYS`)**:
  - TTL pre-flash reduction with auto HSS guard, 120 Hz LiveView, M/TTL flash burst, hardware WFM/Vectorscope, False Color, 500 Hz Gyroflow, persistent power-off shutter close;
  - **3.77× faster playback** (PR #103), SD power boost, Safe Format, 27 languages, custom wallpapers/SFX, and USB-C LUMIX Flow monitor.
- **Rebuilt LumiPrism Control Center**:
  - Crisp 24px antialiased font + RGB565 GPU frame cache, dual-resolution LCD (`960×640`) & EVF (`1024×768`) adaptation, smooth touch drag, per-item `DISP` help, and half-press shutter instant exit.

### Real-Camera Verification Note
- Verified on real hardware for safe installation and boot: following instructions properly will not brick your camera. Individual features may vary by lens, SD card speed, or scene and are not guaranteed 100% bug-free in every setup.

### Upstream Credits
Thanks to `LumiMod/Luminol`, `LumiMod/LumixTool`, `rileydeacon/s5-unlocker`, `GialliDev/s5-unlocker`, `CeciliaSong/Luminol-S5D`, `shejicat/Luminol`, `lifewxy/Luminol`, `huaimin233`, `zhy-666-6`, `mide233/lumix_s5_research`, `williamwu1234`, `yis2014`, `qh7574`, `ShaoCI-Hz`, `Siegfried82`, `iampaulc`, and all community contributors.

---

## [1.0.x] — Legacy Releases
- `v1.0.1` / `v1.0.0`: Initial monolithic `S5_MOD.BIN` integration and first-generation desktop companion.
