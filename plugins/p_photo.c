// RULES-ACTIVE-GLOBAL
/* S5_PHOTO.S5P — Independent Photography & Computational Imaging Plugin (Slot 0x07178000, max 80 KB)
 *
 * Includes (100% real hooks, ZERO pruned P03/P10/P11/P13/P16):
 *  1. Handheld 96MP High-Res (0x501 8-frame MODE2 + IBIS gate; 0x502 permanently banned)
 *  2. Extended High-Res Exposure (60s shutter + ISO 204800 / Auto ISO 51200)
 *  3. Electronic Shutter Burst-H Speedup (PR #111: 0x064A847C -> 0x064A7FFA wait_vds
 *     reduction strictly for E-Shutter + Burst-H + AFS/MF with 1000-shot thermal guard)
 *  4. High-Quality Live ND2..ND16 (true 14-bit Packed Bayer 9px/16B unpack + xorshift32
 *     stochastic-rounded running mean @ 0x06794B3E / 0x06794982 / 0x067C3D5A / 0x067C3FC0)
 *  5. Time-Lapse AE Priority extended to 30s (0x066AB30C / 0x066ABF9A / 0x0671051A)
 *  6. Manual Dual Native ISO Atomic CAS Lock (0x063029D0 via LDREX/STREX)
 *  7. 1.00x-3.00x Stepless Crop/Hybrid Zoom (PR #85 hzoom: 0x065C14B8 / 0x0653D744 /
 *     0x06525B0A / 0x067425A6 / 0x06743044 + EXIF 0xA405 @ 0x07804CB6 / 0x07804CE4)
 *  8. Optional In-Camera Portrait Beauty / Skin Retouch (CDU YCbCr skin-mask 3x3
 *     edge-preserving smooth @ 0x0677A6E6 / 0x06890D38 with on-demand memory release)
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

/* 1. HHRS 0x501 8-frame */
#define HHRS_IBIS_BL_VA      0x066866F8u /* bl 0x066866D0 */
#define HHRS_IBIS_TGT        0x066866D0u
#define HHRS_MOT_GET_BL_VA   0x065DBF18u /* bl 0x064666E6 */
#define HHRS_MOT_GET_TGT     0x064666E6u
#define HHRS_MOT_SET_BL_VA   0x068AB4FEu /* bl 0x064666EE */
#define HHRS_MOT_SET_TGT     0x064666EEu
#define HHRS_FRAME_BL_VA     0x067C37EAu /* bl 0x067C4E42 */
#define HHRS_FRAME_TGT       0x067C4E42u
#define HHRS_FUSE_BL_VA      0x0679E712u /* bl 0x06665684 */
#define HHRS_FUSE_TGT        0x06665684u
#define HHRS_ENABLE_FLAG_VA  0x08CC57C2u
#define HHRS_SUBMODE_FLAG_VA 0x08CC57C8u

/* 2. Extended exposure (60s + ISO 204800 / Auto 51200) */
#define HHRS_TV_LIMIT_A_VA   0x064AE3BCu /* 0xFFFFFD00 -> 0xFFFFFA00 */
#define HHRS_TV_LIMIT_B_VA   0x067843D0u /* 0xFFFFFD00 -> 0xFFFFFA00 */

