// RULES-ACTIVE-GLOBAL
#ifndef P_VID_OG3K_H
#define P_VID_OG3K_H

/* ============================================================================
 * 3K Open Gate (2880x1920 3:2, Full-Sensor 2x2 Binning, 10-bit 4:2:0 HEVC)
 * Adapted from rileydeacon/s5-unlocker v2.3 & LumiMod/Luminol vp_og3k.h
 * for lumix-s5-all-in-one S5_VID.S5P (MC801 V2.90, Slot 0x07150000).
 *
 * Supported Modes (100% dynamically reversible, zero 0x0720xxxx overlap):
 *   - 1 = NTSC 48.00p only (QID 0x009D / 0x809D, readout 14.8 ms)
 *   - 2 = 59.94p / PAL 50.00p (QID 0x008B / 0x008C, readout 12.4 / 12.8 ms)
 *   - 3 = All 48.00p / 50.00p / 59.94p
 *
 * Includes Issue #123 still-photo aspect guard (0x0B397588 bit2 == 1) so
 * switching back to Photo mode NEVER stretches 16:9 / 4:3 stills to 3:2!
 * ============================================================================ */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"

#define VP_OG3K_OFF                  0u
#define VP_OG3K_48P                  1u
#define VP_OG3K_60P50P               2u
#define VP_OG3K_ALL                  3u

#define VP_OG3K_BIT_48               0x01u /* NTSC 0x009D: 2880x1920 48.00p */
#define VP_OG3K_BIT_60               0x02u /* NTSC 0x008B: 2880x1920 59.94p */
#define VP_OG3K_BIT_50               0x04u /* PAL  0x008C: 2880x1920 50.00p */
#define VP_OG3K_BIT_C4K              (VP_OG3K_BIT_60 | VP_OG3K_BIT_50)

#define VP_OG3K_STOCK_DIR1_VA        0x06FAFCBCu
#define VP_OG3K_STOCK_DIR1_CNT       39u
#define VP_OG3K_NEW_DIR1_CNT         44u /* 39 stock + 2 (3K OG 0x62/0x92) + 3 (FHD 120p 0x0E/0x5E/0x8E) */
#define VP_HFR_STOCK_PAL_DIR1_VA     0x06FAFFC8u
#define VP_HFR_STOCK_PAL_DIR1_CNT    22u
#define VP_HFR_NEW_PAL_DIR1_CNT      25u /* 22 stock + 3 (FHD 100p 0x0E/0x5E/0x8E) */
#define VP_OG3K_STOCK_TG_BASE_VA     0x06FBA21Cu
#define VP_OG3K_STOCK_TG_SIZE        0x02CCu
#define VP_OG3K_STOCK_TG48_ENTRY_VA  0x06FBE968u

#define VA_VP_OG3K_LV_ASPECT         0x0679FA9Au
#define VP_ADDR_LV_UI_STATE          0x08A9288Cu
#define VP_ADDR_SYS_FREQ_PAL         0x08CC59ECu
#define VP_ADDR_MODE_DIAL_FLAGS      0x0B397588u /* bit2==1 -> Video mode (Issue #123) */

#define VP_OG3K_T4_OG48_VA           0x074DC4C6u /* "3840x2160(16:9),47.95p" */
#define VP_OG3K_T4_OG60_VA           0x074DBFFAu /* "4096x2160(17:9),59.94p" */
#define VP_OG3K_T4_OG50_VA           0x074DC1F0u /* "4096x2160(17:9),50.00p" */

#define VP_OG3K_PB3_FPS_ADMIT_VA     0x078945EEu
#define VP_OG3K_PB3_FPS_STOCK        0x68C0u
#define VP_OG3K_PB3_FPS_PATCH        0x2001u

typedef struct {
    uint32_t addr;
    uint32_t stock_val;
    uint32_t patch_val;
} VpPatchU32;

typedef struct {
    uint32_t addr;
    uint16_t stock_val;
    uint16_t patch_val;
} VpPatchU16;

typedef struct {
    uint32_t addr;
    uint16_t stock_hw1;
    uint16_t stock_hw2;
    void    *stub_fn;
    uint8_t  req_mask;
    uint8_t  is_pb3;
} VpOg3kDetour;

/* Cloned NTSC DIR1 (44x20B) + PAL DIR1 (25x20B) + TG48 (0x2CC B) stored safely in S5_VID.S5P static 64B-aligned BSS */
static uint32_t g_og3k_dir1_tbl[VP_OG3K_NEW_DIR1_CNT][5] __attribute__((aligned(64)));
static uint32_t g_hfr_pal_dir1_tbl[VP_HFR_NEW_PAL_DIR1_CNT][5] __attribute__((aligned(64)));
static uint32_t g_og3k_tg48_tbl[VP_OG3K_STOCK_TG_SIZE / 4u] __attribute__((aligned(64)));
static uint8_t  g_og3k_tables_ready = 0u;
static uint8_t  g_hfr_dir1_active = 0u;

static volatile uint32_t s_og3k_mask __attribute__((used)) = 0u;
static uint8_t  g_og3k_active_mask = 0u;
static uint8_t  g_og3k_ever_touched = 0u;
static uint8_t  g_og3k_mode_cfg = 0u;
static uint8_t  g_og3k_p3_ok = 0u;
static uint8_t  g_og3k_lv_hooked = 0u;


/* 48.00p NTSC (0x009D): FPS admit + sensor routing + TRUE48 LUT (03_program, 14 x u16) */
static const VpPatchU16 k_og48_u16[] = {
    /* NTSC_FPS_ADMIT_V24 (FN_QID_SANITIZE 0x066B7898 bitmask 0x02BB -> {0,1,3,4,5,7,9}: True 24p + 48p + FHD 119.88p!) */
    { 0x066B7898u, 0xB138u, 0xF240u },
    { 0x066B789Au, 0x2803u, 0x21BBu },
    { 0x066B789Cu, 0xD005u, 0x40C1u },
    { 0x066B789Eu, 0x2807u, 0x07C9u },
    { 0x066B78A0u, 0xD003u, 0xD403u },
    /* Sensor frequency admit + TBB routing for 24p/48p in NTSC */
    { 0x0649E406u, 0x2003u, 0x2001u },
    { 0x0649DA0Cu, 0x0D17u, 0x1717u },
    { 0x0649DAC6u, 0x170Eu, 0x0E0Eu },
    { 0x0649DB2Cu, 0x0D16u, 0x1616u },
    { 0x0649DBDAu, 0x160Du, 0x0D0Du },
    /* S35_UHD48_ROUTE: TBB #2 fps_idx 4 -> 0x0649DB06, mov.w ip, #0x12 -> #0x62 */
    { 0x0649DACAu, 0x0420u, 0x2020u },
    { 0x0649DB08u, 0x0C12u, 0x0C62u },
    /* TRUE48_LUT: 4795 -> 4800 */
    { 0x06FB0A56u, 0x12BBu, 0x12C0u },
    { 0x06FB0A96u, 0x12BBu, 0x12C0u },
};

/* 48.00p NTSC (0x009D): DIR1 + fmt_tbl[0x9D] + sensor TG48 + HEVC desc/tiles (25 x u32;
 * DIR1 ptr/cnt and TG48 mode/ptr are applied with strict SMP-safe ordering in vp_og3k_apply_48_ptrs!) */
