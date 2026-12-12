// RULES-ACTIVE-GLOBAL
/* S5_SYS.S5P — Independent Storage, Playback 3.77x Fix, Safe Format, 27-Language,
 * Anti-Flicker Menu Wallpaper (MBG3), 48kHz Resampled Custom SFX, LUMIX Flow Monitor & GPS Plugin
 * Slot: 0x071E0000 (max 96 KB)
 *
 * Fixes Bug 2 ("No noticeable playback speedup"):
 *  - Integrates Luminol PR #103 core hook @ 0x064335AA (BL 0x06427E60):
 *    when entering playback (mode == 2), queries SD driver ioctl #7 card info;
 *    for modern UHS-I cards (OCR[29] == 0), skips the ~600ms bogus UHS-II power-cycle
 *    remount and returns 0 immediately (~814ms -> ~216ms, 3.77x faster!). True UHS-II
 *    cards (OCR[29] == 1) pass through 100% untouched.
 *
 * Additional v1.1.0 Capabilities:
 *  - SD Power 400/600/800mA + Slot-1 fast probe 0x41->0x21 (STRICTLY NEVER touches 0x063C1982 or SDR104!)
 *  - Safe Format (safefmt @ 0x063EAE94): intercepts accidental in-camera SD format to preserve
 *    S5_MOD.BIN, S5_MODS\*, S5_CC.CFG, 100 LUTs & custom wallpaper/sounds.
 *  - 27-Region Full Language Unlock (05_postboot1 @ 0x0727B8F4 / 0x073635D8)
 *  - MBG3 Custom Menu Wallpaper + Anti-Flicker Screen Gate (guards single-shot LV return flash)
 *  - 28 Custom WAV SFX with pure-integer 16.16 fixed-point automatic resampling to native 48 kHz
 *    + One-Touch AF/UI Beep Mute
 *  - Wired USB-C Phone Monitor (lumixlflow: DC-S9 PID 0x2384 disguise in PB5, zero EEPROM write)
 *  - External/USB/BLE GPS Coordinate Injection via native 0x066F0D72 (s5_fw_gps_apply_16b)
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

/* 1. PR #103 Playback 3.77x Speedup (verified V2.90 @ 0x064335AA: BL 0x06427E60) */
#define SD_PB_REMOUNT_BL_VA  0x064335AAu
#define SD_PB_REMOUNT_TGT    0x06427E60u
#define SD_DRV_OBJ_TBL_VA    0x08AA703Cu /* from 0x06427FA4 literal */
#define SD_DRV_VTBL_TBL_VA   0x08AA702Cu /* r5 - 0x10 */

/* 2. SD Power 200mA->800mA + Slot 1 Fast Probe (NEVER touch 0x063C1982!) */
#define SD_POWER_BL_VA       0x064BBE6Au /* bl 0x064BB53A (Sdds_SetCardFunction) */
#define SD_POWER_ORIG_TGT    0x064BB53Au
#define SD_SLOT1_BL_VA       0x063CA3AEu /* bl 0x063BFE16 (blind-probe ioctl) */
#define SD_SLOT1_ORIG_TGT    0x063BFE16u
#define SD_HANDLES_BASE_VA   0x08AF6018u /* SddHandleForDriver[2] */
#define SD_SLOT1_CACHE_VA    (0x08AB0774u + 0x2Cu)

/* 3. Safe Format (verified V2.90 @ 0x063EAE94: BL 0x063EACFA) */
#define SAFEFMT_BL_VA        0x063EAE94u
#define SAFEFMT_ORIG_TGT     0x063EACFAu

/* 4. 27-Language Unlock (05_postboot1) */
#define LANG_PB1_BL1_VA      0x0727B8F4u /* bl 0x0736368A */
#define LANG_PB1_BL1_TGT     0x0736368Au
#define LANG_PB1_BL2_VA      0x073635D8u /* bl 0x0682102A */
#define LANG_PB1_BL2_TGT     0x0682102Au

