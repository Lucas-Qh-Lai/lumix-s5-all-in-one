// RULES-ACTIVE-GLOBAL
#ifndef MOD_PLUGIN_MGR_C
#define MOD_PLUGIN_MGR_C

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "mod_mem.h"
#include "mod_hook.h"
#include "mod_heap.h"
#include "mod_diag.h"
#include "s5_shared_state.h"

/* Multi-file .S5P Plugin Loader & Lifecycle Manager inside Core S5_MOD.BIN (v1.2.0).
 * - Loads up to 8 ABI v4 plugins from A:\S5_MODS\*.S5P (fallback B:\S5_MODS\*.S5P).
 * - v1.2.0 fixes:
 *     1) Tracks g_plugin_load_attempted_mask so missing/corrupt .S5P files are NOT
 *        retried via synchronous SD FS open on every dial tick or slider drag!
 *     2) Exports extended S5CoreApi fields (ext_state, dcache_inv_only, heap_free,
 *        diag_log, fs_unlink, fs_dir_list, base/core fingerprints).
 *     3) Exposes verified V2.90 FS dir_list (0x065D3C73/0x065D3D63) & unlink (0x065C6CD3).
 */

#define PMGR_FN_FS_PARSE     0x06426DA7u
#define PMGR_FN_FS_OPEN      0x067DC0D5u
#define PMGR_FN_FS_READ      0x06432F01u
#define PMGR_FN_FS_WRITE     0x067302D5u
#define PMGR_FN_FS_CLOSE     0x067DA161u
#define PMGR_FN_FS_SEEK      0x067ADAC9u
#define PMGR_FN_FS_FIND1     0x065D3C73u
#define PMGR_FN_FS_FINDC     0x065D3D63u
#define PMGR_FN_FS_UNLINK    0x065C6CD3u
#define PMGR_FS_MODE_READ    0x0001u
#define PMGR_FS_MODE_WR      0x0002u
#define PMGR_FS_MODE_CREAT   0x0402u
#define PMGR_FS_MODE_TRUNC   0x0802u

typedef uint32_t (*pmgr_fs_parse_fn)(const char *path, uint32_t *drv, const char **rel, uint16_t *flag);
typedef uint32_t (*pmgr_fs_open_fn)(uint32_t drv, uint32_t *fd, const char *rel, uint32_t mode);
typedef uint32_t (*pmgr_fs_read_fn)(uint32_t fd, void *buf, uint32_t flags, uint32_t len, uint32_t z, uint32_t *stat);
typedef uint32_t (*pmgr_fs_write_fn)(uint32_t fd, const void *buf, uint32_t flags, uint32_t len, uint32_t z, uint32_t *stat);
typedef uint32_t (*pmgr_fs_close_fn)(uint32_t fd, uint32_t flags);
typedef uint32_t (*pmgr_fs_seek_fn)(uint32_t fd, uint32_t off, uint32_t whence);
typedef uint32_t (*pmgr_fs_find1_fn)(uint32_t drv, void *spec20, uint32_t *hnd, void *out_ent, uint32_t *cnt, void *z, uint32_t *extra);
typedef uint32_t (*pmgr_fs_findc_fn)(uint32_t hnd, uint32_t extra);
typedef int32_t  (*pmgr_fs_unlink_fn)(const char *path);

typedef struct {
    uint32_t    plugin_id;
    uint32_t    slot_addr;
    uint32_t    slot_size;
    const char *filename;
} S5PluginSlotSpec;

static const S5PluginSlotSpec k_plugin_specs[S5_PLUGIN_COUNT] = {
    { S5_PID_VIDEO,   S5_PSLOT_VIDEO_ADDR,   S5_PSLOT_VIDEO_SIZE,   "S5_VID.S5P"   },
    { S5_PID_AF,      S5_PSLOT_AF_ADDR,      S5_PSLOT_AF_SIZE,      "S5_AF.S5P"    },
    { S5_PID_PHOTO,   S5_PSLOT_PHOTO_ADDR,   S5_PSLOT_PHOTO_SIZE,   "S5_PHOTO.S5P" },
    { S5_PID_COLOR,   S5_PSLOT_COLOR_ADDR,   S5_PSLOT_COLOR_SIZE,   "S5_COLOR.S5P" },
    { S5_PID_LIVE,    S5_PSLOT_LIVE_ADDR,    S5_PSLOT_LIVE_SIZE,    "S5_LIVE.S5P"  },
    { S5_PID_FLASH,   S5_PSLOT_FLASH_ADDR,   S5_PSLOT_FLASH_SIZE,   "S5_FLASH.S5P" },
    { S5_PID_MONITOR, S5_PSLOT_MONITOR_ADDR, S5_PSLOT_MONITOR_SIZE, "S5_MON.S5P"   },
    { S5_PID_SYSTEM,  S5_PSLOT_SYSTEM_ADDR,  S5_PSLOT_SYSTEM_SIZE,  "S5_SYS.S5P"   },
};

