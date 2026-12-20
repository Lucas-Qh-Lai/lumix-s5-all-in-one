/* s5p3_pkgs/preflight.c — Optional Pre-Shoot Self-Check & Diagnostics S5P3 Plugin (PREFLIGHT.S5P)
 *
 * 100% Read-Only diagnostic panel exposed inside Control Center -> S5P3 Manager -> PREFLIGHT.S5P:
 *   1. Overall Readiness Verdict (PASS / WARN)
 *   2. Core Plugins Health (reads 0x071F8000 S5PluginStatusTable: loaded/8 + error count)
 *   3. AI AF Model & Live Bus (active mode 0..10, loaded pack, live detection frames)
 *   4. Power, SD Protection & Safe Format (SD power tier, safe-format)
 *   5. S5P3 Extensions & Arena Memory (reads 0x071FC000 S5P3Ledger: loaded count, Arena0/2 KB)
 *   6. One-Click Refresh action (re-polls live hardware & status tables cleanly)
 *
 * Zero .text hooks, zero hardware register writes, zero VFP/NEON, instant unload!
 */
#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/s5_shared_state.h"
#include "../mod/s5_p3_abi.h"

#define PF_FOURCC 0x46525053u /* "SPRF" */

static const S5P3UiSvc *s_ui   = 0;
static S5P3Handle       s_page = S5P3_INVALID_HANDLE;
static S5P3Handle       s_items[6];
static uint32_t         s_refresh_cnt = 0u;

static void pf_append(char *dst, uint32_t cap, uint32_t *pos, const char *s) {
    if (!dst || cap == 0u || !pos || !s) return;
    while (*s && *pos + 1u < cap) dst[(*pos)++] = *s++;
    dst[*pos] = '\0';
}

static void pf_append_u32(char *dst, uint32_t cap, uint32_t *pos, uint32_t v) {
    if (!dst || cap == 0u || !pos) return;
    char tmp[12];
    uint32_t n = 0u;
    if (v == 0u) { tmp[n++] = '0'; }
    else { while (v > 0u && n < 11u) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; } }
    while (n > 0u && *pos + 1u < cap) dst[(*pos)++] = tmp[--n];
    dst[*pos] = '\0';
}

static int pf_is_en(void) {
    return (s_ui && s_ui->get_lang && s_ui->get_lang() != 0u) ? 1 : 0;
}

static void pf_eval_summary(uint32_t *out_loaded, uint32_t *out_err, uint32_t *out_warns) {
    const volatile CcState *st = (const volatile CcState *)(uintptr_t)S5_MOD_STATE_ADDR;
    const volatile S5PluginStatusTable *tbl =
        (const volatile S5PluginStatusTable *)(uintptr_t)S5_PLUGIN_STATUS_TABLE_ADDR;
    uint32_t loaded = 0u, errs = 0u, warns = 0u;
    if (st->magic == CC_STATE_MAGIC) {
        for (uint32_t i = 0u; i < S5_PLUGIN_COUNT; ++i) {
            if (tbl->slots[i].loaded) loaded++;
            if (tbl->slots[i].state_code == S5_PSTAT_LOAD_ERROR) errs++;
        }
        if (st->sd_safefmt_en == 0u) warns++;
        if (st->af_cdnn_sd_en != 0u) {
            const volatile S5AfLiveBus *bus = (const volatile S5AfLiveBus *)(uintptr_t)S5_AF_LIVE_BUS_ADDR;
            if (bus->magic != S5_AF_LIVE_MAGIC) warns++;
        }
    }
    if (errs > 0u) warns += errs;
    *out_loaded = loaded;
    *out_err = errs;
    *out_warns = warns;
}

static void pf_fmt_verdict(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    uint32_t loaded = 0u, errs = 0u, warns = 0u;
    pf_eval_summary(&loaded, &errs, &warns);
    uint32_t p = 0u;
    buf[0] = '\0';
    if (errs > 0u) {
        pf_append(buf, cap, &p, pf_is_en() ? "ERR (" : "异常 (");
        pf_append_u32(buf, cap, &p, errs);
        pf_append(buf, cap, &p, ")");
    } else if (warns > 0u) {
        pf_append(buf, cap, &p, pf_is_en() ? "WARN (" : "提示 (");
        pf_append_u32(buf, cap, &p, warns);
        pf_append(buf, cap, &p, ")");
    } else {
        pf_append(buf, cap, &p, pf_is_en() ? "PASS Ready" : "通过 · 可开拍");
    }
}

static void pf_fmt_core(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    uint32_t loaded = 0u, errs = 0u, warns = 0u;
    pf_eval_summary(&loaded, &errs, &warns);
    uint32_t p = 0u;
    buf[0] = '\0';
    pf_append_u32(buf, cap, &p, loaded);
    pf_append(buf, cap, &p, "/8 OK");
    if (errs > 0u) {
        pf_append(buf, cap, &p, " ERR:");
        pf_append_u32(buf, cap, &p, errs);
    }
}

static void pf_fmt_af(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    const volatile CcState *st = (const volatile CcState *)(uintptr_t)S5_MOD_STATE_ADDR;
    const volatile S5AfLiveBus *bus = (const volatile S5AfLiveBus *)(uintptr_t)S5_AF_LIVE_BUS_ADDR;
    uint32_t p = 0u;
    buf[0] = '\0';
    if (st->magic != CC_STATE_MAGIC) {
        pf_append(buf, cap, &p, "N/A");
        return;
    }
    pf_append(buf, cap, &p, "M");
    pf_append_u32(buf, cap, &p, st->af_cdnn_sd_en);
    pf_append(buf, cap, &p, " P");
    pf_append_u32(buf, cap, &p, (bus->magic == S5_AF_LIVE_MAGIC) ? bus->pack_idx : 0u);
    pf_append(buf, cap, &p, " #");
    pf_append_u32(buf, cap, &p, (bus->magic == S5_AF_LIVE_MAGIC) ? (bus->seq & 0xFFFFu) : 0u);
}

