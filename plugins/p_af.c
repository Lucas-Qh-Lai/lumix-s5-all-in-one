// RULES-ACTIVE-GLOBAL
/* S5_AF.S5P — Deep Video AF-C Engine (9-Hook State-2/3/4 Control Loop) + Multi-Profile CDNN Model Loader
 * Slot: 0x07168000 (max 64 KB), Zero FPU/VFP
 *
 * Verified V2.90 Thumb-2 Hook Sites (ALL strictly outside mod_addr_is_redline):
 *  1. 0x0661148E (BL 0x066267B8): State-2 Wobble clamp — reads 8-frame hardware vote bitmaps
 *     (0x08B30E5A/B/C), bypasses on half-shutter/AF-ON (0x090C6094 != 0), preserves full amp SNR
 *     while damping shift on static 0101 limit-cycles + alternating-pulse monotonic damping +
 *     3-vote zero-latency unidirectional release.
 *  2. 0x0660257E & 0x0660276A (BL 0x06601DFE): State-2 -> State-3 fast transition — promotes
 *     sustained unidirectional voting (4..6 frames) from slow creep (4/5) to immediate seek (8/9)
 *     with 280ms refractory guard against S2<->S3 oscillation.
 *  3. 0x065FEF2E (BL 0x06623774): State-3 60Hz peak observer — tracks 49-zone HF/(HF+LF) sharpness
 *     ratio (0x08B26450) and revives mid-sweep hardware DFD (clears 0x08A9495D, max 2x/sweep).
 *  4. 0x066115DE (BL 0x0661139A): State-3 LENS_CMD 0x1D motor drive — unlocks locked +4/+5 speed
 *     plateau at long defocus distance + applies kinematic braking near peak to eliminate overshoot.
 *  5. 0x06606A18 (BL 0x065FE2C0) + 0x065FE542/57E/5BC (BL 0x065FDFF8): State-4 lock stability —
 *     LED-flicker-immune HF/(HF+LF) sharpness ratio + asymmetric Fast-In / Patient-Out CDNN
 *     subject wake reading live XM4 box (0x090C663C..4D).
 *  6. 0x067E077A / 0x067E07A6 (BL 0x068099B6): Hot-swappable 6-slot CEVA-XM4 CDNN v3 model packs
 *     from SD card (Standard / Small-Eye-Bird / Vehicle-Aviation / Pet-Wildlife).
 */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/s5_shared_state.h"

#define MOD_ID_P_AF_CTRL    21u
#define MOD_ID_P_AF_CDNN    22u

/* Verified V2.90 AF-C State-2 / State-3 / State-4 BL call sites */
#define AF_S2_WOBBLE_BL     0x0661148Eu
#define AF_S2_WOBBLE_TGT    0x066267B8u
#define AF_S2_DECA_BL       0x0660257Eu
#define AF_S2_DECB_BL       0x0660276Au
#define AF_S2_DEC_TGT       0x06601DFEu
#define AF_S3_PEAK_BL       0x065FEF2Eu
#define AF_S3_PEAK_TGT      0x06623774u
#define AF_S3_MOTOR_BL      0x066115DEu
#define AF_S3_MOTOR_TGT     0x0661139Au
#define AF_S4_MULTI_BL      0x065FE542u
#define AF_S4_SNG_BL        0x065FE57Eu
#define AF_S4_TRK_BL        0x065FE5BCu
#define AF_S4_EXIT_TGT      0x065FDFF8u
#define AF_S4_SCHED_BL      0x06606A18u
#define AF_S4_SCHED_TGT     0x065FE2C0u

