// RULES-ACTIVE-GLOBAL
#ifndef MOD_S5P3_C
#define MOD_S5P3_C

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "mod_mem.h"
#include "mod_hook.h"
#include "mod_heap.h"
#include "mod_diag.h"
#include "mod_plugin_mgr.c"
#include "s5_p3_abi.h"

/* ============================================================================
 * Luminol "S5P3" Relocatable Plugin Runtime & Named Service Registry (v1.2.0)
 *
 * Memory footprint:
 *   - Arena 0: 0x07205000..0x0724CFFF (288 KiB)
 *   - Arena 2: 0x070DD000..0x070F7FFF (108 KiB) -> 396 KiB total, 128B aligned
 *   - Trampoline pool: 0x07204000..0x07204FFF (128 x 32B)
 *   - Ledger: 0x071FC000..0x071FCFFF (4 KiB)
 *   - Core .bss usage kept tiny (~4 KiB) by lazy heap backing for KV values!
 * ============================================================================ */

#define S5P3_ARENA_BLKS     40u
#define S5P3_SVC_MAX        20u
#define S5P3_TIMERS_MAX     16u
#define S5P3_JOBS_MAX       24u
#define S5P3_KEY_HOOKS_MAX  16u
#define S5P3_KEY_ACTS_MAX   12u
#define S5P3_CHOOK_MAX      32u
#define S5P3_KV_MODS_MAX    16u
#define S5P3_KV_ENTS_MAX    96u
#define S5P3_KV_POOL_CAP    8192u
#define S5P3_KV_MAGIC       0x564B3553u /* "S5KV" */

#define S5P3_SYSTIM_VA      0x08AB6394u
#define S5P3_FN_DLY_TSK     0x066C23E9u
#define S5P3_FN_HW_SHA256   0x068C3385u
#define S5P3_FN_FS_EXISTS   0x065C6C69u
#define S5P3_FN_DIR_EXISTS  0x065C6D47u
#define S5P3_FN_FS_SIZE64   0x065D3D8Fu
#define S5P3_SCR_ID_VA      0x08A9288Cu
#define S5P3_DISP_MODE_VA   0x08AA0CA7u

typedef struct {
    uint32_t base, size;
    int16_t  slot; /* -1 = free */
    uint8_t  arena_id, used;
} S5P3ArenaBlk;

typedef struct {
    uint32_t    fourcc, ver;
    const void *vtable;
    int16_t     owner; /* -1 = core */
    uint8_t     used, pad;
} S5P3SvcEntry;

typedef struct {
    uint32_t      interval_ms, last_ms;
    s5p3_timer_cb cb;
    void         *ctx;
    int16_t       owner;
    uint8_t       used, enabled;
} S5P3Timer;

typedef struct {
    uint32_t    due_ms;
    s5p3_job_cb cb;
    void       *ctx;
    int16_t     owner;
    uint8_t     used, prio;
} S5P3Job;

typedef struct {
    S5P3KeyHookSpec spec;
    int16_t         owner;
    uint8_t         used, active;
} S5P3KeyHook;

typedef struct {
    S5P3KeyActionSpec spec;
    uint32_t          cur_key, cur_hold;
    int16_t           owner;
    uint8_t           used, pad;
} S5P3KeyAct;

typedef struct {
    uint32_t site_va;
    uint32_t orig_word;
    void   **next_slot;
    void    *repl;
    int16_t  owner;
    int8_t   prev_idx;
    int8_t   next_idx;
    uint8_t  used, kind; /* 1=bl, 2=inline */
    uint8_t  tramp_idx;
} S5P3Chook;

typedef struct {
    char     title[24];
    uint32_t fourcc;
    int16_t  owner;
    uint8_t  used, is_l1;
    int16_t  parent;
} S5P3UiPage;

typedef struct {
    S5P3UiItemSpec spec;
    char           label[28];
    int16_t        page;
    int16_t        owner;
    uint8_t        used, pad;
} S5P3UiItem;

typedef struct {
    char     name[16];
    uint8_t  enabled;
    uint8_t  loaded;
    uint8_t  status;
    int8_t   slot;
} S5P3CatalogEntry;

typedef struct {
    uint32_t hash;
    char     name[16];
    uint8_t  used, pad[3];
} S5P3KvMod;

typedef struct {
    uint8_t  used, type, mod_idx, pad;
    char     key[20];
    uint16_t off, len;
} S5P3KvEnt;

typedef struct {
    S5P3Desc *desc;
    S5P3Ctx   ctx;
    uint32_t  load_base, image_bytes, crc32;
    uint8_t   arena_id, active, status, pad;
    char      filename[16];
} S5P3LoadedSlot;

/* Host UI bridge callbacks wired by control_center.c */
typedef struct {
    void (*toast)(const char *msg, uint16_t ms);
    void (*invalidate)(void);
    int  (*is_open)(void);
    void (*open_p3)(void);
    void (*close_p3)(int save);
} S5P3UiHost;

static S5P3ArenaBlk     g_p3_blks[S5P3_ARENA_BLKS];
static S5P3SvcEntry     g_p3_svcs[S5P3_SVC_MAX];
static S5P3LoadedSlot   g_p3_slots[S5P3_MAX_COUNT];
static S5P3CatalogEntry g_p3_cat[S5P3_CATALOG_MAX];
static uint32_t         g_p3_cat_cnt = 0u;
static uint8_t          g_p3_drive_idx = 0u;
static uint8_t          g_p3_inited = 0u;
static int32_t          g_p3_cur_owner = -1;

static S5P3Timer        g_p3_timers[S5P3_TIMERS_MAX];
static S5P3Job          g_p3_jobs[S5P3_JOBS_MAX];
static S5P3SchedStats   g_p3_sched_stats;
static S5P3KeyHook      g_p3_khooks[S5P3_KEY_HOOKS_MAX];
static S5P3KeyAct       g_p3_kacts[S5P3_KEY_ACTS_MAX];
static S5P3Chook        g_p3_chooks[S5P3_CHOOK_MAX];
static uint32_t         g_p3_tramp_mask[4]; /* 128-bit free/used bitmap for 0x07204000 pool */

static S5P3UiPage       g_p3_pages[S5P3_UI_MAX_PAGES];
static S5P3UiItem       g_p3_items[S5P3_UI_MAX_ITEMS];
static S5P3UiHost       g_p3_ui_host;
static uint32_t         g_p3_ui_page_cnt = 0u;
static uint32_t         g_p3_ui_item_cnt = 0u;

static S5P3KvMod        g_p3_kv_mods[S5P3_KV_MODS_MAX];
static S5P3KvEnt        g_p3_kv_ents[S5P3_KV_ENTS_MAX];
static uint8_t         *g_p3_kv_pool = 0; /* Lazily allocated via mod_heap (saves 8 KiB Core BSS!) */
static uint32_t         g_p3_kv_pool_used = 0u;
static uint32_t         g_p3_kv_gen = 0u;
static uint8_t          g_p3_kv_dirty = 0u;
static uint8_t          g_p3_kv_slot = 0u;
static int32_t          g_p3_cur_kv_mod = 0;

/* Tiny string helpers (zero libc) */
static uint32_t p3_strlen(const char *s) { uint32_t n = 0u; if (s) while (s[n]) n++; return n; }
static void p3_strcpy(char *d, const char *s, uint32_t cap) {
    if (!d || !cap) return;
    uint32_t i = 0u;
    if (s) while (s[i] && i + 1u < cap) { d[i] = s[i]; i++; }
    d[i] = '\0';
}
static int p3_tolower(int c) { return (c >= 'A' && c <= 'Z') ? (c + 32) : c; }
static int p3_streq_ci(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (p3_tolower(*a) != p3_tolower(*b)) return 0;
        a++; b++;
    }
    return (*a == *b) ? 1 : 0;
}
static int p3_streq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) { if (*a != *b) return 0; a++; b++; }
    return (*a == *b) ? 1 : 0;
}

static int p3_is_fat_ch(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '_' || c == '-';
}

static int p3_valid_s5p_83(const char *fn) {
    if (!fn) return 0;
    uint32_t stem = 0u;
    while (fn[stem] && fn[stem] != '.') {
        if (!p3_is_fat_ch(fn[stem]) || stem >= 8u) return 0;
        stem++;
    }
    if (stem == 0u || fn[stem] != '.') return 0;
    return p3_streq_ci(fn + stem, ".s5p");
}

static int p3_validate_83_path(const char *path) {
    if (!path || !((path[0] == 'A' || path[0] == 'B') && path[1] == ':' && path[2] == '\\'))
        return -1;
    const char *p = path + 3;
    if (!*p) return -1;
    while (*p) {
        uint32_t seg = 0u, ext = 0u;
        while (*p && *p != '.' && *p != '\\') {
            if (!p3_is_fat_ch(*p) || ++seg > 8u) return -1;
            p++;
        }
        if (seg == 0u) return -1;
        if (*p == '.') {
            p++;
            while (*p && *p != '\\') {
                if (!p3_is_fat_ch(*p) || ++ext > 3u) return -1;
                p++;
            }
            if (ext == 0u) return -1;
        }
        if (*p == '\\') { p++; if (!*p) return -1; }
    }
    return 0;
}

static uint32_t p3_tick_ms(void) {
    return *(const volatile uint32_t *)(uintptr_t)S5P3_SYSTIM_VA;
}

static void p3_yield_ms(uint32_t ms) {
    if (ms == 0u) { __asm__ volatile("yield" ::: "memory"); return; }
    ((int32_t (*)(uint32_t))(uintptr_t)S5P3_FN_DLY_TSK)(ms);
}

static void p3_ledger_sync(void) {
    volatile S5P3Ledger *ld = (volatile S5P3Ledger *)(uintptr_t)S5_P3_LEDGER_BASE;
    ld->magic = S5P3_LEDGER_MAGIC;
    uint32_t loaded = 0u, a0 = 0u, a2 = 0u;
    for (uint32_t i = 0u; i < S5P3_ARENA_BLKS; ++i) {
        if (g_p3_blks[i].used && g_p3_blks[i].size) {
            if (g_p3_blks[i].arena_id == 0u) a0 += g_p3_blks[i].size;
            else a2 += g_p3_blks[i].size;
        }
    }
    for (uint32_t i = 0u; i < S5P3_MAX_COUNT; ++i) {
        volatile S5P3SlotLedger *sl = &ld->slots[i];
        sl->load_base = g_p3_slots[i].load_base;
        sl->image_bytes = g_p3_slots[i].image_bytes;
        sl->crc32 = g_p3_slots[i].crc32;
        sl->status = g_p3_slots[i].status;
        sl->enabled = g_p3_slots[i].active;
        sl->arena_id = g_p3_slots[i].arena_id;
        p3_strcpy((char *)sl->filename, g_p3_slots[i].filename, 16u);
        p3_strcpy((char *)sl->mod_name, g_p3_slots[i].desc ? g_p3_slots[i].desc->name : "", 24u);
        if (g_p3_slots[i].active) loaded++;
    }
    ld->loaded_count = loaded;
    ld->catalog_count = g_p3_cat_cnt;
    ld->arena0_used = a0;
    ld->arena2_used = a2;
    ld->drive_idx = g_p3_drive_idx;
    volatile S5V12ExtState *ext = s5_ext_state();
    ext->s5p3_loaded_cnt = loaded;
    ext->s5p3_arena_used = a0 + a2;
}

/* ---- Arena Best-Fit Allocator (Arena 0: 320 KiB + Arena 2: 108 KiB) ---- */
static void p3_arena_init(void) {
    for (uint32_t i = 0u; i < S5P3_ARENA_BLKS; ++i) {
        g_p3_blks[i].base = 0u; g_p3_blks[i].size = 0u; g_p3_blks[i].used = 0u; g_p3_blks[i].slot = -1;
    }
    g_p3_blks[0].base = S5_P3_ARENA0_BASE; g_p3_blks[0].size = S5_P3_ARENA0_SIZE; g_p3_blks[0].arena_id = 0u;
    g_p3_blks[1].base = S5_P3_ARENA2_BASE; g_p3_blks[1].size = S5_P3_ARENA2_SIZE; g_p3_blks[1].arena_id = 2u;
}