static const VpPatchU32 k_og48_u32[] = {
    /* MOV format jump-table entry for 0x009D (0x03FA -> 0x03FC) */
    { 0x067E7044u, 0x000003FAu,                0x000003FCu },
    /* Mode metadata */
    { 0x06E3DF00u, 0x00000002u,                0x00000009u },
    /* HEVC encoder descriptor @ DESC_OG48_BASE (0x06A09130): 2880x1920 48.00p */
    { 0x06A09150u, 3840u,                      2880u },
    { 0x06A09154u, 2160u,                      1920u },
    { 0x06A09158u, 5u,                         4u },
    { 0x06A0917Cu, 1001u,                      1000u },
    { 0x06A09184u, 67u,                        60u },
    { 0x06A0918Cu, 68u,                        60u },
    { 0x06A09190u, 16080u,                     10800u },
    /* Dual-core HEVC tile descriptor @ TILE4K_4795_BASE (0x06A12254): 1536+1344 x 1920 */
    { 0x06A12254u, 0x003C0002u,                0x00300002u },
    { 0x06A12298u, 0x00110011u,                0x000F000Fu },
    { 0x06A1229Cu, 17u,                        15u },
    { 0x06A1232Cu, 1920u,                      1536u },
    { 0x06A12330u, 2160u,                      1920u },
    { 0x06A12334u, 3840u,                      2880u },
    { 0x06A12338u, 2160u,                      1920u },
    { 0x06A1234Cu, 1920u,                      1536u },
    { 0x06A12354u, 1920u,                      1344u },
    { 0x06A12358u, 2160u,                      1920u },
    { 0x06A1235Cu, 3840u,                      2880u },
    { 0x06A12360u, 2160u,                      1920u },
    { 0x06A123B4u, 1920u,                      1536u },
    { 0x06A123B8u, 2160u,                      1920u },
    { 0x06A123BCu, 1920u,                      1344u },
    { 0x06A123C0u, 2160u,                      1920u },
};

/* 59.94p NTSC (0x008B): HEVC encoder desc + dual-core tiles (21 x u32) */
static const VpPatchU32 k_og60_u32[] = {
    { 0x06A08840u, 4096u,                      2880u },
    { 0x06A08844u, 2160u,                      1920u },
    { 0x06A08874u, 67u,                        60u },
    { 0x06A0887Cu, 68u,                        60u },
    { 0x06A08880u, 17152u,                     10800u },
    { 0x06A10454u, 0x00400002u,                0x00300002u },
    { 0x06A10498u, 0x00110011u,                0x000F000Fu },
    { 0x06A1049Cu, 17u,                        15u },
    { 0x06A1052Cu, 2048u,                      1536u },
    { 0x06A10530u, 2160u,                      1920u },
    { 0x06A10534u, 4096u,                      2880u },
    { 0x06A10538u, 2160u,                      1920u },
    { 0x06A1054Cu, 2048u,                      1536u },
    { 0x06A10554u, 2048u,                      1344u },
    { 0x06A10558u, 2160u,                      1920u },
    { 0x06A1055Cu, 4096u,                      2880u },
    { 0x06A10560u, 2160u,                      1920u },
    { 0x06A105B4u, 2048u,                      1536u },
    { 0x06A105B8u, 2160u,                      1920u },
    { 0x06A105BCu, 2048u,                      1344u },
    { 0x06A105C0u, 2160u,                      1920u },
};

/* 50.00p PAL (0x008C): in-place 0x06FBA21C TG timing + HEVC desc + tiles (25 x u32, 1 x u16) */
static const VpPatchU32 k_og50_u32[] = {
    { 0x06FBA4B4u, 0x020D020Du,                0x021C021Cu },
    { 0x06FBA4B8u, 2574u,                      3000u },
    { 0x06FBA36Cu, 60u,                        50u },
    { 0x06FBA390u, 1287u,                      1500u },
    { 0x06A088B4u, 4096u,                      2880u },
    { 0x06A088B8u, 2160u,                      1920u },
    { 0x06A088E8u, 67u,                        60u },
    { 0x06A088F0u, 68u,                        60u },
    { 0x06A088F4u, 17152u,                     10800u },
    { 0x06A105D4u, 0x00400002u,                0x00300002u },
    { 0x06A10618u, 0x00110011u,                0x000F000Fu },
    { 0x06A1061Cu, 17u,                        15u },
    { 0x06A106ACu, 2048u,                      1536u },
    { 0x06A106B0u, 2160u,                      1920u },
    { 0x06A106B4u, 4096u,                      2880u },
    { 0x06A106B8u, 2160u,                      1920u },
    { 0x06A106CCu, 2048u,                      1536u },
    { 0x06A106D4u, 2048u,                      1344u },
    { 0x06A106D8u, 2160u,                      1920u },
    { 0x06A106DCu, 4096u,                      2880u },
    { 0x06A106E0u, 2160u,                      1920u },
    { 0x06A10734u, 2048u,                      1536u },
    { 0x06A10738u, 2160u,                      1920u },
    { 0x06A1073Cu, 2048u,                      1344u },
    { 0x06A10740u, 2160u,                      1920u },
};

static const VpPatchU16 k_og50_u16[] = {
    { 0x06FC0360u, 5994u, 5000u },
};

/* ========================= Naked Thumb-2 Runtime Detour Stubs =========================
 * Each stub preserves EVERY register & APSR flag required by its exact MC801 V2.90
 * mid-function site and jumps back via 4B-aligned `ldr.w pc, [pc, #0]; .word resume|1`
 * (position-independent, zero register/flag clobber, zero ARM BLX).
 */

/* Helper: returns active 3K OG QID (0x9D / 0x8B / 0x8C) if enabled in s_og3k_mask, else 0.
 * Clobbers ONLY r0 and APSR; preserves r1..r12, sp, lr. */
static __attribute__((naked, noinline, used)) uint32_t vp_og3k_eff_qid(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r1, r2}\n\t"
        "ldr   r2, 1f\n\t"
        "ldr   r2, [r2]\n\t"
        "cbz   r2, 8f\n\t"
        "ldr   r0, 2f\n\t"          /* 0x08CC59E6: HDMI RAW override flag */
        "ldrb  r0, [r0]\n\t"
        "cmp   r0, #1\n\t"
        "bne   3f\n\t"
        "ldr   r0, 4f\n\t"          /* 0x08CC5A06: override QID */
        "b     5f\n\t"
        "3:\n\t"
        "ldr   r0, 6f\n\t"          /* 0x08CC4B76: active Rec Format (6 == MOV) */
        "ldrb  r0, [r0]\n\t"
        "cmp   r0, #6\n\t"
        "bne   8f\n\t"
        "ldr   r0, 7f\n\t"          /* 0x08CC553A: active MOV QID */
        "5:\n\t"
        "ldrh  r0, [r0]\n\t"
        "lsls  r0, r0, #17\n\t"
        "lsrs  r0, r0, #17\n\t"     /* mask & 0x7FFF */
        "cmp   r0, #0x9D\n\t"
        "bne   9f\n\t"
        "tst   r2, #1\n\t"
        "bne   12f\n\t"
        "b     8f\n\t"
        "9:\n\t"
        "cmp   r0, #0x8B\n\t"
        "bne   10f\n\t"
        "tst   r2, #2\n\t"
        "bne   12f\n\t"
        "b     8f\n\t"
        "10:\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   8f\n\t"
        "tst   r2, #4\n\t"
        "bne   12f\n\t"
        "8:\n\t"
        "movs  r0, #0\n\t"
        "12:\n\t"
        "pop   {r1, r2}\n\t"
        "bx    lr\n\t"
        ".balign 4\n\t"
        "1: .word s_og3k_mask\n\t"
        "2: .word 0x08CC59E6\n\t"
        "4: .word 0x08CC5A06\n\t"
        "6: .word 0x08CC4B76\n\t"
        "7: .word 0x08CC553A\n\t"
    );
}

/* 1. hook_lut @ 0x0649F870: maps sensor mode LUT 0x12 -> 0x07 (2x2 full-sensor binned) */
static __attribute__((naked, noinline)) void vp_og3k_stub_lut(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "ldr   r1, 1f\n\t"
        "ldr.w r0, [r1, r0, lsl #2]\n\t"
        "cmp   r0, #0x12\n\t"
        "bne   2f\n\t"
        "push  {r0, lr}\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "mov   r1, r0\n\t"
        "pop   {r0, lr}\n\t"
        "cbz   r1, 2f\n\t"
        "movs  r0, #0x07\n\t"
        "2:\n\t"
        "bx    lr\n\t"
        ".balign 4\n\t"
        "1: .word 0x06FB0820\n\t"
    );
}

