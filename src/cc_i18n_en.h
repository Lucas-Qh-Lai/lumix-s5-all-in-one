// RULES-ACTIVE-GLOBAL
#ifndef CC_I18N_EN_H
#define CC_I18N_EN_H

/* Compact full-English UI strings for Lumix S5 Control Center (D5).
 * Automatically selected when camera language (0x0B1C3D68 / 0x062B038C) is
 * NOT Simplified Chinese (6) or Traditional Chinese (7); manual override
 * persisted in S5V12ExtState.ui_lang (0=Auto, 1=ZH, 2=EN).
 * Risky/unverified items are labeled [EXP] to match [实验] in Chinese UI.
 */

static const char *const k_page_tabs_en[8] = {
    "Video/Aud", "AF Boost", "Photo/Bst", "Color/LUT",
    "Live/Fmt",  "Flash/Mon","Sys/Link",  "Plugins",
};

static const char *const k_builtin_lut_names_en[17] = {
    "Off", "Fuji CC", "Fuji NC", "Fuji Velvia", "Fuji Eterna",
    "Kodak Portra", "Kodak Gold", "Kodak 2383", "Cine Warm",
    "Ricoh Pos", "Leica Mono", "Teal/Orange", "Forest Film",
    "Airy JP", "ARRI LogC3", "ARRI K1S1", "SD .cube LUT",
};

static const char *const k_p0_en[15] = {
    "6K / C4K60 / 120p Unlock", "Unlimited Recording", "3K Open Gate",
    "True 24p Cinema", "Super35 4K 48p", "ALL-I Bitrates",
    "S&Q 10-bit 4:2:2", "HEVC / Lite Mode", "Anamorphic Desqueeze",
    "HDMI Live Output", "24-bit Audio", "Cinema Flat V-Log",
    "Disable 3D NR", "Video Menu Filter", "Video Favorites",
};

static const char *const k_p1_en[10] = {
    "AF-C Tracking", "Anti-Pulse Strength",
    "AF-S Speed Boost", "AI Subject Mode",
    "AI Subject Box", "Touch Tracking",
    "LiDAR AF [EXP]", "LiDAR Offset",
    "MF Half-Press Zoom", "MF-Mode Only",
};

static const char *const k_p2_en[12] = {
    "Handheld High-Res", "High-Res 60s / ISO",
    "Dial-II H+ Burst", "E-Shutter Boost",
    "AF-C Burst Boost", "Bracket Speedup",
    "E-Shutter Sound", "6K Photo Boost",
    "Live ND Filter", "Timelapse 30s AE",
    "Dual Native ISO", "Hybrid Zoom",
};

static const char *const k_p3_en[18] = {
    "Color Mode", "Active LUT", "SD Custom LUT",
    "LUT Strength", "Gradient Dither", "Dual LUT",
    "Bind LUT to Style", "LUT All Styles", "Playback Color Fix",
    "LUT Hotkey", "Film Stock", "Polaroid Frame",
    "Portrait Beauty", "ARIA Log [EXP]", "LUT List Limit",
    "Photo Frame", "Half-Frame Stitch", "Auto-Rotate Frame",
};

static const char *const k_p4_en[5] = {
    "Live Photo", "Live Format",
    "HLG to HDR HEIC", "RAW as S5M2",
    "HDR Gain [EXP]",
};

static const char *const k_p5_en[17] = {
    "Flash Pre-Flash", "3rd-Party Trigger", "120Hz LiveView",
    "Flash Burst", "Scopes", "Scope Position",
    "Scope Opacity", "Rec Frame & HUD", "Aspect Guides",
    "Anti-Flicker", "Flicker Freq", "Gyro Log",
    "False Color", "DoF Map", "Battery & Temp",
    "Curtain Close", "Flash Preview",
};

static const char *const k_p6_en[14] = {
    "SD Power", "Playback Speedup", "Slot-1 Fast Boot",
    "Safe Format", "All Languages", "Custom Wallpaper",
    "Custom Sounds", "Mute Beeps", "Phone Monitor",
    "GPS Logging", "Clean Media", "Debug Log",
    "Export Log", "Menu Language",
};

