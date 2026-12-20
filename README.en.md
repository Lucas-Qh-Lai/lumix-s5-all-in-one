[简体中文](./README.md) | **English**

# LUMIX S5 All-in-One `v1.2.0-beta`

Open-source modular custom firmware for Panasonic Lumix DC-S5 / DC-S5D (official FW `V2.90`) with Luminol `S5P3` interoperability.

Built on a layered architecture: unified base `S5___V30.bin` + hot-swappable core `S5_MOD.BIN` + 8 modular `.S5P` plugins + optional `MODS/` extensions.
All features boot OFF in RAM by default, roll back atomically on demand, and vanish cleanly when the SD card is removed.

> ⚠️ **Beta Prerelease Notice (Limited Hardware Testing — Use with Caution)**  
> `v1.2.0-beta` is a public beta prerelease that has **not** undergone exhaustive real-camera testing. Known bugs remain, and certain features or option combinations **may cause freezes, stutter, or unexpected reboots** (recoverable via battery pull or flashing back official V2.90 firmware). All offline gates pass (56/56 boot-integrity, 179/179 static redline guards, 37/37 ARMv7-A QEMU regressions, host Dual-33³ tests, and 8/8 LumiPrism unit tests), but please **flash and use with caution**, keep an official `S5___V29.bin` restore card ready (battery ≥ 50%), and do not rely on it for critical or commercial shoots.  
> Released under permissive open-source licenses — **experienced developers are warmly welcome to fork, debug, build upon this work, and contribute PRs.**

> 🚫 **Never Cross-Flash**: If your camera previously ran Luminol or another custom base, never flash directly on top of it.
> Restore official `S5___V29.bin` first (SHA-256: `b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1`) and remove old `S5_MOD.BIN`, `S5_CC.CFG`, and `MODS/` from the SD card.

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="LumiPrism v1.2.0 in-camera Control Center" width="920" />
</p>

---

## Highlights in `v1.2.0`

- **Smoother Cold Boot & Rock-Solid UI**: Table-driven CRC32, incremental single-plugin apply, cached `MENU_BG.BIN`/WAV scans, OpenVG context validation, and single-strip `vgFinish()` VRAM fallback pair with 32 px dirty-strip caching (zero uploads on idle) to fix intermittent menu hangs and half-screen rendering.
- **Scrollable Vertical Pickers & Cleaner UI**: Every 4+ option row opens a scrollable vertical picker on `SET`, paired with cleaner copy and less technical clutter.
- **Real AI AF Takeover & Stable Tracking**: Modes 1–10 fully suppress stock hardware face detection and Pipe 2, stop/restart the CEVA-XM4 DSP cleanly when hot-swapping weights, and drive real AF focus via the Focus-Window post-hook. Built-in dual-threshold confidence filtering, highest-confidence default pick, sticky anti-jump locking, and 1 s occlusion memory.
- **Full Bilingual In-Camera UI**: Automatically follows camera language (Simplified Chinese / English) with manual override, covering all 8 pages and all 108 `DISP` help items.
- **Streaming `.cube` & Dual-33³ LUT Engine**: Streams `9³ / 17³ / 33³ / 65³` `.cube` files with a 2 KiB buffer. Chained dual LUTs use 12-bit Q4 Dual-33³ math, cutting Log→Rec.709 mean error by 67.7% vs Dual-17³.
- **Upgraded `v1.2` AI AF Models**: Five dedicated CEVA-XM4 models (All Subjects, Human & Eye, Wildlife, Vehicles, Small Targets) are published in [`lumix-s5-ai-af-models`](https://github.com/Lucas-Qh-Lai/lumix-s5-ai-af-models) and bundled directly in LumiPrism for automatic SD sync.
- **Luminol `S5P3` Interoperability**: Ships 13 optional single-file plugins (all OFF by default), including read-only `PREFLIGHT.S5P`, live `AFTUNE.S5P`, and clearly labeled `[EXP]` experimental plugins.
- **Critical Stability Fixes**: Resolved Handheld 96MP missing-argument bugs, Bank 0/1 cache translation gaps, legacy redline/OSD writes, wrong V2.90 recovery SHA-256, and Windows drive-root `mkdir` errors.

---

## Quick Start

| Workflow | Steps |
|---|---|
| **First-Time Install** | 1. Use LumiPrism to write base, core, plugins, and bundled AI models to SD **Slot 1**<br>2. Turn off Wi-Fi/Bluetooth → switch to `S` + `P` → hold `PLAY ▶ + AF-ON` on power-on for USB Service Mode → run one-time USB-C unlock<br>3. Unplug USB while powered ON, then run **Setup → Version Disp. → Firmware Update** (~3 min) |
| **Routine Upgrade** | Overwrite `S5_MOD.BIN` and `S5_MODS/` via LumiPrism while preserving `S5_CC.CFG` and `LUT/` — no USB required |
| **LUT-Only Minimal** | Apply the one-click **LUT Only** preset in-camera or in LumiPrism to run only the color plugin |

---

## Companion Repositories & Licenses

All three repositories are open-source, commercial-friendly, and provided "as is" with zero liability:

| Project | Repository | License |
|---|---|---|
| Firmware & All-in-One | [`Lucas-Qh-Lai/lumix-s5-all-in-one`](https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one) | MIT License |
| LumiPrism Desktop App | [`Lucas-Qh-Lai/lumiprism`](https://github.com/Lucas-Qh-Lai/lumiprism) | MIT License |
| AI AF Models (CEVA-XM4) | [`Lucas-Qh-Lai/lumix-s5-ai-af-models`](https://github.com/Lucas-Qh-Lai/lumix-s5-ai-af-models) | Apache License 2.0 |

---

## Documentation

- [Changelog](CHANGELOG.en.md) · [Install & Upgrade Guide](docs/INSTALL_GUIDE.en.md) · [Conflict Matrix](docs/CONFLICT_MATRIX.en.md) · [Real-Camera Test Guide](docs/REAL_CAMERA_TEST_GUIDE.en.md) · [Developer Architecture](docs/DEVELOPER_ARCHITECTURE.en.md)

## Disclaimer

Independent community project, unaffiliated with Panasonic Corporation.
Ensure battery ≥ 50% and never cut power or remove the SD card during firmware updates. By using this software, you acknowledge and assume all associated risks.
