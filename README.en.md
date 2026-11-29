[中文](README.md) | [English](README.en.md) | [Real-Camera Test Guide (ZH)](docs/REAL_CAMERA_TEST_GUIDE.md) | [HANDOFF (ZH)](HANDOFF.md)

# Panasonic Lumix DC-S5 (FW V2.9) All-in-One Open-Source Firmware (Mode-A)

> [!CAUTION]
> **⚠️ Disclaimer & Brick Risk Warnings (Read Before Flashing)**
> 1. **Warranty & Liability**: This open-source integration is provided **"AS IS"** strictly for educational and personal research purposes and has **no affiliation with Panasonic Corporation**. Custom firmware flashing, USB service-mode memory writes, and signature-bypass tools carry **real risk of warranty voidance, instability, or permanent hardware bricking**. All risks are assumed solely by the user.
> 2. **Strict Model Scope**: For **Mark I Panasonic Lumix DC-S5 (`MC801` / `pvc03v`) ALREADY on official FW V2.9 ONLY**. **NEVER** flash to S5II, S5IIX, S5D, S1, S1H, or unknown/older base firmware.
> 3. **Hardware Testing Status Disclosure (Base Flashed on Real S5; `S5_MOD.BIN` Live Load Pending)**: All components have passed **10 offline verification suites** (static guards, boot integrity checks, full coexistence QEMU ARMv7-A emulation, and Unicorn CPU instruction emulation). On real DC-S5 (V2.9) hardware, the **thin Mode-A NAND base has been flashed and booted cleanly** (`控制中心` appears in Setup; Version Disp. still shows `2.9` by design), while **live SD hot-loading of `S5_MOD.BIN` is pending next-round debugging (see [HANDOFF.md](HANDOFF.md))**. Always start with **Phase 1 (Base-only without `S5_MOD.BIN`)** in [docs/REAL_CAMERA_TEST_GUIDE.md](docs/REAL_CAMERA_TEST_GUIDE.md).
> 4. **Honest Boot & Recovery Boundaries**:
>    - Even though `00..02_loader1..3.bin` contain zero byte diffs, **Panasonic's stock updater may still erase and rewrite `loader1/2/3`**. Power loss, battery removal, or SD ejection during NAND flashing can still brick the camera.
>    - The shared version check at `0x06867D12` remains **100% stock**; flashing `V3.0` prevents naive stock-menu downgrade back to `V2.9` without recovery/bypass assistance.
>    - Recovery Channel 4 resides inside `program`, not an immutable mask ROM, and depends on functional early boot, power, and flash.
> 5. **High-Speed Sync (HSS) Overexposure Warning**: You **MUST** switch **Item #7 (TTL Flash Optimization)** back to **`原厂关闭` (Stock OFF)** whenever shooting **HSS**! Leaving low-latency pre-flash enabled with HSS causes severe overexposure.

---

## 1. Quick-Start & User Guide

### 1.1 Preparing SD Card Files & Choosing a Base Binary