static s5_plugin_entry_fn g_plugin_entries[S5_PLUGIN_COUNT];
static S5CoreApi          g_core_api;
static uint8_t            g_pmgr_io_buf[2048] __attribute__((aligned(64)));
static uint8_t            g_plugin_load_attempted_mask = 0u; /* Prevents per-dial SD retry storm! */
static volatile uint32_t  g_pmgr_dir_busy = 0u;

static uint32_t pmgr_crc32(const uint8_t *buf, uint32_t len) {
    /* 16-entry nibble table (64 B): ~4x faster CRC32 with minimal Core footprint */
    static const uint32_t k_nib[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
        0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
        0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu
    };
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < len; ++i) {
        crc ^= buf[i];
        crc = (crc >> 4) ^ k_nib[crc & 0x0Fu];
        crc = (crc >> 4) ^ k_nib[crc & 0x0Fu];
    }
    return ~crc;
}

static volatile S5PluginStatusTable *pmgr_status_table(void) {
    return (volatile S5PluginStatusTable *)(uintptr_t)S5_PLUGIN_STATUS_TABLE_ADDR;
}

static volatile S5V12ExtState *s5_ext_state(void) {
    volatile S5V12ExtState *e = (volatile S5V12ExtState *)(uintptr_t)S5_V12_EXT_STATE_BASE;
    if (e->magic != S5_V12_EXT_MAGIC) {
        volatile uint8_t *p = (volatile uint8_t *)e;
        for (uint32_t i = 0u; i < sizeof(S5V12ExtState); ++i) p[i] = 0u;
        e->magic = S5_V12_EXT_MAGIC;
        e->cleansd_skip_lock = 1u;
        e->synchro_lock_rec = 1u;
        e->gyro_orient_idx = 6u; /* "Zxy" default (s5-unlocker v3.0) */
        e->s5d_detected = (*(const volatile uint16_t *)(uintptr_t)0x062B5C00u == 2u) ? 1u : 0u;
        e->base_fp = S5_BASE_FINGERPRINT;
        e->core_fp = S5_CORE_FINGERPRINT;
    }
    return e;
}

static uint32_t pmgr_fs_read_dma(uint32_t fd, uint8_t *io, uint32_t len) {
    pmgr_fs_read_fn p_read = (pmgr_fs_read_fn)(uintptr_t)PMGR_FN_FS_READ;
    mod_dcache_clean_inv((uint32_t)(uintptr_t)io, len);
    uint32_t stat[2] = { 0u, 0u };
    if (p_read(fd, io, 0u, len, 0u, stat) != 0u)
        return 0u;
    mod_dcache_clean_inv((uint32_t)(uintptr_t)io, len);
    return stat[1] <= len ? stat[1] : 0u;
}

static volatile uint32_t g_pmgr_io_lock = 0u;

/* Bounded trylock avoids ThreadX strict-priority inversion deadlock when a low-priority task
 * sleeps inside SD DMA while a high-priority UI thread attempts to acquire g_pmgr_io_buf. */
static inline int pmgr_io_try_lock(void) {
    for (uint32_t tries = 0u; tries < 65536u; ++tries) {
        if (!__sync_lock_test_and_set(&g_pmgr_io_lock, 1u))
            return 1;
        __asm__ volatile("yield" ::: "memory");
    }
    return 0;
}

static inline void pmgr_io_unlock(void) {
    __sync_lock_release(&g_pmgr_io_lock);
}

