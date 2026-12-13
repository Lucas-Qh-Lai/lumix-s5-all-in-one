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
#define MOD_ID_P_AF_AFS     23u
#define MOD_ID_P_AF_SUBJ    24u

/* Verified V2.90 AF-C State-2 / State-3 / State-4 & AF-S Precision BL call sites (ALL outside redline) */
#define AF_S2_WOBBLE_BL     0x0661148Eu
#define AF_S2_WOBBLE_TGT    0x066267B8u
#define AF_S2_HIST_BL       0x06602560u /* bl 0x06602306: 4-frame history ring + velocity feedforward */
#define AF_S2_HIST_TGT      0x06602306u
#define AF_S2_DECA_BL       0x0660257Eu
#define AF_S2_DECB_BL       0x0660276Au
#define AF_S2_DEC_TGT       0x06601DFEu
#define AF_S3_PEAK_BL       0x065FEF2Eu
#define AF_S3_PEAK_TGT      0x06623774u
#define AF_AFS_CONF_BL      0x065FF0BAu /* bl 0x065FC4C4: AF-S peak confirmation / anti-false-lock */
#define AF_AFS_CONF_TGT     0x065FC4C4u
#define AF_S3_MOTOR_BL      0x066115DEu /* bl 0x0661139A: LENS_CMD 0x1D absolute jump */
#define AF_AFS_STEP_BL      0x0661154Cu /* bl 0x0661139A: LENS_CMD 0x1F fine relative micro-step */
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
#define AF_MOTOR_RELSTEP_VA 0x090C60C6u /* s16 LENS_CMD 0x1F relative micro-step (+0x396) */
#define AF_MOTOR_SPD_VA     0x090C60CCu /* u32 LENS_CMD 0x1D speed */
#define AF_MOTOR_ENC_VA     0x090C6134u /* s32 live focus encoder pos */
#define AF_CDNN_BOX_VA      0x090C663Cu /* u32 x1,y1,x2,y2 (+0x00..+0x0F) + u8 valid (+0x10) */
#define AF_VID_SPD_MENU_VA  0x090C941Fu /* u8 0..10 (-5..+5) */

/* CDNN SD model streaming + ARM 6-bit Subject Category Router hooks (ALL > 0x064759BE) */
#define AF_CDNN_MULTI_BL    0x067E077Au
#define AF_CDNN_SNG_BL      0x067E07A6u
#define AF_CDNN_LOAD_TGT    0x068099B6u
#define AF_CDNN_MAGIC       0x4E4E4443u /* "CDNN" */
#define AF_CDNN_MAX_BYTES   0x00400000u /* 4 MiB */

#define AF_DSP_OUT_BL       0x067F3720u /* bl 0x06768D60: 40x16B DSP dets -> ARM router */
#define AF_DSP_OUT_TGT      0x06768D60u
#define AF_DSP_SUBMIT_BL    0x067F380Cu /* bl 0x0673CB54: live YUV frame submit -> CEVA-XM4 DSP */
#define AF_DSP_SUBMIT_TGT   0x0673CB54u
#define AF_HW_FACE_BL       0x06702BA0u /* bl 0x06702382: clears HW face/eye 0x090C714C when humans masked */
#define AF_HW_FACE_TGT      0x06702382u
#define AF_HW_FACE_CLR_FN   0x06703234u /* memset(0x090C714C, 0, 0x124) */
#define AF_ANM_EN_TGT       0x06703208u /* unified animal(slots 3..6) enable predicate */
#define AF_AREA_MODE_VA     0x090C9454u /* u8: 8=Face/Eye/Body/Animal, 6=Track, 17=1Area+/Zone+ */
#define AF_SUBJ_ENUM_VA     0x090C9651u /* u8: 0=off, 1=person, 2=person+animal */

typedef struct {
    uint32_t frame_id;       /* +0x00 */
    uint32_t tag;            /* +0x04 */
    uint16_t out_w;          /* +0x08 */
    uint16_t out_h;          /* +0x0A */
    uint32_t fmt_flags;      /* +0x0C */
    uint32_t y_addr;         /* +0x10: live Y-plane DRAM address */
    uint32_t y_stride;       /* +0x14: Y-plane line stride in bytes */
    uint32_t uv_addr;        /* +0x18: UV-plane DRAM address */
    uint32_t uv_stride;      /* +0x1C */
    uint32_t img_w;          /* +0x20: Y-plane pixel width */
    uint32_t img_h;          /* +0x24: Y-plane pixel height */
    uint32_t meta[3];        /* +0x28..+0x33 */
} AfDspSubmitReq;

typedef struct {
    uint8_t  class_id;       /* 0=empty, 1..6=CDNN slot */
    uint8_t  pad0;
    uint16_t x1, y1, x2, y2;
    uint16_t pad1;
    uint32_t score_f32;      /* IEEE-754 float32 (zero-VFP: clear to 0u when masked) */
} AfDspDet16;

typedef struct {
    uint32_t    seq, ts;
    uint16_t    img_w, img_h;
    AfDspDet16 *dets;        /* 40 entries: 4 groups * 10 slots */
} AfDspOutHdr;

static const uint32_t k_anm_en_sites[7] = {
    0x06702478u, 0x06702BDCu, 0x06701824u, 0x06701840u,
    0x06701860u, 0x066F9CA2u, 0x06703188u,
};

/* 11-Mode Subject Category Table:
 *   0=Stock, 1=All(ALL_SUBJECTS), 2=Person Only(0x03), 3=Animal/Pet(WILDLIFE 0x3C),
 *   4=Bird Only(WILDLIFE 0x30), 5=All Vehicles(VEHICLE 0x3C), 6=Car/Bus(0x04),
 *   7=Moto/Bike(0x08), 8=Airplane(0x10), 9=Train(0x20), 10=Small-Eye(SMALL_EYE 0x3F) */
static const uint8_t k_subj_slot_mask[11] = {
    0x3Fu, 0x3Fu, 0x03u, 0x3Cu, 0x30u, 0x3Cu, 0x04u, 0x08u, 0x10u, 0x20u, 0x3Fu
};
/* Pack index: 0=stock NAND, 1=ALL_SUBJECTS, 2=SMALL_EYE, 3=VEHICLE, 4=WILDLIFE */
static const uint8_t k_subj_pack_idx[11] = {
    0u, 1u, 0u, 4u, 4u, 3u, 3u, 3u, 3u, 3u, 2u
};

static const S5CoreApi *g_af_api = 0;
static uint8_t  g_af_mode        = 0u; /* 0=stock, 1=Video Anti-Pulse, 2=Snap Fast, 3=Balanced */
static uint8_t  g_af_damp_lvl    = 0u; /* 0=gentle, 1=standard, 2=strong */
static uint8_t  g_af_cdnn_prof   = 0u; /* 0..10: 11-mode subject category + model selector */
static uint8_t  g_af_slot_mask   = 0x3Fu;
static uint8_t  g_af_afs_mode    = 0u; /* 0=stock, 1=AF-S Fast, 2=AF-S Precision, 3=Fast+Precision */
static uint8_t  g_af_touch_track = 0u; /* 0=auto(AI mode), 1=always AI box+touch select, 2=+Tap-to-Track arbitrary */

/* Multi-subject touchscreen lock & arbitrary Tap-to-Track visual tracker state (100% Zero-VFP) */
static uint32_t    g_last_tap_seq   = 0u;
static uint16_t    g_live_img_w     = 384u;
static uint16_t    g_live_img_h     = 256u;
static S5AfLiveBox g_ai_snap[S5_AF_MAX_BOXES];
static uint8_t     g_ai_snap_cnt    = 0u;

/* User-tapped AI subject selection lock */
static uint8_t  g_sel_active     = 0u;
static uint8_t  g_sel_cls        = 0u;
static uint16_t g_sel_cx         = 0u;
static uint16_t g_sel_cy         = 0u;
static uint16_t g_sel_w          = 0u;
static uint16_t g_sel_h          = 0u;
static uint32_t g_sel_last_ts    = 0u;

/* Arbitrary non-AI Tap-to-Track (Auto Subject-Extent + 8x8 Zero-Mean Luma/Gradient Multi-Scale Tracker) */
static uint8_t  g_trk_pending    = 0u;
static uint16_t g_trk_tap_x      = 0u;
static uint16_t g_trk_tap_y      = 0u;
static uint8_t  g_trk_active     = 0u;
static uint8_t  g_trk_conf       = 0u;
static uint8_t  g_trk_coast      = 0u;
static uint8_t  g_trk_frame_idx  = 0u;
static int32_t  g_trk_cx         = 0;
static int32_t  g_trk_cy         = 0;
static int32_t  g_trk_bw         = 48;
static int32_t  g_trk_bh         = 48;
static int32_t  g_trk_init_bw    = 48;
static int32_t  g_trk_init_bh    = 48;
static int32_t  g_trk_vx         = 0;
static int32_t  g_trk_vy         = 0;
static int16_t  g_trk_tpl_y[64];
static int16_t  g_trk_tpl_g[64];

