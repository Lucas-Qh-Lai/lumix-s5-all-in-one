#ifndef MOD_HEAP_H
#define MOD_HEAP_H

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "mod_mem.h"

/* Managed Tier-1 DRAM Heap Service (v1.2.0):
 *  - Primary backend (real DC-S5 hardware): lazily acquires ONE single 16 MiB
 *    (fallback 8 MiB -> 2 MiB -> 256 KiB) Bank-0 Cached block from Panasonic's
 *    1.75 GiB DRAM allocator (0x067E2E81), guarded by sentinel @ 0x07203040.
 *  - Fallback backend (QEMU / early boot): 16 KiB static BSS pool (reduced from 32 KiB
 *    to preserve Core headroom inside 0x07100000..0x0714FFFF!).
 *  - Supports real per-block free + coalescing + owner_slot auto-reclaim for S5P3 plugins!
 */

#define MOD_HEAP_BANK0_INIT_VA   0x08AB0F98u
#define MOD_HEAP_ALLOC_FN        0x067E2E81u
#define MOD_HEAP_FREE_FN         0x067E2F41u
#define MOD_HEAP_GET_ADDR_FN     0x067E30C9u
#define MOD_HEAP_GET_SIZE_FN     0x067E310Du
#define MOD_HEAP_SENTINEL_MAGIC  0x50483553u /* "S5HP" */
#define MOD_HEAP_BSS_CAP         (16u * 1024u)
#define MOD_HEAP_MAX_BLOCKS      64u

typedef struct {
    uint32_t magic;
    uint32_t slab_base;
    uint32_t slab_size;
    uint32_t slab_used;
    uint8_t  backend; /* 0 = BSS arena, 1 = Bank-0 slab */
    uint8_t  pad[3];
    uint32_t official_handle;
    uint32_t warm_reclaims;
} ModHeapSentinel;

typedef struct {
    uint32_t offset;
    uint32_t size;
    int16_t  owner;  /* -1 = core, 0..23 = S5P3 plugin slot */
    uint8_t  in_use;
    uint8_t  pad;
} ModHeapBlock;

static uint8_t      g_mod_bss_arena[MOD_HEAP_BSS_CAP] __attribute__((aligned(64)));
static ModHeapBlock g_mod_heap_blocks[MOD_HEAP_MAX_BLOCKS];
static uint32_t     g_mod_heap_peak = 0u;
static int32_t      g_mod_heap_owner = -1;
static uint8_t      g_mod_heap_ready = 0u;
static volatile uint32_t g_mod_heap_lock = 0u;

static inline void mod_heap_lock(void) {
    while (__sync_lock_test_and_set(&g_mod_heap_lock, 1u) != 0u) {
        __asm__ volatile("yield" ::: "memory");
    }
}

static inline void mod_heap_unlock(void) {
    __sync_lock_release(&g_mod_heap_lock);
}

typedef uint32_t (*s5_dram_alloc_fn)(uint32_t size, uint32_t tag, uint32_t flags);
typedef int32_t  (*s5_dram_free_fn)(uint32_t handle);
typedef uint32_t (*s5_dram_get_addr_fn)(uint32_t handle);
typedef uint32_t (*s5_dram_get_size_fn)(uint32_t handle);

static inline void mod_heap_set_owner(int32_t owner_slot) {
    g_mod_heap_owner = owner_slot;
}

static inline void mod_heap_reset_blocks(uint32_t slab_size) {
    for (uint32_t i = 0u; i < MOD_HEAP_MAX_BLOCKS; ++i) {
        g_mod_heap_blocks[i].offset = 0u;
        g_mod_heap_blocks[i].size   = 0u;
        g_mod_heap_blocks[i].owner  = -1;
        g_mod_heap_blocks[i].in_use = 0u;
    }
    g_mod_heap_blocks[0].offset = 0u;
    g_mod_heap_blocks[0].size   = slab_size;
    g_mod_heap_blocks[0].owner  = -1;
    g_mod_heap_blocks[0].in_use = 0u;
}

