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
#include "../mod/s5_vid_catalog.h"
#include "p_vid_og3k.h"

#define MOD_ID_P_VID_CORE   11u
#define MOD_ID_P_VID_ALLI   12u
#define MOD_ID_P_VID_RATE   13u
#define MOD_ID_P_VID_HDMI   14u
#define MOD_ID_P_VID_CINEMA 15u
#define MOD_ID_P_VID_3DNR   16u
#define MOD_ID_P_VID_AUDIO  17u
#define MOD_ID_P_VID_LV     18u
#define MOD_ID_P_VID_DESQ   19u

/* Verified Anamorphic De-Squeeze 12 halfwords (s5-unlocker 9e3ada7: 0x0101 -> 0x0104) */
static const uint32_t k_desq_rom_6[6] = {
    0x8708A41Eu, 0x8708A43Eu, 0x8708AA2Eu,
    0x8708AA4Eu, 0x8708AA7Eu, 0x8708AA9Eu,
};
static const uint32_t k_desq_dram_6[6] = {
    0x08A69A66u, 0x08A69A86u, 0x08A6A076u,
    0x08A6A096u, 0x08A6A0C6u, 0x08A6A0E6u,
};
#define VID_MODEL_ID_VA      0x062B5C00u /* 2 = DC-S5D hardware */
#define VID_SYS_PAL_VA       0x08CC59ECu /* 1 = PAL */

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
#define VID_JT_4KA_60_U32    0x067E7088u /* QID 0x00AE: 0x03FA -> 0x03FC */
#define VID_JT_4KA_50_U32    0x067E708Cu /* QID 0x00AF: 0x03FA -> 0x03FC */
#define VID_JT_4KA_30_U32    0x067E70A0u /* QID 0x00B4: 0x03FA -> 0x03FC */
#define VID_JT_FHD_24_U32    0x067E7120u /* QID 0x00D4: 0x03FA -> 0x03FC */
#define VID_JT_FHD_120_U32   0x067E70E8u /* QID 0x00C6: FHD 119.88p 10b HEVC 150M w/ 48kHz LPCM */
#define VID_JT_FHD_100_U32   0x067E70ECu /* QID 0x00C7: FHD 100.00p PAL 10b HEVC 150M w/ 48kHz LPCM */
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
    { 0x066B7898u, 0xB138u, 0xF240u }, /* movw r1, #0x02BB -> admits {0,1,3,4,5,7,9}: True 24p + 48p + FHD 119.88p! */
    { 0x066B789Au, 0x2803u, 0x21BBu },
    { 0x066B789Cu, 0xD005u, 0x40C1u }, /* lsrs r1, r0 */
    { 0x066B789Eu, 0x2807u, 0x07C9u }, /* lsls r1, r1, #31 */
    { 0x066B78A0u, 0xD003u, 0xD403u }, /* bmi  0x066B78AA */
};

static const struct { uint32_t va; uint16_t stk; uint16_t pat; } k_pal_admit_4[4] = {
    { 0x066B78B4u, 0x2802u, 0xB110u }, /* cbz  r0, 0x066B78BC */
    { 0x066B78B6u, 0xD0F8u, 0x21A2u }, /* movs r1, #0xA2 -> Carry=1 iff r0 in {2=25p, 6=50p, 8=100p}! */
    { 0x066B78B8u, 0x2806u, 0x40C1u }, /* lsrs r1, r0 */
    { 0x066B78BAu, 0xD0F6u, 0xD2F6u }, /* bhs  0x066B78AA */
};

/* Dedicated aligned BSS buffers inside S5_VID.S5P (zero overlap with 0x870DDxxx!) */
typedef struct { uint16_t qid, flags, pad0, pad1; } VidUiRow;
static VidUiRow g_ntsc_ui_buf[93] __attribute__((aligned(16)));
static VidUiRow g_pal_ui_buf[93]  __attribute__((aligned(16)));
static uint16_t g_ntsc_wl_buf[128] __attribute__((aligned(16)));
static uint16_t g_pal_wl_buf[96]   __attribute__((aligned(16)));
static uint16_t g_ntsc_ui_tmp[92]; /* Moved off stack (saves 368B stack!) */
static uint16_t g_pal_ui_tmp[92];
static uint8_t  g_nroff_applied = 0u;
static uint8_t  g_s5d_pal_50p_guarded = 0u;

