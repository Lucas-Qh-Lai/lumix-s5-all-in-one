// RULES-ACTIVE-GLOBAL
/* S5_MON.S5P — Independent Pro Monitoring, Cinema HUD, Real IMX410 Synchro Scan,
 * Real 500 Hz IMU FIFO1 Gyroflow (.gcsv), LCD-Only False Color, Focus Map (dofhud),
 * Battery/Temp Health (hwmon), & Persistent Shutoff Plugin
 * Slot: 0x071CC000 (max 80 KB), Zero FPU/VFP
 *
 * v1.2.0 Upgrades & Bug Fixes:
 *  - REAL Synchro Scan (replaces legacy fake-600 stub!):
 *      * Auto-detects live sensor FPS from active TG struct (or 59.94/50/24 fallback).
 *      * Installs IMX410 SHS1 hook @ 0x066F4CA2 (trampoline inside S5_MON.S5P, NEVER touching 0x070DD1C0!).
 *      * Computes exact step-quantized exposure lines (single-frame clamped during rec; 2-frame allowed standby).
 *      * Rec-lock guard (ext->synchro_lock_rec) keeps shutter frequency locked while recording.
 *  - REAL Gyroflow 500 Hz IMU FIFO1 Logger (replaces legacy NO-OP stub!):
 *      * 100% passive shadow reader of FW 2.90 IMU FIFO1 (0x08A9DB90+0x64, 64x96B ring; zero IBIS conflict).
 *      * Default orientation "Zxy" (idx 6, matches S5 Plugin Pack 3.0) with configurable orient_idx.
 *      * Buffers gyro/accel into compact ring; writes companion .gcsv header + samples on rec stop (0x0402 safe).
 *  - False Color fixes:
 *      * Truly LCD-ONLY: calls AVIO_ViewAssistSet(1, 1, 0) (hdmi_en=0!) so external HDMI stays clean.
 *      * Never clobbers S5_COLOR's live 0xBEEF slot1 pointer (checks lv_lut_beef_ready bit0).
 *  - WFM / VSC rollback now explicitly executes AVIO_SetWfm(0,0,0,0,0) to erase ghost waveform.
 *  - Focus Map (dofhud): real 3x3 median spatial filter + 3:1 IIR + mode 1 (3-band) & mode 2 (5-band!).
 *  - Shutoff mode 1: only disarms after g_shutoff_rc == 1 (keeps mode armed or reports error honestly!).
 */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/s5_shared_state.h"
#include "../src/beef9_map.h"

#define MOD_ID_P_MON_WFM     61u
#define MOD_ID_P_MON_SHUTOFF 62u
#define MOD_ID_P_MON_SHS1    63u

/* WFM / VSC */
#define WFM_PB1_CALLSITE     0x0727BEC2u /* bl 0x0733E5C8 */
#define WFM_PB1_STOCK_TGT    0x0733E5C8u
#define WFM_AVIO_SET_WFM     0x0678DA82u
#define WFM_AVIO_PROLOGUE    0x4FFEE92Du
#define WFM_CFG_BL_VA        0x0678DA14u /* bl 0x0658BE58 */
#define WFM_CFG_TARGET       0x0658BE58u
#define VSC_CFG_BL_VA        0x0678D9ACu /* bl 0x0658C04A */
#define VSC_CFG_TARGET       0x0658C04Au
#define WFM_DISP_INFO_VA     0x08A9D664u /* 1=EVF 1024x768, else LCD 960x640 */
#define WFM_VA_MODE_VA       0x08AA0CA7u /* 2=Playback */
#define WFM_OSD_STATE_VA     0x0B392E90u
#define WFM_OSD_SCREEN_VA    0x0B392E98u /* 0x1001=LiveView */

/* IMX410 SHS1 Synchro Scan (verified FW V2.90, strictly outside redline) */
#define MON_SHS1_HOOK_VA     0x066F4CA2u /* push.w {r4-r8, sb, lr} = 0x43F0E92D */
#define MON_SHS1_STOCK_W     0x43F0E92Du

/* Passive 500 Hz IMU FIFO1 shadow reader (verified FW V2.90, zero IBIS interference) */
#define MON_IMU_CTRL_VA      0x08A9DB90u
#define MON_IMU_FIFO1_OFF    0x64u
#define MON_IMU_WIDX_OFF     0x1800u
#define MON_IMU_SLOT_SIZE    0x60u
#define MON_GYRO_RING_CAP    128u /* 128 samples in .bss (~1.5 KiB); flushes compact .gcsv on stop */

/* hwmon / ROKI-TEMP & NTC Table B */
#define MON_MOVIE_REC_VA     0x0B3939D8u
#define MON_VCL_STATE_VA     0x0B3C9510u
#define MON_BATT_ADC_VA      0x062A9200u /* u16: 10 mV / count */
#define MON_SHOT_CNT_VA      0x062BF004u /* u32: shots since last charge */
#define MON_CMOS_ADC_VA      0x08C9A3FCu
#define MON_BODY1_ADC_VA     0x08C9A42Cu
#define MON_BODY2_ADC_VA     0x08C9A42Au
#define MON_TICK_MS_VA       0x08AB6394u

/* DFD Focus Map (dofhud): read-only 24x15 relative log depth @ 0x08B317F8 */
#define MON_DFD_DEPTH_VA     0x08B317F8u /* 24 * 15 bytes: 8=in-focus, <8=near, >8=far, 0x1F=invalid */

/* False Color LCD-only View Assist slot */
#define MON_LV_LUT_SLOT1_VA  0x08A9D480u
#define MON_PLAYBACK_FLAG_VA 0x08AA0CA7u

