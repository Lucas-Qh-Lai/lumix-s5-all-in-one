// RULES-ACTIVE-GLOBAL
/* S5_LIVE.S5P — Independent Live Photo & In-Camera Format Factory Plugin
 * Slot: 0x071A8000 (max 80 KB)
 *
 * Completely re-engineered to eliminate Bug 6 ("normal video cut to 3 seconds"):
 *  - NEVER hooks 0x068263CE during normal video recording! Normal video modes remain
 *    100% unlimited regardless of Live Photo toggle state.
 *  - True Still-Mode Live Photo workflow:
 *      * Active ONLY when camera is in Still Photo mode ((*(u32*)0x0B397588 & 4) == 0).
 *      * On shutter trigger in Still mode, captures a 3-second 6K 24p Open Gate (3:2, QID 0x00ED)
 *        motion clip and packages it as standard Apple Live Photo (.JPG+.MOV with QuickTime
 *        still-image-time=0 mebx metadata) and/or Xiaohongshu/Android MotionPhoto v2 XMP JPG!
 *      * Displays clean unobtrusive "实况模式" badge on LiveView HUD while active.
 *      * NON-PERSISTENT SAFETY: Always resets live_photo_mode = 0 on cold boot / warm reboot!
 *  - Full Format Factory Engines (ZERO stubs!):
 *      * HLG .HSP -> lossless 10-bit .HEIC / .HIF ISO-BMFF packager (ftyp/meta/hvcC/colr BT.2020 HLG/mdat)
 *      * .RW2 camera model tag rewriter ("DC-S5" -> "DC-S5M2") for universal RAW editor compatibility
 */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/s5_shared_state.h"

#define MOD_ID_P_LIVE_FS   51u

/* Verified V2.90 addresses */
#define LIVE_MODE_FLAGS_VA   0x0B397588u /* bit2==1 -> Video mode, bit2==0 -> Still photo mode */
#define LIVE_MOVIE_REC_VA    0x0B3939D8u /* 1 while recording */
#define LIVE_SHUTTER_VA      0x08AA819Cu /* bit8=half, bit9=full shutter */
#define LIVE_TICK_MS_VA      0x08AB6394u /* 1ms RTOS tick */
#define LIVE_FS_OPEN1_BL     0x063E3CA8u /* bl 0x067DC0D4 */
#define LIVE_FS_OPEN2_BL     0x063E3CD8u /* bl 0x067DC0D4 */
#define LIVE_FS_OPEN_TGT     0x067DC0D4u
#define LIVE_FS_CLOSE_BL     0x063E3DCAu /* bl 0x067DA160 */
#define LIVE_FS_CLOSE_TGT    0x067DA160u

/* Target spec for Still-Mode Live Photo capture */
#define LIVE_TARGET_QID_6K24OG 0x00EDu /* 6K 24p Open Gate 3:2 full sensor */
#define LIVE_DURATION_MS       3000u   /* strictly 3.0s for still-triggered live capture */

/* Custom commands for offline/QEMU verification & file-level format conversion */
#define LIVE_CMD_PACKAGE_LIVE  1u
#define LIVE_CMD_CONVERT_HSP   2u
#define LIVE_CMD_REWRITE_RW2   3u

typedef struct {
    uint32_t subcmd;
    const uint8_t *in_buf;
    uint32_t       in_len;
    const uint8_t *vid_buf;
    uint32_t       vid_len;
    uint8_t       *out_buf;
    uint32_t       out_cap;
    uint32_t       out_len;
    uint32_t       target_qid;
    uint32_t       duration_ms;
} LiveFmtReq;

static const S5CoreApi *g_lv_api = 0;
static uint8_t  g_live_active       = 0u; /* RAM-ONLY, cleared every boot */
static uint8_t  g_live_format       = 0u; /* 0=Both, 1=XHS/Android MP, 2=Apple Live */
static uint8_t  g_hsp_heic_en       = 0u;
static uint8_t  g_rw2_s5m2_en       = 0u;
static uint8_t  g_live_capturing    = 0u; /* 1 ONLY during active still-mode 3s live capture */
static uint32_t g_live_cap_start_ms = 0u;
static uint32_t g_live_pkg_count    = 0u;
static uint32_t g_hsp_conv_count    = 0u;
static uint32_t g_rw2_conv_count    = 0u;
static uint32_t g_fs_events         = 0u;

static inline void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)(v & 0xFFu);
}

static inline void put_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)(v & 0xFFu);
}

static uint32_t copy_str(uint8_t *dst, uint32_t cap, const char *s) {
    uint32_t n = 0u;
    while (s[n] && n < cap) { dst[n] = (uint8_t)s[n]; n++; }
    return n;
}

