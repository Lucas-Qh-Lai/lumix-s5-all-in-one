#ifndef MOD_MENU_BG_C
#define MOD_MENU_BG_C

#include <stdint.h>
#include "mod_mem.h"
#include "payloads_embed.h"

/* MBG3 OpenVG Custom Menu Background + 4-channel UI Colors
 * Ported from huaimin233/S5-Custom-Menu-Background:
 * - Zero edits to static 05_postboot1.bin! Dynamically hooks 6 single-halfword BL sites
 *   in 05_postboot1 RAM after loading A:\MENU_BG.BIN (or B:\MENU_BG.BIN).
 * - Warm-reboot sentinel at pal[421] = 0x4D424733 ("MBG3").
 */

#define MBG_MAGIC             0x4D424733u /* "MBG3" */
#define MBG_FILE_VERSION      1u

#define MBG_ROW_VA            0x87266AA6u
#define MBG_CLEAR_VA          0x87266C40u
#define MBG_SIDEBAR_VA        0x8726102Eu
#define MBG_PAGE_VA           0x87261354u

#define MBG_CONFIG_VA         0x87261E64u
#define MBG_STATE_VA          0x87261E9Cu
#define MBG_ASSET_BASE_VA     0x87C10000u
#define MBG_PALETTE_BASE_VA   0x0B37430Cu
#define MBG_PALETTE_STRIDE    512u
#define MBG_SENTINEL_SLOT     421u

#define MBG_MAX_ENCODED       63488u
#define MBG_MAX_PIXELS        131072u
#define MBG_MAX_ASSET_BYTES   65536u

#define MBG_FN_PARSE_PATH     0x06426DA7u
#define MBG_FN_OPEN           0x067DC0D5u
#define MBG_FN_READ           0x06432F01u
#define MBG_FN_CLOSE          0x067DA161u
#define MBG_FS_MODE_READ      0x0401u

typedef uint32_t (*mbg_fs_parse_fn)(const char *, uint32_t *, const char **, uint16_t *);
typedef uint32_t (*mbg_fs_open_fn)(uint32_t, uint32_t *, const char *, uint32_t);
typedef uint32_t (*mbg_fs_read_fn)(uint32_t, void *, uint32_t, uint32_t, uint32_t, uint32_t *);
typedef uint32_t (*mbg_fs_close_fn)(uint32_t, uint32_t);

typedef struct {
    uint32_t magic;          /* MBG_MAGIC ("MBG3") */
    uint32_t version;        /* 1 */
    uint32_t payload_crc32;  /* IEEE CRC32 over payload bytes after header */
    uint32_t encoded_size;   /* <= 63488 */
    uint32_t palette_bytes;  /* <= 1024 (4 * palette_count) */
    uint16_t tex_w;
    uint16_t tex_h;          /* tex_w * tex_h <= 131072 */
    uint16_t palette_count;  /* <= 256 */
    uint16_t quality;        /* 0..2 */
    int16_t  x;
    int16_t  y;
    uint16_t disp_w;
    uint16_t disp_h;
    uint32_t normal_alpha_bits;   /* IEEE754 float bits */
    uint32_t selected_alpha_bits; /* IEEE754 float bits */
    uint32_t flags;               /* bit0=FILL_TAIL, bit1=FULL_PAGE */
    uint32_t ui_colors[4];        /* [cat_icon(420), sub_icon(422), title_text(250), list_text(423)] ABGR, 0=stock */
} MenuBgFileHdr;                  /* 64 bytes */

typedef struct {
    uint32_t magic;
    uint32_t generation;
    uint32_t encoded_size;
    uint16_t tex_w;
    uint16_t tex_h;
    uint16_t palette_count;
    uint16_t quality;
    int16_t  x;
    int16_t  y;
    uint16_t disp_w;
    uint16_t disp_h;
    uint32_t normal_alpha_bits;
    uint32_t selected_alpha_bits;
    uint32_t flags;
    uint32_t ui_colors[4];
} MbgEngineConfig;                /* 56 bytes */

typedef struct {
    uint32_t va;
    uint16_t orig_hw1;
    uint16_t patch_hw1;
    uint16_t hw2;
} MbgHookSpec;