static void p3_arena_coalesce(void) {
    int merged;
    do {
        merged = 0;
        for (uint32_t i = 0u; i < S5P3_ARENA_BLKS; ++i) {
            if (g_p3_blks[i].used || !g_p3_blks[i].size) continue;
            for (uint32_t j = 0u; j < S5P3_ARENA_BLKS; ++j) {
                if (i == j || g_p3_blks[j].used || !g_p3_blks[j].size) continue;
                if (g_p3_blks[i].arena_id == g_p3_blks[j].arena_id &&
                    g_p3_blks[i].base + g_p3_blks[i].size == g_p3_blks[j].base) {
                    g_p3_blks[i].size += g_p3_blks[j].size;
                    g_p3_blks[j].size = 0u; g_p3_blks[j].base = 0u;
                    merged = 1;
                }
            }
        }
    } while (merged);
}

static uint32_t p3_arena_alloc(uint32_t bytes, int16_t slot, uint8_t *out_arena) {
    if (bytes == 0u || bytes > 0x00100000u) return 0u;
    uint32_t need = (bytes + 127u) & ~127u;
    int best = -1;
    uint32_t best_sz = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < S5P3_ARENA_BLKS; ++i) {
        if (!g_p3_blks[i].used && g_p3_blks[i].size >= need && g_p3_blks[i].size < best_sz) {
            best = (int)i; best_sz = g_p3_blks[i].size;
        }
    }
    if (best < 0) return 0u;
    uint32_t base = g_p3_blks[best].base;
    uint32_t rem  = g_p3_blks[best].size - need;
    uint8_t aid   = g_p3_blks[best].arena_id;
    int rem_idx = -1;
    if (rem > 0u) {
        for (uint32_t k = 0u; k < S5P3_ARENA_BLKS; ++k) {
            if (g_p3_blks[k].size == 0u) { rem_idx = (int)k; break; }
        }
        if (rem_idx < 0) return 0u; /* Refuse split if slot table is full (no silent leak) */
    }
    g_p3_blks[best].size = need;
    g_p3_blks[best].used = 1u;
    g_p3_blks[best].slot = slot;
    if (rem_idx >= 0) {
        g_p3_blks[rem_idx].base = base + need;
        g_p3_blks[rem_idx].size = rem;
        g_p3_blks[rem_idx].arena_id = aid;
        g_p3_blks[rem_idx].used = 0u;
        g_p3_blks[rem_idx].slot = -1;
    }
    if (out_arena) *out_arena = aid;
    return base;
}

static void p3_arena_free_slot(int16_t slot) {
    for (uint32_t i = 0u; i < S5P3_ARENA_BLKS; ++i) {
        if (g_p3_blks[i].used && g_p3_blks[i].slot == slot) {
            g_p3_blks[i].used = 0u;
            g_p3_blks[i].slot = -1;
        }
    }
    p3_arena_coalesce();
}

/* ---- Real V2.90 firmware SHA-256 (0x068C3384, outside redlines) ---- */
static void p3_sha256_fw(const void *data, uint32_t len, uint8_t *out32) {
    if (!out32) return;
    typedef void (*fw_sha256_fn)(const void *, uint32_t, uint8_t *);
    ((fw_sha256_fn)(uintptr_t)S5P3_FN_HW_SHA256)(data, len, out32);
}

/* ---- SYS3 Service ---- */
static void p3_sys_dcache_clean(uint32_t a, uint32_t b) { mod_dcache_clean(a, b); }
static void p3_sys_dcache_ci(uint32_t a, uint32_t b) { mod_dcache_clean_inv(a, b); }
static void p3_sys_icache(uint32_t a, uint32_t b) { mod_sync_icache(a, b); }
static void p3_sys_log_str(const char *m) { s5_diag_log(m); }
static void p3_sys_trace(char c) { s5_diag_trace(c); }
static int  p3_sys_log_en(void) { return s5_diag_is_enabled(); }
static int  p3_sys_log_flush(void) {
    volatile S5DiagRing *r = s5_diag_ring();
    if (r->magic != S5_DIAG_MAGIC || !r->dirty) return 0;
    const char *path = (g_p3_drive_idx == 1u) ? "B:\\S5_DK.LOG" : "A:\\S5_DK.LOG";
    uint32_t len = (r->total_bytes < S5_DIAG_RING_SIZE) ? r->total_bytes : S5_DIAG_RING_SIZE;
    if (len == 0u) return 0;
    uint8_t *tmp = (uint8_t *)mod_heap_alloc_for_owner(len, 64u, -1);
    if (!tmp) return -1;
    uint32_t start = (r->total_bytes < S5_DIAG_RING_SIZE) ? 0u : r->write_pos;
    for (uint32_t i = 0u; i < len; ++i) tmp[i] = (uint8_t)r->buf[(start + i) % S5_DIAG_RING_SIZE];
    int ok = pmgr_api_fs_write_file(path, tmp, len);
    mod_heap_free(tmp);
    if (ok) { r->dirty = 0u; r->flush_count++; }
    return ok ? 0 : -1;
}
static void p3_sys_reboot(void) { /* Safe no-op in core until real-camera opt-in reboot VA */ }

static const S5P3SysSvc k_p3_sys_svc = {
    2u, sizeof(S5P3SysSvc),
    p3_sys_dcache_clean, p3_sys_dcache_ci, p3_sys_icache,
    p3_yield_ms, p3_tick_ms, p3_sys_log_str, p3_sys_trace,
    p3_sha256_fw, p3_sys_reboot, p3_sys_log_en, p3_sys_log_flush
};

/* ---- SCH3 Cooperative Scheduler ---- */
static S5P3Handle p3_sched_add_timer(uint32_t interval_ms, s5p3_timer_cb cb, void *ctx) {
    if (!cb || interval_ms == 0u) return S5P3_INVALID_HANDLE;
    for (uint32_t i = 0u; i < S5P3_TIMERS_MAX; ++i) {
        if (!g_p3_timers[i].used) {
            g_p3_timers[i].interval_ms = interval_ms;
            g_p3_timers[i].last_ms = p3_tick_ms();
            g_p3_timers[i].cb = cb;
            g_p3_timers[i].ctx = ctx;
            g_p3_timers[i].owner = (int16_t)g_p3_cur_owner;
            g_p3_timers[i].used = 1u;
            g_p3_timers[i].enabled = 1u;
            return (S5P3Handle)i;
        }
    }
    return S5P3_INVALID_HANDLE;
}
static int p3_sched_del_timer(S5P3Handle h) {
    if (h < 0 || h >= (int32_t)S5P3_TIMERS_MAX) return -1;
    g_p3_timers[h].used = 0u; g_p3_timers[h].enabled = 0u;
    return 0;
}
static int p3_sched_set_en(S5P3Handle h, int en) {
    if (h < 0 || h >= (int32_t)S5P3_TIMERS_MAX || !g_p3_timers[h].used) return -1;
    g_p3_timers[h].enabled = en ? 1u : 0u;
    return 0;
}
static int p3_sched_post(uint32_t delay_ms, uint8_t prio, s5p3_job_cb cb, void *ctx) {
    if (!cb) return -1;
    for (uint32_t i = 0u; i < S5P3_JOBS_MAX; ++i) {
        if (!g_p3_jobs[i].used) {
            g_p3_jobs[i].due_ms = p3_tick_ms() + delay_ms;
            g_p3_jobs[i].prio = prio;
            g_p3_jobs[i].cb = cb;
            g_p3_jobs[i].ctx = ctx;
            g_p3_jobs[i].owner = (int16_t)g_p3_cur_owner;
            g_p3_jobs[i].used = 1u;
            return 0;
        }
    }
    return -1;
}
static void p3_sched_get_stats(S5P3SchedStats *out) {
    if (!out) return;
    uint32_t at = 0u, pj = 0u;
    for (uint32_t i = 0u; i < S5P3_TIMERS_MAX; ++i) if (g_p3_timers[i].used && g_p3_timers[i].enabled) at++;
    for (uint32_t i = 0u; i < S5P3_JOBS_MAX; ++i) if (g_p3_jobs[i].used) pj++;
    g_p3_sched_stats.active_timers = at;
    g_p3_sched_stats.pending_jobs = pj;
    *out = g_p3_sched_stats;
}
static void p3_sched_tick(uint32_t now_ms) {
    uint32_t t0 = now_ms;
    g_p3_sched_stats.last_tick_ms = now_ms;
    /* Run up to 2 due jobs per tick in priority order (hard <=4ms budget) */
    for (uint32_t run = 0u; run < 2u; ++run) {
        int best = -1;
        uint8_t best_p = 255u;
        for (uint32_t i = 0u; i < S5P3_JOBS_MAX; ++i) {
            if (!g_p3_jobs[i].used) continue;
            if ((int32_t)(now_ms - g_p3_jobs[i].due_ms) >= 0 && g_p3_jobs[i].prio < best_p) {
                best = (int)i; best_p = g_p3_jobs[i].prio;
            }
        }
        if (best < 0) break;
        s5p3_job_cb cb = g_p3_jobs[best].cb;
        void *ctx = g_p3_jobs[best].ctx;
        int16_t owner = g_p3_jobs[best].owner;
        g_p3_jobs[best].used = 0u;
        int32_t prev_owner = g_p3_cur_owner;
        g_p3_cur_owner = owner;
        cb(ctx);
        g_p3_cur_owner = prev_owner;
        g_p3_sched_stats.jobs_run++;
        if ((p3_tick_ms() - t0) >= 4u) { g_p3_sched_stats.budget_yields++; return; }
    }
    for (uint32_t i = 0u; i < S5P3_TIMERS_MAX; ++i) {
        if (!g_p3_timers[i].used || !g_p3_timers[i].enabled) continue;
        if ((uint32_t)(now_ms - g_p3_timers[i].last_ms) >= g_p3_timers[i].interval_ms) {
            g_p3_timers[i].last_ms = now_ms;
            int32_t prev_owner = g_p3_cur_owner;
            g_p3_cur_owner = g_p3_timers[i].owner;
            g_p3_timers[i].cb(g_p3_timers[i].ctx, now_ms);
            g_p3_cur_owner = prev_owner;
            g_p3_sched_stats.timers_fired++;
            if ((p3_tick_ms() - t0) >= 4u) { g_p3_sched_stats.budget_yields++; return; }
        }
    }
}
static const S5P3SchedSvc k_p3_sched_svc = {
    1u, sizeof(S5P3SchedSvc),
    p3_sched_add_timer, p3_sched_del_timer, p3_sched_set_en, p3_sched_post, p3_sched_get_stats
};

/* ---- HOK3 Chained Dynamic Hook Service ---- */
static uint32_t p3_decode_bl_target(uint32_t pc, uint32_t word) {
    uint16_t hw1 = (uint16_t)(word & 0xFFFFu);
    uint16_t hw2 = (uint16_t)((word >> 16) & 0xFFFFu);
    if ((hw1 & 0xF800u) != 0xF000u || (hw2 & 0xD000u) != 0xD000u) return 0u;
    uint32_t s = (hw1 >> 10) & 1u;
    uint32_t imm10 = hw1 & 0x3FFu;
    uint32_t j1 = (hw2 >> 13) & 1u;
    uint32_t j2 = (hw2 >> 11) & 1u;
    uint32_t imm11 = hw2 & 0x7FFu;
    uint32_t i1 = (~(j1 ^ s)) & 1u;
    uint32_t i2 = (~(j2 ^ s)) & 1u;
    int32_t off = (int32_t)((s << 24) | (i1 << 23) | (i2 << 22) | (imm10 << 12) | (imm11 << 1));
    if (s) off |= (int32_t)0xFE000000u;
    return (uint32_t)((int32_t)(pc + 4u) + off) | 1u;
}

static void p3_write_insn4_atomic(uint32_t lo, uint32_t val) {
    if ((lo & 3u) != 0u) {
        uint32_t cpsr;
        __asm__ volatile("mrs %0, cpsr\n\tcpsid i" : "=r"(cpsr) :: "memory");
        mod_write_u32_dual(lo, val);
        __asm__ volatile("msr cpsr_c, %0" :: "r"(cpsr) : "memory");
    } else {
        mod_write_u32_dual(lo, val);
    }
}

static int p3_is_pcrel_16(uint16_t hw) {
    if ((hw & 0xF800u) == 0xE000u || (hw & 0xF000u) == 0xD000u) return 1; /* B.N / B<cond>.N */
    if ((hw & 0xF800u) == 0x4800u || (hw & 0xF800u) == 0xA000u) return 1; /* LDR lit / ADR */
    if ((hw & 0xF500u) == 0xB100u || (hw & 0xFF00u) == 0x4700u) return 1; /* CBZ/CBNZ / BX/BLX */
    if ((hw & 0xFF00u) == 0xBF00u && (hw & 0x000Fu) != 0u) return 1;       /* IT block */
    if ((hw & 0xFC00u) == 0x4400u && ((hw & 0x0078u) == 0x0078u || (hw & 0x0087u) == 0x0087u)) return 1; /* ADD/CMP/MOV PC */
    return 0;
}

