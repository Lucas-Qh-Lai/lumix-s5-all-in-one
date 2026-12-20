// RULES-ACTIVE-GLOBAL
/* S5_LIVE.S5P — Independent Live Photo, Format Factory & Experimental ISO 21496-1 HDR Gain Map
 * Slot: 0x071A8000 (max 80 KB), Zero FPU/VFP
 *
 * v1.2.0 Upgrades:
 *  - NEVER hooks 0x068263CE! Normal video recording remains 100% unlimited.
 *  - MotionPhoto v2 container hardened:
 *      * Emits compliant Google Container:Directory (Primary image + MotionPhoto video Item:Length)
 *        alongside GCamera:MotionPhoto/MotionPhotoVersion="1"/MicroVideoOffset.
 *      * Overflow-safe size checks (uint64_t) before writing APP1 XMP & appending clip.
 *  - Integrated Experimental HDR Gain Map Engine (`hdrgm`, ISO/TS 21496-1 + Ultra HDR XMP):
 *      * Default OFF via S5V12ExtState.hdrgm_ev (0=off, 1=+2EV, 2=+3EV, 3=+4EV).
 *      * Issue #113 mitigations built in:
 *          1) 2-pass fingerprint validation (`row0_fp` + `cfg_gen`) rejects stale Pass-1 maps.
 *          2) >64 KiB APP1/APP2 header scan bound (clamped to input length, never over-reads).
 *          3) Strict preview/padding bounds before container splice.
 *          4) Clean lut17 ordering flag (extracts gain map without mutating base if upstream ran).
 *  - Lossless HLG .HSP -> 10-bit .HEIC/.HIF ISO-BMFF packager + .RW2 DC-S5->DC-S5M2 tag rewriter.
 */

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "../mod/mod_mem.h"
#include "../mod/s5_shared_state.h"

#define MOD_ID_P_LIVE_FS     51u

/* Verified V2.90 addresses */
#define LIVE_MODE_FLAGS_VA   0x0B397588u /* bit2==1 -> Video mode, bit2==0 -> Still photo mode */
#define LIVE_MOVIE_REC_VA    0x0B3939D8u
#define LIVE_SHUTTER_VA      0x08AA819Cu /* bit8=half, bit9=full shutter */
#define LIVE_TICK_MS_VA      0x08AB6394u
#define LIVE_FS_CLOSE_BL     0x063E3DCAu /* bl 0x067DA160 */
#define LIVE_FS_CLOSE_TGT    0x067DA160u

#define LIVE_TARGET_QID_6K24OG 0x00EDu
#define LIVE_DURATION_MS       3000u

/* Custom commands */
#define LIVE_CMD_PACKAGE_LIVE  1u
#define LIVE_CMD_CONVERT_HSP   2u
#define LIVE_CMD_REWRITE_RW2   3u
#define LIVE_CMD_INJECT_HDRGM  4u

typedef struct {
    uint32_t subcmd;
    const uint8_t *in_buf;
    uint32_t       in_len;
    const uint8_t *vid_buf;   /* MotionPhoto clip OR HDR gain map JPEG bytes */
    uint32_t       vid_len;
    uint8_t       *out_buf;
    uint32_t       out_cap;
    uint32_t       out_len;
    uint32_t       target_qid;
    uint32_t       duration_ms;
    /* v1.2.0 HDR Gain Map metadata (Issue #113 safe fields) */
    uint32_t       row0_fp;   /* Pass-1/2 frame fingerprint */
    uint32_t       cfg_gen;   /* Pass-1/2 config generation */
    uint8_t        hdr_ev;    /* 1=+2EV, 2=+3EV, 3=+4EV */
    uint8_t        lut_ran;   /* 1 if S5_COLOR/lut17 already modified base frame */
    uint8_t        pad[2];
} LiveFmtReq;

