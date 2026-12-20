/* s5p3_pkgs/aftune.c — Optional AI AF Tuning Panel S5P3 Plugin (AFTUNE.S5P)
 *
 * Exposes safe, clamped real-time tuning knobs for S5_AF.S5P via S5V12ExtState + KV3:
 *   1. AF Tuning Master Switch (OFF / ON)
 *   2. Detection Confidence Gate (0=Sensitive 0.35 / 1=Standard 0.45 / 2=Strict 0.55)
 *   3. One-Euro Tracking Smoothness (0=Snappy / 1=Balanced / 2=Cinema-Smooth)
 *   4. Release Anti-Pulse Vote Threshold (0=2-Vote Fast / 1=3-Vote Std / 2=4-Vote Steady)
 *   5. Reset Tuning to Stock Defaults
 *
 * Unloading AFTUNE.S5P immediately clears ext->af_tune_active = 0 (zero residual side effect).
 * Zero .text hooks, zero VFP/NEON!
 */
#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/s5_p3_abi.h"

#define AFT_FOURCC 0x54464153u /* "SAFT" */

static const S5P3KvSvc *s_kv   = 0;
static const S5P3UiSvc *s_ui   = 0;
static S5P3Handle       s_kv_h = S5P3_INVALID_HANDLE;
static S5P3Handle       s_page = S5P3_INVALID_HANDLE;
static S5P3Handle       s_items[5];

static uint8_t s_enable = 1u;
static uint8_t s_conf   = 1u; /* 0=0.35, 1=0.45, 2=0.55 */
static uint8_t s_smooth = 1u; /* 0=Snappy, 1=Balanced, 2=Cinema */
static uint8_t s_vote   = 1u; /* 0=2-vote, 1=3-vote, 2=4-vote */