static int p3_is_pcrel_head(uint32_t word) {
    uint16_t hw1 = (uint16_t)(word & 0xFFFFu);
    uint16_t hw2 = (uint16_t)((word >> 16) & 0xFFFFu);
    /* 32-bit Thumb-2 instruction starting at hw1 */
    if ((hw1 & 0xF800u) >= 0xE800u) {
        if ((hw1 & 0xF800u) == 0xF000u) return 1; /* B.W / BL / BLX / ADR.W */
        if ((hw1 & 0xFE00u) == 0xF800u && ((hw1 & 0x001Fu) == 0x001Fu)) return 1; /* LDR.W [PC] */
        if (hw1 == 0xE8DFu) return 1;             /* TBB / TBH [PC, Rm] */
        if (hw1 == 0xE9DFu || hw1 == 0xE95Fu) return 1; /* LDRD [PC, #+-imm] */
        return 0;
    }
    /* Two 16-bit instructions: reject PC-rel hw1, PC-rel hw2, OR 32-bit Thumb-2 split starting at hw2! */
    if (p3_is_pcrel_16(hw1)) return 1;
    if ((hw2 & 0xF800u) >= 0xE800u) return 1;
    if (p3_is_pcrel_16(hw2)) return 1;
    return 0;
}

static int p3_tramp_alloc(void) {
    for (uint32_t w = 0u; w < 4u; ++w) {
        if (g_p3_tramp_mask[w] == 0xFFFFFFFFu) continue;
        for (uint32_t b = 0u; b < 32u; ++b) {
            if (!((g_p3_tramp_mask[w] >> b) & 1u)) {
                g_p3_tramp_mask[w] |= (1u << b);
                return (int)(w * 32u + b);
            }
        }
    }
    return -1;
}

static void p3_tramp_free(uint8_t idx) {
    if (idx < 128u) g_p3_tramp_mask[idx >> 5] &= ~(1u << (idx & 31u));
}

static int p3_hook_find_tail(uint32_t lo, uint8_t kind, int *out_conflict) {
    *out_conflict = 0;
    int tail = -1;
    for (uint32_t i = 0u; i < S5P3_CHOOK_MAX; ++i) {
        if (!g_p3_chooks[i].used || g_p3_chooks[i].site_va != lo) continue;
        if (g_p3_chooks[i].kind != kind) { *out_conflict = 1; return -1; }
        if (g_p3_chooks[i].next_idx < 0) tail = (int)i;
    }
    return tail;
}

static int p3_hook_bl(uint32_t callsite, void *repl, S5P3Handle *out_id, void **next_slot) {
    if (!repl) return S5P3_HOOK_ERR_INVAL;
    if (mod_addr_is_redline(callsite, 4u)) return S5P3_HOOK_ERR_PROT;
    uint32_t lo = callsite & 0x7FFFFFFEu;
    if (!mod_thumb_branch_in_range(lo, (uint32_t)(uintptr_t)repl)) return S5P3_HOOK_ERR_RANGE;
    mod_hook_lock();
    if (mod_hook_find_slot(lo, 4u) != -1) { mod_hook_unlock(); return S5P3_HOOK_ERR_CONF; }
    int conflict = 0;
    int prev = p3_hook_find_tail(lo, 1u, &conflict);
    if (conflict) { mod_hook_unlock(); return S5P3_HOOK_ERR_INVAL; }
    if (prev >= 0 && !g_p3_chooks[prev].next_slot) { mod_hook_unlock(); return S5P3_HOOK_ERR_FULL; }
    uint32_t orig_w = mod_read_u32(lo);
    uint32_t target = (prev >= 0) ? p3_decode_bl_target(lo, g_p3_chooks[prev].orig_word)
                                  : p3_decode_bl_target(lo, orig_w);
    if (!target) { mod_hook_unlock(); return S5P3_HOOK_ERR_NOT_BL; }
    int id = -1;
    for (uint32_t i = 0u; i < S5P3_CHOOK_MAX; ++i) {
        if (!g_p3_chooks[i].used) { id = (int)i; break; }
    }
    if (id < 0) { mod_hook_unlock(); return S5P3_HOOK_ERR_FULL; }
    if (next_slot) *next_slot = (void *)(uintptr_t)target;
    g_p3_chooks[id].site_va = lo;
    g_p3_chooks[id].orig_word = (prev >= 0) ? g_p3_chooks[prev].orig_word : orig_w;
    g_p3_chooks[id].next_slot = next_slot;
    g_p3_chooks[id].repl = repl;
    g_p3_chooks[id].owner = (int16_t)g_p3_cur_owner;
    g_p3_chooks[id].prev_idx = (int8_t)prev;
    g_p3_chooks[id].next_idx = -1;
    g_p3_chooks[id].kind = 1u;
    g_p3_chooks[id].used = 1u;
    if (prev >= 0) {
        g_p3_chooks[prev].next_idx = (int8_t)id;
        *g_p3_chooks[prev].next_slot = (void *)((uintptr_t)repl | 1u);
    } else {
        uint32_t bl = mod_thumb_branch_u32(lo, (uint32_t)(uintptr_t)repl, 1);
        p3_write_insn4_atomic(lo, bl);
    }
    mod_hook_unlock();
    if (out_id) *out_id = (S5P3Handle)id;
    return S5P3_HOOK_OK;
}

static int p3_hook_inline(uint32_t func_addr, void *repl, S5P3Handle *out_id, void **next_slot) {
    if (!repl) return S5P3_HOOK_ERR_INVAL;
    uint32_t lo = func_addr & 0x7FFFFFFEu;
    if (mod_addr_is_redline(lo, 4u)) return S5P3_HOOK_ERR_PROT;
    if (!mod_thumb_branch_in_range(lo, (uint32_t)(uintptr_t)repl)) return S5P3_HOOK_ERR_RANGE;
    mod_hook_lock();
    if (mod_hook_find_slot(lo, 4u) != -1) { mod_hook_unlock(); return S5P3_HOOK_ERR_CONF; }
    int conflict = 0;
    int prev = p3_hook_find_tail(lo, 2u, &conflict);
    if (conflict) { mod_hook_unlock(); return S5P3_HOOK_ERR_INVAL; }
    if (prev >= 0 && !g_p3_chooks[prev].next_slot) { mod_hook_unlock(); return S5P3_HOOK_ERR_FULL; }
    uint32_t orig_w = (prev >= 0) ? g_p3_chooks[prev].orig_word : mod_read_u32(lo);
    if (prev < 0 && p3_is_pcrel_head(orig_w)) { mod_hook_unlock(); return S5P3_HOOK_ERR_NOT_BL; }
    int id = -1;
    for (uint32_t i = 0u; i < S5P3_CHOOK_MAX; ++i) {
        if (!g_p3_chooks[i].used) { id = (int)i; break; }
    }
    if (id < 0) { mod_hook_unlock(); return S5P3_HOOK_ERR_FULL; }
    int tidx_i = p3_tramp_alloc();
    if (tidx_i < 0) { mod_hook_unlock(); return S5P3_HOOK_ERR_FULL; }
    uint8_t tidx = (uint8_t)tidx_i;
    uint32_t tva = S5_P3_TRAMP_BASE + (uint32_t)tidx * 32u;
    volatile uint32_t *tp = (volatile uint32_t *)(uintptr_t)tva;
    tp[0] = orig_w;
    tp[1] = 0xF000F8DFu; /* ldr.w pc, [pc, #0] */
    tp[2] = (lo + 4u) | 1u;
    mod_sync_icache(tva, 16u);
    if (next_slot) *next_slot = (void *)(uintptr_t)(tva | 1u);
    g_p3_chooks[id].site_va = lo;
    g_p3_chooks[id].orig_word = orig_w;
    g_p3_chooks[id].next_slot = next_slot;
    g_p3_chooks[id].repl = repl;
    g_p3_chooks[id].owner = (int16_t)g_p3_cur_owner;
    g_p3_chooks[id].prev_idx = (int8_t)prev;
    g_p3_chooks[id].next_idx = -1;
    g_p3_chooks[id].kind = 2u;
    g_p3_chooks[id].tramp_idx = tidx;
    g_p3_chooks[id].used = 1u;
    if (prev >= 0) {
        g_p3_chooks[prev].next_idx = (int8_t)id;
        *g_p3_chooks[prev].next_slot = (void *)((uintptr_t)repl | 1u);
    } else {
        uint32_t bw = mod_thumb_branch_u32(lo, (uint32_t)(uintptr_t)repl, 0);
        p3_write_insn4_atomic(lo, bw);
    }
    mod_hook_unlock();
    if (out_id) *out_id = (S5P3Handle)id;
    return S5P3_HOOK_OK;
}

static int p3_hook_remove(S5P3Handle id) {
    mod_hook_lock();
    if (id < 0 || id >= (int32_t)S5P3_CHOOK_MAX || !g_p3_chooks[id].used) {
        mod_hook_unlock();
        return S5P3_HOOK_ERR_INVAL;
    }
    uint32_t lo = g_p3_chooks[id].site_va;
    uint32_t orig_w = g_p3_chooks[id].orig_word;
    uint8_t kind = g_p3_chooks[id].kind;
    uint8_t tidx = g_p3_chooks[id].tramp_idx;
    int8_t pv = g_p3_chooks[id].prev_idx;
    int8_t nx = g_p3_chooks[id].next_idx;
    g_p3_chooks[id].used = 0u;
    if (pv >= 0) g_p3_chooks[pv].next_idx = nx;
    if (nx >= 0) g_p3_chooks[nx].prev_idx = pv;
    if (pv < 0 && nx < 0) {
        p3_write_insn4_atomic(lo, orig_w);
    } else if (pv < 0) {
        /* Removed head: patch callsite to new head nx */
        uint32_t br = mod_thumb_branch_u32(lo, (uint32_t)(uintptr_t)g_p3_chooks[nx].repl, (kind == 1u) ? 1 : 0);
        if (br) p3_write_insn4_atomic(lo, br);
    } else if (nx >= 0) {
        /* Removed middle node: relink pv -> nx */
        if (g_p3_chooks[pv].next_slot)
            *g_p3_chooks[pv].next_slot = (void *)((uintptr_t)g_p3_chooks[nx].repl | 1u);
    } else {
        /* Removed tail: relink pv -> original target / pv trampoline */
        if (g_p3_chooks[pv].next_slot) {
            if (kind == 2u) {
                uint32_t pv_tva = S5_P3_TRAMP_BASE + (uint32_t)g_p3_chooks[pv].tramp_idx * 32u;
                *g_p3_chooks[pv].next_slot = (void *)(uintptr_t)(pv_tva | 1u);
            } else {
                uint32_t tgt = p3_decode_bl_target(lo, orig_w);
                if (tgt) *g_p3_chooks[pv].next_slot = (void *)(uintptr_t)tgt;
            }
        }
    }
    /* Free trampoline slot ONLY AFTER site unlinking & icache sync (eliminates UAF window!) */
    if (kind == 2u) p3_tramp_free(tidx);
    mod_hook_unlock();
    return S5P3_HOOK_OK;
}
static uint32_t p3_hook_active_cnt(void) {
    uint32_t c = mod_hook_active_count();
    for (uint32_t i = 0u; i < S5P3_CHOOK_MAX; ++i) if (g_p3_chooks[i].used) c++;
    return c;
}
static const S5P3HookSvc k_p3_hook_svc = {
    1u, sizeof(S5P3HookSvc), p3_hook_bl, p3_hook_inline, p3_hook_remove, p3_hook_active_cnt
};

/* ---- HEP3 Service ---- */
static void *p3_heap_alloc(uint32_t sz, uint32_t al) { return mod_heap_alloc_for_owner(sz, al, g_p3_cur_owner); }
static void  p3_heap_free(void *p) { mod_heap_free(p); }
static void  p3_heap_stats(S5P3HeapStats *out) {
    if (!out) return;
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    out->backend = mod_heap_backend();
    out->pool_base = s->slab_base;
    out->pool_size = mod_heap_total_bytes();
    out->used_bytes = mod_heap_used_bytes();
    out->free_bytes = (out->pool_size > out->used_bytes) ? (out->pool_size - out->used_bytes) : 0u;
    out->largest_free = mod_heap_largest_free();
    out->alloc_count = mod_heap_active_blocks();
    out->peak_used_bytes = g_mod_heap_peak;
    out->official_handle = s->official_handle;
    out->warm_reclaims = s->warm_reclaims;
}
static const S5P3HeapSvc k_p3_heap_svc = {
    1u, sizeof(S5P3HeapSvc), p3_heap_alloc, p3_heap_free, p3_heap_stats
};

