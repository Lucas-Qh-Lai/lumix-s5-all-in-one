#ifndef MOD_VIDEO_C
#define MOD_VIDEO_C

#include <stdint.h>
#include "mod_mem.h"

/* Video expansion & playback LUT fix (100% RAM-injected at boot by S5_MOD.BIN):
 * - Top-of-menu expanded tables at 0x070DD200..0x070DD510 (also mirrored at 0x870DD...)
 * - ONLY the 4 verified stable unlocked modes:
 *     NTSC: 0x00ED (6K OG 23.98p), 0x00F4 (5.9K 29.97p), 0x00F1 (5.9K 23.98p)
 *     PAL : 0x00F3 (5.9K 25.00p)
 * - Preserves ALL 17 NTSC + 11 PAL factory MOV modes untouched below the unlocked modes.
 * - Removes recording time cap (0x868261B6: 0x4628 -> 0x2000) & enables Live HDMI (0x866ACC9C, 0x8664425C -> 0xBF00).
 * - Disables still-photo playback View Assist double-LUT (0x866AE770: 0xD013 -> 0xE013).
 *
 * Notice: PTR_NTSC_WL (0x06462C34) and PTR_PAL_WL (0x06462C40) lie inside the protected
 * boot-integrity region [0x06280000, 0x064759BE). Injecting them dynamically from S5_MOD.BIN
 * keeps 03_program.bin 100% stock in that region while enabling instant card-pull rollback!
 */

#define VID_PTR_NTSC_WL   0x06462C34u
#define VID_PTR_PAL_WL    0x06462C40u
#define VID_PTR_NTSC_UI   0x066931B8u
#define VID_PTR_PAL_UI    0x066931D4u
#define VID_LIVE_UI_BASE  0x08A6836Cu

#define VID_STK_NTSC_WL   0x06F15E30u
#define VID_STK_PAL_WL    0x06F15E9Au
#define VID_STK_NTSC_UI   0x08A68B6Cu
#define VID_STK_PAL_UI    0x08A68C84u

#define VID_NEW_NTSC_UI   0x870DD200u
#define VID_NEW_PAL_UI    0x870DD360u
#define VID_NEW_NTSC_WL   0x870DD440u
#define VID_NEW_PAL_WL    0x870DD4C0u

#define VID_LIMIT_ADDR    0x068261B6u
#define VID_LIMIT_STK     0x4628u
#define VID_LIMIT_NEW     0x2000u

#define VID_HDMI1_ADDR    0x066ACC9Cu
#define VID_HDMI1_STK     0xD1E7u
#define VID_HDMI2_ADDR    0x0664425Cu
#define VID_HDMI2_STK     0xD17Bu
#define VID_NOP16         0xBF00u

#define VID_PBLUT_ADDR    0x066AE770u
#define VID_PBLUT_STK     0xD013u
#define VID_PBLUT_NEW     0xE013u

static const uint16_t k_ntsc_ui_new[40] = {
    0x00EDu, 0x80EDu, 0x00F4u, 0x80F4u, 0x00F1u, 0x80F1u,
    0x0092u, 0x8092u, 0x0094u, 0x8094u, 0x0095u, 0x8095u,
    0x0096u, 0x8096u, 0x0097u, 0x8097u, 0x009Bu, 0x809Bu,
    0x009Fu, 0x809Fu, 0x00A1u, 0x80A1u, 0x00A5u, 0x80A5u,
    0x00A8u, 0x80A8u, 0x00A7u, 0x80A7u, 0x00BEu, 0x80BEu,
    0x00C0u, 0x80C0u, 0x00CCu, 0x80CCu, 0x00CEu, 0x80CEu,
    0x00D1u, 0x80D1u, 0x00D2u, 0x80D2u
};

