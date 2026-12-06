#ifndef MOD_HEAP_H
#define MOD_HEAP_H

#include <stdint.h>
#include "../loader/s5_mod_abi.h"
#include "mod_mem.h"

/* Dual-path DRAM heap service for V2 modules:
 *  - Backend 1 (Bank-0 Slab): 0x067E2E80 when 0x08AB0F98 == 1, guarded by warm-reboot
 *    sentinel @ S5_HEAP_SENTINEL_ADDR (0x07203040) so repeated loads reuse the slab.
 *  - Backend 2 (Static BSS Bump Pool): safe deterministic fallback inside S5_MOD.BIN
 *    BSS (~32 KB) when RTOS DRAM heap is uninitialized (e.g. QEMU or early boot),
 *    guaranteeing zero collision with [0x0F000000, 0x0F2F0000) sound pool or Fn2 RAM.
 */

#define MOD_HEAP_BANK0_INIT_VA  0x08AB0F98u
#define MOD_HEAP_ALLOC_FN       0x067E2E81u
#define MOD_HEAP_FREE_FN        0x067E2F41u
#define MOD_HEAP_GET_ADDR_FN    0x067E30C9u
#define MOD_HEAP_GET_SIZE_FN    0x067E310Du
#define MOD_HEAP_SENTINEL_MAGIC 0x50483553u /* "S5HP" */
#define MOD_HEAP_BSS_CAP        (32u * 1024u)

typedef struct {
    uint32_t magic;
    uint32_t slab_base;
    uint32_t slab_size;
    uint32_t slab_used;
    uint8_t  backend; /* 0 = BSS arena, 1 = Bank-0 slab */
    uint8_t  pad[3];
} ModHeapSentinel;

static uint8_t  g_mod_bss_arena[MOD_HEAP_BSS_CAP] __attribute__((aligned(64)));
static uint32_t g_mod_bss_used = 0u;
static uint8_t  g_mod_heap_ready = 0u;

typedef uint32_t (*s5_dram_alloc_fn)(uint32_t size, uint32_t tag, uint32_t flags);
typedef int32_t  (*s5_dram_free_fn)(uint32_t handle);
typedef uint32_t (*s5_dram_get_addr_fn)(uint32_t handle);
typedef uint32_t (*s5_dram_get_size_fn)(uint32_t handle);

static inline void mod_heap_init(void) {
    if (g_mod_heap_ready) return;
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    uint32_t dram_ready = 0u;
    /* Only probe RTOS Bank-0 flag if low address is readable in target RAM */
    if (*(const volatile uint32_t *)(uintptr_t)MOD_HEAP_BANK0_INIT_VA == 1u) {
        dram_ready = 1u;
    }
    if (dram_ready && s->magic == MOD_HEAP_SENTINEL_MAGIC && s->backend == 1u &&
        s->slab_base >= 0x0FC00000u && s->slab_base < 0x40000000u) {
        s->slab_used = 0u;
        g_mod_heap_ready = 1u;
        return;
    }
    if (dram_ready) {
        /* 0x067E2E81 returns an RTOS memory handle, NOT a raw VA pointer */
        uint32_t handle = ((s5_dram_alloc_fn)(uintptr_t)MOD_HEAP_ALLOC_FN)(256u * 1024u, 1u, 0u);
        if (handle != 0u) {
            uint32_t va = ((s5_dram_get_addr_fn)(uintptr_t)MOD_HEAP_GET_ADDR_FN)(handle);
            uint32_t sz = ((s5_dram_get_size_fn)(uintptr_t)MOD_HEAP_GET_SIZE_FN)(handle);
            uint32_t va_phys = va & 0x7FFFFFFFu;
            if (va_phys >= 0x0FC00000u && va_phys + 256u * 1024u <= 0x40000000u &&
                sz >= 256u * 1024u) {
                s->magic = MOD_HEAP_SENTINEL_MAGIC;
                s->slab_base = va;
                s->slab_size = 256u * 1024u;
                s->slab_used = 0u;
                s->backend = 1u;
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
    g_mod_bss_used = 0u;
    g_mod_heap_ready = 1u;
}

static inline void *mod_heap_alloc(uint32_t size, uint32_t align) {
    mod_heap_init();
    if (align < 8u) align = 8u;
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    if (s->backend == 1u && s->slab_base >= 0x0FC00000u) {
        uint32_t off = (s->slab_used + align - 1u) & ~(align - 1u);
        if (off + size <= s->slab_size) {
            s->slab_used = off + size;
            void *p = (void *)(uintptr_t)(s->slab_base + off);
            uint8_t *z = (uint8_t *)p;
            for (uint32_t i = 0; i < size; ++i) z[i] = 0u;
            return p;
        }
    }
    uint32_t off = (g_mod_bss_used + align - 1u) & ~(align - 1u);
    if (off + size <= MOD_HEAP_BSS_CAP) {
        g_mod_bss_used = off + size;
        s->slab_used = g_mod_bss_used;
        void *p = (void *)&g_mod_bss_arena[off];
        uint8_t *z = (uint8_t *)p;
        for (uint32_t i = 0; i < size; ++i) z[i] = 0u;
        return p;
    }
    return 0;
}

static inline void mod_heap_reset_scratch(void) {
    g_mod_bss_used = 0u;
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    if (s->magic == MOD_HEAP_SENTINEL_MAGIC) s->slab_used = 0u;
}

static inline uint32_t mod_heap_used_bytes(void) {
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    if (s->magic == MOD_HEAP_SENTINEL_MAGIC) return s->slab_used;
    return g_mod_bss_used;
}

static inline uint32_t mod_heap_total_bytes(void) {
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    if (s->magic == MOD_HEAP_SENTINEL_MAGIC && s->slab_size) return s->slab_size;
    return MOD_HEAP_BSS_CAP;
}

static inline uint8_t mod_heap_backend(void) {
    volatile ModHeapSentinel *s = (volatile ModHeapSentinel *)(uintptr_t)S5_HEAP_SENTINEL_ADDR;
    if (s->magic == MOD_HEAP_SENTINEL_MAGIC) return s->backend;
    return 0u;
}

#endif /* MOD_HEAP_H */