/* ---- FS3 Service ---- */
static int p3_fs_read_all(const char *path, void *dst, uint32_t max_len, uint32_t *out_read) {
    return pmgr_api_fs_read_file(path, (uint8_t *)dst, max_len, out_read) ? 0 : -1;
}
static int p3_fs_write_all(const char *path, const void *data, uint32_t len) {
    return pmgr_api_fs_write_file(path, (const uint8_t *)data, len) ? 0 : -1;
}
static int p3_fs_open(const char *path, uint32_t flags, uint32_t *out_fd) {
    if (!path || !out_fd) return -1;
    uint32_t drv = 0u, fd = 0u; const char *rel = 0; uint16_t fl = 0u;
    if (((pmgr_fs_parse_fn)(uintptr_t)PMGR_FN_FS_PARSE)(path, &drv, &rel, &fl) != 0u) return -1;
    uint32_t mode = (flags == 1u) ? PMGR_FS_MODE_TRUNC : PMGR_FS_MODE_READ;
    if (((pmgr_fs_open_fn)(uintptr_t)PMGR_FN_FS_OPEN)(drv, &fd, rel, mode) != 0u) {
        if (flags == 1u && ((pmgr_fs_open_fn)(uintptr_t)PMGR_FN_FS_OPEN)(drv, &fd, rel, PMGR_FS_MODE_CREAT) == 0u) {
            *out_fd = fd; return 0;
        }
        return -1;
    }
    *out_fd = fd;
    return 0;
}
static uint32_t p3_fs_read(uint32_t fd, void *dst, uint32_t len) {
    uint8_t *p = (uint8_t *)dst; uint32_t tot = 0u;
    if (!p || !len) return 0u;
    if (!pmgr_io_try_lock()) return 0u;
    while (tot < len) {
        uint32_t w = (len - tot > sizeof(g_pmgr_io_buf)) ? sizeof(g_pmgr_io_buf) : (len - tot);
        uint32_t n = pmgr_fs_read_dma(fd, g_pmgr_io_buf, w);
        if (!n) break;
        if (n > w) n = w;
        for (uint32_t i = 0u; i < n; ++i) p[tot + i] = g_pmgr_io_buf[i];
        tot += n;
        if (n < w) break;
    }
    pmgr_io_unlock();
    return tot;
}
static int p3_fs_write(uint32_t fd, const void *src, uint32_t len) {
    const uint8_t *p = (const uint8_t *)src; uint32_t off = 0u;
    if (!p && len) return -1;
    if (!pmgr_io_try_lock()) return -1;
    while (off < len) {
        uint32_t w = (len - off > sizeof(g_pmgr_io_buf)) ? sizeof(g_pmgr_io_buf) : (len - off);
        for (uint32_t i = 0u; i < w; ++i) g_pmgr_io_buf[i] = p[off + i];
        mod_dcache_clean_inv((uint32_t)(uintptr_t)g_pmgr_io_buf, w);
        uint32_t stat[2] = { 0u, 0u };
        if (((pmgr_fs_write_fn)(uintptr_t)PMGR_FN_FS_WRITE)(fd, g_pmgr_io_buf, 0u, w, 0u, stat) != 0u || stat[1] != w) {
            pmgr_io_unlock();
            return -1;
        }
        off += w;
    }
    pmgr_io_unlock();
    return (int)off;
}
static int p3_fs_seek(uint32_t fd, int32_t off, uint32_t whence) {
    uint32_t hw = (whence == 0u) ? 1u : (whence == 1u ? 2u : 4u);
    return ((pmgr_fs_seek_fn)(uintptr_t)PMGR_FN_FS_SEEK)(fd, (uint32_t)off, hw) == 0u ? 0 : -1;
}
static void p3_fs_close(uint32_t fd) { ((pmgr_fs_close_fn)(uintptr_t)PMGR_FN_FS_CLOSE)(fd, 0u); }
static int p3_fs_dir_list(const char *dir, s5p3_dir_cb cb, void *ctx) {
    return pmgr_api_fs_dir_list(dir, (int (*)(const void *, void *))cb, ctx);
}
static int p3_fs_exists(const char *path) {
    if (!path) return 0;
    return ((int32_t (*)(const char *))(uintptr_t)S5P3_FN_FS_EXISTS)(path) ? 1 : 0;
}
static int p3_fs_dir_exists(const char *dir) {
    if (!dir) return 0;
    return ((int32_t (*)(const char *))(uintptr_t)S5P3_FN_DIR_EXISTS)(dir) ? 1 : 0;
}
static int p3_fs_size64(uint32_t fd, uint64_t *out_sz) {
    if (!out_sz) return -1;
    uint32_t rc = ((uint32_t (*)(uint32_t, uint64_t *))(uintptr_t)S5P3_FN_FS_SIZE64)(fd, out_sz);
    return (rc == 0u) ? 0 : -1;
}
static const S5P3FsSvc k_p3_fs_svc = {
    2u, sizeof(S5P3FsSvc),
    p3_fs_read_all, p3_fs_write_all, p3_fs_open, p3_fs_read, p3_fs_write,
    p3_fs_seek, p3_fs_close, p3_fs_dir_list, p3_validate_83_path,
    pmgr_api_fs_unlink, p3_fs_exists, p3_fs_dir_exists, p3_fs_size64
};

