# Handoff — `lumix-s5-all-in-one` V2 State & Resume Guide

## 1. Architecture Summary (V2 / `ABI v3`)
- **Mode-A Minimal Resident Base (`loader/s5_loader.c`)**:
  - Linked at `0x070F8000` (`<= 16 KB`, actual `~2.1 KB`, zero VFP verified via Capstone).
  - Full cache coherency: `DCCIMVAC` (`c7,c14,1`) + `ICIALLUIS` + `ICIALLU` + `BPIALL` + `dsb sy` + `isb`.
  - Real hardware physical key trigger: non-leaf callsite `0x06642F5C` (`bl 0x066BFD22` -> `ldr_phys_key_hook`), never touching leaf function `0x066BFD22`.
  - Boot-loop circuit breaker: `S5BootGuard` at `0x07203000` (2 incomplete loads of identical CRC32 trip Safe Mode `load_err = 5`).
  - Loader telemetry: `S5LoaderTelem` at `0x070FC050` (`raw_input_hits`, `phys_key_hits`, `key_hits`, `setup_hits`, `fn_lut_hits`, `egl_swap_hits`, `boot_fail_count`, `safe_mode_active`).
  - OSD labels localized across Simplified Chinese (`0x876436`), Traditional Chinese (`0x92DDE4`), and English (`0x551654`) -> `控制中心` / `ControlCenter`.
- **Safe-Updater v2.1 Parity (`tools/boot_integrity_policy.json` + `tools/verify_boot_integrity.py`)**:
  - 3 pinned loaders (`loader1..3`), **54 non-overlapping protected `03_program.bin` regions** (full superset of all 48 Safe-Updater regions), **23 hard-locked partitions**, **9 partition header magic checks**, and `0x0681E9DE != 0xE009`.
- **Hot-Pluggable V2 `S5_MOD.BIN` (`0x07100000..0x071FFFFF`, 1 MB window)**:
  - Actual size: `94,752 B` payload + `43,328 B` BSS (`138,080 B`, `13.1%` of window), zero VFP.
  - Central safety & rollback: `mod/mod_hook.h` (256-slot snapshot/restore), `mod/mod_mem.h` (`mod_addr_is_redline` + DualISO CAS), `mod/mod_heap.h` (Bank-0 Slab + BSS fallback).
  - 6-page × 7-item = 42-item OpenVG UI (`src/control_center.c`), `CcState` `128 B` (`+0..+63` V1-compatible), `CcDiskCfg` `v5` `128 B` (auto-migrates legacy `80 B` v3/v4 configs).

## 2. Offline Verification Baseline (`reports/verification_summary.json`)
- All 10 offline verification suites pass (`all_passed: true`, `hardware_tested: false`):
  - `static_guards`: `86/86` guards + `9/9` caves
  - `boot_integrity` (`stock_ecdsa` & `permanent_ecdsa`): `PASS` (`7/7` fault-injection tests PASS)
  - QEMU ARMv7-A (`s5-qemu:alpine`): `video_qemu` (`5` checks, `8` QIDs), `control_center_qemu` (`9` checks), `menu_bg_qemu` (`4` checks), `v2_modules_qemu` (`8` checks), `coexistence_qemu` (`10` checks)
  - Unicorn: `ttl_flash120_unicorn` (`20/20`), `fn2_preview_unicorn` (`21/21`)
- Emulator UI OpenVG screenshots: `docs/screenshots/cc_page1..6.png`, `cc_lut_bar.png`, `cc_overview_grid.png` (captured via `tools/capture_emulator_ui.py`).

## 3. Hard Redlines (Never Violate)
- `[0x06280000, 0x064759BE)` stays 100% stock in NAND `03_program.bin`.
- Never write `0x063C1982`, `0x066BFD22`, `0x00EF/0x00F0` (5.4K OG), `0x502` (16-frame HHRS), `SDR104 200MHz`, `[30] rootfs1` / `DEVKIT_NET`, or overlap `[0x0F000000, 0x0F2F0000)`.
- `DualISO` `0x063029D0` is runtime volatile DRAM CAS nibbles `[7:4]` & `[15:12]` ONLY.
- All `[实验]` toggles default OFF until user verifies on hardware.
