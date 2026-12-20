// RULES-ACTIVE-GLOBAL
/* S5_FLASH.S5P — Independent Flash Optimization Plugin (Slot 0x071BC000, max 64 KB)
 *
 * v1.2.0 Hardened Clean-C Rewrite:
 *  - ZERO writes to 0x86378000..0x86378900 (eliminates legacy redline cave writes completely!).
 *    All trampolines, callbacks, and state reside strictly inside S5_FLASH.S5P (0x071BC000).
 *  - ZERO writes to 0x0F000000..0x0F9FFFFF (20_osdover.bin).
 *  - 1. TTL Pre-Flash Lag Optimizer (ADAPTIVE v4.5 / SAFE-SINGLE / STOCK-OPT)
 *       + 144-zone ambient brightness scan, bounce/Dv APEX math, G0..G4 HW stability gates
 *       + Dynamic SYMMETRIC HSS guard (pauses TTL on HSS ON, auto-re-arms on HSS OFF!)
 *       + Issue #133 notice: turn OFF TTL Opt during HSS or incompatible 3rd-party pre-flash units.
 *  - 2. FLASH120 (Mode 1: Auto EVF120 when flash mounted; Mode 2: Lock EVF120)
 *       + Tear-free 3-step 0xE000 staged hook @ 0x06805A5E
 *       + 0x06664348 DFD 120fps->non-DFD short-circuit lockup fix
 *       + Restores FLASH_REQ_SLOTS_VA[0] = 1u cleanly on rollback.
 *  - 3. MBURST v1.4 (pure-C 8-hook Manual-Flash H-Burst) + TTL Fast Burst (mode 2)
 *       + Shot-1 TTL power byte caching + SP804 down-counter timeout + UART3 poll suppression
 *       + Automatic HSS & wireless RC bypass.
 *  - 4. Opt-in Fn2 Ambient Exposure Preview (default OFF via S5V12ExtState.flash_fn2_preview).
 */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/s5_shared_state.h"

#define MOD_ID_P_FL_TTL      41u
#define MOD_ID_P_FL_F120     42u
#define MOD_ID_P_FL_MBURST   43u
#define MOD_ID_P_FL_TTLBST   44u
#define MOD_ID_P_FL_FN2      47u

/* Module 1: TTL Flash Delay Optimizer (all strictly outside redline) */
#define VA_TTL_MIN_CLAMP     0x064C9034u /* u16: 0xD200 -> 0xE000 */
#define VA_TTL_CUSTOM_CBZ    0x064C90C8u /* u16: 0xB110 -> 0xBF00 */
#define VA_TTL_PF_MOVW       0x064C90CAu /* u32: movw r0, #280 -> bl ttl_get_pf_pwr_tramp */
#define VA_TTL_SINGLE_CBZ    0x064C90EEu /* u16: 0xB100 -> 0xBF00 */
#define VA_TTL_OUT6_ENTRY_BL 0x064C923Eu /* bl 0x0671F7D6 */
#define VA_TTL_DECIDE_BL     0x064C9254u /* bl 0x066F6B0E */
#define VA_TTL_OUT6_CMT_BL   0x064C9346u /* bl 0x066F6B0E */
#define VA_TTL_AE_READY_BL   0x064C93B6u /* bl 0x066F6A4E */
#define VA_TTL_SUB3_SKIP     0x064C9604u /* 4B -> b.w ttl_stub_sub3_tramp */
#define VA_TTL_MERGE_OUT34   0x064C98F6u /* u16: 0xB138 -> 0xE007 */

#define VA_TTL_PF_TGT_ORIG   0x0671F7D6u
#define VA_TTL_AE_CALC_ORIG  0x066F6B0Eu
#define VA_TTL_AE_RDY_ORIG   0x066F6A4Eu

#define ADDR_SENSOR_MODE     0x08AAC218u /* +0 req, +4 act */
#define ADDR_SL_AE_BASE      0x08B44272u /* +0 sl_tv, +0x36 sl_sv */
#define ADDR_ACT_AE_BASE     0x08B44746u /* +0 act_av, +4 act_tv, +6 act_sv */
#define ADDR_FOCUS_DIST      0x08B46B54u /* s32 mm */
#define ADDR_LENS_MOUNTED    0x090C66D4u /* u8 */

/* Module 2: FLASH120 / Sensor Frame-Rate Policy */
#define VA_FLASH120_HOOK     0x06805A5Eu /* strb.w r0, [r4, #0x1a2] = 0x01A2F884 */
#define VA_F120_DFD_EXIT_BL  0x06664348u /* bl 0x066642CC */
#define VA_F120_DFD_EXIT_TGT 0x066642CCu
#define TTL_TBL0_VA          0x06FAF7F8u
#define TTL_TBL18_VA         0x06FAF8E8u
#define FLASH_ARB_CTX_VA     0x08AABA20u
#define FLASH_ARB_STATE_VA   0x08AABA34u
#define FLASH_REQ_SLOTS_VA   0x08AABA48u
#define ADDR_UI_FLASH_CMD    0x08CC1824u /* u16: low byte > 4 when external flash mounted & ON */
#define ADDR_CUR_FPS_CODE    0x08AB1708u /* 0x0A=120fps, 0x08=60fps */
#define ADDR_DFD_CTRL        0x08AB17A4u

/* Module 3: MBURST v1.4 + TTL Fast Burst */
#define VA_MB_CAPMODE_1      0x06819028u /* bl 0x06844256 */
#define VA_MB_CAPMODE_2      0x066A29B4u /* bl 0x06844256 */
#define VA_MB_CAPMODE_TGT    0x06844256u
#define VA_MB_UPPER_GATE     0x066A28F0u /* bl 0x066B1816 */
#define VA_MB_UPPER_TGT      0x066B1816u
#define VA_MB_BURST_LV_GATE  0x067207F4u /* bl 0x06514008 */
#define VA_MB_BURST_LV_TGT   0x06514008u
#define VA_MB_LV_GATE        0x06720C46u /* bl 0x06734A10 */
#define VA_MB_SEQ_SKIP       0x066D1B92u /* bl 0x06734A10 */
#define VA_MB_OVERLAP_SKIP   0x067363DEu /* bl 0x06734A10 */
#define VA_MB_LV_TGT         0x06734A10u
#define VA_MB_ARM_HOOK       0x06710F66u /* bl 0x067708C6 */
#define VA_MB_ARM_TGT        0x067708C6u

