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
#define MOD_ID_PH_LANG   35u

/* ---- 1. HHRS (0x501 only + MODE2 fusion) ---- */
#define HHRS_VA_ACTIVE_U8       0x08CC57C2u
#define HHRS_CS_IBIS_GATE       0x066866F8u
#define HHRS_CS_MOTION_GET      0x065DBF18u /* bl 0x064666E6 */
#define HHRS_TGT_MOTION_GET     0x064666E6u
#define HHRS_CS_MOTION_SET      0x068AB4FEu /* bl 0x064666EE */
#define HHRS_TGT_MOTION_SET     0x064666EEu
#define HHRS_CS_FRAME_CMD       0x067C37EAu /* bl 0x067C4E42 */
#define HHRS_TGT_FRAME_CMD      0x067C4E42u
#define HHRS_CS_FUSION_QUEUE    0x0679E712u /* bl 0x06665684 */
#define HHRS_TGT_FUSION_QUEUE   0x06665684u
#define HHRS_FUSION_WORKER      0x0679DFEBu
#define HHRS_PLAN_8FRAME        0x501u
#define HHRS_VA_AE_SHUTTER_LIM  0x064AE3BCu
#define HHRS_VA_MOD_SHUTTER_LIM 0x067843D0u
#define HHRS_TV_8S              0xFFFFFD00u
#define HHRS_TV_60S             0xFFFFFA00u

static uint8_t g_hhrs_en = 0u;

typedef struct {
    const uint32_t *descriptor;
    uint32_t frame;
    void    *geometry;
    uint8_t  motion_processing; /* 0=MODE1, 1=MODE2 */
} HhrsFusionArgs;

static uint32_t hhrs_motion_get_hook(void) {
    if (g_hhrs_en) return 1u; /* MODE2 */
    return ((uint32_t (*)(void))(uintptr_t)(HHRS_TGT_MOTION_GET | 1u))();
}

static void hhrs_motion_set_hook(uint32_t v) {
    if (g_hhrs_en) return;
    ((void (*)(uint32_t))(uintptr_t)(HHRS_TGT_MOTION_SET | 1u))(v);
}

static void hhrs_frame_cmd_hook(void *args, uint32_t cmd, uint32_t val) {
    ((void (*)(void *, uint32_t, uint32_t))(uintptr_t)(HHRS_TGT_FRAME_CMD | 1u))(args, cmd, val);
    if (g_hhrs_en && *(const volatile uint8_t *)(uintptr_t)HHRS_VA_ACTIVE_U8 == 1u && args)
        ((uint16_t *)args)[2] = 1u; /* Force MODE2 in each frame command */
}