/* 2. hook_w2 @ 0x0649E096: remaps DIR1 w2 standby/rec keys -> binned 0x2E/0x2C/0x2D */
static __attribute__((naked, noinline)) void vp_og3k_stub_w2(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "ldr   r0, [r1, r0]\n\t"
        "mov   r2, r0\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cmp   r0, #0x9D\n\t"
        "bne   1f\n\t"
        "cmp   r2, #0x22\n\t"
        "beq   4f\n\t"
        "cmp   r2, #0x42\n\t"
        "bne   9f\n\t"
        "4:\n\t"
        "movs  r2, #0x2E\n\t"
        "b     9f\n\t"
        "1:\n\t"
        "cmp   r0, #0x8B\n\t"
        "bne   2f\n\t"
        "cmp   r2, #0x20\n\t"
        "beq   5f\n\t"
        "cmp   r2, #0x40\n\t"
        "bne   9f\n\t"
        "5:\n\t"
        "movs  r2, #0x2C\n\t"
        "b     9f\n\t"
        "2:\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   9f\n\t"
        "cmp   r2, #0x21\n\t"
        "beq   6f\n\t"
        "cmp   r2, #0x41\n\t"
        "bne   9f\n\t"
        "6:\n\t"
        "movs  r2, #0x2D\n\t"
        "9:\n\t"
        "mov   r0, r2\n\t"
        "pop   {r3, r4, r5, pc}\n\t"
    );
}

/* 3. hook_59k_crop @ 0x0653D240 -> 0x0653D244 (ldrd r0, r1, [r5, #0x118]) */
static __attribute__((naked, noinline)) void vp_og3k_stub_crop1(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "ldrd  r0, r1, [r5, #0x118]\n\t"
        "push  {r2, r3, lr}\n\t"
        "push  {r0}\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "mov   r2, r0\n\t"
        "pop   {r0}\n\t"
        "cmp   r2, #0x9D\n\t"
        "bne   1f\n\t"
        "movw  r3, #3984\n\t"
        "cmp   r0, r3\n\t"
        "bne   3f\n\t"
        "movw  r3, #2240\n\t"
        "cmp   r1, r3\n\t"
        "bne   3f\n\t"
        "b     2f\n\t"
        "1:\n\t"
        "cmp   r2, #0x8B\n\t"
        "beq   4f\n\t"
        "cmp   r2, #0x8C\n\t"
        "bne   3f\n\t"
        "4:\n\t"
        "movw  r3, #4128\n\t"
        "cmp   r0, r3\n\t"
        "bne   3f\n\t"
        "movw  r3, #2176\n\t"
        "cmp   r1, r3\n\t"
        "bne   3f\n\t"
        "2:\n\t"
        "movw  r0, #6000\n\t"
        "movw  r1, #4000\n\t"
        "3:\n\t"
        "pop.w {r2, r3, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x0653D245\n\t"
    );
}

/* 4. hook_59k_crop2 @ 0x0653DB7C -> 0x0653DB80 (ldrd r1, r0, [r0, #0x118]; r1=w, r0=h) */
static __attribute__((naked, noinline)) void vp_og3k_stub_crop2(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "ldrd  r1, r0, [r0, #0x118]\n\t"
        "push  {r2, r3, lr}\n\t"
        "push  {r0}\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "mov   r2, r0\n\t"
        "pop   {r0}\n\t"
        "cmp   r2, #0x9D\n\t"
        "bne   1f\n\t"
        "movw  r3, #3984\n\t"
        "cmp   r1, r3\n\t"
        "bne   3f\n\t"
        "movw  r3, #2240\n\t"
        "cmp   r0, r3\n\t"
        "bne   3f\n\t"
        "b     2f\n\t"
        "1:\n\t"
        "cmp   r2, #0x8B\n\t"
        "beq   4f\n\t"
        "cmp   r2, #0x8C\n\t"
        "bne   3f\n\t"
        "4:\n\t"
        "movw  r3, #4128\n\t"
        "cmp   r1, r3\n\t"
        "bne   3f\n\t"
        "movw  r3, #2176\n\t"
        "cmp   r0, r3\n\t"
        "bne   3f\n\t"
        "2:\n\t"
        "movw  r1, #6000\n\t"
        "movw  r0, #4000\n\t"
        "3:\n\t"
        "pop.w {r2, r3, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x0653DB81\n\t"
    );
}

/* 5. hook_59k_crop3 @ 0x0653D6D0 -> 0x0653D6D4 (strd r0, r1, [r5]) */
static __attribute__((naked, noinline)) void vp_og3k_stub_crop3(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r2, r3, lr}\n\t"
        "push  {r0}\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "mov   r2, r0\n\t"
        "pop   {r0}\n\t"
        "cmp   r2, #0x9D\n\t"
        "bne   1f\n\t"
        "movw  r3, #3984\n\t"
        "cmp   r0, r3\n\t"
        "bne   3f\n\t"
        "movw  r3, #2240\n\t"
        "cmp   r1, r3\n\t"
        "bne   3f\n\t"
        "b     2f\n\t"
        "1:\n\t"
        "cmp   r2, #0x8B\n\t"
        "beq   4f\n\t"
        "cmp   r2, #0x8C\n\t"
        "bne   3f\n\t"
        "4:\n\t"
        "movw  r3, #4128\n\t"
        "cmp   r0, r3\n\t"
        "bne   3f\n\t"
        "movw  r3, #2176\n\t"
        "cmp   r1, r3\n\t"
        "bne   3f\n\t"
        "2:\n\t"
        "movw  r0, #6000\n\t"
        "movw  r1, #4000\n\t"
        "3:\n\t"
        "pop.w {r2, r3, lr}\n\t"
        "strd  r0, r1, [r5]\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x0653D6D5\n\t"
    );
}

/* 6. hook_ff3k_crop @ 0x0653D644 -> 0x0653D64C (48p: movw r1,#3984; movw r0,#2240) */
static __attribute__((naked, noinline)) void vp_og3k_stub_ff3k_crop(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r2, lr}\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cmp   r0, #0x9D\n\t"
        "bne   1f\n\t"
        "movw  r1, #6000\n\t"
        "movw  r0, #4000\n\t"
        "b     2f\n\t"
        "1:\n\t"
        "movw  r1, #3984\n\t"
        "movw  r0, #2240\n\t"
        "2:\n\t"
        "pop.w {r2, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x0653D64D\n\t"
    );
}

/* 7. hook_c4k_crop @ 0x0653D232 -> 0x0653D23E (60p/50p: [r4]=4128/6000, [r4,#4]=2176/4000) */
static __attribute__((naked, noinline)) void vp_og3k_stub_c4k_crop(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r1, lr}\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "pop.w {r1, lr}\n\t"
        "cmp   r0, #0x8B\n\t"
        "beq   1f\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   2f\n\t"
        "1:\n\t"
        "movw  r0, #6000\n\t"
        "str   r0, [r4]\n\t"
        "movw  r0, #4000\n\t"
        "str   r0, [r4, #4]\n\t"
        "b     3f\n\t"
        "2:\n\t"
        "movw  r0, #4128\n\t"
        "str   r0, [r4]\n\t"
        "movw  r0, #2176\n\t"
        "str   r0, [r4, #4]\n\t"
        "3:\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x0653D23F\n\t"
    );
}