#define FLASH_UART3_POLL_BL  0x064C63F8u /* bl 0x064D0F72 */
#define FLASH_UART3_POLL_TGT 0x064D0F72u
#define FN_TB_UART_TX_CMD03  0x064D189Bu
#define FN_TB_UART_TX_CMD0A  0x064D18D7u
#define FN_TB_HW_CLOCK       0x066C19E3u

#define ADDR_MB_FL_BASE      0x08B441ECu /* +0x22B mode(0=TTL,3=M), +0x231 done, +0x232 arm, +0x233 rdy, +0x597 exif */
#define ADDR_MB_DIAG_HNDL    0x08C9AA98u /* u16: 0x000B=TTL, 0x000C=M */
#define ADDR_MB_FIRE_CFG     0x090C4B54u /* +0x06 hss_flag, +0x18 pulse */
#define FLASH_HSS_FLAG_VA    (ADDR_MB_FIRE_CFG + 0x06u)
#define FLASH_TTL_PWR_BYTE   0x090C5233u
#define ADDR_TB_HOTSHOE      0x090C51E8u /* +0x12 cap bits, +0x15 RC bits */
#define ADDR_TB_DRIVE_MODE   0x08CC1830u /* 1/2/6=Mech Burst */
#define FLASH_BURST_ACT_VA   0x08AA6DC8u
#define ADDR_TB_CAP_SEQ_ST   0x08AAC2E4u /* 3=idle LV */
#define ADDR_TB_BURST_LV_MD  0x08AB1860u /* 2=no-LV H-burst */
#define ADDR_TB_UART_CTRL    0x08AB1110u /* +0 rx_state(2=busy), +1 link(2=ready) */
#define TB_LOCK_TIMEOUT_TK   1350000u    /* ~800 ms @ 1.6875 MHz SP804 down-counter */

/* Module 4: Opt-in Fn2 Ambient Exposure Preview (default OFF) */
#define VA_FN2_SETTINGS_HOOK 0x06805A4Cu /* ldrb.w r0, [r5, #0xa84] = 0x0A84F895 */
#define ADDR_FN2_KEY         0x08AA82C2u /* u16: !=0 while Fn2 held */
#define ADDR_FN2_FLASH_EN    0x08B44356u /* u8 */
#define ADDR_FN2_PKT_BASE    0x08AC7FA8u /* +4 = mode */

typedef struct {
    uint16_t pf_pwr;          /* offset 0: read directly by ttl_get_pf_pwr_tramp! */
    uint8_t  skip_ae;
    uint8_t  tier;
    uint8_t  bounce_report;
    uint8_t  use_focus_dist;
    uint8_t  hw_fail;
    uint8_t  pad;
    uint32_t amb_thresh;
    uint16_t bright_min;
    uint16_t pf_fallback;
    uint16_t pf_low;
    uint16_t pf_mid;
    uint16_t pf_high;
    uint16_t last_amb_max;
    uint8_t  last_bright;
    uint8_t  pad2;
    uint32_t hits;
} TtlRtState;

static volatile TtlRtState g_ttl __asm__("s5fl_ttl_sym") __attribute__((used)) = {
    280u, 0u, 0u, 1u, 1u, 0u, 0u, 38000u, 6u, 280u, 271u, 192u, 135u, 0u, 0u, 0u, 0u
};

static const S5CoreApi *g_fl_api = 0;
static uint8_t  g_fl_ttl_mode     = 0u;
static uint8_t  g_fl_ttl_compat   = 0u;
static uint8_t  g_fl_ttl_patched  = 0u;
static uint8_t  g_fl_f120_mode    = 0u;
static uint8_t  g_fl_f120_staged  = 0u;
static uint8_t  g_fl_req0_saved   = 0u;
static uint32_t g_fl_req0_orig    = 1u;
static uint8_t  g_fl_mburst_mode  = 0u;
static uint8_t  g_fl_fn2_en       = 0u;
static uint8_t  g_fl_fn2_staged   = 0u;
static uint8_t  g_fl_hss_tripped  = 0u;
static uint32_t g_fl_hits         = 0u;
static uint32_t g_fl_dfd_exits    = 0u;
static uint32_t g_fl_fn2_hits     = 0u;

/* TTL Fast Burst state */
static uint8_t  g_tb_locked       = 0u;
static uint8_t  g_tb_pwr_byte     = 0u;
static uint8_t  g_tb_cap_b0       = 0u;
static uint32_t g_tb_last_ts      = 0u;
static uint32_t g_tb_tx_hits      = 0u;

/* ---- Helpers ---- */
static inline uint32_t fl_movw_r0(uint16_t imm) {
    uint32_t imm4 = (imm >> 12) & 0xFu;
    uint32_t i    = (imm >> 11) & 1u;
    uint32_t imm3 = (imm >> 8)  & 0x7u;
    uint32_t imm8 = imm & 0xFFu;
    return (0xF240u | (i << 10) | imm4) | (((imm3 << 12) | imm8) << 16);
}

static inline int fl_is_movw_r0(uint32_t insn) {
    return (((insn & 0xFBF0u) == 0xF240u) && (((insn >> 16) & 0x8F00u) == 0u));
}

static inline uint32_t fl_rd32_aligned(uint32_t va) {
    return (uint32_t)mod_read_u16(va) | ((uint32_t)mod_read_u16(va + 2u) << 16);
}

static inline void fl_write_tbl_60(void) {
    mod_write_u32_dual(TTL_TBL0_VA  + 0x04u, 0u);
    mod_write_u32_dual(TTL_TBL0_VA  + 0x08u, 0u);
    mod_write_u32_dual(TTL_TBL0_VA  + 0x0Cu, 60u);
    mod_write_u32_dual(TTL_TBL0_VA  + 0x10u, 0x08AAC02Bu);
    mod_write_u32_dual(TTL_TBL18_VA + 0x04u, 0u);
    mod_write_u32_dual(TTL_TBL18_VA + 0x08u, 0u);
    mod_write_u32_dual(TTL_TBL18_VA + 0x0Cu, 60u);
    mod_write_u32_dual(TTL_TBL18_VA + 0x10u, 0x08AAC1D8u);
}