/* Verified V2.90 AF / DFD / Lens / CDNN live RAM addresses */
#define AF_STATE_MAIN_VA    0x08A94940u /* u8: 0=IDLE, 2=WOBBLE, 3=SEARCH, 4=LOCK */
#define AF_DFD_ONCE_FLAG_VA 0x08A9495Du /* u8: State-3 DFD query done flag */
#define AF_FAR_LIM_VA       0x08B25CCCu /* s32 far limit */
#define AF_NEAR_LIM_VA      0x08B25CD0u /* s32 near limit */
#define AF_DFD_TGT1_VA      0x08B26210u /* s32 DFD target pos */
#define AF_TIMER_1KHZ_VA    0x08B26380u /* u32 1kHz monotonic AF timer */
#define AF_ZONES49_BASE_VA  0x08B26450u /* 49 slots * 0x248 B (+0x22 HF, +0xB6 LF) */
#define AF_ZONE_STRIDE      0x0248u
#define AF_WOBBLE_AMP_VA    0x08B30E10u /* s16 amp */
#define AF_WOBBLE_SHIFT_VA  0x08B30E14u /* s16 shift */
#define AF_VOTE_FWD_VA      0x08B30E5Au /* u8 8-frame forward vote bitmap */
#define AF_VOTE_BWD_VA      0x08B30E5Bu /* u8 8-frame backward vote bitmap */
#define AF_VOTE_HOLD_VA     0x08B30E5Cu /* u8 8-frame hold vote bitmap */
#define AF_HALF_SHUTTER_VA  0x090C6094u /* u32 !=0 during half-press/AF-ON */
#define AF_MOTOR_TGT_VA     0x090C60C0u /* s32 LENS_CMD 0x1D target pos */
#define AF_MOTOR_SPD_VA     0x090C60CCu /* u32 LENS_CMD 0x1D speed */
#define AF_MOTOR_ENC_VA     0x090C6134u /* s32 live focus encoder pos */
#define AF_CDNN_BOX_VA      0x090C663Cu /* u16 x1,y1,x2,y2 + valid flag */
#define AF_VID_SPD_MENU_VA  0x090C941Fu /* u8 0..10 (-5..+5) */

/* CDNN SD model streaming hooks */
#define AF_CDNN_MULTI_BL    0x067E077Au
#define AF_CDNN_SNG_BL      0x067E07A6u
#define AF_CDNN_LOAD_TGT    0x068099B6u
#define AF_CDNN_MAGIC       0x4E4E4443u /* "CDNN" */
#define AF_CDNN_MAX_BYTES   0x00400000u /* 4 MiB */

static const S5CoreApi *g_af_api = 0;
static uint8_t  g_af_mode        = 0u; /* 0=stock, 1=Video Anti-Pulse, 2=Snap Fast, 3=Balanced */
static uint8_t  g_af_damp_lvl    = 0u; /* 0=gentle, 1=standard, 2=strong */
static uint8_t  g_af_cdnn_prof   = 0u; /* 0=stock, 1=SD generic, 2=Small-Eye-Bird, 3=Vehicle, 4=Pet-Wildlife */

/* State-2 Wobble tracking */
static int8_t   g_prev_dir       = 0;
static uint8_t  g_rev_streak     = 0u;
static uint8_t  g_uni_streak     = 0u;
static uint32_t g_last_s3_ts     = 0u;

/* State-3 Peak & DFD revival tracking */
static uint32_t g_s3_start_ts    = 0u;
static int32_t  g_s3_start_enc   = 0;
static uint32_t g_s3_peak_sharp  = 0u;
static uint8_t  g_s3_dfd_revives = 0u;
static uint8_t  g_s3_past_peak   = 0u;

/* State-4 Asymmetric Fast-In / Patient-Out CDNN subject tracking */
static uint8_t  g_s4_had_subj    = 0u;
static uint8_t  g_s4_new_streak  = 0u;
static uint16_t g_s4_last_cx     = 0u;
static uint16_t g_s4_last_cy     = 0u;
static uint32_t g_s4_lost_ts     = 0u;
static uint8_t  g_s4_force_wake  = 0u;

/* Live counters */
static uint32_t g_af_hits        = 0u;
static uint32_t g_af_damped_cnt  = 0u;
static uint32_t g_af_s3_promotes = 0u;
static uint32_t g_af_dfd_rev_cnt = 0u;
static uint32_t g_af_cdnn_loaded = 0u;

static inline uint32_t af_abs32(int32_t v) { return (v < 0) ? (uint32_t)(-v) : (uint32_t)v; }