/* 8. hook_c4k_crop_h @ 0x0653D5E8 -> 0x0653D5EC (60p/50p: movw r2,#3168 -> #4000, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_c4k_crop_h(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r0, r1, lr}\n\t"
        "mrs   r1, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cmp   r0, #0x8B\n\t"
        "beq   1f\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   2f\n\t"
        "1:\n\t"
        "movw  r2, #4000\n\t"
        "b     3f\n\t"
        "2:\n\t"
        "movw  r2, #3168\n\t"
        "3:\n\t"
        "msr   apsr_nzcvq, r1\n\t"
        "pop.w {r0, r1, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x0653D5ED\n\t"
    );
}

/* 9. hook_c4k_w2ae @ 0x0653D2AE -> 0x0653D2B2 (60p/50p: movw r6,#4096 -> #2880, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_c4k_w2ae(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r0, r1, lr}\n\t"
        "mrs   r1, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cmp   r0, #0x8B\n\t"
        "beq   1f\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   2f\n\t"
        "1:\n\t"
        "movw  r6, #2880\n\t"
        "b     3f\n\t"
        "2:\n\t"
        "movw  r6, #4096\n\t"
        "3:\n\t"
        "msr   apsr_nzcvq, r1\n\t"
        "pop.w {r0, r1, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x0653D2B3\n\t"
    );
}

/* 10. hook_c4k_lvh @ 0x0653D95E -> 0x0653D962 (60p/50p: movw r4,#1088 -> mov r4,r7) */
static __attribute__((naked, noinline)) void vp_og3k_stub_c4k_lvh(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r0, lr}\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cmp   r0, #0x8B\n\t"
        "beq   1f\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   2f\n\t"
        "1:\n\t"
        "mov   r4, r7\n\t"
        "b     3f\n\t"
        "2:\n\t"
        "movw  r4, #1088\n\t"
        "3:\n\t"
        "pop.w {r0, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x0653D963\n\t"
    );
}

/* 11. hook_s3_h @ 0x0656E026 -> 0x0656E02A (shared: movw r7,#2160 -> #1920, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_s3_h(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r0, r1, lr}\n\t"
        "mrs   r1, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cbz   r0, 1f\n\t"
        "movw  r7, #1920\n\t"
        "b     2f\n\t"
        "1:\n\t"
        "movw  r7, #2160\n\t"
        "2:\n\t"
        "msr   apsr_nzcvq, r1\n\t"
        "pop.w {r0, r1, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x0656E02B\n\t"
    );
}

/* 12. hook_s3_w @ 0x0656E02C -> 0x0656E030 (48p: movw r0,#3840 -> #2880, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_s3_w(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r1, lr}\n\t"
        "mrs   r1, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cmp   r0, #0x9D\n\t"
        "bne   1f\n\t"
        "movw  r0, #2880\n\t"
        "b     2f\n\t"
        "1:\n\t"
        "movw  r0, #3840\n\t"
        "2:\n\t"
        "msr   apsr_nzcvq, r1\n\t"
        "pop.w {r1, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x0656E031\n\t"
    );
}

/* 13. hook_s3_c4k_w @ 0x0656E05E -> 0x0656E062 (60p/50p: movw r0,#4096 -> #2880, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_s3_c4k_w(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r1, lr}\n\t"
        "mrs   r1, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cmp   r0, #0x8B\n\t"
        "beq   1f\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   2f\n\t"
        "1:\n\t"
        "movw  r0, #2880\n\t"
        "b     3f\n\t"
        "2:\n\t"
        "movw  r0, #4096\n\t"
        "3:\n\t"
        "msr   apsr_nzcvq, r1\n\t"
        "pop.w {r1, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x0656E063\n\t"
    );
}

/* 14. hook_s4_h @ 0x066DF866 -> 0x066DF86A (shared: movw r10,#2160 -> #1920, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_s4_h(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r0, r1, lr}\n\t"
        "mrs   r1, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cbz   r0, 1f\n\t"
        "movw  r10, #1920\n\t"
        "b     2f\n\t"
        "1:\n\t"
        "movw  r10, #2160\n\t"
        "2:\n\t"
        "msr   apsr_nzcvq, r1\n\t"
        "pop.w {r0, r1, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x066DF86B\n\t"
    );
}

/* 15. hook_s4_w @ 0x066DF8E6 -> 0x066DF8EA (48p: movw r0,#3840 -> #2880, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_s4_w(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r1, lr}\n\t"
        "mrs   r1, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cmp   r0, #0x9D\n\t"
        "bne   1f\n\t"
        "movw  r0, #2880\n\t"
        "b     2f\n\t"
        "1:\n\t"
        "movw  r0, #3840\n\t"
        "2:\n\t"
        "msr   apsr_nzcvq, r1\n\t"
        "pop.w {r1, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x066DF8EB\n\t"
    );
}

/* 16. hook_s4_c4k_w @ 0x066DF93E -> 0x066DF942 (60p/50p: movw r0,#4096 -> #2880, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_s4_c4k_w(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r1, lr}\n\t"
        "mrs   r1, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cmp   r0, #0x8B\n\t"
        "beq   1f\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   2f\n\t"
        "1:\n\t"
        "movw  r0, #2880\n\t"
        "b     3f\n\t"
        "2:\n\t"
        "movw  r0, #4096\n\t"
        "3:\n\t"
        "msr   apsr_nzcvq, r1\n\t"
        "pop.w {r1, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x066DF943\n\t"
    );
}

/* 17. hook_sel_wh @ 0x06794EB0 -> 0x06794EB8 (shared: r4=3840/2880, r11=2160/1920, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_sel_wh(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r0, r1, lr}\n\t"
        "mrs   r1, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "movw  r4, #3840\n\t"
        "movw  r11, #2160\n\t"
        "cmp   r0, #0x9D\n\t"
        "bne   1f\n\t"
        "movw  r4, #2880\n\t"
        "movw  r11, #1920\n\t"
        "b     2f\n\t"
        "1:\n\t"
        "cmp   r0, #0x8B\n\t"
        "beq   3f\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   2f\n\t"
        "3:\n\t"
        "movw  r11, #1920\n\t"
        "2:\n\t"
        "msr   apsr_nzcvq, r1\n\t"
        "pop.w {r0, r1, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x06794EB9\n\t"
    );
}

/* 18. hook_sel_c4k_w @ 0x06794F36 -> 0x06794F3A (60p/50p: movw r4,#4096 -> #2880, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_sel_c4k_w(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r0, r1, lr}\n\t"
        "mrs   r1, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cmp   r0, #0x8B\n\t"
        "beq   1f\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   2f\n\t"
        "1:\n\t"
        "movw  r4, #2880\n\t"
        "b     3f\n\t"
        "2:\n\t"
        "movw  r4, #4096\n\t"
        "3:\n\t"
        "msr   apsr_nzcvq, r1\n\t"
        "pop.w {r0, r1, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x06794F3B\n\t"
    );
}

/* 19. hook_vcl_wh @ 0x077C1820 -> 0x077C1828 (07_postboot3: r2=1080/960, r6=1920/1440, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_vcl_wh(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r0, r1, lr}\n\t"
        "mrs   r1, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "movw  r2, #1080\n\t"
        "movw  r6, #1920\n\t"
        "cmp   r0, #0x9D\n\t"
        "bne   1f\n\t"
        "movw  r2, #960\n\t"
        "movw  r6, #1440\n\t"
        "b     2f\n\t"
        "1:\n\t"
        "cmp   r0, #0x8B\n\t"
        "beq   3f\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   2f\n\t"
        "3:\n\t"
        "movw  r2, #960\n\t"
        "2:\n\t"
        "msr   apsr_nzcvq, r1\n\t"
        "pop.w {r0, r1, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x077C1829\n\t"
    );
}

/* 20. hook_vcl_c4k_w @ 0x077C20E4 -> 0x077C20E8 (07_postboot3: movw r1,#4096 -> #2880, keep APSR) */
static __attribute__((naked, noinline)) void vp_og3k_stub_vcl_c4k_w(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r0, r2, lr}\n\t"
        "mrs   r2, apsr\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cmp   r0, #0x8B\n\t"
        "beq   1f\n\t"
        "cmp   r0, #0x8C\n\t"
        "bne   2f\n\t"
        "1:\n\t"
        "movw  r1, #2880\n\t"
        "b     3f\n\t"
        "2:\n\t"
        "movw  r1, #4096\n\t"
        "3:\n\t"
        "msr   apsr_nzcvq, r2\n\t"
        "pop.w {r0, r2, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x077C20E9\n\t"
    );
}

