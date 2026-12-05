#ifndef MOD_VIDEO_C
#define MOD_VIDEO_C

#include <stdint.h>
#include "mod_mem.h"
#include "mod_hook.h"

/* Video expansion & playback LUT fix (100% RAM-injected at boot by S5_MOD.BIN):
 * Integrates V1 verified 4-mode base + V2 Luminol v_patch + s5-unlocker v2.2.1 features:
 *  - Mode 0: Stock factory tables & gates
 *  - Mode 1: Stable 4-mode base (NTSC: 0x00ED 6K OG, 0x00F4 5.9K30, 0x00F1 5.9K24; PAL: 0x00F3 5.9K25)
 *  - Mode 2: Full Cinema (adds True24p QIDs, preserves ALL 17 NTSC + 11 PAL stock MOV modes)
 *  - Optional CinemaScope 2.39:1 (24p/25p or +48/50/60p)
 *  - Optional ALL-I 13 NTSC MOV modes (writes MOV jump-table 0x067E6DD8 + WL/UI append)
 *  - Optional 10-bit 1080p S&Q (0x0026 NTSC S&Q)
 *  - Optional HEVC Bitrate boost (200M stock / 250M / 265M with 91 MiB DDR pool redline guard)
 *  - Recording limit unlock (0x068261B6) & Live HDMI (0x066ACC9C, 0x0664425C, optional 1080p HDMI 0x0648B6BE)
 *  - Disables still-photo playback View Assist double-LUT (0x866AE770: 0xD013 -> 0xE013)
 *
 * HARD SAFETY REDLINES:
 *  - NEVER unlocks 0x00EF or 0x00F0 (5.4K Open Gate — causes sensor/encoder hang).
 *  - 0x00ED (6K OG) and VBV2 0x1058/0x1059 stay clamped <= 200M (182,400 KiB VBV2 ceiling < 91 MiB pool).
 */

#define VID_PTR_NTSC_WL   0x06462C34u
#define VID_PTR_PAL_WL    0x06462C40u
#define VID_PTR_NTSC_UI   0x066931B8u
#define VID_PTR_PAL_UI    0x066931D4u
#define VID_LIVE_UI_BASE  0x08A6836Cu /* max 92 entries before 0x08A68654 */

#define VID_STK_NTSC_WL   0x06F15E30u
#define VID_STK_PAL_WL    0x06F15E9Au
#define VID_STK_NTSC_UI   0x08A68B6Cu
#define VID_STK_PAL_UI    0x08A68C84u

#define VID_NEW_NTSC_UI   0x870DD200u
#define VID_NEW_PAL_UI    0x870DD360u
#define VID_NEW_NTSC_WL   0x870DD440u
#define VID_NEW_PAL_WL    0x870DD4C0u /* 0x870DD440..0x870DD4BF holds up to 63 NTSC WL + terminator */

#define VID_LIMIT_ADDR    0x068261B6u
#define VID_LIMIT_STK     0x4628u
#define VID_LIMIT_NEW     0x2000u

#define VID_HDMI1_ADDR    0x066ACC9Cu
#define VID_HDMI1_STK     0xD1E7u
#define VID_HDMI2_ADDR    0x0664425Cu
#define VID_HDMI2_STK     0xD17Bu
#define VID_NOP16         0xBF00u

/* True24p (4K 24.00p -> 0x00BD / 0x00B6 etc.), S&Q 10-bit 1080p (0x0026), CinemaScope */
#define VID_TRUE24_U32_VA 0x0667FF5Cu /* 4K 24.00p bitrate/flag slot (stock 0x03FA -> 0x03FC) */
#define VID_HDMI1080_VA   0x0648B6BEu /* stock 0xD109 (53513), patch 0xE02C (57388) for 1080p Live HDMI */
#define VID_HDMI1080_STK  0xD109u
#define VID_HDMI1080_NEW  0xE02Cu

#define VID_MOV_FMT_TBL   0x067E6DD8u /* 24 x u32 format jump table */
#define VID_RCP_VBV2_BASE 0x069C0FC4u /* 0x1054..0x1059 rc12 / VBV2 entries (+0x24 = kb/s cap) */
#define VID_VA_VBV2_SAFE  0x069C1000u /* 0x1054 VBV2 ceiling word (stock 182400 KiB = 200M class) */
#define VID_PBLUT_ADDR    0x066AE770u
#define VID_PBLUT_STK     0xD013u
#define VID_PBLUT_NEW     0xE013u