static inline void fl_write_tbl_120(void) {
    /* MUST keep TBL18.cfg = 0x08AAC1D8 to avoid AF-C DFD 240fps preemption stall! */
    mod_write_u32_dual(TTL_TBL0_VA  + 0x04u, 0u);
    mod_write_u32_dual(TTL_TBL0_VA  + 0x08u, 2u);
    mod_write_u32_dual(TTL_TBL0_VA  + 0x0Cu, 120u);
    mod_write_u32_dual(TTL_TBL0_VA  + 0x10u, 0x08AAC04Cu);
    mod_write_u32_dual(TTL_TBL18_VA + 0x04u, 0u);
    mod_write_u32_dual(TTL_TBL18_VA + 0x08u, 2u);
    mod_write_u32_dual(TTL_TBL18_VA + 0x0Cu, 120u);
    mod_write_u32_dual(TTL_TBL18_VA + 0x10u, 0x08AAC1D8u);
}

/* ---- Module 1: Pure-C ADAPTIVE v4.5 TTL Decision Core ---- */
static int fl_ttl_hw_stable(uint32_t ae_obj) {
    uint32_t mode_req = *(const volatile uint32_t *)(uintptr_t)(ADDR_SENSOR_MODE + 0u);
    uint32_t mode_act = *(const volatile uint32_t *)(uintptr_t)(ADDR_SENSOR_MODE + 4u);
    if (mode_req != mode_act) { g_ttl.hw_fail = 1u; return 0; }
    if (ae_obj == 0u)         { g_ttl.hw_fail = 2u; return 0; }
    uint32_t live = fl_rd32_aligned(ae_obj + 0xB7Cu);
    if ((live & 0xFFFF00FFu) != 1u) { g_ttl.hw_fail = 2u; return 0; }
    uint16_t sl_tv  = *(const volatile uint16_t *)(uintptr_t)(ADDR_SL_AE_BASE + 0x00u);
    uint16_t act_tv = *(const volatile uint16_t *)(uintptr_t)(ADDR_ACT_AE_BASE + 0x04u);
    if ((uint16_t)(sl_tv - act_tv + 32u) > 64u) { g_ttl.hw_fail = 3u; return 0; }
    uint16_t sl_sv  = *(const volatile uint16_t *)(uintptr_t)(ADDR_SL_AE_BASE + 0x36u);
    uint16_t act_sv = *(const volatile uint16_t *)(uintptr_t)(ADDR_ACT_AE_BASE + 0x06u);
    if ((uint16_t)(sl_sv - act_sv + 32u) > 64u) { g_ttl.hw_fail = 4u; return 0; }
    g_ttl.hw_fail = 0u;
    return 1;
}

static uint32_t fl_ttl_decide_core(uint32_t ctx_r4, uint32_t is_out6) __asm__("s5fl_ttl_decide_sym") __attribute__((used));
static uint32_t fl_ttl_decide_core(uint32_t ctx_r4, uint32_t is_out6) {
    (void)is_out6;
    g_ttl.hits++;
    g_fl_hits++;

    uint32_t thresh = g_ttl.amb_thresh;
    uint32_t bright_cnt = 144u, amb_max = 0u;
    uint32_t ptr_slot = *(const volatile uint32_t *)(uintptr_t)(ctx_r4 + 0x0Cu);
    if (ptr_slot != 0u) {
        uint32_t zones_va = *(const volatile uint32_t *)(uintptr_t)ptr_slot;
        if (zones_va != 0u) {
            const volatile uint32_t *z = (const volatile uint32_t *)(uintptr_t)zones_va;
            bright_cnt = 0u;
            for (uint32_t i = 0u; i < 144u; ++i) {
                uint32_t v = z[i];
                if (v > amb_max) amb_max = v;
                if (v >= thresh) bright_cnt++;
            }
        }
    }
    g_ttl.last_amb_max = (amb_max > 0xFFFFu) ? 0xFFFFu : (uint16_t)amb_max;
    g_ttl.last_bright  = (uint8_t)bright_cnt;

    uint8_t lens_ok = *(const volatile uint8_t *)(uintptr_t)ADDR_LENS_MOUNTED;
    int32_t raw_dist = lens_ok ? *(const volatile int32_t *)(uintptr_t)ADDR_FOCUS_DIST : 0;
    uint32_t dist_mm = (raw_dist < 50) ? 0u : (uint32_t)raw_dist;

    int is_bounce = 0;
    if (g_ttl.bounce_report) {
        uint32_t ext_fl = *(const volatile uint32_t *)(uintptr_t)(ctx_r4 + 0x40u);
        if (ext_fl != 0u) {
            uint8_t b24 = *(const volatile uint8_t *)(uintptr_t)(ext_fl + 0x24u);
            if (b24 != 0u && (b24 & 1u) == 0u) is_bounce = 1;
        }
    }
    int32_t dv = 0;
    if (is_bounce) {
        dv = 512;
    } else if (g_ttl.use_focus_dist && dist_mm > 0u) {
        if (dist_mm >= 8000u) {
            dv = 1024;
        } else {
            uint32_t d = (dist_mm < 150u) ? 150u : dist_mm;
            uint32_t z = (uint32_t)__builtin_clz(d);
            uint32_t frac = ((d << z) >> 22) & 0x1FFu;
            dv = ((21 - (int32_t)z) << 9) + (int32_t)frac;
        }
    }
    int16_t act_av = *(const volatile int16_t *)(uintptr_t)(ADDR_ACT_AE_BASE + 0x00u);
    int16_t act_sv = *(const volatile int16_t *)(uintptr_t)(ADDR_ACT_AE_BASE + 0x06u);
    int32_t r_fb = (int32_t)act_sv - dv;
    int32_t r    = r_fb - (int32_t)act_av;

    int fb_tier = -1;
    if (bright_cnt >= (uint32_t)g_ttl.bright_min) {
        fb_tier = 0;
    } else {
        uint32_t ae_obj = *(const volatile uint32_t *)(uintptr_t)ctx_r4;
        if (!fl_ttl_hw_stable(ae_obj)) fb_tier = 4;
        else if (r + ((amb_max >= 30000u) ? 256 : 0) >= 384) fb_tier = 5;
    }

    uint16_t pf_pwr;
    uint8_t  skip_ae, tier;
    if (fb_tier < 0) {
        skip_ae = 1u;
        int32_t bucket = (r >> 7) + 3;
        if (bucket >= 3)      { pf_pwr = g_ttl.pf_high; tier = 3u; }
        else if (bucket >= 0) { pf_pwr = g_ttl.pf_mid;  tier = 2u; }
        else                  { pf_pwr = g_ttl.pf_low;  tier = 1u; }
    } else {
        skip_ae = 0u;
        tier = (uint8_t)fb_tier;
        int32_t fb_b = r_fb >> 7;
        if (fb_b >= 6)      pf_pwr = g_ttl.pf_high;
        else if (fb_b >= 3) pf_pwr = g_ttl.pf_mid;
        else                pf_pwr = g_ttl.pf_fallback;
    }
    g_ttl.pf_pwr  = pf_pwr;
    g_ttl.skip_ae = skip_ae;
    g_ttl.tier    = tier;
    return ((uint32_t)skip_ae << 16) | (uint32_t)pf_pwr;
}