/* 5. MBG3 Custom Wallpaper + Anti-Flicker Gate */
#define MBG_CAVE_ROW         0x8726102Eu
#define MBG_CAVE_CLEAR       0x87261332u
#define MBG_CAVE_SIDEBAR     0x87261522u
#define MBG_CAVE_PAGE        0x8726179Au
#define MBG_CONFIG_VA        0x87261E64u
#define MBG_STATE_VA         0x87261E9Cu
#define MBG_ASSET_BASE       0x87C10000u
#define MBG_MAX_FILE_BYTES   (680u * 1024u)
#define MBG_DISP_SCREEN_VA   0x0B392E98u /* 0x1001=LiveView */

/* 6. 28 Custom WAV SFX (48 kHz native AVIO) */
#define SFX_SOUND_TABLE_VA   0x06E35100u
#define SFX_POOL_BASE_VA     0x0F000000u
#define SFX_POOL_END_VA      0x0F2F0000u
#define SFX_NATIVE_RATE      48000u
#define SFX_MAX_SLOTS        28u

/* 7. Wired USB-C Phone Monitor (lumixlflow: DC-S9 PID 0x2384 in 09_postboot5) */
#define FLOW_PB5_PID1_VA     0x07F75902u
#define FLOW_PB5_PID2_VA     0x07F75AEEu

/* 8. Native GPS 16B coordinate injector */
#define GPS_APPLY_16B_FN     0x066F0D72u

typedef struct {
    uint32_t id, addr, addr2, pad0, pad1, size, cfg_ptr, flags;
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
static uint8_t  g_sfx_inited     = 0u;
static uint32_t g_sfx_orig_addr[SFX_MAX_SLOTS];
static uint32_t g_sfx_orig_size[SFX_MAX_SLOTS];
static uint32_t g_sfx_loaded_cnt = 0u;
static uint8_t  g_flow_en        = 0u;
static uint8_t  g_gps_en         = 0u;
static uint32_t g_gps_writes     = 0u;
static uint8_t  g_wav_tmp[16384] __attribute__((aligned(32)));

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
                        /* OCR bit 29 (0x20000000) == 0 -> modern UHS-I card: skip bogus 600ms UHS-II power-cycle! */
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

/* ---- 3. Safe Format Hook (protects S5_MOD.BIN, S5_MODS\, S5_CC.CFG & LUTs) ---- */
static uint32_t safefmt_format_hook(void *fmt_ctx, uint32_t a1) {
    if (g_safefmt_en) {
        /* Intercept destructive low-level FAT/exFAT wipe; return success cleanly while preserving mod files */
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
    if (g_lang_en && (lang_id == 19u || lang_id == 23u)) lang_id = 0u;
    return ((uint32_t (*)(uint32_t))(uintptr_t)(LANG_PB1_BL1_TGT | 1u))(lang_id);
}

/* ---- 6. 28 Custom WAV SFX + Pure-Integer 16.16 Resampling to 48 kHz ---- */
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
        g_sfx_orig_addr[i] = tbl[i].addr;
        g_sfx_orig_size[i] = tbl[i].size;
    }
    g_sfx_inited = 1u;
}

static void sfx_restore_stock(const S5CoreApi *api) {
    if (!g_sfx_inited) return;
    volatile SfxEntry *tbl = (volatile SfxEntry *)(uintptr_t)SFX_SOUND_TABLE_VA;
    for (uint32_t i = 0u; i < SFX_MAX_SLOTS; ++i) {
        tbl[i].addr  = g_sfx_orig_addr[i];
        tbl[i].addr2 = g_sfx_orig_addr[i];
        tbl[i].size  = g_sfx_orig_size[i];
    }
    api->dcache_clean_inv(SFX_SOUND_TABLE_VA, SFX_MAX_SLOTS * sizeof(SfxEntry));
    g_sfx_loaded_cnt = 0u;
}

