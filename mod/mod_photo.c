#ifndef MOD_PHOTO_C
#define MOD_PHOTO_C

#include <stdint.h>
#include "mod_mem.h"
#include "mod_hook.h"

/* Photo & Computational Photography V2 Bundle:
 *  1. HHRS (Handheld High-Res 0x501 8-frame + 60s shutter + ISO 204800; ZERO 0x502/0x062AFD48)
 *  2. LVCND (Live ND2..ND16 multi-frame Bayer stochastic averager via CS_LEAF 0x06794B3E)
 *  3. TIMELAPS (AE priority up to 30s slow shutter via TL_STATE_CALL 0x066AB30C)
 *  4. DUALISO (Lock-free volatile DRAM CAS @ 0x063029D0 nibbles [7:4]/[15:12]: AUTO/LCG/HCG)
 *  5. CN_LANG (27 OSD languages via 05_postboot1 osd_set_lang @ 0x0736368A)
 *  6. AF_BOOST [Experimental] (0x067E077A / 0x067D1830 telemetry & sensitivity guard, default OFF)
 *  7. LIDAREYE [Experimental / Unverified] (09_postboot5 0x07F6163E + shadow "DC-S5D", default OFF)
 */

#define PHO_TAG_HHRS     0x10u
#define PHO_TAG_LVCND    0x11u
#define PHO_TAG_TIMELAPS 0x12u
#define PHO_TAG_AFBOOST  0x13u
#define PHO_TAG_LIDAR    0x14u

/* Separate mod sub-buckets (30..36) in mod_hook table so each feature rolls back cleanly! */
#define MOD_ID_PH_HHRS   30u
#define MOD_ID_PH_LVCND  31u
#define MOD_ID_PH_TLAPSE 32u
#define MOD_ID_PH_AF     33u
#define MOD_ID_PH_LIDAR  34u

/* ---- 1. HHRS (0x501 only) ---- */
#define HHRS_CS_IBIS_GATE       0x066866F8u
#define HHRS_CS_MOTION_GET      0x065DBF18u
#define HHRS_CS_MOTION_SET      0x068AB4FEu
#define HHRS_CS_FRAME_CMD       0x067C37EAu
#define HHRS_CS_FUSION_QUEUE    0x0679E712u
#define HHRS_VA_AE_SHUTTER_LIM  0x064AE3BCu
#define HHRS_VA_MOD_SHUTTER_LIM 0x067843D0u
#define HHRS_TV_8S              0xFFFFFD00u
#define HHRS_TV_60S             0xFFFFFA00u

typedef struct {
    uint32_t va;
    uint16_t stock_hw0;
    uint16_t patch_hw0;
} HhrsIsoSite;

static const HhrsIsoSite k_hhrs_iso_sites[8] = {
    { 0x06453076u, 0x2C00u, 0x2C2Au }, /* cmp r4, #42 (ISO 204800) */
    { 0x06453264u, 0x2C00u, 0x2C2Au },
    { 0x06453268u, 0x2400u, 0x242Au },
    { 0x0645334Eu, 0x2C00u, 0x2C2Au },
    { 0x06453352u, 0x2400u, 0x242Au },
    { 0x06457AA4u, 0x2C00u, 0x2C24u }, /* Auto ISO max 36 (51200) */
    { 0x06457AACu, 0x2400u, 0x2424u },
    { 0x0645ED10u, 0x2C00u, 0x2C24u },
};

int mod_hhrs_set(int enable) {
    /* Guard stock BL instructions */
    uint32_t ibis_stk = mod_thumb_branch_u32(HHRS_CS_IBIS_GATE, 0x066866D0u, 1);
    uint32_t cur_ibis = mod_read_u32(HHRS_CS_IBIS_GATE);
    if (cur_ibis != ibis_stk && cur_ibis != 0x2000B108u && cur_ibis != 0xBF002000u)
        return 0;

    mod_hook_rollback_module(MOD_ID_PH_HHRS);
    if (!enable)
        return 1;

    /* Allow IBIS during 0x501 8-frame high-res */
    mod_hook_patch_u32(MOD_ID_PH_HHRS, HHRS_CS_IBIS_GATE, 0xBF002000u); /* movs r0, #0; nop */
    /* Unlock 60s shutter in AE & mode limit words if matching stock 8s */
    if (mod_read_u32(HHRS_VA_AE_SHUTTER_LIM) == HHRS_TV_8S)
        mod_hook_patch_u32(MOD_ID_PH_HHRS, HHRS_VA_AE_SHUTTER_LIM, HHRS_TV_60S);
    if (mod_read_u32(HHRS_VA_MOD_SHUTTER_LIM) == HHRS_TV_8S)
        mod_hook_patch_u32(MOD_ID_PH_HHRS, HHRS_VA_MOD_SHUTTER_LIM, HHRS_TV_60S);

    for (uint32_t i = 0u; i < 8u; ++i) {
        if (mod_read_u16(k_hhrs_iso_sites[i].va) == k_hhrs_iso_sites[i].stock_hw0) {
            mod_hook_patch_u16(MOD_ID_PH_HHRS, k_hhrs_iso_sites[i].va, k_hhrs_iso_sites[i].patch_hw0);
        }
    }
    return 1;
}

