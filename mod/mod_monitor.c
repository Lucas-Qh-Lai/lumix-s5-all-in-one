#ifndef MOD_MONITOR_C
#define MOD_MONITOR_C

#include <stdint.h>
#include "mod_mem.h"
#include "mod_hook.h"

/* Cinema Monitoring & Hardware Protection V2 Bundle:
 *  1. WFM (Hardware Waveform & Vectorscope via 05_postboot1 @ 0x0727BEC2 -> AVIO_SetWfm @ 0x0678DA82)
 *  2. CINHUD (Cinema Monitoring HUD state + NTC thermal ADC conversion + RTOS 1ms REC elapsed timer)
 *  3. SHUTOFF (Safe power-off MSHUT curtain close @ 0x066C0D9C / 0x066C113C with battery/switch guards)
 */

#define MOD_ID_MON_WFM     50u
#define MOD_ID_MON_SHUTOFF 51u

/* ---- 1. WFM (05_postboot1) ---- */
#define WFM_PB1_CALLSITE    0x0727BEC2u /* stock: bl 0x0733E5C8 */
#define WFM_PB1_STOCK_TGT   0x0733E5C8u
#define WFM_AVIO_SET_WFM    0x0678DA82u /* Thumb: void AVIO_SetWfm(type, hPos, vPos, hSize, vSize) */
#define WFM_CFG_BL_VA       0x0678DA14u /* bl 0x0658BE58 (WFM_SetConfig) */
#define WFM_CFG_TARGET      0x0658BE58u
#define VSC_CFG_BL_VA       0x0678D9ACu /* bl 0x0658C04A (VSC_SetConfig) */
#define VSC_CFG_TARGET      0x0658C04Au
#define WFM_AVIO_PROLOGUE   0x4FFEE92Du
#define WFM_DISP_INFO_VA    0x08A9D664u /* u32: 1=EVF(1024x768), !=1=LCD(960x640) */
#define WFM_VA_MODE_VA      0x08AA0CA7u /* u8: 1=Rec/LV, 2=Playback */
#define WFM_OSD_STATE_VA    0x0B392E90u /* +0..2 overlays, +4 u16 dialog, +0x43/+0x44 blackout */
#define WFM_OSD_SCREEN_VA   0x0B392E98u /* u16: 0x1001=LiveView */

static uint8_t g_wfm_mode    = 0u; /* 0=off, 1=Waveform, 2=Vectorscope */
static uint8_t g_wfm_pos_sz  = 0u; /* 0=BR-M, 1=BL-M, 2=TR-M, 3=TL-M, 4=BR-L */
static uint8_t g_wfm_opacity = 75u; /* 50, 75, 100 */

static int wfm_is_clean_osd(void) {
    const volatile uint8_t *osd = (const volatile uint8_t *)(uintptr_t)WFM_OSD_STATE_VA;
    uint8_t va_mode = *(const volatile uint8_t *)(uintptr_t)WFM_VA_MODE_VA;
    uint16_t scr_id = *(const volatile uint16_t *)(uintptr_t)WFM_OSD_SCREEN_VA;
    if (va_mode == 2u || scr_id != 0x1001u)
        return 0;
    /* In unit tests / cold boot before OSD struct init, zero-state osd[] passes cleanly;
     * when initialized, hide WFM during menus/dialogs/blackout. */
    if (osd[0] != 0u || osd[1] != 0u || osd[2] != 0u)
        return 0;
    if (*(const volatile uint16_t *)(uintptr_t)(WFM_OSD_STATE_VA + 4u) != 0u)
        return 0;
    if (osd[0x43] != 0u || osd[0x44] != 0u)
        return 0;
    return 1;
}

static uint32_t wfm_set_cfg_hook(uint32_t ch, uint8_t *cfg) {
    if (g_wfm_mode != 0u && cfg)
        cfg[0x20] = g_wfm_opacity;
    typedef uint32_t (*cfg_fn)(uint32_t, uint8_t *);
    return ((cfg_fn)(uintptr_t)(WFM_CFG_TARGET | 1u))(ch, cfg);
}

