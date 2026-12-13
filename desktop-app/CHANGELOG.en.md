> [简体中文](./CHANGELOG.md) | **English**

# Changelog (LumiPrism)

## [1.1.0] — 2026-12-13

- **Redesigned Minimalist Logo**: Rounded matte body silhouette, L-mount ring, red dot, and dual-tone optical prism "L" in native macOS `.icns` and Windows `.ico`.
- **Rebuilt First-Time Install & Upgrade Wizards**: First-time setup writes the SD card first, guides USB Service Mode with an animated real DC-S5 rear-button photo for one-time unlock, and flashes via **Setup → Version Disp. → Version Up**; routine upgrades need no Service Mode or PC and preserve existing settings.
- **Exact Camera-Mirrored 8-Page Config**: Matches the in-camera LumiPrism Control Center item-for-item, including standalone Unlimited Recording Time, 1080p 120p w/ audio unlocked & starred by default, Portrait Face Beauty under Color & Film, and lossless `S5_CC.CFG` v6 (128B) ↔ JSON sync.
- **Quick Reference & Disclaimer Tab**: Concise button map, manual SD copy fallback, and clear disclaimer.
- **Clean Cross-Platform Builds**: macOS Apple Silicon (`arm64`) `.dmg` and Windows (`x64`) NSIS installer with zero external Python dependency, WinUSB diagnostics, and safe SD eject checks.
