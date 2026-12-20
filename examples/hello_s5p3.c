/* examples/hello_s5p3.c — Minimal Bidirectional Luminol ABI v3 ("S5P3") Plugin Example
 *
 * Compiles with:
 *   .venv/bin/python tools/build_s5p3.py examples/hello_s5p3.c -o dist/MODS/HELLO.S5P
 *
 * Runs unmodified inside BOTH:
 *   - lumix-s5-all-in-one v1.2.0 (A:\MODS\LIST.TXT)
 *   - vanilla LumiMod/Luminol (A:\MODS\LIST.TXT)
 */
#include <stdint.h>
#include "s5_p3_abi.h"

static const S5P3SysSvc *s_sys = 0;
static const S5P3KvSvc  *s_kv  = 0;
static uint32_t          s_hits = 0u;
static int32_t           s_en   = 0;

static int hello_on_register(const S5P3Ctx *ctx) {
    if (!ctx || ctx->abi_major != S5P3_ABI_MAJOR || !ctx->query_service)
        return -1;
    s_sys = (const S5P3SysSvc *)ctx->query_service(S5P3_SVC_SYS, 1u);
    s_kv  = (const S5P3KvSvc  *)ctx->query_service(S5P3_SVC_KV,  1u);
    if (!s_sys) return -1;
    s_hits++;
    if (s_sys->log_str) s_sys->log_str("[hello] registered on S5P3 ABI v3\n");
    return 0;
}

static void hello_on_config_ready(const S5P3Ctx *ctx) {
    (void)ctx;
    if (s_kv && s_kv->open_self && s_kv->get_i32) {
        S5P3Handle h = s_kv->open_self();
        int32_t v = 0;
        if (h >= 0 && s_kv->get_i32(h, "en", &v) == 0) s_en = v ? 1 : 0;
    }
    s_hits++;
    if (s_sys && s_sys->log_str) s_sys->log_str("[hello] config ready\n");
}

static void hello_on_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t reason) {
    (void)ctx; (void)reason;
    if (s_sys && s_sys->log_str) s_sys->log_str("[hello] deinit clean\n");
}

static const S5P3Desc k_hello_desc = {
    .magic           = S5P3_DESC_MAGIC,
    .abi_major       = S5P3_ABI_MAJOR,
    .name            = "Hello S5P3",
    .flags           = 0u,
    .on_register     = hello_on_register,
    .on_config_ready = hello_on_config_ready,
    .on_deinit       = hello_on_deinit,
};

__attribute__((section(".text.s5_plugin_entry")))
const S5P3Desc *s5_plugin_entry(void) {
    return &k_hello_desc;
}
