> [简体中文](./README.md) | **English**

# LUMIX S5 All-in-One (`v1.1.0`)

**Open-source modular custom firmware suite for Panasonic Lumix DC-S5 & DC-S5D (Stock FW `V2.90`).**

Built on a **single unified base (`S5___V30.bin`) + Core (`S5_MOD.BIN`) + 8 independent `.S5P` plugins** architecture: every feature runs dynamically in RAM with atomic one-click factory reset, and removing the SD card immediately restores pure stock behavior.

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="LumiPrism In-Camera Control Center" width="920" />
</p>

---

## Key Features

- **Video & Audio**
  - Unlocks **6K OG 3:2** (`5952×3968`), **5.9K Full** (`5888×3312`), **3K OG 3:2 48/50/60p** (`2880×1920` full-sensor 2×2 binning, 12.4–14.8 ms readout), **4K-A APS-C 4:3**, **C4K 60p 10-bit**, **True 24.00p**, **400M/200M ALL-I**, and **10-bit 4:2:2 S&Q**.
  - Unlocks native **1080p Full 119.88p / 100.00p PAL** (10-bit HEVC 150 Mbps with native 48 kHz LPCM audio recording).
  - Standalone **Unlimited Video Recording Time** toggle; all 44 MOV formats labeled with clear sensor area tags (`OG 3:2`, `Full`, `APS-C`, `APS-C 4:3`) and in-camera Favorites filtering.
  - 24-bit 48 kHz LPCM MOV audio, Live HDMI / 1080p HDMI lock, Anamorphic Desqueeze (`1.25x` / `1.65x`), V-Log Cinema Mode (0% sharpening/NR), and Global 3D NR OFF.
- **Autofocus & Open-Source AI Subject Detection**
  - AF-C anti-pulsing damping for video, AF-S speed & precision micro-stepping.
  - 11 selectable subject categories (All Subjects, Human/Eye, Cat/Dog, Bird/Eye, All Vehicles, Car/Bus, Motorbike, Airplane, Train, Distant Small Target) powered by hot-swappable v4 36-layer CEVA-XM4 DSP models (`S5_AF/*.BIN`) with direct AF focus-area takeover, multi-subject tap switching, and Tap-to-Track.
- **Photo, Burst & Computational**
  - Handheld 96MP High-Res & 60s/High-ISO extension, Drive Dial II dedicated H+ E-Shutter, independent E-Shutter / AF-C / Bracketing burst speedup toggles, audible E-Shutter burst SFX, 6K Photo 260M Short-GOP boost, 14-bit Live ND (`ND2–ND16`), 30s Time-Lapse AE, Dual Native ISO lock, and `1.00×–3.00×` Hybrid Zoom.
- **Color, Film & Live Photo**
  - Real-time 3D LUT engine (15 built-in incl. **ARRI LogC3 / K1S1** + up to 100 SD `.cube` LUTs), 4×4 Bayer dithering, Dual-LUT chaining, per-PhotoStyle binding, playback anti-double-LUT protection, Fn quick bar, 81-wavelength SpektraFilm simulation, Polaroid frames, and **Portrait Face Beauty**.
  - Still-mode True Live Photo (iOS + MotionPhoto v2 dual format, RAM-only auto-reset on reboot), HLG `.HSP` → 10-bit HDR `.HEIC`, and RW2 S5M2 tag compatibility.
- **Flash, Pro Monitoring & System**
  - TTL pre-flash delay reduction with automatic HSS protection, 120 Hz LiveView, M/TTL flash burst, hardware WFM/Vectorscope, Tally Red Frame & aspect guides, Synchro Scan (`±0.1 Hz`), 500 Hz Gyroflow `.gcsv`, LCD False Color, Focus Map, accurate battery % + 3-point temperatures, and power-off shutter curtain close.
  - **3.77× faster playback**, `400–800 mA` SD slot power, Slot 1 fast probe, Safe Format protection, 27-language unlock, custom menu wallpaper & WAV SFX, USB-C LUMIX Flow monitor, and GPS EXIF injection.
- **LumiPrism In-Camera Control Center**
  - Dual-resolution adaptive UI (Rear LCD `960×640` / EVF `1024×768`), crisp 2bpp 24px antialiased font, RGB565 GPU frame cache, smooth touch tap & drag on LCD with EVF mistouch lockout, per-item `DISP` help, auto-save on exit, and zero-button autoload on boot.