static const MbgHookSpec k_mbg_hooks[6] = {
    { 0x8736D686u, 0xF02Au, 0xF6F9u, 0xFA0Eu }, /* row:         2af00efa -> f9f60efa */
    { 0x8736D442u, 0xF02Au, 0xF6F9u, 0xFB30u }, /* empty_row:   2af030fb -> f9f630fb */
    { 0x87372D2Cu, 0xF7FFu, 0xF6F3u, 0xFF88u }, /* clear:       fff788ff -> f3f688ff */
    { 0x8736A51Cu, 0xF7CEu, 0xF6F6u, 0xFD87u }, /* sidebar_bg:  cef787fd -> f6f687fd */
    { 0x8736A732u, 0xF7CEu, 0xF6F6u, 0xFC7Cu }, /* sidebar_tab: cef77cfc -> f6f67cfc */
    { 0x87372D44u, 0xF7FAu, 0xF6EEu, 0xFB06u }, /* page:        faf706fb -> eef606fb */
};

typedef struct { uint32_t va; uint32_t stock; uint32_t patch; } MbgColorU32;
typedef struct { uint32_t va; uint16_t stock; uint16_t patch; } MbgColorU16;

static const MbgColorU32 k_mbg_u32_specs[9] = {
    { 0x8744DB28u, 322u, 420u }, { 0x8744DB3Cu, 322u, 420u },
    { 0x8744DB50u, 322u, 420u }, { 0x8744DB64u, 322u, 420u },
    { 0x8744DBA0u, 322u, 422u }, { 0x8744DBB4u, 322u, 422u }, { 0x8744DBC8u, 322u, 422u },
    { 0x8744DAD8u, 236u, 423u }, { 0x8744DB00u, 236u, 423u },
};

static const MbgColorU16 k_mbg_u16_specs[8] = {
    { 0x87369CFCu, 0x1142u, 0x11A6u }, { 0x8736A030u, 0x1242u, 0x12A6u },
    { 0x8736DE66u, 0x20ECu, 0x20FAu }, { 0x8736EC7Cu, 0x21ECu, 0x21FAu },
    { 0x87371A00u, 0x20ECu, 0x20FAu }, { 0x8737299Cu, 0x22ECu, 0x22FAu },
    { 0x8736ABC2u, 0x26EBu, 0x26FAu }, { 0x8736ABCEu, 0x26ECu, 0x26FAu },
};

static const uint16_t k_mbg_slots[4] = { 420u, 422u, 250u, 423u };

static uint32_t mbg_crc32(const uint8_t *buf, uint32_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < len; ++i) {
        crc ^= buf[i];
        for (uint32_t b = 0u; b < 8u; ++b)
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
    }
    return ~crc;
}

static uint32_t mbg_fs_read_dma(uint32_t fd, uint8_t *io, uint32_t len) {
    mbg_fs_read_fn p_read = (mbg_fs_read_fn)(uintptr_t)MBG_FN_READ;
    mod_dcache_clean_inv((uint32_t)(uintptr_t)io, len);
    uint32_t stat[2] = { 0u, 0u };
    if (p_read(fd, io, 0u, len, 0u, stat) != 0u)
        return 0u;
    mod_dcache_clean_inv((uint32_t)(uintptr_t)io, len);
    return stat[1];
}

static int mbg_hooks_guard_ok(void) {
    for (uint32_t i = 0u; i < 6u; ++i) {
        uint16_t hw1 = mod_read_u16(k_mbg_hooks[i].va);
        uint16_t hw2 = mod_read_u16(k_mbg_hooks[i].va + 2u);
        if (hw2 != k_mbg_hooks[i].hw2)
            return 0;
        if (hw1 != k_mbg_hooks[i].orig_hw1 && hw1 != k_mbg_hooks[i].patch_hw1)
            return 0;
    }
    return 1;
}

