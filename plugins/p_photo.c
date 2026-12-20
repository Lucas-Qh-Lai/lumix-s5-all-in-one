// RULES-ACTIVE-GLOBAL
/* S5_PHOTO.S5P — Independent Photography & Computational Imaging Plugin (Slot 0x07178000, max 80 KB)
 *
 * Round-2 Real-Camera Audit & Fixes:
 *  - FIXED P0 Burst Colored-Stripe Corruption:
 *      * Removed unsafe 4-arg hook on 9-arg 0x0652089A (which corrupted 5 stack args & left DMA packing flag
 *        0x08C51E28 mismatched with 12-bit sensor output, causing colored stripes after burst!).
 *      * Removed unsafe 4-arg hook on 7-arg 0x067598AE (which corrupted 3 stack args & stored dangling stack ptrs).
 *      * Fixed 5-stack-arg TLAE solver hook (0x0671051A -> 0x0670F7D4) using a stack-preserving naked Thumb-2
 *        trampoline so SP is 100% identical upon entering 0x0670F7D4!
 *  - FIXED AF-C Burst Speed (now genuinely matches AF-S speed on both Mechanical & Electronic Shutter!):
 *      * Removed legacy `if (af_mode == 1) return stock_wait` bailout so AF-C 4..6 VD inter-frame waits &
 *        9/17 VD alt-LV penalties are actually eliminated, alongside 3 VD -> 0/1 VD AF-C hold reduction.
 *  - ADDED Audible Electronic Shutter Click Sound (independent toggle):
 *      * Non-blocking RTOS SFX mailbox call 0x0647845F(slot=11, vol=2) with 90ms rate-limit & beep_muted guard.
 *  - SPLIT ALL BURST FEATURES INTO INDEPENDENT CONTROLS (zero mutual exclusion!):
 *      * Dial-II H+ E-Shutter, Stock E-Shutter Burst Speedup, AF-C Burst Speedup, Bracket Speedup,
 *        Electronic Shutter Sound, and 6K Photo 260M/GOP3 Boost can ALL be freely combined!
 */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/s5_shared_state.h"

#define MOD_ID_P_PH_HHRS   31u
#define MOD_ID_P_PH_EXP    32u
#define MOD_ID_P_PH_BURST  33u
#define MOD_ID_P_PH_LVCND  34u
#define MOD_ID_P_PH_TLAE   35u
#define MOD_ID_P_PH_HZOOM  36u
#define MOD_ID_P_PH_BEAUTY 37u
#define MOD_ID_P_PH_6KBST  38u

/* 1. HHRS 0x501 8-frame (signatures verified against LumiMod/Luminol-S5D plugins/hhrs.c!) */
#define HHRS_IBIS_BL_VA       0x066866F8u /* bl 0x066866D0 (0 args -> 0=allow, 1=block) */
#define HHRS_IBIS_TGT         0x066866D0u
#define HHRS_MOT_GET_BL_VA    0x065DBF18u /* bl 0x064666E6 (0 args) */
#define HHRS_MOT_GET_TGT      0x064666E6u
#define HHRS_MOT_SET_BL_VA    0x068AB4FEu /* bl 0x064666EE (1 arg) */
#define HHRS_MOT_SET_TGT      0x064666EEu
#define HHRS_FRAME_BL_VA      0x067C37EAu /* bl 0x067C4E42 (3 args: void*, u32 cmd, u32 val) */
#define HHRS_FRAME_TGT        0x067C4E42u
#define HHRS_FUSE_BL_VA       0x0679E712u /* bl 0x06665684 (3 args: u32 task, u32 worker, HrFusionArgs*) */
#define HHRS_FUSE_TGT         0x06665684u
#define HHRS_FUSION_WORKER    0x0679DFEBu
#define HHRS_ENABLE_FLAG_VA   0x08CC57C2u
#define HHRS_SUBMODE_FLAG_VA  0x08CC57C8u
#define HHRS_IBIS_REQ_VA      0x08CC1831u /* 1 / 2 / 0xFF = enabled IBIS modes */
#define HHRS_CAPTURE_PLAN_VA  0x08CD0940u /* {mode, route, ., ., ., frames} */
#define HHRS_PLAN_SINGLE      0x100u
#define HHRS_PLAN_EIGHT       0x501u
#define HHRS_PLAN_STOCK_ROUTE 0x20000u

/* 2. Extended exposure (60s + ISO 204800 / Auto 51200) */
#define HHRS_TV_LIMIT_A_VA   0x064AE3BCu /* 0xFFFFFD00 -> 0xFFFFFA00 */
#define HHRS_TV_LIMIT_B_VA   0x067843D0u /* 0xFFFFFD00 -> 0xFFFFFA00 */

/* 3. Independent Burst Controls (100% 4-arg-safe hooks; ZERO stack-arg corruption!) */
#define BURST_COMMIT_BL_VA    0x067360B6u /* bl 0x064A80C8 (0 args): commits staged E-Shutter 0x08C52AA8 */
#define BURST_COMMIT_TGT      0x064A80C8u
#define BURST_WAIT_BL_VA      0x064A847Cu /* bl 0x064A7FFA (4 args): computes inter-frame wait VDs */
#define BURST_WAIT_TGT        0x064A7FFAu
#define BURST_AFC_HOLD_BL_VA  0x067360E8u /* bl 0x0671F970 (2 args): AF-C inter-frame 3-VD (50ms) hold */
#define BURST_AFC_HOLD_TGT    0x0671F970u
#define BURST_AFC_HOLD_CNT_VA 0x08AAB9BEu /* 0x08AAB9B8 + 6: uint16 remaining hold VDs */
#define BURST_ESHUT_STAGE_VA  0x08C52AA8u /* uint16 staged shutter flag before 0x064A80C8 commit */
#define BURST_ESHUT_HW_VA     0x08C52848u /* uint16 active hardware e-shutter: 0=mech/EFC, 1=e-shutter */
#define BURST_DIAL_VA         0x08CC84E1u /* Physical Drive Dial: 0=Single, 1=Burst I, 0x0B=Burst II */
#define BURST2_SET_VA         0x08CC57CBu /* Burst II menu speed: 1=H, 6=M, 2=L */
#define BURST_ESHUT_FLAG_VA   0x08CC5590u
#define BURST_AF_MODE_VA      0x08CC1818u /* 0=AFS, 1=AFC, 2=MF */
#define STILL_MODE_FLAGS_VA   0x0B397588u /* bit2 == 0 -> Still Photo mode (isolated from Video!) */
#define PHOTO_TICK_MS_VA      0x08AB6394u /* 1ms RTOS tick */
#define SFX_ASYNC_PLAY_FN     0x0647845Eu /* void sfx_play_async(uint32_t slot, uint32_t vol); slot 11=E-shutter click */

/* 6K Photo (18MP 30fps) & Pre-Burst ROM encoding table (all outside redline; 83 MiB pool has 8 MiB headroom) */
#define PHOTO6K_43_BR_VA      0x06A077E8u /* 4992x3744 4:3 bitrate (200M -> 260M) */
#define PHOTO6K_43_GOP_VA     0x06A0780Cu /* 4:3 GOP (15 -> 3) */
#define PHOTO6K_32_BR_VA      0x06A079B8u /* 5184x3456 3:2 bitrate (200M -> 260M) */
#define PHOTO6K_32_GOP_VA     0x06A079DCu /* 3:2 GOP (15 -> 3) */
#define PHOTO6K_169_BR_VA     0x06A07A2Cu /* 5120x2880 16:9 bitrate (200M -> 260M) */
#define PHOTO6K_11_BR_VA      0x06A07AA0u /* 3872x3872 1:1 bitrate (200M -> 260M) */