| SD Path | Source / Purpose | Notes |
|---|---|---|
| `A:\S5___V30.bin` | Rename **`dist/S5___V30_stock_ecdsa.bin`** -> `S5___V30.bin` | ⭐ **Recommended for first test & daily use**: `3/3` bootloaders + `15/15` protected program regions have **0-byte diff** from stock V2.9 |
| *(or)* `A:\S5___V30.bin` | `dist/S5___V30.bin` (`--permanent-ecdsa`) | Keeps persistent 2-byte ECDSA bypass (`0x068C704E`); **never mix both or copy both simultaneously** |
| `A:\S5_MOD.BIN` | `dist/S5_MOD.BIN` (`62,156 B`) | **Runtime Hot-Load Module** containing all 8 feature suites (pull SD card & reboot to return to stock runtime) |
| *(optional)* `A:\LUT\` | `A:\LUT\LIST.TXT` + `*.cube` / `*.vlt` | Up to **100 3D LUTs** (auto-probes `001.CUBE`/`001.VLT`..`100` if `LIST.TXT` omitted) |
| *(optional)* `A:\MENU_BG.BIN` | Built via `tools/make_menu_bg.py` | `MBG3` custom wallpaper + 4-channel UI color palette |
| *(optional)* `A:\SOUNDS\00..27.wav` | `44100 Hz`, `1ch Mono`, `16-bit LE` PCM WAV | Custom UI/AF sounds (strictly capped `<= 3 MiB`) |

### 1.2 Flashing Steps (`S5UpdateBypass v0.1.3`)

1. Confirm camera runs **official FW V2.9** and battery is **>70%**. Place `A:\S5___V30.bin` on SD Slot 1 (`A:\`). *(For safest first test, hold back `S5_MOD.BIN` until Phase 1 boots cleanly!)*
2. Power off camera, set **Mode Dial = `P`**, **Drive Dial = `Single`**, then hold **`PLAY + AF-ON`** while powering on to enter USB Service Mode (`04DA:2370`). *(Windows: use Zadig to bind `WinUSB` strictly to `04DA:2370` only.)*
3. Open [**S5UpdateBypass v0.1.3**](https://github.com/LumiMod/s5-update-bypass/releases/tag/v0.1.3), click **Connect**, verify `layout = V2.9` / `code = 0xD021` / `switch = 0x0000` (abort immediately if `unknown`/error), then apply default **`full`** bypass + service lock clear and verify halfword readback succeeds.
4. **⚠️ Real-Hardware Verified Step — DO NOT Reboot Before Flashing! (Flash Directly in Same Session)**:
   - Confirmed on real DC-S5 hardware (verified by reconnecting `S5UpdateBypass`): power-cycling the camera (even **without** removing the battery) reloads `03_program.bin` on real hardware and resets `0x8631801A` back to `0x0000` (`ECDSA on`), causing the updater to abort after 2–3 seconds ("Turn the camera off and then on again").
   - **Correct Procedure**: Click **Disconnect** -> **unplug USB cable** -> **DO NOT power off or reboot!** Press `MENU` immediately in the same session and go directly to **Setup → Version Disp. → Firmware Update** (`full` mode already cleared the service-mode menu lock `0x88AA0DE4 = 0`, keeping `0x8631801A = 1` intact in RAM).
5. Confirm update to `V3.0` and wait patiently (2–3 min) for automatic reboot without touching power/battery/SD card. *(Note: `Version Disp.` still shows `2.9` after flashing because internal program strings `0x063B0000`/`0x063181E2` stay stock — check Setup menu for `控制中心`/`ControlCenter` instead.)*
6. After reboot succeeds, **delete/move `A:\S5___V30.bin` off the SD card** and add `A:\S5_MOD.BIN`.

### 1.3 Daily Controls & 2-Page Control Center Overview (14 Items)

Open via **Setup → `ControlCenter` (`控制中心`)**. Navigate with `Up/Down` (auto-switches Page `[1/2]` <-> `[2/2]`), `Left/Right` to change values, `SET` to confirm/`+10` LUTs, `PLAY`/`Q` to close.

- **Page 1 `[1/2]`**:
  0. `实时 LUT 槽位`: Off / Builtin 1..4 / `SD01..SD100` (Live View + Direct-YCbCr JPEG baking)
  1. `LUT 快捷键`: Stock / `Fn: S5II Bottom LUT Bar` (default) / `Fn: Open Control Center`
  2. `LUT 格调与防双叠`: All Photo Styles + Playback double-LUT fix (`0x866AE770`) / V-Log only + fix / Stock playback
  3. `6K/5.9K扩容+不限时`: Top-of-menu 4 verified modes (`0x00ED/F4/F1/F3` NTSC/PAL) preserving all 17+11 stock MOV modes + unlimited timer (`0x868261B6`) + Live HDMI
  4. `Cinema Mode 零处理`: 12-halfword zero V-Log sharpening & 2D/3D NR at slider `0.0` (`+0.5..+10.0` stays stock)
  5. `相机提示音模式`: Stock / Mute AF beep / Custom SD WAV (`A:\SOUNDS\00..27.wav`)
  6. `菜单主题配色`: Cyan-Blue / Amber / Emerald
- **Page 2 `[2/2]`**:
  7. `TTL 闪光延迟优化`: Stock OFF / `ADAPTIVE v4.5` (`~19-35ms`) / `SAFE-SINGLE` (`~45-59ms`) / `STOCK-OPT` (`~80-95ms`) — **⚠️ MUST be OFF for HSS!**
  8. `插灯自动 120fps`: Stock 60fps / `EVF 120fps` / `DFD 120fps`
  9. `旧副厂灯兼容模式`: Standard bounce report vs. `bounce_report=0` for legacy triggers
  10. `Fn2 闪光实时预览`: Ambient live preview toggle (requires **Fn2 = OFF**, **Constant Preview = ON**, **M + Forced Flash**)
  11. `自定义菜单背景`: Load `A:\MENU_BG.BIN` (`MBG3`) + 4-channel UI colors
  12. `恢复默认 / 全部关闭`: Roll back all runtime modules 100% bit-exact to stock
  13. `保存配置并退出`: Save `80 B` `A:\S5_CC.CFG` (v4, backward-compatible with v1/v3) & close

### 1.4 4-Tier Recovery Ladder
1. **Tier 1**: Remove SD card and reboot (`S5_MOD.BIN` skipped -> 100% stock runtime; base hooks remain in NAND).
2. **Tier 2**: Delete `A:\S5_CC.CFG` or trigger Item #12 `[重置全关]`.
3. **Tier 3**: Re-flash official `S5___V29.bin` using bypass/recovery tooling (`0x06867D12` remains stock).
4. **Tier 4**: USB Service Mode (`04DA:2370`) recovery guidance via [Lumix_Tool](https://github.com/LumiMod/Lumix_Tool) / `tools/recover.py` / `tools/s5svc.py` (Channel 4 resides in `program`, requires intact power/boot).

---

## 2. Open-Source Integration Notice & Verified Upstream Credits

This repository is an open-source engineering integration & Mode-A re-architecture — all low-level RE and module innovations belong to their original authors (all URLs verified HTTP `200`):

| Upstream Repository | Author | Contribution Integrated / Referenced |
|---|---|---|
| [LumiMod/lumix-s5-v29-firmware](https://github.com/LumiMod/lumix-s5-v29-firmware) | `LumiMod` | Mode-A `s5_loader.c` + `pb3_stub.c`, Control Center, Direct-YCbCr LUT baker (`hook.c`), S5II LUT bar, `0x866AE770` fix, Live HDMI, `pack_firmware.py` & `panasonic-aes5` binary tooling |
| [LumiMod/s5-update-bypass](https://github.com/LumiMod/s5-update-bypass) | `LumiMod` | `S5UpdateBypass v0.1.3` USB RAM bypass & in-place service lock (`0x88AA0DE4`) clearing tool |
| [LumiMod/Lumix_Tool](https://github.com/LumiMod/Lumix_Tool) | `LumiMod` | Sound replacement table (`0x06E35100`), `recover.py` / `s5svc.py`, 4-tier recovery research |
| [LumiMod/s5-emulator](https://github.com/LumiMod/s5-emulator) | `LumiMod` | QEMU ARMv7-A dual-alias MMU (`0x8xxxxxxx <-> 0x0xxxxxxx`) emulation framework |
| [williamwu1234/S5-reverse-engineering-core](https://github.com/williamwu1234/S5-reverse-engineering-core) | `williamwu1234` | FW V2.9 hashes, symbol map, Cinema Mode (`John Druzbik`), S1H WFM research |
| [rileydeacon/s5-unlocker](https://github.com/rileydeacon/s5-unlocker) | `rileydeacon` | Top-of-menu expanded video UI/WL arrays (`0x00ED/F4/F1/F3`) & excluded mode stability notes |
| [huaimin233/DC-S5-Flash-Delay-Fix](https://github.com/huaimin233/DC-S5-Flash-Delay-Fix) | `huaimin233` | TTL shutter-lag optimizer (`ADAPTIVE v4.5` / `SAFE-SINGLE` / `STOCK-OPT`) & `FLASH120` |
| [huaimin233/Panasonic-S5-flash-with-real-time-preview-](https://github.com/huaimin233/Panasonic-S5-flash-with-real-time-preview-) | `huaimin233` | Fn2 flash ambient live preview dual-hook state machine (`0x86370000` + `0x86373D00`) |
| [huaimin233/S5-Custom-Menu-Background](https://github.com/huaimin233/S5-Custom-Menu-Background) | `huaimin233` | `MBG3` wallpaper engine, warm-reboot sentinel (`pal[421]`), 4-channel UI colors |
| [yis2014/Lumix_S5](https://github.com/yis2014/Lumix_S5) | `yis2014` | DC-S5 research consolidation & reference |
| [Siegfried82/s5-qemu-research](https://github.com/Siegfried82/s5-qemu-research) | `Siegfried82` | Early S5 QEMU boot & peripheral modeling |

---

## 3. Technical Details, Build & Full Verification Matrix

- **27-Partition Container Diff**: Only `[3] 03_program.bin`, `[7] 07_postboot3.bin`, and `[20] 20_osdover.bin` are modified (`24/27` entries 0-byte diff). Static video whitelist pointers (`0x06462C34/40`) inside `[0x06280000, 0x064759BE)` are NEVER patched in NAND — see [reports/coldboot_video_analysis.md](reports/coldboot_video_analysis.md).
- **4 Verified Top-of-Menu Video Modes**: NTSC `0x00ED` (`6K OG 23.98p`), `0x00F4` (`5.9K 29.97p`), `0x00F1` (`5.9K 23.98p`); PAL `0x00F3` (`5.9K 25.00p`). All 17 NTSC + 11 PAL stock MOV modes stay intact underneath. Excluded: `0x00B7`, 5 ALL-I candidates, `0x00EF/F0/EE/F2`, and S1H `AVIO_SetWfm` (`0x0678DA82`, see [HANDOFF.md](HANDOFF.md)).
- **`VG_SCISSORING = 0x1131`**: Verified via disassembly of `0x064DD4F0` and QEMU trap.
- **Collision-Free Memory Map**: Fn2/TTL/FLASH120 caves in `0x86370000..0x863786FF`; Custom Sound DMA strictly `< 0x0F2F0000` (Fn2 state at `0x8F301014` untouched); MBG3 code/cfg at `0x8726102E..0x87266C7F` + scratch at `0x87C10000..0x87CBFFFF` + dynamic `05_postboot1` RAM hooks.

### Build & 10-Suite Verification Commands
Prerequisite: obtain `panasonic-aes5` from [LumiMod/lumix-s5-v29-firmware](https://github.com/LumiMod/lumix-s5-v29-firmware) and place at `tools/panasonic-aes5` (gitignored).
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
docker run --rm -v "$PWD:/ws" -w /ws s5-qemu:alpine python3 tests/test_full_coexistence_qemu.py
.venv/bin/python tests/test_ttl_unicorn.py
.venv/bin/python tests/test_fn2_unicorn.py
.venv/bin/python tools/gen_verification_summary.py
```