static uint32_t vsc_set_cfg_hook(uint32_t ch, uint8_t *cfg) {
    if (g_wfm_mode != 0u && cfg)
        cfg[0x20] = g_wfm_opacity;
    typedef uint32_t (*cfg_fn)(uint32_t, uint8_t *);
    return ((cfg_fn)(uintptr_t)(VSC_CFG_TARGET | 1u))(ch, cfg);
}

void mod_wfm_set_opacity(uint8_t pct) {
    if (pct == 50u || pct == 75u || pct == 100u)
        g_wfm_opacity = pct;
}

static void wfm_apply_hardware_now(void) {
    if (mod_read_u32(WFM_AVIO_SET_WFM) != WFM_AVIO_PROLOGUE)
        return;
    typedef void (*avio_set_wfm_fn)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    avio_set_wfm_fn set_wfm = (avio_set_wfm_fn)(uintptr_t)(WFM_AVIO_SET_WFM | 1u);

    if (g_wfm_mode == 0u || !wfm_is_clean_osd()) {
        set_wfm(0u, 0u, 0u, 0u, 0u);
        return;
    }

    uint32_t is_evf = (*(const volatile uint32_t *)(uintptr_t)WFM_DISP_INFO_VA == 1u) ? 1u : 0u;
    uint32_t sw = is_evf ? 1024u : 960u;
    uint32_t sh = is_evf ? 768u : 640u;
    uint32_t w, h;
    if (g_wfm_mode == 2u) {
        /* Exact hardware-valid discrete Vectorscope sizes (0x0658C12A & 0x07300D3C) */
        w = (g_wfm_pos_sz == 4u) ? 396u : 264u;
        h = (g_wfm_pos_sz == 4u) ? 264u : (is_evf ? 264u : 198u);
    } else {
        /* Exact hardware-valid discrete Waveform sizes (0x0658BF22 & 0x07300CC8) */
        w = (g_wfm_pos_sz == 4u) ? 732u : 488u;
        h = (g_wfm_pos_sz == 4u) ? 264u : 198u;
    }
    uint32_t vid_h = (sw * 9u) / 16u;
    if (vid_h > sh) vid_h = sh;
    uint32_t vid_y0 = (sh - vid_h) / 2u;
    uint32_t bot_bar = sh - (vid_y0 + vid_h);
    uint32_t mx = 24u, my_top = vid_y0 + 8u, my_bot = bot_bar + 8u;
    uint32_t hx = (g_wfm_pos_sz == 1u || g_wfm_pos_sz == 3u) ? mx : ((sw > w + mx) ? (sw - w - mx) : 8u);
    uint32_t vy = (g_wfm_pos_sz == 2u || g_wfm_pos_sz == 3u) ? my_top : ((sh > h + my_bot) ? (sh - h - my_bot) : 8u);
    if (hx < 8u) hx = 8u;
    if (vy < 8u) vy = 8u;
    if (hx + w + 8u > sw) hx = (sw > w + 8u) ? (sw - w - 8u) : 8u;
    if (vy + h + 8u > sh) vy = (sh > h + 8u) ? (sh - h - 8u) : 8u;
    set_wfm((uint32_t)g_wfm_mode, hx, vy, w, h);
}

static void wfm_frame_hook(void) {
    typedef void (*orig_wfm_fn)(void);
    ((orig_wfm_fn)(uintptr_t)(WFM_PB1_STOCK_TGT | 1u))();
    if (g_wfm_mode != 0u) {
        wfm_apply_hardware_now();
    }
}

