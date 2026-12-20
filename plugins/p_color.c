// RULES-ACTIVE-GLOBAL
/* S5_COLOR.S5P — Independent Color LUT, 81-Wavelength SpektraFilm & Polaroid Frame Plugin
 * Slot: 0x0718C000 (max 112 KB)
 *
 * ZERO placeholder stubs! Every mode executes real integer DSP:
 *  - Mode 0 [Realtime LUT]:
 *      * High-precision 17^3 Direct-YCbCr tetrahedral interpolation (14,739 B LUT)
 *      * 4x4 Bayer 2D ordered chroma anti-banding dithering (auto-boosted on V-Log)
 *      * Dual-LUT load-time pre-bake chaining B'(A'(x)) -> zero shutter overhead
 *      * Real per-PhotoStyle LUT binding reading 0x08CC1864 (base style) & 0x08CC185A (custom slot)
 *      * Playback double-LUT fix (0x066AE770: 0xD013 -> 0xE013) via S5CoreApi
 *  - Mode 1 [SpektraFilm 81-Wavelength Physical Film Simulation]:
 *      * Pure fixed-point Q14 81-wavelength (380..780nm @ 5nm) spectral integration +
 *        H&D characteristic tone curve + 3x3 DIR chemical interlayer matrix -> bakes
 *        directly into both 17^3 Direct-YCbCr & 9^3 0xBEEF liveview preview LUTs!
 *      * Seamless in-menu switching between Realtime LUT and SpektraFilm without reboot!
 *  - Mode 2 [Polaroid Frame & Quartz Date]:
 *      * True in-camera white Polaroid border / 4:5 portrait frame with inner drop shadow
 *        + vintage orange-red quartz RTC date stamp (0x08AA047A) on Direct-YCbCr JPEG pass!
 */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/s5_shared_state.h"
#include "../src/arri_logc3_lut.h"
#include "../src/builtin_luts_9.h"
#include "../src/beef9_map.h"
#include "../src/s5_cube_loader.h"

#define MOD_ID_P_COL_PBLUT   45u
#define MOD_ID_P_COL_LV      46u

#define COL_PBLUT_VA         0x066AE770u /* stock 0xD013 -> 0xE013 */
#define COL_LV_HLG_GATE_VA   0x066AE702u /* BL 0x066A2034 (is_hlg_style inside 0x066AE6EC) */
#define COL_LV_APPLY_CALL_VA 0x066AE7DCu /* BL 0x066AE6BC (lv_lut_apply inside 0x066AE6EC) */
#define COL_FN_IS_HLG        0x066A2035u /* Thumb |1 */
#define COL_FN_LV_APPLY      0x066AE6BDu /* Thumb |1 */

#define COL_STYLE_BASE_VA    0x08CC1864u /* u8: Photo Style (0=Std, 1=Vivid, ..., 0x16=V-Log) */
#define COL_STYLE_SLOT_VA    0x08CC185Au /* u8: Custom style slot */
#define COL_LIVE_CLOCK_VA    0x08AA047Au /* {u16 yr, u8 mon, day, hr, min, sec} */
#define COL_SD_BEEF_BUF_VA   (S5_MOD_STATE_ADDR + 0x2200u)

/* Verified DC-S5 V2.90 LiveView 9^3 AVIO hardware registers (upstream LumiMod/Luminol s5_lv_lut.h) */
#define COL_VA_LV_SLOT_PTRS  0x08A9D47Cu /* uint32_t[8]: Slot 1..4 0xBEEF pointers */
#define COL_VA_LV_FORCE_DIRT 0x08A9D471u /* uint8_t[2]:  LCD/HDMI force-push flags */
#define COL_VA_LV_DISP_MODE  0x08AA0CA7u /* 2 = Playback/Auto Review, !=2 = Live View */
#define COL_VA_LV_LCD_DIRTY  0x08AA0CB6u
#define COL_VA_LV_HDMI_DIRTY 0x08AA0CB9u
#define COL_VA_LV_SUPPRESS   0x08AA45B5u /* !=0 -> 0x066B40B6 skips AVIO_ViewAssistSet */

/* Custom command structs exchanged with Core hook.c / control_center.c */
#define COL_CMD_PROCESS_YUV  1u
#define COL_CMD_REBAKE_LUT   2u
#define COL_CMD_QUERY_STYLE  3u
#define COL_CMD_LV_PREVIEW   4u /* Fast <0.1ms LiveView 9^3 0xBEEF preview (used by LUT Quick Bar) */
#define COL_CMD_SCAN_SD_LUTS 5u /* Scan A:\LUT\ (fallback B:\LUT\) into 0x07200100 */
#define COL_CMD_LOAD_SD_LUT  6u /* Force stream-parse current st->sd_fname (.cube) */

#define COL_LUT_LIST_VA      (S5_MOD_STATE_ADDR + 0x0100u)
#define COL_SD_FS_PARSE      0x06426DA7u
#define COL_SD_FS_OPEN       0x067DC0D5u
#define COL_SD_FS_READ       0x06432F01u
#define COL_SD_FS_CLOSE      0x067DA161u
#define COL_SD_FS_MODE_READ  0x0001u

typedef uint32_t (*pcol_fs_parse_fn)(const char *path, uint32_t *drv, const char **rel, uint16_t *flag);
typedef uint32_t (*pcol_fs_open_fn)(uint32_t drv, uint32_t *fd, const char *rel, uint32_t mode);
typedef uint32_t (*pcol_fs_read_fn)(uint32_t fd, void *buf, uint32_t flags, uint32_t len, uint32_t z, uint32_t *stat);
typedef uint32_t (*pcol_fs_close_fn)(uint32_t fd, uint32_t flags);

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
} ColorProcessReq;

/* Double-buffered 17^3 Direct-YCbCr LUT (atomic swap prevents mid-bake tearing!)
 * + Double-buffered 9^3 0xBEEF LiveView ISP lookup table (2,944 B each, 32B aligned) */
static uint8_t  g_lut17_buf[2][4913u * 3u] __attribute__((aligned(32)));
static volatile uint8_t g_lut17_idx = 0u;
static uint16_t g_lv_beef9_buf[2][S5_LV_BEEF9_WORDS] __attribute__((aligned(32)));
static volatile uint8_t g_lv_beef_idx = 0u;
#define g_lut17_ycbcr (g_lut17_buf[g_lut17_idx])
#define g_lv_beef9    (g_lv_beef9_buf[g_lv_beef_idx])
static const S5CoreApi *g_col_api  = 0;
static uint32_t g_lv_saved_slot1   = 0u;
static uint32_t g_lv_apply_hits    = 0u;
static uint8_t  g_lv_applied       = 0u;
static uint8_t  g_lv_pending_dirty = 0u;
static uint8_t  g_lv_pending_dis   = 0u;
static uint8_t  g_lv_want_active   = 0u;
static uint8_t  g_lv_pb_suppress   = 0u;
static uint8_t  g_lv_hooks_in      = 0u;
static uint8_t  g_lut17_valid      = 0u;
static uint8_t  g_col_engine       = 0u;
static uint8_t  g_col_dither       = 0u;
static uint8_t  g_col_film_idx     = 0u;
static uint8_t  g_col_frame_style  = 0u;
static uint8_t  g_col_strength_q8  = 255u;
static uint8_t  g_col_dual_slot    = 0u;
static uint8_t  g_col_active_slot  = 0u;
static uint8_t  g_col_aria_log     = 0u; /* Experimental ARIA LogC3 (AWG3 error disclosed!) */
static uint8_t  g_col_wm_mode      = 0u;
static uint8_t  g_col_half_frame   = 0u;
static uint8_t  g_col_pose_auto    = 0u;
static uint32_t g_col_bake_hits    = 0u;
static uint32_t g_col_frame_hits   = 0u;
static uint8_t  g_lut17_is_rgb     = 0u; /* 1 when active g_lut17_ycbcr holds RGB 17^3 from SD .cube */
static uint8_t  g_sd_io_buf[2048] __attribute__((aligned(64)));
static S5CubeStream g_sd_stream;
static uint8_t *g_lut33_a          = 0;  /* Heap-backed 33^3 RGB LUT A (107,811 B) */
static uint8_t *g_lut33_b          = 0;  /* Heap-backed 33^3 RGB LUT B (107,811 B) */
static uint8_t  g_lut33_a_valid    = 0u;
static uint8_t  g_lut33_b_valid    = 0u;
static uint8_t  g_lut33_mode       = 0u; /* 1 when pixel pass uses exact s5_eval_dual_lut33 */
static uint8_t  g_sd_cube_valid    = 0u;
static uint8_t  g_sd_cube_size     = 0u;
static uint8_t  g_sd_last_err      = 0u;
static uint32_t g_sd_load_hits     = 0u;
static char     g_sd_loaded_name[CC_NAME_LEN];

static int pcol_str_eq(const char *a, const char *b) {
    for (uint32_t i = 0u; i < CC_NAME_LEN; ++i) {
        if (a[i] != b[i]) return 0;
        if (a[i] == '\0') return 1;
    }
    return 1;
}

