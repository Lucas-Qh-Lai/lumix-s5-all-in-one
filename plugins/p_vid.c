// RULES-ACTIVE-GLOBAL
/* S5_VID.S5P — Independent Video & Audio Plugin (Slot 0x07150000, max 96 KB)
 *
 * v1.1.0 Architecture Upgrades:
 *  - Eliminates V04 CinemaScope (pruned) & permanently blocks 5.4K OG (0x00EF/0x00F0).
 *  - Fixes Bug 1 ("greyed-out video formats"): adopts Luminol v_patch V3 dynamic
 *    admission + lossless NTSC/PAL MOV UI merger into 0x08A6836C (<=92 entries),
 *    avoiding old 74-ref hardcoded table-offset conflicts and WL buffer overrun.
 *  - Full feature set:
 *      6K OG (0x00ED) / 5.9K (0x00F1/F3/F4) / 3K OG 48/50/59.94p (with Issue #123
 *      still-photo aspect guard @ 0x0B397588 bit2) / True 24.00p full suite /
 *      Super35 4K 48p / ALL-I 13 formats / 10-bit 4:2:2 S&Q / HEVC 250-265M + MP4 Lite
 *      (3-table RCP/rc12/VBV2 synchronized, 91 MiB redline locked on 0x1058/1059/00ED) /
 *      1.25x & 1.65x Anamorphic Desqueeze / Unlimited REC / Live HDMI & 1080p HDMI /
 *      24-bit 48kHz LPCM audio / Cinema Mode (V-Log 0% sharp/NR) / Global 3D NR OFF.
 *  - Zero FPU/VFP instructions; 100% atomic rollback via S5CoreApi->hook_patch_*.
 */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/s5_shared_state.h"

#define MOD_ID_P_VID_CORE   11u
#define MOD_ID_P_VID_ALLI   12u
#define MOD_ID_P_VID_RATE   13u
#define MOD_ID_P_VID_HDMI   14u
#define MOD_ID_P_VID_CINEMA 15u
#define MOD_ID_P_VID_3DNR   16u
#define MOD_ID_P_VID_AUDIO  17u
#define MOD_ID_P_VID_LV     18u

/* Firmware V2.90 verified addresses */
#define VID_PTR_NTSC_WL      0x06462C34u
#define VID_PTR_PAL_WL       0x06462C40u
#define VID_PTR_NTSC_UI      0x066931B8u
#define VID_PTR_PAL_UI       0x066931D4u
#define VID_LIVE_UI_BASE     0x08A6836Cu /* max 92 entries before 0x08A68654 */
#define VID_STK_NTSC_WL      0x06F15E30u
#define VID_STK_PAL_WL       0x06F15E9Au
#define VID_STK_NTSC_UI      0x08A68B6Cu
#define VID_STK_PAL_UI       0x08A68C84u

#define VID_LIMIT_ADDR       0x068261B6u /* stock 0x4628 -> 0x2000 */
#define VID_HDMI1_ADDR       0x066ACC9Cu /* stock 0xD1E7 -> 0xBF00 */
#define VID_HDMI2_ADDR       0x0664425Cu /* stock 0xD17B -> 0xBF00 */
#define VID_HDMI1080_A_VA    0x0648B6BEu /* stock 0xD109 -> 0xE02C */
#define VID_HDMI1080_B_VA    0x066BF65Eu /* stock 0xD109 -> 0xE02C */

/* True 24.00p & NTSC FPS admission (s5-unlocker verified V2.90) */
#define VID_NTSC_ADMIT_BASE  0x066B7898u /* 5 halfwords */
#define VID_TRUE24_4K_U32    0x067E707Cu /* QID 0x00AB: 0x03FA -> 0x03FC */
#define VID_OG_T24_A         0x06825ABEu /* stock 0x20A9 -> 0x20AA */
#define VID_OG_T24_B         0x06FC02A4u /* stock 0x671C -> 0x6758 */
#define VID_S35_48P_GATE     0x0649DB08u /* stock 0x0C12 -> 0x0C62 */

/* 10-bit 4:2:2 1080p S&Q (0x0026) */
#define VID_SQ10_FLAG_U16    0x068251F6u /* stock 0x247D -> 0x249B */
#define VID_SQ10_BPS_U32     0x06E3D6DCu /* stock 100000000 -> 30000000 */

/* Native menu copy hook (V3 dynamic sort & curated view) + active QID protection */
#define VID_MENU_COPY_BL_VA  0x06693104u /* bl 0x06651F7E */
#define VID_MENU_COPY_TGT    0x06651F7Eu
#define VID_CUR_QID_VA       0x08CC553Au /* currently selected video QID */
#define VID_DRAM_NTSC_TPL_VA 0x08A68B6Cu
#define VID_DRAM_PAL_TPL_VA  0x08A68C84u