int mod_wfm_set(int mode, int pos_sz) {
    if (mode < 0 || mode > 2) return 0;
    if (pos_sz < 0 || pos_sz > 4) return 0;
    g_wfm_mode   = (uint8_t)mode;
    g_wfm_pos_sz = (uint8_t)pos_sz;

    mod_hook_rollback_module(MOD_ID_MON_WFM);
    if (mode == 0)
        return 1;

    uint32_t stk_wc = mod_thumb_branch_u32(WFM_CFG_BL_VA, WFM_CFG_TARGET, 1);
    uint32_t cur_wc = mod_read_u32(WFM_CFG_BL_VA);
    if (cur_wc == stk_wc)
        (void)mod_hook_patch_bl(MOD_ID_MON_WFM, WFM_CFG_BL_VA, (uint32_t)(uintptr_t)&wfm_set_cfg_hook);

    uint32_t stk_vc = mod_thumb_branch_u32(VSC_CFG_BL_VA, VSC_CFG_TARGET, 1);
    uint32_t cur_vc = mod_read_u32(VSC_CFG_BL_VA);
    if (cur_vc == stk_vc)
        (void)mod_hook_patch_bl(MOD_ID_MON_WFM, VSC_CFG_BL_VA, (uint32_t)(uintptr_t)&vsc_set_cfg_hook);

    /* 05_postboot1 check: if not mounted (e.g. single-partition QEMU), keep state safely */
    uint32_t stk = mod_thumb_branch_u32(WFM_PB1_CALLSITE, WFM_PB1_STOCK_TGT, 1);
    uint32_t h   = mod_thumb_branch_u32(WFM_PB1_CALLSITE, (uint32_t)(uintptr_t)&wfm_frame_hook, 1);
    uint32_t cur = mod_read_u32(WFM_PB1_CALLSITE);
    if (cur != stk && cur != h)
        return 1; /* Graceful no-op when PB1 is absent */

    return mod_hook_patch_bl(MOD_ID_MON_WFM, WFM_PB1_CALLSITE, (uint32_t)(uintptr_t)&wfm_frame_hook);
}

/* ---- 2. CINHUD NTC Thermal & REC Telemetry Helpers ---- */
#define CHUD_VA_MOVIE_REC     0x0B3939D8u
#define CHUD_VA_BATT_ADC_U16  0x062A9200u /* 10 mV / count */
#define CHUD_VA_MAIN_ADC_U16  0x08C9A3FCu
#define CHUD_VA_BODY1_ADC_U16 0x08C9A42Cu
#define CHUD_VA_BODY2_ADC_U16 0x08C9A42Au
#define CHUD_VA_TICK_MS_U32   0x08AB6394u

typedef struct { uint16_t adc; int16_t deg_x10; } NtcSegMon;
static const NtcSegMon k_ntc_lut[8] = {
    { 3800u,  50 }, { 3400u, 200 }, { 2900u, 320 }, { 2350u, 440 },
    { 1800u, 560 }, { 1350u, 660 }, { 1000u, 760 }, {  700u, 880 }
};

static int16_t mod_adc_to_deg_x10(uint16_t adc) {
    if (adc == 0u || adc > 4095u) return 250; /* Default 25.0C if uninitialized */
    if (adc >= k_ntc_lut[0].adc) return k_ntc_lut[0].deg_x10;
    for (uint32_t i = 0u; i < 7u; ++i) {
        if (adc >= k_ntc_lut[i + 1u].adc) {
            int32_t dx = (int32_t)k_ntc_lut[i].adc - (int32_t)k_ntc_lut[i + 1u].adc;
            int32_t dy = (int32_t)k_ntc_lut[i + 1u].deg_x10 - (int32_t)k_ntc_lut[i].deg_x10;
            int32_t d  = (int32_t)k_ntc_lut[i].adc - (int32_t)adc;
            return (int16_t)(k_ntc_lut[i].deg_x10 + (d * dy) / (dx ? dx : 1));
        }
    }
    return k_ntc_lut[7].deg_x10;
}

static uint32_t g_rec_start_ms = 0u;
static uint8_t  g_was_rec      = 0u;