static int hhrs_fusion_queue_hook(uint32_t task, uintptr_t worker, HhrsFusionArgs *a) {
    if (g_hhrs_en && worker == HHRS_FUSION_WORKER && a && a->descriptor && *a->descriptor == HHRS_PLAN_8FRAME)
        a->motion_processing = 1u; /* Strictly 0x501 8-frame only; ZERO 0x502 */
    return ((int (*)(uint32_t, uintptr_t, HhrsFusionArgs *))(uintptr_t)(HHRS_TGT_FUSION_QUEUE | 1u))(task, worker, a);
}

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

    g_hhrs_en = enable ? 1u : 0u;
    mod_hook_rollback_module(MOD_ID_PH_HHRS);
    if (!enable)
        return 1;

    /* Allow IBIS during 0x501 8-frame high-res */
    mod_hook_patch_u32(MOD_ID_PH_HHRS, HHRS_CS_IBIS_GATE, 0xBF002000u); /* movs r0, #0; nop */

    /* MODE2 motion blur processing hooks (strictly 0x501 8-frame plan) */
    uint32_t stk_mg = mod_thumb_branch_u32(HHRS_CS_MOTION_GET, HHRS_TGT_MOTION_GET, 1);
    uint32_t stk_ms = mod_thumb_branch_u32(HHRS_CS_MOTION_SET, HHRS_TGT_MOTION_SET, 1);
    uint32_t stk_fc = mod_thumb_branch_u32(HHRS_CS_FRAME_CMD, HHRS_TGT_FRAME_CMD, 1);
    uint32_t stk_fq = mod_thumb_branch_u32(HHRS_CS_FUSION_QUEUE, HHRS_TGT_FUSION_QUEUE, 1);
    if (mod_read_u32(HHRS_CS_MOTION_GET) == stk_mg)
        (void)mod_hook_patch_bl(MOD_ID_PH_HHRS, HHRS_CS_MOTION_GET, (uint32_t)(uintptr_t)&hhrs_motion_get_hook);
    if (mod_read_u32(HHRS_CS_MOTION_SET) == stk_ms)
        (void)mod_hook_patch_bl(MOD_ID_PH_HHRS, HHRS_CS_MOTION_SET, (uint32_t)(uintptr_t)&hhrs_motion_set_hook);
    if (mod_read_u32(HHRS_CS_FRAME_CMD) == stk_fc)
        (void)mod_hook_patch_bl(MOD_ID_PH_HHRS, HHRS_CS_FRAME_CMD, (uint32_t)(uintptr_t)&hhrs_frame_cmd_hook);
    if (mod_read_u32(HHRS_CS_FUSION_QUEUE) == stk_fq)
        (void)mod_hook_patch_bl(MOD_ID_PH_HHRS, HHRS_CS_FUSION_QUEUE, (uint32_t)(uintptr_t)&hhrs_fusion_queue_hook);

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

/* ---- 3. TIMELAPS (Real integer 30s Shutter/ISO-First AE planner from timelaps.c) ---- */
#define TL_STATE_CALL       0x066AB30Cu
#define TL_STATE_TARGET     0x0645CED6u
#define TL_RELEASE_CALL     0x066ABF9Au
#define TL_RELEASE_TARGET   0x066BE0D0u
#define TL_RECORD_AE_CALL   0x0671051Au
#define TL_RECORD_AE_TARGET 0x0670F7D4u

#define TL_DRIVE_MODE       0x08CC84E1u
#define TL_TYPE             0x08CC5944u
#define TL_RUN_STATE        0x08CC1C4Du
#define TL_RUN_PHASE        0x08CC1C4Eu
#define TL_INTERVAL_H       0x08CC1C4Fu
#define TL_INTERVAL_M       0x08CC1C50u
#define TL_INTERVAL_S       0x08CC1C51u
#define TL_FIXED_INTV       0x08CC5817u
#define TL_START_MODE       0x08CC1C60u
#define TL_REL_ACTIVE       0x08AA0E42u
#define TL_USER_ISO         0x08CC4B6Au
#define TL_ISO_BASE         0x08B44242u
#define TL_PREVIEW_TV       0x08B44272u
#define TL_PREVIEW_SV_REL   0x08B442A8u

typedef union {
    uint32_t words[0xA4u / 4u];
    uint8_t  bytes[0xA4u];
    int16_t  ev[0xA4u / 2u];
} ModTlAeParams;

typedef struct { int16_t min, max; } ModTlRange;
typedef struct {
    int16_t iso, shutter;
} ModTlExpo;
typedef struct {
    uint8_t   iso_first;
    ModTlRange iso, shutter;
    int16_t   secondary_start;
    int32_t   switch_count;
} ModTlSeq;

typedef void (*ModTlRecordAeFn)(
    const uint8_t *ctx, const ModTlAeParams *params, const void *meter_pkt,
    int32_t meter, int16_t *av, int16_t *tv, int16_t *sv, void *aux_a,
    void *aux_b, const int16_t *tv_floor, int16_t *tv_before_corr,
    int16_t *tv_corr, uint8_t *corr_flag);