static inline void mod_heap_init_locked(void) {
    if (g_mod_heap_ready) return;
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    uint32_t dram_ready = (*(const volatile uint32_t *)(uintptr_t)MOD_HEAP_BANK0_INIT_VA == 1u) ? 1u : 0u;

    if (dram_ready && s->magic == MOD_HEAP_SENTINEL_MAGIC && s->backend == 1u) {
        uint32_t phys = s->slab_base & 0x7FFFFFFFu;
        if (phys >= 0x0FC00000u && s->slab_size >= 64u * 1024u &&
            s->slab_size <= 0x04000000u && phys + s->slab_size >= phys &&
            phys + s->slab_size <= 0x40000000u) {
            s->slab_used = 0u;
            s->warm_reclaims++;
            mod_heap_reset_blocks(s->slab_size);
            mod_dcache_clean_inv(S5_HEAP_SENTINEL_ADDR, sizeof(ModHeapSentinel));
            g_mod_heap_ready = 1u;
            return;
        }
    }
    if (dram_ready) {
        static const uint32_t k_try_sizes[3] = {
            2u * 1024u * 1024u, 512u * 1024u, 256u * 1024u
        };
        for (uint32_t t = 0u; t < 3u; ++t) {
            uint32_t req = k_try_sizes[t];
            uint32_t handle = ((s5_dram_alloc_fn)(uintptr_t)MOD_HEAP_ALLOC_FN)(req, 1u, 0u);
            /* Disassembly-verified 0x065d3cb8: Panasonic 0x067E2E81 returns 0xFFFFxxxx on OOM! */
            if (handle == 0u || ((~handle) >> 16) == 0u) continue;
            uint32_t va = ((s5_dram_get_addr_fn)(uintptr_t)MOD_HEAP_GET_ADDR_FN)(handle);
            uint32_t sz = ((s5_dram_get_size_fn)(uintptr_t)MOD_HEAP_GET_SIZE_FN)(handle);
            uint32_t va_phys = va & 0x7FFFFFFFu;
            if (va_phys >= 0x0FC00000u && sz >= req && va_phys + req >= va_phys &&
                va_phys + req <= 0x40000000u) {
                s->magic = MOD_HEAP_SENTINEL_MAGIC;
                s->slab_base = va_phys;
                s->slab_size = req;
                s->slab_used = 0u;
                s->backend = 1u;
                s->official_handle = handle;
                mod_heap_reset_blocks(req);
                mod_dcache_clean_inv(S5_HEAP_SENTINEL_ADDR, sizeof(ModHeapSentinel));
                g_mod_heap_ready = 1u;
                return;
            }
            ((s5_dram_free_fn)(uintptr_t)MOD_HEAP_FREE_FN)(handle);
        }
    }
    s->magic = MOD_HEAP_SENTINEL_MAGIC;
    s->slab_base = (uint32_t)(uintptr_t)g_mod_bss_arena;
    s->slab_size = MOD_HEAP_BSS_CAP;
    s->slab_used = 0u;
    s->backend = 0u;
    s->official_handle = 0u;
    mod_heap_reset_blocks(MOD_HEAP_BSS_CAP);
    g_mod_heap_ready = 1u;
}

static inline void mod_heap_init(void) {
    if (g_mod_heap_ready) return;
    mod_heap_lock();
    mod_heap_init_locked();
    mod_heap_unlock();
}

static inline void mod_heap_coalesce(void) {
    /* Multi-pass coalesce so out-of-order adjacent free blocks always collapse cleanly */
    int merged;
    do {
        merged = 0;
        for (uint32_t i = 0u; i < MOD_HEAP_MAX_BLOCKS; ++i) {
            if (g_mod_heap_blocks[i].size == 0u || g_mod_heap_blocks[i].in_use) continue;
            for (uint32_t j = 0u; j < MOD_HEAP_MAX_BLOCKS; ++j) {
                if (i == j || g_mod_heap_blocks[j].size == 0u || g_mod_heap_blocks[j].in_use) continue;
                if (g_mod_heap_blocks[i].offset + g_mod_heap_blocks[i].size == g_mod_heap_blocks[j].offset) {
                    g_mod_heap_blocks[i].size += g_mod_heap_blocks[j].size;
                    g_mod_heap_blocks[j].offset = 0u;
                    g_mod_heap_blocks[j].size = 0u;
                    merged = 1;
                }
            }
        }
    } while (merged);
}