/* AF-C 4-frame encoder velocity feedforward ring */
static int32_t  g_enc_hist[4]    = { 0, 0, 0, 0 };
static uint8_t  g_enc_hist_cnt   = 0u;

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

/* ---- Hook 4: State-3 & AF-S Motor Velocity Plateau Unlock + Kinematic Anti-Overshoot Braking ---- */
static uint32_t af_s3_motor_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t half_sh = *(const volatile uint32_t *)(uintptr_t)AF_HALF_SHUTTER_VA;
    if ((g_af_mode != 0u && half_sh == 0u) || (g_af_afs_mode != 0u && half_sh != 0u)) {
        volatile uint32_t *p_spd = (volatile uint32_t *)(uintptr_t)AF_MOTOR_SPD_VA;
        int32_t tgt = *(const volatile int32_t *)(uintptr_t)AF_MOTOR_TGT_VA;
        int32_t enc = *(const volatile int32_t *)(uintptr_t)AF_MOTOR_ENC_VA;
        uint32_t rem = af_abs32(tgt - enc);
        uint32_t spd = *p_spd;
        uint8_t menu_spd = *(const volatile uint8_t *)(uintptr_t)AF_VID_SPD_MENU_VA; /* 0..10 (-5..+5) */

        if (spd > 0u) {
            if (half_sh != 0u) {
                /* AF-S half-press coarse jump optimization: faster long travel + gentle near-peak brake */
                if (rem < 40u) {
                    uint32_t braked = (spd * 166u) >> 8; /* 65% */
                    *p_spd = braked ? braked : 1u;
                    g_af_hits++;
                } else if (rem > 180u && (g_af_afs_mode == 1u || g_af_afs_mode == 3u)) {
                    uint32_t boosted = (spd * 320u) >> 8; /* +25% */
                    if (boosted > 3400u) boosted = 3400u;
                    *p_spd = boosted;
                    g_af_hits++;
                }
            } else if (g_s3_past_peak || rem < 48u) {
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

/* ---- Hook 4b: AF-S Fine Relative Micro-Step Adaptive Control (0x0661154C -> 0x0661139A) ---- */
static uint32_t af_afs_step_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    if (g_af_afs_mode != 0u) {
        volatile int16_t *p_step = (volatile int16_t *)(uintptr_t)AF_MOTOR_RELSTEP_VA;
        int32_t step = (int32_t)(*p_step);
        if (step != 0) {
            uint32_t sharp = af_read_center_sharpness_q10();
            if ((g_af_afs_mode == 2u || g_af_afs_mode == 3u) && sharp >= 420u) {
                /* Near optical peak: refine micro-step by 25% for F1.4-F2.8 repeatable precision */
                int32_t fine = (step * 3) / 4;
                if (fine == 0) fine = (step > 0) ? 1 : -1;
                *p_step = (int16_t)fine;
                g_af_hits++;
            } else if ((g_af_afs_mode == 1u || g_af_afs_mode == 3u) && sharp < 120u && af_abs32(step) < 120u) {
                /* Deep defocus: accelerate coarse search step by +25% */
                int32_t fast = (step * 5) / 4;
                *p_step = (int16_t)fast;
                g_af_hits++;
            }
        }
    }
    return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_S3_MOTOR_TGT | 1u))(r0, r1, r2, r3);
}

/* ---- Hook 4c: AF-S Peak Confirmation Speedup & Low-Contrast Anti-False-Lock (0x065FF0BA) ---- */
static uint32_t af_afs_confirm_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t res = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_AFS_CONF_TGT | 1u))(r0, r1, r2, r3);
    if (g_af_afs_mode != 0u) {
        uint32_t sharp = af_read_center_sharpness_q10();
        if ((g_af_afs_mode == 1u || g_af_afs_mode == 3u) && res == 2u && sharp >= 520u) {
            /* Crisp high-SNR peak: promote confirmation to cut 1-2 redundant frames */
            g_af_hits++;
            return 3u;
        }
        if ((g_af_afs_mode == 2u || g_af_afs_mode == 3u) && res >= 3u && sharp < 90u) {
            /* Very low contrast / dim noise: require 1 extra verification frame to prevent false green box */
            g_af_hits++;
            return 2u;
        }
    }
    return res;
}

/* ---- Hook 4d: AF-C 4-Frame Encoder Velocity Feedforward Predictor (0x06602560) ---- */
static uint32_t af_s2_hist_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    uint32_t res = ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_S2_HIST_TGT | 1u))(r0, r1, r2, r3);
    if (g_af_mode != 0u && *(const volatile uint32_t *)(uintptr_t)AF_HALF_SHUTTER_VA == 0u) {
        int32_t enc = *(const volatile int32_t *)(uintptr_t)AF_MOTOR_ENC_VA;
        g_enc_hist[3] = g_enc_hist[2];
        g_enc_hist[2] = g_enc_hist[1];
        g_enc_hist[1] = g_enc_hist[0];
        g_enc_hist[0] = enc;
        if (g_enc_hist_cnt < 4u) {
            g_enc_hist_cnt++;
        } else {
            int32_t d0 = g_enc_hist[0] - g_enc_hist[1];
            int32_t d1 = g_enc_hist[1] - g_enc_hist[2];
            int32_t d2 = g_enc_hist[2] - g_enc_hist[3];
            /* Monotonic target approach/recede velocity -> inject gentle +25% feedforward shift */
            if ((d0 > 5 && d1 > 5 && d2 > 5) || (d0 < -5 && d1 < -5 && d2 < -5)) {
                volatile int16_t *p_shift = (volatile int16_t *)(uintptr_t)AF_WOBBLE_SHIFT_VA;
                int32_t sh = (int32_t)(*p_shift);
                if ((sh > 0 && d0 > 0) || (sh < 0 && d0 < 0)) {
                    int32_t ff = (sh * 5) / 4;
                    if (ff > 320) ff = 320;
                    if (ff < -320) ff = -320;
                    *p_shift = (int16_t)ff;
                    g_af_hits++;
                }
            }
        }
    }
    return res;
}

