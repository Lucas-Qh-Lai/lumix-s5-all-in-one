# S5 All-in-One V2 Release Notes (`V2.90` Base -> `S5_MOD.BIN` V2 / `ABI v3`)

## Highlights
1. **Phase 0 Safety & Loader Hardening (`loader/s5_loader.c`, `loader/s5_mod_abi.h`)**:
   - **Cache Coherency Fix**: Replaced D-cache clean-only (`c7,c10,1`) with full clean+invalidate `DCCIMVAC` (`c7,c14,1`) + SMP `ICIALLUIS` + `BPIALL` in both loader and `mod_mem.h`.
   - **Physical Key Entry Fix**: Added non-leaf `ldr_phys_key_hook` at `0x06642F5C` (`bl 0x066BFD22`), never touching leaf function `0x066BFD22`.
   - **Boot-Loop Circuit Breaker (`S5BootGuard @ 0x07203000`)**: 2 consecutive incomplete entries of the same `S5_MOD.BIN` CRC32 trip automatic Safe Mode (`load_err=5`, 100% stock passthrough).
   - **OSD Localization**: Renamed `Pixel Refresh` across Simplified Chinese (`0x876436`), Traditional Chinese (`0x92DDE4`), and English (`0x551654`) -> `控制中心` / `ControlCenter`.
   - **Safe-Updater v2.1 Parity (`tools/boot_integrity_policy.json`)**: Enforces 3 pinned loaders, 54 non-overlapping protected `03_program.bin` regions, 23 hard-locked partitions, 9 partition magic headers, and `0x0681E9DE != 0xE009`.

2. **Unified 6-Page × 7-Item Control Center (42 Items) & `CcDiskCfg` v5 (`128 B`)**:
   - **Page 1 `[1/6 视频画质]`**: 6K/5.9K/True24p (`0x00ED/F4/F1/F3/BD`), CinemaScope (`24/25p` / `+48/50/60p`), ALL-I (`13` NTSC modes + `0x067E6DD8`), 10-bit S&Q (`0x0026`), HEVC `250M/265M` (`91 MiB` pool redline guarded), Live HDMI + 1080p, Cinema Mode. *(Strictly NO `0x00EF/0x00F0` 5.4K OG.)*
   - **Page 2 `[2/6 拍照与计算]`**: Handheld High-Res `0x501` 8-frame + IBIS + 60s shutter + ISO 204800 *(zero `0x502`)*, Live ND (`ND2..16`), TimeLapse AE `30s`, Dual Native ISO `LDREX/STREX` CAS (`0x063029D0`), 27-Language pack (`05_postboot1`), `[实验]` AF Boost & `[实验/未实机]` LiDAR Eye (off by default).
   - **Page 3 `[3/6 LUT与胶片]`**: 100 SD LUTs + 4 builtin + S5II Bar, Per-PhotoStyle Binding, LUT Strength (`0/25/50/75/100%`), `Fn/Q.Menu` mapping, FMTFAC (`HSP->HIF`, `S5->S5M2`, `Live Photo 3s`), `Spektr [Beta]` (mutual exclusion with LUT + warning toast) & Date/Frame Watermark, All-Styles toggle.
   - **Page 4 `[4/6 闪光与预览]`**: TTL Delay Optimizer (`ADAPTIVE v4.5 / SAFE-SINGLE / STOCK-OPT`), `FLASH120` (`EVF/DFD`), **`MBURST v1.4`** (`8` hooks + `0x86378700`), Bounce/Compat, `Fn2` ambient exposure preview, Custom WAV sounds / mute, `MBG3` Menu Background.
   - **Page 5 `[5/6 监看与硬件]`**: Hardware WFM/Vectorscope (`AVIO_SetWfm`), WFM layout, Cinema HUD (`Rec` perimeter + NTC ADC temperature/battery/REC timer), Aspect Guides, One-Shot Power-Off Curtain Close (`0x066C0D9C/113C`), **SD Card Power/Blind-Probe Fix (`400/600/800mA`, zero `0x063C1982` / `SDR104`)**, `[实验]` Wi-Fi UHS-II keep.
   - **Page 6 `[6/6 系统与诊断]`**: UI Theme, Playback Double-LUT Fix (`0x866AE770`), 96MP/CH1 Frame Lock, Rescan SD & Config, Save `v5` (`128 B`, backwards-compatible `v3/v4` auto-migration), **Atomic Reset All (`mod_hook_rollback_all`)**, and Live Telemetry.

## Build & Verification Status
- `S5_MOD.BIN`: `94,752 B` payload + `43,328 B` BSS (`138,080 B` total, `13.1%` of `1 MB` window), zero VFP instructions verified via Capstone.
- `reports/verification_summary.json`: `all_passed: true` across all 10 offline suites (`hardware_tested: false`).