static inline void *mod_heap_alloc_for_owner(uint32_t size, uint32_t align, int32_t owner_slot) {
    if (size == 0u || size > 0x10000000u) return 0;
    mod_heap_lock();
    mod_heap_init_locked();
    if (align < 64u) align = 64u;
    if (align > 4096u) align = 4096u;
    /* Round align to power of two */
    uint32_t p2 = 64u;
    while (p2 < align && p2 < 4096u) p2 <<= 1;
    align = p2;
    uint32_t rsize = (size + 63u) & ~63u;
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;

    int best = -1;
    uint32_t best_sz = 0xFFFFFFFFu;
    uint32_t best_pad = 0u;
    for (uint32_t i = 0u; i < MOD_HEAP_MAX_BLOCKS; ++i) {
        if (g_mod_heap_blocks[i].in_use || g_mod_heap_blocks[i].size == 0u) continue;
        uint32_t base = s->slab_base + g_mod_heap_blocks[i].offset;
        uint32_t aligned = (base + align - 1u) & ~(align - 1u);
        uint32_t pad = aligned - base;
        if (pad > g_mod_heap_blocks[i].size) continue;
        uint32_t rem = g_mod_heap_blocks[i].size - pad;
        if (rem >= rsize && g_mod_heap_blocks[i].size < best_sz) {
            best = (int)i;
            best_sz = g_mod_heap_blocks[i].size;
            best_pad = pad;
        }
    }
    if (best < 0) { mod_heap_unlock(); return 0; }

    uint32_t blk_off = g_mod_heap_blocks[best].offset;
    uint32_t blk_sz  = g_mod_heap_blocks[best].size;
    uint32_t alloc_off = blk_off + best_pad;
    uint32_t tail_off  = alloc_off + rsize;
    uint32_t tail_sz   = (blk_off + blk_sz) - tail_off;

    /* Reserve split slots BEFORE modifying blocks so full slot table never leaks bytes */
    int pad_idx = -1, tail_idx = -1;
    uint32_t need_slots = (best_pad > 0u ? 1u : 0u) + (tail_sz > 0u ? 1u : 0u);
    if (need_slots > 0u) {
        for (uint32_t k = 0u; k < MOD_HEAP_MAX_BLOCKS; ++k) {
            if (g_mod_heap_blocks[k].size == 0u) {
                if (best_pad > 0u && pad_idx < 0) pad_idx = (int)k;
                else if (tail_sz > 0u && tail_idx < 0) tail_idx = (int)k;
            }
        }
        if ((best_pad > 0u && pad_idx < 0) || (tail_sz > 0u && tail_idx < 0)) {
            mod_heap_unlock();
            return 0;
        }
    }
    if (pad_idx >= 0) {
        g_mod_heap_blocks[pad_idx].offset = blk_off;
        g_mod_heap_blocks[pad_idx].size   = best_pad;
        g_mod_heap_blocks[pad_idx].in_use = 0u;
        g_mod_heap_blocks[pad_idx].owner  = -1;
    }
    if (tail_idx >= 0) {
        g_mod_heap_blocks[tail_idx].offset = tail_off;
        g_mod_heap_blocks[tail_idx].size   = tail_sz;
        g_mod_heap_blocks[tail_idx].in_use = 0u;
        g_mod_heap_blocks[tail_idx].owner  = -1;
    }
    g_mod_heap_blocks[best].offset = alloc_off;
    g_mod_heap_blocks[best].size   = rsize;
    g_mod_heap_blocks[best].in_use = 1u;
    g_mod_heap_blocks[best].owner  = (int16_t)owner_slot;

    s->slab_used += rsize;
    if (s->slab_used > g_mod_heap_peak) g_mod_heap_peak = s->slab_used;
    void *p = (void *)(uintptr_t)(s->slab_base + alloc_off);
    mod_heap_unlock();
    uint8_t *z = (uint8_t *)p;
    for (uint32_t i = 0u; i < rsize; ++i) z[i] = 0u;
    return p;
}