/* 4. Live ND (14-bit Packed Bayer 9px/16B stochastic running mean) */
#define LVCND_LEAF_BL_VA     0x06794B3Eu /* bl 0x067949AA */
#define LVCND_LEAF_TGT       0x067949AAu
#define LVCND_DISP_BL_VA     0x06794982u /* bl 0x06794B96 */
#define LVCND_DISP_TGT       0x06794B96u
#define LVCND_MODE_A_BL_VA   0x067C3D5Au /* bl 0x0681901A */
#define LVCND_MODE_B_BL_VA   0x067C3FC0u /* bl 0x0681901A */
#define LVCND_MODE_TGT       0x0681901Au

/* 5. Time-Lapse AE 30s (stack-preserving naked trampoline for 9-arg 0x0670F7D4!) */
#define TLAE_SOLVER_BL_VA    0x0671051Au /* bl 0x0670F7D4 */
#define TLAE_SOLVER_TGT      0x0670F7D4u

/* 6. Dual Native ISO */
#define DUALISO_EEP_VA       0x063029D0u

/* 7. HZOOM v2.6 (PR #85: 8 pure BL hooks, eliminates r^2 crop + 48x32 JPEG + PB3 EXIF 0xA405!) */
#define HZOOM_LV_BL_VA       0x065C14B8u /* bl 0x065C8DB4 */
#define HZOOM_BOX2_BL_VA     0x0653D744u /* bl 0x065C8DB4 (filter callers 0x067991D0/0x067992B2!) */
#define HZOOM_SHARED_BL_VA   0x06530488u /* bl 0x065C8DB4 */
#define HZOOM_AF_BL_VA       0x06525B0Au /* bl 0x065C8DB4 */
#define HZOOM_RATIO_TGT      0x065C8DB4u
#define HZOOM_JPEG_S_BL_VA   0x067425A6u /* bl 0x067422B2 single JPEG */
#define HZOOM_JPEG_A_BL_VA   0x06743044u /* bl 0x067422B2 RAW+JPEG twin */
#define HZOOM_JPEG_TGT       0x067422B2u
#define HZOOM_PB3_BASE_VA    0x07707000u
#define HZOOM_PB3_LOAD_MAGIC 0x44414F4Cu /* "LOAD" */
#define HZOOM_EXIF1_BL_VA    0x07804CB6u /* PB3 bl 0x078047EE */
#define HZOOM_EXIF1_TGT      0x078047EEu
#define HZOOM_EXIF2_BL_VA    0x07804CE4u /* PB3 bl 0x078045E2 (EXIF 0xA405) */
#define HZOOM_EXIF2_TGT      0x078045E2u

/* 8. Portrait Beauty / Skin Retouch */
#define BEAUTY_CDU_A_BL_VA   0x0677A6E6u /* bl 0x068243C0 */
#define BEAUTY_CDU_B_BL_VA   0x06890D38u /* bl 0x068243C0 */
#define BEAUTY_CDU_TGT       0x068243C0u

static const S5CoreApi *g_ph_api = 0;
static uint8_t  g_hhrs_en          = 0u;
static uint8_t  g_burst_hplus_d2   = 0u; /* Independent: Dial-II dedicated H+ E-Shutter */
static uint8_t  g_burst_es_mode    = 0u; /* Independent: 0=off, 1=Balanced(1VD), 2=Max(0VD) */
static uint8_t  g_burst_afc_mod    = 0u; /* Independent: 0=off, 1=Balanced AF-C, 2=Max AF-C (matches AF-S!) */
static uint8_t  g_burst_bracket    = 0u; /* Independent: 0=off, 1=Exposure/Focus Bracket 5VD->1VD */
static uint8_t  g_burst_eshut_sfx  = 0u; /* Independent: 0=silent, 1=Electronic Shutter click sound */
static uint8_t  g_beep_muted       = 0u;
static uint8_t  g_6k_boost_en      = 0u; /* Independent: 6K Photo 260M / GOP3 boost */
static uint32_t g_burst_shots      = 0u;
static uint32_t g_burst_last_ms    = 0u; /* Reset g_burst_shots after >1500ms idle gap (fixes permanent lockout!) */
static uint32_t g_dualiso_saved    = 0u;
static uint8_t  g_dualiso_touched  = 0u;
static volatile uint32_t g_lvcnd_lock = 0u;
static uint32_t g_last_sfx_ms      = 0u;
static uint32_t g_sfx_fired_cnt    = 0u;
static uint8_t  g_lvcnd_mode       = 0u;
static uint32_t g_lvcnd_k          = 0u;
static uint32_t g_lvcnd_w_q16      = 32768u;
static uint32_t g_lvcnd_seed       = 0x9E3779B9u;
static uint8_t  g_tlae_en          = 0u;
static uint32_t g_hzoom_q10        = 1024u; /* 1024 = 1.00x, 3072 = 3.00x */
static uint8_t  g_hzoom_pb3_in     = 0u;
static uint8_t  g_exif_a405_armed  = 0u;
static uint32_t g_exif_a405_dst    = 0u;
static uint8_t  g_beauty_mode      = 0u;
static uint32_t g_photo_hits       = 0u;

/* ---- 1. HHRS 0x501 8-frame hooks (exact signatures verified against Luminol-S5D hhrs.c) ---- */
typedef struct {
    const uint32_t *descriptor;   /* +0x00 -> *descriptor == 0x501 */
    uint32_t frame;               /* +0x04 */
    void    *geometry;            /* +0x08 */
    uint8_t  motion_processing;   /* +0x0C: 0 = MODE1, 1 = MODE2 */
} HhrsFusionArgs;