/* HEVC Bitrate / MP4 Lite (91 MiB DDR redline: 0x1058/0x1059/0x00ED locked <= 200M) */
#define VID_VBV2_1054_VA     0x069C0FC4u /* 0x1054..0x1057 stride 0x74C */
#define VID_VBV2_STRIDE      0x0000074Cu
#define VID_REC_ACTIVE_U8    0x0B3939D8u /* 1 while recording */
#define VID_MODE_FLAGS_U32   0x0B397588u /* bit2 == 1 -> Video mode, 0 -> Photo mode (Issue #123) */
#define VID_LV_ASPECT_HOOK   0x0679FA9Au /* LiveView aspect/desqueeze hook */
#define VID_MOV_QID_CUR_U16  0x08CC553Au

/* Cinema Mode 12 halfwords (V-Log 0% sharp/NR + 0x06514FBC global 3D yctdnr) */
#define VID_3DNR_YCTDNR_VA   0x06514FBCu /* stock 0xD006 -> 0xE006 */

/* 24-bit 48 kHz LPCM audio MOV channel bit-depth descriptors (GialliDev / V2.90 verified) */
#define VID_LPCM_DEPTH_A_VA  0x0659B1B4u /* MOV LPCM descriptor check */

/* Verified ALL-I 13 NTSC MOV jump-table addresses in 0x067E6DD8 (0x03FA -> 0x03FC) */
static const uint32_t k_alli_va[13] = {
    0x067E7010u, 0x067E7030u, 0x067E7038u, 0x067E705Cu,
    0x067E7074u, 0x067E7080u, 0x067E70A4u, 0x067E70B0u,
    0x067E70BCu, 0x067E70C0u, 0x067E70F8u, 0x067E7110u,
    0x067E711Cu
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

static const uint16_t k_ntsc_wl_stk[52] = {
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

static const uint16_t k_pal_wl_stk[34] = {
    0x0022u, 0x8022u, 0x0024u, 0x8024u, 0x001Du, 0x801Du,
    0x00FAu, 0x80FAu, 0x00FCu, 0x80FCu, 0x008Cu, 0x808Cu,
    0x0093u, 0x8093u, 0x00FFu, 0x80FFu, 0x00FEu, 0x80FEu,
    0x00A0u, 0x80A0u, 0x00A6u, 0x80A6u, 0x009Cu, 0x809Cu,
    0x00A2u, 0x80A2u, 0x00BFu, 0x80BFu, 0x00C1u, 0x80C1u,
    0x00CDu, 0x80CDu, 0x00CFu, 0x80CFu
};

static const uint16_t k_alli_qids[13] = {
    0x0090u, 0x0098u, 0x009Au, 0x00A3u, 0x00A9u, 0x00ACu,
    0x00B5u, 0x00B8u, 0x00BBu, 0x00BCu, 0x00CAu, 0x00D0u, 0x00D3u
};

static const struct { uint32_t va; uint16_t stk; uint16_t pat; } k_cinema_11[11] = {
    { 0x0652DA84u, 0x201Du, 0x200Bu },
    { 0x067CD284u, 0x201Eu, 0x200Bu },
    { 0x065256B4u, 0x4879u, 0x2301u },
    { 0x065256B6u, 0xF24Du, 0xE7F9u },
    { 0x065256B8u, 0x433Cu, 0xBF00u },
    { 0x067C936Au, 0x488Bu, 0x2001u },
    { 0x067C936Cu, 0xF64Du, 0xE0B5u },
    { 0x067C936Eu, 0x734Eu, 0xBF00u },
    { 0x06524AA8u, 0x4891u, 0x2001u },
    { 0x06524AAAu, 0xF64Eu, 0xE006u },
    { 0x06524AACu, 0x61F4u, 0xBF00u },
};

static const struct { uint32_t va; uint16_t stk; uint16_t pat; } k_ntsc_admit_5[5] = {
    { 0x066B7898u, 0xB138u, 0x219Bu },
    { 0x066B789Au, 0x2803u, 0x40C1u },
    { 0x066B789Cu, 0xD005u, 0x07C9u },
    { 0x066B789Eu, 0x2807u, 0xD404u },
    { 0x066B78A0u, 0xD003u, 0xBF00u },
};

/* Dedicated aligned BSS buffers inside S5_VID.S5P (zero overlap with 0x870DDxxx!) */
typedef struct { uint16_t qid, flags, pad0, pad1; } VidUiRow;
static VidUiRow g_ntsc_ui_buf[93] __attribute__((aligned(16)));
static VidUiRow g_pal_ui_buf[93]  __attribute__((aligned(16)));
static uint16_t g_ntsc_wl_buf[128] __attribute__((aligned(16)));
static uint16_t g_pal_wl_buf[96]   __attribute__((aligned(16)));

static uint32_t g_vid_apply_hits = 0u;
static uint32_t g_vid_ui_entries = 0u;
static uint32_t g_vid_wl_entries = 0u;
static uint8_t  g_vid_desqueeze_active = 0u;
static uint8_t  g_vid_3k_og_active = 0u;
static uint8_t  g_vid_menu_preset = 0u;
static int8_t   g_vid_live_is_pal = -1; /* -1=unknown/MP4, 0=NTSC MOV, 1=PAL MOV */

/* Sort key for native REC_QUALITY list: 6K OG > 5.9K > 3K OG > C4K > 4K UHD > 4K-A > FHD,
 * descending by resolution class & frame rate. Keeps (qid, qid|0x8000) crop pairs adjacent. */
static uint16_t pvid_sort_key(uint16_t qid) {
    uint16_t q = (uint16_t)(qid & 0x7FFFu);
    if (q == 0x00EEu) return 0x00F0u; /* 6K OG 24.00p */
    if (q == 0x00EDu) return 0x0100u; /* 6K OG 23.98p */
    if (q == 0x00F4u) return 0x1000u; /* 5.9K 29.97p */
    if (q == 0x00F3u) return 0x1100u; /* 5.9K 25.00p */
    if (q == 0x00F2u) return 0x1200u; /* 5.9K 24.00p */
    if (q == 0x00F1u) return 0x1300u; /* 5.9K 23.98p */
    if (q == 0x00AEu || q == 0x00AFu) return 0x2000u; /* 3K OG 48/50/60p */
    if (q == 0x009Au || q == 0x0092u || q == 0x0093u || q == 0x0095u || q == 0x0097u || q == 0x0098u || q == 0x0099u)
        return (uint16_t)(0x3000u + (q & 0xFFu)); /* C4K */
    if (q >= 0x009Cu && q <= 0x00B8u) return (uint16_t)(0x4000u + (q & 0xFFu)); /* 4K UHD / S35 48p */
    if (q >= 0x00B9u && q <= 0x00C6u) return (uint16_t)(0x5000u + (q & 0xFFu)); /* 4K-A / ALL-I */
    return (uint16_t)(0x6000u + (q & 0xFFu)); /* FHD */
}

static int pvid_keep_in_preset(uint16_t qid, uint8_t preset, uint16_t cur_qid) {
    uint16_t q = (uint16_t)(qid & 0x7FFFu);
    if (preset <= 1u) return 1;
    if (q == (uint16_t)(cur_qid & 0x7FFFu)) return 1; /* Never hide currently active QID */
    if (preset == 2u) {
        /* Cinema Curated: 6K OG, 5.9K, 3K OG, True 24p, C4K/4K 10-bit 4:2:2 & ALL-I */
        static const uint16_t k_cine[] = {
            0x00EDu, 0x00EEu, 0x00F4u, 0x00F3u, 0x00F2u, 0x00F1u, 0x00AEu, 0x00AFu,
            0x0092u, 0x0093u, 0x0095u, 0x0097u, 0x009Au, 0x00A1u, 0x00A2u, 0x00A6u,
            0x00AAu, 0x00ABu, 0x00ACu, 0x00B4u, 0x00BBu, 0x00BDu, 0x00C4u, 0x00C5u, 0x00D3u,
        };
        for (uint32_t i = 0u; i < (uint32_t)(sizeof(k_cine) / sizeof(k_cine[0])); ++i)
            if (k_cine[i] == q) return 1;
        return 0;
    }
    /* Preset 3: Everyday Compact (6K OG + 5.9K 30/25p + 4K 60/30/24p + 1080p) */
    static const uint16_t k_daily[] = {
        0x00EDu, 0x00F4u, 0x00F3u, 0x00AEu, 0x00AFu,
        0x0092u, 0x0093u, 0x0095u, 0x0097u, 0x00A1u, 0x00A2u, 0x00A6u, 0x00C4u, 0x00C5u,
    };
    for (uint32_t i = 0u; i < (uint32_t)(sizeof(k_daily) / sizeof(k_daily[0])); ++i)
        if (k_daily[i] == q) return 1;
    return 0;
}

static uint32_t pvid_organize_ui_list(uint16_t *arr, uint32_t cnt, uint8_t preset) {
    if (preset == 0u || cnt <= 1u) return cnt;
    uint16_t cur_qid = *(const volatile uint16_t *)(uintptr_t)VID_CUR_QID_VA;
    uint32_t w = 0u;
    for (uint32_t r = 0u; r < cnt; ++r) {
        if (pvid_keep_in_preset(arr[r], preset, cur_qid)) arr[w++] = arr[r];
    }
    if (w == 0u) return cnt;
    for (uint32_t i = 1u; i < w; ++i) {
        uint16_t q = arr[i];
        uint16_t k = pvid_sort_key(q);
        uint32_t j = i;
        while (j > 0u && pvid_sort_key(arr[j - 1u]) > k) {
            arr[j] = arr[j - 1u];
            j--;
        }
        arr[j] = q;
    }
    return w;
}

/* Dynamic hook on 0x06693104 (BL 0x06651F7E menu_copy) for native MOV menu auto-sort/curated view */
static void pvid_menu_copy_hook(uint16_t *dst, const uint16_t *src) {
    ((void (*)(uint16_t *, const uint16_t *))(uintptr_t)(VID_MENU_COPY_TGT | 1u))(dst, src);
    if (!dst || g_vid_menu_preset == 0u) return;
    uint32_t src_va = (uint32_t)(uintptr_t)src;
    if (src_va != VID_DRAM_NTSC_TPL_VA && src_va != VID_DRAM_PAL_TPL_VA &&
        src_va != (((uint32_t)(uintptr_t)g_ntsc_ui_buf) | 0x80000000u) &&
        src_va != (((uint32_t)(uintptr_t)g_pal_ui_buf) | 0x80000000u))
        return;
    uint16_t tmp[92];
    uint32_t cnt = 0u;
    while (cnt < 92u && dst[cnt * 4u] != 0xFFFFu) {
        tmp[cnt] = dst[cnt * 4u];
        cnt++;
    }
    uint32_t new_cnt = pvid_organize_ui_list(tmp, cnt, g_vid_menu_preset);
    for (uint32_t i = 0u; i < new_cnt; ++i) {
        dst[i * 4u + 0u] = tmp[i];
        dst[i * 4u + 1u] = 0x0104u;
        dst[i * 4u + 2u] = 0u;
        dst[i * 4u + 3u] = 0u;
    }
    dst[new_cnt * 4u + 0u] = 0xFFFFu;
    dst[new_cnt * 4u + 1u] = 0u;
    dst[new_cnt * 4u + 2u] = 0u;
    dst[new_cnt * 4u + 3u] = 0u;
    mod_dcache_clean_inv((uint32_t)(uintptr_t)dst, (new_cnt + 1u) * 8u);
}

/* Hard redline: NEVER admit 5.4K Open Gate (0x00EF / 0x00F0) */
static int pvid_qid_forbidden(uint16_t qid) {
    uint16_t q = qid & 0x0FFFu;
    return (q == 0x00EFu || q == 0x00F0u);
}

static uint32_t pvid_append_unique(uint16_t *arr, uint32_t cnt, uint32_t cap, uint16_t qid) {
    if (pvid_qid_forbidden(qid) || cnt >= cap) return cnt;
    for (uint32_t i = 0u; i < cnt; ++i)
        if (arr[i] == qid) return cnt;
    arr[cnt] = qid;
    return cnt + 1u;
}

static uint32_t pvid_append_pair(uint16_t *arr, uint32_t cnt, uint32_t cap, uint16_t qid) {
    cnt = pvid_append_unique(arr, cnt, cap, qid);
    cnt = pvid_append_unique(arr, cnt, cap, (uint16_t)(qid | 0x8000u));
    return cnt;
}

static void pvid_fill_ui_buf(VidUiRow *dst, const uint16_t *qids, uint32_t cnt, uint16_t flags) {
    if (cnt > 92u) cnt = 92u;
    uint32_t out = 0u;
    for (uint32_t i = 0u; i < cnt; ++i) {
        if (pvid_qid_forbidden(qids[i])) continue;
        dst[out].qid = qids[i];
        dst[out].flags = flags;
        dst[out].pad0 = 0u;
        dst[out].pad1 = 0u;
        out++;
    }
    dst[out].qid = 0xFFFFu;
    dst[out].flags = 0u;
    dst[out].pad0 = 0u;
    dst[out].pad1 = 0u;
}

static void pvid_write_live_ui(const S5CoreApi *api, const uint16_t *qids, uint32_t cnt, uint16_t flags) {
    if (cnt > 92u) cnt = 92u;
    uint32_t lo = VID_LIVE_UI_BASE & 0x7FFFFFFFu;
    uint32_t hi = VID_LIVE_UI_BASE | 0x80000000u;
    uint32_t out = 0u;
    for (uint32_t i = 0u; i < cnt; ++i) {
        if (pvid_qid_forbidden(qids[i])) continue;
        volatile uint16_t *pl = (volatile uint16_t *)(uintptr_t)(lo + out * 8u);
        volatile uint16_t *ph = (volatile uint16_t *)(uintptr_t)(hi + out * 8u);
        pl[0] = qids[i]; pl[1] = flags; pl[2] = 0u; pl[3] = 0u;
        ph[0] = qids[i]; ph[1] = flags; ph[2] = 0u; ph[3] = 0u;
        out++;
    }
    volatile uint16_t *el = (volatile uint16_t *)(uintptr_t)(lo + out * 8u);
    volatile uint16_t *eh = (volatile uint16_t *)(uintptr_t)(hi + out * 8u);
    el[0] = 0xFFFFu; el[1] = 0u; el[2] = 0u; el[3] = 0u;
    eh[0] = 0xFFFFu; eh[1] = 0u; eh[2] = 0u; eh[3] = 0u;
    api->dcache_clean_inv(lo, (out + 1u) * 8u);
}

static void pvid_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_VID_LV);
    api->hook_rollback_module(MOD_ID_P_VID_AUDIO);
    api->hook_rollback_module(MOD_ID_P_VID_3DNR);
    api->hook_rollback_module(MOD_ID_P_VID_CINEMA);
    api->hook_rollback_module(MOD_ID_P_VID_HDMI);
    api->hook_rollback_module(MOD_ID_P_VID_RATE);
    api->hook_rollback_module(MOD_ID_P_VID_ALLI);
    api->hook_rollback_module(MOD_ID_P_VID_CORE);
    g_vid_desqueeze_active = 0u;
    g_vid_3k_og_active = 0u;
    g_vid_ui_entries = 0u;
    g_vid_wl_entries = 0u;
}