static uint32_t g_vid_apply_hits = 0u;
static uint32_t g_vid_ui_entries = 0u;
static uint32_t g_vid_wl_entries = 0u;
static uint8_t  g_vid_desqueeze_active = 0u;
static uint8_t  g_vid_3k_og_active = 0u;
static uint8_t  g_vid_menu_preset = 0u;
static uint8_t  g_vid_fav_mask[CC_VID_FAV_BYTES] = { 0u, 0u, 0u, 0u, 0u, 0u };
static int8_t   g_vid_live_is_pal = -1; /* -1=unknown/MP4, 0=NTSC MOV, 1=PAL MOV */

/* Sort key for native REC_QUALITY list: uses canonical 40-entry catalog order
 * (6K OG > 5.9K > 4K-A/3K > C4K > 4K UHD > FHD) while keeping (qid, qid|0x8000) crop pairs adjacent. */
static uint16_t pvid_sort_key(uint16_t qid) {
    uint16_t q = (uint16_t)(qid & 0x7FFFu);
    uint16_t crop_bit = (qid & 0x8000u) ? 1u : 0u;
    int idx = s5_vid_cat_find_qid(q);
    if (idx >= 0) return (uint16_t)(((uint32_t)idx << 1) | crop_bit);
    return (uint16_t)(0x4000u + (q & 0xFFu) * 2u + crop_bit);
}

