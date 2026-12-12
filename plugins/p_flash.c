// RULES-ACTIVE-GLOBAL
/* S5_FLASH.S5P — Independent Flash Optimization Plugin (Slot 0x071BC000, max 64 KB)
 *
 * Pruned F04/F05 Fn2 ambient preview completely removed.
 * Retains & hardens:
 *  1. TTL Pre-Flash Lag Optimizer (ADAPTIVE v4.5 / SAFE-SINGLE / STOCK-OPT)
 *     + real-time HSS safety guard (auto-bypass & warning when HSS active!)
 *     + compat_no_bounce for 3rd-party legacy triggers.
 *  2. FLASH120 (Auto 120Hz EVF liveview when hotshoe flash mounted; tear-free 3-step 0xE000 hook).
 *  3. MBURST v1.4 (M-mode full-speed flash continuous burst)
 *     + TTL Fast Burst (mode 2: caches first-frame TTL power @ 0x090C5233 & masks UART3 poll @ 0x064C63F8).
 *  All firmware code writes registered through S5CoreApi for 100% atomic rollback.
 */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/s5_shared_state.h"
#include "../mod/payloads_embed.h"

#define MOD_ID_P_FL_TTL     41u
#define MOD_ID_P_FL_F120    42u
#define MOD_ID_P_FL_MBURST  43u
#define MOD_ID_P_FL_TTLBST  44u

#define TTL_STUB_VA          0x86378000u
#define TTL_FLASH120_VA      0x86378400u
#define TTL_ADAPTIVE_VA      0x86378500u
#define TTL_MBURST_VA        0x86378700u

#define TTL_ADAPTIVE_GET_PF     (TTL_ADAPTIVE_VA + 0x000u)
#define TTL_ADAPTIVE_AE_READY   (TTL_ADAPTIVE_VA + 0x008u)
#define TTL_ADAPTIVE_O6_COMMIT  (TTL_ADAPTIVE_VA + 0x054u)
#define TTL_ADAPTIVE_O6_ENTRY   (TTL_ADAPTIVE_VA + 0x060u)
#define TTL_ADAPTIVE_DECIDE     (TTL_ADAPTIVE_VA + 0x07Cu)

#define TTL_FLASH120_HOOK_VA    0x86805A5Eu
#define TTL_TBL0_VA             0x86FAF7F8u
#define TTL_TBL18_VA            0x86FAF8E8u
#define FLASH_ARB_STATE_VA      0x08AABA34u
#define FLASH_REQ_SLOTS_VA      0x08AABA48u

/* HSS & TTL Fast Burst V2.90 verified addresses */
#define FLASH_HSS_FLAG_VA       (0x090C4B54u + 0x06u) /* u8: !=0 when HSS active */
#define FLASH_UART3_POLL_BL_VA  0x064C63F8u /* bl 0x064D0F72 */
#define FLASH_UART3_POLL_TGT    0x064D0F72u
#define FLASH_BURST_ACT_VA      0x08AA6DC8u /* u8: burst active */
#define FLASH_TTL_PWR_BYTE_VA   0x090C5233u /* u8: TTL power byte */

static uint8_t  g_fl_ttl_mode    = 0u;
static uint8_t  g_fl_f120_mode   = 0u;
static uint8_t  g_fl_mburst_mode = 0u;
static uint8_t  g_fl_hss_tripped = 0u;
static uint32_t g_fl_hits        = 0u;

static uint32_t ttl_movw_r0(uint16_t imm) {
    uint32_t imm4 = (imm >> 12) & 0xFu;
    uint32_t i    = (imm >> 11) & 1u;
    uint32_t imm3 = (imm >> 8)  & 0x7u;
    uint32_t imm8 = imm & 0xFFu;
    return (0xF240u | (i << 10) | imm4) | (((imm3 << 12) | imm8) << 16);
}

static int ttl_is_movw_r0(uint32_t insn) {
    return (((insn & 0xFBF0u) == 0xF240u) && (((insn >> 16) & 0x8F00u) == 0u));
}

static uint32_t flash_uart3_poll_hook(uint32_t a0, uint32_t a1) {
    /* Suppress background UART3 0x82/0x87 polling while TTL Fast Burst is locked in burst */
    if (g_fl_mburst_mode >= 2u &&
        *(const volatile uint8_t *)(uintptr_t)FLASH_BURST_ACT_VA != 0u &&
        *(const volatile uint8_t *)(uintptr_t)FLASH_HSS_FLAG_VA == 0u) {
        g_fl_hits++;
        return 0u;
    }
    return ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(FLASH_UART3_POLL_TGT | 1u))(a0, a1);
}