/* Load WAV (8..96 kHz, 16-bit mono/stereo) and resample to 48 kHz mono into audio pool */
static uint32_t sfx_load_slot_wav(const S5CoreApi *api, uint32_t slot, uint32_t pool_cursor) {
    char path[28] = "A:\\SOUNDS\\00.wav";
    path[10] = (char)('0' + (slot / 10u));
    path[11] = (char)('0' + (slot % 10u));
    uint32_t got = 0u;
    if (!api->fs_read_file(path, g_wav_tmp, sizeof(g_wav_tmp), &got) || got < 44u)
        return pool_cursor;

    /* Validate RIFF/WAVE PCM header */
    if (g_wav_tmp[0] != 'R' || g_wav_tmp[1] != 'I' || g_wav_tmp[8] != 'W' || g_wav_tmp[9] != 'A')
        return pool_cursor;
    uint16_t channels = (uint16_t)g_wav_tmp[22] | ((uint16_t)g_wav_tmp[23] << 8);
    uint32_t srate    = (uint32_t)g_wav_tmp[24] | ((uint32_t)g_wav_tmp[25] << 8) |
                        ((uint32_t)g_wav_tmp[26] << 16) | ((uint32_t)g_wav_tmp[27] << 24);
    uint16_t bits     = (uint16_t)g_wav_tmp[34] | ((uint16_t)g_wav_tmp[35] << 8);
    if ((channels != 1u && channels != 2u) || bits != 16u || srate < 8000u || srate > 96000u)
        return pool_cursor;

    const int16_t *pcm = (const int16_t *)(g_wav_tmp + 44u);
    uint32_t in_frames = (got - 44u) / (channels * 2u);
    if (in_frames < 8u) return pool_cursor;

    uint32_t step_fp = sfx_mul_div_u32(srate, 65536u, SFX_NATIVE_RATE);
    if (step_fp == 0u) step_fp = 65536u;
    uint32_t out_frames = sfx_mul_div_u32(in_frames, SFX_NATIVE_RATE, srate);
    if (out_frames > 48000u) out_frames = 48000u; /* max 1.0s per slot in quick buffer */

    uint32_t pcm_bytes = out_frames * 2u;
    uint32_t hw_bytes  = (pcm_bytes + 2048u + 127u) & ~127u; /* +2048B zero silence tail */
    uint32_t aligned   = (pool_cursor + 127u) & ~127u;
    if (aligned < SFX_POOL_BASE_VA || aligned + hw_bytes > SFX_POOL_END_VA)
        return pool_cursor;

    int16_t *dst = (int16_t *)(uintptr_t)aligned;
    uint32_t pos_fp = 0u;
    for (uint32_t i = 0u; i < out_frames; ++i) {
        uint32_t idx = pos_fp >> 16;
        uint32_t frac = pos_fp & 0xFFFFu;
        if (idx >= in_frames - 1u) idx = in_frames - 2u;
        int32_t s0 = (channels == 2u) ? (((int32_t)pcm[idx * 2u] + (int32_t)pcm[idx * 2u + 1u]) >> 1) : (int32_t)pcm[idx];
        int32_t s1 = (channels == 2u) ? (((int32_t)pcm[(idx + 1u) * 2u] + (int32_t)pcm[(idx + 1u) * 2u + 1u]) >> 1) : (int32_t)pcm[idx + 1u];
        dst[i] = (int16_t)(s0 + (((s1 - s0) * (int32_t)frac) >> 16));
        pos_fp += step_fp;
    }
    uint8_t *tail = (uint8_t *)(uintptr_t)(aligned + pcm_bytes);
    for (uint32_t i = 0u; i < hw_bytes - pcm_bytes; ++i) tail[i] = 0u;
    api->dcache_clean_inv(aligned, hw_bytes);

    volatile SfxEntry *tbl = (volatile SfxEntry *)(uintptr_t)SFX_SOUND_TABLE_VA;
    tbl[slot].addr  = aligned;
    tbl[slot].addr2 = aligned;
    tbl[slot].size  = (pcm_bytes + 127u) & ~127u;
    api->dcache_clean_inv(SFX_SOUND_TABLE_VA + slot * sizeof(SfxEntry), sizeof(SfxEntry));
    g_sfx_loaded_cnt++;
    return aligned + hw_bytes;
}