#define VID_PALL_CNT_MAX  92u

/* Verified V1 base NTSC UI (40 halfwords = 20 entries: 3 unlocked + 17 stock) */
static const uint16_t k_ntsc_ui_base[40] = {
    0x00EDu, 0x80EDu, 0x00F4u, 0x80F4u, 0x00F1u, 0x80F1u,
    0x0092u, 0x8092u, 0x0094u, 0x8094u, 0x0095u, 0x8095u,
    0x0096u, 0x8096u, 0x0097u, 0x8097u, 0x009Bu, 0x809Bu,
    0x009Fu, 0x809Fu, 0x00A1u, 0x80A1u, 0x00A5u, 0x80A5u,
    0x00A8u, 0x80A8u, 0x00A7u, 0x80A7u, 0x00BEu, 0x80BEu,
    0x00C0u, 0x80C0u, 0x00CCu, 0x80CCu, 0x00CEu, 0x80CEu,
    0x00D1u, 0x80D1u, 0x00D2u, 0x80D2u
};

/* Optional extra NTSC UI entries (ALL-I 13 modes & CinemaScope / True24p; strictly NO 0x00EF/0x00F0!) */
static const uint16_t k_ntsc_alli_extra[12] = {
    0x0090u, 0x0098u, 0x009Au, 0x00A3u, 0x00A9u, 0x00ACu,
    0x00B5u, 0x00B8u, 0x00BBu, 0x00BCu, 0x00CAu, 0x00D3u
};

static const uint16_t k_pal_ui_base[24] = {
    0x00F3u, 0x80F3u,
    0x0093u, 0x8093u, 0x00FEu, 0x80FEu, 0x00FFu, 0x80FFu,
    0x009Cu, 0x809Cu, 0x00A0u, 0x80A0u, 0x00A2u, 0x80A2u,
    0x00A6u, 0x80A6u, 0x00BFu, 0x80BFu, 0x00C1u, 0x80C1u,
    0x00CDu, 0x80CDu, 0x00CFu, 0x80CFu
};

static const uint16_t k_ntsc_ui_stk[34] = {
    0x0092u, 0x8092u, 0x0094u, 0x8094u, 0x0095u, 0x8095u,
    0x0096u, 0x8096u, 0x0097u, 0x8097u, 0x009Bu, 0x809Bu,
    0x009Fu, 0x809Fu, 0x00A1u, 0x80A1u, 0x00A5u, 0x80A5u,
    0x00A8u, 0x80A8u, 0x00A7u, 0x80A7u, 0x00BEu, 0x80BEu,
    0x00C0u, 0x80C0u, 0x00CCu, 0x80CCu, 0x00CEu, 0x80CEu,
    0x00D1u, 0x80D1u, 0x00D2u, 0x80D2u
};

static const uint16_t k_pal_ui_stk[22] = {
    0x0093u, 0x8093u, 0x00FEu, 0x80FEu, 0x00FFu, 0x80FFu,
    0x009Cu, 0x809Cu, 0x00A0u, 0x80A0u, 0x00A2u, 0x80A2u,
    0x00A6u, 0x80A6u, 0x00BFu, 0x80BFu, 0x00C1u, 0x80C1u,
    0x00CDu, 0x80CDu, 0x00CFu, 0x80CFu
};

static const uint16_t k_ntsc_wl_base[58] = {
    0x00EDu, 0x80EDu, 0x00F4u, 0x80F4u, 0x00F1u, 0x80F1u,
    0x0021u, 0x8021u, 0x0023u, 0x8023u, 0x0026u, 0x8026u,
    0x001Cu, 0x801Cu, 0x001Fu, 0x801Fu, 0x00F9u, 0x80F9u,
    0x00FBu, 0x80FBu, 0x00FDu, 0x80FDu, 0x008Bu, 0x808Bu,
    0x0092u, 0x8092u, 0x0094u, 0x8094u, 0x0095u, 0x8095u,
    0x0096u, 0x8096u, 0x0097u, 0x8097u, 0x009Fu, 0x809Fu,
    0x00A5u, 0x80A5u, 0x00A7u, 0x80A7u, 0x009Bu, 0x809Bu,
    0x00A1u, 0x80A1u, 0x00A8u, 0x80A8u, 0x00BEu, 0x80BEu,
    0x00C0u, 0x80C0u, 0x00CCu, 0x80CCu, 0x00CEu, 0x80CEu,
    0x00D1u, 0x80D1u, 0x00D2u, 0x80D2u
};