/* ---- KV3 A/B Ping-Pong Store (A:\S5_UD_A.BIN / B.BIN) ---- */
static void p3_kv_ensure_pool(void) {
    if (!g_p3_kv_pool) {
        g_p3_kv_pool = (uint8_t *)mod_heap_alloc_for_owner(S5P3_KV_POOL_CAP, 64u, -1);
        g_p3_kv_pool_used = 0u;
    }
}
static int p3_kv_find_mod(const char *name, int create) {
    for (uint32_t i = 0u; i < S5P3_KV_MODS_MAX; ++i) {
        if (g_p3_kv_mods[i].used && p3_streq_ci(g_p3_kv_mods[i].name, name)) return (int)i;
    }
    if (!create) return -1;
    for (uint32_t i = 0u; i < S5P3_KV_MODS_MAX; ++i) {
        if (!g_p3_kv_mods[i].used) {
            g_p3_kv_mods[i].used = 1u;
            p3_strcpy(g_p3_kv_mods[i].name, name, 16u);
            return (int)i;
        }
    }
    return -1;
}
static S5P3Handle p3_kv_open_self(void) {
    if (g_p3_cur_kv_mod > 0) return (S5P3Handle)g_p3_cur_kv_mod;
    if (g_p3_cur_owner >= 0 && g_p3_cur_owner < (int32_t)S5P3_MAX_COUNT && g_p3_slots[g_p3_cur_owner].active) {
        char mod_stem[16];
        const char *fn = g_p3_slots[g_p3_cur_owner].filename;
        uint32_t k = 0u;
        while (fn[k] && fn[k] != '.' && k < 15u) { mod_stem[k] = (char)p3_tolower(fn[k]); k++; }
        mod_stem[k] = '\0';
        int m = p3_kv_find_mod(mod_stem, 1);
        if (m >= 0) return (S5P3Handle)m;
    }
    return (S5P3Handle)g_p3_cur_kv_mod;
}
static void p3_kv_compact(void) {
    if (!g_p3_kv_pool) return;
    uint32_t write_off = 0u;
    uint32_t done_mask[(S5P3_KV_ENTS_MAX + 31u) / 32u];
    for (uint32_t m = 0u; m < sizeof(done_mask) / sizeof(done_mask[0]); ++m) done_mask[m] = 0u;
    /* In-place order-preserving compaction: entries are allocated monotonically, so
     * compacting in ascending `off` order never overwrites unread live bytes. */
    for (;;) {
        int best = -1;
        uint32_t best_off = 0xFFFFFFFFu;
        for (uint32_t i = 0u; i < S5P3_KV_ENTS_MAX; ++i) {
            if (!g_p3_kv_ents[i].used || ((done_mask[i >> 5] >> (i & 31u)) & 1u)) continue;
            if ((uint32_t)g_p3_kv_ents[i].off < best_off) {
                best_off = (uint32_t)g_p3_kv_ents[i].off;
                best = (int)i;
            }
        }
        if (best < 0) break;
        done_mask[(uint32_t)best >> 5] |= (1u << ((uint32_t)best & 31u));
        uint32_t len = g_p3_kv_ents[best].len;
        uint32_t rlen = (len + 3u) & ~3u;
        if (best_off != write_off) {
            for (uint32_t k = 0u; k < len; ++k) g_p3_kv_pool[write_off + k] = g_p3_kv_pool[best_off + k];
            for (uint32_t k = len; k < rlen; ++k) g_p3_kv_pool[write_off + k] = 0u;
            g_p3_kv_ents[best].off = (uint16_t)write_off;
        }
        write_off += rlen;
    }
    g_p3_kv_pool_used = write_off;
}
static const char *p3_kv_mod_name(S5P3Handle h) {
    if (h < 0 || h >= (int32_t)S5P3_KV_MODS_MAX || !g_p3_kv_mods[h].used) return "";
    return g_p3_kv_mods[h].name;
}
static int p3_kv_put(S5P3Handle h, const char *key, uint8_t type, const void *val, uint32_t len) {
    p3_kv_ensure_pool();
    if (!g_p3_kv_pool || h < 0 || h >= (int32_t)S5P3_KV_MODS_MAX || !key || len > 512u || (len > 0u && !val)) return -1;
    uint32_t rlen = (len + 3u) & ~3u;
    int idx = -1;
    for (uint32_t i = 0u; i < S5P3_KV_ENTS_MAX; ++i) {
        if (g_p3_kv_ents[i].used && g_p3_kv_ents[i].mod_idx == (uint8_t)h && p3_streq(g_p3_kv_ents[i].key, key)) {
            idx = (int)i; break;
        }
    }
    if (idx >= 0 && g_p3_kv_ents[idx].len >= len) {
        uint8_t *dst = g_p3_kv_pool + g_p3_kv_ents[idx].off;
        for (uint32_t k = 0u; k < len; ++k) dst[k] = ((const uint8_t *)val)[k];
        g_p3_kv_ents[idx].type = type;
        g_p3_kv_ents[idx].len = (uint16_t)len;
        g_p3_kv_dirty = 1u;
        return 0;
    }
    if (idx < 0) {
        for (uint32_t i = 0u; i < S5P3_KV_ENTS_MAX; ++i) {
            if (!g_p3_kv_ents[i].used) { idx = (int)i; break; }
        }
    }
    if (idx < 0) return -4;
    if (rlen > S5P3_KV_POOL_CAP) return -4;
    if (g_p3_kv_pool_used > S5P3_KV_POOL_CAP - rlen) {
        /* Pre-check total live bytes excluding idx so a pool-full error NEVER deletes an existing key! */
        uint32_t other_used = 0u;
        for (uint32_t i = 0u; i < S5P3_KV_ENTS_MAX; ++i) {
            if (g_p3_kv_ents[i].used && (int)i != idx)
                other_used += ((uint32_t)g_p3_kv_ents[i].len + 3u) & ~3u;
        }
        if (other_used + rlen > S5P3_KV_POOL_CAP) return -4;
        g_p3_kv_ents[idx].used = 0u;
        p3_kv_compact();
        if (g_p3_kv_pool_used > S5P3_KV_POOL_CAP - rlen) return -4;
    }
    uint16_t off = (uint16_t)g_p3_kv_pool_used;
    for (uint32_t k = 0u; k < len; ++k) g_p3_kv_pool[off + k] = ((const uint8_t *)val)[k];
    for (uint32_t k = len; k < rlen; ++k) g_p3_kv_pool[off + k] = 0u;
    g_p3_kv_pool_used += rlen;
    g_p3_kv_ents[idx].used = 1u;
    g_p3_kv_ents[idx].type = type;
    g_p3_kv_ents[idx].mod_idx = (uint8_t)h;
    g_p3_kv_ents[idx].off = off;
    g_p3_kv_ents[idx].len = (uint16_t)len;
    p3_strcpy(g_p3_kv_ents[idx].key, key, 20u);
    g_p3_kv_dirty = 1u;
    return 0;
}
static int p3_kv_get(S5P3Handle h, const char *key, uint8_t type, void *out, uint32_t cap, uint32_t *out_len) {
    if (!g_p3_kv_pool || h < 0 || h >= (int32_t)S5P3_KV_MODS_MAX || !key) return -2;
    for (uint32_t i = 0u; i < S5P3_KV_ENTS_MAX; ++i) {
        if (!g_p3_kv_ents[i].used || g_p3_kv_ents[i].mod_idx != (uint8_t)h || !p3_streq(g_p3_kv_ents[i].key, key))
            continue;
        if (type && g_p3_kv_ents[i].type != type) return -3;
        uint32_t n = g_p3_kv_ents[i].len;
        if (out && cap < n) return -5;
        if (out) for (uint32_t k = 0u; k < n; ++k) ((uint8_t *)out)[k] = g_p3_kv_pool[g_p3_kv_ents[i].off + k];
        if (out_len) *out_len = n;
        return 0;
    }
    return -2;
}
static int p3_kv_get_i32(S5P3Handle h, const char *k, int32_t *o) { return p3_kv_get(h, k, 1u, o, 4u, 0); }
static int p3_kv_set_i32(S5P3Handle h, const char *k, int32_t v)  { return p3_kv_put(h, k, 1u, &v, 4u); }
static int p3_kv_get_u32(S5P3Handle h, const char *k, uint32_t *o){ return p3_kv_get(h, k, 2u, o, 4u, 0); }
static int p3_kv_set_u32(S5P3Handle h, const char *k, uint32_t v) { return p3_kv_put(h, k, 2u, &v, 4u); }
static int p3_kv_get_i64(S5P3Handle h, const char *k, int64_t *o) { return p3_kv_get(h, k, 3u, o, 8u, 0); }
static int p3_kv_set_i64(S5P3Handle h, const char *k, int64_t v)  { return p3_kv_put(h, k, 3u, &v, 8u); }
static int p3_kv_get_str(S5P3Handle h, const char *k, char *d, uint32_t c, uint32_t *ol) {
    return p3_kv_get(h, k, 4u, d, c, ol);
}
static int p3_kv_set_str(S5P3Handle h, const char *k, const char *s) {
    return p3_kv_put(h, k, 4u, s ? s : "", p3_strlen(s) + 1u);
}
static int p3_kv_get_blob(S5P3Handle h, const char *k, void *d, uint32_t c, uint32_t *ol) {
    return p3_kv_get(h, k, 5u, d, c, ol);
}
static int p3_kv_set_blob(S5P3Handle h, const char *k, const void *s, uint32_t l) {
    return p3_kv_put(h, k, 5u, s, l);
}
static int p3_kv_exists(S5P3Handle h, const char *k, uint8_t *ot, uint32_t *ol) {
    if (!g_p3_kv_pool || h < 0 || h >= (int32_t)S5P3_KV_MODS_MAX || !k) return -2;
    for (uint32_t i = 0u; i < S5P3_KV_ENTS_MAX; ++i) {
        if (g_p3_kv_ents[i].used && g_p3_kv_ents[i].mod_idx == (uint8_t)h && p3_streq(g_p3_kv_ents[i].key, k)) {
            if (ot) *ot = g_p3_kv_ents[i].type;
            if (ol) *ol = g_p3_kv_ents[i].len;
            return 0;
        }
    }
    return -2;
}
static int p3_kv_del(S5P3Handle h, const char *k) {
    if (h < 0 || h >= (int32_t)S5P3_KV_MODS_MAX || !k) return -2;
    for (uint32_t i = 0u; i < S5P3_KV_ENTS_MAX; ++i) {
        if (g_p3_kv_ents[i].used && g_p3_kv_ents[i].mod_idx == (uint8_t)h && p3_streq(g_p3_kv_ents[i].key, k)) {
            g_p3_kv_ents[i].used = 0u; g_p3_kv_dirty = 1u; return 0;
        }
    }
    return -2;
}
static int p3_kv_clear_self(S5P3Handle h) {
    if (h < 0 || h >= (int32_t)S5P3_KV_MODS_MAX) return -2;
    for (uint32_t i = 0u; i < S5P3_KV_ENTS_MAX; ++i) {
        if (g_p3_kv_ents[i].used && g_p3_kv_ents[i].mod_idx == (uint8_t)h) g_p3_kv_ents[i].used = 0u;
    }
    g_p3_kv_dirty = 1u;
    return 0;
}
static int p3_kv_flush(void) {
    p3_kv_ensure_pool();
    if (!g_p3_kv_pool) return -6;
    /* Wire format: [magic(4)][gen(4)][pool_used(4)][crc32(4)][mods][ents][pool] */
    uint32_t hdr_sz = 16u + sizeof(g_p3_kv_mods) + sizeof(g_p3_kv_ents);
    uint32_t tot = hdr_sz + g_p3_kv_pool_used;
    uint8_t *wire = (uint8_t *)mod_heap_alloc_for_owner(tot, 64u, -1);
    if (!wire) return -6;
    uint32_t gen = ++g_p3_kv_gen;
    uint32_t off = 16u;
    for (uint32_t i = 0u; i < sizeof(g_p3_kv_mods); ++i) wire[off + i] = ((const uint8_t *)g_p3_kv_mods)[i];
    off += sizeof(g_p3_kv_mods);
    for (uint32_t i = 0u; i < sizeof(g_p3_kv_ents); ++i) wire[off + i] = ((const uint8_t *)g_p3_kv_ents)[i];
    off += sizeof(g_p3_kv_ents);
    for (uint32_t i = 0u; i < g_p3_kv_pool_used; ++i) wire[off + i] = g_p3_kv_pool[i];
    uint32_t crc = pmgr_crc32(wire + 16u, tot - 16u);
    uint32_t *hdr = (uint32_t *)wire;
    hdr[0] = S5P3_KV_MAGIC; hdr[1] = gen; hdr[2] = g_p3_kv_pool_used; hdr[3] = crc;
    uint8_t next_slot = (uint8_t)(g_p3_kv_slot ^ 1u);
    const char *p = (g_p3_drive_idx == 1u)
        ? (next_slot ? "B:\\S5_UD_B.BIN" : "B:\\S5_UD_A.BIN")
        : (next_slot ? "A:\\S5_UD_B.BIN" : "A:\\S5_UD_A.BIN");
    int ok = pmgr_api_fs_write_file(p, wire, tot);
    mod_heap_free(wire);
    if (ok) { g_p3_kv_slot = next_slot; g_p3_kv_dirty = 0u; return 0; }
    return -6;
}
static void p3_kv_load_best(void) {
    p3_kv_ensure_pool();
    if (!g_p3_kv_pool) return;
    uint32_t hdr_sz = 16u + sizeof(g_p3_kv_mods) + sizeof(g_p3_kv_ents);
    uint32_t max_tot = hdr_sz + S5P3_KV_POOL_CAP;
    uint8_t *wire = (uint8_t *)mod_heap_alloc_for_owner(max_tot, 64u, -1);
    if (!wire) return;
    uint32_t best_gen = 0u, best_sz = 0u;
    uint8_t best_slot = 0u;
    int last_read_slot = -1;
    const char *paths[2] = {
        (g_p3_drive_idx == 1u) ? "B:\\S5_UD_A.BIN" : "A:\\S5_UD_A.BIN",
        (g_p3_drive_idx == 1u) ? "B:\\S5_UD_B.BIN" : "A:\\S5_UD_B.BIN",
    };
    for (uint8_t s = 0u; s < 2u; ++s) {
        uint32_t got = 0u;
        last_read_slot = -1; /* wire buffer is about to be overwritten; never reuse stale slot data! */
        if (!pmgr_api_fs_read_file(paths[s], wire, max_tot, &got) || got < hdr_sz) continue;
        last_read_slot = (int)s;
        uint32_t *hdr = (uint32_t *)wire;
        if (hdr[0] != S5P3_KV_MAGIC || hdr[2] > S5P3_KV_POOL_CAP || (hdr[2] & 3u) != 0u || hdr_sz + hdr[2] > got) continue;
        if (pmgr_crc32(wire + 16u, (hdr_sz - 16u) + hdr[2]) != hdr[3]) continue;
        if (hdr[1] >= best_gen) { best_gen = hdr[1]; best_slot = s; best_sz = hdr[2]; }
    }
    if (best_gen > 0u) {
        uint32_t got = hdr_sz + best_sz;
        int have_wire = (last_read_slot == (int)best_slot);
        if (!have_wire) {
            have_wire = (pmgr_api_fs_read_file(paths[best_slot], wire, hdr_sz + best_sz, &got) && got >= hdr_sz + best_sz);
        }
        if (have_wire) {
            uint32_t off = 16u;
            for (uint32_t i = 0u; i < sizeof(g_p3_kv_mods); ++i) ((uint8_t *)g_p3_kv_mods)[i] = wire[off + i];
            off += sizeof(g_p3_kv_mods);
            for (uint32_t i = 0u; i < sizeof(g_p3_kv_ents); ++i) ((uint8_t *)g_p3_kv_ents)[i] = wire[off + i];
            off += sizeof(g_p3_kv_ents);
            for (uint32_t i = 0u; i < best_sz; ++i) g_p3_kv_pool[i] = wire[off + i];
            for (uint32_t i = 0u; i < S5P3_KV_MODS_MAX; ++i) {
                g_p3_kv_mods[i].name[15] = '\0';
            }
            for (uint32_t i = 0u; i < S5P3_KV_ENTS_MAX; ++i) {
                g_p3_kv_ents[i].key[19] = '\0';
                if (!g_p3_kv_ents[i].used) continue;
                uint32_t eoff = g_p3_kv_ents[i].off, elen = g_p3_kv_ents[i].len;
                if (g_p3_kv_ents[i].mod_idx >= S5P3_KV_MODS_MAX || elen > 512u ||
                    eoff > best_sz || elen > best_sz - eoff) {
                    g_p3_kv_ents[i].used = 0u;
                }
            }
            g_p3_kv_pool_used = best_sz;
            g_p3_kv_gen = best_gen;
            g_p3_kv_slot = best_slot;
        }
    }
    mod_heap_free(wire);
    (void)p3_kv_find_mod("__core__", 1);
}
static const S5P3KvSvc k_p3_kv_svc = {
    1u, sizeof(S5P3KvSvc),
    p3_kv_open_self, p3_kv_mod_name,
    p3_kv_get_i32, p3_kv_set_i32, p3_kv_get_u32, p3_kv_set_u32,
    p3_kv_get_i64, p3_kv_set_i64, p3_kv_get_str, p3_kv_set_str,
    p3_kv_get_blob, p3_kv_set_blob, p3_kv_exists, p3_kv_del, p3_kv_clear_self, p3_kv_flush
};