static uint32_t fl_ttl_ae_ready_hook(uint32_t ae_obj, uint32_t arg1) {
    if (g_ttl.skip_ae == 0u)
        return ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(VA_TTL_AE_RDY_ORIG | 1u))(ae_obj, arg1);
    return (uint32_t)fl_ttl_hw_stable(ae_obj);
}

static void fl_ttl_out6_commit_hook(uint32_t ae_obj, uint32_t arg1) {
    if (g_ttl.skip_ae == 0u)
        ((void (*)(uint32_t, uint32_t))(uintptr_t)(VA_TTL_AE_CALC_ORIG | 1u))(ae_obj, arg1);
}

/* Position-safe Thumb-2 trampolines compiled directly into S5_FLASH.S5P (0x071BC000!) */
__attribute__((naked, used))
static void fl_ttl_get_pf_tramp(void) {
    __asm__ volatile(
        "ldr  r0, 1f\n\t"
        "ldrh r0, [r0, #0]\n\t"
        "bx   lr\n\t"
        ".balign 4\n\t"
        "1: .word s5fl_ttl_sym\n\t"
    );
}

__attribute__((naked, used))
static void fl_ttl_sub3_tramp(void) {
    __asm__ volatile(
        "mov  sl, r5\n\t"
        "ldr  r5, 1f\n\t"
        "movs r7, #1\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x064C984F\n\t"
        ".balign 4\n\t"
        "1: .word 0x090C2F88\n\t"
    );
}

__attribute__((naked, used))
static void fl_ttl_out6_entry_tramp(void) {
    __asm__ volatile(
        "push {r0, r1, r2, r3, r5, r6, r7, lr}\n\t"
        "ldr  r5, 1f\n\t"
        "blx  r5\n\t"
        "mov  r0, r4\n\t"
        "movs r1, #1\n\t"
        "bl   s5fl_ttl_decide_sym\n\t"
        "uxth r0, r0\n\t"
        "str  r0, [sp, #0xA4]\n\t"
        "pop  {r0, r1, r2, r3, r5, r6, r7, pc}\n\t"
        ".balign 4\n\t"
        "1: .word 0x0671F7D7\n\t"
    );
}

__attribute__((naked, used))
static void fl_ttl_decide_tramp(void) {
    __asm__ volatile(
        "push {r0, r1, r2, r3, r5, r6, r7, lr}\n\t"
        "mov  r0, r4\n\t"
        "movs r1, #0\n\t"
        "bl   s5fl_ttl_decide_sym\n\t"
        "uxth r2, r0\n\t"
        "str  r2, [sp, #0xA4]\n\t"
        "lsrs r1, r0, #16\n\t"
        "cbz  r1, 2f\n\t"
        "pop  {r0, r1, r2, r3, r5, r6, r7, pc}\n\t"
        "2:\n\t"
        "pop.w {r0, r1, r2, r3, r5, r6, r7, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w pc, [pc, #0]\n\t"
        ".word 0x066F6B0F\n\t"
    );
}

/* ---- Module 2: FLASH120 Pure-C Packet Observer & DFD Short-Circuit Fix ---- */
static void fl_f120_on_packet_c(void) __asm__("s5fl_f120_pkt_sym") __attribute__((used));
static void fl_f120_on_packet_c(void) {
    if (g_fl_f120_mode == 0u) return;
    g_fl_hits++;
    uint16_t ui_cmd = *(const volatile uint16_t *)(uintptr_t)ADDR_UI_FLASH_CMD;
    if ((ui_cmd & 0xFFu) > 4u || g_fl_f120_mode >= 2u) {
        if (mod_read_u32(TTL_TBL0_VA + 0x0Cu) != 120u || mod_read_u32(TTL_TBL18_VA + 0x0Cu) != 120u)
            fl_write_tbl_120();
    } else {
        if (mod_read_u32(TTL_TBL0_VA + 0x0Cu) != 60u || mod_read_u32(TTL_TBL18_VA + 0x0Cu) != 60u)
            fl_write_tbl_60();
    }
}

__attribute__((naked, used))
static void fl_f120_tramp(void) {
    __asm__ volatile(
        "strb.w r0, [r4, #0x1a2]\n\t"
        "push.w {r0, r1, r2, r3, r6, r7, ip, lr}\n\t"
        "mrs    r6, APSR\n\t"
        "bl     s5fl_f120_pkt_sym\n\t"
        "msr    APSR_nzcvq, r6\n\t"
        "pop.w  {r0, r1, r2, r3, r6, r7, ip, pc}\n\t"
    );
}