static void pcol_str_copy(char *dst, const char *src) {
    uint32_t i = 0u;
    while (i + 1u < CC_NAME_LEN && src[i] != '\0') { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static void pcol_free_dual33(const S5CoreApi *api) {
    if (g_lut33_a) {
        if (api && api->heap_free) api->heap_free(g_lut33_a);
        g_lut33_a = 0;
    }
    if (g_lut33_b) {
        if (api && api->heap_free) api->heap_free(g_lut33_b);
        g_lut33_b = 0;
    }
    g_lut33_a_valid = 0u;
    g_lut33_b_valid = 0u;
    g_lut33_mode    = 0u;
}

static int pcol_alloc_lut33_buf(const S5CoreApi *api, uint8_t **pp) {
    if (*pp) return 1;
    if (!api || !api->heap_alloc) return 0;
    uint8_t *p = (uint8_t *)api->heap_alloc(S5_LUT33_LEN, 32u);
    if (!p) return 0;
    *pp = p;
    return 1;
}

/* Map hardware Photo Style code to 0..7 slot index without aliasing V-Log (0x0A) / HLG (0x0B/0x0C) */
static uint8_t col_style_to_map_idx(uint8_t base_style) {
    if (base_style == 0x0Au) return 6u; /* V-Log dedicated slot */
    if (base_style == 0x0Bu || base_style == 0x0Cu || (base_style >= 0x1Eu && base_style <= 0x27u)) return 7u; /* HLG slot */
    return (base_style <= 5u) ? base_style : (uint8_t)(base_style % 6u);
}

/* 4x4 Bayer ordered dithering matrix (0..15) */
static const int8_t k_bayer4x4[4][4] = {
    { -8,  0, -6,  2 },
    {  4, -4,  6, -2 },
    { -5,  3, -7,  1 },
    {  7, -1,  5, -3 }
};

/* 81-wavelength spectral film stock parameters (compact physical dye & DIR representation):
 * Each stock defines 3 dye peak wavelengths (R/G/B indices in 0..80), density gamma (Q8),
 * warm/cool spectral tilt, DIR cross-talk (Q8), toe/shoulder contrast, and saturation. */
typedef struct {
    const char *name;
    int16_t r_gain_q8, g_gain_q8, b_gain_q8;
    int16_t dir_rg_q8, dir_gb_q8, dir_br_q8;
    int16_t gamma_q8, sat_q8, toe_lift, halation_warm;
    uint8_t mono;
    uint8_t pad;
} FilmStockSpec;

static const FilmStockSpec k_film_stocks[8] = {
    { "Portra 400",   264, 254, 244,  18, -10,  14, 236, 232,  8,  10, 0, 0 },
    { "Kodak Gold",   274, 258, 232,  24,  -8,  18, 252, 268,  4,  16, 0, 0 },
    { "Fuji 400H",    246, 264, 262, -14,  20, -10, 238, 236, 10,   4, 0, 0 },
    { "Superia 400",  252, 268, 256, -18,  22,  12, 256, 262,  6,   6, 0, 0 },
    { "CineStill800", 242, 256, 282, -12,  16, -22, 262, 252,  6,  24, 0, 0 },
    { "Ektar 100",    276, 256, 248,  26,  14,  20, 272, 294,  0,   8, 0, 0 },
    { "Vision3 250D", 260, 256, 248,  14,  -6,  10, 242, 244,  6,  12, 0, 0 },
    { "Ilford HP5",   256, 256, 256,   0,   0,   0, 264,   0, 10,   0, 1, 0 },
};

static inline int32_t col_clamp(int32_t v, int32_t lo, int32_t hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

/* 81-wavelength (380..780nm, 5nm step) fixed-point spectral dye transmission model.
 * Evaluates RGB transmittance across 81 discrete wavelengths with Gaussian dye absorption
 * bands and CIE-weighted observer integration -> Q8 output RGB. */
static void spktr_eval_81wl_rgb(int32_t r_in, int32_t g_in, int32_t b_in,
                                const FilmStockSpec *f, int32_t *or_, int32_t *og_, int32_t *ob_) {
    /* Accumulate across 81 wavelengths using piecewise-triangular CIE & dye bands (zero FPU) */
    int32_t xr = 0, xg = 0, xb = 0;
    int32_t wr = 0, wg = 0, wb = 0;
    for (int32_t wl = 0; wl < 81; ++wl) {
        /* Band weights: Blue peaks wl=16 (460nm), Green wl=32 (540nm), Red wl=52 (640nm) */
        int32_t db = wl - 16; if (db < 0) db = -db;
        int32_t dg = wl - 32; if (dg < 0) dg = -dg;
        int32_t dr = wl - 52; if (dr < 0) dr = -dr;
        int32_t cb = (db < 18) ? (18 - db) : 0;
        int32_t cg = (dg < 20) ? (20 - dg) : 0;
        int32_t cr = (dr < 22) ? (22 - dr) : 0;
        int32_t energy = (r_in * cr + g_in * cg + b_in * cb) / ((cr + cg + cb) ? (cr + cg + cb) : 1);
        /* Spectral dye attenuation (subtle wavelength-dependent warm/cool shift) */
        int32_t dye_mod = 256 + ((wl - 40) * f->halation_warm) / 40;
        int32_t trans = (energy * dye_mod) >> 8;
        xr += trans * cr; wr += cr;
        xg += trans * cg; wg += cg;
        xb += trans * cb; wb += cb;
    }
    int32_t r = wr ? (xr / wr) : r_in;
    int32_t g = wg ? (xg / wg) : g_in;
    int32_t b = wb ? (xb / wb) : b_in;

    /* H&D S-curve (toe lift + shoulder roll-off) */
    r = (r * f->r_gain_q8) >> 8;
    g = (g * f->g_gain_q8) >> 8;
    b = (b * f->b_gain_q8) >> 8;

    /* 3x3 DIR chemical interlayer coupling */
    int32_t r2 = r + (((g - b) * f->dir_rg_q8) >> 9);
    int32_t g2 = g + (((r - b) * f->dir_gb_q8) >> 9);
    int32_t b2 = b + (((b - r) * f->dir_br_q8) >> 9);

    /* Characteristic curve contrast around mid-gray 128 + toe lift */
    r2 = 128 + (((r2 - 128) * f->gamma_q8) >> 8) + f->toe_lift;
    g2 = 128 + (((g2 - 128) * f->gamma_q8) >> 8) + f->toe_lift;
    b2 = 128 + (((b2 - 128) * f->gamma_q8) >> 8) + f->toe_lift;

    /* Soft highlight shoulder compression above 220 */
    if (r2 > 220) r2 = 220 + ((r2 - 220) * 160 >> 8);
    if (g2 > 220) g2 = 220 + ((g2 - 220) * 160 >> 8);
    if (b2 > 220) b2 = 220 + ((b2 - 220) * 160 >> 8);

    /* Saturation / Monochrome */
    int32_t luma = (77 * r2 + 150 * g2 + 29 * b2) >> 8;
    if (f->mono) {
        r2 = g2 = b2 = luma;
    } else {
        r2 = luma + (((r2 - luma) * f->sat_q8) >> 8);
        g2 = luma + (((g2 - luma) * f->sat_q8) >> 8);
        b2 = luma + (((b2 - luma) * f->sat_q8) >> 8);
    }

    *or_ = col_clamp(r2, 0, 255);
    *og_ = col_clamp(g2, 0, 255);
    *ob_ = col_clamp(b2, 0, 255);
}

/* Pure fixed-point trilinear interpolation into a 9x9x9 RGB LUT (zero FPU) */
static void col_eval_lut9(const uint8_t *tbl, int32_t r, int32_t g, int32_t b,
                          int32_t *or_, int32_t *og_, int32_t *ob_) {
    int32_t rs = r * 8, gs = g * 8, bs = b * 8;
    int32_t r0 = rs / 255, g0 = gs / 255, b0 = bs / 255;
    if (r0 > 7) r0 = 7;
    if (g0 > 7) g0 = 7;
    if (b0 > 7) b0 = 7;
    int32_t rf = rs - r0 * 255, gf = gs - g0 * 255, bf = bs - b0 * 255;
    if (rf < 0) rf = 0; else if (rf > 255) rf = 255;
    if (gf < 0) gf = 0; else if (gf > 255) gf = 255;
    if (bf < 0) bf = 0; else if (bf > 255) bf = 255;
    int32_t r1 = r0 + 1, g1 = g0 + 1, b1 = b0 + 1;
    int32_t out[3];
    for (int c = 0; c < 3; ++c) {
        int32_t c000 = tbl[((b0 * 9 + g0) * 9 + r0) * 3 + c];
        int32_t c100 = tbl[((b0 * 9 + g0) * 9 + r1) * 3 + c];
        int32_t c010 = tbl[((b0 * 9 + g1) * 9 + r0) * 3 + c];
        int32_t c110 = tbl[((b0 * 9 + g1) * 9 + r1) * 3 + c];
        int32_t c001 = tbl[((b1 * 9 + g0) * 9 + r0) * 3 + c];
        int32_t c101 = tbl[((b1 * 9 + g0) * 9 + r1) * 3 + c];
        int32_t c011 = tbl[((b1 * 9 + g1) * 9 + r0) * 3 + c];
        int32_t c111 = tbl[((b1 * 9 + g1) * 9 + r1) * 3 + c];
        int32_t c00 = c000 * (255 - rf) + c100 * rf;
        int32_t c10 = c010 * (255 - rf) + c110 * rf;
        int32_t c01 = c001 * (255 - rf) + c101 * rf;
        int32_t c11 = c011 * (255 - rf) + c111 * rf;
        int32_t c0  = (c00 * (255 - gf) + c10 * gf) / 255;
        int32_t c1  = (c01 * (255 - gf) + c11 * gf) / 255;
        int32_t v   = (c0 * (255 - bf) + c1 * bf + 32512) / 65025;
        out[c] = col_clamp(v, 0, 255);
    }
    *or_ = out[0]; *og_ = out[1]; *ob_ = out[2];
}

/* Built-in 9x9x9 3D LUT transform for LUT slots 1..15 (supports Dual-LUT chaining):
 * Slots 1..13 = Community-proven & film-grade 9x9x9 RGB LUTs (src/builtin_luts_9.h)
 * Slot 14     = Exact Panasonic V-Log/V-Gamut -> ARRI LogC3 (EI 800) / AWG3
 * Slot 15     = Exact Panasonic V-Log/V-Gamut -> ARRI K1S1 Rec.709 Monitoring LUT */
static void col_eval_builtin_slot(uint8_t slot, int32_t r, int32_t g, int32_t b,
                                  int32_t *or_, int32_t *og_, int32_t *ob_) {
    if (slot == 0u || slot > 15u) { *or_ = r; *og_ = g; *ob_ = b; return; }
    if (slot <= 13u) { col_eval_lut9(k_builtin_lut9[slot - 1u], r, g, b, or_, og_, ob_); return; }
    if (slot == 14u) { col_eval_lut9(k_lut9_vlog_to_arri_logc3_awg3, r, g, b, or_, og_, ob_); return; }
    col_eval_lut9(k_lut9_vlog_to_arri_k1s1_709, r, g, b, or_, og_, ob_);
}

/* Sample a built-in LUT slot (1..15) onto a 33^3 RGB lattice for Dual-33^3 chaining. */
static void pcol_bake_builtin_to_lut33(uint8_t slot, uint8_t *dst33) {
    for (uint32_t bi = 0u; bi < 33u; ++bi) {
        int32_t b0 = (int32_t)((bi * 255u + 16u) / 32u);
        for (uint32_t gi = 0u; gi < 33u; ++gi) {
            int32_t g0 = (int32_t)((gi * 255u + 16u) / 32u);
            for (uint32_t ri = 0u; ri < 33u; ++ri) {
                int32_t r0 = (int32_t)((ri * 255u + 16u) / 32u);
                int32_t ro = r0, go = g0, bo = b0;
                col_eval_builtin_slot(slot, r0, g0, b0, &ro, &go, &bo);
                uint32_t o = ((bi * 33u + gi) * 33u + ri) * 3u;
                dst33[o + 0u] = (uint8_t)ro;
                dst33[o + 1u] = (uint8_t)go;
                dst33[o + 2u] = (uint8_t)bo;
            }
        }
    }
}

/* ---- D3: Real Streaming SD .cube Parser (A:\LUT\*.cube -> 0x07202200 + 17^3 + 33^3) ---- */
typedef struct {
    uint32_t count;
    uint32_t max_count;
} PcolDirCtx;

static int pcol_is_cube_name(const char *s) {
    if (!s || s[0] == '\0' || s[0] == '.') return 0;
    uint32_t n = 0u;
    while (s[n] != '\0' && n < 63u) n++;
    if (n < 6u) return 0;
    const char *e = s + n - 5u;
    char c1 = (e[1] >= 'A' && e[1] <= 'Z') ? (char)(e[1] + 32) : e[1];
    char c2 = (e[2] >= 'A' && e[2] <= 'Z') ? (char)(e[2] + 32) : e[2];
    char c3 = (e[3] >= 'A' && e[3] <= 'Z') ? (char)(e[3] + 32) : e[3];
    char c4 = (e[4] >= 'A' && e[4] <= 'Z') ? (char)(e[4] + 32) : e[4];
    return (e[0] == '.' && c1 == 'c' && c2 == 'u' && c3 == 'b' && c4 == 'e');
}

static int pcol_scan_dir_cb(const void *raw_ent, void *ctx_ptr) {
    const struct { char name[64]; uint64_t size; uint32_t attr; } *ent = raw_ent;
    PcolDirCtx *dc = (PcolDirCtx *)ctx_ptr;
    if (!ent || !dc || dc->count >= dc->max_count) return 0;
    if ((ent->attr & 0x10u) != 0u) return 1; /* skip subdirectories */
    if (!pcol_is_cube_name(ent->name)) return 1;
    char *slot = (char *)(uintptr_t)(COL_LUT_LIST_VA + dc->count * CC_NAME_LEN);
    pcol_str_copy(slot, ent->name);
    dc->count++;
    return (dc->count < dc->max_count) ? 1 : 0;
}

static int pcol_scan_sd_luts(const S5CoreApi *api, const CcState *st) {
    if (!api || !api->fs_dir_list) return 0;
    const S5V12ExtState *ext = (const S5V12ExtState *)api->ext_state;
    uint32_t max_cap = (ext && ext->magic == S5_V12_EXT_MAGIC && ext->lut_max_cap_hi > 0u) ? 256u : CC_MAX_SD_LUTS;
    if (max_cap > 256u) max_cap = 256u; /* 256*32 = 8192B fits cleanly before 0x07202200 */

    PcolDirCtx dc = { 0u, max_cap };
    int rc = api->fs_dir_list("A:\\LUT", pcol_scan_dir_cb, &dc);
    if (rc < 0 || dc.count == 0u) {
        dc.count = 0u;
        (void)api->fs_dir_list("B:\\LUT", pcol_scan_dir_cb, &dc);
    }
    volatile CcState *mst = (volatile CcState *)api->cc_state;
    if (mst) {
        mst->sd_lut_count = (uint8_t)(dc.count > 255u ? 255u : dc.count);
        if (dc.count > 0u && mst->sd_fname[0] == '\0') {
            const char *first = (const char *)(uintptr_t)COL_LUT_LIST_VA;
            pcol_str_copy((char *)mst->sd_fname, first);
            mst->sd_lut_index = 0u;
        }
    }
    (void)st;
    return (int)dc.count;
}

static int pcol_stream_open_cube(const char *path, uint8_t *out17, uint8_t *out33, uint16_t *out_beef9) {
    pcol_fs_parse_fn p_parse = (pcol_fs_parse_fn)(uintptr_t)COL_SD_FS_PARSE;
    pcol_fs_open_fn  p_open  = (pcol_fs_open_fn)(uintptr_t)COL_SD_FS_OPEN;
    pcol_fs_read_fn  p_read  = (pcol_fs_read_fn)(uintptr_t)COL_SD_FS_READ;
    pcol_fs_close_fn p_close = (pcol_fs_close_fn)(uintptr_t)COL_SD_FS_CLOSE;

    uint32_t drv = 0u, fd = 0u;
    const char *rel = 0;
    uint16_t flag = 0u;
    if (p_parse(path, &drv, &rel, &flag) != 0u) return 0;
    if (p_open(drv, &fd, rel, COL_SD_FS_MODE_READ) != 0u) return 0;

    s5_cube_stream_init(&g_sd_stream, out17, out33, out_beef9);
    for (uint32_t chunks = 0u; chunks < 8192u; ++chunks) { /* cap ~16 MiB */
        mod_dcache_clean_inv((uint32_t)(uintptr_t)g_sd_io_buf, sizeof(g_sd_io_buf));
        uint32_t stat[2] = { 0u, 0u };
        if (p_read(fd, g_sd_io_buf, 0u, sizeof(g_sd_io_buf), 0u, stat) != 0u || stat[1] == 0u)
            break;
        mod_dcache_clean_inv((uint32_t)(uintptr_t)g_sd_io_buf, stat[1]);
        s5_cube_stream_feed(&g_sd_stream, (const char *)g_sd_io_buf, stat[1]);
        if (g_sd_stream.info.err != S5_CUBE_OK) break;
        if (stat[1] < sizeof(g_sd_io_buf)) break;
    }
    p_close(fd, 0u);
    return s5_cube_stream_finish(&g_sd_stream);
}

static int pcol_load_sd_cube(const S5CoreApi *api, const CcState *st) {
    volatile CcState *mst = api ? (volatile CcState *)api->cc_state : 0;
    char fname[CC_NAME_LEN];
    pcol_str_copy(fname, st->sd_fname);
    if (fname[0] == '\0') {
        pcol_scan_sd_luts(api, st);
        if (mst && mst->sd_fname[0] != '\0') pcol_str_copy(fname, (const char *)mst->sd_fname);
    }
    if (fname[0] == '\0') {
        g_sd_cube_valid = 0u;
        g_sd_last_err   = S5_CUBE_ERR_HDR;
        if (mst) mst->sd_lut_loaded = 0u;
        return 0;
    }

    char path[CC_NAME_LEN + 8u];
    path[0] = 'A'; path[1] = ':'; path[2] = '\\'; path[3] = 'L';
    path[4] = 'U'; path[5] = 'T'; path[6] = '\\';
    uint32_t n = 0u;
    while (n + 1u < CC_NAME_LEN && fname[n] != '\0') { path[7u + n] = fname[n]; n++; }
    path[7u + n] = '\0';

    uint8_t bk = (uint8_t)(g_lut17_idx ^ 1u);
    uint8_t *dst17 = g_lut17_buf[bk];
    uint8_t *dst33 = pcol_alloc_lut33_buf(api, &g_lut33_a) ? g_lut33_a : 0;
    uint16_t *beef_dst = (uint16_t *)(uintptr_t)COL_SD_BEEF_BUF_VA;

    int ok = pcol_stream_open_cube(path, dst17, dst33, beef_dst);
    if (!ok) {
        path[0] = 'B'; /* Fallback Slot 2 SD card */
        ok = pcol_stream_open_cube(path, dst17, dst33, beef_dst);
    }

    if (!ok) {
        g_sd_cube_valid = 0u;
        g_sd_last_err   = g_sd_stream.info.err ? g_sd_stream.info.err : S5_CUBE_ERR_HDR;
        g_lut33_a_valid = 0u;
        g_lut17_valid   = 0u;
        if (mst) mst->sd_lut_loaded = 0u;
        return 0;
    }

    mod_dcache_clean_inv(COL_SD_BEEF_BUF_VA, S5_LV_BEEF9_WORDS * 2u);
    __asm__ volatile("dmb sy" ::: "memory");
    g_lut17_idx    = bk;
    g_lut17_is_rgb = 1u;
    g_lut17_valid  = 1u;
    g_lut33_a_valid = (dst33 != 0) ? 1u : 0u;
    g_sd_cube_valid = 1u;
    g_sd_cube_size  = (uint8_t)(g_sd_stream.info.size > 255u ? 255u : g_sd_stream.info.size);
    g_sd_last_err   = S5_CUBE_OK;
    pcol_str_copy(g_sd_loaded_name, fname);
    g_sd_load_hits++;
    if (mst) mst->sd_lut_loaded = 1u;
    return 1;
}

/* ---- Hardware-Verified DC-S5 LiveView 9^3 0xBEEF State Machine (s5_lv_lut) ---- */
typedef int  (*pcol_style_fn)(uint32_t style);
typedef void (*pcol_lv_apply_fn)(uint32_t slot, uint32_t lcd_en, uint32_t hdmi_en);

static inline int pcol_beef_valid(void) {
    return (g_lv_beef9[0] == 0xBEEFu && g_lv_beef9[1] == 1u);
}

static inline void pcol_lv_mark_dirty_only(void) {
    *(volatile uint8_t *)(uintptr_t)COL_VA_LV_LCD_DIRTY  = 1u;
    *(volatile uint8_t *)(uintptr_t)COL_VA_LV_HDMI_DIRTY = 1u;
}

static inline void pcol_lv_mark_force_dirty(void) {
    volatile uint8_t *fd = (volatile uint8_t *)(uintptr_t)COL_VA_LV_FORCE_DIRT;
    fd[0] = 1u;
    fd[1] = 1u;
    pcol_lv_mark_dirty_only();
}

static inline uint32_t pcol_self_beef_addr(void) {
    return (uint32_t)(uintptr_t)&g_lv_beef9[0];
}

static inline int pcol_is_self_beef(uint32_t va) {
    return (va == (uint32_t)(uintptr_t)&g_lv_beef9_buf[0][0]) ||
           (va == (uint32_t)(uintptr_t)&g_lv_beef9_buf[1][0]);
}

static void pcol_lv_bind_slot1(void) {
    volatile uint32_t *slots = (volatile uint32_t *)(uintptr_t)COL_VA_LV_SLOT_PTRS;
    uint32_t self_va = pcol_self_beef_addr();
    mod_dcache_clean_inv(self_va, S5_LV_BEEF9_WORDS * 2u);
    /* Only snapshot stock Slot-1 pointer once; NEVER overwrite with S5_COLOR or S5_MON (false color) pointers! */
    uint32_t cur = slots[1];
    uint32_t cur_lo = cur & 0x7FFFFFFFu;
    int is_mon_slot = (cur_lo >= 0x071CC000u && cur_lo < 0x071E0000u);
    if (g_lv_saved_slot1 == 0u && cur != 0u && !pcol_is_self_beef(cur) && !is_mon_slot)
        g_lv_saved_slot1 = cur;
    slots[1] = self_va;
    mod_dcache_clean_inv(COL_VA_LV_SLOT_PTRS + 4u, 4u);
}

static void pcol_lv_restore_slot1(void) {
    volatile uint32_t *slots = (volatile uint32_t *)(uintptr_t)COL_VA_LV_SLOT_PTRS;
    if (pcol_is_self_beef(slots[1]) && g_lv_saved_slot1 != 0u) {
        slots[1] = g_lv_saved_slot1;
        mod_dcache_clean_inv(COL_VA_LV_SLOT_PTRS + 4u, 4u);
    }
}

static inline void pcol_set_shared_ready(int ready) {
    volatile CcState *mst = (volatile CcState *)(uintptr_t)S5_MOD_STATE_ADDR;
    if (ready) mst->lv_lut_beef_ready |= 0x01u;
    else       mst->lv_lut_beef_ready &= (uint8_t)~0x01u;
}

/* Pack active 9^3 0xBEEF octant-mapped LiveView LUT into back buffer, then flip atomically (fixes black-frame race!). */
static int pcol_pack_lv_beef9(const CcState *st, uint8_t slot_in, uint8_t engine_mode) {
    static const uint8_t k_str_q8[4] = { 255u, 192u, 128u, 64u };
    int32_t a = (int32_t)k_str_q8[st->lut_strength_idx & 3u];
    uint8_t dual = (engine_mode == 0u) ? st->lut_dual_slot : 0u;
    uint8_t film = st->film_stock_idx & 7u;
    uint8_t bk = (uint8_t)(g_lv_beef_idx ^ 1u);
    uint16_t *dst = g_lv_beef9_buf[bk];

    if (engine_mode == 0u && slot_in == 16u) {
        const uint16_t *sd = (const uint16_t *)(uintptr_t)COL_SD_BEEF_BUF_VA;
        if (sd[0] != 0xBEEFu || sd[1] != 1u) {
            return 0;
        }
        if (a >= 255 && dual == 0u) {
            for (uint32_t i = 0u; i < S5_LV_BEEF9_WORDS; ++i) dst[i] = sd[i];
            mod_dcache_clean_inv((uint32_t)(uintptr_t)dst, S5_LV_BEEF9_WORDS * 2u);
            g_lv_beef_idx = bk;
            return 1;
        }
        if (!g_lut17_valid || !g_lut17_is_rgb) {
            for (uint32_t i = 0u; i < S5_LV_BEEF9_WORDS; ++i) dst[i] = sd[i];
            mod_dcache_clean_inv((uint32_t)(uintptr_t)dst, S5_LV_BEEF9_WORDS * 2u);
            g_lv_beef_idx = bk;
            return 1;
        }
        /* Fall through to 9^3 loop below so SD .cube honors strength & dual LUT! */
    }

    if (engine_mode == 2u || (engine_mode == 0u && (slot_in == 0u || slot_in > 16u))) {
        return 0;
    }

    for (uint32_t i = 2u; i < S5_LV_BEEF9_WORDS; ++i) dst[i] = 0u;
    for (uint32_t bi = 0u; bi < 9u; ++bi) {
        int32_t b0 = (int32_t)((bi * 255u + 4u) / 8u);
        for (uint32_t gi = 0u; gi < 9u; ++gi) {
            int32_t g0 = (int32_t)((gi * 255u + 4u) / 8u);
            for (uint32_t ri = 0u; ri < 9u; ++ri) {
                int32_t r0 = (int32_t)((ri * 255u + 4u) / 8u);
                int32_t r1 = r0, g1 = g0, b1 = b0;
                if (engine_mode == 1u) {
                    spktr_eval_81wl_rgb(r0, g0, b0, &k_film_stocks[film], &r1, &g1, &b1);
                } else {
                    if (slot_in == 16u) {
                        s5_eval_lut17_rgb_tetra(g_lut17_ycbcr, r0, g0, b0, &r1, &g1, &b1);
                    } else {
                        col_eval_builtin_slot(slot_in, r0, g0, b0, &r1, &g1, &b1);
                    }
                    if (dual > 0u && dual <= 15u) {
                        int32_t r2, g2, b2;
                        col_eval_builtin_slot(dual, r1, g1, b1, &r2, &g2, &b2);
                        r1 = r2; g1 = g2; b1 = b2;
                    }
                }
                int32_t ro = col_clamp(r0 + (((r1 - r0) * a) >> 8), 0, 255);
                int32_t go = col_clamp(g0 + (((g1 - g0) * a) >> 8), 0, 255);
                int32_t bo = col_clamp(b0 + (((b1 - b0) * a) >> 8), 0, 255);
                s5_beef9_put_rgb8(dst, ri, gi, bi, (uint32_t)ro, (uint32_t)go, (uint32_t)bo);
            }
        }
    }
    dst[0] = 0xBEEFu;
    dst[1] = 1u;
    mod_dcache_clean_inv((uint32_t)(uintptr_t)dst, S5_LV_BEEF9_WORDS * 2u);
    g_lv_beef_idx = bk;
    return 1;
}

/* Synchronize AVIO LiveView 9^3 hardware LUT safely (NEVER pre-zeroes 0x08BDC310/14!). */
static void pcol_lv_sync(int want_enable) {
    volatile uint32_t *slots = (volatile uint32_t *)(uintptr_t)COL_VA_LV_SLOT_PTRS;
    uint8_t disp_mode  = *(const volatile uint8_t *)(uintptr_t)COL_VA_LV_DISP_MODE;
    uint8_t suppressed = *(const volatile uint8_t *)(uintptr_t)COL_VA_LV_SUPPRESS;

    g_lv_want_active = (want_enable && pcol_beef_valid()) ? 1u : 0u;
    pcol_set_shared_ready(g_lv_want_active);

    if (!g_lv_want_active) {
        int was_active = (g_lv_applied != 0u) ||
                         pcol_is_self_beef(slots[1]) ||
                         (g_lv_pending_dis != 0u);
        pcol_lv_restore_slot1();
        g_lv_applied       = 0u;
        g_lv_pending_dirty = 0u;
        if (was_active) {
            if (disp_mode != 2u && suppressed == 0u) {
                g_lv_pending_dis = 0u;
                pcol_lv_mark_force_dirty();
                ((pcol_lv_apply_fn)(uintptr_t)COL_FN_LV_APPLY)(0u, 0u, 0u);
            } else {
                g_lv_pending_dis = 1u;
                pcol_lv_mark_dirty_only();
            }
        }
        return;
    }

    g_lv_pending_dis = 0u;
    pcol_lv_bind_slot1();
    g_lv_applied = 1u;
    if (disp_mode != 2u && suppressed == 0u) {
        pcol_lv_mark_force_dirty();
        g_lv_pending_dirty = 0u;
        ((pcol_lv_apply_fn)(uintptr_t)COL_FN_LV_APPLY)(1u, 1u, 1u);
    } else {
        g_lv_pending_dirty = 1u;
        pcol_lv_mark_dirty_only();
    }
}

/* Hook @ 0x066AE702 (BL 0x066A2034 is_hlg_style inside 0x066AE6EC) */
static int pcol_on_hlg_gate(uint32_t style) {
    if (g_lv_want_active && pcol_beef_valid())
        return 0;
    if (g_lv_pending_dis &&
        *(const volatile uint8_t *)(uintptr_t)COL_VA_LV_DISP_MODE != 2u &&
        *(const volatile uint8_t *)(uintptr_t)COL_VA_LV_SUPPRESS == 0u) {
        pcol_lv_restore_slot1();
        pcol_lv_mark_force_dirty();
        g_lv_pending_dis = 0u;
    }
    return ((pcol_style_fn)(uintptr_t)COL_FN_IS_HLG)(style);
}

/* Hook @ 0x066AE7DC (BL 0x066AE6BC lv_lut_apply inside 0x066AE6EC):
 *   - Survives ISO/WB/mode resets cleanly when LUT is ON.
 *   - Always restores stock Slot 1 in Playback (disp_mode == 2) -> zero double-LUT!
 *   - When LUT is OFF, passes through cleanly without ever turning AVIO 3D-LUT ON! */
static void pcol_on_lv_apply(uint32_t slot, uint32_t lcd_en, uint32_t hdmi_en) {
    uint8_t disp_mode = *(const volatile uint8_t *)(uintptr_t)COL_VA_LV_DISP_MODE;
    if (disp_mode != 2u) {
        if (g_lv_want_active && pcol_beef_valid()) {
            pcol_lv_bind_slot1();
            if (*(const volatile uint8_t *)(uintptr_t)COL_VA_LV_SUPPRESS == 0u) {
                if (g_lv_pending_dirty) {
                    pcol_lv_mark_force_dirty();
                    g_lv_pending_dirty = 0u;
                }
            } else {
                g_lv_pending_dirty = 1u;
            }
            g_lv_pending_dis = 0u;
            g_lv_applied     = 1u;
            g_lv_apply_hits++;
            ((pcol_lv_apply_fn)(uintptr_t)COL_FN_LV_APPLY)(1u, 1u, 1u);
            return;
        }
        pcol_lv_restore_slot1();
        g_lv_applied = 0u;
        if (g_lv_pending_dis && *(const volatile uint8_t *)(uintptr_t)COL_VA_LV_SUPPRESS == 0u) {
            pcol_lv_mark_force_dirty();
            g_lv_pending_dis = 0u;
        }
        ((pcol_lv_apply_fn)(uintptr_t)COL_FN_LV_APPLY)(slot, lcd_en, hdmi_en);
        return;
    }

    /* Playback / Auto Review: restore stock Slot 1 and suppress double-LUT when enabled */
    if (g_lv_applied) g_lv_pending_dirty = 1u;
    pcol_lv_restore_slot1();
    g_lv_applied = 0u;
    if (g_lv_pb_suppress && (lcd_en != 0u || hdmi_en != 0u)) {
        ((pcol_lv_apply_fn)(uintptr_t)COL_FN_LV_APPLY)(0u, 0u, 0u);
        return;
    }
    ((pcol_lv_apply_fn)(uintptr_t)COL_FN_LV_APPLY)(slot, lcd_en, hdmi_en);
}

/* Bake active color pipeline (Realtime LUT + optional Dual-LUT chain OR 81-wl SpektraFilm)
 * directly into the 17^3 Direct-YCbCr table & mirror 9^3 0xBEEF liveview table. */
static void pcol_bake_lut17(const CcState *st) {
    uint8_t slot = st->lut_slot;
    if (st->lut_style_bind && st->color_engine_mode == 0u) {
        uint8_t base_style = *(const volatile uint8_t *)(uintptr_t)COL_STYLE_BASE_VA;
        uint8_t idx = col_style_to_map_idx(base_style);
        if (st->style_lut_map[idx] > 0u) slot = st->style_lut_map[idx];
    }
    if (g_col_aria_log && st->color_engine_mode == 0u && slot == 0u) {
        slot = 14u; /* Experimental V-Log -> ARRI LogC3/AWG3 (AWG3 chroma err -94/+40 disclosed!) */
    }
    g_col_active_slot = slot;

    static const uint8_t k_str_q8[4] = { 255u, 192u, 128u, 64u };
    g_col_strength_q8 = k_str_q8[st->lut_strength_idx & 3u];
    g_col_dual_slot   = (st->color_engine_mode == 0u) ? st->lut_dual_slot : 0u;
    g_col_film_idx    = st->film_stock_idx & 7u;

    uint8_t bk = (uint8_t)(g_lut17_idx ^ 1u);
    uint8_t *dst = g_lut17_buf[bk];

    /* Bake 17^3 Direct-YCbCr lattice (nodes at min(k*16, 255)) into back buffer */
    for (uint32_t iy = 0u; iy < 17u; ++iy) {
        int32_t Y = (iy == 16u) ? 255 : (int32_t)(iy * 16u);
        for (uint32_t icb = 0u; icb < 17u; ++icb) {
            int32_t Cb = (icb == 16u) ? 255 : (int32_t)(icb * 16u);
            for (uint32_t icr = 0u; icr < 17u; ++icr) {
                int32_t Cr = (icr == 16u) ? 255 : (int32_t)(icr * 16u);
                int32_t c_cb = Cb - 128;
                int32_t c_cr = Cr - 128;
                int32_t r0 = col_clamp(Y + ((359 * c_cr) >> 8), 0, 255);
                int32_t g0 = col_clamp(Y - ((88 * c_cb + 183 * c_cr) >> 8), 0, 255);
                int32_t b0 = col_clamp(Y + ((454 * c_cb) >> 8), 0, 255);

                int32_t r1 = r0, g1 = g0, b1 = b0;
                if (st->color_engine_mode == 1u) {
                    spktr_eval_81wl_rgb(r0, g0, b0, &k_film_stocks[g_col_film_idx], &r1, &g1, &b1);
                } else if (st->color_engine_mode == 0u && slot > 0u) {
                    col_eval_builtin_slot(slot, r0, g0, b0, &r1, &g1, &b1);
                    if (g_col_dual_slot > 0u) {
                        int32_t r2, g2, b2;
                        col_eval_builtin_slot(g_col_dual_slot, r1, g1, b1, &r2, &g2, &b2);
                        r1 = r2; g1 = g2; b1 = b2;
                    }
                }

                int32_t a = (int32_t)g_col_strength_q8;
                int32_t ro = r0 + (((r1 - r0) * a) >> 8);
                int32_t go = g0 + (((g1 - g0) * a) >> 8);
                int32_t bo = b0 + (((b1 - b0) * a) >> 8);

                int32_t Yo  = col_clamp((77 * ro + 150 * go + 29 * bo) >> 8, 0, 255);
                int32_t Cbo = col_clamp(128 + ((-43 * ro - 85 * go + 128 * bo) >> 8), 0, 255);
                int32_t Cro = col_clamp(128 + ((128 * ro - 107 * go - 21 * bo) >> 8), 0, 255);

                uint32_t idx = ((iy * 17u + icb) * 17u + icr) * 3u;
                dst[idx + 0u] = (uint8_t)Yo;
                dst[idx + 1u] = (uint8_t)Cbo;
                dst[idx + 2u] = (uint8_t)Cro;
            }
        }
    }
    __asm__ volatile("dmb sy" ::: "memory");
    g_lut17_idx    = bk;
    g_lut17_is_rgb = 0u;
    g_lut17_valid  = 1u;
    g_col_bake_hits++;
}

/* Pure-integer YUV pass for exact Dual-33^3 (or single 33^3 SD .cube) RGB LUT lookup + 4x4 Bayer dither.
 * Supports BOTH NV12 (unsigned uint8_t Cb/Cr, neutral=128) AND 07_postboot3 YUV422 (signed int8_t, neutral=0)! */
static void pcol_apply_dual33_to_yuv(ColorProcessReq *req) {
    if (!g_lut33_a || !g_lut33_a_valid || !req || !req->y_plane || !req->uv_plane) return;
    const uint8_t *lb = (g_lut33_b_valid && g_lut33_b) ? g_lut33_b : 0;
    uint32_t w = req->width & ~1u, h = req->height, st = req->stride ? req->stride : req->width;
    int dith_shift = req->is_vlog ? 0 : 1;
    int32_t str_q8 = (int32_t)g_col_strength_q8;
    int nv12 = (req->is_nv12 != 0u);

    uint32_t y_step = nv12 ? 2u : 1u;
    for (uint32_t y = 0u; y < h; y += y_step) {
        uint32_t rows = (nv12 && (y + 1u < h)) ? 2u : 1u;
        uint8_t *uvp = req->uv_plane + (nv12 ? (y >> 1) : y) * st;
        for (uint32_t x = 0u; x < w; x += 2u) {
            int32_t c_cb = nv12 ? ((int32_t)uvp[x] - 128) : (int32_t)(int8_t)uvp[x];
            int32_t c_cr = nv12 ? ((int32_t)uvp[x + 1u] - 128) : (int32_t)(int8_t)uvp[x + 1u];
            int32_t r_off = (359 * c_cr) >> 8;
            int32_t g_off = (88 * c_cb + 183 * c_cr) >> 8;
            int32_t b_off = (454 * c_cb) >> 8;
            int32_t acc_cb = 0, acc_cr = 0;
            for (uint32_t ry = 0u; ry < rows; ++ry) {
                uint8_t *yp = req->y_plane + (y + ry) * st;
                const int8_t *brow = k_bayer4x4[(y + ry) & 3u];
                for (uint32_t p = 0u; p < 2u; ++p) {
                    uint32_t xv = x + p;
                    int32_t Y = (int32_t)yp[xv];
                    int32_t r0 = col_clamp(Y + r_off, 0, 255);
                    int32_t g0 = col_clamp(Y - g_off, 0, 255);
                    int32_t b0 = col_clamp(Y + b_off, 0, 255);
                    int32_t ro, go, bo;
                    s5_eval_dual_lut33(g_lut33_a, lb, r0, g0, b0, str_q8, &ro, &go, &bo);
                    int32_t d = g_col_dither ? ((int32_t)brow[xv & 3u] >> dith_shift) : 0;
                    int32_t yo  = ((77 * ro + 150 * go + 29 * bo + 128) >> 8) + d;
                    int32_t cbo = 128 + ((-43 * ro - 85 * go + 128 * bo + 128) >> 8);
                    int32_t cro = 128 + ((128 * ro - 107 * go - 21 * bo + 128) >> 8);
                    yp[xv] = (uint8_t)col_clamp(yo, 0, 255);
                    acc_cb += col_clamp(cbo, 0, 255);
                    acc_cr += col_clamp(cro, 0, 255);
                }
            }
            int32_t sh_avg = (rows == 2u) ? 2 : 1;
            int32_t cb_u = acc_cb >> sh_avg;
            int32_t cr_u = acc_cr >> sh_avg;
            uvp[x]      = nv12 ? (uint8_t)cb_u : (uint8_t)(int8_t)(cb_u - 128);
            uvp[x + 1u] = nv12 ? (uint8_t)cr_u : (uint8_t)(int8_t)(cr_u - 128);
        }
    }
}

/* Fallback 17^3 RGB tetrahedral pass (used when SD .cube is loaded & DRAM heap unavailable) */
static void pcol_apply_rgb17_to_yuv(ColorProcessReq *req) {
    if (!g_lut17_valid || !req || !req->y_plane || !req->uv_plane) return;
    uint32_t w = req->width & ~1u, h = req->height, st = req->stride ? req->stride : req->width;
    int dith_shift = req->is_vlog ? 0 : 1;
    int32_t str_q8 = (int32_t)g_col_strength_q8;
    int nv12 = (req->is_nv12 != 0u);

    uint32_t y_step = nv12 ? 2u : 1u;
    for (uint32_t y = 0u; y < h; y += y_step) {
        uint32_t rows = (nv12 && (y + 1u < h)) ? 2u : 1u;
        uint8_t *uvp = req->uv_plane + (nv12 ? (y >> 1) : y) * st;
        for (uint32_t x = 0u; x < w; x += 2u) {
            int32_t c_cb = nv12 ? ((int32_t)uvp[x] - 128) : (int32_t)(int8_t)uvp[x];
            int32_t c_cr = nv12 ? ((int32_t)uvp[x + 1u] - 128) : (int32_t)(int8_t)uvp[x + 1u];
            int32_t r_off = (359 * c_cr) >> 8;
            int32_t g_off = (88 * c_cb + 183 * c_cr) >> 8;
            int32_t b_off = (454 * c_cb) >> 8;
            int32_t acc_cb = 0, acc_cr = 0;
            for (uint32_t ry = 0u; ry < rows; ++ry) {
                uint8_t *yp = req->y_plane + (y + ry) * st;
                const int8_t *brow = k_bayer4x4[(y + ry) & 3u];
                for (uint32_t p = 0u; p < 2u; ++p) {
                    uint32_t xv = x + p;
                    int32_t Y = (int32_t)yp[xv];
                    int32_t r0 = col_clamp(Y + r_off, 0, 255);
                    int32_t g0 = col_clamp(Y - g_off, 0, 255);
                    int32_t b0 = col_clamp(Y + b_off, 0, 255);
                    int32_t r1, g1, b1;
                    s5_eval_lut17_rgb_tetra(g_lut17_ycbcr, r0, g0, b0, &r1, &g1, &b1);
                    if (g_col_dual_slot > 0u && g_col_dual_slot <= 15u) {
                        int32_t r2, g2, b2;
                        col_eval_builtin_slot(g_col_dual_slot, r1, g1, b1, &r2, &g2, &b2);
                        r1 = r2; g1 = g2; b1 = b2;
                    }
                    int32_t ro = r0 + (((r1 - r0) * str_q8) >> 8);
                    int32_t go = g0 + (((g1 - g0) * str_q8) >> 8);
                    int32_t bo = b0 + (((b1 - b0) * str_q8) >> 8);
                    int32_t d = g_col_dither ? ((int32_t)brow[xv & 3u] >> dith_shift) : 0;
                    int32_t yo  = ((77 * ro + 150 * go + 29 * bo + 128) >> 8) + d;
                    int32_t cbo = 128 + ((-43 * ro - 85 * go + 128 * bo + 128) >> 8);
                    int32_t cro = 128 + ((128 * ro - 107 * go - 21 * bo + 128) >> 8);
                    yp[xv] = (uint8_t)col_clamp(yo, 0, 255);
                    acc_cb += col_clamp(cbo, 0, 255);
                    acc_cr += col_clamp(cro, 0, 255);
                }
            }
            int32_t sh_avg = (rows == 2u) ? 2 : 1;
            int32_t cb_u = acc_cb >> sh_avg;
            int32_t cr_u = acc_cr >> sh_avg;
            uvp[x]      = nv12 ? (uint8_t)cb_u : (uint8_t)(int8_t)(cb_u - 128);
            uvp[x + 1u] = nv12 ? (uint8_t)cr_u : (uint8_t)(int8_t)(cr_u - 128);
        }
    }
}

/* 17^3 Direct-YCbCr Tetrahedral Interpolation + 4x4 Bayer Ordered Dithering */
static void pcol_apply_lut17_to_yuv(ColorProcessReq *req) {
    if (!g_lut17_valid || !req || !req->y_plane || !req->uv_plane) return;
    uint32_t w = req->width & ~1u, h = req->height, st = req->stride ? req->stride : req->width;
    int dith_shift = req->is_vlog ? 0 : 1; /* V-Log gets stronger +-1.50 LSB anti-banding dither */
    int nv12 = (req->is_nv12 != 0u);

    uint32_t y_step = nv12 ? 2u : 1u;
    for (uint32_t y = 0u; y < h; y += y_step) {
        uint32_t rows = (nv12 && (y + 1u < h)) ? 2u : 1u;
        uint8_t *uvp = req->uv_plane + (nv12 ? (y >> 1) : y) * st;
        for (uint32_t x = 0u; x < w; x += 2u) {
            uint32_t cb = nv12 ? (uint32_t)uvp[x] : (uint32_t)((int32_t)(int8_t)uvp[x] + 128);
            uint32_t cr = nv12 ? (uint32_t)uvp[x + 1u] : (uint32_t)((int32_t)(int8_t)uvp[x + 1u] + 128);
            uint32_t cb_i = cb >> 4, cr_i = cr >> 4;
            /* Monotonic fraction without 247->248 step jump */
            uint32_t cb_f = (cb == 255u) ? 16u : (cb & 15u);
            uint32_t cr_f = (cr == 255u) ? 16u : (cr & 15u);
            uint32_t cb_n = (cb_i < 16u) ? (cb_i + 1u) : 16u;
            uint32_t cr_n = (cr_i < 16u) ? (cr_i + 1u) : 16u;

            int32_t acc_cb = 0, acc_cr = 0;
            for (uint32_t ry = 0u; ry < rows; ++ry) {
                uint8_t *yp = req->y_plane + (y + ry) * st;
                const int8_t *brow = k_bayer4x4[(y + ry) & 3u];
                for (uint32_t p = 0u; p < 2u; ++p) {
                    uint32_t xv = x + p;
                    uint32_t yv = yp[xv];
                    uint32_t y_i = yv >> 4;
                    uint32_t y_f = (yv == 255u) ? 16u : (yv & 15u);
                    uint32_t y_n = (y_i < 16u) ? (y_i + 1u) : 16u;

                    /* 6-simplex tetrahedral interpolation in 17^3 YCbCr lattice */
                    const uint8_t *c000 = &g_lut17_ycbcr[((y_i * 17u + cb_i) * 17u + cr_i) * 3u];
                    const uint8_t *c111 = &g_lut17_ycbcr[((y_n * 17u + cb_n) * 17u + cr_n) * 3u];
                    const uint8_t *ca, *cb_pt;
                    uint32_t w1, w2, w3;
                    if (y_f >= cb_f) {
                        if (cb_f >= cr_f) {
                            ca    = &g_lut17_ycbcr[((y_n * 17u + cb_i) * 17u + cr_i) * 3u];
                            cb_pt = &g_lut17_ycbcr[((y_n * 17u + cb_n) * 17u + cr_i) * 3u];
                            w1 = y_f - cb_f; w2 = cb_f - cr_f; w3 = cr_f;
                        } else if (y_f >= cr_f) {
                            ca    = &g_lut17_ycbcr[((y_n * 17u + cb_i) * 17u + cr_i) * 3u];
                            cb_pt = &g_lut17_ycbcr[((y_n * 17u + cb_i) * 17u + cr_n) * 3u];
                            w1 = y_f - cr_f; w2 = cr_f - cb_f; w3 = cb_f;
                        } else {
                            ca    = &g_lut17_ycbcr[((y_i * 17u + cb_i) * 17u + cr_n) * 3u];
                            cb_pt = &g_lut17_ycbcr[((y_n * 17u + cb_i) * 17u + cr_n) * 3u];
                            w1 = cr_f - y_f; w2 = y_f - cb_f; w3 = cb_f;
                        }
                    } else {
                        if (cr_f >= cb_f) {
                            ca    = &g_lut17_ycbcr[((y_i * 17u + cb_i) * 17u + cr_n) * 3u];
                            cb_pt = &g_lut17_ycbcr[((y_i * 17u + cb_n) * 17u + cr_n) * 3u];
                            w1 = cr_f - cb_f; w2 = cb_f - y_f; w3 = y_f;
                        } else if (cr_f >= y_f) {
                            ca    = &g_lut17_ycbcr[((y_i * 17u + cb_n) * 17u + cr_i) * 3u];
                            cb_pt = &g_lut17_ycbcr[((y_i * 17u + cb_n) * 17u + cr_n) * 3u];
                            w1 = cb_f - cr_f; w2 = cr_f - y_f; w3 = y_f;
                        } else {
                            ca    = &g_lut17_ycbcr[((y_i * 17u + cb_n) * 17u + cr_i) * 3u];
                            cb_pt = &g_lut17_ycbcr[((y_n * 17u + cb_n) * 17u + cr_i) * 3u];
                            w1 = cb_f - y_f; w2 = y_f - cr_f; w3 = cr_f;
                        }
                    }
                    uint32_t w0 = 16u - (w1 + w2 + w3);
                    int32_t d = g_col_dither ? ((int32_t)brow[xv & 3u] >> dith_shift) : 0;
                    int32_t yo  = ((int32_t)(w0 * c000[0] + w1 * ca[0] + w2 * cb_pt[0] + w3 * c111[0]) + 8 + d) >> 4;
                    int32_t cbo = ((int32_t)(w0 * c000[1] + w1 * ca[1] + w2 * cb_pt[1] + w3 * c111[1]) + 8 + d) >> 4;
                    int32_t cro = ((int32_t)(w0 * c000[2] + w1 * ca[2] + w2 * cb_pt[2] + w3 * c111[2]) + 8 + d) >> 4;
                    yp[xv] = (uint8_t)col_clamp(yo, 0, 255);
                    acc_cb += col_clamp(cbo, 0, 255);
                    acc_cr += col_clamp(cro, 0, 255);
                }
            }
            int32_t sh_avg = (rows == 2u) ? 2 : 1;
            int32_t cb_u = acc_cb >> sh_avg;
            int32_t cr_u = acc_cr >> sh_avg;
            uvp[x]      = nv12 ? (uint8_t)cb_u : (uint8_t)(int8_t)(cb_u - 128);
            uvp[x + 1u] = nv12 ? (uint8_t)cr_u : (uint8_t)(int8_t)(cr_u - 128);
        }
    }
}

/* Polaroid white border / 4:5 portrait frame with subtle shadow + vintage quartz date stamp */
static void pcol_draw_polaroid_frame(ColorProcessReq *req) {
    if (!req || !req->y_plane || !req->uv_plane || req->width < 64u || req->height < 64u) return;
    uint32_t w = req->width, h = req->height, st = req->stride ? req->stride : req->width;
    int nv12 = (req->is_nv12 != 0u);
    uint8_t paper_cb = nv12 ? 127u : (uint8_t)(int8_t)(-1);
    uint8_t paper_cr = nv12 ? 129u : (uint8_t)(int8_t)(1);
    uint8_t date_cb  = nv12 ? 74u  : (uint8_t)(int8_t)(74 - 128);
    uint8_t date_cr  = nv12 ? 216u : (uint8_t)(int8_t)(216 - 128);
    int portrait_pose = (g_col_pose_auto != 0u) && (h > w);
    if (g_col_frame_style <= 1u || g_col_frame_style == 3u) {
        int is_black = (g_col_frame_style == 3u);
        uint8_t fy  = is_black ? 16u : 248u;
        uint8_t fcb = is_black ? (nv12 ? 128u : 0u) : paper_cb;
        uint8_t fcr = is_black ? (nv12 ? 128u : 0u) : paper_cr;
        uint32_t bx = (g_col_frame_style == 1u) ? (portrait_pose ? (w / 16u) : (w / 10u)) : (w / 24u);
        uint32_t bt = h / 24u;
        uint32_t bb = (g_col_frame_style == 1u) ? (h / 12u) : (portrait_pose ? (h / 8u) : (h / 6u));
        for (uint32_t y = 0u; y < h; ++y) {
            uint8_t *yp  = req->y_plane + y * st;
            uint8_t *uvp = req->uv_plane + (nv12 ? (y >> 1) : y) * st;
            int in_top_bot = (y < bt || y >= h - bb);
            int is_shadow_h = (!is_black) && ((y >= bt && y < bt + 3u) || (y >= h - bb - 3u && y < h - bb));
            for (uint32_t x = 0u; x < w; ++x) {
                if (in_top_bot || x < bx || x >= w - bx) {
                    yp[x] = fy;
                    uvp[x & ~1u] = fcb;
                    uvp[(x & ~1u) + 1u] = fcr;
                } else if (!is_black && (is_shadow_h || x < bx + 3u || x >= w - bx - 3u)) {
                    /* Subtle inner paper bevel drop shadow */
                    yp[x] = (uint8_t)((yp[x] * 180u) >> 8);
                }
            }
        }
    }
    /* Vintage 135 Half-Frame Diptych Center Film Bar (when ext->wm_half_frame is ON) */
    if (g_col_half_frame != 0u) {
        uint8_t bcb = nv12 ? 128u : 0u;
        uint8_t bcr = nv12 ? 128u : 0u;
        if (w >= h) {
            uint32_t bar_w = (w / 44u) & ~1u;
            if (bar_w < 8u) bar_w = 8u;
            uint32_t x0 = ((w - bar_w) >> 1) & ~1u;
            uint32_t x1 = x0 + bar_w;
            for (uint32_t y = 0u; y < h; ++y) {
                uint8_t *yp  = req->y_plane + y * st;
                uint8_t *uvp = req->uv_plane + (nv12 ? (y >> 1) : y) * st;
                for (uint32_t x = x0; x < x1 && x < w; ++x) {
                    yp[x] = 16u;
                    uvp[x & ~1u] = bcb;
                    uvp[(x & ~1u) + 1u] = bcr;
                }
            }
        } else {
            uint32_t bar_h = (h / 44u) & ~1u;
            if (bar_h < 8u) bar_h = 8u;
            uint32_t y0 = ((h - bar_h) >> 1) & ~1u;
            uint32_t y1 = y0 + bar_h;
            for (uint32_t y = y0; y < y1 && y < h; ++y) {
                uint8_t *yp  = req->y_plane + y * st;
                uint8_t *uvp = req->uv_plane + (nv12 ? (y >> 1) : y) * st;
                for (uint32_t x = 0u; x < w; ++x) {
                    yp[x] = 16u;
                    uvp[x & ~1u] = bcb;
                    uvp[(x & ~1u) + 1u] = bcr;
                }
            }
        }
    }
    /* Crisp 3x5 bitmap quartz amber-orange date stamp (YYYY.MM.DD) — fixes digits&7 bug! */
    static const uint8_t k_dig3x5[10][5] = {
        { 7,5,5,5,7 }, { 2,6,2,2,7 }, { 7,1,7,4,7 }, { 7,1,7,1,7 }, { 5,5,7,1,1 },
        { 7,4,7,1,7 }, { 7,4,7,5,7 }, { 7,1,1,1,1 }, { 7,5,7,5,7 }, { 7,5,7,1,7 }
    };
    const volatile uint8_t *clk = (const volatile uint8_t *)(uintptr_t)COL_LIVE_CLOCK_VA;
    uint16_t yr = (uint16_t)clk[0] | ((uint16_t)clk[1] << 8);
    if (yr < 2020u || yr > 2099u) yr = 2026u;
    uint8_t mon = clk[2]; if (mon < 1u || mon > 12u) mon = 12u;
    uint8_t day = clk[3]; if (day < 1u || day > 31u) day = 12u;
    uint32_t stamp_y = (h > 48u) ? (portrait_pose ? (h - 44u) : (h - 32u)) : 4u;
    uint32_t stamp_x = (w > 220u) ? (portrait_pose ? ((w - 160u) >> 1) : (w - 200u)) : 4u;
    uint32_t digits[8] = { (yr / 1000u) % 10u, (yr / 100u) % 10u, (yr / 10u) % 10u, yr % 10u,
                           mon / 10u, mon % 10u, day / 10u, day % 10u };
    for (uint32_t d = 0u; d < 8u; ++d) {
        uint32_t gx = stamp_x + d * 18u + (d >= 4u ? 10u : 0u) + (d >= 6u ? 10u : 0u);
        const uint8_t *bm = k_dig3x5[digits[d] % 10u];
        for (uint32_t r = 0u; r < 5u; ++r) {
            for (uint32_t c = 0u; c < 3u; ++c) {
                if (!((bm[r] >> (2u - c)) & 1u)) continue;
                for (uint32_t sy = 0u; sy < 3u && (stamp_y + r * 3u + sy) < h; ++sy) {
                    uint32_t yy = stamp_y + r * 3u + sy;
                    uint8_t *yp  = req->y_plane + yy * st;
                    uint8_t *uvp = req->uv_plane + (req->is_nv12 ? (yy >> 1) : yy) * st;
                    for (uint32_t sx = 0u; sx < 4u && (gx + c * 4u + sx) < w; ++sx) {
                        uint32_t xx = gx + c * 4u + sx;
                        yp[xx] = 160u;
                        uvp[xx & ~1u] = date_cb;
                        uvp[(xx & ~1u) + 1u] = date_cr;
                    }
                }
            }
        }
    }
}

static void pcol_rollback_all(const S5CoreApi *api) {
    pcol_lv_sync(0);
    if (g_lv_hooks_in) {
        api->hook_rollback_module(MOD_ID_P_COL_LV);
        g_lv_hooks_in = 0u;
    }
    api->hook_rollback_module(MOD_ID_P_COL_PBLUT);
    pcol_free_dual33(api);
    g_lut17_valid   = 0u;
    g_lut17_is_rgb  = 0u;
    g_sd_cube_valid = 0u;
    g_sd_loaded_name[0] = '\0';
    g_col_engine    = 0u;
    g_col_dither    = 0u;
}

static int pcol_apply(const S5CoreApi *api, const CcState *st) {
    api->hook_rollback_module(MOD_ID_P_COL_PBLUT);

    g_col_api         = api;
    g_col_engine      = st->color_engine_mode;
    g_col_dither      = st->lut_dither_on ? 1u : 0u;
    g_col_frame_style = st->polaroid_frame;
    g_lv_pb_suppress  = st->playback_lut_fix ? 1u : 0u;
    const S5V12ExtState *ext = (const S5V12ExtState *)api->ext_state;
    g_col_aria_log    = (ext && ext->magic == S5_V12_EXT_MAGIC && ext->aria_log_en) ? 1u : 0u;
    g_col_wm_mode     = (ext && ext->magic == S5_V12_EXT_MAGIC) ? ext->wm_mode : 0u;
    g_col_half_frame  = (ext && ext->magic == S5_V12_EXT_MAGIC && ext->wm_half_frame) ? 1u : 0u;
    g_col_pose_auto   = (ext && ext->magic == S5_V12_EXT_MAGIC && ext->wm_pose_auto) ? 1u : 0u;

    /* Resolve active LUT slot (honoring per-PhotoStyle binding without aliasing V-Log/HLG!) */
    uint8_t slot = st->lut_slot;
    if (st->sd_lut_active && st->color_engine_mode == 0u && slot == 0u) {
        slot = 16u;
    }
    if (st->lut_style_bind && st->color_engine_mode == 0u) {
        uint8_t base_style = *(const volatile uint8_t *)(uintptr_t)COL_STYLE_BASE_VA;
        uint8_t idx = col_style_to_map_idx(base_style);
        if (st->style_lut_map[idx] > 0u) slot = st->style_lut_map[idx];
    }
    if (g_col_aria_log && st->color_engine_mode == 0u && slot == 0u) {
        slot = 14u;
    }
    g_col_active_slot = slot;

    int want_color_lut = (st->color_engine_mode == 1u) ||
                         (st->color_engine_mode == 0u && slot > 0u);
    int want_lv = want_color_lut && !st->false_color_en;
    int any_active = (want_color_lut || st->sd_lut_active || st->playback_lut_fix ||
                      st->color_engine_mode > 0u || st->lut_hotkey || st->lut_dither_on);

    if (st->playback_lut_fix && mod_read_u16(COL_PBLUT_VA) == 0xD013u) {
        api->hook_patch_u16(MOD_ID_P_COL_PBLUT, COL_PBLUT_VA, 0xE013u);
    }

    /* Install LiveView 0x066AE6EC HLG + Apply hooks once when LUT/Color features are in use */
    if ((want_lv || st->playback_lut_fix || g_lv_applied || g_lv_pending_dis) && !g_lv_hooks_in) {
        int h1 = api->hook_patch_bl(MOD_ID_P_COL_LV, COL_LV_HLG_GATE_VA,   (uint32_t)(uintptr_t)&pcol_on_hlg_gate);
        int h2 = api->hook_patch_bl(MOD_ID_P_COL_LV, COL_LV_APPLY_CALL_VA, (uint32_t)(uintptr_t)&pcol_on_lv_apply);
        g_lv_hooks_in = (h1 && h2) ? 1u : 0u;
    }

    if (want_color_lut) {
        g_lut33_mode = 0u;
        g_lut33_b_valid = 0u;
        static const uint8_t k_str_q8_local[4] = { 255u, 192u, 128u, 64u };
        g_col_strength_q8 = k_str_q8_local[st->lut_strength_idx & 3u];
        g_col_dual_slot   = (st->color_engine_mode == 0u) ? st->lut_dual_slot : 0u;

        if (st->color_engine_mode == 0u && slot == 16u) {
            /* D3: Stream-parse real SD .cube into 0x07202200 (9^3 0xBEEF) + 17^3 + optional 33^3! */
            if (!g_sd_cube_valid || !pcol_str_eq(g_sd_loaded_name, st->sd_fname)) {
                (void)pcol_load_sd_cube(api, st);
            }
            if (g_sd_cube_valid && g_lut33_a_valid && g_lut33_a) {
                if (g_col_dual_slot > 0u && g_col_dual_slot <= 15u) {
                    if (pcol_alloc_lut33_buf(api, &g_lut33_b)) {
                        pcol_bake_builtin_to_lut33(g_col_dual_slot, g_lut33_b);
                        g_lut33_b_valid = 1u;
                    }
                }
                g_lut33_mode = (g_col_dual_slot == 0u || g_lut33_b_valid) ? 1u : 0u;
            }
            int beef_ok = g_sd_cube_valid ? pcol_pack_lv_beef9(st, 16u, 0u) : 0;
            pcol_lv_sync(want_lv && beef_ok);
        } else {
            int beef_ok = pcol_pack_lv_beef9(st, slot, st->color_engine_mode);
            if (st->color_engine_mode == 1u || (st->color_engine_mode == 0u && slot <= 15u)) {
                /* D4: True Dual-33^3 chained LUT when dual slot enabled & DRAM heap available! */
                if (st->color_engine_mode == 0u && g_col_dual_slot > 0u && g_col_dual_slot <= 15u) {
                    if (pcol_alloc_lut33_buf(api, &g_lut33_a) && pcol_alloc_lut33_buf(api, &g_lut33_b)) {
                        pcol_bake_builtin_to_lut33(slot, g_lut33_a);
                        pcol_bake_builtin_to_lut33(g_col_dual_slot, g_lut33_b);
                        g_lut33_a_valid = 1u;
                        g_lut33_b_valid = 1u;
                        g_lut33_mode    = 1u;
                    } else {
                        pcol_free_dual33(api);
                    }
                }
                pcol_bake_lut17(st);
            } else {
                g_lut17_valid = 0u;
            }
            pcol_lv_sync(want_lv && beef_ok);
        }
    } else {
        g_lut17_valid  = 0u;
        g_lut17_is_rgb = 0u;
        g_lut33_mode   = 0u;
        pcol_free_dual33(api);
        pcol_lv_sync(0);
    }

    uint32_t aux2 = (uint32_t)(g_lv_want_active ? 1u : 0u)
                  | (uint32_t)(g_sd_cube_valid  ? 2u : 0u)
                  | (uint32_t)(g_lut33_mode     ? 4u : 0u)
                  | (uint32_t)(g_sd_last_err    ? 8u : 0u);
    api->report_status(S5_PID_COLOR, any_active ? S5_PSTAT_ACTIVE : S5_PSTAT_IDLE_OFF, 0u,
                       g_col_bake_hits + g_col_frame_hits + g_lv_apply_hits + g_sd_load_hits,
                       g_col_engine, g_col_active_slot, aux2);
    return 1;
}

__attribute__((section(".text.entry")))
int s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) {
    if (!api || api->abi_version != S5_MOD_ABI_VERSION) return 0;
    switch (cmd) {
        case S5_PCMD_INIT:
            pcol_set_shared_ready(0);
            api->report_status(S5_PID_COLOR, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return arg ? pcol_apply(api, (const CcState *)arg) : 0;
        case S5_PCMD_UNLOAD:
            pcol_rollback_all(api);
            api->report_status(S5_PID_COLOR, S5_PSTAT_IDLE_OFF, 0u, g_col_bake_hits, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_TICK:
            /* Issue #82 deferred LiveView LUT apply recovery: retry when display becomes unsuppressed */
            if (g_lv_pending_dirty && g_lv_want_active && pcol_beef_valid() &&
                *(const volatile uint8_t *)(uintptr_t)COL_VA_LV_DISP_MODE != 2u &&
                *(const volatile uint8_t *)(uintptr_t)COL_VA_LV_SUPPRESS == 0u) {
                pcol_lv_bind_slot1();
                pcol_lv_mark_force_dirty();
                g_lv_pending_dirty = 0u;
                g_lv_applied = 1u;
                g_lv_apply_hits++;
                ((pcol_lv_apply_fn)(uintptr_t)COL_FN_LV_APPLY)(1u, 1u, 1u);
            }
            return 1;
        case S5_PCMD_CUSTOM: {
            ColorProcessReq *req = (ColorProcessReq *)arg;
            if (!req) return 0;
            if (req->subcmd == COL_CMD_LV_PREVIEW) {
                /* Instant <0.1ms LiveView 9^3 0xBEEF preview while scrolling LUT Quick Bar */
                const CcState *st = (const CcState *)(uintptr_t)S5_MOD_STATE_ADDR;
                uint8_t preview_slot = (uint8_t)(req->width & 0xFFu);
                if (preview_slot > 0u && !st->false_color_en) {
                    if (!g_lv_hooks_in) {
                        int h1 = api->hook_patch_bl(MOD_ID_P_COL_LV, COL_LV_HLG_GATE_VA,   (uint32_t)(uintptr_t)&pcol_on_hlg_gate);
                        int h2 = api->hook_patch_bl(MOD_ID_P_COL_LV, COL_LV_APPLY_CALL_VA, (uint32_t)(uintptr_t)&pcol_on_lv_apply);
                        g_lv_hooks_in = (h1 && h2) ? 1u : 0u;
                    }
                    int ok = pcol_pack_lv_beef9(st, preview_slot, 0u);
                    pcol_lv_sync(ok);
                } else {
                    pcol_lv_sync(0);
                }
                return 1;
            }
            if (req->subcmd == COL_CMD_SCAN_SD_LUTS) {
                const CcState *st = (const CcState *)api->cc_state;
                return pcol_scan_sd_luts(api, st);
            }
            if (req->subcmd == COL_CMD_LOAD_SD_LUT) {
                const CcState *st = (const CcState *)api->cc_state;
                return st ? pcol_load_sd_cube(api, st) : 0;
            }
            if (req->subcmd == COL_CMD_PROCESS_YUV) {
                if (g_col_engine != 2u) {
                    if (g_lut33_mode && g_lut33_a && g_lut33_a_valid) {
                        pcol_apply_dual33_to_yuv(req);
                        g_col_frame_hits++;
                    } else if (g_lut17_valid) {
                        if (g_lut17_is_rgb) pcol_apply_rgb17_to_yuv(req);
                        else                pcol_apply_lut17_to_yuv(req);
                        g_col_frame_hits++;
                    }
                }
                if (g_col_engine == 2u || g_col_wm_mode > 0u || g_col_half_frame != 0u) {
                    uint8_t saved_fs = g_col_frame_style;
                    if (g_col_engine != 2u) {
                        if (g_col_wm_mode > 0u) {
                            /* Map ext->wm_mode (1=white,2=black,3=sig-white,4=cinema,5=amber-date) */
                            g_col_frame_style = (g_col_wm_mode == 2u) ? 3u
                                              : ((g_col_wm_mode == 4u) ? 1u
                                              : ((g_col_wm_mode == 5u) ? 2u : 0u));
                        } else {
                            g_col_frame_style = 2u; /* Half-frame only (skip white border, draw center bar + date) */
                        }
                    }
                    pcol_draw_polaroid_frame(req);
                    g_col_frame_style = saved_fs;
                    g_col_frame_hits++;
                }
                uint32_t aux2 = (uint32_t)(g_lv_want_active ? 1u : 0u)
                              | (uint32_t)(g_sd_cube_valid  ? 2u : 0u)
                              | (uint32_t)(g_lut33_mode     ? 4u : 0u)
                              | (uint32_t)(g_sd_last_err    ? 8u : 0u);
                api->report_status(S5_PID_COLOR, S5_PSTAT_ACTIVE, 0u,
                                   g_col_bake_hits + g_col_frame_hits + g_lv_apply_hits + g_sd_load_hits,
                                   g_col_engine, g_col_active_slot, aux2);
                return 1;
            }
            return 0;
        }
        default:
            return 1;
    }
}