/* Compute lighting/flicker-invariant optical sharpness ratio HF/(HF+LF) in Q10 (0..1024)
 * from central 3x3 AF zones (indices 16..18, 23..25, 30..32 of the 7x7 49-zone grid). */
static uint32_t af_read_center_sharpness_q10(void) {
    static const uint8_t k_cz[9] = { 16u, 17u, 18u, 23u, 24u, 25u, 30u, 31u, 32u };
    uint32_t hf_sum = 0u, lf_sum = 0u;
    for (uint32_t i = 0u; i < 9u; ++i) {
        uint32_t base = AF_ZONES49_BASE_VA + (uint32_t)k_cz[i] * AF_ZONE_STRIDE;
        uint32_t hf = *(const volatile uint16_t *)(uintptr_t)(base + 0x22u);
        uint32_t lf = *(const volatile uint16_t *)(uintptr_t)(base + 0xB6u);
        hf_sum += hf;
        lf_sum += lf;
    }
    uint32_t tot = hf_sum + lf_sum;
    return tot ? ((hf_sum << 10) / tot) : 0u;
}

/* ---- Hook 1: State-2 Wobble Clamp (0x0661148E BL 0x066267B8) ---- */
static void af_s2_wobble_hook(void) {
    ((void (*)(void))(uintptr_t)(AF_S2_WOBBLE_TGT | 1u))();
    if (g_af_mode == 0u) return;

    /* Half-press shutter / AF-ON -> 100% stock passthrough for instant stills/pre-AF */
    if (*(const volatile uint32_t *)(uintptr_t)AF_HALF_SHUTTER_VA != 0u)
        return;

    volatile int16_t *p_amp   = (volatile int16_t *)(uintptr_t)AF_WOBBLE_AMP_VA;
    volatile int16_t *p_shift = (volatile int16_t *)(uintptr_t)AF_WOBBLE_SHIFT_VA;
    int32_t shift = (int32_t)(*p_shift);
    int32_t amp   = (int32_t)(*p_amp);
    g_af_hits++;

    uint8_t v_fwd  = *(const volatile uint8_t *)(uintptr_t)AF_VOTE_FWD_VA;
    uint8_t v_bwd  = *(const volatile uint8_t *)(uintptr_t)AF_VOTE_BWD_VA;
    uint8_t v_hold = *(const volatile uint8_t *)(uintptr_t)AF_VOTE_HOLD_VA;
    int static_limit_cycle = (((v_fwd & 0x0Fu) != 0u) && ((v_bwd & 0x0Fu) != 0u)) || ((v_hold & 0x07u) == 0x07u);

    int8_t dir = (shift > 0) ? 1 : (shift < 0) ? -1 : 0;
    if (dir == 0) {
        g_uni_streak = 0u;
        return;
    }

    if (dir == g_prev_dir) {
        if (g_uni_streak < 255u) g_uni_streak++;
        /* 3 consecutive unidirectional votes -> zero-latency full release! */
        if (g_uni_streak >= 3u) g_rev_streak = 0u;
    } else if (g_prev_dir != 0) {
        g_uni_streak = 0u;
        if (g_rev_streak < 8u) g_rev_streak++;
    }
    g_prev_dir = dir;

    if (g_af_mode == 1u || g_af_mode == 3u) {
        /* Video Anti-Pulse / Balanced:
         *  - Keep raw amp full in pure static limit-cycle so DFD directional SNR stays crisp;
         *  - Apply monotonic damping to shift on alternating reversals (or static limit-cycle). */
        if (g_rev_streak > 0u || static_limit_cycle) {
            static const uint16_t k_damp_q8[3][4] = {
                { 224u, 192u, 160u, 128u }, /* Gentle */
                { 192u, 144u, 108u,  84u }, /* Standard */
                { 160u, 112u,  80u,  56u }, /* Strong */
            };
            uint8_t lvl = (g_af_mode == 3u && g_af_damp_lvl > 0u) ? (uint8_t)(g_af_damp_lvl - 1u) : g_af_damp_lvl;
            if (lvl > 2u) lvl = 2u;
            uint8_t sidx = (g_rev_streak > 0u) ? ((g_rev_streak > 4u) ? 3u : (uint8_t)(g_rev_streak - 1u)) : 0u;
            int32_t damped = (shift * (int32_t)k_damp_q8[lvl][sidx]) >> 8;
            *p_shift = (int16_t)damped;
            /* Preserve amp when static_limit_cycle is driven by hardware vote bitmaps;
             * only softly bound amp if amp itself oscillates heavily without votes */
            if (!static_limit_cycle && g_rev_streak >= 2u && amp != 0) {
                *p_amp = (int16_t)((amp * 224) >> 8);
            }
            g_af_damped_cnt++;
        }
    } else if (g_af_mode == 2u) {
        /* Snap Fast: boost clean unidirectional travel */
        if (g_uni_streak >= 2u && !static_limit_cycle) {
            int32_t boosted = (shift * 320) >> 8;
            if (boosted > 32000) boosted = 32000;
            if (boosted < -32000) boosted = -32000;
            *p_shift = (int16_t)boosted;
        }
    }
}