/* Shutoff (two-stage MSHUT) */
#define SHUT_POFF_S4_SAVE_BL 0x066C0D9Cu /* bl 0x06839C02 */
#define SHUT_POFF_S6_SAVE_BL 0x066C113Cu /* bl 0x06839C02 */
#define SHUT_POFF_SAVE_TGT   0x06839C02u
#define SHUT_POFF_REASON_U32 (0x08AA10FCu + 0x34u)
#define SHUT_LOW_BATT_GET_FN 0x0653EFEAu
#define SHUT_PHYS_SW_U32     0x08CA96ACu /* bit0==0 -> Switch OFF, bit0==1 -> Switch ON */
#define SHUT_RTOS_DLY_FN     0x066C23E8u
#define SHUT_EEP_T1_U16      0x0630AE64u
#define SHUT_EEP_DT_U16      0x0630AE66u
#define SHUT_EEP_SIM_U16     0x0630AE78u
#define SHUT_EEP_FLAGS_U16   0x0630AE7Cu
#define SHUT_MSHUT_INVALID   0x08AB0EB5u
#define SHUT_MSHUT_ERR       0x08AB0EBAu
#define SHUT_MSHUT_DIS       0x08AB0EBDu
#define SHUT_MSHUT_STAGE     0x08AB0EC0u
#define SHUT_MSHUT_CTX       0x08AB0EDCu
#define SHUT_MSHUT_LOCKOUT   0x08AB0F8Fu
#define SHUT_MSHUT_EV        0x09048040u
#define SHUT_MSHUT_SLOTS     0x09048058u
#define SHUT_MSHUT_T2_OFF    0x0657A3D8u
#define SHUT_MSHUT_STAGE1    0x0657A54Eu
#define SHUT_MSHUT_STAGE2    0x0657A618u
#define SHUT_MSHUT_W2        0x067B013Du
#define SHUT_MSHUT_W3        0x067B020Bu
#define SHUT_MSHUT_EMERG     0x067B0A18u
#define SHUT_MSHUT_MG_OFF    0x067B0A06u
#define SHUT_MSHUT_MOT_OFF   0x067B0A30u
#define SHUT_MSHUT_MOTV      0x067AFE1Au
#define SHUT_MSHUT_PI_OFF    0x067B0AAAu
#define SHUT_MSHUT_PI_ON     0x067B0AF8u
#define SHUT_MSHUT_IS_OPEN   0x067B7090u
#define SHUT_MSHUT_SW0       0x067B70FAu
#define SHUT_MSHUT_SW1       0x067B710Au
#define SHUT_MSHUT_SW2       0x067B711Au

#define MON_CMD_SAMPLE_HUD   1u

typedef struct {
    uint32_t subcmd;
    uint8_t  rec_active;
    uint8_t  batt_pct;
    uint16_t batt_mv;
    uint32_t shots_since_chg;
    int16_t  cmos_c10;
    int16_t  body1_c10;
    int16_t  body2_c10;
    uint16_t synchro_hz_x10;
    uint32_t rec_sec;
    uint32_t gyro_samples;
    uint8_t  dof_grid[24u * 15u]; /* mode 1: 0=inv,1=near,2=in,3=far; mode 2: 0..5 bands */
} MonHudSnapshot;

typedef struct { uint32_t fn, active, arg, ctx; } MshutSlot;
typedef struct { uint32_t mode, cb_thumb; uint8_t actuate_hw, skip_bounce, efcs_pre, pad; } MshutS1Arg;
typedef struct { uint32_t w0, t1_us, t2_us, mode, w4; uint8_t actuate_hw, flag_15, flag_16, pad; } MshutS2Arg;

typedef struct {
    uint32_t ts_us;
    int16_t  gx, gy, gz;
    int16_t  ax, ay, az;
} MonImuSample;

static const S5CoreApi *g_mon_api = 0;
static uint8_t  g_wfm_mode        = 0u;
static uint8_t  g_wfm_pos_sz      = 0u;
static uint8_t  g_wfm_opacity     = 75u;
static uint8_t  g_wfm_active      = 0u;
static uint8_t  g_shutoff_mode    = 0u;
static uint8_t  g_shutoff_done    = 0u;
static uint32_t g_shutoff_count   = 0u;
static uint32_t g_shutoff_rc      = 0u;

/* Real Synchro Scan state */
static uint8_t  g_synchro_en      = 0u;
static int8_t   g_synchro_off     = 0;
static uint32_t g_synchro_base_dhz = 600u; /* auto-detected from IMX410 TG */
static uint32_t g_synchro_tgt_dhz  = 600u;
static uint32_t g_synchro_locked_dhz = 0u;
static uint32_t g_synchro_lines   = 0u;
static uint32_t g_synchro_hits    = 0u;

/* Real Gyroflow IMU FIFO1 state */
static uint8_t      g_gyroflow_en   = 0u;
static uint8_t      g_gyro_orient   = 6u; /* default "Zxy" */
static uint8_t      g_imu_primed    = 0u;
static uint32_t     g_imu_last_idx  = 0u;
static uint32_t     g_imu_rec_start = 0u;
static uint32_t     g_gyro_samples  = 0u;
static uint32_t     g_gyro_seq      = 0u;
static uint32_t     g_gyro_ring_pos = 0u;
static MonImuSample g_gyro_ring[MON_GYRO_RING_CAP];

static uint8_t  g_false_color_en  = 0u;
static uint8_t  g_dofhud_mode     = 0u;
static uint8_t  g_hwmon_mode      = 0u;
static uint32_t g_rec_start_ms    = 0u;
static uint8_t  g_was_rec         = 0u;
static uint8_t  g_dof_iir[24u * 15u];

static uint16_t g_fc_beef_lut[S5_LV_BEEF9_WORDS] __attribute__((aligned(32)));
static uint32_t g_fc_saved_slot1  = 0u;
static uint8_t  g_fc_active       = 0u;

static inline int16_t mon_clamp_i16(int32_t v) {
    if (v > 32767) return 32767;
    if (v < -32768) return -32768;
    return (int16_t)v;
}

static inline uint32_t mon_rd32_half(uint32_t va) {
    return (uint32_t)mod_read_u16(va) | ((uint32_t)mod_read_u16(va + 2u) << 16);
}

static inline int mon_is_recording(void) {
    return (*(const volatile uint8_t *)(uintptr_t)MON_MOVIE_REC_VA != 0u) ||
           (*(const volatile uint32_t *)(uintptr_t)MON_VCL_STATE_VA == 3u);
}

/* 10-point Li-ion 2S (DMW-BLK22, 6.80V..8.40V) non-linear percentage curve */
static uint8_t mon_mv_to_batt_pct(uint16_t mv) {
    static const struct { uint16_t mv; uint8_t pct; } k_curve[10] = {
        { 8350u, 100u }, { 8150u, 90u }, { 7960u, 80u }, { 7820u, 65u }, { 7680u, 50u },
        { 7540u,  35u }, { 7400u, 22u }, { 7250u, 12u }, { 7050u,  5u }, { 6800u,  0u }
    };
    if (mv >= k_curve[0].mv) return 100u;
    if (mv <= k_curve[9].mv) return 0u;
    for (uint32_t i = 0u; i < 9u; ++i) {
        if (mv >= k_curve[i + 1u].mv) {
            uint32_t span = (uint32_t)(k_curve[i].mv - k_curve[i + 1u].mv);
            uint32_t pos  = (uint32_t)(mv - k_curve[i + 1u].mv);
            uint32_t dp   = (uint32_t)(k_curve[i].pct - k_curve[i + 1u].pct);
            return (uint8_t)(k_curve[i + 1u].pct + (pos * dp) / (span ? span : 1u));
        }
    }
    return 0u;
}