static int pvid_keep_in_preset(uint16_t qid, uint8_t preset, uint16_t cur_qid) {
    uint16_t q = (uint16_t)(qid & 0x7FFFu);
    if (preset == 0u || preset == 2u) return 1; /* 0=stock/normal, 2=smart sort all */
    if (q == (uint16_t)(cur_qid & 0x7FFFu)) return 1; /* Never hide currently active QID */
    if (preset == 1u) {
        /* Favorites-only mode: show ONLY QIDs starred in vid_fav_mask[6] (if empty, fallback to official) */
        if (s5_vid_fav_count(g_vid_fav_mask) == 0u) {
            int idx = s5_vid_cat_find_qid(q);
            return (idx >= 0) ? ((k_s5_vid_catalog[idx].flags & S5_VF_OFFICIAL) != 0u) : 1;
        }
        int idx = s5_vid_cat_find_qid(q);
        return (idx >= 0) ? (int)s5_vid_fav_get(g_vid_fav_mask, (uint32_t)idx) : 0;
    }
    /* Preset 3: Cinema Curated (6K OG, 5.9K, 3K OG 48/50/60p, 4K-A, C4K, 4K 10-bit 4:2:2 & ALL-I, FHD 120/100p) */
    static const uint16_t k_cine[] = {
        0x00EDu, 0x00EEu, 0x00F4u, 0x00F3u, 0x00F2u, 0x00F1u,
        0x009Du, 0x008Bu, 0x008Cu, 0x009Eu,
        0x00AEu, 0x00AFu, 0x00B4u, 0x00B5u, 0x00B8u, 0x00BBu,
        0x0090u, 0x0094u, 0x00FEu, 0x0096u, 0x0098u, 0x009Au,
        0x009Bu, 0x009Cu, 0x00A1u, 0x00A2u, 0x00A3u, 0x00A8u, 0x00A9u, 0x00ACu,
        0x00C6u, 0x00C7u, 0x00D0u, 0x00D4u,
    };
    for (uint32_t i = 0u; i < (uint32_t)(sizeof(k_cine) / sizeof(k_cine[0])); ++i)
        if (k_cine[i] == q) return 1;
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

/* Dynamic hook on 0x06693104 (BL 0x06651F7E menu_copy) — thread-safe local buffer & alias-safe ptr check! */
static void pvid_menu_copy_hook(uint16_t *dst, const uint16_t *src) {
    ((void (*)(uint16_t *, const uint16_t *))(uintptr_t)(VID_MENU_COPY_TGT | 1u))(dst, src);
    if (!dst || g_vid_menu_preset == 0u) return;
    uint32_t src_lo = ((uint32_t)(uintptr_t)src) & 0x7FFFFFFFu;
    if (src_lo != (VID_DRAM_NTSC_TPL_VA & 0x7FFFFFFFu) &&
        src_lo != (VID_DRAM_PAL_TPL_VA & 0x7FFFFFFFu) &&
        src_lo != (((uint32_t)(uintptr_t)g_ntsc_ui_buf) & 0x7FFFFFFFu) &&
        src_lo != (((uint32_t)(uintptr_t)g_pal_ui_buf) & 0x7FFFFFFFu))
        return;
    uint16_t tmp[92]; /* Local 184B stack buffer eliminates cross-thread race! */
    uint32_t cnt = 0u;
    while (cnt < 92u && dst[cnt * 4u] != 0xFFFFu) {
        tmp[cnt] = dst[cnt * 4u];
        cnt++;
    }
    if (cnt == 0u) return;
    uint32_t new_cnt = pvid_organize_ui_list(tmp, cnt, g_vid_menu_preset);
    if (new_cnt == 0u) return;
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

/* A terminator is an entry too. Restore only while the entire written
 * prefix is still ours: the native menu may have switched profiles. */
#define VID_LIVE_WORDS (93u * 2u)
static uint32_t g_live_before[VID_LIVE_WORDS], g_live_after[VID_LIVE_WORDS];
static uint32_t g_live_words;

static void pvid_restore_live_ui(const S5CoreApi *api) {
    volatile uint32_t *lo = (volatile uint32_t *)(uintptr_t)VID_LIVE_UI_BASE;
    volatile uint32_t *hi = (volatile uint32_t *)(uintptr_t)(VID_LIVE_UI_BASE | 0x80000000u);
    uint32_t words = g_live_words;
    g_live_words = 0u;
    if (!words) return;
    for (uint32_t i = 0; i < words; ++i)
        if (lo[i] != g_live_after[i]) return;
    for (uint32_t i = 0; i < words; ++i) lo[i] = hi[i] = g_live_before[i];
    api->dcache_clean_inv(VID_LIVE_UI_BASE, words * 4u);
}

static void pvid_write_live_ui(const S5CoreApi *api, const uint16_t *qids, uint32_t cnt, uint16_t flags) {
    if (cnt > 92u) cnt = 92u;
    uint32_t lo = VID_LIVE_UI_BASE & 0x7FFFFFFFu;
    uint32_t hi = VID_LIVE_UI_BASE | 0x80000000u;
    for (uint32_t i = 0; i < (cnt + 1u) * 2u; ++i)
        g_live_before[i] = mod_read_u32(lo + i * 4u);
    uint32_t out = 0u;
    for (uint32_t i = 0u; i < cnt; ++i) {
        if (pvid_qid_forbidden(qids[i])) continue;
        volatile uint16_t *pl = (volatile uint16_t *)(uintptr_t)(lo + out * 8u);
        volatile uint16_t *ph = (volatile uint16_t *)(uintptr_t)(hi + out * 8u);
        g_live_after[out * 2u] = qids[i] | ((uint32_t)flags << 16);
        g_live_after[out * 2u + 1u] = 0;
        pl[0] = qids[i]; pl[1] = flags; pl[2] = 0u; pl[3] = 0u;
        ph[0] = qids[i]; ph[1] = flags; ph[2] = 0u; ph[3] = 0u;
        out++;
    }
    volatile uint16_t *el = (volatile uint16_t *)(uintptr_t)(lo + out * 8u);
    volatile uint16_t *eh = (volatile uint16_t *)(uintptr_t)(hi + out * 8u);
    el[0] = 0xFFFFu; el[1] = 0u; el[2] = 0u; el[3] = 0u;
    eh[0] = 0xFFFFu; eh[1] = 0u; eh[2] = 0u; eh[3] = 0u;
    g_live_after[out * 2u] = 0xFFFFu;
    g_live_after[out * 2u + 1u] = 0;
    g_live_words = (out + 1u) * 2u;
    api->dcache_clean_inv(lo, (out + 1u) * 8u);
}

/* Tear-free nroff (k_cinema_11) restore: 3-halfword sites restored tail(2)->head(0)->mid(1) per nroff_core.h! */
static void pvid_nroff_restore_safe(const S5CoreApi *api) {
    if (!g_nroff_applied) return;
    static const uint8_t k_rest_order[11] = { 0u, 1u, 4u, 2u, 3u, 7u, 5u, 6u, 10u, 8u, 9u };
    for (uint32_t i = 0u; i < 11u; ++i) {
        uint8_t idx = k_rest_order[i];
        if (mod_read_u16(k_cinema_11[idx].va) == k_cinema_11[idx].pat) {
            mod_write_u16_dual(k_cinema_11[idx].va, k_cinema_11[idx].stk);
            api->sync_icache(k_cinema_11[idx].va & ~3u, 4u);
        }
    }
    api->hook_rollback_module(MOD_ID_P_VID_CINEMA);
    g_nroff_applied = 0u;
}

static void pvid_rollback_all(const S5CoreApi *api) {
    pvid_restore_live_ui(api);
    pvid_og3k_rollback(api);
    pvid_dir1_sync(api, 0, 0);
    /* Restore 12 desqueeze halfwords (0x0104 -> 0x0101) cleanly */
    if (g_vid_desqueeze_active) {
        for (uint32_t i = 0u; i < 6u; ++i) {
            if (mod_read_u16(k_desq_rom_6[i]) == 0x0104u) mod_write_u16_dual(k_desq_rom_6[i], 0x0101u);
            if (mod_read_u16(k_desq_dram_6[i]) == 0x0104u) mod_write_u16_dual(k_desq_dram_6[i], 0x0101u);
        }
        api->dcache_clean_inv(0x08A69A60u, 0x700u);
    }
    api->hook_rollback_module(MOD_ID_P_VID_DESQ);
    api->hook_rollback_module(MOD_ID_P_VID_LV);
    api->hook_rollback_module(MOD_ID_P_VID_AUDIO);
    api->hook_rollback_module(MOD_ID_P_VID_3DNR);
    pvid_nroff_restore_safe(api);
    api->hook_rollback_module(MOD_ID_P_VID_HDMI);
    api->hook_rollback_module(MOD_ID_P_VID_RATE);
    api->hook_rollback_module(MOD_ID_P_VID_ALLI);
    api->hook_rollback_module(MOD_ID_P_VID_CORE);
    g_vid_desqueeze_active = 0u;
    g_vid_3k_og_active = 0u;
    g_vid_ui_entries = 0u;
    g_vid_wl_entries = 0u;
    g_s5d_pal_50p_guarded = 0u;
}

/* A busy APPLY is not a settled configuration. Keep only a pending bit,
 * never a stale copy of CcState: the latest user setting wins on retry. */
static uint8_t g_vid_apply_pending = 0u;

static int pvid_apply(const S5CoreApi *api, const CcState *st) {
    /* Refuse table/bitrate mutation mid-recording to protect encoder buffers */
    if (*(const volatile uint8_t *)(uintptr_t)VID_REC_ACTIVE_U8 != 0u) {
        g_vid_apply_pending = 1u;
        api->report_status(S5_PID_VIDEO, S5_PSTAT_WAITING, 1u,
                           g_vid_apply_hits, g_vid_ui_entries, g_vid_wl_entries, 0u);
        return 0;
    }

    g_vid_apply_pending = 0u;
    pvid_rollback_all(api);

    int any_feature = (st->video_unlock || st->video_unlimit_rec || st->video_3k_og || st->video_true24p ||
                       st->video_s35_48p || st->video_alli || st->video_sq10bit ||
                       st->video_hevc_mode || st->video_desqueeze || st->video_hdmi_mode ||
                       st->video_lpcm24 || st->cinema_mode || st->video_3dnr_off ||
                       st->video_menu_preset);

    uint16_t live0 = mod_read_u16(VID_LIVE_UI_BASE);
    if (live0 == 0x0092u || live0 == 0x00EDu || live0 == 0x00EEu || live0 == 0x00F4u || live0 == 0x00F1u || live0 == 0x00AEu)
        g_vid_live_is_pal = 0;
    else if (live0 == 0x0093u || live0 == 0x00F3u || live0 == 0x00AFu)
        g_vid_live_is_pal = 1;

    else g_vid_live_is_pal = -1;

    if (!any_feature) {
        api->report_status(S5_PID_VIDEO, S5_PSTAT_IDLE_OFF, 0u, g_vid_apply_hits, 0u, 0u, 0u);
        return 1;
    }

    uint32_t patched_features = 0u;

    /* 1. Video format tables, C4K 60p/50p 10-bit HEVC, True 24.00p, Favorites Filter & Smart Sort */
    g_vid_menu_preset = st->video_menu_preset;
    for (uint32_t i = 0u; i < CC_VID_FAV_BYTES; ++i) g_vid_fav_mask[i] = st->vid_fav_mask[i];
    int has_fav_filter = (st->video_menu_preset == 1u && s5_vid_fav_count(g_vid_fav_mask) > 0u);
    int need_tables = (st->video_unlock || st->video_3k_og || st->video_true24p ||
                       st->video_s35_48p || st->video_alli || st->video_sq10bit ||
                       st->video_menu_preset > 0u);
    if (need_tables) {
        uint16_t *ntsc_ui = g_ntsc_ui_tmp;
        uint16_t *pal_ui = g_pal_ui_tmp;
        uint32_t nui_c = 0u, pui_c = 0u, nwl_c = 0u, pwl_c = 0u;

        int need_hfr120 = 0;
        if (st->video_unlock) {
            need_hfr120 = 1;
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00EDu); /* 6K Open Gate 23.98p */
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00F4u); /* 5.9K 29.97p */
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00F1u); /* 5.9K 23.98p */
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x008Bu); /* C4K 59.94p 10-bit HEVC (native hidden!) */
            nui_c = pvid_append_unique(ntsc_ui, nui_c, 92u, 0x00C6u); /* FHD Full 119.88p 10b HEVC 150M w/ LPCM audio! */
            pui_c = pvid_append_pair(pal_ui,  pui_c, 92u, 0x00F3u); /* 5.9K 25p */
            pui_c = pvid_append_pair(pal_ui,  pui_c, 92u, 0x008Cu); /* C4K 50.00p 10-bit HEVC (native hidden!) */
            pui_c = pvid_append_unique(pal_ui,  pui_c, 92u, 0x00C7u); /* FHD Full 100.00p PAL 10b HEVC 150M w/ LPCM audio! */
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x00EDu);
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x00F4u);
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x00F1u);
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x008Bu);
            nwl_c = pvid_append_unique(g_ntsc_wl_buf, nwl_c, 126u, 0x00C6u);
            pwl_c = pvid_append_pair(g_pal_wl_buf,  pwl_c, 94u,  0x00F3u);
            pwl_c = pvid_append_pair(g_pal_wl_buf,  pwl_c, 94u,  0x008Cu);
            pwl_c = pvid_append_unique(g_pal_wl_buf,  pwl_c, 94u,  0x00C7u);
        }
        if (st->video_3k_og) {
            /* Real 3K Open Gate (2880x1920 3:2, IMX410 2x2 full-sensor binning, 48/50/59.94p) + 4K-A 4:3!
             *   mode 1 = 48.00p NTSC (0x009D)
             *   mode 2 = 59.94p NTSC (0x008B) + 50.00p PAL (0x008C)
             *   mode 3 = All 48.00p / 50.00p / 59.94p */
            uint8_t og_m = st->video_3k_og;
            if (og_m > 3u) og_m = 3u;
            g_vid_3k_og_active = og_m;
            if (og_m == 1u || og_m == 3u) {
                nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x009Du); /* 3K Open Gate 48.00p (2880x1920 3:2) */
                nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x009Du);
            }
            if (og_m == 2u || og_m == 3u) {
                nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x008Bu); /* 3K Open Gate 59.94p (2880x1920 3:2) */
                nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x008Bu);
                /* Luminol-S5D safety gate: DC-S5D + PAL 3K OG 50p blanks PAL menu! */
                int is_s5d = (*(const volatile uint16_t *)(uintptr_t)VID_MODEL_ID_VA == 2u) ? 1 : 0;
                int is_pal = (*(const volatile uint8_t *)(uintptr_t)VID_SYS_PAL_VA == 1u) ? 1 : 0;
                if (is_s5d && is_pal) {
                    g_s5d_pal_50p_guarded = 1u;
                } else {
                    pui_c = pvid_append_pair(pal_ui,  pui_c, 92u, 0x008Cu); /* 3K Open Gate 50.00p */
                    pwl_c = pvid_append_pair(g_pal_wl_buf,  pwl_c, 94u,  0x008Cu);
                }
            }
            /* Also keep 4K-A 4:3 Anamorphic (0x00AE / 0x00AF / 0x00B4) admitted */
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00AEu);
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00B4u);
            pui_c = pvid_append_pair(pal_ui,  pui_c, 92u, 0x00AFu);
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x00AEu);
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x00B4u);
            pwl_c = pvid_append_pair(g_pal_wl_buf,  pwl_c, 94u,  0x00AFu);
            if (mod_read_u32(VID_JT_4KA_60_U32) == 0x03FAu)
                api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_JT_4KA_60_U32, 0x03FCu);
            if (mod_read_u32(VID_JT_4KA_50_U32) == 0x03FAu)
                api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_JT_4KA_50_U32, 0x03FCu);
            if (mod_read_u32(VID_JT_4KA_30_U32) == 0x03FAu)
                api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_JT_4KA_30_U32, 0x03FCu);
            /* Apply full IMX410 2x2-binning DIR1/TG48/HEVC/VCL/PB1-T4 + Issue #123 LV aspect hook */
            uint8_t og_sync_m = og_m;
            if (g_s5d_pal_50p_guarded && og_sync_m == 2u) og_sync_m = 0u;
            else if (g_s5d_pal_50p_guarded && og_sync_m == 3u) og_sync_m = 1u;
            pvid_og3k_sync(api, og_sync_m);
        }
        if (st->video_true24p) {
            /* Full True 24.00p suite: 6K OG(0xEE), 5.9K(0xF2), C4K(0x9A), 4K(0xAB/0xAC), 4K-A(0xBB), FHD(0xD3/0xD4) */
            const uint16_t t24_qids[8] = { 0x00EEu, 0x00F2u, 0x009Au, 0x00ABu, 0x00ACu, 0x00BBu, 0x00D3u, 0x00D4u };
            for (uint32_t i = 0u; i < 8u; ++i) {
                nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, t24_qids[i]);
                nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, t24_qids[i]);
            }
            if (mod_read_u32(VID_TRUE24_4K_U32) == 0x03FAu)
                api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_TRUE24_4K_U32, 0x03FCu);
            if (mod_read_u32(VID_JT_FHD_24_U32) == 0x03FAu)
                api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_JT_FHD_24_U32, 0x03FCu);
            if (mod_read_u16(VID_OG_T24_A) == 0x20A9u)
                api->hook_patch_u16(MOD_ID_P_VID_CORE, VID_OG_T24_A, 0x20AAu);
            if (mod_read_u16(VID_OG_T24_B) == 0x671Cu)
                api->hook_patch_u16(MOD_ID_P_VID_CORE, VID_OG_T24_B, 0x6758u);
        }
        if (st->video_s35_48p) {
            /* Super35 / APS-C 4K 48.00p admission (0x009E real UHD 48p + 0x00B4 4K-A compat) */
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x009Eu);
            nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, 0x00B4u);
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x009Eu);
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x00B4u);
            if (mod_read_u32(VID_JT_4KA_30_U32) == 0x03FAu)
                api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_JT_4KA_30_U32, 0x03FCu);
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
        /* In Favorites-only mode, auto-admit any starred non-official catalog QID into UI/WL + jump table */
        if (has_fav_filter) {
            for (uint32_t i = 0u; i < CC_VID_CAT_COUNT; ++i) {
                if (!s5_vid_fav_get(g_vid_fav_mask, i)) continue;
                uint16_t fq = k_s5_vid_catalog[i].qid;
                if (fq == 0x00C6u || fq == 0x00C7u) {
                    need_hfr120 = 1;
                    if (fq == 0x00C7u) {
                        pui_c = pvid_append_unique(pal_ui, pui_c, 92u, fq);
                        pwl_c = pvid_append_unique(g_pal_wl_buf, pwl_c, 94u, fq);
                    } else {
                        nui_c = pvid_append_unique(ntsc_ui, nui_c, 92u, fq);
                        nwl_c = pvid_append_unique(g_ntsc_wl_buf, nwl_c, 126u, fq);
                    }
                    continue;
                }
                if (k_s5_vid_catalog[i].flags & S5_VF_PAL) {
                    pui_c = pvid_append_pair(pal_ui, pui_c, 92u, fq);
                    pwl_c = pvid_append_pair(g_pal_wl_buf, pwl_c, 94u, fq);
                } else {
                    nui_c = pvid_append_pair(ntsc_ui, nui_c, 92u, fq);
                    nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, fq);
                }
                if (k_s5_vid_catalog[i].flags & S5_VF_ALLI) {
                    for (uint32_t j = 0u; j < 13u; ++j)
                        if (k_alli_qids[j] == fq && mod_read_u32(k_alli_va[j]) == 0x03FAu)
                            api->hook_patch_u32(MOD_ID_P_VID_ALLI, k_alli_va[j], 0x03FCu);
                }
            }
        }
        if (need_hfr120) {
            if (mod_read_u32(VID_JT_FHD_120_U32) == 0x03FAu)
                api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_JT_FHD_120_U32, 0x03FCu);
            if (mod_read_u32(VID_JT_FHD_100_U32) == 0x03FAu)
                api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_JT_FHD_100_U32, 0x03FCu);
        }
        if (st->video_sq10bit) {
            nwl_c = pvid_append_pair(g_ntsc_wl_buf, nwl_c, 126u, 0x0026u);
            if (mod_read_u16(VID_SQ10_FLAG_U16) == 0x247Du)
                api->hook_patch_u16(MOD_ID_P_VID_CORE, VID_SQ10_FLAG_U16, 0x249Bu);
            if (mod_read_u32(VID_SQ10_BPS_U32) == 100000000u)
                api->hook_patch_u32(MOD_ID_P_VID_CORE, VID_SQ10_BPS_U32, 30000000u);
        }

        /* Sync NTSC + PAL DIR1 sensor mode tables for 3K OG 48p (0x62/0x92) & FHD 119.88p/100.00p (0x0E/0x5E/0x8E) */
        int need_og48 = (g_vid_3k_og_active == 1u || g_vid_3k_og_active == 3u);
        pvid_dir1_sync(api, (need_og48 || need_hfr120) ? 1 : 0, need_hfr120 ? 1 : 0);

        /* Relax NTSC & PAL FPS sanitizers so True 24p / 48p / FHD 119.88p & 100.00p stay active, never greyed out */
        if (st->video_true24p || st->video_s35_48p || st->video_3k_og || need_hfr120) {
            int ok5 = 1;
            for (uint32_t i = 0u; i < 5u; ++i)
                if (mod_read_u16(k_ntsc_admit_5[i].va) != k_ntsc_admit_5[i].stk) ok5 = 0;
            if (ok5) {
                for (uint32_t i = 0u; i < 5u; ++i)
                    api->hook_patch_u16(MOD_ID_P_VID_CORE, k_ntsc_admit_5[i].va, k_ntsc_admit_5[i].pat);
            }
        }
        if (need_hfr120) {
            int ok4 = 1;
            for (uint32_t i = 0u; i < 4u; ++i)
                if (mod_read_u16(k_pal_admit_4[i].va) != k_pal_admit_4[i].stk) ok4 = 0;
            if (ok4) {
                for (uint32_t i = 0u; i < 4u; ++i)
                    api->hook_patch_u16(MOD_ID_P_VID_CORE, k_pal_admit_4[i].va, k_pal_admit_4[i].pat);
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

        g_vid_ui_entries = g_vid_live_is_pal == 1 ? pui_c : nui_c;
        g_vid_wl_entries = g_vid_live_is_pal == 1 ? pwl_c : nwl_c;
        patched_features++;
    }

    /* 2. Standalone Unlimited Recording Time (0x068261B6: 0x4628 -> 0x2000) */
    if (st->video_unlimit_rec) {
        if (mod_read_u16(VID_LIMIT_ADDR) == 0x4628u)
            api->hook_patch_u16(MOD_ID_P_VID_HDMI, VID_LIMIT_ADDR, 0x2000u);
        patched_features++;
    }
    /* 2b. Live HDMI + 1080p HDMI */
    if (st->video_hdmi_mode > 0u) {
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

    /* 4. Real 12-Halfword Anamorphic Desqueeze Persistence (s5-unlocker 9e3ada7: 0x0101 -> 0x0104) */
    if (st->video_desqueeze > 0u) {
        g_vid_desqueeze_active = st->video_desqueeze;
        int all_desq_ok = 1;
        for (uint32_t i = 0u; i < 6u; ++i) {
            uint16_t rv = mod_read_u16(k_desq_rom_6[i]);
            uint16_t dv = mod_read_u16(k_desq_dram_6[i]);
            if ((rv != 0x0101u && rv != 0x0104u) || (dv != 0x0101u && dv != 0x0104u)) all_desq_ok = 0;
        }
        if (all_desq_ok) {
            for (uint32_t i = 0u; i < 6u; ++i) {
                if (mod_read_u16(k_desq_rom_6[i]) == 0x0101u)
                    api->hook_patch_u16(MOD_ID_P_VID_DESQ, k_desq_rom_6[i], 0x0104u);
                if (mod_read_u16(k_desq_dram_6[i]) == 0x0101u)
                    mod_write_u16_dual(k_desq_dram_6[i], 0x0104u);
            }
            api->dcache_clean_inv(0x08A69A60u, 0x700u);
        }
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

    /* 6. Global 3D Temporal NR OFF (0x06514FBC) & Cinema Mode (tear-free order per nroff_core.h!) */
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
            /* Tear-free 3-halfword order: mid(1) -> tail(2) -> head(0)! */
            static const uint8_t k_app_order[11] = { 0u, 1u, 3u, 4u, 2u, 6u, 7u, 5u, 9u, 10u, 8u };
            for (uint32_t i = 0u; i < 11u; ++i) {
                uint8_t idx = k_app_order[i];
                api->hook_patch_u16(MOD_ID_P_VID_CINEMA, k_cinema_11[idx].va, k_cinema_11[idx].pat);
            }
            g_nroff_applied = 1u;
        }
        patched_features++;
    }

    g_vid_apply_hits++;
    api->report_status(S5_PID_VIDEO, S5_PSTAT_ACTIVE, g_s5d_pal_50p_guarded ? 1u : 0u,
                       g_vid_apply_hits, g_vid_ui_entries, patched_features,
                       (uint32_t)g_vid_desqueeze_active | ((uint32_t)g_vid_3k_og_active << 8) |
                       ((uint32_t)g_s5d_pal_50p_guarded << 16));
    return 1;
}