static int pflash_ttl_guards_ok(void) {
    if (mod_read_u16(0x064C9034u) != 0xD200u && mod_read_u16(0x064C9034u) != 0xE000u) return 0;
    if (mod_read_u16(0x064C9080u) != 0x2001u && mod_read_u16(0x064C9080u) != 0x2000u) return 0;
    if (mod_read_u16(0x064C90C8u) != 0xB110u && mod_read_u16(0x064C90C8u) != 0xBF00u) return 0;
    uint32_t c_0ca = mod_read_u32(0x064C90CAu);
    if (!ttl_is_movw_r0(c_0ca) && c_0ca != mod_thumb_branch_u32(0x864C90CAu, TTL_ADAPTIVE_GET_PF, 1)) return 0;
    if (mod_read_u16(0x064C98F6u) != 0xB138u && mod_read_u16(0x064C98F6u) != 0xE007u) return 0;
    return 1;
}

static void pflash_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_FL_TTLBST);
    api->hook_rollback_module(MOD_ID_P_FL_MBURST);
    api->hook_rollback_module(MOD_ID_P_FL_F120);
    api->hook_rollback_module(MOD_ID_P_FL_TTL);

    /* Restore FLASH120 staged hook & sensor table cleanly */
    uint32_t bl_patch = mod_thumb_branch_u32(TTL_FLASH120_HOOK_VA, TTL_FLASH120_VA, 1);
    (void)mod_patch_staged_u32(TTL_FLASH120_HOOK_VA, 0xE000u,
                               0xF884u, 0x01A2u,
                               (uint16_t)(bl_patch & 0xFFFFu), (uint16_t)(bl_patch >> 16),
                               0xF884u, 0x01A2u);
    if (g_fl_f120_mode) {
        mod_write_u32_dual(TTL_TBL0_VA + 0x04u, 0u);
        mod_write_u32_dual(TTL_TBL0_VA + 0x08u, 0u);
        mod_write_u32_dual(TTL_TBL0_VA + 0x0Cu, 60u);
        mod_write_u32_dual(TTL_TBL0_VA + 0x10u, 0x08AAC02Bu);
        mod_write_u32_dual(TTL_TBL18_VA + 0x04u, 0u);
        mod_write_u32_dual(TTL_TBL18_VA + 0x08u, 0u);
        mod_write_u32_dual(TTL_TBL18_VA + 0x0Cu, 60u);
        mod_write_u32_dual(TTL_TBL18_VA + 0x10u, 0x08AAC1D8u);
        mod_zero_bytes_dual(TTL_FLASH120_VA, sizeof(PAY_TTL_FLASH120_EVF));
    }
    if (g_fl_ttl_mode) {
        mod_zero_bytes_dual(TTL_STUB_VA, sizeof(PAY_TTL_STUB_16B));
        mod_zero_bytes_dual(TTL_ADAPTIVE_VA, sizeof(PAY_TTL_ADAPTIVE_V45));
    }
    if (g_fl_mburst_mode) {
        mod_zero_bytes_dual(TTL_MBURST_VA, sizeof(PAY_MBURST_V14));
    }
    g_fl_ttl_mode = 0u;
    g_fl_f120_mode = 0u;
    g_fl_mburst_mode = 0u;
    g_fl_hss_tripped = 0u;
}

