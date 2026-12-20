// RULES-ACTIVE-GLOBAL
/* S5_SYS.S5P — Independent Storage, Playback 3.77x Fix, Safe Format, CleanSD,
 * 27-Language, Anti-Flicker Menu Wallpaper (MBG3), 48kHz Resampled Custom SFX (Bank A/B),
 * LUMIX Flow Monitor & GPS Plugin
 * Slot: 0x071E0000 (max 96 KB), Zero FPU/VFP
 *
 * v1.2.0 Critical Security & Functional Upgrades:
 *  - REMOVED ALL writes to 0x0F000000..0x0F9FFFFF (20_osdover.bin FDL Font redline!).
 *      * AF/UI Beep Mute now points Bank A (addr/addr2) AND Bank B (bank_b_addr/bank_b_addr2)
 *        to a 4 KiB 128B-aligned zero-filled static buffer inside S5_SYS.S5P .bss!
 *      * Custom WAV SFX (up to 64 slots metadata / 28 hardware sound table entries, NAMES.TXT ready)
 *        allocates DMA-safe 128B-aligned PCM buffers via Core api->heap_alloc() (zero 0x0F000000 touch!).
 *      * Proper RIFF chunk walker ('data' chunk may follow 'LIST'/'JUNK'!), Bank A only custom override,
 *        full snapshot+restore of all 4 pointer fields + size.
 *  - ADDED Safe SD Media Cleanup (`cleansd`, custom cmd 10u):
 *      * Whitelists ONLY A:\DCIM\ (and optionally A:\PRIVATE\ / AVCHD when ext->cleansd_priv == 1).
 *      * Async batch unlink (<= 8 files/tick) so camera UI stays responsive; skips RDONLY files by default.
 *      * NEVER touches S5_MOD.BIN, S5_MODS\, MODS\, S5_CC.CFG, S5_UD_*.BIN, LUTs, or S5_AF\.
 *  - Added MBG3 config snapshot + restore on rollback.
 *  - Added dynamic 09_postboot5 retry/heal for usb_flow_monitor (DC-S9 PID 0x2384) inside TICK.
 *  - Fixed sd_power_mode / sd_slot1_fast rollback tracking so switching OFF cleanly unhooks.
 */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/s5_shared_state.h"
#include "../mod/payloads_embed.h"

#define MOD_ID_P_SYS_SD_PB   71u
#define MOD_ID_P_SYS_SD_PWR  72u
#define MOD_ID_P_SYS_SAFEFMT 73u
#define MOD_ID_P_SYS_LANG    74u
#define MOD_ID_P_SYS_MBG     75u
#define MOD_ID_P_SYS_FLOW    76u

/* 1. PR #103 Playback 3.77x Speedup */
#define SD_PB_REMOUNT_BL_VA  0x064335AAu
#define SD_PB_REMOUNT_TGT    0x06427E60u
#define SD_DRV_OBJ_TBL_VA    0x08AA703Cu
#define SD_DRV_VTBL_TBL_VA   0x08AA702Cu

/* 2. SD Power 400/600/800mA + Slot 1 Fast Probe (NEVER touch 0x063C1982!) */
#define SD_POWER_BL_VA       0x064BBE6Au
#define SD_POWER_ORIG_TGT    0x064BB53Au
#define SD_SLOT1_BL_VA       0x063CA3AEu
#define SD_SLOT1_ORIG_TGT    0x063BFE16u
#define SD_HANDLES_BASE_VA   0x08AF6018u
#define SD_SLOT1_CACHE_VA    (0x08AB0774u + 0x2Cu)

/* 3. Safe Format */
#define SAFEFMT_BL_VA        0x063EAE94u
#define SAFEFMT_ORIG_TGT     0x063EACFAu

/* 4. 27-Language Unlock */
#define LANG_PB1_BL1_VA      0x0727B8F4u
#define LANG_PB1_BL1_TGT     0x0736368Au

/* 5. MBG3 Custom Wallpaper + Anti-Flicker Gate (EXACT offsets from third_party/menu_bg/menu_bg_meta.json!) */
#define MBG_CAVE_SIDEBAR     0x8726102Eu
#define MBG_CAVE_PAGE        0x87261354u
#define MBG_CONFIG_VA        0x87261E64u /* page + 0xB10 data field */
#define MBG_CAVE_ROW         0x87266AA6u
#define MBG_CAVE_CLEAR       0x87266C40u
#define MBG_CALL_ROW         0x0736D686u /* 05_postboot1 bl -> 0x07266AA6 */
#define MBG_ORIG_ROW         0xFA0EF02Au
#define MBG_CALL_EMPTY_ROW   0x0736D442u /* 05_postboot1 bl -> 0x07266AA6 */
#define MBG_ORIG_EMPTY_ROW   0xFB30F02Au
#define MBG_CALL_CLEAR       0x07372D2Cu /* 05_postboot1 bl -> 0x07266C40 */
#define MBG_ORIG_CLEAR       0xFF88F7FFu
#define MBG_CALL_SB_BG       0x0736A51Cu /* 05_postboot1 bl -> 0x0726102E */
#define MBG_ORIG_SB_BG       0xFD87F7CEu
#define MBG_CALL_SB_TAB      0x0736A732u /* 05_postboot1 bl -> 0x0726102E */
#define MBG_ORIG_SB_TAB      0xFC7CF7CEu
#define MBG_CALL_PAGE        0x07372D44u /* 05_postboot1 bl -> 0x07261354 */
#define MBG_ORIG_PAGE        0xFB06F7FAu
#define MBG_ASSET_BASE       0x87C10000u
#define MBG_MAX_FILE_BYTES   63488u      /* menu_bg_meta.json max_encoded = 63488 */
#define MBG_DISP_SCREEN_VA   0x0B392E98u

/* 6. Safe Custom WAV SFX (Bank A/B descriptor table @ 0x06E35100; ZERO 0x0F000000 writes!) */
#define SFX_SOUND_TABLE_VA   0x06E35100u
#define SFX_NATIVE_RATE      48000u
#define SFX_MAX_SLOTS        28u
#define SFX_LIB_CAP          64u
#define SFX_DMA_TAIL_BYTES   2048u

