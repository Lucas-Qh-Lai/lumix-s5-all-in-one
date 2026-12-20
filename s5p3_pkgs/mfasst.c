/* s5p3_pkgs/mfasst.c — Standalone S5P3 Half-Shutter MF Magnify Assist */
#include <stdint.h>
#include "s5_p3_abi.h"

#define MF_KEY_MSG_FN      0x06642D22u
#define MF_KEY_LATCHED     0x08CA967Cu
#define MF_LENS_MOUNTED    0x090C66D4u
#define MF_FOCUS_MODE_VA   0x08CC1818u /* 0=AFS, 1=AFC, 2=MF (0x08AA0CBF was LCD flip latch!) */
#define MF_HALF_SHUTTER    0x090C6094u
#define MF_DISP_MODE       0x08AA0CA7u
#define MF_JOY_CENTER      0x00000010u

static const S5P3SysSvc   *s_sys   = 0;
static const S5P3SchedSvc *s_sched = 0;
static S5P3Handle          s_tmr   = S5P3_INVALID_HANDLE;
static uint8_t             s_prev  = 0u;
static uint8_t             s_state = 0u;
static uint32_t            s_t0    = 0u;

static void send_joy(int press) {
    uint32_t pkt[0x58u / 4u];
    const volatile uint32_t *lat = (const volatile uint32_t *)(uintptr_t)MF_KEY_LATCHED;
    for (uint32_t i = 0u; i < 22u; ++i) pkt[i] = lat[i];
    for (uint32_t i = 0u; i < 3u; ++i) { pkt[i*4+1] = 0u; pkt[i*4+2] = 0u; pkt[i*4+3] = 0u; }
    pkt[19] = 0u;
    uint8_t *b = (uint8_t *)pkt; b[0x3F] = 0u; b[0x41] = 0u; b[0x42] = 0u;
    if (press) { pkt[8] |= MF_JOY_CENTER; pkt[9] |= MF_JOY_CENTER; }
    else       { pkt[8] &= ~MF_JOY_CENTER; pkt[11] |= MF_JOY_CENTER; }
    ((void (*)(uint32_t, const uint32_t *))(uintptr_t)(MF_KEY_MSG_FN | 1u))(0u, pkt);
}
static void mf_tick(void *ctx, uint32_t now) {
    (void)ctx;
    if (s_state == 1u && (uint32_t)(now - s_t0) >= 60u) { send_joy(0); s_state = 0u; }
    if (*(const volatile uint8_t *)(uintptr_t)MF_DISP_MODE == 2u) return;
    if (*(const volatile uint8_t *)(uintptr_t)MF_LENS_MOUNTED != 0u) return;
    if (*(const volatile uint8_t *)(uintptr_t)MF_FOCUS_MODE_VA != 2u) return;
    uint8_t s1 = (*(const volatile uint32_t *)(uintptr_t)MF_HALF_SHUTTER != 0u) ? 1u : 0u;
    if (s1 && !s_prev && s_state == 0u) { send_joy(1); s_state = 1u; s_t0 = now; }
    s_prev = s1;
}
static int mf_reg(const S5P3Ctx *ctx) {
    if (!ctx || !ctx->query_service) return -1;
    s_sys   = (const S5P3SysSvc   *)ctx->query_service(S5P3_SVC_SYS,   1u);
    s_sched = (const S5P3SchedSvc *)ctx->query_service(S5P3_SVC_SCHED, 1u);
    return (s_sys && s_sched) ? 0 : -1;
}
static void mf_ready(const S5P3Ctx *ctx) {
    (void)ctx;
    if (s_sched && s_sched->add_timer) s_tmr = s_sched->add_timer(20u, mf_tick, 0);
}
static void mf_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t r) {
    (void)ctx; (void)r;
    if (s_state == 1u) { send_joy(0); s_state = 0u; }
    if (s_tmr != S5P3_INVALID_HANDLE && s_sched && s_sched->del_timer) (void)s_sched->del_timer(s_tmr);
    s_tmr = S5P3_INVALID_HANDLE;
}
static const S5P3Desc k_desc = { S5P3_DESC_MAGIC, S5P3_ABI_MAJOR, "MF Assist", 0u, mf_reg, mf_ready, mf_deinit };
__attribute__((section(".text.s5_plugin_entry"))) const S5P3Desc *s5_plugin_entry(void) { return &k_desc; }
