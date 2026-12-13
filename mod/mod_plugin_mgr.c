// RULES-ACTIVE-GLOBAL
#ifndef MOD_PLUGIN_MGR_C
#define MOD_PLUGIN_MGR_C

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "mod_mem.h"
#include "mod_hook.h"
#include "mod_heap.h"
#include "s5_shared_state.h"

/* Multi-file .S5P Plugin Loader & Lifecycle Manager inside Core S5_MOD.BIN.
 * Loads up to 8 independent SD plugins from A:\S5_MODS\*.S5P (fallback B:\S5_MODS\*.S5P)
 * into dedicated non-overlapping RWX slots in [0x07150000, 0x071F8000).
 * Users can upgrade any single feature by replacing only its .S5P file on the SD card. */

#define PMGR_FN_FS_PARSE  0x06426DA7u
#define PMGR_FN_FS_OPEN   0x067DC0D5u
#define PMGR_FN_FS_READ   0x06432F01u
#define PMGR_FN_FS_WRITE  0x067302D5u
#define PMGR_FN_FS_CLOSE  0x067DA161u
#define PMGR_FS_MODE_READ   0x0001u
#define PMGR_FS_MODE_WR     0x0002u
#define PMGR_FS_MODE_CREAT  0x0402u /* Verified 0x063E3C9E: O_WRONLY | O_CREAT (returns 0xA406 if exists) */
#define PMGR_FS_MODE_TRUNC  0x0802u /* Verified 0x063E3CC8: O_WRONLY | O_TRUNC (overwrites existing file) */

typedef uint32_t (*pmgr_fs_parse_fn)(const char *path, uint32_t *drv, const char **rel, uint16_t *flag);
typedef uint32_t (*pmgr_fs_open_fn)(uint32_t drv, uint32_t *fd, const char *rel, uint32_t mode);
typedef uint32_t (*pmgr_fs_read_fn)(uint32_t fd, void *buf, uint32_t flags, uint32_t len, uint32_t z, uint32_t *stat);
typedef uint32_t (*pmgr_fs_write_fn)(uint32_t fd, const void *buf, uint32_t flags, uint32_t len, uint32_t z, uint32_t *stat);
typedef uint32_t (*pmgr_fs_close_fn)(uint32_t fd, uint32_t flags);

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

static uint32_t pmgr_crc32(const uint8_t *buf, uint32_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < len; ++i) {
        crc ^= buf[i];
        for (uint32_t b = 0u; b < 8u; ++b)
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
    }
    return ~crc;
}

static volatile S5PluginStatusTable *pmgr_status_table(void) {
    return (volatile S5PluginStatusTable *)(uintptr_t)S5_PLUGIN_STATUS_TABLE_ADDR;
}

static uint32_t pmgr_fs_read_dma(uint32_t fd, uint8_t *io, uint32_t len) {
    pmgr_fs_read_fn p_read = (pmgr_fs_read_fn)(uintptr_t)PMGR_FN_FS_READ;
    mod_dcache_clean_inv((uint32_t)(uintptr_t)io, len);
    uint32_t stat[2] = { 0u, 0u };
    if (p_read(fd, io, 0u, len, 0u, stat) != 0u)
        return 0u;
    mod_dcache_clean_inv((uint32_t)(uintptr_t)io, len);
    return stat[1];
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
    while (total < max_len) {
        uint32_t want = max_len - total;
        if (want > sizeof(g_pmgr_io_buf)) want = sizeof(g_pmgr_io_buf);
        uint32_t got = pmgr_fs_read_dma(fd, g_pmgr_io_buf, want);
        if (got == 0u) break;
        for (uint32_t i = 0u; i < got; ++i)
            dst[total + i] = g_pmgr_io_buf[i];
        total += got;
        if (got < want) break;
    }
    p_close(fd, 0u);
    if (out_len) *out_len = total;
    return total > 0u ? 1 : 0;
}