static uint32_t hhrs_ibis_hook(void) {
    uint32_t blocked = ((uint32_t (*)(void))(uintptr_t)(HHRS_IBIS_TGT | 1u))();
    if (blocked != 1u || !g_hhrs_en ||
        *(const volatile uint8_t *)(uintptr_t)HHRS_ENABLE_FLAG_VA != 1u ||
        *(const volatile uint8_t *)(uintptr_t)HHRS_SUBMODE_FLAG_VA != 0u) {
        return blocked;
    }
    uint8_t req = *(const volatile uint8_t *)(uintptr_t)HHRS_IBIS_REQ_VA;
    if (req != 1u && req != 2u && req != 0xFFu) return blocked;
    const volatile uint32_t *plan = (const volatile uint32_t *)(uintptr_t)HHRS_CAPTURE_PLAN_VA;
    uint32_t mode = plan[0], route = plan[1], frames = plan[5];
    uint32_t allow = 0u;
    if ((mode | route | plan[2] | plan[3] | plan[4] | frames) == 0u) {
        allow = 1u; /* cold boot: no plan published yet */
    } else if (route == HHRS_PLAN_STOCK_ROUTE &&
               ((mode == HHRS_PLAN_EIGHT && frames == 8u) ||
                (mode == HHRS_PLAN_SINGLE && frames == 0u))) {
        allow = 1u; /* stock 8-frame 0x501 plan, or entry refresh before it */
    }
    if (allow) {
        g_photo_hits++;
        return 0u;
    }
    return blocked;
}
static uint32_t hhrs_mot_get_hook(void) {
    if (g_hhrs_en && *(const volatile uint8_t *)(uintptr_t)HHRS_SUBMODE_FLAG_VA == 0u) return 1u;
    return ((uint32_t (*)(void))(uintptr_t)(HHRS_MOT_GET_TGT | 1u))();
}
static void hhrs_mot_set_hook(uint32_t v) {
    if (g_hhrs_en && *(const volatile uint8_t *)(uintptr_t)HHRS_SUBMODE_FLAG_VA == 0u) return;
    ((void (*)(uint32_t))(uintptr_t)(HHRS_MOT_SET_TGT | 1u))(v);
}
static void hhrs_frame_hook(void *args, uint32_t cmd, uint32_t val) {
    ((void (*)(void *, uint32_t, uint32_t))(uintptr_t)(HHRS_FRAME_TGT | 1u))(args, cmd, val);
    if (g_hhrs_en && args &&
        *(const volatile uint8_t *)(uintptr_t)HHRS_ENABLE_FLAG_VA == 1u &&
        *(const volatile uint8_t *)(uintptr_t)HHRS_SUBMODE_FLAG_VA == 0u) {
        ((uint16_t *)args)[2] = 1u;
    }
}
static int hhrs_fuse_hook(uint32_t task, uint32_t worker, HhrsFusionArgs *arg_blk) {
    if (g_hhrs_en && worker == HHRS_FUSION_WORKER &&
        *(const volatile uint8_t *)(uintptr_t)HHRS_SUBMODE_FLAG_VA == 0u &&
        arg_blk && arg_blk->descriptor && *arg_blk->descriptor == HHRS_PLAN_EIGHT) {
        arg_blk->motion_processing = 1u;
        g_photo_hits++;
    }
    return ((int (*)(uint32_t, uint32_t, HhrsFusionArgs *))(uintptr_t)(HHRS_FUSE_TGT | 1u))(task, worker, arg_blk);
}

/* ---- 3. Independent Burst Controls (ZERO stack corruption, ZERO colored stripes!) ---- */
static inline int is_still_photo_mode(void) {
    return ((*(const volatile uint32_t *)(uintptr_t)STILL_MODE_FLAGS_VA) & 4u) == 0u;
}

/* True ONLY when Physical Drive Dial is on II (0x0B) & Burst II is H (1) and Dial-II H+ is enabled:
 * Physical Drive Dial I (0x01) remains 100% untouched stock H! */
static inline int is_hplus_dial2_active(void) {
    if (!g_burst_hplus_d2 || !is_still_photo_mode()) return 0;
    uint8_t dial = *(const volatile uint8_t *)(uintptr_t)BURST_DIAL_VA;
    uint8_t b2   = *(const volatile uint8_t *)(uintptr_t)BURST2_SET_VA;
    return (dial == 0x0Bu && b2 == 1u);
}

/* Non-blocking authentic Electronic Shutter click sound (RTOS mailbox 0x0647845F, slot 11 = 84ms click) */
static void burst_maybe_play_eshut_click(void) {
    if (!g_burst_eshut_sfx || g_beep_muted) return;
    uint32_t now = *(const volatile uint32_t *)(uintptr_t)PHOTO_TICK_MS_VA;
    if ((uint32_t)(now - g_last_sfx_ms) < 90u) return;
    g_last_sfx_ms = now;
    g_sfx_fired_cnt++;
    /* Verify real firmware prologue (push {r4,r5,r6,lr} = 0xB570) before posting to audio mailbox */
    if (mod_read_u16(SFX_ASYNC_PLAY_FN) == 0xB570u) {
        ((void (*)(uint32_t, uint32_t))(uintptr_t)(SFX_ASYNC_PLAY_FN | 1u))(11u, 2u);
    }
}

/* Auto-engage Electronic Shutter ONLY for Dial-II H+ (0-arg verified callee 0x064A80C8):
 * Temporarily overrides staged 0x08C52AA8 during commit, then restores so Dial I / Single Shot stay mechanical! */
static uint32_t burst_commit_eshut_hook(void) {
    typedef uint32_t (*orig_commit_fn)(void);
    int force_es = is_hplus_dial2_active();
    volatile uint16_t *p_stage = (volatile uint16_t *)(uintptr_t)BURST_ESHUT_STAGE_VA;
    uint16_t saved = *p_stage;
    if (force_es) {
        *p_stage = 1u;
        g_photo_hits++;
    }
    uint32_t r = ((orig_commit_fn)(uintptr_t)(BURST_COMMIT_TGT | 1u))();
    if (force_es) {
        *p_stage = saved;
        burst_maybe_play_eshut_click();
    } else if (g_burst_eshut_sfx && *(const volatile uint16_t *)(uintptr_t)BURST_ESHUT_HW_VA == 1u) {
        burst_maybe_play_eshut_click();
    }
    return r;
}

/* Inter-frame Wait VD Optimizer (4-arg verified callee 0x064A7FFA):
 * All 4 features (Dial-II H+, Stock E-Shutter Burst, AF-C Burst, Bracket Speedup) combine cleanly! */
static uint32_t burst_wait_vds_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    typedef uint32_t (*orig_wait_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    uint32_t stock_wait = ((orig_wait_fn)(uintptr_t)(BURST_WAIT_TGT | 1u))(a0, a1, a2, a3);

    uint32_t mode_code = (a0 >= 0x08000000u && a0 < 0x10000000u)
                             ? *(const volatile uint32_t *)(uintptr_t)a0
                             : a0;

    int hplus_now = is_hplus_dial2_active();
    uint8_t af_mode = *(const volatile uint8_t *)(uintptr_t)BURST_AF_MODE_VA;
    uint8_t eshut   = (hplus_now || a1 != 0u ||
                       *(const volatile uint16_t *)(uintptr_t)BURST_ESHUT_HW_VA == 1u ||
                       *(const volatile uint8_t *)(uintptr_t)BURST_ESHUT_FLAG_VA != 0u) ? 1u : 0u;

    /* 1. Play crisp electronic shutter sound if enabled during E-Shutter burst */
    if (eshut && g_burst_eshut_sfx) {
        burst_maybe_play_eshut_click();
    }

    /* 2. Exposure / Focus Bracketing speedup (mode 0x600: stock 5 VD -> 1 VD) — independent! */
    if (g_burst_bracket && mode_code == 0x600u && stock_wait >= 3u) {
        g_burst_shots++;
        g_photo_hits++;
        return 1u;
    }

    /* 3. Clamp hidden alt-LV 9-VD / 17-VD AF-C penalty spikes back to 0 */
    if ((hplus_now || g_burst_afc_mod > 0u) && a2 != 0u && (stock_wait == 9u || stock_wait == 17u)) {
        g_photo_hits++;
        return 0u;
    }

    /* Reset burst counter cleanly on idle gap (>1500ms) instead of permanent 1000-shot lockout! */
    uint32_t now_b = *(const volatile uint32_t *)(uintptr_t)PHOTO_TICK_MS_VA;
    if ((uint32_t)(now_b - g_burst_last_ms) > 1500u) g_burst_shots = 0u;
    g_burst_last_ms = now_b;

    if (stock_wait < 2u)
        return stock_wait;

    /* 4. Dial-II Dedicated H+ (max E-Shutter speed for BOTH AF-S & AF-C!) */
    if (hplus_now) {
        g_burst_shots++;
        g_photo_hits++;
        return 0u;
    }

    /* 5. AF-C Continuous Burst Speedup (independent! Works for BOTH Mechanical & Electronic shutter!)
     *    Stock AF-C returns 4..6 VDs (0x06318900 hi=4, 0x06318902 hi=6, 0x06318908 hi=5) vs AF-S 1 VD.
     *    Reducing wait + AF-C hold brings AF-C cadence right up to AF-S! */
    if (af_mode == 1u && g_burst_afc_mod > 0u) {
        uint32_t target_wait;
        if (eshut) {
            target_wait = (g_burst_afc_mod >= 2u) ? 0u : 1u;
        } else {
            /* Mechanical shutter: 1 VD (Max) or 2 VD (Balanced); hardware 50ms curtain guard stays intact */
            target_wait = (g_burst_afc_mod >= 2u) ? 1u : 2u;
        }
        if (stock_wait > target_wait) {
            g_burst_shots++;
            g_photo_hits++;
            return target_wait;
        }
    }

    /* 6. Stock Electronic Shutter Burst-H Speedup (works for AF-S, MF, and AF-C when combined!) */
    if (g_burst_es_mode > 0u && eshut) {
        uint32_t target_wait = (g_burst_es_mode >= 2u) ? 0u : 1u;
        if (stock_wait > target_wait) {
            g_burst_shots++;
            g_photo_hits++;
            return target_wait;
        }
    }

    return stock_wait;
}

