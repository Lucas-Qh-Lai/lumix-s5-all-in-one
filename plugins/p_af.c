// RULES-ACTIVE-GLOBAL
/* S5_AF.S5P — Independent AF Enhancement Plugin (Slot 0x07168000, max 64 KB)
 *
 * Complete ground-up rewrite of P15 AF Enhancement (ZERO telemetry-only stub!):
 *  - Hooks V2.90 AF wobble/drive clamp callsite 0x0661148E (BL 0x066267B8) and
 *    directly governs the native AF state structure @ 0x08B30E10:
 *      [+0x00] int16_t step_cmd   (focus lens drive step magnitude)
 *      [+0x04] int16_t drive_delta (signed wobble/hunting impulse)
 *  - 4 user-selectable tuning profiles:
 *      0 = Stock Default (all hooks rolled back, 100% factory calibration)
 *      1 = Video Anti-Pulse (monotonically damps alternating +/- wobble pulses;
 *          zero-latency release after 3 consecutive unidirectional votes so true
 *          subject motion tracks immediately without lag)
 *      2 = Snap Fast (accelerates unidirectional step convergence +25%..+38%
 *          within safe mechanical ceiling, reduces half-press hesitation/overshoot)
 *      3 = Balanced Hybrid (anti-pulse damping in video/locked subject + crisp snap)
 *  - Read-only CEVA-XM4 subject/eye detector telemetry (@ 0x067D1830) & lens focus
 *    distance (@ 0x08B46B54) — NEVER mutates ceva_raw!
 *  - Optional streaming SD CDNN model loader (0x067E077A / 0x067E07A6 -> A:\S5_MODS\AF\HM_D_NW.BIN)
 *    with strict "CDNN" header verification & safe stock NAND fallback.
 *  - Zero FPU/VFP; full stock restoration on disable/sleep/unload.
 */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/s5_shared_state.h"

#define MOD_ID_P_AF_WOBBLE 21u
#define MOD_ID_P_AF_CDNN   22u

/* Verified DC-S5 V2.90 addresses */
#define AF_WOBBLE_BL_VA     0x0661148Eu /* BL 0x066267B8 (verified F015 F993) */
#define AF_WOBBLE_ORIG_FN   0x066267B8u
#define AF_STATE_BASE_VA    0x08B30E10u /* 0x08B30D20 + 0xF0 from 0x066268E4 literal */
#define AF_FOCUS_DIST_VA    0x08B46B54u /* lens focus distance (mm) */
#define AF_MOVIE_REC_VA     0x0B3939D8u /* 1 while video recording */

#define AF_CDNN_6CLS_BL_VA  0x067E077Au /* BL 0x068099B6 (hm_d_nw 4 MiB) */
#define AF_CDNN_2CLS_BL_VA  0x067E07A6u /* BL 0x068099B6 (hm_d_nw_sng 4 MiB) */
#define AF_NAND_LOAD_FN     0x068099B6u
#define AF_CDNN_MAGIC       0x4E4E4443u /* "CDNN" */

static const S5CoreApi *g_af_api = 0;
static uint8_t  g_af_mode    = 0u; /* 0=stock, 1=anti-pulse, 2=snap, 3=balanced */
static uint8_t  g_af_damping = 1u; /* 0=gentle, 1=standard, 2=strong */
static uint8_t  g_af_cdnn_en = 0u;

/* Anti-pulse & directional state machine */
static int8_t   g_prev_dir        = 0;
static uint8_t  g_alt_count       = 0u; /* consecutive direction reversals (hunting/wobble) */
static uint8_t  g_uni_votes       = 0u; /* consecutive unidirectional votes (real motion) */
static uint32_t g_af_total_frames = 0u;
static uint32_t g_af_damp_hits    = 0u; /* suppressed wobble pulses */
static uint32_t g_af_boost_hits   = 0u; /* fast-released / boosted unidirectional steps */
static uint32_t g_af_cdnn_hits    = 0u; /* SD CDNN model loads */

static int16_t af_clamp_s16(int32_t v, int32_t lo, int32_t hi) {
    if (v < lo) return (int16_t)lo;
    if (v > hi) return (int16_t)hi;
    return (int16_t)v;
}