/* ---- Hook 2: State-2 -> State-3 Fast Transition (0x0660257E / 0x0660276A BL 0x06601DFE) ---- */
static uint32_t af_s2_decide_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t res = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_S2_DEC_TGT | 1u))(r0, r1, r2, r3);
    if (g_af_mode == 0u || *(const volatile uint32_t *)(uintptr_t)AF_HALF_SHUTTER_VA != 0u)
        return res;

    /* Promote slow crawl (4=fwd crawl, 5=bwd crawl) to immediate State-3 seek (8/9)
     * when hardware vote bitmap shows 5 consecutive pure unidirectional frames + 280ms refractory */
    if (res == 4u || res == 5u) {
        uint8_t v_fwd = *(const volatile uint8_t *)(uintptr_t)AF_VOTE_FWD_VA;
        uint8_t v_bwd = *(const volatile uint8_t *)(uintptr_t)AF_VOTE_BWD_VA;
        uint32_t now  = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;
        uint8_t req_mask = (g_af_mode == 2u) ? 0x0Fu : 0x1Fu; /* 4 frames in Snap Fast, 5 frames in Video/Balanced */
        if ((uint32_t)(now - g_last_s3_ts) >= 280u) {
            if (res == 4u && (v_fwd & req_mask) == req_mask && (v_bwd & req_mask) == 0u) {
                g_last_s3_ts = now;
                g_s3_start_ts = now;
                g_s3_start_enc = *(const volatile int32_t *)(uintptr_t)AF_MOTOR_ENC_VA;
                g_s3_peak_sharp = 0u;
                g_s3_dfd_revives = 0u;
                g_s3_past_peak = 0u;
                g_af_s3_promotes++;
                return 8u;
            }
            if (res == 5u && (v_bwd & req_mask) == req_mask && (v_fwd & req_mask) == 0u) {
                g_last_s3_ts = now;
                g_s3_start_ts = now;
                g_s3_start_enc = *(const volatile int32_t *)(uintptr_t)AF_MOTOR_ENC_VA;
                g_s3_peak_sharp = 0u;
                g_s3_dfd_revives = 0u;
                g_s3_past_peak = 0u;
                g_af_s3_promotes++;
                return 9u;
            }
        }
    }
    return res;
}

