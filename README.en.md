[中文](README.md) | [English](README.en.md)

# Panasonic Lumix DC-S5 (FW V2.90) All-in-One Open-Source Firmware V2

> **6 Categorized Pages · 42 In-Camera Features · Minimal Safe Resident Base + Hot-Loadable `S5_MOD.BIN` · Full Offline QEMU/Unicorn & Boot-Integrity Verification**

---

## Live Control Center Preview (Real QEMU ARMv7-A OpenVG Renders)

All UI screenshots below were captured directly by executing `S5_MOD.BIN` (`cc_egl_swap_overlay`) against Panasonic `03_program.bin` inside our **QEMU ARMv7-A dual-alias MMU emulator** (`960×640` OpenVG):

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="Control Center 6-Page Overview" width="100%"/>
</p>

| Video Quality (Page 1/6) | Photo & Computational (Page 2/6) | LUT & Film Formats (Page 3/6) |
| :---: | :---: | :---: |
| <img src="docs/screenshots/cc_page1.png" width="290"/> | <img src="docs/screenshots/cc_page2.png" width="290"/> | <img src="docs/screenshots/cc_page3.png" width="290"/> |
| **Flash & Preview (Page 4/6)** | **Monitor & Hardware (Page 5/6)** | **System & Diagnostics (Page 6/6)** |
| <img src="docs/screenshots/cc_page4.png" width="290"/> | <img src="docs/screenshots/cc_page5.png" width="290"/> | <img src="docs/screenshots/cc_page6.png" width="290"/> |

**S5II-Style Bottom Live LUT Quick Bar (via `Fn` button):**

<p align="center">
  <img src="docs/screenshots/cc_lut_bar.png" alt="S5II Bottom Live LUT Quick Bar" width="680"/>
</p>

---

## 1. Quick-Start User Guide

### 0. Compatibility & Safety Notice
- **Supported Model Only**: **Panasonic Lumix DC-S5 (Mark I, `MC801`)** on V2.90 baseline. **NOT for S5II / S5IIX.**
- **Offline Verification**: All 10 automated static, boot-integrity, Unicorn, and QEMU ARMv7-A suites pass (`verification_summary.json`, `hardware_tested: false`). Always flash with a genuine battery `>= 70%` and follow the staged camera checklist in [docs/REAL_CAMERA_TEST_GUIDE.md](docs/REAL_CAMERA_TEST_GUIDE.md).
- **Mode-A Safety**: Only a minimal ~2 KB loader (`0x070F8000`) and tiny trampolines live in NAND, keeping all 54 critical boot/updater/EEPROM regions and 23 locked partitions untouched. All 42 features reside in **`A:\S5_MOD.BIN`** (`~94 KB`) on the SD card, guarded by a **2-strike boot-loop circuit breaker** (`Safe Mode` fallback) and instant card-removal factory recovery.

### 1. Prepare Your SD Card (Slot A Root)
```text
SD Card Root (A:\)
├── S5___V30_stock_ecdsa.bin   (or S5___V30.bin with --permanent-ecdsa; delete after flashing)
├── S5_MOD.BIN                 (Keep on SD card to enable Control Center & all V2 modules)
├── S5_CC.CFG                  (Auto-created 128B v5 config; auto-migrates v3/v4 80B configs)
├── MENU_BG.BIN                (Optional custom OpenVG menu theme asset)
├── SOUNDS\00.wav ~ 27.wav     (Optional custom boot/focus SFX WAVs)
└── LUT\LIST.TXT & *.cube/.vlt (Optional up to 100 SD LUTs baked directly in YCbCr)
```

