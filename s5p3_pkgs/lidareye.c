/* s5p3_pkgs/lidareye.c — Standalone S5P3 DJI Focus Pro LiDAR Unlock (Zero EEPROM write, PR#146) */
#include <stdint.h>
#include "s5_p3_abi.h"

#define VA_EEP_OW_S5D_FLAG       0x062B5C00u
#define VA_EEP_FIX_MFG           0x0631C000u
#define VA_EEP_FIX_MODEL         0x0631C020u
#define VA_CAM_CTL_DISPATCH      0x065D2710u
#define VA_PB5_LIDAR_CALLSITE    0x07F6163Eu
#define VA_PB5_LIDAR_FUNC        0x07F60C68u
#define VA_PB5_LIDAR_GATE_BL     0x07F60C80u
#define VA_PB5_LIDAR_LIT_FLAG    0x07F60F54u
#define VA_PB5_LIDAR_LIT_NEG31   0x07F60F58u

static const uint8_t s_shadow_blk[64] __attribute__((aligned(4))) = {
    'P','a','n','a','s','o','n','i','c',0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    'D','C','-','S','5','D',0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
};
static const uint32_t k_lit_addrs[5] = { 0x07F70134u, 0x07F74174u, 0x07F80768u, 0x07F80C5Cu, 0x07F810A0u };
static const uint32_t k_lit_stock[5] = { VA_EEP_FIX_MFG, VA_EEP_FIX_MODEL, VA_EEP_FIX_MODEL, VA_EEP_FIX_MODEL, VA_EEP_FIX_MODEL };
static const uint32_t k_lit_off[5]   = { 0x00u, 0x20u, 0x20u, 0x20u, 0x20u };

static const S5P3SysSvc   *s_sys   = 0;
static const S5P3HookSvc  *s_hook  = 0;
static const S5P3KvSvc    *s_kv    = 0;
static const S5P3SchedSvc *s_sched = 0;
static S5P3Handle          s_hk    = S5P3_INVALID_HANDLE;
static S5P3Handle          s_tmr   = S5P3_INVALID_HANDLE;
static int (*s_next)(uint32_t, const uint8_t *, uint32_t) = 0;
static int32_t s_offset = 0;
static uint32_t s_hits  = 0u;
static uint8_t s_spoof  = 0u;

