// RULES-ACTIVE-GLOBAL
#ifndef S5_VID_CATALOG_H
#define S5_VID_CATALOG_H

#include <stdint.h>

/* Canonical 44-entry MOV Video Format Catalog for Lumix DC-S5 (MC801 V2.90)
 * Shared by plugins/p_vid.c (menu filter/organizer), src/control_center.c (favorites UI),
 * and synchronized 1:1 with desktop-app/src/core/videoCatalog.ts (bit 0..43 in vid_fav_mask[6]).
 *
 * Sensor-area notation (English, concise & consistent across camera UI + desktop app):
 *   OG 3:2    : Full-sensor 3:2 Open Gate (5952x3968 6K or 2880x1920 2x2-binned 3K)
 *   Full      : Full-Frame 16:9 / 17:9 (zero crop)
 *   APS-C     : Super35 / APS-C 1.5x crop 16:9 / 17:9
 *   APS-C 4:3 : Super35 / APS-C 4:3 Anamorphic (3328x2496)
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
#define S5_VG_3K        2u
#define S5_VG_4KA       3u
#define S5_VG_C4K       4u
#define S5_VG_4K        5u
#define S5_VG_FHD       6u

typedef struct {
    uint16_t qid;
    uint8_t  group;
    uint8_t  flags;
    const char *label;  /* Concise label with English sensor-area tag for Control Center */
    const char *detail; /* DISP / footer detail line */
} S5VidCatalogEntry;