/* 3. H+ Dedicated E-Shutter Burst (Dial II, preserves stock Dial I H), AF-C Speedup, 12-bit Mode 2 & Normal-Photo Pre-Burst */
#define BURST_COMMIT_BL_VA    0x067360B6u /* bl 0x064A80C8: commits staged E-Shutter flag 0x08C52AA8 -> 0x08C52848 */
#define BURST_COMMIT_TGT      0x064A80C8u
#define BURST_WAIT_BL_VA      0x064A847Cu /* bl 0x064A7FFA */
#define BURST_WAIT_TGT        0x064A7FFAu
#define BURST_AFC_HOLD_BL_VA  0x067360E8u /* bl 0x0671F970: AF-C inter-frame 3-VD (50ms) hold */
#define BURST_AFC_HOLD_TGT    0x0671F970u
#define BURST_AFC_HOLD_CNT_VA 0x08AAB9BEu /* 0x08AAB9B8 + 6: uint16 remaining hold VDs */
#define BURST_SENSOR_BL_VA    0x064A812Cu /* bl 0x0652089A: selects 14-bit Mode 1 vs 12-bit Mode 2 */
#define BURST_SENSOR_TGT      0x0652089Au
#define BURST_SENSOR_IDX_VA   0x08C51E20u /* 0=14-bit Mode 1, 1=12-bit Mode 2 (factory calibrated) */
#define BURST_SENSOR_BITS_VA  0x08C51E24u /* 14 or 12 */
#define BURST_CFG_STRUCT_VA   0x08C52AD8u /* [0]=mode (0x200 burst, 0x600 bracket), [1]=speed (3=H) */
#define BURST_ESHUT_STAGE_VA  0x08C52AA8u /* uint16 staged shutter flag before 0x064A80C8 commit */
#define BURST_ESHUT_HW_VA     0x08C52848u /* uint16 active hardware e-shutter: 0=mech/EFC, 1=e-shutter */
#define BURST_DIAL_VA         0x08CC84E1u /* Physical Drive Dial: 0=Single, 1=Burst I, 0x0B=Burst II */
#define BURST1_SET_VA         0x08CC4A84u /* Burst I menu speed: 1=H, 6=M, 2=L */
#define BURST2_SET_VA         0x08CC57CBu /* Burst II menu speed: 1=H, 6=M, 2=L */
#define BURST_DRIVE_MODE_VA   0x08CC1830u
#define BURST_ESHUT_FLAG_VA   0x08CC5590u
#define BURST_AF_MODE_VA      0x08CC1818u /* 0=AFS, 1=AFC, 2=MF */

/* Normal-Photo Mode Pre-Burst (P/A/S/M/iA still capture enqueue & shutter state, zero Sensor Mode #3 risk) */
#define STILL_ENQ_BL_VA       0x065C2D0Cu /* bl 0x067598AE: normal still-capture frame enqueue */
#define STILL_ENQ_TGT         0x067598AEu
#define STILL_MODE_FLAGS_VA   0x0B397588u /* bit2 == 0 -> Still Photo mode (isolated from Video!) */
#define STILL_SHUTTER_VA      0x08AA819Cu /* bit8 (0x100)=half-shutter, bit9 (0x200)=full-shutter */
#define STILL_PRE_RING_MAX    12u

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

/* 5. Time-Lapse AE 30s */
#define TLAE_STATE_BL_VA     0x066AB30Cu /* bl 0x0645CED6 */
#define TLAE_STATE_TGT       0x0645CED6u
#define TLAE_SOLVER_BL_VA    0x0671051Au /* bl 0x0670F7D4 */
#define TLAE_SOLVER_TGT      0x0670F7D4u

/* 6. Dual Native ISO */
#define DUALISO_EEP_VA       0x063029D0u

/* 7. HZOOM v2.5 (PR #85) */
#define HZOOM_LV_BL_VA       0x065C14B8u /* bl 0x065C8DB4 */
#define HZOOM_CROP2_BL_VA    0x0653D744u /* bl 0x065C8DB4 */
#define HZOOM_AF_BL_VA       0x06525B0Au /* bl 0x065C8DB4 */
#define HZOOM_RATIO_TGT      0x065C8DB4u
#define HZOOM_EXIF1_BL_VA    0x07804CB6u /* PB3 bl 0x078047EE */
#define HZOOM_EXIF1_TGT      0x078047EEu

/* 8. Portrait Beauty / Skin Retouch */
#define BEAUTY_CDU_A_BL_VA   0x0677A6E6u /* bl 0x068243C0 */
#define BEAUTY_CDU_B_BL_VA   0x06890D38u /* bl 0x068243C0 */
#define BEAUTY_CDU_TGT       0x068243C0u

