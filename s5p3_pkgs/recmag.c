/* s5p3_pkgs/recmag.c — Optional [EXPERIMENTAL] In-Recording Magnify Gate Probe (READ-ONLY!)
 *
 * SAFETY DESIGN:
 *   Static RE proved 0x0B3939D8 (0x0B392E90 + 0xB48) has 146 read-only sites across PB1
 *   and zero writes. Globally forcing 0x0B3939D8 = 0 would corrupt video recording finalization!
 *   Blindly patching 0x87320A20 / 0x87312802 is also unsafe without live-hit confirmation.
 *
 *   Therefore, RECMAG.S5P ships as a 100% READ-ONLY diagnostic probe:
 *     - Records live transitions of REC (0x0B3939D8), AF/MF (0x08CC1818), lens (0x090C66D4),
 *       PB1 gate flags (0x0B3978C2, 0x0B397590), and half-shutter (0x090C6094).
 *     - Dumps concise snapshots to A:\S5_DK.LOG when the user enables debug logging.
 *     - Zero writes to firmware RAM or .text; safe to load/unload at any time!
 */
#include <stdint.h>
#include "s5_p3_abi.h"

#define RM_VA_REC_FLAG     0x0B3939D8u /* 0x0B392E90 + 0xB48 (read-only!) */
#define RM_VA_PB1_78C2     0x0B3978C2u
#define RM_VA_PB1_7590     0x0B397590u
#define RM_VA_FOCUS_MODE   0x08CC1818u /* 0=AFS, 1=AFC, 2=MF */
#define RM_VA_ELEC_LENS    0x090C66D4u
#define RM_VA_HALF_SHUTTER 0x090C6094u
#define RM_FOURCC          0x474D4352u /* "RCMG" */

static const S5P3SysSvc   *s_sys   = 0;
static const S5P3SchedSvc *s_sched = 0;
static const S5P3UiSvc    *s_ui    = 0;
static S5P3Handle          s_tmr   = S5P3_INVALID_HANDLE;
static S5P3Handle          s_page  = S5P3_INVALID_HANDLE;
static uint32_t            s_last_sig = 0xFFFFFFFFu;
static uint32_t            s_samples  = 0u;

static void rm_put_hex(char *dst, uint32_t v, int nibbles) {
    static const char k_hex[] = "0123456789ABCDEF";
    for (int i = nibbles - 1; i >= 0; --i) {
        *dst++ = k_hex[(v >> (i * 4)) & 0xFu];
    }
}

static void rm_dump_snapshot(const char *tag) {
    if (!s_sys || !s_sys->log_str) return;
    uint8_t rec  = *(const volatile uint8_t  *)(uintptr_t)RM_VA_REC_FLAG;
    uint8_t fmod = *(const volatile uint8_t  *)(uintptr_t)RM_VA_FOCUS_MODE;
    uint8_t lens = *(const volatile uint8_t  *)(uintptr_t)RM_VA_ELEC_LENS;
    uint8_t g1   = *(const volatile uint8_t  *)(uintptr_t)RM_VA_PB1_78C2;
    uint32_t g2  = *(const volatile uint32_t *)(uintptr_t)RM_VA_PB1_7590;
    uint32_t s1  = *(const volatile uint32_t *)(uintptr_t)RM_VA_HALF_SHUTTER;

    char buf[72];
    uint32_t p = 0u;
    for (uint32_t i = 0u; tag[i] && p < 16u; ++i) buf[p++] = tag[i];
    buf[p++] = ' '; buf[p++] = 'R'; buf[p++] = ':'; rm_put_hex(buf + p, rec, 2); p += 2u;
    buf[p++] = ' '; buf[p++] = 'F'; buf[p++] = ':'; rm_put_hex(buf + p, fmod, 2); p += 2u;
    buf[p++] = ' '; buf[p++] = 'L'; buf[p++] = ':'; rm_put_hex(buf + p, lens, 2); p += 2u;
    buf[p++] = ' '; buf[p++] = 'G'; buf[p++] = ':'; rm_put_hex(buf + p, g1, 2); p += 2u;
    buf[p++] = '/'; rm_put_hex(buf + p, (g2 >> 30) & 1u, 1); p += 1u;
    buf[p++] = ' '; buf[p++] = 'S'; buf[p++] = ':'; rm_put_hex(buf + p, s1 ? 1u : 0u, 1); p += 1u;
    buf[p] = '\0';
    s_sys->log_str(buf);
}