/* Fixes 120fps DFD -> non-DFD 120fps short-circuit lockup (0x06664348) */
static uint32_t fl_f120_dfd_exit_hook(void) {
    uint32_t ret = ((uint32_t (*)(void))(uintptr_t)(VA_F120_DFD_EXIT_TGT | 1u))();
    if (ret == 0u) return 0u;
    if (*(const volatile uint32_t *)(uintptr_t)ADDR_CUR_FPS_CODE != 0x0Au) return ret;
    volatile uint8_t  *dfd_u8  = (volatile uint8_t  *)(uintptr_t)ADDR_DFD_CTRL;
    volatile uint32_t *dfd_u32 = (volatile uint32_t *)(uintptr_t)ADDR_DFD_CTRL;
    if (dfd_u8[0x03u] == 0u && dfd_u32[0x18u / 4u] == 0u) return ret;
    uint32_t tgt_d = *(const volatile uint32_t *)(uintptr_t)(FLASH_ARB_CTX_VA + 0x18u);
    uint32_t prv_d = *(const volatile uint32_t *)(uintptr_t)(FLASH_ARB_CTX_VA + 0x1Cu);
    if (!tgt_d || !prv_d) return ret;
    uint32_t tgt_s = *(const volatile uint32_t *)(uintptr_t)(tgt_d + 4u);
    uint32_t prv_s = *(const volatile uint32_t *)(uintptr_t)(prv_d + 4u);
    if (prv_s == 8u || prv_s == 17u) return ret;
    int tgt_non_dfd_120 = ((tgt_s == 0u && mod_read_u32(TTL_TBL0_VA + 0x0Cu) == 120u) ||
                           (tgt_s == 18u && mod_read_u32(TTL_TBL18_VA + 0x0Cu) == 120u) ||
                           (tgt_s == 15u));
    if (!tgt_non_dfd_120) return ret;
    dfd_u8[0x03u] = 0u;
    dfd_u8[0x02u] = 0u;
    if (dfd_u32[0x10u / 4u] == 0u) dfd_u32[0x10u / 4u] = 6u;
    g_fl_dfd_exits++;
    return 0u;
}

/* ---- Module 3: Pure-C MBURST v1.4 (8 Hooks) + TTL Fast Burst ---- */
static inline int mb_is_m_ready(void) {
    if (g_fl_mburst_mode == 0u) return 0;
    if (*(const volatile uint8_t *)(uintptr_t)(ADDR_MB_FL_BASE + 0x233u) == 0u) return 0;
    if (*(const volatile uint8_t *)(uintptr_t)(ADDR_MB_FL_BASE + 0x22Bu) != 3u) return 0;
    if (*(const volatile uint16_t *)(uintptr_t)ADDR_MB_DIAG_HNDL != 0x000Cu) return 0;
    if (*(const volatile uint32_t *)(uintptr_t)(ADDR_MB_FIRE_CFG + 0x18u) == 0u) return 0;
    return 1;
}

static inline int tb_is_ttl_eligible(void) {
    if (g_fl_mburst_mode < 2u) return 0;
    if (*(const volatile uint8_t *)(uintptr_t)(ADDR_MB_FL_BASE + 0x233u) == 0u) return 0;
    if (*(const volatile uint8_t *)(uintptr_t)(ADDR_MB_FL_BASE + 0x22Bu) != 0u) return 0;
    uint16_t d = *(const volatile uint16_t *)(uintptr_t)ADDR_MB_DIAG_HNDL;
    if (d != 0x000Bu && d != 0x000Cu) return 0;
    uint8_t drv = *(const volatile uint8_t *)(uintptr_t)ADDR_TB_DRIVE_MODE;
    if (drv != 1u && drv != 2u && drv != 6u) return 0;
    if ((*(const volatile uint8_t *)(uintptr_t)(ADDR_TB_HOTSHOE + 0x15u) >> 6) != 0u) return 0;
    if (*(const volatile uint8_t *)(uintptr_t)FLASH_HSS_FLAG_VA != 0u) return 0;
    if (*(const volatile uint32_t *)(uintptr_t)(ADDR_MB_FIRE_CFG + 0x18u) == 0u) return 0;
    return 1;
}

static inline int tb_is_locked(void) {
    if (!g_tb_locked) return 0;
    if (!tb_is_ttl_eligible()) { g_tb_locked = 0u; return 0; }
    uint32_t now = ((uint32_t (*)(void))(uintptr_t)FN_TB_HW_CLOCK)();
    if ((uint32_t)(g_tb_last_ts - now) > TB_LOCK_TIMEOUT_TK) { g_tb_locked = 0u; return 0; }
    return 1;
}

static inline void tb_resend_cached(void) {
    *(volatile uint8_t *)(uintptr_t)FLASH_TTL_PWR_BYTE = g_tb_pwr_byte;
    const volatile uint8_t *uc = (const volatile uint8_t *)(uintptr_t)ADDR_TB_UART_CTRL;
    if (uc[1] == 2u && uc[0] != 2u) {
        if (g_tb_cap_b0) ((void (*)(void))(uintptr_t)FN_TB_UART_TX_CMD0A)();
        else             ((void (*)(void))(uintptr_t)FN_TB_UART_TX_CMD03)();
        g_tb_tx_hits++;
    }
}

static inline int tb_idle(void) {
    return (*(const volatile uint8_t *)(uintptr_t)FLASH_BURST_ACT_VA == 0u) &&
           (*(const volatile uint32_t *)(uintptr_t)ADDR_TB_CAP_SEQ_ST == 3u) &&
           (*(const volatile uint32_t *)(uintptr_t)ADDR_TB_BURST_LV_MD != 2u);
}

static uint32_t mb_capmode_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    if (mb_is_m_ready()) { g_fl_hits++; return 5u; }
    if (tb_is_ttl_eligible()) { if (tb_idle()) g_tb_locked = 0u; return 5u; }
    return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(VA_MB_CAPMODE_TGT | 1u))(r0, r1, r2, r3);
}

static uint32_t mb_upper_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    if (mb_is_m_ready()) { g_fl_hits++; return 0u; }
    if (tb_is_locked() && *(const volatile uint8_t *)(uintptr_t)FLASH_BURST_ACT_VA != 0u) return 0u;
    return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(VA_MB_UPPER_TGT | 1u))(r0, r1, r2, r3);
}

static uint32_t mb_burst_lv_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    if (mb_is_m_ready()) { g_fl_hits++; return 0u; }
    if (tb_is_ttl_eligible()) return 0u;
    return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(VA_MB_BURST_LV_TGT | 1u))(r0, r1, r2, r3);
}

static uint32_t mb_lv_gate_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    if (mb_is_m_ready()) { g_fl_hits++; return 0u; }
    if (tb_is_locked()) return 0u;
    return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(VA_MB_LV_TGT | 1u))(r0, r1, r2, r3);
}

static uint32_t mb_skip_resend_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    if (mb_is_m_ready()) { g_fl_hits++; return 0u; }
    if (tb_is_locked()) { tb_resend_cached(); return 0u; }
    return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(VA_MB_LV_TGT | 1u))(r0, r1, r2, r3);
}

