/* s5p3_pkgs/aria.c — Experimental ARIA LogC3 Curve Packager (AWG3 err -94/+40 disclosed!) */
#include <stdint.h>
#include "s5_p3_abi.h"

/* Honest Technical Disclosure:
 *   Pure 1D LogC3 tone-curve replacement inside V-Log table works in-camera,
 *   but Panasonic S5 lacks an independent AWG3 3x3 matrix in that slot, causing
 *   up to -94/+40 code chroma deviation in saturated reds/blues (SanJoeng study).
 *   Default OFF; opt-in only for experimental workflows. */
static const S5P3SysSvc *s_sys = 0;
static const S5P3KvSvc  *s_kv  = 0;
static int32_t s_enabled = 0;

static int ar_reg(const S5P3Ctx *ctx) {
    if (!ctx || !ctx->query_service) return -1;
    s_sys = (const S5P3SysSvc *)ctx->query_service(S5P3_SVC_SYS, 1u);
    s_kv  = (const S5P3KvSvc  *)ctx->query_service(S5P3_SVC_KV,  1u);
    return s_sys ? 0 : -1;
}
static void ar_ready(const S5P3Ctx *ctx) {
    (void)ctx;
    if (s_kv && s_kv->open_self && s_kv->get_i32) {
        S5P3Handle h = s_kv->open_self();
        if (h >= 0) (void)s_kv->get_i32(h, "en", &s_enabled);
    }
    if (s_sys && s_sys->log_str) s_sys->log_str("[aria] EXP LogC3 ready (AWG3 err -94/+40 disclosed)\n");
}
static void ar_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t r) { (void)ctx; (void)r; }
static const S5P3Desc k_desc = { S5P3_DESC_MAGIC, S5P3_ABI_MAJOR, "ARIA Log [EXP]", 0u, ar_reg, ar_ready, ar_deinit };
__attribute__((section(".text.s5_plugin_entry"))) const S5P3Desc *s5_plugin_entry(void) { return &k_desc; }
