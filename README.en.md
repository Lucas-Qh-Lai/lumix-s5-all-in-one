<p align="center">
  <img src="desktop-app/public/logo.svg" width="96" height="96" alt="LumiPrism Logo" />
</p>

<h1 align="center">LUMIX S5 All-in-One <code>v1.1.0</code></h1>

<p align="center">
  <b>Open-Source Modular Plugin Suite &amp; LumiPrism Desktop App for Original Panasonic Lumix DC-S5</b>
</p>

<p align="center">
  <a href="README.md">简体中文</a> | <b>English</b>
</p>

<p align="center">
  <a href="docs/INSTALL_GUIDE.md">📖 Install &amp; Upgrade Guide (incl. Manual Copy)</a> ·
  <a href="docs/REAL_CAMERA_TEST_GUIDE.md">✅ Real-Camera Checklist</a> ·
  <a href="docs/CONFLICT_MATRIX.md">⚖️ Compatibility</a> ·
  <a href="CHANGELOG.md">📝 Changelog</a> ·
  <a href="docs/DEVELOPER_ARCHITECTURE.md">🛠️ Developer Architecture</a>
</p>

---

> [!IMPORTANT]
> **For Original Panasonic Lumix DC-S5 (Official Firmware V2.90 baseline) only.** Not compatible with S5II / S5IIX / S5D.
> In `v1.1.0`, **every enhancement defaults to OFF on first boot** so you can verify each feature one by one on your camera, save your preferred setup, and export/share configuration presets via LumiPrism.

## What's New in `v1.1.0`

- **True Multi-File Modular Plugins**: Flash the lightweight base once; all 8 feature categories live as separate plugin files inside `S5_MODS/` on your SD card. Future upgrades replace only the core and `.S5P` plugins while preserving your existing settings and LUTs.
- **60 FPS Antialiased HD In-Camera Control Center**: Open directly from **Setup → Online Manual**. Features 2bpp antialiased 24px typography + hardware RGB565 GPU caching, **independent native LCD (`960×640`) and EVF (`1024×768`) layouts with zero clipping**, dual-dial page switching, rear-wheel row scrolling, smooth LCD touch & drag, `DISP` 3-line help popups for all 87 options, zero-lag half-press shutter exit, **automatic save on exit**, and **zero-button power-on autoload**.
- **1:1 Synchronized LumiPrism Desktop App**: Step-by-step First-Install & Upgrade wizard (with Manual Copy fallback), exact 1:1 mirror of all 8 in-camera menu pages with inline small-print descriptions, and a 42-format Video Favorites Manager including **3K Open Gate (`2880×1920 3:2 48/50/60p`)**.
- **Instant Factory Safety**: One-tap factory reset inside the camera menu restores every setting cleanly, and you can always flash official Panasonic V2.90 firmware to return to 100% factory stock.

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="LUMIX S5 v1.1.0 In-Camera Control Center Overview" width="100%" />
</p>

---

## Feature Overview (8 Independent Plugins)

