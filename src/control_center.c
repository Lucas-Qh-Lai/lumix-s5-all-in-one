// RULES-ACTIVE-GLOBAL
#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/mod_hook.h"
#include "../mod/s5_shared_state.h"
#include "../mod/s5_vid_catalog.h"
#include "../mod/mod_plugin_mgr.c"
#include "cc_font_zh.h"
#include "cc_help_zh.h"

/* Panasonic Lumix DC-S5 (MC801 V2.90) All-in-One v1.1.0 Control Center
 *
 * Highlights:
 *  - Default ALL-OFF cold start (pure clean baseline for feature-by-feature real-camera testing).
 *  - Full-surface EVF/LCD/HDMI adaptive rendering (ZERO leak-through at 1024x768 EVF!).
 *  - Modern 24x24 CJK + 13x24 ASCII stroke-filled sans-serif font, generous 62px row spacing.
 *  - Half-press shutter instant transparent exit (passes focus/metering straight to camera).
 *  - Dual-dial navigation (Front dial: switch page; Rear dial: scroll/adjust rows) + enhanced touch.
 *  - 8 clean categories including dedicated Plugin & Base Version Center.
 *  - Transparent live status badges (Active / Waiting / Conflict / Off / Missing) + real hit counters.
 *  - Live Photo HUD badge ("实况模式") & non-persistent auto-off safety on reboot.
 */

/* Firmware OpenVG / EGL / FS / UI addresses (MC801 V2.90 verified) */
#define CC_FN_VG_SETI          0x065D93D7u
#define CC_FN_VG_GETI          0x065D9451u
#define CC_FN_VG_SETFV         0x065D93F3u
#define CC_FN_VG_CLEAR         0x065D9B0Du
#define CC_FN_EGL_QUERY_SURF   0x064C2181u
#define CC_FN_FS_PARSE         0x06426DA7u
#define CC_FN_FS_OPEN          0x067DC0D5u
#define CC_FN_FS_READ          0x06432F01u
#define CC_FN_FS_WRITE         0x067302D5u
#define CC_FN_FS_CLOSE         0x067DA161u
#define CC_FN_FS_FIND_FIRST    0x067AC8C1u
#define CC_FN_FS_FIND_NEXT     0x067AC991u
#define CC_FN_FS_FIND_CLOSE    0x067ACA51u

#define CC_VG_SCISSORING       0x1131u
#define CC_VG_MASKING          0x1130u
#define CC_VG_COLOR_XFORM      0x1170u
#define CC_VG_CLEAR_COLOR      0x1121u
#define CC_EGL_WIDTH           0x3057u
#define CC_EGL_HEIGHT          0x3056u

#define CC_VA_EVF_ACTIVE       0x08C98790u /* Verified 0x0682E5E4 (called by rear touch 0x06866990): 1=EVF, 0=LCD */
#define CC_VA_SHUTTER_STATE    0x08AA819Cu /* bit8=half, bit9=full */
#define CC_VA_OSD_SCREEN       0x0B392E98u /* 0x1001=LiveView */
#define CC_VA_VA_MODE          0x08AA0CA7u /* 2=Playback */
#define CC_VA_PHOTO_STYLE      0x08CC1864u /* Photo Style */
#define CC_VA_LUT_SLOT_PTRS    0x08A9D47Cu /* ISP 0xBEEF slot pointers */
#define CC_VA_LUT_SEL_ID       0x08CC576Au

#ifndef CC_STATE_ADDR
#define CC_STATE_ADDR          S5_MOD_STATE_ADDR
#endif
#ifndef CC_LUT_LIST_ADDR
#define CC_LUT_LIST_ADDR       (S5_MOD_STATE_ADDR + 0x0100u)
#endif
#ifndef CC_IO_BUF_ADDR
#define CC_IO_BUF_ADDR         (S5_MOD_STATE_ADDR + 0x1A00u)
#endif
#ifndef CC_SD_LUT_BUF_ADDR
#define CC_SD_LUT_BUF_ADDR     (S5_MOD_STATE_ADDR + 0x2200u)
#endif

typedef void     (*cc_vg_seti_fn)(uint32_t param, int32_t val);
typedef int32_t  (*cc_vg_geti_fn)(uint32_t param);
typedef void     (*cc_vg_setfv_fn)(uint32_t param, int32_t count, const uint32_t *vals);
typedef void     (*cc_vg_clear_fn)(int32_t x, int32_t y, int32_t w, int32_t h);
typedef uint32_t (*cc_egl_query_fn)(uint32_t dpy, uint32_t surf, uint32_t attr, int32_t *val);

typedef struct {
    char fname[CC_NAME_LEN];
    char path[CC_PATH_LEN];
} CcLutEntry;

typedef struct {
    int16_t x0, y0, x1, y1;
    uint8_t action; /* 1=tab, 2=row_select_toggle, 3=row_prev, 4=row_next, 5=close, 6=dialog_ok, 7=dialog_cancel */
    uint8_t param;
    uint8_t pad[2];
} CcTouchRegion;

#define CC_MAX_TOUCH_REGIONS 48u
static CcTouchRegion g_touch_regions[CC_MAX_TOUCH_REGIONS];
static uint32_t      g_touch_region_cnt = 0u;
static int32_t       g_last_surf_w = 960;
static int32_t       g_last_surf_h = 640;
static int32_t       g_ui_pad_x = 0;
static int32_t       g_ui_pad_y = 0;
static int32_t       g_ui_fw = 960;
static int32_t       g_ui_fh = 640;
static uint8_t       g_pending_ttl_val = 0u;

/* Theme color bit-pattern struct (zero-VFP vgSetfv(VG_CLEAR_COLOR)) */
typedef struct { uint32_t r, g, b, a; } CcRgba;

/* Smooth slide-touch tracking state (supports finger-stay-on-screen gliding just like stock menu) */
static uint8_t       g_touch_zone       = 0u; /* 0=none, 1=sidebar, 2=list, 3=value_slider, 4=vid_tabs, 5=vid_list, 6=lut_bar */
static int32_t       g_touch_drag_x     = 0;
static int32_t       g_touch_drag_y     = 0;
static uint8_t       g_touch_active_row = 0u;

/* OpenVG color-state cache to eliminate redundant vgSetfv calls every frame */
static uint8_t       g_vg_col_valid     = 0u;
static CcRgba        g_vg_last_col      = { 0u, 0u, 0u, 0u };

static inline int cc_is_evf_active(void) {
    return (*(const volatile uint32_t *)(uintptr_t)CC_VA_EVF_ACTIVE == 1u) ? 1 : 0;
}

/* Compute exact visible viewport inside physical EGL surface (1024x768):
 * - Rear LCD physically displays the top-left 960x640 region (pad_x=0, pad_y=0)!
 * - EVF physically displays the full 1024x768 surface -> center 960x640 inside full cleared backdrop! */
static inline void cc_calc_viewport(int32_t sw, int32_t sh, int32_t *out_px, int32_t *out_py, int32_t *out_fw, int32_t *out_fh) {
    int32_t fw = (sw > 960) ? 960 : sw;
    int32_t fh = (sh > 640) ? 640 : sh;
    int32_t px = 0, py = 0;
    if (cc_is_evf_active()) {
        px = (sw > fw) ? ((sw - fw) / 2) : 0;
        py = (sh > fh) ? ((sh - fh) / 2) : 0;
    }
    *out_px = px; *out_py = py; *out_fw = fw; *out_fh = fh;
    g_ui_pad_x = px; g_ui_pad_y = py; g_ui_fw = fw; g_ui_fh = fh;
}

/* HUD snapshot mirror matching plugins/p_mon.c::MonHudSnapshot */
typedef struct {
    uint32_t subcmd;
    uint8_t  rec_active;
    uint8_t  batt_pct;
    uint16_t batt_mv;
    uint32_t shots_since_chg;
    int16_t  cmos_c10;
    int16_t  body1_c10;
    int16_t  body2_c10;
    uint16_t synchro_hz_x10;
    uint32_t rec_sec;
    uint32_t gyro_samples;
    uint8_t  dof_grid[24u * 15u];
} CcMonHudSnap;

static CcMonHudSnap g_hud_snap;

/* Theme color table (IEEE754 RGBA bit patterns for zero-VFP vgSetfv(VG_CLEAR_COLOR)) */
#define F000 0x00000000u
#define F004 0x3D23D70Au /* 0.04 */
#define F008 0x3DA3D70Au /* 0.08 */
#define F011 0x3DE147AEu /* 0.11 */
#define F014 0x3E0F5C29u /* 0.14 */
#define F018 0x3E3851ECu /* 0.18 */
#define F024 0x3E75C28Fu /* 0.24 */
#define F035 0x3EB33333u /* 0.35 */
#define F055 0x3F0CCCCDu /* 0.55 */
#define F070 0x3F333333u /* 0.70 */
#define F085 0x3F59999Au /* 0.85 */
#define F094 0x3F70A3D7u /* 0.94 */
#define F100 0x3F800000u /* 1.00 */

static const CcRgba COL_BG       = { F004, F004, F008, F100 }; /* Deep obsidian black, 100% opaque */
static const CcRgba COL_SIDEBAR  = { F008, F008, F011, F100 };
static const CcRgba COL_CARD     = { F011, F011, F014, F100 };
static const CcRgba COL_ROW_SEL  = { F018, F018, F024, F100 };
static const CcRgba COL_BORDER   = { F024, F024, F035, F100 };
static const CcRgba COL_TEXT     = { F094, F094, F100, F100 };
static const CcRgba COL_MUTED    = { F055, F055, F070, F100 };
static const CcRgba COL_GREEN    = { F014, F085, F055, F100 };
static const CcRgba COL_RED      = { F094, F024, F024, F100 };
static const CcRgba COL_AMBER    = { F100, F070, F014, F100 };
static const CcRgba COL_CYAN     = { F018, F085, F100, F100 };
static const CcRgba COL_DARK_TXT = { F004, F004, F008, F100 };
static const CcRgba COL_PILL_BG  = { F014, F018, F024, F100 };
static const CcRgba COL_HUD_BG   = { F004, F004, F008, F070 };
static const CcRgba COL_BLUE_DOF = { F018, F055, F100, F055 };
static const CcRgba COL_GRN_DOF  = { F014, F085, F035, F055 };
static const CcRgba COL_RED_DOF  = { F100, F035, F018, F055 };

static CcRgba cc_accent_color(uint8_t theme) {
    if (theme == 1u) return COL_CYAN;
    if (theme == 2u) return COL_GREEN;
    return COL_AMBER; /* 0 = Factory Lumix Amber */
}

/* 8 clean page categories (0..7) */
#define CC_PAGE_COUNT 8u
static const char *const k_page_tabs[CC_PAGE_COUNT] = {
    "视频音频",
    "对焦增强",
    "摄影计算",
    "色彩胶片",
    "实况工坊",
    "闪光监看",
    "系统互联",
    "插件底座",
};

static const uint8_t k_page_plugin_id[CC_PAGE_COUNT] = {
    S5_PID_VIDEO, S5_PID_AF, S5_PID_PHOTO, S5_PID_COLOR,
    S5_PID_LIVE,  S5_PID_MONITOR, S5_PID_SYSTEM, 0xFFu
};

/* Row counts per page */
static const uint8_t k_page_rows[CC_PAGE_COUNT] = {
    14u, /* Page 0: Video & Audio (+ Native Menu Mode & Video Format Favorites Manager) */
     5u, /* Page 1: AF Enhancement (10-Hook AF-C + AF-S + 11-Mode AI + Live Box/Touch-Track) */
    10u, /* Page 2: Photo & Computational (+ AF-C Burst/12bit ES + Normal-Photo Pre-Burst) */
    12u, /* Page 3: Color LUT & Film (+ ARRI LogC3 / K1S1) */
     4u, /* Page 4: Live Photo & Format Factory */
    16u, /* Page 5: Flash & Pro Monitoring (+ Always-On 120Hz & True Hardware False Color) */
    10u, /* Page 6: System & Connectivity */
    13u, /* Page 7: Plugins, Base Version & Read-Only Camera Info */
};

static volatile CcState *cc_get_state(void) {
    volatile CcState *st = (volatile CcState *)(uintptr_t)CC_STATE_ADDR;
    if (st->magic != CC_STATE_MAGIC) {
        volatile uint8_t *p = (volatile uint8_t *)st;
        for (uint32_t i = 0u; i < sizeof(CcState); ++i) p[i] = 0u;
        st->magic = CC_STATE_MAGIC;
        /* Default ALL-OFF policy: plugins are allowed to load (0xFF) so user can inspect/toggle
         * them in Control Center, while EVERY feature toggle starts strictly OFF (0)! */
        st->plugin_enable_mask = 0xFFu;
        st->theme = 0u;
        st->active_surf_w = 960u;
        st->active_surf_h = 640u;
    }
    return st;
}

/* ---- SD Config v6 Load / Save (128B, non-persistent live_photo_mode) ---- */
static void cc_state_to_disk(const volatile CcState *st, CcDiskCfg *cfg) {
    uint8_t *p = (uint8_t *)cfg;
    for (uint32_t i = 0u; i < sizeof(CcDiskCfg); ++i) p[i] = 0u;
    cfg->magic              = CC_CFG_MAGIC;
    cfg->version            = CC_CFG_VERSION;
    cfg->theme              = st->theme;
    cfg->plugin_enable_mask = st->plugin_enable_mask;
    cfg->video_unlock       = st->video_unlock;
    cfg->video_3k_og        = st->video_3k_og;
    cfg->video_true24p      = st->video_true24p;
    cfg->video_s35_48p      = st->video_s35_48p;
    cfg->video_alli         = st->video_alli;
    cfg->video_sq10bit      = st->video_sq10bit;
    cfg->video_hevc_mode    = st->video_hevc_mode;
    cfg->video_desqueeze    = st->video_desqueeze;
    cfg->video_hdmi_mode    = st->video_hdmi_mode;
    cfg->video_lpcm24       = st->video_lpcm24;
    cfg->cinema_mode        = st->cinema_mode;
    cfg->video_3dnr_off     = st->video_3dnr_off;
    cfg->af_enhance_mode    = st->af_enhance_mode;
    cfg->af_damping_lvl     = st->af_damping_lvl;
    cfg->af_cdnn_sd_en      = st->af_cdnn_sd_en;
    cfg->hhrs_mode          = st->hhrs_mode;
    cfg->hhrs_ext_exp       = st->hhrs_ext_exp;
    cfg->burst_es_mode      = st->burst_es_mode;
    cfg->livend_mode        = st->livend_mode;
    cfg->timelapse_ae       = st->timelapse_ae;
    cfg->dualiso_mode       = st->dualiso_mode;
    cfg->hzoom_step         = st->hzoom_step;
    cfg->beauty_mode        = st->beauty_mode;
    cfg->lut_slot           = st->lut_slot;
    cfg->sd_lut_active      = st->sd_lut_active;
    cfg->lut_all_styles     = st->lut_all_styles;
    cfg->lut_hotkey         = st->lut_hotkey;
    cfg->playback_lut_fix   = st->playback_lut_fix;
    cfg->lut_strength_idx   = st->lut_strength_idx;
    cfg->lut_dither_on      = st->lut_dither_on;
    cfg->lut_dual_slot      = st->lut_dual_slot;
    cfg->lut_style_bind     = st->lut_style_bind;
    cfg->color_engine_mode  = st->color_engine_mode;
    cfg->film_stock_idx     = st->film_stock_idx;
    cfg->polaroid_frame     = st->polaroid_frame;
    cfg->fmtfac_hsp_heic    = st->fmtfac_hsp_heic;
    cfg->fmtfac_rw2_s5m2    = st->fmtfac_rw2_s5m2;
    cfg->live_photo_format  = st->live_photo_format;
    /* NOTE: live_photo_mode is NEVER persisted! Always defaults to OFF after reboot. */
    cfg->ttl_mode           = st->ttl_mode;
    cfg->ttl_compat         = st->ttl_compat;
    cfg->flash120_mode      = st->flash120_mode;
    cfg->mburst_mode        = st->mburst_mode;
    cfg->wfm_mode           = st->wfm_mode;
    cfg->wfm_pos_sz         = st->wfm_pos_sz;
    cfg->wfm_opacity_idx    = st->wfm_opacity_idx;
    cfg->cinhud_mode        = st->cinhud_mode;
    cfg->cinhud_aspect      = st->cinhud_aspect;
    cfg->synchro_scan_en    = st->synchro_scan_en;
    cfg->synchro_hz_off     = st->synchro_hz_off;
    cfg->gyroflow_en        = st->gyroflow_en;
    cfg->false_color_en     = st->false_color_en;
    cfg->dofhud_mode        = st->dofhud_mode;
    cfg->hwmon_mode         = st->hwmon_mode;
    cfg->shutoff_mode       = st->shutoff_mode;
    cfg->sd_power_mode      = st->sd_power_mode;
    cfg->sd_playback_fix    = st->sd_playback_fix;
    cfg->sd_slot1_fast      = st->sd_slot1_fast;
    cfg->sd_safefmt_en      = st->sd_safefmt_en;
    cfg->lang_unlock        = st->lang_unlock;
    cfg->menu_bg_en         = st->menu_bg_en;
    cfg->custom_sfx_en      = st->custom_sfx_en;
    cfg->beep_muted         = st->beep_muted;
    cfg->usb_flow_monitor   = st->usb_flow_monitor;
    cfg->gps_inject_en      = st->gps_inject_en;
    for (uint32_t i = 0u; i < 8u; ++i) cfg->style_lut_map[i] = st->style_lut_map[i];
    for (uint32_t i = 0u; i < CC_NAME_LEN; ++i) cfg->sd_fname[i] = st->sd_fname[i];
    cfg->video_menu_preset  = st->video_menu_preset;
    cfg->af_afs_mode        = (uint8_t)((st->af_afs_mode & 3u) | ((st->af_touch_track_en & 3u) << 4));
    for (uint32_t i = 0u; i < CC_VID_FAV_BYTES; ++i) cfg->vid_fav_mask[i] = st->vid_fav_mask[i];
    cfg->burst_afc_mode     = st->burst_afc_mode;
    cfg->burst_6k_boost     = st->burst_6k_boost;
    cfg->checksum = cc_cfg_checksum_words((const uint32_t *)cfg, 31u);
}