static int pmgr_api_fs_read_file(const char *path, uint8_t *dst, uint32_t max_len, uint32_t *out_len) {
    if (!path || !dst || max_len == 0u) return 0;
    pmgr_fs_parse_fn p_parse = (pmgr_fs_parse_fn)(uintptr_t)PMGR_FN_FS_PARSE;
    pmgr_fs_open_fn  p_open  = (pmgr_fs_open_fn)(uintptr_t)PMGR_FN_FS_OPEN;
    pmgr_fs_close_fn p_close = (pmgr_fs_close_fn)(uintptr_t)PMGR_FN_FS_CLOSE;

    uint32_t drv = 0u, fd = 0u;
    const char *rel = 0;
    uint16_t flag = 0u;
    if (p_parse(path, &drv, &rel, &flag) != 0u) return 0;
    if (p_open(drv, &fd, rel, PMGR_FS_MODE_READ) != 0u) return 0;

    uint32_t total = 0u;
    uint32_t dst_addr = (uint32_t)(uintptr_t)dst;
    /* Lock-free 16 KiB direct DMA fast path for 32B-aligned DRAM destinations (e.g. 4 MiB AI models,
     * .S5P plugins, LUTs): cuts SD calls ~8x and NEVER holds g_pmgr_io_lock across blocking DMA! */
    int can_direct = ((dst_addr & 31u) == 0u && dst_addr >= 0x06000000u && dst_addr < 0xC0000000u);
    while (total < max_len) {
        uint32_t rem = max_len - total;
        if (can_direct && ((total & 31u) == 0u) && rem >= 2048u) {
            uint32_t want = (rem > 16384u) ? 16384u : (rem & ~31u);
            uint32_t got = pmgr_fs_read_dma(fd, dst + total, want);
            if (got == 0u) break;
            if (got > want) got = want;
            total += got;
            if (got < want) break;
        } else {
            uint32_t want = (rem > sizeof(g_pmgr_io_buf)) ? sizeof(g_pmgr_io_buf) : rem;
            if (!pmgr_io_try_lock()) break;
            uint32_t got = pmgr_fs_read_dma(fd, g_pmgr_io_buf, want);
            if (got > want) got = want;
            for (uint32_t i = 0u; i < got; ++i)
                dst[total + i] = g_pmgr_io_buf[i];
            pmgr_io_unlock();
            if (got == 0u) break;
            total += got;
            if (got < want) break;
        }
    }
    p_close(fd, 0u);
    if (out_len) *out_len = total;
    return total > 0u ? 1 : 0;
}

static int pmgr_api_fs_write_file(const char *path, const uint8_t *src, uint32_t len) {
    if (mod_write_path_forbidden(path) || !src || len == 0u) return 0;
    pmgr_fs_parse_fn p_parse = (pmgr_fs_parse_fn)(uintptr_t)PMGR_FN_FS_PARSE;
    pmgr_fs_open_fn  p_open  = (pmgr_fs_open_fn)(uintptr_t)PMGR_FN_FS_OPEN;
    pmgr_fs_write_fn p_write = (pmgr_fs_write_fn)(uintptr_t)PMGR_FN_FS_WRITE;
    pmgr_fs_close_fn p_close = (pmgr_fs_close_fn)(uintptr_t)PMGR_FN_FS_CLOSE;

    uint32_t drv = 0u, fd = 0u;
    const char *rel = 0;
    uint16_t flag = 0u;
    if (p_parse(path, &drv, &rel, &flag) != 0u) return 0;
    /* Truncate existing files FIRST so shorter rewrites never leave trailing garbage! */
    if (p_open(drv, &fd, rel, PMGR_FS_MODE_TRUNC) != 0u &&
        p_open(drv, &fd, rel, PMGR_FS_MODE_CREAT) != 0u &&
        p_open(drv, &fd, rel, PMGR_FS_MODE_WR) != 0u) {
        return 0;
    }

    uint32_t off = 0u;
    int ok = 1;
    while (off < len) {
        uint32_t chunk = len - off;
        if (chunk > sizeof(g_pmgr_io_buf)) chunk = sizeof(g_pmgr_io_buf);
        if (!pmgr_io_try_lock()) { ok = 0; break; }
        for (uint32_t i = 0u; i < chunk; ++i)
            g_pmgr_io_buf[i] = src[off + i];
        mod_dcache_clean_inv((uint32_t)(uintptr_t)g_pmgr_io_buf, chunk);
        uint32_t stat[2] = { 0u, 0u };
        uint32_t rc = p_write(fd, g_pmgr_io_buf, 0u, chunk, 0u, stat);
        pmgr_io_unlock();
        if (rc != 0u || stat[1] != chunk) {
            ok = 0;
            break;
        }
        off += chunk;
    }
    p_close(fd, 0u);
    return ok;
}

