/**
 * Complete English localization map for LumiPrism Control Center pages, items, tips & select options.
 * Keeps `cameraMenuSchema.ts` concise while guaranteeing 100% ZH/EN parity with zero mixed-language leaks.
 */

export const PAGE_EN: Record<string, { title: string; subtitle: string }> = {
  video: { title: "Video & Audio", subtitle: "6K / 5.9K / 3K Open Gate, True 24p, ALL-I, Bitrate, Audio & Format Filter" },
  af: { title: "Autofocus & AI", subtitle: "AF-C Anti-Pulsing, AF-S Precision, 11-Mode AI Subject Detection & Touch Tracking" },
  photo: { title: "Photo & Burst", subtitle: "96MP Handheld, High-Speed Burst & Click SFX, Live ND, Time-Lapse, Dual ISO & Hybrid Zoom" },
  color: { title: "Color & Film", subtitle: "Real-Time LUT, ARRI LogC3 / K1S1, 4×4 Dither, SpektraFilm & Portrait Beauty" },
  live: { title: "Live Photo Lab", subtitle: "Live Photo Format, HLG to 10-bit HEIC & RW2 S5M2 Compatibility Tag" },
  flash_mon: { title: "Flash & Monitor", subtitle: "TTL Delay Fix, 120Hz Viewfinder, Flash Burst, Waveform, False Color & Shutter Shield" },
  system: { title: "System & I/O", subtitle: "3.77× Fast Playback, SD Power, Safe Format, 27 Languages, Custom SFX & USB Monitor" },
  plugins: { title: "Plugins & Theme", subtitle: "Master Enable Switches for 8 Modular .S5P Plugins & Control Center Accent Theme" },
};

const LUT_SLOT_EN: Record<number, string> = {
  0: "Off",
  1: "01 Fuji Classic Chrome",
  2: "02 Fuji Classic Neg",
  3: "03 Fuji Velvia",
  4: "04 Fuji Eterna",
  5: "05 Kodak Portra 400",
  6: "06 Kodak Gold 200",
  7: "07 Kodak 2383",
  8: "08 Cine Warm",
  9: "09 Ricoh Positive",
  10: "10 Leica Mono",
  11: "11 Teal & Orange",
  12: "12 Forest Matte",
  13: "13 Airy Japanese",
  14: "14 ARRI LogC3",
  15: "15 ARRI K1S1",
  16: "16 Custom SD .cube",
};

const HZOOM_EN: Record<number, string> = Object.fromEntries(
  Array.from({ length: 21 }, (_, i) => [i, i === 0 ? "Off" : `${((10 + i) / 10).toFixed(2)}×`])
);

export interface ItemEnEntry {
  title: string;
  desc: string;
  tip?: string;
  options?: Record<number, string>;
}