/* ---- Hook 3: State-3 60Hz Peak Observer & Mid-Sweep DFD Revival (0x065FEF2E BL 0x06623774) ---- */
static uint32_t af_s3_peak_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t res = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_S3_PEAK_TGT | 1u))(r0, r1, r2, r3);
    if (g_af_mode == 0u || *(const volatile uint32_t *)(uintptr_t)AF_HALF_SHUTTER_VA != 0u)
        return res;

    uint32_t sharp = af_read_center_sharpness_q10();
    if (sharp > g_s3_peak_sharp) {
        g_s3_peak_sharp = sharp;
        g_s3_past_peak = 0u;
    } else if (g_s3_peak_sharp > 128u && sharp + 24u < g_s3_peak_sharp) {
        g_s3_past_peak = 1u;
    }

    /* Mid-sweep hardware DFD revival: clear single-shot DFD gate (0x08A9495D) up to 2x per sweep
     * after >= 220ms or >= 12.5% travel so native DFD + lens PSF re-solves moving targets */
    volatile uint8_t *dfd_done = (volatile uint8_t *)(uintptr_t)AF_DFD_ONCE_FLAG_VA;
    if (*dfd_done != 0u && g_s3_dfd_revives < 2u) {
        uint32_t now = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;
        int32_t enc  = *(const volatile int32_t *)(uintptr_t)AF_MOTOR_ENC_VA;
        int32_t span = *(const volatile int32_t *)(uintptr_t)AF_NEAR_LIM_VA - *(const volatile int32_t *)(uintptr_t)AF_FAR_LIM_VA;
        uint32_t dist = af_abs32(enc - g_s3_start_enc);
        uint32_t min_travel = (span > 64) ? ((uint32_t)span >> 3) : 64u;
        if ((uint32_t)(now - g_s3_start_ts) >= 220u || dist >= min_travel) {
            *dfd_done = 0u;
            g_s3_start_ts = now;
            g_s3_start_enc = enc;
            g_s3_dfd_revives++;
            g_af_dfd_rev_cnt++;
        }
    }
    return res;
}

/* ---- Hook 4: State-3 Motor Velocity Plateau Unlock & Kinematic Anti-Overshoot Braking ---- */
static uint32_t af_s3_motor_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    if (g_af_mode != 0u && *(const volatile uint32_t *)(uintptr_t)AF_HALF_SHUTTER_VA == 0u) {
        volatile uint32_t *p_spd = (volatile uint32_t *)(uintptr_t)AF_MOTOR_SPD_VA;
        int32_t tgt = *(const volatile int32_t *)(uintptr_t)AF_MOTOR_TGT_VA;
        int32_t enc = *(const volatile int32_t *)(uintptr_t)AF_MOTOR_ENC_VA;
        uint32_t rem = af_abs32(tgt - enc);
        uint32_t spd = *p_spd;
        uint8_t menu_spd = *(const volatile uint8_t *)(uintptr_t)AF_VID_SPD_MENU_VA; /* 0..10 (-5..+5) */

        if (spd > 0u) {
            if (g_s3_past_peak || rem < 48u) {
                /* Kinematic deceleration brake near peak to eliminate overshoot hunt */
                uint32_t braked = (spd * 154u) >> 8; /* 60% */
                *p_spd = braked ? braked : 1u;
            } else if (menu_spd >= 9u && rem > 240u && (g_af_mode == 2u || g_af_mode == 3u)) {
                /* Unlock Panasonic stock +4/+5 speed plateau (2200 cap) at long defocus travel */
                uint32_t scale = (menu_spd == 10u) ? 346u : 302u; /* +35% at +5, +18% at +4 */
                uint32_t boosted = (spd * scale) >> 8;
                if (boosted > 3400u) boosted = 3400u;
                *p_spd = boosted;
            }
        }
    }
    return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_S3_MOTOR_TGT | 1u))(r0, r1, r2, r3);
}