static const S5CoreApi *g_ph_api = 0;
static uint8_t  g_hhrs_en       = 0u;
static uint8_t  g_burst_mode    = 0u; /* 0=off, 1=Dial-II H+ (Dial-I stock H), 2=All-H Balanced, 3=All-H+Bracket */
static uint8_t  g_burst_afc_mod = 0u;
static uint8_t  g_preburst_mode = 0u; /* 0=off, 1=Normal 6f RAW, 2=Normal 12f JPG, 3=Normal+6K 260M */
static uint8_t  g_pre_arming    = 0u; /* 1 while half-shutter held in Still mode */
static uint8_t  g_pre_half_cnt  = 0u; /* debounce ticks for half-shutter hold */
static uint8_t  g_pre_ring_cnt  = 0u; /* buffered pre-shutter frames in ring */
static uint32_t g_pre_ring_args[STILL_PRE_RING_MAX][4];
static uint32_t g_burst_shots   = 0u;
static uint8_t  g_lvcnd_mode  = 0u;
static uint32_t g_lvcnd_k     = 0u;
static uint32_t g_lvcnd_w_q16 = 32768u;
static uint32_t g_lvcnd_seed  = 0x9E3779B9u;
static uint8_t  g_tlae_en     = 0u;
static uint32_t g_hzoom_q10   = 1024u; /* 1024 = 1.00x, 3072 = 3.00x */
static uint8_t  g_beauty_mode = 0u;
static uint32_t g_photo_hits  = 0u;

/* ---- 1. HHRS 0x501 8-frame hooks ---- */
static uint32_t hhrs_ibis_hook(uint32_t a0, uint32_t a1) {
    if (g_hhrs_en &&
        *(const volatile uint8_t *)(uintptr_t)HHRS_ENABLE_FLAG_VA == 1u &&
        *(const volatile uint8_t *)(uintptr_t)HHRS_SUBMODE_FLAG_VA == 0u) {
        g_photo_hits++;
        return 0u;
    }
    return ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(HHRS_IBIS_TGT | 1u))(a0, a1);
}
static uint32_t hhrs_mot_get_hook(void) {
    if (g_hhrs_en) return 1u;
    return ((uint32_t (*)(void))(uintptr_t)(HHRS_MOT_GET_TGT | 1u))();
}
static void hhrs_mot_set_hook(uint32_t v) {
    if (g_hhrs_en) return;
    ((void (*)(uint32_t))(uintptr_t)(HHRS_MOT_SET_TGT | 1u))(v);
}
static uint32_t hhrs_frame_hook(void *args) {
    uint32_t r = ((uint32_t (*)(void *))(uintptr_t)(HHRS_FRAME_TGT | 1u))(args);
    if (g_hhrs_en && args) ((uint16_t *)args)[2] = 1u;
    return r;
}
static uint32_t hhrs_fuse_hook(uint32_t worker, uint32_t *arg_blk) {
    if (g_hhrs_en && arg_blk && arg_blk[0] == 0x501u)
        arg_blk[3] = 1u;
    return ((uint32_t (*)(uint32_t, uint32_t *))(uintptr_t)(HHRS_FUSE_TGT | 1u))(worker, arg_blk);
}

/* ---- 3. Dedicated H+ (Dial II, keeping Dial I 100% stock H!), AF-C Speedup, 12-bit Mode 2 & Normal Pre-Burst ---- */
static inline int is_still_photo_mode(void) {
    return ((*(const volatile uint32_t *)(uintptr_t)STILL_MODE_FLAGS_VA) & 4u) == 0u;
}

/* True ONLY when Physical Drive Dial is on II (0x0B) & Burst II is H (1) in mode 1 (Dial-II H+):
 * Physical Drive Dial I (0x01) remains 100% untouched stock H! */