static void aft_copy(char *dst, uint32_t cap, const char *src) {
    if (!dst || cap == 0u || !src) return;
    uint32_t i = 0u;
    while (src[i] && i + 1u < cap) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static int aft_is_en(void) {
    return (s_ui && s_ui->get_lang && s_ui->get_lang() != 0u) ? 1 : 0;
}

static void aft_push_ext(void) {
    volatile S5V12ExtState *ext = (volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
    if (ext->magic != S5_V12_EXT_MAGIC) return;
    ext->af_tune_conf_lvl   = (s_conf <= 2u) ? s_conf : 1u;
    ext->af_tune_smooth_lvl = (s_smooth <= 2u) ? s_smooth : 1u;
    ext->af_tune_vote_lvl   = (s_vote <= 2u) ? s_vote : 1u;
    ext->af_tune_active     = s_enable ? 1u : 0u;
}

static void aft_save_kv(void) {
    if (!s_kv || s_kv_h < 0 || !s_kv->set_u32) return;
    uint32_t packed = ((uint32_t)(s_enable & 1u)) |
                      ((uint32_t)(s_conf & 3u) << 4) |
                      ((uint32_t)(s_smooth & 3u) << 8) |
                      ((uint32_t)(s_vote & 3u) << 12);
    (void)s_kv->set_u32(s_kv_h, "cfg", packed);
    if (s_kv->flush) (void)s_kv->flush();
}

static int32_t aft_get_en(void *ctx)     { (void)ctx; return (int32_t)s_enable; }
static int32_t aft_get_conf(void *ctx)   { (void)ctx; return (int32_t)s_conf; }
static int32_t aft_get_smooth(void *ctx) { (void)ctx; return (int32_t)s_smooth; }
static int32_t aft_get_vote(void *ctx)   { (void)ctx; return (int32_t)s_vote; }

static void aft_set_en(void *ctx, int32_t v)     { (void)ctx; s_enable = (v != 0) ? 1u : 0u; aft_push_ext(); aft_save_kv(); }
static void aft_set_conf(void *ctx, int32_t v)   { (void)ctx; s_conf   = (uint8_t)((v < 0) ? 2 : (v > 2 ? 0 : v)); aft_push_ext(); aft_save_kv(); }
static void aft_set_smooth(void *ctx, int32_t v) { (void)ctx; s_smooth = (uint8_t)((v < 0) ? 2 : (v > 2 ? 0 : v)); aft_push_ext(); aft_save_kv(); }
static void aft_set_vote(void *ctx, int32_t v)   { (void)ctx; s_vote   = (uint8_t)((v < 0) ? 2 : (v > 2 ? 0 : v)); aft_push_ext(); aft_save_kv(); }

static void aft_fmt_en(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    aft_copy(buf, cap, s_enable ? (aft_is_en() ? "ON" : "开启") : (aft_is_en() ? "OFF" : "关闭"));
}

static void aft_fmt_conf(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    if (s_conf == 0u)      aft_copy(buf, cap, aft_is_en() ? "Sens 0.35" : "灵敏 0.35");
    else if (s_conf >= 2u) aft_copy(buf, cap, aft_is_en() ? "Strict 0.55" : "严格 0.55");
    else                   aft_copy(buf, cap, aft_is_en() ? "Std 0.45" : "标准 0.45");
}

static void aft_fmt_smooth(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    if (s_smooth == 0u)      aft_copy(buf, cap, aft_is_en() ? "Snappy" : "极快跟手");
    else if (s_smooth >= 2u) aft_copy(buf, cap, aft_is_en() ? "Cinema" : "电影极稳");
    else                     aft_copy(buf, cap, aft_is_en() ? "Balanced" : "均衡");
}

static void aft_fmt_vote(void *ctx, char *buf, uint32_t cap) {
    (void)ctx;
    if (s_vote == 0u)      aft_copy(buf, cap, aft_is_en() ? "2-Vote Fast" : "2 票极速");
    else if (s_vote >= 2u) aft_copy(buf, cap, aft_is_en() ? "4-Vote Steady" : "4 票防抽搐");
    else                   aft_copy(buf, cap, aft_is_en() ? "3-Vote Std" : "3 票标准");
}

static void aft_on_reset(void *ctx) {
    (void)ctx;
    s_enable = 1u; s_conf = 1u; s_smooth = 1u; s_vote = 1u;
    aft_push_ext();
    aft_save_kv();
    if (s_ui && s_ui->invalidate) s_ui->invalidate();
    if (s_ui && s_ui->toast) {
        s_ui->toast(aft_is_en() ? "AF Tune reset to balanced" : "AF 微调已恢复默认均衡", 1500u);
    }
}

static int aft_on_register(const S5P3Ctx *ctx) {
    for (uint32_t i = 0u; i < 5u; ++i) s_items[i] = S5P3_INVALID_HANDLE;
    s_kv = (const S5P3KvSvc *)ctx->query_service(S5P3_SVC_KV, 1u);
    s_ui = (const S5P3UiSvc *)ctx->query_service(S5P3_SVC_UI, 1u);
    if (s_kv && s_kv->open_self) s_kv_h = s_kv->open_self();

    if (s_ui && s_ui->create_page && s_ui->register_item) {
        s_page = s_ui->create_page("AI AF Tuning Panel", AFT_FOURCC);
        if (s_page >= 0) {
            S5P3UiItemSpec sp;
            for (uint32_t i = 0u; i < 5u; ++i) {
                uint8_t *raw = (uint8_t *)&sp;
                for (uint32_t k = 0u; k < sizeof(sp); ++k) raw[k] = 0u;
                sp.plugin_fourcc = AFT_FOURCC;
                sp.item_id = (uint16_t)(i + 1u);
                if (i == 0u) {
                    sp.kind = 0u; sp.label = "AF Tuning Override"; /* TOGGLE */
                    sp.get_val = aft_get_en; sp.set_val = aft_set_en; sp.format_val = aft_fmt_en;
                } else if (i == 1u) {
                    sp.kind = 1u; sp.label = "AI Confidence Gate"; sp.enum_count = 3u; /* ENUM */
                    sp.get_val = aft_get_conf; sp.set_val = aft_set_conf; sp.format_val = aft_fmt_conf;
                } else if (i == 2u) {
                    sp.kind = 1u; sp.label = "One-Euro Smoothing"; sp.enum_count = 3u;
                    sp.get_val = aft_get_smooth; sp.set_val = aft_set_smooth; sp.format_val = aft_fmt_smooth;
                } else if (i == 3u) {
                    sp.kind = 1u; sp.label = "Release Vote Count"; sp.enum_count = 3u;
                    sp.get_val = aft_get_vote; sp.set_val = aft_set_vote; sp.format_val = aft_fmt_vote;
                } else {
                    sp.kind = 3u; sp.label = "Reset to Balanced"; /* ACTION */
                    sp.on_action = aft_on_reset;
                }
                s_items[i] = s_ui->register_item(s_page, &sp);
            }
        }
    }
    aft_push_ext();
    return 0;
}

static void aft_on_config_ready(const S5P3Ctx *ctx) {
    (void)ctx;
    if (s_kv && s_kv_h >= 0 && s_kv->get_u32) {
        uint32_t packed = 0u;
        if (s_kv->get_u32(s_kv_h, "cfg", &packed) == 0) {
            s_enable = (uint8_t)(packed & 1u);
            s_conf   = (uint8_t)((packed >> 4) & 3u);  if (s_conf > 2u) s_conf = 1u;
            s_smooth = (uint8_t)((packed >> 8) & 3u);  if (s_smooth > 2u) s_smooth = 1u;
            s_vote   = (uint8_t)((packed >> 12) & 3u); if (s_vote > 2u) s_vote = 1u;
        }
    }
    aft_push_ext();
}

static void aft_on_deinit(const S5P3Ctx *ctx, s5p3_deinit_reason_t reason) {
    (void)ctx; (void)reason;
    volatile S5V12ExtState *ext = (volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
    if (ext->magic == S5_V12_EXT_MAGIC) ext->af_tune_active = 0u;
    if (s_ui && s_ui->unregister_item) {
        for (uint32_t i = 0u; i < 5u; ++i) {
            if (s_items[i] >= 0) { s_ui->unregister_item(s_items[i]); s_items[i] = S5P3_INVALID_HANDLE; }
        }
    }
    s_page = S5P3_INVALID_HANDLE;
    s_kv_h = S5P3_INVALID_HANDLE;
    s_kv = 0;
    s_ui = 0;
}

static const S5P3Desc g_aft_desc = {
    .magic           = S5P3_DESC_MAGIC,
    .abi_major       = S5P3_ABI_MAJOR,
    .name            = "AFTUNE",
    .flags           = 0u,
    .on_register     = aft_on_register,
    .on_config_ready = aft_on_config_ready,
    .on_deinit       = aft_on_deinit,
};

__attribute__((section(".text.entry"), used))
const S5P3Desc *s5_plugin_entry(void) {
    return &g_aft_desc;
}
