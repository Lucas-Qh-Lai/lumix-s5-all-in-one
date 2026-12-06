#ifndef MOD_TTL_FLASH_C
#define MOD_TTL_FLASH_C

#include <stdint.h>
#include "mod_mem.h"
#include "mod_hook.h"
#include "payloads_embed.h"

/* TTL Flash Shutter-Lag Optimizer & Auto-120fps (FLASH120)
 * Ported from huaimin233/DC-S5-Flash-Delay-Fix (ADAPTIVE v4.5):
 * - Modes: 0=Stock OFF, 1=ADAPTIVE v4.5 (~19-35ms), 2=SAFE-SINGLE (~45-59ms), 3=STOCK-OPT (~80-95ms)
 * - compat_no_bounce: 1 sets bounce_report=0 (for legacy/3rd-party triggers without bounce reporting)
 * - flash120_mode: 0=OFF (60fps), 1=EVF120, 2=DFD120 (3-step 00e0 tear-free hook @ 0x86805A5E)
 * - IMPORTANT SAFETY NOTICE: Disable (set mode=0) when shooting HSS (High-Speed Sync) to avoid overexposure!
 */

#define TTL_STUB_VA         0x86378000u
#define TTL_FLASH120_VA     0x86378400u
#define TTL_ADAPTIVE_VA     0x86378500u

#define TTL_ADAPTIVE_GET_PF     (TTL_ADAPTIVE_VA + 0x000u)
#define TTL_ADAPTIVE_AE_READY   (TTL_ADAPTIVE_VA + 0x008u)
#define TTL_ADAPTIVE_O6_COMMIT  (TTL_ADAPTIVE_VA + 0x054u)
#define TTL_ADAPTIVE_O6_ENTRY   (TTL_ADAPTIVE_VA + 0x060u)
#define TTL_ADAPTIVE_DECIDE     (TTL_ADAPTIVE_VA + 0x07Cu)
#define TTL_ADAPTIVE_STATE      (TTL_ADAPTIVE_VA + 0x1E0u)

#define TTL_FLASH120_HOOK_VA    0x86805A5Eu
#define TTL_DFD_EXIT_GUARD_VA   0x06664348u /* bl 0x066642CC (DFD exit cleanup) */
#define TTL_DFD_EXIT_TARGET     0x066642CCu
#define TTL_TBL0_VA             0x86FAF7F8u
#define TTL_TBL18_VA            0x86FAF8E8u
#define MOD_ID_FLASH_DFD        60u

#define TTL_MODE_OFF         0u
#define TTL_MODE_ADAPTIVE    1u
#define TTL_MODE_SAFE_SINGLE 2u
#define TTL_MODE_STOCK_OPT   3u

#define F120_MODE_OFF        0u
#define F120_MODE_EVF120     1u
#define F120_MODE_DFD120     2u
#define F120_MODE_AF120      3u

static uint8_t g_f120_active_mode = 0u;

static uint32_t flash120_dfd_exit_guard_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    typedef uint32_t (*dfd_exit_fn)(uint32_t, uint32_t, uint32_t, uint32_t);
    uint32_t ret = ((dfd_exit_fn)(uintptr_t)(TTL_DFD_EXIT_TARGET | 1u))(a0, a1, a2, a3);
    /* Re-ensure 60fps stock fallback pointer safety if DFD leaves transient arbiter slot */
    if (g_f120_active_mode != F120_MODE_DFD120 && *(const volatile uint32_t *)(uintptr_t)0x08B44240u > 60u) {
        mod_write_u32_dual(TTL_TBL18_VA + 0x0Cu, 60u);
    }
    return ret;
}

static uint32_t ttl_movw_r0(uint16_t imm) {
    uint32_t imm4 = (imm >> 12) & 0xFu;
    uint32_t i = (imm >> 11) & 1u;
    uint32_t imm3 = (imm >> 8) & 0x7u;
    uint32_t imm8 = imm & 0xFFu;
    uint32_t hw1 = 0xF240u | (i << 10) | imm4;
    uint32_t hw2 = (imm3 << 12) | imm8;
    return hw1 | (hw2 << 16);
}

