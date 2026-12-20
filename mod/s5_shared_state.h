// RULES-ACTIVE-GLOBAL
#ifndef S5_SHARED_STATE_H
#define S5_SHARED_STATE_H

#include <stdint.h>
#include "../loader/s5_mod_abi.h"

#define CC_STATE_MAGIC     0x54534343u  /* "CCST" */
#define CC_CFG_MAGIC       0x46433553u  /* "S5CF" */
#define CC_CFG_VERSION     6u

#define CC_VIS_OFF         0u
#define CC_VIS_MENU        1u
#define CC_VIS_LUT_BAR     2u
#define CC_VIS_RESET_CONF  3u
#define CC_VIS_HSS_WARN    4u
#define CC_VIS_HELP_POPUP  5u  /* DISP (0x09) detailed option explanation overlay */
#define CC_VIS_VID_FAV     6u  /* Video format favorites & visibility manager */

#define CC_VID_FAV_BYTES   6u  /* 48-bit favorite/visibility mask for canonical MOV QIDs */
#define CC_VID_CAT_COUNT   44u /* 44 canonical official + unlocked MOV video formats (incl. 3K OG 48/50/60p + FHD 120/100p w/ audio) */

#define CC_MAX_SD_LUTS     100u
#define CC_NAME_LEN        32u
#define CC_PATH_LEN        56u
#define CC_PLUGIN_SLOTS    S5_PLUGIN_COUNT /* 8 independent .S5P plugins */

/* Shared runtime state @ 0x07200000 (<= 256 bytes before CC_LUT_LIST_ADDR @ 0x07200100).
 * All feature toggles default to 0 (OFF) on clean boot so users can test features one-by-one.
 * live_photo_mode is strictly RAM-only (NEVER persisted to S5_CC.CFG) so reboot always resets it to OFF. */
