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

/* Panasonic Lumix DC-S5 (MC801 V2.90) LumiPrism Control Center v1.1.0 (Round-2 Engine Upgrade)
 *
 * Key Hardware-Verified Upgrades:
 *  1. 60 FPS Hardware-Blitted RGB565 Strip Rasterizer + Persistent VGImage:
 *     - Idle menu frames issue ONE SINGLE GPU call `vgSetPixels()` instead of ~3,100 `vgClear()` calls!
 *     - Changed frames rasterize 4-level (2bpp) antialiased HD Chinese + ASCII typography in 16-row
 *       RGB565 strips (32 KB static BSS buffer, zero heap risk) and upload via `vgImageSubData()`.
 *     - Graceful fallback to `vgWritePixels()` if `vgCreateImage()` returns 0.
 *  2. Disassembly-Verified Dual Native Resolution (LCD 960x640 vs EVF 1024x768):
 *     - `*(u32*)0x08C98790 == 1` is LCD (960x640 @ 0,0 — zero top/left shift, zero right/bottom clipping!)
 *     - `*(u32*)0x08C98790 == 2` is EVF (full-bleed native 1024x768 layout — crisp & spacious!)
 *  3. Un-paralyzed Smooth Rear LCD Touch + EVF Eye-Sensor Guard:
 *     - Instant tap + native-like finger-stay-on-screen gliding on Rear LCD (`0x08C98790 == 1`);
 *       strictly blocked on EVF (`0x08C98790 == 2`) to prevent nose mistouches.
 *  4. Clean LiveView Gate (`cc_is_clean_liveview()`) + Zero-Conflict Touch AF:
 *     - AI boxes & HUD automatically hide inside native Panasonic menus / Q-menu / Playback.
 *     - Default Touch AF mode (0) NEVER intercepts LiveView touches (0 conflict with stock Touch AF!).
 *  5. Independently Split Menu Options (Page 1 & Page 2) + Complete 3-Line DISP Help for Every Row.
 */

/* Firmware OpenVG / EGL / FS / UI addresses (MC801 V2.90 disassembly-verified) */
#define CC_FN_VG_SETI          0x065D93D7u
#define CC_FN_VG_GETI          0x065D9451u
#define CC_FN_VG_SETFV         0x065D93F3u
#define CC_FN_VG_CLEAR         0x065D9B0Du
#define CC_FN_VG_CREATE_IMG    0x065D9E79u /* VGImage (VGImageFormat, VGint w, VGint h, VGbitfield qual) */
#define CC_FN_VG_DESTROY_IMG   0x065D9EA1u /* void (VGImage) */
#define CC_FN_VG_IMG_SUBDATA   0x065D9EF1u /* void (VGImage, const void*, VGint stride, fmt, x, y, w, h) */
#define CC_FN_VG_SET_PIXELS    0x065DA021u /* void (dx, dy, VGImage src, sx, sy, w, h) */
#define CC_FN_VG_WRITE_PIXELS  0x065DA06Du /* void (const void*, stride, fmt, dx, dy, w, h) */
#define CC_FN_EGL_QUERY_SURF   0x064C2181u

#define CC_VG_SCISSORING       0x1131u
#define CC_VG_MASKING          0x1130u
#define CC_VG_COLOR_XFORM      0x1170u
#define CC_VG_CLEAR_COLOR      0x1121u
#define CC_VG_FMT_sRGB_565     3u          /* Verified via 0x0701FB44 bpp table: fmt 3 = 16bpp sRGB_565 */
#define CC_VG_QUAL_NONAA       1u          /* VG_IMAGE_QUALITY_NONANTIALIASED (bit 0) */
#define CC_EGL_WIDTH           0x3057u
#define CC_EGL_HEIGHT          0x3056u

#define CC_VA_DISP_MODE        0x08C98790u /* Verified 0x0682E5E4 / 0x066AE46E / 0x066AE840: 1=LCD, 2=EVF */
#define CC_VA_WFM_DISP_INFO    0x08A9D664u /* Fallback verified by WFM: 1=EVF, else LCD */
#define CC_VA_SHUTTER_STATE    0x08AA819Cu /* bit8=half, bit9=full */
#define CC_VA_OSD_STATE        0x0B392E90u /* [0..2],[0x43..0x44],u16[+4] != 0 -> native menu/Q-menu open */
#define CC_VA_OSD_SCREEN       0x0B392E98u /* u16: 0x1001=LiveView */
#define CC_VA_GUI_SCREEN_ID    0x08A9288Cu /* u16: Panasonic GUI screen ID (0x1001=LiveView; 0 in QEMU) */
#define CC_VA_VA_MODE          0x08AA0CA7u /* u8: 2=Playback */
#define CC_VA_PHOTO_STYLE      0x08CC1864u /* Photo Style */
#define CC_VA_LUT_SLOT_PTRS    0x08A9D47Cu /* ISP 0xBEEF slot pointers */
#define CC_VA_LUT_SEL_ID       0x08CC576Au
#define CC_RAW_KEY_FN1_DEL     0x00000080u /* Hardware-verified B0: Rear Fn1 / Delete-Back (LiveView only) */
#define CC_RAW_KEY_FN2         0x00100000u /* Hardware-verified B0: Front lens-side Fn2 */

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
typedef uint32_t (*cc_vg_create_img_fn)(uint32_t fmt, int32_t w, int32_t h, uint32_t qual);
typedef void     (*cc_vg_destroy_img_fn)(uint32_t img);
typedef void     (*cc_vg_img_subdata_fn)(uint32_t img, const void *data, int32_t stride,
                                         uint32_t fmt, int32_t x, int32_t y, int32_t w, int32_t h);
typedef void     (*cc_vg_set_pixels_fn)(int32_t dx, int32_t dy, uint32_t src,
                                        int32_t sx, int32_t sy, int32_t w, int32_t h);
typedef void     (*cc_vg_write_pixels_fn)(const void *data, int32_t stride, uint32_t fmt,
                                          int32_t dx, int32_t dy, int32_t w, int32_t h);
typedef uint32_t (*cc_egl_query_fn)(uint32_t dpy, uint32_t surf, uint32_t attr, int32_t *val);

typedef struct {
    char fname[CC_NAME_LEN];
    char path[CC_PATH_LEN];
} CcLutEntry;

typedef struct {
    int16_t x0, y0, x1, y1;
    uint8_t action;
    uint8_t param;
    uint8_t pad[2];
} CcTouchRegion;

#define CC_MAX_TOUCH_REGIONS 56u
static CcTouchRegion g_touch_regions[CC_MAX_TOUCH_REGIONS];
static uint32_t      g_touch_region_cnt = 0u;
static int32_t       g_last_surf_w = 960;
static int32_t       g_last_surf_h = 640;
static int32_t       g_ui_fw = 960;
static int32_t       g_ui_fh = 640;
static uint8_t       g_pending_ttl_val    = 0u;
static uint8_t       g_pending_autosave   = 0u; /* Deferred safe-context auto-save (NEVER inside eglSwapBuffers!) */
static uint8_t       g_saving_cfg         = 0u; /* Non-reentrant SD save guard */
static uint32_t      g_prev_raw_b0        = 0u; /* Rising-edge detector for physical Fn2 / Fn1 LUT hotkey */
static uint32_t      g_hotkey_swallow_bit = 0u; /* Mask held hotkey bit so stock Fn action doesn't collide */
static uint32_t      g_raw_tick_div       = 0u; /* Rate-limiter for pmgr_tick_all in cc_on_raw_input */

/* Color representation: both IEEE754 floats (for LiveView vgClear overlays) and crisp RGB565 */
typedef struct {
    uint32_t r, g, b, a;
    uint16_t rgb565;
    uint16_t pad;
} CcRgba;

/* Smooth slide-touch tracking state */
static uint8_t       g_touch_zone       = 0u; /* 0=none, 1=sidebar, 2=list, 3=value_slider, 4=vid_tabs, 5=vid_list, 6=lut_bar */
static int32_t       g_touch_drag_x     = 0;
static int32_t       g_touch_drag_y     = 0;
static uint8_t       g_touch_active_row = 0u;

/* OpenVG color-state cache (for LiveView transparent HUD) */
static uint8_t       g_vg_col_valid     = 0u;
static CcRgba        g_vg_last_col      = { 0u, 0u, 0u, 0u, 0u, 0u };

/* ---- 60 FPS Hardware-Blitted RGB565 Strip Rasterizer State ---- */
#define CC_STRIP_H          16
#define CC_MAX_DRAW_CMDS    360u
#define CC_TEXT_ARENA_BYTES 3072u
#define CC_CMD_RECT         1u
#define CC_CMD_TEXT         2u

typedef struct {
    uint8_t  type;    /* CC_CMD_RECT or CC_CMD_TEXT */
    uint8_t  pad;
    uint16_t col565;
    int16_t  x, y, w, h; /* For TEXT: w = offset into g_text_arena, h = CC_FONT_CELL_H */
} CcDrawCmd;

static CcDrawCmd g_cmds[CC_MAX_DRAW_CMDS];
static uint32_t  g_cmd_cnt = 0u;
static char      g_text_arena[CC_TEXT_ARENA_BYTES];
static uint32_t  g_text_arena_used = 0u;
static uint16_t  g_fb_strip[1024u * (uint32_t)CC_STRIP_H] __attribute__((aligned(32))); /* 32 KB */
static uint32_t  g_menu_img = 0u;
static int32_t   g_menu_img_w = 0;
static int32_t   g_menu_img_h = 0;
static uint32_t  g_cached_ui_hash = 0u;
static uint8_t   g_cached_ui_valid = 0u;
static uint8_t   g_use_strip_buf = 0u; /* 1 while recording menu frame into display list */

/* Disassembly-verified EVF vs LCD detector:
 * *(u32*)0x08C98790 == 1 -> Rear LCD (960x640 @ 0,0)
 * *(u32*)0x08C98790 == 2 -> EVF (1024x768 @ 0,0)
 * Fallback to WFM_DISP_INFO (0x08A9D664 == 1 -> EVF) when 0x08C98790 == 0. */
static inline int cc_is_evf_active(void) {
    uint32_t disp = *(const volatile uint32_t *)(uintptr_t)CC_VA_DISP_MODE;
    if (disp == 1u) return 0; /* Rear LCD */
    if (disp == 2u) return 1; /* EVF */
    return (*(const volatile uint32_t *)(uintptr_t)CC_VA_WFM_DISP_INFO == 1u) ? 1 : 0;
}

/* Strictly verify camera is in clean LiveView (NO Playback, NO native Panasonic menu, NO Q-menu!) */
static inline int cc_is_clean_liveview(void) {
    if (*(const volatile uint8_t *)(uintptr_t)CC_VA_VA_MODE == 2u) return 0;
    if (*(const volatile uint16_t *)(uintptr_t)CC_VA_OSD_SCREEN != 0x1001u) return 0;
    uint16_t gui_scr = *(const volatile uint16_t *)(uintptr_t)CC_VA_GUI_SCREEN_ID;
    if (gui_scr != 0u && gui_scr != 0x1001u) return 0;
    const volatile uint8_t *osd = (const volatile uint8_t *)(uintptr_t)CC_VA_OSD_STATE;
    if (osd[0] || osd[1] || osd[2] || osd[0x43] || osd[0x44]) return 0;
    if (*(const volatile uint16_t *)(uintptr_t)(CC_VA_OSD_STATE + 4u) != 0u) return 0;
    return 1;
}

/* 15 Built-in Community & Film Style LUT Display Names (Slot 0=Off, 1..15=Built-in, 16=SD LUT) */
static const char *const k_builtin_lut_names[17] = {
    "关",
    "富士 CC",
    "富士 NC",
    "富士 Velvia",
    "富士 Eterna",
    "柯达 Portra",
    "柯达 Gold",
    "柯达 2383",
    "电影暖调",
    "理光正片",
    "徕卡单色",
    "青橙电影",
    "森系胶片",
    "日系清透",
    "ARRI LogC3",
    "ARRI K1S1",
    "SD卡自定义LUT",
};

typedef struct {
    uint32_t subcmd;
    uint8_t *y_plane;
    uint8_t *uv_plane;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint8_t  is_nv12;
    uint8_t  is_vlog;
    uint8_t  pad[2];
} CcColorCmdReq;

/* Instant (<0.1 ms) LiveView 9^3 0xBEEF preview while scrolling the LUT Quick Bar */
static void cc_lut_bar_preview(uint8_t slot) {
    CcColorCmdReq req;
    req.subcmd   = 4u; /* COL_CMD_LV_PREVIEW */
    req.y_plane  = 0;
    req.uv_plane = 0;
    req.width    = slot;
    req.height   = 0u;
    req.stride   = 0u;
    req.is_nv12  = 0u;
    req.is_vlog  = 0u;
    req.pad[0]   = 0u;
    req.pad[1]   = 0u;
    (void)pmgr_call_custom(S5_PID_COLOR, &req);
}