/* AF-C inter-frame hold reducer (2-arg verified callee 0x0671F970):
 * Drops the stock 3-VD (50ms) AF-C inter-frame hold @ 0x08AAB9BE to 1 VD (Balanced) or 0 VD (Max / H+)!
 * Never touches the 50ms mechanical shutter curtain stabilization delay (0x06708B1E). */
static uint32_t burst_afc_hold_hook(uint32_t shot_cnt, uint32_t burst_flags) {
    uint32_t r = ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(BURST_AFC_HOLD_TGT | 1u))(shot_cnt, burst_flags);
    int hplus_now = is_hplus_dial2_active();
    if ((hplus_now || g_burst_afc_mod > 0u) && shot_cnt > 0u && (burst_flags & 0x08u) != 0u) {
        volatile uint16_t *p_hold = (volatile uint16_t *)(uintptr_t)BURST_AFC_HOLD_CNT_VA;
        uint16_t cur = *p_hold;
        uint16_t tgt = (hplus_now || g_burst_afc_mod >= 2u) ? 0u : 1u;
        if (cur > tgt && cur <= 12u) {
            *p_hold = tgt;
            g_photo_hits++;
        }
    }
    return r;
}

/* ---- 4. Live ND 14-bit Packed Bayer (9 pixels per 16 bytes) stochastic running mean ---- */
static uint32_t lvcnd_mode_hook(uint32_t a0, uint32_t a1) {
    uint32_t ret = ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(LVCND_MODE_TGT | 1u))(a0, a1);
    if (g_lvcnd_mode > 0u && ret == 0x0801u) {
        g_lvcnd_k = 0u; /* Dark frame resets accumulation sequence */
    }
    return ret;
}

static uint32_t lvcnd_dispatch_hook(uint32_t *st, uint32_t a1) {
    if (g_lvcnd_mode > 0u) {
        uint32_t max_frames = 1u << g_lvcnd_mode; /* ND2=2, ND4=4, ND8=8, ND16=16 */
        uint32_t k = g_lvcnd_k;
        if (k + 1u < max_frames) { /* Fix off-by-one: fuses exactly max_frames (not max_frames+1)! */
            g_lvcnd_w_q16 = 65536u / (k + 2u);
            g_lvcnd_seed  = (k + 1u) * 0x9E3779B9u;
            g_lvcnd_k     = k + 1u;
        } else {
            g_lvcnd_w_q16 = 0u;
        }
        g_photo_hits++;
    }
    return ((uint32_t (*)(uint32_t *, uint32_t))(uintptr_t)(LVCND_DISP_TGT | 1u))(st, a1);
}

static inline uint32_t lvcnd_unpack9(const uint32_t d[4], uint32_t idx) {
    switch (idx) {
        case 0u: return  d[0]        & 0x3FFFu;
        case 1u: return (d[0] >> 14) & 0x3FFFu;
        case 2u: return ((d[0] >> 28) | (d[1] << 4))  & 0x3FFFu;
        case 3u: return (d[1] >> 10) & 0x3FFFu;
        case 4u: return ((d[1] >> 24) | (d[2] << 8))  & 0x3FFFu;
        case 5u: return (d[2] >> 6)  & 0x3FFFu;
        case 6u: return ((d[2] >> 20) | (d[3] << 12)) & 0x3FFFu;
        case 7u: return (d[3] >> 2)  & 0x3FFFu;
        default: return (d[3] >> 16) & 0x3FFFu;
    }
}

static inline void lvcnd_pack9(uint32_t out[4], const uint32_t p[9], uint32_t top2) {
    out[0] = (p[0] & 0x3FFFu) | ((p[1] & 0x3FFFu) << 14) | ((p[2] & 0xFu) << 28);
    out[1] = ((p[2] >> 4) & 0x3FFu) | ((p[3] & 0x3FFFu) << 10) | ((p[4] & 0xFFu) << 24);
    out[2] = ((p[4] >> 8) & 0x3Fu) | ((p[5] & 0x3FFFu) << 6) | ((p[6] & 0xFFFu) << 20);
    out[3] = ((p[6] >> 12) & 0x3u) | ((p[7] & 0x3FFFu) << 2) | ((p[8] & 0x3FFFu) << 16) | (top2 & 0xC0000000u);
}

static void lvcnd_leaf_hook(const uint32_t *src_new, const uint32_t *src_acc, uint32_t *dst, uint32_t lanes) {
    if (g_lvcnd_mode == 0u || !src_new || !src_acc || !dst || lanes == 0u) {
        ((void (*)(const uint32_t *, const uint32_t *, uint32_t *, uint32_t))(uintptr_t)(LVCND_LEAF_TGT | 1u))(
            src_new, src_acc, dst, lanes);
        return;
    }
    if (g_lvcnd_lock) {
        ((void (*)(const uint32_t *, const uint32_t *, uint32_t *, uint32_t))(uintptr_t)(LVCND_LEAF_TGT | 1u))(
            src_new, src_acc, dst, lanes);
        return;
    }
    g_lvcnd_lock = 1u;
    uint32_t w = g_lvcnd_w_q16;
    uint32_t rng = g_lvcnd_seed ^ (uint32_t)(uintptr_t)dst;
    for (uint32_t l = 0u; l < lanes; ++l) {
        const uint32_t *dn = &src_new[l * 4u];
        const uint32_t *da = &src_acc[l * 4u];
        uint32_t p[9];
        for (uint32_t i = 0u; i < 9u; ++i) {
            int32_t pn = (int32_t)lvcnd_unpack9(dn, i);
            int32_t pa = (int32_t)lvcnd_unpack9(da, i);
            if ((i & 1u) == 0u) {
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            }
            uint32_t r16 = (i & 1u) ? (rng >> 16) : (rng & 0xFFFFu);
            int32_t val = pa + (((pn - pa) * (int32_t)w + (int32_t)r16) >> 16);
            if (val < 0) val = 0;
            if (val > 16383) val = 16383;
            p[i] = (uint32_t)val;
        }
        lvcnd_pack9(&dst[l * 4u], p, da[3]);
    }
    if (g_ph_api) g_ph_api->dcache_clean_inv((uint32_t)(uintptr_t)dst, lanes * 16u);
    g_lvcnd_lock = 0u;
}