static void cc_disk_to_state(const CcDiskCfg *cfg, volatile CcState *st) {
    st->theme              = cfg->theme % 3u;
    st->plugin_enable_mask = cfg->plugin_enable_mask;
    st->video_unlock       = cfg->video_unlock ? 1u : 0u;
    st->video_3k_og        = cfg->video_3k_og ? 1u : 0u;
    st->video_true24p      = cfg->video_true24p ? 1u : 0u;
    st->video_s35_48p      = cfg->video_s35_48p ? 1u : 0u;
    st->video_alli         = cfg->video_alli ? 1u : 0u;
    st->video_sq10bit      = cfg->video_sq10bit ? 1u : 0u;
    st->video_hevc_mode    = cfg->video_hevc_mode % 3u;
    st->video_desqueeze    = cfg->video_desqueeze % 3u;
    st->video_hdmi_mode    = cfg->video_hdmi_mode % 3u;
    st->video_lpcm24       = cfg->video_lpcm24 ? 1u : 0u;
    st->cinema_mode        = cfg->cinema_mode ? 1u : 0u;
    st->video_3dnr_off     = cfg->video_3dnr_off ? 1u : 0u;
    st->af_enhance_mode    = cfg->af_enhance_mode % 4u;
    st->af_damping_lvl     = cfg->af_damping_lvl % 3u;
    st->af_cdnn_sd_en      = cfg->af_cdnn_sd_en % 11u;
    st->hhrs_mode          = cfg->hhrs_mode ? 1u : 0u;
    st->hhrs_ext_exp       = cfg->hhrs_ext_exp ? 1u : 0u;
    st->burst_es_mode      = cfg->burst_es_mode % 4u;
    st->livend_mode        = cfg->livend_mode % 5u;
    st->timelapse_ae       = cfg->timelapse_ae ? 1u : 0u;
    st->dualiso_mode       = cfg->dualiso_mode % 3u;
    st->hzoom_step         = (cfg->hzoom_step <= 20u) ? cfg->hzoom_step : 0u;
    st->beauty_mode        = cfg->beauty_mode % 4u;
    st->lut_slot           = (cfg->lut_slot <= 16u) ? cfg->lut_slot : 0u;
    st->sd_lut_active      = cfg->sd_lut_active ? 1u : 0u;
    st->lut_all_styles     = cfg->lut_all_styles ? 1u : 0u;
    st->lut_hotkey         = cfg->lut_hotkey ? 1u : 0u;
    st->playback_lut_fix   = cfg->playback_lut_fix ? 1u : 0u;
    st->lut_strength_idx   = cfg->lut_strength_idx & 3u;
    st->lut_dither_on      = cfg->lut_dither_on ? 1u : 0u;
    st->lut_dual_slot      = (cfg->lut_dual_slot <= 15u) ? cfg->lut_dual_slot : 0u;
    st->lut_style_bind     = cfg->lut_style_bind ? 1u : 0u;
    st->color_engine_mode  = cfg->color_engine_mode % 3u;
    st->film_stock_idx     = cfg->film_stock_idx & 7u;
    st->polaroid_frame     = cfg->polaroid_frame % 3u;
    st->live_photo_mode    = 0u; /* ALWAYS OFF on boot! */
    st->live_photo_format  = cfg->live_photo_format % 3u;
    st->fmtfac_hsp_heic    = cfg->fmtfac_hsp_heic ? 1u : 0u;
    st->fmtfac_rw2_s5m2    = cfg->fmtfac_rw2_s5m2 ? 1u : 0u;
    st->ttl_mode           = cfg->ttl_mode % 4u;
    st->ttl_compat         = cfg->ttl_compat ? 1u : 0u;
    st->flash120_mode      = cfg->flash120_mode % 3u;
    st->mburst_mode        = cfg->mburst_mode % 3u;
    st->wfm_mode           = cfg->wfm_mode % 3u;
    st->wfm_pos_sz         = cfg->wfm_pos_sz % 5u;
    st->wfm_opacity_idx    = cfg->wfm_opacity_idx % 3u;
    st->cinhud_mode        = cfg->cinhud_mode % 3u;
    st->cinhud_aspect      = cfg->cinhud_aspect % 6u;
    st->synchro_scan_en    = cfg->synchro_scan_en ? 1u : 0u;
    st->synchro_hz_off     = (cfg->synchro_hz_off >= -50 && cfg->synchro_hz_off <= 50) ? cfg->synchro_hz_off : 0;
    st->gyroflow_en        = cfg->gyroflow_en ? 1u : 0u;
    st->false_color_en     = cfg->false_color_en ? 1u : 0u;
    st->dofhud_mode        = cfg->dofhud_mode % 3u;
    st->hwmon_mode         = cfg->hwmon_mode ? 1u : 0u;
    st->shutoff_mode       = cfg->shutoff_mode % 3u;
    st->sd_power_mode      = cfg->sd_power_mode % 4u;
    st->sd_playback_fix    = cfg->sd_playback_fix ? 1u : 0u;
    st->sd_slot1_fast      = cfg->sd_slot1_fast ? 1u : 0u;
    st->sd_safefmt_en      = cfg->sd_safefmt_en ? 1u : 0u;
    st->lang_unlock        = cfg->lang_unlock ? 1u : 0u;
    st->menu_bg_en         = cfg->menu_bg_en ? 1u : 0u;
    st->custom_sfx_en      = cfg->custom_sfx_en ? 1u : 0u;
    st->beep_muted         = cfg->beep_muted ? 1u : 0u;
    st->usb_flow_monitor   = cfg->usb_flow_monitor ? 1u : 0u;
    st->gps_inject_en      = cfg->gps_inject_en ? 1u : 0u;
    st->video_menu_preset  = cfg->video_menu_preset % 4u;
    st->af_afs_mode        = (cfg->af_afs_mode & 3u) % 4u;
    st->af_touch_track_en  = ((cfg->af_afs_mode >> 4) & 3u) % 3u;
    for (uint32_t i = 0u; i < CC_VID_FAV_BYTES; ++i) st->vid_fav_mask[i] = cfg->vid_fav_mask[i];
    st->burst_afc_mode     = cfg->burst_afc_mode % 4u;
    st->burst_6k_boost     = cfg->burst_6k_boost % 4u;
    for (uint32_t i = 0u; i < 8u; ++i) st->style_lut_map[i] = cfg->style_lut_map[i];
    for (uint32_t i = 0u; i < CC_NAME_LEN; ++i) st->sd_fname[i] = cfg->sd_fname[i];
    st->sd_fname[CC_NAME_LEN - 1u] = '\0';
}

static int cc_load_cfg_from_sd(volatile CcState *st) {
    CcDiskCfg cfg;
    uint32_t got = 0u;
    const char *paths[2] = { "A:\\S5_CC.CFG", "B:\\S5_CC.CFG" };
    for (uint32_t d = 0u; d < 2u; ++d) {
        if (pmgr_api_fs_read_file(paths[d], (uint8_t *)&cfg, sizeof(CcDiskCfg), &got) &&
            got == sizeof(CcDiskCfg) &&
            cfg.magic == CC_CFG_MAGIC &&
            cfg.version == CC_CFG_VERSION &&
            cfg.checksum == cc_cfg_checksum_words((const uint32_t *)&cfg, 31u)) {
            cc_disk_to_state(&cfg, st);
            st->cfg_loaded = 1u;
            return 1;
        }
    }
    return 0;
}

static int cc_save_cfg_to_sd(volatile CcState *st) {
    CcDiskCfg cfg;
    cc_state_to_disk(st, &cfg);
    if (pmgr_api_fs_write_file("A:\\S5_CC.CFG", (const uint8_t *)&cfg, sizeof(CcDiskCfg)) ||
        pmgr_api_fs_write_file("B:\\S5_CC.CFG", (const uint8_t *)&cfg, sizeof(CcDiskCfg))) {
        st->dirty = 0u;
        st->cfg_save_err = 0u;
        st->save_count++;
        st->toast_code = 1u; /* 保存成功 */
        st->toast_ticks = 90u;
        return 1;
    }
    st->cfg_save_err = 1u;
    st->toast_code = 2u; /* 卡只读/保存失败 */
    st->toast_ticks = 90u;
    return 0;
}

static void cc_apply_all_plugins(volatile CcState *st) {
    pmgr_sync_all_plugins(st);
}

static void cc_reset_all_factory(volatile CcState *st) {
    pmgr_unload_all(st);
    uint8_t mask_keep = 0xFFu;
    uint8_t theme_keep = st->theme;
    volatile uint8_t *p = (volatile uint8_t *)st;
    for (uint32_t i = 0u; i < sizeof(CcState); ++i) p[i] = 0u;
    st->magic = CC_STATE_MAGIC;
    st->plugin_enable_mask = mask_keep;
    st->theme = theme_keep;
    st->visible = CC_VIS_MENU;
    st->page = 7u;
    st->toast_code = 3u; /* 已恢复原厂 */
    st->toast_ticks = 90u;
    cc_apply_all_plugins(st);
}

/* ---- Entry Point & Boot Autoload ---- */
static void cc_boot_autoload_once(volatile S5ModTable *tbl, volatile CcState *st) {
    pmgr_init_api(tbl, st);
    (void)cc_load_cfg_from_sd(st);
    st->live_photo_mode = 0u; /* Non-persistent guarantee */
    cc_apply_all_plugins(st);
}

static void cc_open_from_setup_menu(void) {
    volatile CcState *st = cc_get_state();
    st->visible = CC_VIS_MENU;
    st->cursor = 0u;
    st->scroll_top = 0u;
    cc_apply_all_plugins(st);
}

/* Bug 3 fixed: works smoothly with loader 0x0686A0E5 clean Fn state exit */
static int cc_fn_lut_select_handler(void) {
    volatile CcState *st = cc_get_state();
    if (!st->lut_hotkey)
        return 0; /* Stock fallback when LUT hotkey feature is OFF */
    if (st->visible == CC_VIS_LUT_BAR) {
        st->visible = CC_VIS_OFF;
    } else {
        st->visible = CC_VIS_LUT_BAR;
        st->lut_bar_cursor = st->lut_slot;
    }
    return 1;
}

static int cc_lv_style_gate(uint32_t style) {
    volatile CcState *st = cc_get_state();
    if (st->lut_all_styles || st->color_engine_mode == 1u || st->false_color_en)
        return 1;
    typedef int (*orig_fn)(uint32_t);
    return ((orig_fn)(uintptr_t)0x066A07F5u)(style);
}

/* ---- Row Action Dispatch (delta = -1 left / +1 right / 0 toggle) ---- */
static void cc_adjust_item(volatile CcState *st, uint8_t page, uint8_t row, int delta) {
    int step = (delta == 0) ? 1 : delta;
    if (page == 0u) {
        switch (row) {
            case 0u: st->video_unlock   ^= 1u; break;
            case 1u: st->video_3k_og    ^= 1u; break;
            case 2u: st->video_true24p  ^= 1u; break;
            case 3u: st->video_s35_48p  ^= 1u; break;
            case 4u: st->video_alli     ^= 1u; break;
            case 5u: st->video_sq10bit  ^= 1u; break;
            case 6u: st->video_hevc_mode = (uint8_t)((st->video_hevc_mode + 3 + step) % 3); break;
            case 7u: st->video_desqueeze = (uint8_t)((st->video_desqueeze + 3 + step) % 3); break;
            case 8u: st->video_hdmi_mode = (uint8_t)((st->video_hdmi_mode + 3 + step) % 3); break;
            case 9u: st->video_lpcm24   ^= 1u; break;
            case 10u: st->cinema_mode   ^= 1u; break;
            case 11u: st->video_3dnr_off ^= 1u; break;
            case 12u: st->video_menu_preset = (uint8_t)((st->video_menu_preset + 4 + step) % 4); break;
            case 13u:
                st->visible = CC_VIS_VID_FAV;
                if (st->vid_fav_cursor >= CC_VID_CAT_COUNT) st->vid_fav_cursor = 0u;
                return;
            default: break;
        }
    } else if (page == 1u) {
        switch (row) {
            case 0u: st->af_enhance_mode   = (uint8_t)((st->af_enhance_mode   + 4 + step) % 4); break;
            case 1u: st->af_damping_lvl    = (uint8_t)((st->af_damping_lvl    + 3 + step) % 3); break;
            case 2u: st->af_afs_mode       = (uint8_t)((st->af_afs_mode       + 4 + step) % 4); break;
            case 3u: st->af_cdnn_sd_en     = (uint8_t)((st->af_cdnn_sd_en     + 11 + step) % 11); break;
            case 4u: st->af_touch_track_en = (uint8_t)((st->af_touch_track_en + 3 + step) % 3); break;
            default: break;
        }
    } else if (page == 2u) {
        switch (row) {
            case 0u: st->hhrs_mode      ^= 1u; break;
            case 1u: st->hhrs_ext_exp   ^= 1u; break;
            case 2u: st->burst_es_mode   = (uint8_t)((st->burst_es_mode  + 4 + step) % 4); break;
            case 3u: st->burst_afc_mode  = (uint8_t)((st->burst_afc_mode + 4 + step) % 4); break;
            case 4u: st->burst_6k_boost  = (uint8_t)((st->burst_6k_boost + 4 + step) % 4); break;
            case 5u: st->livend_mode     = (uint8_t)((st->livend_mode    + 5 + step) % 5); break;
            case 6u: st->timelapse_ae   ^= 1u; break;
            case 7u: st->dualiso_mode    = (uint8_t)((st->dualiso_mode   + 3 + step) % 3); break;
            case 8u:
                if (delta == 0 && st->hzoom_step > 0u) st->hzoom_step = 0u; /* Quick reset to 1.00x */
                else st->hzoom_step = (uint8_t)((st->hzoom_step + 21 + step) % 21);
                break;
            case 9u: st->beauty_mode     = (uint8_t)((st->beauty_mode    + 4 + step) % 4); break;
            default: break;
        }
    } else if (page == 3u) {
        switch (row) {
            case 0u: st->color_engine_mode = (uint8_t)((st->color_engine_mode + 3 + step) % 3); break;
            case 1u:
                st->lut_slot = (uint8_t)((st->lut_slot + 17 + step) % 17);
                st->sd_lut_active = (st->lut_slot == 16u) ? 1u : 0u;
                if (st->lut_style_bind) {
                    uint8_t idx = (*(const volatile uint8_t *)(uintptr_t)CC_VA_PHOTO_STYLE) & 7u;
                    st->style_lut_map[idx] = st->lut_slot;
                }
                break;
            case 2u: st->sd_lut_active    ^= 1u; break;
            case 3u: st->lut_strength_idx  = (uint8_t)((st->lut_strength_idx + 4 + step) % 4); break;
            case 4u: st->lut_dither_on    ^= 1u; break;
            case 5u: st->lut_dual_slot     = (uint8_t)((st->lut_dual_slot + 16 + step) % 16); break;
            case 6u: st->lut_style_bind   ^= 1u; break;
            case 7u: st->lut_all_styles   ^= 1u; break;
            case 8u: st->playback_lut_fix ^= 1u; break;
            case 9u: st->lut_hotkey       ^= 1u; break;
            case 10u: st->film_stock_idx   = (uint8_t)((st->film_stock_idx + 8 + step) % 8); break;
            case 11u: st->polaroid_frame   = (uint8_t)((st->polaroid_frame + 3 + step) % 3); break;
            default: break;
        }
    } else if (page == 4u) {
        switch (row) {
            case 0u:
                st->live_photo_mode ^= 1u;
                st->toast_code = st->live_photo_mode ? 4u : 0u;
                st->toast_ticks = 90u;
                break;
            case 1u: st->live_photo_format = (uint8_t)((st->live_photo_format + 3 + step) % 3); break;
            case 2u: st->fmtfac_hsp_heic  ^= 1u; break;
            case 3u: st->fmtfac_rw2_s5m2  ^= 1u; break;
            default: break;
        }
    } else if (page == 5u) {
        switch (row) {
            case 0u: {
                uint8_t nxt = (uint8_t)((st->ttl_mode + 4 + step) % 4);
                if (nxt > 0u && st->ttl_mode == 0u && !st->hss_warn_ack) {
                    /* Mandatory visible HSS warning modal before enabling TTL optimizer */
                    g_pending_ttl_val = nxt;
                    st->visible = CC_VIS_HSS_WARN;
                    return;
                }
                st->ttl_mode = nxt;
                break;
            }
            case 1u: st->ttl_compat      ^= 1u; break;
            case 2u: st->flash120_mode    = (uint8_t)((st->flash120_mode + 3 + step) % 3); break;
            case 3u: st->mburst_mode      = (uint8_t)((st->mburst_mode + 3 + step) % 3); break;
            case 4u: st->wfm_mode         = (uint8_t)((st->wfm_mode + 3 + step) % 3); break;
            case 5u: st->wfm_pos_sz       = (uint8_t)((st->wfm_pos_sz + 5 + step) % 5); break;
            case 6u: st->wfm_opacity_idx  = (uint8_t)((st->wfm_opacity_idx + 3 + step) % 3); break;
            case 7u: st->cinhud_mode      = (uint8_t)((st->cinhud_mode + 3 + step) % 3); break;
            case 8u: st->cinhud_aspect    = (uint8_t)((st->cinhud_aspect + 6 + step) % 6); break;
            case 9u: st->synchro_scan_en ^= 1u; break;
            case 10u: {
                int32_t v = (int32_t)st->synchro_hz_off + step;
                if (v < -50) v = -50;
                if (v > 50)  v = 50;
                st->synchro_hz_off = (int8_t)v;
                break;
            }
            case 11u: st->gyroflow_en    ^= 1u; break;
            case 12u: st->false_color_en ^= 1u; break;
            case 13u: st->dofhud_mode     = (uint8_t)((st->dofhud_mode + 3 + step) % 3); break;
            case 14u: st->hwmon_mode     ^= 1u; break;
            case 15u: st->shutoff_mode    = (uint8_t)((st->shutoff_mode + 3 + step) % 3); break;
            default: break;
        }
    } else if (page == 6u) {
        switch (row) {
            case 0u: st->sd_power_mode    = (uint8_t)((st->sd_power_mode + 4 + step) % 4); break;
            case 1u: st->sd_playback_fix ^= 1u; break;
            case 2u: st->sd_slot1_fast   ^= 1u; break;
            case 3u: st->sd_safefmt_en   ^= 1u; break;
            case 4u: st->lang_unlock     ^= 1u; break;
            case 5u: st->menu_bg_en      ^= 1u; break;
            case 6u: st->custom_sfx_en   ^= 1u; break;
            case 7u: st->beep_muted      ^= 1u; break;
            case 8u: st->usb_flow_monitor ^= 1u; break;
            case 9u: st->gps_inject_en   ^= 1u; break;
            default: break;
        }
    } else if (page == 7u) {
        if (row < 8u) {
            st->plugin_enable_mask ^= (uint8_t)(1u << row);
        } else if (row == 8u) {
            st->theme = (uint8_t)((st->theme + 3 + step) % 3);
        } else if (row == 9u) {
            (void)cc_save_cfg_to_sd(st);
            return;
        } else if (row == 10u) {
            (void)cc_load_cfg_from_sd(st);
            st->toast_code = 5u;
            st->toast_ticks = 90u;
        } else if (row == 11u) {
            st->visible = CC_VIS_RESET_CONF;
            return;
        }
    }
    st->dirty = 1u;
    cc_apply_all_plugins(st);
}

