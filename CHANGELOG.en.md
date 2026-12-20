> [简体中文](./CHANGELOG.md) | **English**

# Changelog

All notable changes to **LUMIX S5 All-in-One** (for Panasonic Lumix DC-S5 & DC-S5D · V2.90) are documented here.

---

## [1.2.0-beta] — 2026-12-20 (Public Beta Prerelease)

> ⚠️ **Beta Prerelease Notice (Limited Testing — Use with Caution)**: `v1.2.0-beta` has **not** undergone exhaustive real-camera testing. Known bugs remain, and certain features or option combinations **may cause freezes, stutter, or unexpected reboots** (recoverable via battery pull or flashing back official V2.90 firmware). All offline gates pass (56/56 boot integrity, 179/179 static guards, 37/37 QEMU regressions, host Dual-33³ C tests, and 8/8 LumiPrism unit tests), but do not rely on it for critical shoots and keep an official V2.90 restore card ready. **Experienced developers are warmly welcome to fork, debug, build upon this work, and contribute PRs.**

### Real-Hardware Field-Test Fixes & Optimization
- **Boot Stability & Menu Responsiveness**: Added table-driven CRC32, incremental single-plugin apply, and cached `MENU_BG.BIN`/WAV scans while retaining the proven 2 KiB bounce buffer, lock-free table init, 45-frame boot delay, and lazy `≤2 MiB` DRAM pool allocation to eliminate switch-toggle stutter.
- **Fixed Control Center Hang & Half-Screen Rendering**: Added OpenVG context guard (`EGL_OPENVG_API == 0x30A1` + `vgGetCurrentContext()`), automatic surface-change handle invalidation, and `vgGetError()` self-healing. When VRAM exhaustion denies full-screen `VGImage`, falls back to full-surface clear + a single 64 KiB `g_strip_img` synchronized via `vgFinish()` per strip so the bottom half is never dropped.
- **Complete Stock AF Model Suppression**: Custom AI modes (1–10) hook both HW ISP face fetch (`0x067027BC`) and Pipe 2 submit (`0x067F3938`), zero all stock face buffers in pure integer code, and execute real CEVA-XM4 `ceva_stop` → write → `ceva_start` on hot-swap; only Mode 0 (Stock) uses factory models.
- **Real AI Autofocus Takeover**: Fixed the `0x090C663C` locked status offset (`+0x11 = 2`), added the Focus-Window Builder post-hook (`0x06702CBE`) and 3 AF area gates (`0x06701836`/`0x06701856`/`0x0661DDF2`, yielding cleanly in MF), driving real camera AF focus directly to the smoothed AI subject box.
- **4-Part AI Tracking Stability Overhaul**: (1) Dual-threshold confidence gate (`0.45` enter / `0.33` keep + geometry filter, hiding low-conf boxes completely); (2) Highest-confidence default multi-subject priority; (3) Unified sticky tracking + anti-jump hysteresis (`+0.15` for 10 frames) + fixed-point One-Euro smoothing written back to AF & OSD; (4) `1000 ms` occlusion/exit memory holding lock cleanly without jumping to bystanders and re-acquiring in 1 frame on return.

### Major Highlights
- **UI Performance Overhaul**: 32 px dirty-strip hashing, zero-upload idle fast path, deferred SD saves, and lazy `MODS/` scanning cut QEMU GPU uploads by 50–60% on LCD, 50% on EVF, and 100% on idle frames.
- **Vertical Quick-Picker**: Every 4+ option row opens a scrollable vertical picker on `SET` for fast selection.
- **Full Bilingual UI & 108-Row English DISP Help**: Automatically matches camera language with manual override, covering all 8 pages and every `DISP` help popup.
- **Luminol ABI v3 (`S5P3`) Runtime & 13 Optional Packages**: All OFF by default; adds read-only `PREFLIGHT.S5P`, live `AFTUNE.S5P`, `LIDAREYE`, `MFASST`, `CLEANSD`, `MENUKEY`, `PBBATCH`, and clearly labeled `[EXP]` plugins (`ARIA`, `HDRGM`, `ABFOCUS`, `RECMAG`, `LUMIXLAB`), plus an interactive in-camera UI3 submenu.
- **Streaming `.cube` Parser & Q4 Dual-33³ LUT Engine**: Streams `9³ / 17³ / 33³ / 65³` `.cube` files with a 2 KiB buffer; 12-bit Q4 Dual-33³ chaining reduces V-Log→Rec.709 mean error by 67.7% vs Dual-17³.
- **Five `v1.2` AI AF Specialist Models**: Adds dedicated `HUMAN_EYE.BIN` alongside `ALL_SUBJECTS`, `SMALL_EYE`, `WILDLIFE`, and `VEHICLE`, preserving 100% of factory `o_sc` hardware descriptors (0/66 diffs) with Mode 3 fixed to pure mammals.
- **LumiPrism `v1.2.0` Desktop App**: Full EN/ZH interface, live 3D LUT split preview with safe ASCII filename mapping, portable `.lumirecipe.json` Film Recipe packager, 5 camera-synced scene presets, SD card health diagnostics, bundled 5 AI models with default auto-sync, built-in plugin folder pickers, and native macOS ARM64 + Windows x64 installers.