static const char *const k_p7_en[16] = {
    "Video & Audio", "AF & AI Engine",
    "Photo & Burst", "Color & LUT",
    "Live & Formats", "Flash Tools",
    "Monitor & Shield", "System & SD",
    "Accent Color", "Save Config",
    "Reload Config", "Restore Stock",
    "Camera Info", "Extra Plugins", "Version",
    "Scene Preset",
};

static const char *const k_scene_en[6] = {
    "Custom", "LUT Only", "Cinema Video", "Portrait Film", "Wildlife AF", "Street Night"
};

static const char *const k_off_on_en[2]   = { "Off", "On" };
static const char *const k_og3k_en[4]     = { "Off", "48p", "50/60p", "All" };
static const char *const k_hevc_en[3]     = { "Stock", "High", "Lite" };
static const char *const k_desq_en[3]     = { "Off", "1.25x", "1.65x" };
static const char *const k_hdmi_en[3]     = { "Stock", "Live Rec", "1080p" };
static const char *const k_vidmenu_en[4]  = { "Official", "Favorites", "Smart All", "Cinema" };
static const char *const k_af_mode_en[4]  = { "Stock", "Anti-Pulse", "Fast", "Balanced" };
static const char *const k_afs_mode_en[4] = { "Stock", "Fast", "Precision", "Both" };
static const char *const k_damp_en[3]     = { "Gentle", "Standard", "Strong" };
static const char *const k_cdnn_en[11]    = {
    "Stock", "All Subj", "Human/Eye", "Animal", "Bird/Eye",
    "Vehicles", "Car", "Moto", "Airplane", "Train", "Small Obj"
};
static const char *const k_box_osd_en[2]  = { "Auto", "Hidden" };
static const char *const k_af_trk_en[3]   = { "Stock", "Multi Tap", "Track" };
static const char *const k_es_bst_en[3]   = { "Off", "Balanced", "Max" };
static const char *const k_afc_bst_en[3]  = { "Off", "Balanced", "Max" };
static const char *const k_es_sfx_en[2]   = { "Silent", "Click" };
static const char *const k_f120_en[3]     = { "Off", "Flash", "Always" };
static const char *const k_nd_en[5]       = { "Off", "ND2", "ND4", "ND8", "ND16" };
static const char *const k_diso_en[3]     = { "Auto", "Lock Low", "Lock High" };
static const char *const k_beauty_en[4]   = { "Off", "Natural", "Soft", "Vivid" };
static const char *const k_coleng_en[3]   = { "Real LUT", "Film Sim", "Polaroid" };
static const char *const k_films_en[8]    = {
    "Portra400", "Gold200", "Fuji400H", "Superia",
    "CineStill", "Ektar100", "Vis3 250D", "IlfordHP5"
};
static const char *const k_frame_en[3]    = { "White+Date", "4:5 Frame", "Date Only" };
static const char *const k_luthk_en[4]    = { "Off", "Fn2 Key", "Fn1 Key", "Fn Only" };
static const char *const k_lcap_en[3]     = { "100", "256", "512" };
static const char *const k_wm_en[6]       = { "Off", "White", "Black", "SigWhite", "Cinema", "AmberDate" };
static const char *const k_hgm_en[4]      = { "Off", "+2EV[EXP]", "+3EV[EXP]", "+4EV[EXP]" };
static const char *const k_livefmt_en[3]  = { "iOS+XHS", "XHS MP", "iOS Pair" };
static const char *const k_ttl_en[4]      = { "Off", "Smart", "Safe Sgl", "Gentle" };
static const char *const k_mburst_en[3]   = { "Off", "M Only", "M + TTL" };
static const char *const k_wfm_en[3]      = { "Off", "Waveform", "Vector" };
static const char *const k_wpos_en[5]     = { "BR Med", "BL Med", "TR Med", "TL Med", "BR Large" };
static const char *const k_hud_en[3]      = { "Off", "Rec Frame", "Full HUD" };
static const char *const k_asp_en[6]      = { "Off", "2.39:1", "9:16", "Dual", "16:9", "4:5" };
static const char *const k_dof_en[3]      = { "Off", "3-Color", "5-Color" };
static const char *const k_shut_en[3]     = { "Off", "Next Off", "Always" };
static const char *const k_theme_en[3]    = { "Amber", "Opt Cyan", "Emerald" };
static const char *const k_uilang_en[3]   = { "Auto", "ZH-Hans", "English" };

#endif /* CC_I18N_EN_H */