/* Periodic tick: self-heal PB1/PB3 3K OG patches + enforce Issue #123 still-photo aspect guard */
static void pvid_tick(const S5CoreApi *api, const CcState *st) {
    /* Core calls TICK in clean live view, outside native menus. A pending
     * setting must be retried even if no old video feature was active.
     * Do not call APPLY until the recording guard is clear, and let APPLY
     * re-check the guard to cover a recording start between the two reads. */
    if (g_vid_apply_pending) {
        if (*(const volatile uint8_t *)(uintptr_t)VID_REC_ACTIVE_U8 != 0u) return;
        (void)pvid_apply(api, st);
        return;
    }
    if (!g_vid_3k_og_active && !g_vid_desqueeze_active) return;
    /* Never run live PB1/PB3 code-patching + ICIALLUIS while native menu or Playback is open */
    const volatile uint8_t *osd = (const volatile uint8_t *)(uintptr_t)0x0B392E90u;
    int menu_or_pb = (*(const volatile uint8_t *)(uintptr_t)0x08AA0CA7u == 2u) ||
                     osd[0] || osd[1] || osd[2] || osd[0x43] || osd[0x44];
    if (g_vid_3k_og_active && !menu_or_pb && *(const volatile uint8_t *)(uintptr_t)VID_REC_ACTIVE_U8 == 0u) {
        pvid_og3k_heal_tick(api);
    }
    uint32_t mode_flags = *(const volatile uint32_t *)(uintptr_t)VID_MODE_FLAGS_U32;
    int is_video_dial = (mode_flags & 4u) ? 1 : 0;
    if (!is_video_dial && g_vid_3k_og_active) {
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
            g_vid_apply_pending = 0u;
            api->report_status(S5_PID_VIDEO, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return st ? pvid_apply(api, st) : 0;
        case S5_PCMD_UNLOAD:
            g_vid_apply_pending = 0u;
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