typedef struct {
    uint32_t magic;              /* +0x00: CC_STATE_MAGIC */
    uint8_t  visible;            /* +0x04: CC_VIS_* */
    uint8_t  page;               /* +0x05: 0..7 (8 categories) */
    uint8_t  cursor;             /* +0x06: row index within current page */
    uint8_t  scroll_top;         /* +0x07: top visible row for scrolling */
    uint8_t  lut_bar_cursor;     /* +0x08: cursor inside LUT quick bar */
    uint8_t  theme;              /* +0x09: 0=amber, 1=cyan, 2=emerald */
    uint8_t  plugin_enable_mask; /* +0x0A: bit0..7 enable flags for 8 .S5P plugins (default 0xFF loaded, features OFF) */
    uint8_t  dirty;              /* +0x0B: unsaved config changes */

    /* Page 0: Video & Audio (S5_VID.S5P) */
    uint8_t  video_unlock;       /* +0x0C: 0=off, 1=6K OG + 5.9K + C4K 60p + FHD 120/100p w/ audio */
    uint8_t  video_3k_og;        /* +0x0D: 0=off, 1=48p(NTSC), 2=60p/50p, 3=all 48/50/60p (2880x1920 3:2) */
    uint8_t  video_true24p;      /* +0x0E: 0=off, 1=True 24.00p full suite */
    uint8_t  video_s35_48p;      /* +0x0F: 0=off, 1=Super35 4K 48p */
    uint8_t  video_alli;         /* +0x10: 0=off, 1=ALL-I 13 formats */
    uint8_t  video_sq10bit;      /* +0x11: 0=off, 1=10-bit 4:2:2 S&Q */
    uint8_t  video_hevc_mode;    /* +0x12: 0=stock, 1=High Bitrate 250/265M, 2=MP4 Lite */
    uint8_t  video_desqueeze;    /* +0x13: 0=off, 1=1.25x, 2=1.65x anamorphic */
    uint8_t  video_hdmi_mode;    /* +0x14: 0=off, 1=Live HDMI, 2=Live+1080p HDMI */
    uint8_t  video_lpcm24;       /* +0x15: 0=off, 1=24-bit 48kHz LPCM */
    uint8_t  cinema_mode;        /* +0x16: 0=off, 1=V-Log 0% sharp/NR */
    uint8_t  video_3dnr_off;     /* +0x17: 0=off, 1=Global 3D NR OFF */

    /* Page 1: AF Enhancement (S5_AF.S5P) */
    uint8_t  af_enhance_mode;    /* +0x18: 0=stock, 1=Video Anti-Pulse, 2=Snap Fast, 3=Balanced */
    uint8_t  af_damping_lvl;     /* +0x19: 0=gentle, 1=standard, 2=strong */
    uint8_t  af_cdnn_sd_en;      /* +0x1A: 0=off, 1=SD CDNN streaming model */

    /* Page 2: Photo & Computational (S5_PHOTO.S5P) */
    uint8_t  hhrs_mode;          /* +0x1B: 0=off, 1=Handheld 96MP 0x501 8-frame */
    uint8_t  hhrs_ext_exp;       /* +0x1C: 0=off, 1=60s + ISO 204800 / Auto 51200 */
    uint8_t  burst_es_mode;      /* +0x1D: 0=off, 1=Balanced(wait1), 2=Max(wait0) */
    uint8_t  livend_mode;        /* +0x1E: 0=off, 1=ND2, 2=ND4, 3=ND8, 4=ND16 */
    uint8_t  timelapse_ae;       /* +0x1F: 0=off, 1=30s AE priority */
    uint8_t  dualiso_mode;       /* +0x20: 0=auto, 1=lock low, 2=lock high */
    uint8_t  hzoom_step;         /* +0x21: 0=off(1.00x), 1..20=1.10x..3.00x */
    uint8_t  beauty_mode;        /* +0x22: 0=off, 1=natural, 2=soft, 3=vivid */

    /* Page 3: Color LUT & Film (S5_COLOR.S5P) */
    uint8_t  lut_slot;           /* +0x23: 0=off, 1..15=built-in, 16=SD LUT */
    uint8_t  sd_lut_active;      /* +0x24: 0/1 */
    uint8_t  lut_all_styles;     /* +0x25: 0/1 */
    uint8_t  lut_hotkey;         /* +0x26: 0=off, 1=Fn LUT quick bar enabled */
    uint8_t  playback_lut_fix;   /* +0x27: 0=off, 1=Playback anti-double-LUT */
    uint8_t  lut_strength_idx;   /* +0x28: 0=100%, 1=75%, 2=50%, 3=25% */
    uint8_t  lut_dither_on;      /* +0x29: 0=off, 1=4x4 Bayer anti-banding */
    uint8_t  lut_dual_slot;      /* +0x2A: 0=off, 1..15=chained 2nd LUT pre-bake */
    uint8_t  lut_style_bind;     /* +0x2B: 0=global, 1=per-PhotoStyle auto binding */
    uint8_t  color_engine_mode;  /* +0x2C: 0=Realtime LUT, 1=SpektraFilm 81-wl, 2=Polaroid Frame */
    uint8_t  film_stock_idx;     /* +0x2D: 0..7 film stock preset */
    uint8_t  polaroid_frame;     /* +0x2E: 0=White+Date, 1=4:5+Shadow, 2=Date Only */

    /* Page 4: Live Photo & Format Factory (S5_LIVE.S5P) */
    uint8_t  live_photo_mode;    /* +0x2F: RAM-ONLY! 0=off, 1=Active (Still->6K24p 3s). NEVER saved to disk! */
    uint8_t  live_photo_format;  /* +0x30: 0=iOS+XHS/Android, 1=XHS/Android MP, 2=iOS Pair */
    uint8_t  fmtfac_hsp_heic;    /* +0x31: 0=off, 1=HLG .HSP -> 10-bit HEIC/HIF */
    uint8_t  fmtfac_rw2_s5m2;    /* +0x32: 0=off, 1=RW2 S5->S5M2 compat */

    /* Page 5: Flash & Pro Monitoring (S5_FLASH.S5P & S5_MON.S5P) */
    uint8_t  ttl_mode;           /* +0x33: 0=off, 1=Adaptive v4.5, 2=Safe-Single, 3=Stock-Opt */
    uint8_t  ttl_compat;         /* +0x34: 0=off, 1=3rd-party legacy flash compat */
    uint8_t  flash120_mode;      /* +0x35: 0=off, 1=EVF 120Hz flash liveview */
    uint8_t  mburst_mode;        /* +0x36: 0=off, 1=M-Burst, 2=M+TTL Fast Burst */
    uint8_t  wfm_mode;           /* +0x37: 0=off, 1=Waveform, 2=Vectorscope */
    uint8_t  wfm_pos_sz;         /* +0x38: 0..4 */
    uint8_t  wfm_opacity_idx;    /* +0x39: 0=75%, 1=50%, 2=100% */
    uint8_t  cinhud_mode;        /* +0x3A: 0=off, 1=Rec Frame+Timer, 2=Full HUD */
    uint8_t  cinhud_aspect;      /* +0x3B: 0=off, 1=2.39, 2=9:16, 3=Dual, 4=16:9, 5=4:5 */
    uint8_t  synchro_scan_en;    /* +0x3C: 0=off, 1=Synchro Scan +-0.1Hz */
    int8_t   synchro_hz_off;     /* +0x3D: signed offset in 0.1Hz steps (-50..+50) */
    uint8_t  gyroflow_en;        /* +0x3E: 0=off, 1=500Hz IMU .gcsv companion */
    uint8_t  false_color_en;     /* +0x3F: 0=off, 1=LCD-only False Color */
    uint8_t  dofhud_mode;        /* +0x40: 0=off, 1=3-color Focus Map, 2=5-color DoF */
    uint8_t  hwmon_mode;         /* +0x41: 0=off, 1=Battery % + 3-Temp Health */
    uint8_t  shutoff_mode;       /* +0x42: 0=off, 1=Next Shutdown Only, 2=Every Shutdown */

    /* Page 6: Storage, System & Connectivity (S5_SYS.S5P) */
    uint8_t  sd_power_mode;      /* +0x43: 0=off, 1=400mA, 2=600mA, 3=800mA */
    uint8_t  sd_playback_fix;    /* +0x44: 0=off, 1=PR #103 Playback 3.77x Fix */
    uint8_t  sd_slot1_fast;      /* +0x45: 0=off, 1=Slot 1 Fast Probe 0x41->0x21 */
    uint8_t  sd_safefmt_en;      /* +0x46: 0=off, 1=Safe Format (DCIM only) */
    uint8_t  lang_unlock;        /* +0x47: 0=off, 1=27 Languages */
    uint8_t  menu_bg_en;         /* +0x48: 0=off, 1=MBG3 Custom Wallpaper + Anti-Flicker */
    uint8_t  custom_sfx_en;      /* +0x49: 0=off, 1=28 Custom SFX + 48kHz Resample */
    uint8_t  beep_muted;         /* +0x4A: 0=off, 1=Mute AF/UI Beep */
    uint8_t  usb_flow_monitor;   /* +0x4B: 0=off, 1=USB-C LUMIX Flow Monitor */
    uint8_t  gps_inject_en;      /* +0x4C: 0=off, 1=GPS Coordinate Injection */

    /* Runtime flags & LUT catalog info */
    uint8_t  sd_lut_count;       /* +0x4D: discovered SD LUT files */
    uint8_t  sd_lut_index;       /* +0x4E: selected SD LUT index */
    uint8_t  sd_lut_loaded;      /* +0x4F: 1 if SD LUT parsed into 0xBEEF/YCbCr */
    uint8_t  cfg_loaded;         /* +0x50: 1 if S5_CC.CFG loaded from SD */
    uint8_t  cfg_save_err;       /* +0x51: last save error code */
    uint8_t  toast_code;         /* +0x52: transient UI banner code */
    uint8_t  toast_ticks;        /* +0x53: remaining frames for banner */
    uint8_t  hss_warn_ack;       /* +0x54: 1 if user acknowledged TTL+HSS warning */
    uint8_t  active_plugins_cnt; /* +0x55: number of loaded .S5P plugins */
    uint16_t active_hooks_cnt;   /* +0x56: number of active mod_hook slots */
    uint8_t  style_lut_map[8];   /* +0x58..+0x5F: per-PhotoStyle LUT slot map */
    char     sd_fname[CC_NAME_LEN]; /* +0x60..+0x7F: active SD LUT filename */
    uint32_t save_count;         /* +0x80 */
    uint32_t frame_ticks;        /* +0x84 */
    uint32_t active_surf_w;      /* +0x88: last observed EGL surface width */
    uint32_t active_surf_h;      /* +0x8C: last observed EGL surface height */
    uint8_t  video_menu_preset;  /* +0x90: 0=official only(default), 1=favorites only, 2=smart sort all, 3=cinema curated */
    uint8_t  af_afs_mode;        /* +0x91: 0=stock, 1=AF-S Fast, 2=AF-S Precision, 3=Fast+Precision */
    uint8_t  burst_afc_mode;     /* +0x92: 0=stock, 1=AF-C Fast(2VD), 2=AF-C Max(1VD) */
    uint8_t  burst_6k_boost;     /* +0x93: 0=stock, 1=6K Photo 260M Short-GOP Pre-Burst Boost */
    uint8_t  vid_fav_mask[CC_VID_FAV_BYTES]; /* +0x94..+0x99: 48-bit favorite/show mask */
    uint8_t  vid_fav_cursor;     /* +0x9A: cursor in CC_VIS_VID_FAV sub-screen */
    uint8_t  vid_fav_scroll;     /* +0x9B: scroll top in CC_VIS_VID_FAV sub-screen */
    uint8_t  anim_phase;         /* +0x9C: UI transition animation countdown (0..6) */
    uint8_t  prev_page;          /* +0x9D: previous page index for smooth transition */
    uint8_t  af_touch_track_en;  /* +0x9E: 0=stock touch AF(0 conflict), 1=multi-subject tap only, 2=arbitrary Tap-to-Track */
    uint8_t  af_box_osd_hide;    /* +0x9F: 0=auto draw AI boxes in clean LiveView, 1=hide AI box overlay */
    uint8_t  burst_hplus_dial2;  /* +0xA0: 0=off, 1=Dial-II dedicated H+ high-speed E-Shutter (keeps Dial-I stock H) */
    uint8_t  burst_bracket_fast; /* +0xA1: 0=off, 1=Exposure/Focus bracketing speedup (5VD -> 1VD) */
    uint8_t  burst_eshut_sound;  /* +0xA2: 0=stock silent, 1=audible electronic shutter click during H+/E-Shutter burst */
    uint8_t  video_unlimit_rec;  /* +0xA3: 0=stock 30m limit, 1=standalone unlimited video recording time */
    uint8_t  lv_lut_beef_ready;  /* +0xA4: RAM-ONLY bit0=S5_COLOR 0xBEEF active, bit1=S5_MON FalseColor active */
} CcState;