/* ---- UI3 Service (auto-registers community plugin pages/items into Control Center!) ---- */
static void p3_ui_noop_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    (void)x; (void)y; (void)w; (void)h; (void)r; (void)g; (void)b; (void)a;
}
static void p3_ui_noop_rrect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint32_t rgba8) {
    (void)x; (void)y; (void)w; (void)h; (void)r; (void)rgba8;
}
static void p3_ui_noop_text(int32_t x, int32_t y, uint8_t s, uint8_t c, const char *u) {
    (void)x; (void)y; (void)s; (void)c; (void)u;
}
static int32_t p3_ui_meas_text(uint8_t s, const char *u) { (void)s; return (int32_t)(p3_strlen(u) * 12u); }
static uint32_t p3_ui_egl_q(uint32_t d, uint32_t sf, uint32_t a, int32_t *v) { (void)d; (void)sf; (void)a; (void)v; return 0u; }
static void p3_ui_commit(void) { if (g_p3_ui_host.invalidate) g_p3_ui_host.invalidate(); }
static S5P3Handle p3_ui_add_page(const char *title, uint32_t fourcc, uint8_t is_l1, int16_t parent) {
    for (uint32_t i = 0u; i < S5P3_UI_MAX_PAGES; ++i) {
        if (!g_p3_pages[i].used) {
            g_p3_pages[i].used = 1u; g_p3_pages[i].is_l1 = is_l1;
            g_p3_pages[i].parent = parent; g_p3_pages[i].fourcc = fourcc;
            g_p3_pages[i].owner = (int16_t)g_p3_cur_owner;
            p3_strcpy(g_p3_pages[i].title, title ? title : "Plugin", 24u);
            g_p3_ui_page_cnt++;
            return (S5P3Handle)i;
        }
    }
    return S5P3_INVALID_HANDLE;
}
static S5P3Handle p3_ui_add_l1(const char *t, uint32_t f) { return p3_ui_add_page(t, f, 1u, -1); }
static S5P3Handle p3_ui_add_l2(S5P3Handle l1, const char *t) { return p3_ui_add_page(t, 0u, 0u, (int16_t)l1); }
static S5P3Handle p3_ui_create_page(const char *t, uint32_t f) { return p3_ui_add_page(t, f, 0u, -1); }
static S5P3Handle p3_ui_reg_item(S5P3Handle page, const S5P3UiItemSpec *spec) {
    if (!spec || page < 0 || page >= (int32_t)S5P3_UI_MAX_PAGES || !g_p3_pages[page].used)
        return S5P3_INVALID_HANDLE;
    for (uint32_t i = 0u; i < S5P3_UI_MAX_ITEMS; ++i) {
        if (!g_p3_items[i].used) {
            g_p3_items[i].used = 1u;
            g_p3_items[i].page = (int16_t)page;
            g_p3_items[i].owner = (int16_t)g_p3_cur_owner;
            g_p3_items[i].spec = *spec;
            p3_strcpy(g_p3_items[i].label, spec->label ? spec->label : "Item", 28u);
            g_p3_items[i].spec.label = g_p3_items[i].label;
            g_p3_ui_item_cnt++;
            return (S5P3Handle)i;
        }
    }
    return S5P3_INVALID_HANDLE;
}
static int p3_ui_unreg_item(S5P3Handle h) {
    if (h < 0 || h >= (int32_t)S5P3_UI_MAX_ITEMS || !g_p3_items[h].used) return -1;
    g_p3_items[h].used = 0u;
    if (g_p3_ui_item_cnt) g_p3_ui_item_cnt--;
    return 0;
}
static S5P3Handle p3_ui_reg_hud(const S5P3UiHudSpec *s) { (void)s; return 0; }
static int p3_ui_set_hud_vis(S5P3Handle h, int v) { (void)h; (void)v; return 0; }
static void p3_ui_mark_dirty(void) { s5_ext_state()->dirty = 1u; }
static void p3_ui_toast(const char *msg, uint16_t ms) { if (g_p3_ui_host.toast) g_p3_ui_host.toast(msg, ms); }
static int  p3_ui_dialog(const S5P3UiDialogSpec *s) {
    if (!s || !s->on_result) return -1;
    /* Default-safe auto-cancel stub unless interactive dialog host is open */
    s->on_result(s->ctx, -1);
    return 0;
}
static void p3_ui_close_dlg(void) {}
static int  p3_ui_is_open(void) { return g_p3_ui_host.is_open ? g_p3_ui_host.is_open() : 0; }
static void p3_ui_open(S5P3Handle p) { (void)p; if (g_p3_ui_host.open_p3) g_p3_ui_host.open_p3(); }
static void p3_ui_close(int sv) { if (g_p3_ui_host.close_p3) g_p3_ui_host.close_p3(sv); }
static uint8_t p3_ui_get_lang_mode(void) { return s5_ext_state()->ui_lang; }
static uint8_t p3_ui_get_lang_resolved(void) {
    uint8_t m = s5_ext_state()->ui_lang;
    if (m == 1u) return 0u; /* 0 = ZH */
    if (m == 2u) return 1u; /* 1 = EN */
    uint8_t l = *(const volatile uint8_t *)(uintptr_t)0x0B1C3D68u;
    if (l == 0xFFu || l > 28u) l = *(const volatile uint8_t *)(uintptr_t)0x062B038Cu;
    return (l == 6u || l == 7u) ? 0u : 1u;
}
static int p3_ui_set_lang(uint8_t m) { s5_ext_state()->ui_lang = (m <= 2u) ? m : 0u; return 0; }
static int p3_ui_reg_tr(const S5P3TrEntry *e, uint32_t n) { (void)e; (void)n; return 0; }
static const char *p3_ui_tr(const char *k) { return k ? k : ""; }

static const S5P3UiSvc k_p3_ui_svc = {
    2u, sizeof(S5P3UiSvc),
    p3_ui_noop_rect, p3_ui_noop_rrect, p3_ui_noop_text, p3_ui_meas_text,
    p3_ui_egl_q, p3_ui_commit, p3_ui_add_l1, p3_ui_add_l2, p3_ui_create_page,
    p3_ui_reg_item, p3_ui_unreg_item, p3_ui_reg_hud, p3_ui_set_hud_vis,
    p3_ui_commit, p3_ui_mark_dirty, p3_ui_toast, p3_ui_dialog, p3_ui_close_dlg,
    p3_ui_is_open, p3_ui_open, p3_ui_close, p3_ui_get_lang_resolved, p3_ui_get_lang_mode,
    p3_ui_set_lang, p3_ui_reg_tr, p3_ui_tr
};

/* ---- KEY3 Service ---- */
static uint32_t p3_key_get_screen(S5P3ScreenState *out) {
    uint16_t sid = *(const volatile uint16_t *)(uintptr_t)S5P3_SCR_ID_VA;
    uint8_t dm   = *(const volatile uint8_t *)(uintptr_t)S5P3_DISP_MODE_VA;
    uint32_t sc  = (dm == 2u) ? (1u << 2) : ((sid == 0x1001u) ? (1u << 0) : ((sid == 0u) ? (1u << 1) : (1u << 3)));
    if (out) { out->scope_mask = sc; out->screen_id = sid; out->disp_mode = dm; out->is_live_shooting = (sid == 0x1001u && dm != 2u) ? 1u : 0u; }
    return sc;
}
static int p3_key_is_live(void) { S5P3ScreenState s; p3_key_get_screen(&s); return s.is_live_shooting; }
static S5P3Handle p3_key_reg_hook(const S5P3KeyHookSpec *sp) {
    if (!sp || !sp->on_key) return S5P3_INVALID_HANDLE;
    for (uint32_t i = 0u; i < S5P3_KEY_HOOKS_MAX; ++i) {
        if (!g_p3_khooks[i].used) {
            g_p3_khooks[i].spec = *sp; g_p3_khooks[i].owner = (int16_t)g_p3_cur_owner;
            g_p3_khooks[i].used = 1u; g_p3_khooks[i].active = 1u;
            return (S5P3Handle)i;
        }
    }
    return S5P3_INVALID_HANDLE;
}
static int p3_key_unreg_hook(S5P3Handle h) {
    if (h < 0 || h >= (int32_t)S5P3_KEY_HOOKS_MAX) return -1;
    g_p3_khooks[h].used = 0u; g_p3_khooks[h].active = 0u; return 0;
}
static int p3_key_set_active(S5P3Handle h, int a) {
    if (h < 0 || h >= (int32_t)S5P3_KEY_HOOKS_MAX || !g_p3_khooks[h].used) return -1;
    g_p3_khooks[h].active = a ? 1u : 0u; return 0;
}
static const S5P3KeyDesc *p3_key_get_desc(uint32_t id) { (void)id; return 0; }
static uint32_t p3_key_desc_cnt(void) { return 0u; }
static S5P3Handle p3_key_reg_act(const S5P3KeyActionSpec *sp) {
    if (!sp || !sp->on_action) return S5P3_INVALID_HANDLE;
    for (uint32_t i = 0u; i < S5P3_KEY_ACTS_MAX; ++i) {
        if (!g_p3_kacts[i].used) {
            g_p3_kacts[i].spec = *sp; g_p3_kacts[i].cur_key = sp->default_key_id;
            g_p3_kacts[i].cur_hold = sp->default_hold_id;
            g_p3_kacts[i].owner = (int16_t)g_p3_cur_owner; g_p3_kacts[i].used = 1u;
            return (S5P3Handle)i;
        }
    }
    return S5P3_INVALID_HANDLE;
}
static int p3_key_unreg_act(S5P3Handle h) {
    if (h < 0 || h >= (int32_t)S5P3_KEY_ACTS_MAX) return -1;
    g_p3_kacts[h].used = 0u; return 0;
}
static int p3_key_set_bind(S5P3Handle h, uint32_t k, uint32_t hk) {
    if (h < 0 || h >= (int32_t)S5P3_KEY_ACTS_MAX || !g_p3_kacts[h].used) return -1;
    g_p3_kacts[h].cur_key = k; g_p3_kacts[h].cur_hold = hk; return 0;
}
static int p3_key_get_bind(S5P3Handle h, S5P3KeyBindingInfo *o) {
    if (h < 0 || h >= (int32_t)S5P3_KEY_ACTS_MAX || !g_p3_kacts[h].used || !o) return -1;
    o->plugin_fourcc = g_p3_kacts[h].spec.plugin_fourcc;
    o->action_id = g_p3_kacts[h].spec.action_id;
    o->has_conflict = 0u; o->key_id = g_p3_kacts[h].cur_key; o->hold_key_id = g_p3_kacts[h].cur_hold;
    o->default_key_id = g_p3_kacts[h].spec.default_key_id; o->default_hold_id = g_p3_kacts[h].spec.default_hold_id;
    o->scope_mask = g_p3_kacts[h].spec.scope_mask;
    return 0;
}
static int p3_key_learn_s(void (*cb)(void *, const S5P3KeyCaptureInfo *), void *c) { (void)cb; (void)c; return -1; }
static void p3_key_learn_c(void) {}
static int p3_key_last_cap(S5P3KeyCaptureInfo *o) { (void)o; return -1; }
static const S5P3KeySvc k_p3_key_svc = {
    1u, sizeof(S5P3KeySvc),
    p3_key_reg_hook, p3_key_unreg_hook, p3_key_set_active, p3_key_get_screen,
    p3_key_get_desc, p3_key_desc_cnt, p3_key_is_live,
    p3_key_reg_act, p3_key_unreg_act, p3_key_set_bind, p3_key_get_bind,
    p3_key_learn_s, p3_key_learn_c, p3_key_last_cap
};

/* ---- PHO3 Service Stub (minimal safe contract) ---- */
static S5P3Handle p3_pho_reg(const void *s) { (void)s; return 0; }
static int p3_pho_unreg(S5P3Handle h) { (void)h; return 0; }
static int p3_pho_act(S5P3Handle h, int a) { (void)h; (void)a; return 0; }
static void p3_pho_chg(S5P3Handle h) { (void)h; }
static uint32_t p3_pho_dag(uint32_t *rc) { if (rc) *rc = 0u; return 0u; }
static int p3_pho_exif(S5P3Handle h, const char *n) { (void)h; (void)n; return 0; }
static const S5P3PhotoSvc k_p3_photo_svc = {
    1u, sizeof(S5P3PhotoSvc), p3_pho_reg, p3_pho_unreg, p3_pho_act, p3_pho_chg, p3_pho_dag, p3_pho_exif
};

/* ---- Service Registry Lookup & Dynamic Plugin Services ---- */
static const void *p3_query_service(uint32_t fourcc, uint32_t min_ver) {
    for (uint32_t i = 0u; i < S5P3_SVC_MAX; ++i) {
        if (g_p3_svcs[i].used && g_p3_svcs[i].fourcc == fourcc && g_p3_svcs[i].ver >= min_ver)
            return g_p3_svcs[i].vtable;
    }
    return 0;
}

static int p3_register_service(uint32_t fourcc, uint32_t ver, const void *vtable) {
    if (!fourcc || !vtable) return -1;
    for (uint32_t i = 0u; i < S5P3_SVC_MAX; ++i) {
        if (g_p3_svcs[i].used && g_p3_svcs[i].fourcc == fourcc) return -1;
    }
    for (uint32_t i = 0u; i < S5P3_SVC_MAX; ++i) {
        if (!g_p3_svcs[i].used) {
            g_p3_svcs[i].used = 1u; g_p3_svcs[i].fourcc = fourcc;
            g_p3_svcs[i].ver = ver; g_p3_svcs[i].vtable = vtable;
            g_p3_svcs[i].owner = (int16_t)g_p3_cur_owner;
            return 0;
        }
    }
    return -1;
}

static int p3_unregister_service(uint32_t fourcc) {
    for (uint32_t i = 0u; i < S5P3_SVC_MAX; ++i) {
        if (g_p3_svcs[i].used && g_p3_svcs[i].fourcc == fourcc && g_p3_svcs[i].owner == g_p3_cur_owner) {
            g_p3_svcs[i].used = 0u; return 0;
        }
    }
    return -1;
}