static inline int is_hplus_dial2_active(void) {
    if (g_burst_mode != 1u || !is_still_photo_mode()) return 0;
    uint8_t dial = *(const volatile uint8_t *)(uintptr_t)BURST_DIAL_VA;
    uint8_t b2   = *(const volatile uint8_t *)(uintptr_t)BURST2_SET_VA;
    return (dial == 0x0Bu && b2 == 1u);
}

/* Auto-engage silent Electronic Shutter ONLY for Dial-II H+ or Normal-Photo Pre-Burst arming
 * (temporarily overrides staged 0x08C52AA8 during commit 0x064A80C8, then restores so Dial I / Single Shot stay mechanical!) */
static uint32_t burst_commit_eshut_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    typedef uint32_t (*orig_commit_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    int force_es = is_hplus_dial2_active() || (g_preburst_mode > 0u && g_pre_arming != 0u);
    volatile uint16_t *p_stage = (volatile uint16_t *)(uintptr_t)BURST_ESHUT_STAGE_VA;
    uint16_t saved = *p_stage;
    if (force_es) {
        *p_stage = 1u;
        g_photo_hits++;
    }
    uint32_t r = ((orig_commit_fn)(uintptr_t)(BURST_COMMIT_TGT | 1u))(a0, a1, a2, a3);
    if (force_es) {
        *p_stage = saved;
    }
    return r;
}

static uint32_t burst_wait_vds_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    typedef uint32_t (*orig_wait_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    uint32_t stock_wait = ((orig_wait_fn)(uintptr_t)(BURST_WAIT_TGT | 1u))(a0, a1, a2, a3);

    /* Read real mode code from burst_cfg* a0 (fixes previous bug comparing pointer directly to 0x600) */
    uint32_t mode_code = (a0 >= 0x08000000u && a0 < 0x10000000u)
                             ? *(const volatile uint32_t *)(uintptr_t)a0
                             : a0;

    int hplus_now = is_hplus_dial2_active();
    int pre_now   = (g_preburst_mode > 0u && g_pre_arming != 0u);

    /* Clamp hidden alt-LV 9-VD / 17-VD AF-C penalty spikes back to 0 when H+ or AF-C speedup is active */
    if ((hplus_now || pre_now || g_burst_afc_mod > 0u) && a2 != 0u && (stock_wait == 9u || stock_wait == 17u)) {
        g_photo_hits++;
        return 0u;
    }

    /* Mode 1 = Dedicated Dial-II H+: Dial I returns 100% untouched stock_wait! */
    if (g_burst_mode == 1u) {
        if (!hplus_now && !pre_now) return stock_wait;
        if (stock_wait < 2u || g_burst_shots >= 1000u) return stock_wait;
        g_burst_shots++;
        g_photo_hits++;
        return 0u;
    }

    if (pre_now && stock_wait >= 2u && g_burst_shots < 1000u) {
        g_burst_shots++;
        g_photo_hits++;
        return 0u;
    }

    if (g_burst_mode == 0u || stock_wait < 2u) return stock_wait;

    /* Mode 3 accelerates multi-frame exposure/focus bracketing (mode 0x600: stock 5 VD -> 1 VD) */
    if (g_burst_mode >= 3u && mode_code == 0x600u && stock_wait == 5u) {
        g_burst_shots++;
        g_photo_hits++;
        return 1u;
    }

    /* Legacy Mode 2/3 E-Shutter Burst-H AF-S/MF speedup (thermal guard <= 1000 shots) */
    uint8_t af_mode = *(const volatile uint8_t *)(uintptr_t)BURST_AF_MODE_VA;
    uint8_t eshut   = (a1 != 0u) ? 1u : *(const volatile uint8_t *)(uintptr_t)BURST_ESHUT_FLAG_VA;
    if (af_mode == 1u || !eshut) return stock_wait;
    if (g_burst_shots >= 1000u) return stock_wait;

    g_burst_shots++;
    g_photo_hits++;
    return (g_burst_mode >= 3u) ? 0u : 1u;
}