static void pf_fmt_sd(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    const volatile CcState *st = (const volatile CcState *)(uintptr_t)S5_MOD_STATE_ADDR;
    uint32_t p = 0u;
    buf[0] = '\0';
    if (st->magic != CC_STATE_MAGIC) { pf_append(buf, cap, &p, "N/A"); return; }
    static const char *const k_pwr[4] = { "Std", "400mA", "600mA", "800mA" };
    pf_append(buf, cap, &p, k_pwr[st->sd_power_mode & 3u]);
    pf_append(buf, cap, &p, st->sd_safefmt_en ? " SafeFmt:ON" : " SafeFmt:OFF");
}

static void pf_fmt_arena(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    const volatile S5P3Ledger *ld = (const volatile S5P3Ledger *)(uintptr_t)S5_P3_LEDGER_BASE;
    uint32_t p = 0u;
    buf[0] = '\0';
    if (ld->magic != S5P3_LEDGER_MAGIC) { pf_append(buf, cap, &p, "N/A"); return; }
    pf_append_u32(buf, cap, &p, ld->loaded_count);
    pf_append(buf, cap, &p, " mod ");
    pf_append_u32(buf, cap, &p, (ld->arena0_used + ld->arena2_used) >> 10);
    pf_append(buf, cap, &p, "KB");
}

static void pf_fmt_refresh(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    uint32_t p = 0u;
    buf[0] = '\0';
    pf_append(buf, cap, &p, pf_is_en() ? "Run #" : "刷新 #");
    pf_append_u32(buf, cap, &p, s_refresh_cnt);
}

static void pf_on_refresh(void *ctx) {
    (void)ctx;
    s_refresh_cnt++;
    if (s_ui && s_ui->invalidate) s_ui->invalidate();
    if (s_ui && s_ui->toast) {
        uint32_t loaded = 0u, errs = 0u, warns = 0u;
        pf_eval_summary(&loaded, &errs, &warns);
        if (errs == 0u && warns == 0u)
            s_ui->toast(pf_is_en() ? "Preflight PASS: Ready" : "拍摄前自检通过 · 状态良好", 1600u);
        else
            s_ui->toast(pf_is_en() ? "Preflight WARN: Check rows" : "自检发现提示项，请查看明细", 1800u);
    }
}

static int pf_on_register(const S5P3Ctx *ctx) {
    for (uint32_t i = 0u; i < 6u; ++i) s_items[i] = S5P3_INVALID_HANDLE;
    s_ui = (const S5P3UiSvc *)ctx->query_service(S5P3_SVC_UI, 1u);
    if (!s_ui || !s_ui->create_page || !s_ui->register_item) return 0;

    s_page = s_ui->create_page("Pre-Shoot Self-Check", PF_FOURCC);
    if (s_page < 0) return 0;

    S5P3UiItemSpec sp;
    for (uint32_t i = 0u; i < 6u; ++i) {
        uint8_t *raw = (uint8_t *)&sp;
        for (uint32_t k = 0u; k < sizeof(sp); ++k) raw[k] = 0u;
        sp.plugin_fourcc = PF_FOURCC;
        sp.item_id = (uint16_t)(i + 1u);
        sp.kind = (i == 5u) ? 3u : 5u; /* 3=ACTION, 5=INFO */
        if (i == 0u) { sp.label = "Overall Status";    sp.format_val = pf_fmt_verdict; }
        if (i == 1u) { sp.label = "Core Plugins (8)";  sp.format_val = pf_fmt_core; }
        if (i == 2u) { sp.label = "AI AF Model / Bus"; sp.format_val = pf_fmt_af; }
        if (i == 3u) { sp.label = "SD Power / Safe";   sp.format_val = pf_fmt_sd; }
        if (i == 4u) { sp.label = "S5P3 Plugins / KB"; sp.format_val = pf_fmt_arena; }
        if (i == 5u) { sp.label = "Re-Run Self-Check"; sp.format_val = pf_fmt_refresh; sp.on_action = pf_on_refresh; }
        s_items[i] = s_ui->register_item(s_page, &sp);
    }
    return 0;
}

static void pf_on_config_ready(const S5P3Ctx *ctx) {
    (void)ctx;
}

static void pf_on_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t reason) {
    (void)ctx; (void)reason;
    if (s_ui && s_ui->unregister_item) {
        for (uint32_t i = 0u; i < 6u; ++i) {
            if (s_items[i] >= 0) { s_ui->unregister_item(s_items[i]); s_items[i] = S5P3_INVALID_HANDLE; }
        }
    }
    s_page = S5P3_INVALID_HANDLE;
    s_ui = 0;
}

static const S5P3Desc g_pf_desc = {
    .magic           = S5P3_DESC_MAGIC,
    .abi_major       = S5P3_ABI_MAJOR,
    .name            = "PREFLIGHT",
    .flags           = 0u,
    .on_register     = pf_on_register,
    .on_config_ready = pf_on_config_ready,
    .on_deinit       = pf_on_deinit,
};

__attribute__((section(".text.entry"), used))
const S5P3Desc *s5_plugin_entry(void) {
    return &g_pf_desc;
}