/* ---- Input Handling: Half-Press Shutter Instant Exit + Dual Dials + Keys + Rear Touch ---- */
static void cc_move_cursor(volatile CcState *st, int dir) {
    uint8_t cnt = k_page_rows[st->page];
    if (cnt == 0u) return;
    int next = (int)st->cursor + dir;
    if (next < 0) next = (int)cnt - 1;
    if (next >= (int)cnt) next = 0;
    st->cursor = (uint8_t)next;
    /* Keep visible window of 6 generous rows */
    if (st->cursor < st->scroll_top) st->scroll_top = st->cursor;
    if (st->cursor >= st->scroll_top + 6u) st->scroll_top = (uint8_t)(st->cursor - 5u);
}

static void cc_switch_page(volatile CcState *st, int dir) {
    st->prev_page = st->page;
    int p = ((int)st->page + (int)CC_PAGE_COUNT + dir) % (int)CC_PAGE_COUNT;
    st->page = (uint8_t)p;
    st->cursor = 0u;
    st->scroll_top = 0u;
    st->anim_phase = 0u; /* Zero-latency instant switch (no slide animation) */
}

static void cc_vid_fav_move(volatile CcState *st, int dir) {
    int next = (int)st->vid_fav_cursor + dir;
    if (next < 0) next = (int)CC_VID_CAT_COUNT - 1;
    if (next >= (int)CC_VID_CAT_COUNT) next = 0;
    st->vid_fav_cursor = (uint8_t)next;
    if (st->vid_fav_cursor < st->vid_fav_scroll) st->vid_fav_scroll = st->vid_fav_cursor;
    if (st->vid_fav_cursor >= st->vid_fav_scroll + 6u) st->vid_fav_scroll = (uint8_t)(st->vid_fav_cursor - 5u);
}

static void cc_vid_fav_jump_group(volatile CcState *st, int dir) {
    static const uint8_t k_grp_start[6] = { 0u, 2u, 6u, 12u, 22u, 32u };
    uint8_t cur_g = k_s5_vid_catalog[st->vid_fav_cursor % CC_VID_CAT_COUNT].group;
    uint8_t nxt_g = (uint8_t)(((int)cur_g + 6 + dir) % 6);
    st->vid_fav_cursor = k_grp_start[nxt_g];
    st->vid_fav_scroll = k_grp_start[nxt_g];
    if (st->vid_fav_scroll + 6u > CC_VID_CAT_COUNT) st->vid_fav_scroll = (uint8_t)(CC_VID_CAT_COUNT - 6u);
    st->anim_phase = 0u;
}

static void cc_vid_fav_preset_official(volatile CcState *st) {
    for (uint32_t i = 0u; i < CC_VID_FAV_BYTES; ++i) st->vid_fav_mask[i] = 0u;
    for (uint32_t i = 0u; i < CC_VID_CAT_COUNT; ++i) {
        if (k_s5_vid_catalog[i].flags & S5_VF_OFFICIAL)
            st->vid_fav_mask[i >> 3] |= (uint8_t)(1u << (i & 7u));
    }
    st->dirty = 1u;
    cc_apply_all_plugins(st);
}

static void cc_vid_fav_toggle_all(volatile CcState *st) {
    uint8_t m[CC_VID_FAV_BYTES];
    for (uint32_t i = 0u; i < CC_VID_FAV_BYTES; ++i) m[i] = st->vid_fav_mask[i];
    int all_on = (s5_vid_fav_count(m) >= CC_VID_CAT_COUNT);
    for (uint32_t i = 0u; i < CC_VID_FAV_BYTES; ++i) st->vid_fav_mask[i] = 0u;
    if (!all_on) {
        for (uint32_t i = 0u; i < CC_VID_CAT_COUNT; ++i)
            st->vid_fav_mask[i >> 3] |= (uint8_t)(1u << (i & 7u));
    }
    st->dirty = 1u;
    cc_apply_all_plugins(st);
}

static void cc_on_raw_input(uint32_t source, const uint32_t *state) {
    (void)source;
    volatile CcState *st = cc_get_state();
    /* Half-press or full-press physical shutter -> instant zero-lag exit to shooting! */
    if (state && (state[1] & 0x300u) && st->visible != CC_VIS_OFF) {
        st->visible = CC_VIS_OFF;
    }
    /* Periodic lightweight plugin tick (handles shutoff warm-reboot re-arm, live photo, etc.) */
    pmgr_tick_all(st);
}

/* Native UI Event Hook @ 0x066BEEA6 (returns 1 to consume, 0 to pass through to camera) */
static int cc_ui_event_hook(uint32_t event, uint32_t param, uint32_t extra) {
    (void)extra;
    volatile CcState *st = cc_get_state();
    if (st->visible == CC_VIS_OFF)
        return 0;

    if (event != 0x0F000002u)
        return 0;

    uint32_t key = param & 0xFFu;
    uint32_t act = (param >> 16) & 0xFFFFu;

    /* 1. HALF-PRESS / FULL-PRESS SHUTTER (gui_key 0 or 1):
     *    Immediately close any menu / LUT bar / modal AND return 0 so camera focuses/shoots instantly! */
    if (key == 0u || key == 1u) {
        st->visible = CC_VIS_OFF;
        return 0;
    }

    /* Filter physical key-release events (act == 2) to prevent double-triggering on D-pad release */
    if (act == 2u) {
        return 1;
    }

    /* 2. DISP Detailed Help Overlay (opened via DISP key 0x09) */
    if (st->visible == CC_VIS_HELP_POPUP) {
        if (key == 9u || key == 7u || key == 0x48u || key == 8u || key == 10u) {
            st->visible = CC_VIS_MENU;
        }
        return 1;
    }

    /* 2b. Video Format Favorites & Visibility Manager Sub-Screen
     * Real DC-S5 hardware keys: 5/0x60=Up, 6/0x61=Down, 3/0x5E=Left, 4/0x5F=Right,
     * 0x0E/0x0F=Control Wheel (Up/Down), 0x1E/0x1F=Front Dial & 0x10/0x11=Rear Dial (Group Jump)! */
    if (st->visible == CC_VIS_VID_FAV) {
        switch (key) {
            case 5u: case 0x60u: case 0x0Eu: /* Up / Control Wheel CCW */
                cc_vid_fav_move(st, -1);
                return 1;
            case 6u: case 0x61u: case 0x0Fu: /* Down / Control Wheel CW */
                cc_vid_fav_move(st, +1);
                return 1;
            case 3u: case 0x5Eu: case 0x1Eu: case 0x10u: case 0x2Cu: /* Left / Front & Rear Dials CCW: prev group */
                cc_vid_fav_jump_group(st, -1);
                return 1;
            case 4u: case 0x5Fu: case 0x1Fu: case 0x11u: case 0x2Du: /* Right / Front & Rear Dials CW: next group */
                cc_vid_fav_jump_group(st, +1);
                return 1;
            case 7u: case 0x48u: { /* SET: star/hide highlighted video format */
                uint8_t idx = st->vid_fav_cursor % CC_VID_CAT_COUNT;
                st->vid_fav_mask[idx >> 3] ^= (uint8_t)(1u << (idx & 7u));
                st->dirty = 1u;
                cc_apply_all_plugins(st);
                return 1;
            }
            case 9u: /* DISP: toggle favorites-only menu filter mode right away */
                st->video_menu_preset = (st->video_menu_preset == 1u) ? 0u : 1u;
                st->dirty = 1u;
                cc_apply_all_plugins(st);
                return 1;
            case 8u: case 10u: /* BACK / PLAY: return to main menu */
                st->visible = CC_VIS_MENU;
                return 1;
            default:
                return 1;
        }
    }

    /* 2c. Confirmation Modals (Reset All / HSS Warning) */
    if (st->visible == CC_VIS_RESET_CONF) {
        if (key == 7u || key == 0x48u) {
            cc_reset_all_factory(st);
        } else if (key == 8u || key == 10u) {
            st->visible = CC_VIS_MENU;
        }
        return 1;
    }
    if (st->visible == CC_VIS_HSS_WARN) {
        if (key == 7u || key == 0x48u) {
            st->hss_warn_ack = 1u;
            st->ttl_mode = g_pending_ttl_val;
            st->dirty = 1u;
            st->visible = CC_VIS_MENU;
            cc_apply_all_plugins(st);
        } else if (key == 8u || key == 10u) {
            st->visible = CC_VIS_MENU;
        }
        return 1;
    }

    /* 3. LUT Quick Bar (Left/Right 3/4 + Control Wheel 0x0E/0x0F + Front/Rear Dials) */
    if (st->visible == CC_VIS_LUT_BAR) {
        if (key == 3u || key == 0x5Eu || key == 0x0Eu || key == 0x10u || key == 0x1Eu || key == 0x2Cu) {
            st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 16u) % 17u);
        } else if (key == 4u || key == 0x5Fu || key == 0x0Fu || key == 0x11u || key == 0x1Fu || key == 0x2Du) {
            st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 1u) % 17u);
        } else if (key == 7u || key == 0x48u) { /* SET: apply & close */
            st->lut_slot = st->lut_bar_cursor;
            st->sd_lut_active = (st->lut_slot == 16u) ? 1u : 0u;
            st->color_engine_mode = 0u;
            st->dirty = 1u;
            cc_apply_all_plugins(st);
            st->visible = CC_VIS_OFF;
        } else if (key == 8u || key == 10u || key == 0x17u) { /* BACK / PLAY / Fn toggle off */
            st->visible = CC_VIS_OFF;
        }
        return 1;
    }

    /* 4. Full LumiPrism Control Center Menu (Verified Real DC-S5 Hardware Key & 3-Dial Map):
     *    - D-Pad Up/Down (5/6, 0x60/0x61) & Rear Control Wheel (0x0E/0x0F) -> Move Cursor Up/Down
     *    - D-Pad Left/Right (3/4, 0x5E/0x5F) & SET (7/0x48)               -> Adjust / Toggle Value
     *    - Front Dial (0x1E/0x1F) & Rear Top Dial (0x10/0x11)             -> Switch Category Page! */
    switch (key) {
        case 5u: case 0x60u: case 0x0Eu: /* Real S5 Up / Rear Control Wheel CCW -> Scroll Up */
            cc_move_cursor(st, -1);
            return 1;
        case 6u: case 0x61u: case 0x0Fu: /* Real S5 Down / Rear Control Wheel CW -> Scroll Down */
            cc_move_cursor(st, +1);
            return 1;
        case 3u: case 0x5Eu: /* Real S5 Left: decrease / previous value */
            cc_adjust_item(st, st->page, st->cursor, -1);
            return 1;
        case 4u: case 0x5Fu: /* Real S5 Right: increase / next value */
            cc_adjust_item(st, st->page, st->cursor, +1);
            return 1;
        case 7u: case 0x48u: /* SET: toggle / cycle */
            cc_adjust_item(st, st->page, st->cursor, 0);
            return 1;
        case 9u: /* DISP (KEY_DISPLAY @ 0x0663F0AE): open detailed explanation popup for highlighted option */
            st->visible = CC_VIS_HELP_POPUP;
            return 1;
        case 0x1Eu: case 0x10u: case 0x1Au: case 0x2Cu: /* Real S5 Front Dial CCW (0x1E) & Rear Dial CCW (0x10) -> Prev Tab */
            cc_switch_page(st, -1);
            return 1;
        case 0x1Fu: case 0x11u: case 0x1Bu: case 0x2Du: /* Real S5 Front Dial CW (0x1F) & Rear Dial CW (0x11) -> Next Tab */
            cc_switch_page(st, +1);
            return 1;
        case 8u: case 10u: /* PLAY / BACK -> Exit & auto-save if dirty */
            if (st->dirty) (void)cc_save_cfg_to_sd(st);
            st->visible = CC_VIS_OFF;
            return 1;
        default:
            return 1;
    }
}

static uint32_t g_af_seen_seq     = 0u;
static uint16_t g_af_stale_ticks  = 255u;
static int16_t  g_af_cancel_x0    = 0, g_af_cancel_y0 = 0, g_af_cancel_x1 = 0, g_af_cancel_y1 = 0;

/* Enhanced Rear LCD Touch Hook @ 0x06475BCC
 * - Disassembly-verified EVF eye-sensor anti-mistouch guard (0x08C98790 == 1)
 * - 1:1 coordinate mapping to visible LCD viewport (pad_x/y, fw/fh -> 0,0,960,640 on LCD!)
 * - Native-like continuous finger-stay-on-screen slide switching (packet[4] == 1 press / 3 slide / 2 release):
 *     * Sidebar: glide finger up/down to switch category tabs instantaneously
 *     * Option list: slide finger up/down to scroll & highlight rows smoothly; tap highlighted row to toggle
 *     * Value pill: press & slide left/right to scrub multi-step values like a slider
 *     * Video Favorites tabs/list & LUT bar: continuous finger sliding
 * - LiveView AI multi-subject tap-select & arbitrary Tap-to-Track when menu is closed */