### Measured Checksums (`dist/SHA256SUMS.txt`) & Results (`reports/verification_summary.json`)
- `dist/S5___V30.bin` (`90,238,464 B`): `bedcbd46cde181ff3202e61162e82128b5c8bdbb995e7a3c4d6cc1582b76d1e5`
- `dist/S5___V30_stock_ecdsa.bin` (`90,238,464 B`): `4acd137c2f64e3a015c4d400944e259285280a53ad485d89a5ba569301fabdd7`
- `dist/S5_MOD.BIN` (`62,156 B`): `bdc8e9bae1faa1c7ce8132a1fdaa1824dfc55a837b04d96fb0d3a0cab4bd41e5`
- `dist/MENU_BG.BIN` (`10,544 B`): `a4db862e69c3a3a9395f55fbdca30971f3346471e0ecdd3d86d0fd2aa23822df`
- All 10 suites pass: `test_static_guards.py` (**70/70 & 9/9**), `test_boot_integrity.py` (**7 tests OK**), `verify_boot_integrity.py` (`stock_ecdsa` **15/15 stock**, `permanent_ecdsa` **14/15 + 2B declared**), `test_video_qemu.py` (**5 checks / 8 QIDs**), `test_control_center_qemu.py` (**9 checks**), `test_menu_bg_qemu.py` (**4 checks**), **`test_full_coexistence_qemu.py` (10 checks)**, `test_ttl_unicorn.py` (**20/20**), `test_fn2_unicorn.py` (**21/21**).
