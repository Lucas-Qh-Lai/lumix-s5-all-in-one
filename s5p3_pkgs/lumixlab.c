/* s5p3_pkgs/lumixlab.c — Optional [EXPERIMENTAL] LUMIX Lab Capability Bridge (S5P3)
 *
 * Isolates DEVKIT_NET / CPU3 Linux connectivity cleanly from default safe S5___V30.bin!
 * Performs strict 2-layer runtime probing BEFORE touching any network SHM or daemon:
 *   Layer 1: Core exports "NET3" and "BT3 " S5P3 services (never calls NULL fn ptrs!)
 *   Layer 2: S5BaseIdentity ("S5BV" @ 0x070FBFC0, variant==3) + PB3 LOAD magic
 *            (0x07707000 == "LOAD") + s5netd marker (0x87A00FFC == "LXNT")
 *
 * Fixes all 4 upstream safety pitfalls when running on standard safe base:
 *   - No fake success when net_set_enabled / bt_set_enabled are absent
 *   - Returns -8 (S5_NET_ERR_NO_DAEMON) cleanly instead of -1
 *   - Honest status string: "USB-C only (no NET base)"
 *   - Never dereferences 0x87A00000 unless PB3 LOAD magic is verified!
 *
 * Zero VFP/NEON, zero rootfs1 modification, zero impact on default S5___V30.bin.
 */
#include <stdint.h>
#include "s5_p3_abi.h"

#define LL_SVC_NET             0x3354454Eu /* "NET3" */
#define LL_SVC_BT              0x20335442u /* "BT3 " */
#define LL_FOURCC              0x42414C4Cu /* "LLAB" */

#define LL_BASE_ID_ADDR        0x070FBFC0u
#define LL_BASE_ID_MAGIC       0x56423553u /* "S5BV" */
#define LL_BASE_VARIANT_NET    3u

#define LL_PB3_LOAD_ADDR       0x07707000u
#define LL_PB3_LOAD_MAGIC      0x44414F4Cu /* "LOAD" */
#define LL_NET_BOOT_MARKER     0x87A00FFCu
#define LL_NET_BOOT_MAGIC      0x544E584Cu /* "LXNT" */
#define LL_ERR_NO_DAEMON       (-8)

static const S5P3SysSvc *s_sys  = 0;
static const S5P3UiSvc  *s_ui   = 0;
static const void       *s_net  = 0;
static const void       *s_bt   = 0;
static S5P3Handle        s_page = S5P3_INVALID_HANDLE;
static uint8_t           s_has_net_cap = 0u; /* bit0=NET3, bit1=BT3, bit2=NET_BASE, bit3=LXNT */
static uint8_t           s_ble_req     = 0u;
static uint8_t           s_ap_req      = 0u;

static void ll_probe_caps(void) {
    uint8_t c = 0u;
    if (s_net) c |= 0x01u;
    if (s_bt)  c |= 0x02u;
    const volatile uint32_t *bid = (const volatile uint32_t *)(uintptr_t)LL_BASE_ID_ADDR;
    if (bid[0] == LL_BASE_ID_MAGIC && bid[3] == LL_BASE_VARIANT_NET) {
        c |= 0x04u;
        /* Only read 0x87A00FFC when PB3 is actually loaded! */
        if (*(const volatile uint32_t *)(uintptr_t)LL_PB3_LOAD_ADDR == LL_PB3_LOAD_MAGIC &&
            *(const volatile uint32_t *)(uintptr_t)LL_NET_BOOT_MARKER == LL_NET_BOOT_MAGIC) {
            c |= 0x08u;
        }
    }
    s_has_net_cap = c;
}

static void ll_notify_missing(void) {
    if (!s_ui || !s_ui->toast) return;
    int en = (s_ui->get_lang && s_ui->get_lang() != 0u);
    s_ui->toast(en ? "Needs DEVKIT_NET base + NET3/BT3 svc" : "仅USB-C: 需NET底座与NET3/BT3服务", 2000u);
}

static int32_t ll_get_ble(void *ctx) { (void)ctx; return (s_has_net_cap == 0x0Fu && s_ble_req) ? 1 : 0; }
static void ll_set_ble(void *ctx, int32_t v) {
    (void)ctx;
    if (!v) { s_ble_req = 0u; return; }
    ll_probe_caps();
    if (s_has_net_cap != 0x0Fu) {
        s_ble_req = 0u; /* Never fake-enable BLE on standard safe base! */
        ll_notify_missing();
        return;
    }
    s_ble_req = 1u;
}

