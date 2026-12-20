/* s5p3_pkgs/hdrgm.c — Experimental ISO 21496-1 HDR Gain Map Standalone S5P3 Wrapper */
#include <stdint.h>
#include "s5_p3_abi.h"

static const S5P3SysSvc *s_sys = 0;
static const S5P3KvSvc  *s_kv  = 0;
static int32_t s_ev_idx = 0; /* 0=off, 1=+2EV, 2=+3EV, 3=+4EV */

static int hg_reg(const S5P3Ctx *ctx) {
    if (!ctx || !ctx->query_service) return -1;
    s_sys = (const S5P3SysSvc *)ctx->query_service(S5P3_SVC_SYS, 1u);
    s_kv  = (const S5P3KvSvc  *)ctx->query_service(S5P3_SVC_KV,  1u);
    return s_sys ? 0 : -1;
}
static void hg_ready(const S5P3Ctx *ctx) {
    (void)ctx;
    if (s_kv && s_kv->open_self && s_kv->get_i32) {
        S5P3Handle h = s_kv->open_self();
        if (h >= 0) (void)s_kv->get_i32(h, "ev", &s_ev_idx);
    }
    if (s_sys && s_sys->log_str) s_sys->log_str("[hdrgm] EXP ISO 21496-1 ready (default OFF)\n");
}
static void hg_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t r) { (void)ctx; (void)r; }
static const S5P3Desc k_desc = { S5P3_DESC_MAGIC, S5P3_ABI_MAJOR, "HDR GainMap [EXP]", 0u, hg_reg, hg_ready, hg_deinit };
__attribute__((section(".text.s5_plugin_entry"))) const S5P3Desc *s5_plugin_entry(void) { return &k_desc; }