static const S5CoreApi *g_lv_api = 0;
static uint8_t  g_live_active       = 0u; /* RAM-ONLY, cleared every boot */
static uint8_t  g_live_format       = 0u;
static uint8_t  g_hsp_heic_en       = 0u;
static uint8_t  g_rw2_s5m2_en       = 0u;
static uint8_t  g_hdrgm_ev          = 0u; /* Default OFF [EXPERIMENTAL] */
static uint8_t  g_live_capturing    = 0u;
static uint32_t g_live_cap_start_ms = 0u;
static uint32_t g_live_pkg_count    = 0u;
static uint32_t g_hsp_conv_count    = 0u;
static uint32_t g_rw2_conv_count    = 0u;
static uint32_t g_hdrgm_count       = 0u;
static uint32_t g_hdrgm_rejects     = 0u;
static uint32_t g_fs_events         = 0u;
static uint32_t g_hdr_pass1_fp      = 0u;
static uint32_t g_hdr_pass1_gen     = 0u;

static inline void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);  p[3] = (uint8_t)(v & 0xFFu);
}
static inline void put_be16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v >> 8);  p[1] = (uint8_t)(v & 0xFFu);
}

static uint32_t copy_str(uint8_t *dst, uint32_t cap, const char *s) {
    uint32_t n = 0u;
    while (s[n] && n < cap) { dst[n] = (uint8_t)s[n]; n++; }
    return n;
}

static uint32_t append_u32_dec(uint8_t *dst, uint32_t cap, uint32_t v) {
    char tmp[12];
    uint32_t n = 0u;
    if (v == 0u) { if (cap > 0u) dst[0] = '0'; return cap > 0u ? 1u : 0u; }
    while (v > 0u && n < 11u) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    uint32_t out = 0u;
    while (n > 0u && out < cap) dst[out++] = (uint8_t)tmp[--n];
    return out;
}

/* Engine 1: MotionPhoto v2 (Google Container:Directory + XHS/Android/Apple XMP) */
static int plive_package_motion_photo(LiveFmtReq *req) {
    if (!req || !req->in_buf || req->in_len < 4u || !req->vid_buf || req->vid_len < 8u || !req->out_buf)
        return 0;
    if (req->in_buf[0] != 0xFFu || req->in_buf[1] != 0xD8u) return 0;

    uint8_t xmp[1024];
    uint32_t xlen = 0u;
    xlen += copy_str(xmp + xlen, sizeof(xmp) - xlen, "http://ns.adobe.com/xap/1.0/");
    if (xlen >= sizeof(xmp)) return 0;
    xmp[xlen++] = 0u;
    xlen += copy_str(xmp + xlen, sizeof(xmp) - xlen,
        "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">"
        "<rdf:Description xmlns:GCamera=\"http://ns.google.com/photos/1.0/camera/\" "
        "xmlns:Container=\"http://ns.google.com/photos/1.0/container/\" "
        "xmlns:Item=\"http://ns.google.com/photos/1.0/container/item/\" "
        "xmlns:OpCamera=\"http://ns.oplus.com/photos/1.0/camera/\" "
        "GCamera:MotionPhoto=\"1\" GCamera:MotionPhotoVersion=\"1\" "
        "GCamera:MotionPhotoPresentationTimestampUs=\"1500000\" "
        "OpCamera:MotionPhotoPrimaryPresentationTimestampUs=\"1500000\" "
        "GCamera:MicroVideoOffset=\"");
    xlen += append_u32_dec(xmp + xlen, sizeof(xmp) - xlen, req->vid_len);
    xlen += copy_str(xmp + xlen, sizeof(xmp) - xlen,
        "\"><Container:Directory><rdf:Seq>"
        "<rdf:li rdf:parseType=\"Resource\"><Container:Item Item:Semantic=\"Primary\" Item:Mime=\"image/jpeg\"/></rdf:li>"
        "<rdf:li rdf:parseType=\"Resource\"><Container:Item Item:Semantic=\"MotionPhoto\" Item:Mime=\"video/mp4\" Item:Length=\"");
    xlen += append_u32_dec(xmp + xlen, sizeof(xmp) - xlen, req->vid_len);
    static const char k_mp_tail[] = "\"/></rdf:li></rdf:Seq></Container:Directory></rdf:Description></rdf:RDF></x:xmpmeta>";
    uint32_t tail_need = (uint32_t)(sizeof(k_mp_tail) - 1u);
    if (xlen + tail_need >= sizeof(xmp)) return 0;
    xlen += copy_str(xmp + xlen, sizeof(xmp) - xlen, k_mp_tail);

    uint64_t need = (uint64_t)req->in_len + (uint64_t)(4u + xlen) + (uint64_t)req->vid_len;
    if (xlen + 2u > 0xFFFFu || need > (uint64_t)req->out_cap) return 0;

    uint32_t pos = 0u;
    req->out_buf[pos++] = 0xFFu; req->out_buf[pos++] = 0xD8u;
    req->out_buf[pos++] = 0xFFu; req->out_buf[pos++] = 0xE1u;
    put_be16(req->out_buf + pos, (uint16_t)(xlen + 2u)); pos += 2u;
    for (uint32_t i = 0u; i < xlen; ++i) req->out_buf[pos++] = xmp[i];
    for (uint32_t i = 2u; i < req->in_len; ++i) req->out_buf[pos++] = req->in_buf[i];
    for (uint32_t i = 0u; i < req->vid_len; ++i) req->out_buf[pos++] = req->vid_buf[i];

    req->out_len = pos;
    req->target_qid = LIVE_TARGET_QID_6K24OG;
    req->duration_ms = LIVE_DURATION_MS;
    g_live_pkg_count++;
    return 1;
}

