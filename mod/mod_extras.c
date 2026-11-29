#ifndef MOD_EXTRAS_C
#define MOD_EXTRAS_C

#include <stdint.h>
#include "mod_mem.h"

/* Optional Sound Replacement Loader (A:\SOUNDS\00.wav..27.wav)
 * Sound table @ 0x06E35100 (28 entries x 32 bytes):
 *   +0x00: id, +0x04..+0x10: PCM buffer VAs, +0x14: byte_len (samples * 2), +0x18: cfg ptr, +0x1C: flags
 * Staging buffer strictly bounded to [0x0F000000, 0x0F2F0000) (3 MiB), leaving
 * Fn2 Preview state @ 0x0F301014 (0x8F301014) completely untouched!
 */

#define SND_TABLE_BASE_VA   0x06E35100u
#define SND_ENTRY_COUNT     28u
#define SND_STAGE_BASE_VA   0x0F000000u
#define SND_STAGE_LIMIT_VA  0x0F2F0000u

#define SND_FN_PARSE_PATH   0x06426DA7u
#define SND_FN_OPEN         0x067DC0D5u
#define SND_FN_READ         0x06432F01u
#define SND_FN_CLOSE        0x067DA161u
#define SND_FS_MODE_READ    0x0401u

typedef uint32_t (*snd_parse_fn)(const char *, uint32_t *, const char **, uint16_t *);
typedef uint32_t (*snd_open_fn)(uint32_t, uint32_t *, const char *, uint32_t);
typedef uint32_t (*snd_read_fn)(uint32_t, void *, uint32_t, uint32_t, uint32_t, uint32_t *);
typedef uint32_t (*snd_close_fn)(uint32_t, uint32_t);

typedef struct {
    uint32_t p0, p1, p2, p3, byte_len;
} SndStockBackup;

static SndStockBackup g_snd_backup[SND_ENTRY_COUNT];
static uint8_t g_snd_backup_saved = 0u;
static uint8_t g_snd_loaded_count = 0u;

static void snd_save_backup(void) {
    if (g_snd_backup_saved)
        return;
    for (uint32_t i = 0u; i < SND_ENTRY_COUNT; ++i) {
        uint32_t ent = SND_TABLE_BASE_VA + i * 32u;
        g_snd_backup[i].p0       = mod_read_u32(ent + 0x04u);
        g_snd_backup[i].p1       = mod_read_u32(ent + 0x08u);
        g_snd_backup[i].p2       = mod_read_u32(ent + 0x0Cu);
        g_snd_backup[i].p3       = mod_read_u32(ent + 0x10u);
        g_snd_backup[i].byte_len = mod_read_u32(ent + 0x14u);
    }
    g_snd_backup_saved = 1u;
}

static uint32_t snd_read_dma(uint32_t fd, uint8_t *io, uint32_t len) {
    snd_read_fn p_read = (snd_read_fn)(uintptr_t)SND_FN_READ;
    mod_dcache_clean_inv((uint32_t)(uintptr_t)io, len);
    uint32_t stat[2] = { 0u, 0u };
    if (p_read(fd, io, 0u, len, 0u, stat) != 0u)
        return 0u;
    mod_dcache_clean_inv((uint32_t)(uintptr_t)io, len);
    return stat[1];
}

/* Parse standard PCM WAV header (44100 Hz / 1ch / 16-bit LE) and return data offset & size. */
static int snd_parse_wav_hdr(const uint8_t *buf, uint32_t n, uint32_t *out_data_off, uint32_t *out_data_len) {
    if (n < 44u)
        return 0;
    if (buf[0] != 'R' || buf[1] != 'I' || buf[2] != 'F' || buf[3] != 'F')
        return 0;
    if (buf[8] != 'W' || buf[9] != 'A' || buf[10] != 'V' || buf[11] != 'E')
        return 0;
    uint32_t pos = 12u;
    int fmt_ok = 0;
    while (pos + 8u <= n) {
        uint32_t c_id = (uint32_t)buf[pos] | ((uint32_t)buf[pos + 1u] << 8) |
                        ((uint32_t)buf[pos + 2u] << 16) | ((uint32_t)buf[pos + 3u] << 24);
        uint32_t c_sz = (uint32_t)buf[pos + 4u] | ((uint32_t)buf[pos + 5u] << 8) |
                        ((uint32_t)buf[pos + 6u] << 16) | ((uint32_t)buf[pos + 7u] << 24);
        pos += 8u;
        if (c_id == 0x20746D66u && pos + 16u <= n) { /* "fmt " */
            uint16_t fmt = (uint16_t)buf[pos] | ((uint16_t)buf[pos + 1u] << 8);
            uint16_t ch  = (uint16_t)buf[pos + 2u] | ((uint16_t)buf[pos + 3u] << 8);
            uint16_t bps = (uint16_t)buf[pos + 14u] | ((uint16_t)buf[pos + 15u] << 8);
            if (fmt != 1u || ch != 1u || bps != 16u)
                return 0;
            fmt_ok = 1;
        } else if (c_id == 0x61746164u) { /* "data" */
            if (!fmt_ok || c_sz == 0u)
                return 0;
            *out_data_off = pos;
            *out_data_len = c_sz;
            return 1;
        }
        pos += c_sz + (c_sz & 1u);
    }
    return 0;
}

