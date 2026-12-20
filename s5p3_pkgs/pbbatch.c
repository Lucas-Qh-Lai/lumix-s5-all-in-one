/* s5p3_pkgs/pbbatch.c — Standalone S5P3 Playback Range/Multi-Delete Helper */
#include <stdint.h>
#include "s5_p3_abi.h"

static const S5P3SysSvc *s_sys = 0;
static int pb_reg(const S5P3Ctx *ctx) {
    if (!ctx || !ctx->query_service) return -1;
    s_sys = (const S5P3SysSvc *)ctx->query_service(S5P3_SVC_SYS, 1u);
    return s_sys ? 0 : -1;
}
static void pb_ready(const S5P3Ctx *ctx) {
    (void)ctx;
    if (s_sys && s_sys->log_str) s_sys->log_str("[pbbatch] playback batch helper ready\n");
}
static void pb_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t r) { (void)ctx; (void)r; }
static const S5P3Desc k_desc = { S5P3_DESC_MAGIC, S5P3_ABI_MAJOR, "PB Batch Delete", 0u, pb_reg, pb_ready, pb_deinit };
__attribute__((section(".text.s5_plugin_entry"))) const S5P3Desc *s5_plugin_entry(void) { return &k_desc; }