static int pmgr_api_fs_write_file(const char *path, const uint8_t *src, uint32_t len) {
    if (!path || !src || len == 0u) return 0;
    pmgr_fs_parse_fn p_parse = (pmgr_fs_parse_fn)(uintptr_t)PMGR_FN_FS_PARSE;
    pmgr_fs_open_fn  p_open  = (pmgr_fs_open_fn)(uintptr_t)PMGR_FN_FS_OPEN;
    pmgr_fs_write_fn p_write = (pmgr_fs_write_fn)(uintptr_t)PMGR_FN_FS_WRITE;
    pmgr_fs_close_fn p_close = (pmgr_fs_close_fn)(uintptr_t)PMGR_FN_FS_CLOSE;

    uint32_t drv = 0u, fd = 0u;
    const char *rel = 0;
    uint16_t flag = 0u;
    if (p_parse(path, &drv, &rel, &flag) != 0u) return 0;
    /* Exact Panasonic stock fopen("wb") sequence (0x063E3CA8..0x063E3CD8):
     * 1) O_WRONLY|O_CREAT (0x0402) creates new file (returns 0xA406 if file already exists)
     * 2) O_WRONLY|O_TRUNC (0x0802) opens & truncates existing file
     * 3) Fallback 0x0002 for mock/legacy harnesses */
    if (p_open(drv, &fd, rel, PMGR_FS_MODE_CREAT) != 0u &&
        p_open(drv, &fd, rel, PMGR_FS_MODE_TRUNC) != 0u &&
        p_open(drv, &fd, rel, PMGR_FS_MODE_WR) != 0u) {
        return 0;
    }

    uint32_t off = 0u;
    int ok = 1;
    while (off < len) {
        uint32_t chunk = len - off;
        if (chunk > sizeof(g_pmgr_io_buf)) chunk = sizeof(g_pmgr_io_buf);
        for (uint32_t i = 0u; i < chunk; ++i)
            g_pmgr_io_buf[i] = src[off + i];
        mod_dcache_clean_inv((uint32_t)(uintptr_t)g_pmgr_io_buf, chunk);
        uint32_t stat[2] = { 0u, 0u };
        if (p_write(fd, g_pmgr_io_buf, 0u, chunk, 0u, stat) != 0u || stat[1] != chunk) {
            ok = 0;
            break;
        }
        off += chunk;
    }
    p_close(fd, 0u);
    return ok;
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

/* Non-inline ABI wrapper exports for S5CoreApi */
static int      pmgr_wrap_redline(uint32_t va, uint32_t bytes) { return mod_addr_is_redline(va, bytes); }
static int      pmgr_wrap_patch_bytes(uint8_t m, uint32_t va, const uint8_t *b, uint8_t l) { return mod_hook_patch_bytes(m, va, b, l); }
static int      pmgr_wrap_patch_u16(uint8_t m, uint32_t va, uint16_t v) { return mod_hook_patch_u16(m, va, v); }
static int      pmgr_wrap_patch_u32(uint8_t m, uint32_t va, uint32_t v) { return mod_hook_patch_u32(m, va, v); }
static int      pmgr_wrap_patch_bl(uint8_t m, uint32_t s, uint32_t d) { return mod_hook_patch_bl(m, s, d); }
static int      pmgr_wrap_patch_bw(uint8_t m, uint32_t s, uint32_t d) { return mod_hook_patch_bw(m, s, d); }
static uint32_t pmgr_wrap_rollback(uint8_t m) { return mod_hook_rollback_module(m); }
static int      pmgr_wrap_cas_eep(uint32_t va, uint32_t c, uint32_t s) { return mod_cas_volatile_eeprom_u32(va, c, s); }
static void     pmgr_wrap_dcache(uint32_t a, uint32_t b) { mod_dcache_clean_inv(a, b); }
static void     pmgr_wrap_icache(uint32_t a, uint32_t b) { mod_sync_icache(a, b); }
static void    *pmgr_wrap_heap_alloc(uint32_t b, uint32_t al) { return mod_heap_alloc(b, al); }
static void     pmgr_wrap_heap_reset(void) { mod_heap_reset_scratch(); }

static void pmgr_init_api(volatile S5ModTable *tbl, volatile CcState *st) {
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

static void pmgr_build_path(char out[36], char drive_ch, const char *fname) {
    out[0] = drive_ch;
    out[1] = ':';
    out[2] = '\\';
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

    pmgr_fs_parse_fn p_parse = (pmgr_fs_parse_fn)(uintptr_t)PMGR_FN_FS_PARSE;
    pmgr_fs_open_fn  p_open  = (pmgr_fs_open_fn)(uintptr_t)PMGR_FN_FS_OPEN;
    pmgr_fs_close_fn p_close = (pmgr_fs_close_fn)(uintptr_t)PMGR_FN_FS_CLOSE;

    const char drives[2] = { 'A', 'B' };
    uint8_t fail_reason = 5u; /* missing_file */
    for (uint32_t d = 0u; d < 2u; ++d) {
        char path[36];
        pmgr_build_path(path, drives[d], spec->filename);
        uint32_t drv = 0u, fd = 0u;
        const char *rel = 0;
        uint16_t flag = 0u;
        if (p_parse(path, &drv, &rel, &flag) != 0u) continue;
        if (p_open(drv, &fd, rel, PMGR_FS_MODE_READ) != 0u) continue;

        uint32_t got = pmgr_fs_read_dma(fd, g_pmgr_io_buf, sizeof(S5PluginHeader));
        if (got != sizeof(S5PluginHeader)) {
            p_close(fd, 0u);
            fail_reason = 4u;
            continue;
        }
        S5PluginHeader hdr;
        uint8_t *hp = (uint8_t *)&hdr;
        for (uint32_t i = 0u; i < sizeof(S5PluginHeader); ++i) hp[i] = g_pmgr_io_buf[i];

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

        uint8_t *dst = (uint8_t *)(uintptr_t)spec->slot_addr;
        uint32_t rem = hdr.payload_size, off = 0u;
        while (rem > 0u) {
            uint32_t chunk = (rem > sizeof(g_pmgr_io_buf)) ? sizeof(g_pmgr_io_buf) : rem;
            uint32_t n = pmgr_fs_read_dma(fd, g_pmgr_io_buf, chunk);
            if (n == 0u) break;
            for (uint32_t i = 0u; i < n; ++i) dst[off + i] = g_pmgr_io_buf[i];
            off += n;
            rem -= n;
        }
        p_close(fd, 0u);

        if (off != hdr.payload_size || pmgr_crc32(dst, hdr.payload_size) != hdr.crc32) {
            fail_reason = 4u;
            continue;
        }

        for (uint32_t i = 0u; i < hdr.bss_size; ++i) dst[hdr.payload_size + i] = 0u;
        mod_sync_icache(spec->slot_addr, hdr.payload_size + hdr.bss_size);

        g_plugin_entries[pid] = (s5_plugin_entry_fn)(uintptr_t)hdr.entry_addr;
        info->loaded        = 1u;
        info->enabled       = 1u;
        info->version_u32   = hdr.version_u32;
        info->payload_bytes = hdr.payload_size + hdr.bss_size;
        info->state_code    = S5_PSTAT_IDLE_OFF;
        info->reason_code   = 0u;
        g_plugin_entries[pid](&g_core_api, S5_PCMD_INIT, (void *)(uintptr_t)st);
        return 1;
    }

    info->loaded = 0u;
    info->state_code = (fail_reason == 4u) ? S5_PSTAT_LOAD_ERROR : S5_PSTAT_NOT_LOADED;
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
    info->loaded = 0u;
    info->enabled = 0u;
    info->state_code = S5_PSTAT_NOT_LOADED;
    info->reason_code = 0u;
    info->hit_count = 0u;
}

static uint8_t pmgr_sync_all_plugins(volatile CcState *st) {
    uint8_t loaded_cnt = 0u;
    for (uint32_t pid = 0u; pid < S5_PLUGIN_COUNT; ++pid) {
        int want = (st->plugin_enable_mask & (1u << pid)) ? 1 : 0;
        volatile S5PluginLiveInfo *info = &pmgr_status_table()->slots[pid];
        if (!want) {
            if (info->loaded)
                pmgr_unload_one(pid, st);
            else {
                info->enabled = 0u;
                info->state_code = S5_PSTAT_NOT_LOADED;
                info->reason_code = 0u;
            }
            continue;
        }
        info->enabled = 1u;
        if (!info->loaded) {
            (void)pmgr_load_one(pid, st);
        }
        if (info->loaded && g_plugin_entries[pid]) {
            g_plugin_entries[pid](&g_core_api, S5_PCMD_APPLY, (void *)(uintptr_t)st);
            loaded_cnt++;
        }
    }
    st->active_plugins_cnt = loaded_cnt;
    st->active_hooks_cnt = (uint16_t)mod_hook_active_count();
    return loaded_cnt;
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
        if (g_plugin_entries[pid] && pmgr_status_table()->slots[pid].loaded) {
            g_plugin_entries[pid](&g_core_api, S5_PCMD_UNLOAD, (void *)(uintptr_t)st);
        }
    }
    mod_hook_rollback_all();
    st->active_hooks_cnt = (uint16_t)mod_hook_active_count();
}

#endif /* MOD_PLUGIN_MGR_C */