static uint32_t mb_arm_hook(uint32_t r0, uint32_t r1, uint32_t r2, uint32_t r3) {
    volatile uint8_t *fl = (volatile uint8_t *)(uintptr_t)ADDR_MB_FL_BASE;
    if (mb_is_m_ready()) {
        fl[0x232u] = 1u; fl[0x231u] = 1u; fl[0x597u] = 1u;
        g_fl_hits++;
        return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(VA_MB_ARM_TGT | 1u))(r0, r1, r2, r3);
    }
    if (tb_is_ttl_eligible()) {
        uint32_t now_ts = ((uint32_t (*)(void))(uintptr_t)FN_TB_HW_CLOCK)();
        uint8_t bact = *(const volatile uint8_t *)(uintptr_t)FLASH_BURST_ACT_VA;
        uint8_t pwr = *(const volatile uint8_t *)(uintptr_t)FLASH_TTL_PWR_BYTE;
        if (!tb_is_locked()) {
            if ((pwr & 1u) == 0u && fl[0x232u] != 0u && bact != 0u) {
                g_tb_pwr_byte = pwr;
                g_tb_cap_b0 = (*(const volatile uint8_t *)(uintptr_t)(ADDR_TB_HOTSHOE + 0x12u)) & 1u;
                g_tb_last_ts = now_ts;
                g_tb_locked = 1u;
            }
        } else {
            g_tb_last_ts = now_ts;
            fl[0x232u] = 1u; fl[0x231u] = 1u; fl[0x597u] = 1u;
            g_fl_hits++;
        }
    }
    return ((uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(VA_MB_ARM_TGT | 1u))(r0, r1, r2, r3);
}

static uint32_t flash_uart3_poll_hook(uint32_t a0, uint32_t a1) {
    if (g_fl_mburst_mode >= 2u &&
        *(const volatile uint8_t *)(uintptr_t)FLASH_BURST_ACT_VA != 0u &&
        *(const volatile uint8_t *)(uintptr_t)FLASH_HSS_FLAG_VA == 0u) {
        g_fl_hits++;
        return 0u;
    }
    return ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(FLASH_UART3_POLL_TGT | 1u))(a0, a1);
}

/* ---- Module 4: Opt-in Fn2 Ambient Exposure Preview (default OFF) ---- */
static uint32_t fl_fn2_filter_c(uint32_t orig_r0) __asm__("s5fl_fn2_sym") __attribute__((used));
static uint32_t fl_fn2_filter_c(uint32_t orig_r0) {
    if (!g_fl_fn2_en) return orig_r0;
    if (*(const volatile uint16_t *)(uintptr_t)ADDR_FN2_KEY != 0u) {
        /* Suppress flash override bit inside live exposure preview while Fn2 held */
        *(volatile uint8_t *)(uintptr_t)ADDR_FN2_FLASH_EN = 0u;
        g_fl_fn2_hits++;
        return 0u;
    }
    return orig_r0;
}

__attribute__((naked, used))
static void fl_fn2_settings_tramp(void) {
    __asm__ volatile(
        "ldrb.w r0, [r5, #0xa84]\n\t"
        "push   {r1, r2, r3, lr}\n\t"
        "bl     s5fl_fn2_sym\n\t"
        "pop    {r1, r2, r3, pc}\n\t"
    );
}

/* ---- TTL patch / rollback helpers (100% inside S5_FLASH.S5P + hook engine) ---- */
static int fl_ttl_guards_ok(void) {
    uint16_t c034 = mod_read_u16(VA_TTL_MIN_CLAMP);
    if (c034 != 0xD200u && c034 != 0xE000u) return 0;
    uint16_t c0c8 = mod_read_u16(VA_TTL_CUSTOM_CBZ);
    if (c0c8 != 0xB110u && c0c8 != 0xBF00u) return 0;
    uint32_t c0ca = fl_rd32_aligned(VA_TTL_PF_MOVW);
    if (!fl_is_movw_r0(c0ca) && c0ca != mod_thumb_branch_u32(VA_TTL_PF_MOVW, (uint32_t)(uintptr_t)&fl_ttl_get_pf_tramp, 1))
        return 0;
    uint16_t c8f6 = mod_read_u16(VA_TTL_MERGE_OUT34);
    if (c8f6 != 0xB138u && c8f6 != 0xE007u) return 0;
    return 1;
}

static void fl_ttl_install(const S5CoreApi *api, uint8_t mode, uint8_t compat) {
    if (g_fl_ttl_patched || !fl_ttl_guards_ok()) return;
    g_ttl.bounce_report  = compat ? 0u : 1u;
    g_ttl.use_focus_dist = compat ? 0u : 1u;
    g_ttl.skip_ae = 0u;
    g_ttl.pf_pwr  = 280u;
    if (mode == 1u) {
        api->hook_patch_u16(MOD_ID_P_FL_TTL, VA_TTL_MIN_CLAMP,  0xE000u);
        api->hook_patch_u16(MOD_ID_P_FL_TTL, VA_TTL_CUSTOM_CBZ, 0xBF00u);
        api->hook_patch_bl(MOD_ID_P_FL_TTL,  VA_TTL_PF_MOVW,    (uint32_t)(uintptr_t)&fl_ttl_get_pf_tramp);
        api->hook_patch_u16(MOD_ID_P_FL_TTL, VA_TTL_SINGLE_CBZ, 0xBF00u);
        api->hook_patch_bl(MOD_ID_P_FL_TTL,  VA_TTL_OUT6_ENTRY_BL, (uint32_t)(uintptr_t)&fl_ttl_out6_entry_tramp);
        api->hook_patch_bl(MOD_ID_P_FL_TTL,  VA_TTL_DECIDE_BL,     (uint32_t)(uintptr_t)&fl_ttl_decide_tramp);
        api->hook_patch_bl(MOD_ID_P_FL_TTL,  VA_TTL_OUT6_CMT_BL,   (uint32_t)(uintptr_t)&fl_ttl_out6_commit_hook);
        api->hook_patch_bl(MOD_ID_P_FL_TTL,  VA_TTL_AE_READY_BL,   (uint32_t)(uintptr_t)&fl_ttl_ae_ready_hook);
        api->hook_patch_bw(MOD_ID_P_FL_TTL,  VA_TTL_SUB3_SKIP,     (uint32_t)(uintptr_t)&fl_ttl_sub3_tramp);
        api->hook_patch_u16(MOD_ID_P_FL_TTL, VA_TTL_MERGE_OUT34,   0xE007u);
    } else if (mode == 2u) {
        api->hook_patch_u16(MOD_ID_P_FL_TTL, VA_TTL_CUSTOM_CBZ,    0xBF00u);
        api->hook_patch_u32(MOD_ID_P_FL_TTL, VA_TTL_PF_MOVW,       fl_movw_r0(280u));
        api->hook_patch_u16(MOD_ID_P_FL_TTL, VA_TTL_SINGLE_CBZ,    0xBF00u);
        api->hook_patch_bw(MOD_ID_P_FL_TTL,  VA_TTL_SUB3_SKIP,     (uint32_t)(uintptr_t)&fl_ttl_sub3_tramp);
        api->hook_patch_u16(MOD_ID_P_FL_TTL, VA_TTL_MERGE_OUT34,   0xE007u);
    } else {
        api->hook_patch_u16(MOD_ID_P_FL_TTL, VA_TTL_MERGE_OUT34,   0xE007u);
    }
    g_fl_ttl_patched = 1u;
}