static uint8_t   g_tl_active = 0u; /* 0=off, 1=shutter-first(30s), 2=iso-first */
static uint32_t  g_tl_seq_epoch = 0u;
static uint32_t  g_tl_rel_epoch = 0u;
static uint32_t  g_tl_rel_serial = 0u;
static uint32_t  g_tl_immediate = 0u;
static ModTlSeq  g_tl_seq;
static uint32_t  g_tl_last_epoch = 0u;
static uint32_t  g_tl_last_rel   = 0u;
static int16_t   g_tl_last_av    = 0;
static ModTlExpo g_tl_last_exp;
static uint8_t   g_tl_last_usable = 0u;
static uint32_t  g_tl_applied = 0u;

static inline int16_t tl_clamp(int32_t v, ModTlRange r) {
    return (v < r.min) ? r.min : (v > r.max) ? r.max : (int16_t)v;
}
static inline int16_t tl_native_sv(int16_t step) { return (int16_t)((step * 256 + 1) / 3); }
static inline int16_t tl_native_tv(int16_t step) {
    return (int16_t)(step > 0 ? -(step * 256 / 3) : (-step * 256 + 2) / 3);
}
static inline int16_t tl_from_ev(int32_t ev) {
    int32_t r = ev * 3 + (ev < 0 ? -128 : 128);
    return (int16_t)(r / 256);
}
static int tl_interval_running(void) {
    return (*(const volatile uint8_t *)(uintptr_t)TL_DRIVE_MODE == 5u &&
            *(const volatile uint8_t *)(uintptr_t)TL_TYPE == 0u &&
            *(const volatile uint8_t *)(uintptr_t)TL_RUN_STATE == 2u) ? 1 : 0;
}

static void timelaps_state_hook(uint32_t state) {
    if (state == 2u) {
        uint32_t ep = __atomic_add_fetch(&g_tl_seq_epoch, 1u, __ATOMIC_RELEASE);
        if (tl_interval_running() &&
            *(const volatile uint8_t *)(uintptr_t)TL_RUN_PHASE == 0u &&
            *(const volatile uint8_t *)(uintptr_t)TL_START_MODE == 0u) {
            __atomic_store_n(&g_tl_immediate, 1u, __ATOMIC_RELAXED);
            __atomic_add_fetch(&g_tl_rel_serial, 1u, __ATOMIC_RELEASE);
            __atomic_store_n(&g_tl_rel_epoch, ep, __ATOMIC_RELEASE);
        }
    }
    ((void (*)(uint32_t))(uintptr_t)(TL_STATE_TARGET | 1u))(state);
}

static void timelaps_release_hook(uint32_t event) {
    if (event == 0x0F000018u && tl_interval_running()) {
        uint32_t ep = __atomic_load_n(&g_tl_seq_epoch, __ATOMIC_ACQUIRE);
        __atomic_store_n(&g_tl_immediate, 0u, __ATOMIC_RELAXED);
        __atomic_add_fetch(&g_tl_rel_serial, 1u, __ATOMIC_RELEASE);
        __atomic_store_n(&g_tl_rel_epoch, ep, __ATOMIC_RELEASE);
    }
    ((void (*)(uint32_t))(uintptr_t)(TL_RELEASE_TARGET | 1u))(event);
}