| Category | Plugin File | Highlights (Default OFF, Enable As Needed) |
|---|---|---|
| **Video & Audio** | `S5_VID.S5P` | **42-Format Video Favorites Manager**, **true 3K Open Gate (`2880×1920 3:2 48/50/60p`, 12.4–14.8ms readout + still-aspect guard)**, 6K Open Gate (23.98p & 24.00p) / 5.9K / 4K-A 4:3 / C4K 60p 10-bit, unlimited recording time, True 24.00p suite, Super35 4K 48p, ALL-I 13 formats, 10-bit 4:2:2 S&Q, High-Bitrate HEVC & MP4 Lite, 1.25×/1.65× desqueeze, HDMI live enhancements, 24-bit LPCM, Cinema Mode, Global 3D NR off |
| **AF & AI** | `S5_AF.S5P` | AF-C anti-pulsing & balanced tracking + AF-S fast micro-step precision, **11-mode custom AI subject recognition** (`ALL_SUBJECTS` / `VEHICLE` / `WILDLIFE` / `SMALL_EYE` 36-layer QAT models, automatically disables stock Face/Eye ISP & 2-class model so custom AI drives AF focus area directly, live in-camera hot-swap without reboot, auto-hides inside native menus, zero-conflict Touch AF default) |
| **Photo & Burst** | `S5_PHOTO.S5P` | Handheld 96MP stabilized mode (`0x501`), 60s + extended ISO, **6 completely independent stackable burst toggles** (Dial-II dedicated H+, E-Shutter speedup, AF-C mechanical+electronic burst speedup, bracketing speedup, **audible E-Shutter burst click SFX**, 6K Photo 260M short-GOP), Live ND2–ND16, Time-Lapse AE 30s, Dual Native ISO lock, 1.00×–3.00× hybrid crop zoom, natural portrait retouch |
| **Color & Film** | `S5_COLOR.S5P` | **Built-in Exact Mathematical ARRI LogC3 / AWG3 (Slot 14) & ARRI K1S1 Rec.709 Monitoring LUT (Slot 15)**, up to 100 SD `.cube` real-time LUT slots, 4×4 anti-banding dithering, 4-step intensity, dual-LUT chaining, per-PhotoStyle binding, playback anti-double-LUT protection, Fn quick LUT bar, 8 physical film simulations, Polaroid white border & date stamp |
| **Live Photo Studio** | `S5_LIVE.S5P` | **True Live Photos**: active only in Still photo modes (captures 3-second 6K 24p motion clips compatible with iOS / Android / Xiaohongshu), clear on-screen **"Live Mode"** indicator, **never limits normal video recording**, and automatically resets to OFF after reboot; also includes HLG-to-10-bit HEIC and RAW model-tag compatibility |
| **Flash & Pro Monitoring** | `S5_FLASH.S5P` + `S5_MON.S5P` | **Always-On 120Hz LCD+EVF LiveView (halves shutter cadence from 16.7ms to 8.3ms without a flash!)**, TTL pre-flash delay reduction with automatic HSS safety bypass, M/TTL fast burst; hardware Waveform & Vectorscope, **true hardware LCD False Color**, Peaking/Dual-Zebra, Cinema frame guides & timer, 10-point battery % & 3-sensor temps, Synchro Scan, Focus Map, and **Persistent Shutoff Sensor Protection** |
| **Storage, System & Link** | `S5_SYS.S5P` | **Up to 3.77× faster playback switching**, SD power budget upgrade (400/600/800 mA) & faster Slot-1 card init, **Safe Format** (keeps plugins & LUTs safe when formatting photos in-camera), 27-language menu unlock, anti-flicker custom menu wallpaper, 28 custom sounds + one-tap AF beep mute, wired USB-C LUMIX Flow monitor mode, external GPS coordinate tagging |
| **Plugins & Base Info** | Built into Core | Inspect installed base firmware version & variant, **read-only official Camera Info (mechanical shutter count & Samsung/Micron DRAM vendor)**, enable/disable each of the 8 plugins individually, view live status & hit counts, save/reload SD settings, one-tap Factory Reset |

---

## Quick Start (3 Minutes for Photographers)

### Option A: Using LumiPrism Desktop App (Recommended)