/* 7. Wired USB-C Phone Monitor (lumixlflow: DC-S9 PID 0x2384 in 09_postboot5) */
#define FLOW_PB5_PID1_VA     0x07F75902u
#define FLOW_PB5_PID2_VA     0x07F75AEEu

/* 8. Native GPS 16B coordinate injector */
#define GPS_APPLY_16B_FN     0x066F0D72u

/* 9. Safe SD Card Media Cleanup (cleansd custom command — shared ABI in mod/s5_shared_state.h!) */
#define SYS_CMD_CLEANSD      S5_SYS_CMD_CLEANSD
#define CLEANSD_QUEUE_CAP    64u

typedef struct {
    uint32_t id;
    uint32_t addr;         /* Bank A primary */
    uint32_t addr2;        /* Bank A secondary */
    uint32_t bank_b_addr;  /* Bank B primary */
    uint32_t bank_b_addr2; /* Bank B secondary */
    uint32_t size;
    uint32_t cfg_ptr;
    uint32_t flags;
} SfxEntry;

static const S5CoreApi *g_sys_api = 0;
static uint8_t  g_sd_pb_fix_en   = 0u;
static uint32_t g_sd_pb_skips    = 0u;
static uint32_t g_sd_pb_uhs2_pt  = 0u;
static uint16_t g_sd_max_ma      = 0u;
static uint8_t  g_sd_hot_mask    = 0u;
static uint8_t  g_sd_cache_fixed = 0u;
static uint8_t  g_safefmt_en     = 0u;
static uint32_t g_safefmt_blocks = 0u;
static uint8_t  g_lang_en        = 0u;
static uint8_t  g_mbg_loaded     = 0u;
static uint8_t  g_mbg_hooked     = 0u;
static uint32_t g_mbg_saved_cfg  = 0u;
static uint8_t  g_mbg_cfg_saved  = 0u;
static uint8_t  g_mbg_caves_saved = 0u;
static uint8_t  g_mbg_orig_row[sizeof(PAY_MBG3_ROW)];
static uint8_t  g_mbg_orig_clear[sizeof(PAY_MBG3_CLEAR)];
static uint8_t  g_mbg_orig_sidebar[sizeof(PAY_MBG3_SIDEBAR)];
static uint8_t  g_mbg_orig_page[sizeof(PAY_MBG3_PAGE)];

/* SFX state + static 128B-aligned DMA silence buffer (NEVER touches 0x0F000000!) */
static uint8_t  g_sfx_inited     = 0u;
static SfxEntry g_sfx_orig[SFX_MAX_SLOTS];
static void    *g_sfx_heap_ptrs[SFX_MAX_SLOTS];
static uint32_t g_sfx_loaded_cnt = 0u;
static uint8_t  g_sfx_silence[4096] __attribute__((aligned(128)));
static uint8_t  g_wav_tmp[16384] __attribute__((aligned(32)));

static uint8_t  g_flow_en        = 0u;
static uint8_t  g_flow_patched   = 0u;
static uint8_t  g_gps_en         = 0u;
static uint32_t g_gps_writes     = 0u;

/* CleanSD async batch state */
static char     g_clean_queue[CLEANSD_QUEUE_CAP][48];
static uint32_t g_clean_q_cnt    = 0u;
static uint32_t g_clean_q_pos    = 0u;
static uint32_t g_clean_deleted  = 0u;
static uint32_t g_clean_skipped  = 0u;
static uint8_t  g_clean_active   = 0u;

static inline uint32_t sys_rd_u32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint16_t sys_rd_u16le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

/* ---- 1. PR #103 Playback 3.77x Speedup Hook ---- */
static uint32_t sd_playback_remount_hook(uint32_t slot, uint32_t mode) {
    typedef uint32_t (*orig_remount_fn)(uint32_t, uint32_t);
    if (g_sd_pb_fix_en && mode == 2u) {
        uint32_t s = slot & 0xFFu;
        if (s < 4u) {
            uint32_t drv_obj = *(const volatile uint32_t *)(uintptr_t)(SD_DRV_OBJ_TBL_VA + s * 4u);
            uint32_t vtbl    = *(const volatile uint32_t *)(uintptr_t)(SD_DRV_VTBL_TBL_VA + s * 4u);
            if (drv_obj != 0u && vtbl != 0u) {
                typedef uint32_t (*ioctl_fn)(uint32_t, uint32_t, uint32_t, uint32_t *, uint32_t *);
                uint32_t fn_ptr = *(const volatile uint32_t *)(uintptr_t)(vtbl + 0x1Cu);
                if (fn_ptr != 0u) {
                    uint32_t card_info = 0u, err_out = 0u;
                    uint32_t rc = ((ioctl_fn)(uintptr_t)(fn_ptr | 1u))(drv_obj, 7u, 0u, &card_info, &err_out);
                    if (rc == 0u) {
                        if ((card_info & (1u << 29)) == 0u) {
                            g_sd_pb_skips++;
                            if (g_sys_api) {
                                g_sys_api->report_status(S5_PID_SYSTEM, S5_PSTAT_ACTIVE, 0u,
                                                         g_sd_pb_skips, g_sd_pb_uhs2_pt, g_safefmt_blocks, g_sfx_loaded_cnt);
                            }
                            return 0u;
                        }
                        g_sd_pb_uhs2_pt++;
                    }
                }
            }
        }
    }
    return ((orig_remount_fn)(uintptr_t)(SD_PB_REMOUNT_TGT | 1u))(slot, mode);
}

