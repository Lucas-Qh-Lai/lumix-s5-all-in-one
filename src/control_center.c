// RULES-ACTIVE-GLOBAL
#include <stdint.h>
#include "cc_font_zh.h"

/* S5 Control Center (Luminol-style independent OpenVG OSD overlay)
 * - Chinese UI + SD card config (A:\S5_CC.CFG / B:\S5_CC.CFG)
 * - Up to 100 SD card .VLT / .CUBE LUTs from A:\LUT\ (or B:\LUT\)
 * - Full Live View ISP 3D-LUT hardware sync + Real-Time JPEG hook integration
 * - Thread-safe GUI redraw trigger + DMA-aligned static SD I/O + D-Cache maintenance
 * Linked at 0x07100000 in 03_program.bin tail cave (low-VA runtime domain).
 * Zero FPU/VFP instructions, zero heap allocation. */

#ifndef CC_STATE_ADDR
#define CC_STATE_ADDR       0x07108000u  /* 256 B CcState (32B aligned) */
#endif
#ifndef CC_LUT_LIST_ADDR
#define CC_LUT_LIST_ADDR    0x07108100u  /* 100 * 64 B = 6400 B CcLutEntry table */
#endif
#ifndef CC_IO_BUF_ADDR
#define CC_IO_BUF_ADDR      0x07109A00u  /* 2048 B DMA-safe 32B-aligned FS buffer */
#endif
#ifndef CC_SD_LUT_BUF_ADDR
#define CC_SD_LUT_BUF_ADDR  0x0710A200u  /* 2920 B 32B-aligned 0xBEEF 9^3 octant LUT */
#endif

#define CC_MAGIC            0x53354343u  /* "S5CC" */
#define CC_CFG_MAGIC        0x46433553u  /* "S5CF" */
#define CC_CFG_VERSION_V1   3u
#define CC_CFG_VERSION_V4   4u
#define CC_CFG_VERSION      5u
#define CC_MAX_SD_LUTS      100u

/* Live Panasonic DC-S5 V2.9 addresses (low-VA runtime domain) */
#define ADDR_PHOTO_STYLE    0x08CC1864u  /* 0x0A/0x0B=V-Log, 0x0C=HLG, 0x1E..0x27=My Photo Style 1..10 */
#define ADDR_LUT_SLOT_U8    0x08CC576Au  /* 0=Vlog_709/OFF, 1..4=LUT1..4 */
#define ADDR_LCD_VA_EN_U8   0x08CC576Bu  /* LCD V-Log View Assist enable (read by 0x066AE6EC) */
#define ADDR_HDMI_VA_EN_U8  0x08CC576Cu  /* HDMI V-Log View Assist enable (read by 0x066AE6EC) */
#define ADDR_LCD_VA_TYPE    0x08BDC310u  /* Monitor View Assist type (0=OFF, 1=LUT) */
#define ADDR_HDMI_VA_TYPE   0x08BDC314u  /* HDMI View Assist type (0=OFF, 1=LUT) */
#define ADDR_LUT_SLOT_U32   0x08BDC330u  /* Mirror slot index */
#define ADDR_LUT_SLOT_PTRS  0x08A9D47Cu  /* uint32_t[8] slot buffer pointers */
#define ADDR_LUT_FORCE_DIRTY 0x08A9D471u /* uint8_t[2] ISP LUT force-reload flags (LCD/HDMI) */
#define ADDR_LCD_LUT_DIRTY  0x08AA0CB6u  /* LCD LUT cache dirty flag */
#define ADDR_HDMI_LUT_DIRTY 0x08AA0CB9u  /* HDMI LUT cache dirty flag */
#define ADDR_OCTANT_MAP     0x06E39EB4u  /* 729 * {uint16_t tnum, uint16_t idx} */
#define ADDR_BEEP_ID1_CNT   0x06E35134u  /* Focus Beep sample count */

/* Original firmware functions (Thumb bit |1) */
#define FN_KEY_DISPATCH     0x06643681u
#define FN_COMMIT_UI        0x0683291Du  /* Thread-safe GUI redraw trigger */
#define FN_LV_LUT_APPLY     0x066AE6BDu  /* void lv_lut_apply(slot, lcd_en, hdmi_en) */
#define FN_EGL_QUERY_SURF   0x064C2181u
#define FN_VG_SETI          0x065D93D7u
#define FN_VG_GETI          0x065D9451u
#define FN_VG_SETFV         0x065D93F3u
#define FN_VG_CLEAR         0x065D9B0Du

/* Native Panasonic S5 V2.9 SD-card File System APIs (Thumb bit |1) */
#define FN_FS_PARSE_PATH    0x06426DA7u
#define FN_FS_OPEN          0x067DC0D5u
#define FN_FS_SEEK          0x067ADAC9u
#define FN_FS_READ          0x06432F01u
#define FN_FS_WRITE         0x067302D5u
#define FN_FS_CLOSE         0x067DA161u

#define FS_ERR_EXIST        0xA405u
#define FS_MODE_READ        0x0001u
#define FS_MODE_CREATE      0x0800u
#define FS_MODE_TRUNC       0x0200u

#define EGL_HEIGHT          0x3056u
#define EGL_WIDTH           0x3057u
#define VG_MASKING          0x1130u      /* Must disable across overlay draw */
#define VG_SCISSORING       0x1131u      /* Verified against 0x064DD4F0 (0x1121+0x10) */
#define VG_COLOR_TRANSFORM  0x1170u      /* Must disable across overlay draw */
#define VG_CLEAR_COLOR      0x1121u

/* Software-key indices, NOT native GUI key codes. */
#define KEY_UP              3u
#define KEY_DOWN            4u
#define KEY_LEFT            5u
#define KEY_RIGHT           6u
#define KEY_CENTER          7u
#define KEY_PLAY            8u
#define KEY_Q_MENU          15u
#define KEY_SET             58u

#define CC_PAGE_ITEMS       7u
#define CC_PAGE_COUNT       7u
#define CC_ITEM_COUNT       49u

static const uint8_t CC_PAGE_COUNTS[CC_PAGE_COUNT] = { 7u, 5u, 7u, 7u, 6u, 6u, 4u };

static uint8_t cc_cursor_next(uint8_t cur) {
    uint32_t pg = (uint32_t)(cur / CC_PAGE_ITEMS) % CC_PAGE_COUNT;
    uint32_t row = (uint32_t)(cur % CC_PAGE_ITEMS);
    if (row + 1u < CC_PAGE_COUNTS[pg])
        return (uint8_t)(pg * CC_PAGE_ITEMS + row + 1u);
    uint32_t nxt = (pg + 1u) % CC_PAGE_COUNT;
    return (uint8_t)(nxt * CC_PAGE_ITEMS);
}

static uint8_t cc_cursor_prev(uint8_t cur) {
    uint32_t pg = (uint32_t)(cur / CC_PAGE_ITEMS) % CC_PAGE_COUNT;
    uint32_t row = (uint32_t)(cur % CC_PAGE_ITEMS);
    if (row > 0u)
        return (uint8_t)(pg * CC_PAGE_ITEMS + row - 1u);
    uint32_t prv = (pg == 0u) ? (CC_PAGE_COUNT - 1u) : (pg - 1u);
    return (uint8_t)(prv * CC_PAGE_ITEMS + CC_PAGE_COUNTS[prv] - 1u);
}

/* UI visibility modes */
#define CC_VIS_OFF          0u
#define CC_VIS_PANEL        1u  /* Full-screen Control Center (Setup -> 控制中心) */
#define CC_VIS_LUT_BAR      2u  /* S5II-style compact bottom Live LUT selector bar */

/* LUT Fn shortcut modes (bound to native Fn -> LUT Select @ 0x0686A074) */
#define LUT_HK_STOCK        0u  /* 关闭 (原厂) */
#define LUT_HK_BAR          1u  /* Fn: 实时选LUT (default: S5II-style bottom HUD bar) */
#define LUT_HK_PANEL        2u  /* Fn: 打开面板 (full Control Center) */

#define SD_STAT_NONE        0u  /* [无SD卡] */
#define SD_STAT_LOADED      1u  /* [SD卡已加载] */
#define SD_STAT_SAVED       2u  /* [SD卡已保存] */
#define SD_STAT_DIRTY       3u  /* [未保存] */
#define SD_STAT_SAVE_FAILED 4u  /* [保存失败] */

typedef struct {
    uint32_t magic;            /* +0  */
    uint8_t  visible;          /* +4  */
    uint8_t  cursor;           /* +5  */
    uint8_t  lut_all_styles;   /* +6  (read by hook.c) */
    uint8_t  beep_muted;       /* +7  */
    uint8_t  theme;            /* +8  */
    uint8_t  sd_lut_drive;     /* +9  0='A', 1='B' */
    uint8_t  sd_status;        /* +10 */
    uint8_t  sd_loaded_once;   /* +11 */
    uint8_t  sd_lut_active;    /* +12 (read by hook.c: 0=OFF/builtin, 1..100=SD LUT) */
    uint8_t  sd_lut_count;     /* +13 (0..100 discovered on SD) */
    uint8_t  sd_lut_err;       /* +14 */
    uint8_t  sd_scanned;       /* +15 */
    uint32_t saved_beep_cnt;   /* +16 */
    uint32_t saved_slot1_ptr;  /* +20 */
    uint32_t open_count;       /* +24 */
    char     active_label[20]; /* +28 */
    uint8_t  lut_hotkey;       /* +48: 0=原厂, 1=Fn实时选LUT, 2=Fn打开面板 */
    uint8_t  boot_checked;     /* +49: 1 once S5_CC.CFG auto-load probed after boot */
    uint8_t  page;             /* +50: 0..1 */
    uint8_t  video_unlock;     /* +51: 0=stock, 1=4-mode top-of-menu + unlimited + Live HDMI */
    uint8_t  playback_lut_fix; /* +52: 0=stock, 1=disable playback double-LUT (0x866AE770) */
    uint8_t  cinema_mode;      /* +53: 0=stock, 1=12-halfword zero V-Log NR & sharpening */
    uint8_t  sound_mode;       /* +54: 0=stock, 1=mute beep, 2=custom SD sounds */
    uint8_t  ttl_mode;         /* +55: 0=stock, 1=adaptive v4.5, 2=safe-single, 3=stock-opt */
    uint8_t  flash120_mode;    /* +56: 0=stock60, 1=EVF120, 2=DFD120 */
    uint8_t  ttl_compat;       /* +57: 0=bounce report, 1=legacy no-bounce compat */
    uint8_t  fn2_preview;      /* +58: 0=off, 1=Fn2 ambient preview */
    uint8_t  menu_bg;          /* +59: 0=off, 1=MBG3 custom menu background */
    uint8_t  menu_bg_err;      /* +60: 0=ok, 1=missing/invalid MENU_BG.BIN, 2=guard fail */
    uint8_t  mod_err_flags;    /* +61: bitmask of module guard failures */
    uint8_t  snd_count;        /* +62: loaded custom WAV count */
    uint8_t  pad_tail2;        /* +63 */
    /* V2 extended fields (+64..+127, keeps +0..+63 100% V1 ABI-compatible) */
    uint8_t  video_unlock_v2;  /* +64: 0=stock, 1=stable4, 2=full_cinema */
    uint8_t  cinemascope_mode; /* +65: 0=off, 1=24/25p, 2=+48/50/60p */
    uint8_t  alli_enable;      /* +66: 0=off, 1=ALL-I 13 NTSC */
    uint8_t  sq_10bit_enable;  /* +67: 0=off, 1=0x0026 S&Q */
    uint8_t  hevc_bitrate;     /* +68: 0=200M, 1=250M, 2=265M */
    uint8_t  hhrs_enable;      /* +69: 0=off, 1=0x501 8-frame handheld */
    uint8_t  lvcnd_stops;      /* +70: 0=off, 1=ND2, 2=ND4, 3=ND8, 4=ND16 */
    uint8_t  timelaps_ae;      /* +71: 0=off, 1=30s AE priority */
    uint8_t  dualiso_mode;     /* +72: 0=auto, 1=LCG, 2=HCG */
    uint8_t  cn_lang_mode;     /* +73: 0=stock, 1=简体, 2=繁體, 3=日本語, 4=EN */
    uint8_t  af_boost_enable;  /* +74: 0=off, 1=experimental */
    uint8_t  lidareye_enable;  /* +75: 0=off, 1=experimental */
    uint8_t  lut_strength_idx; /* +76: 0=100%, 1=75%, 2=50%, 3=25%, 4=0% (read by hook.c) */
    uint8_t  qmenu_lut_hijack; /* +77: 0=off, 1=Q.Menu filter hijack */
    uint8_t  fmtfac_mode;      /* +78: 0=off, 1=HSP->HIF, 2=S5->S5M2, 3=Live3s */
    uint8_t  film_deco_mode;   /* +79: 0=off, 1=Spektr[Beta], 2=PhotoFrame (read by hook.c) */
    uint8_t  mburst_enable;    /* +80: 0=off, 1=MBURST v1.4 */
    uint8_t  wfm_mode;         /* +81: 0=off, 1=WFM, 2=VSC */
    uint8_t  wfm_pos_sz;       /* +82: 0=BR-M, 1=BL-M, 2=TR-M, 3=TL-M, 4=BR-L */
    uint8_t  cinhud_mode;      /* +83: 0=off, 1=rec+guides, 2=topNTC, 3=botNTC */
    uint8_t  cinhud_aspect;    /* +84: 0=none, 1=2.39, 2=9:16, 3=dual, 4=16:9, 5=4:5 */
    uint8_t  shutoff_enable;   /* +85: 0=off, 1=safe power-off curtain */
    uint8_t  sd_fix_mode;      /* +86: 0=off, 1=400mA, 2=600mA, 3=800mA */
    uint8_t  wifi_uhs2_keep;   /* +87: 0=off, 1=experimental */
    uint8_t  hires_ch1_lock;   /* +88: 0=off, 1=on */
    uint8_t  lut_style_bind;   /* +89: 0=follow all_styles, 1=VLog/HLG only, 2=per-style */
    uint8_t  style_lut_map[8]; /* +90..+97 */
    uint8_t  toast_code;       /* +98: 0=none, 1=spktr_vs_lut, 2=reset_all */
    uint8_t  v2_err_flags;     /* +99 */
    uint16_t active_hooks_cnt; /* +100 */
    uint8_t  wfm_opacity_idx;  /* +102: 0=75%, 1=100%, 2=50% */
    uint8_t  v2_pad_b;         /* +103 */
    uint16_t v2_reserved[12];  /* +104..+127 */
} CcState;

_Static_assert(sizeof(CcState) == 128u, "CcState must be 128 bytes");

typedef struct {
    char fname[44];            /* up to 43 chars e.g. "Kodak_2383_Rec709_v2.cube" */
    char label[20];            /* display name up to 19 chars */
} CcLutEntry;                  /* 64 B */

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint8_t  lut_slot;         /* 0..4 builtin */
    uint8_t  sd_lut_active;    /* 0..100 SD LUT */
    uint8_t  lut_all_styles;
    uint8_t  beep_muted;
    uint8_t  theme;
    uint8_t  lut_hotkey;
    uint8_t  video_unlock;     /* v4+ */
    uint8_t  playback_lut_fix; /* v4+ */
    char     sd_fname[44];     /* saved SD LUT filename */
    uint8_t  cinema_mode;      /* v4+ */
    uint8_t  sound_mode;
    uint8_t  ttl_mode;
    uint8_t  flash120_mode;
    uint8_t  ttl_compat;
    uint8_t  fn2_preview;
    uint8_t  menu_bg;
    uint8_t  v4_pad;
    uint32_t reserved[2];
    uint32_t checksum;
} CcDiskCfgV4;                 /* 80 B (compatible with v3/v4 migration) */

_Static_assert(sizeof(CcDiskCfgV4) == 80u, "CcDiskCfgV4 must stay 80 bytes");

typedef struct {
    uint32_t magic;
    uint32_t version;          /* 5 */
    uint8_t  lut_slot;
    uint8_t  sd_lut_active;
    uint8_t  lut_all_styles;
    uint8_t  beep_muted;
    uint8_t  theme;
    uint8_t  lut_hotkey;
    uint8_t  video_unlock;
    uint8_t  playback_lut_fix;
    char     sd_fname[44];
    uint8_t  cinema_mode;
    uint8_t  sound_mode;
    uint8_t  ttl_mode;
    uint8_t  flash120_mode;
    uint8_t  ttl_compat;
    uint8_t  fn2_preview;
    uint8_t  menu_bg;
    uint8_t  video_unlock_v2;
    uint8_t  cinemascope_mode;
    uint8_t  alli_enable;
    uint8_t  sq_10bit_enable;
    uint8_t  hevc_bitrate;
    uint8_t  hhrs_enable;
    uint8_t  lvcnd_stops;
    uint8_t  timelaps_ae;
    uint8_t  dualiso_mode;
    uint8_t  cn_lang_mode;
    uint8_t  af_boost_enable;
    uint8_t  lidareye_enable;
    uint8_t  lut_strength_idx;
    uint8_t  qmenu_lut_hijack;
    uint8_t  fmtfac_mode;
    uint8_t  film_deco_mode;
    uint8_t  mburst_enable;
    uint8_t  wfm_mode;
    uint8_t  wfm_pos_sz;
    uint8_t  cinhud_mode;
    uint8_t  cinhud_aspect;
    uint8_t  shutoff_enable;
    uint8_t  sd_fix_mode;
    uint8_t  wifi_uhs2_keep;
    uint8_t  hires_ch1_lock;
    uint8_t  lut_style_bind;
    uint8_t  style_lut_map[8];
    uint8_t  wfm_opacity_idx;  /* +101: 0=75%(stock), 1=100%, 2=50% */
    uint8_t  v5_pad[21];
    uint32_t checksum;
} CcDiskCfg;                   /* 128 B (v5) */

_Static_assert(sizeof(CcDiskCfg) == 128u, "CcDiskCfg v5 must be 128 bytes");

typedef void (*key_dispatch_fn)(uint32_t *ev);
typedef void (*commit_ui_fn)(void);
typedef void (*lv_lut_apply_fn)(uint32_t slot, uint32_t lcd_en, uint32_t hdmi_en);
typedef uint32_t (*egl_query_fn)(uint32_t dpy, uint32_t surf, uint32_t attr, int32_t *val);
typedef void (*vg_seti_fn)(uint32_t param, int32_t val);
typedef int32_t (*vg_geti_fn)(uint32_t param);
typedef void (*vg_setfv_fn)(uint32_t param, int32_t count, const uint32_t *vals);
typedef void (*vg_clear_fn)(int32_t x, int32_t y, int32_t w, int32_t h);

typedef uint32_t (*fs_parse_fn)(const char *path, uint32_t *out_drv, const char **out_rel, uint16_t *out_flag);
typedef uint32_t (*fs_open_fn)(uint32_t drv, uint32_t *out_fd, const char *rel, uint32_t mode);
typedef uint32_t (*fs_seek_fn)(uint32_t fd, uint32_t offset, uint32_t whence);
typedef uint32_t (*fs_read_fn)(uint32_t fd, void *buf, uint32_t flags, uint32_t len, uint32_t z, uint32_t *out_stat);
typedef uint32_t (*fs_write_fn)(uint32_t fd, const void *buf, uint32_t flags, uint32_t len, uint32_t z, uint32_t *out_stat);
typedef uint32_t (*fs_close_fn)(uint32_t fd, uint32_t flags);