/* ---- Hook 5: State-4 Asymmetric Fast-In / Patient-Out CDNN Lock + One Euro Integer Smoothing ---- */
static uint32_t af_s4_sched_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    if (g_af_mode != 0u && *(const volatile uint32_t *)(uintptr_t)AF_HALF_SHUTTER_VA == 0u) {
        /* Fixed V2.90 0x066FA1E0..22C exact layout: 4x uint32_t (x1,y1,x2,y2) + uint8_t valid @ +0x10 */
        volatile uint32_t *box = (volatile uint32_t *)(uintptr_t)AF_CDNN_BOX_VA;
        uint32_t x1 = box[0], y1 = box[1], x2 = box[2], y2 = box[3];
        uint8_t valid = *(const volatile uint8_t *)(uintptr_t)(AF_CDNN_BOX_VA + 0x10u);
        uint32_t now  = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;
        g_s4_force_wake = 0u;

        if (valid && x2 > x1 && y2 > y1 && x2 <= 4096u && y2 <= 4096u) {
            uint16_t cx = (uint16_t)((x1 + x2) >> 1);
            uint16_t cy = (uint16_t)((y1 + y2) >> 1);
            uint16_t hw = (uint16_t)((x2 - x1) >> 1);
            uint16_t hh = (uint16_t)((y2 - y1) >> 1);
            if (!g_s4_had_subj) {
                /* Fast-In: brand-new subject enters background -> 3-frame wake (50ms) */
                if (++g_s4_new_streak >= 3u) {
                    g_s4_force_wake = 1u;
                    g_s4_had_subj = 1u;
                    g_s4_new_streak = 0u;
                }
                g_s4_last_cx = cx;
                g_s4_last_cy = cy;
            } else {
                uint32_t dx = af_abs32((int32_t)cx - (int32_t)g_s4_last_cx);
                uint32_t dy = af_abs32((int32_t)cy - (int32_t)g_s4_last_cy);
                uint32_t vel = dx + dy;
                /* Zero-VFP integer One Euro Adaptive Filter (Gemini Report Sec 4.5):
                 * stationary/micro-jitter (vel < 10) -> low alpha (35%) to kill box tremor;
                 * fast motion (vel >= 48) -> high alpha (95%) for near-zero tracking lag! */
                uint32_t alpha_q8 = (vel < 10u) ? 90u : ((vel >= 48u) ? 244u : (90u + ((vel - 10u) * 154u) / 38u));
                uint16_t sm_cx = (uint16_t)(((uint32_t)cx * alpha_q8 + (uint32_t)g_s4_last_cx * (256u - alpha_q8)) >> 8);
                uint16_t sm_cy = (uint16_t)(((uint32_t)cy * alpha_q8 + (uint32_t)g_s4_last_cy * (256u - alpha_q8)) >> 8);
                if (vel < 24u && sm_cx >= hw && sm_cy >= hh) {
                    box[0] = (uint32_t)(sm_cx - hw);
                    box[1] = (uint32_t)(sm_cy - hh);
                    box[2] = (uint32_t)(sm_cx + hw);
                    box[3] = (uint32_t)(sm_cy + hh);
                }
                if (vel >= 64u) {
                    if (++g_s4_new_streak >= 3u) {
                        g_s4_force_wake = 1u;
                        g_s4_new_streak = 0u;
                    }
                } else {
                    g_s4_new_streak = 0u;
                }
                g_s4_last_cx = sm_cx;
                g_s4_last_cy = sm_cy;
            }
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

/* ---- Hook 6: Multi-Profile SD-Card CDNN Model Loader + Live In-Place Hot-Swap + 11-Mode Filter ---- */
#define AF_CDNN_MODEL1_PTR_VA 0x08AA7AE4u /* 0x08AA7AD8 + 0x0C: live 4 MiB CEVA-XM4 model1 DRAM buffer */
#define AF_CDNN_FLASH_MULTI   0x43E00000u /* stock 6-class Human+Animal flash model */

static uint8_t g_loaded_pack_idx = 0u; /* 0=stock flash, 1=ALL, 2=SMALL_EYE, 3=VEHICLE, 4=WILDLIFE */

static int af_stream_pack_into_buf(uint8_t pidx, uint8_t *dst, uint32_t max_len, uint16_t exp_cls, int is_sng) {
    if (!g_af_api || !dst || max_len < 64u || pidx == 0u) return 0;
    static const char *const k_multi_a[4] = {
        "A:\\S5_AF\\ALL_SUBJECTS.BIN",
        "A:\\S5_AF\\SMALL_EYE.BIN",
        "A:\\S5_AF\\VEHICLE.BIN",
        "A:\\S5_AF\\WILDLIFE.BIN",
    };
    static const char *const k_multi_b[4] = {
        "B:\\S5_AF\\ALL_SUBJECTS.BIN",
        "B:\\S5_AF\\SMALL_EYE.BIN",
        "B:\\S5_AF\\VEHICLE.BIN",
        "B:\\S5_AF\\WILDLIFE.BIN",
    };
    uint32_t cap = (max_len > AF_CDNN_MAX_BYTES) ? AF_CDNN_MAX_BYTES : max_len;
    uint32_t got = 0u;
    const char *pa = is_sng ? "A:\\S5_AF_SNG.BIN" : k_multi_a[(pidx - 1u) & 3u];
    const char *pb = is_sng ? "B:\\S5_AF_SNG.BIN" : k_multi_b[(pidx - 1u) & 3u];

    int ok = g_af_api->fs_read_file(pa, dst, cap, &got);
    if (!ok || got < 64u) {
        got = 0u;
        ok = g_af_api->fs_read_file(pb, dst, cap, &got);
    }
    if ((!ok || got < 64u) && !is_sng && pidx == 1u) {
        got = 0u;
        ok = g_af_api->fs_read_file("A:\\S5_AF_MULTI.BIN", dst, cap, &got);
    }
    if (ok && got >= 64u) {
        uint32_t magic       = *(const volatile uint32_t *)(const void *)dst;
        uint32_t scratch_req = *(const volatile uint32_t *)(const void *)(dst + 12u);
        uint16_t ncls        = *(const volatile uint16_t *)(const void *)(dst + 16u);
        if (magic == AF_CDNN_MAGIC && scratch_req <= 0x01D08000u && ncls == exp_cls) {
            g_af_api->dcache_clean_inv((uint32_t)(uintptr_t)dst, got);
            g_af_cdnn_loaded++;
            if (!is_sng) g_loaded_pack_idx = pidx;
            return 1;
        }
    }
    return 0;
}

/* Hot-swap the live 4 MiB CEVA-XM4 DRAM model buffer @ *(0x08AA7AE4) immediately when user
 * switches AI subject category in LumiPrism menu — no camera reboot required! */
static void af_cdnn_hot_reload_if_needed(uint8_t want_pack) {
    if (want_pack == g_loaded_pack_idx) return;
    uint32_t live_va = *(const volatile uint32_t *)(uintptr_t)AF_CDNN_MODEL1_PTR_VA;
    uint32_t live_lo = live_va & 0x7FFFFFFFu;
    /* Only hot-swap if boot allocator 0x067E05BC has already mapped a valid Bank-0/DRAM model buffer */
    if (live_lo < 0x06000000u || live_lo >= 0x40000000u) return;

    uint8_t *dst = (uint8_t *)(uintptr_t)live_va;
    if (want_pack > 0u) {
        (void)af_stream_pack_into_buf(want_pack, dst, AF_CDNN_MAX_BYTES, 6u, 0);
    } else if (g_loaded_pack_idx != 0u) {
        /* Restore stock Panasonic flash model when user switches back to Stock (0) */
        if (mod_read_u16(AF_CDNN_LOAD_TGT) != 0u) {
            uint32_t rc = ((uint32_t (*)(uint32_t, uint8_t *, uint32_t))(uintptr_t)(AF_CDNN_LOAD_TGT | 1u))(
                AF_CDNN_FLASH_MULTI, dst, AF_CDNN_MAX_BYTES);
            if (rc == 0u && g_af_api) {
                g_af_api->dcache_clean_inv(live_va, AF_CDNN_MAX_BYTES);
                g_loaded_pack_idx = 0u;
            }
        }
    }
}

static uint32_t af_cdnn_load_hook(uint32_t nand_addr, uint8_t *dst, uint32_t max_len) {
    uint8_t pidx = (g_af_cdnn_prof < 11u) ? k_subj_pack_idx[g_af_cdnn_prof] : 0u;
    int is_sng = (nand_addr == 0x44200000u) ? 1 : 0;
    uint16_t exp_cls = is_sng ? 2u : 6u;
    if (pidx > 0u && af_stream_pack_into_buf(pidx, dst, max_len, exp_cls, is_sng)) {
        return 0u;
    }
    uint32_t rc = ((uint32_t (*)(uint32_t, uint8_t *, uint32_t))(uintptr_t)(AF_CDNN_LOAD_TGT | 1u))(nand_addr, dst, max_len);
    if (rc == 0u && !is_sng) g_loaded_pack_idx = 0u;
    return rc;
}

static inline void af_copy_det(AfDspDet16 *dst, const AfDspDet16 *src) {
    dst->class_id  = src->class_id;
    dst->pad0      = src->pad0;
    dst->x1        = src->x1;
    dst->y1        = src->y1;
    dst->x2        = src->x2;
    dst->y2        = src->y2;
    dst->pad1      = src->pad1;
    dst->score_f32 = src->score_f32;
}

static inline void af_copy_live_box(volatile S5AfLiveBox *dst, const S5AfLiveBox *src) {
    dst->x1       = src->x1;
    dst->y1       = src->y1;
    dst->x2       = src->x2;
    dst->y2       = src->y2;
    dst->class_id = src->class_id;
    dst->group_id = src->group_id;
    dst->flags    = src->flags;
    dst->conf_u8  = src->conf_u8;
}

static inline volatile S5AfLiveBus *af_live_bus(void) {
    return (volatile S5AfLiveBus *)(uintptr_t)S5_AF_LIVE_BUS_ADDR;
}

static inline int32_t af_clamp_i32(int32_t v, int32_t lo, int32_t hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline uint32_t af_read_y_clamped(const uint8_t *y_plane, uint32_t stride, int32_t w, int32_t h, int32_t x, int32_t y) {
    x = af_clamp_i32(x, 0, w - 1);
    y = af_clamp_i32(y, 0, h - 1);
    return (uint32_t)y_plane[(uint32_t)y * stride + (uint32_t)x];
}

/* 3x3 integer box mean around (x, y) for noise-robust ray casting */
static int32_t af_mean3x3(const uint8_t *yp, uint32_t st, int32_t w, int32_t h, int32_t cx, int32_t cy) {
    int32_t s = 0;
    for (int32_t dy = -1; dy <= 1; ++dy) {
        int32_t yy = af_clamp_i32(cy + dy, 0, h - 1);
        const uint8_t *row = yp + (uint32_t)yy * st;
        int32_t xm1 = af_clamp_i32(cx - 1, 0, w - 1);
        int32_t x0  = af_clamp_i32(cx,     0, w - 1);
        int32_t xp1 = af_clamp_i32(cx + 1, 0, w - 1);
        s += (int32_t)row[xm1] + (int32_t)row[x0] + (int32_t)row[xp1];
    }
    return s / 9;
}

/* Auto Subject-Extent Estimator: casts 8 directional rays from tapped (tx, ty) across live Y-plane,
 * stopping cleanly at strong object edges or sustained luminance departure to fit the real object box! */
static void af_auto_extent_from_tap(const uint8_t *yp, uint32_t st, int32_t w, int32_t h,
                                    int32_t tx, int32_t ty,
                                    int32_t *out_cx, int32_t *out_cy, int32_t *out_bw, int32_t *out_bh) {
    int32_t seed_sum = 0;
    for (int32_t dy = -2; dy <= 2; ++dy) {
        for (int32_t dx = -2; dx <= 2; ++dx) {
            seed_sum += (int32_t)af_read_y_clamped(yp, st, w, h, tx + dx, ty + dy);
        }
    }
    int32_t y0 = seed_sum / 25;
    int32_t mad_sum = 0;
    for (int32_t dy = -2; dy <= 2; ++dy) {
        for (int32_t dx = -2; dx <= 2; ++dx) {
            int32_t d = (int32_t)af_read_y_clamped(yp, st, w, h, tx + dx, ty + dy) - y0;
            mad_sum += (d < 0) ? -d : d;
        }
    }
    int32_t mad0 = mad_sum / 25;
    int32_t tol = af_clamp_i32(mad0 * 2 + 18, 20, 48);
    int32_t edge_thr = af_clamp_i32(mad0 * 3 + 28, 30, 72);

    static const int8_t k_dx[8] = { -1, 1, 0, 0, -1, 1, -1, 1 };
    static const int8_t k_dy[8] = { 0, 0, -1, 1, -1, -1, 1, 1 };
    int32_t max_rx = w / 4;
    int32_t max_ry = h / 3;
    int32_t x_min = tx, x_max = tx, y_min = ty, y_max = ty;

    for (uint32_t dir = 0u; dir < 8u; ++dir) {
        int32_t dx = k_dx[dir], dy = k_dy[dir];
        int32_t max_r = (dx != 0 && dy != 0) ? ((max_rx + max_ry) >> 1) : ((dx != 0) ? max_rx : max_ry);
        int32_t prev_m = y0;
        int32_t out_streak = 0;
        int32_t reach = 12;
        for (int32_t r = 4; r <= max_r; r += 2) {
            int32_t px = tx + dx * r;
            int32_t py = ty + dy * r;
            if (px <= 2 || px >= w - 3 || py <= 2 || py >= h - 3) {
                reach = r;
                break;
            }
            int32_t cur_m = af_mean3x3(yp, st, w, h, px, py);
            int32_t diff_seed = cur_m - y0;
            if (diff_seed < 0) diff_seed = -diff_seed;
            int32_t grad = cur_m - prev_m;
            if (grad < 0) grad = -grad;
            prev_m = cur_m;

            if (grad >= edge_thr) {
                reach = r;
                break;
            }
            if (diff_seed > tol) {
                out_streak++;
                if (out_streak >= 2) {
                    reach = (r > 4) ? (r - 2) : r;
                    break;
                }
            } else {
                out_streak = 0;
                reach = r;
            }
        }
        int32_t ex = af_clamp_i32(tx + dx * reach, 0, w - 1);
        int32_t ey = af_clamp_i32(ty + dy * reach, 0, h - 1);
        if (ex < x_min) x_min = ex;
        if (ex > x_max) x_max = ex;
        if (ey < y_min) y_min = ey;
        if (ey > y_max) y_max = ey;
    }

    int32_t bw = x_max - x_min;
    int32_t bh = y_max - y_min;
    /* Add modest 10% breathing margin & clamp to safe trackable dimensions */
    bw = af_clamp_i32(bw + (bw / 10), af_clamp_i32(w / 12, 24, 40), w / 2);
    bh = af_clamp_i32(bh + (bh / 10), af_clamp_i32(h / 10, 24, 36), (h * 3) / 5);
    int32_t cx = (x_min + x_max) >> 1;
    int32_t cy = (y_min + y_max) >> 1;
    /* Keep center anchored near tap if background leaked on one side */
    if (af_abs32(cx - tx) > (uint32_t)(bw >> 1)) cx = (cx + tx) >> 1;
    if (af_abs32(cy - ty) > (uint32_t)(bh >> 1)) cy = (cy + ty) >> 1;
    cx = af_clamp_i32(cx, (bw >> 1) + 2, w - (bw >> 1) - 3);
    cy = af_clamp_i32(cy, (bh >> 1) + 2, h - (bh >> 1) - 3);
    *out_cx = cx; *out_cy = cy; *out_bw = bw; *out_bh = bh;
}

/* Sample 8x8 zero-mean luma residual + local gradient signature inside inner 80% core of (cx, cy, bw, bh)
 * so surrounding background pixels at the 10% box margin never contaminate the subject template! */
static void af_sample_tpl_8x8(const uint8_t *yp, uint32_t st, int32_t w, int32_t h,
                              int32_t cx, int32_t cy, int32_t bw, int32_t bh,
                              int16_t out_y[64], int16_t out_g[64]) {
    int32_t cw = (bw * 4) / 5;
    int32_t ch = (bh * 4) / 5;
    if (cw < 16) cw = 16;
    if (ch < 16) ch = 16;
    int32_t x0 = cx - (cw >> 1);
    int32_t y0 = cy - (ch >> 1);
    int32_t mean = 0;
    for (int32_t j = 0; j < 8; ++j) {
        int32_t sy = af_clamp_i32(y0 + ((ch * (j * 2 + 1)) >> 4), 1, h - 2);
        const uint8_t *rm1 = yp + (uint32_t)(sy - 1) * st;
        const uint8_t *r0  = yp + (uint32_t)sy * st;
        const uint8_t *rp1 = yp + (uint32_t)(sy + 1) * st;
        for (int32_t i = 0; i < 8; ++i) {
            int32_t sx = af_clamp_i32(x0 + ((cw * (i * 2 + 1)) >> 4), 1, w - 2);
            int32_t v = (int32_t)r0[sx];
            int32_t gx = (int32_t)r0[sx + 1] - (int32_t)r0[sx - 1];
            int32_t gy = (int32_t)rp1[sx] - (int32_t)rm1[sx];
            if (gx < 0) gx = -gx;
            if (gy < 0) gy = -gy;
            uint32_t idx = (uint32_t)(j * 8 + i);
            out_y[idx] = (int16_t)v;
            out_g[idx] = (int16_t)(gx + gy);
            mean += v;
        }
    }
    mean >>= 6;
    for (uint32_t k = 0u; k < 64u; ++k) {
        out_y[k] = (int16_t)(out_y[k] - mean);
    }
}

static uint32_t af_score_cand_8x8(const uint8_t *yp, uint32_t st, int32_t w, int32_t h,
                                  int32_t cx, int32_t cy, int32_t bw, int32_t bh) {
    int16_t cy_buf[64], cg_buf[64];
    af_sample_tpl_8x8(yp, st, w, h, cx, cy, bw, bh, cy_buf, cg_buf);
    uint32_t sad_y = 0u, sad_g = 0u;
    for (uint32_t k = 0u; k < 64u; ++k) {
        int32_t dy = (int32_t)cy_buf[k] - (int32_t)g_trk_tpl_y[k];
        int32_t dg = (int32_t)cg_buf[k] - (int32_t)g_trk_tpl_g[k];
        sad_y += (uint32_t)(dy < 0 ? -dy : dy);
        sad_g += (uint32_t)(dg < 0 ? -dg : dg);
    }
    return sad_y + (sad_g >> 2);
}

/* Consume pending touchscreen tap command from S5AfLiveBus (AI multi-subject select OR arbitrary Tap-to-Track) */
static void af_process_tap_mailbox(void) {
    volatile S5AfLiveBus *bus = af_live_bus();
    if (bus->magic != S5_AF_LIVE_MAGIC) return;
    uint32_t tseq = bus->tap_seq;
    if (tseq == g_last_tap_seq) return;
    g_last_tap_seq = tseq;

    uint8_t cmd = bus->tap_cmd;
    if (cmd == S5_AF_TCMD_CLEAR) {
        g_sel_active  = 0u;
        g_trk_active  = 0u;
        g_trk_pending = 0u;
        return;
    }
    if (cmd != S5_AF_TCMD_TAP) return;

    int32_t tx = (int32_t)bus->tap_x;
    int32_t ty = (int32_t)bus->tap_y;

    /* 1. Check if tap hits any currently detected AI subject box (generous +-14px margin; smallest/closest wins) */
    int32_t best_i = -1;
    uint32_t best_metric = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < g_ai_snap_cnt; ++i) {
        const S5AfLiveBox *b = &g_ai_snap[i];
        int32_t x1 = (int32_t)b->x1 - 14, y1 = (int32_t)b->y1 - 14;
        int32_t x2 = (int32_t)b->x2 + 14, y2 = (int32_t)b->y2 + 14;
        if (tx >= x1 && tx <= x2 && ty >= y1 && ty <= y2) {
            int32_t cx = ((int32_t)b->x1 + (int32_t)b->x2) >> 1;
            int32_t cy = ((int32_t)b->y1 + (int32_t)b->y2) >> 1;
            uint32_t dist = af_abs32(tx - cx) + af_abs32(ty - cy);
            uint32_t area = (uint32_t)(b->x2 - b->x1) * (uint32_t)(b->y2 - b->y1);
            uint32_t metric = dist * 8u + (area >> 6);
            if (metric < best_metric) {
                best_metric = metric;
                best_i = (int32_t)i;
            }
        }
    }

    if (best_i >= 0) {
        const S5AfLiveBox *b = &g_ai_snap[best_i];
        g_sel_active  = 1u;
        g_sel_cls     = b->class_id;
        g_sel_cx      = (uint16_t)(((uint32_t)b->x1 + (uint32_t)b->x2) >> 1);
        g_sel_cy      = (uint16_t)(((uint32_t)b->y1 + (uint32_t)b->y2) >> 1);
        g_sel_w       = (uint16_t)(b->x2 - b->x1);
        g_sel_h       = (uint16_t)(b->y2 - b->y1);
        g_sel_last_ts = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;
        g_trk_active  = 0u;
        g_trk_pending = 0u;
        bus->touch_select_hits++;
        g_af_hits++;
    } else if (g_af_touch_track == 2u) {
        /* 2. No AI box at tap point -> arm arbitrary Tap-to-Track on next live Y-plane submit! */
        g_sel_active  = 0u;
        g_trk_active  = 0u;
        g_trk_pending = 1u;
        g_trk_tap_x   = (uint16_t)tx;
        g_trk_tap_y   = (uint16_t)ty;
    }
}

/* Hook 6e (0x067F380C -> 0x0673CB54): Live Y-plane frame submit observer for arbitrary Tap-to-Track!
 * Zero overhead (3 instructions) when no arbitrary Tap-to-Track is pending/active. */
static uint32_t af_dsp_submit_hook(AfDspSubmitReq *req, void *cb_ctx) {
    if (g_af_touch_track == 2u) {
        af_process_tap_mailbox();
        if ((g_trk_pending || g_trk_active) && req) {
            uint32_t y_addr = req->y_addr;
            uint32_t stride = req->y_stride;
            uint32_t w      = req->img_w;
            uint32_t h      = req->img_h;
            if (y_addr >= 0x06000000u && y_addr < 0xC0000000u &&
                w >= 128u && w <= 1920u && h >= 96u && h <= 1280u &&
                stride >= w && stride <= 4096u) {
                const uint8_t *yp = (const uint8_t *)(uintptr_t)y_addr;
                if (g_af_api && g_af_api->dcache_clean_inv) {
                    /* Refresh CPU view of DMA Y-plane cleanly */
                    g_af_api->dcache_clean_inv(y_addr, stride * h);
                }
                int32_t iw = (int32_t)w, ih = (int32_t)h;
                int32_t ow = (req->out_w >= 128u && req->out_w <= 1920u) ? (int32_t)req->out_w : (int32_t)g_live_img_w;
                int32_t oh = (req->out_h >= 96u  && req->out_h <= 1280u) ? (int32_t)req->out_h : (int32_t)g_live_img_h;
                volatile S5AfLiveBus *bus = af_live_bus();

                if (g_trk_pending) {
                    /* Map tap from logical (ow, oh) into live Y-plane (iw, ih) */
                    int32_t tx = af_clamp_i32(((int32_t)g_trk_tap_x * iw) / ow, 4, iw - 5);
                    int32_t ty = af_clamp_i32(((int32_t)g_trk_tap_y * ih) / oh, 4, ih - 5);
                    int32_t cx, cy, bw, bh;
                    af_auto_extent_from_tap(yp, stride, iw, ih, tx, ty, &cx, &cy, &bw, &bh);
                    af_sample_tpl_8x8(yp, stride, iw, ih, cx, cy, bw, bh, g_trk_tpl_y, g_trk_tpl_g);
                    g_trk_cx      = cx;
                    g_trk_cy      = cy;
                    g_trk_bw      = bw;
                    g_trk_bh      = bh;
                    g_trk_init_bw = bw;
                    g_trk_init_bh = bh;
                    g_trk_vx      = 0;
                    g_trk_vy      = 0;
                    g_trk_conf    = 255u;
                    g_trk_coast   = 0u;
                    g_trk_frame_idx = 0u;
                    g_trk_pending = 0u;
                    g_trk_active  = 1u;
                    bus->tap_track_starts++;
                    g_af_hits++;
                } else if (g_trk_active) {
                    /* Coarse-to-fine zero-VFP visual tracker + gentle 3-scale adaptation + One Euro filter */
                    int32_t pred_x = af_clamp_i32(g_trk_cx + (g_trk_vx >> 1), (g_trk_bw >> 1) + 2, iw - (g_trk_bw >> 1) - 3);
                    int32_t pred_y = af_clamp_i32(g_trk_cy + (g_trk_vy >> 1), (g_trk_bh >> 1) + 2, ih - (g_trk_bh >> 1) - 3);
                    int32_t sr = (iw > 480) ? 36 : 24;
                    int32_t cstep = (iw > 480) ? 6 : 4;
                    int32_t best_x = pred_x, best_y = pred_y;
                    uint32_t best_err = 0xFFFFFFFFu;

                    for (int32_t dy = -sr; dy <= sr; dy += cstep) {
                        int32_t cy = pred_y + dy;
                        if (cy < (g_trk_bh >> 1) + 1 || cy >= ih - (g_trk_bh >> 1) - 1) continue;
                        for (int32_t dx = -sr; dx <= sr; dx += cstep) {
                            int32_t cx = pred_x + dx;
                            if (cx < (g_trk_bw >> 1) + 1 || cx >= iw - (g_trk_bw >> 1) - 1) continue;
                            uint32_t e = af_score_cand_8x8(yp, stride, iw, ih, cx, cy, g_trk_bw, g_trk_bh);
                            if (e < best_err) { best_err = e; best_x = cx; best_y = cy; }
                        }
                    }
                    /* Fine 1px local refinement around coarse winner */
                    int32_t fx0 = best_x, fy0 = best_y;
                    for (int32_t dy = -3; dy <= 3; ++dy) {
                        int32_t cy = fy0 + dy;
                        if (cy < (g_trk_bh >> 1) + 1 || cy >= ih - (g_trk_bh >> 1) - 1) continue;
                        for (int32_t dx = -3; dx <= 3; ++dx) {
                            int32_t cx = fx0 + dx;
                            if (cx < (g_trk_bw >> 1) + 1 || cx >= iw - (g_trk_bw >> 1) - 1) continue;
                            uint32_t e = af_score_cand_8x8(yp, stride, iw, ih, cx, cy, g_trk_bw, g_trk_bh);
                            if (e < best_err) { best_err = e; best_x = cx; best_y = cy; }
                        }
                    }
                    /* Every 3rd frame: gentle 3-scale adaptation (94%, 100%, 106%) bounded to [0.5x..2.0x] initial size */
                    int32_t best_bw = g_trk_bw, best_bh = g_trk_bh;
                    if ((++g_trk_frame_idx % 3u) == 0u) {
                        static const uint16_t k_sc[2] = { 240u, 272u }; /* 0.9375x, 1.0625x in Q8 */
                        for (uint32_t si = 0u; si < 2u; ++si) {
                            int32_t nbw = af_clamp_i32((g_trk_bw * (int32_t)k_sc[si]) >> 8,
                                                       af_clamp_i32(g_trk_init_bw >> 1, 20, 64),
                                                       af_clamp_i32(g_trk_init_bw * 2, 48, iw / 2));
                            int32_t nbh = af_clamp_i32((g_trk_bh * (int32_t)k_sc[si]) >> 8,
                                                       af_clamp_i32(g_trk_init_bh >> 1, 20, 64),
                                                       af_clamp_i32(g_trk_init_bh * 2, 48, (ih * 3) / 5));
                            uint32_t se = af_score_cand_8x8(yp, stride, iw, ih, best_x, best_y, nbw, nbh);
                            if (se + (best_err >> 5) < best_err) {
                                best_err = se;
                                best_bw = nbw;
                                best_bh = nbh;
                            }
                        }
                    }

                    int32_t conf = 255 - (int32_t)(best_err >> 5);
                    if (conf < 0) conf = 0;
                    g_trk_conf = (uint8_t)conf;

                    if (conf >= 100) {
                        uint32_t vel = af_abs32(best_x - g_trk_cx) + af_abs32(best_y - g_trk_cy);
                        uint32_t alpha = (vel < 4u) ? 100u : ((vel >= 24u) ? 244u : (100u + ((vel - 4u) * 144u) / 20u));
                        int32_t nx = (int32_t)(((int32_t)best_x * (int32_t)alpha + g_trk_cx * (int32_t)(256u - alpha)) >> 8);
                        int32_t ny = (int32_t)(((int32_t)best_y * (int32_t)alpha + g_trk_cy * (int32_t)(256u - alpha)) >> 8);
                        g_trk_vx = af_clamp_i32(nx - g_trk_cx, -24, 24);
                        g_trk_vy = af_clamp_i32(ny - g_trk_cy, -24, 24);
                        g_trk_cx = nx;
                        g_trk_cy = ny;
                        g_trk_bw = best_bw;
                        g_trk_bh = best_bh;
                        g_trk_coast = 0u;

                        /* Slow illumination/pose template adaptation ONLY when match is very strong */
                        if (conf >= 165) {
                            int16_t cur_y[64], cur_g[64];
                            af_sample_tpl_8x8(yp, stride, iw, ih, g_trk_cx, g_trk_cy, g_trk_bw, g_trk_bh, cur_y, cur_g);
                            for (uint32_t k = 0u; k < 64u; ++k) {
                                g_trk_tpl_y[k] = (int16_t)((g_trk_tpl_y[k] * 15 + cur_y[k]) >> 4);
                                g_trk_tpl_g[k] = (int16_t)((g_trk_tpl_g[k] * 15 + cur_g[k]) >> 4);
                            }
                        }
                    } else {
                        /* Brief occlusion coasting (up to 24 frames ~0.8s) without corrupting template */
                        if (++g_trk_coast >= 24u) {
                            g_trk_active = 0u;
                        }
                    }
                    bus->tap_track_frames++;
                }

                /* Keep live coordinate scaling aligned with Y-plane dimensions */
                if (g_trk_active && bus->magic == S5_AF_LIVE_MAGIC) {
                    int32_t x1 = af_clamp_i32(((g_trk_cx - (g_trk_bw >> 1)) * ow) / iw, 0, ow - 1);
                    int32_t y1 = af_clamp_i32(((g_trk_cy - (g_trk_bh >> 1)) * oh) / ih, 0, oh - 1);
                    int32_t x2 = af_clamp_i32(((g_trk_cx + (g_trk_bw >> 1)) * ow) / iw, x1 + 4, ow);
                    int32_t y2 = af_clamp_i32(((g_trk_cy + (g_trk_bh >> 1)) * oh) / ih, y1 + 4, oh);
                    bus->img_w = (uint16_t)ow;
                    bus->img_h = (uint16_t)oh;
                    bus->mode_state = 3u;
                    bus->box_cnt = 1u;
                    bus->boxes[0].x1 = (uint16_t)x1;
                    bus->boxes[0].y1 = (uint16_t)y1;
                    bus->boxes[0].x2 = (uint16_t)x2;
                    bus->boxes[0].y2 = (uint16_t)y2;
                    bus->boxes[0].class_id = 7u;
                    bus->boxes[0].group_id = 4u;
                    bus->boxes[0].flags = S5_AF_BFLAG_ACTIVE | S5_AF_BFLAG_USERSEL | (g_trk_coast ? S5_AF_BFLAG_COAST : 0u);
                    bus->boxes[0].conf_u8 = g_trk_conf;
                    bus->last_ts_ms = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;
                    bus->seq++;
                }
            }
        }
    }
    return ((uint32_t (*)(AfDspSubmitReq *, void *))(uintptr_t)(AF_DSP_SUBMIT_TGT | 1u))(req, cb_ctx);
}

/* Hook 6b (0x067F3720 -> 0x06768D60): Zero-VFP 6-bit Slot Mask + In-Group Compaction + Orphan G3 -> G2 Promotion
 * + Multi-Subject Touchscreen Selection Priority + Arbitrary Tap-to-Track Hardware AF Injection + Live OSD Bus! */
static void af_dsp_out_filter_hook(AfDspOutHdr *hdr) {
    uint8_t mask = g_af_slot_mask;
    if (hdr && hdr->dets && (g_af_cdnn_prof > 0u || g_af_touch_track > 0u)) {
        AfDspDet16 *dets = hdr->dets;
        uint16_t iw = (hdr->img_w >= 128u && hdr->img_w <= 1920u) ? hdr->img_w : 384u;
        uint16_t ih = (hdr->img_h >= 96u  && hdr->img_h <= 1280u) ? hdr->img_h : 256u;
        g_live_img_w = iw;
        g_live_img_h = ih;

        /* 1. Filter & compact each of the 4 groups when a custom subject category is active */
        if (g_af_cdnn_prof > 0u) {
            uint32_t g2_cnt = 0u;
            for (uint32_t g = 0u; g < 4u; ++g) {
                AfDspDet16 *grp = &dets[g * 10u];
                uint32_t w = 0u;
                for (uint32_t i = 0u; i < 10u; ++i) {
                    uint8_t cid = grp[i].class_id;
                    if (cid >= 1u && cid <= 6u && ((mask >> (cid - 1u)) & 1u) != 0u) {
                        if (w != i) af_copy_det(&grp[w], &grp[i]);
                        w++;
                    }
                }
                if (g == 2u) g2_cnt = w;
                for (uint32_t i = w; i < 10u; ++i) {
                    grp[i].class_id = 0u;
                    grp[i].x1 = 0u; grp[i].y1 = 0u; grp[i].x2 = 0u; grp[i].y2 = 0u;
                    grp[i].score_f32 = 0u;
                }
            }
            /* Promote orphan Group 3 (slots 4/6: Moto, Train, Cat) to Group 2 when not inside any surviving G2 box */
            AfDspDet16 *g2 = &dets[20u];
            AfDspDet16 *g3 = &dets[30u];
            uint32_t g3_keep = 0u;
            for (uint32_t i = 0u; i < 10u; ++i) {
                if (g3[i].class_id == 0u) break;
                uint32_t cx = ((uint32_t)g3[i].x1 + (uint32_t)g3[i].x2) >> 1;
                uint32_t cy = ((uint32_t)g3[i].y1 + (uint32_t)g3[i].y2) >> 1;
                int has_parent = 0;
                for (uint32_t j = 0u; j < g2_cnt; ++j) {
                    if (cx >= g2[j].x1 && cx <= g2[j].x2 && cy >= g2[j].y1 && cy <= g2[j].y2) {
                        has_parent = 1;
                        break;
                    }
                }
                if (!has_parent && g2_cnt < 10u) {
                    af_copy_det(&g2[g2_cnt++], &g3[i]);
                    g_af_hits++;
                } else {
                    if (g3_keep != i) af_copy_det(&g3[g3_keep], &g3[i]);
                    g3_keep++;
                }
            }
            for (uint32_t i = g3_keep; i < 10u; ++i) {
                g3[i].class_id = 0u;
                g3[i].x1 = 0u; g3[i].y1 = 0u; g3[i].x2 = 0u; g3[i].y2 = 0u;
                g3[i].score_f32 = 0u;
            }
        }

        /* 2. Snapshot all surviving AI boxes (up to 12) for touchscreen hit-testing & Photo/Video LiveView OSD */
        uint8_t scnt = 0u;
        uint8_t snap_grp[S5_AF_MAX_BOXES];
        uint8_t snap_idx[S5_AF_MAX_BOXES];
        for (uint32_t g = 0u; g < 4u && scnt < S5_AF_MAX_BOXES; ++g) {
            AfDspDet16 *grp = &dets[g * 10u];
            for (uint32_t i = 0u; i < 10u && scnt < S5_AF_MAX_BOXES; ++i) {
                if (grp[i].class_id == 0u || grp[i].x2 <= grp[i].x1 || grp[i].y2 <= grp[i].y1) continue;
                g_ai_snap[scnt].x1 = grp[i].x1;
                g_ai_snap[scnt].y1 = grp[i].y1;
                g_ai_snap[scnt].x2 = grp[i].x2;
                g_ai_snap[scnt].y2 = grp[i].y2;
                g_ai_snap[scnt].class_id = grp[i].class_id;
                g_ai_snap[scnt].group_id = (uint8_t)g;
                g_ai_snap[scnt].flags = 0u;
                g_ai_snap[scnt].conf_u8 = 220u;
                snap_grp[scnt] = (uint8_t)g;
                snap_idx[scnt] = (uint8_t)i;
                scnt++;
            }
        }
        g_ai_snap_cnt = scnt;

        /* 3. Consume any fresh touchscreen tap right away */
        af_process_tap_mailbox();

        volatile S5AfLiveBus *bus = af_live_bus();
        uint32_t now = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;

        /* 4A. Arbitrary Tap-to-Track active -> inject tracked object box into Group 2 slot 0 + AF_CDNN_BOX_VA! */
        if (g_trk_active) {
            int32_t x1 = af_clamp_i32(g_trk_cx - (g_trk_bw >> 1), 0, (int32_t)iw - 4);
            int32_t y1 = af_clamp_i32(g_trk_cy - (g_trk_bh >> 1), 0, (int32_t)ih - 4);
            int32_t x2 = af_clamp_i32(g_trk_cx + (g_trk_bw >> 1), x1 + 4, (int32_t)iw);
            int32_t y2 = af_clamp_i32(g_trk_cy + (g_trk_bh >> 1), y1 + 4, (int32_t)ih);
            /* Clear competing AI detections so S5 DFD + lens motor focuses exclusively on tapped target */
            for (uint32_t k = 0u; k < 40u; ++k) {
                dets[k].class_id = 0u;
                dets[k].x1 = 0u; dets[k].y1 = 0u; dets[k].x2 = 0u; dets[k].y2 = 0u;
                dets[k].score_f32 = 0u;
            }
            dets[20].class_id  = 3u; /* Group 2 primary animal/object tracking slot */
            dets[20].x1        = (uint16_t)x1;
            dets[20].y1        = (uint16_t)y1;
            dets[20].x2        = (uint16_t)x2;
            dets[20].y2        = (uint16_t)y2;
            dets[20].score_f32 = 0x3F700000u; /* 0.9375f */
            volatile uint32_t *cbox = (volatile uint32_t *)(uintptr_t)AF_CDNN_BOX_VA;
            cbox[0] = (uint32_t)x1; cbox[1] = (uint32_t)y1;
            cbox[2] = (uint32_t)x2; cbox[3] = (uint32_t)y2;
            *(volatile uint8_t *)(uintptr_t)(AF_CDNN_BOX_VA + 0x10u) = 1u;

            bus->magic      = S5_AF_LIVE_MAGIC;
            bus->img_w      = iw;
            bus->img_h      = ih;
            bus->pack_idx   = (g_af_cdnn_prof < 11u) ? k_subj_pack_idx[g_af_cdnn_prof] : 0u;
            bus->mode_state = 3u;
            bus->box_cnt    = 1u;
            bus->boxes[0].x1 = (uint16_t)x1; bus->boxes[0].y1 = (uint16_t)y1;
            bus->boxes[0].x2 = (uint16_t)x2; bus->boxes[0].y2 = (uint16_t)y2;
            bus->boxes[0].class_id = 7u;
            bus->boxes[0].group_id = 4u;
            bus->boxes[0].flags = S5_AF_BFLAG_ACTIVE | S5_AF_BFLAG_USERSEL | (g_trk_coast ? S5_AF_BFLAG_COAST : 0u);
            bus->boxes[0].conf_u8 = g_trk_conf;
            bus->last_ts_ms = now;
            bus->seq++;
            ((void (*)(AfDspOutHdr *))(uintptr_t)(AF_DSP_OUT_TGT | 1u))(hdr);
            return;
        }

        /* 4B. Multi-subject user tap lock -> nearest-frame association & promote chosen subject to slot [0]! */
        int32_t active_snap = (scnt > 0u) ? 0 : -1;
        if (g_sel_active) {
            int32_t match_i = -1;
            uint32_t best_d = 0xFFFFFFFFu;
            uint32_t gate = ((uint32_t)(g_sel_w > g_sel_h ? g_sel_w : g_sel_h) + 64u);
            for (uint32_t i = 0u; i < scnt; ++i) {
                uint32_t cx = ((uint32_t)g_ai_snap[i].x1 + (uint32_t)g_ai_snap[i].x2) >> 1;
                uint32_t cy = ((uint32_t)g_ai_snap[i].y1 + (uint32_t)g_ai_snap[i].y2) >> 1;
                uint32_t d = af_abs32((int32_t)cx - (int32_t)g_sel_cx) + af_abs32((int32_t)cy - (int32_t)g_sel_cy);
                if (g_ai_snap[i].class_id != g_sel_cls) d += 28u;
                if (d <= gate && d < best_d) {
                    best_d = d;
                    match_i = (int32_t)i;
                }
            }
            if (match_i >= 0) {
                active_snap = match_i;
                g_sel_cx = (uint16_t)(((uint32_t)g_ai_snap[match_i].x1 + (uint32_t)g_ai_snap[match_i].x2) >> 1);
                g_sel_cy = (uint16_t)(((uint32_t)g_ai_snap[match_i].y1 + (uint32_t)g_ai_snap[match_i].y2) >> 1);
                g_sel_w  = (uint16_t)(g_ai_snap[match_i].x2 - g_ai_snap[match_i].x1);
                g_sel_h  = (uint16_t)(g_ai_snap[match_i].y2 - g_ai_snap[match_i].y1);
                g_sel_cls = g_ai_snap[match_i].class_id;
                g_sel_last_ts = now;

                /* Promote selected subject to slot [0] & isolate it in DSP output so S5 motor stays locked on it */
                uint32_t mg = snap_grp[match_i];
                uint32_t mi = snap_idx[match_i];
                AfDspDet16 chosen;
                af_copy_det(&chosen, &dets[mg * 10u + mi]);
                for (uint32_t k = 0u; k < 40u; ++k) {
                    dets[k].class_id = 0u;
                    dets[k].x1 = 0u; dets[k].y1 = 0u; dets[k].x2 = 0u; dets[k].y2 = 0u;
                    dets[k].score_f32 = 0u;
                }
                af_copy_det(&dets[mg * 10u], &chosen);
                volatile uint32_t *cbox = (volatile uint32_t *)(uintptr_t)AF_CDNN_BOX_VA;
                cbox[0] = chosen.x1; cbox[1] = chosen.y1;
                cbox[2] = chosen.x2; cbox[3] = chosen.y2;
                *(volatile uint8_t *)(uintptr_t)(AF_CDNN_BOX_VA + 0x10u) = 1u;
            } else if ((uint32_t)(now - g_sel_last_ts) > 900u) {
                /* Subject left frame >900ms -> release back to auto AI priority */
                g_sel_active = 0u;
            }
        }

        /* 4C. Mirror top active AI subject box into AF_CDNN_BOX_VA (0x090C663C) for DFD/AF engine
         *     & publish ALL live AI boxes (active + secondary candidates!) to S5AfLiveBus for OSD */
        if (active_snap >= 0 && !g_sel_active) {
            volatile uint32_t *cbox = (volatile uint32_t *)(uintptr_t)AF_CDNN_BOX_VA;
            cbox[0] = g_ai_snap[active_snap].x1;
            cbox[1] = g_ai_snap[active_snap].y1;
            cbox[2] = g_ai_snap[active_snap].x2;
            cbox[3] = g_ai_snap[active_snap].y2;
            *(volatile uint8_t *)(uintptr_t)(AF_CDNN_BOX_VA + 0x10u) = 1u;
        }
        bus->magic      = S5_AF_LIVE_MAGIC;
        bus->img_w      = iw;
        bus->img_h      = ih;
        bus->pack_idx   = (g_af_cdnn_prof < 11u) ? k_subj_pack_idx[g_af_cdnn_prof] : 0u;
        bus->mode_state = g_sel_active ? 2u : (scnt > 0u ? 1u : 0u);
        bus->box_cnt    = scnt;
        for (uint32_t i = 0u; i < scnt; ++i) {
            af_copy_live_box(&bus->boxes[i], &g_ai_snap[i]);
            if ((int32_t)i == active_snap) {
                bus->boxes[i].flags = S5_AF_BFLAG_ACTIVE | (g_sel_active ? S5_AF_BFLAG_USERSEL : 0u);
            }
        }
        bus->last_ts_ms = now;
        bus->seq++;
    }
    ((void (*)(AfDspOutHdr *))(uintptr_t)(AF_DSP_OUT_TGT | 1u))(hdr);
}

/* Hook 6c (0x06702BA0 -> 0x06702382):
 * CRITICAL FIX (v1.1.1-beta Bug 5):
 * Disassembly of 0x06702382 proves it IS the CEVA-XM4 CDNN -> AF tracker ingestion function
 * (calls 0x0676905A to read 0x08D0E488 and populates 0x090C74C4 [4 groups x 10 boxes])!
 * Previously returning early without calling 0x06702382 discarded ALL our trained AI model's
 * detections before Panasonic's AF tracker & 0x066F9BE0 focus-window builder ever saw them!
 * Now we ALWAYS invoke 0x06702382 so our CEVA-XM4 AI boxes enter 0x090C74C4 and drive real AF,
 * and THEN clear ONLY the separate stock hardware ISP face buffer (0x090C714C via 0x06703234)! */
static void af_hw_face_guard_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    ((void (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_HW_FACE_TGT | 1u))(r0, r1, r2, r3);
    if (g_af_cdnn_prof > 0u) {
        ((void (*)(void))(uintptr_t)(AF_HW_FACE_CLR_FN | 1u))();
        g_af_hits++;
    }
}

/* Hook 6f (0x06702C6A & 0x06702E00 -> 0x066FAF5E): AF Focus-Area Takeover Gate!
 * Disassembly-verified: BOTH 0x06702C6A (drives 0x066F9BE0 focus-window builder) AND
 * 0x06702E00 (publishes AF controller subject-takeover status byte [r4+5]) call 0x066FAF5E.
 * Stock firmware returns 0 outside Face/Eye Detect (mode 8) or Tracking (mode 25).
 * When our custom AI model (or Tap-to-Track) has an active subject and camera is in AF (not MF),
 * allow our AI subject box to genuinely take over the AF focus area! */
#define AF_SUBJ_TAKEOVER_BL   0x06702C6Au /* bl 0x066FAF5E (focus-window builder gate) */
#define AF_SUBJ_TAKEOVER2_BL  0x06702E00u /* bl 0x066FAF5E (AF controller status flag) */
#define AF_SUBJ_TAKEOVER_TGT  0x066FAF5Eu
#define AF_SNG_MODEL_EN_VA    0x08AA7B70u /* u8: stock 2-class single-human flash model submit flag */
#define AF_AF_MODE_VA         0x08CC1818u /* 0=AFS, 1=AFC, 2=MF */

static uint8_t g_saved_sng_en = 0u;
static uint8_t g_sng_en_saved = 0u;

static uint32_t af_subj_takeover_hook(const uint8_t *af_cfg, const uint8_t *af_st) {
    uint32_t stock_ok = ((uint32_t (*)(const uint8_t *, const uint8_t *))(uintptr_t)(AF_SUBJ_TAKEOVER_TGT | 1u))(af_cfg, af_st);
    if (stock_ok) return 1u;
    if ((g_af_cdnn_prof > 0u && g_ai_snap_cnt > 0u) || g_trk_active) {
        /* Respect MF mode and internal AF pause/busy guards (0x090C7AA2, 0x090C5D30+0x620, af_cfg[0x67]==3) */
        if (*(const volatile uint8_t *)(uintptr_t)AF_AF_MODE_VA == 2u) return 0u;
        if (*(const volatile uint8_t *)(uintptr_t)0x090C7AA2u != 0u) return 0u;
        if (*(const volatile uint32_t *)(uintptr_t)(0x090C5D30u + 0x620u) != 0u) return 0u;
        if (af_cfg && af_cfg[0x67] == 3u) return 0u;
        g_af_hits++;
        return 1u;
    }
    return 0u;
}

/* Hook 6d (7 call sites of 0x06703208): Auto-enable full 4-group CDNN consumption inside 0x06702382
 * & 0x066F9BE0 whenever ANY custom AI profile OR arbitrary Tap-to-Track is active!
 * (Returning 0 causes 0x06702478 -> 0x06702574 to zero out ALL 4 groups in 0x090C74C4!) */
static uint32_t af_animal_en_hook(const void *cfg) {
    if (g_trk_active || g_af_cdnn_prof > 0u) {
        return 1u;
    }
    return ((uint32_t (*)(const void *))(uintptr_t)(AF_ANM_EN_TGT | 1u))(cfg);
}

static void paf_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_AF_SUBJ);
    api->hook_rollback_module(MOD_ID_P_AF_AFS);
    api->hook_rollback_module(MOD_ID_P_AF_CDNN);
    api->hook_rollback_module(MOD_ID_P_AF_CTRL);
    g_af_mode        = 0u;
    g_af_damp_lvl    = 0u;
    g_af_cdnn_prof   = 0u;
    g_af_slot_mask   = 0x3Fu;
    g_af_afs_mode    = 0u;
    g_af_touch_track = 0u;
    g_prev_dir       = 0;
    g_rev_streak     = 0u;
    g_uni_streak     = 0u;
    g_enc_hist_cnt   = 0u;
    g_s4_had_subj    = 0u;
    g_s4_force_wake  = 0u;
    g_sel_active     = 0u;
    g_trk_active     = 0u;
    g_trk_pending    = 0u;
    g_ai_snap_cnt    = 0u;
    if (g_sng_en_saved) {
        *(volatile uint8_t *)(uintptr_t)AF_SNG_MODEL_EN_VA = g_saved_sng_en;
        g_sng_en_saved = 0u;
    }
    volatile S5AfLiveBus *bus = af_live_bus();
    bus->box_cnt    = 0u;
    bus->mode_state = 0u;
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

    g_af_mode        = st->af_enhance_mode;
    g_af_damp_lvl    = st->af_damping_lvl;
    g_af_cdnn_prof   = (st->af_cdnn_sd_en < 11u) ? st->af_cdnn_sd_en : 0u;
    g_af_slot_mask   = k_subj_slot_mask[g_af_cdnn_prof];
    g_af_afs_mode    = st->af_afs_mode;
    g_af_touch_track = (st->af_touch_track_en < 3u) ? st->af_touch_track_en : 0u;

    uint32_t active_mask = 0u;
    if (g_af_mode > 0u) {
        paf_try_hook_bl(api, MOD_ID_P_AF_CTRL, AF_S2_WOBBLE_BL, AF_S2_WOBBLE_TGT, (uint32_t)(uintptr_t)&af_s2_wobble_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_CTRL, AF_S2_HIST_BL,   AF_S2_HIST_TGT,   (uint32_t)(uintptr_t)&af_s2_hist_hook);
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

    if (g_af_afs_mode > 0u) {
        if (g_af_mode == 0u) {
            paf_try_hook_bl(api, MOD_ID_P_AF_AFS, AF_S3_MOTOR_BL, AF_S3_MOTOR_TGT, (uint32_t)(uintptr_t)&af_s3_motor_hook);
        }
        paf_try_hook_bl(api, MOD_ID_P_AF_AFS, AF_AFS_STEP_BL, AF_S3_MOTOR_TGT, (uint32_t)(uintptr_t)&af_afs_step_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_AFS, AF_AFS_CONF_BL, AF_AFS_CONF_TGT, (uint32_t)(uintptr_t)&af_afs_confirm_hook);
        active_mask |= (1u << 2);
    }

    if (g_af_cdnn_prof > 0u || g_af_touch_track > 0u) {
        volatile S5AfLiveBus *bus = af_live_bus();
        bus->magic    = S5_AF_LIVE_MAGIC;
        bus->img_w    = 384u;
        bus->img_h    = 256u;
        bus->pack_idx = k_subj_pack_idx[g_af_cdnn_prof];
        bus->box_cnt  = 0u;
        bus->mode_state = 0u;

        if (g_af_cdnn_prof > 0u && k_subj_pack_idx[g_af_cdnn_prof] > 0u) {
            paf_try_hook_bl(api, MOD_ID_P_AF_CDNN, AF_CDNN_MULTI_BL, AF_CDNN_LOAD_TGT, (uint32_t)(uintptr_t)&af_cdnn_load_hook);
            paf_try_hook_bl(api, MOD_ID_P_AF_CDNN, AF_CDNN_SNG_BL,   AF_CDNN_LOAD_TGT, (uint32_t)(uintptr_t)&af_cdnn_load_hook);
            active_mask |= (1u << 1);
        }
        /* Hot-swap live 4 MiB CEVA-XM4 model buffer in-place whenever selected AI pack changes! */
        af_cdnn_hot_reload_if_needed(k_subj_pack_idx[g_af_cdnn_prof]);
        /* Install 6-bit subject router + multi-subject touch select + live OSD bus publisher */
        paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_DSP_OUT_BL, AF_DSP_OUT_TGT, (uint32_t)(uintptr_t)&af_dsp_out_filter_hook);
        if (g_af_cdnn_prof > 0u) {
            paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_HW_FACE_BL, AF_HW_FACE_TGT, (uint32_t)(uintptr_t)&af_hw_face_guard_hook);
            /* Disable stock 2-class single-human flash model so ONLY our custom AI model runs */
            if (!g_sng_en_saved) {
                g_saved_sng_en = *(const volatile uint8_t *)(uintptr_t)AF_SNG_MODEL_EN_VA;
                g_sng_en_saved = 1u;
            }
            *(volatile uint8_t *)(uintptr_t)AF_SNG_MODEL_EN_VA = 0u;
        }
        /* Allow custom AI / Tap-to-Track detections to genuinely take over the AF focus area (BOTH callsites!) */
        paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_SUBJ_TAKEOVER_BL,  AF_SUBJ_TAKEOVER_TGT, (uint32_t)(uintptr_t)&af_subj_takeover_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_SUBJ_TAKEOVER2_BL, AF_SUBJ_TAKEOVER_TGT, (uint32_t)(uintptr_t)&af_subj_takeover_hook);
        for (uint32_t i = 0u; i < 7u; ++i) {
            paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, k_anm_en_sites[i], AF_ANM_EN_TGT, (uint32_t)(uintptr_t)&af_animal_en_hook);
        }
        if (g_af_touch_track == 2u) {
            /* Install live Y-plane frame observer for arbitrary Tap-to-Track auto-extent & visual tracking */
            paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_DSP_SUBMIT_BL, AF_DSP_SUBMIT_TGT, (uint32_t)(uintptr_t)&af_dsp_submit_hook);
            active_mask |= (1u << 4);
        }
        active_mask |= (1u << 3);
    } else {
        /* Switched back to Stock (0) -> restore stock flash model into live buffer if custom pack was loaded */
        af_cdnn_hot_reload_if_needed(0u);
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
            af_cdnn_hot_reload_if_needed(0u);
            api->report_status(S5_PID_AF, S5_PSTAT_IDLE_OFF, 0u, g_af_hits, 0u, g_af_damped_cnt, g_af_cdnn_loaded);
            return 1;
        case S5_PCMD_TICK:
            return 1;
        default:
            return 1;
    }
}