static int cc_rear_touch_hook(uint16_t *packet) {
    volatile CcState *st = cc_get_state();
    if (!packet)
        return 0;

    int32_t vfw = (g_ui_fw > 0) ? g_ui_fw : 960;
    int32_t vfh = (g_ui_fh > 0) ? g_ui_fh : 640;
    int32_t tx  = g_ui_pad_x + ((int32_t)packet[0] * vfw) / 640;
    int32_t ty  = g_ui_pad_y + ((int32_t)packet[1] * vfh) / 480;
    uint16_t touch_state = packet[4]; /* +8: 1=down, 2=up, 3=move/slide */

    /* LiveView Mode (Menu Closed): AI Multi-Subject Tap-to-Select & Arbitrary Tap-to-Track! */
    if (st->visible == CC_VIS_OFF) {
        g_touch_zone = 0u;
        if (st->af_cdnn_sd_en == 0u && st->af_touch_track_en == 0u)
            return 0;
        if (cc_is_evf_active())
            return 0;
        if (*(const volatile uint8_t *)(uintptr_t)CC_VA_VA_MODE == 2u)
            return 0; /* Never intercept during Playback */
        if (*(const volatile uint32_t *)(uintptr_t)CC_VA_OSD_SCREEN != 0x1001u)
            return 0; /* Only active in LiveView (Photo or Video) */
        if (touch_state != 1u)
            return 0; /* Only trigger on fresh press-down */

        volatile S5AfLiveBus *bus = (volatile S5AfLiveBus *)(uintptr_t)S5_AF_LIVE_BUS_ADDR;
        if (bus->magic != S5_AF_LIVE_MAGIC)
            return 0;

        /* 1. Tap on top-right [取消锁焦] pill clears manual lock / arbitrary visual track */
        if (bus->mode_state >= 2u && g_af_cancel_x1 > g_af_cancel_x0 &&
            tx >= g_af_cancel_x0 && tx <= g_af_cancel_x1 &&
            ty >= g_af_cancel_y0 && ty <= g_af_cancel_y1) {
            bus->tap_cmd = S5_AF_TCMD_CLEAR;
            bus->tap_seq++;
            return 1;
        }

        uint16_t iw = (bus->img_w >= 128u && bus->img_w <= 1920u) ? bus->img_w : 384u;
        uint16_t ih = (bus->img_h >= 96u  && bus->img_h <= 1280u) ? bus->img_h : 256u;
        int32_t ax = ((int32_t)packet[0] * (int32_t)iw) / 640;
        int32_t ay = ((int32_t)packet[1] * (int32_t)ih) / 480;

        /* 2. Check if user tapped any live detected AI subject box */
        int hit_ai = 0;
        uint8_t n = (bus->box_cnt <= S5_AF_MAX_BOXES) ? bus->box_cnt : S5_AF_MAX_BOXES;
        if (g_af_stale_ticks <= 24u) {
            for (uint8_t i = 0u; i < n; ++i) {
                int32_t x1 = (int32_t)bus->boxes[i].x1 - 14, y1 = (int32_t)bus->boxes[i].y1 - 14;
                int32_t x2 = (int32_t)bus->boxes[i].x2 + 14, y2 = (int32_t)bus->boxes[i].y2 + 14;
                if (ax >= x1 && ax <= x2 && ay >= y1 && ay <= y2) {
                    hit_ai = 1;
                    break;
                }
            }
        }
        if (hit_ai || st->af_touch_track_en == 2u) {
            bus->tap_x   = (uint16_t)((ax < 0) ? 0 : ((ax >= (int32_t)iw) ? (int32_t)iw - 1 : ax));
            bus->tap_y   = (uint16_t)((ay < 0) ? 0 : ((ay >= (int32_t)ih) ? (int32_t)ih - 1 : ay));
            bus->tap_cmd = S5_AF_TCMD_TAP;
            bus->tap_seq++;
            return 1;
        }
        return 0;
    }

    /* Block rear touchscreen completely when EVF is active */
    if (cc_is_evf_active()) {
        g_touch_zone = 0u;
        return 1;
    }

    /* Finger lifted -> end continuous slide tracking */
    if (touch_state == 2u || touch_state == 0u) {
        g_touch_zone = 0u;
        return 1;
    }

    /* Continuous finger-stay-on-screen SLIDE handling (touch_state == 3) */
    if (touch_state == 3u) {
        if (g_touch_zone == 1u && st->visible == CC_VIS_MENU) {
            /* Glide smoothly across left category sidebar tabs */
            for (uint32_t i = 0u; i < g_touch_region_cnt; ++i) {
                const CcTouchRegion *r = &g_touch_regions[i];
                if (r->action == 1u && ty >= r->y0 && ty < r->y1 && tx < r->x1 + 36) {
                    uint8_t np = r->param % CC_PAGE_COUNT;
                    if (np != st->page) {
                        st->prev_page = st->page;
                        st->page = np;
                        st->cursor = 0u;
                        st->scroll_top = 0u;
                        st->anim_phase = 0u;
                    }
                    break;
                }
            }
        } else if (g_touch_zone == 2u && st->visible == CC_VIS_MENU) {
            /* Smoothly scroll / glide across option list */
            uint8_t total_rows = k_page_rows[st->page];
            if (total_rows > 6u) {
                int32_t dy = ty - g_touch_drag_y;
                if (dy <= -38) {
                    cc_move_cursor(st, +1);
                    g_touch_drag_y = ty;
                } else if (dy >= 38) {
                    cc_move_cursor(st, -1);
                    g_touch_drag_y = ty;
                }
            } else {
                for (uint32_t i = 0u; i < g_touch_region_cnt; ++i) {
                    const CcTouchRegion *r = &g_touch_regions[i];
                    if (r->action == 12u && ty >= r->y0 && ty < r->y1) {
                        st->cursor = r->param;
                        break;
                    }
                }
            }
        } else if (g_touch_zone == 3u && st->visible == CC_VIS_MENU) {
            /* Horizontal finger scrub on value pill -> step -1 / +1 smoothly */
            int32_t dx = tx - g_touch_drag_x;
            if (dx >= 38) {
                cc_adjust_item(st, st->page, g_touch_active_row, +1);
                g_touch_drag_x = tx;
            } else if (dx <= -38) {
                cc_adjust_item(st, st->page, g_touch_active_row, -1);
                g_touch_drag_x = tx;
            }
        } else if (g_touch_zone == 4u && st->visible == CC_VIS_VID_FAV) {
            /* Glide horizontally across the 6 Video Favorites group tabs */
            static const uint8_t k_gs[6] = { 0u, 2u, 6u, 12u, 22u, 32u };
            for (uint32_t i = 0u; i < g_touch_region_cnt; ++i) {
                const CcTouchRegion *r = &g_touch_regions[i];
                if (r->action == 10u && tx >= r->x0 && tx < r->x1) {
                    uint8_t g = r->param % 6u;
                    if (k_s5_vid_catalog[st->vid_fav_cursor % CC_VID_CAT_COUNT].group != g) {
                        st->vid_fav_cursor = k_gs[g];
                        st->vid_fav_scroll = k_gs[g];
                        if (st->vid_fav_scroll + 6u > CC_VID_CAT_COUNT)
                            st->vid_fav_scroll = (uint8_t)(CC_VID_CAT_COUNT - 6u);
                    }
                    break;
                }
            }
        } else if (g_touch_zone == 5u && st->visible == CC_VIS_VID_FAV) {
            /* Slide vertically to scroll Video Favorites list */
            int32_t dy = ty - g_touch_drag_y;
            if (dy <= -38) {
                cc_vid_fav_move(st, +1);
                g_touch_drag_y = ty;
            } else if (dy >= 38) {
                cc_vid_fav_move(st, -1);
                g_touch_drag_y = ty;
            }
        } else if (g_touch_zone == 6u && st->visible == CC_VIS_LUT_BAR) {
            /* Slide horizontally on LUT Quick Bar */
            int32_t dx = tx - g_touch_drag_x;
            if (dx >= 40) {
                st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 1u) % 17u);
                g_touch_drag_x = tx;
            } else if (dx <= -40) {
                st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 16u) % 17u);
                g_touch_drag_x = tx;
            }
        }
        return 1;
    }

    if (touch_state != 1u)
        return 1;

    /* Press-down (touch_state == 1) */
    g_touch_zone = 0u;
    g_touch_drag_x = tx;
    g_touch_drag_y = ty;

    /* Tap anywhere on DISP Help Popup to dismiss quickly */
    if (st->visible == CC_VIS_HELP_POPUP) {
        st->visible = CC_VIS_MENU;
        return 1;
    }

    /* LUT Quick Bar press-down */
    if (st->visible == CC_VIS_LUT_BAR) {
        for (uint32_t i = 0u; i < g_touch_region_cnt; ++i) {
            const CcTouchRegion *r = &g_touch_regions[i];
            if (tx >= r->x0 && tx < r->x1 && ty >= r->y0 && ty < r->y1) {
                if (r->action == 6u) { /* Apply & close */
                    st->lut_slot = st->lut_bar_cursor;
                    st->sd_lut_active = (st->lut_slot == 16u) ? 1u : 0u;
                    st->color_engine_mode = 0u;
                    st->dirty = 1u;
                    cc_apply_all_plugins(st);
                    st->visible = CC_VIS_OFF;
                } else if (r->action == 5u) { /* Close */
                    st->visible = CC_VIS_OFF;
                } else if (r->action == 3u) {
                    st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 16u) % 17u);
                    g_touch_zone = 6u;
                } else if (r->action == 4u) {
                    st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 1u) % 17u);
                    g_touch_zone = 6u;
                } else {
                    g_touch_zone = 6u;
                }
                return 1;
            }
        }
        g_touch_zone = 6u;
        return 1;
    }

    /* Search registered UI touch regions (reverse order so foreground modals win) */
    for (int32_t i = (int32_t)g_touch_region_cnt - 1; i >= 0; --i) {
        const CcTouchRegion *r = &g_touch_regions[i];
        if (tx >= r->x0 && tx < r->x1 && ty >= r->y0 && ty < r->y1) {
            if (r->action == 1u) { /* Sidebar tab: instant switch + engage sidebar glide */
                uint8_t np = r->param % CC_PAGE_COUNT;
                if (np != st->page) {
                    st->prev_page = st->page;
                    st->page = np;
                    st->cursor = 0u;
                    st->scroll_top = 0u;
                    st->anim_phase = 0u;
                }
                g_touch_zone = 1u;
            } else if (r->action == 2u) { /* Value pill: toggle + engage horizontal value scrub */
                st->cursor = r->param;
                cc_adjust_item(st, st->page, r->param, 0);
                g_touch_zone = 3u;
                g_touch_active_row = r->param;
            } else if (r->action == 12u) { /* Row body: select (or toggle if already selected) + engage vertical slide */
                if (st->cursor == r->param) {
                    cc_adjust_item(st, st->page, r->param, 0);
                } else {
                    st->cursor = r->param;
                }
                g_touch_zone = 2u;
                g_touch_active_row = r->param;
            } else if (r->action == 3u) { /* [<] button */
                st->cursor = r->param;
                cc_adjust_item(st, st->page, r->param, -1);
                g_touch_zone = 3u;
                g_touch_active_row = r->param;
            } else if (r->action == 4u) { /* [>] button */
                st->cursor = r->param;
                cc_adjust_item(st, st->page, r->param, +1);
                g_touch_zone = 3u;
                g_touch_active_row = r->param;
            } else if (r->action == 5u) { /* [退出] */
                if (st->dirty) (void)cc_save_cfg_to_sd(st);
                st->visible = CC_VIS_OFF;
            } else if (r->action == 6u) { /* Modal confirm */
                if (st->visible == CC_VIS_RESET_CONF) cc_reset_all_factory(st);
                else if (st->visible == CC_VIS_HSS_WARN) {
                    st->hss_warn_ack = 1u;
                    st->ttl_mode = g_pending_ttl_val;
                    st->dirty = 1u;
                    st->visible = CC_VIS_MENU;
                    cc_apply_all_plugins(st);
                }
            } else if (r->action == 7u) { /* Modal cancel / Video Favorites Done */
                st->visible = CC_VIS_MENU;
            } else if (r->action == 8u) { /* Touch [DISP详情] */
                st->visible = (st->visible == CC_VIS_HELP_POPUP) ? CC_VIS_MENU : CC_VIS_HELP_POPUP;
            } else if (r->action == 9u) { /* Video Favorites: toggle item + engage vertical slide */
                uint8_t idx = r->param % CC_VID_CAT_COUNT;
                st->vid_fav_cursor = idx;
                st->vid_fav_mask[idx >> 3] ^= (uint8_t)(1u << (idx & 7u));
                st->dirty = 1u;
                cc_apply_all_plugins(st);
                g_touch_zone = 5u;
            } else if (r->action == 10u) { /* Video Favorites: jump to group + engage horizontal tab glide */
                static const uint8_t k_gs[6] = { 0u, 2u, 6u, 12u, 22u, 32u };
                uint8_t g = r->param % 6u;
                st->vid_fav_cursor = k_gs[g];
                st->vid_fav_scroll = k_gs[g];
                if (st->vid_fav_scroll + 6u > CC_VID_CAT_COUNT) st->vid_fav_scroll = (uint8_t)(CC_VID_CAT_COUNT - 6u);
                g_touch_zone = 4u;
            } else if (r->action == 11u) { /* Video Favorites: batch official/all/toggle filter */
                if (r->param == 0u) cc_vid_fav_preset_official(st);
                else if (r->param == 1u) cc_vid_fav_toggle_all(st);
                else {
                    st->video_menu_preset = (st->video_menu_preset == 1u) ? 0u : 1u;
                    st->dirty = 1u;
                    cc_apply_all_plugins(st);
                }
            }
            return 1;
        }
    }
    return 1;
}

/* ---- OpenVG Rendering Primitives (Zero VFP, Color-Cached + 2D Maximal-Rectangle Coalescing!) ---- */
static void cc_add_touch(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t action, uint8_t param) {
    if (g_touch_region_cnt >= CC_MAX_TOUCH_REGIONS) return;
    CcTouchRegion *r = &g_touch_regions[g_touch_region_cnt++];
    r->x0 = (int16_t)x; r->y0 = (int16_t)y;
    r->x1 = (int16_t)(x + w); r->y1 = (int16_t)(y + h);
    r->action = action; r->param = param;
}

static inline void cc_set_vg_color(CcRgba col) {
    if (g_vg_col_valid &&
        g_vg_last_col.r == col.r && g_vg_last_col.g == col.g &&
        g_vg_last_col.b == col.b && g_vg_last_col.a == col.a) {
        return;
    }
    cc_vg_setfv_fn p_setfv = (cc_vg_setfv_fn)(uintptr_t)CC_FN_VG_SETFV;
    uint32_t rgba[4] = { col.r, col.g, col.b, col.a };
    p_setfv(CC_VG_CLEAR_COLOR, 4, rgba);
    g_vg_last_col = col;
    g_vg_col_valid = 1u;
}

static void cc_rect(int32_t sh, int32_t x, int32_t y_top, int32_t w, int32_t h, CcRgba col) {
    if (w <= 0 || h <= 0) return;
    cc_set_vg_color(col);
    cc_vg_clear_fn p_clear = (cc_vg_clear_fn)(uintptr_t)CC_FN_VG_CLEAR;
    int32_t vg_y = sh - y_top - h;
    if (vg_y < 0) { h += vg_y; vg_y = 0; }
    if (h > 0) p_clear(x, vg_y, w, h);
}