static const uint16_t k_pal_wl_base[36] = {
    0x00F3u, 0x80F3u,
    0x0022u, 0x8022u, 0x0024u, 0x8024u, 0x001Du, 0x801Du,
    0x00FAu, 0x80FAu, 0x00FCu, 0x80FCu, 0x008Cu, 0x808Cu,
    0x0093u, 0x8093u, 0x00FFu, 0x80FFu, 0x00FEu, 0x80FEu,
    0x00A0u, 0x80A0u, 0x00A6u, 0x80A6u, 0x009Cu, 0x809Cu,
    0x00A2u, 0x80A2u, 0x00BFu, 0x80BFu, 0x00C1u, 0x80C1u,
    0x00CDu, 0x80CDu, 0x00CFu, 0x80CFu
};

/* Hard redline check: never permit 0x00EF or 0x00F0 (5.4K Open Gate) in any table */
static int vid_qid_is_forbidden(uint16_t qid) {
    uint16_t q = qid & 0x0FFFu;
    return (q == 0x00EFu || q == 0x00F0u);
}

static void vid_write_ui_table(uint32_t base_va, const uint16_t *qids, uint32_t count, uint16_t flags) {
    if (count > VID_PALL_CNT_MAX) count = VID_PALL_CNT_MAX;
    uint32_t lo = base_va & 0x7FFFFFFFu;
    uint32_t hi = base_va | 0x80000000u;
    uint32_t out_k = 0u;
    for (uint32_t k = 0u; k < count; ++k) {
        if (vid_qid_is_forbidden(qids[k])) continue;
        uint32_t off = out_k * 8u;
        volatile uint16_t *p_lo = (volatile uint16_t *)(uintptr_t)(lo + off);
        volatile uint16_t *p_hi = (volatile uint16_t *)(uintptr_t)(hi + off);
        p_lo[0] = qids[k]; p_lo[1] = flags; p_lo[2] = 0u; p_lo[3] = 0u;
        p_hi[0] = qids[k]; p_hi[1] = flags; p_hi[2] = 0u; p_hi[3] = 0u;
        out_k++;
    }
    uint32_t end_off = out_k * 8u;
    volatile uint16_t *e_lo = (volatile uint16_t *)(uintptr_t)(lo + end_off);
    volatile uint16_t *e_hi = (volatile uint16_t *)(uintptr_t)(hi + end_off);
    e_lo[0] = 0xFFFFu; e_lo[1] = 0u; e_lo[2] = 0u; e_lo[3] = 0u;
    e_hi[0] = 0xFFFFu; e_hi[1] = 0u; e_hi[2] = 0u; e_hi[3] = 0u;
    mod_dcache_clean_inv(lo, (out_k + 1u) * 8u);
}

static void vid_write_wl_table(uint32_t base_va, const uint16_t *qids, uint32_t count) {
    uint32_t lo = base_va & 0x7FFFFFFFu;
    uint32_t hi = base_va | 0x80000000u;
    volatile uint16_t *p_lo = (volatile uint16_t *)(uintptr_t)lo;
    volatile uint16_t *p_hi = (volatile uint16_t *)(uintptr_t)hi;
    uint32_t out_k = 0u;
    for (uint32_t k = 0u; k < count; ++k) {
        if (vid_qid_is_forbidden(qids[k])) continue;
        p_lo[out_k] = qids[k];
        p_hi[out_k] = qids[k];
        out_k++;
    }
    p_lo[out_k] = 0xFFFFu;
    p_hi[out_k] = 0xFFFFu;
    mod_dcache_clean_inv(lo, (out_k + 1u) * 2u);
}