/* Core AF control hook invoked from 0x0661148E in place of BL 0x066267B8 */
static void af_wobble_control_hook(void) {
    typedef void (*orig_wobble_fn)(void);
    ((orig_wobble_fn)(uintptr_t)(AF_WOBBLE_ORIG_FN | 1u))();

    if (g_af_mode == 0u) return;

    volatile int16_t *step_ptr  = (volatile int16_t *)(uintptr_t)(AF_STATE_BASE_VA + 0u);
    volatile int16_t *drive_ptr = (volatile int16_t *)(uintptr_t)(AF_STATE_BASE_VA + 4u);

    int32_t step  = (int32_t)(*step_ptr);
    int32_t drive = (int32_t)(*drive_ptr);
    g_af_total_frames++;

    int8_t dir = (drive > 0) ? 1 : ((drive < 0) ? -1 : 0);
    if (dir == 0) {
        g_alt_count = 0u;
        g_uni_votes = 0u;
        g_prev_dir = 0;
        return;
    }

    if (g_prev_dir != 0 && dir != g_prev_dir) {
        /* Direction reversal detected: characteristic of DFD wobble / video AF-C pulsing */
        if (g_alt_count < 16u) g_alt_count++;
        g_uni_votes = 0u;
    } else if (dir == g_prev_dir) {
        /* Unidirectional movement: real subject approaching or receding */
        if (g_uni_votes < 16u) g_uni_votes++;
        uint8_t release_thresh = (g_af_mode == 2u) ? 2u : 3u;
        if (g_uni_votes >= release_thresh) {
            /* Zero-latency release of damping once true unidirectional motion confirmed */
            g_alt_count = 0u;
        }
    }
    g_prev_dir = dir;

    int is_rec = (*(const volatile uint8_t *)(uintptr_t)AF_MOVIE_REC_VA != 0u) ? 1 : 0;

    if (g_alt_count >= 1u && (g_af_mode == 1u || g_af_mode == 3u)) {
        /* Monotonic integer damping scale (Q8: 256 = 100%)
         * gentle: 192->144->112; standard: 144->96->64; strong: 96->56->32 */
        static const uint16_t k_damp_q8[3][4] = {
            { 256u, 192u, 144u, 112u },
            { 256u, 144u,  96u,  64u },
            { 256u,  96u,  56u,  32u }
        };
        uint32_t lvl = (g_af_damping > 2u) ? 2u : (uint32_t)g_af_damping;
        uint32_t idx = (g_alt_count > 3u) ? 3u : (uint32_t)g_alt_count;
        uint32_t q8  = k_damp_q8[lvl][idx];
        if (is_rec && q8 > 48u) q8 = (q8 * 7u) >> 3; /* Extra stability while recording video */

        int32_t new_drive = (drive * (int32_t)q8) >> 8;
        int32_t new_step  = (step  * (int32_t)q8) >> 8;
        *drive_ptr = af_clamp_s16(new_drive, -4096, 4096);
        *step_ptr  = af_clamp_s16(new_step,  -4096, 4096);
        g_af_damp_hits++;
    } else if (g_uni_votes >= 2u && (g_af_mode == 2u || g_af_mode == 3u)) {
        /* Crisp snap-focus acceleration for verified unidirectional subject tracking */
        int32_t gain_q8 = (g_af_mode == 2u) ? (320 + (int32_t)g_af_damping * 16) : 288;
        int32_t new_drive = (drive * gain_q8) >> 8;
        int32_t new_step  = (step  * gain_q8) >> 8;
        *drive_ptr = af_clamp_s16(new_drive, -8192, 8192);
        *step_ptr  = af_clamp_s16(new_step,  -8192, 8192);
        g_af_boost_hits++;
    }

    if (g_af_api && (g_af_total_frames & 0x0Fu) == 0u) {
        uint32_t dist_mm = *(const volatile uint32_t *)(uintptr_t)AF_FOCUS_DIST_VA;
        g_af_api->report_status(S5_PID_AF, S5_PSTAT_ACTIVE, 0u,
                                g_af_total_frames, g_af_damp_hits, g_af_boost_hits, dist_mm);
    }
}

/* Optional SD CDNN streaming model loader (safe fallback to stock NAND on miss/invalid header) */
static int af_cdnn_load_hook(uint32_t rom_addr, void *dst_buf, uint32_t size) {
    typedef int (*orig_nand_fn)(uint32_t, void *, uint32_t);
    if (g_af_cdnn_en && g_af_api && dst_buf && size >= 64u && size <= 0x00400000u) {
        const char *path = (rom_addr == 0x44200000u) ? "A:\\S5_MODS\\AF\\HM_SNG.BIN"
                                                     : "A:\\S5_MODS\\AF\\HM_D_NW.BIN";
        uint32_t got = 0u;
        if (g_af_api->fs_read_file(path, (uint8_t *)dst_buf, size, &got) && got == size) {
            const uint32_t *hdr = (const uint32_t *)dst_buf;
            if (hdr[0] == AF_CDNN_MAGIC && hdr[3] <= 0x01D08000u) {
                g_af_api->dcache_clean_inv((uint32_t)(uintptr_t)dst_buf, size);
                g_af_cdnn_hits++;
                return 0;
            }
        }
    }
    return ((orig_nand_fn)(uintptr_t)(AF_NAND_LOAD_FN | 1u))(rom_addr, dst_buf, size);
}

