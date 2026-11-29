#ifndef MOD_FN2_PREVIEW_C
#define MOD_FN2_PREVIEW_C

#include <stdint.h>
#include "mod_mem.h"
#include "payloads_embed.h"

/* Fn2 Ambient Exposure Live Preview for Flash Photography
 * Ported from huaimin233/Panasonic-S5-flash-with-real-time-preview-:
 * - Dispatch hook @ 0x866B1244 (orig: 2de9fc41 -> b.w 0x86370000)
 * - Settings packet hook @ 0x86805A4C (orig: 95f8840a -> b.w 0x86373D00)
 * - State @ 0x8F301014..0x8F301037 & 0x86373900..0x8637390F
 * - Usage note: Camera menu Fn2 = OFF, Constant Preview = ON; M mode Forced Flash.
 */

#define FN2_DISPATCH_HOOK_VA   0x866B1244u
#define FN2_SETTINGS_HOOK_VA   0x86805A4Cu
#define FN2_GATE6_GUARD_VA     0x867833E6u

#define FN2_DISPATCH_CAVE_VA   0x86370000u
#define FN2_SETTINGS_CAVE_VA   0x86373D00u
#define FN2_TRACE_CAVE_VA      0x86373900u
#define FN2_STATE_RAM_VA       0x8F301014u

int mod_fn2_preview_set(int enable) {
    if (mod_read_u32(FN2_GATE6_GUARD_VA) != 0x41F0E92Du)
        return 0;

    uint32_t disp_orig = 0x41FCE92Du; /* bytes 2d e9 fc 41 */
    uint32_t disp_bw   = mod_thumb_branch_u32(FN2_DISPATCH_HOOK_VA, FN2_DISPATCH_CAVE_VA, 0);

    uint32_t set_bw    = mod_thumb_branch_u32(FN2_SETTINGS_HOOK_VA, FN2_SETTINGS_CAVE_VA, 0);
    /* orig bytes 95 f8 84 0a => hw1=0xF895, hw2=0x0A84; stage 01 e0 => 0xE001 */
    uint16_t s_o_hw1 = 0xF895u, s_o_hw2 = 0x0A84u;
    uint16_t s_p_hw1 = (uint16_t)(set_bw & 0xFFFFu), s_p_hw2 = (uint16_t)(set_bw >> 16);

    uint32_t cur_disp = mod_read_u32(FN2_DISPATCH_HOOK_VA);
    if (cur_disp != disp_orig && cur_disp != disp_bw)
        return 0;

    if (!enable) {
        if (cur_disp != disp_orig) {
            mod_write_u32_dual(FN2_DISPATCH_HOOK_VA, disp_orig);
        }
        if (!mod_patch_staged_u32(FN2_SETTINGS_HOOK_VA, 0xE001u, s_o_hw1, s_o_hw2, s_p_hw1, s_p_hw2, s_o_hw1, s_o_hw2))
            return 0;
        mod_zero_bytes_dual(FN2_STATE_RAM_VA, 0x24u);
        mod_zero_bytes_dual(FN2_TRACE_CAVE_VA, 0x10u);
        mod_zero_bytes_dual(FN2_DISPATCH_CAVE_VA, sizeof(PAY_FN2_DISPATCH));
        mod_zero_bytes_dual(FN2_SETTINGS_CAVE_VA, sizeof(PAY_FN2_SETTINGS));
        return 1;
    }

    mod_zero_bytes_dual(FN2_STATE_RAM_VA, 0x24u);
    mod_zero_bytes_dual(FN2_TRACE_CAVE_VA, 0x10u);
    mod_write_bytes_dual(FN2_DISPATCH_CAVE_VA, PAY_FN2_DISPATCH, sizeof(PAY_FN2_DISPATCH));
    mod_write_bytes_dual(FN2_SETTINGS_CAVE_VA, PAY_FN2_SETTINGS, sizeof(PAY_FN2_SETTINGS));

    if (!mod_patch_staged_u32(FN2_SETTINGS_HOOK_VA, 0xE001u, s_o_hw1, s_o_hw2, s_p_hw1, s_p_hw2, s_p_hw1, s_p_hw2))
        return 0;
    if (cur_disp != disp_bw) {
        mod_write_u32_dual(FN2_DISPATCH_HOOK_VA, disp_bw);
    }
    return 1;
}

#endif /* MOD_FN2_PREVIEW_C */