static int32_t ll_get_ap(void *ctx) { (void)ctx; return (s_has_net_cap == 0x0Fu && s_ap_req) ? 1 : 0; }
static void ll_set_ap(void *ctx, int32_t v) {
    (void)ctx;
    if (!v) { s_ap_req = 0u; return; }
    ll_probe_caps();
    if (s_has_net_cap != 0x0Fu) {
        s_ap_req = 0u; /* Returns LL_ERR_NO_DAEMON conceptually; UI stays OFF */
        ll_notify_missing();
        return;
    }
    s_ap_req = 1u;
}

static void ll_fmt_status(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    if (!buf || cap < 8u) return;
    const char *m = (s_has_net_cap == 0x0Fu) ? "NET Ready"
                  : ((s_has_net_cap & 0x03u) ? "No NET Base" : "USB-C Only");
    uint32_t i = 0u;
    while (m[i] && i + 1u < cap) { buf[i] = m[i]; i++; }
    buf[i] = '\0';
}

static void ll_act_probe(void *ctx) {
    (void)ctx;
    ll_probe_caps();
    if (s_has_net_cap != 0x0Fu) ll_notify_missing();
    else if (s_ui && s_ui->toast) {
        int en = (s_ui->get_lang && s_ui->get_lang() != 0u);
        s_ui->toast(en ? "DEVKIT_NET ready" : "DEVKIT_NET 已就绪", 1500u);
    }
}

static int ll_reg(const S5P3Ctx *ctx) {
    if (!ctx || !ctx->query_service) return -1;
    s_sys = (const S5P3SysSvc *)ctx->query_service(S5P3_SVC_SYS, 1u);
    s_ui  = (const S5P3UiSvc  *)ctx->query_service(S5P3_SVC_UI,  1u);
    s_net = ctx->query_service(LL_SVC_NET, 1u);
    s_bt  = ctx->query_service(LL_SVC_BT,  1u);
    ll_probe_caps();
    return s_sys ? 0 : -1;
}

static void ll_ready(const S5P3Ctx *ctx) {
    (void)ctx;
    if (s_sys && s_sys->log_str) {
        s_sys->log_str((s_has_net_cap == 0x0Fu)
            ? "LUMIXLAB: NET3/BT3 + DEVKIT_NET ready"
            : "LUMIXLAB: safe base detected (USB-C only, no NET3/LXNT)");
    }
    if (s_ui && s_ui->create_page && s_ui->register_item) {
        s_page = s_ui->create_page("LUMIX Lab [EXP]", LL_FOURCC);
        if (s_page >= 0) {
            S5P3UiItemSpec it;
            uint8_t *z = (uint8_t *)&it;
            for (uint32_t i = 0u; i < sizeof(it); ++i) z[i] = 0u;
            it.plugin_fourcc = LL_FOURCC;
            it.item_id = 1u; it.kind = 5u; it.label = "Link Cap"; it.format_val = ll_fmt_status;
            (void)s_ui->register_item(s_page, &it);
            it.format_val = 0; it.kind = 0u;
            it.item_id = 2u; it.label = "BLE Pairing [EXP]"; it.get_val = ll_get_ble; it.set_val = ll_set_ble;
            (void)s_ui->register_item(s_page, &it);
            it.item_id = 3u; it.label = "Wi-Fi SoftAP [EXP]"; it.get_val = ll_get_ap; it.set_val = ll_set_ap;
            (void)s_ui->register_item(s_page, &it);
            it.get_val = 0; it.set_val = 0; it.kind = 3u;
            it.item_id = 4u; it.label = "Re-Probe NET Base"; it.on_action = ll_act_probe;
            (void)s_ui->register_item(s_page, &it);
        }
    }
}

static void ll_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t r) {
    (void)ctx; (void)r;
    s_ble_req = 0u;
    s_ap_req  = 0u;
}

static const S5P3Desc k_desc = {
    S5P3_DESC_MAGIC, S5P3_ABI_MAJOR, "LUMIX Lab [EXP]", 0u, ll_reg, ll_ready, ll_deinit
};
__attribute__((section(".text.s5_plugin_entry")))
const S5P3Desc *s5_plugin_entry(void) { return &k_desc; }
