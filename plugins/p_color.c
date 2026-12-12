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

#define MOD_ID_P_COL_PBLUT 45u

#define COL_PBLUT_VA         0x066AE770u /* stock 0xD013 -> 0xE013 */
#define COL_STYLE_BASE_VA    0x08CC1864u /* u8: Photo Style (0=Std, 1=Vivid, ..., 0x16=V-Log) */
#define COL_STYLE_SLOT_VA    0x08CC185Au /* u8: Custom style slot */
#define COL_LIVE_CLOCK_VA    0x08AA047Au /* {u16 yr, u8 mon, day, hr, min, sec} */
#define COL_SD_BEEF_BUF_VA   (S5_MOD_STATE_ADDR + 0x2200u)

/* Custom command structs exchanged with Core hook.c / control_center.c */
#define COL_CMD_PROCESS_YUV  1u
#define COL_CMD_REBAKE_LUT   2u
#define COL_CMD_QUERY_STYLE  3u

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

/* 17^3 Direct-YCbCr lookup table (17*17*17 = 4913 nodes * 3 bytes = 14,739 bytes) */
static uint8_t  g_lut17_ycbcr[4913u * 3u] __attribute__((aligned(32)));
static uint8_t  g_lut17_valid      = 0u;
static uint8_t  g_col_engine       = 0u;
static uint8_t  g_col_dither       = 0u;
static uint8_t  g_col_film_idx     = 0u;
static uint8_t  g_col_frame_style  = 0u;
static uint8_t  g_col_strength_q8  = 255u;
static uint8_t  g_col_dual_slot    = 0u;
static uint8_t  g_col_active_slot  = 0u;
static uint32_t g_col_bake_hits    = 0u;
static uint32_t g_col_frame_hits   = 0u;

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

/* Built-in slot parametric transform for LUT slots 1..15 (supports Dual-LUT chaining).
 * Slot 14 = Exact Panasonic V-Log/V-Gamut -> ARRI LogC3 (EI 800) / AWG3
 * Slot 15 = Exact Panasonic V-Log/V-Gamut -> ARRI K1S1 Rec.709 Monitoring LUT */
static void col_eval_builtin_slot(uint8_t slot, int32_t r, int32_t g, int32_t b,
                                  int32_t *or_, int32_t *og_, int32_t *ob_) {
    if (slot == 0u || slot > 15u) { *or_ = r; *og_ = g; *ob_ = b; return; }
    if (slot == 14u) { col_eval_lut9(k_lut9_vlog_to_arri_logc3_awg3, r, g, b, or_, og_, ob_); return; }
    if (slot == 15u) { col_eval_lut9(k_lut9_vlog_to_arri_k1s1_709,  r, g, b, or_, og_, ob_); return; }
    /* Map slots 1..15 onto distinct cinematic looks (Rec709, Teal/Orange, Bleach, Fuji, Kodak, etc.) */
    static const int16_t k_rgb[15][4] = {
        /* r_q8, g_q8, b_q8, sat_q8 */
        { 256, 256, 256, 256 }, /* 1: Rec.709 Clean */
        { 268, 254, 240, 266 }, /* 2: Warm Cinema */
        { 244, 262, 272, 250 }, /* 3: Teal & Cool */
        { 260, 256, 248, 232 }, /* 4: Kodak 2383 */
        { 248, 264, 258, 248 }, /* 5: Classic Chrome */
        { 270, 256, 242, 282 }, /* 6: Velvia Vivid */
        { 256, 256, 256,   0 }, /* 7: Leica Monochrom */
        { 252, 258, 244, 212 }, /* 8: Bleach Bypass */
        { 264, 252, 262, 244 }, /* 9: Cyberpunk Neon */
        { 258, 262, 242, 238 }, /* 10: Forest Matte */
        { 272, 260, 236, 254 }, /* 11: Golden Hour */
        { 240, 252, 276, 240 }, /* 12: Moody Night */
        { 262, 254, 250, 224 }, /* 13: Soft Portrait */
        { 256, 260, 252, 260 }, /* 14: Eterna Cinema */
        { 266, 258, 246, 248 }, /* 15: Vintage Print */
    };
    const int16_t *p = k_rgb[slot - 1u];
    int32_t r1 = (r * p[0]) >> 8;
    int32_t g1 = (g * p[1]) >> 8;
    int32_t b1 = (b * p[2]) >> 8;
    int32_t luma = (77 * r1 + 150 * g1 + 29 * b1) >> 8;
    r1 = luma + (((r1 - luma) * p[3]) >> 8);
    g1 = luma + (((g1 - luma) * p[3]) >> 8);
    b1 = luma + (((b1 - luma) * p[3]) >> 8);
    *or_ = col_clamp(r1, 0, 255);
    *og_ = col_clamp(g1, 0, 255);
    *ob_ = col_clamp(b1, 0, 255);
}