static void s5p3_init(uint8_t drive_idx) {
    if (g_p3_inited) return;
    g_p3_drive_idx = drive_idx;
    p3_arena_init();
    g_p3_cur_owner = -1;
    (void)p3_register_service(S5P3_SVC_SYS,   2u, &k_p3_sys_svc);
    (void)p3_register_service(S5P3_SVC_SCHED, 1u, &k_p3_sched_svc);
    (void)p3_register_service(S5P3_SVC_HOOK,  1u, &k_p3_hook_svc);
    (void)p3_register_service(S5P3_SVC_HEAP,  1u, &k_p3_heap_svc);
    (void)p3_register_service(S5P3_SVC_FS,    2u, &k_p3_fs_svc);
    (void)p3_register_service(S5P3_SVC_KV,    1u, &k_p3_kv_svc);
    (void)p3_register_service(S5P3_SVC_UI,    2u, &k_p3_ui_svc);
    (void)p3_register_service(S5P3_SVC_KEY,   1u, &k_p3_key_svc);
    (void)p3_register_service(S5P3_SVC_PHOTO, 1u, &k_p3_photo_svc);
    p3_kv_load_best();
    g_p3_inited = 1u;
    p3_ledger_sync();
}

static void s5p3_bind_ui_host(const S5P3UiHost *host) {
    if (host) g_p3_ui_host = *host;
}

/* ---- Load / Unload a Single Relocatable S5P3 Plugin ---- */
static void p3_build_mod_path(char out[32], char drv, const char *fn) {
    out[0] = drv; out[1] = ':'; out[2] = '\\';
    out[3] = 'M'; out[4] = 'O'; out[5] = 'D'; out[6] = 'S'; out[7] = '\\';
    uint32_t i = 0u;
    while (fn[i] && i < 15u) { out[8u + i] = fn[i]; i++; }
    out[8u + i] = '\0';
}

static int s5p3_unload_slot(int32_t slot, s5p3_deinit_reason_t reason) {
    if (slot < 0 || slot >= (int32_t)S5P3_MAX_COUNT || !g_p3_slots[slot].active) return -1;
    S5P3LoadedSlot *s = &g_p3_slots[slot];
    g_p3_cur_owner = slot;
    if (s->desc && s->desc->on_deinit) s->desc->on_deinit(&s->ctx, reason);
    for (uint32_t i = 0u; i < S5P3_CHOOK_MAX; ++i) if (g_p3_chooks[i].used && g_p3_chooks[i].owner == slot) (void)p3_hook_remove((S5P3Handle)i);
    for (uint32_t i = 0u; i < S5P3_TIMERS_MAX; ++i) if (g_p3_timers[i].used && g_p3_timers[i].owner == slot) g_p3_timers[i].used = 0u;
    for (uint32_t i = 0u; i < S5P3_JOBS_MAX; ++i) if (g_p3_jobs[i].used && g_p3_jobs[i].owner == slot) g_p3_jobs[i].used = 0u;
    for (uint32_t i = 0u; i < S5P3_KEY_HOOKS_MAX; ++i) if (g_p3_khooks[i].used && g_p3_khooks[i].owner == slot) g_p3_khooks[i].used = 0u;
    for (uint32_t i = 0u; i < S5P3_KEY_ACTS_MAX; ++i) if (g_p3_kacts[i].used && g_p3_kacts[i].owner == slot) g_p3_kacts[i].used = 0u;
    for (uint32_t i = 0u; i < S5P3_UI_MAX_ITEMS; ++i) if (g_p3_items[i].used && g_p3_items[i].owner == slot) { g_p3_items[i].used = 0u; if (g_p3_ui_item_cnt) g_p3_ui_item_cnt--; }
    for (uint32_t i = 0u; i < S5P3_UI_MAX_PAGES; ++i) if (g_p3_pages[i].used && g_p3_pages[i].owner == slot) { g_p3_pages[i].used = 0u; if (g_p3_ui_page_cnt) g_p3_ui_page_cnt--; }
    for (uint32_t i = 0u; i < S5P3_SVC_MAX; ++i) if (g_p3_svcs[i].used && g_p3_svcs[i].owner == slot) g_p3_svcs[i].used = 0u;
    (void)mod_heap_free_owner(slot);
    p3_arena_free_slot((int16_t)slot);
    s->active = 0u; s->desc = 0; s->load_base = 0u; s->image_bytes = 0u; s->status = S5P3_UNLOADED;
    g_p3_cur_owner = -1;
    p3_ledger_sync();
    return 0;
}

static uint8_t s5p3_load_one(const char *filename, int32_t *out_slot) {
    if (!p3_valid_s5p_83(filename)) return S5P3_ERR_HDR;
    int slot = -1;
    for (uint32_t i = 0u; i < S5P3_MAX_COUNT; ++i) {
        if (!g_p3_slots[i].active) { slot = (int)i; break; }
    }
    if (slot < 0) return S5P3_ERR_OOM;

    char path[32];
    const char drives[2] = { g_p3_drive_idx ? 'B' : 'A', g_p3_drive_idx ? 'A' : 'B' };
    uint32_t fd = 0u;
    int opened = 0;
    for (uint32_t d = 0u; d < 2u; ++d) {
        p3_build_mod_path(path, drives[d], filename);
        if (p3_fs_open(path, 0u, &fd) == 0) { opened = 1; break; }
    }
    if (!opened) return S5P3_ERR_OPEN;

    S5P3Header hdr;
    if (p3_fs_read(fd, &hdr, sizeof(hdr)) != sizeof(hdr)) {
        p3_fs_close(fd); return S5P3_ERR_HDR;
    }
    if (hdr.magic != S5P3_HDR_MAGIC || hdr.abi_major != S5P3_ABI_MAJOR ||
        hdr.payload_size == 0u || (hdr.payload_size & 3u) != 0u ||
        hdr.reloc_count > S5P3_MAX_RELOCS || hdr.entry_off >= hdr.payload_size ||
        !(hdr.entry_off & 1u)) {
        p3_fs_close(fd); return S5P3_ERR_HDR;
    }
    /* Seamless 32-byte ABI v3.0 & 48-byte PR#141 ABI v3.1 ("S5VR") header detection:
     * Peek 4 bytes at offset 0x20. If == "S5VR", consume remaining 12B extended header
     * and verify optional req_base_version; otherwise those 4 bytes are payload[0..3]! */
    uint8_t first4[4];
    if (p3_fs_read(fd, first4, 4u) != 4u) { p3_fs_close(fd); return S5P3_ERR_HDR; }
    uint32_t peek0 = (uint32_t)first4[0] | ((uint32_t)first4[1] << 8) |
                     ((uint32_t)first4[2] << 16) | ((uint32_t)first4[3] << 24);
    int has_ext48 = (peek0 == S5P3_VER_MAGIC) ? 1 : 0;
    if (has_ext48) {
        uint32_t ext_rest[3];
        if (p3_fs_read(fd, ext_rest, 12u) != 12u) { p3_fs_close(fd); return S5P3_ERR_HDR; }
        /* If strict non-zero req_base_version differs from our base fingerprint, reject cleanly */
        if (ext_rest[0] != 0u && ext_rest[0] != S5_BASE_FINGERPRINT) {
            p3_fs_close(fd); return S5P3_ERR_VER;
        }
    }
    uint32_t max_arena = (S5_P3_ARENA0_SIZE > S5_P3_ARENA2_SIZE) ? S5_P3_ARENA0_SIZE : S5_P3_ARENA2_SIZE;
    if (hdr.payload_size == 0u || hdr.payload_size > max_arena ||
        hdr.bss_size > max_arena - hdr.payload_size ||
        hdr.reloc_count > (max_arena - hdr.payload_size) / 4u) {
        p3_fs_close(fd); return S5P3_ERR_OOM;
    }
    uint32_t reloc_bytes = hdr.reloc_count * 4u;
    uint32_t img_bytes = hdr.payload_size + hdr.bss_size;
    uint32_t peak = (img_bytes > hdr.payload_size + reloc_bytes) ? img_bytes : (hdr.payload_size + reloc_bytes);
    uint8_t arena_id = 0u;
    uint32_t base = p3_arena_alloc(peak, (int16_t)slot, &arena_id);
    if (!base) { p3_fs_close(fd); return S5P3_ERR_OOM; }

    uint8_t *dst = (uint8_t *)(uintptr_t)base;
    uint32_t got_p = 0u;
    if (has_ext48) {
        got_p = p3_fs_read(fd, dst, hdr.payload_size);
    } else {
        dst[0] = first4[0]; dst[1] = first4[1]; dst[2] = first4[2]; dst[3] = first4[3];
        got_p = 4u + ((hdr.payload_size > 4u) ? p3_fs_read(fd, dst + 4u, hdr.payload_size - 4u) : 0u);
    }
    uint32_t got_r = reloc_bytes ? p3_fs_read(fd, dst + hdr.payload_size, reloc_bytes) : 0u;
    p3_fs_close(fd);
    if (got_p != hdr.payload_size || got_r != reloc_bytes) {
        p3_arena_free_slot((int16_t)slot); return S5P3_ERR_OPEN;
    }
    if (pmgr_crc32(dst, hdr.payload_size + reloc_bytes) != hdr.crc32) {
        p3_arena_free_slot((int16_t)slot); return S5P3_ERR_CRC;
    }

    /* Apply R_ARM_ABS32 / R_ARM_TARGET1 relocations in-place (zero GOT/PIC!) */
    uint32_t *relocs = (uint32_t *)(dst + hdr.payload_size);
    for (uint32_t i = 0u; i < hdr.reloc_count; ++i) {
        uint32_t r_off = relocs[i];
        if ((r_off & 3u) != 0u || r_off + 4u > hdr.payload_size) {
            p3_arena_free_slot((int16_t)slot); return S5P3_ERR_RELOC;
        }
        uint32_t *word = (uint32_t *)(dst + r_off);
        *word += base;
    }
    uint32_t zero_len = (hdr.bss_size > reloc_bytes) ? hdr.bss_size : reloc_bytes;
    for (uint32_t i = 0u; i < zero_len; ++i) dst[hdr.payload_size + i] = 0u;
    mod_sync_icache(base, img_bytes);

    s5p3_entry_fn entry = (s5p3_entry_fn)(uintptr_t)(base + hdr.entry_off);
    const S5P3Desc *desc = entry();
    if (!desc || desc->magic != S5P3_DESC_MAGIC || desc->abi_major != S5P3_ABI_MAJOR) {
        p3_arena_free_slot((int16_t)slot); return S5P3_ERR_INIT;
    }

    S5P3LoadedSlot *sl = &g_p3_slots[slot];
    sl->desc = (S5P3Desc *)desc;
    sl->load_base = base;
    sl->image_bytes = img_bytes;
    sl->crc32 = hdr.crc32;
    sl->arena_id = arena_id;
    sl->active = 1u;
    sl->status = S5P3_OK;
    p3_strcpy(sl->filename, filename, 16u);
    sl->ctx.abi_major = S5P3_ABI_MAJOR;
    sl->ctx.abi_minor = S5P3_ABI_MINOR;
    sl->ctx.plugin_slot = slot;
    sl->ctx.plugin_name = sl->filename;
    sl->ctx.query_service = p3_query_service;
    sl->ctx.register_service = p3_register_service;
    sl->ctx.unregister_service = p3_unregister_service;

    char mod_stem[16];
    uint32_t k = 0u;
    while (filename[k] && filename[k] != '.' && k < 15u) { mod_stem[k] = (char)p3_tolower(filename[k]); k++; }
    mod_stem[k] = '\0';
    g_p3_cur_owner = slot;
    g_p3_cur_kv_mod = p3_kv_find_mod(mod_stem, 1);

    int rc = 0;
    if (desc->on_register) rc = desc->on_register(&sl->ctx);
    if (rc != 0) {
        (void)s5p3_unload_slot(slot, S5P3_DEINIT_UNLOAD);
        g_p3_cur_owner = -1;
        g_p3_cur_kv_mod = 0;
        return S5P3_ERR_INIT;
    }
    if (desc->on_config_ready) desc->on_config_ready(&sl->ctx);
    g_p3_cur_owner = -1;
    g_p3_cur_kv_mod = 0;
    if (out_slot) *out_slot = slot;
    s5_diag_log(sl->filename);
    p3_ledger_sync();
    return S5P3_OK;
}

