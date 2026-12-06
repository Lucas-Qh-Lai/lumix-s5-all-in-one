#ifndef MOD_SD_FIX_C
#define MOD_SD_FIX_C

#include <stdint.h>
#include "mod_mem.h"
#include "mod_hook.h"

/* SD Card Power-Budget & Blind-Probe Fix (fix/sd-speed-analysis):
 *  - Hook 1 @ 0x064BBE6A (bl 0x064BB53A): lifts conservative 200mA power clamp
 *    when high-speed V90/UHS-II cards negotiate higher current (400/600/800 mA).
 *  - Hook 2 @ 0x063CA3AE (bl 0x063BFE16): fixes blind-probe flags (0x41 -> 0x21)
 *    eliminating UHS-II slow fallback on first mount.
 *  - Optional [Experimental] Hook 3 @ 0x063E5EF4 (bl 0x063E5E1A): keeps UHS-II speed
 *    while Wi-Fi transfer subsystem is initialized (OFF by default).
 *
 * HARD SAFETY REDLINES:
 *  - NEVER modifies 0x063C1982 (banned UHS-II PHY handler inside rtos_boot_early_post_ver).
 *  - NEVER calls or patches SDD_Ioctl (0x063C341E) destructively.
 *  - NEVER injects SDR104 200MHz clock overclock (causes bus CRC hang on S5).
 */

#define SD_200MA_CALLSITE   0x064BBE6Au
#define SD_200MA_TARGET     0x064BB53Au
#define SD_PROBE_CALLSITE   0x063CA3AEu
#define SD_PROBE_TARGET     0x063BFE16u
#define SD_WIFI_CALLSITE    0x063E5EF4u
#define SD_WIFI_TARGET      0x063E5E1Au
#define SD_HANDLES_BASE     0x08AF6018u  /* SddHandleForDriver[2]: Slot1 & Slot2 */
#define SD_SLOT1_CACHE_VA   (0x08AB0774u + 0x2Cu)

static uint16_t g_sd_max_ma = 0u; /* 0=stock(200), 400, 600, 800 */
static uint8_t  g_sd_hot_mask = 0u;
static uint8_t  g_sd_cache_fixed = 0u;
static uint8_t  g_sd_wifi_keep = 0u;