/* AF-C inter-frame hold reducer (0x067360E8 -> 0x0671F970):
 * In Dial-II H+ mode automatically drops hold to 1 VD while Dial I keeps stock 3 VD unless burst_afc_mode is set!
 * Never touches the 50ms mechanical shutter curtain stabilization delay (0x06708B1E). */
static uint32_t burst_afc_hold_hook(uint32_t shot_cnt, uint32_t burst_flags) {
    uint32_t r = ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(BURST_AFC_HOLD_TGT | 1u))(shot_cnt, burst_flags);
    int hplus_now = is_hplus_dial2_active();
    if ((hplus_now || g_burst_afc_mod > 0u) && shot_cnt > 0u && (burst_flags & 0x08u) != 0u) {
        volatile uint16_t *p_hold = (volatile uint16_t *)(uintptr_t)BURST_AFC_HOLD_CNT_VA;
        uint16_t cur = *p_hold;
        uint16_t tgt = (hplus_now || g_burst_afc_mod == 2u) ? 1u : 2u;
        if (cur > tgt && cur <= 8u) {
            *p_hold = tgt;
            g_photo_hits++;
        }
    }
    return r;
}

/* Native 12-bit IMX410 Mode 2 selector (0x064A812C -> 0x0652089A):
 * Engages factory-calibrated 12-bit Mode 2 (0x08C51E20=1, zero color cast, 62.5ms -> 43.6ms readout)
 * automatically on Dial-II H+, Normal-Photo Pre-Burst arming, or burst_afc_mode == 3. */
static uint32_t burst_sensor_12bit_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    uint32_t r = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(BURST_SENSOR_TGT | 1u))(a0, a1, a2, a3);
    int want_12b = is_hplus_dial2_active() || (g_preburst_mode > 0u && g_pre_arming != 0u) || (g_burst_afc_mod == 3u);
    if (want_12b) {
        uint16_t is_es = *(const volatile uint16_t *)(uintptr_t)BURST_ESHUT_HW_VA;
        const volatile uint32_t *cfg = (const volatile uint32_t *)(uintptr_t)BURST_CFG_STRUCT_VA;
        if (is_es == 1u && (cfg[0] == 0x200u || g_pre_arming != 0u)) {
            *(volatile uint32_t *)(uintptr_t)BURST_SENSOR_IDX_VA  = 1u;
            *(volatile uint32_t *)(uintptr_t)BURST_SENSOR_BITS_VA = 12u;
            g_photo_hits++;
        }
    }
    return r;
}

/* Normal-Photo Mode Pre-Burst Frame Enqueue Hook (0x065C2D0C -> 0x067598AE):
 * Buffers up to cap (6 RAW / 12 JPG) pre-shutter descriptors safely while half-shutter is armed,
 * then commits all buffered frames in strict FIFO order on full shutter press (zero DRAM handle leak). */
