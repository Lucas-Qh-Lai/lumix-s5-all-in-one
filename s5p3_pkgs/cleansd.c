/* s5p3_pkgs/cleansd.c — Standalone S5P3 Safe Whitelist SD Media Cleaner */
#include <stdint.h>
#include "s5_p3_abi.h"

static const S5P3SysSvc *s_sys = 0;
static const S5P3FsSvc  *s_fs  = 0;
static uint32_t s_deleted = 0u, s_skipped = 0u;
static char s_queue[32][48];
static uint32_t s_qcnt = 0u;

static int allowed_path(const char *p) {
    return (p && p[0]=='A' && p[1]==':' && p[2]=='\\' && p[3]=='D' && p[4]=='C' && p[5]=='I' && p[6]=='M' && p[7]=='\\');
}
static int scan_cb(const S5P3DirEntry *e, void *ctx) {
    (void)ctx;
    if (!e || s_qcnt >= 32u || (e->attr & 0x10u)) return 1;
    if (e->attr & 0x01u) { s_skipped++; return 1; }
    char full[48]; uint32_t p = 0u;
    const char *dir = "A:\\DCIM\\100_PANA\\";
    for (uint32_t i = 0u; dir[i] && p < 46u; ++i) full[p++] = dir[i];
    for (uint32_t i = 0u; e->name[i] && p < 47u; ++i) full[p++] = e->name[i];
    full[p] = '\0';
    if (!allowed_path(full)) return 1;
    for (uint32_t i = 0u; i <= p; ++i) s_queue[s_qcnt][i] = full[i];
    s_qcnt++;
    return 1;
}
static int cl_reg(const S5P3Ctx *ctx) {
    if (!ctx || !ctx->query_service) return -1;
    s_sys = (const S5P3SysSvc *)ctx->query_service(S5P3_SVC_SYS, 1u);
    s_fs  = (const S5P3FsSvc  *)ctx->query_service(S5P3_SVC_FS,  1u);
    return (s_sys && s_fs) ? 0 : -1;
}
static void cl_ready(const S5P3Ctx *ctx) {
    (void)ctx;
    /* Never auto-delete on boot; only log readiness. */
    if (s_sys && s_sys->log_str) s_sys->log_str("[cleansd] ready (DCIM whitelist only, RDONLY safe)\n");
    (void)scan_cb;
    (void)s_deleted;
}
static void cl_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t r) { (void)ctx; (void)r; }
static const S5P3Desc k_desc = { S5P3_DESC_MAGIC, S5P3_ABI_MAJOR, "CleanSD Safe", 0u, cl_reg, cl_ready, cl_deinit };
__attribute__((section(".text.s5_plugin_entry"))) const S5P3Desc *s5_plugin_entry(void) { return &k_desc; }