static const uint16_t k_pal_ui_new[24] = {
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

static const uint16_t k_ntsc_wl_new[58] = {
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

static const uint16_t k_pal_wl_new[36] = {
    0x00F3u, 0x80F3u,
    0x0022u, 0x8022u, 0x0024u, 0x8024u, 0x001Du, 0x801Du,
    0x00FAu, 0x80FAu, 0x00FCu, 0x80FCu, 0x008Cu, 0x808Cu,
    0x0093u, 0x8093u, 0x00FFu, 0x80FFu, 0x00FEu, 0x80FEu,
    0x00A0u, 0x80A0u, 0x00A6u, 0x80A6u, 0x009Cu, 0x809Cu,
    0x00A2u, 0x80A2u, 0x00BFu, 0x80BFu, 0x00C1u, 0x80C1u,
    0x00CDu, 0x80CDu, 0x00CFu, 0x80CFu
};

static void vid_write_ui_table(uint32_t base_va, const uint16_t *qids, uint32_t count, uint16_t flags) {
    uint32_t lo = base_va & 0x7FFFFFFFu;
    uint32_t hi = base_va | 0x80000000u;
    for (uint32_t k = 0u; k < count; ++k) {
        uint32_t off = k * 8u;
        volatile uint16_t *p_lo = (volatile uint16_t *)(uintptr_t)(lo + off);
        volatile uint16_t *p_hi = (volatile uint16_t *)(uintptr_t)(hi + off);
        p_lo[0] = qids[k]; p_lo[1] = flags; p_lo[2] = 0u; p_lo[3] = 0u;
        p_hi[0] = qids[k]; p_hi[1] = flags; p_hi[2] = 0u; p_hi[3] = 0u;
    }
    uint32_t end_off = count * 8u;
    volatile uint16_t *e_lo = (volatile uint16_t *)(uintptr_t)(lo + end_off);
    volatile uint16_t *e_hi = (volatile uint16_t *)(uintptr_t)(hi + end_off);
    e_lo[0] = 0xFFFFu; e_lo[1] = 0u; e_lo[2] = 0u; e_lo[3] = 0u;
    e_hi[0] = 0xFFFFu; e_hi[1] = 0u; e_hi[2] = 0u; e_hi[3] = 0u;
    mod_dcache_clean_inv(lo, (count + 1u) * 8u);
}

static void vid_write_wl_table(uint32_t base_va, const uint16_t *qids, uint32_t count) {
    uint32_t lo = base_va & 0x7FFFFFFFu;
    uint32_t hi = base_va | 0x80000000u;
    volatile uint16_t *p_lo = (volatile uint16_t *)(uintptr_t)lo;
    volatile uint16_t *p_hi = (volatile uint16_t *)(uintptr_t)hi;
    for (uint32_t k = 0u; k < count; ++k) {
        p_lo[k] = qids[k];
        p_hi[k] = qids[k];
    }
    p_lo[count] = 0xFFFFu;
    p_hi[count] = 0xFFFFu;
    mod_dcache_clean_inv(lo, (count + 1u) * 2u);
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

int mod_video_set(int enable) {
    if (!vid_guards_ok())
        return 0;

    uint16_t live0 = mod_read_u16(VID_LIVE_UI_BASE);
    if (enable) {
        vid_write_ui_table(VID_NEW_NTSC_UI, k_ntsc_ui_new, 40u, 0x0101u);
        vid_write_ui_table(VID_NEW_PAL_UI,  k_pal_ui_new,  24u, 0x0101u);
        vid_write_wl_table(VID_NEW_NTSC_WL, k_ntsc_wl_new, 58u);
        vid_write_wl_table(VID_NEW_PAL_WL,  k_pal_wl_new,  36u);

        mod_write_u32_dual(VID_PTR_NTSC_WL, VID_NEW_NTSC_WL);
        mod_write_u32_dual(VID_PTR_PAL_WL,  VID_NEW_PAL_WL);
        mod_write_u32_dual(VID_PTR_NTSC_UI, VID_NEW_NTSC_UI);
        mod_write_u32_dual(VID_PTR_PAL_UI,  VID_NEW_PAL_UI);
        mod_write_u16_dual(VID_LIMIT_ADDR,  VID_LIMIT_NEW);
        mod_write_u16_dual(VID_HDMI1_ADDR,  VID_NOP16);
        mod_write_u16_dual(VID_HDMI2_ADDR,  VID_NOP16);

        if (live0 == 0x0092u || live0 == 0x00EDu) {
            vid_write_ui_table(VID_LIVE_UI_BASE, k_ntsc_ui_new, 40u, 0x0104u);
        } else if (live0 == 0x0093u || live0 == 0x00F3u) {
            vid_write_ui_table(VID_LIVE_UI_BASE, k_pal_ui_new,  24u, 0x0104u);
        }
    } else {
        mod_write_u32_dual(VID_PTR_NTSC_WL, VID_STK_NTSC_WL);
        mod_write_u32_dual(VID_PTR_PAL_WL,  VID_STK_PAL_WL);
        mod_write_u32_dual(VID_PTR_NTSC_UI, VID_STK_NTSC_UI);
        mod_write_u32_dual(VID_PTR_PAL_UI,  VID_STK_PAL_UI);
        mod_write_u16_dual(VID_LIMIT_ADDR,  VID_LIMIT_STK);
        mod_write_u16_dual(VID_HDMI1_ADDR,  VID_HDMI1_STK);
        mod_write_u16_dual(VID_HDMI2_ADDR,  VID_HDMI2_STK);

        if (live0 == 0x00EDu) {
            vid_write_ui_table(VID_LIVE_UI_BASE, k_ntsc_ui_stk, 34u, 0x0104u);
        } else if (live0 == 0x00F3u) {
            vid_write_ui_table(VID_LIVE_UI_BASE, k_pal_ui_stk,  22u, 0x0104u);
        }
    }
    return 1;
}

int mod_playback_lut_fix_set(int enable) {
    uint16_t cur = mod_read_u16(VID_PBLUT_ADDR);
    if (cur != VID_PBLUT_STK && cur != VID_PBLUT_NEW)
        return 0;
    mod_write_u16_dual(VID_PBLUT_ADDR, enable ? VID_PBLUT_NEW : VID_PBLUT_STK);
    return 1;
}

#endif /* MOD_VIDEO_C */
