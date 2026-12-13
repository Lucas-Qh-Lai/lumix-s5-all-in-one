> [简体中文](./CONFLICT_MATRIX.md) | **English**

# Feature Conflicts & Compatibility Matrix (`v1.1.0`)

Summary of interactions, hardware constraints, and built-in automatic guards across all 8 `.S5P` plugins.

| Feature Combination | Behavior | Recommendation |
|---|---|---|
| **TTL Pre-Flash Delay Reduction** + **HSS** | **Auto-bypass guard.** High-speed sync (>1/250 s) uses pulsed flash timing incompatible with single-pulse TTL optimization. | A confirmation dialog appears on first enable; if HSS is detected at runtime, the plugin automatically bypasses back to stock timing. |
| **Real-Time LUT** / **SpektraFilm** / **Polaroid** | **Mutually exclusive color engines** (`S5_COLOR.S5P`). | Switch anytime in **Color & Film → Color Engine Mode**; the previous engine rolls back cleanly. |
| **True Live Photo** + **Video Mode** | **Strictly isolated.** Active in Still modes only; automatically yields in Video mode with zero impact on normal recording. | Use Still dial for Live Photo; resets to OFF automatically after every reboot. |
| **HEVC High Bitrate (250/265M)** + **MP4 Lite** | **Single multi-state selector** (`S5_VID.S5P`). | Both respect the 91 MiB hardware encoder pool redline. |
| **Handheld 96MP** + **Live ND** | Both are multi-frame RAW synthesis modes and cannot run simultaneously on one shot. | Disable Live ND when shooting 96MP, and vice versa. |
| **E-Shutter Burst** + **Flash** | Hardware limitation: external flash does not fire in electronic shutter mode. | Switch to mechanical shutter and enable **M / TTL Flash Burst**. |
| **Custom Menu Wallpaper** + **Post-Shot Review** | Anti-flicker gate automatically hides the wallpaper when returning to LiveView. | Requires `MENU_BG.BIN` at the SD card root. |
| **Base Flashing** + **USB-C Power** | Never flash firmware on weak USB power banks or rely on continuous USB-C PD for overnight recording. | Use a healthy battery charged to ≥ 50%. |