/* ---- Hook 5: State-4 Asymmetric Fast-In / Patient-Out CDNN Lock Controller ---- */
static uint32_t af_s4_sched_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    if (g_af_mode != 0u && *(const volatile uint32_t *)(uintptr_t)AF_HALF_SHUTTER_VA == 0u) {
        const volatile uint16_t *box = (const volatile uint16_t *)(uintptr_t)AF_CDNN_BOX_VA;
        uint16_t x1 = box[0], y1 = box[1], x2 = box[2], y2 = box[3];
        uint8_t valid = *(const volatile uint8_t *)(uintptr_t)(AF_CDNN_BOX_VA + 8u);
        uint32_t now  = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;
        g_s4_force_wake = 0u;

        if (valid && x2 > x1 && y2 > y1) {
            uint16_t cx = (uint16_t)((x1 + x2) >> 1);
            uint16_t cy = (uint16_t)((y1 + y2) >> 1);
            if (!g_s4_had_subj) {
                /* Fast-In: brand-new subject enters background -> 3-frame wake (50ms) */
                if (++g_s4_new_streak >= 3u) {
                    g_s4_force_wake = 1u;
                    g_s4_had_subj = 1u;
                    g_s4_new_streak = 0u;
                }
            } else {
                uint32_t dx = af_abs32((int32_t)cx - (int32_t)g_s4_last_cx);
                uint32_t dy = af_abs32((int32_t)cy - (int32_t)g_s4_last_cy);
                if (dx + dy >= 64u) {
                    if (++g_s4_new_streak >= 3u) {
                        g_s4_force_wake = 1u;
                        g_s4_new_streak = 0u;
                    }
                } else {
                    g_s4_new_streak = 0u;
                }
            }
            g_s4_last_cx = cx;
            g_s4_last_cy = cy;
            g_s4_lost_ts = now;
        } else {
            g_s4_new_streak = 0u;
            /* Patient-Out: keep lock sticky for 1000ms during blinks/head turns */
            if (g_s4_had_subj && (uint32_t)(now - g_s4_lost_ts) > 1000u) {
                g_s4_had_subj = 0u;
            }
        }
    }
    return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_S4_SCHED_TGT | 1u))(r0, r1, r2, r3);
}

static uint32_t af_s4_exit_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t res = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_S4_EXIT_TGT | 1u))(r0, r1, r2, r3);
    if (g_af_mode != 0u && *(const volatile uint32_t *)(uintptr_t)AF_HALF_SHUTTER_VA == 0u) {
        if (g_s4_force_wake) {
            g_s4_force_wake = 0u;
            return 1u; /* Break lock immediately for newly arrived/moved subject */
        }
        /* In Video Anti-Pulse mode, suppress spurious flicker exits while optical sharpness stays high */
        if (res != 0u && g_af_mode == 1u && g_s4_had_subj && af_read_center_sharpness_q10() >= 380u) {
            return 0u;
        }
    }
    return res;
}

/* ---- Hook 6: Multi-Profile SD-Card CDNN Model Loader ---- */
static uint32_t af_cdnn_load_hook(uint32_t nand_addr, uint8_t *dst, uint32_t max_len) {
    if (g_af_cdnn_prof > 0u && g_af_api && dst && max_len >= 64u) {
        static const char *const k_multi_paths[4] = {
            "A:\\S5_AF_MULTI.BIN",
            "A:\\S5_AF\\SMALL_EYE.BIN",
            "A:\\S5_AF\\VEHICLE.BIN",
            "A:\\S5_AF\\WILDLIFE.BIN",
        };
        uint32_t cap = (max_len > AF_CDNN_MAX_BYTES) ? AF_CDNN_MAX_BYTES : max_len;
        uint32_t got = 0u;
        const char *path = (nand_addr == 0x44200000u)
                               ? "A:\\S5_AF_SNG.BIN"
                               : k_multi_paths[(g_af_cdnn_prof - 1u) & 3u];
        if (g_af_api->fs_read_file(path, dst, cap, &got) && got >= 64u) {
            uint32_t magic = *(const volatile uint32_t *)(const void *)dst;
            uint32_t scratch_req = *(const volatile uint32_t *)(const void *)(dst + 12u);
            uint16_t ncls = *(const volatile uint16_t *)(const void *)(dst + 16u);
            uint16_t exp_cls = (nand_addr == 0x44200000u) ? 2u : 6u;
            if (magic == AF_CDNN_MAGIC && scratch_req <= 0x01D08000u && ncls == exp_cls) {
                g_af_api->dcache_clean_inv((uint32_t)(uintptr_t)dst, got);
                g_af_cdnn_loaded++;
                return 0u;
            }
        }
    }
    return ((uint32_t (*)(uint32_t, uint8_t *, uint32_t))(uintptr_t)(AF_CDNN_LOAD_TGT | 1u))(nand_addr, dst, max_len);
}