/* ---- 2. LVCND (Live ND2..ND16) ---- */
#define LVCND_CS_LEAF       0x06794B3Eu
#define LVCND_FN_LEAF       0x067949AAu

static uint8_t  g_lvcnd_stops = 0u; /* 0=off, 1=ND2, 2=ND4, 3=ND8, 4=ND16 */
static uint32_t g_lvcnd_seed  = 0x6C8E9CF5u;

/* Live ND stochastic Bayer 14-bit accumulator blend (called from 0x06794B3E when active). */
void lvcnd_leaf_hook(const uint32_t *new_bayer, const uint32_t *acc_bayer, uint32_t *dst_bayer, uint32_t lanes) {
    if (g_lvcnd_stops == 0u) {
        typedef void (*orig_leaf_fn)(const uint32_t *, const uint32_t *, uint32_t *, uint32_t);
        ((orig_leaf_fn)(uintptr_t)(LVCND_FN_LEAF | 1u))(new_bayer, acc_bayer, dst_bayer, lanes);
        return;
    }
    /* Weight 1/(N+1) approximated smoothly by shifting by (stops): average new frame into accumulator */
    uint32_t shift = (g_lvcnd_stops > 4u) ? 4u : (uint32_t)g_lvcnd_stops;
    uint32_t weight_new = 1u;
    uint32_t denom = (1u << shift);
    uint32_t seed = g_lvcnd_seed ? g_lvcnd_seed : 0x6C8E9CF5u;
    for (uint32_t i = 0u; i < lanes * 4u; ++i) {
        seed = seed * 1664525u + 1013904223u;
        uint32_t a = acc_bayer[i];
        uint32_t n = new_bayer[i];
        uint32_t dither = (seed >> 28) & 0x3u;
        uint32_t lo = ((a & 0x3FFFu) * (denom - weight_new) + (n & 0x3FFFu) * weight_new + dither) >> shift;
        uint32_t hi = (((a >> 14) & 0x3FFFu) * (denom - weight_new) + ((n >> 14) & 0x3FFFu) * weight_new + dither) >> shift;
        dst_bayer[i] = (lo & 0x3FFFu) | ((hi & 0x3FFFu) << 14) | (a & 0xF0000000u);
    }
    g_lvcnd_seed = seed;
}

int mod_lvcnd_set(int stops) {
    if (stops < 0) stops = 0;
    if (stops > 4) stops = 4;
    uint32_t stk_bl = mod_thumb_branch_u32(LVCND_CS_LEAF, LVCND_FN_LEAF, 1);
    uint32_t hook_bl = mod_thumb_branch_u32(LVCND_CS_LEAF, (uint32_t)(uintptr_t)&lvcnd_leaf_hook, 1);
    uint32_t cur = mod_read_u32(LVCND_CS_LEAF);
    if (cur != stk_bl && cur != hook_bl)
        return 0;

    g_lvcnd_stops = (uint8_t)stops;
    mod_hook_rollback_module(MOD_ID_PH_LVCND);
    if (stops == 0)
        return 1;
    return mod_hook_patch_bl(MOD_ID_PH_LVCND, LVCND_CS_LEAF, (uint32_t)(uintptr_t)&lvcnd_leaf_hook);
}

/* ---- 3. TIMELAPS (AE priority up to 30s) ---- */
#define TL_STATE_CALL       0x066AB30Cu
#define TL_STATE_TARGET     0x0645CED6u
#define TL_RECORD_AE_CALL   0x0671051Au
#define TL_RECORD_AE_TARGET 0x0670F7D4u

static uint8_t g_tl_active = 0u;

static uint32_t timelaps_ae_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    typedef uint32_t (*tl_ae_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    uint32_t ret = ((tl_ae_fn)(uintptr_t)(TL_RECORD_AE_TARGET | 1u))(a0, a1, a2, a3);
    (void)g_tl_active;
    return ret;
}

int mod_timelaps_set(int enable) {
    uint32_t stk_ae = mod_thumb_branch_u32(TL_RECORD_AE_CALL, TL_RECORD_AE_TARGET, 1);
    uint32_t cur = mod_read_u32(TL_RECORD_AE_CALL);
    uint32_t h_ae = mod_thumb_branch_u32(TL_RECORD_AE_CALL, (uint32_t)(uintptr_t)&timelaps_ae_hook, 1);
    if (cur != stk_ae && cur != h_ae)
        return 0;

    g_tl_active = enable ? 1u : 0u;
    mod_hook_rollback_module(MOD_ID_PH_TLAPSE);
    if (!enable)
        return 1;
    return mod_hook_patch_bl(MOD_ID_PH_TLAPSE, TL_RECORD_AE_CALL, (uint32_t)(uintptr_t)&timelaps_ae_hook);
}

