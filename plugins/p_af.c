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

/* Freestanding ARM EABI helpers for compiler-synthesized struct copies in standalone .S5P */
void __aeabi_memcpy(void *dst, const void *src, uint32_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) *d++ = *s++;
}
void __aeabi_memcpy4(void *dst, const void *src, uint32_t n) { __aeabi_memcpy(dst, src, n); }
void __aeabi_memset(void *dst, uint32_t n, int c) {
    uint8_t *d = (uint8_t *)dst;
    while (n--) *d++ = (uint8_t)c;
}
void __aeabi_memclr(void *dst, uint32_t n) { __aeabi_memset(dst, n, 0); }
void __aeabi_memclr4(void *dst, uint32_t n) { __aeabi_memset(dst, n, 0); }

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
#define AF_S3_MOTOR_BL      0x066115DEu /* bl 0x0661139A: shared tail call for LENS_CMD 0x1C..0x22 (filter r0==0x1D!) */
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
#define AF_MOTOR_ENC_VA     0x090C61E0u /* s32 verified snapshot of 0x06661248() live focus motor pos (was unverified 0x090C6134!) */
#define AF_CDNN_BOX_VA      0x090C663Cu /* u32 x1,y1,x2,y2 (+0x00..+0x0F), u8 attr (+0x10), u8 status (+0x11: 2=LOCKED) */
#define AF_CDNN_BOX_ATTR_VA 0x090C664Cu /* u8: subject attribute byte */
#define AF_CDNN_BOX_STAT_VA 0x090C664Du /* u8: 0=invalid, 1=secondary, 2=primary locked target (checked by 0x0661DD3E/DE0E!) */
#define AF_CDNN_REF_W_VA    0x090C6678u /* u16: 0x090C5D30 + 0x948 CDNN reference width */
#define AF_CDNN_REF_H_VA    0x090C667Au /* u16: 0x090C5D30 + 0x94A CDNN reference height */
#define AF_FACE_CH1_BASE_VA 0x090C64C4u /* 15 slots x 24B stock HW face channel (status @ +0x14 = 0x090C64D8) */
#define AF_HW_FACE_BUF1_VA  0x090C714Cu /* 0x124 B primary HW face buffer (stock 0x06703234 target) */
#define AF_HW_FACE_BUF2_VA  0x090C7270u /* 0x4DC B secondary HW face buffer (stock 0x0670323E target) */
#define AF_HW_FACE_OSD_CNT  0x08C9ADF8u /* u16: 0x08C9A198 + 0xC60 stock OSD face box count */
#define AF_VID_SPD_MENU_VA  0x090C941Fu /* u8 0..10 (-5..+5) */

/* CDNN SD model streaming + CEVA-XM4 DSP stop/start + ARM 6-bit Subject Category Router hooks (ALL > 0x064759BE) */
#define AF_CDNN_MULTI_BL    0x067E077Au
#define AF_CDNN_SNG_BL      0x067E07A6u
#define AF_CDNN_LOAD_TGT    0x068099B6u
#define AF_CDNN_MAGIC       0x4E4E4443u /* "CDNN" */
#define AF_CDNN_MAX_BYTES   0x00400000u /* 4 MiB */
#define AF_CEVA_IS_RUN_FN   0x067977B6u /* u8 (void): returns [0x08D30E54] */
#define AF_CEVA_STOP_FN     0x067977BCu /* u32 (void): locked IPC cmd 3 stop CEVA-XM4 */
#define AF_CEVA_START_FN    0x067976FAu /* u32 (void): locked IPC cmd 0 start CEVA-XM4 & reload *(0x08AA7AE4) */

#define AF_DSP_OUT_BL       0x067F3720u /* bl 0x06768D60: 40x16B DSP dets -> ARM router */
#define AF_DSP_OUT_TGT      0x06768D60u
#define AF_DSP_SUBMIT_BL    0x067F380Cu /* bl 0x0673CB54: live YUV frame submit -> CEVA-XM4 DSP */
#define AF_DSP_SUBMIT_TGT   0x0673CB54u
#define AF_PIPE2_SUBMIT_BL  0x067F3938u /* bl 0x0678714C: stock HW ISP detection pipe 2 (mailbox 0x810C) */
#define AF_PIPE2_SUBMIT_TGT 0x0678714Cu
#define AF_HW_FACE_FETCH_BL 0x067027BCu /* bl 0x0677230A: stock HW ISP face/eye fetch into 0x08C41F68 */
#define AF_HW_FACE_FETCH_TG 0x0677230Au
#define AF_HW_FACE_BL       0x06702BA0u /* bl 0x06702382: CEVA-XM4 CDNN -> 0x090C74C4 ingestion */
#define AF_HW_FACE_TGT      0x06702382u
#define AF_HW_FACE_CLR_FN   0x06703234u /* memset(0x090C714C, 0, 0x124) */
#define AF_FOCUS_WIN_BL     0x06702CBEu /* bl 0x066F9BE0: Focus-Window Builder -> writes 0x090C663C & +0x11=2 */
#define AF_FOCUS_WIN_TGT    0x066F9BE0u
#define AF_AREA_EN_BL1      0x06701836u /* bl 0x064A1AB4: Tracking mode subject tracker gate */
#define AF_AREA_EN_BL2      0x06701856u /* bl 0x064A1AB4: 1-Area+/Zone+ subject tracker gate */
#define AF_AREA_EN_BL3      0x0661DDF2u /* bl 0x064A1AB4: AF engine subject ROI takeover gate */
#define AF_AREA_EN_TGT      0x064A1AB4u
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
 *   0=Stock(NAND 0x3F), 1=All(ALL_SUBJECTS 0x3F), 2=Human/Eye(HUMAN_EYE 0x3F; fallback SMALL_EYE/ALL 0x03),
 *   3=Animal/Pet(WILDLIFE 0x0C pure mammal+cat), 4=Bird Only(WILDLIFE 0x30),
 *   5=All Vehicles(VEHICLE 0x3C), 6=Car/Bus(0x04), 7=Moto/Bike(0x08),
 *   8=Airplane(0x10), 9=Train(0x20), 10=Small-Eye(SMALL_EYE 0x3F) */