static const VpOg3kDetour k_og3k_detours[] = {
    /* Shared 03_program sites (active whenever any 3K Open Gate mode is enabled) */
    { 0x0649F870u, 0x4916u, 0xF851u, (void *)vp_og3k_stub_lut,       VP_OG3K_BIT_48 | VP_OG3K_BIT_C4K, 0u },
    { 0x0649E096u, 0x5808u, 0xBD38u, (void *)vp_og3k_stub_w2,        VP_OG3K_BIT_48 | VP_OG3K_BIT_C4K, 0u },
    { 0x0653D240u, 0xE9D5u, 0x0146u, (void *)vp_og3k_stub_crop1,     VP_OG3K_BIT_48 | VP_OG3K_BIT_C4K, 0u },
    { 0x0653DB7Cu, 0xE9D0u, 0x1046u, (void *)vp_og3k_stub_crop2,     VP_OG3K_BIT_48 | VP_OG3K_BIT_C4K, 0u },
    { 0x0653D6D0u, 0xE9C5u, 0x0100u, (void *)vp_og3k_stub_crop3,     VP_OG3K_BIT_48 | VP_OG3K_BIT_C4K, 0u },
    { 0x0656E026u, 0xF640u, 0x0770u, (void *)vp_og3k_stub_s3_h,      VP_OG3K_BIT_48 | VP_OG3K_BIT_C4K, 0u },
    { 0x066DF866u, 0xF640u, 0x0A70u, (void *)vp_og3k_stub_s4_h,      VP_OG3K_BIT_48 | VP_OG3K_BIT_C4K, 0u },
    { 0x06794EB0u, 0xF640u, 0x7400u, (void *)vp_og3k_stub_sel_wh,    VP_OG3K_BIT_48 | VP_OG3K_BIT_C4K, 0u },
    /* 48.00p-only 03_program sites */
    { 0x0653D644u, 0xF640u, 0x7190u, (void *)vp_og3k_stub_ff3k_crop, VP_OG3K_BIT_48,                   0u },
    { 0x0656E02Cu, 0xF640u, 0x7000u, (void *)vp_og3k_stub_s3_w,      VP_OG3K_BIT_48,                   0u },
    { 0x066DF8E6u, 0xF640u, 0x7000u, (void *)vp_og3k_stub_s4_w,      VP_OG3K_BIT_48,                   0u },
    /* 59.94p / 50.00p C4K-slot 03_program sites */
    { 0x0653D232u, 0xF241u, 0x0020u, (void *)vp_og3k_stub_c4k_crop,  VP_OG3K_BIT_C4K,                  0u },
    { 0x0653D5E8u, 0xF640u, 0x4260u, (void *)vp_og3k_stub_c4k_crop_h,VP_OG3K_BIT_C4K,                  0u },
    { 0x0653D2AEu, 0xF241u, 0x0600u, (void *)vp_og3k_stub_c4k_w2ae,  VP_OG3K_BIT_C4K,                  0u },
    { 0x0653D95Eu, 0xF240u, 0x4440u, (void *)vp_og3k_stub_c4k_lvh,   VP_OG3K_BIT_C4K,                  0u },
    { 0x0656E05Eu, 0xF241u, 0x0000u, (void *)vp_og3k_stub_s3_c4k_w,  VP_OG3K_BIT_C4K,                  0u },
    { 0x066DF93Eu, 0xF241u, 0x0000u, (void *)vp_og3k_stub_s4_c4k_w,  VP_OG3K_BIT_C4K,                  0u },
    { 0x06794F36u, 0xF241u, 0x0400u, (void *)vp_og3k_stub_sel_c4k_w, VP_OG3K_BIT_C4K,                  0u },
    /* 07_postboot3 VCL sites (verified + self-healed on lazy load/reload) */
    { 0x077C1820u, 0xF240u, 0x4238u, (void *)vp_og3k_stub_vcl_wh,    VP_OG3K_BIT_48 | VP_OG3K_BIT_C4K, 1u },
    { 0x077C20E4u, 0xF241u, 0x0100u, (void *)vp_og3k_stub_vcl_c4k_w, VP_OG3K_BIT_C4K,                  1u },
};

/* Naked LiveView 3:2 aspect hook @ 0x0679FA9A (stock: 2de9 f041 = push.w {r4-r8, lr})
 * With Issue #123 still-photo guard: ONLY switches 16:9/17:9 -> 3:2 when in Video dial (0x0B397588 bit2 == 1)! */
static __attribute__((naked, noinline)) void pvid_og3k_lv_aspect_tramp(void) {
    __asm__ volatile(
        ".syntax unified\n\t"
        "push  {r0, r2, r3, lr}\n\t"
        "ldr   r3, 1f\n\t"
        "ldr   r3, [r3]\n\t"          /* s_og3k_mask */
        "cbz   r3, 8f\n\t"
        "ldr   r3, 2f\n\t"          /* 0x0B397588 bit2: Video dial only (Issue #123!) */
        "ldr   r3, [r3]\n\t"
        "tst   r3, #4\n\t"
        "beq   8f\n\t"
        "ldr   r3, 3f\n\t"          /* 0x08A9288C >> 12 == 1 (LiveView) */
        "ldrh  r3, [r3]\n\t"
        "lsrs  r3, r3, #12\n\t"
        "cmp   r3, #1\n\t"
        "bne   8f\n\t"
        "ldr   r3, 4f\n\t"          /* 0x00090010 (16:9) */
        "cmp   r1, r3\n\t"
        "beq   5f\n\t"
        "ldr   r3, 6f\n\t"          /* 0x00870100 (17:9) */
        "cmp   r1, r3\n\t"
        "bne   8f\n\t"
        "5:\n\t"
        "bl    vp_og3k_eff_qid\n\t"
        "cbz   r0, 8f\n\t"
        "ldr   r1, 7f\n\t"          /* 0x00020003 (3:2 Open Gate) */
        "8:\n\t"
        "pop   {r0, r2, r3, lr}\n\t"
        "push.w {r4, r5, r6, r7, r8, lr}\n\t"
        "ldr.w pc, 9f\n\t"
        ".balign 4\n\t"
        "1: .word s_og3k_mask\n\t"
        "2: .word 0x0B397588\n\t"
        "3: .word 0x08A9288C\n\t"
        "4: .word 0x00090010\n\t"
        "6: .word 0x00870100\n\t"
        "7: .word 0x00020003\n\t"
        "9: .word 0x0679FA9F\n\t"
    );
}

static int pvid_og3k_encode_bw(uint32_t pc, uint32_t target, uint16_t *out_hw1, uint16_t *out_hw2) {
    int32_t diff = (int32_t)((target & ~1u) - (pc + 4u));
    if (diff < -16777216 || diff > 16777214 || (((uint32_t)diff & 1u) != 0u))
        return 0;
    uint32_t S     = ((uint32_t)diff >> 24u) & 1u;
    uint32_t I1    = ((uint32_t)diff >> 23u) & 1u;
    uint32_t I2    = ((uint32_t)diff >> 22u) & 1u;
    uint32_t imm10 = ((uint32_t)diff >> 12u) & 0x3FFu;
    uint32_t imm11 = ((uint32_t)diff >> 1u)  & 0x7FFu;
    uint32_t J1    = ((~I1) ^ S) & 1u;
    uint32_t J2    = ((~I2) ^ S) & 1u;
    *out_hw1 = (uint16_t)(0xF000u | (S << 10u) | imm10);
    *out_hw2 = (uint16_t)(0x9000u | (J1 << 13u) | (J2 << 11u) | imm11);
    return 1;
}