static void paf_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_AF_CDNN);
    api->hook_rollback_module(MOD_ID_P_AF_CTRL);
    g_af_mode       = 0u;
    g_af_damp_lvl   = 0u;
    g_af_cdnn_prof  = 0u;
    g_prev_dir      = 0;
    g_rev_streak    = 0u;
    g_uni_streak    = 0u;
    g_s4_had_subj   = 0u;
    g_s4_force_wake = 0u;
}

static void paf_try_hook_bl(const S5CoreApi *api, uint8_t mod_id, uint32_t site, uint32_t orig_tgt, uint32_t hook_fn) {
    uint32_t stk = mod_thumb_branch_u32(site, orig_tgt, 1);
    if (mod_read_u32(site) == stk) {
        api->hook_patch_bl(mod_id, site, hook_fn);
    }
}

static int paf_apply(const S5CoreApi *api, const CcState *st) {
    g_af_api = api;
    paf_rollback_all(api);

    g_af_mode      = st->af_enhance_mode;
    g_af_damp_lvl  = st->af_damping_lvl;
    g_af_cdnn_prof = st->af_cdnn_sd_en;

    uint32_t active_mask = 0u;
    if (g_af_mode > 0u) {
        paf_try_hook_bl(api, MOD_ID_P_AF_CTRL, AF_S2_WOBBLE_BL, AF_S2_WOBBLE_TGT, (uint32_t)(uintptr_t)&af_s2_wobble_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_CTRL, AF_S2_DECA_BL,   AF_S2_DEC_TGT,    (uint32_t)(uintptr_t)&af_s2_decide_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_CTRL, AF_S2_DECB_BL,   AF_S2_DEC_TGT,    (uint32_t)(uintptr_t)&af_s2_decide_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_CTRL, AF_S3_PEAK_BL,   AF_S3_PEAK_TGT,   (uint32_t)(uintptr_t)&af_s3_peak_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_CTRL, AF_S3_MOTOR_BL,  AF_S3_MOTOR_TGT,  (uint32_t)(uintptr_t)&af_s3_motor_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_CTRL, AF_S4_MULTI_BL,  AF_S4_EXIT_TGT,   (uint32_t)(uintptr_t)&af_s4_exit_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_CTRL, AF_S4_SNG_BL,    AF_S4_EXIT_TGT,   (uint32_t)(uintptr_t)&af_s4_exit_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_CTRL, AF_S4_TRK_BL,    AF_S4_EXIT_TGT,   (uint32_t)(uintptr_t)&af_s4_exit_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_CTRL, AF_S4_SCHED_BL,  AF_S4_SCHED_TGT,  (uint32_t)(uintptr_t)&af_s4_sched_hook);
        active_mask |= (1u << 0);
    }

    if (g_af_cdnn_prof > 0u) {
        paf_try_hook_bl(api, MOD_ID_P_AF_CDNN, AF_CDNN_MULTI_BL, AF_CDNN_LOAD_TGT, (uint32_t)(uintptr_t)&af_cdnn_load_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_CDNN, AF_CDNN_SNG_BL,   AF_CDNN_LOAD_TGT, (uint32_t)(uintptr_t)&af_cdnn_load_hook);
        active_mask |= (1u << 1);
    }

    api->report_status(S5_PID_AF, active_mask ? S5_PSTAT_ACTIVE : S5_PSTAT_IDLE_OFF, 0u,
                       g_af_hits + g_af_s3_promotes + g_af_dfd_rev_cnt,
                       active_mask, g_af_damped_cnt, g_af_cdnn_loaded);
    return 1;
}

__attribute__((section(".text.entry")))
int s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) {
    if (!api || api->abi_version != S5_MOD_ABI_VERSION) return 0;
    switch (cmd) {
        case S5_PCMD_INIT:
            g_af_api = api;
            api->report_status(S5_PID_AF, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return arg ? paf_apply(api, (const CcState *)arg) : 0;
        case S5_PCMD_UNLOAD:
            paf_rollback_all(api);
            api->report_status(S5_PID_AF, S5_PSTAT_IDLE_OFF, 0u, g_af_hits, 0u, g_af_damped_cnt, g_af_cdnn_loaded);
            return 1;
        case S5_PCMD_TICK:
            return 1;
        default:
            return 1;
    }
}
