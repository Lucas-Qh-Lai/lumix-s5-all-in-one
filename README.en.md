[中文](README.md) | [English](README.en.md)

# Panasonic Lumix DC-S5 (FW V2.90) All-in-One Open Firmware · V2

> **Authentic Pure-Black Panasonic Touch UI · 7 Pages / 42 Adjustable Controls · Hooks "Online Manual" (Preserving Pixel Refresh) · LumiDeck v1.0.1 (Strict Step-1 Base -> Step-2 Mod Flow · Both Pre-Built Base Binaries Bundled · Auto-Eject SD Card · Empty Control Center & USB Bypass Bugfixes) · 10/10 Offline QEMU/Unicorn Suites**

> [!WARNING]
> **Legal & Safety Disclaimer**: Independent open-source community research project with NO affiliation to Panasonic. Provided "AS-IS". While all offline QEMU / Unicorn / Boot Integrity suites pass, real-hardware testing remains incomplete (`hardware_tested: false`). **You assume all risk when flashing or enabling Page 7 experimental toggles.** Strictly for original Lumix DC-S5 (`MC801` V2.90) — never flash onto S5II/S1/S9.

---

## Control Center & LumiDeck ("光匣") Live Previews

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="Control Center 7-Page Overview" width="100%"/>
</p>

| Page 1: Video & Cinema | Page 2: Computational Photo | Page 3: Live LUT & Formats |
| :---: | :---: | :---: |
| <img src="docs/screenshots/cc_page1.png" width="290"/> | <img src="docs/screenshots/cc_page2.png" width="290"/> | <img src="docs/screenshots/cc_page3.png" width="290"/> |
| **Page 4: Flash & Preview** | **Page 5: Monitor & SD Playback Fix** | **Page 6: System & Diagnostics** |
| <img src="docs/screenshots/cc_page4.png" width="290"/> | <img src="docs/screenshots/cc_page5.png" width="290"/> | <img src="docs/screenshots/cc_page6.png" width="290"/> |
| **Page 7: Dedicated Experimental Menu** | **Black Touch LUT Quick Bar (`Fn`)** | **Cinema Frame Guides + NTC + WFM** |
| <img src="docs/screenshots/cc_page7.png" width="290"/> | <img src="docs/screenshots/cc_lut_bar.png" width="290"/> | <img src="docs/screenshots/cc_hud_overlay.png" width="290"/> |

| LumiDeck · Official V2.90 1-Click & Overview | LumiDeck · Real Camera Button Guide | LumiDeck · About & GitHub Updater |
| :---: | :---: | :---: |
| <img src="docs/screenshots/desktop_app_overview.png" width="290"/> | <img src="docs/screenshots/desktop_app_usb_guide.png" width="290"/> | <img src="docs/screenshots/desktop_app_about.png" width="290"/> |

---

## 1. Complete Feature Inventory (7 Pages / 42 Adjustable Controls + LumiDeck)