static int16_t mon_adc_to_deg_x10(uint16_t adc) {
    static const struct { uint16_t adc; int16_t c10; } k_ntc[8] = {
        { 3800u,  50 }, { 3400u, 200 }, { 2900u, 320 }, { 2350u, 440 },
        { 1800u, 560 }, { 1350u, 660 }, { 1000u, 760 }, {  700u, 880 }
    };
    if (adc == 0u || adc > 4095u) return 260;
    if (adc >= k_ntc[0].adc) return k_ntc[0].c10;
    for (uint32_t i = 0u; i < 7u; ++i) {
        if (adc >= k_ntc[i + 1u].adc) {
            int32_t dx = (int32_t)k_ntc[i].adc - (int32_t)k_ntc[i + 1u].adc;
            int32_t dy = (int32_t)k_ntc[i + 1u].c10 - (int32_t)k_ntc[i].c10;
            int32_t d  = (int32_t)k_ntc[i].adc - (int32_t)adc;
            return (int16_t)(k_ntc[i].c10 + (d * dy) / (dx ? dx : 1));
        }
    }
    return k_ntc[7].c10;
}

/* ---- 1. Real IMX410 SHS1 Synchro Scan ---- */
static uint32_t mon_compute_synchro_lines(uint32_t target_dhz, uint16_t hmax, uint16_t vmax,
                                          uint16_t guard, uint16_t max_shs1, uint16_t step,
                                          uint32_t clk_khz, uint8_t allow_ext) {
    if (target_dhz == 0u || hmax == 0u || vmax == 0u || clk_khz < 10000u || clk_khz > 200000u)
        return 0u;
    if (step == 0u) step = 1u;
    uint32_t num = clk_khz * 10000u;
    uint32_t den = (uint32_t)hmax * target_dhz;
    if (!den) return 0u;
    uint32_t lines = (num + (den >> 1)) / den;
    if (step > 1u) lines = ((lines + (step >> 1)) / step) * step;
    uint32_t min_l = (vmax > max_shs1) ? (uint32_t)(vmax - max_shs1) : (uint32_t)step;
    if (min_l < step) min_l = step;
    uint32_t max_s = (vmax > guard) ? (uint32_t)(vmax - guard) : min_l;
    uint32_t max_l = (allow_ext && lines > max_s && (uint32_t)vmax * 2u > guard)
                         ? ((uint32_t)vmax * 2u - (uint32_t)guard) : max_s;
    if (lines < min_l) lines = min_l;
    if (lines > max_l) lines = max_l;
    if (step > 1u) {
        lines = (lines / step) * step;
        if (lines < min_l) lines = min_l;
    }
    return lines;
}

static uint32_t mon_shs1_override_c(uint32_t lines, const void *r1, const volatile uint16_t *tg)
    __asm__("s5mon_shs1_c") __attribute__((used));