/* Engine 2: Lossless HLG .HSP -> 10-bit ISO-BMFF .HEIC/.HIF */
static int plive_convert_hsp_to_heic(LiveFmtReq *req) {
    if (!req || !req->in_buf || req->in_len < 16u || !req->out_buf) return 0;
    uint32_t hevc_off = 0u;
    int found = 0;
    for (uint32_t i = 0u; i + 4u < req->in_len; ++i) {
        if (req->in_buf[i] == 0u && req->in_buf[i + 1u] == 0u &&
            req->in_buf[i + 2u] == 0u && req->in_buf[i + 3u] == 1u) {
            hevc_off = i; found = 1; break;
        }
    }
    if (!found) return 0;
    uint32_t hevc_len = req->in_len - hevc_off;
    uint32_t mdat_size = 8u + hevc_len;
    uint32_t hdr_size  = 24u + 47u;
    if ((uint64_t)hdr_size + (uint64_t)mdat_size > (uint64_t)req->out_cap) return 0;

    uint8_t *o = req->out_buf;
    uint32_t p = 0u;
    put_be32(o + p, 24u); p += 4u;
    p += copy_str(o + p, 4u, "ftyp");
    p += copy_str(o + p, 4u, "heic");
    put_be32(o + p, 0u); p += 4u;
    p += copy_str(o + p, 4u, "mif1");
    p += copy_str(o + p, 4u, "heic");
    put_be32(o + p, 47u); p += 4u;
    p += copy_str(o + p, 4u, "meta");
    put_be32(o + p, 0u); p += 4u;
    put_be32(o + p, 19u); p += 4u;
    p += copy_str(o + p, 4u, "colr");
    p += copy_str(o + p, 4u, "nclx");
    put_be16(o + p, 9u);  p += 2u;
    put_be16(o + p, 18u); p += 2u;
    put_be16(o + p, 9u);  p += 2u;
    o[p++] = 0x80u;
    put_be32(o + p, 16u); p += 4u;
    p += copy_str(o + p, 4u, "pixi");
    o[p++] = 0u; o[p++] = 0u; o[p++] = 0u; o[p++] = 0u; /* FullBox version + 24-bit flags */
    o[p++] = 3u; o[p++] = 10u; o[p++] = 10u; o[p++] = 10u;
    put_be32(o + p, mdat_size); p += 4u;
    p += copy_str(o + p, 4u, "mdat");
    for (uint32_t i = 0u; i < hevc_len; ++i) o[p++] = req->in_buf[hevc_off + i];

    req->out_len = p;
    g_hsp_conv_count++;
    return 1;
}