static int pmgr_api_fs_unlink(const char *path) {
    if (mod_write_path_forbidden(path)) return -1;
    return ((pmgr_fs_unlink_fn)(uintptr_t)PMGR_FN_FS_UNLINK)(path);
}

typedef struct {
    int (*cb)(const void *entry, void *ctx);
    void *ctx;
    int count;
} PmgrDirBridge;

typedef struct {
    char     name[64];
    uint64_t size;
    uint32_t attr;
    uint16_t year, month, day, hour, minute, second;
} PmgrDirEntry;

static uint16_t pmgr_rd16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t pmgr_rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int pmgr_dir_fw_cb(const uint8_t *raw128, const uintptr_t *info) {
    if (!raw128 || !info || !info[1]) return 0;
    PmgrDirBridge *br = (PmgrDirBridge *)info[1];
    PmgrDirEntry ent;
    const char *src = (const char *)(raw128 + 0x0Du);
    const char *base = src;
    /* The name field ends where the size starts. Never read metadata as
     * pathname bytes, and never pass truncated names to destructive users. */
    const char *end = (const char *)raw128 + 0x50u;
    const char *q = src;
    while (q < end && *q) {
        if (*q == '\\' || *q == '/') base = q + 1;
        ++q;
    }
    if (q == end) return 1;
    if (q == src) {
        base = (const char *)raw128;
        q = base;
        while (q < src && *q) ++q;
        if (q == src) return 1;
    }
    if (q == base || (uint32_t)(q - base) >= sizeof(ent.name)) return 1;
    uint32_t n = 0u;
    while (base < q) ent.name[n++] = *base++;
    ent.name[n] = '\0';
    if (!ent.name[0] || (ent.name[0] == '.' && (!ent.name[1] || (ent.name[1] == '.' && !ent.name[2]))))
        return 1;
    ent.size   = ((uint64_t)pmgr_rd32(raw128 + 0x54u) << 32) | (uint64_t)pmgr_rd32(raw128 + 0x50u);
    ent.attr   = pmgr_rd32(raw128 + 0x58u);
    ent.year   = pmgr_rd16(raw128 + 0x5Cu);
    ent.month  = pmgr_rd16(raw128 + 0x5Eu);
    ent.day    = pmgr_rd16(raw128 + 0x60u);
    ent.hour   = pmgr_rd16(raw128 + 0x62u);
    ent.minute = pmgr_rd16(raw128 + 0x64u);
    ent.second = pmgr_rd16(raw128 + 0x66u);
    br->count++;
    return br->cb(&ent, br->ctx) ? 1 : 0;
}

static int pmgr_api_fs_dir_list(const char *dir_path, int (*cb)(const void *entry, void *ctx), void *ctx) {
    if (!dir_path || !cb) return -1;
    if (!((dir_path[0] == 'A' || dir_path[0] == 'B') && dir_path[1] == ':' && dir_path[2] == '\\'))
        return -1;
    char pat[64];
    uint32_t len = 0u;
    while (len < 58u && dir_path[len]) { pat[len] = dir_path[len]; len++; }
    if (len == 0u || dir_path[len]) return -1;
    if (pat[len - 1u] != '\\') pat[len++] = '\\';
    pat[len++] = '*'; pat[len++] = '.'; pat[len++] = '*'; pat[len] = '\0';

    uint32_t drv = 0u, hnd = 0u, found = 0u, extra = 0u;
    const char *rel = 0;
    uint16_t flag = 0u;
    if (((pmgr_fs_parse_fn)(uintptr_t)PMGR_FN_FS_PARSE)(pat, &drv, &rel, &flag) != 0u)
        return -2;
    if (__sync_lock_test_and_set(&g_pmgr_dir_busy, 1u) != 0u)
        return -1;
    PmgrDirBridge br = { cb, ctx, 0 };
    /* 0x063E9110 prepends "A:"/"B:" from drv via strcat -> spec.pattern MUST be drive-relative ("\DIR\*.*")! */
    const char *rel_pat = (rel && rel[0] == '\\') ? rel : (pat + 2);
    struct { const char *pattern; uint16_t flags, max_count; uint32_t reserved; void *cb; void *cb_ctx; } spec;
    spec.pattern = rel_pat;
    spec.flags = 0u;
    spec.max_count = 0u;
    spec.reserved = 0u;
    spec.cb = (void *)(uintptr_t)pmgr_dir_fw_cb;
    spec.cb_ctx = &br;
    uint32_t rc = ((pmgr_fs_find1_fn)(uintptr_t)PMGR_FN_FS_FIND1)(drv, &spec, &hnd, 0, &found, 0, &extra);
    /* Real FW 0x063E9110 returns 0xA508 (NO_MORE_FILES) on normal callback completion; always close hnd! */
    int ok = (rc == 0u || rc == 0xA508u);
    if (hnd != 0u || ok) {
        (void)((pmgr_fs_findc_fn)(uintptr_t)PMGR_FN_FS_FINDC)(hnd, extra);
    }
    __sync_lock_release(&g_pmgr_dir_busy);
    return ok ? br.count : -3;
}