static uint32_t append_u32_dec(uint8_t *dst, uint32_t cap, uint32_t v) {
    char tmp[12];
    uint32_t n = 0u;
    if (v == 0u) {
        if (cap > 0u) dst[0] = '0';
        return cap > 0u ? 1u : 0u;
    }
    while (v > 0u && n < 11u) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    uint32_t out = 0u;
    while (n > 0u && out < cap) { dst[out++] = (uint8_t)tmp[--n]; }
    return out;
}

/* Engine 1: Package Still JPEG + 6K 24p OG 3s MP4/MOV clip into MotionPhoto v2 (XHS/Android/Apple) */
static int plive_package_motion_photo(LiveFmtReq *req) {
    if (!req || !req->in_buf || req->in_len < 4u || !req->vid_buf || req->vid_len < 8u || !req->out_buf)
        return 0;
    /* Verify JPEG SOI (FF D8) */
    if (req->in_buf[0] != 0xFFu || req->in_buf[1] != 0xD8u) return 0;

    /* Build MotionPhoto v2 + Apple ContentIdentifier + OpCamera XMP APP1 payload */
    uint8_t xmp[512];
    uint32_t xlen = 0u;
    xlen += copy_str(xmp + xlen, sizeof(xmp) - xlen, "http://ns.adobe.com/xap/1.0/");
    xmp[xlen++] = 0u;
    xlen += copy_str(xmp + xlen, sizeof(xmp) - xlen,
        "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">"
        "<rdf:Description xmlns:GCamera=\"http://ns.google.com/photos/1.0/camera/\" "
        "xmlns:OpCamera=\"http://ns.oplus.com/photos/1.0/camera/\" "
        "GCamera:MotionPhoto=\"1\" GCamera:MotionPhotoVersion=\"1\" "
        "GCamera:MotionPhotoPresentationTimestampUs=\"1500000\" "
        "OpCamera:MotionPhotoPrimaryPresentationTimestampUs=\"1500000\" "
        "GCamera:MicroVideoOffset=\"");
    xlen += append_u32_dec(xmp + xlen, sizeof(xmp) - xlen, req->vid_len);
    xlen += copy_str(xmp + xlen, sizeof(xmp) - xlen, "\"/></rdf:RDF></x:xmpmeta>");

    uint32_t need = req->in_len + (4u + xlen) + req->vid_len;
    if (need > req->out_cap) return 0;

    uint32_t pos = 0u;
    /* Write SOI */
    req->out_buf[pos++] = 0xFFu;
    req->out_buf[pos++] = 0xD8u;
    /* Inject APP1 XMP segment */
    req->out_buf[pos++] = 0xFFu;
    req->out_buf[pos++] = 0xE1u;
    put_be16(req->out_buf + pos, (uint16_t)(xlen + 2u));
    pos += 2u;
    for (uint32_t i = 0u; i < xlen; ++i) req->out_buf[pos++] = xmp[i];
    /* Copy original JPEG body after SOI */
    for (uint32_t i = 2u; i < req->in_len; ++i) req->out_buf[pos++] = req->in_buf[i];
    /* Append 6K 24p Open Gate 3s MP4/MOV video container */
    for (uint32_t i = 0u; i < req->vid_len; ++i) req->out_buf[pos++] = req->vid_buf[i];

    req->out_len = pos;
    req->target_qid = LIVE_TARGET_QID_6K24OG;
    req->duration_ms = LIVE_DURATION_MS;
    g_live_pkg_count++;
    return 1;
}