static void pflash_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_FL_FN2);
    api->hook_rollback_module(MOD_ID_P_FL_TTLBST);
    api->hook_rollback_module(MOD_ID_P_FL_MBURST);
    api->hook_rollback_module(MOD_ID_P_FL_F120);
    api->hook_rollback_module(MOD_ID_P_FL_TTL);

    if (g_fl_f120_staged) {
        uint32_t bl_p = mod_thumb_branch_u32(VA_FLASH120_HOOK, (uint32_t)(uintptr_t)&fl_f120_tramp, 1);
        (void)mod_patch_staged_u32(VA_FLASH120_HOOK, 0xE000u,
                                   0xF884u, 0x01A2u,
                                   (uint16_t)(bl_p & 0xFFFFu), (uint16_t)(bl_p >> 16),
                                   0xF884u, 0x01A2u);
        g_fl_f120_staged = 0u;
    }
    if (g_fl_fn2_staged) {
        uint32_t bl_f = mod_thumb_branch_u32(VA_FN2_SETTINGS_HOOK, (uint32_t)(uintptr_t)&fl_fn2_settings_tramp, 1);
        (void)mod_patch_staged_u32(VA_FN2_SETTINGS_HOOK, 0xE000u,
                                   0xF895u, 0x0A84u,
                                   (uint16_t)(bl_f & 0xFFFFu), (uint16_t)(bl_f >> 16),
                                   0xF895u, 0x0A84u);
        g_fl_fn2_staged = 0u;
    }
    if (g_fl_f120_mode) {
        fl_write_tbl_60();
        if (g_fl_req0_saved) {
            *(volatile uint32_t *)(uintptr_t)FLASH_REQ_SLOTS_VA = g_fl_req0_orig;
            g_fl_req0_saved = 0u;
        }
    }
    g_fl_ttl_mode    = 0u;
    g_fl_ttl_compat  = 0u;
    g_fl_ttl_patched = 0u;
    g_fl_f120_mode   = 0u;
    g_fl_mburst_mode = 0u;
    g_fl_fn2_en      = 0u;
    g_fl_hss_tripped = 0u;
    g_tb_locked      = 0u;
}