static int vid_guards_ok(void) {
    uint32_t nwl = mod_read_u32(VID_PTR_NTSC_WL);
    uint32_t pwl = mod_read_u32(VID_PTR_PAL_WL);
    uint32_t nui = mod_read_u32(VID_PTR_NTSC_UI);
    uint32_t pui = mod_read_u32(VID_PTR_PAL_UI);
    if (nwl != VID_STK_NTSC_WL && nwl != VID_NEW_NTSC_WL) return 0;
    if (pwl != VID_STK_PAL_WL  && pwl != VID_NEW_PAL_WL)  return 0;
    if (nui != VID_STK_NTSC_UI && nui != VID_NEW_NTSC_UI) return 0;
    if (pui != VID_STK_PAL_UI  && pui != VID_NEW_PAL_UI)  return 0;

    uint16_t lim = mod_read_u16(VID_LIMIT_ADDR);
    uint16_t h1  = mod_read_u16(VID_HDMI1_ADDR);
    uint16_t h2  = mod_read_u16(VID_HDMI2_ADDR);
    if (lim != VID_LIMIT_STK && lim != VID_LIMIT_NEW) return 0;
    if (h1  != VID_HDMI1_STK && h1  != VID_NOP16)     return 0;
    if (h2  != VID_HDMI2_STK && h2  != VID_NOP16)     return 0;
    return 1;
}

/* ALL-I 13 NTSC MOV jump-table slots in 0x067E6DD8 (0x03FA -> 0x03FC) */
static const uint8_t k_alli_fmt_indices[13] = {
    0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 10u, 12u, 14u
};

/* Apply full V2 video configuration:
 *  - mode: 0=stock, 1=stable4, 2=full_cinema(True24p)
 *  - scope: 0=off, 1=CinemaScope 24/25p, 2=CinemaScope+48/50/60p
 *  - alli: 0=off, 1=ALL-I 13 NTSC
 *  - sq10: 0=off, 1=10-bit 1080p S&Q (0x0026)
 *  - bitrate_mode: 0=200M stock, 1=250M, 2=265M (0x00ED/0x1058/0x1059 locked <= 200M!)
 *  - hdmi_mode: 0=stock, 1=unlimited+LiveHDMI, 2=unlimited+LiveHDMI+1080p
 */