_Static_assert(sizeof(CcState) <= 256, "CcState exceeds 256B reserved before CC_LUT_LIST_ADDR");

/* Persistent 128-byte SD config format: A:\S5_CC.CFG / B:\S5_CC.CFG (v6).
 * Strictly synchronized with desktop-app/src/core/ccConfigV6.ts.
 * Note: live_photo_mode is intentionally omitted from disk persistence! */
typedef struct {
    uint32_t magic;              /* +0x00: CC_CFG_MAGIC ("S5CF") */
    uint32_t version;            /* +0x04: 6 */
    uint8_t  theme;              /* +0x08 */
    uint8_t  plugin_enable_mask; /* +0x09 */
    uint8_t  video_unlock;       /* +0x0A: bit0=video_unlock(6K/5.9K/FHD120), bit4=video_unlimit_rec */
    uint8_t  video_3k_og;        /* +0x0B */
    uint8_t  video_true24p;      /* +0x0C */
    uint8_t  video_s35_48p;      /* +0x0D */
    uint8_t  video_alli;         /* +0x0E */
    uint8_t  video_sq10bit;      /* +0x0F */
    uint8_t  video_hevc_mode;    /* +0x10 */
    uint8_t  video_desqueeze;    /* +0x11 */
    uint8_t  video_hdmi_mode;    /* +0x12 */
    uint8_t  video_lpcm24;       /* +0x13 */
    uint8_t  cinema_mode;        /* +0x14 */
    uint8_t  video_3dnr_off;     /* +0x15 */
    uint8_t  af_enhance_mode;    /* +0x16 */
    uint8_t  af_damping_lvl;     /* +0x17 */
    uint8_t  af_cdnn_sd_en;      /* +0x18 */
    uint8_t  hhrs_mode;          /* +0x19 */
    uint8_t  hhrs_ext_exp;       /* +0x1A */
    uint8_t  burst_es_mode;      /* +0x1B: bits[1:0]=es_burst(0..2), bit4=hplus_dial2, bit5=bracket_fast */
    uint8_t  livend_mode;        /* +0x1C */
    uint8_t  timelapse_ae;       /* +0x1D */
    uint8_t  dualiso_mode;       /* +0x1E */
    uint8_t  hzoom_step;         /* +0x1F */
    uint8_t  beauty_mode;        /* +0x20 */
    uint8_t  lut_slot;           /* +0x21 */
    uint8_t  sd_lut_active;      /* +0x22 */
    uint8_t  lut_all_styles;     /* +0x23 */
    uint8_t  lut_hotkey;         /* +0x24 */
    uint8_t  playback_lut_fix;   /* +0x25 */
    uint8_t  lut_strength_idx;   /* +0x26 */
    uint8_t  lut_dither_on;      /* +0x27 */
    uint8_t  lut_dual_slot;      /* +0x28 */
    uint8_t  lut_style_bind;     /* +0x29 */
    uint8_t  color_engine_mode;  /* +0x2A */
    uint8_t  film_stock_idx;     /* +0x2B */
    uint8_t  polaroid_frame;     /* +0x2C */
    uint8_t  fmtfac_hsp_heic;    /* +0x2D */
    uint8_t  fmtfac_rw2_s5m2;    /* +0x2E */
    uint8_t  live_photo_format;  /* +0x2F */
    uint8_t  ttl_mode;           /* +0x30 */
    uint8_t  ttl_compat;         /* +0x31 */
    uint8_t  flash120_mode;      /* +0x32 */
    uint8_t  mburst_mode;        /* +0x33 */
    uint8_t  wfm_mode;           /* +0x34 */
    uint8_t  wfm_pos_sz;         /* +0x35 */
    uint8_t  wfm_opacity_idx;    /* +0x36 */
    uint8_t  cinhud_mode;        /* +0x37 */
    uint8_t  cinhud_aspect;      /* +0x38 */
    uint8_t  synchro_scan_en;    /* +0x39 */
    int8_t   synchro_hz_off;     /* +0x3A */
    uint8_t  gyroflow_en;        /* +0x3B */
    uint8_t  false_color_en;     /* +0x3C */
    uint8_t  dofhud_mode;        /* +0x3D */
    uint8_t  hwmon_mode;         /* +0x3E */
    uint8_t  shutoff_mode;       /* +0x3F */
    uint8_t  sd_power_mode;      /* +0x40 */
    uint8_t  sd_playback_fix;    /* +0x41 */
    uint8_t  sd_slot1_fast;      /* +0x42 */
    uint8_t  sd_safefmt_en;      /* +0x43 */
    uint8_t  lang_unlock;        /* +0x44 */
    uint8_t  menu_bg_en;         /* +0x45 */
    uint8_t  custom_sfx_en;      /* +0x46 */
    uint8_t  beep_muted;         /* +0x47 */
    uint8_t  usb_flow_monitor;   /* +0x48 */
    uint8_t  gps_inject_en;      /* +0x49 */
    uint8_t  style_lut_map[8];   /* +0x4A..+0x51 */
    char     sd_fname[CC_NAME_LEN]; /* +0x52..+0x71 */
    uint8_t  video_menu_preset;  /* +0x72: 0=official only(default), 1=favorites only, 2=smart sort all, 3=cinema curated */
    uint8_t  af_afs_mode;        /* +0x73: bits[1:0]=af_afs_mode(0..3), bits[5:4]=af_touch_track_en(0..2), bit6=af_box_osd_hide */
    uint8_t  vid_fav_mask[CC_VID_FAV_BYTES]; /* +0x74..+0x79: 48-bit video format favorites mask */
    uint8_t  burst_afc_mode;     /* +0x7A: bits[1:0]=afc_burst(0..2), bit4=burst_eshut_sound */
    uint8_t  burst_6k_boost;     /* +0x7B: 0=stock, 1=6K Photo 260M Short-GOP Boost */
    uint32_t checksum;           /* +0x7C..+0x7F */
} CcDiskCfg;