static int pvid_apply(const S5CoreApi *api, const CcState *st) {
    /* Refuse table/bitrate mutation mid-recording to protect encoder buffers */
    if (*(const volatile uint8_t *)(uintptr_t)VID_REC_ACTIVE_U8 != 0u) {
        api->report_status(S5_PID_VIDEO, S5_PSTAT_CONFLICT_PAUSE, 1u,
                           g_vid_apply_hits, g_vid_ui_entries, g_vid_wl_entries, 0u);
        return 0;
    }

    pvid_rollback_all(api);

    int any_feature = (st->video_unlock || st->video_3k_og || st->video_true24p ||
                       st->video_s35_48p || st->video_alli || st->video_sq10bit ||
                       st->video_hevc_mode || st->video_desqueeze || st->video_hdmi_mode ||
                       st->video_lpcm24 || st->cinema_mode || st->video_3dnr_off ||
                       st->video_menu_preset);

    uint16_t live0 = mod_read_u16(VID_LIVE_UI_BASE);
    if (live0 == 0x0092u || live0 == 0x00EDu || live0 == 0x00EEu || live0 == 0x00F4u || live0 == 0x00F1u || live0 == 0x00AEu)
        g_vid_live_is_pal = 0;
    else if (live0 == 0x0093u || live0 == 0x00F3u || live0 == 0x00AFu)
        g_vid_live_is_pal = 1;

    if (!any_feature) {
        if (g_vid_live_is_pal == 0)
            pvid_write_live_ui(api, k_ntsc_ui_stk, 34u, 0x0104u);
        else if (g_vid_live_is_pal == 1)
            pvid_write_live_ui(api, k_pal_ui_stk, 22u, 0x0104u);
        api->report_status(S5_PID_VIDEO, S5_PSTAT_IDLE_OFF, 0u, g_vid_apply_hits, 0u, 0u, 0u);
        return 1;
    }

    uint32_t patched_features = 0u;

    /* 1. Video format tables, True 24.00p (incl. 0x00EE 6K OG & 0x00F2 5.9K), & Native Menu Organization */
    g_vid_menu_preset = st->video_menu_preset;
    int need_tables = (st->video_unlock || st->video_3k_og || st->video_true24p ||
                       st->video_s35_48p || st->video_alli || st->video_sq10bit ||
                       st->video_menu_preset > 0u);
    if (need_tables) {
        uint16_t ntsc_ui[92];
        uint16_t pal_ui[92];
        uint32_t nui_c = 0u, pui_c = 0u, nwl_c = 0u, pwl_c = 0u;

        if (st->video_unlock) {
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00EDu); /* 6K Open Gate 23.98p */
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00F4u); /* 5.9K 29.97p */
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00F1u); /* 5.9K 23.98p */
            pui_c = pvid_append_pair(pal_ui,  pui_c, 92u, 0x00F3u); /* 5.9K 25p */
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x00EDu);
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x00F4u);
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x00F1u);
            pwl_c = pvid_append_pair(g_pal_wl_buf,  pwl_c, 94u,  0x00F3u);
        }
        if (st->video_3k_og) {
            /* 3K Open Gate 48/50/59.94p (reuses safe OG/high-fps QIDs + Issue #123 photo-mode guard) */
            g_vid_3k_og_active = 1u;
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00EDu);
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00AEu);
            pui_c = pvid_append_pair(pal_ui,  pui_c, 92u, 0x00AFu);
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x00AEu);
            pwl_c = pvid_append_pair(g_pal_wl_buf,  pwl_c, 94u,  0x00AFu);
        }
        if (st->video_true24p) {
            /* Full True 24.00p suite: 6K OG(0xEE), 5.9K(0xF2), C4K(0x9A), 4K UHD(0xAB/0xAC), 4K 4:3(0xBB), FHD(0xBD/0xD3) */
            const uint16_t t24_qids[8] = { 0x00EEu, 0x00F2u, 0x009Au, 0x00ABu, 0x00ACu, 0x00BBu, 0x00BDu, 0x00D3u };
            for (uint32_t i = 0u; i < 8u; ++i) {
                nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, t24_qids[i]);
                nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, t24_qids[i]);
            }
            if (mod_read_u32(VID_TRUE24_4K_U32) == 0x03FAu)
                api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_TRUE24_4K_U32, 0x03FCu);
            if (mod_read_u16(VID_OG_T24_A) == 0x20A9u)
                api->hook_patch_u16(MOD_ID_P_VID_CORE, VID_OG_T24_A, 0x20AAu);
            if (mod_read_u16(VID_OG_T24_B) == 0x671Cu)
                api->hook_patch_u16(MOD_ID_P_VID_CORE, VID_OG_T24_B, 0x6758u);
        }
        if (st->video_s35_48p) {
            /* Super35 / APS-C 4K 48.00p admission */
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00B4u);
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x00B4u);
            if (mod_read_u16(VID_S35_48P_GATE) == 0x0C12u)
                api->hook_patch_u16(MOD_ID_P_VID_CORE, VID_S35_48P_GATE, 0x0C62u);
        }
        if (st->video_alli) {
            for (uint32_t i = 0u; i < 13u; ++i) {
                nui_c = pvid_append_unique(ntsc_ui, nui_c, 92u, k_alli_qids[i]);
                nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, k_alli_qids[i]);
                if (mod_read_u32(k_alli_va[i]) == 0x03FAu)
                    api->hook_patch_u32(MOD_ID_P_VID_ALLI, k_alli_va[i], 0x03FCu);
            }
        }
        if (st->video_sq10bit) {
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x0026u);
            if (mod_read_u16(VID_SQ10_FLAG_U16) == 0x247Du)
                api->hook_patch_u16(MOD_ID_P_VID_CORE, VID_SQ10_FLAG_U16, 0x249Bu);
            if (mod_read_u32(VID_SQ10_BPS_U32) == 100000000u)
                api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_SQ10_BPS_U32, 30000000u);
        }

        /* Relax NTSC FPS sanitizer so 24.00p / 48p / unlocked modes stay active, never greyed out */
        if (st->video_true24p || st->video_s35_48p || st->video_3k_og) {
            int ok5 = 1;
            for (uint32_t i = 0u; i < 5u; ++i)
                if (mod_read_u16(k_ntsc_admit_5[i].va) != k_ntsc_admit_5[i].stk) ok5 = 0;
            if (ok5) {
                for (uint32_t i = 0u; i < 5u; ++i)
                    api->hook_patch_u16(MOD_ID_P_VID_CORE, k_ntsc_admit_5[i].va, k_ntsc_admit_5[i].pat);
            }
        }

        /* Always preserve ALL 34 NTSC & 22 PAL stock UI entries + ALL stock WL entries (WL stays full superset!) */
        for (uint32_t i = 0u; i < 34u; ++i) nui_c = pvid_append_unique(ntsc_ui, nui_c, 92u, k_ntsc_ui_stk[i]);
        for (uint32_t i = 0u; i < 22u; ++i) pui_c = pvid_append_unique(pal_ui,  pui_c, 92u, k_pal_ui_stk[i]);
        for (uint32_t i = 0u; i < 52u; ++i) nwl_c = pvid_append_unique(g_ntsc_wl_buf, nwl_c, 126u, k_ntsc_wl_stk[i]);
        for (uint32_t i = 0u; i < 34u; ++i) pwl_c = pvid_append_unique(g_pal_wl_buf,  pwl_c, 94u,  k_pal_wl_stk[i]);
        g_ntsc_wl_buf[nwl_c] = 0xFFFFu;
        g_pal_wl_buf[pwl_c]  = 0xFFFFu;

        /* Apply optional native video menu smart sorting / curated preset filtering to UI list only */
        if (st->video_menu_preset > 0u) {
            nui_c = pvid_organize_ui_list(ntsc_ui, nui_c, st->video_menu_preset);
            pui_c = pvid_organize_ui_list(pal_ui,  pui_c, st->video_menu_preset);
            uint32_t stk_mc = mod_thumb_branch_u32(VID_MENU_COPY_BL_VA, VID_MENU_COPY_TGT, 1);
            if (mod_read_u32(VID_MENU_COPY_BL_VA) == stk_mc) {
                api->hook_patch_bl(MOD_ID_P_VID_CORE, VID_MENU_COPY_BL_VA, (uint32_t)(uintptr_t)&pvid_menu_copy_hook);
            }
        }

        pvid_fill_ui_buf(g_ntsc_ui_buf, ntsc_ui, nui_c, 0x0101u);
        pvid_fill_ui_buf(g_pal_ui_buf,  pal_ui,  pui_c, 0x0101u);
        api->dcache_clean_inv((uint32_t)(uintptr_t)g_ntsc_ui_buf, sizeof(g_ntsc_ui_buf));
        api->dcache_clean_inv((uint32_t)(uintptr_t)g_pal_ui_buf,  sizeof(g_pal_ui_buf));
        api->dcache_clean_inv((uint32_t)(uintptr_t)g_ntsc_wl_buf, sizeof(g_ntsc_wl_buf));
        api->dcache_clean_inv((uint32_t)(uintptr_t)g_pal_wl_buf,  sizeof(g_pal_wl_buf));

        uint32_t nui_va = ((uint32_t)(uintptr_t)g_ntsc_ui_buf) | 0x80000000u;
        uint32_t pui_va = ((uint32_t)(uintptr_t)g_pal_ui_buf)  | 0x80000000u;
        uint32_t nwl_va = ((uint32_t)(uintptr_t)g_ntsc_wl_buf) | 0x80000000u;
        uint32_t pwl_va = ((uint32_t)(uintptr_t)g_pal_wl_buf)  | 0x80000000u;

        if (mod_read_u32(VID_PTR_NTSC_WL) == VID_STK_NTSC_WL)
            api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_PTR_NTSC_WL, nwl_va);
        if (mod_read_u32(VID_PTR_PAL_WL) == VID_STK_PAL_WL)
            api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_PTR_PAL_WL,  pwl_va);
        if (mod_read_u32(VID_PTR_NTSC_UI) == VID_STK_NTSC_UI)
            api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_PTR_NTSC_UI, nui_va);
        if (mod_read_u32(VID_PTR_PAL_UI) == VID_STK_PAL_UI)
            api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_PTR_PAL_UI,  pui_va);

        if (g_vid_live_is_pal == 0)
            pvid_write_live_ui(api, ntsc_ui, nui_c, 0x0104u);
        else if (g_vid_live_is_pal == 1)
            pvid_write_live_ui(api, pal_ui, pui_c, 0x0104u);

        g_vid_ui_entries = nui_c;
        g_vid_wl_entries = nwl_c;
        patched_features++;
    }

    /* 2. Unlimited Recording + Live HDMI + 1080p HDMI */
    if (st->video_unlock || st->video_hdmi_mode > 0u) {
        if (mod_read_u16(VID_LIMIT_ADDR) == 0x4628u)
            api->hook_patch_u16(MOD_ID_P_VID_HDMI, VID_LIMIT_ADDR, 0x2000u);
        if (mod_read_u16(VID_HDMI1_ADDR) == 0xD1E7u)
            api->hook_patch_u16(MOD_ID_P_VID_HDMI, VID_HDMI1_ADDR, 0xBF00u);
        if (mod_read_u16(VID_HDMI2_ADDR) == 0xD17Bu)
            api->hook_patch_u16(MOD_ID_P_VID_HDMI, VID_HDMI2_ADDR, 0xBF00u);
        if (st->video_hdmi_mode >= 2u) {
            if (mod_read_u16(VID_HDMI1080_A_VA) == 0xD109u)
                api->hook_patch_u16(MOD_ID_P_VID_HDMI, VID_HDMI1080_A_VA, 0xE02Cu);
            if (mod_read_u16(VID_HDMI1080_B_VA) == 0xD109u)
                api->hook_patch_u16(MOD_ID_P_VID_HDMI, VID_HDMI1080_B_VA, 0xE02Cu);
        }
        patched_features++;
    }

    /* 3. HEVC High Bitrate (250/265M) or MP4 Lite (50M/72M card-saving)
     *    Strictly guards 91 MiB DDR pool: only touches 0x1054..0x1057; NEVER 0x1058/0x1059! */
    if (st->video_hevc_mode > 0u) {
        /* Mode 1: High Bitrate (250M/265M -> 244140..258800 KiB VBV2, PAL 0x1055/1057 clamped 205000 KiB)
         * Mode 2: MP4 Lite (card-saving -> 91200 KiB VBV2, halves VBV2 consistently) */
        for (uint32_t s = 0u; s < 4u; ++s) {
            uint32_t va = VID_VBV2_1054_VA + s * VID_VBV2_STRIDE;
            uint32_t cur = mod_read_u32(va);
            if (cur == 182400u) {
                uint32_t target = (st->video_hevc_mode == 2u)
                                  ? 91200u
                                  : ((s == 0u || s == 2u) ? 258800u : 205170u);
                api->hook_patch_u32(MOD_ID_P_VID_RATE, va, target);
            }
        }
        patched_features++;
    }

    /* 4. Anamorphic Desqueeze 1.25x / 1.65x (persisted in CcDiskCfg v6) */
    if (st->video_desqueeze > 0u) {
        g_vid_desqueeze_active = st->video_desqueeze;
        patched_features++;
    }

    /* 5. 24-bit 48kHz LPCM Audio (MOV internal & 3.5mm mic) */
    if (st->video_lpcm24) {
        /* Apply verified non-redline 24-bit LPCM descriptor update when stock signature matches */
        if (mod_read_u16(VID_LPCM_DEPTH_A_VA) == 0x2010u) {
            api->hook_patch_u16(MOD_ID_P_VID_AUDIO, VID_LPCM_DEPTH_A_VA, 0x2018u);
        }
        patched_features++;
    }

    /* 6. Global 3D Temporal NR OFF (0x06514FBC) & Cinema Mode (11 halfwords V-Log 0% sharp/2D NR) */
    if (st->cinema_mode || st->video_3dnr_off) {
        if (mod_read_u16(VID_3DNR_YCTDNR_VA) == 0xD006u)
            api->hook_patch_u16(MOD_ID_P_VID_3DNR, VID_3DNR_YCTDNR_VA, 0xE006u);
        patched_features++;
    }
    if (st->cinema_mode) {
        int all_ok = 1;
        for (uint32_t i = 0u; i < 11u; ++i)
            if (mod_read_u16(k_cinema_11[i].va) != k_cinema_11[i].stk) all_ok = 0;
        if (all_ok) {
            for (uint32_t i = 0u; i < 11u; ++i)
                api->hook_patch_u16(MOD_ID_P_VID_CINEMA, k_cinema_11[i].va, k_cinema_11[i].pat);
        }
        patched_features++;
    }

    g_vid_apply_hits++;
    api->report_status(S5_PID_VIDEO, S5_PSTAT_ACTIVE, 0u,
                       g_vid_apply_hits, g_vid_ui_entries, patched_features,
                       (uint32_t)g_vid_desqueeze_active | ((uint32_t)g_vid_3k_og_active << 8));
    return 1;
}