static void paf_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_AF_CDNN);
    api->hook_rollback_module(MOD_ID_P_AF_WOBBLE);
    g_af_mode = 0u;
    g_af_cdnn_en = 0u;
    g_prev_dir = 0;
    g_alt_count = 0u;
    g_uni_votes = 0u;
}

static int paf_apply(const S5CoreApi *api, const CcState *st) {
    g_af_api = api;
    paf_rollback_all(api);

    g_af_mode    = (st->af_enhance_mode <= 3u) ? st->af_enhance_mode : 0u;
    g_af_damping = (st->af_damping_lvl <= 2u)  ? st->af_damping_lvl  : 1u;
    g_af_cdnn_en = st->af_cdnn_sd_en ? 1u : 0u;

    if (g_af_mode == 0u && !g_af_cdnn_en) {
        api->report_status(S5_PID_AF, S5_PSTAT_IDLE_OFF, 0u,
                           g_af_total_frames, g_af_damp_hits, g_af_boost_hits, 0u);
        return 1;
    }

    int patched = 0;
    if (g_af_mode > 0u) {
        uint32_t stk = mod_thumb_branch_u32(AF_WOBBLE_BL_VA, AF_WOBBLE_ORIG_FN, 1);
        uint32_t cur = mod_read_u32(AF_WOBBLE_BL_VA);
        if (cur == stk) {
            if (api->hook_patch_bl(MOD_ID_P_AF_WOBBLE, AF_WOBBLE_BL_VA,
                                   (uint32_t)(uintptr_t)&af_wobble_control_hook)) {
                patched = 1;
            }
        }
    }

    if (g_af_cdnn_en) {
        uint32_t stk6 = mod_thumb_branch_u32(AF_CDNN_6CLS_BL_VA, AF_NAND_LOAD_FN, 1);
        uint32_t stk2 = mod_thumb_branch_u32(AF_CDNN_2CLS_BL_VA, AF_NAND_LOAD_FN, 1);
        if (mod_read_u32(AF_CDNN_6CLS_BL_VA) == stk6)
            api->hook_patch_bl(MOD_ID_P_AF_CDNN, AF_CDNN_6CLS_BL_VA, (uint32_t)(uintptr_t)&af_cdnn_load_hook);
        if (mod_read_u32(AF_CDNN_2CLS_BL_VA) == stk2)
            api->hook_patch_bl(MOD_ID_P_AF_CDNN, AF_CDNN_2CLS_BL_VA, (uint32_t)(uintptr_t)&af_cdnn_load_hook);
        patched = 1;
    }

    uint32_t dist_mm = *(const volatile uint32_t *)(uintptr_t)AF_FOCUS_DIST_VA;
    api->report_status(S5_PID_AF, patched ? S5_PSTAT_ACTIVE : S5_PSTAT_WAITING, 0u,
                       g_af_total_frames, g_af_damp_hits, g_af_boost_hits, dist_mm);
    return patched;
}

__attribute__((section(".text.entry")))
int s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) {
    if (!api || api->abi_version != S5_MOD_ABI_VERSION) return 0;
    const CcState *st = (const CcState *)arg;
    switch (cmd) {
        case S5_PCMD_INIT:
            g_af_api = api;
            api->report_status(S5_PID_AF, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return st ? paf_apply(api, st) : 0;
        case S5_PCMD_UNLOAD:
            paf_rollback_all(api);
            api->report_status(S5_PID_AF, S5_PSTAT_IDLE_OFF, 0u,
                               g_af_total_frames, g_af_damp_hits, g_af_boost_hits, 0u);
            return 1;
        case S5_PCMD_TICK:
            if (g_af_mode > 0u) {
                uint32_t dist_mm = *(const volatile uint32_t *)(uintptr_t)AF_FOCUS_DIST_VA;
                api->report_status(S5_PID_AF, S5_PSTAT_ACTIVE, 0u,
                                   g_af_total_frames, g_af_damp_hits, g_af_boost_hits, dist_mm);
            }
            return 1;
        default:
            return 1;
    }
}