static const S5VidCatalogEntry k_s5_vid_catalog[44] = {
    /* Group 0: 6K Open Gate 3:2 (bits 0..1) */
    { 0x00EDu, S5_VG_6K,  0u,                          "6K OG 3:2 23.98p 10b",    "5952x3968 OG 3:2 HEVC 10bit 200M" },
    { 0x00EEu, S5_VG_6K,  S5_VF_TRUE24,                "6K OG 3:2 24.00p 10b",    "5952x3968 OG 3:2 真24.00p 200M" },

    /* Group 1: 5.9K Full-Frame 16:9 (bits 2..5) */
    { 0x00F4u, S5_VG_59K, 0u,                          "5.9K Full 29.97p 10b",    "5888x3312 Full 16:9 HEVC 可提265M" },
    { 0x00F3u, S5_VG_59K, S5_VF_PAL,                   "5.9K Full 25p PAL 10b",   "5888x3312 Full 16:9 PAL 200M/210M" },
    { 0x00F2u, S5_VG_59K, S5_VF_TRUE24,                "5.9K Full 24.00p 10b",    "5888x3312 Full 16:9 电影真24.00p" },
    { 0x00F1u, S5_VG_59K, 0u,                          "5.9K Full 23.98p 10b",    "5888x3312 Full 16:9 HEVC 200M" },

    /* Group 3: 4K-A APS-C 4:3 Anamorphic (bits 6..11) */
    { 0x00AEu, S5_VG_4KA, 0u,                          "4K-A APS-C 4:3 59.94p",   "3328x2496 APS-C 4:3 10b HEVC 200M" },
    { 0x00AFu, S5_VG_4KA, S5_VF_PAL,                   "4K-A APS-C 4:3 50p PAL",  "3328x2496 APS-C 4:3 PAL 10b 200M" },
    { 0x00B4u, S5_VG_4KA, 0u,                          "4K-A APS-C 4:3 29.97p",   "3328x2496 APS-C 4:3 10b 4:2:2 150M" },
    { 0x00B5u, S5_VG_4KA, S5_VF_ALLI,                  "4K-A APS-C 4:3 30p I",    "3328x2496 APS-C 4:3 400M ALL-I" },
    { 0x00B8u, S5_VG_4KA, S5_VF_ALLI,                  "4K-A APS-C 4:3 24p I",    "3328x2496 APS-C 4:3 400M ALL-I" },
    { 0x00BBu, S5_VG_4KA, S5_VF_ALLI | S5_VF_TRUE24,   "4K-A APS-C 4:3 24.00 I",  "3328x2496 APS-C 4:3 真24p 400M" },

    /* Group 2 & 4: 3K OG 3:2 (when 3K OG ON) / Cinema 4K 17:9 (bits 12..21) */
    { 0x008Bu, S5_VG_3K,  0u,                          "3K OG 3:2 59.94p 10b",    "开3K片门=2880x1920 OG 3:2 / 关=C4K APS-C" },
    { 0x008Cu, S5_VG_3K,  S5_VF_PAL,                   "3K OG 3:2 50p PAL 10b",   "开3K片门=2880x1920 OG 3:2 / 关=C4K APS-C" },
    { 0x0092u, S5_VG_C4K, S5_VF_OFFICIAL,              "C4K APS-C 59.94p 8b",     "4096x2160 APS-C 8bit 150M 原厂" },
    { 0x0093u, S5_VG_C4K, S5_VF_OFFICIAL | S5_VF_PAL,  "C4K APS-C 50p 8b PAL",    "4096x2160 APS-C 8bit 150M PAL原厂" },
    { 0x0090u, S5_VG_C4K, S5_VF_ALLI,                  "C4K Full 29.97p ALL-I",   "4096x2160 Full 10b 4:2:2 400M" },
    { 0x0094u, S5_VG_C4K, S5_VF_OFFICIAL,              "C4K Full 29.97p 10b",     "4096x2160 Full 10b 4:2:2 150M 原厂" },
    { 0x00FEu, S5_VG_C4K, S5_VF_OFFICIAL | S5_VF_PAL,  "C4K Full 25p 10b PAL",    "4096x2160 Full 10b 4:2:2 PAL原厂" },
    { 0x0098u, S5_VG_C4K, S5_VF_ALLI,                  "C4K Full 23.98p ALL-I",   "4096x2160 Full 10b 4:2:2 400M" },
    { 0x0096u, S5_VG_C4K, S5_VF_OFFICIAL,              "C4K Full 23.98p 10b",     "4096x2160 Full 10b 4:2:2 150M 原厂" },
    { 0x009Au, S5_VG_C4K, S5_VF_ALLI | S5_VF_TRUE24,   "C4K Full 24.00p ALL-I",   "4096x2160 Full 真24p 400M ALL-I" },

    /* Group 5: 4K UHD 16:9 3840x2160 (bits 22..31) */
    { 0x009Bu, S5_VG_4K,  S5_VF_OFFICIAL,              "4K APS-C 59.94p 10b",     "3840x2160 APS-C 10b HEVC 200M 原厂" },
    { 0x009Cu, S5_VG_4K,  S5_VF_OFFICIAL | S5_VF_PAL,  "4K APS-C 50p 10b PAL",    "3840x2160 APS-C 10b HEVC PAL原厂" },
    { 0x009Fu, S5_VG_4K,  S5_VF_OFFICIAL,              "4K APS-C 59.94p 8b",      "3840x2160 APS-C 8bit 150M 原厂" },
    { 0x00A0u, S5_VG_4K,  S5_VF_OFFICIAL | S5_VF_PAL,  "4K APS-C 50p 8b PAL",     "3840x2160 APS-C 8bit 150M PAL原厂" },
    { 0x00A3u, S5_VG_4K,  S5_VF_ALLI,                  "4K Full 29.97p ALL-I",    "3840x2160 Full 10b 4:2:2 400M" },
    { 0x00A1u, S5_VG_4K,  S5_VF_OFFICIAL,              "4K Full 29.97p 10b",      "3840x2160 Full 10b 4:2:2 150M 原厂" },
    { 0x00A2u, S5_VG_4K,  S5_VF_OFFICIAL | S5_VF_PAL,  "4K Full 25p 10b PAL",     "3840x2160 Full 10b 4:2:2 PAL原厂" },
    { 0x00A9u, S5_VG_4K,  S5_VF_ALLI,                  "4K Full 23.98p ALL-I",    "3840x2160 Full 10b 4:2:2 400M" },
    { 0x00A8u, S5_VG_4K,  S5_VF_OFFICIAL,              "4K Full 23.98p 10b",      "3840x2160 Full 10b 4:2:2 150M 原厂" },
    { 0x00ACu, S5_VG_4K,  S5_VF_ALLI | S5_VF_TRUE24,   "4K Full 24.00p ALL-I",    "3840x2160 Full 真24p 400M ALL-I" },

    /* Group 6: FHD 1920x1080 Full-Frame 16:9 (bits 32..39) */
    { 0x00BCu, S5_VG_FHD, S5_VF_ALLI,                  "FHD Full 59.94p ALL-I",   "1920x1080 Full 10b 4:2:2 200M" },
    { 0x00BEu, S5_VG_FHD, S5_VF_OFFICIAL,              "FHD Full 59.94p 10b",     "1920x1080 Full 10b 4:2:2 100M 原厂" },
    { 0x00BFu, S5_VG_FHD, S5_VF_OFFICIAL | S5_VF_PAL,  "FHD Full 50p 10b PAL",    "1920x1080 Full 10b 4:2:2 PAL原厂" },
    { 0x00CAu, S5_VG_FHD, S5_VF_ALLI,                  "FHD Full 29.97p ALL-I",   "1920x1080 Full 10b 4:2:2 200M" },
    { 0x00CCu, S5_VG_FHD, S5_VF_OFFICIAL,              "FHD Full 29.97p 10b",     "1920x1080 Full 10b 4:2:2 100M 原厂" },
    { 0x00CDu, S5_VG_FHD, S5_VF_OFFICIAL | S5_VF_PAL,  "FHD Full 25p 10b PAL",    "1920x1080 Full 10b 4:2:2 PAL原厂" },
    { 0x00D0u, S5_VG_FHD, S5_VF_ALLI,                  "FHD Full 23.98p ALL-I",   "1920x1080 Full 10b 4:2:2 200M" },
    { 0x00D4u, S5_VG_FHD, S5_VF_TRUE24,                "FHD Full 24.00p 10b",     "1920x1080 Full 真24p 10bit 100M" },

    /* Extra Unlocked Open Gate / APS-C 48p / FHD 120p&100p w/ Audio (bits 40..43, appended for bit compatibility!) */
    { 0x009Du, S5_VG_3K,  0u,                          "3K OG 3:2 48.00p 10b",    "2880x1920 OG 3:2 2x2全传感(14.8ms)" },
    { 0x009Eu, S5_VG_4K,  0u,                          "4K APS-C 48.00p 10b",     "3840x2160 APS-C 48.00p 10bit 200M" },
    { 0x00C6u, S5_VG_FHD, 0u,                          "FHD Full 119.88p 10b",    "1920x1080 Full 120p 10b 150M 含录音" },
    { 0x00C7u, S5_VG_FHD, S5_VF_PAL,                   "FHD Full 100p PAL 10b",   "1920x1080 Full 100p PAL 150M 含录音" },
};

static inline uint32_t s5_vid_fav_get(const uint8_t mask[6], uint32_t idx) {
    if (idx >= 44u) return 0u;
    return (mask[idx >> 3] >> (idx & 7u)) & 1u;
}

static inline void s5_vid_fav_toggle(uint8_t mask[6], uint32_t idx) {
    if (idx >= 44u) return;
    mask[idx >> 3] ^= (uint8_t)(1u << (idx & 7u));
}

static inline uint32_t s5_vid_fav_count(const uint8_t mask[6]) {
    uint32_t c = 0u;
    for (uint32_t i = 0u; i < 44u; ++i) {
        if (s5_vid_fav_get(mask, i)) c++;
    }
    return c;
}

static inline int s5_vid_cat_find_qid(uint16_t base_qid) {
    for (uint32_t i = 0u; i < 44u; ++i) {
        if (k_s5_vid_catalog[i].qid == base_qid) return (int)i;
    }
    return -1;
}

#endif /* S5_VID_CATALOG_H */
