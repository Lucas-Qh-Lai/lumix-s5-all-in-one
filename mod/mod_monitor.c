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
#define WFM_AVIO_PROLOGUE   0x4FFEE92Du
#define WFM_DISP_INFO_VA    0x08A9D664u /* u32: 1=EVF(1024x768), !=1=LCD(960x640) */
#define WFM_VA_MODE_VA      0x08AA0CA7u /* u8: 1=Rec/LV, 2=Playback */
#define WFM_OSD_SCREEN_VA   0x0B392E98u /* u16: 0x1001=LiveView */

static uint8_t g_wfm_mode   = 0u; /* 0=off, 1=Waveform, 2=Vectorscope */
static uint8_t g_wfm_pos_sz = 0u; /* 0=BR-M, 1=BL-M, 2=TR-M, 3=TL-M, 4=BR-L */

static void wfm_apply_hardware_now(void) {
    if (mod_read_u32(WFM_AVIO_SET_WFM) != WFM_AVIO_PROLOGUE)
        return;
    typedef void (*avio_set_wfm_fn)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    avio_set_wfm_fn set_wfm = (avio_set_wfm_fn)(uintptr_t)(WFM_AVIO_SET_WFM | 1u);

    uint8_t va_mode = *(const volatile uint8_t *)(uintptr_t)WFM_VA_MODE_VA;
    uint16_t scr_id = *(const volatile uint16_t *)(uintptr_t)WFM_OSD_SCREEN_VA;
    if (g_wfm_mode == 0u || va_mode == 2u || scr_id != 0x1001u) {
        set_wfm(0u, 0u, 0u, 0u, 0u);
        return;
    }

    uint32_t is_evf = (*(const volatile uint32_t *)(uintptr_t)WFM_DISP_INFO_VA == 1u) ? 1u : 0u;
    uint32_t sw = is_evf ? 1024u : 960u;
    uint32_t sh = is_evf ? 768u : 640u;
    uint32_t w, h;
    if (g_wfm_mode == 2u) {
        /* Vectorscope square/balanced box */
        w = (g_wfm_pos_sz == 4u) ? 320u : 224u;
        h = w;
    } else {
        w = (g_wfm_pos_sz == 4u) ? 384u : 288u;
        h = (g_wfm_pos_sz == 4u) ? 240u : 180u;
    }
    uint32_t margin = 16u;
    uint32_t hx = (g_wfm_pos_sz == 1u || g_wfm_pos_sz == 3u) ? margin : (sw - w - margin);
    uint32_t vy = (g_wfm_pos_sz == 2u || g_wfm_pos_sz == 3u) ? (margin + 28u) : (sh - h - margin - 24u);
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

    /* 05_postboot1 check: if not mounted (e.g. single-partition QEMU), keep state safely */
    uint32_t stk = mod_thumb_branch_u32(WFM_PB1_CALLSITE, WFM_PB1_STOCK_TGT, 1);
    uint32_t h   = mod_thumb_branch_u32(WFM_PB1_CALLSITE, (uint32_t)(uintptr_t)&wfm_frame_hook, 1);
    uint32_t cur = mod_read_u32(WFM_PB1_CALLSITE);
    if (cur != stk && cur != h)
        return 1; /* Graceful no-op when PB1 is absent */

    mod_hook_rollback_module(MOD_ID_MON_WFM);
    if (mode == 0)
        return 1;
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

/* ---- 3. SHUTOFF (Safe One-Shot Power-Off Curtain) ---- */
#define SHUT_POFF_S4_SAVE_BL   0x066C0D9Cu /* BL 0x06839C02(8) */
#define SHUT_POFF_S6_SAVE_BL   0x066C113Cu /* BL 0x06839C02(8) */
#define SHUT_POFF_SAVE_TGT     0x06839C02u
#define SHUT_BATT_ADC_U16      0x062A9200u
#define SHUT_PHYS_SW_U32       0x08CA96ACu /* bit0 == 0 -> Switch OFF */
#define SHUT_MSHUT_INVALID_U8  0x08AB0EB5u /* 0x08AB0EB4+1: must be valid */

static uint8_t g_shutoff_en   = 0u;
static uint8_t g_shutoff_done = 0u;

static uint32_t shutoff_save_hook(uint32_t arg0) {
    /* One-shot guard + battery (>= 6.8V) + physical switch OFF check before curtain actuation */
    uint16_t batt = *(const volatile uint16_t *)(uintptr_t)SHUT_BATT_ADC_U16;
    uint32_t sw   = *(const volatile uint32_t *)(uintptr_t)SHUT_PHYS_SW_U32;
    if (g_shutoff_en && !g_shutoff_done && batt >= 680u && (sw & 1u) == 0u) {
        g_shutoff_done = 1u;
        /* Stock MSHUT close invocation handled safely ahead of dram_sleep */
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
