// RULES-ACTIVE-GLOBAL
#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/mod_hook.h"
#include "../mod/s5_shared_state.h"
#include "../mod/s5_vid_catalog.h"
#include "../mod/mod_plugin_mgr.c"
#include "../mod/mod_s5p3.c"
#include "cc_font_zh.h"
#include "cc_help_zh.h"
#include "cc_help_en.h"
#include "cc_i18n_en.h"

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
#define CC_FN_VG_FLUSH         0x065D92A3u /* void (void) */
#define CC_FN_VG_FINISH        0x065D92CBu /* void (void) */
#define CC_FN_VG_GET_ERROR     0x065D92F3u /* uint32_t (void) */
#define CC_FN_VG_GET_CTX       0x065DAAB5u /* void* (void) — current active OpenVG context */
#define CC_FN_VG_SETI          0x065D93D7u
#define CC_FN_VG_GETI          0x065D9451u
#define CC_FN_VG_SETFV         0x065D93F3u
#define CC_FN_VG_CLEAR         0x065D9B0Du
#define CC_FN_VG_CREATE_IMG    0x065D9E79u /* VGImage (VGImageFormat, VGint w, VGint h, VGbitfield qual) */
#define CC_FN_VG_DESTROY_IMG   0x065D9EA1u /* void (VGImage) */
#define CC_FN_VG_IMG_SUBDATA   0x065D9EF1u /* void (VGImage, const void*, VGint stride, fmt, x, y, w, h) */
#define CC_FN_VG_SET_PIXELS    0x065DA021u /* void (dx, dy, VGImage src, sx, sy, w, h) */
#define CC_FN_VG_WRITE_PIXELS  0x065DA06Du /* void (const void*, stride, fmt, dx, dy, w, h) */
#define CC_FN_EGL_GET_THR      0x064C0D33u /* uint32_t* (void) — EGLThreadState*, [2]=current API (0x30A1=OpenVG) */
#define CC_FN_EGL_QUERY_SURF   0x064C2181u
#define CC_FN_COMMIT_UI        0x0683291Du /* void (void) — immediately schedules native UI/OpenVG redraw */
#define CC_EGL_OPENVG_API      0x30A1u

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
#define CC_VA_SYS_LANG_OSD     0x0B1C3D68u /* u8: 0x073636A6 active OSD lang (0=JP,1=EN,6=SC,7=TC) */
#define CC_VA_SYS_LANG_PERS    0x062B038Cu /* u8: 0x0682102A persistent lang mirror */

/* User rule D5: SC(6) or TC(7) -> Simplified Chinese (0); EN or any other -> English (1) */
static inline int cc_probe_sys_lang_is_en(void) {
    uint8_t l = *(const volatile uint8_t *)(uintptr_t)CC_VA_SYS_LANG_OSD;
    if (l == 0xFFu || l > 28u) {
        l = *(const volatile uint8_t *)(uintptr_t)CC_VA_SYS_LANG_PERS;
    }
    if (l == 6u || l == 7u) return 0;
    /* In headless QEMU uninitialized RAM may read 0; still default non-ZH -> EN per D5! */
    return 1;
}

static inline int cc_is_en(void) {
    const volatile S5V12ExtState *e = (const volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
    uint8_t mode = (e->magic == S5_V12_EXT_MAGIC) ? e->ui_lang : 0u;
    if (mode == 1u) return 0; /* Manual override: ZH-Hans */
    if (mode == 2u) return 1; /* Manual override: English */
    return cc_probe_sys_lang_is_en(); /* 0 = Auto follow camera language */
}
#define CC_VA_PHOTO_STYLE      0x08CC1864u /* Photo Style */
#define CC_VA_LUT_SLOT_PTRS    0x08A9D47Cu /* ISP 0xBEEF slot pointers */
#define CC_VA_LUT_SEL_ID       0x08CC576Au
#define CC_RAW_KEY_FN1_DEL     0x00000080u /* Hardware-verified B0: Rear Fn1 / Delete-Back (LiveView only) */
#define CC_RAW_KEY_FN2         0x00100000u /* Hardware-verified B0: Front lens-side Fn2 */

#ifndef CC_STATE_ADDR
#define CC_STATE_ADDR          S5_MOD_STATE_ADDR
#endif
#ifndef CC_SD_LUT_BUF_ADDR
#define CC_SD_LUT_BUF_ADDR     (S5_MOD_STATE_ADDR + 0x2200u)
#endif

#ifndef CC_VIS_MODS_MGR
#define CC_VIS_MODS_MGR        7u /* Dynamic Luminol S5P3 MODS/LIST.TXT manager */
#endif
#ifndef CC_VIS_CLEANSD_CONF
#define CC_VIS_CLEANSD_CONF    8u /* CleanSD confirmation modal (default focus: Cancel!) */
#endif
#ifndef CC_VIS_PICKER
#define CC_VIS_PICKER          9u /* Native-style vertical scrollable quick-picker submenu */
#endif

typedef void     (*cc_vg_void_fn)(void);
typedef uint32_t (*cc_vg_u32_fn)(void);
typedef void    *(*cc_vg_ptr_fn)(void);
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
    int16_t x0, y0, x1, y1;
    uint8_t action;
    uint8_t param;
    uint8_t pad[2];
} CcTouchRegion;

#define CC_MAX_TOUCH_REGIONS 64u
/* Double-buffered touch regions live in S5_CORE_SCRATCH_BASE + 0x12800u (1.5 KiB, ends 0x0725FE00 < MBG3)! */
#define g_touch_regions_buf ((CcTouchRegion (*)[CC_MAX_TOUCH_REGIONS])(uintptr_t)(S5_CORE_SCRATCH_BASE + 0x12800u))
static uint32_t      g_touch_region_cnt_buf[2] = { 0u, 0u };
static volatile uint8_t g_touch_front = 0u;
static uint8_t       g_touch_back = 1u;
static int32_t       g_ui_fw = 960;
static int32_t       g_ui_fh = 640;
static uint8_t       g_pending_ttl_val    = 0u;
static uint8_t       g_pending_autosave   = 0u; /* Deferred safe-context auto-save (NEVER inside eglSwapBuffers/shutter!) */
static uint8_t       g_pending_ext_save   = 0u; /* Deferred KV3 flush for S5V12ExtState */
static uint8_t       g_pending_lutf_save  = 0u; /* Deferred A:\S5_LUTF.BIN favorites flush */
static uint8_t       g_saving_cfg         = 0u; /* Non-reentrant SD save guard */
static uint32_t      g_prev_raw_b0        = 0u; /* Rising-edge detector for physical Fn2 / Fn1 LUT hotkey */
static uint32_t      g_hotkey_swallow_bit = 0u; /* Mask held hotkey bit so stock Fn action doesn't collide */
static uint32_t      g_raw_tick_div       = 0u; /* Rate-limiter for pmgr_tick_all in cc_on_raw_input */
static uint8_t       g_mods_cursor        = 0u; /* Cursor in CC_VIS_MODS_MGR */
static uint8_t       g_mods_scroll        = 0u; /* Scroll top in CC_VIS_MODS_MGR */
static uint8_t       g_mods_scanned       = 0u; /* Lazy directory scan once per menu open */
static int8_t        g_p3_view_slot       = -1; /* >=0: browsing S5P3 plugin's UI3 items */
static uint8_t       g_p3_item_cur        = 0u; /* Selected UI3 item index within g_p3_view_slot */
static uint8_t       g_p3_item_scroll     = 0u; /* Scroll top within g_p3_view_slot */
static uint8_t       g_cleansd_confirm_btn = 0u;/* 0=Cancel (DEFAULT SAFE), 1=Confirm */
static uint8_t       g_reset_confirm_btn   = 0u;/* 0=Cancel (DEFAULT SAFE), 1=Confirm */
static uint8_t       g_hss_confirm_btn     = 0u;/* 0=Cancel (DEFAULT SAFE), 1=Confirm */
static uint8_t       g_pick_page          = 0u; /* Active page of CC_VIS_PICKER */
static uint8_t       g_pick_row           = 0u; /* Active row of CC_VIS_PICKER */
static uint8_t       g_pick_cnt           = 0u; /* Total options in CC_VIS_PICKER */
static uint8_t       g_pick_cursor        = 0u; /* Highlighted index in CC_VIS_PICKER */
static uint8_t       g_pick_scroll        = 0u; /* Scroll top in CC_VIS_PICKER */
static uint8_t       g_pick_orig          = 0u; /* Original value for cancel/restore */
static uint8_t       g_pick_ret_vis       = CC_VIS_MENU; /* Return view after picker closes */
static uint8_t       g_scene_preset       = 0u; /* 0=Custom,1=LUT Only,2=Cinema,3=Portrait,4=Wildlife,5=Street */
static uint32_t      g_lut_fav_bits       = 0x0000001Eu; /* Default favorite built-ins: 1..4 */
static uint8_t       g_lut_fav_loaded     = 0u;
static char          g_p3_toast_msg[48]; /* Custom S5P3 plugin toast string (toast_code == 9) */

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

/* ---- 60 FPS Hardware-Blitted RGB565 32-Row Dirty-Strip Rasterizer (v1.2.0 Scheme C) ----
 * Strip buffer lives in S5_CORE_SCRATCH_BASE (0x0724D000, 64 KiB) — frees 32 KiB Core .bss,
 * halves vgImageSubData calls (40->20 LCD / 48->24 EVF), & skips unchanged strips per frame! */
#define CC_STRIP_H          32
#define CC_MAX_STRIPS       24u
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

/* Draw command list lives in S5_CORE_SCRATCH_BASE + 0x11000u (4.3 KiB), freeing +4.3 KiB Core .bss! */
#define g_cmds ((CcDrawCmd *)(uintptr_t)(S5_CORE_SCRATCH_BASE + 0x11000u))
static uint32_t  g_cmd_cnt = 0u;
/* Text arena lives in tail 4 KiB of S5_CORE_SCRATCH_BASE (0x0725D000), freeing +3 KiB Core .bss! */
#define g_text_arena ((char *)(uintptr_t)(S5_CORE_SCRATCH_BASE + 0x10000u))
static uint32_t  g_text_arena_used = 0u;
#define g_fb_strip ((uint16_t *)(uintptr_t)S5_CORE_SCRATCH_BASE)
static uint32_t  g_prev_strip_hash[CC_MAX_STRIPS];
static uint32_t  g_menu_img = 0u;
static int32_t   g_menu_img_w = 0;
static int32_t   g_menu_img_h = 0;
static uint32_t  g_strip_img = 0u;      /* 64 KiB fallback single-strip VGImage when full-screen VRAM is fragmented */
static int32_t   g_strip_img_w = 0;
static uintptr_t g_vg_bound_ctx = 0u;   /* Tracks active OpenVG context pointer to prevent VG_BAD_HANDLE hangs */
static uint32_t  g_vg_bound_dpy = 0u;
static uint32_t  g_vg_bound_surf = 0u;
static volatile uint32_t g_strip_busy = 0u; /* Non-reentrant guard for shared 64 KiB g_fb_strip scratch */
static uint32_t  g_cached_ui_hash = 0u;
static uint32_t  g_cached_state_digest = 0u;
static uint8_t   g_cached_ui_valid = 0u;
static uint8_t   g_use_strip_buf = 0u; /* 1 while recording menu frame into display list */

static inline void cc_trigger_ui_redraw(void) {
    /* Trigger native Panasonic UI redraw immediately after any key/dial/touch/exit event */
    if (mod_read_u16(CC_FN_COMMIT_UI & ~1u) != 0u) {
        ((cc_vg_void_fn)(uintptr_t)CC_FN_COMMIT_UI)();
    }
}

static inline void cc_vg_finish_safe(void) {
    if (mod_read_u16(CC_FN_VG_FINISH & ~1u) != 0u) {
        ((cc_vg_void_fn)(uintptr_t)CC_FN_VG_FINISH)();
    }
}

static inline uint32_t cc_vg_get_error_safe(void) {
    if (mod_read_u16(CC_FN_VG_GET_ERROR & ~1u) != 0u) {
        return ((cc_vg_u32_fn)(uintptr_t)CC_FN_VG_GET_ERROR)();
    }
    return 0u;
}

/* Verify current eglSwapBuffers thread is bound to OpenVG (not GLES) and return its VGContext*.
 * In headless QEMU where firmware VG internals are stubbed (0), returns 1 cleanly. */
static inline int cc_check_openvg_ctx(uintptr_t *out_ctx) {
    if (mod_read_u16(CC_FN_EGL_GET_THR & ~1u) != 0u) {
        const volatile uint32_t *thr = (const volatile uint32_t *)((cc_vg_ptr_fn)(uintptr_t)CC_FN_EGL_GET_THR)();
        if (!thr || thr[2] != CC_EGL_OPENVG_API) return 0;
    }
    if (mod_read_u16(CC_FN_VG_GET_CTX & ~1u) != 0u) {
        void *ctx = ((cc_vg_ptr_fn)(uintptr_t)CC_FN_VG_GET_CTX)();
        if (!ctx) return 0;
        if (out_ctx) *out_ctx = (uintptr_t)ctx;
        return 1;
    }
    if (out_ctx) *out_ctx = 1u;
    return 1;
}

static void cc_release_vg_images(int destroy_handles) {
    if (destroy_handles) {
        cc_vg_destroy_img_fn p_destroy = (cc_vg_destroy_img_fn)(uintptr_t)CC_FN_VG_DESTROY_IMG;
        if (g_menu_img != 0u)  p_destroy(g_menu_img);
        if (g_strip_img != 0u) p_destroy(g_strip_img);
    }
    g_menu_img = 0u;
    g_menu_img_w = 0;
    g_menu_img_h = 0;
    g_strip_img = 0u;
    g_strip_img_w = 0;
    g_cached_ui_valid = 0u;
    for (uint32_t i = 0u; i < CC_MAX_STRIPS; ++i) g_prev_strip_hash[i] = 0u;
}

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

