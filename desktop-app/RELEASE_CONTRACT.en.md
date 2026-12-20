> [简体中文](./RELEASE_CONTRACT.md) | **English**

# Companion Release Contract (Firmware ↔ LumiPrism Desktop App)

This document defines the binary contracts, artifact manifests, and release coordination rules between the firmware repository (`lumix-s5-all-in-one`) and the standalone desktop app (`lumiprism`).

---

## 1. Repository Boundaries

| Repository | Scope | Release Artifacts |
|---|---|---|
| `lumix-s5-all-in-one` | Original Lumix DC-S5 (MC801 · V2.90) unified base `S5___V30.bin`, Core Control Center, 8 core `.S5P` plugins, optional `MODS/*.S5P` dynamic plugins, and offline/QEMU verification suite | `S5___V30.bin`, `S5_MOD.BIN`, `S5_MODS/S5_*.S5P`, `MODS/*.S5P`, `SHA256SUMS.txt` |
| `lumiprism` | Native cross-platform desktop app (Electron + React 19 + TypeScript): first-time USB-C unlock & SD wizard, incremental updates, bilingual camera-mirrored config editor, LUT/wallpaper/sound/AI model manager | `LumiPrism-1.2.0-mac-arm64.dmg`<br>`LumiPrism-1.2.0-win-x64-Setup.exe` |

---

## 2. Binary Synchronization Contracts

1. **Base Identity Probe `S5BaseIdentity` (`"S5BV"`, 64 B)**:
   - Static offset: `0x070FBFC0` (`03_program.bin`); runtime RAM: `0x070FC090`.
   - Fields: `magic="S5BV"`, `abi_version=4`, `base_version_u32=0x00010200`, `variant=2`, `capabilities_mask`.
2. **Plugin Header `S5PluginHeader` (`"S5P1"`, 64 B)**:
   - 8 files under SD card `S5_MODS/`:
     `S5_VID.S5P`, `S5_AF.S5P`, `S5_PHOTO.S5P`, `S5_COLOR.S5P`, `S5_LIVE.S5P`, `S5_FLASH.S5P`, `S5_MON.S5P`, `S5_SYS.S5P`.
   - Verified for `magic=="S5P1"`, `abi_version==4`, and full CRC32 before writing.
3. **Config File `S5_CC.CFG` (`CcDiskCfg v6`, 128 B)**:
   - C struct: `lumix-s5-all-in-one/mod/s5_shared_state.h`
   - TS codec: `desktop-app/src/core/ccConfigV5.ts`
   - Checksum: 32-bit `rotl5 ^ word` at `0x7C` (seed `0x5A5A1234`, first 31 words).
   - `live_photo_mode` is never persisted to disk (auto-resets on reboot); `video_unlimit_rec` is encoded independently in `+0x0A` bit 4.

---

## 3. Firmware Bundle Sources

1. **Bundled Offline Snapshot**: Packages `S5_MOD.BIN`, `S5_MODS/*.S5P`, `MODS/*.S5P`, `MODS/LIST.TXT`, `S5___V30.bin`, and `SHA256SUMS.txt` into `resources/dist/` for offline SD deployment.
2. **Local Import**: Validates headers and SHA-256 checksums for locally provided `S5_MOD.BIN`, `*.S5P`, or `S5___V30.bin` files before writing.

---

## 4. Exporting Standalone Git Repository

```bash
.venv/bin/python tools/export_lumiprism_repo.py
```

Generates a clean standalone Git repository in `work/lumiprism-standalone-repo/` with no official firmware blobs or build artifacts.