static int ttl_is_movw_r0(uint32_t insn) {
    uint16_t hw1 = (uint16_t)(insn & 0xFFFFu);
    uint16_t hw2 = (uint16_t)(insn >> 16);
    return ((hw1 & 0xFBF0u) == 0xF240u) && ((hw2 & 0x8F00u) == 0x0000u);
}

static int ttl_guards_ok(void) {
    uint16_t c_034 = mod_read_u16(0x064C9034u);
    uint16_t c_080 = mod_read_u16(0x064C9080u);
    uint16_t c_0c8 = mod_read_u16(0x064C90C8u);
    uint32_t c_0ca = mod_read_u32(0x064C90CAu);
    uint16_t c_0ee = mod_read_u16(0x064C90EEu);
    uint32_t c_23e = mod_read_u32(0x064C923Eu);
    uint32_t c_254 = mod_read_u32(0x064C9254u);
    uint32_t c_346 = mod_read_u32(0x064C9346u);
    uint32_t c_3b6 = mod_read_u32(0x064C93B6u);
    uint16_t c_3c0 = mod_read_u16(0x064C93C0u);
    uint32_t c_604 = mod_read_u32(0x064C9604u);
    uint16_t c_8f6 = mod_read_u16(0x064C98F6u);

    if (c_034 != 0xD200u && c_034 != 0xE000u) return 0;
    if (c_080 != 0x2001u && c_080 != 0x2000u) return 0;
    if (c_0c8 != 0xB110u && c_0c8 != 0xBF00u) return 0;
    if (!ttl_is_movw_r0(c_0ca) && c_0ca != mod_thumb_branch_u32(0x864C90CAu, TTL_ADAPTIVE_GET_PF, 1)) return 0;
    if (c_0ee != 0xB100u && c_0ee != 0xBF00u) return 0;
    if (c_23e != 0xFACAF256u && c_23e != mod_thumb_branch_u32(0x864C923Eu, TTL_ADAPTIVE_O6_ENTRY, 1)) return 0;
    if (c_254 != 0xFC5BF22Du && c_254 != 0xBF00BF00u &&
        c_254 != mod_thumb_branch_u32(0x864C9254u, TTL_ADAPTIVE_DECIDE, 1)) return 0;
    if (c_346 != 0xFBE2F22Du && c_346 != 0xBF00BF00u &&
        c_346 != mod_thumb_branch_u32(0x864C9346u, TTL_ADAPTIVE_O6_COMMIT, 1)) return 0;
    if (c_3b6 != 0xFB4AF22Du && c_3b6 != mod_thumb_branch_u32(0x864C93B6u, TTL_ADAPTIVE_AE_READY, 1)) return 0;
    if (c_3c0 != 0xD900u && c_3c0 != 0xBF00u) return 0;
    if (c_604 != 0xE0CF2003u && c_604 != mod_thumb_branch_u32(0x864C9604u, TTL_STUB_VA, 0)) return 0;
    if (c_8f6 != 0xB138u && c_8f6 != 0xE007u) return 0;
    return 1;
}