static int cc_scan_sd_luts(void) {
    CcColorCmdReq req;
    req.subcmd   = 5u; /* COL_CMD_SCAN_SD_LUTS */
    req.y_plane  = 0;
    req.uv_plane = 0;
    req.width    = 0u;
    req.height   = 0u;
    req.stride   = 0u;
    req.is_nv12  = 0u;
    req.is_vlog  = 0u;
    req.pad[0]   = 0u;
    req.pad[1]   = 0u;
    return pmgr_call_custom(S5_PID_COLOR, &req);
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

static const CcRgba COL_BG       = { F004, F004, F008, F100, RGB565(8, 10, 14),    0u }; /* Pure LUMIX obsidian */
static const CcRgba COL_SIDEBAR  = { F008, F008, F011, F100, RGB565(18, 20, 28),   0u };
static const CcRgba COL_CARD     = { F011, F011, F014, F100, RGB565(24, 28, 38),   0u };
static const CcRgba COL_ROW_SEL  = { F018, F018, F024, F100, RGB565(40, 44, 60),   0u };
static const CcRgba COL_BORDER   = { F024, F024, F035, F100, RGB565(64, 70, 90),   0u };
static const CcRgba COL_TEXT     = { F094, F094, F100, F100, RGB565(246, 248, 255),0u };
static const CcRgba COL_MUTED    = { F055, F055, F070, F100, RGB565(156, 166, 194),0u };
static const CcRgba COL_GREEN    = { F014, F085, F055, F100, RGB565(46, 222, 142), 0u };
static const CcRgba COL_RED      = { F094, F024, F024, F100, RGB565(242, 72, 72),  0u };
static const CcRgba COL_AMBER    = { F100, F070, F014, F100, RGB565(240, 173, 20), 0u }; /* #F0AD14 Panasonic Amber */
static const CcRgba COL_CYAN     = { F018, F085, F100, F100, RGB565(48, 214, 255), 0u };
static const CcRgba COL_DARK_TXT = { F004, F004, F008, F100, RGB565(8, 10, 14),    0u };
static const CcRgba COL_PILL_BG  = { F014, F018, F024, F100, RGB565(36, 44, 62),   0u };
static const CcRgba COL_HUD_BG   = { F004, F004, F008, F070, RGB565(14, 16, 24),   0u };
static const CcRgba COL_BLUE_DOF = { F018, F055, F100, F055, RGB565(46, 140, 255), 0u };
static const CcRgba COL_CYN_DOF  = { F018, F085, F100, F055, RGB565(48, 214, 255), 0u };
static const CcRgba COL_GRN_DOF  = { F014, F085, F035, F055, RGB565(36, 216, 88),  0u };
static const CcRgba COL_AMB_DOF  = { F100, F070, F014, F055, RGB565(240, 173, 20), 0u };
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

/* Row counts per page (v1.2.0) */
static const uint8_t k_page_rows[CC_PAGE_COUNT] = {
    15u, /* Page 0: Video & Audio (incl. 3K OG 24/25p, desqueeze, nroff, 44-Spec Favorites) */
    10u, /* Page 1: AF & AI (+LiDAR unlock/offset, mfasst/MF gate) */
    12u, /* Page 2: Photo & Burst (PR#85 v2.6 hzoom, PR#66 timelapse) */
    18u, /* Page 3: Color LUT, Film, Beauty (+ARIA Log, 256/512 cap, wm frame/half/pose) */
     5u, /* Page 4: Live Photo & Format Factory (+ISO HDR Gain Map [EXPERIMENTAL]) */
    17u, /* Page 5: Flash & Pro Monitoring (+opt-in Fn2 flash preview, real synchro/gyro) */
    14u, /* Page 6: Storage, System & Connectivity (+cleansd, S5_DK.LOG, UI Language) */
    16u, /* Page 7: Plugins, S5P3 LIST.TXT, Theme, Save/Load, Reset, Body, Version & Scene Preset */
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

/* Incremental per-item plugin apply: avoids reloading all 8 plugins & flushing 24 strips on every toggle! */
static void cc_apply_for_item(volatile CcState *st, uint8_t page, uint8_t row) {
    if (page == 0u) {
        pmgr_sync_one_plugin(S5_PID_VIDEO, st);
    } else if (page == 1u) {
        pmgr_sync_one_plugin(S5_PID_AF, st);
    } else if (page == 2u) {
        pmgr_sync_one_plugin(S5_PID_PHOTO, st);
    } else if (page == 3u) {
        pmgr_sync_one_plugin(S5_PID_COLOR, st);
        if (row == 12u) pmgr_sync_one_plugin(S5_PID_PHOTO, st);
        else if (row >= 15u) pmgr_sync_one_plugin(S5_PID_LIVE, st);
    } else if (page == 4u) {
        pmgr_sync_one_plugin(S5_PID_LIVE, st);
    } else if (page == 5u) {
        if (row <= 3u || row == 16u) pmgr_sync_one_plugin(S5_PID_FLASH, st);
        else pmgr_sync_one_plugin(S5_PID_MONITOR, st);
        if (row == 12u) pmgr_sync_one_plugin(S5_PID_COLOR, st); /* False color shares LiveView LUT slot */
    } else if (page == 6u) {
        pmgr_sync_one_plugin(S5_PID_SYSTEM, st);
    } else {
        pmgr_sync_all_plugins(st);
    }
    g_cached_ui_valid = 0u;
}

static void cc_lutf_load(void) {
    if (g_lut_fav_loaded) return;
    g_lut_fav_loaded = 1u;
    uint8_t buf[12];
    uint32_t got = 0u;
    if ((pmgr_api_fs_read_file("A:\\S5_LUTF.BIN", buf, sizeof(buf), &got) ||
         pmgr_api_fs_read_file("B:\\S5_LUTF.BIN", buf, sizeof(buf), &got)) &&
        got >= 8u && buf[0] == 'L' && buf[1] == 'F' && buf[2] == 'A' && buf[3] == 'V') {
        g_lut_fav_bits = (uint32_t)buf[4] | ((uint32_t)buf[5] << 8) |
                         ((uint32_t)buf[6] << 16) | ((uint32_t)buf[7] << 24);
    }
}

static void cc_lutf_save(void) {
    uint8_t buf[8];
    buf[0] = 'L'; buf[1] = 'F'; buf[2] = 'A'; buf[3] = 'V';
    buf[4] = (uint8_t)(g_lut_fav_bits & 0xFFu);
    buf[5] = (uint8_t)((g_lut_fav_bits >> 8) & 0xFFu);
    buf[6] = (uint8_t)((g_lut_fav_bits >> 16) & 0xFFu);
    buf[7] = (uint8_t)((g_lut_fav_bits >> 24) & 0xFFu);
    (void)(pmgr_api_fs_write_file("A:\\S5_LUTF.BIN", buf, sizeof(buf)) ||
           pmgr_api_fs_write_file("B:\\S5_LUTF.BIN", buf, sizeof(buf)));
}

static uint8_t cc_lut_bar_step(uint8_t cur, int dir) {
    int fav_only = s5_ext_state()->lut_fav_only ? 1 : 0;
    if (!fav_only || (g_lut_fav_bits & 0x1FFFFu) == 0u)
        return (uint8_t)((cur + 17 + dir) % 17);
    for (int step = 1; step <= 17; ++step) {
        uint8_t cand = (uint8_t)((cur + 17 * 2 + dir * step) % 17);
        if (cand == 0u || ((g_lut_fav_bits >> cand) & 1u)) return cand;
    }
    return cur;
}

static void cc_p3_ui_toast(const char *msg, uint16_t ms) {
    volatile CcState *st = cc_get_state();
    if (msg && msg[0]) {
        uint32_t i = 0u;
        while (msg[i] && i + 1u < sizeof(g_p3_toast_msg)) {
            g_p3_toast_msg[i] = msg[i];
            i++;
        }
        g_p3_toast_msg[i] = '\0';
        st->toast_code = 9u;
    } else {
        g_p3_toast_msg[0] = '\0';
        st->toast_code = 6u;
    }
    uint32_t ticks = (ms >= 480u) ? (uint32_t)(ms / 16u) : 60u;
    if (ticks > 240u) ticks = 240u;
    st->toast_ticks = (uint8_t)ticks;
    g_cached_ui_valid = 0u;
}
static void cc_p3_ui_invalidate(void) { g_cached_ui_valid = 0u; }
static int  cc_p3_ui_is_open(void) { return (cc_get_state()->visible != CC_VIS_OFF) ? 1 : 0; }
static void cc_p3_ui_open(void) {
    volatile CcState *st = cc_get_state();
    st->visible = CC_VIS_MODS_MGR;
    g_cached_ui_valid = 0u;
}
static void cc_p3_ui_close(int sv) {
    volatile CcState *st = cc_get_state();
    if (sv && st->dirty) g_pending_autosave = 1u;
    st->visible = CC_VIS_OFF;
}

static void cc_reset_all_factory(volatile CcState *st) {
    s5p3_unload_all(S5P3_DEINIT_UNLOAD);
    pmgr_unload_all(st);
    volatile S5V12ExtState *e = s5_ext_state();
    e->lidar_en = 0u; e->lidar_osd_en = 0u; e->lidar_offset = 0;
    e->mfasst_en = 0u; e->mfasst_mf_gate = 0u; e->aria_log_en = 0u;
    e->lut_follow_style = 0u; e->lut_fav_only = 0u; e->lut_max_cap_hi = 0u;
    e->hdrgm_ev = 0u; e->wm_mode = 0u; e->wm_half_frame = 0u; e->wm_pose_auto = 0u;
    e->flash_fn2_preview = 0u; e->cleansd_priv = 0u; e->debug_log_en = 0u;
    e->flare_mode = 0u; e->pbbatch_en = 0u;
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
    int sv_ok = cc_save_cfg_to_sd(st); /* Persist factory-reset clean state to SD too */
    if (sv_ok) { st->toast_code = 3u; st->toast_ticks = 90u; }
    (void)s5p3_ext_save_to_kv();
}

/* ---- Entry Point & Boot Autoload ---- */
static void cc_boot_autoload_once(volatile S5ModTable *tbl, volatile CcState *st) {
    pmgr_init_api(tbl, st);
    (void)cc_load_cfg_from_sd(st);
    st->live_photo_mode = 0u;
    s5p3_init(tbl ? tbl->drive_idx : 0u);
    static const S5P3UiHost k_ui_host = {
        cc_p3_ui_toast, cc_p3_ui_invalidate, cc_p3_ui_is_open, cc_p3_ui_open, cc_p3_ui_close
    };
    s5p3_bind_ui_host(&k_ui_host);
    s5p3_ext_load_from_kv();
    cc_lutf_load();
    cc_apply_all_plugins(st);
    (void)s5p3_boot_load_list_txt();
    g_cached_ui_valid = 0u;
    for (uint32_t i = 0u; i < CC_MAX_STRIPS; ++i) g_prev_strip_hash[i] = 0u;
}

static void cc_open_from_setup_menu(void) {
    volatile CcState *st = cc_get_state();
    /* Prepare all UI fields BEFORE flipping st->visible (prevents EGL/UI cross-thread race!)
     * Note: ldr_setup_menu_trampoline exits via 0x068598D1 which calls commit_ui (0x0683291c). */
    st->cursor = 0u;
    st->scroll_top = 0u;
    g_mods_scanned = 0u;
    g_cached_ui_valid = 0u;
    for (uint32_t i = 0u; i < CC_MAX_STRIPS; ++i) g_prev_strip_hash[i] = 0u;
    pmgr_refresh_counts(st);
    __asm__ volatile("dmb sy" ::: "memory");
    st->visible = CC_VIS_MENU;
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

/* ---- Native-Style Vertical Quick-Picker Submenu (all >=4-option enum rows) ---- */
static uint8_t cc_picker_count(uint8_t page, uint8_t row) {
    if (page == 0u) return (row == 2u || row == 13u) ? 4u : 0u;
    if (page == 1u) {
        if (row == 3u) return 11u; /* AI Subject Category */
        return (row == 0u || row == 2u) ? 4u : 0u;
    }
    if (page == 2u) return (row == 8u) ? 5u : 0u;
    if (page == 3u) {
        if (row == 1u)  return 17u; /* LUT Slot */
        if (row == 5u)  return 16u; /* Dual LUT */
        if (row == 10u) return 8u;  /* 81nm Film Stock */
        if (row == 15u) return 6u;  /* Watermark Frame */
        return (row == 3u || row == 9u || row == 12u) ? 4u : 0u;
    }
    if (page == 4u) return (row == 4u) ? 4u : 0u;
    if (page == 5u) {
        if (row == 8u) return 6u;   /* Aspect Guide */
        if (row == 5u) return 5u;   /* WFM Pos */
        return (row == 0u) ? 4u : 0u;
    }
    if (page == 6u) return (row == 0u) ? 4u : 0u;
    if (page == 7u) return (row == 15u) ? 6u : 0u;
    return 0u;
}

static void cc_apply_scene_preset(volatile CcState *st, uint8_t idx) {
    g_scene_preset = (idx < 6u) ? idx : 0u;
    if (g_scene_preset == 0u) return;
    /* Clear feature toggles cleanly while preserving theme, favorites mask, SD LUT name & calibration */
    st->video_unlock = 0u; st->video_unlimit_rec = 0u; st->video_3k_og = 0u; st->video_true24p = 0u;
    st->video_s35_48p = 0u; st->video_alli = 0u; st->video_sq10bit = 0u; st->video_hevc_mode = 0u;
    st->video_desqueeze = 0u; st->video_hdmi_mode = 0u; st->video_lpcm24 = 0u; st->cinema_mode = 0u;
    st->video_3dnr_off = 0u; st->af_enhance_mode = 0u; st->af_afs_mode = 0u; st->af_cdnn_sd_en = 0u;
    st->af_touch_track_en = 0u; st->burst_hplus_dial2 = 0u; st->burst_es_mode = 0u; st->burst_afc_mode = 0u;
    st->burst_eshut_sound = 0u; st->color_engine_mode = 0u; st->lut_slot = 0u; st->sd_lut_active = 0u;
    st->lut_dither_on = 0u; st->lut_all_styles = 0u; st->playback_lut_fix = 0u; st->lut_hotkey = 0u;
    st->beauty_mode = 0u; st->wfm_mode = 0u; st->cinhud_mode = 0u; st->gyroflow_en = 0u;
    st->hwmon_mode = 0u; st->sd_playback_fix = 1u; st->sd_safefmt_en = 1u; st->shutoff_mode = 2u;
    if (g_scene_preset == 1u) {
        /* 1: LUT-Only Minimal (ultra-lightweight, only S5_COLOR + S5_SYS playback/safefmt) */
        st->plugin_enable_mask = (uint8_t)((1u << S5_PID_COLOR) | (1u << S5_PID_SYSTEM));
        st->lut_dither_on = 1u; st->lut_all_styles = 1u; st->playback_lut_fix = 1u; st->lut_hotkey = 1u;
    } else if (g_scene_preset == 2u) {
        /* 2: Cinema Video (6K/3K OG, unlimited rec, 24p, LPCM24, Cinema NR off, AF-C anti-pulse, WFM, Gyroflow) */
        st->plugin_enable_mask = 0xFFu;
        st->video_unlock = 1u; st->video_unlimit_rec = 1u; st->video_3k_og = 3u; st->video_true24p = 1u;
        st->video_lpcm24 = 1u; st->cinema_mode = 1u; st->video_3dnr_off = 1u; st->video_menu_preset = 1u;
        st->af_enhance_mode = 1u; st->af_damping_lvl = 1u; st->af_cdnn_sd_en = 1u;
        st->wfm_mode = 1u; st->cinhud_mode = 1u; st->gyroflow_en = 1u; st->hwmon_mode = 1u;
        st->sd_power_mode = 2u;
    } else if (g_scene_preset == 3u) {
        /* 3: Portrait Film (Human Eye v1.2, Fuji CC/Film Sim ready, 4x4 dither, subtle beauty, Fn2 LUT bar) */
        st->plugin_enable_mask = 0xFFu;
        st->af_afs_mode = 3u; st->af_cdnn_sd_en = 2u; st->af_touch_track_en = 1u;
        st->lut_slot = 1u; st->lut_dither_on = 1u; st->lut_all_styles = 1u; st->playback_lut_fix = 1u;
        st->lut_hotkey = 1u; st->beauty_mode = 1u; st->hwmon_mode = 1u;
    } else if (g_scene_preset == 4u) {
        /* 4: Wildlife & Birds (Bird/Eye v1.2, Dial-II H+ E-Shutter + AF-C Burst Max + Click SFX + 120Hz) */
        st->plugin_enable_mask = 0xFFu;
        st->af_enhance_mode = 2u; st->af_afs_mode = 1u; st->af_cdnn_sd_en = 4u; st->af_touch_track_en = 1u;
        st->burst_hplus_dial2 = 1u; st->burst_es_mode = 2u; st->burst_afc_mode = 2u; st->burst_eshut_sound = 1u;
        st->flash120_mode = 2u; st->sd_power_mode = 3u; st->hwmon_mode = 1u;
    } else if (g_scene_preset == 5u) {
        /* 5: Street & LowLight (All Subjects v1.2, Dial-II H+, Ricoh Positive LUT, 4x4 dither, Fn2 bar) */
        st->plugin_enable_mask = 0xFFu;
        st->af_enhance_mode = 3u; st->af_afs_mode = 3u; st->af_cdnn_sd_en = 1u; st->af_touch_track_en = 2u;
        st->burst_hplus_dial2 = 1u; st->lut_slot = 9u; st->lut_dither_on = 1u; st->lut_all_styles = 1u;
        st->playback_lut_fix = 1u; st->lut_hotkey = 1u; st->hwmon_mode = 1u;
    }
    cc_p3_ui_toast(cc_is_en() ? "Scene preset applied" : "已应用快捷场景预设", 1600u);
}

static uint8_t cc_picker_rw(volatile CcState *st, uint8_t page, uint8_t row, int wr, uint8_t v) {
    volatile S5V12ExtState *e = s5_ext_state();
    uint8_t old = 0u;
    if (page == 0u && row == 2u)       { old = st->video_3k_og;        if (wr) st->video_3k_og = v; }
    else if (page == 0u && row == 13u) { old = st->video_menu_preset;  if (wr) st->video_menu_preset = v; }
    else if (page == 1u && row == 0u)  { old = st->af_enhance_mode;    if (wr) st->af_enhance_mode = v; }
    else if (page == 1u && row == 2u)  { old = st->af_afs_mode;        if (wr) st->af_afs_mode = v; }
    else if (page == 1u && row == 3u)  { old = st->af_cdnn_sd_en;      if (wr) st->af_cdnn_sd_en = v; }
    else if (page == 2u && row == 8u)  { old = st->livend_mode;        if (wr) st->livend_mode = v; }
    else if (page == 3u && row == 1u)  { old = st->lut_slot;           if (wr) st->lut_slot = v; }
    else if (page == 3u && row == 3u)  { old = st->lut_strength_idx;   if (wr) st->lut_strength_idx = v; }
    else if (page == 3u && row == 5u)  { old = st->lut_dual_slot;      if (wr) st->lut_dual_slot = v; }
    else if (page == 3u && row == 9u)  { old = st->lut_hotkey;         if (wr) st->lut_hotkey = v; }
    else if (page == 3u && row == 10u) { old = st->film_stock_idx;     if (wr) st->film_stock_idx = v; }
    else if (page == 3u && row == 12u) { old = st->beauty_mode;        if (wr) st->beauty_mode = v; }
    else if (page == 3u && row == 15u) { old = e->wm_mode;             if (wr) e->wm_mode = v; }
    else if (page == 4u && row == 4u)  { old = e->hdrgm_ev;            if (wr) e->hdrgm_ev = v; }
    else if (page == 5u && row == 0u)  { old = st->ttl_mode;           if (wr) st->ttl_mode = v; }
    else if (page == 5u && row == 5u)  { old = st->wfm_pos_sz;         if (wr) st->wfm_pos_sz = v; }
    else if (page == 5u && row == 8u)  { old = st->cinhud_aspect;      if (wr) st->cinhud_aspect = v; }
    else if (page == 6u && row == 0u)  { old = st->sd_power_mode;      if (wr) st->sd_power_mode = v; }
    else if (page == 7u && row == 15u) { old = g_scene_preset;         if (wr) cc_apply_scene_preset(st, v); }
    return old;
}

static void cc_picker_open(volatile CcState *st, uint8_t page, uint8_t row) {
    uint8_t cnt = cc_picker_count(page, row);
    if (cnt < 4u) return;
    uint8_t cur = cc_picker_rw(st, page, row, 0, 0u);
    if (cur >= cnt) cur = 0u;
    g_pick_ret_vis = CC_VIS_MENU;
    g_pick_page = page;
    g_pick_row = row;
    g_pick_cnt = cnt;
    g_pick_orig = cur;
    g_pick_cursor = cur;
    g_pick_scroll = (cur >= 8u) ? (uint8_t)(cur - 7u) : 0u;
    st->visible = CC_VIS_PICKER;
    g_cached_ui_valid = 0u;
}

static void cc_picker_move(int dir) {
    if (g_pick_cnt == 0u) return;
    int nxt = (int)g_pick_cursor + dir;
    if (nxt < 0) nxt = (int)g_pick_cnt - 1;
    if (nxt >= (int)g_pick_cnt) nxt = 0;
    g_pick_cursor = (uint8_t)nxt;
    if (g_pick_cursor < g_pick_scroll) g_pick_scroll = g_pick_cursor;
    if (g_pick_cursor >= g_pick_scroll + 8u) g_pick_scroll = (uint8_t)(g_pick_cursor - 7u);
    g_cached_ui_valid = 0u;
}

static void cc_picker_commit(volatile CcState *st, uint8_t val) {
    if (g_pick_page == 5u && g_pick_row == 0u && val > 0u && st->ttl_mode == 0u && !st->hss_warn_ack) {
        g_pending_ttl_val = val;
        g_hss_confirm_btn = 0u;
        st->visible = CC_VIS_HSS_WARN;
        g_cached_ui_valid = 0u;
        return;
    }
    (void)cc_picker_rw(st, g_pick_page, g_pick_row, 1, val);
    if (g_pick_page == 3u && g_pick_row == 1u) {
        st->sd_lut_active = (val == 16u) ? 1u : 0u;
        if (val > 0u) st->color_engine_mode = 0u;
        if (st->lut_style_bind) {
            uint8_t idx = s5_style_to_map_idx(*(const volatile uint8_t *)(uintptr_t)CC_VA_PHOTO_STYLE);
            st->style_lut_map[idx] = val;
        }
    }
    if ((g_pick_page == 3u && g_pick_row == 15u) || (g_pick_page == 4u && g_pick_row == 4u)) {
        s5_ext_state()->dirty = 1u;
        g_pending_ext_save = 1u;
    }
    st->dirty = 1u;
    st->visible = g_pick_ret_vis;
    cc_apply_for_item(st, g_pick_page, g_pick_row);
    g_cached_ui_valid = 0u;
    cc_trigger_ui_redraw();
}

/* ---- Row Action Dispatch (delta = -1 left / +1 right / 0 toggle or open picker) ---- */
static void cc_adjust_item(volatile CcState *st, uint8_t page, uint8_t row, int delta) {
    if (delta == 0 && cc_picker_count(page, row) >= 4u) {
        cc_picker_open(st, page, row);
        return;
    }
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
        volatile S5V12ExtState *e = s5_ext_state();
        switch (row) {
            case 0u: st->af_enhance_mode   = (uint8_t)((st->af_enhance_mode   + 4 + step) % 4); break;
            case 1u: st->af_damping_lvl    = (uint8_t)((st->af_damping_lvl    + 3 + step) % 3); break;
            case 2u: st->af_afs_mode       = (uint8_t)((st->af_afs_mode       + 4 + step) % 4); break;
            case 3u: st->af_cdnn_sd_en     = (uint8_t)((st->af_cdnn_sd_en     + 11 + step) % 11); break;
            case 4u: st->af_box_osd_hide  ^= 1u; break;
            case 5u: st->af_touch_track_en = (uint8_t)((st->af_touch_track_en + 3 + step) % 3); break;
            case 6u: e->lidar_en          ^= 1u; e->dirty = 1u; g_pending_ext_save = 1u; break;
            case 7u: {
                int32_t v = (int32_t)e->lidar_offset + ((delta == 0) ? 0 : (step * 25));
                if (delta == 0) v = 0;
                if (v < -1000) v = -1000;
                if (v > 1000) v = 1000;
                e->lidar_offset = (int16_t)v; e->dirty = 1u; g_pending_ext_save = 1u; break;
            }
            case 8u: e->mfasst_en         ^= 1u; e->dirty = 1u; g_pending_ext_save = 1u; break;
            case 9u: e->mfasst_mf_gate    ^= 1u; e->dirty = 1u; g_pending_ext_save = 1u; break;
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
        volatile S5V12ExtState *e = s5_ext_state();
        switch (row) {
            case 0u: st->color_engine_mode = (uint8_t)((st->color_engine_mode + 3 + step) % 3); break;
            case 1u:
                st->lut_slot = (uint8_t)((st->lut_slot + 17 + step) % 17);
                st->sd_lut_active = (st->lut_slot == 16u) ? 1u : 0u;
                if (st->lut_slot > 0u) st->color_engine_mode = 0u;
                if (st->lut_style_bind) {
                    uint8_t idx = s5_style_to_map_idx(*(const volatile uint8_t *)(uintptr_t)CC_VA_PHOTO_STYLE);
                    st->style_lut_map[idx] = st->lut_slot;
                }
                break;
            case 2u:
                if (delta == 0) {
                    st->sd_lut_active ^= 1u;
                    if (st->sd_lut_active) {
                        st->lut_slot = 16u;
                        st->color_engine_mode = 0u;
                        if (st->sd_lut_count == 0u) (void)cc_scan_sd_luts();
                    }
                } else {
                    if (st->sd_lut_count == 0u) (void)cc_scan_sd_luts();
                    if (st->sd_lut_count > 0u) {
                        uint8_t cnt = st->sd_lut_count;
                        st->sd_lut_index = (uint8_t)((st->sd_lut_index + cnt + step) % cnt);
                        const char *nm = (const char *)(uintptr_t)(S5_MOD_STATE_ADDR + 0x0100u + (uint32_t)st->sd_lut_index * CC_NAME_LEN);
                        uint32_t j = 0u;
                        while (j + 1u < CC_NAME_LEN && nm[j]) { st->sd_fname[j] = nm[j]; j++; }
                        st->sd_fname[j] = '\0';
                        st->sd_lut_loaded = 0u; /* Will be set 1 once S5_COLOR finishes parsing! */
                        st->sd_lut_active = 1u;
                        st->lut_slot = 16u;
                        st->color_engine_mode = 0u;
                    } else {
                        st->sd_lut_active ^= 1u;
                    }
                }
                break;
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
            case 13u: e->aria_log_en      ^= 1u; e->dirty = 1u; g_pending_ext_save = 1u; break;
            case 14u: e->lut_max_cap_hi    = (uint8_t)((e->lut_max_cap_hi + 3 + step) % 3); e->dirty = 1u; g_pending_ext_save = 1u; break;
            case 15u: e->wm_mode           = (uint8_t)((e->wm_mode + 6 + step) % 6); e->dirty = 1u; g_pending_ext_save = 1u; break;
            case 16u: e->wm_half_frame    ^= 1u; e->dirty = 1u; g_pending_ext_save = 1u; break;
            case 17u: e->wm_pose_auto     ^= 1u; e->dirty = 1u; g_pending_ext_save = 1u; break;
            default: break;
        }
    } else if (page == 4u) {
        volatile S5V12ExtState *e = s5_ext_state();
        switch (row) {
            case 0u:
                st->live_photo_mode ^= 1u;
                st->toast_code = st->live_photo_mode ? 4u : 0u;
                st->toast_ticks = 90u;
                break;
            case 1u: st->live_photo_format = (uint8_t)((st->live_photo_format + 3 + step) % 3); break;
            case 2u: st->fmtfac_hsp_heic  ^= 1u; break;
            case 3u: st->fmtfac_rw2_s5m2  ^= 1u; break;
            case 4u: e->hdrgm_ev           = (uint8_t)((e->hdrgm_ev + 4 + step) % 4); e->dirty = 1u; g_pending_ext_save = 1u; break;
            default: break;
        }
    } else if (page == 5u) {
        switch (row) {
            case 0u: {
                uint8_t nxt = (uint8_t)((st->ttl_mode + 4 + step) % 4);
                if (nxt > 0u && st->ttl_mode == 0u && !st->hss_warn_ack) {
                    g_pending_ttl_val = nxt;
                    g_hss_confirm_btn = 0u;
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
            case 16u: s5_ext_state()->flash_fn2_preview ^= 1u; s5_ext_state()->dirty = 1u; g_pending_ext_save = 1u; break;
            default: break;
        }
    } else if (page == 6u) {
        volatile S5V12ExtState *e = s5_ext_state();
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
            case 10u:
                if (delta != 0) { e->cleansd_priv ^= 1u; e->dirty = 1u; g_pending_ext_save = 1u; }
                else {
                    g_cleansd_confirm_btn = 0u; /* DEFAULT FOCUS = CANCEL! */
                    st->visible = CC_VIS_CLEANSD_CONF;
                    g_cached_ui_valid = 0u;
                    return;
                }
                break;
            case 11u:
                e->debug_log_en ^= 1u;
                s5_diag_set_enabled(e->debug_log_en);
                e->dirty = 1u; g_pending_ext_save = 1u;
                break;
            case 12u:
                (void)p3_sys_log_flush();
                st->toast_code = 7u; st->toast_ticks = 90u;
                g_cached_ui_valid = 0u;
                return;
            case 13u:
                e->ui_lang = (uint8_t)((e->ui_lang + 3u + (uint32_t)step) % 3u);
                e->dirty = 1u; g_pending_ext_save = 1u;
                g_cached_ui_valid = 0u;
                return;
            default: break;
        }
    } else if (page == 7u) {
        if (row < 8u) {
            st->plugin_enable_mask ^= (uint8_t)(1u << row);
        } else if (row == 8u) {
            st->theme = (uint8_t)((st->theme + 3 + step) % 3);
        } else if (row == 9u) {
            (void)cc_save_cfg_to_sd(st);
            (void)s5p3_ext_save_to_kv();
            g_cached_ui_valid = 0u;
            return;
        } else if (row == 10u) {
            (void)cc_load_cfg_from_sd(st);
            s5p3_ext_load_from_kv();
            st->toast_code = 5u;
            st->toast_ticks = 90u;
        } else if (row == 11u) {
            g_reset_confirm_btn = 0u;
            st->visible = CC_VIS_RESET_CONF;
            g_cached_ui_valid = 0u;
            return;
        } else if (row == 12u || row == 14u) {
            return; /* Read-only info rows: do not mark dirty or re-apply plugins */
        } else if (row == 13u) {
            if (!g_mods_scanned) { (void)s5p3_lazy_scan_mods(); g_mods_scanned = 1u; }
            st->visible = CC_VIS_MODS_MGR;
            g_cached_ui_valid = 0u;
            return;
        } else if (row == 15u) {
            cc_apply_scene_preset(st, (uint8_t)((g_scene_preset + 6 + step) % 6));
        }
    }
    st->dirty = 1u;
    cc_apply_for_item(st, page, row);
    cc_trigger_ui_redraw();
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

static uint32_t cc_p3_collect_items(int8_t slot, uint8_t out_idx[16]) {
    uint32_t n = 0u;
    if (slot < 0) return 0u;
    for (uint32_t i = 0u; i < S5P3_UI_MAX_ITEMS && n < 16u; ++i) {
        if (!g_p3_items[i].used || g_p3_items[i].owner != slot) continue;
        if (g_p3_items[i].spec.is_visible && !g_p3_items[i].spec.is_visible(g_p3_items[i].spec.ctx)) continue;
        out_idx[n++] = (uint8_t)i;
    }
    return n;
}

static void cc_p3_invoke_item(uint8_t item_idx, int dir) {
    if (item_idx >= S5P3_UI_MAX_ITEMS || !g_p3_items[item_idx].used) return;
    const S5P3UiItem *it = &g_p3_items[item_idx];
    const S5P3UiItemSpec *sp = &it->spec;
    int32_t prev_owner = g_p3_cur_owner;
    g_p3_cur_owner = it->owner;
    if (sp->kind == 3u && sp->on_action) {
        sp->on_action(sp->ctx);
    } else if (sp->kind == 0u && sp->get_val && sp->set_val) {
        sp->set_val(sp->ctx, sp->get_val(sp->ctx) ? 0 : 1);
    } else if (sp->kind == 1u && sp->get_val && sp->set_val && sp->enum_count > 0u) {
        int32_t cur = sp->get_val(sp->ctx);
        int32_t cnt = (int32_t)sp->enum_count;
        int32_t nxt = (cur + cnt + (dir ? dir : 1)) % cnt;
        sp->set_val(sp->ctx, nxt);
    } else if (sp->kind == 2u && sp->get_val && sp->set_val) {
        int32_t cur = sp->get_val(sp->ctx);
        int32_t stp = (sp->int_step > 0) ? sp->int_step : 1;
        int32_t nxt = cur + ((dir ? dir : 1) * stp);
        if (nxt < sp->int_min) nxt = sp->int_min;
        if (nxt > sp->int_max) nxt = sp->int_max;
        sp->set_val(sp->ctx, nxt);
    }
    g_p3_cur_owner = prev_owner;
    if (g_p3_kv_dirty) g_pending_ext_save = 1u;
    g_cached_ui_valid = 0u;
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
    static const uint8_t k_grp_start[7] = { 0u, 2u, 12u, 6u, 14u, 22u, 32u };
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
    pmgr_sync_one_plugin(S5_PID_VIDEO, st);
    g_cached_ui_valid = 0u;
    cc_trigger_ui_redraw();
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
    pmgr_sync_one_plugin(S5_PID_VIDEO, st);
    g_cached_ui_valid = 0u;
    cc_trigger_ui_redraw();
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
        if (s5_ext_state()->dirty) g_pending_ext_save = 1u;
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

    /* 3. Flush deferred auto-save / KV3 / LUTF safely OUTSIDE eglSwapBuffers & shutter press! */
    if ((g_pending_autosave || g_pending_ext_save || g_pending_lutf_save) &&
        st->visible == CC_VIS_OFF && !(b0 & 0x300u) && cc_is_clean_liveview()) {
        if (g_pending_autosave) {
            g_pending_autosave = 0u;
            if (st->dirty) (void)cc_save_cfg_to_sd(st);
        }
        if (g_pending_ext_save) {
            g_pending_ext_save = 0u;
            if (s5_ext_state()->dirty) (void)s5p3_ext_save_to_kv();
        }
        if (g_pending_lutf_save) {
            g_pending_lutf_save = 0u;
            cc_lutf_save();
        }
    }

    /* 4. Rate-limit plugin tick & Luminol S5P3 SCH3 scheduler (NEVER while native menu is open!) */
    if ((++g_raw_tick_div & 7u) == 0u && st->visible == CC_VIS_OFF && cc_is_clean_liveview()) {
        pmgr_tick_all(st);
        p3_sched_tick(p3_tick_ms());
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

    /* Half-press / full-press shutter -> defer dirty save off shutter thread & instant exit! */
    if (key == 0u || key == 1u) {
        if (st->visible == CC_VIS_LUT_BAR)
            cc_lut_bar_preview(st->lut_slot);
        if (st->dirty) g_pending_autosave = 1u;
        if (s5_ext_state()->dirty) g_pending_ext_save = 1u;
        st->visible = CC_VIS_OFF;
        return 0;
    }
    if (act == 2u) return 1; /* ignore release */

    if (st->visible == CC_VIS_HELP_POPUP) {
        if (key == 9u || key == 7u || key == 0x48u || key == 8u || key == 10u) {
            st->visible = CC_VIS_MENU;
            cc_trigger_ui_redraw();
        }
        return 1;
    }

    if (st->visible == CC_VIS_VID_FAV) {
        switch (key) {
            case 5u: case 0x60u: case 0x0Eu: cc_vid_fav_move(st, -1); cc_trigger_ui_redraw(); return 1;
            case 6u: case 0x61u: case 0x0Fu: cc_vid_fav_move(st, +1); cc_trigger_ui_redraw(); return 1;
            case 3u: case 0x5Eu: case 0x1Eu: case 0x10u: case 0x2Cu: cc_vid_fav_jump_group(st, -1); cc_trigger_ui_redraw(); return 1;
            case 4u: case 0x5Fu: case 0x1Fu: case 0x11u: case 0x2Du: cc_vid_fav_jump_group(st, +1); cc_trigger_ui_redraw(); return 1;
            case 7u: case 0x48u: {
                uint8_t idx = st->vid_fav_cursor % CC_VID_CAT_COUNT;
                st->vid_fav_mask[idx >> 3] ^= (uint8_t)(1u << (idx & 7u));
                st->dirty = 1u;
                pmgr_sync_one_plugin(S5_PID_VIDEO, st);
                g_cached_ui_valid = 0u;
                cc_trigger_ui_redraw();
                return 1;
            }
            case 9u:
                st->video_menu_preset = (st->video_menu_preset == 1u) ? 0u : 1u;
                st->dirty = 1u;
                pmgr_sync_one_plugin(S5_PID_VIDEO, st);
                g_cached_ui_valid = 0u;
                cc_trigger_ui_redraw();
                return 1;
            case 8u: case 10u:
                st->visible = CC_VIS_MENU;
                cc_trigger_ui_redraw();
                return 1;
            default:
                return 1;
        }
    }

    if (st->visible == CC_VIS_MODS_MGR) {
        if (g_p3_view_slot >= 0) {
            uint8_t idxs[16];
            uint32_t cnt = cc_p3_collect_items(g_p3_view_slot, idxs);
            if (cnt == 0u || key == 8u || key == 10u) {
                g_p3_view_slot = -1;
            } else if (key == 5u || key == 0x60u || key == 0x0Eu) {
                g_p3_item_cur = (uint8_t)((g_p3_item_cur + cnt - 1u) % cnt);
            } else if (key == 6u || key == 0x61u || key == 0x0Fu) {
                g_p3_item_cur = (uint8_t)((g_p3_item_cur + 1u) % cnt);
            } else if (key == 3u || key == 0x5Eu || key == 0x1Eu || key == 0x10u || key == 0x2Cu) {
                cc_p3_invoke_item(idxs[g_p3_item_cur % cnt], -1);
            } else if (key == 4u || key == 0x5Fu || key == 0x1Fu || key == 0x11u || key == 0x2Du) {
                cc_p3_invoke_item(idxs[g_p3_item_cur % cnt], +1);
            } else if (key == 7u || key == 0x48u) {
                cc_p3_invoke_item(idxs[g_p3_item_cur % cnt], 0);
            }
            g_cached_ui_valid = 0u;
            return 1;
        }
        if (key == 5u || key == 0x60u || key == 0x0Eu) {
            if (g_p3_cat_cnt > 0u) g_mods_cursor = (uint8_t)((g_mods_cursor + g_p3_cat_cnt - 1u) % g_p3_cat_cnt);
        } else if (key == 6u || key == 0x61u || key == 0x0Fu) {
            if (g_p3_cat_cnt > 0u) g_mods_cursor = (uint8_t)((g_mods_cursor + 1u) % g_p3_cat_cnt);
        } else if (key == 3u || key == 0x5Eu || key == 0x1Eu || key == 0x10u || key == 0x2Cu) {
            s5p3_move_cat_entry(g_mods_cursor, -1);
            if (g_mods_cursor > 0u) g_mods_cursor--;
        } else if (key == 4u || key == 0x5Fu || key == 0x1Fu || key == 0x11u || key == 0x2Du) {
            uint8_t idxs[16];
            if (g_mods_cursor < g_p3_cat_cnt && g_p3_cat[g_mods_cursor].loaded &&
                cc_p3_collect_items(g_p3_cat[g_mods_cursor].slot, idxs) > 0u) {
                g_p3_view_slot = g_p3_cat[g_mods_cursor].slot;
                g_p3_item_cur = 0u;
                g_p3_item_scroll = 0u;
            } else {
                s5p3_move_cat_entry(g_mods_cursor, +1);
                if (g_mods_cursor + 1u < g_p3_cat_cnt) g_mods_cursor++;
            }
        } else if (key == 7u || key == 0x48u) {
            s5p3_toggle_cat_entry(g_mods_cursor);
        } else if (key == 9u) {
            (void)s5p3_lazy_scan_mods();
            st->toast_code = 6u; st->toast_ticks = 90u;
        } else if (key == 8u || key == 10u) {
            st->visible = CC_VIS_MENU;
        }
        g_cached_ui_valid = 0u;
        cc_trigger_ui_redraw();
        return 1;
    }

    if (st->visible == CC_VIS_CLEANSD_CONF) {
        if (key == 3u || key == 0x5Eu || key == 4u || key == 0x5Fu || key == 0x0Eu || key == 0x0Fu) {
            g_cleansd_confirm_btn ^= 1u;
        } else if (key == 7u || key == 0x48u) {
            if (g_cleansd_confirm_btn == 1u) {
                volatile S5V12ExtState *e = s5_ext_state();
                SysCleanSdReq req = { S5_SYS_CMD_CLEANSD, e->cleansd_priv ? 1u : 0u, e->cleansd_skip_lock ? 1u : 0u, { 0u, 0u }, 0u, 0u };
                (void)pmgr_call_custom(S5_PID_SYSTEM, &req);
                st->toast_code = 8u; st->toast_ticks = 90u;
            }
            st->visible = CC_VIS_MENU;
        } else if (key == 8u || key == 10u) {
            st->visible = CC_VIS_MENU;
        }
        g_cached_ui_valid = 0u;
        cc_trigger_ui_redraw();
        return 1;
    }

    if (st->visible == CC_VIS_PICKER) {
        if (key == 5u || key == 0x60u || key == 0x0Eu || key == 0x1Eu || key == 0x10u || key == 0x2Cu) {
            cc_picker_move(-1);
        } else if (key == 6u || key == 0x61u || key == 0x0Fu || key == 0x1Fu || key == 0x11u || key == 0x2Du) {
            cc_picker_move(+1);
        } else if (key == 7u || key == 0x48u) {
            cc_picker_commit(st, g_pick_cursor);
        } else if (key == 8u || key == 10u || key == 9u) {
            st->visible = g_pick_ret_vis;
            g_cached_ui_valid = 0u;
        }
        cc_trigger_ui_redraw();
        return 1;
    }

    if (st->visible == CC_VIS_RESET_CONF) {
        if (key == 3u || key == 0x5Eu || key == 4u || key == 0x5Fu || key == 0x0Eu || key == 0x0Fu) {
            g_reset_confirm_btn ^= 1u;
        } else if (key == 7u || key == 0x48u) {
            if (g_reset_confirm_btn == 1u) cc_reset_all_factory(st);
            else st->visible = CC_VIS_MENU;
        } else if (key == 8u || key == 10u) {
            st->visible = CC_VIS_MENU;
        }
        g_cached_ui_valid = 0u;
        cc_trigger_ui_redraw();
        return 1;
    }
    if (st->visible == CC_VIS_HSS_WARN) {
        if (key == 3u || key == 0x5Eu || key == 4u || key == 0x5Fu || key == 0x0Eu || key == 0x0Fu) {
            g_hss_confirm_btn ^= 1u;
        } else if (key == 7u || key == 0x48u) {
            if (g_hss_confirm_btn == 1u) {
                st->hss_warn_ack = 1u;
                st->ttl_mode = g_pending_ttl_val;
                st->dirty = 1u;
                st->visible = CC_VIS_MENU;
                pmgr_sync_one_plugin(S5_PID_FLASH, st);
            } else {
                st->visible = CC_VIS_MENU;
            }
        } else if (key == 8u || key == 10u) {
            st->visible = CC_VIS_MENU;
        }
        g_cached_ui_valid = 0u;
        cc_trigger_ui_redraw();
        return 1;
    }

    if (st->visible == CC_VIS_LUT_BAR) {
        if (key == 3u || key == 0x5Eu || key == 0x0Eu || key == 0x10u || key == 0x1Eu || key == 0x2Cu) {
            st->lut_bar_cursor = cc_lut_bar_step(st->lut_bar_cursor, -1);
            cc_lut_bar_preview(st->lut_bar_cursor);
        } else if (key == 4u || key == 0x5Fu || key == 0x0Fu || key == 0x11u || key == 0x1Fu || key == 0x2Du) {
            st->lut_bar_cursor = cc_lut_bar_step(st->lut_bar_cursor, +1);
            cc_lut_bar_preview(st->lut_bar_cursor);
        } else if (key == 5u || key == 6u || key == 0x60u || key == 0x61u) {
            s5_ext_state()->lut_fav_only ^= 1u;
            s5_ext_state()->dirty = 1u; g_pending_ext_save = 1u;
            g_cached_ui_valid = 0u;
        } else if (key == 9u) { /* DISP star/unstar current LUT favorite */
            uint8_t cur = st->lut_bar_cursor % 17u;
            if (cur > 0u) {
                g_lut_fav_bits ^= (1u << cur);
                g_pending_lutf_save = 1u;
                g_cached_ui_valid = 0u;
            }
        } else if (key == 7u || key == 0x48u) {
            st->lut_slot = st->lut_bar_cursor;
            st->sd_lut_active = (st->lut_slot == 16u) ? 1u : 0u;
            st->color_engine_mode = 0u;
            st->dirty = 1u;
            pmgr_sync_one_plugin(S5_PID_COLOR, st);
            g_cached_ui_valid = 0u;
            g_pending_autosave = 1u;
            st->visible = CC_VIS_OFF;
        } else if (key == 8u || key == 10u || 0x17u == key) {
            st->visible = CC_VIS_OFF;
            cc_lut_bar_preview(st->lut_slot);
        }
        cc_trigger_ui_redraw();
        return 1;
    }

    /* Full LumiPrism Menu Key Map (Verified Real DC-S5 Hardware):
     * Up/Down (5/6, 0x60/0x61) & Rear Control Wheel (0x0E/0x0F) -> Move Cursor Up/Down
     * Left/Right (3/4, 0x5E/0x5F) & SET (7/0x48) -> Adjust / Toggle Value
     * Front Dial (0x1E/0x1F) & Rear Top Dial (0x10/0x11) -> Switch Category Page */
    switch (key) {
        case 5u: case 0x60u: case 0x0Eu: cc_move_cursor(st, -1); cc_trigger_ui_redraw(); return 1;
        case 6u: case 0x61u: case 0x0Fu: cc_move_cursor(st, +1); cc_trigger_ui_redraw(); return 1;
        case 3u: case 0x5Eu: cc_adjust_item(st, st->page, st->cursor, -1); return 1;
        case 4u: case 0x5Fu: cc_adjust_item(st, st->page, st->cursor, +1); return 1;
        case 7u: case 0x48u: cc_adjust_item(st, st->page, st->cursor, 0); return 1;
        case 9u: st->visible = CC_VIS_HELP_POPUP; cc_trigger_ui_redraw(); return 1;
        case 0x1Eu: case 0x10u: case 0x1Au: case 0x2Cu: cc_switch_page(st, -1); cc_trigger_ui_redraw(); return 1;
        case 0x1Fu: case 0x11u: case 0x1Bu: case 0x2Du: cc_switch_page(st, +1); cc_trigger_ui_redraw(); return 1;
        case 8u: case 10u:
            if (st->dirty) g_pending_autosave = 1u;
            if (s5_ext_state()->dirty) g_pending_ext_save = 1u;
            st->visible = CC_VIS_OFF;
            cc_trigger_ui_redraw();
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
    uint8_t tf = g_touch_front;
    const CcTouchRegion *tregs = g_touch_regions_buf[tf];
    uint32_t tcnt = g_touch_region_cnt_buf[tf];

    if (touch_state == 3u) {
        if (g_touch_zone == 1u && st->visible == CC_VIS_MENU) {
            for (uint32_t i = 0u; i < tcnt; ++i) {
                const CcTouchRegion *r = &tregs[i];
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
                for (uint32_t i = 0u; i < tcnt; ++i) {
                    const CcTouchRegion *r = &tregs[i];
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
            static const uint8_t k_gs[7] = { 0u, 2u, 12u, 6u, 14u, 22u, 32u };
            uint8_t vis = cc_visible_rows_count();
            for (uint32_t i = 0u; i < tcnt; ++i) {
                const CcTouchRegion *r = &tregs[i];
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
                st->lut_bar_cursor = cc_lut_bar_step(st->lut_bar_cursor, +1);
                cc_lut_bar_preview(st->lut_bar_cursor);
                g_touch_drag_x = tx;
            } else if (dx <= -36) {
                st->lut_bar_cursor = cc_lut_bar_step(st->lut_bar_cursor, -1);
                cc_lut_bar_preview(st->lut_bar_cursor);
                g_touch_drag_x = tx;
            }
        } else if (g_touch_zone == 7u && st->visible == CC_VIS_PICKER) {
            int32_t dy = ty - g_touch_drag_y;
            if (dy <= -32) { cc_picker_move(+1); g_touch_drag_y = ty; }
            else if (dy >= 32) { cc_picker_move(-1); g_touch_drag_y = ty; }
        }
        cc_trigger_ui_redraw();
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
        cc_trigger_ui_redraw();
        return 1;
    }

    if (st->visible == CC_VIS_LUT_BAR) {
        for (uint32_t i = 0u; i < tcnt; ++i) {
            const CcTouchRegion *r = &tregs[i];
            if (tx >= r->x0 && tx < r->x1 && ty >= r->y0 && ty < r->y1) {
                if (r->action == 6u) {
                    st->lut_slot = st->lut_bar_cursor;
                    st->sd_lut_active = (st->lut_slot == 16u) ? 1u : 0u;
                    st->color_engine_mode = 0u;
                    st->dirty = 1u;
                    pmgr_sync_one_plugin(S5_PID_COLOR, st);
                    g_cached_ui_valid = 0u;
                    g_pending_autosave = 1u; /* Fix: touch confirm now auto-saves! */
                    st->visible = CC_VIS_OFF;
                } else if (r->action == 5u) {
                    st->visible = CC_VIS_OFF;
                    cc_lut_bar_preview(st->lut_slot);
                } else if (r->action == 3u) {
                    st->lut_bar_cursor = cc_lut_bar_step(st->lut_bar_cursor, -1);
                    cc_lut_bar_preview(st->lut_bar_cursor);
                    g_touch_zone = 6u;
                } else if (r->action == 4u) {
                    st->lut_bar_cursor = cc_lut_bar_step(st->lut_bar_cursor, +1);
                    cc_lut_bar_preview(st->lut_bar_cursor);
                    g_touch_zone = 6u;
                } else if (r->action == 13u) {
                    uint8_t cur = st->lut_bar_cursor % 17u;
                    if (cur > 0u) { g_lut_fav_bits ^= (1u << cur); g_pending_lutf_save = 1u; g_cached_ui_valid = 0u; }
                } else if (r->action == 14u) {
                    s5_ext_state()->lut_fav_only ^= 1u; s5_ext_state()->dirty = 1u; g_pending_ext_save = 1u; g_cached_ui_valid = 0u;
                } else {
                    g_touch_zone = 6u;
                }
                cc_trigger_ui_redraw();
                return 1;
            }
        }
        g_touch_zone = 6u;
        return 1;
    }

    if (st->visible == CC_VIS_PICKER) {
        for (int32_t i = (int32_t)tcnt - 1; i >= 0; --i) {
            const CcTouchRegion *r = &tregs[i];
            if (tx >= r->x0 && tx < r->x1 && ty >= r->y0 && ty < r->y1) {
                if (r->action == 19u) {
                    cc_picker_commit(st, r->param);
                } else if (r->action == 20u) {
                    cc_picker_move(-1);
                    g_touch_zone = 7u;
                } else if (r->action == 21u) {
                    cc_picker_move(+1);
                    g_touch_zone = 7u;
                } else if (r->action == 7u) {
                    st->visible = g_pick_ret_vis;
                    g_cached_ui_valid = 0u;
                }
                cc_trigger_ui_redraw();
                return 1;
            }
        }
        g_touch_zone = 7u;
        return 1;
    }

    for (int32_t i = (int32_t)tcnt - 1; i >= 0; --i) {
        const CcTouchRegion *r = &tregs[i];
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
                /* Defer SD write off UI touch thread to prevent ThreadX priority inversion stalls */
                if (st->dirty) g_pending_autosave = 1u;
                if (s5_ext_state()->dirty) g_pending_ext_save = 1u;
                st->visible = CC_VIS_OFF;
            } else if (r->action == 6u) {
                if (st->visible == CC_VIS_RESET_CONF) cc_reset_all_factory(st);
                else if (st->visible == CC_VIS_HSS_WARN) {
                    st->hss_warn_ack = 1u;
                    st->ttl_mode = g_pending_ttl_val;
                    st->dirty = 1u;
                    st->visible = CC_VIS_MENU;
                    pmgr_sync_one_plugin(S5_PID_FLASH, st);
                    g_cached_ui_valid = 0u;
                } else if (st->visible == CC_VIS_CLEANSD_CONF) {
                    volatile S5V12ExtState *e = s5_ext_state();
                    SysCleanSdReq req = { S5_SYS_CMD_CLEANSD, e->cleansd_priv ? 1u : 0u, e->cleansd_skip_lock ? 1u : 0u, { 0u, 0u }, 0u, 0u };
                    (void)pmgr_call_custom(S5_PID_SYSTEM, &req);
                    st->toast_code = 8u; st->toast_ticks = 90u;
                    st->visible = CC_VIS_MENU;
                    g_cached_ui_valid = 0u;
                }
            } else if (r->action == 15u) {
                g_mods_cursor = r->param;
                s5p3_toggle_cat_entry(r->param);
                g_cached_ui_valid = 0u;
            } else if (r->action == 16u) {
                g_mods_cursor = r->param;
                s5p3_move_cat_entry(r->param, -1);
                g_cached_ui_valid = 0u;
            } else if (r->action == 17u) {
                g_mods_cursor = r->param;
                s5p3_move_cat_entry(r->param, +1);
                g_cached_ui_valid = 0u;
            } else if (r->action == 18u) {
                (void)s5p3_lazy_scan_mods();
                g_cached_ui_valid = 0u;
            } else if (r->action == 22u && st->visible == CC_VIS_MODS_MGR) {
                g_p3_view_slot = (int8_t)r->param;
                g_p3_item_cur = 0u;
                g_p3_item_scroll = 0u;
                g_cached_ui_valid = 0u;
            } else if (r->action == 23u && st->visible == CC_VIS_MODS_MGR) {
                g_p3_item_cur = r->param;
                uint8_t idxs[16];
                uint32_t cnt = cc_p3_collect_items(g_p3_view_slot, idxs);
                if (r->param < cnt) cc_p3_invoke_item(idxs[r->param], 0);
            } else if (r->action == 7u) {
                if (st->visible == CC_VIS_MODS_MGR && g_p3_view_slot >= 0) {
                    g_p3_view_slot = -1;
                    g_cached_ui_valid = 0u;
                } else {
                    st->visible = CC_VIS_MENU;
                }
            } else if (r->action == 8u) {
                st->visible = (st->visible == CC_VIS_HELP_POPUP) ? CC_VIS_MENU : CC_VIS_HELP_POPUP;
            } else if (r->action == 9u) {
                uint8_t idx = r->param % CC_VID_CAT_COUNT;
                st->vid_fav_cursor = idx;
                st->vid_fav_mask[idx >> 3] ^= (uint8_t)(1u << (idx & 7u));
                st->dirty = 1u;
                pmgr_sync_one_plugin(S5_PID_VIDEO, st);
                g_cached_ui_valid = 0u;
                g_touch_zone = 5u;
            } else if (r->action == 10u) {
                static const uint8_t k_gs[7] = { 0u, 2u, 12u, 6u, 14u, 22u, 32u };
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
                    pmgr_sync_one_plugin(S5_PID_VIDEO, st);
                    g_cached_ui_valid = 0u;
                }
            }
            cc_trigger_ui_redraw();
            return 1;
        }
    }
    return 1;
}

/* ---- Rendering Engine: Double-Buffered Touch + 32-Row Dirty-Strip Rasterizer ---- */
static inline void cc_touch_begin(void) {
    g_touch_back = g_touch_front ^ 1u;
    g_touch_region_cnt_buf[g_touch_back] = 0u;
}
static inline void cc_touch_commit(void) {
    __asm__ volatile("dmb sy" ::: "memory");
    g_touch_front = g_touch_back;
}
static void cc_add_touch(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t action, uint8_t param) {
    uint32_t cnt = g_touch_region_cnt_buf[g_touch_back];
    if (cnt >= CC_MAX_TOUCH_REGIONS) return;
    CcTouchRegion *r = &g_touch_regions_buf[g_touch_back][cnt];
    r->x0 = (int16_t)x; r->y0 = (int16_t)y;
    r->x1 = (int16_t)(x + w); r->y1 = (int16_t)(y + h);
    r->action = action; r->param = param;
    g_touch_region_cnt_buf[g_touch_back] = cnt + 1u;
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
    if (w <= 0 || h <= 0 || w > 1024 || h > 40) return;
    int32_t vg_y = sh - y_top - h;
    if (vg_y < 0) return;
    /* S5_CORE_SCRATCH_BASE holds 64 KiB (1024x32 RGB565), supporting full-width LUT bar headers! */
    int32_t ch = (h > 32) ? 32 : h;
    if ((uint32_t)(w * ch * 2) > 65536u) return;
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
            c->pad = 0u;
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
        if (off + 1u >= CC_TEXT_ARENA_BYTES) return;
        uint32_t n = 0u;
        while (utf8[n] && (off + n + 1u) < CC_TEXT_ARENA_BYTES) {
            g_text_arena[off + n] = utf8[n];
            n++;
        }
        g_text_arena[off + n] = '\0';
        g_text_arena_used = off + n + 1u;
        CcDrawCmd *c = &g_cmds[g_cmd_cnt++];
        c->type = CC_CMD_TEXT;
        c->pad = 0u;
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
    if (g_strip_img != 0u && g_strip_img_w != fw) {
        p_destroy(g_strip_img);
        g_strip_img = 0u;
    }
    if (g_menu_img == 0u) {
        g_menu_img = p_create(CC_VG_FMT_sRGB_565, fw, fh, CC_VG_QUAL_NONAA);
        if (g_menu_img != 0u) {
            g_menu_img_w = fw;
            g_menu_img_h = fh;
            g_cached_ui_valid = 0u;
            /* Full-screen cache succeeded; no need to keep 64 KiB strip fallback image */
            if (g_strip_img != 0u) { p_destroy(g_strip_img); g_strip_img = 0u; g_strip_img_w = 0; }
        } else {
            /* VRAM fragmented/tight (0x065E6F50 quota): allocate ONE tiny 64 KiB reusable strip image
             * instead of queuing 20-24 temporary vgWritePixels images that silently drop the bottom half! */
            if (g_strip_img == 0u) {
                g_strip_img = p_create(CC_VG_FMT_sRGB_565, fw, CC_STRIP_H, CC_VG_QUAL_NONAA);
                if (g_strip_img != 0u) g_strip_img_w = fw;
            }
            /* Always clear entire physical surface first so stock Panasonic menu can NEVER bleed through */
            g_use_strip_buf = 0u;
            cc_rect(sh, 0, 0, sw, sh, COL_BG);
        }
    }

    int32_t dst_vg_y = sh - fh;
    if (dst_vg_y < 0) dst_vg_y = 0;

    /* FAST PATH (59/60 frames!): Menu unchanged -> ONE SINGLE GPU BLIT CALL! Zero CPU work! */
    if (g_menu_img != 0u && g_cached_ui_valid && h == g_cached_ui_hash) {
        (void)cc_vg_get_error_safe();
        p_setpix(0, dst_vg_y, g_menu_img, 0, 0, fw, fh);
        if (cc_vg_get_error_safe() == 0u) return;
        /* Handle became invalid (context reset) -> recreate cleanly or clear background! */
        cc_release_vg_images(0);
        g_menu_img = p_create(CC_VG_FMT_sRGB_565, fw, fh, CC_VG_QUAL_NONAA);
        if (g_menu_img != 0u) {
            g_menu_img_w = fw;
            g_menu_img_h = fh;
        } else {
            g_use_strip_buf = 0u;
            cc_rect(sh, 0, 0, sw, sh, COL_BG);
        }
    }

    /* DIRTY FRAME: Rasterize ONLY changed 32-row RGB565 strips (64 KiB scratch @ 0x0724D000) */
    uint32_t t0_ms = p3_tick_ms();
    uint32_t dirty_strips = 0u;
    uint32_t sidx = 0u;
    uint16_t bg565 = COL_BG.rgb565;
    uint32_t bg32 = ((uint32_t)bg565 << 16) | (uint32_t)bg565;
    for (int32_t by = 0; by < fh && sidx < CC_MAX_STRIPS; by += CC_STRIP_H, ++sidx) {
        int32_t bh = fh - by;
        if (bh > CC_STRIP_H) bh = CC_STRIP_H;
        /* Per-strip FNV-1a hash of commands overlapping [by, by + bh) */
        uint32_t shash = 2166136261u ^ (uint32_t)fw ^ ((uint32_t)by << 8);
        for (uint32_t ci = 0u; ci < g_cmd_cnt; ++ci) {
            const CcDrawCmd *c = &g_cmds[ci];
            if (c->y + c->h <= by || c->y >= by + bh) continue;
            shash = (shash ^ c->type ^ ((uint32_t)c->col565 << 8)) * 16777619u;
            shash = (shash ^ ((uint32_t)(uint16_t)c->x) ^ ((uint32_t)(uint16_t)c->y << 16)) * 16777619u;
            shash = (shash ^ ((uint32_t)(uint16_t)c->w) ^ ((uint32_t)(uint16_t)c->h << 16)) * 16777619u;
            if (c->type == CC_CMD_TEXT) {
                const char *ts = &g_text_arena[(uint16_t)c->w];
                for (uint32_t k = 0u; ts[k]; ++k) shash = (shash ^ (uint8_t)ts[k]) * 16777619u;
            }
        }
        if (g_menu_img != 0u && g_cached_ui_valid && shash == g_prev_strip_hash[sidx]) {
            continue; /* UNCHANGED STRIP — ZERO raster, ZERO cache clean, ZERO GPU upload! */
        }
        g_prev_strip_hash[sidx] = shash;
        dirty_strips++;

        uint32_t npix = (uint32_t)(fw * bh);
        uint32_t *dst32 = (uint32_t *)g_fb_strip;
        uint32_t nw = npix >> 1;
        for (uint32_t i = 0u; i < nw; ++i) dst32[i] = bg32;
        if (npix & 1u) g_fb_strip[npix - 1u] = bg565;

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
                uint32_t col32 = ((uint32_t)col << 16) | (uint32_t)col;
                for (int32_t y = y0; y < y1; ++y) {
                    int32_t dst_r = (bh - 1) - (y - by);
                    uint16_t *row = &g_fb_strip[dst_r * fw];
                    int32_t x = x0;
                    if ((x & 1) && x < x1) { row[x] = col; x++; }
                    while (x + 1 < x1) { *(uint32_t *)&row[x] = col32; x += 2; }
                    if (x < x1) row[x] = col;
                }
            } else if (c->type == CC_CMD_TEXT) {
                cc_strip_draw_text(fw, by, bh, c->x, c->y, &g_text_arena[(uint16_t)c->w], c->col565);
            }
        }

        mod_dcache_clean((uint32_t)(uintptr_t)g_fb_strip, npix * 2u);
        int32_t img_y = fh - by - bh;
        if (g_menu_img != 0u) {
            p_subdata(g_menu_img, g_fb_strip, fw * 2, CC_VG_FMT_sRGB_565, 0, img_y, fw, bh);
        } else if (g_strip_img != 0u) {
            /* Single 64 KiB strip VGImage: drain GPU queue before overwriting same strip surface */
            p_subdata(g_strip_img, g_fb_strip, fw * 2, CC_VG_FMT_sRGB_565, 0, 0, fw, bh);
            p_setpix(0, dst_vg_y + img_y, g_strip_img, 0, 0, fw, bh);
            cc_vg_finish_safe();
        } else {
            /* Ultra-low-VRAM fallback: drain GPU queue every 4 strips so temp VGImages free immediately! */
            p_wrpix(g_fb_strip, fw * 2, CC_VG_FMT_sRGB_565, 0, dst_vg_y + img_y, fw, bh);
            if ((sidx & 3u) == 3u) cc_vg_finish_safe();
        }
    }

    s5_ext_state()->ui_dirty_strips = dirty_strips;
    s5_ext_state()->ui_frame_us = (p3_tick_ms() - t0_ms) * 1000u;

    if (g_menu_img != 0u) {
        g_cached_ui_hash = h;
        g_cached_ui_valid = 1u;
        p_setpix(0, dst_vg_y, g_menu_img, 0, 0, fw, fh);
    } else {
        cc_vg_finish_safe();
    }
}

/* Lightweight state digest for ZERO-REBUILD idle fast path (avoids rebuilding 360 cmds!) */
static uint32_t cc_ui_state_digest(const volatile CcState *st, int32_t fw, int32_t fh) {
    uint32_t h = 2166136261u;
    h = (h ^ (uint32_t)fw ^ ((uint32_t)fh << 16)) * 16777619u;
    const volatile uint32_t *w = (const volatile uint32_t *)st;
    /* Hash CcState[0..0xA4] skipping frame_ticks (+0x84), active_surf_w/h (+0x88..+0x8F) & toast_ticks (+0x53) */
    for (uint32_t i = 0u; i < 42u; ++i) {
        if (i == 0x84u / 4u || i == 0x88u / 4u || i == 0x8Cu / 4u) continue;
        uint32_t v = (i == 0x50u / 4u) ? (w[i] & 0x00FFFFFFu) : w[i];
        h = (h ^ v) * 16777619u;
    }
    const volatile S5V12ExtState *e = (const volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
    if (e->magic == S5_V12_EXT_MAGIC) {
        const volatile uint8_t *eb = (const volatile uint8_t *)e;
        for (uint32_t i = 4u; i < 44u; ++i) h = (h ^ eb[i]) * 16777619u;
        h = (h ^ e->s5p3_loaded_cnt ^ (e->s5p3_arena_used << 4)) * 16777619u;
        h = (h ^ e->af_tune_active ^ ((uint32_t)e->af_tune_conf_lvl << 4) ^
             ((uint32_t)e->af_tune_smooth_lvl << 8) ^ ((uint32_t)e->af_tune_vote_lvl << 12)) * 16777619u;
    }
    h = (h ^ (uint32_t)(st->toast_ticks > 0u) ^ ((uint32_t)g_mods_cursor << 8) ^
         ((uint32_t)(uint8_t)g_p3_view_slot << 12) ^ ((uint32_t)g_p3_item_cur << 24) ^
         ((uint32_t)g_cleansd_confirm_btn << 16) ^ ((uint32_t)g_reset_confirm_btn << 17) ^
         ((uint32_t)g_hss_confirm_btn << 18) ^ ((uint32_t)g_p3_cat_cnt << 20)) * 16777619u;
    h = (h ^ ((uint32_t)g_scene_preset << 8)) * 16777619u;
    const volatile S5PluginStatusTable *pt = pmgr_status_table();
    for (uint32_t i = 0u; i < S5_PLUGIN_COUNT; ++i) {
        h = (h ^ (uint32_t)pt->slots[i].loaded ^ ((uint32_t)pt->slots[i].state_code << 4)) * 16777619u;
        if (e->magic == S5_V12_EXT_MAGIC && e->debug_log_en) {
            h = (h ^ pt->slots[i].hit_count) * 16777619u;
        }
    }
    h = (h ^ (uint32_t)g_pick_cursor ^ ((uint32_t)g_pick_scroll << 8) ^ ((uint32_t)g_pick_page << 16) ^ ((uint32_t)g_pick_row << 24)) * 16777619u;
    h = (h ^ (uint32_t)cc_is_en() ^ (g_lut_fav_bits << 1)) * 16777619u;
    return h;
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

/* ---- Crystal-Clear Logical Item Titles & Value Labels (override_val >= 0 avoids mutating live state!) ---- */
static void cc_get_item_text_ex(const volatile CcState *st, uint8_t page, uint8_t row, int override_val,
                                const char **out_label, char val_buf[36], int *out_is_on) {
    if (page >= CC_PAGE_COUNT || row >= k_page_rows[page]) {
        *out_label = "";
        val_buf[0] = '\0';
        *out_is_on = 0;
        return;
    }
#define CC_PV(expr) ((override_val >= 0) ? (uint32_t)override_val : (uint32_t)(expr))
    int en = cc_is_en();
    static const char *const k_off_on_zh[2]    = { "关", "开" };
    const char *const *k_off_on = en ? k_off_on_en : k_off_on_zh;
    static const char *const k_hevc_zh[3]      = { "原厂", "高码率", "省卡" };
    const char *const *k_hevc   = en ? k_hevc_en   : k_hevc_zh;
    static const char *const k_desq_zh[3]      = { "关", "1.25x", "1.65x" };
    const char *const *k_desq   = en ? k_desq_en   : k_desq_zh;
    static const char *const k_hdmi_zh[3]      = { "原厂", "不断流", "1080p" };
    const char *const *k_hdmi   = en ? k_hdmi_en   : k_hdmi_zh;
    static const char *const k_af_mode_zh[4]   = { "原厂", "防抽搐", "快速", "均衡" };
    const char *const *k_af_mode = en ? k_af_mode_en : k_af_mode_zh;
    static const char *const k_afs_mode_zh[4]  = { "原厂", "快速", "高精度", "兼顾" };
    const char *const *k_afs_mode = en ? k_afs_mode_en : k_afs_mode_zh;
    static const char *const k_damp_zh[3]      = { "温和", "标准", "强力" };
    const char *const *k_damp   = en ? k_damp_en   : k_damp_zh;
    static const char *const k_cdnn_zh[11]     = {
        "原厂默认", "综合全主体", "仅人眼人脸", "仅动物猫狗", "仅鸟类鸟眼",
        "综合交通", "仅汽车", "仅摩托车", "仅飞机", "仅火车", "远距小目标"
    };
    const char *const *k_cdnn   = en ? k_cdnn_en   : k_cdnn_zh;
    static const char *const k_box_osd_zh[2]   = { "自动显示", "隐藏" };
    const char *const *k_box_osd = en ? k_box_osd_en : k_box_osd_zh;
    static const char *const k_af_trk_zh[3]    = { "原厂", "多目标", "点触追焦" };
    const char *const *k_af_trk = en ? k_af_trk_en : k_af_trk_zh;
    static const char *const k_vidmenu_zh[4]   = { "仅官方", "仅收藏", "智能全显", "电影精选" };
    const char *const *k_vidmenu = en ? k_vidmenu_en : k_vidmenu_zh;
    static const char *const k_es_bst_zh[3]    = { "关", "均衡", "极速" };
    const char *const *k_es_bst = en ? k_es_bst_en : k_es_bst_zh;
    static const char *const k_afc_bst_zh[3]   = { "关", "均衡", "极速" };
    const char *const *k_afc_bst = en ? k_afc_bst_en : k_afc_bst_zh;
    static const char *const k_es_sfx_zh[2]    = { "静音", "模拟音" };
    const char *const *k_es_sfx = en ? k_es_sfx_en : k_es_sfx_zh;
    static const char *const k_f120_zh[3]      = { "关", "挂灯时", "常驻" };
    const char *const *k_f120   = en ? k_f120_en   : k_f120_zh;
    static const char *const k_nd_zh[5]        = { "关", "ND2", "ND4", "ND8", "ND16" };
    const char *const *k_nd     = en ? k_nd_en     : k_nd_zh;
    static const char *const k_diso_zh[3]      = { "自动", "锁低感", "锁高感" };
    const char *const *k_diso   = en ? k_diso_en   : k_diso_zh;
    static const char *const k_beauty_zh[4]    = { "关", "自然", "柔肤", "亮白" };
    const char *const *k_beauty = en ? k_beauty_en : k_beauty_zh;
    static const char *const k_coleng_zh[3]    = { "实时 LUT", "胶片模拟", "拍立得" };
    const char *const *k_coleng = en ? k_coleng_en : k_coleng_zh;
    static const char *const k_str[4]          = { "100%", "75%", "50%", "25%" };
    static const char *const k_films_zh[8]     = { "Portra400", "Gold200", "Fuji400H", "Superia",
                                                   "Cine800T", "Ektar100", "Vision3", "HP5黑白" };
    const char *const *k_films  = en ? k_films_en  : k_films_zh;
    static const char *const k_frame_zh[3]     = { "白边+日期", "4:5白框", "仅日期" };
    const char *const *k_frame  = en ? k_frame_en  : k_frame_zh;
    static const char *const k_livefmt_zh[3]   = { "双兼容", "小红书", "苹果" };
    const char *const *k_livefmt = en ? k_livefmt_en : k_livefmt_zh;
    static const char *const k_ttl_zh[4]       = { "关", "智能", "安全单闪", "温和" };
    const char *const *k_ttl    = en ? k_ttl_en    : k_ttl_zh;
    static const char *const k_mburst_zh[3]    = { "关", "M 档", "M + TTL" };
    const char *const *k_mburst = en ? k_mburst_en : k_mburst_zh;
    static const char *const k_wfm_zh[3]       = { "关", "波形图", "矢量图" };
    const char *const *k_wfm    = en ? k_wfm_en    : k_wfm_zh;
    static const char *const k_wpos_zh[5]      = { "右下·中", "左下·中", "右上·中", "左上·中", "右下·大" };
    const char *const *k_wpos   = en ? k_wpos_en   : k_wpos_zh;
    static const char *const k_wop[3]          = { "75%", "50%", "100%" };
    static const char *const k_hud_zh[3]       = { "关", "红框警示", "完整 HUD" };
    const char *const *k_hud    = en ? k_hud_en    : k_hud_zh;
    static const char *const k_asp_zh[6]       = { "关", "2.39:1", "9:16", "双画幅", "16:9", "4:5" };
    const char *const *k_asp    = en ? k_asp_en    : k_asp_zh;
    static const char *const k_dof_zh[3]       = { "关", "三色", "五色" };
    const char *const *k_dof    = en ? k_dof_en    : k_dof_zh;
    static const char *const k_shut_zh[3]      = { "关", "仅下次", "每次关机" };
    const char *const *k_shut   = en ? k_shut_en   : k_shut_zh;
    static const char *const k_sdpwr[4]        = { "200mA", "400mA", "600mA", "800mA" };
    static const char *const k_theme_zh[3]     = { "琥珀橙", "青蓝", "翡翠绿" };
    const char *const *k_theme  = en ? k_theme_en  : k_theme_zh;
    static const char *const k_uilang_zh[3]    = { "自动", "简体中文", "English" };
    const char *const *k_uilang = en ? k_uilang_en : k_uilang_zh;
    const char *const *lut_names = en ? k_builtin_lut_names_en : k_builtin_lut_names;

    const char *lbl = "";
    const char *val = k_off_on[0];
    int is_on = 0;

    if (page == 0u) {
        static const char *const k_og3k_zh[4] = { "关", "48p", "50/60p", "全开" };
        const char *const *k_og3k = en ? k_og3k_en : k_og3k_zh;
        static const char *const L[15] = {
            "6K/C4K60/120p解锁", "无限录像时长", "3K 片门全开",
            "真 24p 电影帧率", "Super35 4K 48p", "ALL-I 高码率",
            "慢快动作 10bit", "高码率与省卡模式", "变形镜头反挤压",
            "HDMI 不断流输出", "24bit 无损录音", "V-Log 电影零锐化",
            "关闭 3D 时域降噪", "视频规格菜单筛选", "视频规格收藏夹"
        };
        lbl = en ? k_p0_en[row] : L[row];
        switch (row) {
            case 0u: val = k_off_on[st->video_unlock]; is_on = st->video_unlock; break;
            case 1u: val = k_off_on[st->video_unlimit_rec]; is_on = st->video_unlimit_rec; break;
            case 2u: { uint32_t pv = CC_PV(st->video_3k_og); val = k_og3k[pv % 4u]; is_on = pv > 0u; break; }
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
            case 13u: { uint32_t pv = CC_PV(st->video_menu_preset); val = k_vidmenu[pv % 4u]; is_on = pv > 0u; break; }
            case 14u: {
                uint8_t fm[CC_VID_FAV_BYTES];
                for (uint32_t k = 0u; k < CC_VID_FAV_BYTES; ++k) fm[k] = st->vid_fav_mask[k];
                uint32_t fc = s5_vid_fav_count(fm);
                int k = 0;
                const char *pre = en ? "Sel " : "已选 ";
                for (int j = 0; pre[j]; ++j) val_buf[k++] = pre[j];
                cc_fmt_u32(val_buf + k, fc);
                while (val_buf[k]) k++;
                val_buf[k++] = '/'; val_buf[k++] = '4'; val_buf[k++] = '4'; val_buf[k++] = ' ';
                val_buf[k++] = '>'; val_buf[k] = '\0';
                *out_label = lbl; *out_is_on = (fc > 0u); return;
            }
            default: break;
        }
    } else if (page == 1u) {
        const volatile S5V12ExtState *e = (const volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
        static const char *const L[10] = {
            "连续跟焦增强", "防抽搐稳定力度",
            "单次对焦提速", "AI 主体识别模式",
            "取景 AI 识别框", "触屏点选追焦",
            "激光测距 [实验]", "激光测距微调",
            "手动镜半按放大", "仅手动对焦生效"
        };
        lbl = en ? k_p1_en[row] : L[row];
        if (row == 0u)      { uint32_t pv = CC_PV(st->af_enhance_mode); val = k_af_mode[pv % 4u]; is_on = pv > 0u; }
        else if (row == 1u) { val = k_damp[st->af_damping_lvl % 3u]; is_on = st->af_enhance_mode > 0u; }
        else if (row == 2u) { uint32_t pv = CC_PV(st->af_afs_mode); val = k_afs_mode[pv % 4u]; is_on = pv > 0u; }
        else if (row == 3u) { uint32_t pv = CC_PV(st->af_cdnn_sd_en); val = k_cdnn[pv % 11u]; is_on = pv > 0u; }
        else if (row == 4u) { val = k_box_osd[st->af_box_osd_hide ? 1u : 0u]; is_on = !st->af_box_osd_hide; }
        else if (row == 5u) { val = k_af_trk[st->af_touch_track_en % 3u]; is_on = st->af_touch_track_en > 0u; }
        else if (row == 6u) { val = k_off_on[e->lidar_en ? 1u : 0u]; is_on = e->lidar_en; }
        else if (row == 7u) {
            int32_t ov = (int32_t)e->lidar_offset;
            int p = 0;
            if (ov < 0) { val_buf[p++] = '-'; ov = -ov; }
            else if (ov > 0) val_buf[p++] = '+';
            cc_fmt_u32(val_buf + p, (uint32_t)ov);
            *out_label = lbl; *out_is_on = (e->lidar_en && e->lidar_offset != 0); return;
        }
        else if (row == 8u) { val = k_off_on[e->mfasst_en ? 1u : 0u]; is_on = e->mfasst_en; }
        else                { val = k_off_on[e->mfasst_mf_gate ? 1u : 0u]; is_on = e->mfasst_mf_gate; }
    } else if (page == 2u) {
        static const char *const L[12] = {
            "手持高像素", "高像素长曝扩展",
            "拨盘 II 高速连拍", "电子快门提速",
            "连拍跟焦提速", "包围曝光提速",
            "电子快门模拟音", "6K 照片画质强化",
            "电子 ND 减光镜", "延时自动曝光30秒",
            "双原生 ISO 锁定", "无级混合变焦"
        };
        lbl = en ? k_p2_en[row] : L[row];
        switch (row) {
            case 0u: val = k_off_on[st->hhrs_mode]; is_on = st->hhrs_mode; break;
            case 1u: val = k_off_on[st->hhrs_ext_exp]; is_on = st->hhrs_ext_exp; break;
            case 2u: val = k_off_on[st->burst_hplus_dial2]; is_on = st->burst_hplus_dial2; break;
            case 3u: val = k_es_bst[st->burst_es_mode % 3u]; is_on = st->burst_es_mode > 0u; break;
            case 4u: val = k_afc_bst[st->burst_afc_mode % 3u]; is_on = st->burst_afc_mode > 0u; break;
            case 5u: val = k_off_on[st->burst_bracket_fast]; is_on = st->burst_bracket_fast; break;
            case 6u: val = k_es_sfx[st->burst_eshut_sound ? 1u : 0u]; is_on = st->burst_eshut_sound; break;
            case 7u: val = k_off_on[st->burst_6k_boost ? 1u : 0u]; is_on = st->burst_6k_boost; break;
            case 8u: { uint32_t pv = CC_PV(st->livend_mode); val = k_nd[pv % 5u]; is_on = pv > 0u; break; }
            case 9u: val = k_off_on[st->timelapse_ae]; is_on = st->timelapse_ae; break;
            case 10u: val = k_diso[st->dualiso_mode % 3u]; is_on = st->dualiso_mode > 0u; break;
            case 11u:
                if (st->hzoom_step == 0u) { val = k_off_on[0]; is_on = 0; }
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
        const volatile S5V12ExtState *e = (const volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
        static const char *const k_lcap_zh[3] = { "100", "256", "512" };
        const char *const *k_lcap = en ? k_lcap_en : k_lcap_zh;
        static const char *const k_wm_zh[6]   = { "关", "经典白框", "胶片黑框", "签名白框", "电影框", "琥珀日期" };
        const char *const *k_wm   = en ? k_wm_en   : k_wm_zh;
        static const char *const L[18] = {
            "色彩模式", "当前 LUT", "SD 卡 LUT",
            "LUT 强度", "平滑防断层", "双 LUT 叠加",
            "按格调记忆 LUT", "全格调开启 LUT", "回放色彩保护",
            "LUT 快捷键", "胶片配方", "拍立得边框",
            "人像美颜", "电影宽容度 [实验]", "LUT 列表上限",
            "照片水印框", "半格双拍拼图", "边框自动旋转"
        };
        lbl = en ? k_p3_en[row] : L[row];
        switch (row) {
            case 0u: val = k_coleng[st->color_engine_mode % 3u]; is_on = st->color_engine_mode > 0u || st->lut_slot > 0u; break;
            case 1u: {
                uint32_t pv = CC_PV(st->lut_slot);
                uint8_t s = (pv <= 16u) ? (uint8_t)pv : 0u;
                val = lut_names[s];
                is_on = (s > 0u);
                break;
            }
            case 2u:
                if (!st->sd_lut_active) {
                    val = k_off_on[0]; is_on = 0;
                } else if (st->sd_fname[0] != '\0') {
                    int k = 0;
                    while (k < 8 && st->sd_fname[k] && st->sd_fname[k] != '.') {
                        val_buf[k] = st->sd_fname[k]; k++;
                    }
                    const char *sfx = st->sd_lut_loaded ? (en ? "[OK]" : "[载]") : (en ? "[--]" : "[待]");
                    for (int j = 0; sfx[j] && k < 34; ++j) val_buf[k++] = sfx[j];
                    val_buf[k] = '\0';
                    *out_label = lbl; *out_is_on = st->sd_lut_loaded ? 1 : 0; return;
                } else {
                    val = (st->sd_lut_count > 0u) ? (en ? "On(Select)" : "开(左右选)") : (en ? "No .cube" : "未找到.cube");
                    is_on = (st->sd_lut_count > 0u) ? 1 : 0;
                }
                break;
            case 3u: { uint32_t pv = CC_PV(st->lut_strength_idx); val = k_str[pv & 3u]; is_on = 1; break; }
            case 4u: val = k_off_on[st->lut_dither_on]; is_on = st->lut_dither_on; break;
            case 5u: {
                uint32_t pv = CC_PV(st->lut_dual_slot);
                if (pv == 0u || pv > 15u) { val = k_off_on[0]; is_on = 0; }
                else { val = lut_names[pv]; is_on = 1; }
                break;
            }
            case 6u: val = k_off_on[st->lut_style_bind]; is_on = st->lut_style_bind; break;
            case 7u: val = k_off_on[st->lut_all_styles]; is_on = st->lut_all_styles; break;
            case 8u: val = k_off_on[st->playback_lut_fix]; is_on = st->playback_lut_fix; break;
            case 9u: {
                static const char *const k_luthk_zh[4] = {
                    "关", "Fn2 键", "Fn1 键", "仅原厂 Fn"
                };
                const char *const *k_luthk = en ? k_luthk_en : k_luthk_zh;
                uint32_t pv = CC_PV(st->lut_hotkey);
                val = k_luthk[pv & 3u];
                is_on = (pv > 0u);
                break;
            }
            case 10u: val = k_films[CC_PV(st->film_stock_idx) & 7u]; is_on = (st->color_engine_mode == 1u); break;
            case 11u: val = k_frame[st->polaroid_frame % 3u]; is_on = (st->color_engine_mode == 2u); break;
            case 12u: { uint32_t pv = CC_PV(st->beauty_mode); val = k_beauty[pv % 4u]; is_on = pv > 0u; break; }
            case 13u: val = e->aria_log_en ? (en ? "On[EXP]" : "开[实验]") : k_off_on[0]; is_on = e->aria_log_en; break;
            case 14u: val = k_lcap[e->lut_max_cap_hi % 3u]; is_on = e->lut_max_cap_hi > 0u; break;
            case 15u: { uint32_t pv = CC_PV(e->wm_mode); val = k_wm[pv % 6u]; is_on = pv > 0u; break; }
            case 16u: val = k_off_on[e->wm_half_frame ? 1u : 0u]; is_on = e->wm_half_frame; break;
            case 17u: val = k_off_on[e->wm_pose_auto ? 1u : 0u]; is_on = e->wm_pose_auto; break;
            default: break;
        }
    } else if (page == 4u) {
        const volatile S5V12ExtState *e = (const volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
        static const char *const k_hgm_zh[4] = { "关", "+2EV[实验]", "+3EV[实验]", "+4EV[实验]" };
        const char *const *k_hgm = en ? k_hgm_en : k_hgm_zh;
        static const char *const L[5] = {
            "实况照片", "实况保存格式",
            "HLG 转 HDR 图片", "RAW 兼容 S5M2",
            "HDR 增益图 [实验]"
        };
        lbl = en ? k_p4_en[row] : L[row];
        switch (row) {
            case 0u: val = st->live_photo_mode ? (en ? "On" : "已开") : k_off_on[0]; is_on = st->live_photo_mode; break;
            case 1u: val = k_livefmt[st->live_photo_format % 3u]; is_on = st->live_photo_mode; break;
            case 2u: val = k_off_on[st->fmtfac_hsp_heic]; is_on = st->fmtfac_hsp_heic; break;
            case 3u: val = k_off_on[st->fmtfac_rw2_s5m2]; is_on = st->fmtfac_rw2_s5m2; break;
            case 4u: { uint32_t pv = CC_PV(e->hdrgm_ev); val = k_hgm[pv % 4u]; is_on = pv > 0u; break; }
            default: break;
        }
    } else if (page == 5u) {
        const volatile S5V12ExtState *e = (const volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
        static const char *const L[17] = {
            "闪光预闪优化", "副厂引闪兼容", "高刷取景 120Hz",
            "闪光灯连拍", "曝光示波器", "示波器位置",
            "示波器透明度", "录制提示与框线", "构图参考线",
            "防频闪微调", "防频闪频率", "陀螺仪增稳记录",
            "伪色曝光图", "景深分布图", "电量与温度显示",
            "关机自动合幕", "闪光环境预览"
        };
        lbl = en ? k_p5_en[row] : L[row];
        switch (row) {
            case 0u: { uint32_t pv = CC_PV(st->ttl_mode); val = k_ttl[pv % 4u]; is_on = pv > 0u; break; }
            case 1u: val = k_off_on[st->ttl_compat]; is_on = st->ttl_compat; break;
            case 2u: val = k_f120[st->flash120_mode % 3u]; is_on = st->flash120_mode > 0u; break;
            case 3u: val = k_mburst[st->mburst_mode % 3u]; is_on = st->mburst_mode > 0u; break;
            case 4u: val = k_wfm[st->wfm_mode % 3u]; is_on = st->wfm_mode > 0u; break;
            case 5u: val = k_wpos[CC_PV(st->wfm_pos_sz) % 5u]; is_on = st->wfm_mode > 0u; break;
            case 6u: val = k_wop[st->wfm_opacity_idx % 3u]; is_on = st->wfm_mode > 0u; break;
            case 7u: val = k_hud[st->cinhud_mode % 3u]; is_on = st->cinhud_mode > 0u; break;
            case 8u: { uint32_t pv = CC_PV(st->cinhud_aspect); val = k_asp[pv % 6u]; is_on = pv > 0u; break; }
            case 9u: val = k_off_on[st->synchro_scan_en]; is_on = st->synchro_scan_en; break;
            case 10u: {
                int32_t hz10 = 600 + (int32_t)st->synchro_hz_off;
                if (st->synchro_scan_en) {
                    g_hud_snap.subcmd = 1u;
                    if (pmgr_call_custom(S5_PID_MONITOR, &g_hud_snap) != 0 &&
                        g_hud_snap.synchro_hz_x10 >= 200u && g_hud_snap.synchro_hz_x10 <= 4000u) {
                        hz10 = (int32_t)g_hud_snap.synchro_hz_x10;
                    }
                }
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
            case 16u: val = k_off_on[e->flash_fn2_preview ? 1u : 0u]; is_on = e->flash_fn2_preview; break;
            default: break;
        }
    } else if (page == 6u) {
        const volatile S5V12ExtState *e = (const volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
        static const char *const L[14] = {
            "存储卡供电", "回放极速修复", "卡槽 1 快启",
            "安全格式化保护", "解锁多国语言", "自定义壁纸",
            "自定义提示音", "全局静音", "手机有线监看",
            "GPS 位置记录", "安全清理素材", "诊断日志记录",
            "导出诊断日志", "菜单语言"
        };
        lbl = en ? k_p6_en[row] : L[row];
        switch (row) {
            case 0u: { uint32_t pv = CC_PV(st->sd_power_mode); val = k_sdpwr[pv % 4u]; is_on = pv > 0u; break; }
            case 1u: val = k_off_on[st->sd_playback_fix]; is_on = st->sd_playback_fix; break;
            case 2u: val = k_off_on[st->sd_slot1_fast]; is_on = st->sd_slot1_fast; break;
            case 3u: val = k_off_on[st->sd_safefmt_en]; is_on = st->sd_safefmt_en; break;
            case 4u: val = k_off_on[st->lang_unlock]; is_on = st->lang_unlock; break;
            case 5u: val = k_off_on[st->menu_bg_en]; is_on = st->menu_bg_en; break;
            case 6u: val = k_off_on[st->custom_sfx_en]; is_on = st->custom_sfx_en; break;
            case 7u: val = k_off_on[st->beep_muted]; is_on = st->beep_muted; break;
            case 8u: val = k_off_on[st->usb_flow_monitor]; is_on = st->usb_flow_monitor; break;
            case 9u: val = k_off_on[st->gps_inject_en]; is_on = st->gps_inject_en; break;
            case 10u: val = e->cleansd_priv ? (en ? "All >" : "含视频 >") : (en ? "Photos >" : "仅照片 >"); is_on = 0; break;
            case 11u: val = k_off_on[e->debug_log_en ? 1u : 0u]; is_on = e->debug_log_en; break;
            case 12u: val = en ? "Run >" : "执行 >"; is_on = 0; break;
            case 13u: val = k_uilang[e->ui_lang % 3u]; is_on = 1; break;
            default: break;
        }
    } else {
        static const char *const P[16] = {
            "视频与音频插件", "对焦与 AI 插件",
            "摄影与连拍插件", "色彩与 LUT 插件",
            "实况与格式插件", "闪光灯插件",
            "监看与合幕插件", "系统与存储插件",
            "界面强调色", "保存当前配置",
            "重新载入配置", "一键恢复原厂",
            "机身信息", "扩展插件管理", "固件版本",
            "快捷场景预设"
        };
        static const char *const k_scene_zh[6] = {
            "自定义", "极简直出LUT", "电影视频", "人像胶片", "生态打鸟", "暗光扫街"
        };
        lbl = en ? k_p7_en[row] : P[row];
        if (row < 8u) {
            const volatile S5PluginLiveInfo *pi = &pmgr_status_table()->slots[row];
            if (!((st->plugin_enable_mask >> row) & 1u)) { val = en ? "Disabled" : "已停用"; is_on = 0; }
            else if (!pi->loaded) { val = (pi->state_code == S5_PSTAT_LOAD_ERROR) ? (en ? "Error" : "异常") : (en ? "Missing" : "缺失"); is_on = 0; }
            else if (pi->state_code == S5_PSTAT_ACTIVE) { val = en ? "Active" : "已生效"; is_on = 1; }
            else if (pi->state_code == S5_PSTAT_WAITING) { val = en ? "Ready" : "待触发"; is_on = 1; }
            else if (pi->state_code == S5_PSTAT_CONFLICT_PAUSE) { val = en ? "Paused" : "已暂停"; is_on = 0; }
            else { val = en ? "Idle" : "待命"; is_on = 1; }
        } else if (row == 8u) { val = k_theme[st->theme % 3u]; is_on = 1; }
        else if (row == 9u) { val = en ? "Save" : "保存"; is_on = st->dirty; }
        else if (row == 10u) { val = en ? "Reload" : "重载"; is_on = 0; }
        else if (row == 11u) { val = en ? "Reset" : "恢复"; is_on = 0; }
        else if (row == 12u) {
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
        } else if (row == 13u) {
            const volatile S5P3Ledger *ld = (const volatile S5P3Ledger *)(uintptr_t)S5_P3_LEDGER_BASE;
            int k = 0;
            const char *pre = en ? "On " : "已载 ";
            for (int j = 0; pre[j]; ++j) val_buf[k++] = pre[j];
            cc_fmt_u32(val_buf + k, (ld->magic == S5P3_LEDGER_MAGIC) ? ld->loaded_count : 0u);
            while (val_buf[k] && k < 24) k++;
            val_buf[k++] = ' '; val_buf[k++] = '>'; val_buf[k] = '\0';
            *out_label = lbl; *out_is_on = (ld->magic == S5P3_LEDGER_MAGIC && ld->loaded_count > 0u); return;
        } else if (row == 14u) {
            static const char k_hex[] = "0123456789ABCDEF";
            const volatile S5BaseIdentity *bid = (const volatile S5BaseIdentity *)(uintptr_t)S5_BASE_ID_LIVE_ADDR;
            uint32_t live_bfp = (bid->magic == S5_BASE_ID_MAGIC && bid->loader_crc32 != 0u)
                                    ? bid->loader_crc32
                                    : S5_BASE_FINGERPRINT;
            uint16_t bfp = (uint16_t)(live_bfp & 0xFFFFu);
            uint16_t cfp = (uint16_t)(S5_CORE_FINGERPRINT & 0xFFFFu);
            val_buf[0] = 'B'; val_buf[1] = ':';
            val_buf[2] = k_hex[(bfp >> 12) & 0xFu]; val_buf[3] = k_hex[(bfp >> 8) & 0xFu];
            val_buf[4] = k_hex[(bfp >> 4) & 0xFu];  val_buf[5] = k_hex[bfp & 0xFu];
            val_buf[6] = ' '; val_buf[7] = 'C'; val_buf[8] = ':';
            val_buf[9]  = k_hex[(cfp >> 12) & 0xFu]; val_buf[10] = k_hex[(cfp >> 8) & 0xFu];
            val_buf[11] = k_hex[(cfp >> 4) & 0xFu];  val_buf[12] = k_hex[cfp & 0xFu];
            val_buf[13] = '\0';
            *out_label = lbl; *out_is_on = 1; return;
        } else {
            uint32_t pv = CC_PV(g_scene_preset);
            val = en ? k_scene_en[pv % 6u] : k_scene_zh[pv % 6u];
            is_on = (pv > 0u);
        }
    }

#undef CC_PV
    int i = 0;
    while (val[i] && i < 35) { val_buf[i] = val[i]; i++; }
    val_buf[i] = '\0';
    *out_label = lbl;
    *out_is_on = is_on;
}

static inline void cc_get_item_text(const volatile CcState *st, uint8_t page, uint8_t row,
                                    const char **out_label, char val_buf[36], int *out_is_on) {
    cc_get_item_text_ex(st, page, row, -1, out_label, val_buf, out_is_on);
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
    int en = cc_is_en();
    int32_t right_badge_y = 18;

    if (st->live_photo_mode) {
        cc_hud_badge(sh, vw - 146, right_badge_y, 128, 32, COL_HUD_BG, COL_AMBER, en ? "Live Photo" : "实况模式", COL_AMBER);
        right_badge_y += 38;
    }

    /* Still-Photo H+ (Dial II) LiveView Badge (hidden in Video mode) */
    if (((*(const volatile uint32_t *)(uintptr_t)0x0B397588u) & 4u) == 0u) {
        uint8_t drv_dial = *(const volatile uint8_t *)(uintptr_t)0x08CC84E1u;
        uint8_t b2_spd   = *(const volatile uint8_t *)(uintptr_t)0x08CC57CBu;
        if (st->burst_hplus_dial2 && drv_dial == 0x0Bu && b2_spd == 1u) {
            cc_hud_badge(sh, vw - 118, right_badge_y, 100, 32, COL_HUD_BG, COL_CYAN, en ? "H+ Burst" : "H+ 高速", COL_CYAN);
            right_badge_y += 38;
        }
    }

    /* Active AI Subject Category Badge + Real-Time Photo/Video Subject Boxes */
    g_af_cancel_x0 = g_af_cancel_x1 = g_af_cancel_y0 = g_af_cancel_y1 = 0;
    if (st->af_cdnn_sd_en > 0u && st->af_cdnn_sd_en < 11u) {
        static const char *const k_ai_hud_zh[11] = {
            "", "AI:全主体", "AI:仅人眼", "AI:仅动物", "AI:仅鸟类",
            "AI:交通", "AI:汽车", "AI:摩托", "AI:飞机", "AI:火车", "AI:小目标"
        };
        static const char *const k_ai_hud_en[11] = {
            "", "AI:All", "AI:Eye", "AI:Animal", "AI:Bird",
            "AI:Veh", "AI:Car", "AI:Moto", "AI:Plane", "AI:Train", "AI:Small"
        };
        cc_hud_badge(sh, vw - 146, right_badge_y, 128, 32, COL_HUD_BG, COL_GREEN,
                     en ? k_ai_hud_en[st->af_cdnn_sd_en] : k_ai_hud_zh[st->af_cdnn_sd_en], COL_GREEN);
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
                        const char *tag = en ? "Subj" : "主体";
                        if (cid == 7u) tag = (flg & S5_AF_BFLAG_COAST) ? (en ? "Coast" : "追焦") : (en ? "Track" : "点触追焦");
                        else if (cid == 1u) tag = en ? "Body" : "人物";
                        else if (cid == 2u) tag = en ? "Eye" : "人眼";
                        else if (pack == 3u) {
                            if (cid == 3u) tag = en ? "Car" : "汽车";
                            else if (cid == 4u) tag = en ? "Moto" : "摩托";
                            else if (cid == 5u) tag = en ? "Plane" : "飞机";
                            else if (cid == 6u) tag = en ? "Train" : "火车";
                        } else if (pack == 4u) {
                            if (cid == 3u) tag = en ? "Pet" : "动物";
                            else if (cid == 4u) tag = en ? "Head" : "猫狗头";
                            else if (cid == 5u) tag = en ? "Bird" : "鸟类";
                            else if (cid == 6u) tag = en ? "B-Eye" : "鸟眼";
                        } else {
                            if (cid == 3u) tag = en ? "Anim" : "动物";
                            else if (cid == 4u) tag = en ? "Head" : "头眼";
                            else if (cid == 5u) tag = en ? "Veh" : "交通";
                            else if (cid == 6u) tag = en ? "Moto" : "机车";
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
                                 (bus->mode_state == 3u) ? (en ? "Stop Trk" : "取消追焦") : (en ? "Unlock" : "解除锁选"), ccol);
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

    /* Coalesced horizontal-run Focus Map / DoF grid (cuts 286 vgClear -> ~30-60 calls!) */
    if (st->dofhud_mode > 0u) {
        int32_t cw = vw / 24, ch = vh / 15;
        for (int32_t r = 1; r < 14; ++r) {
            int32_t c = 1;
            while (c < 23) {
                uint8_t cls = g_hud_snap.dof_grid[r * 24 + c];
                if (cls == 0u) { c++; continue; }
                int32_t run_end = c + 1;
                while (run_end < 23 && g_hud_snap.dof_grid[r * 24 + run_end] == cls) run_end++;
                CcRgba col;
                if (st->dofhud_mode >= 2u) {
                    /* 5-band DoF map: 1=very-near(Red), 2=near(Amber), 3=in-focus(Green), 4=far(Cyan), 5=very-far(Blue) */
                    if (cls == 1u)      col = COL_RED_DOF;
                    else if (cls == 2u) col = COL_AMB_DOF;
                    else if (cls == 3u) col = COL_GRN_DOF;
                    else if (cls == 4u) col = COL_CYN_DOF;
                    else                col = COL_BLUE_DOF;
                } else {
                    col = (cls == 2u) ? COL_GRN_DOF : ((cls == 1u) ? COL_RED_DOF : COL_BLUE_DOF);
                }
                cc_rect(sh, c * cw, r * ch, (run_end - c) * cw - 2, 4, col);
                c = run_end;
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
    if (p == 1u) {
        const volatile S5V12ExtState *e = (const volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
        return (st->af_enhance_mode || st->af_afs_mode || st->af_cdnn_sd_en || st->af_touch_track_en || e->lidar_en || e->mfasst_en);
    }
    if (p == 2u) return (st->hhrs_mode || st->hhrs_ext_exp || st->burst_hplus_dial2 || st->burst_es_mode ||
                         st->burst_afc_mode || st->burst_bracket_fast || st->burst_eshut_sound ||
                         st->burst_6k_boost || st->livend_mode || st->timelapse_ae || st->dualiso_mode ||
                         st->hzoom_step);
    if (p == 3u) {
        const volatile S5V12ExtState *e = (const volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
        return (st->lut_slot || st->sd_lut_active || st->color_engine_mode || st->lut_hotkey ||
                st->playback_lut_fix || st->lut_dither_on || st->beauty_mode ||
                e->aria_log_en || e->wm_mode || e->wm_half_frame);
    }
    if (p == 4u) {
        const volatile S5V12ExtState *e = (const volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
        return (st->live_photo_mode || st->fmtfac_hsp_heic || st->fmtfac_rw2_s5m2 || e->hdrgm_ev);
    }
    if (p == 5u) return (st->ttl_mode || st->flash120_mode || st->mburst_mode || st->wfm_mode ||
                         st->cinhud_mode || st->cinhud_aspect || st->synchro_scan_en || st->gyroflow_en ||
                         st->false_color_en || st->dofhud_mode || st->hwmon_mode || st->shutoff_mode ||
                         s5_ext_state()->flash_fn2_preview);
    if (p == 6u) return (st->sd_power_mode || st->sd_playback_fix || st->sd_slot1_fast || st->sd_safefmt_en ||
                         st->lang_unlock || st->menu_bg_en || st->custom_sfx_en || st->beep_muted ||
                         st->usb_flow_monitor || st->gps_inject_en || s5_ext_state()->debug_log_en);
    return (st->active_hooks_cnt > 0u || s5_ext_state()->s5p3_loaded_cnt > 0u);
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
    cc_touch_begin();
    g_cmd_cnt = 0u;
    g_text_arena_used = 0u;
    g_use_strip_buf = 1u;

    int32_t fw = 960, fh = 640;
    cc_calc_viewport(sw, sh, &fw, &fh);
    uint8_t vis = cc_visible_rows_count();
    CcRgba accent = cc_accent_color(st->theme);
    int en = cc_is_en();

    cc_rect(sh, 0, 0, fw, 54, COL_SIDEBAR);
    cc_rect(sh, 0, 52, fw, 2, accent);
    cc_draw_lumiprism_badge(sh, 14, 11, accent);
    cc_draw_text(sh, 56, 15, en ? "LumiPrism Video Favorites" : "LumiPrism 视频规格收藏夹", accent);

    uint8_t fm[CC_VID_FAV_BYTES];
    for (uint32_t i = 0u; i < CC_VID_FAV_BYTES; ++i) fm[i] = st->vid_fav_mask[i];
    uint32_t fav_cnt = s5_vid_fav_count(fm);

    cc_rect(sh, fw - 344, 9, 92, 36, COL_PILL_BG);
    cc_draw_text(sh, fw - 332, 15, en ? "Stock" : "仅官方", COL_TEXT);
    cc_add_touch(fw - 344, 9, 92, 36, 11u, 0u);

    cc_rect(sh, fw - 244, 9, 142, 36, (st->video_menu_preset == 1u) ? COL_GREEN : COL_PILL_BG);
    cc_draw_text(sh, fw - 234, 15,
                 (st->video_menu_preset == 1u) ? (en ? "Fav:ON" : "仅收藏:开") : (en ? "Fav:OFF" : "仅收藏:关"),
                 (st->video_menu_preset == 1u) ? COL_DARK_TXT : COL_TEXT);
    cc_add_touch(fw - 244, 9, 142, 36, 11u, 2u);

    cc_rect(sh, fw - 94, 9, 80, 36, COL_ROW_SEL);
    cc_draw_text(sh, fw - 78, 15, en ? "Done" : "完成", COL_TEXT);
    cc_add_touch(fw - 94, 9, 80, 36, 7u, 0u);

    static const char *const k_grp_names_zh[7] = { "6K", "5.9K", "3K片门", "4K-A", "C4K", "4K", "FHD" };
    static const char *const k_grp_names_en[7] = { "6K", "5.9K", "3K OG", "4K-A", "C4K", "4K", "FHD" };
    const char *const *k_grp_names = en ? k_grp_names_en : k_grp_names_zh;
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
                     is_fav ? (en ? "Starred" : "已收藏显示") : (en ? "Hidden" : "隐藏"), is_fav ? COL_DARK_TXT : COL_MUTED);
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
    cc_fmt_u32(cbuf, fav_cnt);
    int k = 0; while (cbuf[k]) k++;
    cbuf[k++] = '/'; cbuf[k++] = '4'; cbuf[k++] = '4'; cbuf[k] = '\0';
    cc_draw_text(sh, fw - 96, foot_y + 7, cbuf, COL_GREEN);

    cc_rect(sh, 0, foot_y + 38, fw, 36, COL_BG);
    cc_draw_text(sh, 14, foot_y + 44,
                 en ? "Wheel/U-D:Pick  SET:Star/Hide  L/R:Group  DISP:FavOnly  BACK:Done"
                    : "后转轮/上下:选规格 SET:收藏/隐藏 拨盘/左右:切组 DISP:仅收藏 返回:完成", COL_MUTED);

    cc_flush_menu_fb(sw, sh, fw, fh);
    cc_touch_commit();
    g_use_strip_buf = 0u;
}

/* Dynamic Luminol S5P3 Plugin Manager (A:\MODS\LIST.TXT lazy-scan / toggle / reorder) */
static void cc_render_mods_mgr(volatile CcState *st, int32_t sw, int32_t sh) {
    cc_touch_begin();
    g_cmd_cnt = 0u;
    g_text_arena_used = 0u;
    g_use_strip_buf = 1u;

    int32_t fw = 960, fh = 640;
    cc_calc_viewport(sw, sh, &fw, &fh);
    uint8_t vis = cc_visible_rows_count();
    CcRgba accent = cc_accent_color(st->theme);

    int en = cc_is_en();
    cc_rect(sh, 0, 0, fw, 54, COL_SIDEBAR);
    cc_rect(sh, 0, 52, fw, 2, accent);
    cc_draw_lumiprism_badge(sh, 14, 11, accent);
    const char *hdr_title = (g_p3_view_slot >= 0 && g_p3_view_slot < (int32_t)S5P3_MAX_COUNT && g_p3_slots[g_p3_view_slot].active)
        ? g_p3_slots[g_p3_view_slot].filename
        : (en ? "Extra Plugins" : "扩展插件管理");
    cc_draw_text(sh, 56, 15, hdr_title, accent);

    cc_rect(sh, fw - 210, 9, 108, 36, COL_PILL_BG);
    cc_draw_text(sh, fw - 196, 15, en ? "Rescan" : "刷新列表", COL_CYAN);
    cc_add_touch(fw - 210, 9, 108, 36, 18u, 0u);

    cc_rect(sh, fw - 94, 9, 80, 36, COL_ROW_SEL);
    cc_draw_text(sh, fw - 78, 15, en ? "Back" : "返回", COL_TEXT);
    cc_add_touch(fw - 94, 9, 80, 36, 7u, 0u);

    int32_t list_y = 66, list_h = fh - 66 - 76;
    int32_t row_h = list_h / (int32_t)vis;
    if (g_p3_view_slot >= 0) {
        uint8_t idxs[16];
        uint32_t cnt = cc_p3_collect_items(g_p3_view_slot, idxs);
        if (cnt == 0u) {
            g_p3_view_slot = -1;
        } else {
            if (g_p3_item_cur >= cnt) g_p3_item_cur = 0u;
            if (g_p3_item_scroll > g_p3_item_cur) g_p3_item_scroll = g_p3_item_cur;
            if (g_p3_item_cur >= g_p3_item_scroll + vis) g_p3_item_scroll = (uint8_t)(g_p3_item_cur - vis + 1u);
            for (uint8_t s = 0u; s < vis; ++s) {
                uint8_t r = (uint8_t)(g_p3_item_scroll + s);
                if (r >= cnt) break;
                const S5P3UiItem *it = &g_p3_items[idxs[r]];
                const S5P3UiItemSpec *sp = &it->spec;
                int sel = (r == g_p3_item_cur);
                int32_t ry = list_y + (int32_t)s * row_h;
                cc_rect(sh, 18, ry, fw - 36, row_h - 6, sel ? COL_ROW_SEL : COL_CARD);
                if (sel) cc_rect(sh, 18, ry, 5, row_h - 6, accent);
                cc_draw_text(sh, 38, ry + (row_h - 6 - (int32_t)CC_FONT_CELL_H) / 2, it->label, COL_TEXT);

                char vbuf[28];
                vbuf[0] = '\0';
                int32_t prev_owner = g_p3_cur_owner;
                g_p3_cur_owner = it->owner;
                if (sp->format_val) {
                    sp->format_val(sp->ctx, vbuf, sizeof(vbuf));
                } else if (sp->kind == 3u) {
                    const char *run = en ? "Run" : "执行";
                    int k = 0; while (run[k]) { vbuf[k] = run[k]; k++; } vbuf[k] = '\0';
                } else if (sp->get_val) {
                    int32_t v = sp->get_val(sp->ctx);
                    if (sp->kind == 0u) {
                        const char *b = v ? (en ? "On" : "开") : (en ? "Off" : "关");
                        int k = 0; while (b[k]) { vbuf[k] = b[k]; k++; } vbuf[k] = '\0';
                    } else if (sp->kind == 1u && sp->enum_labels && v >= 0 && v < (int32_t)sp->enum_count) {
                        const char *el = sp->enum_labels[v];
                        int k = 0; while (el && el[k] && k < 26) { vbuf[k] = el[k]; k++; } vbuf[k] = '\0';
                    } else {
                        if (v < 0) { vbuf[0] = '-'; cc_fmt_u32(vbuf + 1, (uint32_t)(-v)); }
                        else cc_fmt_u32(vbuf, (uint32_t)v);
                    }
                }
                g_p3_cur_owner = prev_owner;
                cc_rect(sh, fw - 230, ry + 8, 194, row_h - 22, (sp->kind == 3u) ? accent : COL_PILL_BG);
                cc_draw_text(sh, fw - 216, ry + (row_h - 6 - (int32_t)CC_FONT_CELL_H) / 2, vbuf,
                             (sp->kind == 3u) ? COL_DARK_TXT : COL_CYAN);
                cc_add_touch(18, ry, fw - 36, row_h - 6, 23u, r);
            }
        }
    }
    if (g_p3_view_slot < 0) {
        if (g_p3_cat_cnt == 0u) {
            cc_rect(sh, 24, list_y + 20, fw - 48, 84, COL_CARD);
            cc_draw_text(sh, 44, list_y + 46, en ? "No extra plugins found on SD card" : "SD 卡中暂无扩展插件", COL_MUTED);
        } else {
            if (g_mods_cursor >= g_p3_cat_cnt) g_mods_cursor = 0u;
            if (g_mods_scroll > g_mods_cursor) g_mods_scroll = g_mods_cursor;
            if (g_mods_cursor >= g_mods_scroll + vis) g_mods_scroll = (uint8_t)(g_mods_cursor - vis + 1u);
            for (uint8_t slot = 0u; slot < vis; ++slot) {
                uint8_t idx = (uint8_t)(g_mods_scroll + slot);
                if (idx >= g_p3_cat_cnt) break;
                const S5P3CatalogEntry *ce = &g_p3_cat[idx];
                int sel = (idx == g_mods_cursor);
                int32_t ry = list_y + (int32_t)slot * row_h;
                uint8_t tmp_idxs[16];
                uint32_t ui_cnt = ce->loaded ? cc_p3_collect_items(ce->slot, tmp_idxs) : 0u;
                cc_rect(sh, 18, ry, fw - 36, row_h - 6, sel ? COL_ROW_SEL : COL_CARD);
                if (sel) cc_rect(sh, 18, ry, 5, row_h - 6, accent);
                cc_draw_text(sh, 38, ry + (row_h - 6 - (int32_t)CC_FONT_CELL_H) / 2, ce->name, COL_TEXT);

                if (ui_cnt > 0u) {
                    cc_rect(sh, fw - 436, ry + 8, 104, row_h - 22, COL_PILL_BG);
                    cc_draw_text(sh, fw - 420, ry + (row_h - 6 - (int32_t)CC_FONT_CELL_H) / 2, en ? "Menu" : "选项", COL_CYAN);
                    cc_add_touch(18, ry, fw - 350, row_h - 6, 22u, (uint8_t)ce->slot);
                } else {
                    cc_add_touch(18, ry, fw - 340, row_h - 6, 15u, idx);
                }

                const char *stt = ce->enabled ? (ce->loaded ? (en ? "Loaded" : "已载入") : (en ? "Error" : "异常")) : (en ? "Off" : "已停用");
                CcRgba scol = ce->enabled ? (ce->loaded ? COL_GREEN : COL_RED) : COL_MUTED;
                cc_rect(sh, fw - 320, ry + 8, 128, row_h - 22, ce->loaded ? accent : COL_PILL_BG);
                cc_draw_text(sh, fw - 304, ry + (row_h - 6 - (int32_t)CC_FONT_CELL_H) / 2, stt, ce->loaded ? COL_DARK_TXT : scol);
                cc_add_touch(fw - 320, ry, 128, row_h - 6, 15u, idx);

                cc_rect(sh, fw - 180, ry + 8, 72, row_h - 22, COL_PILL_BG);
                cc_draw_text(sh, fw - 160, ry + (row_h - 6 - (int32_t)CC_FONT_CELL_H) / 2, en ? "Up" : "上", COL_TEXT);
                cc_add_touch(fw - 180, ry, 72, row_h - 6, 16u, idx);

                cc_rect(sh, fw - 98, ry + 8, 72, row_h - 22, COL_PILL_BG);
                cc_draw_text(sh, fw - 78, ry + (row_h - 6 - (int32_t)CC_FONT_CELL_H) / 2, en ? "Dn" : "下", COL_TEXT);
                cc_add_touch(fw - 98, ry, 72, row_h - 6, 17u, idx);
            }
        }
    }

    int32_t foot_y = fh - 74;
    cc_rect(sh, 0, foot_y, fw, 74, COL_SIDEBAR);
    cc_rect(sh, 0, foot_y, fw, 2, COL_BORDER);
    const volatile S5P3Ledger *ld = (const volatile S5P3Ledger *)(uintptr_t)S5_P3_LEDGER_BASE;
    if (s5_ext_state()->debug_log_en) {
        char sbuf[48];
        sbuf[0] = 'A'; sbuf[1] = ':';
        cc_fmt_u32(sbuf + 2, ((ld->magic == S5P3_LEDGER_MAGIC) ? (ld->arena0_used + ld->arena2_used) : 0u) / 1024u);
        int k = 0; while (sbuf[k]) k++;
        const char *tail = "K/396K  UI:";
        for (int j = 0; tail[j]; ++j) sbuf[k++] = tail[j];
        cc_fmt_u32(sbuf + k, g_p3_ui_item_cnt);
        cc_draw_text(sh, 18, foot_y + 7, sbuf, COL_GREEN);
    } else {
        char cbuf[24];
        int k = 0;
        const char *pre = en ? "On " : "已载 ";
        for (int j = 0; pre[j]; ++j) cbuf[k++] = pre[j];
        cc_fmt_u32(cbuf + k, (ld->magic == S5P3_LEDGER_MAGIC) ? ld->loaded_count : 0u);
        while (cbuf[k]) k++;
        cbuf[k++] = '/';
        cc_fmt_u32(cbuf + k, g_p3_cat_cnt);
        cc_draw_text(sh, 18, foot_y + 7, cbuf, COL_GREEN);
    }
    cc_rect(sh, 0, foot_y + 38, fw, 36, COL_BG);
    cc_draw_text(sh, 14, foot_y + 44,
                 (g_p3_view_slot >= 0)
                     ? (en ? "U/D:Pick  SET/L/R:Run/Edit  BACK:Plugin List" : "上下:选项  SET/左右:执行或调节  返回:插件列表")
                     : (en ? "SET:Toggle  R:Menu  L:Up  DISP:Rescan  BACK:Exit" : "SET:开关  右:插件菜单  左:上移  DISP:刷新  返回:退出"),
                 COL_MUTED);

    cc_flush_menu_fb(sw, sh, fw, fh);
    cc_touch_commit();
    g_use_strip_buf = 0u;
}

/* ---- Main Dual-Resolution Adaptive Control Center Renderer (LCD 960x640 / EVF 1024x768) ---- */
static void cc_render_menu(volatile CcState *st, int32_t sw, int32_t sh) {
    if (st->visible == CC_VIS_VID_FAV) {
        cc_render_vid_fav(st, sw, sh);
        return;
    }
    if (st->visible == CC_VIS_MODS_MGR) {
        cc_render_mods_mgr(st, sw, sh);
        return;
    }

    cc_touch_begin();
    g_cmd_cnt = 0u;
    g_text_arena_used = 0u;
    g_use_strip_buf = 1u;

    int32_t fw = 960, fh = 640;
    cc_calc_viewport(sw, sh, &fw, &fh);
    uint8_t vis = cc_visible_rows_count();
    CcRgba accent = cc_accent_color(st->theme);

    int en = cc_is_en();
    /* Top Header Bar (height 56px, full native width fw = 960 on LCD / 1024 on EVF) */
    cc_rect(sh, 0, 0, fw, 56, COL_SIDEBAR);
    cc_rect(sh, 0, 54, fw, 2, accent);
    cc_draw_lumiprism_badge(sh, 14, 12, accent);
    cc_draw_text(sh, 56, 16, en ? "Control Center v1.2.0" : "控制中心 v1.2.0", accent);

    /* Touch [DISP说明] button */
    cc_rect(sh, fw - 216, 9, 124, 38, COL_PILL_BG);
    cc_rect(sh, fw - 216, 9, 4, 38, COL_CYAN);
    cc_draw_text(sh, fw - 204, 16, en ? "DISP Help" : "DISP说明", COL_CYAN);
    cc_add_touch(fw - 216, 9, 124, 38, 8u, 0u);

    /* Close touch button [退出] */
    cc_rect(sh, fw - 84, 9, 70, 38, COL_ROW_SEL);
    cc_draw_text(sh, fw - 72, 16, en ? "Exit" : "退出", COL_TEXT);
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
                     en ? k_page_tabs_en[p] : k_page_tabs[p], sel ? accent : COL_TEXT);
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
        const char *msg = en ? "Config saved to SD card" : "配置已写入SD卡";
        if (st->toast_code == 2u) msg = en ? "Save failed: check SD lock" : "保存失败: 请检查SD卡写保护";
        else if (st->toast_code == 3u) msg = en ? "All hooks rolled back to stock" : "已原子撤销全部修改，恢复原厂";
        else if (st->toast_code == 4u) msg = en ? "Live Photo ON · Resets on reboot" : "实况模式已开启，重启自动关闭";
        else if (st->toast_code == 5u) msg = en ? "Config reloaded from SD card" : "已从SD卡重新载入配置";
        else if (st->toast_code == 6u) msg = en ? "S5P3 plugin list refreshed" : "S5P3插件列表已刷新";
        else if (st->toast_code == 7u) msg = en ? "Flushed S5_DK.LOG to SD card" : "已尝试刷写 S5_DK.LOG 到SD卡";
        else if (st->toast_code == 8u) msg = en ? "Whitelist CleanSD requested" : "已发起白名单安全清理请求";
        else if (st->toast_code == 9u && g_p3_toast_msg[0]) msg = g_p3_toast_msg;
        cc_draw_text(sh, 18, foot_y + 6, msg, accent);
    } else {
        int dbg = s5_ext_state()->debug_log_en ? 1 : 0;
        uint8_t pid = k_page_plugin_id[st->page];
        if (pid < S5_PLUGIN_COUNT) {
            const volatile S5PluginLiveInfo *pi = &pmgr_status_table()->slots[pid];
            const char *st_str = en ? "Idle" : "待命";
            CcRgba scol = COL_MUTED;
            if (!pi->loaded) { st_str = en ? "Not Loaded" : "未加载"; scol = COL_RED; }
            else if (pi->state_code == S5_PSTAT_ACTIVE) { st_str = en ? "Active" : "已生效"; scol = COL_GREEN; }
            else if (pi->state_code == S5_PSTAT_WAITING) { st_str = en ? "Ready" : "待触发"; scol = COL_AMBER; }
            else if (pi->state_code == S5_PSTAT_CONFLICT_PAUSE) { st_str = en ? "Paused" : "已暂停"; scol = COL_RED; }
            cc_draw_text(sh, 18, foot_y + 6, st_str, scol);
            if (dbg) {
                char hbuf[24];
                hbuf[0] = 'H'; hbuf[1] = 'i'; hbuf[2] = 't'; hbuf[3] = ':';
                cc_fmt_u32(hbuf + 4, pi->hit_count);
                cc_draw_text(sh, 168, foot_y + 6, hbuf, COL_TEXT);
            }
        } else {
            char sbuf[40];
            int k = 0;
            if (!en) {
                const char *pre = "已启 ";
                for (int j = 0; pre[j]; ++j) sbuf[k++] = pre[j];
            } else {
                const char *pre = "On ";
                for (int j = 0; pre[j]; ++j) sbuf[k++] = pre[j];
            }
            cc_fmt_u32(sbuf + k, st->active_plugins_cnt);
            while (sbuf[k]) k++;
            sbuf[k++] = '/'; sbuf[k++] = '8';
            if (dbg) {
                sbuf[k++] = ' '; sbuf[k++] = 'H'; sbuf[k++] = 'K'; sbuf[k++] = ':';
                cc_fmt_u32(sbuf + k, st->active_hooks_cnt);
            } else {
                sbuf[k] = '\0';
            }
            cc_draw_text(sh, 18, foot_y + 6, sbuf, COL_GREEN);
        }

        char idx_s[24];
        cc_fmt_u32(idx_s, (uint32_t)st->cursor + 1u);
        int k = 0; while (idx_s[k]) k++;
        idx_s[k++] = '/';
        cc_fmt_u32(idx_s + k, total_rows);
        cc_draw_text(sh, fw - 96, foot_y + 6, idx_s, COL_MUTED);
    }

    cc_rect(sh, 0, foot_y + 36, fw, 36, COL_BG);
    cc_rect(sh, 0, foot_y + 36, fw, 1, COL_BORDER);
    if (st->visible == CC_VIS_HELP_POPUP) {
        cc_draw_text(sh, 18, foot_y + 42, en ? "DISP/SET/BACK/Tap:Close   Half-Shutter:Exit" : "DISP/SET/返回/触屏:关闭说明    半按快门:秒退拍摄", COL_CYAN);
    } else if (st->visible == CC_VIS_PICKER) {
        cc_draw_text(sh, 18, foot_y + 42, en ? "Dials/U-D:Scroll  SET/Tap:Select  BACK:Cancel" : "拨轮/上下:快速滚动  SET/点击:立即选用  返回:取消", accent);
    } else if (st->visible == CC_VIS_RESET_CONF || st->visible == CC_VIS_HSS_WARN || st->visible == CC_VIS_CLEANSD_CONF) {
        cc_draw_text(sh, 18, foot_y + 42, en ? "L/R:Select  SET:Run  BACK:Cancel  Shutter:Exit" : "左右:切按钮  SET:执行  返回:取消  半按快门:秒退", COL_AMBER);
    } else {
        cc_draw_text(sh, 10, foot_y + 42, en ? "Dials:Page  Up/Dn:Row  SET/L/R:Val  DISP:Help  Touch" : "前后拨盘:换页 后转轮/上下:选行 SET/左右:调值 DISP:说明 触屏滑动", COL_MUTED);
    }

    /* DISP Detailed Option Help Popup Overlay */
    if (st->visible == CC_VIS_HELP_POPUP) {
        cc_touch_begin(); /* Isolate modal touch targets from underlying main menu */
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

        if (en) {
            CcHelpEntry help_en;
            cc_get_item_help_en(st->page, st->cursor, &help_en);
            cc_draw_text(sh, mx + 20, my + 74,  help_en.line1, COL_TEXT);
            cc_draw_text(sh, mx + 20, my + 124, help_en.line2, COL_CYAN);
            cc_draw_text(sh, mx + 20, my + 174, help_en.line3, COL_AMBER);
        } else {
            cc_draw_text(sh, mx + 20, my + 74,  help.line1, COL_TEXT);
            cc_draw_text(sh, mx + 20, my + 124, help.line2, COL_CYAN);
            cc_draw_text(sh, mx + 20, my + 174, help.line3, COL_AMBER);
        }

        cc_rect(sh, mx + mw - 216, my + mh - 62, 196, 46, COL_CYAN);
        cc_draw_text(sh, mx + mw - 188, my + mh - 50, en ? "Close (DISP)" : "关闭(DISP)", COL_DARK_TXT);
        cc_add_touch(mx + mw - 216, my + mh - 62, 196, 46, 7u, 0u);
    }

    /* Native-Style Vertical Scrollable Quick-Picker Submenu (CC_VIS_PICKER) */
    if (st->visible == CC_VIS_PICKER && g_pick_cnt >= 4u) {
        cc_touch_begin(); /* Isolate picker touch targets & drag-scroll from underlying main menu */
        static const char *const k_cdnn_sub_zh[11] = {
            "原厂", "全主体", "人眼人脸", "猫狗动物", "飞鸟鸟眼",
            "交通通用", "汽车巴士", "摩托骑行", "飞机航空", "火车列车", "小目标"
        };
        static const char *const k_cdnn_sub_en[11] = {
            "Stock", "All", "Human/Eye", "Animals", "Birds",
            "Vehicles", "Cars", "Moto", "Aircraft", "Trains", "Small"
        };
        const char *const *k_cdnn_sub = en ? k_cdnn_sub_en : k_cdnn_sub_zh;
        const char *plbl = "";
        char tmp_val[36];
        int tmp_on = 0;
        cc_get_item_text(st, g_pick_page, g_pick_row, &plbl, tmp_val, &tmp_on);

        int32_t vis_n = (g_pick_cnt < 8u) ? (int32_t)g_pick_cnt : 8;
        int32_t prow_h = 46;
        int32_t mw = fw - 140;
        int32_t mh = 54 + vis_n * prow_h + 14;
        int32_t mx = (fw - mw) / 2;
        int32_t my = (fh - mh) / 2 - 6;

        cc_rect(sh, mx - 3, my - 3, mw + 6, mh + 6, accent);
        cc_rect(sh, mx, my, mw, mh, COL_BG);
        cc_rect(sh, mx, my, mw, 50, COL_SIDEBAR);
        cc_rect(sh, mx, my + 48, mw, 2, accent);
        cc_draw_text(sh, mx + 20, my + 12, plbl, accent);

        char cnt_s[20];
        cc_fmt_u32(cnt_s, (uint32_t)g_pick_cursor + 1u);
        int ck = 0; while (cnt_s[ck]) ck++;
        cnt_s[ck++] = '/';
        cc_fmt_u32(cnt_s + ck, (uint32_t)g_pick_cnt);
        cc_draw_text(sh, mx + mw - 180, my + 12, cnt_s, COL_MUTED);

        cc_rect(sh, mx + mw - 92, my + 8, 78, 34, COL_ROW_SEL);
        cc_draw_text(sh, mx + mw - 76, my + 12, en ? "Back" : "返回", COL_TEXT);
        cc_add_touch(mx + mw - 92, my, 92, 50, 7u, 0u);

        for (int32_t slot = 0; slot < vis_n; ++slot) {
            uint8_t idx = (uint8_t)(g_pick_scroll + (uint8_t)slot);
            if (idx >= g_pick_cnt) break;
            int is_cur = (idx == g_pick_cursor);
            int is_act = (idx == g_pick_orig);
            int32_t py = my + 56 + slot * prow_h;

            cc_rect(sh, mx + 12, py, mw - 38, prow_h - 4, is_cur ? COL_ROW_SEL : COL_CARD);
            if (is_cur) cc_rect(sh, mx + 12, py, 5, prow_h - 4, accent);
            cc_rect(sh, mx + 26, py + (prow_h - 4 - 10) / 2, 10, 10, is_act ? COL_GREEN : COL_BORDER);

            char idx_b[8];
            idx_b[0] = (char)('0' + ((idx + 1u) / 10u));
            idx_b[1] = (char)('0' + ((idx + 1u) % 10u));
            idx_b[2] = '.'; idx_b[3] = '\0';
            cc_draw_text(sh, mx + 44, py + 9, idx_b, is_cur ? accent : COL_MUTED);

            const char *dum = "";
            char opt_v[36];
            int opt_on = 0;
            /* Pure read-only preview via override_val: NEVER mutates live shared CcState during render! */
            cc_get_item_text_ex(st, g_pick_page, g_pick_row, (int)idx, &dum, opt_v, &opt_on);
            cc_draw_text(sh, mx + 92, py + 9, opt_v, is_cur ? COL_TEXT : (is_act ? COL_GREEN : COL_TEXT));

            if (g_pick_page == 1u && g_pick_row == 3u) {
                cc_draw_text(sh, mx + mw - 230, py + 9, k_cdnn_sub[idx], is_cur ? COL_CYAN : COL_MUTED);
            } else if (is_act) {
                cc_draw_text(sh, mx + mw - 120, py + 9, en ? "CUR" : "当前", COL_GREEN);
            }
            cc_add_touch(mx + 12, py, mw - 38, prow_h - 4, 19u, idx);
        }

        if (g_pick_cnt > 8u) {
            int32_t sx = mx + mw - 18, sy = my + 56, sh_h = vis_n * prow_h - 4;
            cc_rect(sh, sx, sy, 6, sh_h, COL_CARD);
            int32_t th = (sh_h * 8) / (int32_t)g_pick_cnt;
            if (th < 24) th = 24;
            int32_t max_sc = (int32_t)g_pick_cnt - 8;
            int32_t ty_p = sy + ((sh_h - th) * (int32_t)g_pick_scroll) / max_sc;
            cc_rect(sh, sx, ty_p, 6, th, accent);
            cc_add_touch(mx + mw - 26, sy, 26, sh_h / 2, 20u, 0u);
            cc_add_touch(mx + mw - 26, sy + sh_h / 2, 26, sh_h / 2, 21u, 0u);
        }
    }

    /* Overlay Modal Dialogs (incl. Safe CleanSD confirmation with DEFAULT focus on Cancel!) */
    if (st->visible == CC_VIS_RESET_CONF || st->visible == CC_VIS_HSS_WARN || st->visible == CC_VIS_CLEANSD_CONF) {
        cc_touch_begin(); /* Isolate confirmation modal buttons from underlying main menu */
        int32_t mw = 640, mh = 260;
        int32_t mx = (fw - mw) / 2, my = (fh - mh) / 2;
        cc_rect(sh, mx - 4, my - 4, mw + 8, mh + 8, COL_RED);
        cc_rect(sh, mx, my, mw, mh, COL_BG);
        if (st->visible == CC_VIS_HSS_WARN) {
            cc_draw_text(sh, mx + 28, my + 28, en ? "HSS Flash Safety Warning" : "高速同步 (HSS) 安全警告", COL_AMBER);
            cc_draw_text(sh, mx + 28, my + 80, en ? "Disable TTL optimization before HSS flash" : "使用高速同步闪光前必须关闭TTL优化", COL_TEXT);
            cc_draw_text(sh, mx + 28, my + 120, en ? "Otherwise overexposure may occur. SET=OK." : "否则可能导致过曝。按SET确认开启。", COL_MUTED);
        } else if (st->visible == CC_VIS_CLEANSD_CONF) {
            cc_draw_text(sh, mx + 28, my + 28, en ? "Confirm Safe SD Media Cleanup?" : "确认安全清理SD卡素材？", COL_RED);
            cc_draw_text(sh, mx + 28, my + 80, en ? "Cleans DCIM(+PRIV); keeps S5_MOD & LUT." : "仅清理DCIM(+PRIVATE)，保留S5_MOD与LUT", COL_TEXT);
            cc_draw_text(sh, mx + 28, my + 120, en ? "Skips locked files. Default=[Cancel]." : "跳过受保护只读文件，默认光标在[取消]！", COL_AMBER);
        } else {
            cc_draw_text(sh, mx + 28, my + 28, en ? "Restore All Stock Settings?" : "确认一键恢复原厂状态？", COL_RED);
            cc_draw_text(sh, mx + 28, my + 80, en ? "Atomically rolls back all plugins & hooks." : "将立即原子撤销全部插件与修改项", COL_TEXT);
            cc_draw_text(sh, mx + 28, my + 120, en ? "Will NOT delete SD photos or LUT files." : "不会删除SD卡照片或LUT文件。", COL_MUTED);
        }
        int conf_sel = (st->visible == CC_VIS_CLEANSD_CONF) ? (g_cleansd_confirm_btn == 1u)
                     : (st->visible == CC_VIS_RESET_CONF)   ? (g_reset_confirm_btn == 1u)
                                                            : (g_hss_confirm_btn == 1u);
        cc_rect(sh, mx + 60, my + 180, 200, 52, conf_sel ? accent : COL_ROW_SEL);
        cc_draw_text(sh, mx + 110, my + 194, en ? "OK (SET)" : "确认(SET)", conf_sel ? COL_DARK_TXT : COL_TEXT);
        cc_add_touch(mx + 60, my + 180, 200, 52, 6u, 0u);

        cc_rect(sh, mx + 380, my + 180, 200, 52, (!conf_sel) ? accent : COL_ROW_SEL);
        cc_draw_text(sh, mx + 430, my + 194, en ? "Cancel" : "取消(BACK)", (!conf_sel) ? COL_DARK_TXT : COL_TEXT);
        cc_add_touch(mx + 380, my + 180, 200, 52, 7u, 0u);
    }

    cc_flush_menu_fb(sw, sh, fw, fh);
    cc_touch_commit();
    g_use_strip_buf = 0u;
}

/* Compact Floating LUT Quick Bar (with Favorites Dual-Page & DISP Star!) */
static void cc_render_lut_bar(volatile CcState *st, int32_t sw, int32_t sh) {
    cc_touch_begin();
    int32_t fw = 960, fh = 640;
    cc_calc_viewport(sw, sh, &fw, &fh);
    g_use_strip_buf = 0u;

    uint8_t cur_slot = (st->lut_bar_cursor <= 16u) ? st->lut_bar_cursor : 0u;
    int is_fav = (cur_slot > 0u) && (((g_lut_fav_bits >> cur_slot) & 1u) != 0u);
    int fav_only = s5_ext_state()->lut_fav_only ? 1 : 0;
    CcRgba accent = cc_accent_color(st->theme);
    int32_t bw = fw - 64, bh = 112;
    int32_t bx = 32, by = fh - bh - 24;
    cc_rect(sh, bx - 2, by - 2, bw + 4, bh + 4, accent);
    cc_rect(sh, bx, by, bw, bh, COL_BG);
    int en = cc_is_en();
    cc_hud_badge(sh, bx + 16, by + 10, bw - 32, 32, COL_BG, accent,
                 en ? "LUT Bar (L/R:Pick  U/D:All/Fav  DISP:Star)" : "LUT快捷栏 (左右/拨盘切 · 上下:全/藏 · DISP:星标)", accent);

    cc_hud_badge(sh, bx + 18, by + 56, 56, 32, COL_PILL_BG, COL_PILL_BG, " <", COL_TEXT);
    cc_add_touch(bx + 18, by + 52, 56, 44, 3u, 0u);

    const char *cname = (cur_slot == 0u) ? (en ? "LUT Off (Stock)" : "关闭LUT (原厂色彩)")
                                         : (en ? k_builtin_lut_names_en[cur_slot] : k_builtin_lut_names[cur_slot]);
    CcRgba ccol = (cur_slot == 0u) ? COL_TEXT : (is_fav ? COL_AMBER : COL_GREEN);
    cc_hud_badge(sh, bx + 84, by + 56, 260, 32, COL_BG, is_fav ? COL_AMBER : COL_BG, cname, ccol);

    cc_hud_badge(sh, bx + 344, by + 56, 98, 32, is_fav ? COL_AMBER : COL_PILL_BG, COL_PILL_BG,
                 is_fav ? (en ? "Star*" : "已收藏") : (en ? "Star" : "收藏"), is_fav ? COL_DARK_TXT : COL_TEXT);
    cc_add_touch(bx + 344, by + 52, 98, 44, 13u, 0u);

    cc_hud_badge(sh, bx + 448, by + 56, 118, 32, fav_only ? COL_GREEN : COL_PILL_BG, COL_PILL_BG,
                 fav_only ? (en ? "Fav Only" : "仅收藏") : (en ? "All LUTs" : "全部LUT"), fav_only ? COL_DARK_TXT : COL_TEXT);
    cc_add_touch(bx + 448, by + 52, 118, 44, 14u, 0u);

    cc_hud_badge(sh, bx + bw - 256, by + 56, 56, 32, COL_PILL_BG, COL_PILL_BG, " >", COL_TEXT);
    cc_add_touch(bx + bw - 256, by + 52, 56, 44, 4u, 0u);

    cc_hud_badge(sh, bx + bw - 190, by + 56, 92, 32, accent, accent, en ? "Apply" : "确认", COL_DARK_TXT);
    cc_add_touch(bx + bw - 190, by + 52, 92, 44, 6u, 0u);

    cc_hud_badge(sh, bx + bw - 90, by + 56, 74, 32, COL_ROW_SEL, COL_ROW_SEL, en ? "Close" : "关闭", COL_TEXT);
    cc_add_touch(bx + bw - 90, by + 52, 74, 44, 5u, 0u);
    cc_touch_commit();
}

    /* Main eglSwapBuffers Overlay Entry @ 0x064C3CDA */
static void cc_egl_swap_overlay(uint32_t dpy, uint32_t surf) {
    volatile CcState *st = cc_get_state();
    st->frame_ticks++;
    if (st->toast_ticks > 0u) st->toast_ticks--;

    /* Never invoke OpenVG calls on GLES or null-context eglSwapBuffers! (Fixes "stuck/cannot enter" hang) */
    uintptr_t cur_vg_ctx = 0u;
    if (!cc_check_openvg_ctx(&cur_vg_ctx))
        return;

    /* If OpenVG context, display, or surface changed (EVF/LCD switch, Playback return, HDMI),
     * drop cached VGImage handles immediately so we NEVER pass stale handles -> VG_BAD_HANDLE_ERROR! */
    if (g_vg_bound_ctx != 0u &&
        (g_vg_bound_ctx != cur_vg_ctx || g_vg_bound_dpy != dpy || g_vg_bound_surf != surf)) {
        cc_release_vg_images(g_vg_bound_ctx == cur_vg_ctx ? 1 : 0);
    }
    g_vg_bound_ctx  = cur_vg_ctx;
    g_vg_bound_dpy  = dpy;
    g_vg_bound_surf = surf;

    /* Auto-close LUT Quick Bar if camera entered native menu or Playback. */
    if (st->visible == CC_VIS_LUT_BAR && !cc_is_clean_liveview()) {
        st->visible = CC_VIS_OFF;
        cc_lut_bar_preview(st->lut_slot);
    }
    /* Release OpenVG VRAM immediately when returning to LiveView / native Panasonic menu */
    if (st->visible == CC_VIS_OFF && (g_menu_img != 0u || g_strip_img != 0u)) {
        cc_release_vg_images(1);
    }

    int need_hud = (st->visible == CC_VIS_OFF) && cc_is_clean_liveview() &&
                   (st->live_photo_mode || st->burst_hplus_dial2 ||
                    st->af_cdnn_sd_en || st->af_touch_track_en ||
                    st->cinhud_mode || st->cinhud_aspect ||
                    st->hwmon_mode || st->synchro_scan_en || st->dofhud_mode);

    /* Scheme C: Skip eglQuerySurface completely on idle LiveView frames! */
    if (st->visible == CC_VIS_OFF && !need_hud)
        return;

    /* Non-reentrant guard for shared 64 KiB scratch buffer g_fb_strip */
    if (__sync_lock_test_and_set(&g_strip_busy, 1u) != 0u)
        return;

    int32_t sw = 960, sh = 640;
    cc_egl_query_fn p_query = (cc_egl_query_fn)(uintptr_t)CC_FN_EGL_QUERY_SURF;
    if (dpy && surf) {
        int32_t qw = 0, qh = 0;
        if (p_query(dpy, surf, CC_EGL_WIDTH, &qw) && qw >= 320 && qw <= 1920) sw = qw;
        if (p_query(dpy, surf, CC_EGL_HEIGHT, &qh) && qh >= 240 && qh <= 1200) sh = qh;
    }
    st->active_surf_w = (uint32_t)sw;
    st->active_surf_h = (uint32_t)sh;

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
        int32_t fw = 960, fh = 640;
        cc_calc_viewport(sw, sh, &fw, &fh);
        uint32_t dig = cc_ui_state_digest(st, fw, fh);
        if (g_menu_img != 0u && g_cached_ui_valid &&
            g_menu_img_w == fw && g_menu_img_h == fh &&
            dig == g_cached_state_digest) {
            /* ZERO-REBUILD IDLE FAST PATH: clear any surface margins + 1 GPU blit! */
            if (fw < sw || fh < sh) {
                g_use_strip_buf = 0u;
                if (fh < sh) cc_rect(sh, 0, fh, sw, sh - fh, COL_BG);
                if (fw < sw) cc_rect(sh, fw, 0, sw - fw, fh, COL_BG);
            }
            int32_t dst_vg_y = (sh > fh) ? (sh - fh) : 0;
            (void)cc_vg_get_error_safe();
            ((cc_vg_set_pixels_fn)(uintptr_t)CC_FN_VG_SET_PIXELS)(0, dst_vg_y, g_menu_img, 0, 0, fw, fh);
            if (cc_vg_get_error_safe() != 0u) {
                cc_release_vg_images(0);
                cc_render_menu(st, sw, sh);
                g_cached_state_digest = dig;
            } else {
                s5_ext_state()->ui_idle_skips++;
                s5_ext_state()->ui_dirty_strips = 0u;
            }
        } else {
            cc_render_menu(st, sw, sh);
            g_cached_state_digest = dig;
        }
    } else if (need_hud) {
        cc_render_live_hud(st, sw, sh);
    }

    p_seti(CC_VG_SCISSORING, saved_scis);
    p_seti(CC_VG_MASKING, saved_mask);
    p_seti(CC_VG_COLOR_XFORM, saved_xform);
    __sync_lock_release(&g_strip_busy);
}