static void timelaps_ae_hook(
    const uint8_t *ctx, const ModTlAeParams *params, const void *meter_pkt,
    int32_t meter, int16_t *av, int16_t *tv, int16_t *sv, void *aux_a,
    void *aux_b, const int16_t *tv_floor, int16_t *tv_before_corr,
    int16_t *tv_corr, uint8_t *corr_flag) {
    ModTlRecordAeFn next_ae = (ModTlRecordAeFn)(uintptr_t)(TL_RECORD_AE_TARGET | 1u);
    if (g_tl_active == 0u || !ctx || !params || !tl_interval_running() ||
        ctx[0x1F0u] != 0x10u || *(const volatile uint8_t *)(uintptr_t)TL_USER_ISO != 0u ||
        (params->bytes[0x0Du] != 3u && params->bytes[0x0Du] != 6u) ||
        params->bytes[0x11u] != 0u || params->bytes[0x1Du] != 0u) {
        next_ae(ctx, params, meter_pkt, meter, av, tv, sv, aux_a, aux_b, tv_floor, tv_before_corr, tv_corr, corr_flag);
        return;
    }

    uint32_t ep = __atomic_load_n(&g_tl_seq_epoch, __ATOMIC_ACQUIRE);
    uint32_t re = __atomic_load_n(&g_tl_rel_epoch, __ATOMIC_ACQUIRE);
    uint32_t rs = __atomic_load_n(&g_tl_rel_serial, __ATOMIC_ACQUIRE);
    uint32_t imm = __atomic_load_n(&g_tl_immediate, __ATOMIC_ACQUIRE);
    if (ep == 0u || ep != re || (!*(const volatile uint8_t *)(uintptr_t)TL_REL_ACTIVE && !imm)) {
        next_ae(ctx, params, meter_pkt, meter, av, tv, sv, aux_a, aux_b, tv_floor, tv_before_corr, tv_corr, corr_flag);
        return;
    }

    int16_t iso_base = *(const volatile int16_t *)(uintptr_t)TL_ISO_BASE;
    ModTlRange iso_r = { 0, 27 };     /* ISO 100..51200 */
    ModTlRange shu_r = { -42, 15 };   /* 1/16000s..30s default max */
    if (*(const volatile uint8_t *)(uintptr_t)TL_FIXED_INTV == 1u) {
        static const uint32_t s_ms[22] = {
            500,630,794,1000,1300,1600,2000,2520,3200,4000,5040,
            6350,8000,10080,13000,16000,20159,25399,32000,40318,50797,64000
        };
        uint32_t iv_ms = 1000u * (3600u * *(const volatile uint8_t *)(uintptr_t)TL_INTERVAL_H +
                                  60u * *(const volatile uint8_t *)(uintptr_t)TL_INTERVAL_M +
                                  *(const volatile uint8_t *)(uintptr_t)TL_INTERVAL_S);
        int16_t cap = 15;
        while (cap >= -3 && s_ms[cap + 3] >= iv_ms) --cap;
        shu_r.max = cap;
    }
    while (iso_r.min <= iso_r.max && tl_native_sv(iso_r.min) + iso_base < params->ev[0x6Au / 2u]) ++iso_r.min;
    while (iso_r.min <= iso_r.max && tl_native_sv(iso_r.max) + iso_base > params->ev[0x6Cu / 2u]) --iso_r.max;
    while (shu_r.min <= shu_r.max && tl_native_tv(shu_r.min) > params->ev[0x74u / 2u]) ++shu_r.min;
    while (shu_r.min <= shu_r.max && tl_native_tv(shu_r.max) < params->ev[0x72u / 2u]) --shu_r.max;
    int16_t cur_av = *(const int16_t *)(ctx + 0x1D0u);
    if (iso_r.min > iso_r.max || shu_r.min > shu_r.max ||
        cur_av < params->ev[0x60u / 2u] || cur_av > params->ev[0x62u / 2u]) {
        next_ae(ctx, params, meter_pkt, meter, av, tv, sv, aux_a, aux_b, tv_floor, tv_before_corr, tv_corr, corr_flag);
        return;
    }

    uint8_t want_iso_first = (g_tl_active == 2u) ? 1u : 0u;
    if (g_tl_last_epoch == ep && g_tl_last_av == cur_av && g_tl_seq.iso_first == want_iso_first &&
        g_tl_seq.iso.min == iso_r.min && g_tl_seq.iso.max == iso_r.max &&
        g_tl_seq.shutter.min == shu_r.min && g_tl_seq.shutter.max == shu_r.max) {
        if (g_tl_last_rel == rs && g_tl_last_usable) {
            /* reuse g_tl_last_exp */
        } else if (rs - g_tl_last_rel > 1u && g_tl_seq.switch_count > -1 && g_tl_seq.switch_count < 1) {
            g_tl_seq.switch_count = 0;
        }
    } else {
        g_tl_seq.iso_first = want_iso_first;
        g_tl_seq.iso = iso_r;
        g_tl_seq.shutter = shu_r;
        int16_t p_tv = tl_from_ev(-*(const volatile int16_t *)(uintptr_t)TL_PREVIEW_TV);
        int16_t p_sv = tl_from_ev(*(const volatile int16_t *)(uintptr_t)TL_PREVIEW_SV_REL);
        g_tl_seq.secondary_start = want_iso_first ? tl_clamp(p_tv, shu_r) : tl_clamp(p_sv, iso_r);
        g_tl_seq.switch_count = 0;
        g_tl_last_exp.iso = tl_clamp(p_sv, iso_r);
        g_tl_last_exp.shutter = tl_clamp(p_tv, shu_r);
    }

    int frozen = (params->bytes[0x0Cu] == 2u), live = (ctx[0xB7Cu] == 1u && ctx[0xB7Eu] == 0u);
    int usable = ((frozen || live) && meter != 32767 && meter != -32768) ? 1 : 0;
    ModTlExpo chosen = g_tl_last_exp;
    if (usable) {
        int16_t target = tl_from_ev((int32_t)cur_av + params->ev[0x6Au / 2u] - meter - iso_base);
        ModTlRange pr = want_iso_first ? iso_r : shu_r;
        ModTlRange sr = want_iso_first ? shu_r : iso_r;
        int16_t prim = tl_clamp((int32_t)target - g_tl_seq.secondary_start, pr);
        int16_t sec_tgt = tl_clamp((int32_t)target - prim, sr);
        int16_t sec = sec_tgt;
        chosen.iso = want_iso_first ? prim : sec;
        chosen.shutter = want_iso_first ? sec : prim;
    }

    ModTlAeParams lim;
    for (uint32_t k = 0u; k < (0xA4u / 4u); ++k) lim.words[k] = params->words[k];
    int16_t c_tv = tl_native_tv(chosen.shutter);
    int16_t c_sv = (int16_t)(iso_base + tl_native_sv(chosen.iso));
    lim.ev[0x6Au / 2u] = c_sv; lim.ev[0x6Cu / 2u] = c_sv;
    lim.ev[0x72u / 2u] = c_tv; lim.ev[0x74u / 2u] = c_tv;
    lim.bytes[0x0Eu] = 4u;
    int32_t adj_m = usable ? (meter + c_sv - params->ev[0x6Au / 2u]) : ((int32_t)cur_av + c_tv);
    next_ae(ctx, &lim, meter_pkt, adj_m, av, tv, sv, aux_a, aux_b, &c_tv, tv_before_corr, tv_corr, corr_flag);
    if (*av == cur_av && *tv == c_tv && *sv == c_sv) {
        if (g_tl_last_rel != rs || g_tl_last_epoch != ep) g_tl_applied++;
        g_tl_last_epoch = ep; g_tl_last_rel = rs; g_tl_last_av = cur_av;
        g_tl_last_exp = chosen; g_tl_last_usable = (uint8_t)usable;
        return;
    }
    next_ae(ctx, params, meter_pkt, meter, av, tv, sv, aux_a, aux_b, tv_floor, tv_before_corr, tv_corr, corr_flag);
}