_Static_assert(sizeof(CcDiskCfg) == 128, "CcDiskCfg v6 must be exactly 128 bytes");
_Static_assert(__builtin_offsetof(CcDiskCfg, style_lut_map) == 0x4A, "style_lut_map offset");
_Static_assert(__builtin_offsetof(CcDiskCfg, sd_fname) == 0x52, "sd_fname offset");
_Static_assert(__builtin_offsetof(CcDiskCfg, checksum) == 0x7C, "checksum offset");

/* Shared plugin status table stored in reserved RAM @ 0x071F8000 */
#define S5_PLUGIN_STATUS_TABLE_ADDR 0x071F8000u

typedef struct {
    S5PluginLiveInfo slots[S5_PLUGIN_COUNT];
} S5PluginStatusTable;

_Static_assert(sizeof(S5PluginStatusTable) <= 0x1000, "Plugin status table fits in 4KB");

/* Lock-free Live AF Subject Overlay & Tap-to-Track Bus @ 0x071F9000 (reserved 4KB after status table).
 * Shared between S5_AF.S5P (producer of live boxes & consumer of touch taps) and
 * Core Control Center (Photo+Video LiveView renderer & rear touch interceptor). */
#define S5_AF_LIVE_BUS_ADDR 0x071F9000u
#define S5_AF_LIVE_MAGIC    0x42464135u /* "5AFB" */
#define S5_AF_MAX_BOXES     12u

