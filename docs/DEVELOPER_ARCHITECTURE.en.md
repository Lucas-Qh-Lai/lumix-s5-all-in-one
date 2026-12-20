> [简体中文](./DEVELOPER_ARCHITECTURE.md) | **English**

# LUMIX S5 All-in-One `v1.2.0` — Developer Architecture & Reverse-Engineering Guide

> Written for firmware researchers, ARMv7-A developers, and plugin contributors. Photographers should start with [README.en.md](../README.en.md) and the [Install & Upgrade Guide](INSTALL_GUIDE.en.md).

---

## 1. Target Hardware & Safety Redlines

- **Target Camera**: Panasonic Lumix DC-S5 (`MC801`, official firmware baseline **`V2.90`**)
- **CPU / ISA**: ARMv7-A (Cortex-A7/A9), Thumb-2
- **Toolchain Flags**:
  `-target armv7-none-eabi -mthumb -mno-movt -mfpu=none -mfloat-abi=soft -fno-vectorize -fno-slp-vectorize`
  - Strictly **0 FPU/VFP instructions** across base, Core, and all 8 `.S5P` plugins.
  - Runtime code patching must execute full cache synchronization: **`DCCIMVAC (c7,c14,1)` + `ICIALLUIS` + `ICIALLU` + `BPIALL` + `dsb sy` + `isb`**.

### Non-Negotiable Hardware Redlines (`mod/mod_mem.h` & `tools/boot_integrity_policy.json`)

1. **No static edits inside NAND protected or hard-locked partitions**:
   - Never statically write inside `03_program.bin` `[0x06280000, 0x064759BE)` (especially **`0x063C1982`**).
   - Keep `00_loader1.bin`, `01_loader2.bin`, `02_loader3.bin`, and all 23 calibration/boot partitions byte-identical to stock.
   - Unified base `S5___V30.bin` never touches `[30] rootfs1`, `[31] rootfs2`, `05_postboot1`, or `09_postboot5`; Linux/SSH/CPU3 experiments remain isolated in [`extras/net-devkit/`](../extras/net-devkit/).
2. **Never patch leaf physical key handler `0x066BFD22`** or intercept video record limit `0x068263CE`.
3. **Permanently banned hardware-crash paths**:
   - **5.4K Open Gate (`0x00EF` / `0x00F0`)**: hard black-screen hang on hardware.
   - **Handheld High-Res `0x502`**: stalls at 13%; only `0x501` 8-frame IBIS path is used.
   - **Forced SD `SDR104 (200 MHz)`**: lacks CMD19 phase tuning on S5, risking silent corruption.
4. **Continuous USB-C PD caution**: Avoid prolonged recording or flashing over weak USB power banks.

---

## 2. Modular Plugin Architecture (ABI v4)

### 2.1 Memory Map

```text
0x070F8000 - 0x070FBFBF  (16 KB)   s5_loader.c resident base + BootGuard @ 0x07203000
0x070FBFC0 - 0x070FBFFF  (64 B)    S5BaseIdentity ("S5BV") static probe
0x070FC000 - 0x070FC08F  (144 B)   S5ModTable (ABI v4)
0x070FC090 - 0x070FC0CF  (64 B)    S5BaseIdentity live RAM mirror
0x07100000 - 0x0714FFFF  (320 KB)  Core S5_MOD.BIN (Control Center UI, 2bpp 24px font, plugin mgr, hook engine)
0x07150000 - 0x07167FFF  (96 KB)   Slot 0: S5_VID.S5P   (6K/5.9K/3K OG, FHD 120/100p w/ audio, ALL-I, LPCM24)
0x07168000 - 0x07177FFF  (64 KB)   Slot 1: S5_AF.S5P    (AF-C/AF-S, 11-category v1.2 117-layer PVANET-lite AI AF)
0x07178000 - 0x0718BFFF  (80 KB)   Slot 2: S5_PHOTO.S5P (96MP 0x501, H+/E-Shutter/AF-C burst, Live ND, HZOOM, Beauty)
0x0718C000 - 0x071A7FFF  (112 KB)  Slot 3: S5_COLOR.S5P (17³ YCbCr LUT, ARRI LogC3/K1S1, SpektraFilm, Polaroid)
0x071A8000 - 0x071BBFFF  (80 KB)   Slot 4: S5_LIVE.S5P  (Still-only True Live Photo, HLG->HEIC, RW2->S5M2)
0x071BC000 - 0x071CBFFF  (64 KB)   Slot 5: S5_FLASH.S5P (TTL v4.5 + HSS auto-bypass, 120Hz LV, M/TTL burst)
0x071CC000 - 0x071DFFFF  (80 KB)   Slot 6: S5_MON.S5P   (WFM/VSC, HUD, Synchro, Gyroflow, False Color, Power-Off Curtain)
0x071E0000 - 0x071F7FFF  (96 KB)   Slot 7: S5_SYS.S5P   (PR #103 3.77x playback, SD power, Safe Format, 27 langs, Flow, GPS)
0x071F8000 - 0x071F8FFF  (4 KB)    S5PluginStatusTable (8x44B live state + hit counters)
0x071F9000 - 0x071F9FFF  (4 KB)    S5AfLiveBus (lock-free live AI boxes + touch tap bus)
0x07200000 - 0x072000FF  (256 B)   CcState runtime state (cold boot all-off when no S5_CC.CFG)
0x07200100 - 0x07202FFF            SD LUT directory cache (up to 100 slots)
0x07203000 - 0x07203FFF            BootGuard crash counter & safe-mode sentinel
```

