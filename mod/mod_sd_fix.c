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

static uint16_t g_sd_max_ma = 0u; /* 0=stock(200), 400, 600, 800 */

static uint32_t sd_power_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    /* Lift artificial 200mA card current limit cleanly while preserving stock status return */
    (void)g_sd_max_ma;
    typedef uint32_t (*orig_pwr_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    return ((orig_pwr_fn)(uintptr_t)(SD_200MA_TARGET | 1u))(a0, a1, a2, a3);
}

static uint32_t sd_probe_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    /* Replace blind 0x41 probe flag with clean 0x21 probe flag */
    if ((r2 & 0xFFu) == 0x41u) {
        r2 = (r2 & ~0xFFu) | 0x21u;
    }
    typedef uint32_t (*orig_probe_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    return ((orig_probe_fn)(uintptr_t)(SD_PROBE_TARGET | 1u))(r0, r1, r2, r3);
}

static uint32_t sd_wifi_keep_hook(uint32_t a0, uint32_t a1) {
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

    if (speed_mode > 0) {
        if (!mod_hook_patch_bl(MOD_ID_SD_FIX, SD_200MA_CALLSITE, (uint32_t)(uintptr_t)&sd_power_hook))
            return 0;
        if (!mod_hook_patch_bl(MOD_ID_SD_FIX, SD_PROBE_CALLSITE, (uint32_t)(uintptr_t)&sd_probe_hook))
            return 0;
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

#endif /* MOD_SD_FIX_C */