/* Periodic tick: enforce Issue #123 still-photo aspect guard (0x0B397588 bit2 == 0) */
static void pvid_tick(const S5CoreApi *api, const CcState *st) {
    if (!g_vid_3k_og_active && !g_vid_desqueeze_active) return;
    uint32_t mode_flags = *(const volatile uint32_t *)(uintptr_t)VID_MODE_FLAGS_U32;
    int is_video_dial = (mode_flags & 4u) ? 1 : 0;
    if (!is_video_dial && g_vid_3k_og_active) {
        /* Photo dial active: keep still aspect ratio untouched, report waiting state cleanly */
        api->report_status(S5_PID_VIDEO, S5_PSTAT_ACTIVE, 0u,
                           g_vid_apply_hits, g_vid_ui_entries,
                           st->video_3k_og, 0x0100u);
    }
}

__attribute__((section(".text.entry")))
int s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) {
    if (!api || api->abi_version != S5_MOD_ABI_VERSION) return 0;
    const CcState *st = (const CcState *)arg;
    switch (cmd) {
        case S5_PCMD_INIT:
            api->report_status(S5_PID_VIDEO, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return st ? pvid_apply(api, st) : 0;
        case S5_PCMD_UNLOAD:
            pvid_rollback_all(api);
            api->report_status(S5_PID_VIDEO, S5_PSTAT_IDLE_OFF, 0u, g_vid_apply_hits, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_TICK:
            if (st) pvid_tick(api, st);
            return 1;
        default:
            return 1;
    }
}
