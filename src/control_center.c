// RULES-ACTIVE-GLOBAL
#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/mod_hook.h"
#include "../mod/s5_shared_state.h"
#include "../mod/mod_plugin_mgr.c"
#include "cc_font_zh.h"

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

#define CC_VA_EVF_EYE_SENSOR   0x0B14BFC0u /* !=0 when eye at EVF (blocks accidental rear touch) */
#define CC_VA_DISP_ACTIVE_IDX  0x08A9D664u /* 1=EVF 1024x768, else LCD 960x640 */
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
static uint8_t       g_pending_ttl_val = 0u;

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
typedef struct { uint32_t r, g, b, a; } CcRgba;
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
    13u, /* Page 0: Video & Audio (+ Native Video Menu Organizer) */
     3u, /* Page 1: AF Enhancement (9-Hook AF-C + Multi-Profile CDNN) */
     8u, /* Page 2: Photo & Computational (+ Bracketing Burst) */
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
    cfg->peaking_zebra_mode = st->peaking_zebra_mode;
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
    st->af_cdnn_sd_en      = cfg->af_cdnn_sd_en % 5u;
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
    st->peaking_zebra_mode = cfg->peaking_zebra_mode % 4u;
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
            default: break;
        }
    } else if (page == 1u) {
        switch (row) {
            case 0u: st->af_enhance_mode = (uint8_t)((st->af_enhance_mode + 4 + step) % 4); break;
            case 1u: st->af_damping_lvl  = (uint8_t)((st->af_damping_lvl  + 3 + step) % 3); break;
            case 2u: st->af_cdnn_sd_en   = (uint8_t)((st->af_cdnn_sd_en   + 5 + step) % 5); break;
            default: break;
        }
    } else if (page == 2u) {
        switch (row) {
            case 0u: st->hhrs_mode     ^= 1u; break;
            case 1u: st->hhrs_ext_exp  ^= 1u; break;
            case 2u: st->burst_es_mode  = (uint8_t)((st->burst_es_mode + 4 + step) % 4); break;
            case 3u: st->livend_mode    = (uint8_t)((st->livend_mode   + 5 + step) % 5); break;
            case 4u: st->timelapse_ae  ^= 1u; break;
            case 5u: st->dualiso_mode   = (uint8_t)((st->dualiso_mode  + 3 + step) % 3); break;
            case 6u:
                if (delta == 0 && st->hzoom_step > 0u) st->hzoom_step = 0u; /* Quick reset to 1.00x */
                else st->hzoom_step = (uint8_t)((st->hzoom_step + 21 + step) % 21);
                break;
            case 7u: st->beauty_mode    = (uint8_t)((st->beauty_mode   + 4 + step) % 4); break;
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
    int p = ((int)st->page + (int)CC_PAGE_COUNT + dir) % (int)CC_PAGE_COUNT;
    st->page = (uint8_t)p;
    st->cursor = 0u;
    st->scroll_top = 0u;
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

    /* 1. HALF-PRESS / FULL-PRESS SHUTTER (gui_key 0 or 1):
     *    Immediately close any menu / LUT bar / modal AND return 0 so camera focuses/shoots instantly! */
    if (key == 0u || key == 1u) {
        st->visible = CC_VIS_OFF;
        return 0;
    }

    /* 2. Confirmation Modals (Reset All / HSS Warning) */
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

    /* 3. LUT Quick Bar (Bug 3 fixed: clean exit on BACK/PLAY/SET/Fn/Half-Shutter) */
    if (st->visible == CC_VIS_LUT_BAR) {
        if (key == 5u || key == 0x60u || key == 0x2Cu) { /* Left / Rear dial CCW */
            st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 16u) % 17u);
        } else if (key == 6u || key == 0x61u || key == 0x2Du) { /* Right / Rear dial CW */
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

    /* 4. Full Control Center Menu: D-Pad + Joystick + Front/Rear Dual Dials */
    switch (key) {
        case 3u: case 0x5Eu: /* Up */
            cc_move_cursor(st, -1);
            return 1;
        case 4u: case 0x5Fu: /* Down */
            cc_move_cursor(st, +1);
            return 1;
        case 5u: case 0x60u: /* Left: decrease / previous value */
            cc_adjust_item(st, st->page, st->cursor, -1);
            return 1;
        case 6u: case 0x61u: /* Right: increase / next value */
            cc_adjust_item(st, st->page, st->cursor, +1);
            return 1;
        case 7u: case 0x48u: /* SET: toggle / cycle */
            cc_adjust_item(st, st->page, st->cursor, 0);
            return 1;
        case 0x0Eu: case 0x1Au: /* Front Dial CCW -> Prev Category Tab */
            cc_switch_page(st, -1);
            return 1;
        case 0x0Fu: case 0x1Bu: /* Front Dial CW -> Next Category Tab */
            cc_switch_page(st, +1);
            return 1;
        case 0x2Cu: /* Rear Dial CCW -> Scroll Up */
            cc_move_cursor(st, -1);
            return 1;
        case 0x2Du: /* Rear Dial CW -> Scroll Down */
            cc_move_cursor(st, +1);
            return 1;
        case 8u: case 10u: /* PLAY / BACK -> Exit & auto-save if dirty */
            if (st->dirty) (void)cc_save_cfg_to_sd(st);
            st->visible = CC_VIS_OFF;
            return 1;
        default:
            return 1;
    }
}

/* Enhanced Rear LCD Touch Hook @ 0x06475BCC (with EVF eye-sensor anti-mistouch guard) */
static int cc_rear_touch_hook(uint16_t *packet) {
    volatile CcState *st = cc_get_state();
    if (!packet || st->visible == CC_VIS_OFF)
        return 0;
    /* Block rear touchscreen completely when eye is at EVF */
    if (*(const volatile uint32_t *)(uintptr_t)CC_VA_EVF_EYE_SENSOR != 0u)
        return 1;

    uint16_t touch_state = packet[4]; /* +8: 1 = press-down */
    if (touch_state != 1u)
        return 1;

    int32_t tx = ((int32_t)packet[0] * g_last_surf_w) / 640;
    int32_t ty = ((int32_t)packet[1] * g_last_surf_h) / 480;

    for (uint32_t i = 0u; i < g_touch_region_cnt; ++i) {
        const CcTouchRegion *r = &g_touch_regions[i];
        if (tx >= r->x0 && tx < r->x1 && ty >= r->y0 && ty < r->y1) {
            if (r->action == 1u) {
                st->page = r->param % CC_PAGE_COUNT;
                st->cursor = 0u;
                st->scroll_top = 0u;
            } else if (r->action == 2u) {
                st->cursor = r->param;
                cc_adjust_item(st, st->page, r->param, 0);
            } else if (r->action == 3u) {
                st->cursor = r->param;
                cc_adjust_item(st, st->page, r->param, -1);
            } else if (r->action == 4u) {
                st->cursor = r->param;
                cc_adjust_item(st, st->page, r->param, +1);
            } else if (r->action == 5u) {
                if (st->dirty) (void)cc_save_cfg_to_sd(st);
                st->visible = CC_VIS_OFF;
            } else if (r->action == 6u) {
                if (st->visible == CC_VIS_RESET_CONF) cc_reset_all_factory(st);
                else if (st->visible == CC_VIS_HSS_WARN) {
                    st->hss_warn_ack = 1u;
                    st->ttl_mode = g_pending_ttl_val;
                    st->dirty = 1u;
                    st->visible = CC_VIS_MENU;
                    cc_apply_all_plugins(st);
                }
            } else if (r->action == 7u) {
                st->visible = CC_VIS_MENU;
            }
            return 1;
        }
    }
    return 1;
}

/* ---- OpenVG Rendering Primitives (Zero VFP, Full Surface Flip-Y) ---- */
static void cc_add_touch(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t action, uint8_t param) {
    if (g_touch_region_cnt >= CC_MAX_TOUCH_REGIONS) return;
    CcTouchRegion *r = &g_touch_regions[g_touch_region_cnt++];
    r->x0 = (int16_t)x; r->y0 = (int16_t)y;
    r->x1 = (int16_t)(x + w); r->y1 = (int16_t)(y + h);
    r->action = action; r->param = param;
}

static void cc_rect(int32_t sh, int32_t x, int32_t y_top, int32_t w, int32_t h, CcRgba col) {
    if (w <= 0 || h <= 0) return;
    cc_vg_setfv_fn p_setfv = (cc_vg_setfv_fn)(uintptr_t)CC_FN_VG_SETFV;
    cc_vg_clear_fn p_clear = (cc_vg_clear_fn)(uintptr_t)CC_FN_VG_CLEAR;
    uint32_t rgba[4] = { col.r, col.g, col.b, col.a };
    p_setfv(CC_VG_CLEAR_COLOR, 4, rgba);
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

static void cc_draw_text(int32_t sh, int32_t x, int32_t y_top, const char *utf8, CcRgba col) {
    if (!utf8) return;
    cc_vg_setfv_fn p_setfv = (cc_vg_setfv_fn)(uintptr_t)CC_FN_VG_SETFV;
    cc_vg_clear_fn p_clear = (cc_vg_clear_fn)(uintptr_t)CC_FN_VG_CLEAR;
    uint32_t rgba[4] = { col.r, col.g, col.b, col.a };
    p_setfv(CC_VG_CLEAR_COLOR, 4, rgba);

    int32_t cx = x;
    const uint8_t *s = (const uint8_t *)utf8;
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
            for (int32_t r = 0; r < (int32_t)CC_FONT_CELL_H; ++r) {
                uint16_t bits = rows[r];
                if (!bits) continue;
                int32_t vg_y = sh - (y_top + r) - 1;
                if (vg_y < 0 || vg_y >= sh) continue;
                /* Run-length merge horizontal spans to cut vgClear calls by ~4x */
                int32_t c = 0;
                while (c < (int32_t)CC_FONT_ASCII_W) {
                    if (bits & (1u << (CC_FONT_ASCII_W - 1u - (uint32_t)c))) {
                        int32_t run = 1;
                        while (c + run < (int32_t)CC_FONT_ASCII_W &&
                               (bits & (1u << (CC_FONT_ASCII_W - 1u - (uint32_t)(c + run))))) run++;
                        p_clear(cx + c, vg_y, run, 1);
                        c += run;
                    } else {
                        c++;
                    }
                }
            }
            cx += (int32_t)CC_FONT_ASCII_W;
        } else if (cp <= 0xFFFFu) {
            int gi = cc_find_cjk_glyph((uint16_t)cp);
            if (gi >= 0) {
                const uint32_t *rows = k_cc_font_cjk_bmp[gi];
                for (int32_t r = 0; r < (int32_t)CC_FONT_CELL_H; ++r) {
                    uint32_t bits = rows[r];
                    if (!bits) continue;
                    int32_t vg_y = sh - (y_top + r) - 1;
                    if (vg_y < 0 || vg_y >= sh) continue;
                    int32_t c = 0;
                    while (c < (int32_t)CC_FONT_CJK_W) {
                        if (bits & (1u << (CC_FONT_CJK_W - 1u - (uint32_t)c))) {
                            int32_t run = 1;
                            while (c + run < (int32_t)CC_FONT_CJK_W &&
                                   (bits & (1u << (CC_FONT_CJK_W - 1u - (uint32_t)(c + run))))) run++;
                            p_clear(cx + c, vg_y, run, 1);
                            c += run;
                        } else {
                            c++;
                        }
                    }
                }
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
    static const char *const k_damp[3]      = { "温和", "标准", "强力" };
    static const char *const k_cdnn[5]      = { "原厂模型", "SD通用包", "小目标眼鸟", "交通工具", "宠物鸟类" };
    static const char *const k_vidmenu[4]   = { "原厂排序", "智能分组", "电影精选", "日常精简" };
    static const char *const k_burst[4]     = { "关", "稳健加速", "极速9.4fps", "极速+包围" };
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
        static const char *const L[13] = {
            "6K片门/5.9K/不限时", "3K片门 48/50/60p", "True 24.00p 全套",
            "Super35 4K 48p", "ALL-I 13档帧内", "10-bit 4:2:2 S&Q",
            "HEVC 码率与省卡", "变形镜头实时反挤压", "HDMI 输出与防断流",
            "24-bit 48kHz 音频", "Cinema V-Log零锐化", "全局硬件3D降噪关闭",
            "原生视频菜单整理"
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
            default: break;
        }
    } else if (page == 1u) {
        static const char *const L[3] = { "AF对焦增强风格", "视频抗抽搐阻尼力度", "SD增强主体识别模型" };
        lbl = L[row];
        if (row == 0u) { val = k_af_mode[st->af_enhance_mode]; is_on = st->af_enhance_mode > 0u; }
        else if (row == 1u) { val = k_damp[st->af_damping_lvl]; is_on = st->af_enhance_mode > 0u; }
        else { val = k_cdnn[st->af_cdnn_sd_en % 5u]; is_on = st->af_cdnn_sd_en > 0u; }
    } else if (page == 2u) {
        static const char *const L[8] = {
            "手持96MP 8帧防抖", "高像素60s+ISO扩展", "电子快门与包围连拍",
            "机内Live ND减光", "延时摄影AE 30秒", "手动双原生ISO锁定",
            "无级混合裁切变焦", "人像美肤去瑕疵"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = k_off_on[st->hhrs_mode]; is_on = st->hhrs_mode; break;
            case 1u: val = k_off_on[st->hhrs_ext_exp]; is_on = st->hhrs_ext_exp; break;
            case 2u: val = k_burst[st->burst_es_mode % 4u]; is_on = st->burst_es_mode > 0u; break;
            case 3u: val = k_nd[st->livend_mode]; is_on = st->livend_mode > 0u; break;
            case 4u: val = k_off_on[st->timelapse_ae]; is_on = st->timelapse_ae; break;
            case 5u: val = k_diso[st->dualiso_mode]; is_on = st->dualiso_mode > 0u; break;
            case 6u:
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
            case 7u: val = k_beauty[st->beauty_mode]; is_on = st->beauty_mode > 0u; break;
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

/* ---- LiveView HUD Overlay (Live Photo Badge + Cinema Guides + hwmon + DoF Map) ---- */
static void cc_render_live_hud(volatile CcState *st, int32_t sw, int32_t sh) {
    /* Hide LiveView HUD during playback */
    if (*(const volatile uint8_t *)(uintptr_t)CC_VA_VA_MODE == 2u)
        return;

    CcRgba accent = cc_accent_color(st->theme);

    /* 1. Clear, unobtrusive "实况模式" badge when Live Photo Mode is active */
    if (st->live_photo_mode) {
        int32_t bw = 136, bh = 38;
        int32_t bx = sw - bw - 22, by = 18;
        cc_rect(sh, bx, by, bw, bh, COL_HUD_BG);
        cc_rect(sh, bx, by, 5, bh, COL_AMBER);
        cc_draw_text(sh, bx + 16, by + 7, "实况模式", COL_AMBER);
    }

    /* 2. Query S5_MON.S5P for real battery %, 3-point temp, synchro Hz, DoF map */
    if (st->cinhud_mode || st->cinhud_aspect || st->hwmon_mode || st->synchro_scan_en || st->dofhud_mode) {
        g_hud_snap.subcmd = 1u;
        (void)pmgr_call_custom(S5_PID_MONITOR, &g_hud_snap);
    }

    /* 3. All 5 Aspect Frame Guides (fixes missing 4=16:9 and 5=4:5!) */
    if (st->cinhud_aspect > 0u) {
        int a = st->cinhud_aspect;
        if (a == 1 || a == 3) { /* 2.39:1 */
            int32_t gh = (sw * 100) / 239;
            int32_t gy = (sh - gh) / 2;
            if (gy > 4) {
                cc_rect(sh, 0, gy, sw, 2, COL_TEXT);
                cc_rect(sh, 0, sh - gy - 2, sw, 2, COL_TEXT);
            }
        }
        if (a == 2 || a == 3) { /* 9:16 vertical */
            int32_t gw = (sh * 9) / 16;
            int32_t gx = (sw - gw) / 2;
            if (gx > 4) {
                cc_rect(sh, gx, 0, 2, sh, accent);
                cc_rect(sh, sw - gx - 2, 0, 2, sh, accent);
            }
        }
        if (a == 4) { /* 16:9 */
            int32_t gh = (sw * 9) / 16;
            int32_t gy = (sh - gh) / 2;
            if (gy > 2) {
                cc_rect(sh, 0, gy, sw, 2, COL_CYAN);
                cc_rect(sh, 0, sh - gy - 2, sw, 2, COL_CYAN);
            }
        }
        if (a == 5) { /* 4:5 portrait */
            int32_t gw = (sh * 4) / 5;
            int32_t gx = (sw - gw) / 2;
            if (gx > 4) {
                cc_rect(sh, gx, 0, 2, sh, COL_GREEN);
                cc_rect(sh, sw - gx - 2, 0, 2, sh, COL_GREEN);
            }
        }
    }

    /* 4. Cinema REC Tally Border & Timer */
    if (st->cinhud_mode > 0u && g_hud_snap.rec_active) {
        cc_rect(sh, 0, 0, sw, 6, COL_RED);
        cc_rect(sh, 0, sh - 6, sw, 6, COL_RED);
        cc_rect(sh, 0, 0, 6, sh, COL_RED);
        cc_rect(sh, sw - 6, 0, 6, sh, COL_RED);
    }

    /* 5. Visual Focus Map (dofhud 24x15 color bands) */
    if (st->dofhud_mode > 0u) {
        int32_t cw = sw / 24, ch = sh / 15;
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

/* ---- Main Full-Surface Adaptive Control Center Renderer (Fixes Bug 5 EVF Leak-Through!) ---- */
static void cc_render_menu(volatile CcState *st, int32_t sw, int32_t sh) {
    g_touch_region_cnt = 0u;
    CcRgba accent = cc_accent_color(st->theme);

    /* STEP 1 (BUG 5 ROOT FIX): Always fill 100% of physical surface (sw x sh) with opaque dark backdrop!
     * Eliminates any stock menu bleed-through on 1024x768 EVF, 960x640 LCD, or 1280x720 HDMI! */
    cc_rect(sh, 0, 0, sw, sh, COL_BG);

    /* Adaptive centered frame inside full physical viewport */
    int32_t pad_x = (sw > 960) ? ((sw - 960) / 2) : 0;
    int32_t pad_y = (sh > 640) ? ((sh - 640) / 2) : 0;
    int32_t fw = sw - pad_x * 2;
    int32_t fh = sh - pad_y * 2;

    /* Top Header Bar (height 56px) */
    cc_rect(sh, pad_x, pad_y, fw, 56, COL_SIDEBAR);
    cc_rect(sh, pad_x, pad_y + 55, fw, 2, accent);
    cc_draw_text(sh, pad_x + 20, pad_y + 16, "LUMIX S5 控制中心 v1.1.0", accent);

    /* Base Identity badge in top-right */
    const volatile S5BaseIdentity *bid = (const volatile S5BaseIdentity *)(uintptr_t)S5_BASE_ID_LIVE_ADDR;
    const char *base_lbl = (bid->magic == S5_BASE_ID_MAGIC && bid->variant == S5_BASE_VARIANT_PERMANENT_ECDSA)
                           ? "免绕过底座 v1.1" : "安全底座 v1.1";
    cc_draw_text(sh, pad_x + fw - 300, pad_y + 16, base_lbl, COL_MUTED);

    /* Close touch button [X] top-right */
    cc_rect(sh, pad_x + fw - 88, pad_y + 8, 72, 40, COL_ROW_SEL);
    cc_draw_text(sh, pad_x + fw - 74, pad_y + 16, "退出", COL_TEXT);
    cc_add_touch(pad_x + fw - 88, pad_y + 8, 72, 40, 5u, 0u);

    /* Left Category Sidebar (width 186px, 8 generous 64px tabs) */
    int32_t side_w = 186;
    int32_t body_y = pad_y + 58;
    int32_t body_h = fh - 58 - 54; /* Reserve 54px bottom diagnostic status bar */
    cc_rect(sh, pad_x, body_y, side_w, body_h, COL_SIDEBAR);
    cc_rect(sh, pad_x + side_w, body_y, 2, body_h, COL_BORDER);

    int32_t tab_h = body_h / (int32_t)CC_PAGE_COUNT;
    for (uint8_t p = 0u; p < CC_PAGE_COUNT; ++p) {
        int32_t ty = body_y + (int32_t)p * tab_h;
        int sel = (st->page == p);
        if (sel) {
            cc_rect(sh, pad_x, ty + 2, side_w, tab_h - 4, COL_ROW_SEL);
            cc_rect(sh, pad_x, ty + 2, 6, tab_h - 4, accent);
        }
        cc_draw_text(sh, pad_x + 22, ty + (tab_h - (int32_t)CC_FONT_CELL_H) / 2,
                     k_page_tabs[p], sel ? accent : COL_TEXT);
        cc_add_touch(pad_x, ty, side_w, tab_h, 1u, p);
    }

    /* Right Content Panel (6 spacious 78px rows with big touch targets) */
    int32_t rx = pad_x + side_w + 16;
    int32_t rw = fw - side_w - 32;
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
        }

        const char *lbl = "";
        char val_buf[36];
        int is_on = 0;
        cc_get_item_text(st, st->page, ridx, &lbl, val_buf, &is_on);

        /* Status indicator dot */
        cc_rect(sh, rx + 16, ry + (row_h - 8 - 12) / 2, 12, 12, is_on ? COL_GREEN : COL_BORDER);
        /* Row title */
        cc_draw_text(sh, rx + 38, ry + (row_h - 8 - (int32_t)CC_FONT_CELL_H) / 2, lbl, COL_TEXT);

        /* Right-side touch controls: [<] [Value Pill] [>] */
        int32_t btn_w = 42, pill_w = 180;
        int32_t btn_r_x = rx + rw - btn_w - 10;
        int32_t pill_x  = btn_r_x - pill_w - 8;
        int32_t btn_l_x = pill_x - btn_w - 8;
        int32_t cy = ry + 8;
        int32_t ch = row_h - 24;

        cc_rect(sh, btn_l_x, cy, btn_w, ch, COL_PILL_BG);
        cc_draw_text(sh, btn_l_x + 14, cy + (ch - (int32_t)CC_FONT_CELL_H) / 2, "<", COL_TEXT);
        cc_add_touch(btn_l_x, cy, btn_w, ch, 3u, ridx);

        cc_rect(sh, pill_x, cy, pill_w, ch, is_on ? accent : COL_PILL_BG);
        cc_draw_text(sh, pill_x + 14, cy + (ch - (int32_t)CC_FONT_CELL_H) / 2,
                     val_buf, is_on ? COL_DARK_TXT : COL_MUTED);
        cc_add_touch(rx, ry, btn_l_x - rx, row_h - 8, 2u, ridx);
        cc_add_touch(pill_x, cy, pill_w, ch, 2u, ridx);

        cc_rect(sh, btn_r_x, cy, btn_w, ch, COL_PILL_BG);
        cc_draw_text(sh, btn_r_x + 14, cy + (ch - (int32_t)CC_FONT_CELL_H) / 2, ">", COL_TEXT);
        cc_add_touch(btn_r_x, cy, btn_w, ch, 4u, ridx);
    }

    /* Bottom Honest Diagnostic Status Bar (height 52px — fixes Bug 4 Black-Box Status!) */
    int32_t foot_y = pad_y + fh - 52;
    cc_rect(sh, pad_x, foot_y, fw, 52, COL_SIDEBAR);
    cc_rect(sh, pad_x, foot_y, fw, 2, COL_BORDER);

    if (st->toast_ticks > 0u) {
        const char *msg = "配置已写入SD卡";
        if (st->toast_code == 2u) msg = "保存失败: 请检查SD卡写保护";
        else if (st->toast_code == 3u) msg = "已原子撤销全部修改，恢复原厂";
        else if (st->toast_code == 4u) msg = "实况模式已开启(仅拍照6K 3秒，重启自关)";
        else if (st->toast_code == 5u) msg = "已从SD卡重新载入配置";
        cc_draw_text(sh, pad_x + 20, foot_y + 14, msg, accent);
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

            cc_draw_text(sh, pad_x + 20, foot_y + 14, st_str, scol);
            char hbuf[24];
            hbuf[0] = 'H'; hbuf[1] = 'i'; hbuf[2] = 't'; hbuf[3] = ':';
            cc_fmt_u32(hbuf + 4, pi->hit_count);
            cc_draw_text(sh, pad_x + 210, foot_y + 14, hbuf, COL_TEXT);
        } else {
            char sbuf[40];
            sbuf[0] = 'P'; sbuf[1] = ':';
            cc_fmt_u32(sbuf + 2, st->active_plugins_cnt);
            int k = 0; while (sbuf[k]) k++;
            sbuf[k++] = '/'; sbuf[k++] = '8'; sbuf[k++] = ' ';
            sbuf[k++] = 'H'; sbuf[k++] = 'K'; sbuf[k++] = ':';
            cc_fmt_u32(sbuf + k, st->active_hooks_cnt);
            cc_draw_text(sh, pad_x + 20, foot_y + 14, sbuf, COL_GREEN);
        }
        cc_draw_text(sh, pad_x + fw - 440, foot_y + 14, "前拨盘换页 后拨盘选行 半按快门秒退", COL_MUTED);
    }

    /* Overlay Modal Dialogs (Reset Confirm / HSS Warning) */
    if (st->visible == CC_VIS_RESET_CONF || st->visible == CC_VIS_HSS_WARN) {
        int32_t mw = 640, mh = 260;
        int32_t mx = (sw - mw) / 2, my = (sh - mh) / 2;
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

/* Compact Floating LUT Quick Bar (with clean exit on SET/BACK/Half-Shutter) */
static void cc_render_lut_bar(volatile CcState *st, int32_t sw, int32_t sh) {
    CcRgba accent = cc_accent_color(st->theme);
    int32_t bw = sw - 80, bh = 112;
    int32_t bx = 40, by = sh - bh - 36;
    cc_rect(sh, bx - 2, by - 2, bw + 4, bh + 4, accent);
    cc_rect(sh, bx, by, bw, bh, COL_BG);
    cc_draw_text(sh, bx + 20, by + 16, "实时 LUT 快捷切换栏 (左右/后拨盘选择 · SET确认 · 半按快门退出)", accent);

    char cur_s[32];
    if (st->lut_bar_cursor == 0u) {
        cc_draw_text(sh, bx + 24, by + 62, "当前选中: 关闭LUT (原厂色彩)", COL_TEXT);
    } else if (st->lut_bar_cursor == 14u) {
        cc_draw_text(sh, bx + 24, by + 62, "当前选中: ARRI LogC3 / AWG3 (精确数学转换)", COL_GREEN);
    } else if (st->lut_bar_cursor == 15u) {
        cc_draw_text(sh, bx + 24, by + 62, "当前选中: ARRI K1S1 Rec.709 (V-Log电影监看)", COL_GREEN);
    } else if (st->lut_bar_cursor == 16u) {
        cc_draw_text(sh, bx + 24, by + 62, "当前选中: SD卡自定义LUT", COL_GREEN);
    } else {
        cur_s[0] = 'L'; cur_s[1] = 'U'; cur_s[2] = 'T'; cur_s[3] = ' ';
        cc_fmt_u32(cur_s + 4, st->lut_bar_cursor);
        cc_draw_text(sh, bx + 24, by + 62, cur_s, COL_GREEN);
    }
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
    /* NEVER truncate 1024x768 EVF to 960x640! Use true physical surface dimensions! */
    g_last_surf_w = sw;
    g_last_surf_h = sh;
    st->active_surf_w = (uint32_t)sw;
    st->active_surf_h = (uint32_t)sh;

    int need_hud = (st->visible == CC_VIS_OFF) &&
                   (st->live_photo_mode || st->cinhud_mode || st->cinhud_aspect ||
                    st->hwmon_mode || st->synchro_scan_en || st->dofhud_mode);

    if (st->visible == CC_VIS_OFF && !need_hud)
        return;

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