int mod_timelaps_set(int mode) {
    if (mode < 0 || mode > 2) mode = 1;
    uint32_t stk_ae = mod_thumb_branch_u32(TL_RECORD_AE_CALL, TL_RECORD_AE_TARGET, 1);
    uint32_t h_ae = mod_thumb_branch_u32(TL_RECORD_AE_CALL, (uint32_t)(uintptr_t)&timelaps_ae_hook, 1);
    uint32_t cur = mod_read_u32(TL_RECORD_AE_CALL);
    if (cur != stk_ae && cur != h_ae)
        return 0;

    g_tl_active = (uint8_t)mode;
    mod_hook_rollback_module(MOD_ID_PH_TLAPSE);
    if (mode == 0)
        return 1;
    if (!mod_hook_patch_bl(MOD_ID_PH_TLAPSE, TL_RECORD_AE_CALL, (uint32_t)(uintptr_t)&timelaps_ae_hook))
        return 0;
    uint32_t stk_st = mod_thumb_branch_u32(TL_STATE_CALL, TL_STATE_TARGET, 1);
    if (mod_read_u32(TL_STATE_CALL) == stk_st)
        (void)mod_hook_patch_bl(MOD_ID_PH_TLAPSE, TL_STATE_CALL, (uint32_t)(uintptr_t)&timelaps_state_hook);
    uint32_t stk_rl = mod_thumb_branch_u32(TL_RELEASE_CALL, TL_RELEASE_TARGET, 1);
    if (mod_read_u32(TL_RELEASE_CALL) == stk_rl)
        (void)mod_hook_patch_bl(MOD_ID_PH_TLAPSE, TL_RELEASE_CALL, (uint32_t)(uintptr_t)&timelaps_release_hook);
    return 1;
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

/* ---- 5. CN_LANG (All 27 OSD languages in 05_postboot1 + self-healing hooks) ---- */
#define VA_OSD_LANG_ID         0x0B1C3D68u
#define VA_PB1_OSD_SET_LANG    0x0736368Au
#define VA_PB1_SET_LANG_CALL   0x0727B8F4u /* bl 0x0736368A */
#define VA_PB1_GET_LANG_CALL   0x073635D8u /* bl 0x0682102A */
#define VA_GET_SAVED_LANG_FN   0x0682102Au
#define STOCK_OSD_SET_LANG_PRO 0x4604B510u /* push {r4, lr}; mov r4, r0 */

/* Indices 0..4 match S5_CC.CFG v5; 5..27 cover remaining verified languages */
static const uint8_t k_mode_to_lang[28] = {
    0xFFu, /* 0: Stock */
    6u,    /* 1: 简体中文 */
    7u,    /* 2: 繁體中文 */
    0u,    /* 3: 日本語 */
    1u,    /* 4: English */
    13u,   /* 5: 한국어 */
    2u, 3u, 4u, 5u, 16u, 12u, 8u, 28u, 9u, 10u, 11u, 27u, 15u, 24u, 20u, 21u,
    22u, 26u, 25u, 18u, 14u, 17u
};
static uint8_t g_cn_lang_mode = 0u;

static void cnlang_set_lang_hook(uint32_t lang_id) {
    uint32_t target = (g_cn_lang_mode > 0u && g_cn_lang_mode < 28u) ?
                      (uint32_t)k_mode_to_lang[g_cn_lang_mode] : lang_id;
    ((void (*)(uint32_t))(uintptr_t)(VA_PB1_OSD_SET_LANG | 1u))(target);
}

static uint32_t cnlang_get_lang_hook(void) {
    uint32_t stock = ((uint32_t (*)(void))(uintptr_t)(VA_GET_SAVED_LANG_FN | 1u))();
    if (g_cn_lang_mode > 0u && g_cn_lang_mode < 28u)
        return (uint32_t)k_mode_to_lang[g_cn_lang_mode];
    return stock;
}

int mod_cn_lang_set(int mode) {
    g_cn_lang_mode = (mode >= 0 && mode < 28) ? (uint8_t)mode : 0u;
    mod_hook_rollback_module(MOD_ID_PH_LANG);
    /* Verify 05_postboot1 is mounted before hooking or calling osd_set_lang */
    if (mod_read_u32(VA_PB1_OSD_SET_LANG) != STOCK_OSD_SET_LANG_PRO)
        return 0;
    if (g_cn_lang_mode == 0u)
        return 1; /* Stock passthrough */

    uint32_t stk_set = mod_thumb_branch_u32(VA_PB1_SET_LANG_CALL, VA_PB1_OSD_SET_LANG, 1);
    uint32_t stk_get = mod_thumb_branch_u32(VA_PB1_GET_LANG_CALL, VA_GET_SAVED_LANG_FN, 1);
    if (mod_read_u32(VA_PB1_SET_LANG_CALL) == stk_set)
        (void)mod_hook_patch_bl(MOD_ID_PH_LANG, VA_PB1_SET_LANG_CALL, (uint32_t)(uintptr_t)&cnlang_set_lang_hook);
    if (mod_read_u32(VA_PB1_GET_LANG_CALL) == stk_get)
        (void)mod_hook_patch_bl(MOD_ID_PH_LANG, VA_PB1_GET_LANG_CALL, (uint32_t)(uintptr_t)&cnlang_get_lang_hook);

    uint8_t lid = k_mode_to_lang[g_cn_lang_mode];
    if (lid == 0xFFu) return 1;
    if (*(const volatile uint8_t *)(uintptr_t)VA_OSD_LANG_ID != lid) {
        typedef void (*set_lang_fn)(uint8_t);
        ((set_lang_fn)(uintptr_t)(VA_PB1_OSD_SET_LANG | 1u))(lid);
    }
    return 1;
}

/* ---- 6. AF_BOOST [Experimental] ---- */
#define AF_HM_NW_CALLSITE   0x067E077Au /* 6-class */
#define AF_HM_SNG_CALLSITE  0x067E07A6u /* portrait */
#define AF_NAND_LOAD_FN     0x068099B6u
#define AF_CEVA_INFER_FN    0x067D1830u
#define AF_AI_MODEL_STATE   0x08AA7AD8u

static uint32_t g_af_load_hits = 0u;

static uint32_t af_boost_load_hook(uint32_t rom_addr, void *dst_buf, uint32_t size, uint32_t a3) {
    g_af_load_hits++;
    typedef uint32_t (*nand_load_fn)(uint32_t, void *, uint32_t, uint32_t);
    return ((nand_load_fn)(uintptr_t)(AF_NAND_LOAD_FN | 1u))(rom_addr, dst_buf, size, a3);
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
    if (!mod_hook_patch_bl(MOD_ID_PH_AF, AF_HM_NW_CALLSITE, (uint32_t)(uintptr_t)&af_boost_load_hook))
        return 0;
    uint32_t stk_sng = mod_thumb_branch_u32(AF_HM_SNG_CALLSITE, AF_NAND_LOAD_FN, 1);
    if (mod_read_u32(AF_HM_SNG_CALLSITE) == stk_sng)
        (void)mod_hook_patch_bl(MOD_ID_PH_AF, AF_HM_SNG_CALLSITE, (uint32_t)(uintptr_t)&af_boost_load_hook);
    return 1;
}

/* ---- 7. LIDAREYE [Experimental / Unverified] (09_postboot5 + S5D 5-slot model spoof) ---- */
#define PB5_LIDAR_CALLSITE  0x07F6163Eu
#define PB5_LIDAR_FUNC      0x07F60C68u
#define PB5_LIDAR_FUNC_PRO  0x43F0E92Du
#define VA_CAM_CTL_DISPATCH 0x065D2710u
#define PTP_CMD_LIDAR_1     0x03010031u
#define PTP_CMD_LIDAR_2     0x03010032u

static const uint8_t s_fake_s5d_model[64] __attribute__((aligned(4))) = {
    'P','a','n','a','s','o','n','i','c', 0,0,0,0,0,0,0,
     0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    'D','C','-','S','5','D', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
     0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};
static uint8_t g_lidareye_en = 0u;

static uint32_t lidareye_ptp_hook(uint32_t ptp_id, const uint8_t *payload, uint32_t payload_len, uint32_t a3) {
    (void)a3;
    if (g_lidareye_en && (ptp_id == PTP_CMD_LIDAR_1 || ptp_id == PTP_CMD_LIDAR_2)) {
        uint32_t cmd_id = (ptp_id == PTP_CMD_LIDAR_1) ? 0x68u : 0x69u;
        uint32_t need   = (ptp_id == PTP_CMD_LIDAR_1) ? 4u : 8u;
        uint32_t params[2] = { 0u, 0u };
        const void *send_ptr = 0;
        uint32_t send_len = 0u;
        if (payload && payload_len > 0u) {
            if (payload_len < need) return 0u;
            params[0] = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8) |
                        ((uint32_t)payload[2] << 16) | ((uint32_t)payload[3] << 24);
            if (need == 8u) {
                params[1] = (uint32_t)payload[4] | ((uint32_t)payload[5] << 8) |
                            ((uint32_t)payload[6] << 16) | ((uint32_t)payload[7] << 24);
            }
            send_ptr = params;
            send_len = need;
        }
        uint32_t hdr[2] = { 4u, cmd_id };
        typedef int (*cam_ctl_fn)(const uint32_t *, const void *, uint32_t);
        int rc = ((cam_ctl_fn)(uintptr_t)(VA_CAM_CTL_DISPATCH | 1u))(hdr, send_ptr, send_len);
        return (rc == 0) ? 1u : 0u;
    }
    typedef uint32_t (*orig_ptp_fn)(uint32_t, const uint8_t *, uint32_t, uint32_t);
    return ((orig_ptp_fn)(uintptr_t)(PB5_LIDAR_FUNC | 1u))(ptp_id, payload, payload_len, a3);
}