/* ---- 5. Time-Lapse AE 30s (Stack-Preserving Naked Pre-Hook for 9-arg 0x0670F7D4!) ---- */
static void __attribute__((used)) tlae_pre_adjust(void *ctx, uint8_t *params) {
    (void)ctx;
    if (g_tlae_en && params) {
        int16_t *tv_min = (int16_t *)(params + 0x72u);
        if (*tv_min > -1254) *tv_min = -1254; /* Allow down to 30s (-4.9 EV * 256) */
        g_photo_hits++;
    }
}

/* Preserves ALL caller registers (r0-r3) AND exact stack pointer SP (all 5 stack args untouched!) */
__attribute__((naked)) static void tlae_solver_tramp(void) {
    __asm__ volatile(
        "push {r0, r1, r2, r3, r12, lr}\n\t"
        "bl tlae_pre_adjust\n\t"
        "pop {r0, r1, r2, r3, r12, lr}\n\t"
        "ldr r12, 1f\n\t"
        "bx r12\n\t"
        ".align 2\n\t"
        "1: .word 0x0670F7D5\n\t"
    );
}

/* ---- 7. HZOOM v2.6 PR#85 (8 pure BL hooks, caller-LR filter, 48x32 crop, PB3 EXIF 0xA405) ---- */
static inline uint16_t hz_rd16_u(const void *p) {
    const volatile uint8_t *b = (const volatile uint8_t *)p;
    return (uint16_t)((uint16_t)b[0] | ((uint16_t)b[1] << 8));
}
static inline void hz_wr16_u(void *p, uint16_t v) {
    volatile uint8_t *b = (volatile uint8_t *)p;
    b[0] = (uint8_t)(v & 0xFFu); b[1] = (uint8_t)(v >> 8);
}

static uint32_t hzoom_lv_ratio_hook(uint32_t a0, uint32_t a1) {
    uint32_t base = ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(HZOOM_RATIO_TGT | 1u))(a0, a1);
    if (g_hzoom_q10 <= 1024u) return base;
    g_photo_hits++;
    uint32_t scaled = (base * g_hzoom_q10) >> 10;
    return scaled ? scaled : g_hzoom_q10;
}

static uint32_t hzoom_box2_ratio_hook(const void *arg) {
    /* Filter still-photo callers 0x067991D0/0x067992B2 (saved lr @ arg+24) to eliminate r^2 double crop! */
    if (arg) {
        uint32_t va = (uint32_t)(uintptr_t)arg;
        if (va >= 0x06000000u && va < 0x40000000u && (va & 3u) == 0u) {
            uint32_t lr = *(const volatile uint32_t *)(uintptr_t)(va + 24u) & ~1u;
            if (lr == 0x067991D0u || lr == 0x067992B2u) {
                return ((uint32_t (*)(const void *))(uintptr_t)(HZOOM_RATIO_TGT | 1u))(arg);
            }
        }
    }
    return hzoom_lv_ratio_hook((uint32_t)(uintptr_t)arg, 0u);
}

static void hzoom_jpeg_desc_hook(uint32_t sc, uint32_t a1, uint32_t q10, uint32_t a3, void *od) {
    typedef void (*fn_jd)(uint32_t, uint32_t, uint32_t, uint32_t, void *);
    uint32_t eff = (g_hzoom_q10 > q10) ? g_hzoom_q10 : q10;
    ((fn_jd)(uintptr_t)(HZOOM_JPEG_TGT | 1u))(sc, a1, eff, a3, od);
    if (g_hzoom_q10 <= 1024u || !od) return;
    uint32_t ova = (uint32_t)(uintptr_t)od;
    if (ova < 0x06000000u || ova >= 0xC0000000u) return;
    uint8_t *db = (uint8_t *)od;
    uint16_t ow = hz_rd16_u(db + 4u), oh = hz_rd16_u(db + 6u);
    if (ow >= 96u && oh >= 64u) {
        uint16_t nw = (uint16_t)((((uint32_t)ow << 10) / eff) / 48u * 48u);
        uint16_t nh = (uint16_t)((((uint32_t)oh << 10) / eff) / 32u * 32u);
        if (nw >= 96u && nh >= 64u && nw <= ow && nh <= oh) {
            hz_wr16_u(db + 0u, nw); hz_wr16_u(db + 2u, nh);
            hz_wr16_u(db + 4u, nw); hz_wr16_u(db + 6u, nh);
            hz_wr16_u(db + 8u, nw); hz_wr16_u(db + 10u, nh);
            g_photo_hits++;
        }
    }
}

static uint32_t hzoom_exif_hdr_hook(void *dst, const void *tag_entry, uint32_t endian) {
    uint16_t tag = 0u;
    if (tag_entry) tag = hz_rd16_u(tag_entry);
    if (tag == 0xA405u) { g_exif_a405_armed = 1u; g_exif_a405_dst = (uint32_t)(uintptr_t)dst; }
    else { g_exif_a405_armed = 0u; g_exif_a405_dst = 0u; }
    return ((uint32_t (*)(void *, const void *, uint32_t))(uintptr_t)(HZOOM_EXIF1_TGT | 1u))(dst, tag_entry, endian);
}

static uint32_t hzoom_exif_val_hook(void *dst, const void *src, uint32_t type, uint32_t count, uint32_t endian) {
    uint8_t arm = g_exif_a405_armed;
    uint32_t adst = g_exif_a405_dst;
    g_exif_a405_armed = 0u; g_exif_a405_dst = 0u;
    if (arm && g_hzoom_q10 > 1024u && src && type == 3u && count == 1u &&
        adst != 0u && (uint32_t)((uint32_t)(uintptr_t)dst - adst) <= 16u) {
        uint16_t mm = hz_rd16_u(src);
        if (mm > 0u && mm < 2000u) {
            uint16_t eq = (uint16_t)(((uint32_t)mm * g_hzoom_q10 + 512u) >> 10);
            if (eq > 0u) return ((uint32_t (*)(void *, const void *, uint32_t, uint32_t, uint32_t))(uintptr_t)(HZOOM_EXIF2_TGT | 1u))(dst, &eq, type, count, endian);
        }
    }
    return ((uint32_t (*)(void *, const void *, uint32_t, uint32_t, uint32_t))(uintptr_t)(HZOOM_EXIF2_TGT | 1u))(dst, src, type, count, endian);
}