### Critical Safety & Stability Fixes
- Eliminated legacy `p_flash.c` redline writes and `p_sys.c` OSD font writes; added cross-engine hook collision checks preventing `S5P3` plugins from overwriting core plugin hooks.
- Fixed Handheld 96MP missing-argument bug (`#12`), `hook.c` Bank 0/1 DRAM VA translation (`#1`), `p_af.c` positive Inf/NaN confidence guards, and `control_center.c` touch action ID collision and KV3 bounds checks.
- Fixed LumiPrism official V2.90 SHA-256 verification and Windows drive-root `mkdir` `EPERM`, upgraded SD writes to atomic `.tmp → fsync → SHA-256 → rename`, and standardized all three repositories under MIT / Apache 2.0 licenses.

---

## [1.1.1-beta] — 2026-12-13 (Experimental Pre-Release)

> ⚠️ **Experimental Beta Disclaimer**: This is an experimental pre-release targeting real-camera feedback from `v1.1.0` and has **NOT yet been fully regression-tested on physical hardware**. Some fixes may not resolve the issue or could introduce regressions/instability in other features. Do NOT use for critical/commercial shoots. You can roll back to stable `v1.1.0` at any time by replacing `S5_MOD.BIN` and `S5_MODS/*.S5P` on your SD card.

### Experimental Fixes & Additions
- **15 Out-of-the-Box Built-in Community & Film Style LUTs (Zero SD `.cube` Setup Needed)**:
  - Bundles real open-source community `.cube` looks (Fuji CC, Fuji NC, CineWarm, Leica Mono, Teal & Orange) plus calibrated film & ARRI LUTs (Fuji Velvia, Fuji Eterna, Kodak Portra 400, Kodak Gold 200, Kodak 2383, Ricoh Positive, Forest Matte, Airy Japanese, ARRI LogC3, ARRI K1S1);
  - Implements both hardware 9×9×9 `0xBEEF, 1` octant-packed LiveView ISP sync and 17×17×17 Direct-YCbCr JPEG baking in `S5_COLOR.S5P`.
- **Fixed LUT Hotkey Not Triggering (Works Across All Photo Styles + Live Scroll Preview)**:
  - Adds direct physical button triggers in clean LiveView (default `Front Fn2 + Native LUT Select`, optional `Rear Fn1/Del + Native LUT Select`, or `Native Fn Only`) alongside `0x0686A074`, removing Panasonic's stock V-Log-only restriction;
  - Scrolling the LUT Quick Bar previews each LUT live on LCD/EVF (<0.1 ms 9³ ISP push); `SET` confirms & saves, `BACK` restores original color.
- **Fixed Spontaneous Bizarre Color Shifts Persisting Across Soft Reboots**:
  - Fixed `cc_lv_style_gate` returning `1` whenever `lut_all_styles == 1` even when `lut_slot == 0` (LUT OFF), which turned Panasonic's AVIO 3D-LUT ON with stale Slot 1 data; also blocked `hook.c` fallback baking when LUT is OFF;
  - Adopted the 3-hook `s5_lv_lut` hardware state machine (`0x066AE702` / `0x066AE7C4` / `0x066AE7DC`) with suppression deferral, Playback Slot 1 restoration, and clean disable (`force_dirty + lv_lut_apply(0,0,0)`);
  - Fixed `S5_MON.S5P` False Color buffer packing (`{0xBEEF, 9}` → valid octant-packed `{0xBEEF, 1}`).
- **Attempted Fix for Intermittent Native Panasonic Menu Freeze (AF/Shutter Still Working)**:
  - Frees the 1.5 MiB OpenVG `VGImage` (`vgDestroyImage`) immediately on Control Center close to avoid GPU surface exhaustion in native menus;
  - Moved SD auto-save completely out of `eglSwapBuffers` (GPU render thread) into a non-reentrant safe UI path;
  - Rate-limited plugin ticks and blocked live 3K OG self-heal (`ICIALLUIS`) while native menus or Playback are active;
  - Auto-closes the floating LUT Quick Bar whenever native menus/Playback open, and moved `pvid_menu_copy_hook`'s 184 B `tmp[92]` off the UI stack.
- **Fixed Custom AI Subject Detections Not Driving Real In-Camera Autofocus**:
  - Disassembly confirmed `0x06702382` is the sole CEVA-XM4 CDNN → AF tracker (`0x090C74C4`) ingestion function; previously skipping it discarded all custom AI boxes before AF ever saw them. Now `0x06702382` always runs first, followed by clearing ONLY the separate stock hardware face buffer (`0x090C714C` via `0x06703234`);
  - Hooked BOTH callsites of `0x066FAF5E` (`0x06702C6A` and `0x06702E00`) and enabled 4-group CDNN ingestion (`0x06703208`) for all 10 custom AI profiles (including Eye-Only).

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
  - Hot-swappable `v1.0` 36-layer CEVA-XM4 DSP models (`ALL_SUBJECTS`, `VEHICLE`, `WILDLIFE`, `SMALL_EYE`) with 11 selectable categories, direct AF area takeover, multi-subject touch selection, Tap-to-Track, and automatic box hiding in menus/playback.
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