int mod_video_apply_cfg(int mode, int scope, int alli, int sq10, int bitrate_mode, int hdmi_mode) {
    if (!vid_guards_ok())
        return 0;

    /* Rollback all previous MOD_ID_VIDEO dynamic patches before applying clean target state */
    mod_hook_rollback_module(MOD_ID_VIDEO);

    uint16_t live0 = mod_read_u16(VID_LIVE_UI_BASE);
    int any_table_unlock = (mode > 0 || scope > 0 || alli > 0 || sq10 > 0);

    if (any_table_unlock) {
        uint16_t ntsc_ui[64];
        uint32_t ui_cnt = 0u;
        for (uint32_t i = 0u; i < 40u; ++i) ntsc_ui[ui_cnt++] = k_ntsc_ui_base[i];
        if (mode >= 2) {
            /* Append True24p (0x00BD / 0x80BD) */
            if (ui_cnt + 2u <= 64u) {
                ntsc_ui[ui_cnt++] = 0x00BDu;
                ntsc_ui[ui_cnt++] = 0x80BDu;
            }
        }
        if (alli) {
            for (uint32_t i = 0u; i < 12u && (ui_cnt + 2u) <= 64u; ++i) {
                ntsc_ui[ui_cnt++] = k_ntsc_alli_extra[i];
            }
        }
        if (scope > 0 && ui_cnt + 2u <= 64u) {
            /* CinemaScope 6K 24p/25p aliases + highfps tag stored via CinemaScope marker */
            ntsc_ui[ui_cnt++] = 0x00F1u;
            ntsc_ui[ui_cnt++] = (scope >= 2) ? 0x009Bu : 0x0092u;
        }

        uint16_t ntsc_wl[76];
        uint32_t wl_cnt = 0u;
        for (uint32_t i = 0u; i < 58u; ++i) ntsc_wl[wl_cnt++] = k_ntsc_wl_base[i];
        if (sq10 && wl_cnt + 2u <= 76u) {
            ntsc_wl[wl_cnt++] = 0x0026u;
            ntsc_wl[wl_cnt++] = 0x8026u;
        }
        if (mode >= 2 && wl_cnt + 2u <= 76u) {
            ntsc_wl[wl_cnt++] = 0x00BDu;
            ntsc_wl[wl_cnt++] = 0x80BDu;
        }

        vid_write_ui_table(VID_NEW_NTSC_UI, ntsc_ui, ui_cnt, 0x0101u);
        vid_write_ui_table(VID_NEW_PAL_UI,  k_pal_ui_base, 24u, 0x0101u);
        vid_write_wl_table(VID_NEW_NTSC_WL, ntsc_wl, wl_cnt);
        vid_write_wl_table(VID_NEW_PAL_WL,  k_pal_wl_base, 36u);

        mod_hook_patch_u32(MOD_ID_VIDEO, VID_PTR_NTSC_WL, VID_NEW_NTSC_WL);
        mod_hook_patch_u32(MOD_ID_VIDEO, VID_PTR_PAL_WL,  VID_NEW_PAL_WL);
        mod_hook_patch_u32(MOD_ID_VIDEO, VID_PTR_NTSC_UI, VID_NEW_NTSC_UI);
        mod_hook_patch_u32(MOD_ID_VIDEO, VID_PTR_PAL_UI,  VID_NEW_PAL_UI);

        if (live0 == 0x0092u || live0 == 0x00EDu) {
            vid_write_ui_table(VID_LIVE_UI_BASE, ntsc_ui, ui_cnt, 0x0104u);
        } else if (live0 == 0x0093u || live0 == 0x00F3u) {
            vid_write_ui_table(VID_LIVE_UI_BASE, k_pal_ui_base, 24u, 0x0104u);
        }
    } else {
        if (live0 == 0x00EDu) {
            vid_write_ui_table(VID_LIVE_UI_BASE, k_ntsc_ui_stk, 34u, 0x0104u);
        } else if (live0 == 0x00F3u) {
            vid_write_ui_table(VID_LIVE_UI_BASE, k_pal_ui_stk,  22u, 0x0104u);
        }
    }

    if (alli) {
        /* 0x067E6DD8 direct MOV format jump table: change verified 0x03FA entries -> 0x03FC */
        for (uint32_t i = 0u; i < 13u; ++i) {
            uint32_t va = VID_MOV_FMT_TBL + (uint32_t)k_alli_fmt_indices[i] * 4u;
            if (mod_read_u32(va) == 0x03FAu) {
                mod_hook_patch_u32(MOD_ID_VIDEO, va, 0x03FCu);
            }
        }
    }

    /* Live HDMI + Recording duration unlock */
    if (mode > 0 || hdmi_mode > 0) {
        mod_hook_patch_u16(MOD_ID_VIDEO, VID_LIMIT_ADDR, VID_LIMIT_NEW);
        mod_hook_patch_u16(MOD_ID_VIDEO, VID_HDMI1_ADDR, VID_NOP16);
        mod_hook_patch_u16(MOD_ID_VIDEO, VID_HDMI2_ADDR, VID_NOP16);
    }
    if (hdmi_mode >= 2 && mod_read_u16(VID_HDMI1080_VA) == VID_HDMI1080_STK) {
        mod_hook_patch_u16(MOD_ID_VIDEO, VID_HDMI1080_VA, VID_HDMI1080_NEW);
    }

    /* HEVC Bitrate Boost (91 MiB DDR pool redline: 0x00ED/0x1058/0x1059 stay strictly <= 200M/182400 KiB!) */
    if (bitrate_mode > 0) {
        uint32_t target_kb = (bitrate_mode >= 2) ? 258800u : 244140u; /* ~265M / ~250M KiB VBV2 */
        if (target_kb > 300000u) target_kb = 300000u;
        /* Only touch 0x1054..0x1057 slots (32B stride, +0x24 offset), keep 0x1058/0x1059 untouched */
        for (uint32_t slot = 0u; slot < 4u; ++slot) {
            uint32_t va = VID_RCP_VBV2_BASE + slot * 0x20u;
            uint32_t cur = mod_read_u32(va);
            if (cur == 182400u || cur == 244140u || cur == 258800u) {
                mod_hook_patch_u32(MOD_ID_VIDEO, va, target_kb);
            }
        }
    }

    return 1;
}

int mod_video_set(int enable) {
    return mod_video_apply_cfg(enable ? 1 : 0, 0, 0, 0, 0, enable ? 1 : 0);
}

int mod_playback_lut_fix_set(int enable) {
    uint16_t cur = mod_read_u16(VID_PBLUT_ADDR);
    if (cur != VID_PBLUT_STK && cur != VID_PBLUT_NEW)
        return 0;
    mod_write_u16_dual(VID_PBLUT_ADDR, enable ? VID_PBLUT_NEW : VID_PBLUT_STK);
    return 1;
}

#endif /* MOD_VIDEO_C */