export const ITEM_EN: Record<string, ItemEnEntry> = {
  video_unlock: {
    title: "6K / 5.9K / C4K 60p / 1080p 120p with Audio",
    desc: "Unlocks hidden MOV modes including 6K Open Gate, 5.9K Full, C4K 60p 10-bit, and FHD 120p with 48 kHz audio.",
  },
  video_unlimit_rec: {
    title: "Unlimited Video Recording Time",
    desc: "Removes the 30-minute clip limit across 4K, 6K, and 10-bit recording modes.",
  },
  video_3k_og: {
    title: "3K Open Gate",
    desc: "Full-sensor 2×2 binned 2880×1920 3:2 Open Gate with ~14.8 ms readout and low rolling shutter.",
    options: { 0: "Off", 1: "48p Only", 2: "60p / 50p Only", 3: "48 / 50 / 60p All" },
  },
  video_true24p: {
    title: "Cinema True 24.00p Formats",
    desc: "Unlocks exact 24.00p frame rates across 6K, 5.9K, C4K, 4K, and FHD in NTSC mode.",
  },
  video_s35_48p: {
    title: "Super35 4K 48.00p",
    desc: "Unlocks APS-C 4K 48.00p recording for smooth 2× slow motion on 24p timelines.",
  },
  video_alli: {
    title: "400M / 200M ALL-I Intraframe",
    desc: "Unlocks 13 10-bit 4:2:2 ALL-I intraframe formats for smooth editing and clean detail.",
    tip: "400M requires a V60 / V90 UHS-II card in Slot 1.",
  },
  video_sq10bit: {
    title: "S&Q Slow & Quick 10-bit 4:2:2",
    desc: "Upgrades 1080p S&Q recording from 8-bit to 10-bit 4:2:2 for cleaner V-Log grading.",
  },
  video_hevc_mode: {
    title: "HEVC Bitrate & MP4 Lite",
    desc: "Choose stock bitrate, boosted 265M HEVC, or card-saving MP4 Lite.",
    options: { 0: "Stock 200M", 1: "High 265M", 2: "MP4 Lite" },
  },
  video_desqueeze: {
    title: "Anamorphic Desqueeze Monitoring",
    desc: "Provides real-time 1.25× and 1.65× anamorphic desqueeze previews on-camera.",
    options: { 0: "Off", 1: "1.25×", 2: "1.65×" },
  },
  video_hdmi_mode: {
    title: "Continuous HDMI & 1080p Output",
    desc: "Prevents external monitor dropouts during 6K/5.9K recording, with optional 1080p output.",
    options: { 0: "Stock", 1: "No Drop", 2: "No Drop + 1080p" },
  },
  video_lpcm24: {
    title: "MOV 24-bit 48 kHz Lossless Audio",
    desc: "Enables 24-bit LPCM audio in MOV for both internal and 3.5mm external microphones.",
  },
  cinema_mode: {
    title: "V-Log Cinema Flat Mode",
    desc: "Disables artificial sharpening and noise reduction in V-Log for natural filmic grain.",
  },
  video_3dnr_off: {
    title: "Disable Global 3D Temporal NR",
    desc: "Turns off hardware 3D temporal noise reduction to eliminate dark-scene motion smearing.",
  },
  video_menu_preset: {
    title: "Camera Video Menu Filter",
    desc: "Controls which formats appear in the native Rec Quality list: Favorites, Smart Sort, or Cinema.",
    tip: "The active format is never hidden; Favorites Only keeps the list short and clean.",
    options: { 0: "Stock Order", 1: "Favorites Only", 2: "Smart Sort All", 3: "Cinema Curated" },
  },

  af_enhance_mode: {
    title: "AF-C Continuous Tracking Boost",
    desc: "Calms background pulsing during continuous focus while releasing instantly on real motion.",
    options: { 0: "Off", 1: "Video Anti-Pulse", 2: "Fast Snap", 3: "Balanced" },
  },
  af_damping_lvl: {
    title: "Anti-Pulsing Damping Strength",
    desc: "Adjusts focus-plane damping on static subjects: Gentle is snappier, Strong is steadier.",
    options: { 0: "Gentle", 1: "Standard", 2: "Strong" },
  },
  af_afs_mode: {
    title: "AF-S Speed & Micro-Step Precision",
    desc: "Accelerates large defocus jumps and refines peak micro-steps while reducing dim false locks.",
    options: { 0: "Off", 1: "Fast", 2: "Precision", 3: "Fast + Precision" },
  },
  af_cdnn_sd_en: {
    title: "AI Subject Detection Mode",
    desc: "Press SET in-camera for a quick vertical picker. Uses custom CEVA-XM4 AI models from SD S5_AF/.",
    options: {
      0: "Stock",
      1: "All Subjects",
      2: "Human & Eye",
      3: "Animals",
      4: "Birds & Eye",
      5: "All Vehicles",
      6: "Cars & Buses",
      7: "Motorcycles",
      8: "Airplanes",
      9: "Trains",
      10: "Small Targets",
    },
  },
  af_box_osd_hide: {
    title: "LiveView AI Detection Boxes",
    desc: "Shows or hides subject tracking boxes on LiveView while auto-hiding in native menus.",
    options: { 0: "Show Automatically", 1: "Hide Boxes" },
  },
  af_touch_track_en: {
    title: "Touch Target Selection",
    desc: "Stock leaves touch untouched; Multi-Subject switches secondary AI boxes; Tap Track locks any point.",
    options: { 0: "Stock", 1: "Multi-Subject Tap Switch", 2: "Multi-Subject + Tap Track" },
  },

  hhrs_mode: {
    title: "Handheld 96MP High-Res",
    desc: "Captures stabilized 8-frame handheld 96MP high-resolution composites.",
  },
  hhrs_ext_exp: {
    title: "High-Res 60s Exposure & High ISO",
    desc: "Extends high-resolution shutter up to 60 seconds and raises the ISO ceiling.",
  },
  burst_hplus_dial2: {
    title: "Drive Dial II Dedicated H+ E-Shutter",
    desc: "Keeps Dial I at stock H while Dial II engages fast 12-bit electronic shutter H+.",
  },
  burst_es_mode: {
    title: "E-Shutter Burst Speedup",
    desc: "Shortens inter-frame delays for faster electronic shutter continuous shooting.",
    options: { 0: "Off", 1: "Balanced", 2: "Max Speed" },
  },
  burst_afc_mode: {
    title: "AF-C Continuous Burst Speedup",
    desc: "Reduces AF-C inter-frame sync holds for both mechanical and electronic shutters.",
    options: { 0: "Off", 1: "Balanced", 2: "Max Speed" },
  },
  burst_bracket_fast: {
    title: "Fast Bracketing & Focus Stack",
    desc: "Shortens intervals during AEB and focus bracketing for easier handheld alignment.",
  },
  burst_eshut_sound: {
    title: "E-Shutter Burst Click Sound",
    desc: "Plays a non-blocking shutter click during silent electronic bursts for pacing feedback.",
  },
  burst_6k_boost: {
    title: "6K Photo 260M Short-GOP Boost",
    desc: "Raises 6K Photo and Pre-Burst bitrate to 260 Mbps with shorter GOP for sharper stills.",
  },
  livend_mode: {
    title: "In-Camera Live ND Filter",
    desc: "Electronic ND filter using 14-bit RAW multi-frame averaging for smooth water and clouds.",
    options: { 0: "Off", 1: "ND2", 2: "ND4", 3: "ND8", 4: "ND16" },
  },
  timelapse_ae: {
    title: "Time-Lapse 30s AE Priority",
    desc: "Extends day-to-night time-lapse auto exposure smoothly down to 30 seconds.",
  },
  dualiso_mode: {
    title: "Dual Native ISO Circuit Lock",
    desc: "Manually locks Low or High native ISO gain circuit in RAM; switch to Auto for stock.",
    options: { 0: "Auto", 1: "Lock Low Gain", 2: "Lock High Gain" },
  },
  hzoom_step: {
    title: "Hybrid Crop Zoom",
    desc: "Smooth 1.00×–3.00× digital crop zoom with equivalent focal length written to EXIF.",
    options: HZOOM_EN,
  },

  color_engine_mode: {
    title: "Color Engine Mode",
    desc: "Switch between 3D LUT slots, 81-wavelength SpektraFilm, or Polaroid border frames.",
    options: { 0: "Real-Time LUT", 1: "SpektraFilm", 2: "Polaroid Frame" },
  },
  lut_slot: {
    title: "Boot Default LUT Slot",
    desc: "Off preserves your last color on boot; press Fn anytime to switch built-in or SD .cube LUTs.",
    options: LUT_SLOT_EN,
  },
  lut_strength_idx: {
    title: "LUT Opacity",
    desc: "Adjusts real-time LUT blend strength on photos and video.",
    options: { 0: "100%", 1: "75%", 2: "50%", 3: "25%" },
  },
  lut_dither_on: {
    title: "4×4 Bayer Anti-Banding Dither",
    desc: "Eliminates 8-bit sky and skin-tone gradient banding during LUT JPEG baking.",
  },
  lut_dual_slot: {
    title: "Dual-LUT Chained Baking",
    desc: "Chains a second built-in style LUT after the primary LUT with high-precision Dual-33³ math.",
    options: LUT_SLOT_EN,
  },
  lut_style_bind: {
    title: "Bind LUT per Photo Style",
    desc: "Remembers a dedicated LUT for each Photo Style such as Standard, Natural, or V-Log.",
  },
  lut_all_styles: {
    title: "Allow Real-Time LUT on All Styles",
    desc: "Enables real-time LUT preview and baking on every Photo Style, not just V-Log.",
  },
  playback_lut_fix: {
    title: "Playback Anti-Double-LUT Guard",
    desc: "Bypasses the LiveView LUT automatically when reviewing already-baked JPEG photos.",
  },
  lut_hotkey: {
    title: "Fn LUT Quick Bar",
    desc: "Assigns Fn2, Fn1, or the native Fn LUT button to switch LUTs directly from LiveView.",
    options: { 0: "Off", 1: "Fn2 + Stock LUT", 2: "Fn1 + Stock LUT", 3: "Stock Fn LUT Only" },
  },
  film_stock_idx: {
    title: "81-Wavelength Physical Film Stock",
    desc: "Selects the spectral film stock used when Color Engine Mode is set to SpektraFilm.",
    options: {
      0: "Kodak Portra 400",
      1: "Kodak Gold 200",
      2: "Fuji Pro 400H",
      3: "Fuji Superia",
      4: "CineStill 800T",
      5: "Kodak Ektar 100",
      6: "Kodak Vision3 250D",
      7: "Ilford HP5 B&W",
    },
  },
  polaroid_frame: {
    title: "Polaroid Frame Style",
    desc: "Selects classic white border, 4:5 portrait frame, or quartz date stamp only.",
    options: { 0: "White Frame + Date", 1: "4:5 Portrait Frame", 2: "Date Stamp Only" },
  },
  beauty_mode: {
    title: "Portrait Skin Retouch",
    desc: "Edge-preserving natural skin retouch for JPEG output while keeping eyes, hair, and RAW untouched.",
    options: { 0: "Off", 1: "Natural", 2: "Soft", 3: "Bright" },
  },

  live_photo_format: {
    title: "Live Photo Container Format",
    desc: "Live Photo toggle stays RAM-only and resets on reboot; sets the export container when active.",
    options: { 0: "iOS + Android Dual", 1: "Android MotionPhoto Only", 2: "iOS Pair Only" },
  },
  fmtfac_hsp_heic: {
    title: "Convert HLG (.HSP) to 10-bit HEIC",
    desc: "Converts Panasonic HLG .HSP stills into standard 10-bit HDR HEIC files for phones and desktops.",
  },
  fmtfac_rw2_s5m2: {
    title: "Tag RW2 as S5M2",
    desc: "Writes an S5M2 model tag into RW2 files for wider RAW editor profile compatibility.",
  },

  ttl_mode: {
    title: "TTL Pre-Flash Delay Fix",
    desc: "Reduces external TTL flash shutter lag; disable before shooting High-Speed Sync.",
    options: { 0: "Off", 1: "Smart Adaptive", 2: "Safe Single", 3: "Gentle" },
  },
  ttl_compat: {
    title: "Third-Party Flash Compatibility",
    desc: "Relaxes handshake timing for older third-party hot-shoe triggers and flashes.",
  },
  flash120_mode: {
    title: "120Hz High-Refresh Viewfinder",
    desc: "Runs LCD and EVF at 120fps when a flash is mounted or always on, halving shutter lag.",
    options: { 0: "Off", 1: "120Hz With Flash", 2: "Always 120Hz" },
  },
  mburst_mode: {
    title: "External Flash High-Speed Burst",
    desc: "Unlocks continuous shooting with hot-shoe flashes in Manual or M + TTL lock mode.",
    options: { 0: "Off", 1: "M Mode Only", 2: "M + TTL Burst" },
  },
  wfm_mode: {
    title: "Hardware Scopes",
    desc: "Displays Panasonic's native hardware luminance waveform or color vectorscope.",
    options: { 0: "Off", 1: "Waveform", 2: "Vectorscope" },
  },
  wfm_pos_sz: {
    title: "Scope Position & Size",
    desc: "Sets the corner dock position and standard or large scope size.",
    options: { 0: "Bottom-Right · Std", 1: "Bottom-Left · Std", 2: "Top-Right · Std", 3: "Top-Left · Std", 4: "Bottom-Right · Large" },
  },
  wfm_opacity_idx: {
    title: "Scope Background Opacity",
    desc: "Adjusts hardware scope background transparency.",
    options: { 0: "75%", 1: "50%", 2: "100% Opaque" },
  },
  cinhud_mode: {
    title: "Cinema REC Red Tally & HUD",
    desc: "Shows a red recording frame border, timer, and status HUD during video recording.",
    options: { 0: "Off", 1: "REC Frame + Timer", 2: "Full Cinema HUD" },
  },
  cinhud_aspect: {
    title: "Aspect Ratio Frame Guides",
    desc: "Overlays 2.39:1, 9:16, dual, 16:9, or 4:5 framing guides on LiveView.",
    options: { 0: "Off", 1: "2.39:1 Cinema", 2: "9:16 Vertical", 3: "2.39 + 9:16 Dual", 4: "16:9", 5: "4:5 Social" },
  },
  synchro_scan_en: {
    title: "Synchro Scan Anti-Flicker",
    desc: "Fine-tunes shutter sync frequency in 0.1 Hz steps to remove LED wall and indoor flicker.",
  },
  synchro_hz_off: {
    title: "Synchro Scan Frequency Offset",
    desc: "Adjusts shutter sync baseline from 55.0 to 65.0 Hz in 0.1 Hz steps.",
  },
  gyroflow_en: {
    title: "Gyroflow 500 Hz IMU Logger",
    desc: "Records 500 Hz gyroscope .gcsv sidecar files alongside video for Gyroflow stabilization.",
  },
  false_color_en: {
    title: "LCD False Color Exposure",
    desc: "Overlays IRE exposure heatmap on the rear LCD without affecting HDMI output or playback.",
  },
  dofhud_mode: {
    title: "Real-Time Focus / DoF Map",
    desc: "Color-codes near, in-focus, and far depth planes on LiveView.",
    options: { 0: "Off", 1: "3-Color Focus Map", 2: "5-Color DoF Map" },
  },
  hwmon_mode: {
    title: "Battery % & 3-Sensor Temps",
    desc: "Shows calibrated 10-point battery percentage plus CMOS and mainboard temperatures.",
  },
  shutoff_mode: {
    title: "Power-Off Shutter Curtain Shield",
    desc: "Closes the mechanical shutter on power-off to shield the sensor from dust.",
    options: { 0: "Off", 1: "Next Power-Off Only", 2: "Every Power-Off" },
  },

  sd_power_mode: {
    title: "SD Card Power Limit",
    desc: "Raises SD slot power limit for demanding V60/V90 cards without forcing unsafe SDR104.",
    options: { 0: "200 mA", 1: "400 mA", 2: "600 mA", 3: "800 mA" },
  },
  sd_playback_fix: {
    title: "3.77× Fast Playback Fix",
    desc: "Eliminates lag when entering playback and browsing photos on UHS-I cards.",
  },
  sd_slot1_fast: {
    title: "Slot 1 Fast Boot Probe",
    desc: "Shortens Slot 1 card initialization delay on boot and wake.",
  },
  sd_safefmt_en: {
    title: "In-Camera Safe Format Guard",
    desc: "Protects firmware core, plugins, config, and LUTs when formatting the SD card in-camera.",
  },
  lang_unlock: {
    title: "Unlock All 27 Camera Languages",
    desc: "Removes region language locks so all 27 stock menu languages can be selected.",
  },
  menu_bg_en: {
    title: "Custom Menu Wallpaper",
    desc: "Loads MENU_BG.BIN from SD root as the native camera menu background.",
  },
  custom_sfx_en: {
    title: "Custom Camera Sound Effects",
    desc: "Loads custom 48 kHz WAV sounds from SD SOUNDS/ for focus and shutter feedback.",
  },
  beep_muted: {
    title: "Global Hardware Mute",
    desc: "Silences all camera beeps cleanly for quiet shoots and events.",
  },
  usb_flow_monitor: {
    title: "USB-C Wired Phone Monitor",
    desc: "Connects directly to a phone over USB-C for low-latency LUMIX Flow monitoring.",
  },
  gps_inject_en: {
    title: "External GPS & Clock Sync",
    desc: "Writes external GPS coordinates and time metadata into photo EXIF.",
  },

  theme: {
    title: "Control Center Accent Color",
    desc: "Customizes the highlight accent color inside the in-camera Control Center.",
    options: { 0: "Amber", 1: "Optical Cyan", 2: "Emerald" },
  },
  plug_0: { title: "Plugin 0: S5_VID.S5P", desc: "Master load switch for Video & Audio plugin." },
  plug_1: { title: "Plugin 1: S5_AF.S5P", desc: "Master load switch for Autofocus & AI plugin." },
  plug_2: { title: "Plugin 2: S5_PHOTO.S5P", desc: "Master load switch for Photo & Burst plugin." },
  plug_3: { title: "Plugin 3: S5_COLOR.S5P", desc: "Master load switch for Color, LUT & Film plugin." },
  plug_4: { title: "Plugin 4: S5_LIVE.S5P", desc: "Master load switch for Live Photo & Format plugin." },
  plug_5: { title: "Plugin 5: S5_FLASH.S5P", desc: "Master load switch for Flash & 120Hz plugin." },
  plug_6: { title: "Plugin 6: S5_MON.S5P", desc: "Master load switch for Monitor & Shutter Shield plugin." },
  plug_7: { title: "Plugin 7: S5_SYS.S5P", desc: "Master load switch for Storage, Playback & I/O plugin." },
};