static uint32_t sd_power_hook(uint32_t handle, uint32_t req_code, uint32_t a2, uint32_t a3) {
    /* Try requested / lifted UHS-I current tier (0x30=800mA, 0x20=600mA, 0x10=400mA)
     * cleanly via stock Sdds_SetCardFunction, stepping down on EINVAL (0x16). */
    typedef uint32_t (*orig_pwr_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    orig_pwr_fn p_fn = (orig_pwr_fn)(uintptr_t)(SD_200MA_TARGET | 1u);
    uint32_t max_code = (g_sd_max_ma >= 800u) ? 0x30u : (g_sd_max_ma >= 600u) ? 0x20u : (g_sd_max_ma >= 400u) ? 0x10u : req_code;
    uint32_t try_code = (req_code >= max_code) ? req_code : max_code;
    uint32_t rc = p_fn(handle, try_code, a2, a3);
    if (rc == 0x16u && g_sd_max_ma > 200u) {
        static const uint32_t k_tiers[3] = { 0x30u, 0x20u, 0x10u };
        for (uint32_t i = 0u; i < 3u; ++i) {
            if (k_tiers[i] < try_code && k_tiers[i] <= max_code) {
                rc = p_fn(handle, k_tiers[i], a2, a3);
                if (rc != 0x16u)
                    break;
            }
        }
    }
    return rc;
}

static void sd_hot_upgrade_mounted(uint32_t max_ma) {
    typedef uint32_t (*sdd_ioctl_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    sdd_ioctl_fn p_ioctl = (sdd_ioctl_fn)(uintptr_t)(SD_PROBE_TARGET | 1u);
    uint32_t max_tier = (max_ma >= 800u) ? 3u : (max_ma >= 600u) ? 2u : (max_ma >= 400u) ? 1u : 0u;
    g_sd_hot_mask = 0u;
    if (max_tier == 0u)
        return;

    for (uint32_t slot = 0u; slot < 2u; ++slot) {
        uint32_t h = mod_read_u32(SD_HANDLES_BASE + slot * 4u);
        if (h < 0x06000000u || h >= 0x20000000u || (h & 3u) != 0u)
            continue;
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
    /* Replace blind 0x41 probe flag with clean 0x21 probe flag */
    if ((r2 & 0xFFu) == 0x41u) {
        r2 = (r2 & ~0xFFu) | 0x21u;
    }
    typedef uint32_t (*orig_probe_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    uint32_t rc = ((orig_probe_fn)(uintptr_t)(SD_PROBE_TARGET | 1u))(r0, r1, r2, r3);
    if (r1 == 0x06u && r0 >= 0x06000000u && r0 < 0x20000000u) {
        if (rc == 0u && mod_read_u32(r0 + 0x34Cu) == 0u) {
            uint32_t cached = mod_read_u32(SD_SLOT1_CACHE_VA);
            if ((cached & 0xFFu) == 0x41u) {
                mod_write_u32(SD_SLOT1_CACHE_VA, (cached & ~0xFFu) | 0x21u);
                g_sd_cache_fixed = 1u;
            }
        } else if (rc != 0u && mod_read_u32(r0 + 0x408u) == 4u) {
            /* Fast downgrade SDR50 100MHz retries to SDR25 without 4 power-cycle loops */
            mod_write_u32(r0 + 0x408u, 3u);
        }
    }
    return rc;
}

static uint32_t sd_wifi_keep_hook(uint32_t a0, uint32_t a1) {
    if (a1 == 1u)
        return 0u;
    typedef uint32_t (*orig_wifi_fn)(uint32_t, uint32_t);
    return ((orig_wifi_fn)(uintptr_t)(SD_WIFI_TARGET | 1u))(a0, a1);
}

int mod_sd_fix_set(int speed_mode, int wifi_uhs2_keep) {
    /* speed_mode: 0=off, 1=400mA, 2=600mA, 3=800mA */
    uint32_t stk1 = mod_thumb_branch_u32(SD_200MA_CALLSITE, SD_200MA_TARGET, 1);
    uint32_t stk2 = mod_thumb_branch_u32(SD_PROBE_CALLSITE, SD_PROBE_TARGET, 1);
    uint32_t stk3 = mod_thumb_branch_u32(SD_WIFI_CALLSITE, SD_WIFI_TARGET, 1);
    uint32_t h1 = mod_thumb_branch_u32(SD_200MA_CALLSITE, (uint32_t)(uintptr_t)&sd_power_hook, 1);
    uint32_t h2 = mod_thumb_branch_u32(SD_PROBE_CALLSITE, (uint32_t)(uintptr_t)&sd_probe_hook, 1);
    uint32_t h3 = mod_thumb_branch_u32(SD_WIFI_CALLSITE, (uint32_t)(uintptr_t)&sd_wifi_keep_hook, 1);

    uint32_t c1 = mod_read_u32(SD_200MA_CALLSITE);
    uint32_t c2 = mod_read_u32(SD_PROBE_CALLSITE);
    uint32_t c3 = mod_read_u32(SD_WIFI_CALLSITE);
    if ((c1 != stk1 && c1 != h1) || (c2 != stk2 && c2 != h2) || (c3 != stk3 && c3 != h3))
        return 0;

    mod_hook_rollback_module(MOD_ID_SD_FIX);
    g_sd_max_ma = (speed_mode == 1) ? 400u : (speed_mode == 2) ? 600u : (speed_mode >= 3) ? 800u : 0u;
    g_sd_hot_mask = 0u;
    g_sd_cache_fixed = 0u;
    g_sd_wifi_keep = wifi_uhs2_keep ? 1u : 0u;

    if (speed_mode > 0) {
        if (!mod_hook_patch_bl(MOD_ID_SD_FIX, SD_200MA_CALLSITE, (uint32_t)(uintptr_t)&sd_power_hook))
            return 0;
        if (!mod_hook_patch_bl(MOD_ID_SD_FIX, SD_PROBE_CALLSITE, (uint32_t)(uintptr_t)&sd_probe_hook))
            return 0;
        sd_hot_upgrade_mounted(g_sd_max_ma);
    }
    if (wifi_uhs2_keep) {
        if (!mod_hook_patch_bl(MOD_ID_SD_FIX, SD_WIFI_CALLSITE, (uint32_t)(uintptr_t)&sd_wifi_keep_hook))
            return 0;
    }
    return 1;
}

uint16_t mod_sd_get_current_ma(void) {
    return g_sd_max_ma ? g_sd_max_ma : 200u;
}

uint8_t mod_sd_get_diag_flags(void) {
    return (uint8_t)((g_sd_hot_mask & 0x03u) |
                     (g_sd_cache_fixed ? 0x04u : 0u) |
                     (g_sd_wifi_keep ? 0x08u : 0u));
}

#endif /* MOD_SD_FIX_C */
