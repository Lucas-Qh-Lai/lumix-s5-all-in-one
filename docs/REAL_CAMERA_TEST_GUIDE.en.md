> [简体中文](./REAL_CAMERA_TEST_GUIDE.md) | **English**

# LUMIX S5 All-in-One `v1.1.0` — Real-Camera Verification Checklist

Use alongside the **[Install & Upgrade Guide](INSTALL_GUIDE.en.md)** to verify each subsystem and clean rollback on hardware.

---

## 1. Boot & Control Center Basics

- [ ] **Zero-Button Autoload**: Insert SD card into Slot 1 and power on (~1 s autoload); open **Setup → Online Manual** to launch LumiPrism Control Center.
- [ ] **Dual-Resolution UI**: Rear LCD fits full `960×640` with zero black borders or clipping; EVF switches cleanly to `1024×768` full-black backdrop and locks out rear LCD touch.
- [ ] **Dials & Touch**: Front/rear top dials switch 8 categories, rear wheel/up-down select rows, `SET`/left-right adjust values, `DISP` opens 3-line help, half-shutter exits instantly to shoot.
- [ ] **Auto-Save & Reload**: Toggle an option, exit, reboot, and confirm the change persists via `S5_CC.CFG`.
- [ ] **Card-Out Stock Fallback**: Power off, remove SD card, reboot — camera behaves 100% stock.

---

## 2. Video & Audio (`S5_VID.S5P`)

- [ ] **6K / 5.9K / 1080p 120p w/ Audio**: Confirm `6K OG 3:2 23.98p`, `5.9K Full 29.97p`, and `FHD Full 119.88p 10b` (PAL `100.00p`) appear in MOV menu; record a 1080p 120p clip and verify clean 48 kHz audio track.
- [ ] **Standalone Unlimited REC**: Toggle **Unlimited Video Recording Time** independently of format unlocks.
- [ ] **3K Open Gate (`2880×1920 3:2`)**: Record 48/50/60p, verify `2880×1920` output, and confirm returning to Still mode preserves normal 3:2 / 4:3 photo aspect ratio.
- [ ] **44-Format Favorites Manager**: Verify sensor area tags (`OG 3:2`, `Full`, `APS-C`, `APS-C 4:3`) and confirm **Favorites Only** filters the native MOV menu cleanly.
- [ ] **ALL-I / 10-bit S&Q / 24-bit LPCM / Cinema Mode**: Record short test clips and confirm specs via MediaInfo/ffprobe.

---

## 3. Autofocus & v4 AI Subject Detection (`S5_AF.S5P`)

- [ ] **AF-C / AF-S Optimization**: Verify reduced video focus pulsing and faster, steadier AF-S lock on fast primes.
- [ ] **Hot-Swap AI Categories & AF Takeover**: Cycle All Subjects / Cat & Dog / Bird / Car / Motorbike / Airplane / Train / Small Target; verify live boxes lock focus and hide completely inside native menus & playback.
- [ ] **Touch Mode**: Verify Stock / Multi-Box Tap / Tap-to-Track modes cooperate cleanly with Touch AF.

---

## 4. Burst, Color & Portrait Beauty (`S5_PHOTO.S5P` / `S5_COLOR.S5P`)

- [ ] **Combined Burst Toggles & Zero Artifacts**: Enable Dial-II `H+`, E-Shutter Max, AF-C Burst Max, and E-Shutter SFX simultaneously; verify audible click, faster AF-C burst, and zero colored stripe corruption.
- [ ] **Handheld 96MP / Live ND / 30s Time-Lapse AE**: Shoot sample frames and verify clean output.
- [ ] **Real-Time LUT & Boot Color Preservation**: With `lutSlot=0`, camera keeps last color on boot; press `Fn` quick bar to switch ARRI LogC3 (Slot 14), K1S1 (Slot 15), or SD `.cube`; verify playback has no double-LUT shift.
- [ ] **Portrait Face Beauty**: Located at the bottom of **Color & Film**; verify subtle JPEG skin smoothing with untouched RAW files.

---

## 5. Live Photo, Flash, Monitoring & System

- [ ] **Live Photo Isolation**: Capture a 3 s Live Photo in Still mode; confirm Video mode stays unaffected and reboot resets Live Photo to OFF.
- [ ] **120 Hz LV / WFM / False Color / Power-Off Curtain**: Confirm smooth 120 Hz preview, False Color OFF by default, and automatic curtain close on shutdown.
- [ ] **3.77× Playback / Safe Format / LUMIX Flow**: Confirm noticeably faster UHS-I playback entry and Safe Format preserving SD mod files.
- [ ] **One-Click Factory Reset**: Confirm **Plugins → Factory Reset All** drops active hook count to 0 and restores stock AI model.
