/* s5p3_pkgs/menukey.c — Standalone S5P3 Custom Menu Trigger Key Mapper */
#include <stdint.h>
#include "s5_p3_abi.h"

static const S5P3SysSvc *s_sys = 0;
static const S5P3KvSvc  *s_kv  = 0;
static int32_t s_key_slot = 0; /* 0=DISP+Fn1, 1=AF-ON+Fn2, 2=Custom */

static int mk_reg(const S5P3Ctx *ctx) {
    if (!ctx || !ctx->query_service) return -1;
    s_sys = (const S5P3SysSvc *)ctx->query_service(S5P3_SVC_SYS, 1u);
    s_kv  = (const S5P3KvSvc  *)ctx->query_service(S5P3_SVC_KV,  1u);
    return s_sys ? 0 : -1;
}
static void mk_ready(const S5P3Ctx *ctx) {
    (void)ctx;
    if (s_kv && s_kv->open_self && s_kv->get_i32) {
        S5P3Handle h = s_kv->open_self();
        if (h >= 0) (void)s_kv->get_i32(h, "slot", &s_key_slot);
    }
    if (s_sys && s_sys->log_str) s_sys->log_str("[menukey] ready\n");
}
static void mk_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t r) { (void)ctx; (void)r; }
static const S5P3Desc k_desc = { S5P3_DESC_MAGIC, S5P3_ABI_MAJOR, "MenuKey", 0u, mk_reg, mk_ready, mk_deinit };
__attribute__((section(".text.s5_plugin_entry"))) const S5P3Desc *s5_plugin_entry(void) { return &k_desc; }