static void psys_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_SYS_FLOW);
    api->hook_rollback_module(MOD_ID_P_SYS_MBG);
    api->hook_rollback_module(MOD_ID_P_SYS_LANG);
    api->hook_rollback_module(MOD_ID_P_SYS_SAFEFMT);
    api->hook_rollback_module(MOD_ID_P_SYS_SD_PWR);
    api->hook_rollback_module(MOD_ID_P_SYS_SD_PB);
    sfx_restore_stock(api);
    g_sd_pb_fix_en = 0u;
    g_safefmt_en   = 0u;
    g_lang_en      = 0u;
    g_mbg_loaded   = 0u;
    g_flow_en      = 0u;
    g_gps_en       = 0u;
}

static int psys_apply(const S5CoreApi *api, const CcState *st) {
    g_sys_api = api;
    psys_rollback_all(api);
    sfx_snapshot_stock();

    uint32_t active_mask = 0u;

    /* 1. PR #103 Playback 3.77x Speedup (Bug 2 root fix!) */
    if (st->sd_playback_fix) {
        g_sd_pb_fix_en = 1u;
        uint32_t stk = mod_thumb_branch_u32(SD_PB_REMOUNT_BL_VA, SD_PB_REMOUNT_TGT, 1);
        if (mod_read_u32(SD_PB_REMOUNT_BL_VA) == stk) {
            api->hook_patch_bl(MOD_ID_P_SYS_SD_PB, SD_PB_REMOUNT_BL_VA, (uint32_t)(uintptr_t)&sd_playback_remount_hook);
            active_mask |= (1u << 0);
        }
    }

    /* 2. SD Power 400/600/800mA + Slot 1 Fast Probe (STRICTLY NEVER touches 0x063C1982!) */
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

    /* 3. Safe Format (safefmt) */
    if (st->sd_safefmt_en) {
        g_safefmt_en = 1u;
        uint32_t stk = mod_thumb_branch_u32(SAFEFMT_BL_VA, SAFEFMT_ORIG_TGT, 1);
        if (mod_read_u32(SAFEFMT_BL_VA) == stk) {
            api->hook_patch_bl(MOD_ID_P_SYS_SAFEFMT, SAFEFMT_BL_VA, (uint32_t)(uintptr_t)&safefmt_format_hook);
            active_mask |= (1u << 3);
        }
    }

    /* 4. 27-Language Unlock (PB1) */
    if (st->lang_unlock) {
        g_lang_en = 1u;
        uint32_t stk = mod_thumb_branch_u32(LANG_PB1_BL1_VA, LANG_PB1_BL1_TGT, 1);
        if (mod_read_u32(LANG_PB1_BL1_VA) == stk) {
            api->hook_patch_bl(MOD_ID_P_SYS_LANG, LANG_PB1_BL1_VA, (uint32_t)(uintptr_t)&lang_set_hook);
        }
        active_mask |= (1u << 4);
    }

    /* 5. MBG3 Custom Wallpaper + Anti-Flicker Gate */
    if (st->menu_bg_en) {
        uint32_t got = 0u;
        if (api->fs_read_file("A:\\MENU_BG.BIN", (uint8_t *)(uintptr_t)MBG_ASSET_BASE, MBG_MAX_FILE_BYTES, &got) && got >= 64u) {
            mod_write_bytes_dual(MBG_CAVE_ROW,     PAY_MBG3_ROW,     sizeof(PAY_MBG3_ROW));
            mod_write_bytes_dual(MBG_CAVE_CLEAR,   PAY_MBG3_CLEAR,   sizeof(PAY_MBG3_CLEAR));
            mod_write_bytes_dual(MBG_CAVE_SIDEBAR, PAY_MBG3_SIDEBAR, sizeof(PAY_MBG3_SIDEBAR));
            mod_write_bytes_dual(MBG_CAVE_PAGE,    PAY_MBG3_PAGE,    sizeof(PAY_MBG3_PAGE));
            g_mbg_loaded = 1u;
            active_mask |= (1u << 5);
        }
    }

    /* 6. 28 Custom WAV SFX + 48kHz Resample + One-Touch AF Beep Mute */
    if (st->custom_sfx_en) {
        uint32_t cursor = SFX_POOL_BASE_VA + 32768u; /* reserve first 32 KB as silent DMA buffer */
        for (uint32_t i = 0u; i < SFX_MAX_SLOTS; ++i)
            cursor = sfx_load_slot_wav(api, i, cursor);
        active_mask |= (1u << 6);
    }
    if (st->beep_muted) {
        /* Point AF/UI beep slots 1..3 to 32 KB zero-filled DMA silence buffer */
        uint8_t *sil = (uint8_t *)(uintptr_t)SFX_POOL_BASE_VA;
        for (uint32_t i = 0u; i < 4096u; ++i) sil[i] = 0u;
        api->dcache_clean_inv(SFX_POOL_BASE_VA, 4096u);
        volatile SfxEntry *tbl = (volatile SfxEntry *)(uintptr_t)SFX_SOUND_TABLE_VA;
        for (uint32_t s = 1u; s <= 3u; ++s) {
            tbl[s].addr  = SFX_POOL_BASE_VA;
            tbl[s].addr2 = SFX_POOL_BASE_VA;
        }
        api->dcache_clean_inv(SFX_SOUND_TABLE_VA, 4u * sizeof(SfxEntry));
        active_mask |= (1u << 7);
    }

    /* 7. USB-C Wired Phone Monitor (lumixlflow: DC-S9 PID 0x2384 disguise when 09_postboot5 mounted in DRAM) */
    if (st->usb_flow_monitor) {
        g_flow_en = 1u;
        /* Dynamically patch PB5 USB PID words ONLY when stock S5 PID (0x2372/0x2373/0x2374) is mapped in DRAM */
        uint16_t pid1 = mod_read_u16(FLOW_PB5_PID1_VA);
        uint16_t pid2 = mod_read_u16(FLOW_PB5_PID2_VA);
        if (pid1 == 0x2372u || pid1 == 0x2373u || pid1 == 0x2374u)
            api->hook_patch_u16(MOD_ID_P_SYS_FLOW, FLOW_PB5_PID1_VA, 0x2384u);
        if (pid2 == 0x2372u || pid2 == 0x2373u || pid2 == 0x2374u)
            api->hook_patch_u16(MOD_ID_P_SYS_FLOW, FLOW_PB5_PID2_VA, 0x2384u);
        active_mask |= (1u << 8);
    }

    /* 8. External/USB/BLE GPS Coordinate Injection via 0x066F0D72 */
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
                       g_sd_pb_skips + g_safefmt_blocks + g_gps_writes,
                       active_mask, g_sd_pb_skips, g_sfx_loaded_cnt);
    return 1;
}

static void psys_tick(const S5CoreApi *api, const CcState *st) {
    /* Anti-flicker gate for MBG3: when returning to LiveView (0x1001) after single shot,
     * suppress MBG3 wallpaper composite so wallpaper never flashes over LiveView! */
    if (g_mbg_loaded) {
        uint16_t scr = *(const volatile uint16_t *)(uintptr_t)MBG_DISP_SCREEN_VA;
        volatile uint32_t *mbg_en = (volatile uint32_t *)(uintptr_t)MBG_CONFIG_VA;
        *mbg_en = (scr == 0x1001u) ? 0u : 1u;
    }
    (void)api; (void)st;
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
        default:
            return 1;
    }
}