static void pmgr_api_report_status(uint32_t plugin_id, uint8_t state_code, uint8_t reason_code,
                                   uint32_t hits, uint32_t aux0, uint32_t aux1, uint32_t aux2) {
    if (plugin_id >= S5_PLUGIN_COUNT) return;
    volatile S5PluginLiveInfo *info = &pmgr_status_table()->slots[plugin_id];
    info->state_code  = state_code;
    info->reason_code = reason_code;
    info->hit_count   = hits;
    info->aux0        = aux0;
    info->aux1        = aux1;
    info->aux2        = aux2;
}

static int      pmgr_wrap_redline(uint32_t va, uint32_t bytes) { return mod_addr_is_redline(va, bytes); }
static int      pmgr_wrap_patch_bytes(uint8_t m, uint32_t va, const uint8_t *b, uint8_t l) { return mod_hook_patch_bytes(m, va, b, l); }
static int      pmgr_wrap_patch_u16(uint8_t m, uint32_t va, uint16_t v) { return mod_hook_patch_u16(m, va, v); }
static int      pmgr_wrap_patch_u32(uint8_t m, uint32_t va, uint32_t v) { return mod_hook_patch_u32(m, va, v); }
static int      pmgr_wrap_patch_bl(uint8_t m, uint32_t s, uint32_t d) { return mod_hook_patch_bl(m, s, d); }
static int      pmgr_wrap_patch_bw(uint8_t m, uint32_t s, uint32_t d) { return mod_hook_patch_bw(m, s, d); }
static uint32_t pmgr_wrap_rollback(uint8_t m) { return mod_hook_rollback_module(m); }
static int      pmgr_wrap_cas_eep(uint32_t va, uint32_t c, uint32_t s) { return mod_cas_volatile_eeprom_u32(va, c, s); }
static void     pmgr_wrap_dcache(uint32_t a, uint32_t b) { mod_dcache_clean_inv(a, b); }
static void     pmgr_wrap_dcache_inv(uint32_t a, uint32_t b) { mod_dcache_inv_only(a, b); }
static void     pmgr_wrap_icache(uint32_t a, uint32_t b) { mod_sync_icache(a, b); }
static void    *pmgr_wrap_heap_alloc(uint32_t b, uint32_t al) { return mod_heap_alloc(b, al); }
static void     pmgr_wrap_heap_free(void *p) { mod_heap_free(p); }
static void     pmgr_wrap_heap_reset(void) { mod_heap_reset_scratch(); }
static void     pmgr_wrap_diag_log(const char *m) { s5_diag_log(m); }
static int      pmgr_wrap_diag_en(void) { return s5_diag_is_enabled(); }