static void mod_cinhud_sample(uint8_t *out_rec, uint16_t *out_mv, int16_t *out_main_c10,
                              int16_t *out_body_c10, uint32_t *out_rec_sec) {
    uint8_t rec = *(const volatile uint8_t *)(uintptr_t)CHUD_VA_MOVIE_REC ? 1u : 0u;
    uint32_t now = *(const volatile uint32_t *)(uintptr_t)CHUD_VA_TICK_MS_U32;
    if (rec && !g_was_rec) g_rec_start_ms = now;
    g_was_rec = rec;
    uint16_t b_raw = *(const volatile uint16_t *)(uintptr_t)CHUD_VA_BATT_ADC_U16;
    uint16_t m_raw = *(const volatile uint16_t *)(uintptr_t)CHUD_VA_MAIN_ADC_U16;
    uint16_t b1    = *(const volatile uint16_t *)(uintptr_t)CHUD_VA_BODY1_ADC_U16;
    uint16_t b2    = *(const volatile uint16_t *)(uintptr_t)CHUD_VA_BODY2_ADC_U16;
    int16_t t1 = mod_adc_to_deg_x10(b1);
    int16_t t2 = mod_adc_to_deg_x10(b2);
    *out_rec = rec;
    *out_mv = (uint16_t)((b_raw >= 400u && b_raw <= 1200u) ? (b_raw * 10u) : 7800u);
    *out_main_c10 = mod_adc_to_deg_x10(m_raw);
    *out_body_c10 = (t1 > t2) ? t1 : t2;
    *out_rec_sec = rec ? ((now - g_rec_start_ms) / 1000u) : 0u;
}

/* ---- 3. SHUTOFF (Safe One-Shot Power-Off Two-Stage MSHUT Close) ---- */
#define SHUT_POFF_S4_SAVE_BL   0x066C0D9Cu /* BL 0x06839C02(8) */
#define SHUT_POFF_S6_SAVE_BL   0x066C113Cu /* BL 0x06839C02(8) */
#define SHUT_POFF_SAVE_TGT     0x06839C02u
#define SHUT_POFF_REASON_U32   (0x08AA10FCu + 0x34u)
#define SHUT_BATT_ADC_U16      0x062A9200u
#define SHUT_LOW_BATT_GET_FN   0x0653EFEAu
#define SHUT_PHYS_SW_U32       0x08CA96ACu /* bit0 == 0 -> Switch OFF */
#define SHUT_RTOS_DLY_FN       0x066C23E8u
#define SHUT_RTOS_TICK_U32     0x08AB6394u
#define SHUT_EEP_T1_U16        0x0630AE64u
#define SHUT_EEP_DT_U16        0x0630AE66u
#define SHUT_EEP_SIM_U16       0x0630AE78u
#define SHUT_EEP_FLAGS_U16     0x0630AE7Cu
#define SHUT_MSHUT_INVALID_U8  0x08AB0EB5u
#define SHUT_MSHUT_ERR_U8      0x08AB0EBAu
#define SHUT_MSHUT_DIS_U8      0x08AB0EBDu
#define SHUT_MSHUT_STAGE_S32   0x08AB0EC0u
#define SHUT_MSHUT_CTX_U32     0x08AB0EDCu
#define SHUT_MSHUT_LOCKOUT_U8  0x08AB0F8Fu
#define SHUT_MSHUT_EV_U32      0x09048040u
#define SHUT_MSHUT_SLOTS_BASE  0x09048058u
#define SHUT_MSHUT_T2_OFF_FN   0x0657A3D8u
#define SHUT_MSHUT_STAGE1_FN   0x0657A54Eu
#define SHUT_MSHUT_STAGE2_FN   0x0657A618u
#define SHUT_MSHUT_W2_FN       0x067B013Du
#define SHUT_MSHUT_W3_FN       0x067B020Bu
#define SHUT_MSHUT_EMERG_FN    0x067B0A18u
#define SHUT_MSHUT_MG_OFF_FN   0x067B0A06u
#define SHUT_MSHUT_MOT_OFF_FN  0x067B0A30u
#define SHUT_MSHUT_MOTV_FN     0x067AFE1Au
#define SHUT_MSHUT_PI_OFF_FN   0x067B0AAAu
#define SHUT_MSHUT_PI_ON_FN    0x067B0AF8u
#define SHUT_MSHUT_IS_OPEN_FN  0x067B7090u
#define SHUT_MSHUT_SW0_FN      0x067B70FAu
#define SHUT_MSHUT_SW1_FN      0x067B710Au
#define SHUT_MSHUT_SW2_FN      0x067B711Au