#define S5_AF_BFLAG_ACTIVE  (1u << 0)   /* Primary focus target */
#define S5_AF_BFLAG_USERSEL (1u << 1)   /* Explicitly tapped/locked by user */
#define S5_AF_BFLAG_COAST   (1u << 2)   /* Brief occlusion coasting */

#define S5_AF_TCMD_NONE     0u
#define S5_AF_TCMD_TAP      1u          /* Tap at (tap_x, tap_y): select AI box or start arbitrary track */
#define S5_AF_TCMD_CLEAR    2u          /* Cancel manual subject lock / arbitrary visual track */

typedef struct {
    uint16_t x1, y1, x2, y2; /* Coordinates in img_w x img_h (e.g. 384x256) */
    uint8_t  class_id;       /* 1..6 CDNN slot, 7=Arbitrary Tap-to-Track target */
    uint8_t  group_id;       /* 0..3 DSP group, 4=Visual Tap-to-Track */
    uint8_t  flags;          /* S5_AF_BFLAG_* */
    uint8_t  conf_u8;        /* 0..255 confidence */
} S5AfLiveBox;

typedef struct {
    uint32_t    magic;
    uint32_t    seq;
    uint32_t    last_ts_ms;
    uint16_t    img_w;
    uint16_t    img_h;
    uint8_t     box_cnt;
    uint8_t     mode_state;      /* 0=idle, 1=AI auto, 2=AI user-tapped lock, 3=Tap-to-Track arbitrary */
    uint8_t     pack_idx;        /* 0=stock, 1=ALL, 2=SMALL_EYE, 3=VEHICLE, 4=WILDLIFE */
    uint8_t     pad0;
    S5AfLiveBox boxes[S5_AF_MAX_BOXES];
    uint32_t    tap_seq;         /* Incremented by rear touch hook */
    uint16_t    tap_x;
    uint16_t    tap_y;
    uint8_t     tap_cmd;         /* S5_AF_TCMD_* */
    uint8_t     pad1[3];
    uint32_t    touch_select_hits;
    uint32_t    tap_track_starts;
    uint32_t    tap_track_frames;
} S5AfLiveBus;