static void pvid_og3k_write_u32(const S5CoreApi *api, uint32_t va, uint32_t val) {
    if (mod_addr_is_redline(va, 4u)) return;
    if (mod_read_u32(va) == val) return;
    mod_write_u32_dual(va, val);
    api->dcache_clean_inv(va & ~3u, 4u);
}

static void pvid_og3k_write_u16(const S5CoreApi *api, uint32_t va, uint16_t val, int sync_i) {
    if (mod_addr_is_redline(va, 2u)) return;
    if (mod_read_u16(va) == val) return;
    mod_write_u16_dual(va, val);
    api->dcache_clean_inv(va & ~3u, 4u);
    if (sync_i) mod_sync_icache(va & ~3u, 4u);
}

static void pvid_og3k_write_insn4(const S5CoreApi *api, uint32_t va, uint16_t hw1, uint16_t hw2) {
    if (mod_addr_is_redline(va, 4u)) return;
    if (mod_read_u16(va) == hw1 && mod_read_u16(va + 2u) == hw2) return;
    uint32_t packed = ((uint32_t)hw2 << 16u) | (uint32_t)hw1;
    mod_write_u32_dual(va, packed);
    api->dcache_clean_inv(va & ~3u, 8u);
    mod_sync_icache(va & ~3u, 8u);
}

static int pvid_og3k_prefill_tables(const S5CoreApi *api) {
    if (g_og3k_tables_ready) return 1;
    const volatile uint32_t *src_dir1 = (const volatile uint32_t *)(uintptr_t)VP_OG3K_STOCK_DIR1_VA;
    const volatile uint32_t *src_pdir = (const volatile uint32_t *)(uintptr_t)VP_HFR_STOCK_PAL_DIR1_VA;
    const volatile uint32_t *src_tg   = (const volatile uint32_t *)(uintptr_t)VP_OG3K_STOCK_TG_BASE_VA;
    if (src_dir1[0] != 41u || src_dir1[1] != 0x11u) return 0;
    if (src_tg[0x2B0u / 4u] != VP_OG3K_STOCK_TG_BASE_VA) return 0;

    for (uint32_t i = 0u; i < VP_OG3K_STOCK_DIR1_CNT; ++i)
        for (uint32_t j = 0u; j < 5u; ++j)
            g_og3k_dir1_tbl[i][j] = src_dir1[i * 5u + j];
    /* 3K OG 48.00p binned sensor modes (0x62 / 0x92) */
    g_og3k_dir1_tbl[39][0] = 0x00000062u; g_og3k_dir1_tbl[39][1] = 0x00000011u;
    g_og3k_dir1_tbl[39][2] = 0x00000022u; g_og3k_dir1_tbl[39][3] = 0x00000030u;
    g_og3k_dir1_tbl[39][4] = 0x08AABE9Fu;

    g_og3k_dir1_tbl[40][0] = 0x00000092u; g_og3k_dir1_tbl[40][1] = 0x00000011u;
    g_og3k_dir1_tbl[40][2] = 0x00000042u; g_og3k_dir1_tbl[40][3] = 0x00000030u;
    g_og3k_dir1_tbl[40][4] = 0x08AABF65u;

    /* Native Full-Frame FHD 119.88p sensor modes (0x0E / 0x5E / 0x8E -> IMX410 a=16, b=73 [TG mode 0x10], c=120) */
    g_og3k_dir1_tbl[41][0] = 0x0000000Eu; g_og3k_dir1_tbl[41][1] = 16u;
    g_og3k_dir1_tbl[41][2] = 73u;         g_og3k_dir1_tbl[41][3] = 120u;
    g_og3k_dir1_tbl[41][4] = 0x08AABE1Bu;

    g_og3k_dir1_tbl[42][0] = 0x0000005Eu; g_og3k_dir1_tbl[42][1] = 16u;
    g_og3k_dir1_tbl[42][2] = 73u;         g_og3k_dir1_tbl[42][3] = 120u;
    g_og3k_dir1_tbl[42][4] = 0x08AABEC0u;

    g_og3k_dir1_tbl[43][0] = 0x0000008Eu; g_og3k_dir1_tbl[43][1] = 16u;
    g_og3k_dir1_tbl[43][2] = 73u;         g_og3k_dir1_tbl[43][3] = 120u;
    g_og3k_dir1_tbl[43][4] = 0x08AABF86u;

    /* Cloned PAL DIR1 (22 stock + 3 Full-Frame FHD 100.00p modes 0x0E/0x5E/0x8E -> a=16, b=73, c=100) */
    for (uint32_t i = 0u; i < VP_HFR_STOCK_PAL_DIR1_CNT; ++i)
        for (uint32_t j = 0u; j < 5u; ++j)
            g_hfr_pal_dir1_tbl[i][j] = src_pdir[i * 5u + j];
    g_hfr_pal_dir1_tbl[22][0] = 0x0000000Eu; g_hfr_pal_dir1_tbl[22][1] = 16u;
    g_hfr_pal_dir1_tbl[22][2] = 73u;         g_hfr_pal_dir1_tbl[22][3] = 100u;
    g_hfr_pal_dir1_tbl[22][4] = 0x08AABE1Bu;

    g_hfr_pal_dir1_tbl[23][0] = 0x0000005Eu; g_hfr_pal_dir1_tbl[23][1] = 16u;
    g_hfr_pal_dir1_tbl[23][2] = 73u;         g_hfr_pal_dir1_tbl[23][3] = 100u;
    g_hfr_pal_dir1_tbl[23][4] = 0x08AABEC0u;

    g_hfr_pal_dir1_tbl[24][0] = 0x0000008Eu; g_hfr_pal_dir1_tbl[24][1] = 16u;
    g_hfr_pal_dir1_tbl[24][2] = 73u;         g_hfr_pal_dir1_tbl[24][3] = 100u;
    g_hfr_pal_dir1_tbl[24][4] = 0x08AABF86u;

    for (uint32_t i = 0u; i < (VP_OG3K_STOCK_TG_SIZE / 4u); ++i)
        g_og3k_tg48_tbl[i] = src_tg[i];
    g_og3k_tg48_tbl[0x150u / 4u] = 0x00000030u; /* 48 fps */
    g_og3k_tg48_tbl[0x174u / 4u] = 0x00000546u; /* 1350 */
    g_og3k_tg48_tbl[0x298u / 4u] = 0x02710271u; /* 625 | (625 << 16) */
    g_og3k_tg48_tbl[0x29Cu / 4u] = 0x00000A8Cu; /* 2700 */
    g_og3k_tg48_tbl[0x2B0u / 4u] = (uint32_t)(uintptr_t)&g_og3k_tg48_tbl[0];

    api->dcache_clean_inv((uint32_t)(uintptr_t)g_og3k_dir1_tbl, sizeof(g_og3k_dir1_tbl));
    api->dcache_clean_inv((uint32_t)(uintptr_t)g_hfr_pal_dir1_tbl, sizeof(g_hfr_pal_dir1_tbl));
    api->dcache_clean_inv((uint32_t)(uintptr_t)g_og3k_tg48_tbl, sizeof(g_og3k_tg48_tbl));
    g_og3k_tables_ready = 1u;
    return 1;
}