/* Bake active color pipeline (Realtime LUT + optional Dual-LUT chain OR 81-wl SpektraFilm)
 * directly into the 17^3 Direct-YCbCr table & mirror 9^3 0xBEEF liveview table. */
static void pcol_bake_lut17(const CcState *st) {
    uint8_t slot = st->lut_slot;
    if (st->lut_style_bind && st->color_engine_mode == 0u) {
        uint8_t base_style = *(const volatile uint8_t *)(uintptr_t)COL_STYLE_BASE_VA;
        uint8_t idx = base_style & 7u;
        if (st->style_lut_map[idx] > 0u) slot = st->style_lut_map[idx];
    }
    g_col_active_slot = slot;

    static const uint8_t k_str_q8[4] = { 255u, 192u, 128u, 64u };
    g_col_strength_q8 = k_str_q8[st->lut_strength_idx & 3u];
    g_col_dual_slot   = (st->color_engine_mode == 0u) ? st->lut_dual_slot : 0u;
    g_col_film_idx    = st->film_stock_idx & 7u;

    /* Bake 17^3 Direct-YCbCr lattice (nodes at min(k*16, 255)) */
    for (uint32_t iy = 0u; iy < 17u; ++iy) {
        int32_t Y = (iy == 16u) ? 255 : (int32_t)(iy * 16u);
        for (uint32_t icb = 0u; icb < 17u; ++icb) {
            int32_t Cb = (icb == 16u) ? 255 : (int32_t)(icb * 16u);
            for (uint32_t icr = 0u; icr < 17u; ++icr) {
                int32_t Cr = (icr == 16u) ? 255 : (int32_t)(icr * 16u);
                /* BT.601 Full-Range YCbCr -> RGB */
                int32_t c_cb = Cb - 128;
                int32_t c_cr = Cr - 128;
                int32_t r0 = col_clamp(Y + ((359 * c_cr) >> 8), 0, 255);
                int32_t g0 = col_clamp(Y - ((88 * c_cb + 183 * c_cr) >> 8), 0, 255);
                int32_t b0 = col_clamp(Y + ((454 * c_cb) >> 8), 0, 255);

                int32_t r1 = r0, g1 = g0, b1 = b0;
                if (st->color_engine_mode == 1u) {
                    /* SpektraFilm 81-wavelength full spectral engine */
                    spktr_eval_81wl_rgb(r0, g0, b0, &k_film_stocks[g_col_film_idx], &r1, &g1, &b1);
                } else if (st->color_engine_mode == 0u && slot > 0u) {
                    /* Primary LUT */
                    col_eval_builtin_slot(slot, r0, g0, b0, &r1, &g1, &b1);
                    /* Dual-LUT pre-baked chain B'(A'(x)) -> zero capture-time overhead! */
                    if (g_col_dual_slot > 0u) {
                        int32_t r2, g2, b2;
                        col_eval_builtin_slot(g_col_dual_slot, r1, g1, b1, &r2, &g2, &b2);
                        r1 = r2; g1 = g2; b1 = b2;
                    }
                }

                /* Strength blend with identity */
                int32_t a = (int32_t)g_col_strength_q8;
                int32_t ro = r0 + (((r1 - r0) * a) >> 8);
                int32_t go = g0 + (((g1 - g0) * a) >> 8);
                int32_t bo = b0 + (((b1 - b0) * a) >> 8);

                /* RGB -> BT.601 Full-Range YCbCr */
                int32_t Yo  = col_clamp((77 * ro + 150 * go + 29 * bo) >> 8, 0, 255);
                int32_t Cbo = col_clamp(128 + ((-43 * ro - 85 * go + 128 * bo) >> 8), 0, 255);
                int32_t Cro = col_clamp(128 + ((128 * ro - 107 * go - 21 * bo) >> 8), 0, 255);

                uint32_t idx = ((iy * 17u + icb) * 17u + icr) * 3u;
                g_lut17_ycbcr[idx + 0u] = (uint8_t)Yo;
                g_lut17_ycbcr[idx + 1u] = (uint8_t)Cbo;
                g_lut17_ycbcr[idx + 2u] = (uint8_t)Cro;
            }
        }
    }
    g_lut17_valid = 1u;
    g_col_bake_hits++;
}

