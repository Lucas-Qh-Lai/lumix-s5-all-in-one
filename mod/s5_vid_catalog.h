// RULES-ACTIVE-GLOBAL
#ifndef S5_VID_CATALOG_H
#define S5_VID_CATALOG_H

#include <stdint.h>

/* Canonical 40-entry MOV Video Format Catalog for Lumix DC-S5 (MC801 V2.90)
 * Shared by plugins/p_vid.c (menu filter/organizer), src/control_center.c (favorites UI),
 * and synchronized 1:1 with desktop-app/src/core/videoCatalog.ts (bit 0..39 in vid_fav_mask[6]).
 *
 * Bit flags:
 *   S5_VF_OFFICIAL : Present in stock Panasonic S5 MOV UI menu by default
 *   S5_VF_PAL      : PAL 50Hz system-frequency format (else NTSC / Cinema 24.00p)
 *   S5_VF_ALLI     : 400M/200M 10-bit 4:2:2 ALL-I (requires V60/V90 card)
 *   S5_VF_TRUE24   : True 24.00p Cinema frequency
 */
#define S5_VF_OFFICIAL  0x01u
#define S5_VF_PAL       0x02u
#define S5_VF_ALLI      0x04u
#define S5_VF_TRUE24    0x08u

/* Group indices for crisp visual organization */
#define S5_VG_6K        0u
#define S5_VG_59K       1u
#define S5_VG_4KA       2u
#define S5_VG_C4K       3u
#define S5_VG_4K        4u
#define S5_VG_FHD       5u

typedef struct {
    uint16_t qid;
    uint8_t  group;
    uint8_t  flags;
    const char *label;  /* Short Chinese/spec label for Control Center */
    const char *detail; /* DISP help detail line */
} S5VidCatalogEntry;