/* ---- 2. SD Power 400/600/800mA + Slot 1 Fast Probe Hooks ---- */
static uint32_t sd_power_hook(uint32_t handle, uint32_t req_code, uint32_t a2, uint32_t a3) {
    typedef uint32_t (*orig_pwr_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    orig_pwr_fn p_fn = (orig_pwr_fn)(uintptr_t)(SD_POWER_ORIG_TGT | 1u);
    uint32_t max_code = (g_sd_max_ma >= 800u) ? 0x30u : (g_sd_max_ma >= 600u) ? 0x20u : (g_sd_max_ma >= 400u) ? 0x10u : req_code;
    uint32_t try_code = (req_code >= max_code) ? req_code : max_code;
    uint32_t rc = p_fn(handle, try_code, a2, a3);
    if (rc == 0x16u && g_sd_max_ma > 200u) {
        static const uint32_t k_tiers[3] = { 0x30u, 0x20u, 0x10u };
        for (uint32_t i = 0u; i < 3u; ++i) {
            if (k_tiers[i] < try_code && k_tiers[i] <= max_code) {
                rc = p_fn(handle, k_tiers[i], a2, a3);
                if (rc != 0x16u) break;
            }
        }
    }
    return rc;
}

static void sd_hot_upgrade_mounted(uint32_t max_ma) {
    typedef uint32_t (*sdd_ioctl_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    sdd_ioctl_fn p_ioctl = (sdd_ioctl_fn)(uintptr_t)(SD_SLOT1_ORIG_TGT | 1u);
    uint32_t max_tier = (max_ma >= 800u) ? 3u : (max_ma >= 600u) ? 2u : (max_ma >= 400u) ? 1u : 0u;
    g_sd_hot_mask = 0u;
    if (max_tier == 0u) return;
    for (uint32_t slot = 0u; slot < 2u; ++slot) {
        uint32_t h = mod_read_u32(SD_HANDLES_BASE_VA + slot * 4u);
        if (h < 0x06000000u || h >= 0x20000000u || (h & 3u) != 0u) continue;
        uint32_t bus_mode = mod_read_u32(h + 0x34Cu);
        uint32_t cap = mod_read_u32(h + 0xE8u);
        if (bus_mode == 0u && (cap & 0xFu) >= 2u && ((cap >> 4) & 0xFu) == 0u) {
            for (uint32_t tier = max_tier; tier >= 1u; --tier) {
                if (p_ioctl(h, 0x33u, tier, 0u) == 0u) {
                    g_sd_hot_mask |= (uint8_t)(1u << slot);
                    break;
                }
            }
        }
    }
}

static uint32_t sd_probe_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    if ((r2 & 0xFFu) == 0x41u) r2 = (r2 & ~0xFFu) | 0x21u;
    typedef uint32_t (*orig_probe_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    uint32_t rc = ((orig_probe_fn)(uintptr_t)(SD_SLOT1_ORIG_TGT | 1u))(r0, r1, r2, r3);
    if (r1 == 0x06u && r0 >= 0x06000000u && r0 < 0x20000000u) {
        if (rc == 0u && mod_read_u32(r0 + 0x34Cu) == 0u) {
            uint32_t cached = mod_read_u32(SD_SLOT1_CACHE_VA);
            if ((cached & 0xFFu) == 0x41u) {
                mod_write_u32(SD_SLOT1_CACHE_VA, (cached & ~0xFFu) | 0x21u);
                g_sd_cache_fixed = 1u;
            }
        } else if (rc != 0u && mod_read_u32(r0 + 0x408u) == 4u) {
            mod_write_u32(r0 + 0x408u, 3u);
        }
    }
    return rc;
}

/* ---- 3. Safe Format Hook ---- */
static uint32_t safefmt_format_hook(void *fmt_ctx, uint32_t a1) {
    if (g_safefmt_en) {
        g_safefmt_blocks++;
        if (g_sys_api) {
            g_sys_api->report_status(S5_PID_SYSTEM, S5_PSTAT_ACTIVE, 0u,
                                     g_sd_pb_skips + g_safefmt_blocks, g_sd_pb_skips, g_safefmt_blocks, g_sfx_loaded_cnt);
        }
        return 0u;
    }
    return ((uint32_t (*)(void *, uint32_t))(uintptr_t)(SAFEFMT_ORIG_TGT | 1u))(fmt_ctx, a1);
}

/* ---- 4. 27-Language Unlock Hook ---- */
static uint32_t lang_set_hook(uint32_t lang_id) {
    if (g_lang_en && (lang_id == 19u || lang_id == 23u)) lang_id = 1u; /* 1=EN (0 was JP!) */
    return ((uint32_t (*)(uint32_t))(uintptr_t)(LANG_PB1_BL1_TGT | 1u))(lang_id);
}

/* ---- 6. DMA-Safe 48 kHz Custom WAV SFX (ZERO 0x0F000000 writes!) ---- */
static uint32_t sfx_mul_div_u32(uint32_t a, uint32_t b, uint32_t d) {
    if (d == 0u) return 0u;
    uint64_t num = (uint64_t)a * (uint64_t)b;
    uint32_t q = 0u;
    uint64_t rem = 0u;
    for (int i = 63; i >= 0; --i) {
        rem = (rem << 1) | ((num >> i) & 1u);
        if (rem >= d) { rem -= d; if (i < 32) q |= (1u << i); }
    }
    return q;
}

static void sfx_snapshot_stock(void) {
    if (g_sfx_inited) return;
    volatile SfxEntry *tbl = (volatile SfxEntry *)(uintptr_t)SFX_SOUND_TABLE_VA;
    for (uint32_t i = 0u; i < SFX_MAX_SLOTS; ++i) {
        g_sfx_orig[i].id           = tbl[i].id;
        g_sfx_orig[i].addr         = tbl[i].addr;
        g_sfx_orig[i].addr2        = tbl[i].addr2;
        g_sfx_orig[i].bank_b_addr  = tbl[i].bank_b_addr;
        g_sfx_orig[i].bank_b_addr2 = tbl[i].bank_b_addr2;
        g_sfx_orig[i].size         = tbl[i].size;
        g_sfx_orig[i].cfg_ptr      = tbl[i].cfg_ptr;
        g_sfx_orig[i].flags        = tbl[i].flags;
        g_sfx_heap_ptrs[i]         = 0;
    }
    volatile uint8_t *sil = g_sfx_silence;
    for (uint32_t i = 0u; i < sizeof(g_sfx_silence); ++i) sil[i] = 0u;
    g_sfx_inited = 1u;
}

static void sfx_restore_stock(const S5CoreApi *api) {
    if (!g_sfx_inited) return;
    volatile SfxEntry *tbl = (volatile SfxEntry *)(uintptr_t)SFX_SOUND_TABLE_VA;
    for (uint32_t i = 0u; i < SFX_MAX_SLOTS; ++i) {
        tbl[i].addr         = g_sfx_orig[i].addr;
        tbl[i].addr2        = g_sfx_orig[i].addr2;
        tbl[i].bank_b_addr  = g_sfx_orig[i].bank_b_addr;
        tbl[i].bank_b_addr2 = g_sfx_orig[i].bank_b_addr2;
        tbl[i].size         = g_sfx_orig[i].size;
    }
    api->dcache_clean_inv(SFX_SOUND_TABLE_VA, SFX_MAX_SLOTS * sizeof(SfxEntry));
    for (uint32_t i = 0u; i < SFX_MAX_SLOTS; ++i) {
        if (g_sfx_heap_ptrs[i] && api->heap_free) {
            api->heap_free(g_sfx_heap_ptrs[i]);
        }
        g_sfx_heap_ptrs[i] = 0;
    }
    g_sfx_loaded_cnt = 0u;
}

/* Parse RIFF/WAVE chunks cleanly (handles LIST/JUNK/fact before 'data'!) & resample via heap_alloc */
static void sfx_load_slot_wav(const S5CoreApi *api, uint32_t slot) {
    if (!api || !api->heap_alloc || slot >= SFX_MAX_SLOTS) return;
    char path[28] = "A:\\SFX\\00.WAV";
    path[7] = (char)('0' + (slot / 10u));
    path[8] = (char)('0' + (slot % 10u));
    uint32_t got = 0u;
    if (!api->fs_read_file(path, g_wav_tmp, sizeof(g_wav_tmp), &got) || got < 44u) {
        char alt[28] = "A:\\SOUNDS\\00.wav";
        alt[10] = path[7]; alt[11] = path[8];
        if (!api->fs_read_file(alt, g_wav_tmp, sizeof(g_wav_tmp), &got) || got < 44u)
            return;
    }
    if (g_wav_tmp[0] != 'R' || g_wav_tmp[1] != 'I' || g_wav_tmp[8] != 'W' || g_wav_tmp[9] != 'A')
        return;

    uint16_t audio_fmt = 0u, channels = 0u, bits = 0u;
    uint32_t srate = 0u, data_off = 0u, data_len = 0u;
    uint32_t pos = 12u;
    while (pos + 8u <= got) {
        uint32_t cid = sys_rd_u32le(g_wav_tmp + pos);
        uint32_t csz = sys_rd_u32le(g_wav_tmp + pos + 4u);
        uint32_t body = pos + 8u;
        if (csz > got - body) break;
        if (cid == 0x20746D66u && csz >= 16u) { /* "fmt " */
            audio_fmt = sys_rd_u16le(g_wav_tmp + body);
            channels  = sys_rd_u16le(g_wav_tmp + body + 2u);
            srate     = sys_rd_u32le(g_wav_tmp + body + 4u);
            bits      = sys_rd_u16le(g_wav_tmp + body + 14u);
        } else if (cid == 0x61746164u) { /* "data" */
            data_off = body;
            data_len = csz;
            break;
        }
        pos = body + ((csz + 1u) & ~1u);
    }
    if (audio_fmt != 1u || (channels != 1u && channels != 2u) || bits != 16u ||
        srate < 8000u || srate > 96000u || data_off == 0u || data_len < 16u)
        return;

    uint32_t in_frames = data_len / (channels * 2u);
    if (in_frames < 8u) return;
    uint32_t step_fp = sfx_mul_div_u32(srate, 65536u, SFX_NATIVE_RATE);
    if (step_fp == 0u) step_fp = 65536u;
    uint32_t out_frames = sfx_mul_div_u32(in_frames, SFX_NATIVE_RATE, srate);
    if (out_frames > 48000u) out_frames = 48000u;

    uint32_t pcm_bytes = out_frames * 2u;
    uint32_t hw_bytes  = (pcm_bytes + SFX_DMA_TAIL_BYTES + 127u) & ~127u;
    uint8_t *buf = (uint8_t *)api->heap_alloc(hw_bytes, 128u);
    if (!buf) return;

    int16_t *dst = (int16_t *)(void *)buf;
    const uint8_t *src = g_wav_tmp + data_off;
    uint32_t pos_fp = 0u;
    for (uint32_t i = 0u; i < out_frames; ++i) {
        uint32_t idx = pos_fp >> 16;
        uint32_t frac = pos_fp & 0xFFFFu;
        if (idx >= in_frames - 1u) idx = in_frames - 2u;
        uint32_t o0 = idx * channels * 2u;
        uint32_t o1 = (idx + 1u) * channels * 2u;
        int32_t s0 = (channels == 2u)
                         ? (((int32_t)(int16_t)sys_rd_u16le(src + o0) + (int32_t)(int16_t)sys_rd_u16le(src + o0 + 2u)) >> 1)
                         : (int32_t)(int16_t)sys_rd_u16le(src + o0);
        int32_t s1 = (channels == 2u)
                         ? (((int32_t)(int16_t)sys_rd_u16le(src + o1) + (int32_t)(int16_t)sys_rd_u16le(src + o1 + 2u)) >> 1)
                         : (int32_t)(int16_t)sys_rd_u16le(src + o1);
        dst[i] = (int16_t)(s0 + (((s1 - s0) * (int32_t)frac) >> 16));
        pos_fp += step_fp;
    }
    for (uint32_t i = pcm_bytes; i < hw_bytes; ++i) buf[i] = 0u;
    api->dcache_clean_inv((uint32_t)(uintptr_t)buf, hw_bytes);

    /* Bank A primary/secondary override (keep Bank B safe) */
    volatile SfxEntry *tbl = (volatile SfxEntry *)(uintptr_t)SFX_SOUND_TABLE_VA;
    uint32_t bva = (uint32_t)(uintptr_t)buf;
    tbl[slot].addr  = bva;
    tbl[slot].addr2 = bva;
    tbl[slot].size  = (pcm_bytes + 127u) & ~127u;
    api->dcache_clean_inv(SFX_SOUND_TABLE_VA + slot * sizeof(SfxEntry), sizeof(SfxEntry));
    g_sfx_heap_ptrs[slot] = buf;
    g_sfx_loaded_cnt++;
}

/* ---- 7. Dynamic PB5 Helper for USB-C LUMIX Flow Monitor ---- */
static void psys_try_patch_flow_pb5(const S5CoreApi *api) {
    if (!g_flow_en || g_flow_patched || !api) return;
    uint16_t pid1 = mod_read_u16(FLOW_PB5_PID1_VA);
    uint16_t pid2 = mod_read_u16(FLOW_PB5_PID2_VA);
    int did = 0;
    if (pid1 == 0x2372u || pid1 == 0x2373u || pid1 == 0x2374u) {
        api->hook_patch_u16(MOD_ID_P_SYS_FLOW, FLOW_PB5_PID1_VA, 0x2384u);
        did = 1;
    }
    if (pid2 == 0x2372u || pid2 == 0x2373u || pid2 == 0x2374u) {
        api->hook_patch_u16(MOD_ID_P_SYS_FLOW, FLOW_PB5_PID2_VA, 0x2384u);
        did = 1;
    }
    if (did) g_flow_patched = 1u;
}

/* ---- 9. Safe Whitelist SD Card Cleanup (cleansd) ---- */
static int cleansd_path_allowed(const char *p, uint8_t inc_priv) {
    if (!p || p[0] != 'A' || p[1] != ':' || p[2] != '\\') return 0;
    if (p[3] == 'D' && p[4] == 'C' && p[5] == 'I' && p[6] == 'M' && p[7] == '\\') return 1;
    if (inc_priv && p[3] == 'P' && p[4] == 'R' && p[5] == 'I' && p[6] == 'V' &&
        p[7] == 'A' && p[8] == 'T' && p[9] == 'E' && p[10] == '\\') return 1;
    return 0;
}

typedef struct {
    char     dir[24];
    uint8_t  inc_priv;
    uint8_t  skip_rdonly;
} CleanScanCtx;

static char     g_clean_subdirs[8][24];
static uint32_t g_clean_sub_cnt = 0u;

static int cleansd_collect_subdir_cb(const void *raw_ent, void *ctx_v) {
    (void)ctx_v;
    if (!raw_ent || g_clean_sub_cnt >= 8u) return 0;
    const S5DirEntry *ent = (const S5DirEntry *)raw_ent;
    if (!(ent->attr & 0x10u)) return 1;
    const char *nm = ent->name;
    if (!nm[0] || nm[0] == '.') return 1;
    uint32_t p = 0u;
    const char *pfx = "A:\\DCIM\\";
    for (uint32_t k = 0u; pfx[k]; ++k) g_clean_subdirs[g_clean_sub_cnt][p++] = pfx[k];
    for (uint32_t k = 0u; nm[k] && p < 23u; ++k) g_clean_subdirs[g_clean_sub_cnt][p++] = nm[k];
    g_clean_subdirs[g_clean_sub_cnt][p] = '\0';
    g_clean_sub_cnt++;
    return 1;
}

static int cleansd_dir_cb(const void *raw_ent, void *ctx_v) {
    /* Shared S5DirEntry layout produced by pmgr_dir_fw_cb */
    if (!raw_ent || !ctx_v || g_clean_q_cnt >= CLEANSD_QUEUE_CAP) return 0;
    const S5DirEntry *ent = (const S5DirEntry *)raw_ent;
    const CleanScanCtx *ctx = (const CleanScanCtx *)ctx_v;
    uint32_t attr = ent->attr;
    if (attr & 0x10u) return 1; /* skip subdirectories at this level */
    if (ctx->skip_rdonly && (attr & 0x01u)) {
        g_clean_skipped++;
        return 1;
    }
    const char *nm = ent->name;
    if (!nm[0] || nm[0] == '.') return 1;
    char full[48];
    uint32_t p = 0u;
    for (uint32_t i = 0u; ctx->dir[i] && p < 46u; ++i) full[p++] = ctx->dir[i];
    if (p > 0u && full[p - 1u] != '\\' && p < 46u) full[p++] = '\\';
    for (uint32_t i = 0u; nm[i] && p < 47u; ++i) full[p++] = nm[i];
    full[p] = '\0';
    if (!cleansd_path_allowed(full, ctx->inc_priv)) return 1;
    for (uint32_t i = 0u; i <= p; ++i) g_clean_queue[g_clean_q_cnt][i] = full[i];
    g_clean_q_cnt++;
    return 1;
}

static void cleansd_pump_batch(const S5CoreApi *api) {
    if (!g_clean_active || !api || !api->fs_unlink) return;
    uint32_t done = 0u;
    while (g_clean_q_pos < g_clean_q_cnt && done < 8u) {
        if (api->fs_unlink(g_clean_queue[g_clean_q_pos]) == 0) g_clean_deleted++;
        else g_clean_skipped++;
        g_clean_q_pos++;
        done++;
    }
    if (g_clean_q_pos >= g_clean_q_cnt) {
        g_clean_active = 0u;
        S5V12ExtState *ext = (S5V12ExtState *)api->ext_state;
        if (ext && ext->magic == S5_V12_EXT_MAGIC) ext->cleansd_deleted = g_clean_deleted;
    }
}

static int psys_try_hook_mbg3(const S5CoreApi *api) {
    if (g_mbg_hooked || !api) return g_mbg_hooked;
    static const struct { uint32_t va, orig, tgt; } k_mbg_sites[6] = {
        { MBG_CALL_ROW,       MBG_ORIG_ROW,       MBG_CAVE_ROW     & 0x7FFFFFFFu },
        { MBG_CALL_EMPTY_ROW, MBG_ORIG_EMPTY_ROW, MBG_CAVE_ROW     & 0x7FFFFFFFu },
        { MBG_CALL_CLEAR,     MBG_ORIG_CLEAR,     MBG_CAVE_CLEAR   & 0x7FFFFFFFu },
        { MBG_CALL_SB_BG,     MBG_ORIG_SB_BG,     MBG_CAVE_SIDEBAR & 0x7FFFFFFFu },
        { MBG_CALL_SB_TAB,    MBG_ORIG_SB_TAB,    MBG_CAVE_SIDEBAR & 0x7FFFFFFFu },
        { MBG_CALL_PAGE,      MBG_ORIG_PAGE,      MBG_CAVE_PAGE    & 0x7FFFFFFFu },
    };
    /* Require all 6 stock BLs present in 05_postboot1 before patching atomically */
    for (uint32_t i = 0u; i < 6u; ++i) {
        if (mod_read_u32(k_mbg_sites[i].va) != k_mbg_sites[i].orig) return 0;
    }
    for (uint32_t i = 0u; i < 6u; ++i) {
        if (!api->hook_patch_bl(MOD_ID_P_SYS_MBG, k_mbg_sites[i].va, k_mbg_sites[i].tgt)) {
            api->hook_rollback_module(MOD_ID_P_SYS_MBG);
            return 0;
        }
    }
    g_mbg_hooked = 1u;
    return 1;
}

static uint8_t  g_sfx_scanned  = 0u;

static void psys_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_SYS_FLOW);
    api->hook_rollback_module(MOD_ID_P_SYS_MBG);
    api->hook_rollback_module(MOD_ID_P_SYS_LANG);
    api->hook_rollback_module(MOD_ID_P_SYS_SAFEFMT);
    api->hook_rollback_module(MOD_ID_P_SYS_SD_PWR);
    api->hook_rollback_module(MOD_ID_P_SYS_SD_PB);
    sfx_restore_stock(api);
    if (g_mbg_cfg_saved) {
        *(volatile uint32_t *)(uintptr_t)MBG_CONFIG_VA = g_mbg_saved_cfg;
        g_mbg_cfg_saved = 0u;
    }
    if (g_mbg_caves_saved) {
        mod_write_bytes_dual(MBG_CAVE_ROW,     g_mbg_orig_row,     sizeof(g_mbg_orig_row));
        mod_write_bytes_dual(MBG_CAVE_CLEAR,   g_mbg_orig_clear,   sizeof(g_mbg_orig_clear));
        mod_write_bytes_dual(MBG_CAVE_SIDEBAR, g_mbg_orig_sidebar, sizeof(g_mbg_orig_sidebar));
        mod_write_bytes_dual(MBG_CAVE_PAGE,    g_mbg_orig_page,    sizeof(g_mbg_orig_page));
        g_mbg_caves_saved = 0u;
    }
    g_sd_pb_fix_en = 0u;
    g_sd_max_ma    = 0u;
    g_safefmt_en   = 0u;
    g_lang_en      = 0u;
    g_mbg_loaded   = 0u;
    g_mbg_hooked   = 0u;
    g_sfx_scanned  = 0u;
    g_flow_en      = 0u;
    g_flow_patched = 0u;
    g_gps_en       = 0u;
    g_clean_active = 0u;
}