---

## Quick Start

| Scenario | Steps |
|---|---|
| **First-Time Install** (Stock V2.90 camera) | 1. Write unified base `S5___V30.bin` + `S5_MOD.BIN` + `S5_MODS/` + `S5_AF/` to SD card and insert into **Slot 1**<br>2. Turn off Wi-Fi/BT → power OFF, set **Single (S) + P** → hold **`PLAY ▶ + AF-ON`** and power ON into **Service Mode**, then run the one-time USB-C unlock in **LumiPrism**<br>3. **Keep camera ON (do NOT power off!)**, unplug USB, open **Setup → Version Disp. → Version Up** to flash (~3 min) |
| **Routine Upgrade** (Base already installed) | **No PC or Service Mode needed.** Overwrite `S5_MOD.BIN`, `S5_MODS/`, and `S5_AF/` on SD card (keeps existing `S5_CC.CFG` & `LUT/`); to upgrade the base, also copy `S5___V30.bin` and confirm via **Setup → Version Disp. → Version Up** |

See the step-by-step **[Install & Upgrade Guide](docs/INSTALL_GUIDE.en.md)** (including manual copy instructions).

---

## Companion Open-Source Projects

| Project | Description |
|---|---|
| **LumiPrism Desktop App** | [`Lucas-Qh-Lai/lumiprism`](https://github.com/Lucas-Qh-Lai/lumiprism) — Native macOS (Apple Silicon) & Windows app: guided first-time USB unlock & SD install, 1-click upgrades, 1:1 in-camera config editor, custom assets sync, and stock V2.90 recovery |
| **Lumix S5 Open AI AF Models** | [`Lucas-Qh-Lai/lumix-s5-ai-af-models`](https://github.com/Lucas-Qh-Lai/lumix-s5-ai-af-models) — Open-source v4 36-layer CEVA-XM4 subject detection models (`ALL_SUBJECTS.BIN`, `VEHICLE.BIN`, `WILDLIFE.BIN`, `SMALL_EYE.BIN`) plus full training & reverse-engineering tools |

---

## Documentation

| English | 简体中文 | Contents |
|---|---|---|
| [Changelog](CHANGELOG.en.md) | [更新日志](CHANGELOG.md) | Full `v1.1.0` changelog and credits |
| [Install & Upgrade Guide](docs/INSTALL_GUIDE.en.md) | [安装与升级指南](docs/INSTALL_GUIDE.md) | First-time USB-C unlock, routine upgrades, manual copy fallback, key reference & disclaimer |
| [Conflict & Compatibility Matrix](docs/CONFLICT_MATRIX.en.md) | [功能互斥与兼容说明](docs/CONFLICT_MATRIX.md) | Feature interactions and automatic safety guards |
| [Real-Camera Test Guide](docs/REAL_CAMERA_TEST_GUIDE.en.md) | [真机验收与测试清单](docs/REAL_CAMERA_TEST_GUIDE.md) | Step-by-step on-camera verification checklist |
| [Developer Architecture Guide](docs/DEVELOPER_ARCHITECTURE.en.md) | [开发者技术架构手册](docs/DEVELOPER_ARCHITECTURE.md) | ARMv7-A ABI v4 memory map, hardware redlines, cache coherency & plugin SDK |
| [V2 Archive Release Notes](docs/RELEASE_NOTES_V2.en.md) | [V2 历史发布说明](docs/RELEASE_NOTES_V2.md) | Historical V2 changelog |

---

## Disclaimer & Credits

This is an independent, free, open-source community project with no affiliation with Panasonic, supporting **Lumix DC-S5 & DC-S5D (V2.90)**. Real-camera installation and boot testing have verified that following the instructions properly will not brick your camera (ensure battery ≥ 50% and never power off or eject the SD card while flashing). However, we do not guarantee every feature works identically across all lenses, SD cards, or shooting scenarios—please verify features before critical shoots. You use this software at your own risk.

Credits to upstream pioneers: `LumiMod/Luminol`, `rileydeacon/s5-unlocker`, `mide233/lumix_s5_research`, and `GialliDev`. Released under the **MIT License**.