static int cc_find_cjk_glyph(uint16_t cp) {
    int lo = 0, hi = (int)CC_FONT_CJK_COUNT - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        uint16_t v = k_cc_font_cjk_cp[mid];
        if (v == cp) return mid;
        if (v < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return -1;
}

/* 2D Maximal-Rectangle Coalescing: merges both horizontal runs AND identical vertical spans!
 * Cuts per-frame vgClear GPU calls by ~3x (e.g. 6,900 -> ~2,200) with bit-identical pixels! */
static void cc_draw_bitmap_2d_rle(int32_t sh, int32_t cx, int32_t y_top,
                                  uint32_t buf[CC_FONT_CELL_H], int32_t gw) {
    cc_vg_clear_fn p_clear = (cc_vg_clear_fn)(uintptr_t)CC_FN_VG_CLEAR;
    for (int32_t r = 0; r < (int32_t)CC_FONT_CELL_H; ++r) {
        uint32_t bits = buf[r];
        while (bits) {
            /* Find leftmost set bit within [0..gw-1] */
            int32_t c = 0;
            uint32_t top_bit = 1u << ((uint32_t)gw - 1u);
            while (c < gw && !(bits & (top_bit >> (uint32_t)c))) c++;
            if (c >= gw) break;

            int32_t run = 1;
            uint32_t mask = top_bit >> (uint32_t)c;
            while (c + run < gw) {
                uint32_t nb = top_bit >> (uint32_t)(c + run);
                if (!(bits & nb)) break;
                mask |= nb;
                run++;
            }

            /* Extend vertically as many rows as share this exact horizontal run */
            int32_t h = 1;
            buf[r] &= ~mask;
            while (r + h < (int32_t)CC_FONT_CELL_H && ((buf[r + h] & mask) == mask)) {
                buf[r + h] &= ~mask;
                h++;
            }

            int32_t vg_y = sh - (y_top + r) - h;
            int32_t rh = h;
            if (vg_y < 0) { rh += vg_y; vg_y = 0; }
            if (rh > 0 && vg_y < sh) {
                p_clear(cx + c, vg_y, run, rh);
            }
            bits = buf[r];
        }
    }
}

static void cc_draw_text(int32_t sh, int32_t x, int32_t y_top, const char *utf8, CcRgba col) {
    if (!utf8) return;
    cc_set_vg_color(col);

    int32_t cx = x;
    const uint8_t *s = (const uint8_t *)utf8;
    uint32_t buf[CC_FONT_CELL_H];
    while (*s) {
        uint32_t cp = 0u;
        if (*s < 0x80u) {
            cp = *s++;
        } else if ((*s & 0xE0u) == 0xC0u && s[1]) {
            cp = ((uint32_t)(s[0] & 0x1Fu) << 6) | (uint32_t)(s[1] & 0x3Fu);
            s += 2;
        } else if ((*s & 0xF0u) == 0xE0u && s[1] && s[2]) {
            cp = ((uint32_t)(s[0] & 0x0Fu) << 12) | ((uint32_t)(s[1] & 0x3Fu) << 6) | (uint32_t)(s[2] & 0x3Fu);
            s += 3;
        } else {
            s++; continue;
        }

        if (cp >= 0x20u && cp <= 0x7Eu) {
            const uint16_t *rows = k_cc_font_ascii[cp - 0x20u];
            uint32_t any = 0u;
            for (uint32_t r = 0u; r < CC_FONT_CELL_H; ++r) {
                buf[r] = (uint32_t)rows[r];
                any |= buf[r];
            }
            if (any) cc_draw_bitmap_2d_rle(sh, cx, y_top, buf, (int32_t)CC_FONT_ASCII_W);
            cx += (int32_t)CC_FONT_ASCII_W;
        } else if (cp <= 0xFFFFu) {
            int gi = cc_find_cjk_glyph((uint16_t)cp);
            if (gi >= 0) {
                const uint32_t *rows = k_cc_font_cjk_bmp[gi];
                uint32_t any = 0u;
                for (uint32_t r = 0u; r < CC_FONT_CELL_H; ++r) {
                    buf[r] = rows[r];
                    any |= buf[r];
                }
                if (any) cc_draw_bitmap_2d_rle(sh, cx, y_top, buf, (int32_t)CC_FONT_CJK_W);
            }
            cx += (int32_t)CC_FONT_CJK_W + 1;
        }
    }
}

static void cc_fmt_u32(char *buf, uint32_t v) {
    char tmp[12];
    int n = 0;
    if (v == 0u) { buf[0] = '0'; buf[1] = '\0'; return; }
    while (v > 0u && n < 11) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    int o = 0;
    while (n > 0) buf[o++] = tmp[--n];
    buf[o] = '\0';
}

/* ---- Item Titles & Honest Value Labels ---- */
static void cc_get_item_text(const volatile CcState *st, uint8_t page, uint8_t row,
                             const char **out_label, char val_buf[36], int *out_is_on) {
    static const char *const k_off_on[2]    = { "关", "开" };
    static const char *const k_hevc[3]      = { "原厂", "265M高码", "MP4省卡" };
    static const char *const k_desq[3]      = { "关", "1.25x", "1.65x" };
    static const char *const k_hdmi[3]      = { "关", "不断流", "1080p" };
    static const char *const k_af_mode[4]   = { "原厂默认", "视频抗抽搐", "疾速抓拍", "均衡增强" };
    static const char *const k_afs_mode[4]  = { "原厂默认", "极速合焦", "大光圈精准", "极速+精准" };
    static const char *const k_damp[3]      = { "温和", "标准", "强力" };
    static const char *const k_cdnn[11]     = {
        "原厂默认", "全主体通用", "仅人物/人眼", "仅动物/宠物", "仅鸟类/打鸟",
        "全交通工具", "仅汽车/巴士", "仅摩托/单车", "仅飞机/航空", "仅火车/铁路", "远距小目标"
    };
    static const char *const k_af_trk[3]    = { "自动(开AI时)", "始终框选选主体", "框选+点触跟踪" };
    static const char *const k_vidmenu[4]   = { "仅官方原厂", "仅显示收藏", "智能全部分组", "电影精选" };
    static const char *const k_burst[4]     = { "关", "拨盘II专属H+", "全H稳健", "全H+包围" };
    static const char *const k_bafc[4]      = { "关", "AF-C 6.3张", "AF-C 6.8张", "12bit约12张" };
    static const char *const k_b6k[4]       = { "关", "普通6帧RAW", "普通12帧JPG", "普通+6K双强" };
    static const char *const k_f120[3]      = { "关", "插灯120Hz", "全时120Hz" };
    static const char *const k_nd[5]        = { "关", "ND2", "ND4", "ND8", "ND16" };
    static const char *const k_diso[3]      = { "自动", "锁低增益", "锁高增益" };
    static const char *const k_beauty[4]    = { "关", "自然", "柔肤", "精修" };
    static const char *const k_coleng[3]    = { "实时LUT", "物理胶片", "拍立得框" };
    static const char *const k_str[4]       = { "100%", "75%", "50%", "25%" };
    static const char *const k_films[8]     = { "Portra400", "Gold200", "Fuji400H", "Superia",
                                                "Cine800T", "Ektar100", "Vision3", "HP5黑白" };
    static const char *const k_frame[3]     = { "白边+日期", "4:5+阴影", "仅石英日期" };
    static const char *const k_livefmt[3]   = { "苹果+小红书", "小红书安卓", "仅苹果" };
    static const char *const k_ttl[4]       = { "关", "自适应v4.5", "单闪稳健", "原厂优化" };
    static const char *const k_mburst[3]    = { "关", "M档全速", "M+TTL复用" };
    static const char *const k_wfm[3]       = { "关", "波形图", "矢量图" };
    static const char *const k_wpos[5]      = { "右下·中", "左下·中", "右上·中", "左上·中", "右下·大" };
    static const char *const k_wop[3]       = { "75%", "50%", "100%" };
    static const char *const k_hud[3]       = { "关", "红框+计时", "完整HUD" };
    static const char *const k_asp[6]       = { "关", "2.39:1", "9:16", "双框", "16:9", "4:5" };
    static const char *const k_dof[3]       = { "关", "3色焦点图", "5色景深图" };
    static const char *const k_shut[3]      = { "关", "仅下次关机", "每次关机" };
    static const char *const k_sdpwr[4]     = { "关", "400mA", "600mA", "800mA" };
    static const char *const k_theme[3]     = { "原厂琥珀", "机内青蓝", "幽谷翠绿" };

    const char *lbl = "";
    const char *val = "关";
    int is_on = 0;

    if (page == 0u) {
        static const char *const L[14] = {
            "6K/5.9K/C4K60/不限时", "4K-A 4:3 / 3K高帧", "True 24.00p 全套",
            "Super35 4K 48p", "ALL-I 13档帧内", "10-bit 4:2:2 S&Q",
            "HEVC 码率与省卡", "变形镜头实时反挤压", "HDMI 输出与防断流",
            "24-bit 48kHz 音频", "Cinema V-Log零锐化", "全局硬件3D降噪关闭",
            "原机视频菜单显示模式", "管理视频规格收藏夹"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = k_off_on[st->video_unlock]; is_on = st->video_unlock; break;
            case 1u: val = k_off_on[st->video_3k_og];  is_on = st->video_3k_og; break;
            case 2u: val = k_off_on[st->video_true24p]; is_on = st->video_true24p; break;
            case 3u: val = k_off_on[st->video_s35_48p]; is_on = st->video_s35_48p; break;
            case 4u: val = k_off_on[st->video_alli];   is_on = st->video_alli; break;
            case 5u: val = k_off_on[st->video_sq10bit]; is_on = st->video_sq10bit; break;
            case 6u: val = k_hevc[st->video_hevc_mode]; is_on = st->video_hevc_mode > 0u; break;
            case 7u: val = k_desq[st->video_desqueeze]; is_on = st->video_desqueeze > 0u; break;
            case 8u: val = k_hdmi[st->video_hdmi_mode]; is_on = st->video_hdmi_mode > 0u; break;
            case 9u: val = k_off_on[st->video_lpcm24]; is_on = st->video_lpcm24; break;
            case 10u: val = k_off_on[st->cinema_mode]; is_on = st->cinema_mode; break;
            case 11u: val = k_off_on[st->video_3dnr_off]; is_on = st->video_3dnr_off; break;
            case 12u: val = k_vidmenu[st->video_menu_preset % 4u]; is_on = st->video_menu_preset > 0u; break;
            case 13u: {
                uint8_t fm[CC_VID_FAV_BYTES];
                for (uint32_t k = 0u; k < CC_VID_FAV_BYTES; ++k) fm[k] = st->vid_fav_mask[k];
                uint32_t fc = s5_vid_fav_count(fm);
                val_buf[0] = 'F'; val_buf[1] = 'a'; val_buf[2] = 'v'; val_buf[3] = ':';
                cc_fmt_u32(val_buf + 4, fc);
                int k = 4; while (val_buf[k]) k++;
                val_buf[k++] = '/'; val_buf[k++] = '4'; val_buf[k++] = '0'; val_buf[k++] = ' ';
                val_buf[k++] = 'S'; val_buf[k++] = 'E'; val_buf[k++] = 'T'; val_buf[k] = '\0';
                *out_label = lbl; *out_is_on = (fc > 0u); return;
            }
            default: break;
        }
    } else if (page == 1u) {
        static const char *const L[5] = {
            "AF-C连续跟焦增强风格", "视频抗抽搐阻尼力度",
            "AF-S单次对焦极速精准", "AI对焦主体识别分类",
            "画面AI框选与点触跟踪"
        };
        lbl = L[row];
        if (row == 0u)      { val = k_af_mode[st->af_enhance_mode % 4u]; is_on = st->af_enhance_mode > 0u; }
        else if (row == 1u) { val = k_damp[st->af_damping_lvl % 3u]; is_on = st->af_enhance_mode > 0u; }
        else if (row == 2u) { val = k_afs_mode[st->af_afs_mode % 4u]; is_on = st->af_afs_mode > 0u; }
        else if (row == 3u) { val = k_cdnn[st->af_cdnn_sd_en % 11u]; is_on = st->af_cdnn_sd_en > 0u; }
        else                { val = k_af_trk[st->af_touch_track_en % 3u]; is_on = st->af_touch_track_en > 0u; }
    } else if (page == 2u) {
        static const char *const L[10] = {
            "手持96MP 8帧防抖", "高像素60s+ISO扩展", "H+高速电快(保留原H)",
            "AF-C连拍与12bit电快", "普通拍照预连拍开关",
            "机内Live ND减光", "延时摄影AE 30秒", "手动双原生ISO锁定",
            "无级混合裁切变焦", "人像美肤去瑕疵"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = k_off_on[st->hhrs_mode]; is_on = st->hhrs_mode; break;
            case 1u: val = k_off_on[st->hhrs_ext_exp]; is_on = st->hhrs_ext_exp; break;
            case 2u: val = k_burst[st->burst_es_mode % 4u]; is_on = st->burst_es_mode > 0u; break;
            case 3u: val = k_bafc[st->burst_afc_mode % 4u]; is_on = st->burst_afc_mode > 0u; break;
            case 4u: val = k_b6k[st->burst_6k_boost % 4u]; is_on = st->burst_6k_boost > 0u; break;
            case 5u: val = k_nd[st->livend_mode]; is_on = st->livend_mode > 0u; break;
            case 6u: val = k_off_on[st->timelapse_ae]; is_on = st->timelapse_ae; break;
            case 7u: val = k_diso[st->dualiso_mode]; is_on = st->dualiso_mode > 0u; break;
            case 8u:
                if (st->hzoom_step == 0u) { val = "1.00x(关)"; is_on = 0; }
                else {
                    uint32_t x10 = 10u + st->hzoom_step;
                    val_buf[0] = (char)('0' + x10 / 10u);
                    val_buf[1] = '.';
                    val_buf[2] = (char)('0' + x10 % 10u);
                    val_buf[3] = '0'; val_buf[4] = 'x'; val_buf[5] = '\0';
                    *out_label = lbl; *out_is_on = 1; return;
                }
                break;
            case 9u: val = k_beauty[st->beauty_mode]; is_on = st->beauty_mode > 0u; break;
            default: break;
        }
    } else if (page == 3u) {
        static const char *const L[12] = {
            "色彩引擎无感切换", "当前LUT槽位", "SD卡自定义LUT启用",
            "LUT 混合强度", "4x4抗断层色度抖动", "双LUT串联预烘焙",
            "按照片格调自动绑定", "全格调实时LUT生效", "回放防双叠过曝",
            "Fn LUT快捷选择栏", "81波长胶片模拟配方", "复古拍立得边框样式"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = k_coleng[st->color_engine_mode]; is_on = st->color_engine_mode > 0u || st->lut_slot > 0u; break;
            case 1u:
                if (st->lut_slot == 0u) { val = "关"; is_on = 0; }
                else if (st->lut_slot == 14u) { val = "ARRI LogC3"; is_on = 1; }
                else if (st->lut_slot == 15u) { val = "ARRI K1S1"; is_on = 1; }
                else if (st->lut_slot == 16u) { val = "SD卡LUT"; is_on = 1; }
                else {
                    val_buf[0] = 'L'; val_buf[1] = 'U'; val_buf[2] = 'T'; val_buf[3] = ' ';
                    cc_fmt_u32(val_buf + 4, st->lut_slot);
                    *out_label = lbl; *out_is_on = 1; return;
                }
                break;
            case 2u: val = k_off_on[st->sd_lut_active]; is_on = st->sd_lut_active; break;
            case 3u: val = k_str[st->lut_strength_idx & 3u]; is_on = 1; break;
            case 4u: val = k_off_on[st->lut_dither_on]; is_on = st->lut_dither_on; break;
            case 5u:
                if (st->lut_dual_slot == 0u) { val = "关"; is_on = 0; }
                else {
                    val_buf[0] = '+'; val_buf[1] = 'L'; val_buf[2] = 'U'; val_buf[3] = 'T';
                    cc_fmt_u32(val_buf + 4, st->lut_dual_slot);
                    *out_label = lbl; *out_is_on = 1; return;
                }
                break;
            case 6u: val = k_off_on[st->lut_style_bind]; is_on = st->lut_style_bind; break;
            case 7u: val = k_off_on[st->lut_all_styles]; is_on = st->lut_all_styles; break;
            case 8u: val = k_off_on[st->playback_lut_fix]; is_on = st->playback_lut_fix; break;
            case 9u: val = k_off_on[st->lut_hotkey]; is_on = st->lut_hotkey; break;
            case 10u: val = k_films[st->film_stock_idx & 7u]; is_on = (st->color_engine_mode == 1u); break;
            case 11u: val = k_frame[st->polaroid_frame % 3u]; is_on = (st->color_engine_mode == 2u); break;
            default: break;
        }
    } else if (page == 4u) {
        static const char *const L[4] = {
            "实况模式(仅拍照·重启自关)", "实况照片封装格式",
            "HLG无损转10bit HEIC", "RW2机型兼容标识(S5M2)"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = st->live_photo_mode ? "实况已开" : "关"; is_on = st->live_photo_mode; break;
            case 1u: val = k_livefmt[st->live_photo_format]; is_on = st->live_photo_mode; break;
            case 2u: val = k_off_on[st->fmtfac_hsp_heic]; is_on = st->fmtfac_hsp_heic; break;
            case 3u: val = k_off_on[st->fmtfac_rw2_s5m2]; is_on = st->fmtfac_rw2_s5m2; break;
            default: break;
        }
    } else if (page == 5u) {
        static const char *const L[16] = {
            "TTL预闪降延迟(禁配HSS)", "副厂旧灯兼容模式", "120Hz高刷取景降时滞",
            "M档与TTL高速连拍", "硬件示波器(WFM/VSC)", "示波器停靠位置与尺寸",
            "示波器透明度", "电影监看HUD", "多比例安全框",
            "同步扫描抗频闪", "同步扫描+-0.1Hz微调", "Gyroflow 500Hz陀螺仪",
            "LCD独立伪色监看", "实时可视景深焦点图", "精密电量与三温面板",
            "关机自动闭合快门帘"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = k_ttl[st->ttl_mode]; is_on = st->ttl_mode > 0u; break;
            case 1u: val = k_off_on[st->ttl_compat]; is_on = st->ttl_compat; break;
            case 2u: val = k_f120[st->flash120_mode % 3u]; is_on = st->flash120_mode > 0u; break;
            case 3u: val = k_mburst[st->mburst_mode]; is_on = st->mburst_mode > 0u; break;
            case 4u: val = k_wfm[st->wfm_mode]; is_on = st->wfm_mode > 0u; break;
            case 5u: val = k_wpos[st->wfm_pos_sz % 5u]; is_on = st->wfm_mode > 0u; break;
            case 6u: val = k_wop[st->wfm_opacity_idx % 3u]; is_on = st->wfm_mode > 0u; break;
            case 7u: val = k_hud[st->cinhud_mode]; is_on = st->cinhud_mode > 0u; break;
            case 8u: val = k_asp[st->cinhud_aspect % 6u]; is_on = st->cinhud_aspect > 0u; break;
            case 9u: val = k_off_on[st->synchro_scan_en]; is_on = st->synchro_scan_en; break;
            case 10u: {
                int32_t hz10 = 600 + (int32_t)st->synchro_hz_off;
                cc_fmt_u32(val_buf, (uint32_t)(hz10 / 10));
                int k = 0; while (val_buf[k]) k++;
                val_buf[k++] = '.';
                val_buf[k++] = (char)('0' + (hz10 % 10));
                val_buf[k++] = 'H'; val_buf[k++] = 'z'; val_buf[k] = '\0';
                *out_label = lbl; *out_is_on = st->synchro_scan_en; return;
            }
            case 11u: val = k_off_on[st->gyroflow_en]; is_on = st->gyroflow_en; break;
            case 12u: val = k_off_on[st->false_color_en]; is_on = st->false_color_en; break;
            case 13u: val = k_dof[st->dofhud_mode]; is_on = st->dofhud_mode > 0u; break;
            case 14u: val = k_off_on[st->hwmon_mode]; is_on = st->hwmon_mode; break;
            case 15u: val = k_shut[st->shutoff_mode]; is_on = st->shutoff_mode > 0u; break;
            default: break;
        }
    } else if (page == 6u) {
        static const char *const L[10] = {
            "SD卡供电功耗热升级", "相册回放3.77x极速优化", "卡槽1盲探加速",
            "机内安全格式化保护", "27国全区域语言解锁", "自定义菜单壁纸(防闪烁)",
            "自定义28组WAV提示音", "一键对焦与操作音静音", "有线手机监视器(USB-C)",
            "外设GPS经纬度写入"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = k_sdpwr[st->sd_power_mode]; is_on = st->sd_power_mode > 0u; break;
            case 1u: val = k_off_on[st->sd_playback_fix]; is_on = st->sd_playback_fix; break;
            case 2u: val = k_off_on[st->sd_slot1_fast]; is_on = st->sd_slot1_fast; break;
            case 3u: val = k_off_on[st->sd_safefmt_en]; is_on = st->sd_safefmt_en; break;
            case 4u: val = k_off_on[st->lang_unlock]; is_on = st->lang_unlock; break;
            case 5u: val = k_off_on[st->menu_bg_en]; is_on = st->menu_bg_en; break;
            case 6u: val = k_off_on[st->custom_sfx_en]; is_on = st->custom_sfx_en; break;
            case 7u: val = k_off_on[st->beep_muted]; is_on = st->beep_muted; break;
            case 8u: val = k_off_on[st->usb_flow_monitor]; is_on = st->usb_flow_monitor; break;
            case 9u: val = k_off_on[st->gps_inject_en]; is_on = st->gps_inject_en; break;
            default: break;
        }
    } else {
        static const char *const P[13] = {
            "插件: S5_VID.S5P 视频音频",
            "插件: S5_AF.S5P 对焦增强",
            "插件: S5_PHOTO.S5P 摄影计算",
            "插件: S5_COLOR.S5P 色彩胶片",
            "插件: S5_LIVE.S5P 实况工坊",
            "插件: S5_FLASH.S5P 闪光优化",
            "插件: S5_MON.S5P 监看与合幕",
            "插件: S5_SYS.S5P 存储与互联",
            "控制中心主题配色",
            "保存并导出配置到SD卡",
            "从SD卡重新载入配置",
            "一键恢复全部原厂状态",
            "机身档案(快门/开机/颗粒)"
        };
        lbl = P[row];
        if (row < 8u) {
            const volatile S5PluginLiveInfo *pi = &pmgr_status_table()->slots[row];
            if (!((st->plugin_enable_mask >> row) & 1u)) { val = "已禁用"; is_on = 0; }
            else if (!pi->loaded) { val = (pi->state_code == S5_PSTAT_LOAD_ERROR) ? "校验失败" : "未找到文件"; is_on = 0; }
            else if (pi->state_code == S5_PSTAT_ACTIVE) { val = "已生效"; is_on = 1; }
            else if (pi->state_code == S5_PSTAT_WAITING) { val = "待触发"; is_on = 1; }
            else if (pi->state_code == S5_PSTAT_CONFLICT_PAUSE) { val = "互斥暂停"; is_on = 0; }
            else { val = "待命(全关)"; is_on = 1; }
        } else if (row == 8u) { val = k_theme[st->theme % 3u]; is_on = 1; }
        else if (row == 9u) { val = "写入S5_CC.CFG"; is_on = st->dirty; }
        else if (row == 10u) { val = "读取SD配置"; is_on = 0; }
        else if (row == 11u) { val = "点击确认"; is_on = 0; }
        else {
            /* Official read-only CAMERA INFO telemetry: SHTCNT @ 0x062BF004 + DRAM @ 0x062A8002 */
            uint32_t sht = *(const volatile uint32_t *)(uintptr_t)0x062BF004u;
            uint16_t drm = *(const volatile uint16_t *)(uintptr_t)0x062A8002u;
            val_buf[0] = 'S'; val_buf[1] = ':';
            cc_fmt_u32(val_buf + 2, sht);
            int k = 2; while (val_buf[k] && k < 24) k++;
            val_buf[k++] = ' ';
            if (drm == 1u) { val_buf[k++] = 'S'; val_buf[k++] = 'A'; val_buf[k++] = 'M'; }
            else if (drm == 0xFFu) { val_buf[k++] = 'M'; val_buf[k++] = 'I'; val_buf[k++] = 'C'; }
            else { val_buf[k++] = 'D'; val_buf[k++] = 'R'; val_buf[k++] = 'M'; }
            val_buf[k] = '\0';
            *out_label = lbl; *out_is_on = 1; return;
        }
    }

    int i = 0;
    while (val[i] && i < 35) { val_buf[i] = val[i]; i++; }
    val_buf[i] = '\0';
    *out_label = lbl;
    *out_is_on = is_on;
}

/* ---- LiveView HUD Overlay (Live Photo Badge + AI Boxes + Cinema Guides + hwmon + DoF Map) ---- */
static void cc_render_live_hud(volatile CcState *st, int32_t sw, int32_t sh) {
    /* Hide LiveView HUD during playback */
    if (*(const volatile uint8_t *)(uintptr_t)CC_VA_VA_MODE == 2u)
        return;

    /* On Rear LCD (0x08C98790 != 1), visible frame is top-left 960x640 inside 1024x768 surface;
     * on EVF (0x08C98790 == 1), visible frame spans the full 1024x768 surface! */
    int32_t vw = cc_is_evf_active() ? sw : ((sw > 960) ? 960 : sw);
    int32_t vh = cc_is_evf_active() ? sh : ((sh > 640) ? 640 : sh);
    g_ui_pad_x = 0; g_ui_pad_y = 0; g_ui_fw = vw; g_ui_fh = vh;

    CcRgba accent = cc_accent_color(st->theme);

    /* 1. Clear, unobtrusive "实况模式" badge when Live Photo Mode is active */
    int32_t right_badge_y = 18;
    if (st->live_photo_mode) {
        int32_t bw = 136, bh = 38;
        int32_t bx = vw - bw - 22;
        cc_rect(sh, bx, right_badge_y, bw, bh, COL_HUD_BG);
        cc_rect(sh, bx, right_badge_y, 5, bh, COL_AMBER);
        cc_draw_text(sh, bx + 16, right_badge_y + 7, "实况模式", COL_AMBER);
        right_badge_y += 44;
    }

    /* 1b. Still-Photo H+ (Dial II) & Pre-Burst LiveView Badges (hidden in Video mode!) */
    if (((*(const volatile uint32_t *)(uintptr_t)0x0B397588u) & 4u) == 0u) {
        uint8_t drv_dial = *(const volatile uint8_t *)(uintptr_t)0x08CC84E1u;
        uint8_t b2_spd   = *(const volatile uint8_t *)(uintptr_t)0x08CC57CBu;
        if (st->burst_es_mode == 1u && drv_dial == 0x0Bu && b2_spd == 1u) {
            int32_t bw = 112, bh = 36;
            int32_t bx = vw - bw - 22;
            cc_rect(sh, bx, right_badge_y, bw, bh, COL_HUD_BG);
            cc_rect(sh, bx, right_badge_y, 5, bh, COL_CYAN);
            cc_draw_text(sh, bx + 14, right_badge_y + 6, "H+ 12b", COL_CYAN);
            right_badge_y += 42;
        }
        if (st->burst_6k_boost > 0u) {
            uint32_t sh_s = *(const volatile uint32_t *)(uintptr_t)CC_VA_SHUTTER_STATE;
            int armed = ((sh_s & 0x100u) != 0u && (sh_s & 0x200u) == 0u);
            int32_t bw = 112, bh = 36;
            int32_t bx = vw - bw - 22;
            CcRgba pcol = armed ? COL_GREEN : COL_AMBER;
            cc_rect(sh, bx, right_badge_y, bw, bh, COL_HUD_BG);
            cc_rect(sh, bx, right_badge_y, 5, bh, pcol);
            cc_draw_text(sh, bx + 14, right_badge_y + 6, armed ? "PRE*" : "PRE", pcol);
            right_badge_y += 42;
        }
    }

    /* 1c. Active AI Subject Category Badge + Real-Time Photo/Video Subject Boxes & Touch-Track Overlay! */
    g_af_cancel_x0 = g_af_cancel_x1 = g_af_cancel_y0 = g_af_cancel_y1 = 0;
    if (st->af_cdnn_sd_en > 0u && st->af_cdnn_sd_en < 11u) {
        static const char *const k_ai_hud[11] = {
            "", "AI:全主体", "AI:仅人眼", "AI:仅动物", "AI:仅鸟类",
            "AI:交通", "AI:汽车", "AI:摩托", "AI:飞机", "AI:火车", "AI:小目标"
        };
        int32_t bw = 136, bh = 36;
        int32_t bx = vw - bw - 22;
        cc_rect(sh, bx, right_badge_y, bw, bh, COL_HUD_BG);
        cc_rect(sh, bx, right_badge_y, 5, bh, COL_GREEN);
        cc_draw_text(sh, bx + 14, right_badge_y + 6, k_ai_hud[st->af_cdnn_sd_en], COL_GREEN);
        right_badge_y += 42;
    }

    if (st->af_cdnn_sd_en > 0u || st->af_touch_track_en > 0u) {
        const volatile S5AfLiveBus *bus = (const volatile S5AfLiveBus *)(uintptr_t)S5_AF_LIVE_BUS_ADDR;
        if (bus->magic == S5_AF_LIVE_MAGIC) {
            uint32_t bseq = bus->seq;
            if (bseq != g_af_seen_seq) {
                g_af_seen_seq = bseq;
                g_af_stale_ticks = 0u;
            } else if (g_af_stale_ticks < 250u) {
                g_af_stale_ticks++;
            }

            if (g_af_stale_ticks <= 24u && bus->box_cnt > 0u) {
                uint16_t iw = (bus->img_w >= 128u && bus->img_w <= 1920u) ? bus->img_w : 384u;
                uint16_t ih = (bus->img_h >= 96u  && bus->img_h <= 1280u) ? bus->img_h : 256u;
                uint8_t n = (bus->box_cnt <= S5_AF_MAX_BOXES) ? bus->box_cnt : S5_AF_MAX_BOXES;
                uint8_t pack = bus->pack_idx;

                for (uint8_t i = 0u; i < n; ++i) {
                    int32_t x1 = ((int32_t)bus->boxes[i].x1 * vw) / (int32_t)iw;
                    int32_t y1 = ((int32_t)bus->boxes[i].y1 * vh) / (int32_t)ih;
                    int32_t x2 = ((int32_t)bus->boxes[i].x2 * vw) / (int32_t)iw;
                    int32_t y2 = ((int32_t)bus->boxes[i].y2 * vh) / (int32_t)ih;
                    if (x1 < 2) x1 = 2;
                    if (y1 < 2) y1 = 2;
                    if (x2 > vw - 3) x2 = vw - 3;
                    if (y2 > vh - 3) y2 = vh - 3;
                    int32_t bw = x2 - x1, bh = y2 - y1;
                    if (bw < 12 || bh < 12) continue;

                    uint8_t flg = bus->boxes[i].flags;
                    uint8_t cid = bus->boxes[i].class_id;
                    int is_act  = (flg & S5_AF_BFLAG_ACTIVE) != 0u;
                    int is_usr  = (flg & S5_AF_BFLAG_USERSEL) != 0u;
                    int32_t th  = is_act ? 4 : 2;
                    int32_t arm = (bw < bh ? bw : bh) >> 2;
                    if (arm < 10) arm = 10;
                    if (arm > 28) arm = 28;
                    CcRgba bcol = is_act
                        ? ((cid == 7u) ? COL_CYAN : (is_usr ? COL_GREEN : COL_AMBER))
                        : COL_TEXT;

                    /* Crisp 4-corner L-brackets (works identically in Photo & Video, LCD & EVF) */
                    cc_rect(sh, x1,        y1,        arm, th, bcol);
                    cc_rect(sh, x1,        y1,        th,  arm, bcol);
                    cc_rect(sh, x2 - arm,  y1,        arm, th, bcol);
                    cc_rect(sh, x2 - th,   y1,        th,  arm, bcol);
                    cc_rect(sh, x1,        y2 - th,   arm, th, bcol);
                    cc_rect(sh, x1,        y2 - arm,  th,  arm, bcol);
                    cc_rect(sh, x2 - arm,  y2 - th,   arm, th, bcol);
                    cc_rect(sh, x2 - th,   y2 - arm,  th,  arm, bcol);

                    if (is_act) {
                        const char *tag = "主体";
                        if (cid == 7u) tag = (flg & S5_AF_BFLAG_COAST) ? "追焦..." : "点触追焦";
                        else if (cid == 1u) tag = "人物";
                        else if (cid == 2u) tag = "人眼";
                        else if (pack == 3u) {
                            if (cid == 3u) tag = "汽车";
                            else if (cid == 4u) tag = "摩托";
                            else if (cid == 5u) tag = "飞机";
                            else if (cid == 6u) tag = "火车";
                        } else if (pack == 4u) {
                            if (cid == 3u) tag = "动物";
                            else if (cid == 4u) tag = "猫狗头";
                            else if (cid == 5u) tag = "鸟类";
                            else if (cid == 6u) tag = "鸟眼";
                        } else {
                            if (cid == 3u) tag = "动物";
                            else if (cid == 4u) tag = "头眼";
                            else if (cid == 5u) tag = "交通";
                            else if (cid == 6u) tag = "机车";
                        }
                        int32_t ty_lbl = (y1 >= 30) ? (y1 - 28) : (y1 + 6);
                        int32_t tw_lbl = (cid == 7u) ? 108 : 68;
                        int32_t tx_lbl = (x1 + tw_lbl > vw - 8) ? (vw - tw_lbl - 8) : x1;
                        cc_rect(sh, tx_lbl, ty_lbl, tw_lbl, 26, COL_HUD_BG);
                        cc_rect(sh, tx_lbl, ty_lbl, 4, 26, bcol);
                        cc_draw_text(sh, tx_lbl + 8, ty_lbl + 2, tag, bcol);
                    }
                }

                /* Clickable [取消锁焦] pill when user tapped a subject or arbitrary Tap-to-Track is locked */
                if (bus->mode_state >= 2u) {
                    int32_t bw = 136, bh = 36;
                    int32_t bx = vw - bw - 22;
                    CcRgba ccol = (bus->mode_state == 3u) ? COL_CYAN : COL_AMBER;
                    cc_rect(sh, bx, right_badge_y, bw, bh, COL_HUD_BG);
                    cc_rect(sh, bx, right_badge_y, 5, bh, ccol);
                    cc_draw_text(sh, bx + 14, right_badge_y + 6,
                                 (bus->mode_state == 3u) ? "取消追焦" : "解除锁选", ccol);
                    g_af_cancel_x0 = (int16_t)bx;
                    g_af_cancel_y0 = (int16_t)right_badge_y;
                    g_af_cancel_x1 = (int16_t)(bx + bw);
                    g_af_cancel_y1 = (int16_t)(right_badge_y + bh);
                    right_badge_y += 42;
                }
            }
        }
    }

    /* 2. Query S5_MON.S5P for real battery %, 3-point temp, synchro Hz, DoF map */
    if (st->cinhud_mode || st->cinhud_aspect || st->hwmon_mode || st->synchro_scan_en || st->dofhud_mode) {
        g_hud_snap.subcmd = 1u;
        (void)pmgr_call_custom(S5_PID_MONITOR, &g_hud_snap);
    }

    /* 3. All 5 Aspect Frame Guides (aligned to exact visible LCD 960x640 or EVF 1024x768) */
    if (st->cinhud_aspect > 0u) {
        int a = st->cinhud_aspect;
        if (a == 1 || a == 3) { /* 2.39:1 */
            int32_t gh = (vw * 100) / 239;
            int32_t gy = (vh - gh) / 2;
            if (gy > 4) {
                cc_rect(sh, 0, gy, vw, 2, COL_TEXT);
                cc_rect(sh, 0, vh - gy - 2, vw, 2, COL_TEXT);
            }
        }
        if (a == 2 || a == 3) { /* 9:16 vertical */
            int32_t gw = (vh * 9) / 16;
            int32_t gx = (vw - gw) / 2;
            if (gx > 4) {
                cc_rect(sh, gx, 0, 2, vh, accent);
                cc_rect(sh, vw - gx - 2, 0, 2, vh, accent);
            }
        }
        if (a == 4) { /* 16:9 */
            int32_t gh = (vw * 9) / 16;
            int32_t gy = (vh - gh) / 2;
            if (gy > 2) {
                cc_rect(sh, 0, gy, vw, 2, COL_CYAN);
                cc_rect(sh, 0, vh - gy - 2, vw, 2, COL_CYAN);
            }
        }
        if (a == 5) { /* 4:5 portrait */
            int32_t gw = (vh * 4) / 5;
            int32_t gx = (vw - gw) / 2;
            if (gx > 4) {
                cc_rect(sh, gx, 0, 2, vh, COL_GREEN);
                cc_rect(sh, vw - gx - 2, 0, 2, vh, COL_GREEN);
            }
        }
    }

    /* 4. Cinema REC Tally Border & Timer */
    if (st->cinhud_mode > 0u && g_hud_snap.rec_active) {
        cc_rect(sh, 0, 0, vw, 6, COL_RED);
        cc_rect(sh, 0, vh - 6, vw, 6, COL_RED);
        cc_rect(sh, 0, 0, 6, vh, COL_RED);
        cc_rect(sh, vw - 6, 0, 6, vh, COL_RED);
    }

    /* 5. Visual Focus Map (dofhud 24x15 color bands) */
    if (st->dofhud_mode > 0u) {
        int32_t cw = vw / 24, ch = vh / 15;
        for (int32_t r = 1; r < 14; ++r) {
            for (int32_t c = 1; c < 23; ++c) {
                uint8_t cls = g_hud_snap.dof_grid[r * 24 + c];
                if (cls == 0u) continue;
                CcRgba col = (cls == 2u) ? COL_GRN_DOF : ((cls == 1u) ? COL_RED_DOF : COL_BLUE_DOF);
                cc_rect(sh, c * cw, r * ch, cw - 2, 4, col);
            }
        }
    }

    /* 6. Precision Battery % + 3-Temp Health Bar (hwmon) + Synchro Scan Hz Badge */
    if (st->hwmon_mode || st->cinhud_mode >= 2u || st->synchro_scan_en) {
        int32_t bx = 20, by = 18;
        cc_rect(sh, bx, by, 440, 38, COL_HUD_BG);
        char line[64];
        int p = 0;
        /* Format: "B:82% 7.9V C:34C B1:32C" */
        line[p++] = 'B'; line[p++] = ':';
        cc_fmt_u32(line + p, g_hud_snap.batt_pct); while (line[p]) p++;
        line[p++] = '%'; line[p++] = ' ';
        line[p++] = 'C'; line[p++] = ':';
        cc_fmt_u32(line + p, (uint32_t)(g_hud_snap.cmos_c10 / 10)); while (line[p]) p++;
        line[p++] = 'C'; line[p++] = ' ';
        line[p++] = 'M'; line[p++] = ':';
        cc_fmt_u32(line + p, (uint32_t)(g_hud_snap.body1_c10 / 10)); while (line[p]) p++;
        line[p++] = 'C';
        if (st->synchro_scan_en) {
            line[p++] = ' '; line[p++] = 'S'; line[p++] = ':';
            cc_fmt_u32(line + p, g_hud_snap.synchro_hz_x10 / 10u); while (line[p]) p++;
            line[p++] = '.';
            line[p++] = (char)('0' + (g_hud_snap.synchro_hz_x10 % 10u));
            line[p++] = 'H'; line[p++] = 'z';
        }
        line[p] = '\0';
        cc_draw_text(sh, bx + 12, by + 7, line, COL_TEXT);
    }
}

/* Helper: check if a category page currently has any enabled feature (drives sidebar active dot) */
static int cc_page_has_active(const volatile CcState *st, uint8_t p) {
    if (p == 0u) return (st->video_unlock || st->video_3k_og || st->video_true24p || st->video_s35_48p ||
                         st->video_alli || st->video_sq10bit || st->video_hevc_mode || st->video_desqueeze ||
                         st->video_hdmi_mode || st->video_lpcm24 || st->cinema_mode || st->video_3dnr_off ||
                         st->video_menu_preset);
    if (p == 1u) return (st->af_enhance_mode || st->af_afs_mode || st->af_cdnn_sd_en || st->af_touch_track_en);
    if (p == 2u) return (st->hhrs_mode || st->hhrs_ext_exp || st->burst_es_mode || st->burst_afc_mode ||
                         st->burst_6k_boost || st->livend_mode || st->timelapse_ae || st->dualiso_mode ||
                         st->hzoom_step || st->beauty_mode);
    if (p == 3u) return (st->lut_slot || st->sd_lut_active || st->color_engine_mode || st->lut_hotkey ||
                         st->playback_lut_fix || st->lut_dither_on);
    if (p == 4u) return (st->live_photo_mode || st->fmtfac_hsp_heic || st->fmtfac_rw2_s5m2);
    if (p == 5u) return (st->ttl_mode || st->flash120_mode || st->mburst_mode || st->wfm_mode ||
                         st->cinhud_mode || st->cinhud_aspect || st->synchro_scan_en || st->gyroflow_en ||
                         st->false_color_en || st->dofhud_mode || st->hwmon_mode || st->shutoff_mode);
    if (p == 6u) return (st->sd_power_mode || st->sd_playback_fix || st->sd_slot1_fast || st->sd_safefmt_en ||
                         st->lang_unlock || st->menu_bg_en || st->custom_sfx_en || st->beep_muted ||
                         st->usb_flow_monitor || st->gps_inject_en);
    return (st->active_hooks_cnt > 0u);
}

/* Minimalist LumiPrism geometric optical "L" prism emblem (zero-VFP vgClear rects) */
static void cc_draw_lumiprism_badge(int32_t sh, int32_t x, int32_t y, CcRgba accent) {
    cc_rect(sh, x, y, 32, 32, COL_ROW_SEL);
    cc_rect(sh, x, y, 32, 2, COL_BORDER);
    cc_rect(sh, x, y + 30, 32, 2, COL_BORDER);
    cc_rect(sh, x + 7, y + 6, 6, 20, COL_TEXT);      /* White vertical prism arm */
    cc_rect(sh, x + 7, y + 20, 18, 6, accent);       /* Amber/accent horizontal prism base */
    cc_rect(sh, x + 21, y + 6, 5, 5, COL_RED);       /* L-Mount crimson alignment dot */
}

/* Dedicated Video Format Favorites & Visibility Manager Sub-Screen (CC_VIS_VID_FAV) */
static void cc_render_vid_fav(volatile CcState *st, int32_t sw, int32_t sh) {
    g_touch_region_cnt = 0u;
    CcRgba accent = cc_accent_color(st->theme);
    cc_rect(sh, 0, 0, sw, sh, COL_BG);

    int32_t pad_x = 0, pad_y = 0, fw = 960, fh = 640;
    cc_calc_viewport(sw, sh, &pad_x, &pad_y, &fw, &fh);

    /* Header bar */
    cc_rect(sh, pad_x, pad_y, fw, 54, COL_SIDEBAR);
    cc_rect(sh, pad_x, pad_y + 53, fw, 2, accent);
    cc_draw_lumiprism_badge(sh, pad_x + 14, pad_y + 11, accent);
    cc_draw_text(sh, pad_x + 56, pad_y + 15, "LumiPrism 视频规格收藏夹", accent);

    uint8_t fm[CC_VID_FAV_BYTES];
    for (uint32_t i = 0u; i < CC_VID_FAV_BYTES; ++i) fm[i] = st->vid_fav_mask[i];
    uint32_t fav_cnt = s5_vid_fav_count(fm);

    /* Quick action buttons top-right: [仅官方] [仅收藏:开/关] [完成] */
    cc_rect(sh, pad_x + fw - 350, pad_y + 9, 96, 36, COL_PILL_BG);
    cc_draw_text(sh, pad_x + fw - 338, pad_y + 15, "仅官方", COL_TEXT);
    cc_add_touch(pad_x + fw - 350, pad_y + 9, 96, 36, 11u, 0u);

    cc_rect(sh, pad_x + fw - 246, pad_y + 9, 142, 36, (st->video_menu_preset == 1u) ? COL_GREEN : COL_PILL_BG);
    cc_draw_text(sh, pad_x + fw - 234, pad_y + 15,
                 (st->video_menu_preset == 1u) ? "仅收藏:开" : "仅收藏:关",
                 (st->video_menu_preset == 1u) ? COL_DARK_TXT : COL_TEXT);
    cc_add_touch(pad_x + fw - 246, pad_y + 9, 142, 36, 11u, 2u);

    cc_rect(sh, pad_x + fw - 96, pad_y + 9, 82, 36, COL_ROW_SEL);
    cc_draw_text(sh, pad_x + fw - 80, pad_y + 15, "完成", COL_TEXT);
    cc_add_touch(pad_x + fw - 96, pad_y + 9, 82, 36, 7u, 0u);

    /* 6 Resolution Group Filter Tabs */
    static const char *const k_grp_names[6] = { "6K", "5.9K", "4K-A", "C4K", "4K", "FHD" };
    int32_t gy = pad_y + 60;
    int32_t gw = (fw - 28) / 6;
    uint8_t cur_g = k_s5_vid_catalog[st->vid_fav_cursor % CC_VID_CAT_COUNT].group;
    for (uint8_t g = 0u; g < 6u; ++g) {
        int32_t gx = pad_x + 14 + (int32_t)g * gw;
        int gsel = (g == cur_g);
        cc_rect(sh, gx, gy, gw - 6, 36, gsel ? accent : COL_CARD);
        cc_draw_text(sh, gx + 20, gy + 6, k_grp_names[g], gsel ? COL_DARK_TXT : COL_TEXT);
        cc_add_touch(gx, gy, gw - 6, 36, 10u, g);
    }

    /* 6 Visible Video Format Rows (zero-latency instant render, no slide animation) */
    st->anim_phase = 0u;
    if (st->vid_fav_cursor >= CC_VID_CAT_COUNT) st->vid_fav_cursor = 0u;
    if (st->vid_fav_scroll > st->vid_fav_cursor) st->vid_fav_scroll = st->vid_fav_cursor;
    if (st->vid_fav_cursor >= st->vid_fav_scroll + 6u) st->vid_fav_scroll = (uint8_t)(st->vid_fav_cursor - 5u);

    int32_t list_y = pad_y + 104;
    int32_t list_h = fh - 104 - 78;
    int32_t row_h  = list_h / 6;
    int32_t rx = pad_x + 16;
    int32_t rw = fw - 44;

    for (uint8_t slot = 0u; slot < 6u; ++slot) {
        uint8_t idx = (uint8_t)(st->vid_fav_scroll + slot);
        if (idx >= CC_VID_CAT_COUNT) break;
        const S5VidCatalogEntry *e = &k_s5_vid_catalog[idx];
        int is_sel = (idx == st->vid_fav_cursor);
        int is_fav = (int)s5_vid_fav_get(fm, idx);
        int32_t ry = list_y + (int32_t)slot * row_h;

        cc_rect(sh, rx, ry, rw, row_h - 6, is_sel ? COL_ROW_SEL : COL_CARD);
        if (is_sel) {
            cc_rect(sh, rx, ry, 5, row_h - 6, accent);
            cc_rect(sh, rx, ry, rw, 2, accent);
            cc_rect(sh, rx, ry + row_h - 8, rw, 2, accent);
        }

        /* Group tag pill */
        cc_rect(sh, rx + 14, ry + 10, 72, row_h - 26, COL_PILL_BG);
        cc_draw_text(sh, rx + 22, ry + (row_h - 6 - (int32_t)CC_FONT_CELL_H) / 2, k_grp_names[e->group % 6u], COL_CYAN);

        /* Format title */
        cc_draw_text(sh, rx + 98, ry + (row_h - 6 - (int32_t)CC_FONT_CELL_H) / 2, e->label, COL_TEXT);

        /* Favorite / Hide status pill */
        int32_t pw = 148, px = rx + rw - pw - 12;
        int32_t py = ry + 8, ph = row_h - 22;
        cc_rect(sh, px, py, pw, ph, is_fav ? accent : COL_PILL_BG);
        cc_draw_text(sh, px + 18, py + (ph - (int32_t)CC_FONT_CELL_H) / 2,
                     is_fav ? "已收藏显示" : "隐藏", is_fav ? COL_DARK_TXT : COL_MUTED);
        cc_add_touch(rx, ry, rw, row_h - 6, 9u, idx);
    }

    /* Vertical scrollbar indicator */
    int32_t sb_x = pad_x + fw - 16;
    cc_rect(sh, sb_x, list_y, 6, list_h - 6, COL_CARD);
    int32_t th_h = (list_h * 6) / (int32_t)CC_VID_CAT_COUNT;
    if (th_h < 28) th_h = 28;
    int32_t th_y = list_y + ((list_h - 6 - th_h) * (int32_t)st->vid_fav_scroll) / ((int32_t)CC_VID_CAT_COUNT - 6);
    cc_rect(sh, sb_x, th_y, 6, th_h, accent);

    /* Dual-tier Footer: Highlighted Spec Detail + Full Key Legend */
    int32_t foot_y = pad_y + fh - 74;
    cc_rect(sh, pad_x, foot_y, fw, 74, COL_SIDEBAR);
    cc_rect(sh, pad_x, foot_y, fw, 2, COL_BORDER);

    const S5VidCatalogEntry *cur_e = &k_s5_vid_catalog[st->vid_fav_cursor % CC_VID_CAT_COUNT];
    cc_draw_text(sh, pad_x + 18, foot_y + 8, cur_e->detail, accent);

    char cbuf[20];
    cbuf[0] = 'F'; cbuf[1] = ':';
    cc_fmt_u32(cbuf + 2, fav_cnt);
    int k = 2; while (cbuf[k]) k++;
    cbuf[k++] = '/'; cbuf[k++] = '4'; cbuf[k++] = '0'; cbuf[k] = '\0';
    cc_draw_text(sh, pad_x + fw - 120, foot_y + 8, cbuf, COL_GREEN);

    cc_rect(sh, pad_x, foot_y + 38, fw, 36, COL_BG);
    cc_draw_text(sh, pad_x + 14, foot_y + 44, "后转轮/上下:选规格 SET:收藏/隐藏 前后拨盘/左右:切组 DISP:仅收藏 返回:完成", COL_MUTED);
}

/* ---- Main Full-Surface Adaptive LumiPrism Control Center Renderer ---- */
static void cc_render_menu(volatile CcState *st, int32_t sw, int32_t sh) {
    if (st->visible == CC_VIS_VID_FAV) {
        cc_render_vid_fav(st, sw, sh);
        return;
    }

    g_touch_region_cnt = 0u;
    CcRgba accent = cc_accent_color(st->theme);

    /* STEP 1: Always fill 100% of physical surface (sw x sh) with opaque dark backdrop (zero EVF leak-through!) */
    cc_rect(sh, 0, 0, sw, sh, COL_BG);

    /* STEP 2: Rear LCD displays top-left 960x640 (pad=0,0); EVF displays full 1024x768 (centered 32,64) */
    int32_t pad_x = 0, pad_y = 0, fw = 960, fh = 640;
    cc_calc_viewport(sw, sh, &pad_x, &pad_y, &fw, &fh);

    /* Top Header Bar (height 56px) with LumiPrism Emblem + DISP Help + Exit */
    cc_rect(sh, pad_x, pad_y, fw, 56, COL_SIDEBAR);
    cc_rect(sh, pad_x, pad_y + 54, fw, 2, accent);
    cc_draw_lumiprism_badge(sh, pad_x + 16, pad_y + 12, accent);
    cc_draw_text(sh, pad_x + 58, pad_y + 16, "LumiPrism 光棱 v1.1.0", accent);

    /* Base Identity badge */
    const volatile S5BaseIdentity *bid = (const volatile S5BaseIdentity *)(uintptr_t)S5_BASE_ID_LIVE_ADDR;
    const char *base_lbl = (bid->magic == S5_BASE_ID_MAGIC && bid->variant == S5_BASE_VARIANT_PERMANENT_ECDSA)
                           ? "免绕过底座" : "安全底座";
    cc_draw_text(sh, pad_x + fw - 380, pad_y + 16, base_lbl, COL_MUTED);

    /* Touch [DISP详情] button */
    cc_rect(sh, pad_x + fw - 224, pad_y + 9, 128, 38, COL_PILL_BG);
    cc_rect(sh, pad_x + fw - 224, pad_y + 9, 4, 38, COL_CYAN);
    cc_draw_text(sh, pad_x + fw - 210, pad_y + 16, "DISP详情", COL_CYAN);
    cc_add_touch(pad_x + fw - 224, pad_y + 9, 128, 38, 8u, 0u);

    /* Close touch button [退出] top-right */
    cc_rect(sh, pad_x + fw - 88, pad_y + 9, 72, 38, COL_ROW_SEL);
    cc_draw_text(sh, pad_x + fw - 74, pad_y + 16, "退出", COL_TEXT);
    cc_add_touch(pad_x + fw - 88, pad_y + 9, 72, 38, 5u, 0u);

    /* Left Category Sidebar (width 186px, 8 generous tabs + live active green indicator dot) */
    int32_t side_w = 186;
    int32_t body_y = pad_y + 58;
    int32_t body_h = fh - 58 - 72; /* Reserve 72px dual-tier status & key-legend footer */
    cc_rect(sh, pad_x, body_y, side_w, body_h, COL_SIDEBAR);
    cc_rect(sh, pad_x + side_w, body_y, 2, body_h, COL_BORDER);

    int32_t tab_h = body_h / (int32_t)CC_PAGE_COUNT;
    for (uint8_t p = 0u; p < CC_PAGE_COUNT; ++p) {
        int32_t ty = body_y + (int32_t)p * tab_h;
        int sel = (st->page == p);
        int has_on = cc_page_has_active(st, p);
        if (sel) {
            cc_rect(sh, pad_x, ty + 2, side_w, tab_h - 4, COL_ROW_SEL);
            cc_rect(sh, pad_x, ty + 2, 6, tab_h - 4, accent);
        }
        cc_draw_text(sh, pad_x + 20, ty + (tab_h - (int32_t)CC_FONT_CELL_H) / 2,
                     k_page_tabs[p], sel ? accent : COL_TEXT);
        if (has_on) {
            cc_rect(sh, pad_x + side_w - 20, ty + (tab_h - 10) / 2, 10, 10, COL_GREEN);
        }
        cc_add_touch(pad_x, ty, side_w, tab_h, 1u, p);
    }

    /* Zero-latency instant content panel (no slide animation) */
    st->anim_phase = 0u;

    /* Right Content Panel (6 spacious rows + vertical scrollbar indicator) */
    int32_t rx = pad_x + side_w + 16;
    int32_t rw = fw - side_w - 42;
    uint8_t total_rows = k_page_rows[st->page];
    if (st->cursor >= total_rows) st->cursor = 0u;
    if (st->scroll_top > st->cursor) st->scroll_top = st->cursor;
    if (st->cursor >= st->scroll_top + 6u) st->scroll_top = (uint8_t)(st->cursor - 5u);

    int32_t row_h = (body_h - 12) / 6;
    for (uint8_t slot = 0u; slot < 6u; ++slot) {
        uint8_t ridx = (uint8_t)(st->scroll_top + slot);
        if (ridx >= total_rows) break;
        int32_t ry = body_y + 8 + (int32_t)slot * row_h;
        int is_sel = (ridx == st->cursor);

        cc_rect(sh, rx, ry, rw, row_h - 8, is_sel ? COL_ROW_SEL : COL_CARD);
        if (is_sel) {
            cc_rect(sh, rx, ry, 5, row_h - 8, accent);
            cc_rect(sh, rx, ry, rw, 2, accent);
            cc_rect(sh, rx, ry + row_h - 10, rw, 2, accent);
        } else {
            cc_rect(sh, rx, ry + row_h - 9, rw, 1, COL_BORDER);
        }

        const char *lbl = "";
        char val_buf[36];
        int is_on = 0;
        cc_get_item_text(st, st->page, ridx, &lbl, val_buf, &is_on);

        /* Status indicator dot */
        cc_rect(sh, rx + 16, ry + (row_h - 8 - 12) / 2, 12, 12, is_on ? COL_GREEN : COL_BORDER);
        /* Row title */
        cc_draw_text(sh, rx + 38, ry + (row_h - 8 - (int32_t)CC_FONT_CELL_H) / 2, lbl, COL_TEXT);

        /* Right-side touch controls: widened 52px [<] [Value Pill (slideable)] [>] */
        int32_t btn_w = 52, pill_w = 172;
        int32_t btn_r_x = rx + rw - btn_w - 8;
        int32_t pill_x  = btn_r_x - pill_w - 6;
        int32_t btn_l_x = pill_x - btn_w - 6;
        int32_t cy = ry + 6;
        int32_t ch = row_h - 20;

        cc_rect(sh, btn_l_x, cy, btn_w, ch, COL_PILL_BG);
        cc_draw_text(sh, btn_l_x + 19, cy + (ch - (int32_t)CC_FONT_CELL_H) / 2, "<", COL_TEXT);
        cc_add_touch(btn_l_x, ry, btn_w, row_h - 8, 3u, ridx);

        cc_rect(sh, pill_x, cy, pill_w, ch, is_on ? accent : COL_PILL_BG);
        cc_draw_text(sh, pill_x + 10, cy + (ch - (int32_t)CC_FONT_CELL_H) / 2,
                     val_buf, is_on ? COL_DARK_TXT : COL_MUTED);
        cc_add_touch(rx, ry, btn_l_x - rx, row_h - 8, 12u, ridx);
        cc_add_touch(pill_x, ry, pill_w, row_h - 8, 2u, ridx);

        cc_rect(sh, btn_r_x, cy, btn_w, ch, COL_PILL_BG);
        cc_draw_text(sh, btn_r_x + 19, cy + (ch - (int32_t)CC_FONT_CELL_H) / 2, ">", COL_TEXT);
        cc_add_touch(btn_r_x, ry, btn_w, row_h - 8, 4u, ridx);
    }

    /* Right-edge vertical scrollbar when current page has > 6 items */
    if (total_rows > 6u) {
        int32_t sb_x = pad_x + fw - 14;
        int32_t sb_y = body_y + 8;
        int32_t sb_h = body_h - 18;
        cc_rect(sh, sb_x, sb_y, 6, sb_h, COL_CARD);
        int32_t th_h = (sb_h * 6) / (int32_t)total_rows;
        if (th_h < 32) th_h = 32;
        int32_t max_sc = (int32_t)total_rows - 6;
        int32_t th_y = sb_y + ((sb_h - th_h) * (int32_t)st->scroll_top) / max_sc;
        cc_rect(sh, sb_x, th_y, 6, th_h, accent);
    }

    /* Bottom Dual-Tier Bar (72px): Row 1 = Live Diagnostic Status + Row Counter; Row 2 = Full Physical Key Legend */
    int32_t foot_y = pad_y + fh - 72;
    cc_rect(sh, pad_x, foot_y, fw, 36, COL_SIDEBAR);
    cc_rect(sh, pad_x, foot_y, fw, 2, COL_BORDER);

    if (st->toast_ticks > 0u) {
        const char *msg = "配置已写入SD卡";
        if (st->toast_code == 2u) msg = "保存失败: 请检查SD卡写保护";
        else if (st->toast_code == 3u) msg = "已原子撤销全部修改，恢复原厂";
        else if (st->toast_code == 4u) msg = "实况模式已开启(仅拍照6K 3秒，重启自关)";
        else if (st->toast_code == 5u) msg = "已从SD卡重新载入配置";
        cc_draw_text(sh, pad_x + 20, foot_y + 7, msg, accent);
        st->toast_ticks--;
    } else {
        uint8_t pid = k_page_plugin_id[st->page];
        if (pid < S5_PLUGIN_COUNT) {
            const volatile S5PluginLiveInfo *pi = &pmgr_status_table()->slots[pid];
            const char *st_str = "已关闭";
            CcRgba scol = COL_MUTED;
            if (!pi->loaded) { st_str = "插件未加载"; scol = COL_RED; }
            else if (pi->state_code == S5_PSTAT_ACTIVE) { st_str = "状态:已生效"; scol = COL_GREEN; }
            else if (pi->state_code == S5_PSTAT_WAITING) { st_str = "状态:等待触发"; scol = COL_AMBER; }
            else if (pi->state_code == S5_PSTAT_CONFLICT_PAUSE) { st_str = "状态:互斥暂停"; scol = COL_RED; }
            else { st_str = "状态:待命全关"; scol = COL_MUTED; }

            cc_draw_text(sh, pad_x + 20, foot_y + 7, st_str, scol);
            char hbuf[24];
            hbuf[0] = 'H'; hbuf[1] = 'i'; hbuf[2] = 't'; hbuf[3] = ':';
            cc_fmt_u32(hbuf + 4, pi->hit_count);
            cc_draw_text(sh, pad_x + 200, foot_y + 7, hbuf, COL_TEXT);
        } else {
            char sbuf[40];
            sbuf[0] = 'P'; sbuf[1] = ':';
            cc_fmt_u32(sbuf + 2, st->active_plugins_cnt);
            int k = 0; while (sbuf[k]) k++;
            sbuf[k++] = '/'; sbuf[k++] = '8'; sbuf[k++] = ' ';
            sbuf[k++] = 'H'; sbuf[k++] = 'K'; sbuf[k++] = ':';
            cc_fmt_u32(sbuf + k, st->active_hooks_cnt);
            cc_draw_text(sh, pad_x + 20, foot_y + 7, sbuf, COL_GREEN);
        }

        /* Right-aligned Row Index & Page Indicator */
        char idx_s[24];
        idx_s[0] = '#';
        cc_fmt_u32(idx_s + 1, (uint32_t)st->cursor + 1u);
        int k = 1; while (idx_s[k]) k++;
        idx_s[k++] = '/';
        cc_fmt_u32(idx_s + k, total_rows);
        cc_draw_text(sh, pad_x + fw - 120, foot_y + 7, idx_s, COL_MUTED);
    }

    /* Dedicated Full Physical Key Legend Strip (bottom 36px, adapts dynamically to active modal!) */
    cc_rect(sh, pad_x, foot_y + 36, fw, 36, COL_BG);
    cc_rect(sh, pad_x, foot_y + 36, fw, 1, COL_BORDER);
    if (st->visible == CC_VIS_HELP_POPUP) {
        cc_draw_text(sh, pad_x + 20, foot_y + 42, "DISP/SET/返回:关闭详细说明    半按快门:立即秒退拍摄", COL_CYAN);
    } else if (st->visible == CC_VIS_RESET_CONF || st->visible == CC_VIS_HSS_WARN) {
        cc_draw_text(sh, pad_x + 20, foot_y + 42, "SET:确认执行    返回/回放:取消返回    半按快门:秒退拍摄", COL_AMBER);
    } else {
        cc_draw_text(sh, pad_x + 10, foot_y + 42, "前后拨盘:换页 后转轮/上下:选行 SET/左右:调值 DISP:说明 半按:秒退 返回:退出", COL_MUTED);
    }

    /* DISP (0x09) Detailed Option Help Popup Overlay (centered inside active viewport pad_x/y + fw/fh) */
    if (st->visible == CC_VIS_HELP_POPUP) {
        const char *hlbl = "";
        char hval[36];
        int hon = 0;
        cc_get_item_text(st, st->page, st->cursor, &hlbl, hval, &hon);
        CcHelpEntry help;
        cc_get_item_help(st->page, st->cursor, &help);

        int32_t mw = 820, mh = 320;
        int32_t mx = pad_x + (fw - mw) / 2, my = pad_y + (fh - mh) / 2 - 14;
        cc_rect(sh, mx - 3, my - 3, mw + 6, mh + 6, COL_CYAN);
        cc_rect(sh, mx, my, mw, mh, COL_BG);
        cc_rect(sh, mx, my, mw, 52, COL_SIDEBAR);
        cc_rect(sh, mx, my + 52, mw, 2, COL_CYAN);

        cc_draw_text(sh, mx + 22, my + 14, hlbl, accent);
        cc_rect(sh, mx + mw - 210, my + 9, 188, 34, hon ? accent : COL_PILL_BG);
        cc_draw_text(sh, mx + mw - 196, my + 14, hval, hon ? COL_DARK_TXT : COL_MUTED);

        cc_draw_text(sh, mx + 24, my + 78,  help.line1, COL_TEXT);
        cc_draw_text(sh, mx + 24, my + 126, help.line2, COL_TEXT);
        cc_draw_text(sh, mx + 24, my + 174, help.line3, COL_AMBER);

        cc_rect(sh, mx + mw - 230, my + mh - 64, 206, 46, COL_CYAN);
        cc_draw_text(sh, mx + mw - 208, my + mh - 52, "关闭(DISP/SET)", COL_DARK_TXT);
        cc_add_touch(mx + mw - 230, my + mh - 64, 206, 46, 7u, 0u);
    }

    /* Overlay Modal Dialogs (Reset Confirm / HSS Warning, centered inside active viewport) */
    if (st->visible == CC_VIS_RESET_CONF || st->visible == CC_VIS_HSS_WARN) {
        int32_t mw = 640, mh = 260;
        int32_t mx = pad_x + (fw - mw) / 2, my = pad_y + (fh - mh) / 2;
        cc_rect(sh, mx - 4, my - 4, mw + 8, mh + 8, COL_RED);
        cc_rect(sh, mx, my, mw, mh, COL_BG);
        if (st->visible == CC_VIS_HSS_WARN) {
            cc_draw_text(sh, mx + 28, my + 28, "高速同步 (HSS) 安全警告", COL_AMBER);
            cc_draw_text(sh, mx + 28, my + 80, "使用高速同步闪光前必须关闭TTL优化", COL_TEXT);
            cc_draw_text(sh, mx + 28, my + 120, "否则可能导致过曝。按SET确认开启。", COL_MUTED);
        } else {
            cc_draw_text(sh, mx + 28, my + 28, "确认一键恢复原厂状态？", COL_RED);
            cc_draw_text(sh, mx + 28, my + 80, "将立即原子撤销全部插件与修改项", COL_TEXT);
            cc_draw_text(sh, mx + 28, my + 120, "不会删除SD卡照片或LUT文件。", COL_MUTED);
        }
        cc_rect(sh, mx + 60, my + 180, 200, 52, accent);
        cc_draw_text(sh, mx + 110, my + 194, "确认(SET)", COL_DARK_TXT);
        cc_add_touch(mx + 60, my + 180, 200, 52, 6u, 0u);

        cc_rect(sh, mx + 380, my + 180, 200, 52, COL_ROW_SEL);
        cc_draw_text(sh, mx + 430, my + 194, "取消(BACK)", COL_TEXT);
        cc_add_touch(mx + 380, my + 180, 200, 52, 7u, 0u);
    }
}

/* Compact Floating LUT Quick Bar (aligned to active LCD/EVF viewport + touch slide & buttons) */
static void cc_render_lut_bar(volatile CcState *st, int32_t sw, int32_t sh) {
    g_touch_region_cnt = 0u;
    int32_t pad_x = 0, pad_y = 0, fw = 960, fh = 640;
    cc_calc_viewport(sw, sh, &pad_x, &pad_y, &fw, &fh);

    CcRgba accent = cc_accent_color(st->theme);
    int32_t bw = fw - 64, bh = 116;
    int32_t bx = pad_x + 32, by = pad_y + fh - bh - 28;
    cc_rect(sh, bx - 2, by - 2, bw + 4, bh + 4, accent);
    cc_rect(sh, bx, by, bw, bh, COL_BG);
    cc_draw_text(sh, bx + 20, by + 14, "实时 LUT 快捷栏 (左右/拨盘/滑动选择 · SET确认 · 半按退出)", accent);

    cc_rect(sh, bx + 18, by + 56, 56, 44, COL_PILL_BG);
    cc_draw_text(sh, bx + 38, by + 66, "<", COL_TEXT);
    cc_add_touch(bx + 18, by + 56, 56, 44, 3u, 0u);

    char cur_s[32];
    if (st->lut_bar_cursor == 0u) {
        cc_draw_text(sh, bx + 90, by + 66, "关闭LUT (原厂色彩)", COL_TEXT);
    } else if (st->lut_bar_cursor == 14u) {
        cc_draw_text(sh, bx + 90, by + 66, "ARRI LogC3 / AWG3", COL_GREEN);
    } else if (st->lut_bar_cursor == 15u) {
        cc_draw_text(sh, bx + 90, by + 66, "ARRI K1S1 Rec.709", COL_GREEN);
    } else if (st->lut_bar_cursor == 16u) {
        cc_draw_text(sh, bx + 90, by + 66, "SD卡自定义LUT", COL_GREEN);
    } else {
        cur_s[0] = 'L'; cur_s[1] = 'U'; cur_s[2] = 'T'; cur_s[3] = ' ';
        cc_fmt_u32(cur_s + 4, st->lut_bar_cursor);
        cc_draw_text(sh, bx + 90, by + 66, cur_s, COL_GREEN);
    }

    cc_rect(sh, bx + bw - 256, by + 56, 56, 44, COL_PILL_BG);
    cc_draw_text(sh, bx + bw - 236, by + 66, ">", COL_TEXT);
    cc_add_touch(bx + bw - 256, by + 56, 56, 44, 4u, 0u);

    cc_rect(sh, bx + bw - 190, by + 56, 92, 44, accent);
    cc_draw_text(sh, bx + bw - 170, by + 66, "确认", COL_DARK_TXT);
    cc_add_touch(bx + bw - 190, by + 56, 92, 44, 6u, 0u);

    cc_rect(sh, bx + bw - 90, by + 56, 74, 44, COL_ROW_SEL);
    cc_draw_text(sh, bx + bw - 78, by + 66, "关闭", COL_TEXT);
    cc_add_touch(bx + bw - 90, by + 56, 74, 44, 5u, 0u);
}

/* Main eglSwapBuffers Overlay Entry @ 0x064C3CDA */
static void cc_egl_swap_overlay(uint32_t dpy, uint32_t surf) {
    volatile CcState *st = cc_get_state();
    st->frame_ticks++;

    int32_t sw = 960, sh = 640;
    cc_egl_query_fn p_query = (cc_egl_query_fn)(uintptr_t)CC_FN_EGL_QUERY_SURF;
    if (dpy && surf) {
        int32_t qw = 0, qh = 0;
        if (p_query(dpy, surf, CC_EGL_WIDTH, &qw) && qw >= 320 && qw <= 1920) sw = qw;
        if (p_query(dpy, surf, CC_EGL_HEIGHT, &qh) && qh >= 240 && qh <= 1200) sh = qh;
    }
    /* NEVER truncate 1024x768 surface! Keep full physical dimensions for full-surface clear! */
    g_last_surf_w = sw;
    g_last_surf_h = sh;
    st->active_surf_w = (uint32_t)sw;
    st->active_surf_h = (uint32_t)sh;

    int need_hud = (st->visible == CC_VIS_OFF) &&
                   (st->live_photo_mode || st->burst_es_mode || st->burst_6k_boost ||
                    st->af_cdnn_sd_en || st->af_touch_track_en ||
                    st->cinhud_mode || st->cinhud_aspect ||
                    st->hwmon_mode || st->synchro_scan_en || st->dofhud_mode);

    if (st->visible == CC_VIS_OFF && !need_hud)
        return;

    /* Reset OpenVG clear-color cache every frame because stock UI also mutates VG_CLEAR_COLOR */
    g_vg_col_valid = 0u;

    cc_vg_geti_fn p_geti = (cc_vg_geti_fn)(uintptr_t)CC_FN_VG_GETI;
    cc_vg_seti_fn p_seti = (cc_vg_seti_fn)(uintptr_t)CC_FN_VG_SETI;
    int32_t saved_scis  = p_geti(CC_VG_SCISSORING);
    int32_t saved_mask  = p_geti(CC_VG_MASKING);
    int32_t saved_xform = p_geti(CC_VG_COLOR_XFORM);

    p_seti(CC_VG_SCISSORING, 0);
    p_seti(CC_VG_MASKING, 0);
    p_seti(CC_VG_COLOR_XFORM, 0);

    if (st->visible == CC_VIS_LUT_BAR) {
        cc_render_lut_bar(st, sw, sh);
    } else if (st->visible != CC_VIS_OFF) {
        cc_render_menu(st, sw, sh);
    } else if (need_hud) {
        cc_render_live_hud(st, sw, sh);
    }

    p_seti(CC_VG_SCISSORING, saved_scis);
    p_seti(CC_VG_MASKING, saved_mask);
    p_seti(CC_VG_COLOR_XFORM, saved_xform);
}