int mod_ttl_set(uint8_t mode, uint8_t compat_no_bounce) {
    if (mode > TTL_MODE_STOCK_OPT)
        return 0;
    if (!ttl_guards_ok())
        return 0;

    if (mode == TTL_MODE_OFF) {
        mod_write_u16_dual(0x064C9034u, 0xD200u);
        mod_write_u16_dual(0x064C9080u, 0x2001u);
        mod_write_u16_dual(0x064C90C8u, 0xB110u);
        mod_write_u32_dual(0x064C90CAu, ttl_movw_r0(280u));
        mod_write_u16_dual(0x064C90EEu, 0xB100u);
        mod_write_u32_dual(0x064C923Eu, 0xFACAF256u);
        mod_write_u32_dual(0x064C9254u, 0xFC5BF22Du);
        mod_write_u32_dual(0x064C9346u, 0xFBE2F22Du);
        mod_write_u32_dual(0x064C93B6u, 0xFB4AF22Du);
        mod_write_u16_dual(0x064C93C0u, 0xD900u);
        mod_write_u32_dual(0x064C9604u, 0xE0CF2003u);
        mod_write_u16_dual(0x064C98F6u, 0xB138u);
        mod_zero_bytes_dual(TTL_STUB_VA, sizeof(PAY_TTL_STUB_16B));
        mod_zero_bytes_dual(TTL_ADAPTIVE_VA, sizeof(PAY_TTL_ADAPTIVE_V45));
        return 1;
    }

    /* Stage code caves before wiring branch hooks */
    if (mode == TTL_MODE_SAFE_SINGLE || mode == TTL_MODE_ADAPTIVE) {
        mod_write_bytes_dual(TTL_STUB_VA, PAY_TTL_STUB_16B, sizeof(PAY_TTL_STUB_16B));
    }
    if (mode == TTL_MODE_ADAPTIVE) {
        uint8_t adaptive_buf[sizeof(PAY_TTL_ADAPTIVE_V45)];
        for (uint32_t i = 0u; i < sizeof(adaptive_buf); ++i)
            adaptive_buf[i] = PAY_TTL_ADAPTIVE_V45[i];
        /* ADAPTIVE_STATE[+0x1c] = last_bounce (0 or 2), [+0x1d] = bounce_report (1 or 0) */
        adaptive_buf[0x1E0u + 0x1Cu] = compat_no_bounce ? 2u : 0u;
        adaptive_buf[0x1E0u + 0x1Du] = compat_no_bounce ? 0u : 1u;
        mod_write_bytes_dual(TTL_ADAPTIVE_VA, adaptive_buf, sizeof(adaptive_buf));
    }

    if (mode == TTL_MODE_STOCK_OPT) {
        mod_write_u16_dual(0x064C9034u, 0xD200u);
        mod_write_u16_dual(0x064C9080u, 0x2001u);
        mod_write_u16_dual(0x064C90C8u, 0xB110u);
        mod_write_u32_dual(0x064C90CAu, ttl_movw_r0(280u));
        mod_write_u16_dual(0x064C90EEu, 0xB100u);
        mod_write_u32_dual(0x064C923Eu, 0xFACAF256u);
        mod_write_u32_dual(0x064C9254u, 0xFC5BF22Du);
        mod_write_u32_dual(0x064C9346u, 0xFBE2F22Du);
        mod_write_u32_dual(0x064C93B6u, 0xFB4AF22Du);
        mod_write_u16_dual(0x064C93C0u, 0xD900u);
        mod_write_u32_dual(0x064C9604u, 0xE0CF2003u);
        mod_write_u16_dual(0x064C98F6u, 0xE007u);
    } else if (mode == TTL_MODE_SAFE_SINGLE) {
        mod_write_u16_dual(0x064C9034u, 0xD200u);
        mod_write_u16_dual(0x064C9080u, 0x2001u);
        mod_write_u16_dual(0x064C90C8u, 0xBF00u);
        mod_write_u32_dual(0x064C90CAu, ttl_movw_r0(280u));
        mod_write_u16_dual(0x064C90EEu, 0xBF00u);
        mod_write_u32_dual(0x064C923Eu, 0xFACAF256u);
        mod_write_u32_dual(0x064C9254u, 0xFC5BF22Du);
        mod_write_u32_dual(0x064C9346u, 0xFBE2F22Du);
        mod_write_u32_dual(0x064C93B6u, 0xFB4AF22Du);
        mod_write_u16_dual(0x064C93C0u, 0xD900u);
        mod_write_u32_dual(0x064C9604u, mod_thumb_branch_u32(0x864C9604u, TTL_STUB_VA, 0));
        mod_write_u16_dual(0x064C98F6u, 0xE007u);
    } else {
        /* TTL_MODE_ADAPTIVE */
        mod_write_u16_dual(0x064C9034u, 0xE000u);
        mod_write_u16_dual(0x064C9080u, 0x2001u);
        mod_write_u16_dual(0x064C90C8u, 0xBF00u);
        mod_write_u32_dual(0x064C90CAu, mod_thumb_branch_u32(0x864C90CAu, TTL_ADAPTIVE_GET_PF, 1));
        mod_write_u16_dual(0x064C90EEu, 0xBF00u);
        mod_write_u32_dual(0x064C923Eu, mod_thumb_branch_u32(0x864C923Eu, TTL_ADAPTIVE_O6_ENTRY, 1));
        mod_write_u32_dual(0x064C9254u, mod_thumb_branch_u32(0x864C9254u, TTL_ADAPTIVE_DECIDE, 1));
        mod_write_u32_dual(0x064C9346u, mod_thumb_branch_u32(0x864C9346u, TTL_ADAPTIVE_O6_COMMIT, 1));
        mod_write_u32_dual(0x064C93B6u, mod_thumb_branch_u32(0x864C93B6u, TTL_ADAPTIVE_AE_READY, 1));
        mod_write_u16_dual(0x064C93C0u, 0xD900u);
        mod_write_u32_dual(0x064C9604u, mod_thumb_branch_u32(0x864C9604u, TTL_STUB_VA, 0));
        mod_write_u16_dual(0x064C98F6u, 0xE007u);
    }
    return 1;
}