### 2. Flash in 3 Steps
1. Insert battery (`>= 70%`) and SD card with `S5___V30_stock_ecdsa.bin` + `S5_MOD.BIN`.
2. Switch mode dial to **P**, connect USB-C (`PC(Tether)`), and run [**S5UpdateBypass**](https://github.com/LumiMod/s5-update-bypass/releases) to temporarily bypass version/signature gating (Windows users: install `WinUSB` only on `04DA:2370` via Zadig).
3. On camera: `Setup -> Version Disp. -> Firmware Update`. After reboot, press any physical button or open **`Setup -> ControlCenter`** (`控制中心`) to load `S5_MOD.BIN`.

### 3. Controls & 6 Categorized Pages (42 Items)
- **Navigation**: `Up/Down` moves cursor & flips across pages; `Left/Right` cycles options live; `SET/OK` executes actions or `+10` LUT step; `PLAY` exits overlay. `Fn` opens the bottom Live LUT bar.
- **Page 1/6 Video**: 6K/5.9K/True24p (`0x00ED/F4/F1/F3/BD`), CinemaScope (`24/25p` or `+48/50/60p`), ALL-I (`13` NTSC modes + `0x067E6DD8`), 10-bit S&Q (`0x0026`), HEVC `250M/265M` (`91 MiB` pool guarded — `0x00ED/1058/1059` clamped `<=200M`), Live HDMI + Unlimited Rec, Cinema Mode (`12` halfwords zero V-Log NR/sharpening). *`0x00EF/0x00F0` (5.4K OG) strictly excluded.*
- **Page 2/6 Photo**: Handheld High-Res (`0x501` 8-frame + IBIS + 60s shutter + ISO 204800; *zero `0x502`*), Live ND (`ND2..ND16`), TimeLapse AE (`30s`), Dual Native ISO lock (`AUTO/LCG/HCG` atomic CAS), OS Language (`27` langs via `05_postboot1`), `[Experimental]` AF Boost & LiDAR Eye (off by default).
- **Page 3/6 LUT & Film**: 100 SD/4 builtin LUT slots, Per-PhotoStyle Binding, LUT Mix Strength (`0/25/50/75/100%`), `Fn/Q.Menu` hotkeys, FMTFAC (`HSP->HIF`, `S5->S5M2`, `Live Photo 3s`), `Spektr [Beta]` (auto-disables LUT with warning toast) & Date/Frame Watermark, All-Styles toggle.
- **Page 4/6 Flash & Preview**: TTL Delay Optimizer (`ADAPTIVE v4.5 / SAFE-SINGLE / STOCK-OPT`), `FLASH120` (`EVF/DFD 120fps`), **`MBURST v1.4`** M-mode flash burst unthrottle (`8` hooks + `0x86378700`), Bounce/Compat toggle, `Fn2` ambient exposure preview, Custom WAV sounds / mute, `MBG3` Menu Background.
- **Page 5/6 Monitor & HW**: Hardware WFM/Vectorscope (`AVIO_SetWfm`), WFM layout, Cinema HUD (`Rec` border + live ADC NTC thermal/battery/REC timer), Aspect Guides, One-Shot Power-Off Shutter Close, **SD Card Power/Blind-Probe Fix (`400/600/800mA`, zero `0x063C1982`/`SDR104`)**, `[Experimental]` Wi-Fi UHS-II keep.
- **Page 6/6 System**: UI Theme (`Cyan/Amber/Green`), Playback Double-LUT Fix (`0x866AE770`), 96MP/CH1 Frame Lock, Rescan SD & Config, Save v5 (`128 B`), **Atomic Reset All (`mod_hook_rollback_all`)**, and Live Telemetry (active hook count / heap bytes / SD mA).

---

## 2. Standing on the Shoulders of Giants & Community Contributions

This integrated release stands completely on the breakthroughs, reverse engineering, safety tools, and plugins built by the open Lumix community:

- [**LumiMod/Luminol**](https://github.com/LumiMod/Luminol) (`v_patch.c`, `Safe-Updater v2.1`, `wfm.c`, `cinhud.c`, `dualiso.c`, `shutoff.c`, `lut17.c`, `spktr.c`, `lidareye.c`, `s5_heap.c`, `fix/sd-speed-analysis`)
- [**LumiMod/Lumix_Tool**](https://github.com/LumiMod/Lumix_Tool) & [**LumiMod/s5-emulator**](https://github.com/LumiMod/s5-emulator) (Physical key `0x06642F5C` & `DCCIMVAC + ICIALLUIS` freeze RCAs, custom sounds, recovery & QEMU harness)
- [**CeciliaSong/Luminol-S5D**](https://github.com/CeciliaSong/Luminol-S5D) (`cn_lang`, `lvcnd`, `hhrs 0x501`, `timelaps`)
- [**shejicat/Luminol-FormatFactory**](https://github.com/shejicat/Luminol-FormatFactory) & `Luminol-Flash` (`fmtfac` streaming conversions)
- [**zhy-666-6/luminol-lut-binding**](https://github.com/zhy-666-6/luminol-lut-binding) (Per-style LUT binding & strength blending)
- [**huaimin233/DC-S5-Flash-Delay-Fix**](https://github.com/huaimin233/DC-S5-Flash-Delay-Fix), [**Panasonic-S5-flash-with-real-time-preview-**](https://github.com/huaimin233/Panasonic-S5-flash-with-real-time-preview-), & [**S5-Custom-Menu-Background**](https://github.com/huaimin233/S5-Custom-Menu-Background) (`ADAPTIVE v4.5`, `FLASH120`, `MBURST v1.4`, `Fn2` preview, `MBG3`)
- [**rileydeacon/s5-unlocker**](https://github.com/rileydeacon/s5-unlocker) (`ALL-I`, `CinemaScope`, `True24p`, `10-bit S&Q`, `1080p Live HDMI`, unstable mode isolation)
- [**John Druzbik / S5-reverse-engineering-core**](https://github.com/williamwu1234/S5-reverse-engineering-core) (V-Log Cinema Mode & V2.90 symbol baselines)
- [**yis2014/Lumix_Tool**](https://github.com/yis2014/Lumix_Tool) (`af_boost` research), [**LumiMod/s5-update-bypass**](https://github.com/LumiMod/s5-update-bypass), [**qh7574/lumix-gen1-fw-key-guide**](https://github.com/qh7574/lumix-gen1-fw-key-guide), [**ybh8341**](https://github.com/ybh8341/lumix-s5-v29-firmware), [**lhsheung/LUMIX-LUT-Manager**](https://github.com/lhsheung/LUMIX-LUT-Manager)

**Contributions & PRs are warmly welcome!** Register new runtime hooks through `mod/mod_hook.h` (so `Reset All` atomic rollback covers them), respect `mod_addr_is_redline()`, and run all static/boot-integrity/QEMU/Unicorn suites before submitting.

---

## 3. Technical Architecture & Verification Evidence

- **Resident Loader (`0x070F8000`)**: ABI v3, Thumb-2 no-VFP verified by Capstone disassembly, `DCCIMVAC + ICIALLUIS + BPIALL` SMP coherency, non-leaf `0x06642F5C` physical key entry, telemetry at `0x070FC050`, and 2-failure `S5BootGuard` circuit breaker at `0x07203000`.
- **Module Container (`0x07100000`, 1 MB window)**: `S5_MOD.BIN` is `94,752 B` payload + `43,328 B` BSS (`13.1%` of 1 MB), zero overlapping caves (`0x86370000` Fn2, `0x86378000` TTL/Flash120, `0x86378700` MBURST v1.4, `0x0F000000` sound pool).
- **Boot Integrity**: Policy (`tools/boot_integrity_policy.json`) enforces 3 stock loaders, **54 non-overlapping `03_program.bin` regions** (superset of all 48 Safe-Updater v2.1 regions), **23 hard-locked partitions**, **9 partition headers**, and `0x0681E9DE != 0xE009`.
- **All Verification Suites (`reports/verification_summary.json`: `all_passed: true`)**:
  - `static_guards`: **86/86 guards + 9/9 caves PASS**
  - `test_boot_integrity`: **7/7 fault-injection tests PASS**; both `S5___V30_stock_ecdsa.bin` and `S5___V30.bin` PASS
  - QEMU ARMv7-A (`s5-qemu:alpine`): `video_qemu` **5/5** (`8` QID evals), `control_center_qemu` **9/9**, `menu_bg_qemu` **4/4**, `v2_modules_qemu` **8/8**, `coexistence_qemu` **10/10**
  - Unicorn: `ttl_flash120_unicorn` **20/20**, `fn2_preview_unicorn` **21/21**