static int pflash_apply(const S5CoreApi *api, const CcState *st) {
    g_fl_api = api;
    pflash_rollback_all(api);

    uint32_t active_mask = 0u;
    uint8_t hss_now = *(const volatile uint8_t *)(uintptr_t)FLASH_HSS_FLAG_VA;

    /* 1. TTL Pre-Flash Optimizer */
    if (st->ttl_mode >= 1u && st->ttl_mode <= 3u) {
        g_fl_ttl_mode   = st->ttl_mode;
        g_fl_ttl_compat = st->ttl_compat ? 1u : 0u;
        if (hss_now != 0u) {
            g_fl_hss_tripped = 1u;
        } else {
            fl_ttl_install(api, g_fl_ttl_mode, g_fl_ttl_compat);
            if (g_fl_ttl_patched) active_mask |= (1u << 0);
        }
    }

    /* 2. FLASH120 (Mode 1 Auto EVF120, Mode 2 Lock EVF120) */
    if (st->flash120_mode == 1u || st->flash120_mode >= 2u) {
        g_fl_f120_mode = (st->flash120_mode >= 2u) ? 2u : 1u;
        uint32_t bl_p = mod_thumb_branch_u32(VA_FLASH120_HOOK, (uint32_t)(uintptr_t)&fl_f120_tramp, 1);
        if (mod_patch_staged_u32(VA_FLASH120_HOOK, 0xE000u,
                                 0xF884u, 0x01A2u,
                                 (uint16_t)(bl_p & 0xFFFFu), (uint16_t)(bl_p >> 16),
                                 (uint16_t)(bl_p & 0xFFFFu), (uint16_t)(bl_p >> 16))) {
            g_fl_f120_staged = 1u;
        }
        if (fl_rd32_aligned(VA_F120_DFD_EXIT_BL) == mod_thumb_branch_u32(VA_F120_DFD_EXIT_BL, VA_F120_DFD_EXIT_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_FL_F120, VA_F120_DFD_EXIT_BL, (uint32_t)(uintptr_t)&fl_f120_dfd_exit_hook);
        }
        if (g_fl_f120_mode == 2u) {
            fl_write_tbl_120();
            if (*(const volatile uint32_t *)(uintptr_t)FLASH_ARB_STATE_VA == 0u) {
                volatile uint32_t *req = (volatile uint32_t *)(uintptr_t)FLASH_REQ_SLOTS_VA;
                int idle = (req[0] == 1u);
                for (uint32_t i = 1u; i < 20u && idle; ++i)
                    if (req[i] != 0u) idle = 0;
                if (idle) {
                    if (!g_fl_req0_saved) { g_fl_req0_orig = req[0]; g_fl_req0_saved = 1u; }
                    req[0] = 2u;
                }
            }
        }
        active_mask |= (1u << 1);
    }

    /* 3. MBURST v1.4 (pure-C 8 hooks) + optional TTL Fast Burst */
    if (st->mburst_mode > 0u) {
        const struct { uint32_t va; uint32_t tgt; uint32_t fn; } sites[8] = {
            { VA_MB_CAPMODE_1,     VA_MB_CAPMODE_TGT,  (uint32_t)(uintptr_t)&mb_capmode_hook     },
            { VA_MB_CAPMODE_2,     VA_MB_CAPMODE_TGT,  (uint32_t)(uintptr_t)&mb_capmode_hook     },
            { VA_MB_UPPER_GATE,    VA_MB_UPPER_TGT,    (uint32_t)(uintptr_t)&mb_upper_hook       },
            { VA_MB_BURST_LV_GATE, VA_MB_BURST_LV_TGT, (uint32_t)(uintptr_t)&mb_burst_lv_hook    },
            { VA_MB_LV_GATE,       VA_MB_LV_TGT,       (uint32_t)(uintptr_t)&mb_lv_gate_hook     },
            { VA_MB_SEQ_SKIP,      VA_MB_LV_TGT,       (uint32_t)(uintptr_t)&mb_skip_resend_hook },
            { VA_MB_OVERLAP_SKIP,  VA_MB_LV_TGT,       (uint32_t)(uintptr_t)&mb_skip_resend_hook },
            { VA_MB_ARM_HOOK,      VA_MB_ARM_TGT,      (uint32_t)(uintptr_t)&mb_arm_hook         },
        };
        int all_ok = 1;
        for (uint32_t i = 0u; i < 8u; ++i) {
            if (fl_rd32_aligned(sites[i].va) != mod_thumb_branch_u32(sites[i].va, sites[i].tgt, 1))
                all_ok = 0;
        }
        if (all_ok) {
            for (uint32_t i = 0u; i < 8u; ++i) {
                api->hook_patch_bl(MOD_ID_P_FL_MBURST, sites[i].va, sites[i].fn);
            }
            if (st->mburst_mode >= 2u &&
                fl_rd32_aligned(FLASH_UART3_POLL_BL) == mod_thumb_branch_u32(FLASH_UART3_POLL_BL, FLASH_UART3_POLL_TGT, 1)) {
                api->hook_patch_bl(MOD_ID_P_FL_TTLBST, FLASH_UART3_POLL_BL, (uint32_t)(uintptr_t)&flash_uart3_poll_hook);
            }
            g_fl_mburst_mode = st->mburst_mode;
            active_mask |= (1u << 2);
        }
    }

    /* 4. Opt-in Fn2 Ambient Exposure Preview (default OFF via S5V12ExtState) */
    const S5V12ExtState *ext = (const S5V12ExtState *)api->ext_state;
    if (ext && ext->magic == S5_V12_EXT_MAGIC && ext->flash_fn2_preview) {
        uint32_t bl_f = mod_thumb_branch_u32(VA_FN2_SETTINGS_HOOK, (uint32_t)(uintptr_t)&fl_fn2_settings_tramp, 1);
        if (mod_patch_staged_u32(VA_FN2_SETTINGS_HOOK, 0xE000u,
                                 0xF895u, 0x0A84u,
                                 (uint16_t)(bl_f & 0xFFFFu), (uint16_t)(bl_f >> 16),
                                 (uint16_t)(bl_f & 0xFFFFu), (uint16_t)(bl_f >> 16))) {
            g_fl_fn2_staged = 1u;
            g_fl_fn2_en = 1u;
            active_mask |= (1u << 3);
        }
    }

    if (active_mask) g_fl_hits++;
    uint8_t state = g_fl_hss_tripped ? S5_PSTAT_CONFLICT_PAUSE
                                     : (active_mask ? S5_PSTAT_ACTIVE : S5_PSTAT_IDLE_OFF);
    api->report_status(S5_PID_FLASH, state, g_fl_hss_tripped ? 6u : 0u,
                       g_fl_hits, active_mask, g_fl_ttl_mode, g_fl_hss_tripped);
    return 1;
}

__attribute__((section(".text.entry")))
int s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) {
    if (!api || api->abi_version != S5_MOD_ABI_VERSION) return 0;
    const CcState *st = (const CcState *)arg;
    switch (cmd) {
        case S5_PCMD_INIT:
            g_fl_api = api;
            api->report_status(S5_PID_FLASH, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return st ? pflash_apply(api, st) : 0;
        case S5_PCMD_UNLOAD:
            pflash_rollback_all(api);
            api->report_status(S5_PID_FLASH, S5_PSTAT_IDLE_OFF, 0u, g_fl_hits, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_TICK:
            if (g_fl_ttl_mode > 0u) {
                uint8_t hss_now = *(const volatile uint8_t *)(uintptr_t)FLASH_HSS_FLAG_VA;
                if (hss_now != 0u && !g_fl_hss_tripped) {
                    /* Dynamic HSS safety: pause TTL immediately */
                    api->hook_rollback_module(MOD_ID_P_FL_TTL);
                    g_fl_ttl_patched = 0u;
                    g_fl_hss_tripped = 1u;
                    uint32_t cur_mask = (g_fl_f120_mode ? (1u << 1) : 0u) |
                                        (g_fl_mburst_mode ? (1u << 2) : 0u) |
                                        (g_fl_fn2_en ? (1u << 3) : 0u);
                    api->report_status(S5_PID_FLASH, S5_PSTAT_CONFLICT_PAUSE, 6u,
                                       g_fl_hits, cur_mask, g_fl_ttl_mode, 1u);
                } else if (hss_now == 0u && g_fl_hss_tripped) {
                    /* Symmetric recovery: HSS turned OFF -> re-arm TTL cleanly! */
                    g_fl_hss_tripped = 0u;
                    fl_ttl_install(api, g_fl_ttl_mode, g_fl_ttl_compat);
                    uint32_t cur_mask = (g_fl_ttl_patched ? 1u : 0u) |
                                        (g_fl_f120_mode ? (1u << 1) : 0u) |
                                        (g_fl_mburst_mode ? (1u << 2) : 0u) |
                                        (g_fl_fn2_en ? (1u << 3) : 0u);
                    api->report_status(S5_PID_FLASH, cur_mask ? S5_PSTAT_ACTIVE : S5_PSTAT_IDLE_OFF,
                                       0u, g_fl_hits, cur_mask, g_fl_ttl_mode, 0u);
                }
            }
            return 1;
        default:
            return 1;
    }
}
