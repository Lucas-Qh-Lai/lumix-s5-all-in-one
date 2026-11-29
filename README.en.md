[中文](README.md) | [English](README.en.md)

# Panasonic Lumix DC-S5 (FW V2.9) All-in-One Open-Source Firmware (Mode-A)

> ⚠️ **Open-Source Integration & Attribution Notice**
> This repository is **not** original low-level reverse engineering; it is a unified engineering integration, **Mode-A thin resident + runtime hot-load** re-architecture, and offline emulation/verification suite combining existing community open-source modules:
> - All underlying FW V2.9 symbol addresses, boot-integrity rules, TTL flash latency algorithms, Fn2 live preview, MBG3 menu wallpaper engine, Direct-YCbCr LUT baking, Cinema Mode, and AES-5 firmware tooling belong to their respective original authors listed below.
> - If you find this integration useful, **please star the upstream repositories first and read their original technical documentation**.

---

## 1. Upstream Credits & Acknowledgements

| Repository | Author | Integrated / Referenced Contribution |
|---|---|---|
| [lumimod/lumix-s5](https://github.com/lumimod/lumix-s5) | lumimod | Control Center UI framework, SD `.cube` parser, S5II-style bottom LUT bar, Direct-YCbCr JPEG baking (`hook.c` + `pb3_stub.c`), playback double-LUT fix (`0x866AE770`), Live HDMI unlock |
| [lumimod/S5UpdateBypass](https://github.com/lumimod/S5UpdateBypass) | lumimod | `S5UpdateBypass v0.1.3` workflow and optional persistent ECDSA bypass (`0x068C704E`) |
| [lumimod/Lumix_Tool](https://github.com/lumimod/Lumix_Tool) | lumimod | Sound replacement table (`0x06E35100`), 4-tier brick recovery guidance & `recover.py` / `s5svc.py` |
| [lumimod/S5-reverse-engineering-core](https://github.com/lumimod/S5-reverse-engineering-core) | lumimod | MC801 FW V2.9 official SHA-256s, function map, Cinema Mode 12-halfword zero-processing patch |
| [lumimod/s5-emulator](https://github.com/lumimod/s5-emulator) | lumimod | QEMU ARMv7 dual-alias MMU (`0x8xxxxxxx <-> 0x0xxxxxxx`) firmware emulation harness |
| [lumimod/s5-unlocker](https://github.com/lumimod/s5-unlocker) | lumimod | Top-of-menu expanded video UI/WL arrays & excluded mode stability research |
| [huaimin233/DC-S5-Flash-Delay-Fix](https://github.com/huaimin233/DC-S5-Flash-Delay-Fix) | huaimin233 | TTL shutter-lag optimizer (`ADAPTIVE v4.5` / `SAFE-SINGLE` / `STOCK-OPT`) & `FLASH120` auto-120fps |
| [huaimin233/Panasonic-S5-flash-with-real-time-preview-](https://github.com/huaimin233/Panasonic-S5-flash-with-real-time-preview-) | huaimin233 | Fn2 flash ambient live-exposure preview dual-hook engine (`0x86370000` + `0x86373D00`) |
| [huaimin233/S5-Custom-Menu-Background](https://github.com/huaimin233/S5-Custom-Menu-Background) | huaimin233 | `MBG3` custom menu background engine (LZ77 + OSD redraw self-heal + 4-channel UI colors) |
| [lumimod/panasonic-aes5](https://github.com/lumimod/panasonic-aes5) | lumimod | Panasonic AES-5 `.bin` firmware container unpacker/packer |

---

## 2. Mode-A Architecture: Thin Resident Base + Full Runtime `S5_MOD.BIN`

Instead of flashing bulky static patches into camera NAND (including protected boot/updater literal pools such as `0x06462C34` / `0x06462C40`), this integration uses **Mode-A Runtime Hot-Loading**:
1. **Minimal NAND Base (`S5___V30_stock_ecdsa.bin` / `S5___V30.bin`)**:
   - `03_program.bin` only carries `1,424 B` `s5_loader.c` (`0x070F8000`) plus 7 minimal branch hooks strictly `>= 0x064759BE`.
   - `07_postboot3.bin` only carries the `80 B` `pb3_stub.c` JPEG hook (`0x879F7900`).
   - `20_osdover.bin` performs exact-length UTF-16LE label replacement (`像素更新->控制中心`, `Pixel Refresh->ControlCenter`).
   - **`00..02_loader1..3.bin` and `05_postboot1.bin` remain 100% stock**, and **zero static video whitelist patches are written to NAND**.
2. **Hot-Pluggable SD Module (`dist/S5_MOD.BIN`, `62,156 B`)**:
   - Loaded on-demand into DRAM (`0x07100000`) from `A:\S5_MOD.BIN` (or `B:\S5_MOD.BIN`) on the first physical button press or upon opening Setup Menu.
   - Applies RAM patches via verified guarded writes + Cortex-A D-cache clean/invalidate + SMP `ICIALLUIS`.
   - **Pulling the SD card and rebooting returns the camera to 100% factory V2.9 runtime behavior**, and module upgrades only require replacing `S5_MOD.BIN` on the card.

### Two Base Images Provided

| Image | Use Case | Protected Boot & Updater Integrity (`verify_boot_integrity.py`) |
|---|---|---|
| `dist/S5___V30_stock_ecdsa.bin` (**Recommended**) | Daily use; flashes via standard temporary `S5UpdateBypass` session | `3/3` bootloaders + `15/15` protected program regions **0-byte diff** (`PASS`) |
| `dist/S5___V30.bin` (`--permanent-ecdsa`) | Keeps persistent signature bypass for future in-camera custom updates | `3/3` bootloaders + `14/15` stock + exact declared 2 B patch at `0x068C704E` (`D021->E023`) (`PASS`) |

> ⚠️ **Offline Verification Notice**: All artifacts have passed **8 offline verification suites** (static guards, boot integrity checks, QEMU ARMv7-A dual-alias emulation, and Unicorn CPU emulation; `hardware_tested: false`). Real-camera hardware testing has **not** yet been run for this integrated build.

---

## 3. Integrated Features & 2-Page Chinese Control Center

Open via **Setup → ControlCenter** (replaces Pixel Refresh entry).

- **Page 1 `[1/2]`**:
  0. `实时 LUT 槽位`: Off / Builtin 1..4 / `SD01..SD100` (reads `A:\LUT\LIST.TXT`, up to 100 `.cube` LUTs for Live View + Direct-YCbCr JPEG baking)
  1. `LUT 快捷键`: Stock / `Fn: S5II Bottom LUT Bar` (default) / `Fn: Open Control Center`
  2. `LUT 格调与防双叠`: All Photo Styles + Playback double-LUT fix (`0x866AE770`) / V-Log only + fix / Stock playback
  3. `6K/5.9K扩容+不限时`: Runtime 4-mode top-of-menu MOV expansion + unlimited recording time (`0x868261B6`) + Live HDMI (`0x866ACC9C`/`0x8664425C`)
  4. `Cinema Mode 零处理`: 12-halfword zero V-Log sharpening & 2D/3D NR at slider `0.0` (`+0.5..+10.0` remains stock)
  5. `相机提示音模式`: Stock / Mute AF beep / Custom SD WAV sounds (`A:\SOUNDS\00.wav .. 27.wav`)
  6. `菜单主题配色`: Cyan-Blue / Amber / Emerald overlay theme
- **Page 2 `[2/2]`**:
  7. `TTL 闪光延迟优化`: Stock OFF / `ADAPTIVE v4.5` (`~19-35ms`) / `SAFE-SINGLE` (`~45-59ms`) / `STOCK-OPT` (`~80-95ms`)
  8. `插灯自动 120fps`: Stock 60fps / `EVF 120fps` / `DFD 120fps`
  9. `旧副厂灯兼容模式`: Standard bounce report vs. `bounce_report=0` for legacy 3rd-party triggers
  10. `Fn2 闪光实时预览`: Ambient exposure live-preview toggle via Fn2 (rearms on ISO edit, restores real flash mode on shutter release)
  11. `自定义菜单背景`: Loads `A:\MENU_BG.BIN` (`MBG3`) wallpaper & 4-channel UI colors
  12. `恢复默认 / 全部关闭`: Safe instant rollback of all runtime modules to factory defaults
  13. `保存配置并退出`: Persists `A:\S5_CC.CFG` (`80 B` v4 config, backward-compatible with v3) and closes overlay

### ⚠️ Critical Flash Safety Warnings

- **High-Speed Sync (HSS) Overexposure Warning**: You **MUST** set **Item #7 (TTL Flash Optimization) back to `原厂关闭` (Stock OFF)** whenever shooting **HSS**; leaving low-latency / single pre-flash active during HSS causes severe overexposure. (Control Center displays an amber footer warning whenever cursor is on items #7–#9.)
- **Fn2 Preview Camera Settings**: Set camera **Fn2 = OFF** and **Constant Preview = ON**, and shoot in **M mode + Forced Flash**.

---

## 4. Video Mode Expansion & Excluded Modes Policy

### Enabled Top-of-Menu Modes (Preserves All 17 NTSC + 11 PAL Stock MOV Modes)

| System | QID | Mode Spec | ROM Descriptor | Status |
|---|---|---|---|---|
| **NTSC** | `0x00ED` (`0x80ED`) | **6K Open Gate (`5952×3968`, 3:2) 23.98p** 10-bit 4:2:0 H.265 200M | `0x070C6F50` | **Enabled (Top)** |
| **NTSC** | `0x00F4` (`0x80F4`) | **5.9K (`5888×3312`, 16:9) 29.97p** 10-bit 4:2:0 H.265 200M | `0x070C7040` | **Enabled (Top)** |
| **NTSC** | `0x00F1` (`0x80F1`) | **5.9K (`5888×3312`, 16:9) 23.98p** 10-bit 4:2:0 H.265 200M | `0x070C6FF0` | **Enabled (Top)** |
| **PAL** | `0x00F3` (`0x80F3`) | **5.9K (`5888×3312`, 16:9) 25.00p** 10-bit 4:2:0 H.265 200M | `0x070C7068` | **Enabled (Top)** |

For details on cold-boot behavior when powered off in `0x00ED`, see [reports/coldboot_video_analysis.md](reports/coldboot_video_analysis.md).

### Explicitly Excluded / Unverified Modes (Documented Only, Never Injected)
- `0x00B7`, **5 ALL-I candidates**, and **4 stalled/unstable modes (`0x00EF`, `0x00F0`, `0x00EE`, `0x00F2`)** are deliberately omitted from UI/WL tables.
- **S1H Hardware Waveform (`AVIO_SetWfm` @ `0x0678DA82`)**: Disassembly proves a 5-argument semaphore-guarded call bound to private structs; intentionally excluded until fully reversed (see [HANDOFF.md](HANDOFF.md)).

---

## 5. Installation (`S5UpdateBypass v0.1.3`) & 4-Tier Recovery

1. Ensure camera starts on **official FW V2.9** with >70% battery.
2. Follow [lumimod/S5UpdateBypass](https://github.com/lumimod/S5UpdateBypass) `v0.1.3` to enable the temporary ECDSA update bypass.
3. **Mandatory Safety Step**: After triggering Service/Bypass mode, **unplug all USB cables** and **power-cycle via the physical OFF/ON switch WITHOUT removing the battery** to cleanly exit Service Mode before flashing.
4. Copy **one** base binary renamed as `A:\S5___V30.bin` (recommended: `S5___V30_stock_ecdsa.bin`) plus `A:\S5_MOD.BIN` (and optional `MENU_BG.BIN`, `LUT\`, `SOUNDS\`) onto SD Slot 1 (`A:\`).
5. Trigger **Setup → Version Disp. → Firmware Update** to `V3.0` and wait cleanly for automatic reboot.

### 4-Tier Recovery Ladder
1. **Tier 1 (Runtime issue)**: Eject the SD card and reboot — without `S5_MOD.BIN`, the base behaves 100% as stock FW V2.9.
2. **Tier 2 (Config/state corruption)**: Delete `A:\S5_CC.CFG` or use Control Center Item #12 (`[重置全关]`).
3. **Tier 3 (Full NAND stock restore)**: Flash official `S5___V29.bin` or follow `tools/recover.py`.
4. **Tier 4 (Service recovery)**: Use `tools/recover.py` / `tools/s5svc.py` workflows adapted from [Lumix_Tool](https://github.com/lumimod/Lumix_Tool).

---

## 6. Build Tools, Verification & Measured Checksums

### Custom Wallpaper (`tools/make_menu_bg.py`) & Custom Sounds
```bash
.venv/bin/python tools/make_menu_bg.py --input bg.png --out dist/MENU_BG.BIN \
  --cat-icon "#FFFFFF" --sub-icon "#DCDCDC" --title-text "#FFFFFF" --list-text "#EAEAEA"
```
Custom sounds: place 44.1kHz mono 16-bit PCM WAV files as `A:\SOUNDS\00.wav .. 27.wav` (strictly capped to `< 3 MiB` at `[0x0F000000, 0x0F2F0000)`, zero overlap with Fn2 RAM at `0x8F301014`).

### Full Build & Verification Commands
Prerequisite: build `panasonic-aes5` from [lumimod/panasonic-aes5](https://github.com/lumimod/panasonic-aes5) and place it at `tools/panasonic-aes5` (excluded from Git).
```bash
.venv/bin/python tools/unpack_official.py
.venv/bin/python tools/build_all.py
.venv/bin/python tests/test_static_guards.py
PYTHONPATH=tools .venv/bin/python -m unittest -v tools/test_boot_integrity.py
.venv/bin/python tools/verify_boot_integrity.py --candidate dist/S5___V30_stock_ecdsa.bin --official-bin work/official/S5___V29.bin --report reports/boot_integrity_stock_ecdsa.json
.venv/bin/python tools/verify_boot_integrity.py --candidate dist/S5___V30.bin --official-bin work/official/S5___V29.bin --permanent-ecdsa --report reports/boot_integrity_permanent_ecdsa.json
docker run --rm -v "$PWD:/ws" -w /ws s5-qemu:alpine python3 tests/test_video_qemu.py
docker run --rm -v "$PWD:/ws" -w /ws s5-qemu:alpine python3 tests/test_control_center_qemu.py
docker run --rm -v "$PWD:/ws" -w /ws s5-qemu:alpine python3 tests/test_menu_bg_qemu.py
.venv/bin/python tests/test_ttl_unicorn.py
.venv/bin/python tests/test_fn2_unicorn.py
.venv/bin/python tools/gen_verification_summary.py
```

### Measured Artifacts (`dist/SHA256SUMS.txt`) & Test Matrix (`reports/verification_summary.json`)

| Artifact | Size (`Bytes`) | SHA-256 |
|---|---|---|
| `dist/S5___V30.bin` | `90,238,464` | `bedcbd46cde181ff3202e61162e82128b5c8bdbb995e7a3c4d6cc1582b76d1e5` |
| `dist/S5___V30_stock_ecdsa.bin` | `90,238,464` | `4acd137c2f64e3a015c4d400944e259285280a53ad485d89a5ba569301fabdd7` |
| `dist/S5_MOD.BIN` | `62,156` | `bdc8e9bae1faa1c7ce8132a1fdaa1824dfc55a837b04d96fb0d3a0cab4bd41e5` |
| `dist/MENU_BG.BIN` (sample) | `10,544` | `a4db862e69c3a3a9395f55fbdca30971f3346471e0ecdd3d86d0fd2aa23822df` |

- `tests/test_static_guards.py`: **70/70** static guards + **9/9** code caves PASS
- `tools/test_boot_integrity.py`: **7/7** unit tests OK
- `verify_boot_integrity.py` (`stock_ecdsa`): **3/3** loaders + **15/15** stock protected regions PASS
- `verify_boot_integrity.py` (`permanent_ecdsa`): **3/3** loaders + **14/15** stock + `0x068C704E` 2B PASS
- `tests/test_video_qemu.py` (QEMU): **5 checks**, **8 native QID evaluations** PASS
- `tests/test_control_center_qemu.py` (QEMU): **9 checks** PASS (`VG_SCISSORING=0x1131`)
- `tests/test_menu_bg_qemu.py` (QEMU): **4 checks** PASS (`10544 B`)
- `tests/test_ttl_unicorn.py` (Unicorn): **20/20 checks** PASS
- `tests/test_fn2_unicorn.py` (Unicorn): **21/21 checks** PASS

---

## 7. Contributing

Pull requests and hardware test logs are welcome: keep all new modules inside `mod/` / `S5_MOD.BIN`, never touch `[0x06280000, 0x064759BE)` in NAND, always synchronize writes through `mod_mem.h`, and never commit AES keys, personal local paths, or official firmware images.