int mod_flash120_set(uint8_t mode) {
    if (mode > F120_MODE_AF120)
        return 0;

    uint32_t bl_patch = mod_thumb_branch_u32(TTL_FLASH120_HOOK_VA, TTL_FLASH120_VA, 1);
    uint16_t p_hw1 = (uint16_t)(bl_patch & 0xFFFFu);
    uint16_t p_hw2 = (uint16_t)(bl_patch >> 16);
    /* orig bytes 84 f8 a2 01 => hw1=0xF884, hw2=0x01A2; stage 00 e0 => 0xE000 */
    uint16_t o_hw1 = 0xF884u, o_hw2 = 0x01A2u;

    /* Always roll back DFD exit guard cleanly unless switching INTO DFD120 */
    mod_hook_rollback_module(MOD_ID_FLASH_DFD);
    g_f120_active_mode = mode;

    if (mode == F120_MODE_OFF || mode == F120_MODE_AF120) {
        if (!mod_patch_staged_u32(TTL_FLASH120_HOOK_VA, 0xE000u, o_hw1, o_hw2, p_hw1, p_hw2, o_hw1, o_hw2))
            return 0;
        /* Restore TBL0 to stock 60fps; TBL18 gets 120fps only for AF-only 120fps mode */
        mod_write_u32_dual(TTL_TBL0_VA + 0x04u, 0u);
        mod_write_u32_dual(TTL_TBL0_VA + 0x08u, 0u);
        mod_write_u32_dual(TTL_TBL0_VA + 0x0Cu, 60u);
        mod_write_u32_dual(TTL_TBL0_VA + 0x10u, 0x08AAC02Bu);
        mod_write_u32_dual(TTL_TBL18_VA + 0x04u, 0u);
        mod_write_u32_dual(TTL_TBL18_VA + 0x08u, 0u);
        mod_write_u32_dual(TTL_TBL18_VA + 0x0Cu, (mode == F120_MODE_AF120) ? 120u : 60u);
        mod_write_u32_dual(TTL_TBL18_VA + 0x10u, 0x08AAC1D8u);
        if (mode == F120_MODE_OFF)
            mod_zero_bytes_dual(TTL_FLASH120_VA, sizeof(PAY_TTL_FLASH120_EVF));
        return 1;
    }

    const uint8_t *cave_src = (mode == F120_MODE_DFD120) ? PAY_TTL_FLASH120_DFD : PAY_TTL_FLASH120_EVF;
    mod_write_bytes_dual(TTL_FLASH120_VA, cave_src, sizeof(PAY_TTL_FLASH120_EVF));
    if (!mod_patch_staged_u32(TTL_FLASH120_HOOK_VA, 0xE000u, o_hw1, o_hw2, p_hw1, p_hw2, p_hw1, p_hw2))
        return 0;
    if (mode == F120_MODE_DFD120) {
        uint32_t stk_dfd = mod_thumb_branch_u32(TTL_DFD_EXIT_GUARD_VA, TTL_DFD_EXIT_TARGET, 1);
        uint32_t cur_dfd = mod_read_u32(TTL_DFD_EXIT_GUARD_VA);
        uint32_t h_dfd   = mod_thumb_branch_u32(TTL_DFD_EXIT_GUARD_VA, (uint32_t)(uintptr_t)&flash120_dfd_exit_guard_hook, 1);
        if (cur_dfd == stk_dfd || cur_dfd == h_dfd)
            (void)mod_hook_patch_bl(MOD_ID_FLASH_DFD, TTL_DFD_EXIT_GUARD_VA, (uint32_t)(uintptr_t)&flash120_dfd_exit_guard_hook);
    }
    return 1;
}