/* Compute exact native visible dimensions for LCD (960x640) vs EVF (full-bleed 1024x768) */
static inline void cc_calc_viewport(int32_t sw, int32_t sh, int32_t *out_fw, int32_t *out_fh) {
    int32_t fw, fh;
    if (cc_is_evf_active()) {
        fw = (sw >= 640 && sw <= 1024) ? sw : 1024;
        fh = (sh >= 480 && sh <= 768)  ? sh : 768;
    } else {
        /* Rear LCD physically scans out the top-left 960x640 window inside 1024x768 surface! */
        fw = (sw > 960) ? 960 : sw;
        fh = (sh > 640) ? 640 : sh;
    }
    *out_fw = fw;
    *out_fh = fh;
    g_ui_fw = fw;
    g_ui_fh = fh;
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

/* Theme color table (IEEE754 floats + exact RGB565 values; deep slate high-contrast palette) */
#define F000 0x00000000u
#define F004 0x3D23D70Au
#define F008 0x3DA3D70Au
#define F011 0x3DE147AEu
#define F014 0x3E0F5C29u
#define F018 0x3E3851ECu
#define F024 0x3E75C28Fu
#define F035 0x3EB33333u
#define F055 0x3F0CCCCDu
#define F070 0x3F333333u
#define F085 0x3F59999Au
#define F094 0x3F70A3D7u
#define F100 0x3F800000u

#define RGB565(r8, g8, b8) ((uint16_t)((((uint32_t)(r8) & 0xF8u) << 8) | (((uint32_t)(g8) & 0xFCu) << 3) | ((uint32_t)(b8) >> 3)))

static const CcRgba COL_BG       = { F004, F004, F008, F100, RGB565(12, 14, 22),   0u };
static const CcRgba COL_SIDEBAR  = { F008, F008, F011, F100, RGB565(20, 23, 34),   0u };
static const CcRgba COL_CARD     = { F011, F011, F014, F100, RGB565(27, 31, 44),   0u };
static const CcRgba COL_ROW_SEL  = { F018, F018, F024, F100, RGB565(42, 48, 68),   0u };
static const CcRgba COL_BORDER   = { F024, F024, F035, F100, RGB565(62, 70, 96),   0u };
static const CcRgba COL_TEXT     = { F094, F094, F100, F100, RGB565(242, 245, 255),0u };
static const CcRgba COL_MUTED    = { F055, F055, F070, F100, RGB565(156, 166, 194),0u };
static const CcRgba COL_GREEN    = { F014, F085, F055, F100, RGB565(46, 222, 142), 0u };
static const CcRgba COL_RED      = { F094, F024, F024, F100, RGB565(242, 72, 72),  0u };
static const CcRgba COL_AMBER    = { F100, F070, F014, F100, RGB565(255, 184, 38), 0u };
static const CcRgba COL_CYAN     = { F018, F085, F100, F100, RGB565(48, 214, 255), 0u };
static const CcRgba COL_DARK_TXT = { F004, F004, F008, F100, RGB565(12, 14, 22),   0u };
static const CcRgba COL_PILL_BG  = { F014, F018, F024, F100, RGB565(36, 44, 62),   0u };
static const CcRgba COL_HUD_BG   = { F004, F004, F008, F070, RGB565(14, 16, 24),   0u };
static const CcRgba COL_BLUE_DOF = { F018, F055, F100, F055, RGB565(46, 140, 255), 0u };
static const CcRgba COL_GRN_DOF  = { F014, F085, F035, F055, RGB565(36, 216, 88),  0u };
static const CcRgba COL_RED_DOF  = { F100, F035, F018, F055, RGB565(255, 88, 46),  0u };

static CcRgba cc_accent_color(uint8_t theme) {
    if (theme == 1u) return COL_CYAN;
    if (theme == 2u) return COL_GREEN;
    return COL_AMBER; /* 0 = Factory Lumix Amber */
}

/* 8 clean page categories (0..7) */
#define CC_PAGE_COUNT 8u
static const char *const k_page_tabs[CC_PAGE_COUNT] = {
    "视频音频",
    "对焦提升",
    "摄影连拍",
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
    15u, /* Page 0: Video & Audio (incl. standalone Unlimited REC + 44-Spec Favorites) */
     6u, /* Page 1: AF & AI */
    12u, /* Page 2: Photo & Burst (portrait beauty moved to Page 3 Color & Film) */
    13u, /* Page 3: Color LUT, Film & Portrait Beauty */
     4u, /* Page 4: Live Photo & Format Factory */
    16u, /* Page 5: Flash & Pro Monitoring */
    10u, /* Page 6: Storage, System & Connectivity */
    13u, /* Page 7: Plugins, Theme, Save/Load, Reset & Camera Info */
};

static volatile CcState *cc_get_state(void) {
    volatile CcState *st = (volatile CcState *)(uintptr_t)CC_STATE_ADDR;
    if (st->magic != CC_STATE_MAGIC) {
        volatile uint8_t *p = (volatile uint8_t *)st;
        for (uint32_t i = 0u; i < sizeof(CcState); ++i) p[i] = 0u;
        st->magic = CC_STATE_MAGIC;
        st->plugin_enable_mask = 0xFFu;
        st->theme = 0u;
        st->active_surf_w = 960u;
        st->active_surf_h = 640u;
    }
    return st;
}

/* ---- SD Config v6 Load / Save (strictly 128B, non-persistent live_photo_mode) ---- */
static void cc_state_to_disk(const volatile CcState *st, CcDiskCfg *cfg) {
    uint8_t *p = (uint8_t *)cfg;
    for (uint32_t i = 0u; i < sizeof(CcDiskCfg); ++i) p[i] = 0u;
    cfg->magic              = CC_CFG_MAGIC;
    cfg->version            = CC_CFG_VERSION;
    cfg->theme              = st->theme;
    cfg->plugin_enable_mask = st->plugin_enable_mask;
    cfg->video_unlock       = (uint8_t)((st->video_unlock ? 1u : 0u) |
                                        ((st->video_unlimit_rec ? 1u : 0u) << 4));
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
    cfg->burst_es_mode      = (uint8_t)((st->burst_es_mode & 3u) |
                                        ((st->burst_hplus_dial2 ? 1u : 0u) << 4) |
                                        ((st->burst_bracket_fast ? 1u : 0u) << 5));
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
    cfg->af_afs_mode        = (uint8_t)((st->af_afs_mode & 3u) |
                                        ((st->af_touch_track_en & 3u) << 4) |
                                        ((st->af_box_osd_hide ? 1u : 0u) << 6));
    for (uint32_t i = 0u; i < CC_VID_FAV_BYTES; ++i) cfg->vid_fav_mask[i] = st->vid_fav_mask[i];
    cfg->burst_afc_mode     = (uint8_t)((st->burst_afc_mode & 3u) |
                                        ((st->burst_eshut_sound ? 1u : 0u) << 4));
    cfg->burst_6k_boost     = st->burst_6k_boost ? 1u : 0u;
    cfg->checksum = cc_cfg_checksum_words((const uint32_t *)cfg, 31u);
}

static void cc_disk_to_state(const CcDiskCfg *cfg, volatile CcState *st) {
    st->theme              = cfg->theme % 3u;
    st->plugin_enable_mask = cfg->plugin_enable_mask;
    st->video_unlock       = (cfg->video_unlock & 1u) ? 1u : 0u;
    st->video_unlimit_rec  = (cfg->video_unlock & (1u << 4)) ? 1u : 0u;
    st->video_3k_og        = cfg->video_3k_og % 4u;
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
    st->burst_es_mode      = (cfg->burst_es_mode & 3u) % 3u;
    st->burst_hplus_dial2  = (cfg->burst_es_mode & (1u << 4)) ? 1u : 0u;
    st->burst_bracket_fast = (cfg->burst_es_mode & (1u << 5)) ? 1u : 0u;
    st->livend_mode        = cfg->livend_mode % 5u;
    st->timelapse_ae       = cfg->timelapse_ae ? 1u : 0u;
    st->dualiso_mode       = cfg->dualiso_mode % 3u;
    st->hzoom_step         = (cfg->hzoom_step <= 20u) ? cfg->hzoom_step : 0u;
    st->beauty_mode        = cfg->beauty_mode % 4u;
    st->lut_slot           = (cfg->lut_slot <= 16u) ? cfg->lut_slot : 0u;
    st->sd_lut_active      = cfg->sd_lut_active ? 1u : 0u;
    st->lut_all_styles     = cfg->lut_all_styles ? 1u : 0u;
    st->lut_hotkey         = (cfg->lut_hotkey <= 3u) ? cfg->lut_hotkey : 1u;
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
    st->af_box_osd_hide    = (cfg->af_afs_mode & (1u << 6)) ? 1u : 0u;
    for (uint32_t i = 0u; i < CC_VID_FAV_BYTES; ++i) st->vid_fav_mask[i] = cfg->vid_fav_mask[i];
    st->burst_afc_mode     = (cfg->burst_afc_mode & 3u) % 3u;
    st->burst_eshut_sound  = (cfg->burst_afc_mode & (1u << 4)) ? 1u : 0u;
    st->burst_6k_boost     = cfg->burst_6k_boost ? 1u : 0u;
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
    if (g_saving_cfg) return 0;
    g_saving_cfg = 1u;
    CcDiskCfg cfg;
    cc_state_to_disk(st, &cfg);
    int ok = (pmgr_api_fs_write_file("A:\\S5_CC.CFG", (const uint8_t *)&cfg, sizeof(CcDiskCfg)) ||
              pmgr_api_fs_write_file("B:\\S5_CC.CFG", (const uint8_t *)&cfg, sizeof(CcDiskCfg)));
    g_saving_cfg = 0u;
    if (ok) {
        st->dirty = 0u;
        st->cfg_save_err = 0u;
        st->save_count++;
        st->toast_code = 1u;
        st->toast_ticks = 90u;
        return 1;
    }
    st->cfg_save_err = 1u;
    st->toast_code = 2u;
    st->toast_ticks = 90u;
    return 0;
}

static void cc_apply_all_plugins(volatile CcState *st) {
    pmgr_sync_all_plugins(st);
    g_cached_ui_valid = 0u;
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
    st->toast_code = 3u;
    st->toast_ticks = 90u;
    cc_apply_all_plugins(st);
    (void)cc_save_cfg_to_sd(st); /* Persist factory-reset clean state to SD too */
}

/* ---- Entry Point & Boot Autoload ---- */
static void cc_boot_autoload_once(volatile S5ModTable *tbl, volatile CcState *st) {
    pmgr_init_api(tbl, st);
    (void)cc_load_cfg_from_sd(st);
    st->live_photo_mode = 0u;
    cc_apply_all_plugins(st);
}

static void cc_open_from_setup_menu(void) {
    volatile CcState *st = cc_get_state();
    st->visible = CC_VIS_MENU;
    st->cursor = 0u;
    st->scroll_top = 0u;
    g_cached_ui_valid = 0u;
    cc_apply_all_plugins(st);
}

static int cc_fn_lut_select_handler(void) {
    volatile CcState *st = cc_get_state();
    if (!st->lut_hotkey)
        return 0;
    if (st->visible == CC_VIS_LUT_BAR) {
        st->visible = CC_VIS_OFF;
        cc_lut_bar_preview(st->lut_slot);
    } else {
        st->visible = CC_VIS_LUT_BAR;
        st->lut_bar_cursor = st->lut_slot;
    }
    g_cached_ui_valid = 0u;
    return 1;
}

static int cc_lv_style_gate(uint32_t style) {
    volatile CcState *st = cc_get_state();
    /* Bug 4 Fix (v1.1.1-beta): ONLY return 1 when an active 0xBEEF,1 hardware table
     * is actually packed & enabled! Never return 1 merely because lut_all_styles == 1
     * when lut_slot == 0, which previously forced Panasonic's AVIO 3D-LUT ON with stale
     * Slot 1 data and caused spontaneous bizarre color shifts persisting until battery pull! */
    if (st->lv_lut_beef_ready & 0x02u)
        return 1; /* False Color active */
    if ((st->lv_lut_beef_ready & 0x01u) &&
        (st->lut_all_styles || st->color_engine_mode == 1u || st->lut_style_bind))
        return 1;
    typedef int (*orig_fn)(uint32_t);
    return ((orig_fn)(uintptr_t)0x066A07F5u)(style);
}

/* ---- Row Action Dispatch (delta = -1 left / +1 right / 0 toggle) ---- */
static void cc_adjust_item(volatile CcState *st, uint8_t page, uint8_t row, int delta) {
    int step = (delta == 0) ? 1 : delta;
    if (page == 0u) {
        switch (row) {
            case 0u: st->video_unlock      ^= 1u; break;
            case 1u: st->video_unlimit_rec ^= 1u; break;
            case 2u: st->video_3k_og        = (uint8_t)((st->video_3k_og + 4 + step) % 4); break;
            case 3u: st->video_true24p     ^= 1u; break;
            case 4u: st->video_s35_48p     ^= 1u; break;
            case 5u: st->video_alli        ^= 1u; break;
            case 6u: st->video_sq10bit     ^= 1u; break;
            case 7u: st->video_hevc_mode    = (uint8_t)((st->video_hevc_mode + 3 + step) % 3); break;
            case 8u: st->video_desqueeze    = (uint8_t)((st->video_desqueeze + 3 + step) % 3); break;
            case 9u: st->video_hdmi_mode    = (uint8_t)((st->video_hdmi_mode + 3 + step) % 3); break;
            case 10u: st->video_lpcm24     ^= 1u; break;
            case 11u: st->cinema_mode      ^= 1u; break;
            case 12u: st->video_3dnr_off   ^= 1u; break;
            case 13u: st->video_menu_preset = (uint8_t)((st->video_menu_preset + 4 + step) % 4); break;
            case 14u:
                st->visible = CC_VIS_VID_FAV;
                if (st->vid_fav_cursor >= CC_VID_CAT_COUNT) st->vid_fav_cursor = 0u;
                g_cached_ui_valid = 0u;
                return;
            default: break;
        }
    } else if (page == 1u) {
        switch (row) {
            case 0u: st->af_enhance_mode   = (uint8_t)((st->af_enhance_mode   + 4 + step) % 4); break;
            case 1u: st->af_damping_lvl    = (uint8_t)((st->af_damping_lvl    + 3 + step) % 3); break;
            case 2u: st->af_afs_mode       = (uint8_t)((st->af_afs_mode       + 4 + step) % 4); break;
            case 3u: st->af_cdnn_sd_en     = (uint8_t)((st->af_cdnn_sd_en     + 11 + step) % 11); break;
            case 4u: st->af_box_osd_hide  ^= 1u; break;
            case 5u: st->af_touch_track_en = (uint8_t)((st->af_touch_track_en + 3 + step) % 3); break;
            default: break;
        }
    } else if (page == 2u) {
        switch (row) {
            case 0u: st->hhrs_mode          ^= 1u; break;
            case 1u: st->hhrs_ext_exp       ^= 1u; break;
            case 2u: st->burst_hplus_dial2  ^= 1u; break;
            case 3u: st->burst_es_mode       = (uint8_t)((st->burst_es_mode  + 3 + step) % 3); break;
            case 4u: st->burst_afc_mode      = (uint8_t)((st->burst_afc_mode + 3 + step) % 3); break;
            case 5u: st->burst_bracket_fast ^= 1u; break;
            case 6u: st->burst_eshut_sound  ^= 1u; break;
            case 7u: st->burst_6k_boost     ^= 1u; break;
            case 8u: st->livend_mode         = (uint8_t)((st->livend_mode    + 5 + step) % 5); break;
            case 9u: st->timelapse_ae       ^= 1u; break;
            case 10u: st->dualiso_mode       = (uint8_t)((st->dualiso_mode   + 3 + step) % 3); break;
            case 11u:
                if (delta == 0 && st->hzoom_step > 0u) st->hzoom_step = 0u;
                else st->hzoom_step = (uint8_t)((st->hzoom_step + 21 + step) % 21);
                break;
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
            case 9u: st->lut_hotkey       = (uint8_t)((st->lut_hotkey + 4 + step) % 4); break;
            case 10u: st->film_stock_idx   = (uint8_t)((st->film_stock_idx + 8 + step) % 8); break;
            case 11u: st->polaroid_frame   = (uint8_t)((st->polaroid_frame + 3 + step) % 3); break;
            case 12u: st->beauty_mode      = (uint8_t)((st->beauty_mode + 4 + step) % 4); break;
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
                    g_pending_ttl_val = nxt;
                    st->visible = CC_VIS_HSS_WARN;
                    g_cached_ui_valid = 0u;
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
            g_cached_ui_valid = 0u;
            return;
        } else if (row == 10u) {
            (void)cc_load_cfg_from_sd(st);
            st->toast_code = 5u;
            st->toast_ticks = 90u;
        } else if (row == 11u) {
            st->visible = CC_VIS_RESET_CONF;
            g_cached_ui_valid = 0u;
            return;
        }
    }
    st->dirty = 1u;
    cc_apply_all_plugins(st);
}

/* ---- Input Handling: Half-Press Shutter Instant Exit + 3 Dials + D-Pad + Rear Touch ---- */
static inline uint8_t cc_visible_rows_count(void) {
    return (g_ui_fh >= 740) ? 7u : 6u; /* EVF 1024x768 cleanly fits 7 rows; LCD 960x640 fits 6 spacious rows */
}

static void cc_move_cursor(volatile CcState *st, int dir) {
    uint8_t cnt = k_page_rows[st->page];
    if (cnt == 0u) return;
    int next = (int)st->cursor + dir;
    if (next < 0) next = (int)cnt - 1;
    if (next >= (int)cnt) next = 0;
    st->cursor = (uint8_t)next;
    uint8_t vis = cc_visible_rows_count();
    if (st->cursor < st->scroll_top) st->scroll_top = st->cursor;
    if (st->cursor >= st->scroll_top + vis) st->scroll_top = (uint8_t)(st->cursor - vis + 1u);
}

static void cc_switch_page(volatile CcState *st, int dir) {
    st->prev_page = st->page;
    int p = ((int)st->page + (int)CC_PAGE_COUNT + dir) % (int)CC_PAGE_COUNT;
    st->page = (uint8_t)p;
    st->cursor = 0u;
    st->scroll_top = 0u;
    st->anim_phase = 0u;
}

static void cc_vid_fav_move(volatile CcState *st, int dir) {
    int next = (int)st->vid_fav_cursor + dir;
    if (next < 0) next = (int)CC_VID_CAT_COUNT - 1;
    if (next >= (int)CC_VID_CAT_COUNT) next = 0;
    st->vid_fav_cursor = (uint8_t)next;
    uint8_t vis = cc_visible_rows_count();
    if (st->vid_fav_cursor < st->vid_fav_scroll) st->vid_fav_scroll = st->vid_fav_cursor;
    if (st->vid_fav_cursor >= st->vid_fav_scroll + vis) st->vid_fav_scroll = (uint8_t)(st->vid_fav_cursor - vis + 1u);
}

static void cc_vid_fav_jump_group(volatile CcState *st, int dir) {
    static const uint8_t k_grp_start[7] = { 0u, 2u, 40u, 6u, 14u, 22u, 32u };
    uint8_t cur_g = k_s5_vid_catalog[st->vid_fav_cursor % CC_VID_CAT_COUNT].group;
    uint8_t nxt_g = (uint8_t)(((int)cur_g + 7 + dir) % 7);
    uint8_t vis = cc_visible_rows_count();
    st->vid_fav_cursor = k_grp_start[nxt_g];
    st->vid_fav_scroll = k_grp_start[nxt_g];
    if (st->vid_fav_scroll + vis > CC_VID_CAT_COUNT) st->vid_fav_scroll = (uint8_t)(CC_VID_CAT_COUNT - vis);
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
    uint32_t b0 = state ? state[1] : 0u;
    uint32_t rising = b0 & ~g_prev_raw_b0;
    g_prev_raw_b0 = b0;

    /* 1. Half/Full shutter press -> immediately exit Control Center / LUT Bar */
    if ((b0 & 0x300u) && st->visible != CC_VIS_OFF) {
        if (st->visible == CC_VIS_LUT_BAR)
            cc_lut_bar_preview(st->lut_slot);
        if (st->dirty) g_pending_autosave = 1u;
        st->visible = CC_VIS_OFF;
    }

    /* 2. Direct physical LUT Quick Bar hotkey in clean LiveView (works on EVERY Photo Style!):
     *    lut_hotkey == 1: Front lens-side Fn2 (0x00100000) + native Fn "LUT Select"
     *    lut_hotkey == 2: Rear Fn1/Del (0x00000080, clean LiveView ONLY) + native Fn "LUT Select" */
    uint32_t hk_bit = 0u;
    if (st->lut_hotkey == 1u) hk_bit = CC_RAW_KEY_FN2;
    else if (st->lut_hotkey == 2u) hk_bit = CC_RAW_KEY_FN1_DEL;

    if (hk_bit != 0u) {
        if (rising & hk_bit) {
            if (st->visible == CC_VIS_LUT_BAR) {
                st->visible = CC_VIS_OFF;
                cc_lut_bar_preview(st->lut_slot);
                g_cached_ui_valid = 0u;
                g_hotkey_swallow_bit = hk_bit;
            } else if (st->visible == CC_VIS_OFF && cc_is_clean_liveview()) {
                st->visible = CC_VIS_LUT_BAR;
                st->lut_bar_cursor = st->lut_slot;
                g_cached_ui_valid = 0u;
                g_hotkey_swallow_bit = hk_bit;
            }
        }
        /* Keep swallowing the same physical button bit until released so stock Fn doesn't collide */
        if (g_hotkey_swallow_bit) {
            if (b0 & g_hotkey_swallow_bit) {
                if (state) ((uint32_t *)state)[1] &= ~g_hotkey_swallow_bit;
            } else {
                g_hotkey_swallow_bit = 0u;
            }
        }
    } else {
        g_hotkey_swallow_bit = 0u;
    }

    /* 3. Flush deferred auto-save safely OUTSIDE eglSwapBuffers (GPU thread) & OUTSIDE native menus */
    if (g_pending_autosave && st->visible == CC_VIS_OFF && !(b0 & 0x300u) && cc_is_clean_liveview()) {
        g_pending_autosave = 0u;
        if (st->dirty) (void)cc_save_cfg_to_sd(st);
    }

    /* 4. Bug 2 Fix: Rate-limit plugin tick & NEVER run live code-patching/ICIALLUIS while native menu is open */
    if ((++g_raw_tick_div & 7u) == 0u && st->visible == CC_VIS_OFF && cc_is_clean_liveview()) {
        pmgr_tick_all(st);
    }
}

/* Native UI Event Hook @ 0x066BEEA6 (returns 1 to consume, 0 to pass through to camera) */
static int cc_ui_event_hook(uint32_t event, uint32_t param, uint32_t extra) {
    (void)extra;
    volatile CcState *st = cc_get_state();
    if (st->visible == CC_VIS_OFF)
        return 0;
    /* Safety guard (Bug 2): if LUT Quick Bar was open and camera transitioned to native menu/Playback,
     * auto-close LUT Bar immediately and pass the event cleanly to Panasonic's native UI! */
    if (st->visible == CC_VIS_LUT_BAR && !cc_is_clean_liveview()) {
        st->visible = CC_VIS_OFF;
        cc_lut_bar_preview(st->lut_slot);
        return 0;
    }
    if (event != 0x0F000002u)
        return 0;

    uint32_t key = param & 0xFFu;
    uint32_t act = (param >> 16) & 0xFFFFu;

    /* Half-press / full-press shutter -> auto-save dirty config & instant exit to shooting! */
    if (key == 0u || key == 1u) {
        if (st->visible == CC_VIS_LUT_BAR)
            cc_lut_bar_preview(st->lut_slot);
        if (st->dirty) {
            (void)cc_save_cfg_to_sd(st);
            g_pending_autosave = 0u;
        }
        st->visible = CC_VIS_OFF;
        return 0;
    }
    if (act == 2u) return 1; /* ignore release */

    if (st->visible == CC_VIS_HELP_POPUP) {
        if (key == 9u || key == 7u || key == 0x48u || key == 8u || key == 10u) {
            st->visible = CC_VIS_MENU;
        }
        return 1;
    }

    if (st->visible == CC_VIS_VID_FAV) {
        switch (key) {
            case 5u: case 0x60u: case 0x0Eu: cc_vid_fav_move(st, -1); return 1;
            case 6u: case 0x61u: case 0x0Fu: cc_vid_fav_move(st, +1); return 1;
            case 3u: case 0x5Eu: case 0x1Eu: case 0x10u: case 0x2Cu: cc_vid_fav_jump_group(st, -1); return 1;
            case 4u: case 0x5Fu: case 0x1Fu: case 0x11u: case 0x2Du: cc_vid_fav_jump_group(st, +1); return 1;
            case 7u: case 0x48u: {
                uint8_t idx = st->vid_fav_cursor % CC_VID_CAT_COUNT;
                st->vid_fav_mask[idx >> 3] ^= (uint8_t)(1u << (idx & 7u));
                st->dirty = 1u;
                cc_apply_all_plugins(st);
                return 1;
            }
            case 9u:
                st->video_menu_preset = (st->video_menu_preset == 1u) ? 0u : 1u;
                st->dirty = 1u;
                cc_apply_all_plugins(st);
                return 1;
            case 8u: case 10u:
                st->visible = CC_VIS_MENU;
                return 1;
            default:
                return 1;
        }
    }

    if (st->visible == CC_VIS_RESET_CONF) {
        if (key == 7u || key == 0x48u) cc_reset_all_factory(st);
        else if (key == 8u || key == 10u) st->visible = CC_VIS_MENU;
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

    if (st->visible == CC_VIS_LUT_BAR) {
        if (key == 3u || key == 0x5Eu || key == 0x0Eu || key == 0x10u || key == 0x1Eu || key == 0x2Cu) {
            st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 16u) % 17u);
            cc_lut_bar_preview(st->lut_bar_cursor);
        } else if (key == 4u || key == 0x5Fu || key == 0x0Fu || key == 0x11u || key == 0x1Fu || key == 0x2Du) {
            st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 1u) % 17u);
            cc_lut_bar_preview(st->lut_bar_cursor);
        } else if (key == 7u || key == 0x48u) {
            st->lut_slot = st->lut_bar_cursor;
            st->sd_lut_active = (st->lut_slot == 16u) ? 1u : 0u;
            st->color_engine_mode = 0u;
            st->dirty = 1u;
            cc_apply_all_plugins(st);
            (void)cc_save_cfg_to_sd(st);
            st->visible = CC_VIS_OFF;
        } else if (key == 8u || key == 10u || key == 0x17u) {
            st->visible = CC_VIS_OFF;
            cc_lut_bar_preview(st->lut_slot);
        }
        return 1;
    }

    /* Full LumiPrism Menu Key Map (Verified Real DC-S5 Hardware):
     * Up/Down (5/6, 0x60/0x61) & Rear Control Wheel (0x0E/0x0F) -> Move Cursor Up/Down
     * Left/Right (3/4, 0x5E/0x5F) & SET (7/0x48) -> Adjust / Toggle Value
     * Front Dial (0x1E/0x1F) & Rear Top Dial (0x10/0x11) -> Switch Category Page */
    switch (key) {
        case 5u: case 0x60u: case 0x0Eu: cc_move_cursor(st, -1); return 1;
        case 6u: case 0x61u: case 0x0Fu: cc_move_cursor(st, +1); return 1;
        case 3u: case 0x5Eu: cc_adjust_item(st, st->page, st->cursor, -1); return 1;
        case 4u: case 0x5Fu: cc_adjust_item(st, st->page, st->cursor, +1); return 1;
        case 7u: case 0x48u: cc_adjust_item(st, st->page, st->cursor, 0); return 1;
        case 9u: st->visible = CC_VIS_HELP_POPUP; return 1;
        case 0x1Eu: case 0x10u: case 0x1Au: case 0x2Cu: cc_switch_page(st, -1); return 1;
        case 0x1Fu: case 0x11u: case 0x1Bu: case 0x2Du: cc_switch_page(st, +1); return 1;
        case 8u: case 10u:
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
 * - FIXED polarity: cc_is_evf_active() is 0 on Rear LCD (0x08C98790 == 1) and 1 on EVF (== 2)!
 * - Supports both 640x480 normalized touch packets AND direct LCD pixel packets cleanly.
 * - Native-like continuous finger-stay-on-screen gliding on sidebar, option list, value sliders & tabs.
 * - LiveView Zero-Conflict Touch AF:
 *     * af_touch_track_en == 0 (default): NEVER intercepts ANY LiveView tap -> 100% stock Touch AF!
 *     * af_touch_track_en == 1: ONLY intercepts taps on secondary AI boxes when >=2 subjects exist!
 *     * af_touch_track_en == 2: Explicit opt-in arbitrary Tap-to-Track! */
static int cc_rear_touch_hook(uint16_t *packet) {
    volatile CcState *st = cc_get_state();
    if (!packet)
        return 0;

    int32_t vfw = (g_ui_fw > 0) ? g_ui_fw : 960;
    int32_t vfh = (g_ui_fh > 0) ? g_ui_fh : 640;
    int32_t rx_raw = (int32_t)packet[0];
    int32_t ry_raw = (int32_t)packet[1];
    int32_t tx, ty;
    if (rx_raw <= 640 && ry_raw <= 480) {
        tx = (rx_raw * vfw) / 640;
        ty = (ry_raw * vfh) / 480;
    } else {
        tx = (rx_raw < vfw) ? rx_raw : (vfw - 1);
        ty = (ry_raw < vfh) ? ry_raw : (vfh - 1);
    }
    uint16_t touch_state = packet[4]; /* +8: 1=down, 2=up, 3=move/slide */

    /* ---- LiveView Mode (Menu Closed) ---- */
    if (st->visible == CC_VIS_OFF) {
        g_touch_zone = 0u;
        /* Default mode 0 = Stock Touch AF (0 conflict — pass every tap straight to camera!) */
        if (st->af_touch_track_en == 0u)
            return 0;
        if (cc_is_evf_active() || !cc_is_clean_liveview())
            return 0;
        if (touch_state != 1u)
            return 0;

        volatile S5AfLiveBus *bus = (volatile S5AfLiveBus *)(uintptr_t)S5_AF_LIVE_BUS_ADDR;
        if (bus->magic != S5_AF_LIVE_MAGIC)
            return 0;

        /* 1. Tap on top-right [解除锁选 / 取消追焦] pill clears manual lock / arbitrary track */
        if (bus->mode_state >= 2u && g_af_cancel_x1 > g_af_cancel_x0 &&
            tx >= g_af_cancel_x0 && tx <= g_af_cancel_x1 &&
            ty >= g_af_cancel_y0 && ty <= g_af_cancel_y1) {
            bus->tap_cmd = S5_AF_TCMD_CLEAR;
            bus->tap_seq++;
            return 1;
        }

        uint16_t iw = (bus->img_w >= 128u && bus->img_w <= 1920u) ? bus->img_w : 384u;
        uint16_t ih = (bus->img_h >= 96u  && bus->img_h <= 1280u) ? bus->img_h : 256u;
        int32_t ax = (tx * (int32_t)iw) / vfw;
        int32_t ay = (ty * (int32_t)ih) / vfh;

        /* 2. Mode 1 (Multi-Subject Only): ONLY intercept taps landing inside a SECONDARY (non-active)
         *    AI box when >= 2 AI subjects are visible! Single-subject & blank-area taps go to stock Touch AF! */
        uint8_t n = (bus->box_cnt <= S5_AF_MAX_BOXES) ? bus->box_cnt : S5_AF_MAX_BOXES;
        if (st->af_touch_track_en == 1u) {
            if (g_af_stale_ticks <= 24u && n >= 2u) {
                for (uint8_t i = 0u; i < n; ++i) {
                    if ((bus->boxes[i].flags & S5_AF_BFLAG_ACTIVE) != 0u) continue; /* leave primary alone */
                    int32_t x1 = (int32_t)bus->boxes[i].x1 - 10, y1 = (int32_t)bus->boxes[i].y1 - 10;
                    int32_t x2 = (int32_t)bus->boxes[i].x2 + 10, y2 = (int32_t)bus->boxes[i].y2 + 10;
                    if (ax >= x1 && ax <= x2 && ay >= y1 && ay <= y2) {
                        bus->tap_x   = (uint16_t)((ax < 0) ? 0 : ((ax >= (int32_t)iw) ? (int32_t)iw - 1 : ax));
                        bus->tap_y   = (uint16_t)((ay < 0) ? 0 : ((ay >= (int32_t)ih) ? (int32_t)ih - 1 : ay));
                        bus->tap_cmd = S5_AF_TCMD_TAP;
                        bus->tap_seq++;
                        return 1;
                    }
                }
            }
            return 0; /* Stock Touch AF handles everything else with 0 conflict! */
        }

        /* 3. Mode 2 (Explicit Opt-In Arbitrary Tap-to-Track): tap any subject or arbitrary object */
        bus->tap_x   = (uint16_t)((ax < 0) ? 0 : ((ax >= (int32_t)iw) ? (int32_t)iw - 1 : ax));
        bus->tap_y   = (uint16_t)((ay < 0) ? 0 : ((ay >= (int32_t)ih) ? (int32_t)ih - 1 : ay));
        bus->tap_cmd = S5_AF_TCMD_TAP;
        bus->tap_seq++;
        return 1;
    }

    /* ---- LumiPrism Menu Open: Block Touch ONLY when Eye-at-EVF (0x08C98790 == 2)! ---- */
    if (cc_is_evf_active()) {
        g_touch_zone = 0u;
        return 1;
    }

    if (touch_state == 2u || touch_state == 0u) {
        g_touch_zone = 0u;
        return 1;
    }

    /* Continuous finger-stay-on-screen SLIDE handling (touch_state == 3) */
    if (touch_state == 3u) {
        if (g_touch_zone == 1u && st->visible == CC_VIS_MENU) {
            for (uint32_t i = 0u; i < g_touch_region_cnt; ++i) {
                const CcTouchRegion *r = &g_touch_regions[i];
                if (r->action == 1u && ty >= r->y0 && ty < r->y1 && tx < r->x1 + 48) {
                    uint8_t np = r->param % CC_PAGE_COUNT;
                    if (np != st->page) {
                        st->prev_page = st->page;
                        st->page = np;
                        st->cursor = 0u;
                        st->scroll_top = 0u;
                    }
                    break;
                }
            }
        } else if (g_touch_zone == 2u && st->visible == CC_VIS_MENU) {
            uint8_t total_rows = k_page_rows[st->page];
            uint8_t vis = cc_visible_rows_count();
            if (total_rows > vis) {
                int32_t dy = ty - g_touch_drag_y;
                if (dy <= -34) {
                    cc_move_cursor(st, +1);
                    g_touch_drag_y = ty;
                } else if (dy >= 34) {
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
            int32_t dx = tx - g_touch_drag_x;
            if (dx >= 34) {
                cc_adjust_item(st, st->page, g_touch_active_row, +1);
                g_touch_drag_x = tx;
            } else if (dx <= -34) {
                cc_adjust_item(st, st->page, g_touch_active_row, -1);
                g_touch_drag_x = tx;
            }
        } else if (g_touch_zone == 4u && st->visible == CC_VIS_VID_FAV) {
            static const uint8_t k_gs[7] = { 0u, 2u, 40u, 6u, 14u, 22u, 32u };
            uint8_t vis = cc_visible_rows_count();
            for (uint32_t i = 0u; i < g_touch_region_cnt; ++i) {
                const CcTouchRegion *r = &g_touch_regions[i];
                if (r->action == 10u && tx >= r->x0 && tx < r->x1) {
                    uint8_t g = r->param % 7u;
                    if (k_s5_vid_catalog[st->vid_fav_cursor % CC_VID_CAT_COUNT].group != g) {
                        st->vid_fav_cursor = k_gs[g];
                        st->vid_fav_scroll = k_gs[g];
                        if (st->vid_fav_scroll + vis > CC_VID_CAT_COUNT)
                            st->vid_fav_scroll = (uint8_t)(CC_VID_CAT_COUNT - vis);
                    }
                    break;
                }
            }
        } else if (g_touch_zone == 5u && st->visible == CC_VIS_VID_FAV) {
            int32_t dy = ty - g_touch_drag_y;
            if (dy <= -34) { cc_vid_fav_move(st, +1); g_touch_drag_y = ty; }
            else if (dy >= 34) { cc_vid_fav_move(st, -1); g_touch_drag_y = ty; }
        } else if (g_touch_zone == 6u && st->visible == CC_VIS_LUT_BAR) {
            int32_t dx = tx - g_touch_drag_x;
            if (dx >= 36) {
                st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 1u) % 17u);
                cc_lut_bar_preview(st->lut_bar_cursor);
                g_touch_drag_x = tx;
            } else if (dx <= -36) {
                st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 16u) % 17u);
                cc_lut_bar_preview(st->lut_bar_cursor);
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

    if (st->visible == CC_VIS_HELP_POPUP) {
        st->visible = CC_VIS_MENU;
        return 1;
    }

    if (st->visible == CC_VIS_LUT_BAR) {
        for (uint32_t i = 0u; i < g_touch_region_cnt; ++i) {
            const CcTouchRegion *r = &g_touch_regions[i];
            if (tx >= r->x0 && tx < r->x1 && ty >= r->y0 && ty < r->y1) {
                if (r->action == 6u) {
                    st->lut_slot = st->lut_bar_cursor;
                    st->sd_lut_active = (st->lut_slot == 16u) ? 1u : 0u;
                    st->color_engine_mode = 0u;
                    st->dirty = 1u;
                    cc_apply_all_plugins(st);
                    st->visible = CC_VIS_OFF;
                } else if (r->action == 5u) {
                    st->visible = CC_VIS_OFF;
                    cc_lut_bar_preview(st->lut_slot);
                } else if (r->action == 3u) {
                    st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 16u) % 17u);
                    cc_lut_bar_preview(st->lut_bar_cursor);
                    g_touch_zone = 6u;
                } else if (r->action == 4u) {
                    st->lut_bar_cursor = (uint8_t)((st->lut_bar_cursor + 1u) % 17u);
                    cc_lut_bar_preview(st->lut_bar_cursor);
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

    for (int32_t i = (int32_t)g_touch_region_cnt - 1; i >= 0; --i) {
        const CcTouchRegion *r = &g_touch_regions[i];
        if (tx >= r->x0 && tx < r->x1 && ty >= r->y0 && ty < r->y1) {
            if (r->action == 1u) {
                uint8_t np = r->param % CC_PAGE_COUNT;
                if (np != st->page) {
                    st->prev_page = st->page;
                    st->page = np;
                    st->cursor = 0u;
                    st->scroll_top = 0u;
                }
                g_touch_zone = 1u;
            } else if (r->action == 2u) {
                st->cursor = r->param;
                cc_adjust_item(st, st->page, r->param, 0);
                g_touch_zone = 3u;
                g_touch_active_row = r->param;
            } else if (r->action == 12u) {
                if (st->cursor == r->param) cc_adjust_item(st, st->page, r->param, 0);
                else st->cursor = r->param;
                g_touch_zone = 2u;
                g_touch_active_row = r->param;
            } else if (r->action == 3u) {
                st->cursor = r->param;
                cc_adjust_item(st, st->page, r->param, -1);
                g_touch_zone = 3u;
                g_touch_active_row = r->param;
            } else if (r->action == 4u) {
                st->cursor = r->param;
                cc_adjust_item(st, st->page, r->param, +1);
                g_touch_zone = 3u;
                g_touch_active_row = r->param;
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
            } else if (r->action == 8u) {
                st->visible = (st->visible == CC_VIS_HELP_POPUP) ? CC_VIS_MENU : CC_VIS_HELP_POPUP;
            } else if (r->action == 9u) {
                uint8_t idx = r->param % CC_VID_CAT_COUNT;
                st->vid_fav_cursor = idx;
                st->vid_fav_mask[idx >> 3] ^= (uint8_t)(1u << (idx & 7u));
                st->dirty = 1u;
                cc_apply_all_plugins(st);
                g_touch_zone = 5u;
            } else if (r->action == 10u) {
                static const uint8_t k_gs[7] = { 0u, 2u, 40u, 6u, 14u, 22u, 32u };
                uint8_t vis = cc_visible_rows_count();
                uint8_t g = r->param % 7u;
                st->vid_fav_cursor = k_gs[g];
                st->vid_fav_scroll = k_gs[g];
                if (st->vid_fav_scroll + vis > CC_VID_CAT_COUNT) st->vid_fav_scroll = (uint8_t)(CC_VID_CAT_COUNT - vis);
                g_touch_zone = 4u;
            } else if (r->action == 11u) {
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

/* ---- Rendering Engine: Hardware RGB565 Strip Rasterizer + Persistent VGImage (1 GPU call/frame!) ---- */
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

/* Zero-VFP fast 4-level alpha blend in RGB565 (a2 = 1 -> 33%, 2 -> 67%, 3 -> 100%) */
static inline uint16_t cc_blend565_2bpp(uint16_t bg, uint16_t fg, uint32_t a2) {
    if (a2 >= 3u) return fg;
    uint32_t br = (bg >> 11) & 0x1Fu, bgc = (bg >> 5) & 0x3Fu, bb = bg & 0x1Fu;
    uint32_t fr = (fg >> 11) & 0x1Fu, fgc = (fg >> 5) & 0x3Fu, fb = fg & 0x1Fu;
    uint32_t r, g, b;
    if (a2 == 2u) { /* ~67% fg + 33% bg -> (fg*5 + bg*3 + 4) >> 3 */
        r = (fr * 5u + br * 3u + 4u) >> 3;
        g = (fgc * 5u + bgc * 3u + 4u) >> 3;
        b = (fb * 5u + bb * 3u + 4u) >> 3;
    } else {        /* ~33% fg + 67% bg -> (fg*3 + bg*5 + 4) >> 3 */
        r = (fr * 3u + br * 5u + 4u) >> 3;
        g = (fgc * 3u + bgc * 5u + 4u) >> 3;
        b = (fb * 3u + bb * 5u + 4u) >> 3;
    }
    return (uint16_t)((r << 11) | (g << 5) | b);
}

/* Rasterize a single 2bpp antialiased glyph clipped to strip [band_y .. band_y + band_h)
 * into g_fb_strip (stored bottom-up so positive stride fw*2 uploads directly to OpenVG!) */
static void cc_strip_draw_glyph_2bpp(int32_t fw, int32_t band_y, int32_t band_h,
                                     int32_t gx, int32_t gy, const uint8_t *gdata,
                                     int32_t gw, uint32_t gstride, uint16_t fg565) {
    (void)gw;
    int32_t r0 = band_y - gy;
    if (r0 < 0) r0 = 0;
    int32_t r1 = (band_y + band_h) - gy;
    if (r1 > (int32_t)CC_FONT_CELL_H) r1 = (int32_t)CC_FONT_CELL_H;
    if (r0 >= r1) return;

    for (int32_t r = r0; r < r1; ++r) {
        int32_t sy = (gy + r) - band_y; /* 0..band_h-1 top-down */
        int32_t dst_row = (band_h - 1) - sy; /* bottom-up for OpenVG */
        uint16_t *dst = &g_fb_strip[dst_row * fw];
        const uint8_t *src = gdata + (uint32_t)r * gstride;
        for (uint32_t b = 0u; b < gstride; ++b) {
            uint8_t byte = src[b];
            if (!byte) continue;
            int32_t bx = gx + (int32_t)(b * 4u);
            for (int32_t k = 0; k < 4; ++k) {
                uint32_t a2 = (uint32_t)((byte >> (6 - k * 2)) & 3u);
                if (!a2) continue;
                int32_t px = bx + k;
                if (px >= 0 && px < fw) {
                    dst[px] = cc_blend565_2bpp(dst[px], fg565, a2);
                }
            }
        }
    }
}

static void cc_strip_draw_text(int32_t fw, int32_t band_y, int32_t band_h,
                               int32_t x, int32_t y_top, const char *utf8, uint16_t fg565) {
    if (!utf8) return;
    if (y_top + (int32_t)CC_FONT_CELL_H <= band_y || y_top >= band_y + band_h) return;
    int32_t cx = x;
    const uint8_t *s = (const uint8_t *)utf8;
    while (*s && cx < fw) {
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
            if (cx + (int32_t)CC_FONT_ASCII_W > 0) {
                cc_strip_draw_glyph_2bpp(fw, band_y, band_h, cx, y_top,
                                         k_cc_font_ascii_aa[cp - 0x20u],
                                         (int32_t)CC_FONT_ASCII_W, CC_FONT_ASCII_STRIDE, fg565);
            }
            cx += (int32_t)CC_FONT_ASCII_W;
        } else if (cp <= 0xFFFFu) {
            if (cx + (int32_t)CC_FONT_CJK_W > 0) {
                int gi = cc_find_cjk_glyph((uint16_t)cp);
                if (gi >= 0) {
                    cc_strip_draw_glyph_2bpp(fw, band_y, band_h, cx, y_top,
                                             k_cc_font_cjk_aa[gi],
                                             (int32_t)CC_FONT_CJK_W, CC_FONT_CJK_STRIDE, fg565);
                }
            }
            cx += (int32_t)CC_FONT_CJK_W + 1;
        }
    }
}

/* Direct single-badge RGB565 hardware blit for LiveView HUD pills (1 vgWritePixels call per badge!) */
static void cc_hud_badge(int32_t sh, int32_t x, int32_t y_top, int32_t w, int32_t h,
                         CcRgba bg, CcRgba bar_col, const char *text, CcRgba txt_col) {
    if (w <= 0 || h <= 0 || w > 512 || h > 40) return;
    int32_t vg_y = sh - y_top - h;
    if (vg_y < 0) return;
    /* Use g_fb_strip (32 KB >= 512*32*2) for fast single-blit antialiased HUD chip! */
    int32_t ch = (h > 32) ? 32 : h;
    uint16_t bg565 = bg.rgb565;
    uint16_t bar565 = bar_col.rgb565;
    for (int32_t r = 0; r < ch; ++r) {
        uint16_t *row = &g_fb_strip[r * w];
        for (int32_t c = 0; c < w; ++c) {
            row[c] = (c < 5) ? bar565 : bg565;
        }
    }
    int32_t ty_off = (ch - (int32_t)CC_FONT_CELL_H) / 2;
    if (ty_off < 0) ty_off = 0;
    cc_strip_draw_text(w, 0, ch, 12, ty_off, text, txt_col.rgb565);
    mod_dcache_clean((uint32_t)(uintptr_t)g_fb_strip, (uint32_t)(w * ch * 2));
    cc_vg_write_pixels_fn p_wp = (cc_vg_write_pixels_fn)(uintptr_t)CC_FN_VG_WRITE_PIXELS;
    p_wp(g_fb_strip, w * 2, CC_VG_FMT_sRGB_565, x, sh - y_top - ch, w, ch);
}

static void cc_rect(int32_t sh, int32_t x, int32_t y_top, int32_t w, int32_t h, CcRgba col) {
    if (w <= 0 || h <= 0) return;
    if (g_use_strip_buf) {
        if (g_cmd_cnt < CC_MAX_DRAW_CMDS) {
            CcDrawCmd *c = &g_cmds[g_cmd_cnt++];
            c->type = CC_CMD_RECT;
            c->col565 = col.rgb565;
            c->x = (int16_t)x; c->y = (int16_t)y_top;
            c->w = (int16_t)w; c->h = (int16_t)h;
        }
        return;
    }
    cc_set_vg_color(col);
    cc_vg_clear_fn p_clear = (cc_vg_clear_fn)(uintptr_t)CC_FN_VG_CLEAR;
    int32_t vg_y = sh - y_top - h;
    if (vg_y < 0) { h += vg_y; vg_y = 0; }
    if (h > 0) p_clear(x, vg_y, w, h);
}

static void cc_draw_text(int32_t sh, int32_t x, int32_t y_top, const char *utf8, CcRgba col) {
    if (!utf8 || !*utf8) return;
    if (g_use_strip_buf) {
        if (g_cmd_cnt >= CC_MAX_DRAW_CMDS) return;
        uint32_t off = g_text_arena_used;
        uint32_t n = 0u;
        while (utf8[n] && (off + n + 1u) < CC_TEXT_ARENA_BYTES) {
            g_text_arena[off + n] = utf8[n];
            n++;
        }
        g_text_arena[off + n] = '\0';
        g_text_arena_used = off + n + 1u;
        CcDrawCmd *c = &g_cmds[g_cmd_cnt++];
        c->type = CC_CMD_TEXT;
        c->col565 = col.rgb565;
        c->x = (int16_t)x; c->y = (int16_t)y_top;
        c->w = (int16_t)off; c->h = (int16_t)CC_FONT_CELL_H;
        return;
    }
    /* Direct fallback for standalone LiveView HUD text */
    cc_hud_badge(sh, x, y_top, 380, 28, COL_HUD_BG, COL_HUD_BG, utf8, col);
}

static uint32_t cc_hash_display_list(int32_t fw, int32_t fh) {
    uint32_t h = 2166136261u;
    h = (h ^ (uint32_t)fw) * 16777619u;
    h = (h ^ (uint32_t)fh) * 16777619u;
    h = (h ^ g_cmd_cnt) * 16777619u;
    const uint32_t *cw = (const uint32_t *)g_cmds;
    uint32_t wc = (g_cmd_cnt * sizeof(CcDrawCmd)) >> 2;
    for (uint32_t i = 0u; i < wc; ++i) h = (h ^ cw[i]) * 16777619u;
    for (uint32_t i = 0u; i < g_text_arena_used; ++i) h = (h ^ (uint8_t)g_text_arena[i]) * 16777619u;
    return h;
}

static void cc_flush_menu_fb(int32_t sw, int32_t sh, int32_t fw, int32_t fh) {
    /* Ensure full physical surface outside [0..fw, 0..fh) is clean obsidian black (zero leak-through!) */
    if (fw < sw || fh < sh) {
        g_use_strip_buf = 0u;
        if (fh < sh) cc_rect(sh, 0, fh, sw, sh - fh, COL_BG);
        if (fw < sw) cc_rect(sh, fw, 0, sw - fw, fh, COL_BG);
    }

    uint32_t h = cc_hash_display_list(fw, fh);
    cc_vg_create_img_fn  p_create  = (cc_vg_create_img_fn)(uintptr_t)CC_FN_VG_CREATE_IMG;
    cc_vg_destroy_img_fn p_destroy = (cc_vg_destroy_img_fn)(uintptr_t)CC_FN_VG_DESTROY_IMG;
    cc_vg_img_subdata_fn p_subdata = (cc_vg_img_subdata_fn)(uintptr_t)CC_FN_VG_IMG_SUBDATA;
    cc_vg_set_pixels_fn  p_setpix  = (cc_vg_set_pixels_fn)(uintptr_t)CC_FN_VG_SET_PIXELS;
    cc_vg_write_pixels_fn p_wrpix  = (cc_vg_write_pixels_fn)(uintptr_t)CC_FN_VG_WRITE_PIXELS;

    /* Recreate persistent GPU VGImage ONLY when LCD <-> EVF dimensions change */
    if (g_menu_img != 0u && (g_menu_img_w != fw || g_menu_img_h != fh)) {
        p_destroy(g_menu_img);
        g_menu_img = 0u;
        g_cached_ui_valid = 0u;
    }
    if (g_menu_img == 0u) {
        g_menu_img = p_create(CC_VG_FMT_sRGB_565, fw, fh, CC_VG_QUAL_NONAA);
        if (g_menu_img != 0u) {
            g_menu_img_w = fw;
            g_menu_img_h = fh;
            g_cached_ui_valid = 0u;
        }
    }

    int32_t dst_vg_y = sh - fh;
    if (dst_vg_y < 0) dst_vg_y = 0;

    /* FAST PATH (59/60 frames!): Menu unchanged -> ONE SINGLE GPU BLIT CALL! Zero CPU work! */
    if (g_menu_img != 0u && g_cached_ui_valid && h == g_cached_ui_hash) {
        p_setpix(0, dst_vg_y, g_menu_img, 0, 0, fw, fh);
        return;
    }

    /* DIRTY FRAME: Rasterize in 16-row RGB565 antialiased strips (32 KB BSS) & upload to GPU */
    for (int32_t by = 0; by < fh; by += CC_STRIP_H) {
        int32_t bh = fh - by;
        if (bh > CC_STRIP_H) bh = CC_STRIP_H;
        /* Clear strip to COL_BG */
        uint16_t bg565 = COL_BG.rgb565;
        uint32_t npix = (uint32_t)(fw * bh);
        for (uint32_t i = 0u; i < npix; ++i) g_fb_strip[i] = bg565;

        for (uint32_t ci = 0u; ci < g_cmd_cnt; ++ci) {
            const CcDrawCmd *c = &g_cmds[ci];
            if (c->y + c->h <= by || c->y >= by + bh) continue;
            if (c->type == CC_CMD_RECT) {
                int32_t y0 = (c->y > by) ? c->y : by;
                int32_t y1 = ((c->y + c->h) < (by + bh)) ? (c->y + c->h) : (by + bh);
                int32_t x0 = (c->x > 0) ? c->x : 0;
                int32_t x1 = ((c->x + c->w) < fw) ? (c->x + c->w) : fw;
                if (x0 >= x1 || y0 >= y1) continue;
                uint16_t col = c->col565;
                for (int32_t y = y0; y < y1; ++y) {
                    int32_t dst_r = (bh - 1) - (y - by);
                    uint16_t *row = &g_fb_strip[dst_r * fw];
                    for (int32_t x = x0; x < x1; ++x) row[x] = col;
                }
            } else if (c->type == CC_CMD_TEXT) {
                cc_strip_draw_text(fw, by, bh, c->x, c->y, &g_text_arena[(uint16_t)c->w], c->col565);
            }
        }

        mod_dcache_clean((uint32_t)(uintptr_t)g_fb_strip, npix * 2u);
        int32_t img_y = fh - by - bh;
        if (g_menu_img != 0u) {
            p_subdata(g_menu_img, g_fb_strip, fw * 2, CC_VG_FMT_sRGB_565, 0, img_y, fw, bh);
        } else {
            p_wrpix(g_fb_strip, fw * 2, CC_VG_FMT_sRGB_565, 0, dst_vg_y + img_y, fw, bh);
        }
    }

    if (g_menu_img != 0u) {
        g_cached_ui_hash = h;
        g_cached_ui_valid = 1u;
        p_setpix(0, dst_vg_y, g_menu_img, 0, 0, fw, fh);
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

/* ---- Crystal-Clear Logical Item Titles & Value Labels ---- */
static void cc_get_item_text(const volatile CcState *st, uint8_t page, uint8_t row,
                             const char **out_label, char val_buf[36], int *out_is_on) {
    static const char *const k_off_on[2]    = { "关", "开" };
    static const char *const k_hevc[3]      = { "原厂", "265M高码", "MP4省卡" };
    static const char *const k_desq[3]      = { "关", "1.25x", "1.65x" };
    static const char *const k_hdmi[3]      = { "原厂", "录不断流", "锁1080p" };
    static const char *const k_af_mode[4]   = { "原厂", "视频防抽搐", "抓拍提速", "均衡增强" };
    static const char *const k_afs_mode[4]  = { "原厂", "快速合焦", "高精度", "快速+精准" };
    static const char *const k_damp[3]      = { "温和", "标准", "强力" };
    static const char *const k_cdnn[11]     = {
        "原厂默认", "综合全主体", "仅人眼人脸", "仅动物猫狗", "仅鸟类鸟眼",
        "综合交通", "仅汽车", "仅摩托车", "仅飞机", "仅火车", "远距小目标"
    };
    static const char *const k_box_osd[2]   = { "随AI显示", "隐藏框" };
    static const char *const k_af_trk[3]    = { "原厂", "多目标点选", "点触追焦" };
    static const char *const k_vidmenu[4]   = { "仅官方", "仅收藏", "智能全显", "电影精选" };
    static const char *const k_es_bst[3]    = { "关", "平衡提速", "极速模式" };
    static const char *const k_afc_bst[3]   = { "关", "平衡提速", "极速追AF-S" };
    static const char *const k_es_sfx[2]    = { "原厂静音", "模拟快门音" };
    static const char *const k_f120[3]      = { "关", "挂灯120Hz", "常驻120Hz" };
    static const char *const k_nd[5]        = { "关", "ND2", "ND4", "ND8", "ND16" };
    static const char *const k_diso[3]      = { "自动", "锁低感", "锁高感" };
    static const char *const k_beauty[4]    = { "关", "自然", "柔肤", "亮白" };
    static const char *const k_coleng[3]    = { "实时LUT", "物理胶片", "拍立得框" };
    static const char *const k_str[4]       = { "100%", "75%", "50%", "25%" };
    static const char *const k_films[8]     = { "Portra400", "Gold200", "Fuji400H", "Superia",
                                                "Cine800T", "Ektar100", "Vision3", "HP5黑白" };
    static const char *const k_frame[3]     = { "白边+日期", "4:5白框", "仅日期戳" };
    static const char *const k_livefmt[3]   = { "双兼容", "小红书MP", "仅苹果" };
    static const char *const k_ttl[4]       = { "关", "自适应v4.5", "安全单闪", "原厂微调" };
    static const char *const k_mburst[3]    = { "关", "M全速", "M+TTL锁光" };
    static const char *const k_wfm[3]       = { "关", "波形图", "矢量图" };
    static const char *const k_wpos[5]      = { "右下·中", "左下·中", "右上·中", "左上·中", "右下·大" };
    static const char *const k_wop[3]       = { "75%", "50%", "100%" };
    static const char *const k_hud[3]       = { "关", "红框警示", "完整HUD" };
    static const char *const k_asp[6]       = { "关", "2.39:1", "9:16", "双画幅", "16:9", "4:5" };
    static const char *const k_dof[3]       = { "关", "三色景深", "五色景深" };
    static const char *const k_shut[3]      = { "关", "仅下次关机", "每次关机" };
    static const char *const k_sdpwr[4]     = { "200mA", "400mA", "600mA", "800mA" };
    static const char *const k_theme[3]     = { "琥珀橙", "光学青蓝", "翡翠绿" };

    const char *lbl = "";
    const char *val = "关";
    int is_on = 0;

    if (page == 0u) {
        static const char *const k_og3k[4] = { "关", "仅48p(NTSC)", "仅60p/50p", "48/50/60p" };
        static const char *const L[15] = {
            "6K/5.9K/C4K60/1080p120", "解除视频录制限时", "3K片门全开 (2880x1920)",
            "电影真24.00p全套规格", "Super35 4K 48.00p", "400M/200M ALL-I帧内",
            "慢快动作 10bit 4:2:2", "HEVC码率与省卡模式", "变形镜头监看反挤压",
            "HDMI不断流与1080p", "MOV 24bit 48kHz录音", "V-Log零锐化零降噪",
            "全局关闭3D时域降噪", "原机视频菜单显示筛选", "视频规格收藏夹"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = k_off_on[st->video_unlock]; is_on = st->video_unlock; break;
            case 1u: val = k_off_on[st->video_unlimit_rec]; is_on = st->video_unlimit_rec; break;
            case 2u: val = k_og3k[st->video_3k_og % 4u]; is_on = st->video_3k_og > 0u; break;
            case 3u: val = k_off_on[st->video_true24p]; is_on = st->video_true24p; break;
            case 4u: val = k_off_on[st->video_s35_48p]; is_on = st->video_s35_48p; break;
            case 5u: val = k_off_on[st->video_alli];   is_on = st->video_alli; break;
            case 6u: val = k_off_on[st->video_sq10bit]; is_on = st->video_sq10bit; break;
            case 7u: val = k_hevc[st->video_hevc_mode % 3u]; is_on = st->video_hevc_mode > 0u; break;
            case 8u: val = k_desq[st->video_desqueeze % 3u]; is_on = st->video_desqueeze > 0u; break;
            case 9u: val = k_hdmi[st->video_hdmi_mode % 3u]; is_on = st->video_hdmi_mode > 0u; break;
            case 10u: val = k_off_on[st->video_lpcm24]; is_on = st->video_lpcm24; break;
            case 11u: val = k_off_on[st->cinema_mode]; is_on = st->cinema_mode; break;
            case 12u: val = k_off_on[st->video_3dnr_off]; is_on = st->video_3dnr_off; break;
            case 13u: val = k_vidmenu[st->video_menu_preset % 4u]; is_on = st->video_menu_preset > 0u; break;
            case 14u: {
                uint8_t fm[CC_VID_FAV_BYTES];
                for (uint32_t k = 0u; k < CC_VID_FAV_BYTES; ++k) fm[k] = st->vid_fav_mask[k];
                uint32_t fc = s5_vid_fav_count(fm);
                val_buf[0] = 'F'; val_buf[1] = ':';
                cc_fmt_u32(val_buf + 2, fc);
                int k = 2; while (val_buf[k]) k++;
                val_buf[k++] = '/'; val_buf[k++] = '4'; val_buf[k++] = '4'; val_buf[k++] = ' ';
                val_buf[k++] = '>'; val_buf[k] = '\0';
                *out_label = lbl; *out_is_on = (fc > 0u); return;
            }
            default: break;
        }
    } else if (page == 1u) {
        static const char *const L[6] = {
            "AF-C连续跟焦增强", "视频防抽搐阻尼力度",
            "AF-S单次对焦提速", "AI对焦主体识别分类",
            "取景画面AI识别框", "触屏目标点选模式"
        };
        lbl = L[row];
        if (row == 0u)      { val = k_af_mode[st->af_enhance_mode % 4u]; is_on = st->af_enhance_mode > 0u; }
        else if (row == 1u) { val = k_damp[st->af_damping_lvl % 3u]; is_on = st->af_enhance_mode > 0u; }
        else if (row == 2u) { val = k_afs_mode[st->af_afs_mode % 4u]; is_on = st->af_afs_mode > 0u; }
        else if (row == 3u) { val = k_cdnn[st->af_cdnn_sd_en % 11u]; is_on = st->af_cdnn_sd_en > 0u; }
        else if (row == 4u) { val = k_box_osd[st->af_box_osd_hide ? 1u : 0u]; is_on = !st->af_box_osd_hide; }
        else                { val = k_af_trk[st->af_touch_track_en % 3u]; is_on = st->af_touch_track_en > 0u; }
    } else if (page == 2u) {
        static const char *const L[12] = {
            "手持9600万高像素", "高像素60秒与高ISO",
            "拨盘II专属H+高速电快", "电子快门连拍提速",
            "AF-C连续对焦连拍提速", "包围曝光/景深连拍提速",
            "电子快门连拍提示音", "6K照片260M短GOP强化",
            "实时Live ND减光镜", "延时摄影AE延长至30秒",
            "双原生ISO手动锁定", "无级混合变焦 (1-3x)"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = k_off_on[st->hhrs_mode]; is_on = st->hhrs_mode; break;
            case 1u: val = k_off_on[st->hhrs_ext_exp]; is_on = st->hhrs_ext_exp; break;
            case 2u: val = k_off_on[st->burst_hplus_dial2]; is_on = st->burst_hplus_dial2; break;
            case 3u: val = k_es_bst[st->burst_es_mode % 3u]; is_on = st->burst_es_mode > 0u; break;
            case 4u: val = k_afc_bst[st->burst_afc_mode % 3u]; is_on = st->burst_afc_mode > 0u; break;
            case 5u: val = k_off_on[st->burst_bracket_fast]; is_on = st->burst_bracket_fast; break;
            case 6u: val = k_es_sfx[st->burst_eshut_sound ? 1u : 0u]; is_on = st->burst_eshut_sound; break;
            case 7u: val = k_off_on[st->burst_6k_boost ? 1u : 0u]; is_on = st->burst_6k_boost; break;
            case 8u: val = k_nd[st->livend_mode % 5u]; is_on = st->livend_mode > 0u; break;
            case 9u: val = k_off_on[st->timelapse_ae]; is_on = st->timelapse_ae; break;
            case 10u: val = k_diso[st->dualiso_mode % 3u]; is_on = st->dualiso_mode > 0u; break;
            case 11u:
                if (st->hzoom_step == 0u) { val = "关"; is_on = 0; }
                else {
                    uint32_t x10 = 10u + st->hzoom_step;
                    val_buf[0] = (char)('0' + x10 / 10u);
                    val_buf[1] = '.';
                    val_buf[2] = (char)('0' + x10 % 10u);
                    val_buf[3] = '0'; val_buf[4] = 'x'; val_buf[5] = '\0';
                    *out_label = lbl; *out_is_on = 1; return;
                }
                break;
            default: break;
        }
    } else if (page == 3u) {
        static const char *const L[13] = {
            "色彩引擎模式", "当前LUT槽位", "SD卡自定义LUT",
            "LUT混合不透明度", "4x4防断层抖动", "双LUT串联预烘焙",
            "按照片格调绑定LUT", "全照片格调允许LUT", "回放防双叠偏色",
            "Fn键LUT快捷栏", "81波长胶片配方", "拍立得相纸边框",
            "人像面部美颜"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = k_coleng[st->color_engine_mode % 3u]; is_on = st->color_engine_mode > 0u || st->lut_slot > 0u; break;
            case 1u: {
                uint8_t s = (st->lut_slot <= 16u) ? st->lut_slot : 0u;
                val = k_builtin_lut_names[s];
                is_on = (s > 0u);
                break;
            }
            case 2u: val = k_off_on[st->sd_lut_active]; is_on = st->sd_lut_active; break;
            case 3u: val = k_str[st->lut_strength_idx & 3u]; is_on = 1; break;
            case 4u: val = k_off_on[st->lut_dither_on]; is_on = st->lut_dither_on; break;
            case 5u:
                if (st->lut_dual_slot == 0u || st->lut_dual_slot > 15u) { val = "关"; is_on = 0; }
                else {
                    val = k_builtin_lut_names[st->lut_dual_slot];
                    is_on = 1;
                }
                break;
            case 6u: val = k_off_on[st->lut_style_bind]; is_on = st->lut_style_bind; break;
            case 7u: val = k_off_on[st->lut_all_styles]; is_on = st->lut_all_styles; break;
            case 8u: val = k_off_on[st->playback_lut_fix]; is_on = st->playback_lut_fix; break;
            case 9u: {
                static const char *const k_luthk[4] = {
                    "关", "Fn2前键+选LUT", "Fn1删除+选LUT", "仅原厂Fn选LUT"
                };
                val = k_luthk[st->lut_hotkey & 3u];
                is_on = (st->lut_hotkey > 0u);
                break;
            }
            case 10u: val = k_films[st->film_stock_idx & 7u]; is_on = (st->color_engine_mode == 1u); break;
            case 11u: val = k_frame[st->polaroid_frame % 3u]; is_on = (st->color_engine_mode == 2u); break;
            case 12u: val = k_beauty[st->beauty_mode % 4u]; is_on = st->beauty_mode > 0u; break;
            default: break;
        }
    } else if (page == 4u) {
        static const char *const L[4] = {
            "实况照片模式", "实况照片输出格式",
            "HLG转10bit HDR HEIC", "RW2机型标签改S5M2"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = st->live_photo_mode ? "实况已开" : "关"; is_on = st->live_photo_mode; break;
            case 1u: val = k_livefmt[st->live_photo_format % 3u]; is_on = st->live_photo_mode; break;
            case 2u: val = k_off_on[st->fmtfac_hsp_heic]; is_on = st->fmtfac_hsp_heic; break;
            case 3u: val = k_off_on[st->fmtfac_rw2_s5m2]; is_on = st->fmtfac_rw2_s5m2; break;
            default: break;
        }
    } else if (page == 5u) {
        static const char *const L[16] = {
            "TTL预闪降延迟", "副厂引闪器兼容", "120Hz高刷取景",
            "M档/TTL闪光连拍", "硬件示波器", "示波器位置与尺寸",
            "示波器透明度", "录制红框与监看HUD", "多比例安全构图框",
            "同步扫描抗频闪", "同步扫描频偏 (0.1Hz)", "Gyroflow 500Hz陀螺仪",
            "硬件IRE伪色监看", "可视景深热力图", "电量百分比与三温",
            "关机自动闭合快门帘"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = k_ttl[st->ttl_mode % 4u]; is_on = st->ttl_mode > 0u; break;
            case 1u: val = k_off_on[st->ttl_compat]; is_on = st->ttl_compat; break;
            case 2u: val = k_f120[st->flash120_mode % 3u]; is_on = st->flash120_mode > 0u; break;
            case 3u: val = k_mburst[st->mburst_mode % 3u]; is_on = st->mburst_mode > 0u; break;
            case 4u: val = k_wfm[st->wfm_mode % 3u]; is_on = st->wfm_mode > 0u; break;
            case 5u: val = k_wpos[st->wfm_pos_sz % 5u]; is_on = st->wfm_mode > 0u; break;
            case 6u: val = k_wop[st->wfm_opacity_idx % 3u]; is_on = st->wfm_mode > 0u; break;
            case 7u: val = k_hud[st->cinhud_mode % 3u]; is_on = st->cinhud_mode > 0u; break;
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
            case 13u: val = k_dof[st->dofhud_mode % 3u]; is_on = st->dofhud_mode > 0u; break;
            case 14u: val = k_off_on[st->hwmon_mode]; is_on = st->hwmon_mode; break;
            case 15u: val = k_shut[st->shutoff_mode % 3u]; is_on = st->shutoff_mode > 0u; break;
            default: break;
        }
    } else if (page == 6u) {
        static const char *const L[10] = {
            "SD卡供电电流升级", "回放提速3.77x修复", "卡槽1开机快速探测",
            "机内安全格式化保护", "解锁27国系统语言", "自定义菜单背景壁纸",
            "自定义28组WAV音效", "一键静音全部提示音", "USB-C手机监视器",
            "外部GPS坐标写入"
        };
        lbl = L[row];
        switch (row) {
            case 0u: val = k_sdpwr[st->sd_power_mode % 4u]; is_on = st->sd_power_mode > 0u; break;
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
            "插件: S5_VID.S5P 视频", "插件: S5_AF.S5P 对焦提升",
            "插件: S5_PHOTO.S5P 连拍", "插件: S5_COLOR.S5P 色彩",
            "插件: S5_LIVE.S5P 实况", "插件: S5_FLASH.S5P 闪光",
            "插件: S5_MON.S5P 监看", "插件: S5_SYS.S5P 系统",
            "界面主题强调色", "保存配置到SD卡",
            "从SD卡重载配置", "一键恢复全部原厂",
            "机身档案"
        };
        lbl = P[row];
        if (row < 8u) {
            const volatile S5PluginLiveInfo *pi = &pmgr_status_table()->slots[row];
            if (!((st->plugin_enable_mask >> row) & 1u)) { val = "已禁用"; is_on = 0; }
            else if (!pi->loaded) { val = (pi->state_code == S5_PSTAT_LOAD_ERROR) ? "校验失败" : "缺失文件"; is_on = 0; }
            else if (pi->state_code == S5_PSTAT_ACTIVE) { val = "已生效"; is_on = 1; }
            else if (pi->state_code == S5_PSTAT_WAITING) { val = "待触发"; is_on = 1; }
            else if (pi->state_code == S5_PSTAT_CONFLICT_PAUSE) { val = "互斥暂停"; is_on = 0; }
            else { val = "待命全关"; is_on = 1; }
        } else if (row == 8u) { val = k_theme[st->theme % 3u]; is_on = 1; }
        else if (row == 9u) { val = "写入SD卡"; is_on = st->dirty; }
        else if (row == 10u) { val = "读取SD卡"; is_on = 0; }
        else if (row == 11u) { val = "按SET确认"; is_on = 0; }
        else {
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

/* ---- LiveView HUD Overlay (Strictly Gated by cc_is_clean_liveview() — ZERO Native Menu Leaks!) ---- */
static void cc_render_live_hud(volatile CcState *st, int32_t sw, int32_t sh) {
    /* CRITICAL FIX: Immediately exit whenever Playback, Native Menu, or Q-Menu is open! */
    if (!cc_is_clean_liveview())
        return;

    int32_t vw = 960, vh = 640;
    cc_calc_viewport(sw, sh, &vw, &vh);
    g_use_strip_buf = 0u; /* LiveView overlays directly over live camera video */

    CcRgba accent = cc_accent_color(st->theme);
    int32_t right_badge_y = 18;

    if (st->live_photo_mode) {
        cc_hud_badge(sh, vw - 146, right_badge_y, 128, 32, COL_HUD_BG, COL_AMBER, "实况模式", COL_AMBER);
        right_badge_y += 38;
    }

    /* Still-Photo H+ (Dial II) LiveView Badge (hidden in Video mode) */
    if (((*(const volatile uint32_t *)(uintptr_t)0x0B397588u) & 4u) == 0u) {
        uint8_t drv_dial = *(const volatile uint8_t *)(uintptr_t)0x08CC84E1u;
        uint8_t b2_spd   = *(const volatile uint8_t *)(uintptr_t)0x08CC57CBu;
        if (st->burst_hplus_dial2 && drv_dial == 0x0Bu && b2_spd == 1u) {
            cc_hud_badge(sh, vw - 118, right_badge_y, 100, 32, COL_HUD_BG, COL_CYAN, "H+ 高速", COL_CYAN);
            right_badge_y += 38;
        }
    }

    /* Active AI Subject Category Badge + Real-Time Photo/Video Subject Boxes */
    g_af_cancel_x0 = g_af_cancel_x1 = g_af_cancel_y0 = g_af_cancel_y1 = 0;
    if (st->af_cdnn_sd_en > 0u && st->af_cdnn_sd_en < 11u) {
        static const char *const k_ai_hud[11] = {
            "", "AI:全主体", "AI:仅人眼", "AI:仅动物", "AI:仅鸟类",
            "AI:交通", "AI:汽车", "AI:摩托", "AI:飞机", "AI:火车", "AI:小目标"
        };
        cc_hud_badge(sh, vw - 146, right_badge_y, 128, 32, COL_HUD_BG, COL_GREEN,
                     k_ai_hud[st->af_cdnn_sd_en], COL_GREEN);
        right_badge_y += 38;
    }

    if (!st->af_box_osd_hide && (st->af_cdnn_sd_en > 0u || st->af_touch_track_en > 0u)) {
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
                        if (cid == 7u) tag = (flg & S5_AF_BFLAG_COAST) ? "追焦" : "点触追焦";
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
                        int32_t ty_lbl = (y1 >= 34) ? (y1 - 32) : (y1 + 6);
                        int32_t tw_lbl = (cid == 7u) ? 116 : 76;
                        int32_t tx_lbl = (x1 + tw_lbl > vw - 8) ? (vw - tw_lbl - 8) : x1;
                        cc_hud_badge(sh, tx_lbl, ty_lbl, tw_lbl, 28, COL_HUD_BG, bcol, tag, bcol);
                    }
                }

                if (bus->mode_state >= 2u) {
                    int32_t bx = vw - 146;
                    CcRgba ccol = (bus->mode_state == 3u) ? COL_CYAN : COL_AMBER;
                    cc_hud_badge(sh, bx, right_badge_y, 128, 32, COL_HUD_BG, ccol,
                                 (bus->mode_state == 3u) ? "取消追焦" : "解除锁选", ccol);
                    g_af_cancel_x0 = (int16_t)bx;
                    g_af_cancel_y0 = (int16_t)right_badge_y;
                    g_af_cancel_x1 = (int16_t)(bx + 128);
                    g_af_cancel_y1 = (int16_t)(right_badge_y + 32);
                    right_badge_y += 38;
                }
            }
        }
    }

    if (st->cinhud_mode || st->cinhud_aspect || st->hwmon_mode || st->synchro_scan_en || st->dofhud_mode) {
        g_hud_snap.subcmd = 1u;
        (void)pmgr_call_custom(S5_PID_MONITOR, &g_hud_snap);
    }

    if (st->cinhud_aspect > 0u) {
        int a = st->cinhud_aspect;
        if (a == 1 || a == 3) {
            int32_t gh = (vw * 100) / 239, gy = (vh - gh) / 2;
            if (gy > 4) { cc_rect(sh, 0, gy, vw, 2, COL_TEXT); cc_rect(sh, 0, vh - gy - 2, vw, 2, COL_TEXT); }
        }
        if (a == 2 || a == 3) {
            int32_t gw = (vh * 9) / 16, gx = (vw - gw) / 2;
            if (gx > 4) { cc_rect(sh, gx, 0, 2, vh, accent); cc_rect(sh, vw - gx - 2, 0, 2, vh, accent); }
        }
        if (a == 4) {
            int32_t gh = (vw * 9) / 16, gy = (vh - gh) / 2;
            if (gy > 2) { cc_rect(sh, 0, gy, vw, 2, COL_CYAN); cc_rect(sh, 0, vh - gy - 2, vw, 2, COL_CYAN); }
        }
        if (a == 5) {
            int32_t gw = (vh * 4) / 5, gx = (vw - gw) / 2;
            if (gx > 4) { cc_rect(sh, gx, 0, 2, vh, COL_GREEN); cc_rect(sh, vw - gx - 2, 0, 2, vh, COL_GREEN); }
        }
    }

    if (st->cinhud_mode > 0u && g_hud_snap.rec_active) {
        cc_rect(sh, 0, 0, vw, 6, COL_RED);
        cc_rect(sh, 0, vh - 6, vw, 6, COL_RED);
        cc_rect(sh, 0, 0, 6, vh, COL_RED);
        cc_rect(sh, vw - 6, 0, 6, vh, COL_RED);
    }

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

    if (st->hwmon_mode || st->cinhud_mode >= 2u || st->synchro_scan_en) {
        char line[64];
        int p = 0;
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
        cc_hud_badge(sh, 18, 18, 360, 32, COL_HUD_BG, accent, line, COL_TEXT);
    }
}

static int cc_page_has_active(const volatile CcState *st, uint8_t p) {
    if (p == 0u) return (st->video_unlock || st->video_unlimit_rec || st->video_3k_og || st->video_true24p || st->video_s35_48p ||
                         st->video_alli || st->video_sq10bit || st->video_hevc_mode || st->video_desqueeze ||
                         st->video_hdmi_mode || st->video_lpcm24 || st->cinema_mode || st->video_3dnr_off ||
                         st->video_menu_preset);
    if (p == 1u) return (st->af_enhance_mode || st->af_afs_mode || st->af_cdnn_sd_en || st->af_touch_track_en);
    if (p == 2u) return (st->hhrs_mode || st->hhrs_ext_exp || st->burst_hplus_dial2 || st->burst_es_mode ||
                         st->burst_afc_mode || st->burst_bracket_fast || st->burst_eshut_sound ||
                         st->burst_6k_boost || st->livend_mode || st->timelapse_ae || st->dualiso_mode ||
                         st->hzoom_step);
    if (p == 3u) return (st->lut_slot || st->sd_lut_active || st->color_engine_mode || st->lut_hotkey ||
                         st->playback_lut_fix || st->lut_dither_on || st->beauty_mode);
    if (p == 4u) return (st->live_photo_mode || st->fmtfac_hsp_heic || st->fmtfac_rw2_s5m2);
    if (p == 5u) return (st->ttl_mode || st->flash120_mode || st->mburst_mode || st->wfm_mode ||
                         st->cinhud_mode || st->cinhud_aspect || st->synchro_scan_en || st->gyroflow_en ||
                         st->false_color_en || st->dofhud_mode || st->hwmon_mode || st->shutoff_mode);
    if (p == 6u) return (st->sd_power_mode || st->sd_playback_fix || st->sd_slot1_fast || st->sd_safefmt_en ||
                         st->lang_unlock || st->menu_bg_en || st->custom_sfx_en || st->beep_muted ||
                         st->usb_flow_monitor || st->gps_inject_en);
    return (st->active_hooks_cnt > 0u);
}

static void cc_draw_lumiprism_badge(int32_t sh, int32_t x, int32_t y, CcRgba accent) {
    cc_rect(sh, x, y, 32, 32, COL_ROW_SEL);
    cc_rect(sh, x, y, 32, 2, COL_BORDER);
    cc_rect(sh, x, y + 30, 32, 2, COL_BORDER);
    cc_rect(sh, x + 7, y + 6, 6, 20, COL_TEXT);
    cc_rect(sh, x + 7, y + 20, 18, 6, accent);
    cc_rect(sh, x + 21, y + 6, 5, 5, COL_RED);
}

/* Dedicated Video Format Favorites & Visibility Manager Sub-Screen (Native LCD 960x640 / EVF 1024x768) */
static void cc_render_vid_fav(volatile CcState *st, int32_t sw, int32_t sh) {
    g_touch_region_cnt = 0u;
    g_cmd_cnt = 0u;
    g_text_arena_used = 0u;
    g_use_strip_buf = 1u;

    int32_t fw = 960, fh = 640;
    cc_calc_viewport(sw, sh, &fw, &fh);
    uint8_t vis = cc_visible_rows_count();
    CcRgba accent = cc_accent_color(st->theme);

    cc_rect(sh, 0, 0, fw, 54, COL_SIDEBAR);
    cc_rect(sh, 0, 52, fw, 2, accent);
    cc_draw_lumiprism_badge(sh, 14, 11, accent);
    cc_draw_text(sh, 56, 15, "LumiPrism 视频规格收藏夹", accent);

    uint8_t fm[CC_VID_FAV_BYTES];
    for (uint32_t i = 0u; i < CC_VID_FAV_BYTES; ++i) fm[i] = st->vid_fav_mask[i];
    uint32_t fav_cnt = s5_vid_fav_count(fm);

    cc_rect(sh, fw - 344, 9, 92, 36, COL_PILL_BG);
    cc_draw_text(sh, fw - 332, 15, "仅官方", COL_TEXT);
    cc_add_touch(fw - 344, 9, 92, 36, 11u, 0u);

    cc_rect(sh, fw - 244, 9, 142, 36, (st->video_menu_preset == 1u) ? COL_GREEN : COL_PILL_BG);
    cc_draw_text(sh, fw - 234, 15,
                 (st->video_menu_preset == 1u) ? "仅收藏:开" : "仅收藏:关",
                 (st->video_menu_preset == 1u) ? COL_DARK_TXT : COL_TEXT);
    cc_add_touch(fw - 244, 9, 142, 36, 11u, 2u);

    cc_rect(sh, fw - 94, 9, 80, 36, COL_ROW_SEL);
    cc_draw_text(sh, fw - 78, 15, "完成", COL_TEXT);
    cc_add_touch(fw - 94, 9, 80, 36, 7u, 0u);

    static const char *const k_grp_names[7] = { "6K", "5.9K", "3K片门", "4K-A", "C4K", "4K", "FHD" };
    int32_t gy = 60, gw = (fw - 28) / 7;
    uint8_t cur_g = k_s5_vid_catalog[st->vid_fav_cursor % CC_VID_CAT_COUNT].group;
    for (uint8_t g = 0u; g < 7u; ++g) {
        int32_t gx = 14 + (int32_t)g * gw;
        int gsel = (g == cur_g);
        cc_rect(sh, gx, gy, gw - 6, 36, gsel ? accent : COL_CARD);
        cc_draw_text(sh, gx + 12, gy + 6, k_grp_names[g], gsel ? COL_DARK_TXT : COL_TEXT);
        cc_add_touch(gx, gy, gw - 6, 36, 10u, g);
    }

    if (st->vid_fav_cursor >= CC_VID_CAT_COUNT) st->vid_fav_cursor = 0u;
    if (st->vid_fav_scroll > st->vid_fav_cursor) st->vid_fav_scroll = st->vid_fav_cursor;
    if (st->vid_fav_cursor >= st->vid_fav_scroll + vis) st->vid_fav_scroll = (uint8_t)(st->vid_fav_cursor - vis + 1u);

    int32_t list_y = 104, list_h = fh - 104 - 76;
    int32_t row_h = list_h / (int32_t)vis;
    int32_t rx = 16, rw = fw - 44;

    for (uint8_t slot = 0u; slot < vis; ++slot) {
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
        cc_rect(sh, rx + 14, ry + 8, 86, row_h - 22, COL_PILL_BG);
        cc_draw_text(sh, rx + 20, ry + (row_h - 6 - (int32_t)CC_FONT_CELL_H) / 2, k_grp_names[e->group % 7u], COL_CYAN);
        cc_draw_text(sh, rx + 110, ry + (row_h - 6 - (int32_t)CC_FONT_CELL_H) / 2, e->label, COL_TEXT);

        int32_t pw = 148, px = rx + rw - pw - 12;
        int32_t py = ry + 6, ph = row_h - 18;
        cc_rect(sh, px, py, pw, ph, is_fav ? accent : COL_PILL_BG);
        cc_draw_text(sh, px + 16, py + (ph - (int32_t)CC_FONT_CELL_H) / 2,
                     is_fav ? "已收藏显示" : "隐藏", is_fav ? COL_DARK_TXT : COL_MUTED);
        cc_add_touch(rx, ry, rw, row_h - 6, 9u, idx);
    }

    int32_t sb_x = fw - 16;
    cc_rect(sh, sb_x, list_y, 6, list_h - 6, COL_CARD);
    int32_t th_h = (list_h * (int32_t)vis) / (int32_t)CC_VID_CAT_COUNT;
    if (th_h < 28) th_h = 28;
    int32_t th_y = list_y + ((list_h - 6 - th_h) * (int32_t)st->vid_fav_scroll) / ((int32_t)CC_VID_CAT_COUNT - (int32_t)vis);
    cc_rect(sh, sb_x, th_y, 6, th_h, accent);

    int32_t foot_y = fh - 74;
    cc_rect(sh, 0, foot_y, fw, 74, COL_SIDEBAR);
    cc_rect(sh, 0, foot_y, fw, 2, COL_BORDER);
    const S5VidCatalogEntry *cur_e = &k_s5_vid_catalog[st->vid_fav_cursor % CC_VID_CAT_COUNT];
    cc_draw_text(sh, 18, foot_y + 7, cur_e->detail, accent);

    char cbuf[20];
    cbuf[0] = 'F'; cbuf[1] = ':';
    cc_fmt_u32(cbuf + 2, fav_cnt);
    int k = 2; while (cbuf[k]) k++;
    cbuf[k++] = '/'; cbuf[k++] = '4'; cbuf[k++] = '4'; cbuf[k] = '\0';
    cc_draw_text(sh, fw - 118, foot_y + 7, cbuf, COL_GREEN);

    cc_rect(sh, 0, foot_y + 38, fw, 36, COL_BG);
    cc_draw_text(sh, 14, foot_y + 44, "后转轮/上下:选规格 SET:收藏/隐藏 拨盘/左右:切组 DISP:仅收藏 返回:完成", COL_MUTED);

    cc_flush_menu_fb(sw, sh, fw, fh);
    g_use_strip_buf = 0u;
}

/* ---- Main Dual-Resolution Adaptive LumiPrism Control Center Renderer (LCD 960x640 / EVF 1024x768) ---- */
static void cc_render_menu(volatile CcState *st, int32_t sw, int32_t sh) {
    if (st->visible == CC_VIS_VID_FAV) {
        cc_render_vid_fav(st, sw, sh);
        return;
    }

    g_touch_region_cnt = 0u;
    g_cmd_cnt = 0u;
    g_text_arena_used = 0u;
    g_use_strip_buf = 1u;

    int32_t fw = 960, fh = 640;
    cc_calc_viewport(sw, sh, &fw, &fh);
    uint8_t vis = cc_visible_rows_count();
    CcRgba accent = cc_accent_color(st->theme);

    /* Top Header Bar (height 56px, full native width fw = 960 on LCD / 1024 on EVF) */
    cc_rect(sh, 0, 0, fw, 56, COL_SIDEBAR);
    cc_rect(sh, 0, 54, fw, 2, accent);
    cc_draw_lumiprism_badge(sh, 14, 12, accent);
    cc_draw_text(sh, 56, 16, "LumiPrism 光棱 v1.1.1-beta", accent);

    /* Screen indicator badge (LCD vs EVF) */
    cc_draw_text(sh, fw - 280, 16, cc_is_evf_active() ? "EVF" : "LCD", COL_TEXT);

    /* Touch [DISP说明] button */
    cc_rect(sh, fw - 216, 9, 124, 38, COL_PILL_BG);
    cc_rect(sh, fw - 216, 9, 4, 38, COL_CYAN);
    cc_draw_text(sh, fw - 204, 16, "DISP说明", COL_CYAN);
    cc_add_touch(fw - 216, 9, 124, 38, 8u, 0u);

    /* Close touch button [退出] */
    cc_rect(sh, fw - 84, 9, 70, 38, COL_ROW_SEL);
    cc_draw_text(sh, fw - 72, 16, "退出", COL_TEXT);
    cc_add_touch(fw - 84, 9, 70, 38, 5u, 0u);

    /* Left Category Sidebar (164px on LCD / 184px on EVF) */
    int32_t side_w = (fw >= 1000) ? 184 : 164;
    int32_t body_y = 58;
    int32_t body_h = fh - 58 - 72;
    cc_rect(sh, 0, body_y, side_w, body_h, COL_SIDEBAR);
    cc_rect(sh, side_w, body_y, 2, body_h, COL_BORDER);

    int32_t tab_h = body_h / (int32_t)CC_PAGE_COUNT;
    for (uint8_t p = 0u; p < CC_PAGE_COUNT; ++p) {
        int32_t ty = body_y + (int32_t)p * tab_h;
        int sel = (st->page == p);
        int has_on = cc_page_has_active(st, p);
        if (sel) {
            cc_rect(sh, 0, ty + 2, side_w, tab_h - 4, COL_ROW_SEL);
            cc_rect(sh, 0, ty + 2, 6, tab_h - 4, accent);
        }
        cc_draw_text(sh, 18, ty + (tab_h - (int32_t)CC_FONT_CELL_H) / 2,
                     k_page_tabs[p], sel ? accent : COL_TEXT);
        if (has_on) {
            cc_rect(sh, side_w - 18, ty + (tab_h - 10) / 2, 10, 10, COL_GREEN);
        }
        cc_add_touch(0, ty, side_w, tab_h, 1u, p);
    }

    /* Right Content Panel (6 spacious rows on LCD / 7 rows on EVF) */
    int32_t rx = side_w + 14;
    int32_t rw = fw - side_w - 36;
    uint8_t total_rows = k_page_rows[st->page];
    if (st->cursor >= total_rows) st->cursor = 0u;
    if (st->scroll_top > st->cursor) st->scroll_top = st->cursor;
    if (st->cursor >= st->scroll_top + vis) st->scroll_top = (uint8_t)(st->cursor - vis + 1u);

    int32_t row_h = (body_h - 12) / (int32_t)vis;
    for (uint8_t slot = 0u; slot < vis; ++slot) {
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

        cc_rect(sh, rx + 14, ry + (row_h - 8 - 12) / 2, 12, 12, is_on ? COL_GREEN : COL_BORDER);
        cc_draw_text(sh, rx + 34, ry + (row_h - 8 - (int32_t)CC_FONT_CELL_H) / 2, lbl, COL_TEXT);

        int32_t btn_w = 48, pill_w = 166;
        int32_t btn_r_x = rx + rw - btn_w - 8;
        int32_t pill_x  = btn_r_x - pill_w - 6;
        int32_t btn_l_x = pill_x - btn_w - 6;
        int32_t cy = ry + 6, ch = row_h - 20;

        cc_rect(sh, btn_l_x, cy, btn_w, ch, COL_PILL_BG);
        cc_draw_text(sh, btn_l_x + 17, cy + (ch - (int32_t)CC_FONT_CELL_H) / 2, "<", COL_TEXT);
        cc_add_touch(btn_l_x, ry, btn_w, row_h - 8, 3u, ridx);

        cc_rect(sh, pill_x, cy, pill_w, ch, is_on ? accent : COL_PILL_BG);
        cc_draw_text(sh, pill_x + 10, cy + (ch - (int32_t)CC_FONT_CELL_H) / 2,
                     val_buf, is_on ? COL_DARK_TXT : COL_MUTED);
        cc_add_touch(rx, ry, btn_l_x - rx, row_h - 8, 12u, ridx);
        cc_add_touch(pill_x, ry, pill_w, row_h - 8, 2u, ridx);

        cc_rect(sh, btn_r_x, cy, btn_w, ch, COL_PILL_BG);
        cc_draw_text(sh, btn_r_x + 17, cy + (ch - (int32_t)CC_FONT_CELL_H) / 2, ">", COL_TEXT);
        cc_add_touch(btn_r_x, ry, btn_w, row_h - 8, 4u, ridx);
    }

    if (total_rows > vis) {
        int32_t sb_x = fw - 14, sb_y = body_y + 8, sb_h = body_h - 18;
        cc_rect(sh, sb_x, sb_y, 6, sb_h, COL_CARD);
        int32_t th_h = (sb_h * (int32_t)vis) / (int32_t)total_rows;
        if (th_h < 32) th_h = 32;
        int32_t max_sc = (int32_t)total_rows - (int32_t)vis;
        int32_t th_y = sb_y + ((sb_h - th_h) * (int32_t)st->scroll_top) / max_sc;
        cc_rect(sh, sb_x, th_y, 6, th_h, accent);
    }

    /* Bottom Dual-Tier Bar (72px): Live Diagnostic Status + Full Key Legend */
    int32_t foot_y = fh - 72;
    cc_rect(sh, 0, foot_y, fw, 36, COL_SIDEBAR);
    cc_rect(sh, 0, foot_y, fw, 2, COL_BORDER);

    if (st->toast_ticks > 0u) {
        const char *msg = "配置已写入SD卡";
        if (st->toast_code == 2u) msg = "保存失败: 请检查SD卡写保护";
        else if (st->toast_code == 3u) msg = "已原子撤销全部修改，恢复原厂";
        else if (st->toast_code == 4u) msg = "实况模式已开启(仅拍照6K 3秒，重启自关)";
        else if (st->toast_code == 5u) msg = "已从SD卡重新载入配置";
        cc_draw_text(sh, 18, foot_y + 6, msg, accent);
        st->toast_ticks--;
    } else {
        uint8_t pid = k_page_plugin_id[st->page];
        if (pid < S5_PLUGIN_COUNT) {
            const volatile S5PluginLiveInfo *pi = &pmgr_status_table()->slots[pid];
            const char *st_str = "状态:待命全关";
            CcRgba scol = COL_MUTED;
            if (!pi->loaded) { st_str = "插件未加载"; scol = COL_RED; }
            else if (pi->state_code == S5_PSTAT_ACTIVE) { st_str = "状态:已生效"; scol = COL_GREEN; }
            else if (pi->state_code == S5_PSTAT_WAITING) { st_str = "状态:等待触发"; scol = COL_AMBER; }
            else if (pi->state_code == S5_PSTAT_CONFLICT_PAUSE) { st_str = "状态:互斥暂停"; scol = COL_RED; }
            cc_draw_text(sh, 18, foot_y + 6, st_str, scol);
            char hbuf[24];
            hbuf[0] = 'H'; hbuf[1] = 'i'; hbuf[2] = 't'; hbuf[3] = ':';
            cc_fmt_u32(hbuf + 4, pi->hit_count);
            cc_draw_text(sh, 198, foot_y + 6, hbuf, COL_TEXT);
        } else {
            char sbuf[40];
            sbuf[0] = 'P'; sbuf[1] = ':';
            cc_fmt_u32(sbuf + 2, st->active_plugins_cnt);
            int k = 0; while (sbuf[k]) k++;
            sbuf[k++] = '/'; sbuf[k++] = '8'; sbuf[k++] = ' ';
            sbuf[k++] = 'H'; sbuf[k++] = 'K'; sbuf[k++] = ':';
            cc_fmt_u32(sbuf + k, st->active_hooks_cnt);
            cc_draw_text(sh, 18, foot_y + 6, sbuf, COL_GREEN);
        }

        char idx_s[24];
        idx_s[0] = '#';
        cc_fmt_u32(idx_s + 1, (uint32_t)st->cursor + 1u);
        int k = 1; while (idx_s[k]) k++;
        idx_s[k++] = '/';
        cc_fmt_u32(idx_s + k, total_rows);
        cc_draw_text(sh, fw - 112, foot_y + 6, idx_s, COL_MUTED);
    }

    cc_rect(sh, 0, foot_y + 36, fw, 36, COL_BG);
    cc_rect(sh, 0, foot_y + 36, fw, 1, COL_BORDER);
    if (st->visible == CC_VIS_HELP_POPUP) {
        cc_draw_text(sh, 18, foot_y + 42, "DISP/SET/返回/触屏:关闭说明    半按快门:秒退拍摄", COL_CYAN);
    } else if (st->visible == CC_VIS_RESET_CONF || st->visible == CC_VIS_HSS_WARN) {
        cc_draw_text(sh, 18, foot_y + 42, "SET:确认执行    返回/回放:取消    半按快门:秒退拍摄", COL_AMBER);
    } else {
        cc_draw_text(sh, 10, foot_y + 42, "前后拨盘:换页 后转轮/上下:选行 SET/左右:调值 DISP:说明 触屏滑动", COL_MUTED);
    }

    /* DISP Detailed Option Help Popup Overlay */
    if (st->visible == CC_VIS_HELP_POPUP) {
        const char *hlbl = "";
        char hval[36];
        int hon = 0;
        cc_get_item_text(st, st->page, st->cursor, &hlbl, hval, &hon);
        CcHelpEntry help;
        cc_get_item_help(st->page, st->cursor, &help);

        int32_t mw = fw - 64, mh = 320;
        int32_t mx = (fw - mw) / 2, my = (fh - mh) / 2 - 14;
        cc_rect(sh, mx - 3, my - 3, mw + 6, mh + 6, COL_CYAN);
        cc_rect(sh, mx, my, mw, mh, COL_BG);
        cc_rect(sh, mx, my, mw, 52, COL_SIDEBAR);
        cc_rect(sh, mx, my + 52, mw, 2, COL_CYAN);

        cc_draw_text(sh, mx + 20, my + 14, hlbl, accent);
        cc_rect(sh, mx + mw - 196, my + 9, 178, 34, hon ? accent : COL_PILL_BG);
        cc_draw_text(sh, mx + mw - 184, my + 14, hval, hon ? COL_DARK_TXT : COL_MUTED);

        cc_draw_text(sh, mx + 20, my + 74,  help.line1, COL_TEXT);
        cc_draw_text(sh, mx + 20, my + 124, help.line2, COL_CYAN);
        cc_draw_text(sh, mx + 20, my + 174, help.line3, COL_AMBER);

        cc_rect(sh, mx + mw - 216, my + mh - 62, 196, 46, COL_CYAN);
        cc_draw_text(sh, mx + mw - 196, my + mh - 50, "关闭(DISP/SET)", COL_DARK_TXT);
        cc_add_touch(mx + mw - 216, my + mh - 62, 196, 46, 7u, 0u);
    }

    /* Overlay Modal Dialogs */
    if (st->visible == CC_VIS_RESET_CONF || st->visible == CC_VIS_HSS_WARN) {
        int32_t mw = 640, mh = 260;
        int32_t mx = (fw - mw) / 2, my = (fh - mh) / 2;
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

    cc_flush_menu_fb(sw, sh, fw, fh);
    g_use_strip_buf = 0u;
}

/* Compact Floating LUT Quick Bar (Hardware-blitted RGB565 strip, 1-shot clean overlay) */
static void cc_render_lut_bar(volatile CcState *st, int32_t sw, int32_t sh) {
    g_touch_region_cnt = 0u;
    int32_t fw = 960, fh = 640;
    cc_calc_viewport(sw, sh, &fw, &fh);
    g_use_strip_buf = 0u;

    CcRgba accent = cc_accent_color(st->theme);
    int32_t bw = fw - 64, bh = 112;
    int32_t bx = 32, by = fh - bh - 24;
    cc_rect(sh, bx - 2, by - 2, bw + 4, bh + 4, accent);
    cc_rect(sh, bx, by, bw, bh, COL_BG);
    cc_hud_badge(sh, bx + 16, by + 10, bw - 32, 32, COL_BG, accent,
                 "实时LUT快捷栏 (左右/拨盘/滑动 · SET确认 · 半按退出)", accent);

    cc_hud_badge(sh, bx + 18, by + 56, 56, 32, COL_PILL_BG, COL_PILL_BG, " <", COL_TEXT);
    cc_add_touch(bx + 18, by + 52, 56, 44, 3u, 0u);

    uint8_t cur_slot = (st->lut_bar_cursor <= 16u) ? st->lut_bar_cursor : 0u;
    const char *cname = (cur_slot == 0u) ? "关闭LUT (原厂色彩)" : k_builtin_lut_names[cur_slot];
    CcRgba ccol = (cur_slot == 0u) ? COL_TEXT : COL_GREEN;
    cc_hud_badge(sh, bx + 84, by + 56, 360, 32, COL_BG, COL_BG, cname, ccol);

    cc_hud_badge(sh, bx + bw - 256, by + 56, 56, 32, COL_PILL_BG, COL_PILL_BG, " >", COL_TEXT);
    cc_add_touch(bx + bw - 256, by + 52, 56, 44, 4u, 0u);

    cc_hud_badge(sh, bx + bw - 190, by + 56, 92, 32, accent, accent, "确认", COL_DARK_TXT);
    cc_add_touch(bx + bw - 190, by + 52, 92, 44, 6u, 0u);

    cc_hud_badge(sh, bx + bw - 90, by + 56, 74, 32, COL_ROW_SEL, COL_ROW_SEL, "关闭", COL_TEXT);
    cc_add_touch(bx + bw - 90, by + 52, 74, 44, 5u, 0u);
}

/* Main eglSwapBuffers Overlay Entry @ 0x064C3CDA */
static void cc_egl_swap_overlay(uint32_t dpy, uint32_t surf) {
    volatile CcState *st = cc_get_state();
    st->frame_ticks++;

    /* Bug 2 Fix (v1.1.1-beta):
     *  1. Auto-close LUT Quick Bar if camera entered native menu or Playback.
     *  2. Immediately free the 1.5 MiB OpenVG VGImage (`g_menu_img`) whenever LumiPrism menu
     *     is closed so Panasonic's native menu NEVER runs out of GPU surface handles/VRAM!
     *  3. NEVER run blocking SD filesystem writes inside eglSwapBuffers (moved to safe UI path). */
    if (st->visible == CC_VIS_LUT_BAR && !cc_is_clean_liveview()) {
        st->visible = CC_VIS_OFF;
        cc_lut_bar_preview(st->lut_slot);
    }
    if ((st->visible == CC_VIS_OFF || st->visible == CC_VIS_LUT_BAR) && g_menu_img != 0u) {
        cc_vg_destroy_img_fn p_destroy = (cc_vg_destroy_img_fn)(uintptr_t)CC_FN_VG_DESTROY_IMG;
        p_destroy(g_menu_img);
        g_menu_img = 0u;
        g_menu_img_w = 0;
        g_menu_img_h = 0;
        g_cached_ui_valid = 0u;
    }

    int32_t sw = 960, sh = 640;
    cc_egl_query_fn p_query = (cc_egl_query_fn)(uintptr_t)CC_FN_EGL_QUERY_SURF;
    if (dpy && surf) {
        int32_t qw = 0, qh = 0;
        if (p_query(dpy, surf, CC_EGL_WIDTH, &qw) && qw >= 320 && qw <= 1920) sw = qw;
        if (p_query(dpy, surf, CC_EGL_HEIGHT, &qh) && qh >= 240 && qh <= 1200) sh = qh;
    }
    g_last_surf_w = sw;
    g_last_surf_h = sh;
    st->active_surf_w = (uint32_t)sw;
    st->active_surf_h = (uint32_t)sh;

    int need_hud = (st->visible == CC_VIS_OFF) &&
                   (st->live_photo_mode || st->burst_hplus_dial2 ||
                    st->af_cdnn_sd_en || st->af_touch_track_en ||
                    st->cinhud_mode || st->cinhud_aspect ||
                    st->hwmon_mode || st->synchro_scan_en || st->dofhud_mode);

    if (st->visible == CC_VIS_OFF && !need_hud)
        return;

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