static void hzoom_try_install_pb3(const S5CoreApi *api) {
    if (g_hzoom_pb3_in || g_hzoom_q10 <= 1024u || !api) return;
    if (mod_read_u32(HZOOM_PB3_BASE_VA) != HZOOM_PB3_LOAD_MAGIC) return;
    if (mod_read_u32(HZOOM_EXIF1_BL_VA) == mod_thumb_branch_u32(HZOOM_EXIF1_BL_VA, HZOOM_EXIF1_TGT, 1) &&
        mod_read_u32(HZOOM_EXIF2_BL_VA) == mod_thumb_branch_u32(HZOOM_EXIF2_BL_VA, HZOOM_EXIF2_TGT, 1)) {
        int h1 = api->hook_patch_bl(MOD_ID_P_PH_HZOOM, HZOOM_EXIF1_BL_VA, (uint32_t)(uintptr_t)&hzoom_exif_hdr_hook);
        int h2 = api->hook_patch_bl(MOD_ID_P_PH_HZOOM, HZOOM_EXIF2_BL_VA, (uint32_t)(uintptr_t)&hzoom_exif_val_hook);
        g_hzoom_pb3_in = (h1 && h2) ? 1u : 0u;
    }
}

/* ---- 8. Portrait Beauty / Skin Retouch CDU hook ---- */
typedef struct {
    uint32_t ch, y_addr, c_addr;
    uint32_t pad0[5];
    uint32_t w, h, y_stride, c_stride;
} PhotoCduParam;

static void beauty_process_yuv_skin(PhotoCduParam *p, uint8_t strength) {
    if (!p || !p->y_addr || !p->c_addr || p->w < 64u || p->h < 64u || p->w > 6400u || p->h > 4400u)
        return;
    uint32_t y_lo = p->y_addr & 0x7FFFFFFFu;
    uint32_t c_lo = p->c_addr & 0x7FFFFFFFu;
    int y_bank1 = (y_lo >= 0x40000000u && y_lo < 0x80000000u);
    int c_bank1 = (c_lo >= 0x40000000u && c_lo < 0x80000000u);
    if ((!y_bank1 && (y_lo < 0x06000000u || y_lo >= 0x40000000u)) ||
        (!c_bank1 && (c_lo < 0x06000000u || c_lo >= 0x40000000u)))
        return;

    /* MC801 Bank 1 MUST use uncached +0x80000000 alias (matching src/hook.c::plane_to_cpu_va) */
    uint32_t y_va = y_bank1 ? (y_lo + 0x80000000u) : y_lo;
    uint32_t c_va = c_bank1 ? (c_lo + 0x80000000u) : c_lo;
    uint8_t *Y = (uint8_t *)(uintptr_t)y_va;
    uint8_t *C = (uint8_t *)(uintptr_t)c_va;
    uint32_t ys = p->y_stride ? p->y_stride : p->w;
    uint32_t cs = p->c_stride ? p->c_stride : p->w;
    int32_t alpha = (strength == 1u) ? 72 : ((strength == 2u) ? 128 : 176);
    uint32_t blocks_done = 0u;

    /* Portrait-centered scan (fixes top-left bias!) & clean ONLY modified row band! */
    uint32_t y_min_t = p->h, y_max_t = 0u;
    uint32_t start_y = p->h / 6u, end_y = (p->h * 5u) / 6u;
    uint32_t start_x = p->w / 6u, end_x = (p->w * 5u) / 6u;
    for (uint32_t by = start_y; by + 32u < end_y && blocks_done < 64u; by += 32u) {
        for (uint32_t bx = start_x; bx + 32u < end_x && blocks_done < 64u; bx += 32u) {
            uint32_t c_off = ((by >> 1) * cs) + (bx & ~1u);
            uint8_t cb = C[c_off];
            uint8_t cr = C[c_off + 1u];
            if (cb >= 85u && cb <= 128u && cr >= 133u && cr <= 172u) {
                for (uint32_t y = by + 1u; y < by + 31u; ++y) {
                    uint8_t *row = Y + y * ys;
                    for (uint32_t x = bx + 1u; x < bx + 31u; ++x) {
                        int32_t c0 = row[x];
                        int32_t avg = (row[x - 1u] + row[x + 1u] + row[x - ys] + row[x + ys]) >> 2;
                        int32_t diff = avg - c0;
                        if (diff > -18 && diff < 18) {
                            row[x] = (uint8_t)(c0 + ((diff * alpha) >> 8));
                        }
                    }
                }
                if (by < y_min_t) y_min_t = by;
                if (by + 32u > y_max_t) y_max_t = by + 32u;
                blocks_done++;
            }
        }
    }
    if (blocks_done > 0u && y_max_t > y_min_t && g_ph_api) {
        if (!y_bank1) {
            g_ph_api->dcache_clean_inv(y_va + y_min_t * ys, (y_max_t - y_min_t) * ys);
        }
        g_photo_hits++;
    }
}

static uint32_t beauty_cdu_hook(uint32_t a0, PhotoCduParam *param, uint32_t a2, uint32_t a3) {
    if (g_beauty_mode > 0u && param) {
        beauty_process_yuv_skin(param, g_beauty_mode);
    }
    return ((uint32_t (*)(uint32_t, PhotoCduParam *, uint32_t, uint32_t))(uintptr_t)(BEAUTY_CDU_TGT | 1u))(
        a0, param, a2, a3);
}

static const struct { uint32_t va; uint16_t stk; uint16_t pat; } k_hhrs_iso_8[8] = {
    { 0x06453076u, 0x2C14u, 0x2C2Au },
    { 0x06453264u, 0x2C14u, 0x2C2Au },
    { 0x06453268u, 0x2414u, 0x242Au },
    { 0x0645334Eu, 0x2C14u, 0x2C2Au },
    { 0x06453352u, 0x2414u, 0x242Au },
    { 0x06457AA4u, 0x2C14u, 0x2C24u },
    { 0x06457AACu, 0x2414u, 0x2424u },
    { 0x0645ED10u, 0x2C14u, 0x2C24u },
};

static void pphoto_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_PH_6KBST);
    api->hook_rollback_module(MOD_ID_P_PH_BEAUTY);
    api->hook_rollback_module(MOD_ID_P_PH_HZOOM);
    api->hook_rollback_module(MOD_ID_P_PH_TLAE);
    api->hook_rollback_module(MOD_ID_P_PH_LVCND);
    api->hook_rollback_module(MOD_ID_P_PH_BURST);
    api->hook_rollback_module(MOD_ID_P_PH_EXP);
    api->hook_rollback_module(MOD_ID_P_PH_HHRS);
    /* Restore exact snapshot bits for Dual Native ISO (never blindly clear 0x0000F0F0!) */
    if (g_dualiso_touched) {
        (void)api->cas_eeprom_u32(DUALISO_EEP_VA, 0x0000F0F0u, g_dualiso_saved & 0x0000F0F0u);
        g_dualiso_touched = 0u;
    }
    g_hhrs_en         = 0u;
    g_burst_hplus_d2  = 0u;
    g_burst_es_mode   = 0u;
    g_burst_afc_mod   = 0u;
    g_burst_bracket   = 0u;
    g_burst_eshut_sfx = 0u;
    g_6k_boost_en     = 0u;
    g_burst_shots     = 0u;
    g_lvcnd_mode      = 0u;
    g_lvcnd_k         = 0u;
    g_tlae_en         = 0u;
    g_hzoom_q10       = 1024u;
    g_hzoom_pb3_in    = 0u;
    g_exif_a405_armed = 0u;
    g_exif_a405_dst   = 0u;
    g_beauty_mode     = 0u;
}