/* ---- MBURST v1.4: Fix M-mode flash continuous burst throttling ---- */
#define TTL_MBURST_VA   0x86378700u

int mod_mburst_set(int enable) {
    struct { uint32_t va; uint32_t stk; uint32_t off; } sites[8] = {
        { 0x06819028u, mod_thumb_branch_u32(0x86819028u, 0x86844256u, 1), MBURST_OFF_CAPMODE  },
        { 0x066A29B4u, mod_thumb_branch_u32(0x866A29B4u, 0x86844256u, 1), MBURST_OFF_CAPMODE  },
        { 0x066A28F0u, mod_thumb_branch_u32(0x866A28F0u, 0x866B1816u, 1), MBURST_OFF_UPPER    },
        { 0x067207F4u, mod_thumb_branch_u32(0x867207F4u, 0x86514008u, 1), MBURST_OFF_BURST_LV },
        { 0x06720C46u, mod_thumb_branch_u32(0x86720C46u, 0x86734A10u, 1), MBURST_OFF_LV_GATE  },
        { 0x066D1B92u, mod_thumb_branch_u32(0x866D1B92u, 0x86734A10u, 1), MBURST_OFF_SEQ_SKIP },
        { 0x067363DEu, mod_thumb_branch_u32(0x867363DEu, 0x86734A10u, 1), MBURST_OFF_OVL_SKIP },
        { 0x06710F66u, mod_thumb_branch_u32(0x86710F66u, 0x867708C6u, 1), MBURST_OFF_ARM_HOOK },
    };
    for (uint32_t i = 0u; i < 8u; ++i) {
        uint32_t cur = mod_read_u32(sites[i].va);
        uint32_t tgt = TTL_MBURST_VA + sites[i].off;
        uint32_t h   = mod_thumb_branch_u32(sites[i].va | 0x80000000u, tgt, 1);
        if (cur != sites[i].stk && cur != h)
            return 0;
    }
    if (!enable) {
        for (uint32_t i = 0u; i < 8u; ++i) {
            mod_write_u32_dual(sites[i].va, sites[i].stk);
        }
        mod_zero_bytes_dual(TTL_MBURST_VA, sizeof(PAY_MBURST_V14));
        return 1;
    }
    mod_write_bytes_dual(TTL_MBURST_VA, PAY_MBURST_V14, sizeof(PAY_MBURST_V14));
    for (uint32_t i = 0u; i < 8u; ++i) {
        uint32_t tgt = TTL_MBURST_VA + sites[i].off;
        mod_write_u32_dual(sites[i].va, mod_thumb_branch_u32(sites[i].va | 0x80000000u, tgt, 1));
    }
    return 1;
}

#endif /* MOD_TTL_FLASH_C */