- **Native Pure-Black Panasonic UI & Rear Touch**: Opens from **`Setup -> ControlCenter`** (hooks `Online Manual` `0x0685942A`; preserves stock `Pixel Refresh` `0x068596AE`), supporting rear LCD touch tap targets (`0x06475BCC` guarded by EVF/HDMI anti-nose check `0x0B14BFC0`), 3 native highlight themes, and `318` embedded CJK glyphs.
- **Page 1 — Video & Cinema (Stable)**: **6K Open Gate (3:2)**, **True 24.00p**, **CinemaScope (CS6K/CS4K/UHD Wide/CS3K)** isolated from OG overflow, **13 ALL-I presets (up to 400M/200M)**, **10-bit 1080p S&Q (`0x0026`)**, **265Mbps 5.9K HEVC** clamped safely by the **91 MiB HEVC pool guard**, **Cinema Mode** 12-halfword zero sharpening/NR, and permanent block of broken **5.4K OG (`0x00EF/0x00F0`)**.
- **Page 2 — Computational Photo & Languages**: **Handheld 96MP (`0x501` 8-frame + MODE2 fusion, permanently blocking deadlocking `0x502`)** + `60s` extended exposure, **Electronic Live ND (`ND2-ND16`)**, **30s Timelapse AE priority** (Shutter/ISO First), atomic **`LDREX/STREX` Dual Native ISO lock**, and RAM-only **27-language menu unlock** with PB1 self-healing branch guards (all read-only filler rows removed; experimental toggles isolated exclusively on Page 7).
- **Page 3 — Live LUT & Format Factory**: **100 SD Card 3D LUTs** (`.cube`/`.vlt`) with **0%–100% strength blending**, black S5II-style touch `Fn` quick bar, style binding across all native Photo Styles, `0x866AE770` playback double-LUT fix, **FMTFAC** (HLG->10-bit HEIC, S5->S5M2 RW2, 3s Live Photo + FS monitor hooks), and **PDeco** integer RTC date frame stamp (`YYYY.MM.DD`) with Live LUT mutual exclusion.
- **Page 4 — Flash & EVF Speedup**: **Adaptive TTL v4.5** (`110–130ms -> 19–35ms`, turn OFF for HSS), **MBURST v1.4** (`3.55 -> 6.66 fps` manual flash burst fix in dedicated `0x86378700` cave), **120fps / AF120 Flash EVF** + DFD exit guard (`0x06664348`), and **`Fn2` live ambient exposure preview**.
- **Page 5 & 6 — Monitoring, SD/Album Playback Lag Fix & Reset-All**: Discrete-size OpenVG **Waveform / Vectorscope** with OSD gating and **50%/75%/100% opacity hooks**, **Cinema HUD** with live motherboard **NTC temperature**, 2-stage power-off dust curtain (`shutoff`), **SD & Album Playback Lag Fix (`mod/mod_sd_fix.c`)**: boot-time hot-upgrade of mounted Slot 1/2 handles (`0x08AF6018` -> `SDD_Ioctl (0x063BFE16)` `ioctl 0x33` lifting the 200mA clamp), `[0x08AB0774+0x2C]` `0x41 -> 0x21` cache flag fix (saving 85+ ms per init), and SDR50 fast fallback (strictly preserving `0x063C1982` and `SDR104`), `MBG3` custom wallpaper, 28 WAV slots, and **modal-confirmed 1-click atomic Reset-All**.
- **Page 7 — Dedicated Experimental Menu (Default OFF · Use with Caution)**: Isolated amber sidebar tab + explicit risk disclaimer banner housing `af_boost`, `lidareye`, and `wifi_uhs2_keep` (`0x063E5EF4`), plus a 1-click **`Disable All Experimental`** button that rolls back only experimental hooks while keeping stable SD/video modules intact.
- **LumiDeck v1.0.1 (`desktop-app/`) & Release Installers**:
  - Enforces strict **Step 1 (Write Built-in Base -> USB Service Mode Bypass -> Keep Power ON & Flash Base) -> Step 2 (Configure & Deploy `S5_MOD.BIN`)** flow. Both pre-built base binaries (`S5___V30_stock_ecdsa.bin` & `S5___V30.bin`) are bundled inside LumiDeck — no manual Panasonic website download or V2.90 verification needed except for emergency **Recovery**.
  - Cross-platform live USB (`04DA:2370`) via built-in Electron **WebUSB** + `tools/s5svc.py` (WinUSB / libusb) clearing all 5 blocking gates + unlocking Update button (`0x88A749BE=4`, `0x866924F4=0x2104`), and **automatic safe SD card eject** after writing.

### Omitted / Unintegrated Community & Lumix S9 Features (Honest Boundary Matrix)

| Researched / Requested Feature | Category | Reason Not Included in This Build |
| :--- | :--- | :--- |
| **Lumix S9 `3K 120fps` / `6K XPAN 48p`** | **Hardware Unsupported** | S9 runs a 64-bit L² Venus Engine; original S5 (2020) runs a 32-bit Cortex-A7 with a hard 91 MiB HEVC pool ceiling |
| **`s5-unlocker v2.3` `3K OG 48/50/59.94p` & Multi-Res `6K OG`** | **Deep Boot Patch · Omitted** | Proven via 2×2 binning (`2880×1920`, `12.4ms`) on S5, but requires 15+ inline hooks into `07_postboot3` & sensor tables; omitted to uphold zero boot modification & QEMU guarantees |
| **`5.4K Open Gate` (`0x00EF/0x00F0`)** | **Crash / Hang Risk (Blocked)** | Confirmed hang/black-screen on real hardware; physically blocked |
| **16-Frame Handheld Hi-Res `0x502`** | **Freeze Risk (Blocked)** | Freezes at 13% on real hardware; replaced with stable 8-frame `0x501` |
| **SD Card `SDR104 (200 MHz)` Overclock** | **Corruption Risk (Blocked)** | Original S5 lacks CMD19 dynamic phase tuning; carries silent write corruption risk |
| **Full 81-Wavelength NEON `SpektraFilm`** | **Zero-VFP Architecture Conflict** | Depends on `<arm_neon.h>` float32/NEON instructions, violating our strict Zero-VFP invariant |
| **>2× Playback Zoom Extra-Sharp Decode** | **No Mature Upstream Plugin** | Stock firmware reads only `1920×1280` MPF preview frames (`Luminol#70`); album browsing lag & cache stalls *are* fixed in `mod_sd_fix.c` |
| **`ExTele / Crop Zoom (hzoom)`** | **Missing Protocol Source** | Lacks complete upstream register protocol in local references |
| **`DEVKIT_NET` / LUMIX Lab Wi-Fi Mod** | **Brick / Crash Risk** | Touches `rootfs1/rootfs2` / `05_postboot1` with known crash issues (`Luminol#76`) |

---

## 2. Quick Deployment & Testing