static void pmgr_init_api(volatile S5ModTable *tbl, volatile CcState *st) {
    volatile S5V12ExtState *ext = s5_ext_state();
    s5_diag_init(ext->debug_log_en);
    g_plugin_load_attempted_mask = 0u;

    g_core_api.abi_version          = S5_MOD_ABI_VERSION;
    g_core_api.addr_is_redline      = pmgr_wrap_redline;
    g_core_api.hook_patch_bytes     = pmgr_wrap_patch_bytes;
    g_core_api.hook_patch_u16       = pmgr_wrap_patch_u16;
    g_core_api.hook_patch_u32       = pmgr_wrap_patch_u32;
    g_core_api.hook_patch_bl        = pmgr_wrap_patch_bl;
    g_core_api.hook_patch_bw        = pmgr_wrap_patch_bw;
    g_core_api.hook_rollback_module = pmgr_wrap_rollback;
    g_core_api.cas_eeprom_u32       = pmgr_wrap_cas_eep;
    g_core_api.dcache_clean_inv     = pmgr_wrap_dcache;
    g_core_api.sync_icache          = pmgr_wrap_icache;
    g_core_api.heap_alloc           = pmgr_wrap_heap_alloc;
    g_core_api.heap_reset           = pmgr_wrap_heap_reset;
    g_core_api.fs_read_file         = pmgr_api_fs_read_file;
    g_core_api.fs_write_file        = pmgr_api_fs_write_file;
    g_core_api.report_status        = pmgr_api_report_status;
    g_core_api.mod_table            = tbl;
    g_core_api.cc_state             = (void *)(uintptr_t)st;
    /* v1.2.0 extended API */
    g_core_api.ext_state            = (void *)(uintptr_t)ext;
    g_core_api.dcache_inv_only      = pmgr_wrap_dcache_inv;
    g_core_api.heap_free            = pmgr_wrap_heap_free;
    g_core_api.diag_log             = pmgr_wrap_diag_log;
    g_core_api.diag_is_enabled      = pmgr_wrap_diag_en;
    g_core_api.fs_unlink            = pmgr_api_fs_unlink;
    g_core_api.fs_dir_list          = pmgr_api_fs_dir_list;
    g_core_api.core_fingerprint     = S5_CORE_FINGERPRINT;
    g_core_api.base_fingerprint     = S5_BASE_FINGERPRINT;

    volatile S5PluginStatusTable *pt = pmgr_status_table();
    for (uint32_t i = 0u; i < S5_PLUGIN_COUNT; ++i) {
        g_plugin_entries[i] = 0;
        pt->slots[i].loaded        = 0u;
        pt->slots[i].enabled       = (st->plugin_enable_mask & (1u << i)) ? 1u : 0u;
        pt->slots[i].state_code    = S5_PSTAT_NOT_LOADED;
        pt->slots[i].reason_code   = 5u;
        pt->slots[i].version_u32   = 0u;
        pt->slots[i].payload_bytes = 0u;
        pt->slots[i].hit_count     = 0u;
        pt->slots[i].aux0          = 0u;
        pt->slots[i].aux1          = 0u;
        pt->slots[i].aux2          = 0u;
        const char *fn = k_plugin_specs[i].filename;
        uint32_t k = 0u;
        for (; k < 15u && fn[k]; ++k) pt->slots[i].filename[k] = fn[k];
        pt->slots[i].filename[k] = '\0';
    }
}

__attribute__((unused)) static void pmgr_reset_load_retry_mask(void) {
    g_plugin_load_attempted_mask = 0u;
}

static void pmgr_build_path(char out[36], char drive_ch, const char *fname) {
    out[0] = drive_ch; out[1] = ':'; out[2] = '\\';
    out[3] = 'S'; out[4] = '5'; out[5] = '_';
    out[6] = 'M'; out[7] = 'O'; out[8] = 'D'; out[9] = 'S';
    out[10] = '\\';
    uint32_t i = 0u;
    for (; i < 20u && fname[i]; ++i) out[11u + i] = fname[i];
    out[11u + i] = '\0';
}