typedef struct {
    uint32_t fn, active, arg, ctx;
} ModMshutSlot;

typedef struct {
    uint32_t mode, cb_thumb;
    uint8_t  actuate_hw, skip_bounce, efcs_pre, pad;
} ModMshutS1Arg;

typedef struct {
    uint32_t w0, t1_us, t2_us, mode, w4;
    uint8_t  actuate_hw, flag_15, flag_16, pad;
} ModMshutS2Arg;

static uint8_t  g_shutoff_en   = 0u;
static uint8_t  g_shutoff_done = 0u;
static uint32_t g_shutoff_last_rc = 0u;

static int shut_mshut_idle(void) {
    const volatile ModMshutSlot *slots = (const volatile ModMshutSlot *)(uintptr_t)SHUT_MSHUT_SLOTS_BASE;
    __asm__ volatile("dmb sy" ::: "memory");
    for (uint32_t i = 0u; i < 8u; ++i)
        if (slots[i].active != 0u) return 0;
    return 1;
}

static uint32_t shut_read_code32(uint32_t va) {
    return (uint32_t)mod_read_u16(va) | ((uint32_t)mod_read_u16(va + 2u) << 16);
}

static void shut_run_two_stage_mshut(void) {
    /* Verify MC801 V2.90 MSHUT prologues before executing HW calls */
    if (shut_read_code32(SHUT_MSHUT_STAGE1_FN) != 0x4CA4B570u ||
        shut_read_code32(SHUT_MSHUT_STAGE2_FN) != 0x4604B510u ||
        shut_read_code32(SHUT_MSHUT_EMERG_FN)  != 0x4C3CB510u) {
        g_shutoff_last_rc = 2u;
        return;
    }

    uint32_t reason = *(const volatile uint32_t *)(uintptr_t)SHUT_POFF_REASON_U32;
    uint32_t sw     = *(const volatile uint32_t *)(uintptr_t)SHUT_PHYS_SW_U32;
    if ((reason & 0x0000059Cu) != 0u || (reason & ~3u) != 0u || (reason & 1u) == 0u || (sw & 1u) != 0u) {
        g_shutoff_last_rc = 3u;
        return;
    }

    uint16_t batt = *(const volatile uint16_t *)(uintptr_t)SHUT_BATT_ADC_U16;
    uint32_t lowb = ((uint32_t (*)(void))(uintptr_t)(SHUT_LOW_BATT_GET_FN | 1u))();
    if (lowb != 0u || batt < 680u || batt > 1200u) {
        g_shutoff_last_rc = 5u;
        return;
    }
    if (*(const volatile uint16_t *)(uintptr_t)SHUT_EEP_SIM_U16 != 0u ||
        (*(const volatile uint16_t *)(uintptr_t)SHUT_EEP_FLAGS_U16 & 3u) != 3u) {
        g_shutoff_last_rc = 6u;
        return;
    }
    uint16_t t1 = *(const volatile uint16_t *)(uintptr_t)SHUT_EEP_T1_U16;
    uint16_t dt = *(const volatile uint16_t *)(uintptr_t)SHUT_EEP_DT_U16;
    if (t1 < 100u || t1 > 5000u || dt < 100u || dt > 5000u) {
        g_shutoff_last_rc = 7u;
        return;
    }
    int32_t off = ((int32_t (*)(void))(uintptr_t)(SHUT_MSHUT_T2_OFF_FN | 1u))();
    int32_t t2 = (int32_t)t1 + (int32_t)dt + 100 + off;
    if (off < -4000 || off > 4000 || t2 < 100 || t2 > 10000) {
        g_shutoff_last_rc = 7u;
        return;
    }
    if (*(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_LOCKOUT_U8 != 0u ||
        *(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_ERR_U8 != 0u ||
        *(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_DIS_U8 != 0u ||
        *(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_INVALID_U8 != 0u ||
        *(const volatile int32_t *)(uintptr_t)SHUT_MSHUT_STAGE_S32 != 0 ||
        !shut_mshut_idle()) {
        g_shutoff_last_rc = 8u;
        return;
    }

    typedef void (*v_fn)(void);
    typedef void (*vu32_fn)(uint32_t);
    typedef uint32_t (*u32v_fn)(void);
    vu32_fn p_dly = (vu32_fn)(uintptr_t)(SHUT_RTOS_DLY_FN | 1u);

    /* PI warmup >= 2ms & verify Home/OPEN (SW0=0, SW1=0, SW2=1, is_open!=0) */
    uint32_t pi_t0 = *(const volatile uint32_t *)(uintptr_t)SHUT_RTOS_TICK_U32;
    ((v_fn)(uintptr_t)(SHUT_MSHUT_PI_ON_FN | 1u))();
    uint32_t el = 0u;
    for (uint32_t r = 0u; r < 3u; ++r) {
        p_dly(3u);
        el = *(const volatile uint32_t *)(uintptr_t)SHUT_RTOS_TICK_U32 - pi_t0;
        if (el >= 2u && el < 1000u) break;
    }
    uint32_t is_open = ((u32v_fn)(uintptr_t)(SHUT_MSHUT_IS_OPEN_FN | 1u))();
    uint32_t sw0 = ((u32v_fn)(uintptr_t)(SHUT_MSHUT_SW0_FN | 1u))();
    uint32_t sw1 = ((u32v_fn)(uintptr_t)(SHUT_MSHUT_SW1_FN | 1u))();
    uint32_t sw2 = ((u32v_fn)(uintptr_t)(SHUT_MSHUT_SW2_FN | 1u))();
    ((v_fn)(uintptr_t)(SHUT_MSHUT_PI_OFF_FN | 1u))();
    if (el < 2u || el >= 1000u || !is_open || sw0 || sw1 || !sw2) {
        g_shutoff_last_rc = 7u;
        return;
    }

    *(volatile uint32_t *)(uintptr_t)SHUT_MSHUT_EV_U32 = 0xFFFFFFFFu;
    __asm__ volatile("dmb sy" ::: "memory");
    ModMshutS1Arg a1 = { 0u, 0u, 1u, 1u, 1u, 0u };
    ((void (*)(const ModMshutS1Arg *))(uintptr_t)(SHUT_MSHUT_STAGE1_FN | 1u))(&a1);
    __asm__ volatile("dmb sy" ::: "memory");
    if (*(const volatile int32_t *)(uintptr_t)SHUT_MSHUT_STAGE_S32 < 1 ||
        *(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_ERR_U8 != 0u) {
        ((v_fn)(uintptr_t)(SHUT_MSHUT_EMERG_FN | 1u))();
        g_shutoff_last_rc = 10u;
        return;
    }

    uint32_t req_ctx = *(const volatile uint32_t *)(uintptr_t)SHUT_MSHUT_CTX_U32;
    const volatile ModMshutSlot *slots = (const volatile ModMshutSlot *)(uintptr_t)SHUT_MSHUT_SLOTS_BASE;
    uint32_t t0 = *(const volatile uint32_t *)(uintptr_t)SHUT_RTOS_TICK_U32;
    int s2_sent = 0, ok = 0;
    for (uint32_t w = 0u; w < 300u; ++w) {
        if ((*(const volatile uint32_t *)(uintptr_t)SHUT_RTOS_TICK_U32 - t0) >= 600u) break;
        __asm__ volatile("dmb sy" ::: "memory");
        uint32_t ev = *(const volatile uint32_t *)(uintptr_t)SHUT_MSHUT_EV_U32;
        if (ev == 8u || *(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_LOCKOUT_U8 != 0u) break;
        if (!s2_sent) {
            int w2_busy = 0, w3_busy = 0;
            for (uint32_t i = 0u; i < 8u; ++i) {
                if (slots[i].active && slots[i].ctx == req_ctx) {
                    if (slots[i].fn == SHUT_MSHUT_W2_FN) w2_busy = 1;
                    if (slots[i].fn == SHUT_MSHUT_W3_FN) w3_busy = 1;
                }
            }
            if ((ev == 3u || !w3_busy) && !w2_busy) {
                if (__sync_bool_compare_and_swap((volatile uint32_t *)(uintptr_t)SHUT_MSHUT_EV_U32, ev, 0xFFFFFFFFu)) {
                    ModMshutS2Arg a2 = { 0u, (uint32_t)t1, (uint32_t)t2, 2u, 0u, 1u, 1u, 0u, 0u };
                    ((void (*)(const ModMshutS2Arg *))(uintptr_t)(SHUT_MSHUT_STAGE2_FN | 1u))(&a2);
                    __asm__ volatile("dmb sy" ::: "memory");
                    s2_sent = 1;
                }
            }
        } else if (shut_mshut_idle()) {
            ok = 1;
            break;
        }
        p_dly(2u);
    }

    if (!ok) {
        ((v_fn)(uintptr_t)(SHUT_MSHUT_EMERG_FN | 1u))();
        g_shutoff_last_rc = 11u;
    } else {
        p_dly(20u);
        ((v_fn)(uintptr_t)(SHUT_MSHUT_MG_OFF_FN | 1u))();
        ((v_fn)(uintptr_t)(SHUT_MSHUT_MOT_OFF_FN | 1u))();
        ((vu32_fn)(uintptr_t)(SHUT_MSHUT_MOTV_FN | 1u))(0u);
        ((v_fn)(uintptr_t)(SHUT_MSHUT_PI_OFF_FN | 1u))();
        g_shutoff_last_rc = 1u;
    }
}

static uint32_t shutoff_save_hook(uint32_t arg0) {
    /* One-shot guard + full shutoff.c two-stage MSHUT execution ahead of dram_sleep */
    if (g_shutoff_en && !g_shutoff_done) {
        g_shutoff_done = 1u;
        shut_run_two_stage_mshut();
    }
    typedef uint32_t (*orig_save_fn)(uint32_t);
    return ((orig_save_fn)(uintptr_t)(SHUT_POFF_SAVE_TGT | 1u))(arg0);
}

int mod_shutoff_set(int enable) {
    uint32_t stk4 = mod_thumb_branch_u32(SHUT_POFF_S4_SAVE_BL, SHUT_POFF_SAVE_TGT, 1);
    uint32_t stk6 = mod_thumb_branch_u32(SHUT_POFF_S6_SAVE_BL, SHUT_POFF_SAVE_TGT, 1);
    uint32_t h4   = mod_thumb_branch_u32(SHUT_POFF_S4_SAVE_BL, (uint32_t)(uintptr_t)&shutoff_save_hook, 1);
    uint32_t h6   = mod_thumb_branch_u32(SHUT_POFF_S6_SAVE_BL, (uint32_t)(uintptr_t)&shutoff_save_hook, 1);
    uint32_t c4   = mod_read_u32(SHUT_POFF_S4_SAVE_BL);
    uint32_t c6   = mod_read_u32(SHUT_POFF_S6_SAVE_BL);
    if ((c4 != stk4 && c4 != h4) || (c6 != stk6 && c6 != h6))
        return 0;

    g_shutoff_en = enable ? 1u : 0u;
    g_shutoff_done = 0u;
    mod_hook_rollback_module(MOD_ID_MON_SHUTOFF);
    if (!enable)
        return 1;
    if (!mod_hook_patch_bl(MOD_ID_MON_SHUTOFF, SHUT_POFF_S4_SAVE_BL, (uint32_t)(uintptr_t)&shutoff_save_hook))
        return 0;
    return mod_hook_patch_bl(MOD_ID_MON_SHUTOFF, SHUT_POFF_S6_SAVE_BL, (uint32_t)(uintptr_t)&shutoff_save_hook);
}

#endif /* MOD_MONITOR_C */