static const uint32_t COL_BG[4]        = { 0x00000000u, 0x00000000u, 0x00000000u, 0x3f800000u }; /* #000000 pure black */
static const uint32_t COL_HEADER[4]    = { 0x3d20a0a1u, 0x3d20a0a1u, 0x3d40c0c1u, 0x3f800000u }; /* #0A0A0C top/bottom bar */
static const uint32_t COL_RAIL[4]      = { 0x3d40c0c1u, 0x3d40c0c1u, 0x3d60e0e1u, 0x3f800000u }; /* #0C0C0E left rail */
static const uint32_t COL_ROW_EVEN[4]  = { 0x3d008081u, 0x3d008081u, 0x3d008081u, 0x3f800000u }; /* #080808 zebra even */
static const uint32_t COL_ROW_ALT[4]   = { 0x3d888889u, 0x3d888889u, 0x3d888889u, 0x3f800000u }; /* #111111 zebra odd */
static const uint32_t COL_ROW_SEL[4]   = { 0x3f800000u, 0x3f33b3b4u, 0x3db0b0b1u, 0x3f800000u }; /* #FFB316 Lumix amber */
static const uint32_t COL_BORDER[4]    = { 0x3e70f0f1u, 0x3e70f0f1u, 0x3e70f0f1u, 0x3f800000u }; /* #3C3C3C thin frame */
static const uint32_t COL_SCROLL_TR[4] = { 0x3e109091u, 0x3e109091u, 0x3e109091u, 0x3f800000u }; /* #242424 track */
static const uint32_t COL_WHITE[4]     = { 0x3f5cdcddu, 0x3f5cdcddu, 0x3f5cdcddu, 0x3f800000u }; /* #DCDCDC Lumix text */
static const uint32_t COL_MUTED[4]     = { 0x3f0c8c8du, 0x3f0c8c8du, 0x3f0c8c8du, 0x3f800000u }; /* #8C8C8C muted */
static const uint32_t COL_DARK_TXT[4]  = { 0x3d008081u, 0x3d008081u, 0x3d008081u, 0x3f800000u }; /* #080808 dark text */
static const uint32_t COL_PILL_OFF[4]  = { 0x3df0f0f1u, 0x3df0f0f1u, 0x3e008081u, 0x3f800000u }; /* #1E1E20 dark pill */
static const uint32_t COL_GREEN[4]     = { 0x3e50d0d1u, 0x3f47c7c8u, 0x3eb2b2b3u, 0x3f800000u }; /* #34C759 active */
static const uint32_t COL_AMBER[4]     = { 0x3f800000u, 0x3f33b3b4u, 0x3db0b0b1u, 0x3f800000u }; /* #FFB316 amber */
static const uint32_t COL_RED[4]       = { 0x3f800000u, 0x3e6cecedu, 0x3e40c0c1u, 0x3f800000u }; /* #FF3B30 red */
static const uint32_t COL_SCRIM[4]     = { 0x00000000u, 0x00000000u, 0x00000000u, 0x3f4ccccdu }; /* 80% black modal */

static const uint32_t COL_ACCENT[3][4] = {
    { 0x3f800000u, 0x3f33b3b4u, 0x3db0b0b1u, 0x3f800000u }, /* 原厂琥珀 #FFB316 */
    { 0x00000000u, 0x3edcdcddu, 0x3f800000u, 0x3f800000u }, /* 机内青蓝 #006EFF */
    { 0x3e50d0d1u, 0x3f47c7c8u, 0x3eb2b2b3u, 0x3f800000u }, /* 幽谷翠绿 #34C759 */
};

static const uint16_t OCTANT_BASES[8] = { 0u, 125u, 225u, 325u, 405u, 505u, 585u, 665u };
static const char *const SD_CFG_PATHS[2] = { "A:\\S5_CC.CFG", "B:\\S5_CC.CFG" };
static const char *const SD_LIST_PATHS[2] = { "A:\\LUT\\LIST.TXT", "B:\\LUT\\LIST.TXT" };