static int psys_apply(const S5CoreApi *api, const CcState *st) {
    g_sys_api = api;
    int keep_mbg = (st->menu_bg_en && g_mbg_loaded);
    int keep_sfx = (st->custom_sfx_en && !st->beep_muted && g_sfx_scanned);
    api->hook_rollback_module(MOD_ID_P_SYS_FLOW);
    api->hook_rollback_module(MOD_ID_P_SYS_LANG);
    api->hook_rollback_module(MOD_ID_P_SYS_SAFEFMT);
    api->hook_rollback_module(MOD_ID_P_SYS_SD_PWR);
    api->hook_rollback_module(MOD_ID_P_SYS_SD_PB);
    if (!keep_mbg) {
        api->hook_rollback_module(MOD_ID_P_SYS_MBG);
        if (g_mbg_cfg_saved) {
            *(volatile uint32_t *)(uintptr_t)MBG_CONFIG_VA = g_mbg_saved_cfg;
            g_mbg_cfg_saved = 0u;
        }
        if (g_mbg_caves_saved) {
            mod_write_bytes_dual(MBG_CAVE_ROW,     g_mbg_orig_row,     sizeof(g_mbg_orig_row));
            mod_write_bytes_dual(MBG_CAVE_CLEAR,   g_mbg_orig_clear,   sizeof(g_mbg_orig_clear));
            mod_write_bytes_dual(MBG_CAVE_SIDEBAR, g_mbg_orig_sidebar, sizeof(g_mbg_orig_sidebar));
            mod_write_bytes_dual(MBG_CAVE_PAGE,    g_mbg_orig_page,    sizeof(g_mbg_orig_page));
            g_mbg_caves_saved = 0u;
        }
        g_mbg_loaded = 0u;
        g_mbg_hooked = 0u;
    }
    if (!keep_sfx) {
        sfx_restore_stock(api);
        g_sfx_scanned = 0u;
    }
    g_sd_pb_fix_en = 0u; g_sd_max_ma = 0u; g_safefmt_en = 0u;
    g_lang_en = 0u; g_flow_en = 0u; g_flow_patched = 0u; g_gps_en = 0u;
    sfx_snapshot_stock();

    uint32_t active_mask = 0u;

    /* 1. PR #103 Playback 3.77x Speedup */
    if (st->sd_playback_fix) {
        g_sd_pb_fix_en = 1u;
        uint32_t stk = mod_thumb_branch_u32(SD_PB_REMOUNT_BL_VA, SD_PB_REMOUNT_TGT, 1);
        if (mod_read_u32(SD_PB_REMOUNT_BL_VA) == stk) {
            api->hook_patch_bl(MOD_ID_P_SYS_SD_PB, SD_PB_REMOUNT_BL_VA, (uint32_t)(uintptr_t)&sd_playback_remount_hook);
            active_mask |= (1u << 0);
        }
    }

    /* 2. SD Power 400/600/800mA + Slot 1 Fast Probe */
    g_sd_max_ma = (st->sd_power_mode == 1u) ? 400u : (st->sd_power_mode == 2u) ? 600u : (st->sd_power_mode >= 3u) ? 800u : 0u;
    if (g_sd_max_ma > 0u) {
        uint32_t stk_p = mod_thumb_branch_u32(SD_POWER_BL_VA, SD_POWER_ORIG_TGT, 1);
        if (mod_read_u32(SD_POWER_BL_VA) == stk_p) {
            api->hook_patch_bl(MOD_ID_P_SYS_SD_PWR, SD_POWER_BL_VA, (uint32_t)(uintptr_t)&sd_power_hook);
            sd_hot_upgrade_mounted(g_sd_max_ma);
            active_mask |= (1u << 1);
        }
    }
    if (st->sd_slot1_fast) {
        uint32_t stk_s = mod_thumb_branch_u32(SD_SLOT1_BL_VA, SD_SLOT1_ORIG_TGT, 1);
        if (mod_read_u32(SD_SLOT1_BL_VA) == stk_s) {
            api->hook_patch_bl(MOD_ID_P_SYS_SD_PWR, SD_SLOT1_BL_VA, (uint32_t)(uintptr_t)&sd_probe_hook);
            active_mask |= (1u << 2);
        }
    }

    /* 3. Safe Format */
    if (st->sd_safefmt_en) {
        g_safefmt_en = 1u;
        uint32_t stk = mod_thumb_branch_u32(SAFEFMT_BL_VA, SAFEFMT_ORIG_TGT, 1);
        if (mod_read_u32(SAFEFMT_BL_VA) == stk) {
            api->hook_patch_bl(MOD_ID_P_SYS_SAFEFMT, SAFEFMT_BL_VA, (uint32_t)(uintptr_t)&safefmt_format_hook);
            active_mask |= (1u << 3);
        }
    }

    /* 4. 27-Language Unlock */
    if (st->lang_unlock) {
        g_lang_en = 1u;
        uint32_t stk = mod_thumb_branch_u32(LANG_PB1_BL1_VA, LANG_PB1_BL1_TGT, 1);
        if (mod_read_u32(LANG_PB1_BL1_VA) == stk) {
            api->hook_patch_bl(MOD_ID_P_SYS_LANG, LANG_PB1_BL1_VA, (uint32_t)(uintptr_t)&lang_set_hook);
        }
        active_mask |= (1u << 4);
    }

    /* 5. MBG3 Custom Wallpaper + snapshot/rollback (cached across applies; avoids repeated SD reads!) */
    if (st->menu_bg_en) {
        if (!g_mbg_loaded) {
            uint32_t got = 0u;
            if (api->fs_read_file("A:\\MENU_BG.BIN", (uint8_t *)(uintptr_t)MBG_ASSET_BASE, MBG_MAX_FILE_BYTES, &got) && got >= 64u) {
                if (!g_mbg_caves_saved) {
                    for (uint32_t i = 0u; i < sizeof(g_mbg_orig_row); ++i)
                        g_mbg_orig_row[i] = *(const volatile uint8_t *)(uintptr_t)((MBG_CAVE_ROW & 0x7FFFFFFFu) + i);
                    for (uint32_t i = 0u; i < sizeof(g_mbg_orig_clear); ++i)
                        g_mbg_orig_clear[i] = *(const volatile uint8_t *)(uintptr_t)((MBG_CAVE_CLEAR & 0x7FFFFFFFu) + i);
                    for (uint32_t i = 0u; i < sizeof(g_mbg_orig_sidebar); ++i)
                        g_mbg_orig_sidebar[i] = *(const volatile uint8_t *)(uintptr_t)((MBG_CAVE_SIDEBAR & 0x7FFFFFFFu) + i);
                    for (uint32_t i = 0u; i < sizeof(g_mbg_orig_page); ++i)
                        g_mbg_orig_page[i] = *(const volatile uint8_t *)(uintptr_t)((MBG_CAVE_PAGE & 0x7FFFFFFFu) + i);
                    g_mbg_caves_saved = 1u;
                }
                if (!g_mbg_cfg_saved) {
                    g_mbg_saved_cfg = *(const volatile uint32_t *)(uintptr_t)MBG_CONFIG_VA;
                    g_mbg_cfg_saved = 1u;
                }
                mod_write_bytes_dual(MBG_CAVE_ROW,     PAY_MBG3_ROW,     sizeof(PAY_MBG3_ROW));
                mod_write_bytes_dual(MBG_CAVE_CLEAR,   PAY_MBG3_CLEAR,   sizeof(PAY_MBG3_CLEAR));
                mod_write_bytes_dual(MBG_CAVE_SIDEBAR, PAY_MBG3_SIDEBAR, sizeof(PAY_MBG3_SIDEBAR));
                mod_write_bytes_dual(MBG_CAVE_PAGE,    PAY_MBG3_PAGE,    sizeof(PAY_MBG3_PAGE));
                g_mbg_loaded = 1u;
            }
        }
        if (g_mbg_loaded && psys_try_hook_mbg3(api)) active_mask |= (1u << 5);
    }

    /* 6. DMA-Safe Custom WAV SFX + Bank A/B Silence Pool Beep Mute (cached; avoids 56x SD scan per apply!) */
    if (st->custom_sfx_en) {
        if (!g_sfx_scanned) {
            for (uint32_t i = 0u; i < SFX_MAX_SLOTS; ++i)
                sfx_load_slot_wav(api, i);
            g_sfx_scanned = 1u;
        }
        active_mask |= (1u << 6);
    }
    if (st->beep_muted) {
        uint32_t sil_va = (uint32_t)(uintptr_t)g_sfx_silence;
        api->dcache_clean_inv(sil_va, sizeof(g_sfx_silence));
        volatile SfxEntry *tbl = (volatile SfxEntry *)(uintptr_t)SFX_SOUND_TABLE_VA;
        for (uint32_t s = 1u; s <= 3u; ++s) {
            tbl[s].addr         = sil_va;
            tbl[s].addr2        = sil_va;
            tbl[s].bank_b_addr  = sil_va;
            tbl[s].bank_b_addr2 = sil_va;
            /* Prevent DMA over-read into adjacent g_wav_tmp when stock/custom size > 4096 B! */
            if (tbl[s].size > sizeof(g_sfx_silence)) tbl[s].size = sizeof(g_sfx_silence);
        }
        api->dcache_clean_inv(SFX_SOUND_TABLE_VA, 4u * sizeof(SfxEntry));
        active_mask |= (1u << 7);
    }

    /* 7. USB-C Phone Monitor (dynamic PB5 heal) */
    if (st->usb_flow_monitor) {
        g_flow_en = 1u;
        psys_try_patch_flow_pb5(api);
        active_mask |= (1u << 8);
    }

    /* 8. GPS Injection */
    if (st->gps_inject_en) {
        g_gps_en = 1u;
        uint8_t gps16[16];
        uint32_t got = 0u;
        if (api->fs_read_file("A:\\S5_GPS.BIN", gps16, 16u, &got) && got == 16u &&
            mod_read_u16(GPS_APPLY_16B_FN) == 0xB510u) {
            ((void (*)(const uint8_t *))(uintptr_t)(GPS_APPLY_16B_FN | 1u))(gps16);
            g_gps_writes++;
        }
        active_mask |= (1u << 9);
    }

    api->report_status(S5_PID_SYSTEM, active_mask ? S5_PSTAT_ACTIVE : S5_PSTAT_IDLE_OFF, 0u,
                       g_sd_pb_skips + g_safefmt_blocks + g_gps_writes + g_clean_deleted,
                       active_mask, g_sd_pb_skips, g_sfx_loaded_cnt);
    return 1;
}