uint8_t mod_sounds_apply(int enable, uint32_t io_buf_addr) {
    snd_save_backup();
    if (!enable) {
        for (uint32_t i = 0u; i < SND_ENTRY_COUNT; ++i) {
            uint32_t ent = SND_TABLE_BASE_VA + i * 32u;
            mod_write_u32(ent + 0x04u, g_snd_backup[i].p0);
            mod_write_u32(ent + 0x08u, g_snd_backup[i].p1);
            mod_write_u32(ent + 0x0Cu, g_snd_backup[i].p2);
            mod_write_u32(ent + 0x10u, g_snd_backup[i].p3);
            mod_write_u32(ent + 0x14u, g_snd_backup[i].byte_len);
        }
        g_snd_loaded_count = 0u;
        return 0u;
    }

    snd_parse_fn p_parse = (snd_parse_fn)(uintptr_t)SND_FN_PARSE_PATH;
    snd_open_fn  p_open  = (snd_open_fn)(uintptr_t)SND_FN_OPEN;
    snd_close_fn p_close = (snd_close_fn)(uintptr_t)SND_FN_CLOSE;
    uint8_t *io = (uint8_t *)(uintptr_t)io_buf_addr;

    uint32_t cursor = SND_STAGE_BASE_VA;
    uint8_t loaded = 0u;

    for (uint32_t id = 0u; id < SND_ENTRY_COUNT; ++id) {
        char path[24];
        path[0] = 'A'; path[1] = ':'; path[2] = '\\';
        path[3] = 'S'; path[4] = 'O'; path[5] = 'U'; path[6] = 'N'; path[7] = 'D'; path[8] = 'S';
        path[9] = '\\';
        path[10] = (char)('0' + (id / 10u));
        path[11] = (char)('0' + (id % 10u));
        path[12] = '.'; path[13] = 'w'; path[14] = 'a'; path[15] = 'v'; path[16] = '\0';

        uint32_t drv = 0u, fd = 0u;
        const char *rel = 0;
        uint16_t flag = 0u;
        int opened = 0;
        for (uint8_t d = 0u; d < 2u; ++d) {
            path[0] = (d == 0u) ? 'A' : 'B';
            if (p_parse(path, &drv, &rel, &flag) == 0u &&
                p_open(drv, &fd, rel, SND_FS_MODE_READ) == 0u) {
                opened = 1;
                break;
            }
        }
        if (!opened)
            continue;

        uint32_t head_n = snd_read_dma(fd, io, 512u);
        uint32_t data_off = 0u, data_len = 0u;
        if (!snd_parse_wav_hdr(io, head_n, &data_off, &data_len) ||
            data_len > 262144u ||
            cursor + data_len > SND_STAGE_LIMIT_VA) {
            p_close(fd, 0u);
            continue;
        }

        uint8_t *dst = (uint8_t *)(uintptr_t)cursor;
        uint32_t written = 0u;
        if (data_off < head_n) {
            uint32_t avail = head_n - data_off;
            uint32_t take = (avail > data_len) ? data_len : avail;
            for (uint32_t k = 0u; k < take; ++k)
                dst[written + k] = io[data_off + k];
            written += take;
        }
        while (written < data_len) {
            uint32_t rem = data_len - written;
            uint32_t chunk = (rem > 2048u) ? 2048u : rem;
            uint32_t n = snd_read_dma(fd, io, chunk);
            if (n == 0u)
                break;
            for (uint32_t k = 0u; k < n; ++k)
                dst[written + k] = io[k];
            written += n;
        }
        p_close(fd, 0u);

        if (written == data_len) {
            mod_dcache_clean(cursor, data_len);
            uint32_t ent = SND_TABLE_BASE_VA + id * 32u;
            mod_write_u32(ent + 0x04u, cursor);
            mod_write_u32(ent + 0x14u, data_len & ~1u);
            cursor = (cursor + data_len + 31u) & ~31u;
            ++loaded;
        }
    }
    g_snd_loaded_count = loaded;
    return loaded;
}

#endif /* MOD_EXTRAS_C */