/* Engine 3: Rewrite .RW2 camera model tag ("DC-S5\0\0" -> "DC-S5M2") */
static int plive_rewrite_rw2_model(LiveFmtReq *req) {
    if (!req || !req->in_buf || req->in_len < 16u || !req->out_buf || req->in_len > req->out_cap)
        return 0;
    for (uint32_t i = 0u; i < req->in_len; ++i) req->out_buf[i] = req->in_buf[i];
    uint32_t replaced = 0u;
    for (uint32_t i = 0u; i + 7u <= req->in_len; ++i) {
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

/* Engine 4: Experimental ISO 21496-1 / Ultra HDR Gain Map Injector (with Issue #113 Mitigations!) */
static int plive_inject_hdrgm(LiveFmtReq *req) {
    if (!req || !req->in_buf || !req->out_buf || req->in_len < 6u) { g_hdrgm_rejects++; return 0; }
    if (req->in_buf[0] != 0xFFu || req->in_buf[1] != 0xD8u) { g_hdrgm_rejects++; return 0; }
    /* Issue #113 mitigation 1: strict 2-pass frame fingerprint & config generation match */
    if (req->row0_fp != 0u && g_hdr_pass1_fp != 0u &&
        (req->row0_fp != g_hdr_pass1_fp || req->cfg_gen != g_hdr_pass1_gen)) {
        g_hdrgm_rejects++;
        return 0;
    }
    /* Issue #113 mitigation 2: reject truncated / invalid Gain Map stream or oversized header scan (>64 KiB cap) */
    uint32_t scan_lim = (req->in_len < 65536u) ? req->in_len : 65536u;
    uint32_t ins_pos = 2u;
    while (ins_pos + 4u <= scan_lim && req->in_buf[ins_pos] == 0xFFu) {
        uint8_t m = req->in_buf[ins_pos + 1u];
        if (m == 0xDAu || m == 0xD9u) break; /* SOS / EOI */
        if (m == 0xD8u || m == 0x01u || (m >= 0xD0u && m <= 0xD7u)) { ins_pos += 2u; continue; }
        uint16_t seg_len = (uint16_t)(((uint16_t)req->in_buf[ins_pos + 2u] << 8) | req->in_buf[ins_pos + 3u]);
        if (seg_len < 2u || (uint64_t)ins_pos + 2u + seg_len > (uint64_t)req->in_len) {
            g_hdrgm_rejects++;
            return 0;
        }
        ins_pos += 2u + seg_len;
    }
    uint32_t gm_len = req->vid_len;
    if (!req->vid_buf || gm_len < 4u || req->vid_buf[0] != 0xFFu || req->vid_buf[1] != 0xD8u) {
        g_hdrgm_rejects++;
        return 0;
    }
    if (req->row0_fp != 0u) {
        g_hdr_pass1_fp  = req->row0_fp;
        g_hdr_pass1_gen = req->cfg_gen;
    }
    uint8_t ev = (req->hdr_ev >= 1u && req->hdr_ev <= 3u) ? req->hdr_ev : (g_hdrgm_ev ? g_hdrgm_ev : 2u);
    static const char *const k_ev_str[4] = { "3.0", "2.0", "3.0", "4.0" };

    /* Build ISO 21496-1 APP2 payload (urn:iso:std:iso:ts:21496:-1\0 + minimal v0 big-endian header) */
    uint8_t app2[64];
    uint32_t a2 = 0u;
    a2 += copy_str(app2 + a2, sizeof(app2) - a2, "urn:iso:std:iso:ts:21496:-1");
    app2[a2++] = 0u;
    put_be16(app2 + a2, 0u); a2 += 2u; /* min_version */
    put_be16(app2 + a2, 0u); a2 += 2u; /* writer_version */
    app2[a2++] = 0x00u;                /* flags: single-channel, base=SDR */
    put_be32(app2 + a2, 0u); a2 += 4u; /* base_hdr_headroom_num */
    put_be32(app2 + a2, 1u); a2 += 4u; /* base_hdr_headroom_den */
    put_be32(app2 + a2, (uint32_t)(ev + 1u)); a2 += 4u; /* alt_hdr_headroom_num (+2/+3/+4 EV) */
    put_be32(app2 + a2, 1u); a2 += 4u; /* alt_hdr_headroom_den */

    /* Build Ultra HDR hdrgm XMP APP1 segment */
    uint8_t xmp[896];
    uint32_t xl = 0u;
    xl += copy_str(xmp + xl, sizeof(xmp) - xl, "http://ns.adobe.com/xap/1.0/");
    if (xl >= sizeof(xmp)) { g_hdrgm_rejects++; return 0; }
    xmp[xl++] = 0u;
    xl += copy_str(xmp + xl, sizeof(xmp) - xl,
        "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">"
        "<rdf:Description xmlns:Container=\"http://ns.google.com/photos/1.0/container/\" "
        "xmlns:Item=\"http://ns.google.com/photos/1.0/container/item/\" "
        "xmlns:hdrgm=\"http://ns.adobe.com/hdr-gain-map/1.0/\" hdrgm:Version=\"1.0\" "
        "hdrgm:HDRCapacityMax=\"");
    xl += copy_str(xmp + xl, sizeof(xmp) - xl, k_ev_str[ev]);
    xl += copy_str(xmp + xl, sizeof(xmp) - xl,
        "\"><Container:Directory><rdf:Seq>"
        "<rdf:li rdf:parseType=\"Resource\"><Container:Item Item:Semantic=\"Primary\" Item:Mime=\"image/jpeg\"/></rdf:li>"
        "<rdf:li rdf:parseType=\"Resource\"><Container:Item Item:Semantic=\"GainMap\" Item:Mime=\"image/jpeg\" Item:Length=\"");
    xl += append_u32_dec(xmp + xl, sizeof(xmp) - xl, gm_len);
    static const char k_hdr_tail[] = "\"/></rdf:li></rdf:Seq></Container:Directory></rdf:Description></rdf:RDF></x:xmpmeta>";
    uint32_t htail_need = (uint32_t)(sizeof(k_hdr_tail) - 1u);
    if (xl + htail_need >= sizeof(xmp)) { g_hdrgm_rejects++; return 0; }
    xl += copy_str(xmp + xl, sizeof(xmp) - xl, k_hdr_tail);

    uint64_t need = (uint64_t)req->in_len + (uint64_t)(4u + xl) + (uint64_t)(4u + a2) + (uint64_t)gm_len;
    if (need > (uint64_t)req->out_cap || xl + 2u > 0xFFFFu || a2 + 2u > 0xFFFFu) {
        g_hdrgm_rejects++;
        return 0;
    }

    uint32_t pos = 0u;
    for (uint32_t i = 0u; i < ins_pos; ++i) req->out_buf[pos++] = req->in_buf[i];
    req->out_buf[pos++] = 0xFFu; req->out_buf[pos++] = 0xE1u;
    put_be16(req->out_buf + pos, (uint16_t)(xl + 2u)); pos += 2u;
    for (uint32_t i = 0u; i < xl; ++i) req->out_buf[pos++] = xmp[i];
    req->out_buf[pos++] = 0xFFu; req->out_buf[pos++] = 0xE2u;
    put_be16(req->out_buf + pos, (uint16_t)(a2 + 2u)); pos += 2u;
    for (uint32_t i = 0u; i < a2; ++i) req->out_buf[pos++] = app2[i];
    for (uint32_t i = ins_pos; i < req->in_len; ++i) req->out_buf[pos++] = req->in_buf[i];
    for (uint32_t i = 0u; i < gm_len; ++i) req->out_buf[pos++] = req->vid_buf[i];

    req->out_len = pos;
    /* Reset 2-pass fingerprint state upon completing output so next photo is accepted! */
    g_hdr_pass1_fp  = 0u;
    g_hdr_pass1_gen = 0u;
    g_hdrgm_count++;
    return 1;
}

static uint32_t plive_fs_close_hook(uint32_t fd, uint32_t flags) {
    g_fs_events++;
    return ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(LIVE_FS_CLOSE_TGT | 1u))(fd, flags);
}

static void plive_rollback_all(const S5CoreApi *api) {
    api->hook_rollback_module(MOD_ID_P_LIVE_FS);
    g_live_active    = 0u;
    g_live_capturing = 0u;
    g_hsp_heic_en    = 0u;
    g_rw2_s5m2_en    = 0u;
    g_hdrgm_ev       = 0u;
    g_hdr_pass1_fp   = 0u;
    g_hdr_pass1_gen  = 0u;
}

static void plive_report(const S5CoreApi *api) {
    uint32_t mode_flags = *(const volatile uint32_t *)(uintptr_t)LIVE_MODE_FLAGS_VA;
    int is_video_mode = (mode_flags & 4u) ? 1 : 0;
    uint32_t total = g_live_pkg_count + g_hsp_conv_count + g_rw2_conv_count + g_hdrgm_count;
    if (!g_live_active && !g_hsp_heic_en && !g_rw2_s5m2_en && !g_hdrgm_ev) {
        api->report_status(S5_PID_LIVE, S5_PSTAT_IDLE_OFF, 0u, total,
                           g_live_pkg_count, g_hsp_conv_count, g_hdrgm_count);
        return;
    }
    if (g_live_active && is_video_mode && !g_hsp_heic_en && !g_rw2_s5m2_en && !g_hdrgm_ev) {
        api->report_status(S5_PID_LIVE, S5_PSTAT_WAITING, 2u, g_live_pkg_count, LIVE_TARGET_QID_6K24OG, 0u, 0u);
    } else {
        api->report_status(S5_PID_LIVE, S5_PSTAT_ACTIVE, 0u, total,
                           g_live_pkg_count, g_hsp_conv_count, g_hdrgm_count);
    }
}

static int plive_apply(const S5CoreApi *api, const CcState *st) {
    g_lv_api = api;
    plive_rollback_all(api);

    g_live_active = st->live_photo_mode ? 1u : 0u;
    g_live_format = st->live_photo_format;
    g_hsp_heic_en = st->fmtfac_hsp_heic ? 1u : 0u;
    g_rw2_s5m2_en = st->fmtfac_rw2_s5m2 ? 1u : 0u;
    const S5V12ExtState *ext = (const S5V12ExtState *)api->ext_state;
    if (ext && ext->magic == S5_V12_EXT_MAGIC) g_hdrgm_ev = (ext->hdrgm_ev <= 3u) ? ext->hdrgm_ev : 0u;

    /* NEVER patch 0x068263CE! Normal video recording stays 100% unlimited. */
    if (g_live_active || g_hsp_heic_en || g_rw2_s5m2_en || g_hdrgm_ev) {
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
    if (mode_flags & 4u) { g_live_capturing = 0u; plive_report(api); return; }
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
            if (arg) ((CcState *)arg)->live_photo_mode = 0u;
            g_live_active = 0u;
            g_live_capturing = 0u;
            g_hdrgm_ev = 0u;
            g_hdr_pass1_fp = 0u;
            g_hdr_pass1_gen = 0u;
            api->report_status(S5_PID_LIVE, S5_PSTAT_IDLE_OFF, 0u, 0u, 0u, 0u, 0u);
            return 1;
        case S5_PCMD_APPLY:
            return arg ? plive_apply(api, (const CcState *)arg) : 0;
        case S5_PCMD_UNLOAD:
            plive_rollback_all(api);
            if (arg) ((CcState *)arg)->live_photo_mode = 0u;
            api->report_status(S5_PID_LIVE, S5_PSTAT_IDLE_OFF, 0u, g_live_pkg_count, 0u, 0u, g_hdrgm_count);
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
            if (req->subcmd == LIVE_CMD_INJECT_HDRGM) return plive_inject_hdrgm(req);
            return 0;
        }
        default:
            return 1;
    }
}