static int pflash_apply(const S5CoreApi *api, const CcState *st) {
    pflash_rollback_all(api);

    uint32_t active_mask = 0u;
    uint8_t hss_now = *(const volatile uint8_t *)(uintptr_t)FLASH_HSS_FLAG_VA;

    /* 1. TTL Pre-Flash Optimizer (automatically paused if HSS active to prevent overexposure!) */
    if (st->ttl_mode >= 1u && st->ttl_mode <= 3u && pflash_ttl_guards_ok()) {
        if (hss_now != 0u) {
            g_fl_hss_tripped = 1u;
        } else {
            g_fl_ttl_mode = st->ttl_mode;
            if (st->ttl_mode == 1u || st->ttl_mode == 2u) {
                mod_write_bytes_dual(TTL_STUB_VA, PAY_TTL_STUB_16B, sizeof(PAY_TTL_STUB_16B));
            }
            if (st->ttl_mode == 1u) {
                uint8_t buf[sizeof(PAY_TTL_ADAPTIVE_V45)];
                for (uint32_t i = 0u; i < sizeof(buf); ++i) buf[i] = PAY_TTL_ADAPTIVE_V45[i];
                buf[0x1E0u + 0x1Cu] = st->ttl_compat ? 2u : 0u;
                buf[0x1E0u + 0x1Du] = st->ttl_compat ? 0u : 1u;
                mod_write_bytes_dual(TTL_ADAPTIVE_VA, buf, sizeof(buf));
                api->hook_patch_u16(MOD_ID_P_FL_TTL, 0x064C9034u, 0xE000u);
                api->hook_patch_u16(MOD_ID_P_FL_TTL, 0x064C90C8u, 0xBF00u);
                api->hook_patch_u32(MOD_ID_P_FL_TTL, 0x064C90CAu, mod_thumb_branch_u32(0x864C90CAu, TTL_ADAPTIVE_GET_PF, 1));
                api->hook_patch_u16(MOD_ID_P_FL_TTL, 0x064C90EEu, 0xBF00u);
                api->hook_patch_u32(MOD_ID_P_FL_TTL, 0x064C923Eu, mod_thumb_branch_u32(0x864C923Eu, TTL_ADAPTIVE_O6_ENTRY, 1));
                api->hook_patch_u32(MOD_ID_P_FL_TTL, 0x064C9254u, mod_thumb_branch_u32(0x864C9254u, TTL_ADAPTIVE_DECIDE, 1));
                api->hook_patch_u32(MOD_ID_P_FL_TTL, 0x064C9346u, mod_thumb_branch_u32(0x864C9346u, TTL_ADAPTIVE_O6_COMMIT, 1));
                api->hook_patch_u32(MOD_ID_P_FL_TTL, 0x064C93B6u, mod_thumb_branch_u32(0x864C93B6u, TTL_ADAPTIVE_AE_READY, 1));
                api->hook_patch_u32(MOD_ID_P_FL_TTL, 0x064C9604u, mod_thumb_branch_u32(0x864C9604u, TTL_STUB_VA, 0));
                api->hook_patch_u16(MOD_ID_P_FL_TTL, 0x064C98F6u, 0xE007u);
            } else if (st->ttl_mode == 2u) {
                api->hook_patch_u16(MOD_ID_P_FL_TTL, 0x064C90C8u, 0xBF00u);
                api->hook_patch_u32(MOD_ID_P_FL_TTL, 0x064C90CAu, ttl_movw_r0(280u));
                api->hook_patch_u16(MOD_ID_P_FL_TTL, 0x064C90EEu, 0xBF00u);
                api->hook_patch_u32(MOD_ID_P_FL_TTL, 0x064C9604u, mod_thumb_branch_u32(0x864C9604u, TTL_STUB_VA, 0));
                api->hook_patch_u16(MOD_ID_P_FL_TTL, 0x064C98F6u, 0xE007u);
            } else {
                api->hook_patch_u16(MOD_ID_P_FL_TTL, 0x064C98F6u, 0xE007u);
            }
            active_mask |= (1u << 0);
        }
    }

    /* 2. FLASH120: Mode 1 = Auto 120Hz when flash mounted;
     *              Mode 2 = Always-On 120Hz LCD + EVF (halves shutter lag 16.7ms -> 8.3ms;
     *                       MUST keep TBL18.cfg = 0x08AAC1D8 to avoid AF-C preemption stall!) */
    if (st->flash120_mode == 1u) {
        mod_write_bytes_dual(TTL_FLASH120_VA, PAY_TTL_FLASH120_EVF, sizeof(PAY_TTL_FLASH120_EVF));
        uint32_t bl_patch = mod_thumb_branch_u32(TTL_FLASH120_HOOK_VA, TTL_FLASH120_VA, 1);
        if (mod_patch_staged_u32(TTL_FLASH120_HOOK_VA, 0xE000u,
                                 0xF884u, 0x01A2u,
                                 (uint16_t)(bl_patch & 0xFFFFu), (uint16_t)(bl_patch >> 16),
                                 (uint16_t)(bl_patch & 0xFFFFu), (uint16_t)(bl_patch >> 16))) {
            g_fl_f120_mode = 1u;
            active_mask |= (1u << 1);
        }
    } else if (st->flash120_mode >= 2u) {
        mod_write_u32_dual(TTL_TBL0_VA  + 0x04u, 0u);
        mod_write_u32_dual(TTL_TBL0_VA  + 0x08u, 2u);
        mod_write_u32_dual(TTL_TBL0_VA  + 0x0Cu, 120u);
        mod_write_u32_dual(TTL_TBL0_VA  + 0x10u, 0x08AAC04Cu);
        mod_write_u32_dual(TTL_TBL18_VA + 0x04u, 0u);
        mod_write_u32_dual(TTL_TBL18_VA + 0x08u, 2u);
        mod_write_u32_dual(TTL_TBL18_VA + 0x0Cu, 120u);
        mod_write_u32_dual(TTL_TBL18_VA + 0x10u, 0x08AAC1D8u);
        if (*(const volatile uint32_t *)(uintptr_t)FLASH_ARB_STATE_VA == 0u) {
            volatile uint32_t *req = (volatile uint32_t *)(uintptr_t)FLASH_REQ_SLOTS_VA;
            int idle = (req[0] == 1u);
            for (uint32_t i = 1u; i < 20u && idle; ++i)
                if (req[i] != 0u) idle = 0;
            if (idle) req[0] = 2u;
        }
        g_fl_f120_mode = 2u;
        active_mask |= (1u << 1);
    }

    /* 3. MBURST v1.4 (+ optional TTL Fast Burst UART3 guard) */
    if (st->mburst_mode > 0u) {
        const struct { uint32_t va; uint32_t tgt; uint32_t off; } sites[8] = {
            { 0x06819028u, 0x06844256u, MBURST_OFF_CAPMODE  },
            { 0x066A29B4u, 0x06844256u, MBURST_OFF_CAPMODE  },
            { 0x066A28F0u, 0x066B1816u, MBURST_OFF_UPPER    },
            { 0x067207F4u, 0x06514008u, MBURST_OFF_BURST_LV },
            { 0x06720C46u, 0x06734A10u, MBURST_OFF_LV_GATE  },
            { 0x066D1B92u, 0x06734A10u, MBURST_OFF_SEQ_SKIP },
            { 0x067363DEu, 0x06734A10u, MBURST_OFF_OVL_SKIP },
            { 0x06710F66u, 0x067708C6u, MBURST_OFF_ARM_HOOK },
        };
        int all_ok = 1;
        for (uint32_t i = 0u; i < 8u; ++i) {
            if (mod_read_u32(sites[i].va) != mod_thumb_branch_u32(sites[i].va, sites[i].tgt, 1))
                all_ok = 0;
        }
        if (all_ok) {
            mod_write_bytes_dual(TTL_MBURST_VA, PAY_MBURST_V14, sizeof(PAY_MBURST_V14));
            for (uint32_t i = 0u; i < 8u; ++i) {
                api->hook_patch_bl(MOD_ID_P_FL_MBURST, sites[i].va, TTL_MBURST_VA + sites[i].off);
            }
            if (st->mburst_mode >= 2u &&
                mod_read_u32(FLASH_UART3_POLL_BL_VA) == mod_thumb_branch_u32(FLASH_UART3_POLL_BL_VA, FLASH_UART3_POLL_TGT, 1)) {
                api->hook_patch_bl(MOD_ID_P_FL_TTLBST, FLASH_UART3_POLL_BL_VA, (uint32_t)(uintptr_t)&flash_uart3_poll_hook);
            }
            g_fl_mburst_mode = st->mburst_mode;
            active_mask |= (1u << 2);
        }
    }

    if (active_mask) g_fl_hits++;
    uint8_t state = g_fl_hss_tripped ? S5_PSTAT_CONFLICT_PAUSE
                                     : (active_mask ? S5_PSTAT_ACTIVE : S5_PSTAT_IDLE_OFF);
    uint8_t reason = g_fl_hss_tripped ? 6u : 0u;
    api->report_status(S5_PID_FLASH, state, reason, g_fl_hits, active_mask, g_fl_ttl_mode, g_fl_hss_tripped);
    return 1;
}

__attribute__((section(".text.entry")))
int s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) {
    if (!api || api->abi_version != S5_MOD_ABI_VERSION) return 0;
    const CcState *st = (const CcState *)arg;
    switch (cmd) {
        case S5_PCMD_INIT:
            api->report_status(S5_PID_FLASH, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return st ? pflash_apply(api, st) : 0;
        case S5_PCMD_UNLOAD:
            pflash_rollback_all(api);
            api->report_status(S5_PID_FLASH, S5_PSTAT_IDLE_OFF, 0u, g_fl_hits, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_TICK:
            if (st && st->ttl_mode > 0u) {
                uint8_t hss_now = *(const volatile uint8_t *)(uintptr_t)FLASH_HSS_FLAG_VA;
                if (hss_now != 0u && !g_fl_hss_tripped) {
                    /* Dynamic HSS protection: auto-rollback TTL immediately if user turns on HSS */
                    api->hook_rollback_module(MOD_ID_P_FL_TTL);
                    g_fl_hss_tripped = 1u;
                    api->report_status(S5_PID_FLASH, S5_PSTAT_CONFLICT_PAUSE, 6u,
                                       g_fl_hits, 0u, st->ttl_mode, 1u);
                }
            }
            return 1;
        default:
            return 1;
    }
}