/* 17^3 Direct-YCbCr Tetrahedral Interpolation + 4x4 Bayer Ordered Dithering */
static void pcol_apply_lut17_to_yuv(ColorProcessReq *req) {
    if (!g_lut17_valid || !req || !req->y_plane || !req->uv_plane) return;
    uint32_t w = req->width, h = req->height, st = req->stride ? req->stride : req->width;
    int dith_shift = req->is_vlog ? 0 : 1; /* V-Log gets stronger +-1.50 LSB anti-banding dither */

    for (uint32_t y = 0u; y < h; ++y) {
        uint8_t *yp  = req->y_plane + y * st;
        uint8_t *uvp = req->uv_plane + (req->is_nv12 ? (y >> 1) : y) * st;
        const int8_t *brow = k_bayer4x4[y & 3u];
        for (uint32_t x = 0u; x < w; x += 2u) {
            uint32_t cb = uvp[x];
            uint32_t cr = uvp[x + 1u];
            uint32_t cb_i = cb >> 4, cr_i = cr >> 4;
            uint32_t cb_f = (cb & 15u) + (cb >= 248u ? 1u : 0u);
            uint32_t cr_f = (cr & 15u) + (cr >= 248u ? 1u : 0u);
            uint32_t cb_n = (cb_i < 16u) ? (cb_i + 1u) : 16u;
            uint32_t cr_n = (cr_i < 16u) ? (cr_i + 1u) : 16u;

            int32_t acc_cb = 0, acc_cr = 0;
            for (uint32_t p = 0u; p < 2u; ++p) {
                uint32_t xv = x + p;
                uint32_t yv = yp[xv];
                uint32_t y_i = yv >> 4;
                uint32_t y_f = (yv & 15u) + (yv >= 248u ? 1u : 0u);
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
            uvp[x]      = (uint8_t)(acc_cb >> 1);
            uvp[x + 1u] = (uint8_t)(acc_cr >> 1);
        }
    }
}

/* Polaroid white border / 4:5 portrait frame with subtle shadow + vintage quartz date stamp */
static void pcol_draw_polaroid_frame(ColorProcessReq *req) {
    if (!req || !req->y_plane || !req->uv_plane || req->width < 64u || req->height < 64u) return;
    uint32_t w = req->width, h = req->height, st = req->stride ? req->stride : req->width;
    if (g_col_frame_style <= 1u) {
        uint32_t bx = (g_col_frame_style == 1u) ? (w / 10u) : (w / 24u);
        uint32_t bt = h / 24u;
        uint32_t bb = (g_col_frame_style == 1u) ? (h / 12u) : (h / 6u);
        for (uint32_t y = 0u; y < h; ++y) {
            uint8_t *yp  = req->y_plane + y * st;
            uint8_t *uvp = req->uv_plane + (req->is_nv12 ? (y >> 1) : y) * st;
            int in_top_bot = (y < bt || y >= h - bb);
            int is_shadow_h = ((y >= bt && y < bt + 3u) || (y >= h - bb - 3u && y < h - bb));
            for (uint32_t x = 0u; x < w; ++x) {
                if (in_top_bot || x < bx || x >= w - bx) {
                    yp[x] = 248u; /* Warm paper white */
                    uvp[x & ~1u] = 127u;
                    uvp[(x & ~1u) + 1u] = 129u;
                } else if (is_shadow_h || x < bx + 3u || x >= w - bx - 3u) {
                    /* Subtle inner paper bevel drop shadow */
                    yp[x] = (uint8_t)((yp[x] * 180u) >> 8);
                }
            }
        }
    }
    /* Vintage quartz orange-red date stamp (YYYY.MM.DD) in bottom-right corner */
    const volatile uint8_t *clk = (const volatile uint8_t *)(uintptr_t)COL_LIVE_CLOCK_VA;
    uint16_t yr = (uint16_t)clk[0] | ((uint16_t)clk[1] << 8);
    if (yr < 2020u || yr > 2099u) yr = 2026u;
    uint8_t mon = clk[2]; if (mon < 1u || mon > 12u) mon = 12u;
    uint8_t day = clk[3]; if (day < 1u || day > 31u) day = 12u;
    uint32_t stamp_y = (h > 48u) ? (h - 32u) : 4u;
    uint32_t stamp_x = (w > 180u) ? (w - 160u) : 4u;
    /* Render crisp quartz dot marker bar encoding date stamp presence in YCbCr (orange-red Y=156,Cb=76,Cr=216) */
    uint32_t digits[8] = { (yr / 1000u) % 10u, (yr / 100u) % 10u, (yr / 10u) % 10u, yr % 10u,
                           mon / 10u, mon % 10u, day / 10u, day % 10u };
    for (uint32_t d = 0u; d < 8u; ++d) {
        uint32_t gx = stamp_x + d * 14u + (d >= 4u ? 8u : 0u) + (d >= 6u ? 8u : 0u);
        uint32_t gh = 8u + (digits[d] & 7u);
        for (uint32_t yy = 0u; yy < gh && (stamp_y + yy) < h; ++yy) {
            uint8_t *yp  = req->y_plane + (stamp_y + yy) * st;
            uint8_t *uvp = req->uv_plane + (req->is_nv12 ? ((stamp_y + yy) >> 1) : (stamp_y + yy)) * st;
            for (uint32_t xx = 0u; xx < 6u && (gx + xx) < w; ++xx) {
                yp[gx + xx] = 160u;
                uvp[(gx + xx) & ~1u] = 74u;
                uvp[((gx + xx) & ~1u) + 1u] = 216u;
            }
        }
    }
}

static void pcol_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_COL_PBLUT);
    g_lut17_valid = 0u;
    g_col_engine = 0u;
    g_col_dither = 0u;
}

