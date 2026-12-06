[中文](README.md) | [English](README.en.md)

# Panasonic Lumix DC-S5 (FW V2.90) All-in-One Open Firmware · V2

> **6 Categorized Pages · 42 In-Camera Features · Cross-Platform Desktop Companion App (Guided Wizard + Pruning) · Thin Safe Resident Base + Hot-Loaded `S5_MOD.BIN` · 10/10 Offline QEMU/Unicorn Suites**

---

## Live QEMU OpenVG Control Center & Desktop App Previews

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="Control Center 6-Page Overview" width="100%"/>
</p>

| Page 1: Video & Cinema | Page 2: Computational Photo | Page 3: Live LUT & Formats |
| :---: | :---: | :---: |
| <img src="docs/screenshots/cc_page1.png" width="290"/> | <img src="docs/screenshots/cc_page2.png" width="290"/> | <img src="docs/screenshots/cc_page3.png" width="290"/> |
| **Page 4: Flash & Preview** | **Page 5: Monitor & Hardware** | **Page 6: System & Diagnostics** |
| <img src="docs/screenshots/cc_page4.png" width="290"/> | <img src="docs/screenshots/cc_page5.png" width="290"/> | <img src="docs/screenshots/cc_page6.png" width="290"/> |

| S5II-Style Bottom Live LUT Bar (`Fn` Key) | Cross-Platform Desktop Companion App |
| :---: | :---: |
| <img src="docs/screenshots/cc_lut_bar.png" width="440"/> | <img src="docs/screenshots/desktop_app_overview.png" width="440"/> |

---

## 1. Feature Highlights (42 In-Camera Toggles + Desktop Companion)

- **Page 1 — Video & Cinema**: **6K Open Gate (3:2)**, **True 24.00p**, **CinemaScope (CS6K/CS4K/UHD Wide/CS3K)** isolated from OG overflow, **13 ALL-I presets (up to 400M/200M)**, **10-bit 1080p S&Q (`0x0026`)**, **265Mbps 5.9K HEVC** clamped safely by the **91 MiB HEVC pool guard**, **Cinema Mode** 12-halfword zero sharpening/NR, and hardware-level block of broken **5.4K OG (`0x00EF/0x00F0`)**.
- **Page 2 — Computational Photo & Languages**: **Handheld 96MP (`0x501` 8-frame IBIS, blocking deadlocking `0x502`)** + `60s` extended exposure, **Electronic Live ND (`ND2-ND16`)**, **30s Timelapse AE priority**, atomic **`LDREX/STREX` Dual Native ISO lock**, RAM-only **27-language menu unlock**, plus `[Experimental]` AI AF Boost & DJI LiDAR toggles (default OFF).
- **Page 3 — Live LUT & Format Factory**: **100 SD Card 3D LUTs** (`.cube`/`.vlt`) with **0%–100% strength blending**, S5II-style `Fn` quick bar, `0x866AE770` playback double-LUT fix, **FMTFAC** (HLG->10-bit HEIC, S5->S5M2 RW2, 3s Live Photo), and mutually protected **SpektraFilm [Beta]**.
- **Page 4 — Flash & EVF Speedup**: **Adaptive TTL v4.5** (`110–130ms -> 19–35ms`, turn OFF for HSS), **MBURST v1.4** (`3.55 -> 6.66 fps` manual flash burst fix in dedicated `0x86378700` cave), **120fps Flash EVF** + DFD guard, and **`Fn2` live ambient exposure preview**.
- **Page 5 & 6 — Monitoring, Hardware Safety & Customization**: OpenVG **Waveform / Vectorscope**, **Cinema HUD** with live motherboard **NTC temperature**, power-off dust curtain (`shutoff`), **SD 600/800mA current & Slot-1 blind-probe fix** (strictly avoiding `0x063C1982` and dangerous `SDR104`), `MBG3` custom menu wallpaper, 28 custom WAV slots, and **1-click atomic Reset-All**.
- **Cross-Platform Desktop Companion (`desktop-app/`)**: Official V2.90 SHA-256 verification, SVG top/rear camera service-mode guides, no-reboot bypass alerts, feature pruning + byte-exact `128 B` `S5_CC.CFG` v5 generator, macOS `._*` cleaner with SHA-256 readback check, and **Channel-4 `MC801.upd` rescue SD builder**.

---

## 2. Quick Deployment & Installation

> **Target & Honest Verification Status**: Built strictly for original **Panasonic DC-S5 (`MC801` / FW `V2.90`)**. Never flash onto S5M2/S1. All firmware & config encoders pass **10 offline QEMU/Unicorn/Boot Integrity suites (`all_passed: true`, `hardware_tested: false`)**.

1. **Desktop Companion Wizard (`desktop-app/`)**: Run `cd desktop-app && npm install && npm run dev`, verify your official `S5___V29.bin` SHA-256 (`b2ec4aee...0827e1`), choose `S5___V30_stock_ecdsa.bin` (recommended), customize modules & deploy to Slot-1 SD card.
2. **USB Bypass (No Reboot!)**: Put camera in **`P` mode + `Single` drive**, hold `PLAY + AF ON` on power-on (`04DA:2370`), apply bypass → **Clean Disconnect → Unplug USB → DO NOT power off or pull battery → Menu → Setup → Version → Firmware Update**.
3. **4-Tier Recovery**: Reset-All in Control Center (L1) → Delete `A:\S5_MOD.BIN` or auto 2-crash **Safe Mode** (L2) → `tools/recover.py --apply` (L3) → **Channel-4 `MC801.upd` cold-battery blind flash** (L4: pull battery -> Self-Timer -> Switch ON -> hold `AF-ON+PLAY` -> insert battery).

---

## 3. Technical Details, Safety Guards & Verification

- **Mode-A ABI v3**: `0x06280000..0x064759BE` 100% untouched stock; non-leaf physical key entry `0x06642F5C`; full **`DCCIMVAC (c7,c14,1)` + `ICIALLUIS` + `dsb sy` + `isb`** cache coherency; `S5BootGuard @ 0x07203000` trips `Safe Mode` after 2 consecutive load failures; `zero-VFP` ARMv7 Thumb-2 compiler enforcement.
- **Safe-Updater v2.1 Parity**: Enforced via `tools/boot_integrity_policy.json` (3 loaders + 54 non-overlapping `03_program` regions + 23 hard-locked partitions + 9 header magics).
- **Verified Suites (`reports/verification_summary.json`)**: Static guards (`86/86 + 9/9`), Boot integrity (`7/7 + PASS`), Unicorn (`20/20 + 21/21`), Docker QEMU (`5+9+4+8+10 PASS`), Desktop Core (`5/5 PASS`).

---

## 4. Community Development (`AGENTS.md`) & Standing on the Shoulders of Giants

PRs, hardware test reports, and AI-assisted contributions are warmly welcome! Read **[AGENTS.md](AGENTS.md)** before modifying firmware hooks, `S5_CC.CFG` structs, or running the full offline CI pipeline.

This project stands squarely on the shoulders of the Panasonic Lumix reverse-engineering community — deepest thanks to **`LumiMod`** (`Luminol`, `Lumix_Tool`, `s5-emulator`, `s5-update-bypass`), **`williamwu1234`**, **`rileydeacon`**, **`huaimin233`**, **`CeciliaSong`**, **`shejicat`**, **`zhy-666-6`**, **`yis2014`**, **`Siegfried82`**, **`qh7574`**, **`ybh8341`**, **`a2972693369-cloud`**, and **`lhsheung`**.