static const uint8_t k_subj_slot_mask[11] = {
    0x3Fu, 0x3Fu, 0x3Fu, 0x0Cu, 0x30u, 0x3Cu, 0x04u, 0x08u, 0x10u, 0x20u, 0x3Fu
};
/* Pack index: 0=stock NAND, 1=ALL_SUBJECTS, 2=SMALL_EYE, 3=VEHICLE, 4=WILDLIFE, 5=HUMAN_EYE */
static const uint8_t k_subj_pack_idx[11] = {
    0u, 1u, 5u, 4u, 4u, 3u, 3u, 3u, 3u, 3u, 2u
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
static uint32_t g_af_filt_hits   = 0u;
static uint32_t g_af_lidar_hits  = 0u;
static volatile uint8_t g_cdnn_loading = 0u;

/* ---- Unified Sticky Subject Lock + Fixed-Point One-Euro + Occlusion Memory (Auto & Touch!) ---- */
#define AF_LOCK_IDLE        0u
#define AF_LOCK_ACTIVE      1u
#define AF_LOCK_COAST       2u
#define AF_COAST_MAX_MS     1000u /* 1.0s occlusion / brief-exit memory window */
#define AF_COAST_MAX_FRAMES 32u   /* Fallback frame cap when 1kHz timer is static (e.g. QEMU) */
#define AF_COAST_AF_HOLD_MS 350u  /* Keep feeding memory box to AF engine for first 350ms to prevent hunting */
#define AF_COAST_AF_HOLD_FR 11u   /* Frame-based hold fallback (~350ms @ 30fps) */
#define AF_SWITCH_MARGIN_U8 38u   /* Challenger must beat locked target by +0.15 (+38/255) ... */
#define AF_SWITCH_STREAK    10u   /* ... for 10 consecutive frames (~330ms) before auto-switching */

static uint8_t  g_lock_state     = AF_LOCK_IDLE;
static uint8_t  g_lock_user      = 0u; /* 1=user-tapped subject (never auto-switched) */
static uint8_t  g_lock_cls       = 0u;
static uint8_t  g_lock_grp       = 2u;
static uint8_t  g_lock_conf_u8   = 0u;
static uint8_t  g_bt_active      = 0u;
static uint8_t  g_bt_cls         = 0u;
static uint8_t  g_bt_age         = 0u;
static uint8_t  g_bt_coast       = 0u;
static uint32_t g_lock_last_ts   = 0u;
static int32_t  g_oe_cx_q8       = 0;
static int32_t  g_oe_cy_q8       = 0;
static int32_t  g_oe_vx_q8       = 0;
static int32_t  g_oe_vy_q8       = 0;
static int32_t  g_oe_w_q8        = 0;
static int32_t  g_oe_h_q8        = 0;
static uint16_t g_bt_w           = 0u;
static uint16_t g_bt_h           = 0u;
static uint16_t g_lock_sm_x1     = 0u; /* Smoothed locked box in (g_live_img_w, g_live_img_h) coords */
static uint16_t g_lock_sm_y1     = 0u;
static uint16_t g_lock_sm_x2     = 0u;
static uint16_t g_lock_sm_y2     = 0u;
static uint8_t  g_lock_af_valid  = 0u; /* 1 when Focus-Window Builder hook should inject g_lock_sm_* into 0x090C663C */
static uint8_t  g_chal_streak    = 0u; /* Consecutive frames a much stronger challenger beat locked subject */
static uint16_t g_chal_cx        = 0u;
static uint16_t g_chal_cy        = 0u;
static uint8_t  g_chal_cls       = 0u;
static uint32_t g_af_inject_hits = 0u; /* Real 0x066F9BE0 -> 0x090C663C AF focus takeover injections */
static uint32_t g_af_hwface_blk  = 0u; /* Stock HW ISP face detections suppressed */
static int32_t  g_trk_ow         = 384;
static int32_t  g_trk_iw         = 384;
static int32_t  g_trk_ih         = 256;
static int32_t  g_trk_oh         = 256;

/* ---- Integrated LidarEye (PR #146 HW-verified, ZERO EEPROM writes!) ---- */
#define VA_EEP_OW_S5D_FLAG        0x062B5C00u /* u16: 1=S5, 2=S5D */
#define VA_EEP_FIX_MFG            0x0631C000u
#define VA_EEP_FIX_MODEL          0x0631C020u
#define VA_CAM_CTL_DISPATCH       0x065D2710u
#define VA_PB5_LIDAR_CALLSITE     0x07F6163Eu
#define PB5_LIDAR_CALLSITE_STOCK  0xFB13F7FFu
#define VA_PB5_LIDAR_FUNC         0x07F60C68u
#define PB5_LIDAR_FUNC_STOCK      0x43F0E92Du
#define VA_PB5_LIDAR_GATE_BL      0x07F60C80u
#define PB5_LIDAR_GATE_BL_STOCK   0xD7E8F7B0u
#define VA_PB5_LIDAR_LIT_FLAG     0x07F60F54u
#define VA_PB5_LIDAR_LIT_NEG31    0x07F60F58u
#define MOD_ID_P_AF_LIDAR         25u

static const uint8_t k_shadow_s5d_blk[64] __attribute__((aligned(4))) = {
    'P','a','n','a','s','o','n','i','c',0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    'D','C','-','S','5','D',0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
};
static const struct { uint32_t lit_va; uint32_t stock_val; uint32_t blk_off; } k_lidar_lits[5] = {
    { 0x07F70134u, VA_EEP_FIX_MFG,   0x00u },
    { 0x07F74174u, VA_EEP_FIX_MODEL, 0x20u },
    { 0x07F80768u, VA_EEP_FIX_MODEL, 0x20u },
    { 0x07F80C5Cu, VA_EEP_FIX_MODEL, 0x20u },
    { 0x07F810A0u, VA_EEP_FIX_MODEL, 0x20u },
};
static uint8_t  g_lidar_en        = 0u;
static uint8_t  g_lidar_hooked    = 0u;
static uint8_t  g_lidar_spoofed   = 0u;
static uint32_t g_lidar_hits      = 0u;
static uint32_t g_lidar_errs      = 0u;

/* ---- Integrated MF Magnify Assist (mfasst) ---- */
#define MF_KEY_MSG_FN             0x06642D22u
#define MF_KEY_LATCHED_PKT        0x08CA967Cu
#define MF_LENS_MOUNTED_VA        0x090C66D4u /* 0 = manual lens */
#define MF_FOCUS_MODE_VA          0x08CC1818u /* 0=AFS, 1=AFC, 2=MF (0x08CC84E2/0x08AA0CBF were LCD flip!) */
#define MF_DISP_MODE_VA           0x08AA0CA7u /* 2 = Playback */
#define MF_JOY_CENTER_BIT         0x00000010u /* bank B2 */

static uint8_t  g_mfasst_en       = 0u;
static uint8_t  g_mfasst_mf_gate  = 1u;
static uint8_t  g_mf_prev_s1      = 0u;
static uint8_t  g_mf_pulse_state  = 0u; /* 0=idle, 1=pressed awaiting 60ms release */
static uint32_t g_mf_pulse_ts     = 0u;
static uint32_t g_mf_last_poll_ts = 0u;

static inline uint32_t af_abs32(int32_t v) { return (v < 0) ? (uint32_t)(-v) : (uint32_t)v; }

/* Zero-VFP IEEE-754 float32 [0.0, 1.0] -> uint8_t confidence [0..255] */
static uint8_t af_f32_to_conf_u8(uint32_t bits) {
    if (bits == 0u || bits >= 0x7F800000u) return 0u;
    int32_t exp = (int32_t)((bits >> 23) & 0xFFu) - 127;
    if (exp >= 0) return 255u;
    if (exp < -8) return 0u;
    uint32_t mant = (bits & 0x7FFFFFu) | 0x800000u; /* Q23 */
    uint32_t val = mant >> (uint32_t)(15 - exp);    /* scaled to 0..256 */
    return (val > 255u) ? 255u : (uint8_t)val;
}

/* Compute IoU * 256 between two boxes using pure integer math */
static uint32_t af_iou_q8(int32_t ax1, int32_t ay1, int32_t ax2, int32_t ay2,
                          int32_t bx1, int32_t by1, int32_t bx2, int32_t by2) {
    int32_t ix1 = (ax1 > bx1) ? ax1 : bx1;
    int32_t iy1 = (ay1 > by1) ? ay1 : by1;
    int32_t ix2 = (ax2 < bx2) ? ax2 : bx2;
    int32_t iy2 = (ay2 < by2) ? ay2 : by2;
    if (ix2 <= ix1 || iy2 <= iy1) return 0u;
    uint32_t inter = (uint32_t)(ix2 - ix1) * (uint32_t)(iy2 - iy1);
    uint32_t aa = (uint32_t)((ax2 > ax1) ? (ax2 - ax1) : 0) * (uint32_t)((ay2 > ay1) ? (ay2 - ay1) : 0);
    uint32_t ab = (uint32_t)((bx2 > bx1) ? (bx2 - bx1) : 0) * (uint32_t)((by2 > by1) ? (by2 - by1) : 0);
    uint32_t uni = aa + ab - inter;
    return uni ? ((inter << 8) / uni) : 0u;
}

static uint32_t af_rd32_half(uint32_t va) {
    return (uint32_t)mod_read_u16(va) | ((uint32_t)mod_read_u16(va + 2u) << 16);
}

static int lidar_pb5_anchors_ok(void) {
    return (af_rd32_half(VA_PB5_LIDAR_FUNC)      == PB5_LIDAR_FUNC_STOCK &&
            af_rd32_half(VA_PB5_LIDAR_GATE_BL)   == PB5_LIDAR_GATE_BL_STOCK &&
            af_rd32_half(VA_PB5_LIDAR_LIT_FLAG)  == VA_EEP_OW_S5D_FLAG &&
            af_rd32_half(VA_PB5_LIDAR_LIT_NEG31) == 0xFCFEFFCFu);
}

static void lidar_apply_shadow_spoof(int enable) {
    if (!lidar_pb5_anchors_ok()) { g_lidar_spoofed = 0u; return; }
    for (uint32_t i = 0u; i < 5u; ++i) {
        uint32_t cur  = af_rd32_half(k_lidar_lits[i].lit_va);
        uint32_t fake = (uint32_t)(uintptr_t)&k_shadow_s5d_blk[k_lidar_lits[i].blk_off];
        if (cur != k_lidar_lits[i].stock_val && cur != fake) return;
    }
    if (enable && g_af_api && g_af_api->dcache_clean_inv)
        g_af_api->dcache_clean_inv((uint32_t)(uintptr_t)k_shadow_s5d_blk, sizeof(k_shadow_s5d_blk));
    for (uint32_t i = 0u; i < 5u; ++i) {
        uint32_t target = enable ? (uint32_t)(uintptr_t)&k_shadow_s5d_blk[k_lidar_lits[i].blk_off]
                                 : k_lidar_lits[i].stock_val;
        mod_write_u32_dual(k_lidar_lits[i].lit_va, target);
    }
    g_lidar_spoofed = enable ? 1u : 0u;
}

static int lidar_ptp_hook(uint32_t ptp_id, const uint8_t *payload, uint32_t payload_len) {
    if (!g_lidar_en)
        return ((int (*)(uint32_t, const uint8_t *, uint32_t))(uintptr_t)(VA_PB5_LIDAR_FUNC | 1u))(ptp_id, payload, payload_len);
    uint32_t cmd_id = 0u, need = 0u;
    if (ptp_id == 0x03010031u)      { cmd_id = 0x68u; need = 4u; }
    else if (ptp_id == 0x03010032u) { cmd_id = 0x69u; need = 8u; }
    else return ((int (*)(uint32_t, const uint8_t *, uint32_t))(uintptr_t)(VA_PB5_LIDAR_FUNC | 1u))(ptp_id, payload, payload_len);
    if (!payload || payload_len < need) { g_lidar_errs++; return 0; }

    uint32_t raw_p0 = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8) |
                      ((uint32_t)payload[2] << 16) | ((uint32_t)payload[3] << 24);
    uint32_t params[2] = { raw_p0, 0u };
    S5V12ExtState *ext = g_af_api ? (S5V12ExtState *)g_af_api->ext_state : 0;
    if (need == 8u) {
        params[1] = (uint32_t)payload[4] | ((uint32_t)payload[5] << 8) |
                    ((uint32_t)payload[6] << 16) | ((uint32_t)payload[7] << 24);
    } else if (ext && ext->magic == S5_V12_EXT_MAGIC && ext->lidar_offset != 0) {
        int32_t off = ext->lidar_offset;
        if (off < -1000) off = -1000;
        if (off > 1000)  off = 1000;
        int64_t adj = (int64_t)raw_p0 + (int64_t)off;
        if (adj < 1) adj = 1;
        if (adj > 0xFFFFFFFFLL) adj = 0xFFFFFFFFLL;
        params[0] = (uint32_t)adj;
    }
    uint32_t hdr[2] = { 4u, cmd_id };
    int rc = ((int (*)(const uint32_t *, const void *, uint32_t))(uintptr_t)(VA_CAM_CTL_DISPATCH | 1u))(hdr, params, need);
    g_lidar_hits++;
    if (ext && ext->magic == S5_V12_EXT_MAGIC) {
        ext->lidar_pkt_hits = g_lidar_hits;
        ext->lidar_pkt_errs = g_lidar_errs;
        ext->lidar_last_raw = raw_p0;
        ext->lidar_last_adj = params[0];
    }
    return (rc == 0) ? 1 : 0;
}

static void lidar_try_mount(const S5CoreApi *api) {
    if (!g_lidar_en || !api) return;
    if (!lidar_pb5_anchors_ok()) return;
    if (!g_lidar_hooked && af_rd32_half(VA_PB5_LIDAR_CALLSITE) == PB5_LIDAR_CALLSITE_STOCK) {
        if (api->hook_patch_bl(MOD_ID_P_AF_LIDAR, VA_PB5_LIDAR_CALLSITE, (uint32_t)(uintptr_t)&lidar_ptp_hook))
            g_lidar_hooked = 1u;
    }
    if (!g_lidar_spoofed) lidar_apply_shadow_spoof(1);
}

static void mfasst_send_joy_center(int press) {
    if (mod_read_u16(MF_KEY_MSG_FN) == 0u) return;
    uint32_t pkt[0x58u / 4u];
    const volatile uint32_t *lat = (const volatile uint32_t *)(uintptr_t)MF_KEY_LATCHED_PKT;
    for (uint32_t i = 0u; i < 0x58u / 4u; ++i) pkt[i] = lat[i];
    /* Clear stale trig/rep/rel edge words across all 3 banks + touch + dial deltas! */
    for (uint32_t i = 0u; i < 3u; ++i) {
        pkt[i * 4u + 1u] = 0u;
        pkt[i * 4u + 2u] = 0u;
        pkt[i * 4u + 3u] = 0u;
    }
    pkt[19] = 0u;
    uint8_t *pb = (uint8_t *)pkt;
    pb[0x3Fu] = 0u; pb[0x41u] = 0u; pb[0x42u] = 0u;
    /* Bank B2 (base = 2 * 4 = 8): held=[8], trig=[9], rel=[11] */
    if (press) { pkt[8] |= MF_JOY_CENTER_BIT; pkt[9] |= MF_JOY_CENTER_BIT; }
    else       { pkt[8] &= ~MF_JOY_CENTER_BIT; pkt[11] |= MF_JOY_CENTER_BIT; }
    ((void (*)(uint32_t, const uint32_t *))(uintptr_t)(MF_KEY_MSG_FN | 1u))(0u, pkt);
}