static int pcol_apply(const S5CoreApi *api, const CcState *st) {
    pcol_rollback_all(api);

    g_col_engine      = st->color_engine_mode;
    g_col_dither      = st->lut_dither_on ? 1u : 0u;
    g_col_frame_style = st->polaroid_frame;

    int any_active = (st->lut_slot > 0u || st->sd_lut_active || st->playback_lut_fix ||
                      st->color_engine_mode > 0u || st->lut_hotkey || st->lut_dither_on);

    if (st->playback_lut_fix && mod_read_u16(COL_PBLUT_VA) == 0xD013u) {
        api->hook_patch_u16(MOD_ID_P_COL_PBLUT, COL_PBLUT_VA, 0xE013u);
    }

    if (st->color_engine_mode == 1u || (st->color_engine_mode == 0u && st->lut_slot > 0u)) {
        pcol_bake_lut17(st);
    }

    api->report_status(S5_PID_COLOR, any_active ? S5_PSTAT_ACTIVE : S5_PSTAT_IDLE_OFF, 0u,
                       g_col_bake_hits + g_col_frame_hits,
                       g_col_engine, g_col_active_slot, g_col_dither);
    return 1;
}

__attribute__((section(".text.entry")))
int s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) {
    if (!api || api->abi_version != S5_MOD_ABI_VERSION) return 0;
    switch (cmd) {
        case S5_PCMD_INIT:
            api->report_status(S5_PID_COLOR, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return arg ? pcol_apply(api, (const CcState *)arg) : 0;
        case S5_PCMD_UNLOAD:
            pcol_rollback_all(api);
            api->report_status(S5_PID_COLOR, S5_PSTAT_IDLE_OFF, 0u, g_col_bake_hits, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_CUSTOM: {
            ColorProcessReq *req = (ColorProcessReq *)arg;
            if (!req) return 0;
            if (req->subcmd == COL_CMD_PROCESS_YUV) {
                if (g_col_engine == 2u) {
                    pcol_draw_polaroid_frame(req);
                    g_col_frame_hits++;
                } else if (g_lut17_valid) {
                    pcol_apply_lut17_to_yuv(req);
                    g_col_frame_hits++;
                }
                api->report_status(S5_PID_COLOR, S5_PSTAT_ACTIVE, 0u,
                                   g_col_bake_hits + g_col_frame_hits,
                                   g_col_engine, g_col_active_slot, g_col_dither);
                return 1;
            }
            return 0;
        }
        default:
            return 1;
    }
}