/* ---- LIST.TXT Parser, Lazy Directory Scan & Atomic Writer ---- */
static int p3_cat_find(const char *fn) {
    for (uint32_t i = 0u; i < g_p3_cat_cnt; ++i) {
        if (p3_streq_ci(g_p3_cat[i].name, fn)) return (int)i;
    }
    return -1;
}

static void p3_cat_add(const char *fn, uint8_t enabled) {
    if (!p3_valid_s5p_83(fn) || g_p3_cat_cnt >= S5P3_CATALOG_MAX || p3_cat_find(fn) >= 0) return;
    p3_strcpy(g_p3_cat[g_p3_cat_cnt].name, fn, 16u);
    g_p3_cat[g_p3_cat_cnt].enabled = enabled;
    g_p3_cat[g_p3_cat_cnt].loaded = 0u;
    g_p3_cat[g_p3_cat_cnt].status = S5P3_UNLOADED;
    g_p3_cat[g_p3_cat_cnt].slot = -1;
    g_p3_cat_cnt++;
}

static void s5p3_ext_load_from_kv(void);

static uint32_t s5p3_boot_load_list_txt(void) {
    if (!g_p3_inited) return 0u;
    /* Use 1024 B heap buffer (matching s5p3_save_list_txt capacity & avoiding large ThreadX stack frames) */
    char stack_fallback[512];
    char *heap_buf = (char *)mod_heap_alloc_for_owner(1024u, 64u, -1);
    char *list_buf = heap_buf ? heap_buf : stack_fallback;
    uint32_t buf_cap = heap_buf ? 1024u : (uint32_t)sizeof(stack_fallback);
    uint32_t got = 0u;
    const char *lp = (g_p3_drive_idx == 1u) ? "B:\\MODS\\LIST.TXT" : "A:\\MODS\\LIST.TXT";
    if (!pmgr_api_fs_read_file(lp, (uint8_t *)list_buf, buf_cap - 1u, &got)) {
        lp = (g_p3_drive_idx == 1u) ? "A:\\MODS\\LIST.TXT" : "B:\\MODS\\LIST.TXT";
        if (!pmgr_api_fs_read_file(lp, (uint8_t *)list_buf, buf_cap - 1u, &got)) {
            if (heap_buf) mod_heap_free(heap_buf);
            return 0u;
        }
        g_p3_drive_idx ^= 1u;
        if (g_p3_kv_gen == 0u) {
            p3_kv_load_best();
            s5p3_ext_load_from_kv();
        }
    }
    list_buf[got] = '\0';
    g_p3_cat_cnt = 0u;
    uint32_t pos = 0u;
    /* Skip optional UTF-8 BOM */
    if (got >= 3u && (uint8_t)list_buf[0] == 0xEFu && (uint8_t)list_buf[1] == 0xBBu && (uint8_t)list_buf[2] == 0xBFu)
        pos = 3u;

    while (pos < got) {
        while (pos < got && (list_buf[pos] == ' ' || list_buf[pos] == '\t' || list_buf[pos] == '\r' || list_buf[pos] == '\n')) pos++;
        if (pos >= got) break;
        uint8_t enabled = 1u;
        if (list_buf[pos] == '#') {
            enabled = 0u; pos++;
            while (pos < got && (list_buf[pos] == ' ' || list_buf[pos] == '\t')) pos++;
        }
        char tok[20]; uint32_t tl = 0u;
        while (pos < got && list_buf[pos] != '\r' && list_buf[pos] != '\n' && list_buf[pos] != ' ' &&
               list_buf[pos] != '\t' && list_buf[pos] != '#') {
            if (tl < 15u) tok[tl++] = list_buf[pos];
            pos++;
        }
        tok[tl] = '\0';
        while (pos < got && list_buf[pos] != '\n') pos++;
        if (p3_valid_s5p_83(tok)) p3_cat_add(tok, enabled);
    }
    if (heap_buf) mod_heap_free(heap_buf);

    uint32_t ok_cnt = 0u;
    for (uint32_t i = 0u; i < g_p3_cat_cnt; ++i) {
        if (!g_p3_cat[i].enabled) continue;
        int32_t slot = -1;
        uint8_t st = s5p3_load_one(g_p3_cat[i].name, &slot);
        g_p3_cat[i].status = st;
        if (st == S5P3_OK) {
            g_p3_cat[i].loaded = 1u;
            g_p3_cat[i].slot = (int8_t)slot;
            ok_cnt++;
        }
    }
    p3_ledger_sync();
    return ok_cnt;
}

static int p3_scan_cb(const void *ent_v, void *ctx) {
    (void)ctx;
    const S5P3DirEntry *ent = (const S5P3DirEntry *)ent_v;
    if (ent->attr & 0x10u) return 1; /* skip directories */
    if (p3_valid_s5p_83(ent->name)) p3_cat_add(ent->name, 0u); /* Newly discovered -> default disabled! */
    return 1;
}

static uint32_t s5p3_lazy_scan_mods(void) {
    const char *dir = (g_p3_drive_idx == 1u) ? "B:\\MODS" : "A:\\MODS";
    (void)pmgr_api_fs_dir_list(dir, p3_scan_cb, 0);
    p3_ledger_sync();
    return g_p3_cat_cnt;
}

static int s5p3_save_list_txt(void) {
    char stack_fallback[512];
    char *heap_buf = (char *)mod_heap_alloc_for_owner(1024u, 64u, -1);
    char *out = heap_buf ? heap_buf : stack_fallback;
    uint32_t out_cap = heap_buf ? 1024u : (uint32_t)sizeof(stack_fallback);
    uint32_t n = 0u;
    const char *hdr = "# LUMIX S5 AIO v1.2.0 MODS/LIST.TXT\n";
    while (hdr[n] && n + 1u < out_cap) { out[n] = hdr[n]; n++; }
    for (uint32_t i = 0u; i < g_p3_cat_cnt; ++i) {
        if (!g_p3_cat[i].enabled) continue;
        if (n + 20u >= out_cap) break;
        for (uint32_t k = 0u; g_p3_cat[i].name[k] && n + 4u < out_cap; ++k) out[n++] = g_p3_cat[i].name[k];
        out[n++] = '\n';
    }
    for (uint32_t i = 0u; i < g_p3_cat_cnt; ++i) {
        if (g_p3_cat[i].enabled) continue;
        if (n + 24u >= out_cap) break;
        out[n++] = '#'; out[n++] = ' ';
        for (uint32_t k = 0u; g_p3_cat[i].name[k] && n + 4u < out_cap; ++k) out[n++] = g_p3_cat[i].name[k];
        out[n++] = '\n';
    }
    const char *lp = (g_p3_drive_idx == 1u) ? "B:\\MODS\\LIST.TXT" : "A:\\MODS\\LIST.TXT";
    int ok = pmgr_api_fs_write_file(lp, (const uint8_t *)out, n);
    if (heap_buf) mod_heap_free(heap_buf);
    return ok;
}

static void s5p3_toggle_cat_entry(uint32_t idx) {
    if (idx >= g_p3_cat_cnt) return;
    if (g_p3_cat[idx].enabled) {
        g_p3_cat[idx].enabled = 0u;
        if (g_p3_cat[idx].loaded && g_p3_cat[idx].slot >= 0) {
            (void)s5p3_unload_slot(g_p3_cat[idx].slot, S5P3_DEINIT_UNLOAD);
        }
        g_p3_cat[idx].loaded = 0u; g_p3_cat[idx].slot = -1; g_p3_cat[idx].status = S5P3_UNLOADED;
    } else {
        g_p3_cat[idx].enabled = 1u;
        int32_t sl = -1;
        uint8_t st = s5p3_load_one(g_p3_cat[idx].name, &sl);
        g_p3_cat[idx].status = st;
        if (st == S5P3_OK) { g_p3_cat[idx].loaded = 1u; g_p3_cat[idx].slot = (int8_t)sl; }
    }
    (void)s5p3_save_list_txt();
    p3_ledger_sync();
}

static void s5p3_move_cat_entry(uint32_t idx, int dir) {
    if (idx >= g_p3_cat_cnt) return;
    int dst = (int)idx + dir;
    if (dst < 0 || dst >= (int)g_p3_cat_cnt) return;
    S5P3CatalogEntry tmp = g_p3_cat[idx];
    g_p3_cat[idx] = g_p3_cat[dst];
    g_p3_cat[dst] = tmp;
    (void)s5p3_save_list_txt();
}

static void s5p3_ext_load_from_kv(void) {
    if (!g_p3_inited) return;
    int ch = p3_kv_find_mod("__core__", 0);
    if (ch < 0) return;
    volatile S5V12ExtState *e = s5_ext_state();
    uint32_t len = 0u;
    uint8_t buf[48];
    if (p3_kv_get_blob((S5P3Handle)ch, "ext_v12", buf, sizeof(buf), &len) == 0 && len >= 24u) {
        e->lidar_en         = buf[0];
        e->lidar_osd_en     = buf[1];
        e->lidar_offset     = (int16_t)((uint16_t)buf[2] | ((uint16_t)buf[3] << 8));
        e->mfasst_en        = buf[4];
        e->mfasst_mf_gate   = buf[5];
        e->aria_log_en      = buf[6];
        e->lut_follow_style = buf[7];
        e->lut_fav_only     = buf[8];
        e->lut_max_cap_hi   = buf[9];
        e->hdrgm_ev         = (buf[10] <= 3u) ? buf[10] : 0u;
        e->wm_mode          = (buf[11] <= 5u) ? buf[11] : 0u;
        e->wm_half_frame    = buf[12] ? 1u : 0u;
        e->wm_pose_auto     = buf[13] ? 1u : 0u;
        e->flash_fn2_preview= buf[14] ? 1u : 0u;
        e->cleansd_priv     = buf[15] ? 1u : 0u;
        e->cleansd_skip_lock= buf[16] ? 1u : 0u;
        e->debug_log_en     = buf[17] ? 1u : 0u;
        e->ui_lang          = (buf[18] <= 2u) ? buf[18] : 0u;
        e->flare_mode       = buf[19];
        e->pbbatch_en       = buf[20];
        e->synchro_lock_rec = buf[21];
        e->gyro_orient_idx  = (buf[22] <= 7u) ? buf[22] : 0u;
        s5_diag_init(e->debug_log_en);
    }
}

static int s5p3_ext_save_to_kv(void) {
    if (!g_p3_inited) return -1;
    int ch = p3_kv_find_mod("__core__", 1);
    if (ch < 0) return -1;
    volatile S5V12ExtState *e = s5_ext_state();
    uint8_t buf[24];
    buf[0]  = e->lidar_en;
    buf[1]  = e->lidar_osd_en;
    buf[2]  = (uint8_t)((uint16_t)e->lidar_offset & 0xFFu);
    buf[3]  = (uint8_t)(((uint16_t)e->lidar_offset >> 8) & 0xFFu);
    buf[4]  = e->mfasst_en;
    buf[5]  = e->mfasst_mf_gate;
    buf[6]  = e->aria_log_en;
    buf[7]  = e->lut_follow_style;
    buf[8]  = e->lut_fav_only;
    buf[9]  = e->lut_max_cap_hi;
    buf[10] = e->hdrgm_ev;
    buf[11] = e->wm_mode;
    buf[12] = e->wm_half_frame;
    buf[13] = e->wm_pose_auto;
    buf[14] = e->flash_fn2_preview;
    buf[15] = e->cleansd_priv;
    buf[16] = e->cleansd_skip_lock;
    buf[17] = e->debug_log_en;
    buf[18] = e->ui_lang;
    buf[19] = e->flare_mode;
    buf[20] = e->pbbatch_en;
    buf[21] = e->synchro_lock_rec;
    buf[22] = e->gyro_orient_idx;
    buf[23] = 0u;
    int rc = p3_kv_set_blob((S5P3Handle)ch, "ext_v12", buf, sizeof(buf));
    if (rc == 0) {
        rc = p3_kv_flush();
        if (rc == 0) e->dirty = 0u;
    }
    return rc;
}

static void s5p3_unload_all(s5p3_deinit_reason_t reason) {
    for (int32_t i = (int32_t)S5P3_MAX_COUNT - 1; i >= 0; --i) {
        if (g_p3_slots[i].active) (void)s5p3_unload_slot(i, reason);
    }
}

#endif /* MOD_S5P3_C */