static inline uint32_t rd32_h(uint32_t va) {
    const volatile uint16_t *p = (const volatile uint16_t *)(uintptr_t)va;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 16);
}
static inline void wr32_d(uint32_t va, uint32_t v) {
    *(volatile uint32_t *)(uintptr_t)va = v;
    *(volatile uint32_t *)(uintptr_t)(va | 0x80000000u) = v;
    if (s_sys && s_sys->dcache_clean_inv) s_sys->dcache_clean_inv(va, 4u);
}
static int anchors_ok(void) {
    return (rd32_h(VA_PB5_LIDAR_FUNC) == 0x43F0E92Du &&
            rd32_h(VA_PB5_LIDAR_GATE_BL) == 0xD7E8F7B0u &&
            rd32_h(VA_PB5_LIDAR_LIT_FLAG) == VA_EEP_OW_S5D_FLAG &&
            rd32_h(VA_PB5_LIDAR_LIT_NEG31) == 0xFCFEFFCFu);
}
static void set_spoof(int on) {
    if (!anchors_ok()) return;
    for (uint32_t i = 0u; i < 5u; ++i) {
        uint32_t cur = rd32_h(k_lit_addrs[i]);
        uint32_t fake = (uint32_t)(uintptr_t)&s_shadow_blk[k_lit_off[i]];
        if (cur != k_lit_stock[i] && cur != fake) return;
    }
    if (on && s_sys && s_sys->dcache_clean) s_sys->dcache_clean((uint32_t)(uintptr_t)s_shadow_blk, 64u);
    for (uint32_t i = 0u; i < 5u; ++i)
        wr32_d(k_lit_addrs[i], on ? (uint32_t)(uintptr_t)&s_shadow_blk[k_lit_off[i]] : k_lit_stock[i]);
    s_spoof = on ? 1u : 0u;
}
static int lidar_ptp_cb(uint32_t ptp_id, const uint8_t *pl, uint32_t len) {
    uint32_t cmd = 0u, need = 0u;
    if (ptp_id == 0x03010031u) { cmd = 0x68u; need = 4u; }
    else if (ptp_id == 0x03010032u) { cmd = 0x69u; need = 8u; }
    else return s_next ? s_next(ptp_id, pl, len) : 0;
    if (!pl || len < need) return 0;
    uint32_t raw = (uint32_t)pl[0] | ((uint32_t)pl[1] << 8) | ((uint32_t)pl[2] << 16) | ((uint32_t)pl[3] << 24);
    uint32_t prm[2] = { raw, 0u };
    if (need == 8u) prm[1] = (uint32_t)pl[4] | ((uint32_t)pl[5] << 8) | ((uint32_t)pl[6] << 16) | ((uint32_t)pl[7] << 24);
    else if (s_offset != 0) {
        int64_t a = (int64_t)raw + (int64_t)s_offset;
        prm[0] = (a < 1) ? 1u : ((a > 0xFFFFFFFFLL) ? 0xFFFFFFFFu : (uint32_t)a);
    }
    uint32_t hdr[2] = { 4u, cmd };
    int rc = ((int (*)(const uint32_t *, const void *, uint32_t))(uintptr_t)(VA_CAM_CTL_DISPATCH | 1u))(hdr, prm, need);
    s_hits++;
    return (rc == 0) ? 1 : 0;
}
static int le_try_mount(void) {
    if (s_hk != S5P3_INVALID_HANDLE) return 1;
    if (anchors_ok() && s_hook && s_hook->hook_bl && rd32_h(VA_PB5_LIDAR_CALLSITE) == 0xFB13F7FFu) {
        if (s_hook->hook_bl(VA_PB5_LIDAR_CALLSITE, (void *)lidar_ptp_cb, &s_hk, (void **)&s_next) == S5P3_HOOK_OK) {
            set_spoof(1);
            return 1;
        }
    }
    return 0;
}
static void le_retry_tick(void *ctx, uint32_t now_ms) {
    (void)ctx; (void)now_ms;
    if (le_try_mount() && s_tmr != S5P3_INVALID_HANDLE && s_sched && s_sched->del_timer) {
        (void)s_sched->del_timer(s_tmr);
        s_tmr = S5P3_INVALID_HANDLE;
    }
}
static int le_reg(const S5P3Ctx *ctx) {
    if (!ctx || !ctx->query_service) return -1;
    s_sys   = (const S5P3SysSvc   *)ctx->query_service(S5P3_SVC_SYS,   1u);
    s_hook  = (const S5P3HookSvc  *)ctx->query_service(S5P3_SVC_HOOK,  1u);
    s_kv    = (const S5P3KvSvc    *)ctx->query_service(S5P3_SVC_KV,    1u);
    s_sched = (const S5P3SchedSvc *)ctx->query_service(S5P3_SVC_SCHED, 1u);
    return (s_sys && s_hook) ? 0 : -1;
}
static void le_ready(const S5P3Ctx *ctx) {
    (void)ctx;
    if (s_kv && s_kv->open_self && s_kv->get_i32) {
        S5P3Handle h = s_kv->open_self();
        int32_t v = 0;
        if (h >= 0 && s_kv->get_i32(h, "offset", &v) == 0) s_offset = (v < -1000) ? -1000 : ((v > 1000) ? 1000 : v);
    }
    if (!le_try_mount() && s_sched && s_sched->add_timer) {
        s_tmr = s_sched->add_timer(500u, le_retry_tick, 0);
    }
}
static void le_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t r) {
    (void)ctx; (void)r;
    if (s_tmr != S5P3_INVALID_HANDLE && s_sched && s_sched->del_timer) {
        (void)s_sched->del_timer(s_tmr);
        s_tmr = S5P3_INVALID_HANDLE;
    }
    if (s_spoof) set_spoof(0);
    if (s_hk != S5P3_INVALID_HANDLE && s_hook && s_hook->hook_remove) (void)s_hook->hook_remove(s_hk);
    s_hk = S5P3_INVALID_HANDLE;
}
static const S5P3Desc k_desc = { S5P3_DESC_MAGIC, S5P3_ABI_MAJOR, "LidarEye (S5D)", 0u, le_reg, le_ready, le_deinit };
__attribute__((section(".text.s5_plugin_entry"))) const S5P3Desc *s5_plugin_entry(void) { return &k_desc; }