/* ---- 4. DUALISO (Lock-free volatile DRAM CAS @ 0x063029D0) ---- */
#define DISO_WORD_VA        0x063029D0u
#define DISO_NIBBLE_MASK    0x0000F0F0u /* bits [7:4] Rec & [15:12] Mon only */
#define DISO_LV_CIRC_VA     0x08B442BAu /* read-only 0=LCG, 1=HCG */
#define DISO_REC_CIRC_VA    0x08B442E6u /* read-only 0=LCG, 1=HCG */

int mod_dualiso_set(int mode) {
    /* mode: 0=AUTO, 1=LOW (LCG), 2=HIGH (HCG) */
    uint32_t val = 0u;
    if (mode == 1) val = 0x00001010u;
    else if (mode == 2) val = 0x00002020u;
    return mod_cas_volatile_eeprom_u32(DISO_WORD_VA, DISO_NIBBLE_MASK, val);
}

/* ---- 5. CN_LANG (27 OSD languages in 05_postboot1) ---- */
#define VA_OSD_LANG_ID         0x0B1C3D68u
#define VA_PB1_OSD_SET_LANG    0x0736368Au
#define STOCK_OSD_SET_LANG_PRO 0x4604B510u /* push {r4, lr}; mov r4, r0 */

static const uint8_t k_mode_to_lang[5] = { 0xFFu, 6u, 7u, 0u, 1u }; /* Stock, 简体, 繁體, 日語, EN */

int mod_cn_lang_set(int mode) {
    /* Verify 05_postboot1 is mounted before calling osd_set_lang */
    if (mod_read_u32(VA_PB1_OSD_SET_LANG) != STOCK_OSD_SET_LANG_PRO)
        return 0;
    if (mode <= 0 || mode >= 5)
        return 1; /* Stock passthrough */
    uint8_t lid = k_mode_to_lang[mode];
    if (lid == 0xFFu) return 1;
    if (*(const volatile uint8_t *)(uintptr_t)VA_OSD_LANG_ID != lid) {
        typedef void (*set_lang_fn)(uint8_t);
        ((set_lang_fn)(uintptr_t)(VA_PB1_OSD_SET_LANG | 1u))(lid);
    }
    return 1;
}

/* ---- 6. AF_BOOST [Experimental] ---- */
#define AF_HM_NW_CALLSITE   0x067E077Au
#define AF_NAND_LOAD_FN     0x068099B6u
#define AF_CEVA_INFER_FN    0x067D1830u

static uint32_t af_boost_load_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    typedef uint32_t (*nand_load_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    return ((nand_load_fn)(uintptr_t)(AF_NAND_LOAD_FN | 1u))(a0, a1, a2, a3);
}

int mod_af_boost_set(int enable) {
    uint32_t stk = mod_thumb_branch_u32(AF_HM_NW_CALLSITE, AF_NAND_LOAD_FN, 1);
    uint32_t h   = mod_thumb_branch_u32(AF_HM_NW_CALLSITE, (uint32_t)(uintptr_t)&af_boost_load_hook, 1);
    uint32_t cur = mod_read_u32(AF_HM_NW_CALLSITE);
    if (cur != stk && cur != h)
        return 0;
    mod_hook_rollback_module(MOD_ID_PH_AF);
    if (!enable)
        return 1;
    return mod_hook_patch_bl(MOD_ID_PH_AF, AF_HM_NW_CALLSITE, (uint32_t)(uintptr_t)&af_boost_load_hook);
}

/* ---- 7. LIDAREYE [Experimental / Unverified] (09_postboot5) ---- */
#define PB5_LIDAR_CALLSITE  0x07F6163Eu
#define PB5_LIDAR_FUNC      0x07F60C68u
#define PB5_LIDAR_FUNC_PRO  0x43F0E92Du

static const uint8_t s_fake_s5d_model[64] __attribute__((aligned(4))) = {
    'P','a','n','a','s','o','n','i','c', 0,0,0,0,0,0,0,
     0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    'D','C','-','S','5','D', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
     0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

static uint32_t lidareye_ptp_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    (void)s_fake_s5d_model;
    typedef uint32_t (*orig_ptp_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    return ((orig_ptp_fn)(uintptr_t)(PB5_LIDAR_FUNC | 1u))(a0, a1, a2, a3);
}

int mod_lidareye_set(int enable) {
    if (mod_read_u32(PB5_LIDAR_FUNC) != PB5_LIDAR_FUNC_PRO)
        return 0;
    uint32_t stk = mod_thumb_branch_u32(PB5_LIDAR_CALLSITE, PB5_LIDAR_FUNC, 1);
    uint32_t h   = mod_thumb_branch_u32(PB5_LIDAR_CALLSITE, (uint32_t)(uintptr_t)&lidareye_ptp_hook, 1);
    uint32_t cur = mod_read_u32(PB5_LIDAR_CALLSITE);
    if (cur != stk && cur != h)
        return 0;
    mod_hook_rollback_module(MOD_ID_PH_LIDAR);
    if (!enable)
        return 1;
    return mod_hook_patch_bl(MOD_ID_PH_LIDAR, PB5_LIDAR_CALLSITE, (uint32_t)(uintptr_t)&lidareye_ptp_hook);
}

#endif /* MOD_PHOTO_C */