static void mfasst_poll_tick(void) {
    if (!g_mfasst_en) return;
    uint32_t now = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;
    if (g_mf_pulse_state == 1u && (uint32_t)(now - g_mf_pulse_ts) >= 60u) {
        mfasst_send_joy_center(0);
        g_mf_pulse_state = 0u;
    }
    if ((uint32_t)(now - g_mf_last_poll_ts) < 20u) return;
    g_mf_last_poll_ts = now;
    if (*(const volatile uint8_t *)(uintptr_t)MF_DISP_MODE_VA == 2u) return;
    if (*(const volatile uint8_t *)(uintptr_t)MF_LENS_MOUNTED_VA != 0u) return; /* manual lenses only */
    if (g_mfasst_mf_gate && *(const volatile uint8_t *)(uintptr_t)MF_FOCUS_MODE_VA != 2u) return;
    uint8_t s1 = (*(const volatile uint32_t *)(uintptr_t)AF_HALF_SHUTTER_VA != 0u) ? 1u : 0u;
    if (s1 && !g_mf_prev_s1 && g_mf_pulse_state == 0u) {
        mfasst_send_joy_center(1);
        g_mf_pulse_state = 1u;
        g_mf_pulse_ts = now;
        g_af_hits++;
    }
    g_mf_prev_s1 = s1;
}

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
        /* Default 3 consecutive unidirectional votes -> zero-latency release (tunable 2/3/4 via optional AFTUNE.S5P) */
        uint8_t req_votes = 3u;
        if (g_af_api && g_af_api->ext_state) {
            const volatile S5V12ExtState *ex = (const volatile S5V12ExtState *)g_af_api->ext_state;
            if (ex->magic == S5_V12_EXT_MAGIC && ex->af_tune_active) {
                req_votes = (ex->af_tune_vote_lvl == 0u) ? 2u : (ex->af_tune_vote_lvl >= 2u ? 4u : 3u);
            }
        }
        if (g_uni_streak >= req_votes) g_rev_streak = 0u;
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
    uint32_t now_s3 = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;
    /* Reset peak/DFD state if stock firmware entered State-3 directly without our promote hook */
    if (g_s3_start_ts == 0u || (uint32_t)(now_s3 - g_s3_start_ts) > 3000u) {
        g_s3_start_ts = now_s3;
        g_s3_start_enc = *(const volatile int32_t *)(uintptr_t)AF_MOTOR_ENC_VA;
        g_s3_peak_sharp = 0u;
        g_s3_dfd_revives = 0u;
        g_s3_past_peak = 0u;
    }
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
    /* 0x066115DE is shared by LENS_CMD 0x1C..0x22; only mutate speed (0x090C60CC) for 0x1D! */
    if (r0 != 0x1Du) {
        return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_S3_MOTOR_TGT | 1u))(r0, r1, r2, r3);
    }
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
                /* Multi-phase kinematic braking: near peak / terminal approach */
                uint32_t brake_q8 = g_s3_past_peak ? 128u : (rem < 20u ? 116u : 154u);
                uint32_t braked = (spd * brake_q8) >> 8;
                *p_spd = braked ? braked : 1u;
            } else if (rem < 120u) {
                /* Mid-phase smooth deceleration (prevents oscillation across peak) */
                uint32_t braked = (spd * 212u) >> 8;
                *p_spd = braked ? braked : 1u;
            } else if (menu_spd >= 9u && rem > 240u && (g_af_mode == 2u || g_af_mode == 3u)) {
                /* Unlock Panasonic stock +4/+5 speed plateau (2200 cap) at long defocus travel;
                 * boost slightly when fresh LiDAR distance prior is active! */
                S5V12ExtState *ext = g_af_api ? (S5V12ExtState *)g_af_api->ext_state : 0;
                uint32_t scale = (menu_spd == 10u) ? 346u : 302u;
                if (ext && ext->magic == S5_V12_EXT_MAGIC && ext->lidar_en && ext->lidar_last_adj > 0u) {
                    scale += 16u;
                    g_af_lidar_hits++;
                    ext->af_lidar_assists = g_af_lidar_hits;
                }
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
        /* Disassembly-verified 0x066FA1E0..232 layout: 4x u32 (x1,y1,x2,y2), u8 attr (+0x10), u8 status (+0x11: 2=LOCKED) */
        volatile uint32_t *box = (volatile uint32_t *)(uintptr_t)AF_CDNN_BOX_VA;
        uint32_t x1 = box[0], y1 = box[1], x2 = box[2], y2 = box[3];
        uint8_t valid = *(const volatile uint8_t *)(uintptr_t)AF_CDNN_BOX_STAT_VA;
        uint32_t now  = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;
        g_s4_force_wake = 0u;

        if (valid >= 1u && x2 > x1 && y2 > y1 && x2 <= 4096u && y2 <= 4096u) {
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
                if (vel < 24u && sm_cx >= hw && sm_cy >= hh &&
                    (uint32_t)(sm_cx + hw) <= 4096u && (uint32_t)(sm_cy + hh) <= 4096u) {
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

static uint8_t g_loaded_pack_idx = 0u; /* 0=stock flash, 1=ALL, 2=SMALL_EYE, 3=VEHICLE, 4=WILDLIFE, 5=HUMAN_EYE */
static uint8_t g_wanted_pack_idx = 0u; /* Cached request to avoid re-scanning SD when fallback active */

static int af_validate_cdnn_file_hdr(const char *path, uint16_t exp_cls) {
    uint8_t hdr[64];
    uint32_t got = 0u;
    if (!g_af_api || !path) return 0;
    if (!g_af_api->fs_read_file(path, hdr, sizeof(hdr), &got) || got < 64u) return 0;
    uint32_t magic       = *(const volatile uint32_t *)(const void *)hdr;
    uint32_t scratch_req = *(const volatile uint32_t *)(const void *)(hdr + 12u);
    uint16_t ncls        = *(const volatile uint16_t *)(const void *)(hdr + 16u);
    return (magic == AF_CDNN_MAGIC && scratch_req <= 0x01D08000u && ncls == exp_cls) ? 1 : 0;
}

static int af_stream_pack_into_buf(uint8_t pidx, uint8_t *dst, uint32_t max_len, uint16_t exp_cls, int is_sng) {
    if (!g_af_api || !dst || max_len < 64u || pidx == 0u) return 0;
    static const char *const k_multi_a[5] = {
        "A:\\S5_AF\\ALL_SUBJECTS.BIN",
        "A:\\S5_AF\\SMALL_EYE.BIN",
        "A:\\S5_AF\\VEHICLE.BIN",
        "A:\\S5_AF\\WILDLIFE.BIN",
        "A:\\S5_AF\\HUMAN_EYE.BIN",
    };
    static const char *const k_multi_b[5] = {
        "B:\\S5_AF\\ALL_SUBJECTS.BIN",
        "B:\\S5_AF\\SMALL_EYE.BIN",
        "B:\\S5_AF\\VEHICLE.BIN",
        "B:\\S5_AF\\WILDLIFE.BIN",
        "B:\\S5_AF\\HUMAN_EYE.BIN",
    };
    uint32_t cap = (max_len > AF_CDNN_MAX_BYTES) ? AF_CDNN_MAX_BYTES : max_len;
    uint8_t actual_pidx = (pidx <= 5u) ? pidx : 1u;
    const char *chosen = 0;

    /* Pre-verify 64B header BEFORE touching live 4 MiB DSP buffer (prevents corrupting live model!) */
    if (is_sng) {
        if (af_validate_cdnn_file_hdr("A:\\S5_AF_SNG.BIN", exp_cls)) chosen = "A:\\S5_AF_SNG.BIN";
        else if (af_validate_cdnn_file_hdr("B:\\S5_AF_SNG.BIN", exp_cls)) chosen = "B:\\S5_AF_SNG.BIN";
    } else {
        if (af_validate_cdnn_file_hdr(k_multi_a[actual_pidx - 1u], exp_cls)) chosen = k_multi_a[actual_pidx - 1u];
        else if (af_validate_cdnn_file_hdr(k_multi_b[actual_pidx - 1u], exp_cls)) chosen = k_multi_b[actual_pidx - 1u];
        /* Graceful fallback chain for Mode 2 HUMAN_EYE.BIN -> SMALL_EYE.BIN -> ALL_SUBJECTS.BIN (even on corrupt header!) */
        if (!chosen && pidx == 5u) {
            static const uint8_t k_fb[2] = { 2u, 1u };
            for (uint32_t fi = 0u; fi < 2u; ++fi) {
                uint8_t fp = k_fb[fi];
                if (af_validate_cdnn_file_hdr(k_multi_a[fp - 1u], exp_cls)) { chosen = k_multi_a[fp - 1u]; actual_pidx = fp; break; }
                if (af_validate_cdnn_file_hdr(k_multi_b[fp - 1u], exp_cls)) { chosen = k_multi_b[fp - 1u]; actual_pidx = fp; break; }
            }
        }
        if (!chosen && pidx == 1u && af_validate_cdnn_file_hdr("A:\\S5_AF_MULTI.BIN", exp_cls)) {
            chosen = "A:\\S5_AF_MULTI.BIN";
        }
    }
    if (!chosen) return 0;

    uint32_t got = 0u;
    int ok = g_af_api->fs_read_file(chosen, dst, cap, &got);
    if (ok && got >= 64u) {
        uint32_t magic       = *(const volatile uint32_t *)(const void *)dst;
        uint32_t scratch_req = *(const volatile uint32_t *)(const void *)(dst + 12u);
        uint16_t ncls        = *(const volatile uint16_t *)(const void *)(dst + 16u);
        if (magic == AF_CDNN_MAGIC && scratch_req <= 0x01D08000u && ncls == exp_cls) {
            g_af_api->dcache_clean_inv((uint32_t)(uintptr_t)dst, got);
            g_af_cdnn_loaded++;
            if (!is_sng) g_loaded_pack_idx = actual_pidx;
            return 1;
        }
    }
    /* Partial/failed read after header check: restore stock NAND model so DSP never runs corrupt weights */
    if (!is_sng && mod_read_u16(AF_CDNN_LOAD_TGT) != 0u) {
        uint32_t rc = ((uint32_t (*)(uint32_t, uint8_t *, uint32_t))(uintptr_t)(AF_CDNN_LOAD_TGT | 1u))(
            AF_CDNN_FLASH_MULTI, dst, cap);
        if (rc == 0u) {
            g_af_api->dcache_clean_inv((uint32_t)(uintptr_t)dst, cap);
            g_loaded_pack_idx = 0u;
        }
    }
    return 0;
}

/* Hot-swap the live 4 MiB CEVA-XM4 DRAM model buffer @ *(0x08AA7AE4) immediately when user
 * switches AI subject category in LumiPrism menu — stops & restarts CEVA-XM4 DSP via stock
 * locked IPC (0x067977BC -> overwrite + cache sync -> 0x067976FA) so DSP actually reloads weights! */
static void af_cdnn_hot_reload_if_needed(uint8_t want_pack) {
    if ((want_pack == g_wanted_pack_idx && (want_pack == 0u ? g_loaded_pack_idx == 0u : g_loaded_pack_idx > 0u)) ||
        g_cdnn_loading) return;
    uint32_t live_va = *(const volatile uint32_t *)(uintptr_t)AF_CDNN_MODEL1_PTR_VA;
    uint32_t live_lo = live_va & 0x7FFFFFFFu;
    /* Only hot-swap if boot allocator 0x067E05BC has already mapped a valid Bank-0/DRAM model buffer */
    if (live_lo < 0x06000000u || live_lo > (0x40000000u - AF_CDNN_MAX_BYTES) ||
        mod_addr_is_redline(live_lo, AF_CDNN_MAX_BYTES)) return;

    g_cdnn_loading = 1u;
    int has_dsp_ctl = (mod_read_u16(AF_CEVA_STOP_FN) != 0u && mod_read_u16(AF_CEVA_START_FN) != 0u &&
                       mod_read_u16(AF_CEVA_IS_RUN_FN) != 0u);
    uint8_t dsp_was_running = 0u;
    if (has_dsp_ctl) {
        dsp_was_running = ((uint8_t (*)(void))(uintptr_t)(AF_CEVA_IS_RUN_FN | 1u))();
        if (dsp_was_running) {
            (void)((uint32_t (*)(void))(uintptr_t)(AF_CEVA_STOP_FN | 1u))();
        }
    }

    uint8_t *dst = (uint8_t *)(uintptr_t)live_va;
    if (want_pack > 0u) {
        if (af_stream_pack_into_buf(want_pack, dst, AF_CDNN_MAX_BYTES, 6u, 0)) {
            g_wanted_pack_idx = want_pack;
        } else if (g_loaded_pack_idx != 0u && mod_read_u16(AF_CDNN_LOAD_TGT) != 0u) {
            uint32_t rc = ((uint32_t (*)(uint32_t, uint8_t *, uint32_t))(uintptr_t)(AF_CDNN_LOAD_TGT | 1u))(
                AF_CDNN_FLASH_MULTI, dst, AF_CDNN_MAX_BYTES);
            if (rc == 0u && g_af_api) {
                g_af_api->dcache_clean_inv(live_va, AF_CDNN_MAX_BYTES);
                g_loaded_pack_idx = 0u;
                g_wanted_pack_idx = 0u;
            }
        }
    } else if (g_loaded_pack_idx != 0u) {
        /* Restore stock Panasonic flash model when user switches back to Stock (0) */
        if (mod_read_u16(AF_CDNN_LOAD_TGT) != 0u) {
            uint32_t rc = ((uint32_t (*)(uint32_t, uint8_t *, uint32_t))(uintptr_t)(AF_CDNN_LOAD_TGT | 1u))(
                AF_CDNN_FLASH_MULTI, dst, AF_CDNN_MAX_BYTES);
            if (rc == 0u && g_af_api) {
                g_af_api->dcache_clean_inv(live_va, AF_CDNN_MAX_BYTES);
                g_loaded_pack_idx = 0u;
                g_wanted_pack_idx = 0u;
            }
        }
    }

    if (has_dsp_ctl && dsp_was_running) {
        (void)((uint32_t (*)(void))(uintptr_t)(AF_CEVA_START_FN | 1u))();
    }
    g_cdnn_loading = 0u;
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
        g_sel_active    = 0u;
        g_lock_user     = 0u;
        g_lock_state    = AF_LOCK_IDLE;
        g_lock_af_valid = 0u;
        g_bt_active     = 0u;
        g_bt_coast      = 0u;
        g_chal_streak   = 0u;
        g_trk_active    = 0u;
        g_trk_pending   = 0u;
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
        uint16_t cx = (uint16_t)(((uint32_t)b->x1 + (uint32_t)b->x2) >> 1);
        uint16_t cy = (uint16_t)(((uint32_t)b->y1 + (uint32_t)b->y2) >> 1);
        uint16_t bw = (uint16_t)(b->x2 - b->x1);
        uint16_t bh = (uint16_t)(b->y2 - b->y1);
        uint32_t now = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;
        g_sel_active    = 1u;
        g_sel_cls       = b->class_id;
        g_sel_cx        = cx;
        g_sel_cy        = cy;
        g_sel_w         = bw;
        g_sel_h         = bh;
        g_sel_last_ts   = now;
        /* Sync immediately into unified sticky lock tracker */
        g_lock_state    = AF_LOCK_ACTIVE;
        g_lock_user     = 1u;
        g_lock_cls      = b->class_id;
        g_lock_grp      = b->group_id;
        g_lock_conf_u8  = b->conf_u8;
        g_lock_last_ts  = now;
        g_oe_cx_q8      = (int32_t)cx << 8;
        g_oe_cy_q8      = (int32_t)cy << 8;
        g_oe_vx_q8      = 0;
        g_oe_vy_q8      = 0;
        g_oe_w_q8       = (int32_t)bw << 8;
        g_oe_h_q8       = (int32_t)bh << 8;
        g_bt_w          = bw;
        g_bt_h          = bh;
        g_bt_cls        = b->class_id;
        g_bt_active     = 1u;
        g_bt_age        = 1u;
        g_bt_coast      = 0u;
        g_chal_streak   = 0u;
        g_trk_active    = 0u;
        g_trk_pending   = 0u;
        bus->touch_select_hits++;
        g_af_hits++;
    } else if (g_af_touch_track == 2u) {
        /* 2. No AI box at tap point -> arm arbitrary Tap-to-Track on next live Y-plane submit! */
        g_sel_active    = 0u;
        g_lock_user     = 0u;
        g_lock_state    = AF_LOCK_IDLE;
        g_trk_active    = 0u;
        g_trk_pending   = 1u;
        g_trk_tap_x     = (uint16_t)tx;
        g_trk_tap_y     = (uint16_t)ty;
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
                uint32_t y_lo = y_addr & 0x7FFFFFFFu;
                if (g_af_api) {
                    /* Read-only DMA invalidate on cached alias (avoids evicting dirty CPU lines over live DMA Y plane!) */
                    if (g_af_api->dcache_inv_only) g_af_api->dcache_inv_only(y_lo, stride * h);
                    else if (g_af_api->dcache_clean_inv) g_af_api->dcache_clean_inv(y_lo, stride * h);
                }
                int32_t iw = (int32_t)w, ih = (int32_t)h;
                int32_t ow = (req->out_w >= 128u && req->out_w <= 1920u) ? (int32_t)req->out_w : (int32_t)g_live_img_w;
                int32_t oh = (req->out_h >= 96u  && req->out_h <= 1280u) ? (int32_t)req->out_h : (int32_t)g_live_img_h;
                g_trk_ow = ow; g_trk_oh = oh;
                g_trk_iw = iw; g_trk_ih = ih;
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

/* Helper: write primary locked subject box to 0x090C663C with verified +0x10=attr & +0x11=2 (LOCKED) */
static void af_write_cdnn_af_box(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint8_t cls_id, uint8_t status) {
    volatile uint32_t *cbox = (volatile uint32_t *)(uintptr_t)AF_CDNN_BOX_VA;
    cbox[0] = x1;
    cbox[1] = y1;
    cbox[2] = x2;
    cbox[3] = y2;
    /* +0x10 = attr (non-zero subject class attr), +0x11 = status (2 = primary locked target checked by 0x0661DD3E/DE0E!) */
    *(volatile uint8_t *)(uintptr_t)AF_CDNN_BOX_ATTR_VA = (cls_id > 0u) ? cls_id : 1u;
    *(volatile uint8_t *)(uintptr_t)AF_CDNN_BOX_STAT_VA = status;
}

static inline void af_clear_stock_hw_face_ch1(void) {
    for (uint32_t i = 0u; i < 15u; ++i) {
        *(volatile uint8_t *)(uintptr_t)(AF_FACE_CH1_BASE_VA + i * 24u + 0x14u) = 0u;
    }
}

static inline void af_clear_stock_hw_face_all(void *raw_buf) {
    if (raw_buf) {
        volatile uint8_t *rb = (volatile uint8_t *)raw_buf;
        rb[8] = 0u;
        rb[20] = 0u;
    }
    /* Zero 0x090C714C (0x124 B) & 0x090C7270 (0x4DC B) directly in pure integer code
     * instead of calling 0x06703235, which tail-calls stock NEON memclr (0x066C2618)! */
    volatile uint32_t *b1 = (volatile uint32_t *)(uintptr_t)AF_HW_FACE_BUF1_VA;
    for (uint32_t i = 0u; i < (0x124u / 4u); ++i) b1[i] = 0u;
    volatile uint32_t *b2 = (volatile uint32_t *)(uintptr_t)AF_HW_FACE_BUF2_VA;
    for (uint32_t i = 0u; i < (0x4DCu / 4u); ++i) b2[i] = 0u;
    *(volatile uint16_t *)(uintptr_t)AF_HW_FACE_OSD_CNT = 0u;
    af_clear_stock_hw_face_ch1();
}

/* Compute deterministic ranking metric for IDLE/challenger selection:
 * Higher confidence ALWAYS wins; in HUMAN_EYE specialist mode (pack==5), eyes/face outrank body. */
static uint32_t af_cand_rank_score(uint8_t cls_id, uint8_t conf_u8) {
    if (g_af_cdnn_prof == 2u && g_loaded_pack_idx == 5u) {
        static const uint8_t k_he_rank[7] = { 0u, 1u, 4u, 2u, 6u, 3u, 5u };
        uint32_t rk = (cls_id <= 6u) ? k_he_rank[cls_id] : 0u;
        return (rk << 8) | (uint32_t)conf_u8;
    }
    return (uint32_t)conf_u8;
}

/* Update fixed-point One-Euro filter (position + size) and output clamped smoothed box */
static void af_lock_update_one_euro(int32_t raw_x1, int32_t raw_y1, int32_t raw_x2, int32_t raw_y2,
                                    int32_t iw, int32_t ih, int is_init) {
    int32_t raw_cx_q8 = (raw_x1 + raw_x2) << 7;
    int32_t raw_cy_q8 = (raw_y1 + raw_y2) << 7;
    int32_t raw_w_q8  = (raw_x2 - raw_x1) << 8;
    int32_t raw_h_q8  = (raw_y2 - raw_y1) << 8;
    if (is_init || !g_bt_active) {
        g_oe_cx_q8  = raw_cx_q8;
        g_oe_cy_q8  = raw_cy_q8;
        g_oe_vx_q8  = 0;
        g_oe_vy_q8  = 0;
        g_oe_w_q8   = raw_w_q8;
        g_oe_h_q8   = raw_h_q8;
        g_bt_active = 1u;
        g_bt_age    = 1u;
    } else {
        int32_t vx = raw_cx_q8 - g_oe_cx_q8;
        int32_t vy = raw_cy_q8 - g_oe_cy_q8;
        g_oe_vx_q8 = (g_oe_vx_q8 * 3 + vx) >> 2;
        g_oe_vy_q8 = (g_oe_vy_q8 * 3 + vy) >> 2;
        uint32_t speed = af_abs32(g_oe_vx_q8 >> 8) + af_abs32(g_oe_vy_q8 >> 8);
        uint32_t a_min = 72u;
        if (g_af_api && g_af_api->ext_state) {
            const volatile S5V12ExtState *ex = (const volatile S5V12ExtState *)g_af_api->ext_state;
            if (ex->magic == S5_V12_EXT_MAGIC && ex->af_tune_active) {
                a_min = (ex->af_tune_smooth_lvl == 0u) ? 136u : (ex->af_tune_smooth_lvl >= 2u ? 40u : 72u);
            }
        }
        uint32_t a_span = 248u - a_min;
        uint32_t alpha_q8 = (speed < 4u) ? a_min : ((speed >= 32u) ? 248u : (a_min + ((speed - 4u) * a_span) / 28u));
        g_oe_cx_q8 = g_oe_cx_q8 + (int32_t)(((int64_t)(raw_cx_q8 - g_oe_cx_q8) * (int32_t)alpha_q8) >> 8);
        g_oe_cy_q8 = g_oe_cy_q8 + (int32_t)(((int64_t)(raw_cy_q8 - g_oe_cy_q8) * (int32_t)alpha_q8) >> 8);
        /* Stronger size damping (alpha=64/256) prevents box breathing flicker */
        g_oe_w_q8  = g_oe_w_q8 + ((raw_w_q8 - g_oe_w_q8) >> 2);
        g_oe_h_q8  = g_oe_h_q8 + ((raw_h_q8 - g_oe_h_q8) >> 2);
        if (g_bt_age < 255u) g_bt_age++;
    }
    int32_t scx = g_oe_cx_q8 >> 8;
    int32_t scy = g_oe_cy_q8 >> 8;
    int32_t sw  = g_oe_w_q8  >> 8;
    int32_t sh  = g_oe_h_q8  >> 8;
    if (sw < 8) sw = 8;
    if (sh < 8) sh = 8;
    int32_t sx1 = af_clamp_i32(scx - (sw >> 1), 0, iw - 4);
    int32_t sy1 = af_clamp_i32(scy - (sh >> 1), 0, ih - 4);
    int32_t sx2 = af_clamp_i32(sx1 + sw, sx1 + 4, iw);
    int32_t sy2 = af_clamp_i32(sy1 + sh, sy1 + 4, ih);
    g_lock_sm_x1 = (uint16_t)sx1;
    g_lock_sm_y1 = (uint16_t)sy1;
    g_lock_sm_x2 = (uint16_t)sx2;
    g_lock_sm_y2 = (uint16_t)sy2;
    g_bt_w       = (uint16_t)(sx2 - sx1);
    g_bt_h       = (uint16_t)(sy2 - sy1);
    g_sel_cx     = (uint16_t)scx;
    g_sel_cy     = (uint16_t)scy;
    g_sel_w      = g_bt_w;
    g_sel_h      = g_bt_h;
}

/* Hook 6b (0x067F3720 -> 0x06768D60): 5-Stage Deterministic AI Subject Pipeline (100% Zero-VFP)
 *  Stage 1: Strict dual-threshold confidence gate (T_enter=0.45 / T_keep=0.33 default) + geometry sanity filter
 *  Stage 2: Highest-confidence default selection + sticky ByteTrack association + anti-switch hysteresis (+0.15 x 10f)
 *  Stage 3: Fixed-point One-Euro smoothing WRITTEN BACK to dets, AF_CDNN_BOX_VA (+0x11=2) & LiveView OSD
 *  Stage 4: 1000ms occlusion / brief-exit memory (coasting w/ velocity decay, edge hold & 1-frame fast re-acquisition)
 *  Stage 5: Score boost >= 0.90f to cleanly clear stock 0x06303F44 (70/50) gate so real AF engine focuses on AI target! */
static void af_dsp_out_filter_hook(AfDspOutHdr *hdr) {
    uint8_t mask = g_af_slot_mask;
    /* If Mode 2 (Human/Eye) fell back to SMALL_EYE/ALL_SUBJECTS/stock, restrict strictly to slots 1..2! */
    if (g_af_cdnn_prof == 2u && g_loaded_pack_idx != 5u) mask = 0x03u;
    if (hdr && hdr->dets && (g_af_cdnn_prof > 0u || g_af_touch_track > 0u)) {
        AfDspDet16 *dets = hdr->dets;
        uint16_t iw = (hdr->img_w >= 128u && hdr->img_w <= 1920u) ? hdr->img_w : 384u;
        uint16_t ih = (hdr->img_h >= 96u  && hdr->img_h <= 1280u) ? hdr->img_h : 256u;
        g_live_img_w = iw;
        g_live_img_h = ih;

        /* Dual confidence thresholds (always active for custom AI models; tunable via optional AFTUNE.S5P):
         *   Low/Sensitive: T_enter=0.35 (0x3EB33333), T_keep=0.25 (0x3E800000)
         *   Standard(Def): T_enter=0.45 (0x3EE66666), T_keep=0.33 (0x3EA8F5C3)
         *   High/Strict:   T_enter=0.55 (0x3F0CCCCD), T_keep=0.42 (0x3ED70A3D) */
        uint32_t t_enter_f32 = 0x3EE66666u; /* 0.45f */
        uint32_t t_keep_f32  = 0x3EA8F5C3u; /* 0.33f */
        if (g_af_api && g_af_api->ext_state) {
            const volatile S5V12ExtState *ex = (const volatile S5V12ExtState *)g_af_api->ext_state;
            if (ex->magic == S5_V12_EXT_MAGIC && ex->af_tune_active) {
                static const uint32_t k_ent[3]  = { 0x3EB33333u, 0x3EE66666u, 0x3F0CCCCDu };
                static const uint32_t k_keep[3] = { 0x3E800000u, 0x3EA8F5C3u, 0x3ED70A3Du };
                uint8_t cl = (ex->af_tune_conf_lvl <= 2u) ? ex->af_tune_conf_lvl : 1u;
                t_enter_f32 = k_ent[cl];
                t_keep_f32  = k_keep[cl];
            }
        }
        uint8_t t_enter_u8 = af_f32_to_conf_u8(t_enter_f32);

        /* 1. Filter by category mask, minimum keep threshold & box geometry sanity + compact each group */
        if (g_af_cdnn_prof > 0u) {
            uint32_t g2_cnt = 0u;
            for (uint32_t g = 0u; g < 4u; ++g) {
                AfDspDet16 *grp = &dets[g * 10u];
                uint32_t w = 0u;
                for (uint32_t i = 0u; i < 10u; ++i) {
                    uint8_t cid = grp[i].class_id;
                    uint32_t sc = grp[i].score_f32;
                    uint32_t bw = (grp[i].x2 > grp[i].x1) ? (uint32_t)(grp[i].x2 - grp[i].x1) : 0u;
                    uint32_t bh = (grp[i].y2 > grp[i].y1) ? (uint32_t)(grp[i].y2 - grp[i].y1) : 0u;
                    /* Reject invalid, masked, low-confidence (< T_keep), tiny (< 8x8), or extreme-aspect (> 8:1) boxes */
                    if (cid >= 1u && cid <= 6u && ((mask >> (cid - 1u)) & 1u) != 0u &&
                        sc < 0x7F800000u && sc >= t_keep_f32 &&
                        bw >= 8u && bh >= 8u && bw <= bh * 8u && bh <= bw * 8u) {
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
            if (g_loaded_pack_idx != 5u) {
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
        }

        /* 2. Collect all surviving >= T_keep candidates (tracking which also pass T_enter) */
        S5AfLiveBox cands[S5_AF_MAX_BOXES];
        uint32_t    cand_f32[S5_AF_MAX_BOXES];
        uint8_t     cand_grp[S5_AF_MAX_BOXES];
        uint8_t     cand_idx[S5_AF_MAX_BOXES];
        uint8_t     ccnt = 0u;
        for (uint32_t g = 0u; g < 4u && ccnt < S5_AF_MAX_BOXES; ++g) {
            AfDspDet16 *grp = &dets[g * 10u];
            for (uint32_t i = 0u; i < 10u && ccnt < S5_AF_MAX_BOXES; ++i) {
                if (grp[i].class_id == 0u || grp[i].x2 <= grp[i].x1 || grp[i].y2 <= grp[i].y1) continue;
                cands[ccnt].x1       = grp[i].x1;
                cands[ccnt].y1       = grp[i].y1;
                cands[ccnt].x2       = grp[i].x2;
                cands[ccnt].y2       = grp[i].y2;
                cands[ccnt].class_id = grp[i].class_id;
                cands[ccnt].group_id = (uint8_t)g;
                cands[ccnt].flags    = 0u;
                cands[ccnt].conf_u8  = af_f32_to_conf_u8(grp[i].score_f32);
                cand_f32[ccnt]       = grp[i].score_f32;
                cand_grp[ccnt]       = (uint8_t)g;
                cand_idx[ccnt]       = (uint8_t)i;
                ccnt++;
            }
        }

        /* Publish only >= T_enter candidates to g_ai_snap for touchscreen hit-testing before tap consume */
        uint8_t scnt = 0u;
        for (uint32_t i = 0u; i < ccnt && scnt < S5_AF_MAX_BOXES; ++i) {
            if (g_af_cdnn_prof == 0u || cand_f32[i] >= t_enter_f32) {
                g_ai_snap[scnt++] = cands[i];
            }
        }
        g_ai_snap_cnt = scnt;

        /* 3. Consume any fresh touchscreen tap right away */
        af_process_tap_mailbox();

        volatile S5AfLiveBus *bus = af_live_bus();
        uint32_t now = *(const volatile uint32_t *)(uintptr_t)AF_TIMER_1KHZ_VA;

        /* 4A. Arbitrary Tap-to-Track active -> inject tracked object box into Group 2 slot 0 + AF_CDNN_BOX_VA! */
        if (g_trk_active) {
            int32_t tiw = (g_trk_iw > 0) ? g_trk_iw : (int32_t)iw;
            int32_t tih = (g_trk_ih > 0) ? g_trk_ih : (int32_t)ih;
            int32_t cx_s = (g_trk_cx * (int32_t)iw) / tiw;
            int32_t cy_s = (g_trk_cy * (int32_t)ih) / tih;
            int32_t bw_s = (g_trk_bw * (int32_t)iw) / tiw;
            int32_t bh_s = (g_trk_bh * (int32_t)ih) / tih;
            int32_t x1 = af_clamp_i32(cx_s - (bw_s >> 1), 0, (int32_t)iw - 4);
            int32_t y1 = af_clamp_i32(cy_s - (bh_s >> 1), 0, (int32_t)ih - 4);
            int32_t x2 = af_clamp_i32(cx_s + (bw_s >> 1), x1 + 4, (int32_t)iw);
            int32_t y2 = af_clamp_i32(cy_s + (bh_s >> 1), y1 + 4, (int32_t)ih);
            for (uint32_t k = 0u; k < 40u; ++k) {
                dets[k].class_id = 0u;
                dets[k].x1 = 0u; dets[k].y1 = 0u; dets[k].x2 = 0u; dets[k].y2 = 0u;
                dets[k].score_f32 = 0u;
            }
            dets[20].class_id  = 3u;
            dets[20].x1        = (uint16_t)x1;
            dets[20].y1        = (uint16_t)y1;
            dets[20].x2        = (uint16_t)x2;
            dets[20].y2        = (uint16_t)y2;
            dets[20].score_f32 = 0x3F700000u; /* 0.9375f -> clears 0x06303F44 */
            g_lock_sm_x1 = (uint16_t)x1; g_lock_sm_y1 = (uint16_t)y1;
            g_lock_sm_x2 = (uint16_t)x2; g_lock_sm_y2 = (uint16_t)y2;
            g_lock_cls = 3u;
            g_lock_af_valid = 1u;
            af_write_cdnn_af_box((uint32_t)x1, (uint32_t)y1, (uint32_t)x2, (uint32_t)y2, 3u, 2u);

            bus->magic      = S5_AF_LIVE_MAGIC;
            bus->img_w      = iw;
            bus->img_h      = ih;
            bus->pack_idx   = g_loaded_pack_idx;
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

        /* 4B. Unified Sticky Lock + Highest-Confidence Selection + One-Euro + 1000ms Occlusion Memory */
        int32_t chosen_ci = -1;
        int is_coasting = 0;

        /* Find highest-ranked >= T_enter candidate (used both for IDLE pick and anti-switch challenger) */
        int32_t top_ci = -1;
        uint32_t top_rk = 0u;
        for (uint32_t i = 0u; i < ccnt; ++i) {
            if (g_af_cdnn_prof > 0u && cand_f32[i] < t_enter_f32) continue;
            uint32_t rk = af_cand_rank_score(cands[i].class_id, cands[i].conf_u8);
            if (top_ci < 0 || rk > top_rk || (rk == top_rk && cand_f32[i] > cand_f32[top_ci])) {
                top_rk = rk;
                top_ci = (int32_t)i;
            }
        }

        if (g_lock_state == AF_LOCK_ACTIVE || g_lock_state == AF_LOCK_COAST) {
            /* Predict center with damped velocity for smooth fast-pan & occlusion re-acquisition */
            int32_t pred_cx = (g_oe_cx_q8 + (g_oe_vx_q8 >> 1)) >> 8;
            int32_t pred_cy = (g_oe_cy_q8 + (g_oe_vy_q8 >> 1)) >> 8;
            int32_t pw = (g_bt_w > 8u) ? (int32_t)g_bt_w : 32;
            int32_t ph = (g_bt_h > 8u) ? (int32_t)g_bt_h : 32;
            int32_t px1 = pred_cx - (pw >> 1), py1 = pred_cy - (ph >> 1);
            int32_t px2 = px1 + pw, py2 = py1 + ph;
            /* Tight physics-based association gate: prevents grabbing a distant bystander during COAST! */
            uint32_t base_dim = (uint32_t)(pw > ph ? pw : ph);
            uint32_t max_act  = (uint32_t)iw / 3u;
            uint32_t max_cst  = ((uint32_t)iw * 2u) / 5u;
            uint32_t gate = (g_lock_state == AF_LOCK_COAST)
                            ? ((base_dim * 9u) / 8u + 28u)
                            : ((base_dim * 3u) / 4u + 24u);
            if (g_lock_state == AF_LOCK_COAST && gate > max_cst) gate = max_cst;
            if (g_lock_state != AF_LOCK_COAST && gate > max_act) gate = max_act;

            int32_t match_i = -1;
            uint32_t best_m = 0u;
            /* ByteTrack 2-stage association: Stage 0 = high conf (>= T_enter), Stage 1 = recovery [T_keep, T_enter) */
            for (int stage = 0; stage < 2 && match_i < 0; ++stage) {
                for (uint32_t i = 0u; i < ccnt; ++i) {
                    int is_hi = (g_af_cdnn_prof == 0u || cand_f32[i] >= t_enter_f32);
                    if (stage == 0 && !is_hi) continue;
                    if (stage == 1 && is_hi)  continue;
                    int32_t cx = ((int32_t)cands[i].x1 + (int32_t)cands[i].x2) >> 1;
                    int32_t cy = ((int32_t)cands[i].y1 + (int32_t)cands[i].y2) >> 1;
                    uint32_t cw = (uint32_t)(cands[i].x2 - cands[i].x1);
                    uint32_t ch = (uint32_t)(cands[i].y2 - cands[i].y1);
                    uint32_t d = af_abs32(cx - pred_cx) + af_abs32(cy - pred_cy);
                    uint32_t iou = af_iou_q8(px1, py1, px2, py2,
                                             cands[i].x1, cands[i].y1, cands[i].x2, cands[i].y2);
                    int same_cls = (cands[i].class_id == g_lock_cls);
                    /* During coasting require same class (or overlap) AND consistent scale to avoid wrong subject grab */
                    if (g_lock_state == AF_LOCK_COAST) {
                        if (!same_cls && iou < 48u) continue;
                        if (iou == 0u && (cw * 5u < (uint32_t)pw * 2u || cw * 2u > (uint32_t)pw * 5u ||
                                          ch * 5u < (uint32_t)ph * 2u || ch * 2u > (uint32_t)ph * 5u)) continue;
                    }
                    if (d <= gate || iou >= 32u) {
                        uint32_t sc = iou * 3u + ((d < gate) ? (gate - d) : 0u) + (same_cls ? 96u : 0u);
                        if (sc > best_m) { best_m = sc; match_i = (int32_t)i; }
                    }
                }
            }

            if (match_i >= 0) {
                /* Matched locked subject! Check if a MUCH stronger auto challenger deserves a steady switch */
                int do_switch = 0;
                if (!g_lock_user && top_ci >= 0 && top_ci != match_i &&
                    cands[top_ci].conf_u8 >= (uint16_t)cands[match_i].conf_u8 + AF_SWITCH_MARGIN_U8 &&
                    af_cand_rank_score(cands[top_ci].class_id, cands[top_ci].conf_u8) >
                    af_cand_rank_score(cands[match_i].class_id, cands[match_i].conf_u8)) {
                    uint16_t tcx = (uint16_t)(((uint32_t)cands[top_ci].x1 + (uint32_t)cands[top_ci].x2) >> 1);
                    uint16_t tcy = (uint16_t)(((uint32_t)cands[top_ci].y1 + (uint32_t)cands[top_ci].y2) >> 1);
                    if (g_chal_streak > 0u && cands[top_ci].class_id == g_chal_cls &&
                        af_abs32((int32_t)tcx - (int32_t)g_chal_cx) + af_abs32((int32_t)tcy - (int32_t)g_chal_cy) <= 96u) {
                        g_chal_streak++;
                    } else {
                        g_chal_streak = 1u;
                    }
                    g_chal_cx = tcx; g_chal_cy = tcy; g_chal_cls = cands[top_ci].class_id;
                    if (g_chal_streak >= AF_SWITCH_STREAK) {
                        do_switch = 1;
                        g_chal_streak = 0u;
                    }
                } else {
                    g_chal_streak = 0u;
                }

                chosen_ci = do_switch ? top_ci : match_i;
                af_lock_update_one_euro(cands[chosen_ci].x1, cands[chosen_ci].y1,
                                        cands[chosen_ci].x2, cands[chosen_ci].y2,
                                        (int32_t)iw, (int32_t)ih, do_switch ? 1 : 0);
                g_lock_state   = AF_LOCK_ACTIVE;
                g_lock_cls     = cands[chosen_ci].class_id;
                g_lock_grp     = cands[chosen_ci].group_id;
                g_lock_conf_u8 = cands[chosen_ci].conf_u8;
                g_lock_last_ts = now;
                g_bt_cls       = g_lock_cls;
                g_bt_coast     = 0u;
                g_sel_cls      = g_lock_cls;
                g_sel_last_ts  = now;
                g_af_filt_hits++;
                if (g_af_api && g_af_api->ext_state) {
                    S5V12ExtState *ext = (S5V12ExtState *)g_af_api->ext_state;
                    if (ext->magic == S5_V12_EXT_MAGIC) ext->af_filt_hits = g_af_filt_hits;
                }
            } else {
                /* Locked subject missing (occluded / turned away / brief exit):
                 * HOLD memory for up to 1000ms (or 32 frames) — DO NOT jump to another subject! */
                g_bt_coast++;
                g_chal_streak = 0u;
                uint32_t elapsed = (uint32_t)(now - g_lock_last_ts);
                if (elapsed <= AF_COAST_MAX_MS && g_bt_coast <= AF_COAST_MAX_FRAMES) {
                    g_lock_state = AF_LOCK_COAST;
                    is_coasting = 1;
                    /* Damped velocity coasting, clamped cleanly at frame border to await re-entry */
                    g_oe_vx_q8 = (g_oe_vx_q8 * 3) >> 2;
                    g_oe_vy_q8 = (g_oe_vy_q8 * 3) >> 2;
                    int32_t hw = (int32_t)(g_bt_w >> 1);
                    int32_t hh = (int32_t)(g_bt_h >> 1);
                    int32_t ncx = af_clamp_i32((g_oe_cx_q8 + g_oe_vx_q8) >> 8, hw, (int32_t)iw - hw);
                    int32_t ncy = af_clamp_i32((g_oe_cy_q8 + g_oe_vy_q8) >> 8, hh, (int32_t)ih - hh);
                    g_oe_cx_q8 = ncx << 8;
                    g_oe_cy_q8 = ncy << 8;
                    g_lock_sm_x1 = (uint16_t)af_clamp_i32(ncx - hw, 0, (int32_t)iw - 4);
                    g_lock_sm_y1 = (uint16_t)af_clamp_i32(ncy - hh, 0, (int32_t)ih - 4);
                    g_lock_sm_x2 = (uint16_t)af_clamp_i32(ncx + hw, (int32_t)g_lock_sm_x1 + 4, (int32_t)iw);
                    g_lock_sm_y2 = (uint16_t)af_clamp_i32(ncy + hh, (int32_t)g_lock_sm_y1 + 4, (int32_t)ih);
                    g_sel_cx = (uint16_t)ncx;
                    g_sel_cy = (uint16_t)ncy;
                } else {
                    /* Memory window expired -> cleanly release lock and allow fresh highest-conf lock */
                    g_lock_state    = AF_LOCK_IDLE;
                    g_lock_user     = 0u;
                    g_sel_active    = 0u;
                    g_bt_active     = 0u;
                    g_bt_coast      = 0u;
                    g_lock_af_valid = 0u;
                }
            }
        }

        if (g_lock_state == AF_LOCK_IDLE && top_ci >= 0) {
            /* Fresh lock: pick highest-confidence (or eye-ranked in HUMAN_EYE) subject */
            chosen_ci = top_ci;
            af_lock_update_one_euro(cands[chosen_ci].x1, cands[chosen_ci].y1,
                                    cands[chosen_ci].x2, cands[chosen_ci].y2,
                                    (int32_t)iw, (int32_t)ih, 1);
            g_lock_state   = AF_LOCK_ACTIVE;
            g_lock_user    = 0u;
            g_lock_cls     = cands[chosen_ci].class_id;
            g_lock_grp     = cands[chosen_ci].group_id;
            g_lock_conf_u8 = cands[chosen_ci].conf_u8;
            g_lock_last_ts = now;
            g_bt_cls       = g_lock_cls;
            g_bt_coast     = 0u;
            g_chal_streak  = 0u;
        }

        /* 4C. Feed smoothed primary target into dets[] (slot 0 of target group, score >= 0.90f to clear 0x06303F44!)
         * and mirror into 0x090C663C (+0x11 = 2 LOCKED) so stock AF engine & DFD genuinely focus on it! */
        if (chosen_ci >= 0) {
            uint32_t mg = cand_grp[chosen_ci];
            uint32_t mi = cand_idx[chosen_ci];
            /* If user tapped a specific subject, clear competing dets so stock tracker exclusively focuses it */
            if (g_lock_user) {
                AfDspDet16 picked;
                af_copy_det(&picked, &dets[mg * 10u + mi]);
                for (uint32_t k = 0u; k < 40u; ++k) {
                    dets[k].class_id = 0u;
                    dets[k].x1 = 0u; dets[k].y1 = 0u; dets[k].x2 = 0u; dets[k].y2 = 0u;
                    dets[k].score_f32 = 0u;
                }
                picked.x1 = g_lock_sm_x1; picked.y1 = g_lock_sm_y1;
                picked.x2 = g_lock_sm_x2; picked.y2 = g_lock_sm_y2;
                if (picked.score_f32 < 0x3F666666u) picked.score_f32 = 0x3F666666u; /* >= 0.90f clears 0x06303F44! */
                af_copy_det(&dets[mg * 10u], &picked);
            } else {
                /* Promote chosen target to slot [0] (Group 1 for HUMAN_EYE specialist, else its own group) */
                uint32_t dst_g = (g_af_cdnn_prof == 2u && g_loaded_pack_idx == 5u) ? 1u : mg;
                AfDspDet16 picked;
                af_copy_det(&picked, &dets[mg * 10u + mi]);
                picked.x1 = g_lock_sm_x1; picked.y1 = g_lock_sm_y1;
                picked.x2 = g_lock_sm_x2; picked.y2 = g_lock_sm_y2;
                if (picked.score_f32 < 0x3F733333u) picked.score_f32 = 0x3F733333u; /* >= 0.95f guaranteed #1 in 0x06702382 */
                /* Demote non-primary candidates to 0.65f (< 0.70 lock gate, > 0.50 secondary display) and drop < T_enter */
                if (g_af_cdnn_prof > 0u) {
                    for (uint32_t k = 0u; k < 40u; ++k) {
                        if (dets[k].class_id == 0u) continue;
                        if (dets[k].score_f32 < t_enter_f32) {
                            dets[k].class_id = 0u; dets[k].score_f32 = 0u;
                            dets[k].x1 = 0u; dets[k].y1 = 0u; dets[k].x2 = 0u; dets[k].y2 = 0u;
                        } else if (dets[k].score_f32 > 0x3F266666u) {
                            dets[k].score_f32 = 0x3F266666u; /* 0.65f secondary */
                        }
                    }
                }
                if (mg == dst_g && mi == 0u) {
                    af_copy_det(&dets[dst_g * 10u], &picked);
                } else if (mg == dst_g) {
                    AfDspDet16 prev0;
                    af_copy_det(&prev0, &dets[dst_g * 10u]);
                    af_copy_det(&dets[dst_g * 10u], &picked);
                    af_copy_det(&dets[dst_g * 10u + mi], &prev0);
                } else {
                    if (dets[dst_g * 10u].class_id != 0u) {
                        for (uint32_t k = 9u; k > 0u; --k) af_copy_det(&dets[dst_g * 10u + k], &dets[dst_g * 10u + k - 1u]);
                    }
                    af_copy_det(&dets[dst_g * 10u], &picked);
                    AfDspDet16 *sgrp = &dets[mg * 10u];
                    for (uint32_t k = mi; k < 9u; ++k) af_copy_det(&sgrp[k], &sgrp[k + 1u]);
                    sgrp[9u].class_id = 0u; sgrp[9u].x1 = 0u; sgrp[9u].y1 = 0u;
                    sgrp[9u].x2 = 0u; sgrp[9u].y2 = 0u; sgrp[9u].score_f32 = 0u;
                }
            }
            g_lock_af_valid = 1u;
            af_write_cdnn_af_box(g_lock_sm_x1, g_lock_sm_y1, g_lock_sm_x2, g_lock_sm_y2, g_lock_cls, 2u);
        } else if (is_coasting) {
            /* Brief occlusion coasting: feed memory box for first 350ms to prevent background hunting! */
            uint32_t elapsed = (uint32_t)(now - g_lock_last_ts);
            int hold_af = (elapsed <= AF_COAST_AF_HOLD_MS && g_bt_coast <= AF_COAST_AF_HOLD_FR);
            for (uint32_t k = 0u; k < 40u; ++k) {
                dets[k].class_id = 0u;
                dets[k].x1 = 0u; dets[k].y1 = 0u; dets[k].x2 = 0u; dets[k].y2 = 0u;
                dets[k].score_f32 = 0u;
            }
            if (hold_af) {
                uint32_t cg = (g_lock_grp < 4u) ? (uint32_t)g_lock_grp : 2u;
                dets[cg * 10u].class_id  = g_lock_cls ? g_lock_cls : 3u;
                dets[cg * 10u].x1        = g_lock_sm_x1;
                dets[cg * 10u].y1        = g_lock_sm_y1;
                dets[cg * 10u].x2        = g_lock_sm_x2;
                dets[cg * 10u].y2        = g_lock_sm_y2;
                dets[cg * 10u].score_f32 = 0x3F666666u; /* 0.90f */
                g_lock_af_valid = 1u;
                af_write_cdnn_af_box(g_lock_sm_x1, g_lock_sm_y1, g_lock_sm_x2, g_lock_sm_y2, g_lock_cls, 2u);
            } else {
                g_lock_af_valid = 0u;
                *(volatile uint8_t *)(uintptr_t)AF_CDNN_BOX_STAT_VA = 0u;
            }
        } else {
            g_lock_af_valid = 0u;
            *(volatile uint8_t *)(uintptr_t)AF_CDNN_BOX_STAT_VA = 0u;
        }

        /* 4D. Publish clean, filtered boxes to S5AfLiveBus for LiveView OSD (LOW-CONF NEVER SHOWN!) */
        uint8_t out_cnt = 0u;
        if (is_coasting) {
            /* Show coasting memory box first so user sees lock is retained */
            bus->boxes[0].x1       = g_lock_sm_x1;
            bus->boxes[0].y1       = g_lock_sm_y1;
            bus->boxes[0].x2       = g_lock_sm_x2;
            bus->boxes[0].y2       = g_lock_sm_y2;
            bus->boxes[0].class_id = g_lock_cls;
            bus->boxes[0].group_id = g_lock_grp;
            bus->boxes[0].flags    = S5_AF_BFLAG_ACTIVE | S5_AF_BFLAG_COAST | (g_lock_user ? S5_AF_BFLAG_USERSEL : 0u);
            bus->boxes[0].conf_u8  = g_lock_conf_u8;
            out_cnt = 1u;
        }
        for (uint32_t i = 0u; i < ccnt && out_cnt < S5_AF_MAX_BOXES; ++i) {
            int is_active = ((int32_t)i == chosen_ci);
            /* Strict confidence filter for display: only show >= T_enter OR currently locked subject! */
            if (!is_active && g_af_cdnn_prof > 0u && cand_f32[i] < t_enter_f32) continue;
            S5AfLiveBox b = cands[i];
            if (is_active) {
                /* Write BACK One-Euro smoothed coordinates so OSD box never jitters! */
                b.x1    = g_lock_sm_x1;
                b.y1    = g_lock_sm_y1;
                b.x2    = g_lock_sm_x2;
                b.y2    = g_lock_sm_y2;
                b.flags = S5_AF_BFLAG_ACTIVE | (g_lock_user ? S5_AF_BFLAG_USERSEL : 0u);
            }
            af_copy_live_box(&bus->boxes[out_cnt++], &b);
        }
        bus->magic      = S5_AF_LIVE_MAGIC;
        bus->img_w      = iw;
        bus->img_h      = ih;
        bus->pack_idx   = g_loaded_pack_idx;
        bus->mode_state = g_lock_user ? 2u : (out_cnt > 0u ? 1u : 0u);
        bus->box_cnt    = out_cnt;
        bus->last_ts_ms = now;
        bus->seq++;
        (void)t_enter_u8;
    }
    ((void (*)(AfDspOutHdr *))(uintptr_t)(AF_DSP_OUT_TGT | 1u))(hdr);
}

/* Hook 6g (0x067027BC -> 0x0677230A): Source-level suppression of stock hardware ISP face/eye detector!
 * When any custom AI model (mode 1..10) is selected, clears 0x08C41F68, 0x090C714C, 0x090C7270,
 * OSD face count 0x08C9ADF8 & Ch1 0x090C64C4, and returns 1 so 0x067027E4 skips all stock HW face processing! */
static uint32_t af_hw_face_fetch_hook(void *raw_buf, void *dim_out, uint32_t r2, uint32_t r3) {
    if (g_af_cdnn_prof > 0u) {
        af_clear_stock_hw_face_all(raw_buf);
        g_af_hwface_blk++;
        return 1u; /* Non-zero -> 0x067027E4 bne 0x067028E4 skips stock HW face copy & OSD */
    }
    return ((uint32_t (*)(void *, void *, uint32_t, uint32_t))(uintptr_t)(AF_HW_FACE_FETCH_TG | 1u))(raw_buf, dim_out, r2, r3);
}

/* Hook 6h (0x067F3938 -> 0x0678714C): Suppress stock HW ISP detection pipe 2 (mailbox 0x810C)
 * whenever custom AI model is selected (prevents 0x067F3558 mode-switch re-enable from reviving stock model!) */
static uint32_t af_pipe2_submit_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    if (g_af_cdnn_prof > 0u) {
        *(volatile uint8_t *)(uintptr_t)0x08AA7B70u = 0u;
        return 0u;
    }
    return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_PIPE2_SUBMIT_TGT | 1u))(r0, r1, r2, r3);
}

/* Hook 6c (0x06702BA0 -> 0x06702382):
 * ALWAYS invoke 0x06702382 so our CEVA-XM4 AI boxes enter 0x090C74C4 and drive real AF,
 * and clear stock hardware ISP face buffers so they never interfere with our custom AI model. */
static void af_hw_face_guard_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    ((void (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(AF_HW_FACE_TGT | 1u))(r0, r1, r2, r3);
    if (g_af_cdnn_prof > 0u) {
        af_clear_stock_hw_face_all(0);
        g_af_hits++;
    }
}

/* Hook 6i (0x06702CBE -> 0x066F9BE0): Focus-Window Builder Post-Hook!
 * Stock 0x066F9BE0 rewrites 0x090C663C..0x090C6677 every frame. Running right AFTER 0x066F9BE0
 * guarantees our smoothed locked AI target is written in exact 0x090C6678/7A reference coordinates
 * with +0x11 = 2 (LOCKED) so 0x0661DD3E/DE0E -> 0x06616A5C -> 49-zone DFD focuses directly on our AI subject! */
static void af_focus_win_post_hook(uint32_t r0, uint32_t r1) {
    ((void (*)(uint32_t, uint32_t))(uintptr_t)(AF_FOCUS_WIN_TGT | 1u))(r0, r1);
    if (!g_lock_af_valid) return;
    if (g_af_cdnn_prof == 0u && !g_trk_active) return;
    /* Respect MF mode and internal AF pause/busy guards */
    if (*(const volatile uint8_t *)(uintptr_t)0x08CC1818u == 2u) return;
    if (*(const volatile uint8_t *)(uintptr_t)0x090C7AA2u != 0u) return;
    if (*(const volatile uint32_t *)(uintptr_t)(0x090C5D30u + 0x620u) != 0u) return;

    uint16_t iw = (g_live_img_w >= 128u && g_live_img_w <= 1920u) ? g_live_img_w : 384u;
    uint16_t ih = (g_live_img_h >= 96u  && g_live_img_h <= 1280u) ? g_live_img_h : 256u;
    uint16_t rw = *(const volatile uint16_t *)(uintptr_t)AF_CDNN_REF_W_VA;
    uint16_t rh = *(const volatile uint16_t *)(uintptr_t)AF_CDNN_REF_H_VA;
    if (rw < 128u || rw > 4096u || rh < 96u || rh > 4096u) {
        rw = iw; rh = ih;
        *(volatile uint16_t *)(uintptr_t)AF_CDNN_REF_W_VA = rw;
        *(volatile uint16_t *)(uintptr_t)AF_CDNN_REF_H_VA = rh;
    }
    uint32_t x1 = ((uint32_t)g_lock_sm_x1 * (uint32_t)rw) / (uint32_t)iw;
    uint32_t y1 = ((uint32_t)g_lock_sm_y1 * (uint32_t)rh) / (uint32_t)ih;
    uint32_t x2 = ((uint32_t)g_lock_sm_x2 * (uint32_t)rw) / (uint32_t)iw;
    uint32_t y2 = ((uint32_t)g_lock_sm_y2 * (uint32_t)rh) / (uint32_t)ih;
    if (x2 <= x1) x2 = x1 + 4u;
    if (y2 <= y1) y2 = y1 + 4u;
    if (x2 > rw) x2 = rw;
    if (y2 > rh) y2 = rh;

    /* Clear stock Ch1 face priority so it never overrides our custom AI target in 0x090C663C */
    if (g_af_cdnn_prof > 0u) af_clear_stock_hw_face_ch1();
    af_write_cdnn_af_box(x1, y1, x2, y2, g_lock_cls, 2u);
    g_af_inject_hits++;
}

/* Hook 6j (0x06701836, 0x06701856, 0x0661DDF2 -> 0x064A1AB4):
 * Allow Tracking & 1-Area+/Zone+ modes to consume our locked AI target in 0x090C663C (+0x11==2) too! */
static uint32_t af_area_subj_en_hook(void) {
    if ((g_af_cdnn_prof > 0u && g_lock_af_valid) || g_trk_active) {
        if (*(const volatile uint8_t *)(uintptr_t)0x08CC1818u != 2u) {
            return 1u;
        }
    }
    return ((uint32_t (*)(void))(uintptr_t)(AF_AREA_EN_TGT | 1u))();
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
    if ((g_af_cdnn_prof > 0u && (g_lock_af_valid || g_ai_snap_cnt > 0u)) || g_trk_active) {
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
    if (g_lidar_spoofed) lidar_apply_shadow_spoof(0);
    api->hook_rollback_module(MOD_ID_P_AF_LIDAR);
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
    for (uint32_t i = 0u; i < 4u; ++i) g_enc_hist[i] = 0;
    g_enc_hist_cnt   = 0u;
    g_s3_start_ts    = 0u;
    g_s3_start_enc   = 0;
    g_s3_peak_sharp  = 0u;
    g_s3_dfd_revives = 0u;
    g_s3_past_peak   = 0u;
    g_s4_had_subj    = 0u;
    g_s4_new_streak  = 0u;
    g_s4_last_cx     = 0u;
    g_s4_last_cy     = 0u;
    g_s4_lost_ts     = 0u;
    g_s4_force_wake  = 0u;
    g_sel_active     = 0u;
    g_lock_state     = AF_LOCK_IDLE;
    g_lock_user      = 0u;
    g_lock_cls       = 0u;
    g_lock_conf_u8   = 0u;
    g_lock_af_valid  = 0u;
    g_chal_streak    = 0u;
    g_bt_active      = 0u;
    g_bt_coast       = 0u;
    g_bt_age         = 0u;
    g_trk_active     = 0u;
    g_trk_pending    = 0u;
    g_ai_snap_cnt    = 0u;
    g_lidar_en       = 0u;
    g_lidar_hooked   = 0u;
    if (g_mf_pulse_state == 1u) mfasst_send_joy_center(0);
    g_mfasst_en      = 0u;
    g_mf_prev_s1     = 0u;
    g_mf_pulse_state = 0u;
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
        bus->pack_idx = g_loaded_pack_idx;
        /* Install 5-stage subject stability router + multi-subject touch select + live OSD bus publisher */
        paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_DSP_OUT_BL, AF_DSP_OUT_TGT, (uint32_t)(uintptr_t)&af_dsp_out_filter_hook);
        if (g_af_cdnn_prof > 0u) {
            /* Source-level suppression of ALL stock HW ISP face/eye models & pipe 2 (ONLY custom AI runs!) */
            paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_HW_FACE_FETCH_BL, AF_HW_FACE_FETCH_TG, (uint32_t)(uintptr_t)&af_hw_face_fetch_hook);
            paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_PIPE2_SUBMIT_BL,  AF_PIPE2_SUBMIT_TGT, (uint32_t)(uintptr_t)&af_pipe2_submit_hook);
            paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_HW_FACE_BL,       AF_HW_FACE_TGT,      (uint32_t)(uintptr_t)&af_hw_face_guard_hook);
            if (!g_sng_en_saved) {
                g_saved_sng_en = *(const volatile uint8_t *)(uintptr_t)AF_SNG_MODEL_EN_VA;
                g_sng_en_saved = 1u;
            }
            *(volatile uint8_t *)(uintptr_t)AF_SNG_MODEL_EN_VA = 0u;
            af_clear_stock_hw_face_all(0);
        }
        /* Post-hook Focus-Window Builder (0x066F9BE0) + Takeover Gates + Area Gates so AI box drives REAL AF! */
        paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_FOCUS_WIN_BL,      AF_FOCUS_WIN_TGT,     (uint32_t)(uintptr_t)&af_focus_win_post_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_SUBJ_TAKEOVER_BL,  AF_SUBJ_TAKEOVER_TGT, (uint32_t)(uintptr_t)&af_subj_takeover_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_SUBJ_TAKEOVER2_BL, AF_SUBJ_TAKEOVER_TGT, (uint32_t)(uintptr_t)&af_subj_takeover_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_AREA_EN_BL1,       AF_AREA_EN_TGT,       (uint32_t)(uintptr_t)&af_area_subj_en_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_AREA_EN_BL2,       AF_AREA_EN_TGT,       (uint32_t)(uintptr_t)&af_area_subj_en_hook);
        paf_try_hook_bl(api, MOD_ID_P_AF_SUBJ, AF_AREA_EN_BL3,       AF_AREA_EN_TGT,       (uint32_t)(uintptr_t)&af_area_subj_en_hook);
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

    /* v1.2.0 Integrated LidarEye + mfasst from S5V12ExtState */
    S5V12ExtState *ext = (S5V12ExtState *)api->ext_state;
    if (ext && ext->magic == S5_V12_EXT_MAGIC) {
        ext->s5d_detected = (*(const volatile uint16_t *)(uintptr_t)VA_EEP_OW_S5D_FLAG == 2u) ? 1u : 0u;
        if (ext->lidar_en) {
            g_lidar_en = 1u;
            lidar_try_mount(api);
            active_mask |= (1u << 5);
        }
        if (ext->mfasst_en) {
            g_mfasst_en = 1u;
            g_mfasst_mf_gate = ext->mfasst_mf_gate ? 1u : 0u;
            active_mask |= (1u << 6);
        }
    }

    api->report_status(S5_PID_AF, active_mask ? S5_PSTAT_ACTIVE : S5_PSTAT_IDLE_OFF, 0u,
                       g_af_hits + g_af_s3_promotes + g_af_dfd_rev_cnt + g_lidar_hits,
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
            if (g_lidar_en && (!g_lidar_hooked || !g_lidar_spoofed)) {
                lidar_try_mount(api);
            }
            if (g_mfasst_en) {
                mfasst_poll_tick();
            }
            return 1;
        default:
            return 1;
    }
}
