> [简体中文](./CHANGELOG.md) | **English**

# Changelog (LumiPrism)

## [1.2.0-beta] — 2026-12-20 (Public Beta Prerelease)

> ⚠️ **Beta Prerelease Notice (Limited Testing — Use with Caution)**: Companion firmware and `v1.2.0-beta` have **not** undergone exhaustive real-camera testing. Known bugs remain and certain scenarios **may cause freezes, stutter, or unexpected reboots** (recoverable via battery pull or official V2.90 restore). Use with caution and keep an official V2.90 restore card ready. **Experienced developers are warmly welcome to fork, debug, and submit PRs.**

- Upgrade mode now defaults to also syncing the unified base `S5___V30.bin`, and the action button explicitly indicates whether the base firmware is included.

- Fixed Windows SD root write error `EPERM: mkdir 'D:\'` (`ensureDir()` skips drive roots before `path.resolve()`, `lumiprism#1`).
- Upgraded SD writes & Channel 4 rescue kit to atomic `.lumiprism.tmp` → `fsync` → SHA-256 readback → `rename`.
- Fixed wrong hardcoded `OFFICIAL_V29_SHA256` to `b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1` (reported by `Blur_ZEAN`); mismatch messages now display both hashes.
- Added **full ZH/EN UI toggle** (`all-in-one#9`), **5 Quick Scene Presets synced 1:1 with in-camera Page 8** (LUT-Only / Cinema Video / Portrait Film / Wildlife & Birds / Street & Night), **pre-deploy `.cube` 3D LUT validator** (catches unsupported `1D` or `32^3` grids before copying), **SD Card Health Diagnostics** (corrupt `S5_CC.CFG`, ABI mismatches, leftover 90 MB base files, `._*` junk), cross-flash warning, 5-pack `v1.2` AI AF & `MODS/` sync, Synchro Scan slider, and `/42 → /44` fix.
- Aligned film stock indices 5/6/7 and 5-band DoF enum with camera firmware, added honest `ARIA LogC3` AWG3 `−94/+40` disclosure, and switched to standard MIT License.

## [1.1.0] — 2026-12-13

- **Redesigned Minimalist Logo**: Rounded matte body silhouette, L-mount ring, red dot, and dual-tone optical prism "L" in native macOS `.icns` and Windows `.ico`.
- **Rebuilt First-Time Install & Upgrade Wizards**: First-time setup writes the SD card first, guides USB Service Mode with an animated real DC-S5 rear-button photo for one-time unlock, and flashes via **Setup → Version Disp. → Version Up**; routine upgrades need no Service Mode or PC and preserve existing settings.
- **Exact Camera-Mirrored 8-Page Config**: Matches the in-camera LumiPrism Control Center item-for-item, including standalone Unlimited Recording Time, 1080p 120p w/ audio unlocked & starred by default, Portrait Face Beauty under Color & Film, and lossless `S5_CC.CFG` v6 (128B) ↔ JSON sync.
- **Quick Reference & Disclaimer Tab**: Concise button map, manual SD copy fallback, and clear disclaimer.
- **Clean Cross-Platform Builds**: macOS Apple Silicon (`arm64`) `.dmg` and Windows (`x64`) NSIS installer with zero external Python dependency, WinUSB diagnostics, and safe SD eject checks.