static const S5VidCatalogEntry k_s5_vid_catalog[40] = {
    /* Group 0: 6K Open Gate 3:2 (bits 0..1) */
    { 0x00EDu, S5_VG_6K,  0u,                          "6K片门 23.98p 10b 200M",  "5952x3968 3:2全传感器 HEVC 10bit 200M" },
    { 0x00EEu, S5_VG_6K,  S5_VF_TRUE24,                "6K片门 24.00p 10b 200M",  "5952x3968 真24p全传感器 果冻更低" },

    /* Group 1: 5.9K Full-Frame 16:9 (bits 2..5) */
    { 0x00F4u, S5_VG_59K, 0u,                          "5.9K 29.97p 10b 200M",    "5888x3312 16:9全幅 HEVC 可提265M" },
    { 0x00F3u, S5_VG_59K, S5_VF_PAL,                   "5.9K 25.00p 10b PAL",     "5888x3312 16:9全幅 PAL 200M/210M" },
    { 0x00F2u, S5_VG_59K, S5_VF_TRUE24,                "5.9K 24.00p 10b 真24p",   "5888x3312 16:9全幅 电影真24.00p" },
    { 0x00F1u, S5_VG_59K, 0u,                          "5.9K 23.98p 10b 200M",    "5888x3312 16:9全幅 HEVC 200M" },

    /* Group 2: 4K-A 4:3 Anamorphic / 3K Open Gate (bits 6..11) */
    { 0x00AEu, S5_VG_4KA, 0u,                          "4K-A 59.94p 4:3 10b",     "3328x2496 4:3变形/3K高帧 200M" },
    { 0x00AFu, S5_VG_4KA, S5_VF_PAL,                   "4K-A 50.00p 4:3 PAL",     "3328x2496 4:3变形/3K高帧 PAL" },
    { 0x00B4u, S5_VG_4KA, 0u,                          "4K-A 29.97p 4:2:2 150M",  "3328x2496 4:3变形 10bit 4:2:2" },
    { 0x00B5u, S5_VG_4KA, S5_VF_ALLI,                  "4K-A 29.97p 400M ALL-I",  "3328x2496 4:3全帧内 400M(需V60+)" },
    { 0x00B8u, S5_VG_4KA, S5_VF_ALLI,                  "4K-A 23.98p 400M ALL-I",  "3328x2496 4:3全帧内 400M(需V60+)" },
    { 0x00BBu, S5_VG_4KA, S5_VF_ALLI | S5_VF_TRUE24,   "4K-A 24.00p 400M ALL-I",  "3328x2496 真24p全帧内 400M" },

    /* Group 3: Cinema 4K 17:9 4096x2160 (bits 12..21) */
    { 0x008Bu, S5_VG_C4K, 0u,                          "C4K 59.94p 10b HEVC",     "4096x2160 10bit 200M 原厂隐藏释放" },
    { 0x008Cu, S5_VG_C4K, S5_VF_PAL,                   "C4K 50.00p 10b PAL",      "4096x2160 10bit 200M PAL隐藏释放" },
    { 0x0092u, S5_VG_C4K, S5_VF_OFFICIAL,              "C4K 59.94p 8b 原厂",      "4096x2160 8bit 150M 原厂默认" },
    { 0x0093u, S5_VG_C4K, S5_VF_OFFICIAL | S5_VF_PAL,  "C4K 50.00p 8b PAL原厂",   "4096x2160 8bit 150M PAL原厂" },
    { 0x0090u, S5_VG_C4K, S5_VF_ALLI,                  "C4K 29.97p 400M ALL-I",   "4096x2160 10bit 4:2:2 400M全帧内" },
    { 0x0094u, S5_VG_C4K, S5_VF_OFFICIAL,              "C4K 29.97p 10b 原厂",     "4096x2160 10bit 4:2:2 150M 原厂" },
    { 0x00FEu, S5_VG_C4K, S5_VF_OFFICIAL | S5_VF_PAL,  "C4K 25.00p 10b PAL原厂",  "4096x2160 10bit 4:2:2 PAL原厂" },
    { 0x0098u, S5_VG_C4K, S5_VF_ALLI,                  "C4K 23.98p 400M ALL-I",   "4096x2160 10bit 4:2:2 400M全帧内" },
    { 0x0096u, S5_VG_C4K, S5_VF_OFFICIAL,              "C4K 23.98p 10b 原厂",     "4096x2160 10bit 4:2:2 150M 原厂" },
    { 0x009Au, S5_VG_C4K, S5_VF_ALLI | S5_VF_TRUE24,   "C4K 24.00p 400M ALL-I",   "4096x2160 真24p 400M全帧内" },

    /* Group 4: 4K UHD 16:9 3840x2160 (bits 22..31) */
    { 0x009Bu, S5_VG_4K,  S5_VF_OFFICIAL,              "4K 59.94p 10b 原厂",      "3840x2160 10bit HEVC 200M 原厂" },
    { 0x009Cu, S5_VG_4K,  S5_VF_OFFICIAL | S5_VF_PAL,  "4K 50.00p 10b PAL原厂",   "3840x2160 10bit HEVC PAL原厂" },
    { 0x009Fu, S5_VG_4K,  S5_VF_OFFICIAL,              "4K 59.94p 8b 原厂",       "3840x2160 8bit 150M 原厂" },
    { 0x00A0u, S5_VG_4K,  S5_VF_OFFICIAL | S5_VF_PAL,  "4K 50.00p 8b PAL原厂",    "3840x2160 8bit 150M PAL原厂" },
    { 0x00A3u, S5_VG_4K,  S5_VF_ALLI,                  "4K 29.97p 400M ALL-I",    "3840x2160 10bit 4:2:2 400M全帧内" },
    { 0x00A1u, S5_VG_4K,  S5_VF_OFFICIAL,              "4K 29.97p 10b 原厂",      "3840x2160 10bit 4:2:2 150M 原厂" },
    { 0x00A2u, S5_VG_4K,  S5_VF_OFFICIAL | S5_VF_PAL,  "4K 25.00p 10b PAL原厂",   "3840x2160 10bit 4:2:2 PAL原厂" },
    { 0x00A9u, S5_VG_4K,  S5_VF_ALLI,                  "4K 23.98p 400M ALL-I",    "3840x2160 10bit 4:2:2 400M全帧内" },
    { 0x00A8u, S5_VG_4K,  S5_VF_OFFICIAL,              "4K 23.98p 10b 原厂",      "3840x2160 10bit 4:2:2 150M 原厂" },
    { 0x00ACu, S5_VG_4K,  S5_VF_ALLI | S5_VF_TRUE24,   "4K 24.00p 400M ALL-I",    "3840x2160 真24p 400M全帧内" },

    /* Group 5: FHD 1920x1080 (bits 32..39) */
    { 0x00BCu, S5_VG_FHD, S5_VF_ALLI,                  "FHD 59.94p 200M ALL-I",   "1920x1080 10bit 4:2:2 200M全帧内" },
    { 0x00BEu, S5_VG_FHD, S5_VF_OFFICIAL,              "FHD 59.94p 10b 原厂",     "1920x1080 10bit 4:2:2 100M 原厂" },
    { 0x00BFu, S5_VG_FHD, S5_VF_OFFICIAL | S5_VF_PAL,  "FHD 50.00p 10b PAL原厂",  "1920x1080 10bit 4:2:2 PAL原厂" },
    { 0x00CAu, S5_VG_FHD, S5_VF_ALLI,                  "FHD 29.97p 200M ALL-I",   "1920x1080 10bit 4:2:2 200M全帧内" },
    { 0x00CCu, S5_VG_FHD, S5_VF_OFFICIAL,              "FHD 29.97p 10b 原厂",     "1920x1080 10bit 4:2:2 100M 原厂" },
    { 0x00CDu, S5_VG_FHD, S5_VF_OFFICIAL | S5_VF_PAL,  "FHD 25.00p 10b PAL原厂",  "1920x1080 10bit 4:2:2 PAL原厂" },
    { 0x00D0u, S5_VG_FHD, S5_VF_ALLI,                  "FHD 23.98p 200M ALL-I",   "1920x1080 10bit 4:2:2 200M全帧内" },
    { 0x00D4u, S5_VG_FHD, S5_VF_TRUE24,                "FHD 24.00p 10b 真24p",    "1920x1080 真24p 10bit(修0x00BD)" },
};

static inline uint32_t s5_vid_fav_get(const uint8_t mask[6], uint32_t idx) {
    if (idx >= 40u) return 0u;
    return (mask[idx >> 3] >> (idx & 7u)) & 1u;
}

static inline void s5_vid_fav_toggle(uint8_t mask[6], uint32_t idx) {
    if (idx >= 40u) return;
    mask[idx >> 3] ^= (uint8_t)(1u << (idx & 7u));
}

static inline uint32_t s5_vid_fav_count(const uint8_t mask[6]) {
    uint32_t c = 0u;
    for (uint32_t i = 0u; i < 40u; ++i) {
        if (s5_vid_fav_get(mask, i)) c++;
    }
    return c;
}

static inline int s5_vid_cat_find_qid(uint16_t base_qid) {
    for (uint32_t i = 0u; i < 40u; ++i) {
        if (k_s5_vid_catalog[i].qid == base_qid) return (int)i;
    }
    return -1;
}

#endif /* S5_VID_CATALOG_H */