/* Unified SMP-safe NTSC + PAL DIR1 table manager for BOTH 3K OG 48p and FHD 119.88p/100.00p w/ audio */
static void pvid_dir1_sync(const S5CoreApi *api, int need_ntsc_ext, int need_pal_ext) {
    if (!need_ntsc_ext && !need_pal_ext) {
        if (!g_hfr_dir1_active) return;
        pvid_og3k_write_u32(api, 0x06FB077Cu, VP_OG3K_STOCK_DIR1_CNT);
        __asm__ volatile("dsb sy" ::: "memory");
        pvid_og3k_write_u32(api, 0x06FB0778u, VP_OG3K_STOCK_DIR1_VA);
        pvid_og3k_write_u32(api, 0x06FB0784u, VP_HFR_STOCK_PAL_DIR1_CNT);
        __asm__ volatile("dsb sy" ::: "memory");
        pvid_og3k_write_u32(api, 0x06FB0780u, VP_HFR_STOCK_PAL_DIR1_VA);
        g_hfr_dir1_active = 0u;
        return;
    }
    if (!pvid_og3k_prefill_tables(api)) return;
    uint32_t my_ndir = (uint32_t)(uintptr_t)&g_og3k_dir1_tbl[0][0];
    uint32_t my_pdir = (uint32_t)(uintptr_t)&g_hfr_pal_dir1_tbl[0][0];
    if (need_ntsc_ext) {
        pvid_og3k_write_u32(api, 0x06FB0778u, my_ndir);
        __asm__ volatile("dsb sy" ::: "memory");
        pvid_og3k_write_u32(api, 0x06FB077Cu, VP_OG3K_NEW_DIR1_CNT);
    } else {
        pvid_og3k_write_u32(api, 0x06FB077Cu, VP_OG3K_STOCK_DIR1_CNT);
        __asm__ volatile("dsb sy" ::: "memory");
        pvid_og3k_write_u32(api, 0x06FB0778u, VP_OG3K_STOCK_DIR1_VA);
    }
    if (need_pal_ext) {
        pvid_og3k_write_u32(api, 0x06FB0780u, my_pdir);
        __asm__ volatile("dsb sy" ::: "memory");
        pvid_og3k_write_u32(api, 0x06FB0784u, VP_HFR_NEW_PAL_DIR1_CNT);
    } else {
        pvid_og3k_write_u32(api, 0x06FB0784u, VP_HFR_STOCK_PAL_DIR1_CNT);
        __asm__ volatile("dsb sy" ::: "memory");
        pvid_og3k_write_u32(api, 0x06FB0780u, VP_HFR_STOCK_PAL_DIR1_VA);
    }
    g_hfr_dir1_active = 1u;
}

static int pvid_og3k_verify_p3(void) {
    if (g_og3k_p3_ok) return 1;
    uint32_t d1p = mod_read_u32(0x06FB0778u);
    uint32_t d1c = mod_read_u32(0x06FB077Cu);
    uint32_t my_d1 = (uint32_t)(uintptr_t)&g_og3k_dir1_tbl[0][0];
    if ((d1p != VP_OG3K_STOCK_DIR1_VA && d1p != my_d1) ||
        (d1c != VP_OG3K_STOCK_DIR1_CNT && d1c != VP_OG3K_NEW_DIR1_CNT))
        return 0;
    uint32_t w48 = mod_read_u32(0x06A09150u);
    if (w48 != 3840u && w48 != 2880u) return 0;
    g_og3k_p3_ok = 1u;
    return 1;
}

static int pvid_og3k_verify_pb3(void) {
    uint16_t f = mod_read_u16(VP_OG3K_PB3_FPS_ADMIT_VA);
    if (f != VP_OG3K_PB3_FPS_STOCK && f != VP_OG3K_PB3_FPS_PATCH) return 0;
    uint16_t h1 = mod_read_u16(0x077C1820u);
    if (h1 != 0xF240u && (h1 & 0xF800u) != 0xF000u) return 0;
    return 1;
}

static int pvid_og3k_t4_matches(uint32_t va, const char *s1, const char *s2) {
    int m1 = 1, m2 = 1;
    for (uint32_t i = 0u; i < 24u; ++i) {
        uint16_t c = mod_read_u16(va + i * 2u);
        if (m1) {
            uint16_t e1 = (uint16_t)(uint8_t)s1[i];
            if (c != e1) m1 = 0; else if (e1 == 0u) return 1;
        }
        if (m2) {
            uint16_t e2 = (uint16_t)(uint8_t)s2[i];
            if (c != e2) m2 = 0; else if (e2 == 0u) return 1;
        }
        if (!m1 && !m2) return 0;
    }
    return 0;
}

static void pvid_og3k_t4_write(const S5CoreApi *api, uint32_t va, const char *stk, const char *nw, int apply) {
    if (!pvid_og3k_t4_matches(va, stk, nw)) return;
    const char *src = apply ? nw : stk;
    int dirty = 0;
    for (uint32_t i = 0u; i < 24u; ++i) {
        uint16_t v = (uint16_t)(uint8_t)src[i];
        if (mod_read_u16(va + i * 2u) != v) {
            mod_write_u16_dual(va + i * 2u, v);
            dirty = 1;
        }
        if (v == 0u) break;
    }
    if (dirty) api->dcache_clean_inv(va & ~3u, 52u);
}

static void pvid_og3k_sync_pb1(const S5CoreApi *api, uint8_t mask) {
    static const char k48s[] = "3840x2160(16:9),47.95p";
    static const char k48n[] = "2880x1920(3:2),48.00p";
    static const char k60s[] = "4096x2160(17:9),59.94p";
    static const char k60n[] = "2880x1920(3:2),59.94p";
    static const char k50s[] = "4096x2160(17:9),50.00p";
    static const char k50n[] = "2880x1920(3:2),50.00p";
    pvid_og3k_t4_write(api, VP_OG3K_T4_OG48_VA, k48s, k48n, (mask & VP_OG3K_BIT_48) != 0u);
    pvid_og3k_t4_write(api, VP_OG3K_T4_OG60_VA, k60s, k60n, (mask & VP_OG3K_BIT_60) != 0u);
    pvid_og3k_t4_write(api, VP_OG3K_T4_OG50_VA, k50s, k50n, (mask & VP_OG3K_BIT_50) != 0u);
}

static void pvid_og3k_sync_pb3(const S5CoreApi *api, uint8_t mask) {
    if (!pvid_og3k_verify_pb3()) return;
    pvid_og3k_write_u16(api, VP_OG3K_PB3_FPS_ADMIT_VA,
                        (mask & VP_OG3K_BIT_48) ? VP_OG3K_PB3_FPS_PATCH : VP_OG3K_PB3_FPS_STOCK, 1);
    uint32_t nd = (uint32_t)(sizeof(k_og3k_detours) / sizeof(k_og3k_detours[0]));
    for (uint32_t i = 0u; i < nd; ++i) {
        if (!k_og3k_detours[i].is_pb3) continue;
        if ((mask & k_og3k_detours[i].req_mask) != 0u) {
            uint16_t b1 = 0u, b2 = 0u;
            if (pvid_og3k_encode_bw(k_og3k_detours[i].addr,
                                    (uint32_t)(uintptr_t)k_og3k_detours[i].stub_fn, &b1, &b2))
                pvid_og3k_write_insn4(api, k_og3k_detours[i].addr, b1, b2);
        } else {
            pvid_og3k_write_insn4(api, k_og3k_detours[i].addr,
                                  k_og3k_detours[i].stock_hw1, k_og3k_detours[i].stock_hw2);
        }
    }
}

static uint8_t pvid_og3k_want_mask(uint8_t mode) {
    if (mode == VP_OG3K_OFF || !pvid_og3k_verify_p3()) return 0u;
    int is_pal = (*(const volatile uint8_t *)(uintptr_t)VP_ADDR_SYS_FREQ_PAL == 1u) ? 1 : 0;
    if (is_pal)
        return (mode == VP_OG3K_60P50P || mode == VP_OG3K_ALL) ? (uint8_t)VP_OG3K_BIT_50 : 0u;
    uint8_t m = 0u;
    if (mode == VP_OG3K_48P || mode == VP_OG3K_ALL)    m |= (uint8_t)VP_OG3K_BIT_48;
    if (mode == VP_OG3K_60P50P || mode == VP_OG3K_ALL) m |= (uint8_t)VP_OG3K_BIT_60;
    return m;
}