static int pmgr_load_one(uint32_t pid, volatile CcState *st) {
    if (pid >= S5_PLUGIN_COUNT) return 0;
    const S5PluginSlotSpec *spec = &k_plugin_specs[pid];
    volatile S5PluginLiveInfo *info = &pmgr_status_table()->slots[pid];

    if (g_plugin_entries[pid] && info->loaded)
        return 1;
    g_plugin_load_attempted_mask |= (uint8_t)(1u << pid);

    pmgr_fs_parse_fn p_parse = (pmgr_fs_parse_fn)(uintptr_t)PMGR_FN_FS_PARSE;
    pmgr_fs_open_fn  p_open  = (pmgr_fs_open_fn)(uintptr_t)PMGR_FN_FS_OPEN;
    pmgr_fs_close_fn p_close = (pmgr_fs_close_fn)(uintptr_t)PMGR_FN_FS_CLOSE;

    const char drives[2] = { 'A', 'B' };
    uint8_t fail_reason = 5u;
    for (uint32_t d = 0u; d < 2u; ++d) {
        char path[36];
        pmgr_build_path(path, drives[d], spec->filename);
        uint32_t drv = 0u, fd = 0u;
        const char *rel = 0;
        uint16_t flag = 0u;
        if (p_parse(path, &drv, &rel, &flag) != 0u) continue;
        if (p_open(drv, &fd, rel, PMGR_FS_MODE_READ) != 0u) continue;

        uint32_t got = 0u;
        S5PluginHeader hdr;
        if (pmgr_io_try_lock()) {
            got = pmgr_fs_read_dma(fd, g_pmgr_io_buf, sizeof(S5PluginHeader));
            if (got == sizeof(S5PluginHeader)) {
                uint8_t *hp = (uint8_t *)&hdr;
                for (uint32_t i = 0u; i < sizeof(S5PluginHeader); ++i) hp[i] = g_pmgr_io_buf[i];
            }
            pmgr_io_unlock();
        }
        if (got != sizeof(S5PluginHeader)) {
            p_close(fd, 0u);
            fail_reason = 4u;
            continue;
        }

        if (hdr.magic != S5_PLUGIN_HDR_MAGIC ||
            hdr.abi_version != S5_MOD_ABI_VERSION ||
            hdr.plugin_id != pid ||
            hdr.load_addr != spec->slot_addr ||
            hdr.payload_size == 0u ||
            hdr.payload_size > spec->slot_size ||
            hdr.bss_size > spec->slot_size - hdr.payload_size ||
            hdr.entry_addr < spec->slot_addr ||
            hdr.entry_addr >= spec->slot_addr + hdr.payload_size ||
            !(hdr.entry_addr & 1u)) {
            p_close(fd, 0u);
            fail_reason = 4u;
            continue;
        }

        /* Fast lock-free 16 KiB direct DMA into 32B-aligned plugin slot! */
        uint8_t *dst = (uint8_t *)(uintptr_t)spec->slot_addr;
        uint32_t rem = hdr.payload_size, off = 0u;
        while (rem > 0u) {
            if (((off & 31u) == 0u) && rem >= 2048u) {
                uint32_t chunk = (rem > 16384u) ? 16384u : (rem & ~31u);
                uint32_t n = pmgr_fs_read_dma(fd, dst + off, chunk);
                if (n == 0u) break;
                if (n > chunk) n = chunk;
                off += n;
                rem -= n;
            } else {
                uint32_t chunk = (rem > sizeof(g_pmgr_io_buf)) ? sizeof(g_pmgr_io_buf) : rem;
                if (!pmgr_io_try_lock()) break;
                uint32_t n = pmgr_fs_read_dma(fd, g_pmgr_io_buf, chunk);
                if (n > chunk) n = chunk;
                for (uint32_t i = 0u; i < n; ++i) dst[off + i] = g_pmgr_io_buf[i];
                pmgr_io_unlock();
                if (n == 0u) break;
                off += n;
                rem -= n;
            }
        }
        p_close(fd, 0u);

        if (off != hdr.payload_size || pmgr_crc32(dst, hdr.payload_size) != hdr.crc32) {
            fail_reason = 4u;
            continue;
        }

        for (uint32_t i = 0u; i < hdr.bss_size; ++i) dst[hdr.payload_size + i] = 0u;
        mod_sync_icache(spec->slot_addr, hdr.payload_size + hdr.bss_size);

        /* INIT is a probe/registration-only operation. Publish the entry
         * only after it succeeds: otherwise TICK/CUSTOM/APPLY can call into a
         * plugin that has explicitly rejected initialization. */
        s5_plugin_entry_fn entry = (s5_plugin_entry_fn)(uintptr_t)hdr.entry_addr;
        info->state_code = S5_PSTAT_IDLE_OFF;
        info->reason_code = 0u;
        if (entry(&g_core_api, S5_PCMD_INIT, (void *)(uintptr_t)st) <= 0) {
            /* Do not schedule or call UNLOAD on an uninitialized entry.
             * INIT is responsible for freeing its own failed probe resources. */
            g_plugin_entries[pid] = 0;
            fail_reason = 8u;
            s5_diag_log("plugin init failed");
            s5_diag_log(spec->filename);
            break; /* no implicit retry from the other card after INIT failed */
        }
        info->enabled       = 1u;
        info->version_u32   = hdr.version_u32;
        info->payload_bytes = hdr.payload_size + hdr.bss_size;
        g_plugin_entries[pid] = entry;
        __asm__ volatile("dmb sy" ::: "memory");
        info->loaded        = 1u;
        s5_diag_log(spec->filename);
        return 1;
    }

    g_plugin_entries[pid] = 0;
    info->loaded = 0u;
    info->version_u32 = 0u;
    info->payload_bytes = 0u;
    info->hit_count = info->aux0 = info->aux1 = info->aux2 = 0u;
    info->state_code = (fail_reason == 4u || fail_reason == 8u)
        ? S5_PSTAT_LOAD_ERROR : S5_PSTAT_NOT_LOADED;
    info->reason_code = fail_reason;
    return 0;
}