1. Download **LumiPrism (macOS / Windows)** from the [Releases page](https://github.com/System114514/lumix-s5-all-in-one/releases) and launch it (Windows builds work out of the box with built-in driver checks—no Python or developer setup required).
2. Insert a formatted SD card into your computer and follow the guided steps in LumiPrism:
   - **Step 1 (Detect)**: Automatically checks whether your camera is on stock firmware, an older `v1.0.x` base, or `v1.1.0`;
   - **Step 2 (Configure)**: Pick your plugins (all switches start OFF by default for safe step-by-step testing) and optionally add `.cube` LUTs, menu wallpapers, or custom sounds;
   - **Step 3 (Deploy)**: Write to SD card with one click and wait for safe auto-eject.
3. **One-Time Base Install**: Make sure your camera battery is **≥ 70%**, insert the SD card into **Slot 1**, and run `Menu → Setup (Wrench) → Version Disp. → Firmware Update`.
4. **Daily Use**: Open the camera menu and select **"Online Manual"** to launch the Control Center. Enable features as you need them!
5. **Future Incremental Updates**: Simply replace the updated `.S5P` file(s) inside `S5_MODS/` on your SD card—no camera reflashing needed.

### Option B: For Developers & AI Coding Agents (Build from Source)

```bash
git clone https://github.com/System114514/lumix-s5-all-in-one.git
cd lumix-s5-all-in-one
python3 -m venv .venv
.venv/bin/pip install capstone unicorn pillow pycryptodome pyusb

# Place your own official Panasonic DC-S5 V2.90 firmware at: work/S5___V29.bin
.venv/bin/python tools/build_all.py

# Run full offline static, boot-integrity, and QEMU verification
.venv/bin/python tests/test_static_guards.py
.venv/bin/python tools/test_boot_integrity.py -v
docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine python3 tests/test_v110_full_qemu.py

# Build & test LumiPrism desktop app
cd desktop-app && npm install && npm run typecheck && npm test && npm run build
```

For full memory maps, ABI v4 specifications, root-cause analyses of all 7 bug fixes, and plugin SDK details, see [🛠️ Developer Architecture](docs/DEVELOPER_ARCHITECTURE.md) and [AGENTS.md](AGENTS.md).

---

## Safety Notes & Disclaimer

- This is a free, open-source community project unaffiliated with Panasonic. Provided "as is" without warranty; use at your own discretion.
- Always use a healthy battery charged to **≥ 50%** during base installation; never power off or remove the SD card mid-update.
- You can reset all settings instantly in-camera or flash official Panasonic V2.90 firmware at any time. See [📖 Install & Upgrade Guide](docs/INSTALL_GUIDE.md) for step-by-step & manual-copy instructions.
- Avoid prolonged continuous recording or overnight operation powered exclusively via USB-C PD to protect internal power circuitry and battery health.
- If anything feels off, power off the camera, remove the SD card, and power back on to immediately run pure stock firmware.

---

## Credits & Upstream Acknowledgments

This project builds on the extraordinary research, plugins, and open-source tools created by the Panasonic Lumix community. Our heartfelt gratitude goes to every upstream project and contributor below:

### Core Firmware, Plugin & Tooling Ecosystem
- **[LumiMod/Luminol](https://github.com/LumiMod/Luminol)** — Core plugin ecosystem and mainline plugins for video, LUTs, SD cards, playback speedup (PR #103), burst speedup (PR #111), digital zoom (PR #85), shutoff protection, language unlock, waveform, and film simulation, plus contributors `LIU-Y-K`, `Ma8967`, `yuntingshanxia`, `cnpg666`, `zwx3143384922`, `liull2023`, `choedak94`, `xibaibaibai`, and others
- **[LumiMod/LumixTool](https://github.com/LumiMod/LumixTool)** — Original `Lumix_Tool` / `s5-emulator` QEMU environment, USB service-mode tooling, and LUT sync interaction
- **[rileydeacon/s5-unlocker](https://github.com/rileydeacon/s5-unlocker)** — 3K Open Gate 48/50/60p, Super35 48p, 1.65×/1.25× desqueeze, True 24p suite, global 3D NR off, Synchro Scan, Gyroflow 500Hz `.gcsv`, False Color, and open plugin SDK research
- **[GialliDev/s5-unlocker](https://github.com/GialliDev/s5-unlocker)** — MOV 24-bit 48 kHz LPCM lossless audio support
- **[CeciliaSong/Luminol-S5D](https://github.com/CeciliaSong/Luminol-S5D)** — 10-point battery curve & 3-sensor temps, Safe Format, Live ND optimizations, and Control Center design
- **[shejicat/Luminol](https://github.com/shejicat/Luminol)** & **[shejicat/Luminol-FormatFactory](https://github.com/shejicat/Luminol-FormatFactory)** — Format Factory, MP4 Lite bitrate profile, and modular categorization
- **[lifewxy/Luminol](https://github.com/lifewxy/Luminol)** — Video AF-C anti-pulsing and focus damping tuning research
- **[huaimin233/DC-S5-Flash-Delay-Fix](https://github.com/huaimin233/DC-S5-Flash-Delay-Fix)** & **[huaimin233/S5-Custom-Menu-Background](https://github.com/huaimin233/S5-Custom-Menu-Background)** — TTL flash delay fix, MBURST, FLASH120, and MBG3 custom menu backgrounds
- **[zhy-666-6/luminol-lut-binding](https://github.com/zhy-666-6/luminol-lut-binding)** — 100-slot SD real-time LUT binding and PhotoStyle mapping

### Reverse Engineering, QEMU Research, Companion Utilities & Connectivity
- **[mide233/lumix_s5_research](https://github.com/mide233/lumix_s5_research)** — Comprehensive DC-S5 engineering handbook, errata audit, peripheral emulation, and hardware safety boundaries (including prolonged USB-C power risk warnings)
- **[williamwu1234/S5-reverse-engineering-core](https://github.com/williamwu1234/S5-reverse-engineering-core)** & **[S5-reverse-engineering](https://github.com/williamwu1234/S5-reverse-engineering)**
- **[yis2014/Lumix_S5](https://github.com/yis2014/Lumix_S5)** / `Lumix_Tool`, **[qh7574/lumix-gen1-fw-key-guide](https://github.com/qh7574/lumix-gen1-fw-key-guide)**, **[ShaoCI-Hz/lumix-fullframe-reverse](https://github.com/ShaoCI-Hz/lumix-fullframe-reverse)**, **[Siegfried82/s5-qemu-research](https://github.com/Siegfried82/s5-qemu-research)**, **[iampaulc/lumix-s5-firmware-tools](https://github.com/iampaulc/lumix-s5-firmware-tools)**
- **[RokiCinema/ROKI-TEMP](https://github.com/RokiCinema/ROKI-TEMP)**, **[lhsheung/LUMIX-LUT-Manager](https://github.com/lhsheung/LUMIX-LUT-Manager)**, **[ybh8341/SongxiaImage-lut](https://github.com/ybh8341/SongxiaImage-lut)**, **[xibaibaibai/S5-LUT-Tag-Converter](https://github.com/xibaibaibai/S5-LUT-Tag-Converter)**, `John Druzbik` (BMCC6K matching LUT & 0% NR contributions)
- External monitoring & connectivity references: **[sapoepsilon/lumix-remote](https://github.com/sapoepsilon/lumix-remote)**, **[BorisPatloch/lumix-monitor](https://github.com/BorisPatloch/lumix-monitor)**, **[bobelmassri-cpu/Lumix-Monitor](https://github.com/bobelmassri-cpu/Lumix-Monitor)**, **[SYZ-0319/Lumix-S5-Tether](https://github.com/SYZ-0319/Lumix-S5-Tether)**, **[velkilllmer/lumix-USB-tether-monitor-android](https://github.com/velkilllmer/lumix-USB-tether-monitor-android)**, **[a2972693369-cloud/lumix-sync-modded](https://github.com/a2972693369-cloud/lumix-sync-modded)**, **[USER-HFC/moment-s5](https://github.com/USER-HFC/moment-s5)**, **[tobiasbrummer/lux-lat-long-log](https://github.com/tobiasbrummer/lux-lat-long-log)**

---

## Disclaimer

This repository contains only open-source code, tools, and documentation—**no official Panasonic firmware binaries are distributed here**. You assume full responsibility when installing or testing third-party plugins on your personal camera.