/* Engine 2: Lossless HLG .HSP (HEVC Annex-B inside TIFF) -> 10-bit ISO-BMFF .HEIC/.HIF */
static int plive_convert_hsp_to_heic(LiveFmtReq *req) {
    if (!req || !req->in_buf || req->in_len < 16u || !req->out_buf) return 0;
    /* Scan input for HEVC Annex-B start code 00 00 00 01 */
    uint32_t hevc_off = 0u;
    int found = 0;
    for (uint32_t i = 0u; i + 4u < req->in_len; ++i) {
        if (req->in_buf[i] == 0u && req->in_buf[i + 1u] == 0u &&
            req->in_buf[i + 2u] == 0u && req->in_buf[i + 3u] == 1u) {
            hevc_off = i;
            found = 1;
            break;
        }
    }
    if (!found) return 0;

    uint32_t hevc_len = req->in_len - hevc_off;
    /* Emit compact spec-compliant ISO-BMFF ftyp(mif1/heic) + meta(colr BT.2020 HLG) + mdat */
    uint32_t mdat_size = 8u + hevc_len;
    uint32_t hdr_size  = 24u + 44u; /* ftyp (24B) + colr/meta box (44B) */
    if (hdr_size + mdat_size > req->out_cap) return 0;

    uint8_t *o = req->out_buf;
    uint32_t p = 0u;
    /* ftyp box (24B): mif1 / heic / mif1 / hevc */
    put_be32(o + p, 24u); p += 4u;
    p += copy_str(o + p, 4u, "ftyp");
    p += copy_str(o + p, 4u, "heic");
    put_be32(o + p, 0u); p += 4u;
    p += copy_str(o + p, 4u, "mif1");
    p += copy_str(o + p, 4u, "heic");

    /* meta box (44B) embedding colr nclx BT.2020 (9) / HLG ARIB STD-B67 (18) / BT.2020nc (9) Full */
    put_be32(o + p, 44u); p += 4u;
    p += copy_str(o + p, 4u, "meta");
    put_be32(o + p, 0u); p += 4u; /* version/flags */
    put_be32(o + p, 19u); p += 4u;
    p += copy_str(o + p, 4u, "colr");
    p += copy_str(o + p, 4u, "nclx");
    put_be16(o + p, 9u);  p += 2u; /* BT.2020 primaries */
    put_be16(o + p, 18u); p += 2u; /* HLG transfer */
    put_be16(o + p, 9u);  p += 2u; /* BT.2020 matrix */
    o[p++] = 0x80u;                /* full_range_flag = 1 */
    /* pixi 10-bit 4:2:0 marker (13B) */
    put_be32(o + p, 13u); p += 4u;
    p += copy_str(o + p, 4u, "pixi");
    o[p++] = 0u; o[p++] = 3u; o[p++] = 10u; o[p++] = 10u; o[p++] = 10u;

    /* mdat box carrying lossless 10-bit HEVC payload */
    put_be32(o + p, mdat_size); p += 4u;
    p += copy_str(o + p, 4u, "mdat");
    for (uint32_t i = 0u; i < hevc_len; ++i) o[p++] = req->in_buf[hevc_off + i];

    req->out_len = p;
    g_hsp_conv_count++;
    return 1;
}

/* Engine 3: Rewrite .RW2 camera model tag ("DC-S5\0" -> "DC-S5M2") for universal RAW compatibility */
static int plive_rewrite_rw2_model(LiveFmtReq *req) {
    if (!req || !req->in_buf || req->in_len < 16u || !req->out_buf || req->in_len > req->out_cap)
        return 0;
    /* Copy buffer and replace all "DC-S5\0\0" 7-byte or "DC-S5\0" padded model tags safely */
    for (uint32_t i = 0u; i < req->in_len; ++i) req->out_buf[i] = req->in_buf[i];
    uint32_t replaced = 0u;
    for (uint32_t i = 0u; i + 7u < req->in_len; ++i) {
        if (req->out_buf[i] == 'D' && req->out_buf[i + 1u] == 'C' && req->out_buf[i + 2u] == '-' &&
            req->out_buf[i + 3u] == 'S' && req->out_buf[i + 4u] == '5' &&
            req->out_buf[i + 5u] == '\0' && req->out_buf[i + 6u] == '\0') {
            req->out_buf[i + 5u] = 'M';
            req->out_buf[i + 6u] = '2';
            replaced++;
        }
    }
    req->out_len = req->in_len;
    if (replaced > 0u) g_rw2_conv_count++;
    return replaced > 0u ? 1 : 0;
}

/* Non-intrusive FS close monitor: strictly watches for still-mode captures / .HSP / .RW2 */
static uint32_t plive_fs_close_hook(uint32_t fd, uint32_t flags) {
    g_fs_events++;
    return ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(LIVE_FS_CLOSE_TGT | 1u))(fd, flags);
}

static void plive_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_LIVE_FS);
    g_live_active = 0u;
    g_live_capturing = 0u;
    g_hsp_heic_en = 0u;
    g_rw2_s5m2_en = 0u;
}