_Static_assert(sizeof(S5AfLiveBus) <= 0x400, "S5AfLiveBus fits in 1KB");

/* Shared directory entry passed by pmgr_dir_fw_cb -> plugins/p_sys.c, p_color.c */
typedef struct {
    char     name[64];
    uint64_t size;
    uint32_t attr;
    uint16_t year, month, day, hour, minute, second;
} S5DirEntry;

/* Shared CleanSD request ABI between src/control_center.c and plugins/p_sys.c */
#define S5_SYS_CMD_CLEANSD 10u
typedef struct {
    uint32_t subcmd;       /* S5_SYS_CMD_CLEANSD */
    uint8_t  include_priv; /* 0=DCIM only, 1=DCIM+PRIVATE */
    uint8_t  skip_rdonly;  /* 1=skip RDONLY protected files */
    uint8_t  pad[2];
    uint32_t deleted_out;
    uint32_t skipped_out;
} SysCleanSdReq;

/* Shared PhotoStyle -> style_lut_map[0..7] index mapping (V-Log=6, HLG=7; matches p_color.c!) */
static inline uint8_t s5_style_to_map_idx(uint8_t style) {
    if (style == 0x0Au) return 6u; /* V-Log */
    if (style == 0x0Bu || style == 0x0Cu || (style >= 0x1Eu && style <= 0x27u)) return 7u; /* HLG */
    return (uint8_t)(style % 6u);
}

static inline uint32_t cc_cfg_checksum_words(const uint32_t *w, uint32_t count) {
    uint32_t sum = 0x5A5A1234u;
    for (uint32_t i = 0; i < count; ++i) {
        sum = ((sum << 5) | (sum >> 27)) ^ w[i];
    }
    return sum;
}

#endif /* S5_SHARED_STATE_H */