static void mbg_apply_ui_colors(const uint32_t ui_colors[4], int enable) {
    for (uint32_t i = 0u; i < 9u; ++i) {
        uint32_t cur = mod_read_u32(k_mbg_u32_specs[i].va);
        if (cur == k_mbg_u32_specs[i].stock || cur == k_mbg_u32_specs[i].patch) {
            uint32_t want = k_mbg_u32_specs[i].stock;
            if (enable) {
                if (i < 4u && ui_colors[0]) want = k_mbg_u32_specs[i].patch;
                else if (i >= 4u && i < 7u && ui_colors[1]) want = k_mbg_u32_specs[i].patch;
                else if (i >= 7u && ui_colors[3]) want = k_mbg_u32_specs[i].patch;
            }
            mod_write_u32_dual(k_mbg_u32_specs[i].va, want);
        }
    }
    for (uint32_t i = 0u; i < 8u; ++i) {
        uint16_t cur = mod_read_u16(k_mbg_u16_specs[i].va);
        if (cur == k_mbg_u16_specs[i].stock || cur == k_mbg_u16_specs[i].patch) {
            uint16_t want = k_mbg_u16_specs[i].stock;
            if (enable) {
                if (i < 2u && ui_colors[1]) want = k_mbg_u16_specs[i].patch;
                else if (i >= 2u && ui_colors[2]) want = k_mbg_u16_specs[i].patch;
            }
            mod_write_u16_dual(k_mbg_u16_specs[i].va, want);
        }
    }
    for (uint32_t i = 0u; i < 4u; ++i) {
        uint32_t val = (enable && ui_colors[i]) ? ui_colors[i] : 0u;
        uint32_t s = k_mbg_slots[i];
        mod_write_u32_dual(MBG_PALETTE_BASE_VA + s * 4u, val);
        mod_write_u32_dual(MBG_PALETTE_BASE_VA + (s + MBG_PALETTE_STRIDE) * 4u, val);
    }
    mod_write_u32_dual(MBG_PALETTE_BASE_VA + MBG_SENTINEL_SLOT * 4u, enable ? MBG_MAGIC : 0u);
}