static inline void *mod_heap_alloc(uint32_t size, uint32_t align) {
    return mod_heap_alloc_for_owner(size, align, g_mod_heap_owner);
}

static inline void mod_heap_free(void *ptr) {
    if (!ptr || !g_mod_heap_ready) return;
    mod_heap_lock();
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    uint32_t addr = (uint32_t)(uintptr_t)ptr;
    if (addr >= s->slab_base && addr < s->slab_base + s->slab_size) {
        uint32_t off = addr - s->slab_base;
        for (uint32_t i = 0u; i < MOD_HEAP_MAX_BLOCKS; ++i) {
            if (g_mod_heap_blocks[i].in_use && g_mod_heap_blocks[i].offset == off) {
                g_mod_heap_blocks[i].in_use = 0u;
                g_mod_heap_blocks[i].owner  = -1;
                if (s->slab_used >= g_mod_heap_blocks[i].size) s->slab_used -= g_mod_heap_blocks[i].size;
                else s->slab_used = 0u;
                mod_heap_coalesce();
                break;
            }
        }
    }
    mod_heap_unlock();
}

static inline uint32_t mod_heap_free_owner(int32_t owner_slot) {
    if (!g_mod_heap_ready) return 0u;
    mod_heap_lock();
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    uint32_t freed = 0u;
    for (uint32_t i = 0u; i < MOD_HEAP_MAX_BLOCKS; ++i) {
        if (g_mod_heap_blocks[i].in_use && g_mod_heap_blocks[i].owner == owner_slot) {
            g_mod_heap_blocks[i].in_use = 0u;
            g_mod_heap_blocks[i].owner  = -1;
            if (s->slab_used >= g_mod_heap_blocks[i].size) s->slab_used -= g_mod_heap_blocks[i].size;
            else s->slab_used = 0u;
            freed++;
        }
    }
    if (freed) mod_heap_coalesce();
    mod_heap_unlock();
    return freed;
}

static inline void mod_heap_reset_scratch(void) {
    if (!g_mod_heap_ready) return;
    mod_heap_lock();
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    s->slab_used = 0u;
    mod_heap_reset_blocks(s->slab_size);
    mod_heap_unlock();
}

static inline uint32_t mod_heap_used_bytes(void) {
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    if (s->magic == MOD_HEAP_SENTINEL_MAGIC) return s->slab_used;
    return 0u;
}

static inline uint32_t mod_heap_total_bytes(void) {
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    if (s->magic == MOD_HEAP_SENTINEL_MAGIC && s->slab_size) return s->slab_size;
    return MOD_HEAP_BSS_CAP;
}

static inline uint32_t mod_heap_largest_free(void) {
    uint32_t mx = 0u;
    for (uint32_t i = 0u; i < MOD_HEAP_MAX_BLOCKS; ++i) {
        if (!g_mod_heap_blocks[i].in_use && g_mod_heap_blocks[i].size > mx)
            mx = g_mod_heap_blocks[i].size;
    }
    return mx;
}

static inline uint32_t mod_heap_active_blocks(void) {
    uint32_t c = 0u;
    for (uint32_t i = 0u; i < MOD_HEAP_MAX_BLOCKS; ++i) {
        if (g_mod_heap_blocks[i].in_use) c++;
    }
    return c;
}

static inline uint8_t mod_heap_backend(void) {
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    if (s->magic == MOD_HEAP_SENTINEL_MAGIC) return s->backend;
    return 0u;
}

#endif /* MOD_HEAP_H */