static int pphoto_apply(const S5CoreApi *api, const CcState *st) {
    g_ph_api = api;
    pphoto_rollback_all(api);

    uint32_t active_mask = 0u;

    /* 1. Handheld 96MP (0x501) */
    if (st->hhrs_mode) {
        g_hhrs_en = 1u;
        if (mod_read_u32(HHRS_IBIS_BL_VA) == mod_thumb_branch_u32(HHRS_IBIS_BL_VA, HHRS_IBIS_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HHRS, HHRS_IBIS_BL_VA, (uint32_t)(uintptr_t)&hhrs_ibis_hook);
        if (mod_read_u32(HHRS_MOT_GET_BL_VA) == mod_thumb_branch_u32(HHRS_MOT_GET_BL_VA, HHRS_MOT_GET_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HHRS, HHRS_MOT_GET_BL_VA, (uint32_t)(uintptr_t)&hhrs_mot_get_hook);
        if (mod_read_u32(HHRS_MOT_SET_BL_VA) == mod_thumb_branch_u32(HHRS_MOT_SET_BL_VA, HHRS_MOT_SET_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HHRS, HHRS_MOT_SET_BL_VA, (uint32_t)(uintptr_t)&hhrs_mot_set_hook);
        if (mod_read_u32(HHRS_FRAME_BL_VA) == mod_thumb_branch_u32(HHRS_FRAME_BL_VA, HHRS_FRAME_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HHRS, HHRS_FRAME_BL_VA, (uint32_t)(uintptr_t)&hhrs_frame_hook);
        if (mod_read_u32(HHRS_FUSE_BL_VA) == mod_thumb_branch_u32(HHRS_FUSE_BL_VA, HHRS_FUSE_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HHRS, HHRS_FUSE_BL_VA, (uint32_t)(uintptr_t)&hhrs_fuse_hook);
        active_mask |= (1u << 0);
    }

    /* 2. Extended High-Res Exposure (60s + ISO 204800) */
    if (st->hhrs_ext_exp) {
        if (mod_read_u32(HHRS_TV_LIMIT_A_VA) == 0xFFFFFD00u)
            api->hook_patch_u32(MOD_ID_P_PH_EXP, HHRS_TV_LIMIT_A_VA, 0xFFFFFA00u);
        if (mod_read_u32(HHRS_TV_LIMIT_B_VA) == 0xFFFFFD00u)
            api->hook_patch_u32(MOD_ID_P_PH_EXP, HHRS_TV_LIMIT_B_VA, 0xFFFFFA00u);
        for (uint32_t i = 0u; i < 8u; ++i) {
            if (mod_read_u16(k_hhrs_iso_8[i].va) == k_hhrs_iso_8[i].stk)
                api->hook_patch_u16(MOD_ID_P_PH_EXP, k_hhrs_iso_8[i].va, k_hhrs_iso_8[i].pat);
        }
        active_mask |= (1u << 1);
    }

    /* 3. Independent Burst Controls (Dial-II H+, E-Shutter Speedup, AF-C Speedup, Bracket Speedup, E-Shutter Sound) */
    g_burst_hplus_d2  = st->burst_hplus_dial2 ? 1u : 0u;
    g_burst_es_mode   = st->burst_es_mode % 3u;
    g_burst_afc_mod   = st->burst_afc_mode % 3u;
    g_burst_bracket   = st->burst_bracket_fast ? 1u : 0u;
    g_burst_eshut_sfx = st->burst_eshut_sound ? 1u : 0u;
    g_beep_muted      = st->beep_muted ? 1u : 0u;
    g_6k_boost_en     = st->burst_6k_boost ? 1u : 0u;
    g_burst_shots     = 0u;

    int any_burst = (g_burst_hplus_d2 || g_burst_es_mode || g_burst_afc_mod || g_burst_bracket || g_burst_eshut_sfx);
    if (any_burst) {
        if ((g_burst_hplus_d2 || g_burst_eshut_sfx) &&
            mod_read_u32(BURST_COMMIT_BL_VA) == mod_thumb_branch_u32(BURST_COMMIT_BL_VA, BURST_COMMIT_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_PH_BURST, BURST_COMMIT_BL_VA, (uint32_t)(uintptr_t)&burst_commit_eshut_hook);
            active_mask |= (1u << 11);
        }
        if (mod_read_u32(BURST_WAIT_BL_VA) == mod_thumb_branch_u32(BURST_WAIT_BL_VA, BURST_WAIT_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_PH_BURST, BURST_WAIT_BL_VA, (uint32_t)(uintptr_t)&burst_wait_vds_hook);
            active_mask |= (1u << 2);
        }
        if ((g_burst_hplus_d2 || g_burst_afc_mod > 0u) &&
            mod_read_u32(BURST_AFC_HOLD_BL_VA) == mod_thumb_branch_u32(BURST_AFC_HOLD_BL_VA, BURST_AFC_HOLD_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_PH_BURST, BURST_AFC_HOLD_BL_VA, (uint32_t)(uintptr_t)&burst_afc_hold_hook);
            active_mask |= (1u << 8);
        }
    }

    /* 3b. Independent 6K Photo / Pre-Burst 260M Short-GOP Boost (ROM bitrate & GOP table only — 100% crash-free!) */
    if (g_6k_boost_en) {
        if (mod_read_u32(PHOTO6K_43_BR_VA) == 200000000u) {
            api->hook_patch_u32(MOD_ID_P_PH_6KBST, PHOTO6K_43_BR_VA, 260000000u);
            api->hook_patch_u32(MOD_ID_P_PH_6KBST, PHOTO6K_43_BR_VA + 4u, 260000000u);
        }
        if (mod_read_u32(PHOTO6K_43_GOP_VA) == 15u)
            api->hook_patch_u32(MOD_ID_P_PH_6KBST, PHOTO6K_43_GOP_VA, 3u);
        if (mod_read_u32(PHOTO6K_32_BR_VA) == 200000000u) {
            api->hook_patch_u32(MOD_ID_P_PH_6KBST, PHOTO6K_32_BR_VA, 260000000u);
            api->hook_patch_u32(MOD_ID_P_PH_6KBST, PHOTO6K_32_BR_VA + 4u, 260000000u);
        }
        if (mod_read_u32(PHOTO6K_32_GOP_VA) == 15u)
            api->hook_patch_u32(MOD_ID_P_PH_6KBST, PHOTO6K_32_GOP_VA, 3u);
        if (mod_read_u32(PHOTO6K_169_BR_VA) == 200000000u) {
            api->hook_patch_u32(MOD_ID_P_PH_6KBST, PHOTO6K_169_BR_VA, 260000000u);
            api->hook_patch_u32(MOD_ID_P_PH_6KBST, PHOTO6K_169_BR_VA + 4u, 260000000u);
        }
        if (mod_read_u32(PHOTO6K_11_BR_VA) == 200000000u) {
            api->hook_patch_u32(MOD_ID_P_PH_6KBST, PHOTO6K_11_BR_VA, 260000000u);
            api->hook_patch_u32(MOD_ID_P_PH_6KBST, PHOTO6K_11_BR_VA + 4u, 260000000u);
        }
        active_mask |= (1u << 10);
    }

    /* 4. Live ND2..ND16 (14-bit Packed Bayer stochastic running mean) */
    if (st->livend_mode > 0u && st->livend_mode <= 4u) {
        g_lvcnd_mode = st->livend_mode;
        g_lvcnd_k = 0u;
        if (mod_read_u32(LVCND_LEAF_BL_VA) == mod_thumb_branch_u32(LVCND_LEAF_BL_VA, LVCND_LEAF_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_LVCND, LVCND_LEAF_BL_VA, (uint32_t)(uintptr_t)&lvcnd_leaf_hook);
        if (mod_read_u32(LVCND_DISP_BL_VA) == mod_thumb_branch_u32(LVCND_DISP_BL_VA, LVCND_DISP_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_LVCND, LVCND_DISP_BL_VA, (uint32_t)(uintptr_t)&lvcnd_dispatch_hook);
        if (mod_read_u32(LVCND_MODE_A_BL_VA) == mod_thumb_branch_u32(LVCND_MODE_A_BL_VA, LVCND_MODE_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_LVCND, LVCND_MODE_A_BL_VA, (uint32_t)(uintptr_t)&lvcnd_mode_hook);
        if (mod_read_u32(LVCND_MODE_B_BL_VA) == mod_thumb_branch_u32(LVCND_MODE_B_BL_VA, LVCND_MODE_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_LVCND, LVCND_MODE_B_BL_VA, (uint32_t)(uintptr_t)&lvcnd_mode_hook);
        active_mask |= (1u << 3);
    }

    /* 5. Time-Lapse AE 30s (uses stack-preserving naked trampoline tlae_solver_tramp!) */
    if (st->timelapse_ae) {
        g_tlae_en = 1u;
        if (mod_read_u32(TLAE_SOLVER_BL_VA) == mod_thumb_branch_u32(TLAE_SOLVER_BL_VA, TLAE_SOLVER_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_PH_TLAE, TLAE_SOLVER_BL_VA, (uint32_t)(uintptr_t)&tlae_solver_tramp);
            active_mask |= (1u << 4);
        }
    }

    /* 6. Manual Dual Native ISO (Snapshot + Atomic LDREX/STREX CAS) */
    if (st->dualiso_mode == 1u || st->dualiso_mode == 2u) {
        uint32_t prev = mod_read_u32(DUALISO_EEP_VA) & 0x0000F0F0u;
        uint32_t v = (uint32_t)st->dualiso_mode;
        uint32_t set_bits = (v << 4) | (v << 12);
        if (api->cas_eeprom_u32(DUALISO_EEP_VA, 0x0000F0F0u, set_bits)) {
            if (!g_dualiso_touched) {
                g_dualiso_saved = prev;
                g_dualiso_touched = 1u;
            }
            active_mask |= (1u << 5);
        }
    }

    /* 7. Stepless 1.00x-3.00x Hybrid/Crop Zoom (PR #85 v2.6: 8 pure BL hooks) */
    if (st->hzoom_step > 0u && st->hzoom_step <= 20u) {
        g_hzoom_q10 = 1024u + (uint32_t)st->hzoom_step * 102u;
        if (g_hzoom_q10 > 3072u) g_hzoom_q10 = 3072u;
        if (mod_read_u32(HZOOM_LV_BL_VA) == mod_thumb_branch_u32(HZOOM_LV_BL_VA, HZOOM_RATIO_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HZOOM, HZOOM_LV_BL_VA, (uint32_t)(uintptr_t)&hzoom_lv_ratio_hook);
        if (mod_read_u32(HZOOM_BOX2_BL_VA) == mod_thumb_branch_u32(HZOOM_BOX2_BL_VA, HZOOM_RATIO_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HZOOM, HZOOM_BOX2_BL_VA, (uint32_t)(uintptr_t)&hzoom_box2_ratio_hook);
        if (mod_read_u32(HZOOM_SHARED_BL_VA) == mod_thumb_branch_u32(HZOOM_SHARED_BL_VA, HZOOM_RATIO_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HZOOM, HZOOM_SHARED_BL_VA, (uint32_t)(uintptr_t)&hzoom_lv_ratio_hook);
        if (mod_read_u32(HZOOM_AF_BL_VA) == mod_thumb_branch_u32(HZOOM_AF_BL_VA, HZOOM_RATIO_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HZOOM, HZOOM_AF_BL_VA, (uint32_t)(uintptr_t)&hzoom_lv_ratio_hook);
        if (mod_read_u32(HZOOM_JPEG_S_BL_VA) == mod_thumb_branch_u32(HZOOM_JPEG_S_BL_VA, HZOOM_JPEG_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HZOOM, HZOOM_JPEG_S_BL_VA, (uint32_t)(uintptr_t)&hzoom_jpeg_desc_hook);
        if (mod_read_u32(HZOOM_JPEG_A_BL_VA) == mod_thumb_branch_u32(HZOOM_JPEG_A_BL_VA, HZOOM_JPEG_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HZOOM, HZOOM_JPEG_A_BL_VA, (uint32_t)(uintptr_t)&hzoom_jpeg_desc_hook);
        hzoom_try_install_pb3(api);
        active_mask |= (1u << 6);
    }

    /* 8. Optional Portrait Beauty / Skin Retouch */
    if (st->beauty_mode > 0u && st->beauty_mode <= 3u) {
        g_beauty_mode = st->beauty_mode;
        if (mod_read_u32(BEAUTY_CDU_A_BL_VA) == mod_thumb_branch_u32(BEAUTY_CDU_A_BL_VA, BEAUTY_CDU_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_BEAUTY, BEAUTY_CDU_A_BL_VA, (uint32_t)(uintptr_t)&beauty_cdu_hook);
        if (mod_read_u32(BEAUTY_CDU_B_BL_VA) == mod_thumb_branch_u32(BEAUTY_CDU_B_BL_VA, BEAUTY_CDU_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_BEAUTY, BEAUTY_CDU_B_BL_VA, (uint32_t)(uintptr_t)&beauty_cdu_hook);
        active_mask |= (1u << 7);
    }

    api->report_status(S5_PID_PHOTO, active_mask ? S5_PSTAT_ACTIVE : S5_PSTAT_IDLE_OFF, 0u,
                       g_photo_hits, active_mask, g_burst_shots, g_sfx_fired_cnt);
    return 1;
}

__attribute__((section(".text.entry")))
int s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) {
    if (!api || api->abi_version != S5_MOD_ABI_VERSION) return 0;
    const CcState *st = (const CcState *)arg;
    switch (cmd) {
        case S5_PCMD_INIT:
            g_ph_api = api;
            api->report_status(S5_PID_PHOTO, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return st ? pphoto_apply(api, st) : 0;
        case S5_PCMD_TICK:
            if (g_hzoom_q10 > 1024u && !g_hzoom_pb3_in) hzoom_try_install_pb3(api);
            return 1;
        case S5_PCMD_UNLOAD:
            pphoto_rollback_all(api);
            api->report_status(S5_PID_PHOTO, S5_PSTAT_IDLE_OFF, 0u, g_photo_hits, 0u, 0u, 0u);
            return 1;
        default:
            return 1;
    }
}