int mod_lidareye_set(int enable) {
    g_lidareye_en = enable ? 1u : 0u;
    mod_hook_rollback_module(MOD_ID_PH_LIDAR);
    if (!enable)
        return 1;
    if (mod_read_u32(PB5_LIDAR_FUNC) != PB5_LIDAR_FUNC_PRO)
        return 0;
    uint32_t stk = mod_thumb_branch_u32(PB5_LIDAR_CALLSITE, PB5_LIDAR_FUNC, 1);
    uint32_t h   = mod_thumb_branch_u32(PB5_LIDAR_CALLSITE, (uint32_t)(uintptr_t)&lidareye_ptp_hook, 1);
    uint32_t cur = mod_read_u32(PB5_LIDAR_CALLSITE);
    if (cur != stk && cur != h)
        return 0;
    if (!mod_hook_patch_bl(MOD_ID_PH_LIDAR, PB5_LIDAR_CALLSITE, (uint32_t)(uintptr_t)&lidareye_ptp_hook))
        return 0;

    static const uint32_t k_pb5_lit_addrs[5] = {
        0x07F70134u, 0x07F74174u, 0x07F80768u, 0x07F80C5Cu, 0x07F810A0u
    };
    uint32_t base = (uint32_t)(uintptr_t)s_fake_s5d_model;
    if (mod_read_u32(k_pb5_lit_addrs[0]) == 0x0631C000u)
        (void)mod_hook_patch_u32(MOD_ID_PH_LIDAR, k_pb5_lit_addrs[0], base);
    for (uint32_t i = 1u; i < 5u; ++i) {
        if (mod_read_u32(k_pb5_lit_addrs[i]) == 0x0631C020u)
            (void)mod_hook_patch_u32(MOD_ID_PH_LIDAR, k_pb5_lit_addrs[i], base + 0x20u);
    }
    return 1;
}

#endif /* MOD_PHOTO_C */