/* Return: 1=ok, 0=guard failed, -1=MENU_BG.BIN not found or invalid */
int mod_menu_bg_set(int enable, uint32_t io_buf_addr) {
    if (!mbg_hooks_guard_ok())
        return 0;

    static const uint32_t k_zero_colors[4] = { 0u, 0u, 0u, 0u };
    if (!enable) {
        /* Set engine_state.mode = 0 first, then restore all 6 single-halfword BL hooks */
        volatile uint16_t *st_mode = (volatile uint16_t *)(uintptr_t)(MBG_STATE_VA & 0x7FFFFFFFu);
        if (mod_read_u32(MBG_CONFIG_VA) == MBG_MAGIC) {
            *st_mode = 0u;
            mod_dcache_clean_inv(MBG_STATE_VA & 0x7FFFFFFFu, 4u);
        }
        for (uint32_t i = 0u; i < 6u; ++i) {
            mod_write_u16_dual(k_mbg_hooks[i].va, k_mbg_hooks[i].orig_hw1);
        }
        mbg_apply_ui_colors(k_zero_colors, 0);
        return 1;
    }

    static const char *const k_bg_paths[2] = { "A:\\MENU_BG.BIN", "B:\\MENU_BG.BIN" };
    mbg_fs_parse_fn p_parse = (mbg_fs_parse_fn)(uintptr_t)MBG_FN_PARSE_PATH;
    mbg_fs_open_fn  p_open  = (mbg_fs_open_fn)(uintptr_t)MBG_FN_OPEN;
    mbg_fs_close_fn p_close = (mbg_fs_close_fn)(uintptr_t)MBG_FN_CLOSE;
    uint8_t *io = (uint8_t *)(uintptr_t)io_buf_addr;

    MenuBgFileHdr hdr;
    int loaded = 0;
    uint32_t payload_total = 0u;

    for (uint32_t d = 0u; d < 2u; ++d) {
        uint32_t drv = 0u, fd = 0u;
        const char *rel = 0;
        uint16_t flag = 0u;
        if (p_parse(k_bg_paths[d], &drv, &rel, &flag) != 0u)
            continue;
        if (p_open(drv, &fd, rel, MBG_FS_MODE_READ) != 0u)
            continue;

        if (mbg_fs_read_dma(fd, io, sizeof(MenuBgFileHdr)) != sizeof(MenuBgFileHdr)) {
            p_close(fd, 0u);
            continue;
        }
        uint8_t *hdst = (uint8_t *)&hdr;
        for (uint32_t i = 0u; i < sizeof(MenuBgFileHdr); ++i)
            hdst[i] = io[i];

        uint32_t aligned_enc = (hdr.encoded_size + 3u) & ~3u;
        payload_total = aligned_enc + hdr.palette_bytes;
        uint32_t pixels = (uint32_t)hdr.tex_w * (uint32_t)hdr.tex_h;
        if (hdr.magic != MBG_MAGIC ||
            hdr.version != MBG_FILE_VERSION ||
            hdr.tex_w == 0u || hdr.tex_w > 512u ||
            hdr.tex_h == 0u || hdr.tex_h > 512u ||
            pixels > MBG_MAX_PIXELS ||
            hdr.encoded_size == 0u || hdr.encoded_size > MBG_MAX_ENCODED ||
            hdr.palette_count == 0u || hdr.palette_count > 256u ||
            hdr.palette_bytes != (uint32_t)hdr.palette_count * 4u ||
            payload_total > MBG_MAX_ASSET_BYTES) {
            p_close(fd, 0u);
            continue;
        }

        uint8_t *asset_lo = (uint8_t *)(uintptr_t)(MBG_ASSET_BASE_VA & 0x7FFFFFFFu);
        uint32_t off = 0u;
        while (off < payload_total) {
            uint32_t chunk = (payload_total - off > 2048u) ? 2048u : (payload_total - off);
            uint32_t n = mbg_fs_read_dma(fd, io, chunk);
            if (n == 0u)
                break;
            for (uint32_t i = 0u; i < n; ++i)
                asset_lo[off + i] = io[i];
            off += n;
        }
        p_close(fd, 0u);

        if (off != payload_total)
            continue;
        if (mbg_crc32(asset_lo, payload_total) != hdr.payload_crc32)
            continue;

        /* Mirror asset to high uncached alias for safety */
        mod_write_bytes_dual(MBG_ASSET_BASE_VA, asset_lo, payload_total);
        loaded = 1;
        break;
    }

    if (!loaded)
        return -1;

    /* Install the 4 MBG3 engine code segments */
    mod_write_bytes_dual(MBG_ROW_VA,     PAY_MBG3_ROW,     sizeof(PAY_MBG3_ROW));
    mod_write_bytes_dual(MBG_CLEAR_VA,   PAY_MBG3_CLEAR,   sizeof(PAY_MBG3_CLEAR));
    mod_write_bytes_dual(MBG_SIDEBAR_VA, PAY_MBG3_SIDEBAR, sizeof(PAY_MBG3_SIDEBAR));
    mod_write_bytes_dual(MBG_PAGE_VA,    PAY_MBG3_PAGE,    sizeof(PAY_MBG3_PAGE));

    uint32_t prev_gen = 0u;
    if (mod_read_u32(MBG_CONFIG_VA) == MBG_MAGIC) {
        prev_gen = mod_read_u32(MBG_CONFIG_VA + 4u);
    }

    MbgEngineConfig cfg;
    cfg.magic               = MBG_MAGIC;
    cfg.generation          = prev_gen + 1u;
    cfg.encoded_size        = hdr.encoded_size;
    cfg.tex_w               = hdr.tex_w;
    cfg.tex_h               = hdr.tex_h;
    cfg.palette_count       = hdr.palette_count;
    cfg.quality             = hdr.quality;
    cfg.x                   = hdr.x;
    cfg.y                   = hdr.y;
    cfg.disp_w              = hdr.disp_w;
    cfg.disp_h              = hdr.disp_h;
    cfg.normal_alpha_bits   = hdr.normal_alpha_bits;
    cfg.selected_alpha_bits = hdr.selected_alpha_bits;
    cfg.flags               = hdr.flags & 0xFFFFu;
    for (uint32_t i = 0u; i < 4u; ++i)
        cfg.ui_colors[i] = hdr.ui_colors[i];

    mod_write_bytes_dual(MBG_CONFIG_VA, (const uint8_t *)&cfg, sizeof(cfg));
    mbg_apply_ui_colors(hdr.ui_colors, 1);

    /* Activate drawing mode = 1, then attach 6 atomic single-halfword BL hooks */
    mod_write_u16_dual(MBG_STATE_VA, 1u);
    for (uint32_t i = 0u; i < 6u; ++i) {
        mod_write_u16_dual(k_mbg_hooks[i].va, k_mbg_hooks[i].patch_hw1);
    }
    return 1;
}

#endif /* MOD_MENU_BG_C */