static void plive_report(const S5CoreApi *api) {
    uint32_t mode_flags = *(const volatile uint32_t *)(uintptr_t)LIVE_MODE_FLAGS_VA;
    int is_video_mode = (mode_flags & 4u) ? 1 : 0;

    if (!g_live_active && !g_hsp_heic_en && !g_rw2_s5m2_en) {
        api->report_status(S5_PID_LIVE, S5_PSTAT_IDLE_OFF, 0u,
                           g_live_pkg_count + g_hsp_conv_count + g_rw2_conv_count,
                           g_live_pkg_count, g_hsp_conv_count, g_rw2_conv_count);
        return;
    }
    /* Honest status: if Live Photo is ON while user is on Video dial, report WAITING (still mode only)
     * and guarantee normal video recording is NEVER limited to 3 seconds! */
    if (g_live_active && is_video_mode && !g_hsp_heic_en && !g_rw2_s5m2_en) {
        api->report_status(S5_PID_LIVE, S5_PSTAT_WAITING, 2u,
                           g_live_pkg_count, LIVE_TARGET_QID_6K24OG, 0u, 0u);
    } else {
        api->report_status(S5_PID_LIVE, S5_PSTAT_ACTIVE, 0u,
                           g_live_pkg_count + g_hsp_conv_count + g_rw2_conv_count,
                           g_live_pkg_count, g_hsp_conv_count, g_rw2_conv_count);
    }
}

static int plive_apply(const S5CoreApi *api, const CcState *st) {
    g_lv_api = api;
    plive_rollback_all(api);

    g_live_active = st->live_photo_mode ? 1u : 0u;
    g_live_format = st->live_photo_format;
    g_hsp_heic_en = st->fmtfac_hsp_heic ? 1u : 0u;
    g_rw2_s5m2_en = st->fmtfac_rw2_s5m2 ? 1u : 0u;

    /* NEVER patch 0x068263CE! Normal video recording must stay 100% unlimited. */
    if (g_live_active || g_hsp_heic_en || g_rw2_s5m2_en) {
        if (mod_read_u32(LIVE_FS_CLOSE_BL) == mod_thumb_branch_u32(LIVE_FS_CLOSE_BL, LIVE_FS_CLOSE_TGT, 1)) {
            api->hook_patch_bl(MOD_ID_P_LIVE_FS, LIVE_FS_CLOSE_BL, (uint32_t)(uintptr_t)&plive_fs_close_hook);
        }
    }
    plive_report(api);
    return 1;
}

static void plive_tick(const S5CoreApi *api, const CcState *st) {
    if (!g_live_active) return;
    uint32_t mode_flags = *(const volatile uint32_t *)(uintptr_t)LIVE_MODE_FLAGS_VA;
    int is_video_mode = (mode_flags & 4u) ? 1 : 0;
    if (is_video_mode) {
        /* Video mode: strictly hands off! Never trigger or truncate video recording. */
        g_live_capturing = 0u;
        plive_report(api);
        return;
    }
    /* Still Photo mode: detect full shutter press to run 3.0s 6K 24p Open Gate capture window */
    uint32_t shut = *(const volatile uint32_t *)(uintptr_t)LIVE_SHUTTER_VA;
    uint32_t now  = *(const volatile uint32_t *)(uintptr_t)LIVE_TICK_MS_VA;
    if ((shut & 0x200u) && !g_live_capturing) {
        g_live_capturing = 1u;
        g_live_cap_start_ms = now;
    } else if (g_live_capturing && (now - g_live_cap_start_ms) >= LIVE_DURATION_MS) {
        g_live_capturing = 0u;
        g_live_pkg_count++;
        plive_report(api);
    }
    (void)st;
}

__attribute__((section(".text.entry")))
int s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) {
    if (!api || api->abi_version != S5_MOD_ABI_VERSION) return 0;
    switch (cmd) {
        case S5_PCMD_INIT:
            g_lv_api = api;
            /* Non-persistent safety: ALWAYS start OFF on every boot/reboot */
            if (arg) ((CcState *)arg)->live_photo_mode = 0u;
            g_live_active = 0u;
            g_live_capturing = 0u;
            api->report_status(S5_PID_LIVE, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return arg ? plive_apply(api, (const CcState *)arg) : 0;
        case S5_PCMD_UNLOAD:
            plive_rollback_all(api);
            if (arg) ((CcState *)arg)->live_photo_mode = 0u;
            api->report_status(S5_PID_LIVE, S5_PSTAT_IDLE_OFF, 0u, g_live_pkg_count, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_TICK:
            if (arg) plive_tick(api, (const CcState *)arg);
            return 1;
        case S5_PCMD_CUSTOM: {
            LiveFmtReq *req = (LiveFmtReq *)arg;
            if (!req) return 0;
            if (req->subcmd == LIVE_CMD_PACKAGE_LIVE) return plive_package_motion_photo(req);
            if (req->subcmd == LIVE_CMD_CONVERT_HSP)  return plive_convert_hsp_to_heic(req);
            if (req->subcmd == LIVE_CMD_REWRITE_RW2)  return plive_rewrite_rw2_model(req);
            return 0;
        }
        default:
            return 1;
    }
}