static void psys_tick(const S5CoreApi *api, const CcState *st) {
    if (g_mbg_loaded) {
        if (!g_mbg_hooked) (void)psys_try_hook_mbg3(api);
        uint16_t scr = *(const volatile uint16_t *)(uintptr_t)MBG_DISP_SCREEN_VA;
        volatile uint32_t *mbg_en = (volatile uint32_t *)(uintptr_t)MBG_CONFIG_VA;
        *mbg_en = (scr == 0x1001u) ? 0u : 1u;
    }
    if (g_flow_en && !g_flow_patched) {
        psys_try_patch_flow_pb5(api);
    }
    if (g_clean_active) {
        cleansd_pump_batch(api);
    }
    (void)st;
}

__attribute__((section(".text.entry")))
int s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) {
    if (!api || api->abi_version != S5_MOD_ABI_VERSION) return 0;
    switch (cmd) {
        case S5_PCMD_INIT:
            g_sys_api = api;
            api->report_status(S5_PID_SYSTEM, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return arg ? psys_apply(api, (const CcState *)arg) : 0;
        case S5_PCMD_UNLOAD:
            psys_rollback_all(api);
            api->report_status(S5_PID_SYSTEM, S5_PSTAT_IDLE_OFF, 0u, g_sd_pb_skips, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_TICK:
            if (arg) psys_tick(api, (const CcState *)arg);
            return 1;
        case S5_PCMD_CUSTOM: {
            SysCleanSdReq *req = (SysCleanSdReq *)arg;
            if (!req || req->subcmd != SYS_CMD_CLEANSD) return 0;
            g_clean_q_cnt = 0u;
            g_clean_q_pos = 0u;
            g_clean_deleted = 0u;
            g_clean_skipped = 0u;
            if (api->fs_dir_list) {
                g_clean_sub_cnt = 0u;
                (void)api->fs_dir_list("A:\\DCIM", cleansd_collect_subdir_cb, 0);
                if (g_clean_sub_cnt == 0u) {
                    CleanScanCtx c;
                    static const char k_def_dcim[] = "A:\\DCIM\\100_PANA";
                    uint32_t k = 0u;
                    for (; k_def_dcim[k]; ++k) c.dir[k] = k_def_dcim[k];
                    c.dir[k] = '\0';
                    c.inc_priv = req->include_priv;
                    c.skip_rdonly = req->skip_rdonly;
                    (void)api->fs_dir_list(c.dir, cleansd_dir_cb, &c);
                } else {
                    for (uint32_t di = 0u; di < g_clean_sub_cnt; ++di) {
                        CleanScanCtx c;
                        uint32_t k = 0u;
                        for (; g_clean_subdirs[di][k] && k < 23u; ++k) c.dir[k] = g_clean_subdirs[di][k];
                        c.dir[k] = '\0';
                        c.inc_priv = req->include_priv;
                        c.skip_rdonly = req->skip_rdonly;
                        (void)api->fs_dir_list(c.dir, cleansd_dir_cb, &c);
                    }
                }
                if (req->include_priv) {
                    CleanScanCtx cp;
                    static const char k_def_pv[] = "A:\\PRIVATE\\AVCHD";
                    uint32_t k = 0u;
                    for (; k_def_pv[k]; ++k) cp.dir[k] = k_def_pv[k];
                    cp.dir[k] = '\0';
                    cp.inc_priv = 1u;
                    cp.skip_rdonly = req->skip_rdonly;
                    (void)api->fs_dir_list(cp.dir, cleansd_dir_cb, &cp);
                }
            }
            g_clean_active = (g_clean_q_cnt > 0u) ? 1u : 0u;
            cleansd_pump_batch(api);
            req->deleted_out = g_clean_deleted;
            req->skipped_out = g_clean_skipped;
            api->report_status(S5_PID_SYSTEM, S5_PSTAT_ACTIVE, 0u,
                               g_sd_pb_skips + g_safefmt_blocks + g_clean_deleted,
                               g_clean_deleted, g_clean_skipped, g_sfx_loaded_cnt);
            return 1;
        }
        default:
            return 1;
    }
}