static void pvid_og3k_sync(const S5CoreApi *api, uint8_t mode) {
    g_og3k_mode_cfg = mode;
    uint8_t want = pvid_og3k_want_mask(mode);
    if ((want & VP_OG3K_BIT_48) != 0u && !pvid_og3k_prefill_tables(api))
        want &= (uint8_t)~VP_OG3K_BIT_48;
    if (want == 0u && !g_og3k_ever_touched) {
        s_og3k_mask = 0u;
        g_og3k_active_mask = 0u;
        return;
    }
    if (want != 0u) g_og3k_ever_touched = 1u;

    s_og3k_mask = (uint32_t)want;
    __asm__ volatile("dsb sy" ::: "memory");

    int w48 = (want & VP_OG3K_BIT_48) ? 1 : 0;
    int w60 = (want & VP_OG3K_BIT_60) ? 1 : 0;
    int w50 = (want & VP_OG3K_BIT_50) ? 1 : 0;

    /* 1. 03_program u16 (skip indices 0..4 which p_vid.c handles via k_ntsc_admit_5) */
    uint32_t n16 = (uint32_t)(sizeof(k_og48_u16) / sizeof(k_og48_u16[0]));
    for (uint32_t i = 5u; i < n16; ++i) {
        uint16_t tgt = w48 ? k_og48_u16[i].patch_val : k_og48_u16[i].stock_val;
        uint16_t cur = mod_read_u16(k_og48_u16[i].addr);
        if (cur == k_og48_u16[i].stock_val || cur == k_og48_u16[i].patch_val)
            pvid_og3k_write_u16(api, k_og48_u16[i].addr, tgt, 1);
    }
    /* SMP-safe TG48 pointer updates (DIR1 NTSC/PAL ptr+cnt managed by pvid_dir1_sync!) */
    uint32_t my_tg48 = (uint32_t)(uintptr_t)&g_og3k_tg48_tbl[0] + 0x290u;
    if (w48) {
        pvid_og3k_write_u32(api, 0x06FC0490u, my_tg48);
        __asm__ volatile("dsb sy" ::: "memory");
        pvid_og3k_write_u32(api, 0x06FC0488u, 0x00000007u);
    } else {
        pvid_og3k_write_u32(api, 0x06FC0488u, 0x0000000Eu);
        __asm__ volatile("dsb sy" ::: "memory");
        pvid_og3k_write_u32(api, 0x06FC0490u, VP_OG3K_STOCK_TG48_ENTRY_VA);
    }

    for (uint32_t i = 0u; i < (uint32_t)(sizeof(k_og48_u32) / sizeof(k_og48_u32[0])); ++i) {
        uint32_t cur = mod_read_u32(k_og48_u32[i].addr);
        if (cur == k_og48_u32[i].stock_val || cur == k_og48_u32[i].patch_val)
            pvid_og3k_write_u32(api, k_og48_u32[i].addr, w48 ? k_og48_u32[i].patch_val : k_og48_u32[i].stock_val);
    }
    for (uint32_t i = 0u; i < (uint32_t)(sizeof(k_og60_u32) / sizeof(k_og60_u32[0])); ++i) {
        uint32_t cur = mod_read_u32(k_og60_u32[i].addr);
        if (cur == k_og60_u32[i].stock_val || cur == k_og60_u32[i].patch_val)
            pvid_og3k_write_u32(api, k_og60_u32[i].addr, w60 ? k_og60_u32[i].patch_val : k_og60_u32[i].stock_val);
    }
    for (uint32_t i = 0u; i < (uint32_t)(sizeof(k_og50_u32) / sizeof(k_og50_u32[0])); ++i) {
        uint32_t cur = mod_read_u32(k_og50_u32[i].addr);
        if (cur == k_og50_u32[i].stock_val || cur == k_og50_u32[i].patch_val)
            pvid_og3k_write_u32(api, k_og50_u32[i].addr, w50 ? k_og50_u32[i].patch_val : k_og50_u32[i].stock_val);
    }
    for (uint32_t i = 0u; i < (uint32_t)(sizeof(k_og50_u16) / sizeof(k_og50_u16[0])); ++i) {
        uint16_t cur = mod_read_u16(k_og50_u16[i].addr);
        if (cur == k_og50_u16[i].stock_val || cur == k_og50_u16[i].patch_val)
            pvid_og3k_write_u16(api, k_og50_u16[i].addr, w50 ? k_og50_u16[i].patch_val : k_og50_u16[i].stock_val, 0);
    }

    /* 2. 03_program mid-function B.W detours */
    uint32_t nd = (uint32_t)(sizeof(k_og3k_detours) / sizeof(k_og3k_detours[0]));
    for (uint32_t i = 0u; i < nd; ++i) {
        if (k_og3k_detours[i].is_pb3) continue;
        if ((want & k_og3k_detours[i].req_mask) != 0u) {
            uint16_t b1 = 0u, b2 = 0u;
            if (pvid_og3k_encode_bw(k_og3k_detours[i].addr,
                                    (uint32_t)(uintptr_t)k_og3k_detours[i].stub_fn, &b1, &b2))
                pvid_og3k_write_insn4(api, k_og3k_detours[i].addr, b1, b2);
        } else {
            pvid_og3k_write_insn4(api, k_og3k_detours[i].addr,
                                  k_og3k_detours[i].stock_hw1, k_og3k_detours[i].stock_hw2);
        }
    }

    /* 3. LiveView 3:2 aspect hook @ 0x0679FA9A (stock: 0xE92D 0x41F0) */
    if (want != 0u) {
        uint16_t b1 = 0u, b2 = 0u;
        if (pvid_og3k_encode_bw(VA_VP_OG3K_LV_ASPECT, (uint32_t)(uintptr_t)pvid_og3k_lv_aspect_tramp, &b1, &b2)) {
            pvid_og3k_write_insn4(api, VA_VP_OG3K_LV_ASPECT, b1, b2);
            g_og3k_lv_hooked = 1u;
        }
    } else if (g_og3k_lv_hooked) {
        pvid_og3k_write_insn4(api, VA_VP_OG3K_LV_ASPECT, 0xE92Du, 0x41F0u);
        g_og3k_lv_hooked = 0u;
    }

    /* 4. 07_postboot3 + 05_postboot1 T4 display strings */
    pvid_og3k_sync_pb3(api, want);
    pvid_og3k_sync_pb1(api, want);
    g_og3k_active_mask = want;
}

static void pvid_og3k_rollback(const S5CoreApi *api) {
    pvid_og3k_sync(api, VP_OG3K_OFF);
}

static void pvid_og3k_heal_tick(const S5CoreApi *api) {
    if (g_og3k_mode_cfg == VP_OG3K_OFF || !g_og3k_p3_ok) return;
    uint8_t want = pvid_og3k_want_mask(g_og3k_mode_cfg);
    if (want != g_og3k_active_mask) {
        pvid_og3k_sync(api, g_og3k_mode_cfg);
        return;
    }
    if (want == 0u) return;
    /* Self-heal lazily reloaded PB3 or PB1 T4 strings */
    if (((want & VP_OG3K_BIT_48) && mod_read_u16(VP_OG3K_PB3_FPS_ADMIT_VA) == VP_OG3K_PB3_FPS_STOCK) ||
        (mod_read_u16(0x077C1820u) == 0xF240u && mod_read_u16(0x077C1822u) == 0x4238u))
        pvid_og3k_sync_pb3(api, want);
    if (((want & VP_OG3K_BIT_48) && mod_read_u16(VP_OG3K_T4_OG48_VA) == (uint16_t)'3') ||
        ((want & VP_OG3K_BIT_60) && mod_read_u16(VP_OG3K_T4_OG60_VA) == (uint16_t)'4') ||
        ((want & VP_OG3K_BIT_50) && mod_read_u16(VP_OG3K_T4_OG50_VA) == (uint16_t)'4'))
        pvid_og3k_sync_pb1(api, want);
}

#endif /* P_VID_OG3K_H */