/* D-Cache maintenance (32B line stride) for ISP DMA, SDMMC DMA, and high-VA hook.c coherency. */
static void cc_dcache_range(uint32_t addr, uint32_t bytes, int clean_only) {
    uint32_t p = addr & ~31u;
    uint32_t end = (addr + bytes + 31u) & ~31u;
    __asm__ volatile("dsb sy" ::: "memory");
    if (clean_only) {
        for (; p < end; p += 32u)
            __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(p) : "memory");
    } else {
        for (; p < end; p += 32u)
            __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(p) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

static inline char cc_toupper(char c) {
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

static int cc_starts_ci(const char *s, const char *kw) {
    while (*kw) {
        if (cc_toupper(*s++) != *kw++)
            return 0;
    }
    return 1;
}

static const char *cc_skip_bom_ws(const char *p) {
    const uint8_t *u = (const uint8_t *)p;
    if (u[0] == 0xEFu && u[1] == 0xBBu && u[2] == 0xBFu)
        p += 3;
    while (*p == ' ' || *p == '\t')
        ++p;
    return p;
}

static void cc_strcpy_n(char *dst, const char *src, uint32_t max_len) {
    uint32_t i = 0;
    while (i + 1u < max_len && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

static int cc_streq_ci(const char *a, const char *b) {
    while (*a && *b) {
        if (cc_toupper(*a) != cc_toupper(*b))
            return 0;
        ++a;
        ++b;
    }
    return *a == *b;
}

static void cc_strip_ext(char *dst, const char *fname, uint32_t max_len) {
    uint32_t len = 0, dot = 0;
    while (fname[len]) {
        if (fname[len] == '.')
            dot = len;
        ++len;
    }
    uint32_t cut = (dot > 0u) ? dot : len;
    if (cut + 1u > max_len)
        cut = max_len - 1u;
    for (uint32_t i = 0; i < cut; ++i)
        dst[i] = fname[i];
    dst[cut] = '\0';
}

static void cc_build_lut_path(char *out, uint8_t drv_idx, const char *fname) {
    out[0] = (drv_idx == 0u) ? 'A' : 'B';
    out[1] = ':';
    out[2] = '\\';
    out[3] = 'L';
    out[4] = 'U';
    out[5] = 'T';
    out[6] = '\\';
    cc_strcpy_n(out + 7, fname, 48u);
}

static void cc_fmt_num3(char *dst, uint32_t n) {
    dst[0] = (char)('0' + (n / 100u) % 10u);
    dst[1] = (char)('0' + (n / 10u) % 10u);
    dst[2] = (char)('0' + (n % 10u));
}

static void cc_fmt_uint(char *dst, uint32_t n) {
    char tmp[12];
    uint32_t k = 0;
    if (n == 0u) {
        dst[0] = '0';
        dst[1] = '\0';
        return;
    }
    while (n > 0u && k < 10u) {
        tmp[k++] = (char)('0' + (n % 10u));
        n /= 10u;
    }
    for (uint32_t i = 0; i < k; ++i)
        dst[i] = tmp[k - 1u - i];
    dst[k] = '\0';
}

static int cc_has_ext_ci(const char *fname, const char *ext) {
    uint32_t fl = 0u, el = 0u;
    while (fname[fl]) ++fl;
    while (ext[el]) ++el;
    return (fl >= el) ? cc_streq_ci(fname + fl - el, ext) : 0;
}

static inline volatile CcState *cc_get_state(void) {
    volatile CcState *st = (volatile CcState *)(uintptr_t)CC_STATE_ADDR;
    if (st->magic != CC_MAGIC) {
        st->visible = 0u;
        st->cursor = 0u;
        st->lut_all_styles = 0u;
        st->beep_muted = 0u;
        st->theme = 0u;
        st->sd_lut_drive = 0u;
        st->sd_status = SD_STAT_NONE;
        st->sd_loaded_once = 0u;
        st->sd_lut_active = 0u;
        st->sd_lut_count = 0u;
        st->sd_lut_err = 0u;
        st->sd_scanned = 0u;
        st->saved_beep_cnt = *(const volatile uint32_t *)(uintptr_t)ADDR_BEEP_ID1_CNT;
        st->saved_slot1_ptr = ((const volatile uint32_t *)(uintptr_t)ADDR_LUT_SLOT_PTRS)[1];
        st->open_count = 0u;
        st->active_label[0] = '\0';
        st->lut_hotkey = LUT_HK_BAR;
        st->boot_checked = 0u;
        st->page = 0u;
        st->video_unlock = 1u;
        st->playback_lut_fix = 1u;
        st->cinema_mode = 0u;
        st->sound_mode = 0u;
        st->ttl_mode = 0u;
        st->flash120_mode = 0u;
        st->ttl_compat = 0u;
        st->fn2_preview = 0u;
        st->menu_bg = 0u;
        st->menu_bg_err = 0u;
        st->mod_err_flags = 0u;
        st->snd_count = 0u;
        st->pad_tail2 = 0u;
        /* V2 defaults */
        st->video_unlock_v2  = 1u;
        st->cinemascope_mode = 0u;
        st->alli_enable      = 0u;
        st->sq_10bit_enable  = 0u;
        st->hevc_bitrate     = 0u;
        st->hhrs_enable      = 0u;
        st->lvcnd_stops      = 0u;
        st->timelaps_ae      = 0u;
        st->dualiso_mode     = 0u;
        st->cn_lang_mode     = 0u;
        st->af_boost_enable  = 0u;
        st->lidareye_enable  = 0u;
        st->lut_strength_idx = 0u; /* 100% */
        st->qmenu_lut_hijack = 0u;
        st->fmtfac_mode      = 0u;
        st->film_deco_mode   = 0u;
        st->mburst_enable    = 0u;
        st->wfm_mode         = 0u;
        st->wfm_pos_sz       = 0u;
        st->cinhud_mode      = 0u;
        st->cinhud_aspect    = 0u;
        st->shutoff_enable   = 0u;
        st->sd_fix_mode      = 0u;
        st->wifi_uhs2_keep   = 0u;
        st->hires_ch1_lock   = 1u;
        st->lut_style_bind   = 0u;
        for (uint32_t i = 0u; i < 8u; ++i) st->style_lut_map[i] = 0u;
        st->toast_code       = 0u;
        st->v2_err_flags     = 0u;
        st->active_hooks_cnt = 0u;
        st->wfm_opacity_idx  = 0u;
        st->v2_pad_b         = 0u;
        for (uint32_t i = 0u; i < 12u; ++i) st->v2_reserved[i] = 0u;
        __asm__ volatile("dmb sy" ::: "memory");
        st->magic = CC_MAGIC;
        cc_dcache_range(CC_STATE_ADDR, sizeof(CcState), 1);
    }
    return st;
}

#ifdef S5_MOD_BUILD
extern int mod_video_set(int enable);
extern int mod_video_apply_cfg(int mode, int scope, int alli, int sq10, int bitrate, int hdmi_mode);
extern int mod_playback_lut_fix_set(int enable);
extern int mod_cinema_set(int enable);
extern int mod_ttl_set(uint8_t mode, uint8_t compat_no_bounce);
extern int mod_flash120_set(uint8_t mode);
extern int mod_mburst_set(int enable);
extern int mod_fn2_preview_set(int enable);
extern int mod_menu_bg_set(int enable, uint32_t io_buf_addr);
extern uint8_t mod_sounds_apply(int enable, uint32_t io_buf_addr);
extern int mod_hhrs_set(int enable);
extern int mod_lvcnd_set(int stops);
extern int mod_timelaps_set(int enable);
extern int mod_dualiso_set(int mode);
extern int mod_cn_lang_set(int mode);
extern int mod_af_boost_set(int enable);
extern int mod_lidareye_set(int enable);
extern int mod_fmtfac_set(int mode);
extern int mod_film_deco_set(int mode);
extern int mod_hires_ch1_lock_set(int enable);
extern int mod_wfm_set(int mode, int pos_sz);
extern void mod_wfm_set_opacity(uint8_t pct);
extern int mod_shutoff_set(int enable);
extern int mod_sd_fix_set(int speed_mode, int wifi_uhs2_keep);
extern uint16_t mod_sd_get_current_ma(void);
extern uint8_t  mod_sd_get_diag_flags(void);
#else
static int mod_video_set(int e) { (void)e; return 1; }
static int mod_video_apply_cfg(int a,int b,int c,int d,int e,int f){(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;return 1;}
static int mod_playback_lut_fix_set(int e) { (void)e; return 1; }
static int mod_cinema_set(int e) { (void)e; return 1; }
static int mod_ttl_set(uint8_t m, uint8_t c) { (void)m; (void)c; return 1; }
static int mod_flash120_set(uint8_t m) { (void)m; return 1; }
static int mod_mburst_set(int e) { (void)e; return 1; }
static int mod_fn2_preview_set(int e) { (void)e; return 1; }
static int mod_menu_bg_set(int e, uint32_t io) { (void)e; (void)io; return 1; }
static uint8_t mod_sounds_apply(int e, uint32_t io) { (void)e; (void)io; return 0u; }
static int mod_hhrs_set(int e) { (void)e; return 1; }
static int mod_lvcnd_set(int s) { (void)s; return 1; }
static int mod_timelaps_set(int e) { (void)e; return 1; }
static int mod_dualiso_set(int m) { (void)m; return 1; }
static int mod_cn_lang_set(int m) { (void)m; return 1; }
static int mod_af_boost_set(int e) { (void)e; return 1; }
static int mod_lidareye_set(int e) { (void)e; return 1; }
static int mod_fmtfac_set(int m) { (void)m; return 1; }
static int mod_film_deco_set(int m) { (void)m; return 1; }
static int mod_hires_ch1_lock_set(int e) { (void)e; return 1; }
static int mod_wfm_set(int m, int p) { (void)m; (void)p; return 1; }
static void mod_wfm_set_opacity(uint8_t p) { (void)p; }
static int mod_shutoff_set(int e) { (void)e; return 1; }
static int mod_sd_fix_set(int s, int w) { (void)s; (void)w; return 1; }
static uint16_t mod_sd_get_current_ma(void) { return 200u; }
static uint8_t  mod_sd_get_diag_flags(void) { return 0u; }
static inline uint32_t mod_hook_rollback_all(void) { return 0u; }
static inline uint32_t mod_hook_active_count(void) { return 0u; }
static inline uint32_t mod_heap_used_bytes(void) { return 0u; }
static inline uint32_t mod_heap_total_bytes(void) { return 32768u; }
static void mod_cinhud_sample(uint8_t *r, uint16_t *mv, int16_t *mc, int16_t *bc, uint32_t *rs) {
    *r=0u; *mv=7800u; *mc=350; *bc=330; *rs=0u;
}
#endif

static int cc_is_builtin_populated(volatile CcState *st, uint32_t slot) {
    if (slot < 1u || slot > 4u)
        return 0;
    const volatile uint32_t *slot_ptrs = (const volatile uint32_t *)(uintptr_t)ADDR_LUT_SLOT_PTRS;
    uint32_t ptr = slot_ptrs[slot];
    if (slot == 1u && ptr == CC_SD_LUT_BUF_ADDR)
        ptr = st->saved_slot1_ptr;
    if (ptr < 0x06000000u || ptr >= 0xC0000000u || (ptr & 3u))
        return 0;
    const volatile uint16_t *hdr = (const volatile uint16_t *)(uintptr_t)ptr;
    return (hdr[0] == 0xBEEFu && hdr[1] == 1u) ? 1 : 0;
}

static uint32_t cc_get_builtin_slot(void) {
    uint8_t va_en = *(const volatile uint8_t *)(uintptr_t)ADDR_LCD_VA_EN_U8;
    uint32_t s = *(const volatile uint8_t *)(uintptr_t)ADDR_LUT_SLOT_U8;
    if (s == 0u || s > 4u)
        return 0u;
    const volatile uint32_t *slot_ptrs = (const volatile uint32_t *)(uintptr_t)ADDR_LUT_SLOT_PTRS;
    uint32_t ptr = slot_ptrs[s];
    if (ptr < 0x06000000u || ptr >= 0xC0000000u || (ptr & 3u))
        return 0u;
    const volatile uint16_t *hdr = (const volatile uint16_t *)(uintptr_t)ptr;
    if (hdr[0] != 0xBEEFu || hdr[1] != 1u)
        return 0u;
    (void)va_en;
    return s;
}

/* Hooked at 0x066AE7C4 (replaces BL 0x066A07F4) so Live View 3D-LUT stays active in
 * V-Log (0x0A/0x0B), My Photo Style 1..10 (0x1E..0x27), and All Styles when enabled! */
int cc_lv_style_gate(uint32_t style) {
    if (style == 0x0Au || style == 0x0Bu)
        return 1;
    const volatile CcState *st = (const volatile CcState *)(uintptr_t)CC_STATE_ADDR;
    if (st->magic != CC_MAGIC)
        return 0;
    if (st->lut_all_styles)
        return 1;
    if ((st->sd_lut_active != 0u || *(const volatile uint8_t *)(uintptr_t)ADDR_LUT_SLOT_U8 != 0u) &&
        style >= 0x1Eu && style <= 0x27u)
        return 1;
    return 0;
}

/* Push LUT change directly to Panasonic's Live View ISP 3D-LUT hardware engine! */
static void cc_sync_liveview_isp(volatile CcState *st, uint32_t slot) {
    cc_dcache_range(CC_STATE_ADDR, sizeof(CcState), 1);

    uint8_t style = *(const volatile uint8_t *)(uintptr_t)ADDR_PHOTO_STYLE;
    int style_ok = st->lut_all_styles || (style == 0x0Au) || (style == 0x0Bu) ||
                   (style >= 0x1Eu && style <= 0x27u);

    /* Never enable ISP 3D-LUT on an unpopulated 0x0000 buffer (prevents black screen)! */
    int buf_ok = 0;
    if (slot >= 1u && slot <= 4u) {
        uint32_t ptr = ((const volatile uint32_t *)(uintptr_t)ADDR_LUT_SLOT_PTRS)[slot];
        if (ptr >= 0x06000000u && ptr < 0xC0000000u && !(ptr & 3u)) {
            const volatile uint16_t *hdr = (const volatile uint16_t *)(uintptr_t)ptr;
            if (hdr[0] == 0xBEEFu && hdr[1] == 1u)
                buf_ok = 1;
        }
    }
    uint32_t enable = (buf_ok && style_ok) ? 1u : 0u;

    /* Sync persistent View Assist enable flags read by 0x066AE6EC on shutter half-press! */
    *(volatile uint8_t *)(uintptr_t)ADDR_LCD_VA_EN_U8 = (uint8_t)enable;
    *(volatile uint8_t *)(uintptr_t)ADDR_HDMI_VA_EN_U8 = (uint8_t)enable;
    *(volatile uint32_t *)(uintptr_t)ADDR_LCD_VA_TYPE = enable;
    *(volatile uint32_t *)(uintptr_t)ADDR_HDMI_VA_TYPE = enable;

    /* Force ISP LUT dirty flags so switching SD01 -> SD02 (both on slot 1) always re-uploads! */
    volatile uint8_t *force_dirty = (volatile uint8_t *)(uintptr_t)ADDR_LUT_FORCE_DIRTY;
    force_dirty[0] = 1u;
    force_dirty[1] = 1u;
    *(volatile uint8_t *)(uintptr_t)ADDR_LCD_LUT_DIRTY = 1u;
    *(volatile uint8_t *)(uintptr_t)ADDR_HDMI_LUT_DIRTY = 1u;

    lv_lut_apply_fn p_lv_apply = (lv_lut_apply_fn)(uintptr_t)FN_LV_LUT_APPLY;
    p_lv_apply(enable ? slot : 0u, enable, enable);
}

static void cc_restore_slot1_ptr(volatile CcState *st) {
    volatile uint32_t *slot_ptrs = (volatile uint32_t *)(uintptr_t)ADDR_LUT_SLOT_PTRS;
    if (slot_ptrs[1] == CC_SD_LUT_BUF_ADDR && st->saved_slot1_ptr != 0u)
        slot_ptrs[1] = st->saved_slot1_ptr;
}

static void cc_set_builtin_slot(volatile CcState *st, uint32_t slot) {
    if (slot > 4u)
        slot = 0u;
    cc_restore_slot1_ptr(st);
    st->sd_lut_active = 0u;
    st->sd_lut_err = 0u;
    *(volatile uint8_t *)(uintptr_t)ADDR_LUT_SLOT_U8 = (uint8_t)slot;
    *(volatile uint32_t *)(uintptr_t)ADDR_LUT_SLOT_U32 = slot;
    cc_sync_liveview_isp(st, slot);
}

static void cc_apply_beep_mute(volatile CcState *st, uint8_t mute) {
    volatile uint32_t *beep_cnt = (volatile uint32_t *)(uintptr_t)ADDR_BEEP_ID1_CNT;
    if (mute) {
        if (!st->beep_muted) {
            uint32_t cur = *beep_cnt;
            if (cur != 0u)
                st->saved_beep_cnt = cur;
        }
        *beep_cnt = 0u;
        st->beep_muted = 1u;
    } else {
        if (st->saved_beep_cnt != 0u)
            *beep_cnt = st->saved_beep_cnt;
        st->beep_muted = 0u;
    }
    cc_dcache_range(ADDR_BEEP_ID1_CNT, 32u, 1);
}

static int cc_fs_open_read(const char *path, uint32_t *out_fd) {
    fs_parse_fn p_parse = (fs_parse_fn)(uintptr_t)FN_FS_PARSE_PATH;
    fs_open_fn  p_open  = (fs_open_fn)(uintptr_t)FN_FS_OPEN;
    uint32_t drv = 0u;
    const char *rel = 0;
    uint16_t flag = 0u;
    if (p_parse(path, &drv, &rel, &flag) != 0u)
        return 0;
    return (p_open(drv, out_fd, rel, FS_MODE_READ) == 0u) ? 1 : 0;
}

static uint32_t cc_fs_read_dma(uint32_t fd, char *io, uint32_t len) {
    fs_read_fn p_read = (fs_read_fn)(uintptr_t)FN_FS_READ;
    cc_dcache_range((uint32_t)(uintptr_t)io, len, 0);
    uint32_t stat[2] = { 0u, 0u };
    if (p_read(fd, io, 0u, len, 0u, stat) != 0u)
        return 0u;
    cc_dcache_range((uint32_t)(uintptr_t)io, len, 0);
    return stat[1];
}

static int cc_extract_title(const char *buf, uint32_t n, char *out_label, uint32_t max_len) {
    for (uint32_t i = 0; i + 6u < n; ++i) {
        if (cc_starts_ci(buf + i, "TITLE") && (buf[i + 5] == ' ' || buf[i + 5] == '\t' || buf[i + 5] == '"')) {
            uint32_t j = i + 5u;
            while (j < n && (buf[j] == ' ' || buf[j] == '\t' || buf[j] == '"'))
                ++j;
            uint32_t k = 0;
            while (j < n && k + 1u < max_len && buf[j] != '"' && buf[j] != '\r' && buf[j] != '\n')
                out_label[k++] = buf[j++];
            while (k > 0u && (out_label[k - 1u] == ' ' || out_label[k - 1u] == '\t'))
                --k;
            out_label[k] = '\0';
            return (k > 0u) ? 1 : 0;
        }
    }
    return 0;
}

static void cc_push_list_line(CcLutEntry *list, uint32_t *count, char *line, uint32_t lp) {
    line[lp] = '\0';
    const char *p = cc_skip_bom_ws(line);
    uint32_t len = 0;
    while (p[len]) ++len;
    while (len > 0u && (p[len - 1u] == ' ' || p[len - 1u] == '\t'))
        --len;
    if (len == 0u || p[0] == '#' || p[0] == ';')
        return;
    char clean[44];
    if (len >= sizeof(clean))
        len = sizeof(clean) - 1u;
    for (uint32_t i = 0; i < len; ++i)
        clean[i] = p[i];
    clean[len] = '\0';
    if (*count < CC_MAX_SD_LUTS) {
        cc_strcpy_n(list[*count].fname, clean, 44u);
        cc_strip_ext(list[*count].label, clean, 20u);
        (*count)++;
    }
}

static void cc_scan_sd_luts(volatile CcState *st) {
    fs_close_fn p_close = (fs_close_fn)(uintptr_t)FN_FS_CLOSE;

    CcLutEntry *list = (CcLutEntry *)(uintptr_t)CC_LUT_LIST_ADDR;
    char *io = (char *)(uintptr_t)CC_IO_BUF_ADDR;
    uint32_t count = 0u;
    st->sd_scanned = 1u;

    /* Mode 1: A:\LUT\LIST.TXT or B:\LUT\LIST.TXT */
    for (uint8_t d = 0u; d < 2u; ++d) {
        uint32_t fd = 0u;
        if (!cc_fs_open_read(SD_LIST_PATHS[d], &fd))
            continue;
        st->sd_lut_drive = d;
        char line[64];
        uint32_t lp = 0u;
        while (count < CC_MAX_SD_LUTS) {
            uint32_t got = cc_fs_read_dma(fd, io, 1024u);
            if (got == 0u)
                break;
            for (uint32_t i = 0; i < got && count < CC_MAX_SD_LUTS; ++i) {
                char c = io[i];
                if (c == '\r' || c == '\n') {
                    if (lp > 0u) {
                        cc_push_list_line(list, &count, line, lp);
                        lp = 0u;
                    }
                } else if (lp + 1u < sizeof(line)) {
                    line[lp++] = c;
                }
            }
        }
        if (lp > 0u && count < CC_MAX_SD_LUTS)
            cc_push_list_line(list, &count, line, lp);
        p_close(fd, 0u);
        st->sd_lut_count = (uint8_t)count;
        return;
    }

    /* Mode 2: zero-config numbered probe (001.CUBE / 001.VLT .. 100) on A: then B: */
    for (uint8_t d = 0u; d < 2u; ++d) {
        uint32_t misses = 0u;
        for (uint32_t n = 1u; n <= CC_MAX_SD_LUTS && count < CC_MAX_SD_LUTS; ++n) {
            char fname[16];
            char path[56];
            int found = 0;
            for (uint32_t ext = 0u; ext < 2u && !found; ++ext) {
                cc_fmt_num3(fname, n);
                if (ext == 0u) {
                    fname[3] = '.'; fname[4] = 'C'; fname[5] = 'U'; fname[6] = 'B'; fname[7] = 'E'; fname[8] = '\0';
                } else {
                    fname[3] = '.'; fname[4] = 'V'; fname[5] = 'L'; fname[6] = 'T'; fname[7] = '\0';
                }
                cc_build_lut_path(path, d, fname);
                uint32_t fd = 0u;
                if (cc_fs_open_read(path, &fd)) {
                    uint32_t got = cc_fs_read_dma(fd, io, 256u);
                    p_close(fd, 0u);
                    cc_strcpy_n(list[count].fname, fname, 44u);
                    if (!cc_extract_title(io, got, list[count].label, 20u))
                        cc_strip_ext(list[count].label, fname, 20u);
                    ++count;
                    found = 1;
                    misses = 0u;
                }
            }
            if (!found) {
                ++misses;
                if (misses >= 6u)
                    break;
            }
        }
        if (count > 0u) {
            st->sd_lut_drive = d;
            break;
        }
    }
    st->sd_lut_count = (uint8_t)count;
}

static const char *cc_parse_num(const char *p, int32_t *out_val, int *is_float) {
    while (*p == ' ' || *p == '\t')
        ++p;
    int neg = 0;
    if (*p == '-') { neg = 1; ++p; }
    else if (*p == '+') { ++p; }

    int32_t ipart = 0;
    int digits = 0;
    while (*p >= '0' && *p <= '9') {
        if (ipart < 100000)
            ipart = ipart * 10 + (*p - '0');
        ++p;
        digits = 1;
    }
    if (!digits && *p != '.')
        return 0;

    int32_t fpart = 0;
    int saw_dot = 0;
    if (*p == '.') {
        saw_dot = 1;
        ++p;
        int32_t mul = 1000;
        while (*p >= '0' && *p <= '9') {
            if (mul > 0) {
                fpart += (*p - '0') * mul;
                mul /= 10;
            }
            ++p;
        }
        if (*p == 'e' || *p == 'E') {
            ++p;
            int eneg = 0;
            if (*p == '-') { eneg = 1; ++p; }
            else if (*p == '+') { ++p; }
            int32_t exp = 0;
            while (*p >= '0' && *p <= '9') { exp = exp * 10 + (*p - '0'); ++p; }
            if (eneg && exp >= 4) { ipart = 0; fpart = 0; }
            else if (!eneg && exp > 0) {
                for (int32_t e = 0; e < exp && ipart < 10000; ++e) {
                    ipart = ipart * 10 + (fpart / 1000);
                    fpart = (fpart % 1000) * 10;
                }
            }
        }
    }
    *is_float = saw_dot;
    int32_t val = saw_dot ? (ipart * 10000 + fpart) : ipart;
    *out_val = neg ? -val : val;
    return p;
}

static uint32_t cc_val_to_6bit(int32_t val, int is_float, int is_vlt) {
    if (val <= 0)
        return 0u;
    if (is_vlt && !is_float) {
        if (val >= 4095)
            return 63u;
        return (uint32_t)((val * 63 + 2047) / 4095);
    }
    if (!is_float)
        return (val >= 1) ? 63u : 0u;
    if (val >= 10000)
        return 63u;
    return (uint32_t)((val * 63 + 5000) / 10000);
}

static void cc_pack_beef9_entry(uint16_t *dst_body, uint32_t r9, uint32_t g9, uint32_t b9,
                                uint32_t r6, uint32_t g6, uint32_t b6) {
    const uint16_t *oct_map = (const uint16_t *)(uintptr_t)ADDR_OCTANT_MAP;
    uint32_t map_idx = (g9 * 81u + b9 * 9u + r9) * 2u;
    uint32_t tnum = oct_map[map_idx];
    uint32_t idx  = oct_map[map_idx + 1u];
    uint32_t slot = OCTANT_BASES[tnum & 7u] + idx;
    uint16_t w0 = (uint16_t)((r6 & 0x3Fu) | ((b6 & 0x3Fu) << 6) | ((g6 & 0x0Fu) << 12));
    uint16_t w1 = (uint16_t)((g6 >> 4) & 0x03u);
    dst_body[slot * 2u] = w0;
    dst_body[slot * 2u + 1u] = w1;
}

typedef struct {
    uint16_t *body;
    uint32_t lut_n;
    uint32_t lut_1d_skip;
    int      is_vlt;
    int      samp_ready;
    uint8_t  samp_map[66];
    uint32_t triplet_idx;
    uint32_t packed_cnt;
} CcParseCtx;

static void cc_parse_lut_line(CcParseCtx *ctx, const char *raw_line) {
    const char *p = cc_skip_bom_ws(raw_line);
    if (*p == '\0' || *p == '#')
        return;

    if (cc_starts_ci(p, "VLT_")) {
        ctx->is_vlt = 1;
        ctx->lut_n = 17u;
        return;
    }
    if (cc_starts_ci(p, "LUT_1D_SIZE")) {
        const char *q = p + 11;
        int32_t nv = 0;
        int fl = 0;
        if (cc_parse_num(q, &nv, &fl) && nv > 0 && nv <= 65536)
            ctx->lut_1d_skip = (uint32_t)nv;
        return;
    }
    if (cc_starts_ci(p, "LUT_3D")) {
        const char *q = p;
        while (*q && *q != ' ' && *q != '\t') ++q;
        int32_t nv = 0;
        int fl = 0;
        if (cc_parse_num(q, &nv, &fl) && nv >= 9 && nv <= 65)
            ctx->lut_n = (uint32_t)nv;
        return;
    }
    if (!((*p >= '0' && *p <= '9') || *p == '.' || *p == '-' || *p == '+'))
        return;

    if (ctx->lut_1d_skip > 0u) {
        ctx->lut_1d_skip--;
        return;
    }

    if (!ctx->samp_ready) {
        for (uint32_t k = 0; k < 66u; ++k)
            ctx->samp_map[k] = 0xFFu;
        for (uint32_t g = 0; g < 9u; ++g) {
            uint32_t coord = (g * (ctx->lut_n - 1u) + 4u) / 8u;
            if (coord < 66u)
                ctx->samp_map[coord] = (uint8_t)g;
        }
        ctx->samp_ready = 1;
    }

    uint32_t n2 = ctx->lut_n * ctx->lut_n;
    if (ctx->triplet_idx >= n2 * ctx->lut_n)
        return;
    uint32_t b = ctx->triplet_idx / n2;
    uint32_t rem = ctx->triplet_idx - b * n2;
    uint32_t g = rem / ctx->lut_n;
    uint32_t r = rem - g * ctx->lut_n;
    ctx->triplet_idx++;

    if (r < 66u && g < 66u && b < 66u) {
        uint8_t r9 = ctx->samp_map[r];
        uint8_t g9 = ctx->samp_map[g];
        uint8_t b9 = ctx->samp_map[b];
        if (r9 < 9u && g9 < 9u && b9 < 9u) {
            int32_t vr = 0, vg = 0, vb = 0;
            int fr = 0, fg = 0, fb = 0;
            const char *p1 = cc_parse_num(p, &vr, &fr);
            const char *p2 = p1 ? cc_parse_num(p1, &vg, &fg) : 0;
            const char *p3 = p2 ? cc_parse_num(p2, &vb, &fb) : 0;
            if (p3) {
                if (!fr && (vr > 1 || vg > 1 || vb > 1))
                    ctx->is_vlt = 1;
                uint32_t r6 = cc_val_to_6bit(vr, fr, ctx->is_vlt);
                uint32_t g6 = cc_val_to_6bit(vg, fg, ctx->is_vlt);
                uint32_t b6 = cc_val_to_6bit(vb, fb, ctx->is_vlt);
                cc_pack_beef9_entry(ctx->body, r9, g9, b9, r6, g6, b6);
                ctx->packed_cnt++;
            }
        }
    }
}

static int cc_load_sd_lut(volatile CcState *st, uint8_t sd_idx) {
    if (sd_idx < 1u || sd_idx > st->sd_lut_count)
        return 0;

    fs_close_fn p_close = (fs_close_fn)(uintptr_t)FN_FS_CLOSE;

    const CcLutEntry *ent = &((const CcLutEntry *)(uintptr_t)CC_LUT_LIST_ADDR)[sd_idx - 1u];
    char path[56];
    cc_build_lut_path(path, st->sd_lut_drive, ent->fname);

    uint32_t fd = 0u;
    if (!cc_fs_open_read(path, &fd)) {
        st->sd_lut_err = 1u;
        return 0;
    }

    uint16_t *beef = (uint16_t *)(uintptr_t)CC_SD_LUT_BUF_ADDR;
    char *io = (char *)(uintptr_t)CC_IO_BUF_ADDR;

    CcParseCtx ctx;
    ctx.body = beef + 2;
    ctx.lut_n = 17u;
    ctx.lut_1d_skip = 0u;
    ctx.is_vlt = cc_has_ext_ci(ent->fname, ".VLT");
    ctx.samp_ready = 0;
    ctx.triplet_idx = 0u;
    ctx.packed_cnt = 0u;

    char line[112];
    uint32_t lp = 0u;

    for (;;) {
        uint32_t got = cc_fs_read_dma(fd, io, 2048u);
        if (got == 0u)
            break;
        for (uint32_t i = 0; i < got; ++i) {
            char c = io[i];
            if (c != '\r' && c != '\n') {
                if (lp + 1u < sizeof(line))
                    line[lp++] = c;
                continue;
            }
            if (lp > 0u) {
                line[lp] = '\0';
                lp = 0u;
                cc_parse_lut_line(&ctx, line);
            }
        }
    }
    /* Flush final line even if file has no trailing newline at EOF! */
    if (lp > 0u) {
        line[lp] = '\0';
        cc_parse_lut_line(&ctx, line);
    }
    p_close(fd, 0u);

    if (ctx.packed_cnt < 729u) {
        st->sd_lut_err = 1u;
        return 0;
    }

    beef[0] = 0xBEEFu;
    beef[1] = 1u;
    cc_dcache_range(CC_SD_LUT_BUF_ADDR, 2944u, 1);

    cc_strcpy_n((char *)st->active_label, ent->label, 20u);
    __asm__ volatile("dmb sy" ::: "memory");
    st->sd_lut_err = 0u;
    st->sd_lut_active = sd_idx;

    /* Hot-swap Slot 1 pointer for Live View + sync ISP 3D-LUT hardware immediately! */
    volatile uint32_t *slot_ptrs = (volatile uint32_t *)(uintptr_t)ADDR_LUT_SLOT_PTRS;
    if (slot_ptrs[1] != CC_SD_LUT_BUF_ADDR && slot_ptrs[1] != 0u)
        st->saved_slot1_ptr = slot_ptrs[1];
    slot_ptrs[1] = CC_SD_LUT_BUF_ADDR;
    *(volatile uint8_t *)(uintptr_t)ADDR_LUT_SLOT_U8 = 1u;
    *(volatile uint32_t *)(uintptr_t)ADDR_LUT_SLOT_U32 = 1u;
    cc_sync_liveview_isp(st, 1u);
    return 1;
}

static uint32_t cc_cfg_checksum_words(const uint32_t *w, uint32_t num_words_excl_sum) {
    uint32_t sum = 0x5A5A1234u;
    for (uint32_t i = 0; i < num_words_excl_sum; ++i)
        sum = ((sum << 5) | (sum >> 27)) ^ w[i];
    return sum;
}

static uint32_t cc_cfg_checksum(const CcDiskCfg *cfg) {
    return cc_cfg_checksum_words((const uint32_t *)cfg, (sizeof(CcDiskCfg) / 4u) - 1u);
}

static void cc_apply_sound_mode(volatile CcState *st, uint8_t mode) {
    if (mode > 2u) mode = 0u;
    if (mode == 1u) {
        mod_sounds_apply(0, CC_IO_BUF_ADDR);
        st->snd_count = 0u;
        cc_apply_beep_mute(st, 1u);
    } else if (mode == 2u) {
        cc_apply_beep_mute(st, 0u);
        st->snd_count = mod_sounds_apply(1, CC_IO_BUF_ADDR);
    } else {
        mod_sounds_apply(0, CC_IO_BUF_ADDR);
        st->snd_count = 0u;
        cc_apply_beep_mute(st, 0u);
    }
    st->sound_mode = mode;
}

static void cc_apply_video_v2(volatile CcState *st) {
    int hdmi_mode = st->video_unlock ? (st->video_unlock >= 2u ? 2 : 1) : 0;
    int vmode = (st->video_unlock_v2 > 0u) ? (int)st->video_unlock_v2 : (st->video_unlock ? 1 : 0);
    if (!mod_video_apply_cfg(vmode, st->cinemascope_mode, st->alli_enable,
                             st->sq_10bit_enable, st->hevc_bitrate, hdmi_mode)) {
        st->mod_err_flags |= 0x01u;
    }
}

static void cc_apply_all_modules(volatile CcState *st) {
    uint8_t errs = 0u, errs2 = 0u;
    cc_apply_video_v2(st);
    if (!mod_playback_lut_fix_set(st->playback_lut_fix ? 1 : 0)) errs |= 0x02u;
    if (!mod_cinema_set(st->cinema_mode ? 1 : 0))         errs |= 0x04u;
    if (!mod_ttl_set(st->ttl_mode, st->ttl_compat))       errs |= 0x08u;
    if (!mod_flash120_set(st->flash120_mode))             errs |= 0x10u;
    if (!mod_mburst_set(st->mburst_enable ? 1 : 0))       errs2 |= 0x01u;
    if (!mod_fn2_preview_set(st->fn2_preview ? 1 : 0))    errs |= 0x20u;

    /* V2 Computational & Photo modules */
    if (!mod_hhrs_set(st->hhrs_enable ? 1 : 0))           errs2 |= 0x02u;
    if (!mod_lvcnd_set(st->lvcnd_stops))                  errs2 |= 0x04u;
    if (!mod_timelaps_set(st->timelaps_ae))               errs2 |= 0x08u;
    if (st->dualiso_mode != 0u)
        mod_dualiso_set(st->dualiso_mode);
    if (st->cn_lang_mode != 0u)
        mod_cn_lang_set(st->cn_lang_mode);
    if (st->af_boost_enable)
        mod_af_boost_set(1);
    if (st->lidareye_enable)
        mod_lidareye_set(1);

    /* V2 LUT / Formats / Monitor / SD modules */
    if (!mod_fmtfac_set(st->fmtfac_mode))                 errs2 |= 0x10u;
    mod_film_deco_set(st->film_deco_mode);
    mod_hires_ch1_lock_set(st->hires_ch1_lock);
    mod_wfm_set_opacity((st->wfm_opacity_idx == 1u) ? 100u : (st->wfm_opacity_idx == 2u) ? 50u : 75u);
    mod_wfm_set(st->wfm_mode, st->wfm_pos_sz);
    mod_shutoff_set(st->shutoff_enable ? 1 : 0);
    if (!mod_sd_fix_set(st->sd_fix_mode, st->wifi_uhs2_keep ? 1 : 0)) errs2 |= 0x20u;

    int bg_res = mod_menu_bg_set(st->menu_bg ? 1 : 0, CC_IO_BUF_ADDR);
    if (bg_res == -1) {
        st->menu_bg = 0u;
        st->menu_bg_err = 1u;
    } else if (bg_res == 0) {
        st->menu_bg = 0u;
        st->menu_bg_err = 2u;
        errs |= 0x40u;
    } else {
        st->menu_bg_err = 0u;
    }
    cc_apply_sound_mode(st, st->sound_mode);
    st->mod_err_flags = errs;
    st->v2_err_flags = errs2;
    st->active_hooks_cnt = (uint16_t)mod_hook_active_count();
    cc_dcache_range(CC_STATE_ADDR, sizeof(CcState), 1);
}

static int cc_sd_load_cfg_path(const char *path, CcDiskCfg *out_cfg) {
    fs_close_fn p_close = (fs_close_fn)(uintptr_t)FN_FS_CLOSE;

    uint32_t fd = 0u;
    if (!cc_fs_open_read(path, &fd))
        return 0;

    char *io = (char *)(uintptr_t)CC_IO_BUF_ADDR;
    uint32_t got = cc_fs_read_dma(fd, io, sizeof(CcDiskCfg));
    p_close(fd, 0u);

    uint8_t *dst = (uint8_t *)out_cfg;
    for (uint32_t i = 0; i < sizeof(CcDiskCfg); ++i)
        dst[i] = 0u;

    if (got == sizeof(CcDiskCfg)) {
        const uint8_t *src = (const uint8_t *)io;
        for (uint32_t i = 0; i < sizeof(CcDiskCfg); ++i)
            dst[i] = src[i];
        if (out_cfg->magic != CC_CFG_MAGIC || out_cfg->version != CC_CFG_VERSION)
            return 0;
        if (out_cfg->checksum != cc_cfg_checksum(out_cfg))
            return 0;
        return 1;
    }

    if (got == sizeof(CcDiskCfgV4)) {
        CcDiskCfgV4 v4;
        const uint8_t *src = (const uint8_t *)io;
        uint8_t *v4p = (uint8_t *)&v4;
        for (uint32_t i = 0; i < sizeof(CcDiskCfgV4); ++i)
            v4p[i] = src[i];
        if (v4.magic != CC_CFG_MAGIC ||
            (v4.version != CC_CFG_VERSION_V4 && v4.version != CC_CFG_VERSION_V1))
            return 0;
        if (v4.checksum != cc_cfg_checksum_words((const uint32_t *)&v4, (sizeof(CcDiskCfgV4) / 4u) - 1u))
            return 0;
        /* Auto-migrate v3/v4 -> v5 */
        out_cfg->magic            = v4.magic;
        out_cfg->version          = v4.version;
        out_cfg->lut_slot         = v4.lut_slot;
        out_cfg->sd_lut_active    = v4.sd_lut_active;
        out_cfg->lut_all_styles   = v4.lut_all_styles;
        out_cfg->beep_muted       = v4.beep_muted;
        out_cfg->theme            = v4.theme;
        out_cfg->lut_hotkey       = v4.lut_hotkey;
        out_cfg->video_unlock     = v4.video_unlock;
        out_cfg->playback_lut_fix = v4.playback_lut_fix;
        for (uint32_t i = 0; i < 44u; ++i) out_cfg->sd_fname[i] = v4.sd_fname[i];
        out_cfg->cinema_mode      = v4.cinema_mode;
        out_cfg->sound_mode       = v4.sound_mode;
        out_cfg->ttl_mode         = v4.ttl_mode;
        out_cfg->flash120_mode    = v4.flash120_mode;
        out_cfg->ttl_compat       = v4.ttl_compat;
        out_cfg->fn2_preview      = v4.fn2_preview;
        out_cfg->menu_bg          = v4.menu_bg;
        out_cfg->video_unlock_v2  = v4.video_unlock ? 1u : 0u;
        out_cfg->hires_ch1_lock   = 1u;
        return 1;
    }
    return 0;
}

static int cc_sd_load(volatile CcState *st) {
    CcDiskCfg cfg;
    for (uint32_t i = 0; i < 2u; ++i) {
        if (cc_sd_load_cfg_path(SD_CFG_PATHS[i], &cfg)) {
            st->lut_all_styles = cfg.lut_all_styles ? 1u : 0u;
            st->theme = (cfg.theme < 3u) ? cfg.theme : 0u;
            st->lut_hotkey = (cfg.lut_hotkey <= LUT_HK_PANEL) ? cfg.lut_hotkey : LUT_HK_BAR;

            if (cfg.version >= CC_CFG_VERSION_V4) {
                st->video_unlock     = (cfg.video_unlock <= 2u) ? cfg.video_unlock : 1u;
                st->playback_lut_fix = cfg.playback_lut_fix ? 1u : 0u;
                st->cinema_mode      = cfg.cinema_mode ? 1u : 0u;
                st->sound_mode       = (cfg.sound_mode <= 2u) ? cfg.sound_mode : (cfg.beep_muted ? 1u : 0u);
                st->ttl_mode         = (cfg.ttl_mode <= 3u) ? cfg.ttl_mode : 0u;
                st->flash120_mode    = (cfg.flash120_mode <= 3u) ? cfg.flash120_mode : 0u;
                st->ttl_compat       = cfg.ttl_compat ? 1u : 0u;
                st->fn2_preview      = cfg.fn2_preview ? 1u : 0u;
                st->menu_bg          = cfg.menu_bg ? 1u : 0u;
            } else {
                st->video_unlock     = 1u;
                st->playback_lut_fix = 1u;
                st->cinema_mode      = 0u;
                st->sound_mode       = cfg.beep_muted ? 1u : 0u;
                st->ttl_mode         = 0u;
                st->flash120_mode    = 0u;
                st->ttl_compat       = 0u;
                st->fn2_preview      = 0u;
                st->menu_bg          = 0u;
            }

            if (cfg.version == CC_CFG_VERSION) {
                st->video_unlock_v2  = (cfg.video_unlock_v2 <= 2u) ? cfg.video_unlock_v2 : 1u;
                st->cinemascope_mode = (cfg.cinemascope_mode <= 2u) ? cfg.cinemascope_mode : 0u;
                st->alli_enable      = cfg.alli_enable ? 1u : 0u;
                st->sq_10bit_enable  = cfg.sq_10bit_enable ? 1u : 0u;
                st->hevc_bitrate     = (cfg.hevc_bitrate <= 2u) ? cfg.hevc_bitrate : 0u;
                st->hhrs_enable      = cfg.hhrs_enable ? 1u : 0u;
                st->lvcnd_stops      = (cfg.lvcnd_stops <= 4u) ? cfg.lvcnd_stops : 0u;
                st->timelaps_ae      = (cfg.timelaps_ae <= 2u) ? cfg.timelaps_ae : 0u;
                st->dualiso_mode     = (cfg.dualiso_mode <= 2u) ? cfg.dualiso_mode : 0u;
                st->cn_lang_mode     = (cfg.cn_lang_mode < 28u) ? cfg.cn_lang_mode : 0u;
                st->af_boost_enable  = cfg.af_boost_enable ? 1u : 0u;
                st->lidareye_enable  = cfg.lidareye_enable ? 1u : 0u;
                st->lut_strength_idx = (cfg.lut_strength_idx <= 4u) ? cfg.lut_strength_idx : 0u;
                st->qmenu_lut_hijack = cfg.qmenu_lut_hijack ? 1u : 0u;
                st->fmtfac_mode      = (cfg.fmtfac_mode <= 3u) ? cfg.fmtfac_mode : 0u;
                st->film_deco_mode   = (cfg.film_deco_mode <= 2u) ? cfg.film_deco_mode : 0u;
                st->mburst_enable    = cfg.mburst_enable ? 1u : 0u;
                st->wfm_mode         = (cfg.wfm_mode <= 2u) ? cfg.wfm_mode : 0u;
                st->wfm_pos_sz       = (cfg.wfm_pos_sz <= 4u) ? cfg.wfm_pos_sz : 0u;
                st->cinhud_mode      = (cfg.cinhud_mode <= 3u) ? cfg.cinhud_mode : 0u;
                st->cinhud_aspect    = (cfg.cinhud_aspect <= 5u) ? cfg.cinhud_aspect : 0u;
                st->shutoff_enable   = cfg.shutoff_enable ? 1u : 0u;
                st->sd_fix_mode      = (cfg.sd_fix_mode <= 3u) ? cfg.sd_fix_mode : 0u;
                st->wifi_uhs2_keep   = cfg.wifi_uhs2_keep ? 1u : 0u;
                st->hires_ch1_lock   = cfg.hires_ch1_lock ? 1u : 0u;
                st->lut_style_bind   = (cfg.lut_style_bind <= 2u) ? cfg.lut_style_bind : 0u;
                for (uint32_t k = 0; k < 8u; ++k) st->style_lut_map[k] = cfg.style_lut_map[k];
                st->wfm_opacity_idx  = (cfg.wfm_opacity_idx <= 2u) ? cfg.wfm_opacity_idx : 0u;
            } else {
                st->video_unlock_v2  = st->video_unlock ? 1u : 0u;
                st->hires_ch1_lock   = 1u;
            }

            cc_apply_all_modules(st);

            if (st->film_deco_mode == 1u) {
                /* Mutual exclusion: Spektrafilm suspends active LUT */
                cc_set_builtin_slot(st, 0u);
            } else if (cfg.sd_lut_active > 0u && st->sd_lut_count > 0u) {
                uint8_t match = 0u;
                const CcLutEntry *list = (const CcLutEntry *)(uintptr_t)CC_LUT_LIST_ADDR;
                if (cfg.sd_fname[0]) {
                    for (uint8_t k = 0; k < st->sd_lut_count; ++k) {
                        if (cc_streq_ci(list[k].fname, cfg.sd_fname)) {
                            match = (uint8_t)(k + 1u);
                            break;
                        }
                    }
                }
                if (match == 0u && cfg.sd_lut_active <= st->sd_lut_count)
                    match = cfg.sd_lut_active;
                if (match > 0u && cc_load_sd_lut(st, match)) {
                    /* loaded cleanly */
                } else {
                    cc_set_builtin_slot(st, cfg.lut_slot <= 4u ? cfg.lut_slot : 0u);
                }
            } else {
                cc_set_builtin_slot(st, cfg.lut_slot <= 4u ? cfg.lut_slot : 0u);
            }

            st->sd_status = SD_STAT_LOADED;
            st->sd_loaded_once = 1u;
            cc_dcache_range(CC_STATE_ADDR, sizeof(CcState), 1);
            return 1;
        }
    }
    return 0;
}

static int cc_sd_save_path(const char *path, const CcDiskCfg *cfg) {
    fs_parse_fn p_parse = (fs_parse_fn)(uintptr_t)FN_FS_PARSE_PATH;
    fs_open_fn  p_open  = (fs_open_fn)(uintptr_t)FN_FS_OPEN;
    fs_seek_fn  p_seek  = (fs_seek_fn)(uintptr_t)FN_FS_SEEK;
    fs_write_fn p_write = (fs_write_fn)(uintptr_t)FN_FS_WRITE;
    fs_close_fn p_close = (fs_close_fn)(uintptr_t)FN_FS_CLOSE;

    uint32_t drv = 0u, fd = 0u;
    const char *rel = 0;
    uint16_t flag = 0u;
    if (p_parse(path, &drv, &rel, &flag) != 0u)
        return 0;

    uint32_t r = p_open(drv, &fd, rel, FS_MODE_CREATE);
    if (r == FS_ERR_EXIST)
        r = p_open(drv, &fd, rel, FS_MODE_TRUNC);
    if (r != 0u)
        return 0;

    /* Copy to 32B-aligned DMA-safe static buffer and clean D-Cache before SDMMC write */
    uint8_t *io = (uint8_t *)(uintptr_t)CC_IO_BUF_ADDR;
    const uint8_t *src = (const uint8_t *)cfg;
    for (uint32_t i = 0; i < sizeof(CcDiskCfg); ++i)
        io[i] = src[i];
    cc_dcache_range(CC_IO_BUF_ADDR, sizeof(CcDiskCfg), 1);

    p_seek(fd, 0u, 1u);
    uint32_t stat[2] = { 0u, 0u };
    r = p_write(fd, io, 0u, sizeof(CcDiskCfg), 0u, stat);
    p_close(fd, 0u);
    return (r == 0u && stat[1] == sizeof(CcDiskCfg)) ? 1 : 0;
}

static int cc_sd_save(volatile CcState *st) {
    CcDiskCfg cfg;
    uint8_t *cp = (uint8_t *)&cfg;
    for (uint32_t i = 0; i < sizeof(CcDiskCfg); ++i) cp[i] = 0u;

    cfg.magic = CC_CFG_MAGIC;
    cfg.version = CC_CFG_VERSION;
    cfg.lut_slot = (uint8_t)(st->sd_lut_active ? 0u : cc_get_builtin_slot());
    cfg.sd_lut_active = st->sd_lut_active;
    cfg.lut_all_styles = st->lut_all_styles;
    cfg.beep_muted = st->beep_muted;
    cfg.theme = st->theme;
    cfg.lut_hotkey = st->lut_hotkey;
    cfg.video_unlock = st->video_unlock;
    cfg.playback_lut_fix = st->playback_lut_fix;
    if (st->sd_lut_active >= 1u && st->sd_lut_active <= st->sd_lut_count) {
        const CcLutEntry *ent = &((const CcLutEntry *)(uintptr_t)CC_LUT_LIST_ADDR)[st->sd_lut_active - 1u];
        cc_strcpy_n(cfg.sd_fname, ent->fname, 44u);
    }
    cfg.cinema_mode      = st->cinema_mode;
    cfg.sound_mode       = st->sound_mode;
    cfg.ttl_mode         = st->ttl_mode;
    cfg.flash120_mode    = st->flash120_mode;
    cfg.ttl_compat       = st->ttl_compat;
    cfg.fn2_preview      = st->fn2_preview;
    cfg.menu_bg          = st->menu_bg;
    cfg.video_unlock_v2  = st->video_unlock_v2;
    cfg.cinemascope_mode = st->cinemascope_mode;
    cfg.alli_enable      = st->alli_enable;
    cfg.sq_10bit_enable  = st->sq_10bit_enable;
    cfg.hevc_bitrate     = st->hevc_bitrate;
    cfg.hhrs_enable      = st->hhrs_enable;
    cfg.lvcnd_stops      = st->lvcnd_stops;
    cfg.timelaps_ae      = st->timelaps_ae;
    cfg.dualiso_mode     = st->dualiso_mode;
    cfg.cn_lang_mode     = st->cn_lang_mode;
    cfg.af_boost_enable  = st->af_boost_enable;
    cfg.lidareye_enable  = st->lidareye_enable;
    cfg.lut_strength_idx = st->lut_strength_idx;
    cfg.qmenu_lut_hijack = st->qmenu_lut_hijack;
    cfg.fmtfac_mode      = st->fmtfac_mode;
    cfg.film_deco_mode   = st->film_deco_mode;
    cfg.mburst_enable    = st->mburst_enable;
    cfg.wfm_mode         = st->wfm_mode;
    cfg.wfm_pos_sz       = st->wfm_pos_sz;
    cfg.cinhud_mode      = st->cinhud_mode;
    cfg.cinhud_aspect    = st->cinhud_aspect;
    cfg.shutoff_enable   = st->shutoff_enable;
    cfg.sd_fix_mode      = st->sd_fix_mode;
    cfg.wifi_uhs2_keep   = st->wifi_uhs2_keep;
    cfg.hires_ch1_lock   = st->hires_ch1_lock;
    cfg.lut_style_bind   = st->lut_style_bind;
    for (uint32_t k = 0; k < 8u; ++k) cfg.style_lut_map[k] = st->style_lut_map[k];
    cfg.wfm_opacity_idx  = st->wfm_opacity_idx;
    cfg.checksum = cc_cfg_checksum(&cfg);

    for (uint32_t i = 0; i < 2u; ++i) {
        if (cc_sd_save_path(SD_CFG_PATHS[i], &cfg)) {
            st->sd_status = SD_STAT_SAVED;
            st->sd_loaded_once = 1u;
            cc_dcache_range(CC_STATE_ADDR, sizeof(CcState), 1);
            return 1;
        }
    }
    st->sd_status = SD_STAT_SAVE_FAILED;
    return 0;
}

static int cc_next_valid_idx(volatile CcState *st, int cur, int dir) {
    int total = 5 + (int)st->sd_lut_count;
    int step = (dir < 0) ? -1 : 1;
    for (int tries = 0; tries < total; ++tries) {
        cur += step;
        while (cur < 0) cur += total;
        while (cur >= total) cur -= total;
        if (cur == 0 || cur > 4 || cc_is_builtin_populated(st, (uint32_t)cur))
            return cur;
    }
    return 0;
}

static void cc_step_lut(volatile CcState *st, int delta) {
    int cur = st->sd_lut_active ? (4 + (int)st->sd_lut_active) : (int)cc_get_builtin_slot();
    int steps = (delta < 0) ? -delta : delta;
    int dir = (delta < 0) ? -1 : 1;
    if (steps == 0)
        steps = 1;
    for (int i = 0; i < steps; ++i)
        cur = cc_next_valid_idx(st, cur, dir);

    if (cur <= 4) {
        cc_set_builtin_slot(st, (uint32_t)cur);
    } else {
        cc_load_sd_lut(st, (uint8_t)(cur - 4));
    }
    st->sd_status = SD_STAT_DIRTY;
}

static inline uint8_t cc_wrap_enum(int cur, int dir, int count) {
    int n = cur + dir;
    while (n < 0) n += count;
    while (n >= count) n -= count;
    return (uint8_t)n;
}

static void cc_reset_all_factory(volatile CcState *st) {
    mod_hook_rollback_all();
    cc_set_builtin_slot(st, 0u);
    st->lut_hotkey       = LUT_HK_BAR;
    st->lut_all_styles   = 0u;
    st->theme            = 0u;
    st->video_unlock     = 0u;
    st->playback_lut_fix = 0u;
    st->cinema_mode      = 0u;
    st->sound_mode       = 0u;
    st->ttl_mode         = 0u;
    st->flash120_mode    = 0u;
    st->ttl_compat       = 0u;
    st->fn2_preview      = 0u;
    st->menu_bg          = 0u;
    st->menu_bg_err      = 0u;
    st->video_unlock_v2  = 0u;
    st->cinemascope_mode = 0u;
    st->alli_enable      = 0u;
    st->sq_10bit_enable  = 0u;
    st->hevc_bitrate     = 0u;
    st->hhrs_enable      = 0u;
    st->lvcnd_stops      = 0u;
    st->timelaps_ae      = 0u;
    st->dualiso_mode     = 0u;
    st->cn_lang_mode     = 0u;
    st->af_boost_enable  = 0u;
    st->lidareye_enable  = 0u;
    st->lut_strength_idx = 0u;
    st->qmenu_lut_hijack = 0u;
    st->fmtfac_mode      = 0u;
    st->film_deco_mode   = 0u;
    st->mburst_enable    = 0u;
    st->wfm_mode         = 0u;
    st->wfm_pos_sz       = 0u;
    st->cinhud_mode      = 0u;
    st->cinhud_aspect    = 0u;
    st->shutoff_enable   = 0u;
    st->sd_fix_mode      = 0u;
    st->wifi_uhs2_keep   = 0u;
    st->hires_ch1_lock   = 0u;
    st->lut_style_bind   = 0u;
    st->wfm_opacity_idx  = 0u;
    mod_dualiso_set(0);
    cc_apply_all_modules(st);
    st->toast_code = 2u;
    st->sd_status = SD_STAT_DIRTY;
    st->active_hooks_cnt = (uint16_t)mod_hook_active_count();
    cc_dcache_range(CC_STATE_ADDR, sizeof(CcState), 1);
}

static void cc_adjust_item(volatile CcState *st, int dir, int is_set) {
    st->toast_code = 0u;
    switch (st->cursor) {
    /* ---- Page 0: 视频画质 (0..6) ---- */
    case 0:
        st->video_unlock_v2 = cc_wrap_enum(st->video_unlock_v2, dir, 3);
        if (st->video_unlock_v2 > 0u && st->video_unlock == 0u) st->video_unlock = 1u;
        if (st->video_unlock_v2 == 0u && st->cinemascope_mode == 0u && st->alli_enable == 0u) st->video_unlock = 0u;
        cc_apply_video_v2(st);
        break;
    case 1:
        st->cinemascope_mode = cc_wrap_enum(st->cinemascope_mode, dir, 3);
        cc_apply_video_v2(st);
        break;
    case 2:
        st->alli_enable = st->alli_enable ? 0u : 1u;
        cc_apply_video_v2(st);
        break;
    case 3:
        st->sq_10bit_enable = st->sq_10bit_enable ? 0u : 1u;
        cc_apply_video_v2(st);
        break;
    case 4:
        st->hevc_bitrate = cc_wrap_enum(st->hevc_bitrate, dir, 3);
        cc_apply_video_v2(st);
        break;
    case 5:
        st->video_unlock = cc_wrap_enum(st->video_unlock, dir, 3);
        cc_apply_video_v2(st);
        break;
    case 6:
        st->cinema_mode = st->cinema_mode ? 0u : 1u;
        if (!mod_cinema_set(st->cinema_mode ? 1 : 0)) {
            st->cinema_mode = 0u;
            st->mod_err_flags |= 0x04u;
        }
        break;

    /* ---- Page 1: 拍照与计算 (7..13) ---- */
    case 7:
        st->hhrs_enable = st->hhrs_enable ? 0u : 1u;
        if (!mod_hhrs_set(st->hhrs_enable ? 1 : 0)) {
            st->hhrs_enable = 0u;
            st->v2_err_flags |= 0x02u;
        }
        break;
    case 8:
        st->lvcnd_stops = cc_wrap_enum(st->lvcnd_stops, dir, 5);
        if (!mod_lvcnd_set(st->lvcnd_stops)) {
            st->lvcnd_stops = 0u;
            st->v2_err_flags |= 0x04u;
        }
        break;
    case 9:
        st->timelaps_ae = cc_wrap_enum(st->timelaps_ae, dir, 3);
        if (!mod_timelaps_set(st->timelaps_ae)) {
            st->timelaps_ae = 0u;
            st->v2_err_flags |= 0x08u;
        }
        break;
    case 10:
        st->dualiso_mode = cc_wrap_enum(st->dualiso_mode, dir, 3);
        mod_dualiso_set(st->dualiso_mode);
        break;
    case 11:
        st->cn_lang_mode = cc_wrap_enum(st->cn_lang_mode, dir, is_set ? 28 : 5);
        mod_cn_lang_set(st->cn_lang_mode);
        break;

    /* ---- Page 2: LUT与胶片 (14..20) ---- */
    case 14:
        cc_step_lut(st, (is_set && st->sd_lut_count >= 10u) ? 10 : dir);
        if (st->film_deco_mode == 1u && (st->sd_lut_active || cc_get_builtin_slot())) {
            st->film_deco_mode = 0u;
            mod_film_deco_set(0);
        }
        break;
    case 15:
        st->lut_style_bind = cc_wrap_enum(st->lut_style_bind, dir, 3);
        cc_sync_liveview_isp(st, st->sd_lut_active ? 1u : cc_get_builtin_slot());
        break;
    case 16:
        st->lut_strength_idx = cc_wrap_enum(st->lut_strength_idx, dir, 5);
        break;
    case 17: {
        uint8_t cur_k = st->qmenu_lut_hijack ? 3u : (st->lut_hotkey <= LUT_HK_PANEL ? st->lut_hotkey : LUT_HK_BAR);
        uint8_t nxt_k = cc_wrap_enum(cur_k, dir, 4);
        st->qmenu_lut_hijack = (nxt_k == 3u) ? 1u : 0u;
        st->lut_hotkey = (nxt_k < 3u) ? nxt_k : LUT_HK_BAR;
        break;
    }
    case 18:
        st->fmtfac_mode = cc_wrap_enum(st->fmtfac_mode, dir, 4);
        if (!mod_fmtfac_set(st->fmtfac_mode)) {
            st->fmtfac_mode = 0u;
            st->v2_err_flags |= 0x10u;
        }
        break;
    case 19:
        st->film_deco_mode = cc_wrap_enum(st->film_deco_mode, dir, 3);
        mod_film_deco_set(st->film_deco_mode);
        if (st->film_deco_mode == 1u) {
            /* Mutual exclusion: Spektr [Beta] disables LUT and alerts user */
            cc_set_builtin_slot(st, 0u);
            st->toast_code = 1u;
        }
        break;
    case 20:
        st->lut_all_styles = st->lut_all_styles ? 0u : 1u;
        cc_sync_liveview_isp(st, st->sd_lut_active ? 1u : cc_get_builtin_slot());
        break;

    /* ---- Page 3: 闪光与预览 (21..27) ---- */
    case 21:
        st->ttl_mode = cc_wrap_enum(st->ttl_mode, dir, 4);
        if (!mod_ttl_set(st->ttl_mode, st->ttl_compat)) {
            st->ttl_mode = 0u;
            st->mod_err_flags |= 0x08u;
        }
        break;
    case 22:
        st->flash120_mode = cc_wrap_enum(st->flash120_mode, dir, 4);
        if (!mod_flash120_set(st->flash120_mode)) {
            st->flash120_mode = 0u;
            st->mod_err_flags |= 0x10u;
        }
        break;
    case 23:
        st->mburst_enable = st->mburst_enable ? 0u : 1u;
        if (!mod_mburst_set(st->mburst_enable ? 1 : 0)) {
            st->mburst_enable = 0u;
            st->v2_err_flags |= 0x01u;
        }
        break;
    case 24:
        st->ttl_compat = st->ttl_compat ? 0u : 1u;
        if (st->ttl_mode != 0u)
            mod_ttl_set(st->ttl_mode, st->ttl_compat);
        break;
    case 25:
        st->fn2_preview = st->fn2_preview ? 0u : 1u;
        if (!mod_fn2_preview_set(st->fn2_preview ? 1 : 0)) {
            st->fn2_preview = 0u;
            st->mod_err_flags |= 0x20u;
        }
        break;
    case 26:
        cc_apply_sound_mode(st, cc_wrap_enum(st->sound_mode, dir, 3));
        break;
    case 27: {
        uint8_t want = st->menu_bg ? 0u : 1u;
        int res = mod_menu_bg_set(want ? 1 : 0, CC_IO_BUF_ADDR);
        if (res == 1) {
            st->menu_bg = want; st->menu_bg_err = 0u;
        } else if (res == -1) {
            st->menu_bg = 0u; st->menu_bg_err = 1u;
        } else {
            st->menu_bg = 0u; st->menu_bg_err = 2u; st->mod_err_flags |= 0x40u;
        }
        break;
    }

    /* ---- Page 4: 监看与硬件 (28..34) ---- */
    case 28:
        st->wfm_mode = cc_wrap_enum(st->wfm_mode, dir, 3);
        mod_wfm_set(st->wfm_mode, st->wfm_pos_sz);
        break;
    case 29:
        if (is_set) {
            st->wfm_opacity_idx = cc_wrap_enum(st->wfm_opacity_idx, dir, 3);
            mod_wfm_set_opacity((st->wfm_opacity_idx == 1u) ? 100u : (st->wfm_opacity_idx == 2u) ? 50u : 75u);
        } else {
            st->wfm_pos_sz = cc_wrap_enum(st->wfm_pos_sz, dir, 5);
        }
        mod_wfm_set(st->wfm_mode, st->wfm_pos_sz);
        break;
    case 30:
        st->cinhud_mode = cc_wrap_enum(st->cinhud_mode, dir, 4);
        break;
    case 31:
        st->cinhud_aspect = cc_wrap_enum(st->cinhud_aspect, dir, 6);
        break;
    case 32:
        st->shutoff_enable = st->shutoff_enable ? 0u : 1u;
        mod_shutoff_set(st->shutoff_enable ? 1 : 0);
        break;
    case 33:
        st->sd_fix_mode = cc_wrap_enum(st->sd_fix_mode, dir, 4);
        if (!mod_sd_fix_set(st->sd_fix_mode, st->wifi_uhs2_keep ? 1 : 0)) {
            st->sd_fix_mode = 0u;
            st->v2_err_flags |= 0x20u;
        }
        break;

    /* ---- Page 5: 系统与设置 (35..40) ---- */
    case 35:
        st->theme = cc_wrap_enum(st->theme, dir, 3);
        break;
    case 36:
        st->playback_lut_fix = st->playback_lut_fix ? 0u : 1u;
        mod_playback_lut_fix_set(st->playback_lut_fix ? 1 : 0);
        break;
    case 37:
        st->hires_ch1_lock = st->hires_ch1_lock ? 0u : 1u;
        mod_hires_ch1_lock_set(st->hires_ch1_lock);
        break;
    case 38:
        if (!is_set) return;
        cc_scan_sd_luts(st);
        cc_sd_load(st);
        return;
    case 39:
        if (!is_set) return;
        if (cc_sd_save(st))
            st->visible = CC_VIS_OFF;
        return;
    case 40:
        if (!is_set) return;
        cc_reset_all_factory(st);
        return;

    /* ---- Page 6: 实验性功能 · 谨慎启用 (42..45) ---- */
    case 42:
        st->af_boost_enable = st->af_boost_enable ? 0u : 1u;
        mod_af_boost_set(st->af_boost_enable ? 1 : 0);
        break;
    case 43:
        st->lidareye_enable = st->lidareye_enable ? 0u : 1u;
        mod_lidareye_set(st->lidareye_enable ? 1 : 0);
        break;
    case 44:
        st->wifi_uhs2_keep = st->wifi_uhs2_keep ? 0u : 1u;
        mod_sd_fix_set(st->sd_fix_mode, st->wifi_uhs2_keep ? 1 : 0);
        break;
    case 45:
        if (!is_set) return;
        st->af_boost_enable = 0u;
        st->lidareye_enable = 0u;
        st->wifi_uhs2_keep  = 0u;
        mod_af_boost_set(0);
        mod_lidareye_set(0);
        mod_sd_fix_set(st->sd_fix_mode, 0);
        st->toast_code = 3u;
        break;
    default:
        break;
    }
    st->sd_status = SD_STAT_DIRTY;
    st->active_hooks_cnt = (uint16_t)mod_hook_active_count();
    cc_dcache_range(CC_STATE_ADDR, sizeof(CcState), 1);
}

static uint32_t cc_open_tick_ms = 0u;

/* Called directly from Setup Menu item 0x01B5 (像素更新 -> 控制中心) @ 0x068596AE. */
void cc_open_from_setup_menu(void) {
    volatile CcState *st = cc_get_state();
    st->visible = CC_VIS_OFF;
    __asm__ volatile("dmb sy" ::: "memory");
    st->boot_checked = 1u;
    cc_scan_sd_luts(st);
    if (!st->sd_loaded_once)
        cc_sd_load(st);
    st->cursor = 0u;
    st->page = 0u;
    st->open_count++;
    cc_open_tick_ms = *(const volatile uint32_t *)(uintptr_t)0x08AB6394u;
    __asm__ volatile("dmb sy" ::: "memory");
    st->visible = CC_VIS_PANEL;
    cc_dcache_range(CC_STATE_ADDR, sizeof(CcState), 1);
}

int cc_fn_lut_select_handler(void) {
    volatile CcState *st = cc_get_state();
    if (st->visible != CC_VIS_OFF) {
        st->visible = CC_VIS_OFF;
        cc_dcache_range(CC_STATE_ADDR, sizeof(CcState), 1);
        return 1;
    }
    st->boot_checked = 1u;
    if (!st->sd_scanned)
        cc_scan_sd_luts(st);
    if (!st->sd_loaded_once)
        cc_sd_load(st);

    if (st->lut_hotkey == LUT_HK_STOCK)
        return 0;
    st->cursor = 0u;
    st->page = 0u;
    st->open_count++;
    __asm__ volatile("dmb sy" ::: "memory");
    st->visible = (st->lut_hotkey == LUT_HK_PANEL) ? CC_VIS_PANEL : CC_VIS_LUT_BAR;
    cc_dcache_range(CC_STATE_ADDR, sizeof(CcState), 1);
    return 1;
}

__attribute__((naked)) void cc_fn_lut_trampoline(void) {
    __asm__ volatile(
        "push {r0-r3, r4, lr}\n\t"
        "bl cc_fn_lut_select_handler\n\t"
        "cmp r0, #0\n\t"
        "pop {r0-r3, r4, lr}\n\t"
        "beq 1f\n\t"
        "ldr pc, =0x0686A0EB\n\t"
        "1:\n\t"
        "ldr ip, =0x06465A03\n\t"
        "blx ip\n\t"
        "ldr pc, =0x0686A079\n\t"
        ".ltorg\n\t"
    );
}

static void cc_boot_autoload_once(volatile CcState *st) {
    st->boot_checked = 1u;
    if (st->sd_loaded_once)
        return;
    fs_close_fn p_close = (fs_close_fn)(uintptr_t)FN_FS_CLOSE;
    for (uint32_t i = 0; i < 2u; ++i) {
        uint32_t fd = 0u;
        if (cc_fs_open_read(SD_CFG_PATHS[i], &fd)) {
            p_close(fd, 0u);
            if (!st->sd_scanned)
                cc_scan_sd_luts(st);
            if (cc_sd_load(st))
                return;
        }
    }
    /* No valid S5_CC.CFG yet: apply safe default boot set (4-mode video unlock + playback double-LUT fix) */
    cc_apply_all_modules(st);
}

void cc_key_hook(uint32_t *ev) {
    key_dispatch_fn orig_dispatch = (key_dispatch_fn)(uintptr_t)FN_KEY_DISPATCH;
    if (!ev) {
        orig_dispatch(ev);
        return;
    }
    volatile CcState *st = cc_get_state();
    if (!st->boot_checked && ev[1] == 1u)
        cc_boot_autoload_once(st);

    if (st->visible == CC_VIS_OFF) {
        orig_dispatch(ev);
        return;
    }

    uint32_t key = ev[0];
    uint32_t action = ev[1];

    if (action == 1u) {
        if (st->visible == CC_VIS_LUT_BAR) {
            if (key == KEY_LEFT) {
                cc_step_lut(st, -1);
            } else if (key == KEY_RIGHT) {
                cc_step_lut(st, +1);
            } else if (key == KEY_UP) {
                cc_step_lut(st, (st->sd_lut_count >= 10u) ? -10 : -1);
            } else if (key == KEY_DOWN) {
                cc_step_lut(st, (st->sd_lut_count >= 10u) ? +10 : +1);
            } else if (key == KEY_CENTER || key == KEY_SET || key == KEY_Q_MENU || key == KEY_PLAY) {
                st->visible = CC_VIS_OFF;
            }
        } else {
            if (key == KEY_UP) {
                st->cursor = cc_cursor_prev(st->cursor);
                st->page = st->cursor / CC_PAGE_ITEMS;
            } else if (key == KEY_DOWN) {
                st->cursor = cc_cursor_next(st->cursor);
                st->page = st->cursor / CC_PAGE_ITEMS;
            } else if (key == KEY_LEFT) {
                cc_adjust_item(st, -1, 0);
            } else if (key == KEY_RIGHT) {
                cc_adjust_item(st, +1, 0);
            } else if (key == KEY_CENTER || key == KEY_SET) {
                cc_adjust_item(st, +1, 1);
            } else if (key == KEY_Q_MENU || key == KEY_PLAY) {
                st->visible = CC_VIS_OFF;
            }
        }
        /* Request immediate GUI frame redraw so even static Setup Menu refreshes instantly! */
        commit_ui_fn p_commit = (commit_ui_fn)(uintptr_t)FN_COMMIT_UI;
        p_commit();
    }
}

#ifdef S5_MOD_BUILD
/* Native event 0x0F000002 packs key in low 16 bits, action in high 16:
 * 0=press, 1=repeat, 2=release. Firmware 0x0663EB5A maps raw left/right/up/down
 * to GUI 3/4/5/6 (software indices are 5/6/3/4). Bank +0x24 joystick input
 * uses the same GUI codes, or 0x5E..0x61 in the native special UI mode.
 * Preserve native raw-state processing; consume only the resulting UI input.
 */
static uint32_t cc_captured_gui_keys[4];

int cc_ui_event_hook(uint32_t event, uint32_t param, uint32_t extra) {
    (void)extra;
    volatile CcState *st = cc_get_state();
    if (event == 0x0F000010u)
        return st->visible != CC_VIS_OFF; /* Native auxiliary input; no background action. */
    if (event != 0x0F000002u)
        return 0; /* Redraw, timers and lifecycle events must keep flowing. */

    uint32_t gui_key = param & 0xFFFFu;
    uint32_t action = param >> 16;
    uint32_t mask = 1u << (gui_key & 31u);
    uint32_t *captured = gui_key < 128u ? &cc_captured_gui_keys[gui_key >> 5] : 0;
    if (st->visible == CC_VIS_OFF) {
        /* A new press belongs to stock UI. Some native keys emit no release,
         * so never leave a key blocked across a subsequent distinct press. */
        if (action == 0u) {
            if (captured) *captured &= ~mask;
            return 0;
        }
        if (captured && (*captured & mask)) {
            if (action == 2u) *captured &= ~mask;
            return 1; /* Consume the closing press's repeat/release tail. */
        }
        return 0;
    }

    if (captured) {
        if (action == 2u) *captured &= ~mask;
        else *captured |= mask;
    }
    if (action > 1u)
        return 1;

    uint32_t key;
    switch (gui_key) {
    case 3u: case 0x5Eu: key = KEY_LEFT; break;
    case 4u: case 0x5Fu: key = KEY_RIGHT; break;
    case 5u: case 0x60u: key = KEY_UP; break;
    case 6u: case 0x61u: key = KEY_DOWN; break;
    case 7u: case 0x48u: key = KEY_CENTER; break;
    case 8u: case 10u: key = KEY_PLAY; break; /* Playback or Delete/Back closes only. */
    default: return 1; /* Other keys cannot operate the menu under the panel. */
    }
    if (action == 1u && key != KEY_LEFT && key != KEY_RIGHT && key != KEY_UP && key != KEY_DOWN)
        return 1; /* Holding confirm/exit must not repeatedly activate items. */
    if (action == 0u && (key == KEY_CENTER || key == KEY_PLAY) && cc_open_tick_ms != 0u) {
        uint32_t now_ms = *(const volatile uint32_t *)(uintptr_t)0x08AB6394u;
        if (now_ms != 0u && (uint32_t)(now_ms - cc_open_tick_ms) < 200u)
            return 1; /* Prevent Setup SET key bounce from immediately toggling item 0. */
    }

    uint32_t ev[2] = { key, 1u };
    cc_key_hook(ev); /* Shared panel actions, with explicitly translated semantics. */
    return 1;
}

#define CC_MAX_TOUCH_REGIONS 64u
#define CC_REAR_TOUCH_W      640u
#define CC_REAR_TOUCH_H      480u
#define CC_TOUCH_DOWN        1u
#define CC_TOUCH_UP          2u
#define CC_TOUCH_MOVE        3u

enum {
    CC_TOUCH_NONE = 0u,
    CC_TOUCH_TAB,
    CC_TOUCH_ROW,
    CC_TOUCH_MINUS,
    CC_TOUCH_PLUS,
    CC_TOUCH_PAGE_PREV,
    CC_TOUCH_PAGE_NEXT,
    CC_TOUCH_CLOSE,
    CC_TOUCH_LUT_PREV,
    CC_TOUCH_LUT_NEXT,
    CC_TOUCH_LUT_STR,
    CC_TOUCH_LUT_CLOSE,
    CC_TOUCH_DIALOG_OK,
    CC_TOUCH_DIALOG_CANCEL
};

typedef struct {
    int16_t  x, y, w, h;
    uint16_t kind;
    uint16_t arg;
} CcTouchRegion;

static CcTouchRegion cc_touch_regions[CC_MAX_TOUCH_REGIONS];
static volatile uint32_t cc_touch_count = 0u;
static volatile uint32_t cc_touch_view_w = 0u;
static volatile uint32_t cc_touch_view_h = 0u;
static volatile uint32_t cc_touch_busy = 0u;
static uint8_t cc_touch_suppressed = 0u;
static uint8_t cc_confirm_reset = 0u;
static uint16_t cc_touch_down_kind = CC_TOUCH_NONE;
static uint16_t cc_touch_down_arg = 0u;

static void cc_touch_begin_frame(int32_t surf_w, int32_t surf_h) {
    if (__sync_lock_test_and_set(&cc_touch_busy, 1u) != 0u)
        return;
    cc_touch_count = 0u;
    cc_touch_view_w = (uint32_t)surf_w;
    cc_touch_view_h = (uint32_t)surf_h;
    __sync_lock_release(&cc_touch_busy);
}

static void cc_touch_add(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t kind, uint16_t arg) {
    if (w <= 0 || h <= 0)
        return;
    if (__sync_lock_test_and_set(&cc_touch_busy, 1u) != 0u)
        return;
    if (cc_touch_count < CC_MAX_TOUCH_REGIONS) {
        CcTouchRegion *r = &cc_touch_regions[cc_touch_count++];
        r->x = (int16_t)x;
        r->y = (int16_t)y;
        r->w = (int16_t)w;
        r->h = (int16_t)h;
        r->kind = kind;
        r->arg = arg;
    }
    __sync_lock_release(&cc_touch_busy);
}

static int cc_touch_hit_test(uint32_t rx, uint32_t ry, uint16_t *out_kind, uint16_t *out_arg) {
    *out_kind = CC_TOUCH_NONE;
    *out_arg = 0u;
    if (rx >= CC_REAR_TOUCH_W || ry >= CC_REAR_TOUCH_H)
        return 0;
    if (__sync_lock_test_and_set(&cc_touch_busy, 1u) != 0u)
        return 0;
    uint32_t vw = cc_touch_view_w ? cc_touch_view_w : 960u;
    uint32_t vh = cc_touch_view_h ? cc_touch_view_h : 640u;
    int32_t px = (int32_t)((rx * vw) / CC_REAR_TOUCH_W);
    int32_t py = (int32_t)((ry * vh) / CC_REAR_TOUCH_H);
    int found = 0;
    for (uint32_t i = cc_touch_count; i > 0u; --i) {
        const CcTouchRegion *r = &cc_touch_regions[i - 1u];
        if (px >= r->x && py >= r->y && px < r->x + r->w && py < r->y + r->h) {
            *out_kind = r->kind;
            *out_arg = r->arg;
            found = 1;
            break;
        }
    }
    __sync_lock_release(&cc_touch_busy);
    return found;
}

int cc_rear_touch_hook(uint16_t *packet) {
    if (!packet)
        return 0;
    volatile CcState *st = cc_get_state();
    uint32_t event = packet[4];
    int overlay = (st->visible != CC_VIS_OFF);
    int suppress = overlay || (event != CC_TOUCH_DOWN && cc_touch_suppressed);
    cc_touch_suppressed = (uint8_t)(suppress && event != CC_TOUCH_UP);
    if (!suppress)
        return 0;

    /* EVF eye sensor / LVF / non-960x640 HDMI nose guard */
    if (*(const volatile uint32_t *)(uintptr_t)0x0B14BFC0u != 0u ||
        (cc_touch_view_h != 0u && (cc_touch_view_w != 960u || cc_touch_view_h != 640u))) {
        cc_touch_down_kind = CC_TOUCH_NONE;
        return 1;
    }
    if (!overlay) {
        cc_touch_down_kind = CC_TOUCH_NONE;
        return 1;
    }

    uint16_t hit_kind = CC_TOUCH_NONE, hit_arg = 0u;
    cc_touch_hit_test(packet[0], packet[1], &hit_kind, &hit_arg);

    commit_ui_fn p_commit = (commit_ui_fn)(uintptr_t)FN_COMMIT_UI;
    int dirty = 0;

    if (event == CC_TOUCH_DOWN) {
        cc_touch_down_kind = hit_kind;
        cc_touch_down_arg = hit_arg;
        if (hit_kind == CC_TOUCH_ROW && st->visible == CC_VIS_PANEL &&
            st->page < CC_PAGE_COUNT && hit_arg < CC_PAGE_COUNTS[st->page]) {
            uint32_t idx = (uint32_t)st->page * CC_PAGE_ITEMS + hit_arg;
            if (idx < CC_ITEM_COUNT && st->cursor != idx) {
                st->cursor = (uint8_t)idx;
                dirty = 1;
            }
        }
    } else if (event == CC_TOUCH_MOVE) {
        if (cc_touch_down_kind == CC_TOUCH_ROW && hit_kind == CC_TOUCH_ROW &&
            st->visible == CC_VIS_PANEL && st->page < CC_PAGE_COUNT &&
            hit_arg < CC_PAGE_COUNTS[st->page]) {
            uint32_t idx = (uint32_t)st->page * CC_PAGE_ITEMS + hit_arg;
            if (idx < CC_ITEM_COUNT && st->cursor != idx) {
                st->cursor = (uint8_t)idx;
                dirty = 1;
            }
        }
    } else if (event == CC_TOUCH_UP) {
        uint16_t dk = cc_touch_down_kind;
        uint16_t da = cc_touch_down_arg;
        cc_touch_down_kind = CC_TOUCH_NONE;
        cc_touch_down_arg = 0u;
        if (dk != CC_TOUCH_NONE && hit_kind == dk) {
            if (hit_kind == CC_TOUCH_DIALOG_OK) {
                cc_confirm_reset = 0u;
                cc_reset_all_factory(st);
                dirty = 1;
            } else if (hit_kind == CC_TOUCH_DIALOG_CANCEL) {
                cc_confirm_reset = 0u;
                dirty = 1;
            } else if (hit_kind == CC_TOUCH_TAB) {
                cc_confirm_reset = 0u;
                uint32_t pg = (uint32_t)hit_arg % CC_PAGE_COUNT;
                st->page = (uint8_t)pg;
                st->cursor = (uint8_t)(pg * CC_PAGE_ITEMS);
                dirty = 1;
            } else if (hit_kind == CC_TOUCH_ROW && st->visible == CC_VIS_PANEL &&
                       st->page < CC_PAGE_COUNT && hit_arg < CC_PAGE_COUNTS[st->page]) {
                uint32_t idx = (uint32_t)st->page * CC_PAGE_ITEMS + hit_arg;
                if (idx == 40u) {
                    cc_confirm_reset = 1u;
                    dirty = 1;
                } else if (idx < CC_ITEM_COUNT) {
                    st->cursor = (uint8_t)idx;
                    cc_adjust_item(st, +1, 1);
                    dirty = 1;
                }
            } else if ((hit_kind == CC_TOUCH_MINUS || hit_kind == CC_TOUCH_PLUS) &&
                       hit_arg == da && hit_arg < CC_ITEM_COUNT &&
                       (hit_arg % CC_PAGE_ITEMS) < CC_PAGE_COUNTS[hit_arg / CC_PAGE_ITEMS]) {
                st->cursor = (uint8_t)hit_arg;
                st->page = (uint8_t)(hit_arg / CC_PAGE_ITEMS);
                cc_adjust_item(st, (hit_kind == CC_TOUCH_MINUS) ? -1 : +1, 0);
                dirty = 1;
            } else if (hit_kind == CC_TOUCH_PAGE_PREV) {
                uint32_t pg = (st->page == 0u) ? (CC_PAGE_COUNT - 1u) : (st->page - 1u);
                st->page = (uint8_t)pg;
                st->cursor = (uint8_t)(pg * CC_PAGE_ITEMS);
                dirty = 1;
            } else if (hit_kind == CC_TOUCH_PAGE_NEXT) {
                uint32_t pg = (st->page + 1u) % CC_PAGE_COUNT;
                st->page = (uint8_t)pg;
                st->cursor = (uint8_t)(pg * CC_PAGE_ITEMS);
                dirty = 1;
            } else if (hit_kind == CC_TOUCH_CLOSE || hit_kind == CC_TOUCH_LUT_CLOSE) {
                cc_confirm_reset = 0u;
                st->visible = CC_VIS_OFF;
                dirty = 1;
            } else if (hit_kind == CC_TOUCH_LUT_PREV) {
                cc_step_lut(st, -1);
                dirty = 1;
            } else if (hit_kind == CC_TOUCH_LUT_NEXT) {
                cc_step_lut(st, +1);
                dirty = 1;
            } else if (hit_kind == CC_TOUCH_LUT_STR) {
                st->lut_strength_idx = (uint8_t)((st->lut_strength_idx + 1u) % 5u);
                dirty = 1;
            }
        }
    }

    if (dirty) {
        cc_dcache_range(CC_STATE_ADDR, sizeof(CcState), 1);
        p_commit();
    }
    return 1;
}
#endif

static int32_t g_cc_vg_surf_h = 0;

static void cc_rect(int32_t surf_h, int32_t x, int32_t y_top, int32_t w, int32_t h, const uint32_t *col) {
    if (w <= 0 || h <= 0)
        return;
    int32_t flip_h = (g_cc_vg_surf_h > 0) ? g_cc_vg_surf_h : surf_h;
    vg_setfv_fn p_setfv = (vg_setfv_fn)(uintptr_t)FN_VG_SETFV;
    vg_clear_fn p_clear = (vg_clear_fn)(uintptr_t)FN_VG_CLEAR;
    p_setfv(VG_CLEAR_COLOR, 4, col);
    p_clear(x, flip_h - y_top - h, w, h);
}

static const uint32_t *cc_find_zh(uint16_t cp) {
    uint32_t lo = 0u, hi = CC_ZH_COUNT;
    while (lo < hi) {
        uint32_t mid = (lo + hi) >> 1;
        uint16_t m_cp = CC_ZH_GLYPHS[mid].cp;
        if (m_cp == cp)
            return CC_ZH_GLYPHS[mid].rows;
        if (m_cp < cp)
            lo = mid + 1u;
        else
            hi = mid;
    }
    return 0;
}

static void cc_draw_bits_row(vg_clear_fn p_clear, int32_t surf_h, int32_t cx, int32_t ry_top,
                             uint32_t bits, int32_t gw, int32_t scale) {
    int32_t flip_h = (g_cc_vg_surf_h > 0) ? g_cc_vg_surf_h : surf_h;
    int32_t c = 0;
    while (c < gw) {
        while (c < gw && !(bits & (1u << (gw - 1 - c))))
            ++c;
        if (c >= gw)
            break;
        int32_t start = c;
        while (c < gw && (bits & (1u << (gw - 1 - c))))
            ++c;
        p_clear(cx + start * scale, flip_h - ry_top - scale, (c - start) * scale, scale);
    }
}

static void cc_text(int32_t surf_h, int32_t x, int32_t y_top, int32_t scale,
                    const char *s, const uint32_t *col) {
    vg_setfv_fn p_setfv = (vg_setfv_fn)(uintptr_t)FN_VG_SETFV;
    vg_clear_fn p_clear = (vg_clear_fn)(uintptr_t)FN_VG_CLEAR;
    p_setfv(VG_CLEAR_COLOR, 4, col);

    const uint8_t *p = (const uint8_t *)s;
    int32_t cx = x;
    while (*p) {
        uint32_t cp;
        if (p[0] < 0x80u) {
            cp = p[0];
            p += 1;
        } else if ((p[0] & 0xE0u) == 0xC0u && p[1]) {
            cp = ((uint32_t)(p[0] & 0x1Fu) << 6) | (p[1] & 0x3Fu);
            p += 2;
        } else if ((p[0] & 0xF0u) == 0xE0u && p[1] && p[2]) {
            cp = ((uint32_t)(p[0] & 0x0Fu) << 12) | ((uint32_t)(p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu);
            p += 3;
        } else {
            p += 1;
            continue;
        }

        if (cp >= 0x20u && cp <= 0x7Eu) {
            const uint16_t *rows = CC_ASCII_GLYPHS[cp - 0x20u];
            for (int32_t r = 0; r < CC_FONT_H; ++r) {
                uint32_t bits = rows[r];
                if (bits)
                    cc_draw_bits_row(p_clear, surf_h, cx, y_top + r * scale, bits, CC_FONT_ASCII_W, scale);
            }
            cx += CC_FONT_ASCII_W * scale;
        } else if (cp >= 0x80u && cp <= 0xFFFFu) {
            const uint32_t *rows = cc_find_zh((uint16_t)cp);
            if (rows) {
                for (int32_t r = 0; r < CC_FONT_H; ++r) {
                    uint32_t bits = rows[r];
                    if (bits)
                        cc_draw_bits_row(p_clear, surf_h, cx, y_top + r * scale, bits, CC_FONT_CJK_W, scale);
                }
            }
            cx += (CC_FONT_CJK_W + 1) * scale;
        }
    }
}

static void cc_append_ascii(char *dst, uint32_t *pos, const char *s) {
    while (*s) dst[(*pos)++] = *s++;
}

static void cc_append_u(char *dst, uint32_t *pos, uint32_t v) {
    char tmp[12];
    cc_fmt_uint(tmp, v);
    cc_append_ascii(dst, pos, tmp);
}

static void cc_render_overlay(volatile CcState *st, int32_t surf_w, int32_t surf_h) {
    const uint32_t *accent = COL_ACCENT[st->theme < 3u ? st->theme : 0u];
    uint32_t page = (st->cursor / CC_PAGE_ITEMS) % CC_PAGE_COUNT;
    st->page = (uint8_t)page;

    /* Full-screen pure-black Panasonic Lumix S5/S5D menu canvas (#000000) */
    cc_rect(surf_h, 0, 0, surf_w, surf_h, COL_BG);

    /* Top Header Bar (y=0..50, #0A0A0C + #3C3C3C divider) */
    cc_rect(surf_h, 0, 0, surf_w, 50, COL_HEADER);
    cc_rect(surf_h, 0, 50, surf_w, 1, COL_BORDER);
    cc_rect(surf_h, 14, 12, 6, 26, accent);
    cc_text(surf_h, 28, 13, 1, "控制中心", COL_WHITE);

    static const char *const PAGE_TITLES[CC_PAGE_COUNT] = {
        "视频画质", "拍照与计算", "LUT 与胶片", "闪光与音效", "监看与硬件", "系统与设置", "实验性功能 · 谨慎启用"
    };
    cc_text(surf_h, 128, 13, 1, PAGE_TITLES[page], (page == 6u) ? COL_AMBER : accent);

    const char *sd_str = "[无SD]";
    const uint32_t *sd_bg = COL_PILL_OFF;
    const uint32_t *sd_fg = COL_WHITE;
    int32_t sd_w = 88;
    if (st->sd_status == SD_STAT_SAVED) {
        sd_str = "[已保存]"; sd_bg = COL_GREEN; sd_fg = COL_DARK_TXT; sd_w = 104;
    } else if (st->sd_status == SD_STAT_LOADED) {
        sd_str = "[已加载]"; sd_bg = COL_GREEN; sd_fg = COL_DARK_TXT; sd_w = 104;
    } else if (st->sd_status == SD_STAT_DIRTY) {
        sd_str = "[未保存]"; sd_bg = COL_AMBER; sd_fg = COL_DARK_TXT; sd_w = 104;
    } else if (st->sd_status == SD_STAT_SAVE_FAILED) {
        sd_str = "[保存失败]"; sd_bg = COL_RED; sd_w = 124;
    }
    int32_t stat_x = surf_w - 418;
    cc_rect(surf_h, stat_x, 11, sd_w, 28, sd_bg);
    cc_text(surf_h, stat_x + 8, 13, 1, sd_str, sd_fg);

    char num_buf[16];
    cc_fmt_uint(num_buf, st->sd_lut_count);
    cc_text(surf_h, surf_w - 282, 13, 1, "LUT:", COL_MUTED);
    cc_text(surf_h, surf_w - 234, 13, 1, num_buf, accent);

    uint32_t active_hk = mod_hook_active_count();
    st->active_hooks_cnt = (uint16_t)active_hk;
    cc_fmt_uint(num_buf, active_hk);
    cc_text(surf_h, surf_w - 196, 13, 1, "H:", COL_MUTED);
    cc_text(surf_h, surf_w - 170, 13, 1, num_buf, accent);

    char pg_str[8] = { (char)('1' + page), '/', (char)('0' + CC_PAGE_COUNT), '\0' };
    cc_text(surf_h, surf_w - 122, 13, 1, pg_str, COL_MUTED);

    /* Top-right Touch Close Pill [ X ] */
    cc_rect(surf_h, surf_w - 72, 9, 58, 32, COL_PILL_OFF);
    cc_rect(surf_h, surf_w - 72, 9, 58, 1, COL_BORDER);
    cc_text(surf_h, surf_w - 50, 13, 1, "X", COL_WHITE);
#ifdef S5_MOD_BUILD
    cc_touch_add(surf_w - 82, 0, 82, 50, CC_TOUCH_CLOSE, 0u);
#endif

    /* Left Category Rail (x=0..176, y=51..584) */
    int32_t rail_w = 176;
    cc_rect(surf_h, 0, 51, rail_w, surf_h - 105, COL_RAIL);
    cc_rect(surf_h, rail_w, 51, 1, surf_h - 105, COL_BORDER);

    static const char *const TAB_NAMES[CC_PAGE_COUNT] = {
        "1 视频", "2 拍照", "3 LUT", "4 闪光", "5 监看", "6 系统", "7 实验"
    };
    int32_t tab_y0  = 56;
    int32_t tab_h   = 58;
    int32_t tab_gap = 64;
    for (uint32_t t = 0u; t < CC_PAGE_COUNT; ++t) {
        int32_t ty = tab_y0 + (int32_t)t * tab_gap;
        int is_cur = (t == page);
        const uint32_t *tab_acc = (t == 6u) ? COL_AMBER : accent;
        cc_rect(surf_h, 6, ty, rail_w - 12, tab_h, is_cur ? COL_PILL_OFF : COL_RAIL);
        if (is_cur) {
            cc_rect(surf_h, 6, ty, 6, tab_h, tab_acc);
            cc_rect(surf_h, 6, ty + tab_h - 1, rail_w - 12, 1, COL_BORDER);
        }
        cc_text(surf_h, 22, ty + 16, 1, TAB_NAMES[t], is_cur ? tab_acc : (t == 6u ? COL_AMBER : COL_MUTED));
#ifdef S5_MOD_BUILD
        cc_touch_add(0, ty, rail_w, tab_h, CC_TOUCH_TAB, (uint16_t)t);
#endif
    }

    /* Left Rail Bottom Touch Paging Arrows (< / >) */
    cc_rect(surf_h, 8, 512, 76, 56, COL_ROW_ALT);
    cc_rect(surf_h, 8, 512, 76, 1, COL_BORDER);
    cc_text(surf_h, 38, 528, 1, "<", COL_WHITE);
    cc_rect(surf_h, 92, 512, 76, 56, COL_ROW_ALT);
    cc_rect(surf_h, 92, 512, 76, 1, COL_BORDER);
    cc_text(surf_h, 122, 528, 1, ">", COL_WHITE);
#ifdef S5_MOD_BUILD
    cc_touch_add(4, 510, 82, 60, CC_TOUCH_PAGE_PREV, 0u);
    cc_touch_add(90, 510, 82, 60, CC_TOUCH_PAGE_NEXT, 0u);
#endif

    static const char *const BUILTIN_LABELS[5] = {
        "关闭 (纯V-Log)", "机内 1 (LUT1)", "机内 2 (LUT2)", "机内 3 (LUT3)", "机内 4 (LUT4)"
    };
    static const char *const VID_V2_LABELS[3]  = { "原厂模式", "稳定4档(6K)", "全量电影(True24p)" };
    static const char *const SCOPE_LABELS[3]   = { "关闭", "24p/25p 宽银幕", "含高帧 48/50/60p" };
    static const char *const BITRATE_LABELS[3] = { "原厂 200M", "250 Mbps", "265 Mbps (高码率)" };
    static const char *const HDMI_LABELS[3]    = { "原厂限制", "不断流+无限时", "1080p不断流" };
    static const char *const LVND_LABELS[5]    = { "关闭", "ND2 (-1EV)", "ND4 (-2EV)", "ND8 (-3EV)", "ND16 (-4EV)" };
    static const char *const DISO_LABELS[3]    = { "自动切换", "锁定低增益(LCG)", "锁定高增益(HCG)" };
    static const char *const LANG_LABELS[5]    = { "原厂设置", "简体中文", "繁體中文", "日本語", "English" };
    static const char *const TL_LABELS[3]      = { "关闭", "快门优先 (最长30s)", "ISO 优先" };
    static const char *const BIND_LABELS[3]    = { "跟随全局", "仅V-Log/HLG", "按格调独立绑定" };
    static const char *const STR_LABELS[5]     = { "100% 全强度", "75% 融合", "50% 柔和", "25% 轻度", "0% 旁通" };
    static const char *const HK_LABELS[4]      = { "关闭 (原厂)", "Fn: 实时选LUT", "Fn: 打开面板", "Q键滤镜接管" };
    static const char *const FMT_LABELS[4]     = { "关闭", "HSP转HIF", "S5改S5M2", "实况照片 3s" };
    static const char *const DECO_LABELS[3]    = { "关闭", "胶片互斥模式", "日期画框水印" };
    static const char *const TTL_LABELS[4]     = { "原厂关闭", "自适应闪光", "稳妥单闪", "双闪提速" };
    static const char *const F120_LABELS[4]    = { "关闭 (60p)", "EVF 120fps", "DFD 120fps", "仅对焦 120fps" };
    static const char *const SND_LABELS[3]     = { "原厂提示音", "静音对焦音", "SD自定义音效" };
    static const char *const WFM_LABELS[3]     = { "关闭", "硬件波形图 WFM", "矢量示波器 VSC" };
    static const char *const WPOS_LABELS[5]    = { "右下 / 中", "左下 / 中", "右上 / 中", "左上 / 中", "右下 / 大图" };
    static const char *const CHUD_LABELS[4]    = { "关闭", "红框 + 引导线", "顶部 NTC 温度", "底部 NTC 温度" };
    static const char *const ASP_LABELS[6]     = { "无", "2.39:1 宽幕", "9:16 竖屏", "双框线", "16:9", "4:5" };
    static const char *const SDFIX_LABELS[4]   = { "关闭 (原厂)", "标准提速 (400mA)", "高速防卡 (600mA)", "极限防卡 (800mA)" };
    static const char *const THEME_LABELS[3]   = { "原厂琥珀", "机内青蓝", "幽谷翠绿" };

    static const char *const ROW_NAMES[CC_ITEM_COUNT] = {
        /* P0 视频 (7) */
        "视频格式解锁", "宽银幕画幅比", "ALL-I 帧内编码", "S&Q 10-bit 1080",
        "HEVC 高码率", "HDMI 与录制时长", "Cinema Mode 零处理",
        /* P1 拍照 (5) */
        "手持高像素 96MP", "实时电子减光 ND", "延时摄影 AE 优先", "双原生 ISO 锁定",
        "机身语言包切换", "", "",
        /* P2 LUT (7) */
        "实时 LUT 槽位", "按格调绑定 LUT", "LUT 混合强度", "LUT 快捷键映射",
        "机内格式工厂", "胶片与日期水印", "全局照片格调通用",
        /* P3 闪光 (7) */
        "TTL 闪光降延迟", "插灯自动 120fps", "M 档连拍提速", "副厂旧灯兼容",
        "Fn2 闪光实时预览", "相机提示音与音效", "自定义菜单背景",
        /* P4 监看 (6) */
        "硬件波形图 / 矢量", "波形位置与尺寸", "电影监看 HUD", "安全框比例引导",
        "关机合幕保护", "SD/相册卡顿修复", "",
        /* P5 系统 (6) */
        "控制中心配色主题", "回放双 LUT 修复", "96MP 防掉帧保护", "重扫 SD 卡与配置",
        "保存配置并退出", "恢复原厂全撤回", "",
        /* P6 实验性功能 (4, 底部留白+免责声明) */
        "AI 对焦追焦增强", "LiDAR 跟焦开关", "Wi-Fi 保持 UHS-II", "一键关闭全部实验项",
        "", "", ""
    };

    /* Right Main List Area (x=184..surf_w-22, y=56..570) */
    int32_t row_x = rail_w + 8;
    int32_t row_w = surf_w - rail_w - 28;
    int32_t row_y0 = 56;
    int32_t row_h = 68;
    int32_t row_gap = 74;

    char dyn_label[40];
    uint32_t start_idx = page * CC_PAGE_ITEMS;
    uint32_t page_n = CC_PAGE_COUNTS[page];
    for (uint32_t row = 0; row < page_n; ++row) {
        uint32_t i = start_idx + row;
        int32_t ry = row_y0 + (int32_t)row * row_gap;
        int selected = (st->cursor == i);
        const uint32_t *row_bg = selected ? accent : ((row & 1u) ? COL_ROW_ALT : COL_ROW_EVEN);
        cc_rect(surf_h, row_x, ry, row_w, row_h, row_bg);
        if (!selected)
            cc_rect(surf_h, row_x, ry + row_h - 1, row_w, 1, COL_BORDER);

        cc_text(surf_h, row_x + 16, ry + 20, 1, ROW_NAMES[i], selected ? COL_DARK_TXT : COL_WHITE);
#ifdef S5_MOD_BUILD
        cc_touch_add(row_x, ry, row_w, row_h, CC_TOUCH_ROW, (uint16_t)row);
#endif

        const char *val_str = "";
        const uint32_t *pill_col = COL_PILL_OFF;
        const uint32_t *txt_col = COL_WHITE;

        switch (i) {
        case 0:
            val_str = VID_V2_LABELS[st->video_unlock_v2 < 3u ? st->video_unlock_v2 : 0u];
            pill_col = st->video_unlock_v2 ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->video_unlock_v2 ? COL_DARK_TXT : COL_WHITE;
            break;
        case 1:
            val_str = SCOPE_LABELS[st->cinemascope_mode < 3u ? st->cinemascope_mode : 0u];
            pill_col = st->cinemascope_mode ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->cinemascope_mode ? COL_DARK_TXT : COL_WHITE;
            break;
        case 2:
            val_str = st->alli_enable ? "开启 (NTSC 13档)" : "关闭";
            pill_col = st->alli_enable ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->alli_enable ? COL_DARK_TXT : COL_WHITE;
            break;
        case 3:
            val_str = st->sq_10bit_enable ? "开启 (10-bit S&Q)" : "关闭";
            pill_col = st->sq_10bit_enable ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->sq_10bit_enable ? COL_DARK_TXT : COL_WHITE;
            break;
        case 4:
            val_str = BITRATE_LABELS[st->hevc_bitrate < 3u ? st->hevc_bitrate : 0u];
            pill_col = st->hevc_bitrate ? COL_AMBER : COL_PILL_OFF;
            txt_col = st->hevc_bitrate ? COL_DARK_TXT : COL_WHITE;
            break;
        case 5:
            val_str = HDMI_LABELS[st->video_unlock < 3u ? st->video_unlock : 0u];
            pill_col = st->video_unlock ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->video_unlock ? COL_DARK_TXT : COL_WHITE;
            break;
        case 6:
            val_str = st->cinema_mode ? "开启 (零锐化零降噪)" : "关闭";
            pill_col = st->cinema_mode ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->cinema_mode ? COL_DARK_TXT : COL_WHITE;
            break;

        case 7:
            val_str = st->hhrs_enable ? "开启 (8帧防抖 60s)" : "关闭";
            pill_col = st->hhrs_enable ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->hhrs_enable ? COL_DARK_TXT : COL_WHITE;
            break;
        case 8:
            val_str = LVND_LABELS[st->lvcnd_stops < 5u ? st->lvcnd_stops : 0u];
            pill_col = st->lvcnd_stops ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->lvcnd_stops ? COL_DARK_TXT : COL_WHITE;
            break;
        case 9:
            val_str = TL_LABELS[st->timelaps_ae < 3u ? st->timelaps_ae : 0u];
            pill_col = st->timelaps_ae ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->timelaps_ae ? COL_DARK_TXT : COL_WHITE;
            break;
        case 10:
            val_str = DISO_LABELS[st->dualiso_mode < 3u ? st->dualiso_mode : 0u];
            pill_col = st->dualiso_mode ? accent : COL_PILL_OFF;
            txt_col = st->dualiso_mode ? COL_DARK_TXT : COL_WHITE;
            break;
        case 11:
            if (st->cn_lang_mode < 5u) {
                val_str = LANG_LABELS[st->cn_lang_mode];
            } else {
                uint32_t pos = 0u;
                cc_append_ascii(dyn_label, &pos, "语言 #");
                cc_append_u(dyn_label, &pos, st->cn_lang_mode);
                dyn_label[pos] = '\0';
                val_str = dyn_label;
            }
            pill_col = st->cn_lang_mode ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->cn_lang_mode ? COL_DARK_TXT : COL_WHITE;
            break;

        case 14:
            if (st->sd_lut_err) {
                val_str = "SD加载失败"; pill_col = COL_RED; txt_col = COL_WHITE;
            } else if (st->sd_lut_active >= 1u) {
                uint32_t pos = 0u;
                dyn_label[pos++] = 'S'; dyn_label[pos++] = 'D';
                uint32_t idx = st->sd_lut_active;
                if (idx >= 100u) dyn_label[pos++] = '1';
                dyn_label[pos++] = (char)('0' + (idx / 10u) % 10u);
                dyn_label[pos++] = (char)('0' + (idx % 10u));
                dyn_label[pos++] = ':'; dyn_label[pos++] = ' ';
                cc_strcpy_n(dyn_label + pos, (const char *)st->active_label, 19u);
                val_str = dyn_label; pill_col = COL_GREEN; txt_col = COL_DARK_TXT;
            } else {
                uint32_t slot = cc_get_builtin_slot();
                val_str = BUILTIN_LABELS[slot];
                pill_col = (slot != 0u) ? COL_GREEN : COL_PILL_OFF;
                txt_col = (slot != 0u) ? COL_DARK_TXT : COL_WHITE;
            }
            break;
        case 15:
            val_str = BIND_LABELS[st->lut_style_bind < 3u ? st->lut_style_bind : 0u];
            pill_col = st->lut_style_bind ? accent : COL_PILL_OFF;
            txt_col = st->lut_style_bind ? COL_DARK_TXT : COL_WHITE;
            break;
        case 16:
            val_str = STR_LABELS[st->lut_strength_idx < 5u ? st->lut_strength_idx : 0u];
            pill_col = (st->lut_strength_idx < 4u) ? COL_GREEN : COL_PILL_OFF;
            txt_col = (st->lut_strength_idx < 4u) ? COL_DARK_TXT : COL_WHITE;
            break;
        case 17: {
            uint8_t k = st->qmenu_lut_hijack ? 3u : (st->lut_hotkey <= LUT_HK_PANEL ? st->lut_hotkey : LUT_HK_BAR);
            val_str = HK_LABELS[k];
            pill_col = (k == 0u) ? COL_PILL_OFF : COL_GREEN;
            txt_col = (k == 0u) ? COL_WHITE : COL_DARK_TXT;
            break;
        }
        case 18:
            val_str = FMT_LABELS[st->fmtfac_mode < 4u ? st->fmtfac_mode : 0u];
            pill_col = st->fmtfac_mode ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->fmtfac_mode ? COL_DARK_TXT : COL_WHITE;
            break;
        case 19:
            val_str = DECO_LABELS[st->film_deco_mode < 3u ? st->film_deco_mode : 0u];
            pill_col = (st->film_deco_mode == 1u) ? COL_AMBER : (st->film_deco_mode ? COL_GREEN : COL_PILL_OFF);
            txt_col = st->film_deco_mode ? COL_DARK_TXT : COL_WHITE;
            break;
        case 20:
            val_str = st->lut_all_styles ? "全部照片格调生效" : "仅V-Log/自定义";
            pill_col = st->lut_all_styles ? COL_GREEN : accent;
            txt_col = COL_DARK_TXT;
            break;

        case 21:
            val_str = TTL_LABELS[st->ttl_mode < 4u ? st->ttl_mode : 0u];
            pill_col = st->ttl_mode ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->ttl_mode ? COL_DARK_TXT : COL_WHITE;
            break;
        case 22:
            val_str = F120_LABELS[st->flash120_mode < 4u ? st->flash120_mode : 0u];
            pill_col = st->flash120_mode ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->flash120_mode ? COL_DARK_TXT : COL_WHITE;
            break;
        case 23:
            val_str = st->mburst_enable ? "开启 (全速 6.66fps)" : "关闭";
            pill_col = st->mburst_enable ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->mburst_enable ? COL_DARK_TXT : COL_WHITE;
            break;
        case 24:
            val_str = st->ttl_compat ? "开启 (无跳闪兼容)" : "标准 (支持跳闪)";
            pill_col = st->ttl_compat ? COL_AMBER : COL_PILL_OFF;
            txt_col = st->ttl_compat ? COL_DARK_TXT : COL_WHITE;
            break;
        case 25:
            val_str = st->fn2_preview ? "开启 Fn2 预览" : "关闭";
            pill_col = st->fn2_preview ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->fn2_preview ? COL_DARK_TXT : COL_WHITE;
            break;
        case 26:
            val_str = SND_LABELS[st->sound_mode < 3u ? st->sound_mode : 0u];
            pill_col = st->sound_mode ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->sound_mode ? COL_DARK_TXT : COL_WHITE;
            break;
        case 27:
            if (st->menu_bg_err == 1u) {
                val_str = "缺 MENU_BG.BIN"; pill_col = COL_RED;
            } else if (st->menu_bg_err == 2u) {
                val_str = "RAM守卫冲突"; pill_col = COL_RED;
            } else {
                val_str = st->menu_bg ? "已加载背景+配色" : "关闭";
                pill_col = st->menu_bg ? COL_GREEN : COL_PILL_OFF;
                txt_col = st->menu_bg ? COL_DARK_TXT : COL_WHITE;
            }
            break;

        case 28:
            val_str = WFM_LABELS[st->wfm_mode < 3u ? st->wfm_mode : 0u];
            pill_col = st->wfm_mode ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->wfm_mode ? COL_DARK_TXT : COL_WHITE;
            break;
        case 29:
            val_str = WPOS_LABELS[st->wfm_pos_sz < 5u ? st->wfm_pos_sz : 0u];
            pill_col = accent; txt_col = COL_DARK_TXT;
            break;
        case 30:
            val_str = CHUD_LABELS[st->cinhud_mode < 4u ? st->cinhud_mode : 0u];
            pill_col = st->cinhud_mode ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->cinhud_mode ? COL_DARK_TXT : COL_WHITE;
            break;
        case 31:
            val_str = ASP_LABELS[st->cinhud_aspect < 6u ? st->cinhud_aspect : 0u];
            pill_col = st->cinhud_aspect ? accent : COL_PILL_OFF;
            txt_col = st->cinhud_aspect ? COL_DARK_TXT : COL_WHITE;
            break;
        case 32:
            val_str = st->shutoff_enable ? "开启 (电检+合幕)" : "关闭";
            pill_col = st->shutoff_enable ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->shutoff_enable ? COL_DARK_TXT : COL_WHITE;
            break;
        case 33:
            val_str = SDFIX_LABELS[st->sd_fix_mode < 4u ? st->sd_fix_mode : 0u];
            pill_col = st->sd_fix_mode ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->sd_fix_mode ? COL_DARK_TXT : COL_WHITE;
            break;

        case 35:
            val_str = THEME_LABELS[st->theme < 3u ? st->theme : 0u];
            pill_col = accent; txt_col = COL_DARK_TXT;
            break;
        case 36:
            val_str = st->playback_lut_fix ? "开启 (防双叠过曝)" : "关闭 (原厂)";
            pill_col = st->playback_lut_fix ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->playback_lut_fix ? COL_DARK_TXT : COL_WHITE;
            break;
        case 37:
            val_str = st->hires_ch1_lock ? "开启 (稳态保护)" : "关闭";
            pill_col = st->hires_ch1_lock ? COL_GREEN : COL_PILL_OFF;
            txt_col = st->hires_ch1_lock ? COL_DARK_TXT : COL_WHITE;
            break;
        case 38:
            val_str = "[按SET重扫SD]"; pill_col = accent; txt_col = COL_DARK_TXT;
            break;
        case 39:
            val_str = "[保存配置退出]"; pill_col = COL_GREEN; txt_col = COL_DARK_TXT;
            break;
        case 40:
            val_str = "[一键恢复原厂]"; pill_col = COL_RED; txt_col = COL_WHITE;
            break;
        case 42:
            val_str = st->af_boost_enable ? "开启 [实验·谨慎]" : "关闭";
            pill_col = st->af_boost_enable ? COL_AMBER : COL_PILL_OFF;
            txt_col = st->af_boost_enable ? COL_DARK_TXT : COL_WHITE;
            break;
        case 43:
            val_str = st->lidareye_enable ? "开启 [实验·谨慎]" : "关闭";
            pill_col = st->lidareye_enable ? COL_AMBER : COL_PILL_OFF;
            txt_col = st->lidareye_enable ? COL_DARK_TXT : COL_WHITE;
            break;
        case 44:
            val_str = st->wifi_uhs2_keep ? "开启 [实验·谨慎]" : "关闭";
            pill_col = st->wifi_uhs2_keep ? COL_AMBER : COL_PILL_OFF;
            txt_col = st->wifi_uhs2_keep ? COL_DARK_TXT : COL_WHITE;
            break;
        case 45:
            val_str = "[按SET全部关闭]";
            pill_col = COL_RED; txt_col = COL_WHITE;
            break;
        default:
            break;
        }

        int32_t row_pill_h = 40;
        int32_t row_pill_w = 276;
        int32_t row_pill_x = row_x + row_w - row_pill_w - 58;
        int32_t row_pill_y = ry + (row_h - row_pill_h) / 2;
        if (selected) {
            /* Highlighted row gets solid Lumix dark pill + native < > steppers (48px touch) */
            cc_rect(surf_h, row_pill_x - 46, row_pill_y, 40, row_pill_h, COL_HEADER);
            cc_text(surf_h, row_pill_x - 32, row_pill_y + 7, 1, "<", accent);
            cc_rect(surf_h, row_pill_x, row_pill_y, row_pill_w, row_pill_h, COL_BG);
            cc_text(surf_h, row_pill_x + 12, row_pill_y + 7, 1, val_str, COL_WHITE);
            cc_rect(surf_h, row_pill_x + row_pill_w + 6, row_pill_y, 40, row_pill_h, COL_HEADER);
            cc_text(surf_h, row_pill_x + row_pill_w + 20, row_pill_y + 7, 1, ">", accent);
#ifdef S5_MOD_BUILD
            cc_touch_add(row_pill_x - 50, ry, 48, row_h, CC_TOUCH_MINUS, (uint16_t)i);
            cc_touch_add(row_pill_x + row_pill_w + 2, ry, 52, row_h, CC_TOUCH_PLUS, (uint16_t)i);
#endif
        } else {
            int32_t np_x = row_x + row_w - row_pill_w - 14;
            cc_rect(surf_h, np_x, row_pill_y, row_pill_w, row_pill_h, pill_col);
            cc_text(surf_h, np_x + 12, row_pill_y + 7, 1, val_str, txt_col);
        }
    }

    /* Non-selectable disclaimer panel in open space on Page 7 (Experimental) */
    if (page == 6u) {
        int32_t dy = row_y0 + (int32_t)page_n * row_gap + 14;
        int32_t dh = 140;
        cc_rect(surf_h, row_x, dy, row_w, dh, COL_HEADER);
        cc_rect(surf_h, row_x, dy, row_w, 1, COL_BORDER);
        cc_rect(surf_h, row_x, dy + dh - 1, row_w, 1, COL_BORDER);
        cc_rect(surf_h, row_x, dy, 6, dh, COL_AMBER);
        cc_text(surf_h, row_x + 22, dy + 28, 1, "免责声明: 本页为实验性功能，未经全量实机标定", COL_AMBER);
        cc_text(surf_h, row_x + 22, dy + 78, 1, "默认保持关闭，启用风险自负，异常可一键关闭", COL_WHITE);
    }

    /* Proportional Panasonic Scrollbar (right edge) */
    int32_t sb_x = surf_w - 14, sb_y = 56, sb_h = 512;
    int32_t thumb_h = sb_h / CC_PAGE_COUNT;
    cc_rect(surf_h, sb_x, sb_y, 6, sb_h, COL_SCROLL_TR);
    cc_rect(surf_h, sb_x, sb_y + (int32_t)page * thumb_h, 6, thumb_h, COL_MUTED);

    /* Bottom Key-Legend Bar (y=586..640) */
    cc_rect(surf_h, 0, 586, surf_w, 54, COL_HEADER);
    cc_rect(surf_h, 0, 586, surf_w, 1, COL_BORDER);
    if (st->toast_code == 1u) {
        cc_text(surf_h, 20, 600, 1, "提示: Spektr 与 LUT 互斥，已自动关闭实时 LUT", COL_AMBER);
    } else if (st->toast_code == 2u) {
        cc_text(surf_h, 20, 600, 1, "已原子回滚全部动态 Hook，当前 100% 恢复原厂固件状态", COL_GREEN);
    } else if (st->toast_code == 3u) {
        cc_text(surf_h, 20, 600, 1, "已安全关闭全部实验性功能并回滚对应 Hook", COL_GREEN);
    } else if (st->toast_code == 4u) {
        cc_text(surf_h, 20, 600, 1, "免责声明: 实验功能按现状提供，使用风险由用户自行承担", COL_RED);
    } else if (st->cursor >= 21u && st->cursor <= 24u) {
        cc_text(surf_h, 20, 600, 1, "注意: 开启 HSS 高速同步时请切回 TTL 原厂关闭以防过曝", COL_AMBER);
    } else if (page == 6u) {
        cc_text(surf_h, 20, 600, 1, "免责声明: 本页均为实验性功能，请谨慎启用，风险自负", COL_AMBER);
    } else {
        cc_text(surf_h, 20, 600, 1, "点按/按键: 选行与切换   左右<>: 调值   SET: 确认/透明度   回放: 退出", COL_MUTED);
    }

    /* Modal Confirmation Dialog (80% black scrim + centered confirmation box for Factory Reset touch) */
    if (cc_confirm_reset) {
        cc_rect(surf_h, 0, 0, surf_w, surf_h, COL_SCRIM);
        int32_t dw = 500, dh = 210;
        int32_t dx = (surf_w - dw) / 2, dy = (surf_h - dh) / 2;
        cc_rect(surf_h, dx - 2, dy - 2, dw + 4, dh + 4, COL_BORDER);
        cc_rect(surf_h, dx, dy, dw, dh, COL_BG);
        cc_rect(surf_h, dx, dy, dw, 4, COL_RED);
        cc_text(surf_h, dx + 26, dy + 22, 1, "恢复原厂确认", COL_RED);
        cc_text(surf_h, dx + 26, dy + 66, 1, "确定要原子回滚所有补丁并恢复原厂吗?", COL_WHITE);
        cc_rect(surf_h, dx + 44, dy + 132, 180, 52, COL_ROW_ALT);
        cc_rect(surf_h, dx + 44, dy + 132, 180, 1, COL_BORDER);
        cc_text(surf_h, dx + 106, dy + 146, 1, "取消", COL_WHITE);
        cc_rect(surf_h, dx + 276, dy + 132, 180, 52, COL_RED);
        cc_text(surf_h, dx + 322, dy + 146, 1, "确认恢复", COL_WHITE);
#ifdef S5_MOD_BUILD
        cc_touch_add(dx + 40, dy + 128, 188, 60, CC_TOUCH_DIALOG_CANCEL, 0u);
        cc_touch_add(dx + 272, dy + 128, 188, 60, CC_TOUCH_DIALOG_OK, 0u);
#endif
    }
}

static void cc_render_hud_overlay(volatile CcState *st, int32_t surf_w, int32_t surf_h) {
    /* Draw live Cinema HUD guides / NTC bar / WFM graticule when menu panel is closed */
    if (st->cinhud_mode > 0u) {
        uint8_t rec = 0u;
        uint16_t mv = 7800u;
        int16_t main_c10 = 350, body_c10 = 330;
        uint32_t rec_s = 0u;
        mod_cinhud_sample(&rec, &mv, &main_c10, &body_c10, &rec_s);

        if (rec) {
            cc_rect(surf_h, 0, 0, surf_w, 5, COL_RED);
            cc_rect(surf_h, 0, surf_h - 5, surf_w, 5, COL_RED);
            cc_rect(surf_h, 0, 0, 5, surf_h, COL_RED);
            cc_rect(surf_h, surf_w - 5, 0, 5, surf_h, COL_RED);
        }

        if (st->cinhud_aspect == 1u || st->cinhud_aspect == 3u) {
            cc_rect(surf_h, 30, 118, surf_w - 60, 1, COL_MUTED);
            cc_rect(surf_h, 30, surf_h - 119, surf_w - 60, 1, COL_MUTED);
        }
        if (st->cinhud_aspect == 2u || st->cinhud_aspect == 3u) {
            int32_t vw = (surf_h * 9) / 16;
            int32_t vx = (surf_w - vw) / 2;
            cc_rect(surf_h, vx, 30, 1, surf_h - 60, COL_MUTED);
            cc_rect(surf_h, vx + vw, 30, 1, surf_h - 60, COL_MUTED);
        }

        if (st->cinhud_mode >= 2u) {
            int32_t by = (st->cinhud_mode == 2u) ? 14 : (surf_h - 48);
            cc_rect(surf_h, 24, by - 1, 476, 36, COL_BORDER);
            cc_rect(surf_h, 25, by, 474, 34, COL_SCRIM);
            char hud[48];
            uint32_t p = 0u;
            cc_append_u(hud, &p, mv / 1000u);
            hud[p++] = '.';
            hud[p++] = (char)('0' + ((mv / 100u) % 10u));
            cc_append_ascii(hud, &p, "V  S:");
            cc_append_u(hud, &p, (uint32_t)(main_c10 / 10));
            cc_append_ascii(hud, &p, "C  B:");
            cc_append_u(hud, &p, (uint32_t)(body_c10 / 10));
            cc_append_ascii(hud, &p, rec ? "C  REC" : "C  STBY");
            hud[p] = '\0';
            cc_text(surf_h, 38, by + 5, 1, hud, rec ? COL_RED : COL_WHITE);
        }
    }

    if (st->wfm_mode > 0u) {
        int32_t ww = (st->wfm_mode == 2u) ? ((st->wfm_pos_sz == 4u) ? 396 : 264) : ((st->wfm_pos_sz == 4u) ? 732 : 488);
        int32_t wh = (st->wfm_mode == 2u) ? ((st->wfm_pos_sz == 4u) ? 264 : 198) : ((st->wfm_pos_sz == 4u) ? 264 : 198);
        int32_t wx = (st->wfm_pos_sz == 1u || st->wfm_pos_sz == 3u) ? 24 : (surf_w - ww - 24);
        int32_t wy = (st->wfm_pos_sz == 2u || st->wfm_pos_sz == 3u) ? 58 : (surf_h - wh - 58);
        cc_rect(surf_h, wx - 1, wy - 1, ww + 2, 1, COL_BORDER);
        cc_rect(surf_h, wx - 1, wy + wh, ww + 2, 1, COL_BORDER);
        cc_rect(surf_h, wx - 1, wy, 1, wh, COL_BORDER);
        cc_rect(surf_h, wx + ww, wy, 1, wh, COL_BORDER);
        cc_rect(surf_h, wx, wy + wh / 2, 10, 1, COL_AMBER);
        cc_rect(surf_h, wx + ww - 10, wy + wh / 2, 10, 1, COL_AMBER);
    }
}

static void cc_format_lut_name(volatile CcState *st, int idx, char *out, uint32_t max_len) {
    static const char *const BUILTIN_SHORT[5] = {
        "关闭 (纯V-Log)", "机内 1 (LUT1)", "机内 2 (LUT2)", "机内 3 (LUT3)", "机内 4 (LUT4)"
    };
    int total = 5 + (int)st->sd_lut_count;
    while (idx < 0) idx += total;
    while (idx >= total) idx -= total;
    if (idx <= 4) {
        cc_strcpy_n(out, BUILTIN_SHORT[idx], max_len);
        return;
    }
    uint32_t sd_i = (uint32_t)(idx - 4);
    const CcLutEntry *ent = &((const CcLutEntry *)(uintptr_t)CC_LUT_LIST_ADDR)[sd_i - 1u];
    uint32_t pos = 0u;
    out[pos++] = 'S'; out[pos++] = 'D';
    if (sd_i >= 100u) out[pos++] = '1';
    out[pos++] = (char)('0' + (sd_i / 10u) % 10u);
    out[pos++] = (char)('0' + (sd_i % 10u));
    out[pos++] = ':'; out[pos++] = ' ';
    cc_strcpy_n(out + pos, ent->label, (max_len > pos) ? (max_len - pos) : 1u);
}

static void cc_render_lut_bar(volatile CcState *st, int32_t surf_w, int32_t surf_h) {
    const uint32_t *accent = COL_ACCENT[st->theme < 3u ? st->theme : 0u];
    int32_t bw = (surf_w >= 936) ? 920 : (surf_w - 16);
    int32_t bh = 148;
    int32_t bx = (surf_w - bw) / 2;
    int32_t by = surf_h - bh - 12;

    /* Pure-black (#000000 @ 80% scrim) Panasonic-style LUT Bar + 1px #3C3C3C border */
    cc_rect(surf_h, bx - 1, by - 1, bw + 2, bh + 2, COL_BORDER);
    cc_rect(surf_h, bx, by, bw, bh, COL_SCRIM);
    cc_rect(surf_h, bx, by, bw, 3, accent);

    cc_text(surf_h, bx + 18, by + 11, 1, "实时 LUT", accent);

    /* Strength Touch Pill */
    static const char *const STR_SHORT[5] = { "强度 100%", "强度 75%", "强度 50%", "强度 25%", "强度 0%" };
    uint8_t sidx = (st->lut_strength_idx < 5u) ? st->lut_strength_idx : 0u;
    cc_rect(surf_h, bx + 148, by + 8, 134, 30, COL_PILL_OFF);
    cc_rect(surf_h, bx + 148, by + 8, 134, 1, COL_BORDER);
    cc_text(surf_h, bx + 158, by + 11, 1, STR_SHORT[sidx], COL_WHITE);
#ifdef S5_MOD_BUILD
    cc_touch_add(bx + 144, by + 4, 142, 38, CC_TOUCH_LUT_STR, 0u);
#endif

    char num_buf[8];
    cc_fmt_uint(num_buf, st->sd_lut_count);
    cc_text(surf_h, bx + bw - 228, by + 11, 1, "SD LUT:", COL_MUTED);
    cc_text(surf_h, bx + bw - 142, by + 11, 1, num_buf, accent);
    cc_rect(surf_h, bx + bw - 82, by + 8, 66, 30, COL_ROW_ALT);
    cc_text(surf_h, bx + bw - 68, by + 11, 1, "关闭", COL_WHITE);
#ifdef S5_MOD_BUILD
    cc_touch_add(bx + bw - 88, by + 4, 78, 40, CC_TOUCH_LUT_CLOSE, 0u);
#endif

    int cur = st->sd_lut_active ? (4 + (int)st->sd_lut_active) : (int)cc_get_builtin_slot();
    int prev_i = cc_next_valid_idx(st, cur, -1);
    int next_i = cc_next_valid_idx(st, cur, +1);
    char prev_s[24], cur_s[28], next_s[24];
    cc_format_lut_name(st, prev_i, prev_s, 18u);
    cc_format_lut_name(st, cur,    cur_s,  24u);
    cc_format_lut_name(st, next_i, next_s, 18u);

    int32_t cy = by + 48;
    int32_t ch = 52;
    int32_t side_w = 228;
    int32_t mid_w = bw - side_w * 2 - 48;

    cc_rect(surf_h, bx + 16, cy + 4, side_w, ch - 8, COL_ROW_ALT);
    cc_text(surf_h, bx + 26, cy + 14, 1, prev_s, COL_MUTED);
#ifdef S5_MOD_BUILD
    cc_touch_add(bx + 16, cy, side_w, ch, CC_TOUCH_LUT_PREV, 0u);
#endif

    int32_t mx = bx + 16 + side_w + 8;
    const uint32_t *mid_bg = st->sd_lut_err ? COL_RED : ((cur != 0) ? accent : COL_ROW_ALT);
    const uint32_t *mid_fg = st->sd_lut_err ? COL_WHITE : ((cur != 0) ? COL_DARK_TXT : COL_WHITE);
    cc_rect(surf_h, mx - 1, cy - 1, mid_w + 2, ch + 2, COL_BORDER);
    cc_rect(surf_h, mx, cy, mid_w, ch, mid_bg);
    cc_text(surf_h, mx + 14, cy + 14, 1, "<", mid_fg);
    cc_text(surf_h, mx + 40, cy + 14, 1, st->sd_lut_err ? "SD加载失败" : cur_s, mid_fg);
    cc_text(surf_h, mx + mid_w - 28, cy + 14, 1, ">", mid_fg);
#ifdef S5_MOD_BUILD
    cc_touch_add(mx, cy, 56, ch, CC_TOUCH_LUT_PREV, 0u);
    cc_touch_add(mx + mid_w - 56, cy, 56, ch, CC_TOUCH_LUT_NEXT, 0u);
#endif

    int32_t rx = mx + mid_w + 8;
    cc_rect(surf_h, rx, cy + 4, side_w, ch - 8, COL_ROW_ALT);
    cc_text(surf_h, rx + 12, cy + 14, 1, next_s, COL_MUTED);
#ifdef S5_MOD_BUILD
    cc_touch_add(rx, cy, side_w, ch, CC_TOUCH_LUT_NEXT, 0u);
#endif

    cc_text(surf_h, bx + 18, by + bh - 34, 1, "◀▶/点按: 切换LUT   ▲▼: ±10档   SET/回放/关闭: 退出", COL_MUTED);
}

void cc_egl_swap_overlay(uint32_t dpy, uint32_t surf) {
    const volatile CcState *ro = (const volatile CcState *)(uintptr_t)CC_STATE_ADDR;
    if (ro->magic != CC_MAGIC)
        return;
    volatile CcState *st = (volatile CcState *)(uintptr_t)CC_STATE_ADDR;
    if (st->visible == CC_VIS_OFF && st->cinhud_mode == 0u && st->wfm_mode == 0u)
        return;

    egl_query_fn p_query = (egl_query_fn)(uintptr_t)FN_EGL_QUERY_SURF;
    vg_geti_fn p_geti = (vg_geti_fn)(uintptr_t)FN_VG_GETI;
    vg_seti_fn p_seti = (vg_seti_fn)(uintptr_t)FN_VG_SETI;

    int32_t surf_w = 960, surf_h = 640;
    int32_t qw = 0, qh = 0;
    if (p_query(dpy, surf, EGL_WIDTH, &qw) && qw >= 320 && qw <= 1920)
        surf_w = qw;
    if (p_query(dpy, surf, EGL_HEIGHT, &qh) && qh >= 240 && qh <= 1200)
        surf_h = qh;

    /* On real DC-S5 rear LCD the EGL surface is tile-aligned 1024x768 while
     * the visible LCD viewport (from 0x0B352DE8 display table) is 960x640
     * anchored at OpenVG top (vg_y = surf_h - y_top - h). */
    int32_t vp_w = surf_w, vp_h = surf_h;
    for (uint32_t di = 0u; di < 4u; ++di) {
        const volatile uint32_t *disp =
            (const volatile uint32_t *)(uintptr_t)(0x0B352DE8u + di * 0x38u);
        uint32_t win = disp[11];
        if (win >= 0x08000000u && win < 0x10000000u &&
            *(const volatile uint32_t *)(uintptr_t)(win + 4u) == surf) {
            int32_t dw = (int32_t)disp[6];
            int32_t dh = (int32_t)disp[7];
            if (dw >= 640 && dw <= surf_w && dh >= 360 && dh <= surf_h) {
                vp_w = dw;
                vp_h = dh;
            }
            break;
        }
    }
    if (surf_w == 1024 && surf_h == 768 && vp_w == 1024 && vp_h == 768) {
        vp_w = 960;
        vp_h = 640;
    }

    int32_t prev_scissor = p_geti(VG_SCISSORING);
    int32_t prev_mask    = p_geti(VG_MASKING);
    int32_t prev_ctrans  = p_geti(VG_COLOR_TRANSFORM);
    p_seti(VG_SCISSORING, 0);
    p_seti(VG_MASKING, 0);
    p_seti(VG_COLOR_TRANSFORM, 0);
    g_cc_vg_surf_h = surf_h;
#ifdef S5_MOD_BUILD
    cc_touch_begin_frame(vp_w, vp_h);
#endif
    if (st->visible == CC_VIS_LUT_BAR)
        cc_render_lut_bar(st, vp_w, vp_h);
    else if (st->visible == CC_VIS_PANEL)
        cc_render_overlay(st, vp_w, vp_h);
    else
        cc_render_hud_overlay(st, vp_w, vp_h);
    g_cc_vg_surf_h = 0;
    p_seti(VG_COLOR_TRANSFORM, prev_ctrans);
    p_seti(VG_MASKING, prev_mask);
    p_seti(VG_SCISSORING, prev_scissor);
}

__attribute__((naked)) void cc_egl_swap_trampoline(void) {
    __asm__ volatile(
        "push {r0, r1, r2, r3, ip, lr}\n\t"
        "bl cc_egl_swap_overlay\n\t"
        "pop {r0, r1, r2, r3, ip, lr}\n\t"
        "push.w {r4, r5, r6, r7, r8, lr}\n\t"
        "ldr ip, =0x064C3CDF\n\t"
        "bx ip\n\t"
        ".ltorg\n\t"
    );
}