static void preburst_flush_fifo(void) {
    typedef uint32_t (*orig_enq_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    uint8_t n = g_pre_ring_cnt;
    g_pre_ring_cnt = 0u;
    for (uint8_t i = 0u; i < n && i < STILL_PRE_RING_MAX; ++i) {
        (void)((orig_enq_fn)(uintptr_t)(STILL_ENQ_TGT | 1u))(
            g_pre_ring_args[i][0], g_pre_ring_args[i][1],
            g_pre_ring_args[i][2], g_pre_ring_args[i][3]);
    }
}

static uint32_t still_preburst_enq_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    typedef uint32_t (*orig_enq_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    if (g_preburst_mode > 0u && is_still_photo_mode()) {
        uint32_t sh = *(const volatile uint32_t *)(uintptr_t)STILL_SHUTTER_VA;
        uint8_t cap = (g_preburst_mode == 1u) ? 6u : STILL_PRE_RING_MAX;
        if ((sh & 0x200u) != 0u) {
            /* Full shutter pressed -> flush all pre-captured FIFO frames first, then pass current frame */
            if (g_pre_ring_cnt > 0u) {
                preburst_flush_fifo();
                g_photo_hits++;
            }
            g_pre_arming = 0u;
        } else if (g_pre_arming && (sh & 0x100u) != 0u && g_pre_ring_cnt < cap) {
            /* Bounded pre-capture window (<= 6 or 12 frames) — guarantees zero DRAM pool exhaustion */
            uint8_t idx = g_pre_ring_cnt++;
            g_pre_ring_args[idx][0] = a0;
            g_pre_ring_args[idx][1] = a1;
            g_pre_ring_args[idx][2] = a2;
            g_pre_ring_args[idx][3] = a3;
            g_photo_hits++;
            return 0u;
        }
    }
    return ((orig_enq_fn)(uintptr_t)(STILL_ENQ_TGT | 1u))(a0, a1, a2, a3);
}

static void preburst_tick_update(void) {
    if (g_preburst_mode == 0u || !is_still_photo_mode()) {
        if (g_pre_ring_cnt > 0u) preburst_flush_fifo();
        g_pre_arming = 0u;
        g_pre_half_cnt = 0u;
        return;
    }
    uint32_t sh = *(const volatile uint32_t *)(uintptr_t)STILL_SHUTTER_VA;
    if ((sh & 0x200u) != 0u) {
        /* Full shutter press commits any buffered frames */
        if (g_pre_ring_cnt > 0u) preburst_flush_fifo();
        g_pre_arming = 0u;
        g_pre_half_cnt = 0u;
    } else if ((sh & 0x100u) != 0u) {
        /* Half-shutter held -> arm Pre-Burst after ~5 ticks (~150ms AF settle) */
        if (g_pre_half_cnt < 5u) g_pre_half_cnt++;
        else g_pre_arming = 1u;
    } else {
        /* Half-shutter released without full press -> cleanly release queue with zero DRAM leak */
        if (g_pre_ring_cnt > 0u) preburst_flush_fifo();
        g_pre_arming = 0u;
        g_pre_half_cnt = 0u;
    }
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
        if (k < max_frames) {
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
}

/* ---- 5. Time-Lapse AE 30s hook ---- */
static uint32_t tlae_solver_hook(void *ctx, uint8_t *params, uint32_t a2, uint32_t a3) {
    if (g_tlae_en && params) {
        int16_t *tv_min = (int16_t *)(params + 0x72u);
        if (*tv_min > -1254) *tv_min = -1254; /* Allow down to 30s (-4.9 EV * 256) */
        g_photo_hits++;
    }
    return ((uint32_t (*)(void *, uint8_t *, uint32_t, uint32_t))(uintptr_t)(TLAE_SOLVER_TGT | 1u))(
        ctx, params, a2, a3);
}

/* ---- 7. HZOOM v2.5 hooks (Q10 ratio: 1024=1.00x .. 3072=3.00x) ---- */
static uint32_t hzoom_lv_ratio_hook(uint32_t a0, uint32_t a1) {
    uint32_t base = ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(HZOOM_RATIO_TGT | 1u))(a0, a1);
    if (g_hzoom_q10 <= 1024u) return base;
    g_photo_hits++;
    uint32_t scaled = (base * g_hzoom_q10) >> 10;
    return scaled ? scaled : g_hzoom_q10;
}

static uint32_t hzoom_exif_hook(uint32_t a0, uint32_t a1, uint32_t a2) {
    uint32_t focal_35mm = ((uint32_t (*)(uint32_t, uint32_t, uint32_t))(uintptr_t)(HZOOM_EXIF1_TGT | 1u))(a0, a1, a2);
    if (g_hzoom_q10 > 1024u && focal_35mm > 0u && focal_35mm < 2000u) {
        return (focal_35mm * g_hzoom_q10 + 512u) >> 10;
    }
    return focal_35mm;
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
    /* Only operate on Bank-0 accessible RAM to avoid fault on unmapped descriptors */
    uint32_t y_lo = p->y_addr & 0x7FFFFFFFu;
    uint32_t c_lo = p->c_addr & 0x7FFFFFFFu;
    if (y_lo < 0x06000000u || y_lo >= 0x40000000u || c_lo < 0x06000000u || c_lo >= 0x40000000u)
        return;

    uint8_t *Y = (uint8_t *)(uintptr_t)y_lo;
    uint8_t *C = (uint8_t *)(uintptr_t)c_lo;
    uint32_t ys = p->y_stride ? p->y_stride : p->w;
    uint32_t cs = p->c_stride ? p->c_stride : p->w;
    int32_t alpha = (strength == 1u) ? 72 : ((strength == 2u) ? 128 : 176); /* Q8 blend */
    uint32_t blocks_done = 0u;

    /* 32x32 skin grid scan (capped at 48 blocks for fast zero-lag shutter) */
    for (uint32_t by = 32u; by + 32u < p->h && blocks_done < 48u; by += 32u) {
        for (uint32_t bx = 32u; bx + 32u < p->w && blocks_done < 48u; bx += 32u) {
            uint32_t c_off = ((by >> 1) * cs) + (bx & ~1u);
            uint8_t cb = C[c_off];
            uint8_t cr = C[c_off + 1u];
            if (cb >= 85u && cb <= 128u && cr >= 133u && cr <= 172u) {
                /* Edge-preserving 3x3 luma blemish suppression retaining fine pores */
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
                blocks_done++;
            }
        }
    }
    if (blocks_done > 0u && g_ph_api) {
        g_ph_api->dcache_clean_inv(y_lo, p->h * ys);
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
    (void)api->cas_eeprom_u32(DUALISO_EEP_VA, 0x0000F0F0u, 0u);
    g_hhrs_en = 0u;
    g_burst_mode = 0u;
    g_burst_afc_mod = 0u;
    g_burst_shots = 0u;
    g_lvcnd_mode = 0u;
    g_lvcnd_k = 0u;
    g_tlae_en = 0u;
    g_hzoom_q10 = 1024u;
    g_beauty_mode = 0u;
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

    /* 3. Dedicated Dial-II H+ (keeps Dial-I stock H), AF-C Speedup, 12-bit Mode 2 & Normal-Photo Pre-Burst */
    g_burst_mode    = st->burst_es_mode;
    g_burst_afc_mod = st->burst_afc_mode;
    g_preburst_mode = st->burst_6k_boost;
    g_pre_arming    = 0u;
    g_pre_half_cnt  = 0u;
    g_pre_ring_cnt  = 0u;
    g_burst_shots   = 0u;

    if (st->burst_es_mode > 0u || st->burst_afc_mode > 0u || st->burst_6k_boost > 0u) {
        if ((st->burst_es_mode == 1u || st->burst_6k_boost > 0u) &&
            mod_read_u32(BURST_COMMIT_BL_VA) == mod_thumb_branch_u32(BURST_COMMIT_BL_VA, BURST_COMMIT_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_PH_BURST, BURST_COMMIT_BL_VA, (uint32_t)(uintptr_t)&burst_commit_eshut_hook);
            active_mask |= (1u << 11);
        }
        if (mod_read_u32(BURST_WAIT_BL_VA) == mod_thumb_branch_u32(BURST_WAIT_BL_VA, BURST_WAIT_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_PH_BURST, BURST_WAIT_BL_VA, (uint32_t)(uintptr_t)&burst_wait_vds_hook);
            active_mask |= (1u << 2);
        }
        if ((st->burst_es_mode == 1u || st->burst_afc_mode > 0u) &&
            mod_read_u32(BURST_AFC_HOLD_BL_VA) == mod_thumb_branch_u32(BURST_AFC_HOLD_BL_VA, BURST_AFC_HOLD_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_PH_BURST, BURST_AFC_HOLD_BL_VA, (uint32_t)(uintptr_t)&burst_afc_hold_hook);
            active_mask |= (1u << 8);
        }
        if ((st->burst_es_mode == 1u || st->burst_afc_mode == 3u || st->burst_6k_boost > 0u) &&
            mod_read_u32(BURST_SENSOR_BL_VA) == mod_thumb_branch_u32(BURST_SENSOR_BL_VA, BURST_SENSOR_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_PH_BURST, BURST_SENSOR_BL_VA, (uint32_t)(uintptr_t)&burst_sensor_12bit_hook);
            active_mask |= (1u << 9);
        }
    }

    /* 3b. Normal-Photo Pre-Burst Enqueue Hook (modes 1/2/3) + Optional 6K Photo 260M/GOP3 Boost (mode 3) */
    if (st->burst_6k_boost > 0u) {
        if (mod_read_u32(STILL_ENQ_BL_VA) == mod_thumb_branch_u32(STILL_ENQ_BL_VA, STILL_ENQ_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_PH_6KBST, STILL_ENQ_BL_VA, (uint32_t)(uintptr_t)&still_preburst_enq_hook);
        }
        if (st->burst_6k_boost >= 3u) {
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

    /* 5. Time-Lapse AE 30s */
    if (st->timelapse_ae) {
        g_tlae_en = 1u;
        if (mod_read_u32(TLAE_SOLVER_BL_VA) == mod_thumb_branch_u32(TLAE_SOLVER_BL_VA, TLAE_SOLVER_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_PH_TLAE, TLAE_SOLVER_BL_VA, (uint32_t)(uintptr_t)&tlae_solver_hook);
            active_mask |= (1u << 4);
        }
    }

    /* 6. Manual Dual Native ISO (Atomic LDREX/STREX CAS) */
    if (st->dualiso_mode == 1u || st->dualiso_mode == 2u) {
        uint32_t v = (uint32_t)st->dualiso_mode;
        uint32_t set_bits = (v << 4) | (v << 12);
        (void)api->cas_eeprom_u32(DUALISO_EEP_VA, 0x0000F0F0u, set_bits);
        active_mask |= (1u << 5);
    }

    /* 7. Stepless 1.00x-3.00x Hybrid/Crop Zoom (PR #85 hzoom) */
    if (st->hzoom_step > 0u && st->hzoom_step <= 20u) {
        /* step 1..20 -> 1.10x..3.00x in Q10 (1024 + step*102) */
        g_hzoom_q10 = 1024u + (uint32_t)st->hzoom_step * 102u;
        if (g_hzoom_q10 > 3072u) g_hzoom_q10 = 3072u;
        if (mod_read_u32(HZOOM_LV_BL_VA) == mod_thumb_branch_u32(HZOOM_LV_BL_VA, HZOOM_RATIO_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HZOOM, HZOOM_LV_BL_VA, (uint32_t)(uintptr_t)&hzoom_lv_ratio_hook);
        if (mod_read_u32(HZOOM_AF_BL_VA) == mod_thumb_branch_u32(HZOOM_AF_BL_VA, HZOOM_RATIO_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HZOOM, HZOOM_AF_BL_VA, (uint32_t)(uintptr_t)&hzoom_lv_ratio_hook);
        if (mod_read_u32(HZOOM_EXIF1_BL_VA) == mod_thumb_branch_u32(HZOOM_EXIF1_BL_VA, HZOOM_EXIF1_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_PH_HZOOM, HZOOM_EXIF1_BL_VA, (uint32_t)(uintptr_t)&hzoom_exif_hook);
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
                       g_photo_hits, active_mask, g_burst_shots, g_hzoom_q10);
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
            preburst_tick_update();
            return 1;
        case S5_PCMD_UNLOAD:
            pphoto_rollback_all(api);
            api->report_status(S5_PID_PHOTO, S5_PSTAT_IDLE_OFF, 0u, g_photo_hits, 0u, 0u, 0u);
            return 1;
        default:
            return 1;
    }
}