static void rm_tick(void *ctx, uint32_t now_ms) {
    (void)ctx; (void)now_ms;
    uint8_t rec  = *(const volatile uint8_t *)(uintptr_t)RM_VA_REC_FLAG;
    uint8_t fmod = *(const volatile uint8_t *)(uintptr_t)RM_VA_FOCUS_MODE;
    uint8_t lens = *(const volatile uint8_t *)(uintptr_t)RM_VA_ELEC_LENS;
    uint8_t s1   = (*(const volatile uint32_t *)(uintptr_t)RM_VA_HALF_SHUTTER != 0u) ? 1u : 0u;
    uint32_t sig = ((uint32_t)rec << 24) | ((uint32_t)fmod << 16) | ((uint32_t)lens << 8) | s1;
    if (sig != s_last_sig) {
        s_last_sig = sig;
        s_samples++;
        rm_dump_snapshot("RECMAG");
    }
}

static void rm_act_dump(void *ctx) {
    (void)ctx;
    rm_dump_snapshot("RECMAG_BTN");
    if (s_sys && s_sys->log_flush) (void)s_sys->log_flush();
    if (s_ui && s_ui->toast) {
        int en = (s_ui->get_lang && s_ui->get_lang() != 0u);
        s_ui->toast(en ? "RECMAG snapshot logged (RO)" : "已记录只读诊断快照", 1400u);
    }
}

static void rm_fmt_state(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    if (!buf || cap < 16u) return;
    uint8_t rec  = *(const volatile uint8_t *)(uintptr_t)RM_VA_REC_FLAG;
    uint8_t fmod = *(const volatile uint8_t *)(uintptr_t)RM_VA_FOCUS_MODE;
    buf[0] = 'R'; buf[1] = ':'; rm_put_hex(buf + 2, rec, 2);
    buf[4] = ' '; buf[5] = 'F'; buf[6] = ':'; rm_put_hex(buf + 7, fmod, 2);
    buf[9] = ' '; buf[10] = 'R'; buf[11] = 'O'; buf[12] = '\0';
}

static int rm_reg(const S5P3Ctx *ctx) {
    if (!ctx || !ctx->query_service) return -1;
    s_sys   = (const S5P3SysSvc   *)ctx->query_service(S5P3_SVC_SYS,   1u);
    s_sched = (const S5P3SchedSvc *)ctx->query_service(S5P3_SVC_SCHED, 1u);
    s_ui    = (const S5P3UiSvc    *)ctx->query_service(S5P3_SVC_UI,    1u);
    return (s_sys && s_sched) ? 0 : -1;
}

static void rm_ready(const S5P3Ctx *ctx) {
    (void)ctx;
    rm_dump_snapshot("RECMAG_INIT");
    if (s_sched && s_sched->add_timer) s_tmr = s_sched->add_timer(100u, rm_tick, 0);
    if (s_ui && s_ui->create_page && s_ui->register_item) {
        s_page = s_ui->create_page("RecMag Probe [EXP]", RM_FOURCC);
        if (s_page >= 0) {
            S5P3UiItemSpec it;
            uint8_t *z = (uint8_t *)&it;
            for (uint32_t i = 0u; i < sizeof(it); ++i) z[i] = 0u;
            it.plugin_fourcc = RM_FOURCC;
            it.item_id = 1u; it.kind = 5u; it.label = "Gate (RO)"; it.format_val = rm_fmt_state;
            (void)s_ui->register_item(s_page, &it);
            it.format_val = 0; it.kind = 3u;
            it.item_id = 2u; it.label = "Dump Diag Snapshot"; it.on_action = rm_act_dump;
            (void)s_ui->register_item(s_page, &it);
        }
    }
}

static void rm_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t r) {
    (void)ctx; (void)r;
    if (s_tmr != S5P3_INVALID_HANDLE && s_sched && s_sched->del_timer) (void)s_sched->del_timer(s_tmr);
    s_tmr = S5P3_INVALID_HANDLE;
}

static const S5P3Desc k_desc = {
    S5P3_DESC_MAGIC, S5P3_ABI_MAJOR, "RecMag Probe [EXP]", 0u, rm_reg, rm_ready, rm_deinit
};
__attribute__((section(".text.s5_plugin_entry")))
const S5P3Desc *s5_plugin_entry(void) { return &k_desc; }