### 2.2 Video Pipeline Highlights (`plugins/p_vid.c` & `plugins/p_vid_og3k.h`)

- **3K Open Gate (`2880×1920 3:2`, 48/50/59.94p)**: IMX410 full-sensor 2×2 binning via cloned `NTSC DIR1` (`0x06FB0778`), cloned `TG48` (`0x06FC0490`), dual-tile HEVC descriptors, `05_postboot1` T4 UTF-16LE labels, `07_postboot3` VCL/FPS admit, and `0x0679FA9A` LiveView 3:2 aspect hook guarded by `0x0B397588 bit2` (Video mode check).
- **Native FHD `1920×1080` 119.88p (`0x00C6`) & 100.00p PAL (`0x00C7`) with 48 kHz LPCM Audio**: Unlocks Panasonic's built-in `fmt_tbl 0x2D1` (`PCQ`, HEVC 10-bit 4:2:0 150 Mbps, `0x105A`/`0x105B` encoder descriptors, `r[7]=2` LPCM audio enabled) via jump-table patches `0x067E70E8`/`0x067E70EC`, NTSC (`0x066B7898` mask `0x02BB`) & PAL (`0x066B78B4` mask `0xA2`) FPS admission, and extended NTSC (44-entry) / PAL (25-entry) `DIR1` mapping sensor modes `0x0E`/`0x5E`/`0x8E` to IMX410 `a=16, b=73` (`TG mode 0x10`).
- **Standalone Unlimited Recording (`video_unlimit_rec`)**: Independently patches `0x068261B6` (`0x4628 -> 0x2000`), packed in bit 4 of `CcDiskCfg.video_unlock` (`+0x0A`) with zero struct-size change (`128 B`).

### 2.3 `CcDiskCfg v6` (`128 B`) Sync Contract

- C definition: [`mod/s5_shared_state.h`](../mod/s5_shared_state.h) (`magic = "S5CF"`, `version = 6`, 31-word `rotl5 ^ word` checksum at `+0x7C`).
- TypeScript mirror: [`desktop-app/src/core/ccConfigV5.ts`](../desktop-app/src/core/ccConfigV5.ts), verified for 0-byte diff against QEMU-generated `S5_CC.CFG`.
- `live_photo_mode` is intentionally excluded from disk persistence.

---

## 3. Build & Verification Pipeline

```bash
# 1. Build unified S5___V30.bin + Core S5_MOD.BIN + 8 .S5P plugins (0 warnings, 0 VFP)
.venv/bin/python tools/build_all.py

# 2. Static byte guards (172) + code caves (9)
.venv/bin/python tests/test_static_guards.py

# 3. Boot integrity & 7 tamper-injection checks
.venv/bin/python tools/test_boot_integrity.py -v

# 4. USB Service Mode protocol self-test
.venv/bin/python tools/s5svc.py selftest

# 5. Docker ARMv7-A QEMU full-plugin + S5P3 + new-feature regression suites (21 + 7 + 5)
docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine sh -c "python3 tests/test_v110_full_qemu.py && python3 tests/test_v120_s5p3_qemu.py && python3 tests/test_v120_new_features_qemu.py"

# 6. QEMU OpenVG UI capture & render (8 LCD pages + EVF 1024x768 + Favorites + LUT + HUD)
docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine python3 tools/capture_emulator_ui.py --capture
.venv/bin/python tools/capture_emulator_ui.py --render
.venv/bin/python tools/gen_verification_summary.py

# 7. LumiPrism desktop typecheck, unit tests & production build
cd desktop-app && npm run typecheck && npm test && npm run build
```

---

## 4. Upstream Ecosystem Credits

Deep gratitude to the Lumix reverse-engineering community: `LumiMod/Luminol`, `LumiMod/LumixTool`, `rileydeacon/s5-unlocker`, `GialliDev/s5-unlocker`, `CeciliaSong/Luminol-S5D`, `shejicat/Luminol`, `lifewxy/Luminol`, `huaimin233/DC-S5-Flash-Delay-Fix`, `zhy-666-6/luminol-lut-binding`, `mide233/lumix_s5_research`, `williamwu1234/S5-reverse-engineering-core`, `yis2014/Lumix_S5`, `qh7574/lumix-gen1-fw-key-guide`, `Siegfried82/s5-qemu-research`, and `iampaulc/lumix-s5-firmware-tools`.
