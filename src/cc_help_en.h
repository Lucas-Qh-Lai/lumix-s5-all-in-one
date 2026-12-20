// RULES-ACTIVE-GLOBAL
#ifndef CC_HELP_EN_H
#define CC_HELP_EN_H

/* Compact full-English DISP Help for all 8 pages / 108 rows of LumiPrism Control Center. */
static void cc_get_item_help_en(uint8_t page, uint8_t row, CcHelpEntry *out) {
    static const char *const k_en_p0[15] = {
        "Unlocks 6K OG, 5.9K, C4K 60p 10-bit & FHD 120p w/ audio.",
        "Removes the 30-minute video recording limit.",
        "2880x1920 3:2 3K Open Gate at 48/50/60p, low rolling shutter.",
        "Enables exact 24.00p cinema frame rates in NTSC.",
        "Unlocks APS-C Super35 4K 48.00p for 2x slow motion.",
        "Unlocks 400M/200M 10-bit 4:2:2 ALL-I (use V60/V90 card).",
        "Upgrades 1080p S&Q slow motion to 10-bit 4:2:2.",
        "Choose stock bitrate, boosted 265M HEVC, or MP4 Lite.",
        "Real-time 1.25x / 1.65x anamorphic monitor desqueeze.",
        "Keeps HDMI live during 6K/5.9K REC, optional 1080p.",
        "Enables 24-bit 48 kHz LPCM lossless audio in MOV.",
        "Disables artificial V-Log sharpening and noise reduction.",
        "Disables global 3D temporal NR to stop motion smearing.",
        "Filters native Rec Quality list: Favorites, Smart, Cinema.",
        "Star/hide individual video formats from 44 unlocked modes.",
    };
    static const char *const k_en_p1[10] = {
        "Calms AF-C background pulsing; releases on real motion.",
        "Sets focus-plane anti-pulsing damping: Gentle/Std/Strong.",
        "Speeds up AF-S defocus jump & refines micro-step lock.",
        "Selects custom SD S5_AF/ AI subject model (0 = Stock).",
        "Shows or hides LiveView AI subject boxes.",
        "Stock touch, multi-subject box switch, or tap-to-track.",
        "[EXP] Enables DJI Focus Pro LiDAR rangefinder bridge.",
        "Fine-tunes LiDAR focus calibration offset.",
        "Half-press shutter magnifies MF focus assist.",
        "Restricts MF half-press zoom strictly to MF mode.",
    };
    static const char *const k_en_p2[12] = {
        "Stabilized 8-frame handheld 96MP high-resolution mode.",
        "Extends High-Res shutter to 60s and raises ISO ceiling.",
        "Drive Dial II runs H+ 12-bit E-Shutter; Dial I stays stock.",
        "Removes artificial E-Shutter inter-frame burst delays.",
        "Reduces AF-C inter-frame sync holds for faster bursts.",
        "Minimizes interval delay during AEB and focus bracketing.",
        "Plays a non-blocking shutter click during E-Shutter burst.",
        "Boosts 6K Photo bitrate to 260M with shorter GOP.",
        "In-camera 14-bit RAW electronic ND filter (ND2 to ND16).",
        "Extends day-to-night time-lapse auto exposure to 30s.",
        "Manually locks Low or High Dual Native ISO circuit.",
        "Stepless 1.00x-3.00x crop zoom with EXIF focal update.",
    };
    static const char *const k_en_p3[18] = {
        "Switch between Real-Time LUT, SpektraFilm, or Polaroid.",
        "Selects active built-in LUT or Slot 16 SD .cube LUT.",
        "Browse and load .cube 3D LUTs from SD LUT/ folder.",
        "Adjusts real-time LUT opacity: 100%, 75%, 50%, or 25%.",
        "4x4 Bayer dithering removes sky and skin gradient banding.",
        "Chains a second style LUT using high-precision Dual-33^3.",
        "Remembers a dedicated LUT for each Photo Style.",
        "Allows real-time LUT on all Photo Styles, not just V-Log.",
        "Bypasses LiveView LUT on playback to avoid double grading.",
        "Assigns Fn2, Fn1, or native Fn key for quick LUT switching.",
        "Selects 81-wavelength film stock when in Film Sim mode.",
        "Selects Polaroid border or vintage quartz date stamp.",
        "Natural edge-preserving skin retouch on JPEG (RAW untouched).",
        "[EXP] Approximate ARIA LogC3 curve (unofficial chroma fit).",
        "Sets SD LUT/ directory scan limit: 100, 256, or 512 files.",
        "Adds custom photo watermark frame to straight-out JPEGs.",
        "Pairs two vertical shots into one half-frame diptych JPEG.",
        "Auto-rotates watermark frame using body accelerometer.",
    };
    static const char *const k_en_p4[5] = {
        "Still-mode 6K 24p 3s Live Photo; resets to Off on reboot.",
        "Choose iOS+Android dual, Android MotionPhoto, or iOS pair.",
        "Converts Panasonic HLG .HSP stills into 10-bit HDR HEIC.",
        "Tags RW2 model as DC-S5M2 for wider RAW editor support.",
        "[EXP] Embeds ISO 21496-1 Ultra HDR gain map into JPEGs.",
    };
    static const char *const k_en_p5[17] = {
        "Cuts TTL pre-flash lag; auto-pauses when HSS is detected.",
        "Relaxes timing for older third-party hot-shoe triggers.",
        "Runs LCD/EVF at 120Hz with flash mounted or always on.",
        "Unlocks M or M+TTL continuous burst with hot-shoe flashes.",
        "Displays native hardware luminance waveform or vectorscope.",
        "Sets hardware scope corner dock position and size.",
        "Adjusts hardware scope background opacity.",
        "Draws red REC tally border and cinema status HUD.",
        "Overlays 2.39:1, 9:16, dual, 16:9, or 4:5 frame guides.",
        "Fine-tunes shutter sync to eliminate LED/indoor flicker.",
        "Adjusts Synchro Scan frequency offset in 0.1 Hz steps.",
        "Logs 500 Hz IMU .gcsv sidecar files for Gyroflow.",
        "LCD-only IRE false color heatmap (HDMI/playback clean).",
        "Visualizes near, in-focus, and far depth zones on LiveView.",
        "Shows 10-point battery % and CMOS/mainboard temperatures.",
        "Closes mechanical shutter on power-off to shield CMOS.",
        "Optional Fn2 flash ambient preview (disable for LUT Fn2).",
    };
    static const char *const k_en_p6[14] = {
        "Raises SD slot power limit safely without forcing SDR104.",
        "Fixes slow playback entry on UHS-I cards (3.77x faster).",
        "Speeds up Slot 1 initialization during camera boot.",
        "Protects core, plugins & LUTs during in-camera SD format.",
        "Unlocks all 27 factory languages in memory.",
        "Loads custom MENU_BG.BIN wallpaper from SD root.",
        "Loads custom 48 kHz WAV sounds from SD SOUNDS/ folder.",
        "Silences all camera beeps via DMA-safe mute buffer.",
        "Enables USB-C wired phone monitoring via LUMIX Flow.",
        "Injects external GPS coordinates from SD S5_GPS.BIN.",
        "Whitelist-cleans DCIM media while keeping mods and LUTs.",
        "Records Core/plugin diagnostic events to 8 KB RAM ring.",
        "Flushes RAM diagnostic ring to SD S5_DK.LOG.",
        "Switches Control Center language: Auto, Chinese, English.",
    };
    static const char *const k_en_p7[17] = {
        "Master load/unload switch for S5_VID.S5P.",
        "Master load/unload switch for S5_AF.S5P.",
        "Master load/unload switch for S5_PHOTO.S5P.",
        "Master load/unload switch for S5_COLOR.S5P.",
        "Master load/unload switch for S5_LIVE.S5P.",
        "Master load/unload switch for S5_FLASH.S5P.",
        "Master load/unload switch for S5_MON.S5P.",
        "Master load/unload switch for S5_SYS.S5P.",
        "Switches Control Center accent color: Amber/Cyan/Emerald.",
        "Saves all switches and video favorites to SD S5_CC.CFG.",
        "Reloads S5_CC.CFG from SD and re-applies all plugins.",
        "Atomically rolls back all hooks and restores stock camera.",
        "Read-only mechanical shutter count and DRAM vendor.",
        "Opens optional S5P3 plugin manager (SD MODS/LIST.TXT).",
        "Shows Base & Core build fingerprints.",
        "Applies one-click scene preset (LUT/Cinema/Portrait/etc.).",
    };

    const char *l1 = "Control Center v1.2.0";
    if (page == 0u && row < 15u)      l1 = k_en_p0[row];
    else if (page == 1u && row < 10u) l1 = k_en_p1[row];
    else if (page == 2u && row < 12u) l1 = k_en_p2[row];
    else if (page == 3u && row < 18u) l1 = k_en_p3[row];
    else if (page == 4u && row < 5u)  l1 = k_en_p4[row];
    else if (page == 5u && row < 17u) l1 = k_en_p5[row];
    else if (page == 6u && row < 14u) l1 = k_en_p6[row];
    else if (page == 7u && row < 16u) l1 = k_en_p7[row];

    out->line1 = l1;
    out->line2 = "L/R or SET: Change value  |  Front/Rear dial: Switch tab";
    out->line3 = "Half-press shutter anytime to exit and shoot immediately.";
}

#endif /* CC_HELP_EN_H */