static void pmgr_unload_one(uint32_t pid, volatile CcState *st) {
    if (pid >= S5_PLUGIN_COUNT) return;
    volatile S5PluginLiveInfo *info = &pmgr_status_table()->slots[pid];
    if (g_plugin_entries[pid] && info->loaded) {
        g_plugin_entries[pid](&g_core_api, S5_PCMD_UNLOAD, (void *)(uintptr_t)st);
    }
    g_plugin_entries[pid] = 0;
    g_plugin_load_attempted_mask &= (uint8_t)~(1u << pid);
    info->loaded = 0u;
    info->enabled = 0u;
    info->state_code = S5_PSTAT_NOT_LOADED;
    info->reason_code = 0u;
    info->hit_count = 0u;
    info->version_u32 = 0u;
    info->payload_bytes = 0u;
    info->aux0 = info->aux1 = info->aux2 = 0u;
}

static void pmgr_refresh_counts(volatile CcState *st) {
    uint8_t loaded_cnt = 0u;
    volatile S5PluginStatusTable *pt = pmgr_status_table();
    for (uint32_t pid = 0u; pid < S5_PLUGIN_COUNT; ++pid) {
        if (pt->slots[pid].loaded && g_plugin_entries[pid]) loaded_cnt++;
    }
    st->active_plugins_cnt = loaded_cnt;
    st->active_hooks_cnt = (uint16_t)mod_hook_active_count();
}

/* Incremental single-plugin sync: changing 1 switch only applies its owning plugin instead of
 * triggering all 8 plugins (eliminates 56x WAV rescans, 8x ICIALLUIS, and full-screen repaints!) */
static void pmgr_sync_one_plugin(uint32_t pid, volatile CcState *st) {
    if (pid >= S5_PLUGIN_COUNT) return;
    int want = (st->plugin_enable_mask & (1u << pid)) ? 1 : 0;
    volatile S5PluginLiveInfo *info = &pmgr_status_table()->slots[pid];
    if (!want) {
        if (info->loaded)
            pmgr_unload_one(pid, st);
        else {
            info->enabled = 0u;
            info->state_code = S5_PSTAT_NOT_LOADED;
            info->reason_code = 0u;
            g_plugin_load_attempted_mask &= (uint8_t)~(1u << pid);
        }
    } else {
        info->enabled = 1u;
        if (!info->loaded && !(g_plugin_load_attempted_mask & (1u << pid))) {
            (void)pmgr_load_one(pid, st);
        }
        if (info->loaded && g_plugin_entries[pid]) {
            g_plugin_entries[pid](&g_core_api, S5_PCMD_APPLY, (void *)(uintptr_t)st);
        }
    }
    pmgr_refresh_counts(st);
}

static uint8_t pmgr_sync_all_plugins(volatile CcState *st) {
    for (uint32_t pid = 0u; pid < S5_PLUGIN_COUNT; ++pid) {
        pmgr_sync_one_plugin(pid, st);
    }
    return st->active_plugins_cnt;
}

static void pmgr_tick_all(volatile CcState *st) {
    for (uint32_t pid = 0u; pid < S5_PLUGIN_COUNT; ++pid) {
        if (g_plugin_entries[pid] && pmgr_status_table()->slots[pid].loaded) {
            g_plugin_entries[pid](&g_core_api, S5_PCMD_TICK, (void *)(uintptr_t)st);
        }
    }
}

static int pmgr_call_custom(uint32_t pid, void *arg) {
    if (pid >= S5_PLUGIN_COUNT) return 0;
    if (g_plugin_entries[pid] && pmgr_status_table()->slots[pid].loaded) {
        return g_plugin_entries[pid](&g_core_api, S5_PCMD_CUSTOM, arg);
    }
    return 0;
}

static void pmgr_unload_all(volatile CcState *st) {
    for (uint32_t pid = 0u; pid < S5_PLUGIN_COUNT; ++pid) {
        pmgr_unload_one(pid, st);
    }
    g_plugin_load_attempted_mask = 0u;
    mod_hook_rollback_all();
    st->active_plugins_cnt = 0u;
    st->active_hooks_cnt = (uint16_t)mod_hook_active_count();
}

#endif /* MOD_PLUGIN_MGR_C */