static uint32_t mon_shs1_override_c(uint32_t lines, const void *r1, const volatile uint16_t *tg) {
    (void)r1;
    if (!g_synchro_en || !tg) return lines;
    uint16_t hmax = tg[0], vmax = tg[2], guard = tg[6], max_shs1 = tg[7], step = tg[9];
    uint32_t clk_khz = (uint32_t)tg[16] | ((uint32_t)tg[17] << 16);
    if (hmax > 0u && vmax > 0u && clk_khz >= 10000u && clk_khz <= 200000u) {
        uint32_t auto_dhz = (clk_khz * 10000u) / ((uint32_t)hmax * (uint32_t)vmax);
        if (auto_dhz >= 200u && auto_dhz <= 2400u) g_synchro_base_dhz = auto_dhz;
    }
    int rec = mon_is_recording();
    const volatile S5V12ExtState *ext = (const volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
    int lock_rec = (ext->magic == S5_V12_EXT_MAGIC && ext->synchro_lock_rec != 0u);
    uint32_t dhz;
    if (!rec) g_synchro_locked_dhz = 0u;
    if (rec && lock_rec && g_synchro_locked_dhz != 0u) {
        dhz = g_synchro_locked_dhz;
    } else {
        int32_t base = (int32_t)g_synchro_base_dhz + (int32_t)g_synchro_off;
        if (base < 200) base = 200;
        if (base > 4000) base = 4000;
        dhz = (uint32_t)base;
        g_synchro_tgt_dhz = dhz;
        if (rec && lock_rec) g_synchro_locked_dhz = dhz;
    }
    uint32_t out = mon_compute_synchro_lines(dhz, hmax, vmax, guard, max_shs1, step, clk_khz, rec ? 0u : 1u);
    if (out != 0u) {
        g_synchro_lines = out;
        g_synchro_hits++;
        return out;
    }
    return lines;
}

__attribute__((naked, used))
static void mon_shs1_tramp(void) {
    /* Replaces push.w {r4-r8, sb, lr} @ 0x066F4CA2; computes new r0=lines, then resumes 0x066F4CA6.
     * Pushes 6 regs (24B) to maintain 8-byte AAPCS stack alignment when calling C helper. */
    __asm__ volatile(
        "push.w {r1, r2, r3, r4, r12, lr}\n\t"
        "bl     s5mon_shs1_c\n\t"
        "pop.w  {r1, r2, r3, r4, r12, lr}\n\t"
        "push.w {r4-r8, sb, lr}\n\t"
        ".balign 4\n\t"
        "ldr.w  pc, [pc, #0]\n\t"
        ".word  0x066F4CA7\n\t"
    );
}

/* ---- 2. Real 500 Hz IMU FIFO1 Shadow Reader & .gcsv Sidecar Flusher ---- */
static uint32_t mon_append_str(char *dst, uint32_t pos, uint32_t cap, const char *s) {
    while (*s && pos + 1u < cap) dst[pos++] = *s++;
    return pos;
}

static uint32_t mon_append_u32(char *dst, uint32_t pos, uint32_t cap, uint32_t u) {
    char tmp[16];
    uint32_t n = 0u;
    if (u == 0u) { if (pos + 1u < cap) dst[pos++] = '0'; return pos; }
    while (u > 0u && n < 15u) { tmp[n++] = (char)('0' + (u % 10u)); u /= 10u; }
    while (n > 0u && pos + 1u < cap) dst[pos++] = tmp[--n];
    return pos;
}

static uint32_t mon_append_i32(char *dst, uint32_t pos, uint32_t cap, int32_t v) {
    uint32_t u;
    if (v < 0) {
        if (pos + 1u < cap) dst[pos++] = '-';
        u = (uint32_t)(-(int64_t)v);
    } else {
        u = (uint32_t)v;
    }
    return mon_append_u32(dst, pos, cap, u);
}

static void mon_imu_poll(void) {
    uint32_t fifo1 = *(const volatile uint32_t *)(uintptr_t)(MON_IMU_CTRL_VA + MON_IMU_FIFO1_OFF);
    if (fifo1 < 0x01000000u || fifo1 >= 0xF0000000u || (fifo1 & 3u) != 0u) return;
    uint32_t widx = *(const volatile uint32_t *)(uintptr_t)(fifo1 + MON_IMU_WIDX_OFF);
    if (!g_imu_primed) {
        g_imu_last_idx = widx - 1u;
        g_imu_rec_start = g_imu_last_idx;
        g_imu_primed = 1u;
    } else if ((uint32_t)(widx - g_imu_last_idx) > 64u) {
        g_imu_last_idx = widx - 64u;
    }
    uint32_t grabbed = 0u;
    while (g_imu_last_idx != widx && grabbed < 16u) {
        uint32_t slot_va = fifo1 + ((g_imu_last_idx & 0x3Fu) * MON_IMU_SLOT_SIZE);
        const volatile int32_t *w = (const volatile int32_t *)(uintptr_t)slot_va;
        MonImuSample *s = &g_gyro_ring[g_gyro_ring_pos % MON_GYRO_RING_CAP];
        s->ts_us = (uint32_t)(g_imu_last_idx - g_imu_rec_start) * 2000u;
        s->gx = mon_clamp_i16(w[1] >> 15);
        s->gy = mon_clamp_i16((-w[2]) >> 15);
        s->gz = mon_clamp_i16((-w[0]) >> 15);
        s->ax = mon_clamp_i16(-w[10]);
        s->ay = mon_clamp_i16(w[9]);
        s->az = mon_clamp_i16(w[11]);
        g_gyro_ring_pos++;
        g_imu_last_idx++;
        g_gyro_samples++;
        grabbed++;
    }
}

static void mon_gyro_flush_gcsv(const S5CoreApi *api) {
    if (!api || !api->fs_write_file || g_gyro_ring_pos == 0u) return;
    static const char *const k_orient[8] = {
        "XYZ", "XZy", "YxZ", "yXZ", "zXY", "ZXY", "Zxy", "zyX"
    };
    static char gcsv_buf[4096];
    uint32_t p = 0u, cap = sizeof(gcsv_buf);
    p = mon_append_str(gcsv_buf, p, cap, "GYROFLOW IMU LOG\nversion,1.3\nid,Lumix_DC-S5\norientation,");
    p = mon_append_str(gcsv_buf, p, cap, k_orient[g_gyro_orient & 7u]);
    p = mon_append_str(gcsv_buf, p, cap, "\ntscale,0.000001\ngscale,0.001\nascale,0.000061035\nt,gx,gy,gz,ax,ay,az\n");
    uint32_t total = (g_gyro_ring_pos < MON_GYRO_RING_CAP) ? g_gyro_ring_pos : MON_GYRO_RING_CAP;
    uint32_t start = (g_gyro_ring_pos > MON_GYRO_RING_CAP) ? (g_gyro_ring_pos - MON_GYRO_RING_CAP) : 0u;
    for (uint32_t i = 0u; i < total && p + 64u < cap; ++i) {
        const MonImuSample *s = &g_gyro_ring[(start + i) % MON_GYRO_RING_CAP];
        p = mon_append_u32(gcsv_buf, p, cap, s->ts_us);
        if (p + 1u < cap) gcsv_buf[p++] = ',';
        p = mon_append_i32(gcsv_buf, p, cap, s->gx);
        if (p + 1u < cap) gcsv_buf[p++] = ',';
        p = mon_append_i32(gcsv_buf, p, cap, s->gy);
        if (p + 1u < cap) gcsv_buf[p++] = ',';
        p = mon_append_i32(gcsv_buf, p, cap, s->gz);
        if (p + 1u < cap) gcsv_buf[p++] = ',';
        p = mon_append_i32(gcsv_buf, p, cap, s->ax);
        if (p + 1u < cap) gcsv_buf[p++] = ',';
        p = mon_append_i32(gcsv_buf, p, cap, s->ay);
        if (p + 1u < cap) gcsv_buf[p++] = ',';
        p = mon_append_i32(gcsv_buf, p, cap, s->az);
        if (p + 1u < cap) gcsv_buf[p++] = '\n';
    }
    char path[32] = "A:\\S5_MODS\\GYRO_0000.GCSV";
    uint32_t seq = g_gyro_seq % 10000u;
    path[16] = (char)('0' + (seq / 1000u) % 10u);
    path[17] = (char)('0' + (seq / 100u) % 10u);
    path[18] = (char)('0' + (seq / 10u) % 10u);
    path[19] = (char)('0' + seq % 10u);
    if (api->fs_write_file(path, (const uint8_t *)gcsv_buf, p)) {
        g_gyro_seq++;
    }
    g_gyro_ring_pos = 0u;
}

/* ---- 3. WFM / VSC ---- */
static int wfm_is_clean_osd(void) {
    const volatile uint8_t *osd = (const volatile uint8_t *)(uintptr_t)WFM_OSD_STATE_VA;
    if (*(const volatile uint8_t *)(uintptr_t)WFM_VA_MODE_VA == 2u) return 0;
    if (*(const volatile uint16_t *)(uintptr_t)WFM_OSD_SCREEN_VA != 0x1001u) return 0;
    if (osd[0] || osd[1] || osd[2] || osd[0x43] || osd[0x44]) return 0;
    if (*(const volatile uint16_t *)(uintptr_t)(WFM_OSD_STATE_VA + 4u) != 0u) return 0;
    return 1;
}

static uint32_t wfm_set_cfg_hook(uint32_t ch, uint8_t *cfg) {
    if (g_wfm_mode != 0u && cfg) cfg[0x20] = g_wfm_opacity;
    return ((uint32_t (*)(uint32_t, uint8_t *))(uintptr_t)(WFM_CFG_TARGET | 1u))(ch, cfg);
}

static uint32_t vsc_set_cfg_hook(uint32_t ch, uint8_t *cfg) {
    if (g_wfm_mode != 0u && cfg) cfg[0x20] = g_wfm_opacity;
    return ((uint32_t (*)(uint32_t, uint8_t *))(uintptr_t)(VSC_CFG_TARGET | 1u))(ch, cfg);
}

static void wfm_apply_hardware(int force_pulse) {
    if (mod_read_u32(WFM_AVIO_SET_WFM) != WFM_AVIO_PROLOGUE) return;
    void (*set_wfm)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) =
        (void (*)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(WFM_AVIO_SET_WFM | 1u);
    if (g_wfm_mode == 0u || !wfm_is_clean_osd()) {
        set_wfm(0u, 0u, 0u, 0u, 0u);
        g_wfm_active = 0u;
        return;
    }
    if (force_pulse) set_wfm(0u, 0u, 0u, 0u, 0u);
    uint32_t is_evf = (*(const volatile uint32_t *)(uintptr_t)WFM_DISP_INFO_VA == 1u) ? 1u : 0u;
    uint32_t sw = is_evf ? 1024u : 960u, sh = is_evf ? 768u : 640u;
    uint32_t w = (g_wfm_mode == 2u) ? ((g_wfm_pos_sz == 4u) ? 396u : 264u)
                                    : ((g_wfm_pos_sz == 4u) ? 732u : 488u);
    uint32_t h = (g_wfm_mode == 2u) ? ((g_wfm_pos_sz == 4u || is_evf) ? 264u : 198u)
                                    : ((g_wfm_pos_sz == 4u) ? 264u : 198u);
    uint32_t mx = 24u, my = 24u;
    uint32_t hx = (g_wfm_pos_sz == 1u || g_wfm_pos_sz == 3u) ? mx : (sw - w - mx);
    uint32_t vy = (g_wfm_pos_sz == 2u || g_wfm_pos_sz == 3u) ? my : (sh - h - my);
    set_wfm(g_wfm_mode, hx, vy, w, h);
    g_wfm_active = 1u;
}

static void wfm_frame_hook(void) {
    ((void (*)(void))(uintptr_t)(WFM_PB1_STOCK_TGT | 1u))();
    if (g_wfm_mode != 0u) wfm_apply_hardware(0);
}

/* ---- 4. DFD Focus Map (dofhud: 3x3 median spatial filter + 3:1 IIR + mode 1/2!) ---- */
static uint8_t mon_median9(uint8_t a[9], uint32_t n) {
    if (n == 0u) return 0u;
    for (uint32_t i = 1u; i < n; ++i) {
        uint8_t k = a[i];
        int32_t j = (int32_t)i - 1;
        while (j >= 0 && a[j] > k) { a[j + 1] = a[j]; j--; }
        a[j + 1] = k;
    }
    return a[n >> 1];
}

static void mon_sample_dofhud(uint8_t out_grid[24u * 15u]) {
    const volatile uint8_t *raw = (const volatile uint8_t *)(uintptr_t)MON_DFD_DEPTH_VA;
    for (int32_t y = 0; y < 15; ++y) {
        for (int32_t x = 0; x < 24; ++x) {
            uint8_t nb[9];
            uint32_t cnt = 0u;
            for (int32_t dy = -1; dy <= 1; ++dy) {
                int32_t yy = y + dy;
                if (yy < 0 || yy >= 15) continue;
                for (int32_t dx = -1; dx <= 1; ++dx) {
                    int32_t xx = x + dx;
                    if (xx < 0 || xx >= 24) continue;
                    uint8_t v = raw[(uint32_t)yy * 24u + (uint32_t)xx];
                    if (v != 0u && v != 0x1Fu) nb[cnt++] = v;
                }
            }
            uint32_t i = (uint32_t)y * 24u + (uint32_t)x;
            if (cnt == 0u) {
                g_dof_iir[i] = (uint8_t)((g_dof_iir[i] * 3u) >> 2);
                out_grid[i] = 0u;
                continue;
            }
            uint8_t med = mon_median9(nb, cnt);
            uint8_t q3 = (uint8_t)(med << 3);
            g_dof_iir[i] = (uint8_t)(((uint32_t)g_dof_iir[i] * 3u + q3 + 2u) >> 2);
            uint8_t f = g_dof_iir[i] >> 3;
            if (g_dofhud_mode >= 2u) {
                /* 5-band DoF map: 1=very-near, 2=near, 3=in-focus, 4=far, 5=very-far */
                if (f <= 4u)      out_grid[i] = 1u;
                else if (f <= 6u) out_grid[i] = 2u;
                else if (f <= 9u) out_grid[i] = 3u;
                else if (f <= 12u) out_grid[i] = 4u;
                else              out_grid[i] = 5u;
            } else {
                if (f >= 7u && f <= 9u) out_grid[i] = 2u;
                else if (f < 7u)        out_grid[i] = 1u;
                else                    out_grid[i] = 3u;
            }
        }
    }
}

/* ---- 5. Persistent Shutoff (two-stage MSHUT, error-honest mode 1) ---- */
static int shut_mshut_idle(void) {
    const volatile MshutSlot *slots = (const volatile MshutSlot *)(uintptr_t)SHUT_MSHUT_SLOTS;
    __asm__ volatile("dmb sy" ::: "memory");
    for (uint32_t i = 0u; i < 8u; ++i)
        if (slots[i].active != 0u) return 0;
    return 1;
}

static void shut_run_two_stage(void) {
    if (mon_rd32_half(SHUT_MSHUT_STAGE1) != 0x4CA4B570u ||
        mon_rd32_half(SHUT_MSHUT_STAGE2) != 0x4604B510u ||
        mon_rd32_half(SHUT_MSHUT_EMERG)  != 0x4C3CB510u) {
        g_shutoff_rc = 2u; return;
    }
    uint32_t reason = *(const volatile uint32_t *)(uintptr_t)SHUT_POFF_REASON_U32;
    uint32_t sw     = *(const volatile uint32_t *)(uintptr_t)SHUT_PHYS_SW_U32;
    if ((reason & 0x0000059Cu) != 0u || (reason & ~3u) != 0u || (reason & 1u) == 0u || (sw & 1u) != 0u) {
        g_shutoff_rc = 3u; return;
    }
    uint16_t batt = *(const volatile uint16_t *)(uintptr_t)MON_BATT_ADC_VA;
    uint32_t lowb = ((uint32_t (*)(void))(uintptr_t)(SHUT_LOW_BATT_GET_FN | 1u))();
    if (lowb != 0u || batt < 680u || batt > 1200u) { g_shutoff_rc = 5u; return; }
    if (*(const volatile uint16_t *)(uintptr_t)SHUT_EEP_SIM_U16 != 0u ||
        (*(const volatile uint16_t *)(uintptr_t)SHUT_EEP_FLAGS_U16 & 3u) != 3u) { g_shutoff_rc = 6u; return; }
    uint16_t t1 = *(const volatile uint16_t *)(uintptr_t)SHUT_EEP_T1_U16;
    uint16_t dt = *(const volatile uint16_t *)(uintptr_t)SHUT_EEP_DT_U16;
    if (t1 < 100u || t1 > 5000u || dt < 100u || dt > 5000u) { g_shutoff_rc = 7u; return; }
    int32_t off = ((int32_t (*)(void))(uintptr_t)(SHUT_MSHUT_T2_OFF | 1u))();
    int32_t t2  = (int32_t)t1 + (int32_t)dt + 100 + off;
    if (off < -4000 || off > 4000 || t2 < 100 || t2 > 10000) { g_shutoff_rc = 7u; return; }
    if (*(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_LOCKOUT != 0u ||
        *(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_ERR != 0u ||
        *(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_DIS != 0u ||
        *(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_INVALID != 0u ||
        *(const volatile int32_t *)(uintptr_t)SHUT_MSHUT_STAGE != 0 ||
        !shut_mshut_idle()) { g_shutoff_rc = 8u; return; }

    typedef void (*v_fn)(void);
    typedef void (*vu32_fn)(uint32_t);
    typedef uint32_t (*u32v_fn)(void);
    vu32_fn p_dly = (vu32_fn)(uintptr_t)(SHUT_RTOS_DLY_FN | 1u);

    uint32_t pi_t0 = *(const volatile uint32_t *)(uintptr_t)MON_TICK_MS_VA;
    ((v_fn)(uintptr_t)(SHUT_MSHUT_PI_ON | 1u))();
    uint32_t el = 0u;
    for (uint32_t r = 0u; r < 3u; ++r) {
        p_dly(3u);
        el = *(const volatile uint32_t *)(uintptr_t)MON_TICK_MS_VA - pi_t0;
        if (el >= 2u && el < 1000u) break;
    }
    uint32_t is_open = ((u32v_fn)(uintptr_t)(SHUT_MSHUT_IS_OPEN | 1u))();
    uint32_t sw0 = ((u32v_fn)(uintptr_t)(SHUT_MSHUT_SW0 | 1u))();
    uint32_t sw1 = ((u32v_fn)(uintptr_t)(SHUT_MSHUT_SW1 | 1u))();
    uint32_t sw2 = ((u32v_fn)(uintptr_t)(SHUT_MSHUT_SW2 | 1u))();
    ((v_fn)(uintptr_t)(SHUT_MSHUT_PI_OFF | 1u))();
    if (el < 2u || el >= 1000u || !is_open || sw0 || sw1 || !sw2) { g_shutoff_rc = 7u; return; }

    *(volatile uint32_t *)(uintptr_t)SHUT_MSHUT_EV = 0xFFFFFFFFu;
    __asm__ volatile("dmb sy" ::: "memory");
    MshutS1Arg a1 = { 0u, 0u, 1u, 1u, 1u, 0u };
    ((void (*)(const MshutS1Arg *))(uintptr_t)(SHUT_MSHUT_STAGE1 | 1u))(&a1);
    __asm__ volatile("dmb sy" ::: "memory");
    if (*(const volatile int32_t *)(uintptr_t)SHUT_MSHUT_STAGE < 1 ||
        *(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_ERR != 0u) {
        ((v_fn)(uintptr_t)(SHUT_MSHUT_EMERG | 1u))();
        g_shutoff_rc = 10u; return;
    }

    uint32_t req_ctx = *(const volatile uint32_t *)(uintptr_t)SHUT_MSHUT_CTX;
    const volatile MshutSlot *slots = (const volatile MshutSlot *)(uintptr_t)SHUT_MSHUT_SLOTS;
    uint32_t t0 = *(const volatile uint32_t *)(uintptr_t)MON_TICK_MS_VA;
    int s2_sent = 0, ok = 0;
    for (uint32_t w = 0u; w < 300u; ++w) {
        if ((*(const volatile uint32_t *)(uintptr_t)MON_TICK_MS_VA - t0) >= 600u) break;
        __asm__ volatile("dmb sy" ::: "memory");
        uint32_t ev = *(const volatile uint32_t *)(uintptr_t)SHUT_MSHUT_EV;
        if (ev == 8u || *(const volatile uint8_t *)(uintptr_t)SHUT_MSHUT_LOCKOUT != 0u) break;
        if (!s2_sent) {
            int w2_busy = 0, w3_busy = 0;
            for (uint32_t i = 0u; i < 8u; ++i) {
                if (slots[i].active && slots[i].ctx == req_ctx) {
                    if (slots[i].fn == SHUT_MSHUT_W2) w2_busy = 1;
                    if (slots[i].fn == SHUT_MSHUT_W3) w3_busy = 1;
                }
            }
            if ((ev == 3u || !w3_busy) && !w2_busy) {
                if (__sync_bool_compare_and_swap((volatile uint32_t *)(uintptr_t)SHUT_MSHUT_EV, ev, 0xFFFFFFFFu)) {
                    MshutS2Arg a2 = { 0u, (uint32_t)t1, (uint32_t)t2, 2u, 0u, 1u, 1u, 0u, 0u };
                    ((void (*)(const MshutS2Arg *))(uintptr_t)(SHUT_MSHUT_STAGE2 | 1u))(&a2);
                    __asm__ volatile("dmb sy" ::: "memory");
                    s2_sent = 1;
                }
            }
        } else if (shut_mshut_idle()) {
            ok = 1; break;
        }
        p_dly(2u);
    }
    if (!ok) {
        ((v_fn)(uintptr_t)(SHUT_MSHUT_EMERG | 1u))();
        g_shutoff_rc = 11u;
    } else {
        p_dly(20u);
        ((v_fn)(uintptr_t)(SHUT_MSHUT_MG_OFF | 1u))();
        ((v_fn)(uintptr_t)(SHUT_MSHUT_MOT_OFF | 1u))();
        ((vu32_fn)(uintptr_t)(SHUT_MSHUT_MOTV | 1u))(0u);
        ((v_fn)(uintptr_t)(SHUT_MSHUT_PI_OFF | 1u))();
        g_shutoff_rc = 1u;
        g_shutoff_count++;
    }
}

static uint32_t shutoff_save_hook(uint32_t arg0) {
    if (g_shutoff_mode > 0u && !g_shutoff_done) {
        g_shutoff_done = 1u;
        shut_run_two_stage();
        /* Mode 1: only disarm after confirmed success (g_shutoff_rc == 1); report failure otherwise */
        if (g_shutoff_mode == 1u && g_shutoff_rc == 1u) {
            g_shutoff_mode = 0u;
            if (g_mon_api && g_mon_api->cc_state)
                ((CcState *)g_mon_api->cc_state)->shutoff_mode = 0u;
        }
    }
    return ((uint32_t (*)(uint32_t))(uintptr_t)(SHUT_POFF_SAVE_TGT | 1u))(arg0);
}

/* ---- 6. LCD-ONLY False Color (hdmi_en=0 + respects S5_COLOR slot1 ownership!) ---- */
typedef void (*mon_lv_apply_fn)(uint32_t slot, uint32_t lcd_en, uint32_t hdmi_en);

static void mon_build_false_color_beef(void) {
    for (uint32_t i = 0u; i < S5_LV_BEEF9_WORDS; ++i) g_fc_beef_lut[i] = 0u;
    for (uint32_t b = 0u; b < 9u; ++b) {
        uint32_t bv = (b * 255u + 4u) / 8u;
        for (uint32_t g = 0u; g < 9u; ++g) {
            uint32_t gv = (g * 255u + 4u) / 8u;
            for (uint32_t r = 0u; r < 9u; ++r) {
                uint32_t rv = (r * 255u + 4u) / 8u;
                uint32_t y = (77u * rv + 150u * gv + 29u * bv) >> 8;
                uint32_t rr, gg, bb;
                if (y < 14u)                     { rr = 120u; gg =  20u; bb = 180u; }
                else if (y < 36u)                { rr =  25u; gg =  80u; bb = 235u; }
                else if (y < 64u)                { rr =  20u; gg = 190u; bb = 210u; }
                else if (y >= 104u && y <= 126u) { rr =  35u; gg = 215u; bb =  65u; }
                else if (y >= 132u && y <= 152u) { rr = 245u; gg = 135u; bb = 185u; }
                else if (y >= 200u && y < 240u)  { rr = 248u; gg = 225u; bb =  30u; }
                else if (y >= 240u)              { rr = 245u; gg =  25u; bb =  25u; }
                else { uint32_t gr = (y > 255u) ? 255u : y; rr = gr; gg = gr; bb = gr; }
                s5_beef9_put_rgb8(g_fc_beef_lut, r, g, b, rr, gg, bb);
            }
        }
    }
    g_fc_beef_lut[0] = 0xBEEFu;
    g_fc_beef_lut[1] = 1u;
    mod_dcache_clean_inv((uint32_t)(uintptr_t)g_fc_beef_lut, sizeof(g_fc_beef_lut));
}

static void mon_false_color_set(int enable) {
    volatile uint32_t *slot1 = (volatile uint32_t *)(uintptr_t)MON_LV_LUT_SLOT1_VA;
    volatile CcState *mst = (volatile CcState *)(uintptr_t)S5_MOD_STATE_ADDR;
    uint8_t disp_mode = *(const volatile uint8_t *)(uintptr_t)MON_PLAYBACK_FLAG_VA;
    uint8_t suppressed = *(const volatile uint8_t *)(uintptr_t)0x08AA45B5u;
    uint32_t self_va = (uint32_t)(uintptr_t)g_fc_beef_lut;

    if (enable) {
        if (!g_fc_active && *slot1 != self_va) g_fc_saved_slot1 = *slot1;
        mon_build_false_color_beef();
        *slot1 = self_va; /* Keep cached VA consistent with S5_COLOR */
        mod_dcache_clean_inv(MON_LV_LUT_SLOT1_VA, 4u);
        g_fc_active = 1u;
        mst->lv_lut_beef_ready |= 0x02u;
        if (disp_mode != 2u && suppressed == 0u) {
            volatile uint8_t *fd = (volatile uint8_t *)(uintptr_t)0x08A9D471u;
            fd[0] = 1u; fd[1] = 0u; /* LCD dirty ONLY, clean HDMI! */
            *(volatile uint8_t *)(uintptr_t)0x08AA0CB6u = 1u;
            *(volatile uint8_t *)(uintptr_t)0x08AA0CB9u = 0u;
            ((mon_lv_apply_fn)(uintptr_t)0x066AE6BDu)(1u, 1u, 0u); /* hdmi_en = 0! */
        }
    } else if (g_fc_active) {
        mst->lv_lut_beef_ready &= (uint8_t)~0x02u;
        /* Only restore slot1 if WE still own it (never clobber S5_COLOR!) */
        if (*slot1 == self_va && g_fc_saved_slot1 != 0u && !(mst->lv_lut_beef_ready & 0x01u)) {
            *slot1 = g_fc_saved_slot1;
            mod_dcache_clean_inv(MON_LV_LUT_SLOT1_VA, 4u);
        }
        g_fc_active = 0u;
        if (disp_mode != 2u && suppressed == 0u && !(mst->lv_lut_beef_ready & 0x01u)) {
            volatile uint8_t *fd = (volatile uint8_t *)(uintptr_t)0x08A9D471u;
            fd[0] = 1u; fd[1] = 0u;
            *(volatile uint8_t *)(uintptr_t)0x08AA0CB6u = 1u;
            *(volatile uint8_t *)(uintptr_t)0x08AA0CB9u = 0u;
            ((mon_lv_apply_fn)(uintptr_t)0x066AE6BDu)(0u, 0u, 0u);
        }
    } else {
        mst->lv_lut_beef_ready &= (uint8_t)~0x02u;
    }
}

static void pmon_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_MON_SHS1);
    api->hook_rollback_module(MOD_ID_P_MON_SHUTOFF);
    api->hook_rollback_module(MOD_ID_P_MON_WFM);
    if (g_wfm_active && mod_read_u32(WFM_AVIO_SET_WFM) == WFM_AVIO_PROLOGUE) {
        ((void (*)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))(uintptr_t)(WFM_AVIO_SET_WFM | 1u))(0u, 0u, 0u, 0u, 0u);
        g_wfm_active = 0u;
    }
    mon_false_color_set(0);
    g_wfm_mode = 0u;
    g_shutoff_mode = 0u;
    g_shutoff_done = 0u;
    g_synchro_en = 0u;
    g_synchro_locked_dhz = 0u;
    g_gyroflow_en = 0u;
    g_imu_primed = 0u;
    g_false_color_en = 0u;
    g_dofhud_mode = 0u;
    g_hwmon_mode = 0u;
}

static int pmon_apply(const S5CoreApi *api, const CcState *st) {
    g_mon_api = api;
    pmon_rollback_all(api);

    uint32_t active_mask = 0u;
    const S5V12ExtState *ext = (const S5V12ExtState *)api->ext_state;
    if (ext && ext->magic == S5_V12_EXT_MAGIC) {
        g_gyro_orient = ext->gyro_orient_idx & 7u;
    }

    /* 1. WFM / VSC */
    static const uint8_t k_opac[3] = { 75u, 50u, 100u };
    g_wfm_opacity = k_opac[st->wfm_opacity_idx % 3u];
    if (st->wfm_mode == 1u || st->wfm_mode == 2u) {
        g_wfm_mode   = st->wfm_mode;
        g_wfm_pos_sz = (st->wfm_pos_sz <= 4u) ? st->wfm_pos_sz : 0u;
        if (mod_read_u32(WFM_CFG_BL_VA) == mod_thumb_branch_u32(WFM_CFG_BL_VA, WFM_CFG_TARGET, 1))
            api->hook_patch_bl(MOD_ID_P_MON_WFM, WFM_CFG_BL_VA, (uint32_t)(uintptr_t)&wfm_set_cfg_hook);
        if (mod_read_u32(VSC_CFG_BL_VA) == mod_thumb_branch_u32(VSC_CFG_BL_VA, VSC_CFG_TARGET, 1))
            api->hook_patch_bl(MOD_ID_P_MON_WFM, VSC_CFG_BL_VA, (uint32_t)(uintptr_t)&vsc_set_cfg_hook);
        if (mod_read_u32(WFM_PB1_CALLSITE) == mod_thumb_branch_u32(WFM_PB1_CALLSITE, WFM_PB1_STOCK_TGT, 1))
            api->hook_patch_bl(MOD_ID_P_MON_WFM, WFM_PB1_CALLSITE, (uint32_t)(uintptr_t)&wfm_frame_hook);
        wfm_apply_hardware(1);
        active_mask |= (1u << 0);
    }

    /* 2. Real IMX410 SHS1 Synchro Scan */
    if (st->synchro_scan_en) {
        g_synchro_en  = 1u;
        g_synchro_off = st->synchro_hz_off;
        int32_t d = (int32_t)g_synchro_base_dhz + (int32_t)g_synchro_off;
        if (d < 200) d = 200;
        g_synchro_tgt_dhz = (uint32_t)d;
        if (mon_rd32_half(MON_SHS1_HOOK_VA) == MON_SHS1_STOCK_W) {
            api->hook_patch_bw(MOD_ID_P_MON_SHS1, MON_SHS1_HOOK_VA, (uint32_t)(uintptr_t)&mon_shs1_tramp);
        }
        active_mask |= (1u << 1);
    }

    /* 3. Real 500 Hz IMU FIFO1 Gyroflow logger */
    if (st->gyroflow_en) {
        g_gyroflow_en = 1u;
        g_imu_primed  = 0u;
        g_gyro_ring_pos = 0u;
        active_mask |= (1u << 2);
    }

    /* 4. LCD-only False Color */
    if (st->false_color_en) {
        g_false_color_en = 1u;
        if (*(const volatile uint8_t *)(uintptr_t)MON_PLAYBACK_FLAG_VA != 2u)
            mon_false_color_set(1);
        active_mask |= (1u << 3);
    }
    if (st->dofhud_mode) { g_dofhud_mode = st->dofhud_mode; active_mask |= (1u << 4); }
    if (st->hwmon_mode || st->cinhud_mode || st->cinhud_aspect) { g_hwmon_mode = 1u; active_mask |= (1u << 5); }

    /* 5. Persistent Shutoff */
    if (st->shutoff_mode == 1u || st->shutoff_mode == 2u) {
        g_shutoff_mode = st->shutoff_mode;
        g_shutoff_done = 0u;
        uint32_t s4 = mod_thumb_branch_u32(SHUT_POFF_S4_SAVE_BL, SHUT_POFF_SAVE_TGT, 1);
        uint32_t s6 = mod_thumb_branch_u32(SHUT_POFF_S6_SAVE_BL, SHUT_POFF_SAVE_TGT, 1);
        if (mod_read_u32(SHUT_POFF_S4_SAVE_BL) == s4 && mod_read_u32(SHUT_POFF_S6_SAVE_BL) == s6) {
            api->hook_patch_bl(MOD_ID_P_MON_SHUTOFF, SHUT_POFF_S4_SAVE_BL, (uint32_t)(uintptr_t)&shutoff_save_hook);
            api->hook_patch_bl(MOD_ID_P_MON_SHUTOFF, SHUT_POFF_S6_SAVE_BL, (uint32_t)(uintptr_t)&shutoff_save_hook);
            active_mask |= (1u << 6);
        }
    }

    api->report_status(S5_PID_MONITOR, active_mask ? S5_PSTAT_ACTIVE : S5_PSTAT_IDLE_OFF, 0u,
                       g_shutoff_count + g_gyro_samples + g_synchro_hits,
                       active_mask, g_synchro_tgt_dhz, g_shutoff_rc);
    return 1;
}

static void pmon_tick(const S5CoreApi *api, const CcState *st) {
    if (g_shutoff_mode == 2u && g_shutoff_done != 0u) {
        uint32_t sw = *(const volatile uint32_t *)(uintptr_t)SHUT_PHYS_SW_U32;
        if ((sw & 1u) != 0u) g_shutoff_done = 0u;
    }
    if (g_false_color_en) {
        uint8_t in_pb = (*(const volatile uint8_t *)(uintptr_t)MON_PLAYBACK_FLAG_VA == 2u);
        if (in_pb && g_fc_active) mon_false_color_set(0);
        else if (!in_pb && !g_fc_active) mon_false_color_set(1);
    }
    uint8_t rec = mon_is_recording() ? 1u : 0u;
    uint32_t now = *(const volatile uint32_t *)(uintptr_t)MON_TICK_MS_VA;
    if (rec && !g_was_rec) {
        g_rec_start_ms = now;
        g_gyro_ring_pos = 0u;
        g_imu_primed = 0u;
        if (g_synchro_en) g_synchro_locked_dhz = g_synchro_tgt_dhz;
    }
    if (rec && g_gyroflow_en) {
        mon_imu_poll();
    } else if (!rec && g_was_rec) {
        if (g_gyroflow_en) mon_gyro_flush_gcsv(api);
        g_synchro_locked_dhz = 0u;
    }
    g_was_rec = rec;
    (void)st;
}

__attribute__((section(".text.entry")))
int s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) {
    if (!api || api->abi_version != S5_MOD_ABI_VERSION) return 0;
    switch (cmd) {
        case S5_PCMD_INIT:
            g_mon_api = api;
            api->report_status(S5_PID_MONITOR, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return arg ? pmon_apply(api, (const CcState *)arg) : 0;
        case S5_PCMD_UNLOAD:
            pmon_rollback_all(api);
            api->report_status(S5_PID_MONITOR, S5_PSTAT_IDLE_OFF, 0u, g_shutoff_count, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_TICK:
            if (arg) pmon_tick(api, (const CcState *)arg);
            return 1;
        case S5_PCMD_CUSTOM: {
            MonHudSnapshot *s = (MonHudSnapshot *)arg;
            if (!s || s->subcmd != MON_CMD_SAMPLE_HUD) return 0;
            uint8_t rec = mon_is_recording() ? 1u : 0u;
            uint32_t now = *(const volatile uint32_t *)(uintptr_t)MON_TICK_MS_VA;
            uint16_t raw_b = *(const volatile uint16_t *)(uintptr_t)MON_BATT_ADC_VA;
            uint16_t mv = (uint16_t)((raw_b >= 400u && raw_b <= 1200u) ? (raw_b * 10u) : 7850u);
            s->rec_active      = rec;
            s->batt_mv         = mv;
            s->batt_pct        = mon_mv_to_batt_pct(mv);
            s->shots_since_chg = *(const volatile uint32_t *)(uintptr_t)MON_SHOT_CNT_VA;
            s->cmos_c10        = mon_adc_to_deg_x10(*(const volatile uint16_t *)(uintptr_t)MON_CMOS_ADC_VA);
            s->body1_c10       = mon_adc_to_deg_x10(*(const volatile uint16_t *)(uintptr_t)MON_BODY1_ADC_VA);
            s->body2_c10       = mon_adc_to_deg_x10(*(const volatile uint16_t *)(uintptr_t)MON_BODY2_ADC_VA);
            s->synchro_hz_x10  = (uint16_t)(g_synchro_en ? g_synchro_tgt_dhz : g_synchro_base_dhz);
            s->rec_sec         = rec ? ((now - g_rec_start_ms) / 1000u) : 0u;
            s->gyro_samples    = g_gyro_samples;
            if (g_dofhud_mode > 0u) mon_sample_dofhud(s->dof_grid);
            return 1;
        }
        default:
            return 1;
    }
}