> **Target & Honest Verification Status**: Strictly for original **Panasonic DC-S5 (`MC801` / FW `V2.90`)**. Never flash onto S5M2/S1. All firmware, UI touch paths, and LumiDeck codecs pass **10 offline QEMU/Unicorn/Boot Integrity suites (`all_passed: true`, `hardware_tested: false`)**. See **[docs/REAL_CAMERA_TEST_GUIDE.md](docs/REAL_CAMERA_TEST_GUIDE.md)** for the full 21-item hardware test checklist.
>
> 🔗 **1-Click Official Panasonic V2.90 Download**: **[Panasonic Support DC-S5 V2.90 Download Page (`s5_dl.html`)](https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/ff/dl/s5_dl.html)** ([Release Notes](https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/ff/dl/s5.html)) — extract `S5___V29.bin` (`90,238,464 B`, SHA-256 `b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1`).

1. **Step 1 — Flash Built-in Base**: Pick `S5___V30_stock_ecdsa.bin` (recommended) or `S5___V30.bin` inside LumiDeck -> write to Slot-1 SD card (auto-ejects) -> insert card, disable Wi-Fi & BT in camera, enter USB service mode (`Single + P + PLAY + AF-ON`), apply USB bypass -> **Unplug USB WITHOUT power cycling -> Menu -> Setup -> Version -> Firmware Update**, confirm "ControlCenter" appears in Setup.
2. **Step 2 — Deploy `S5_MOD.BIN` (Auto-Eject)**: Configure modules in LumiDeck Step 2 -> write `S5_MOD.BIN`, `S5_CC.CFG` (v5), and optional assets to Slot-1 SD -> SHA-256 verified + auto-ejected.
3. **4-Tier Recovery (`rescue` tab)**: Reset-All in Control Center (L1) -> Delete `A:\S5_MOD.BIN` or auto **Safe Mode** (L2) -> `tools/recover.py --apply` (L3) -> **Channel-4 `MC801.upd` cold-battery blind flash** (L4, official `S5___V29.bin` download link is inside LumiDeck Recovery tab).

## 3. Troubleshooting (v1.0.1 Fixes)

- **"ControlCenter" shows up in Settings, but opening it shows no menu**: Fixed in `v1.0.1`! `v1.0.0` used `FS_MODE_READ=0x0401` (rejected with `0xA403` by hardware `0x067DBE96` instead of `0x0001`), 2-arg `mod_heap` handle bug, and `1024x768 -> 960x640` / `VG_MASKING` overlay state issues. Reflash `v1.0.1` base + copy new `S5_MOD.BIN` to Slot 1.
- **Update menu still greyed out after USB bypass**: Do **NOT** power cycle or pull battery after bypass (`0x8631801A` resets on reboot). Ensure Wi-Fi & BT are OFF, use `v1.0.1` WebUSB or `tools/recover.py --apply` (which clears all 5 USB lock gates and sets `0x88A749BE=4`), unplug USB while staying powered ON, and confirm only one `.bin` sits on Slot 1 root.
- **USB `04DA:2370` not detected**: Set dials to `Single + P`, hold `PLAY + AF-ON` on power-on, use a data-capable USB-C cable. Windows needs **Zadig -> WinUSB** on `04DA:2370`; macOS/Linux works natively via LumiDeck's built-in WebUSB.

---

## 3. Technical Details, Safety Guards & Verification

- **Mode-A ABI v3**: `0x06280000..0x064759BE` 100% untouched stock in static `03_program.bin`; non-leaf physical key entry `0x06642F5C`; Online Manual hook `0x0685942A`; Rear Touch hook `0x06475BCC`; full **`DCCIMVAC (c7,c14,1)` + `ICIALLUIS` + `dsb sy` + `isb`** cache coherency; `S5BootGuard @ 0x07203000` trips `Safe Mode` after 2 consecutive load failures; `zero-VFP` ARMv7 Thumb-2 compiler enforcement.
- **Safe-Updater v2.1 Parity**: Enforced via `tools/boot_integrity_policy.json` (3 loaders + 54 non-overlapping `03_program` regions + 23 hard-locked partitions + 9 header magics).
- **Verified Suites (`reports/verification_summary.json`)**: Static guards (`104/104 + 9/9`), Boot integrity (`7/7 + PASS`), Unicorn (`20/20 + 21/21`), Docker QEMU (`5+9+4+9+10 PASS`), LumiDeck Core (`6/6 PASS`).

---

## 4. Community Development (`AGENTS.md`) & Credits

PRs, hardware test reports, and AI-assisted contributions are welcome! Read **[AGENTS.md](AGENTS.md)** and **[docs/CONFLICT_MATRIX.md](docs/CONFLICT_MATRIX.md)** before modifying firmware hooks or `S5_CC.CFG` structs.

Deepest thanks to the Panasonic Lumix reverse-engineering community: **`LumiMod`** (`Luminol`, `Lumix_Tool`, `s5-emulator`, `s5-update-bypass`), **`williamwu1234`**, **`rileydeacon`**, **`huaimin233`**, **`CeciliaSong`**, **`shejicat`**, **`zhy-666-6`**, **`yis2014`**, **`Siegfried82`**, **`qh7574`**, **`ybh8341`**, **`a2972693369-cloud`**, and **`lhsheung`**.
