#ifndef MOD_HOOK_H
#define MOD_HOOK_H

#include <stdint.h>
#include "mod_mem.h"

/* Centralized runtime patch, stock-snapshot rollback & chained hook engine (v1.2.0).
 *  1. Supports legacy module-scoped snapshot patching (mod_hook_patch_*) with atomic
 *     dual-alias D-Cache clean + I-Cache broadcast & exact overlap protection.
 *  2. Supports Luminol ABI v3 chained hooks (s5_chook_bl / s5_chook_inline / remove)
 *     using Low-VA trampoline pool @ 0x07204000 (128 x 32B) with owner auto-reclaim.
 */

#define MOD_ID_NONE     0u
#define MOD_ID_VIDEO    1u
#define MOD_ID_CINEMA   2u
#define MOD_ID_PHOTO    3u
#define MOD_ID_LUT_EXT  4u
#define MOD_ID_TTL      5u
#define MOD_ID_FN2      6u
#define MOD_ID_MONITOR  7u
#define MOD_ID_SD_FIX   8u
#define MOD_ID_MENU_BG  9u
#define MOD_ID_EXTRAS   10u

#define MOD_HOOK_MAX_RECORDS 256u

typedef struct {
    uint8_t  active;
    uint8_t  mod_id;
    uint8_t  len; /* 1..8 bytes */
    uint8_t  reserved;
    uint32_t low_va;
    uint8_t  orig_bytes[8];
} ModHookRecord;

static ModHookRecord     g_mod_hooks[MOD_HOOK_MAX_RECORDS];
static uint32_t          g_mod_hook_count = 0u;
static uint32_t          g_mod_redline_blocked = 0u;
static volatile uint32_t g_mod_hook_lock = 0u;

static inline void mod_hook_lock(void) {
    while (__sync_lock_test_and_set(&g_mod_hook_lock, 1u)) {
        __asm__ volatile("yield" ::: "memory");
    }
}

static inline void mod_hook_unlock(void) {
    __sync_lock_release(&g_mod_hook_lock);
}

static inline int mod_hook_find_slot(uint32_t low_va, uint8_t len) {
    uint32_t end = low_va + len;
    for (uint32_t i = 0; i < g_mod_hook_count; ++i) {
        if (!g_mod_hooks[i].active) continue;
        if (g_mod_hooks[i].low_va == low_va && g_mod_hooks[i].len == len)
            return (int)i;
        /* Prevent duplicate overlapping records with mismatched lengths */
        uint32_t r_end = g_mod_hooks[i].low_va + g_mod_hooks[i].len;
        if (low_va < r_end && end > g_mod_hooks[i].low_va)
            return -2; /* overlap conflict */
    }
    return -1;
}

static inline int mod_hook_patch_bytes(uint8_t mod_id, uint32_t va, const uint8_t *new_bytes, uint8_t len) {
    if (!new_bytes || len == 0u || len > 8u) return 0;
    if (mod_addr_is_redline(va, len)) {
        g_mod_redline_blocked++;
        return 0;
    }
    uint32_t lo = va & 0x7FFFFFFFu;
    mod_hook_lock();
    int idx = mod_hook_find_slot(lo, len);
    if (idx == -2) {
        mod_hook_unlock();
        return 0;
    }
    if (idx >= 0 && g_mod_hooks[idx].mod_id != mod_id) {
        mod_hook_unlock();
        return 0; /* Do not steal active patch ownership from another module */
    }
    if (idx < 0) {
        for (uint32_t i = 0; i < g_mod_hook_count; ++i) {
            if (!g_mod_hooks[i].active) {
                idx = (int)i;
                break;
            }
        }
        if (idx < 0) {
            if (g_mod_hook_count >= MOD_HOOK_MAX_RECORDS) {
                mod_hook_unlock();
                return 0;
            }
            idx = (int)g_mod_hook_count++;
        }
        g_mod_hooks[idx].low_va = lo;
        g_mod_hooks[idx].len = len;
        for (uint8_t k = 0; k < len; ++k) {
            g_mod_hooks[idx].orig_bytes[k] = *(const volatile uint8_t *)(uintptr_t)(lo + k);
        }
    }
    g_mod_hooks[idx].mod_id = mod_id;
    g_mod_hooks[idx].active = 1u;

    /* Dual-alias coherent write (for non-4B-aligned Thumb-2 BL/B.W, write safely inside brief IRQ mask
     * so concurrent handlers never observe a torn halfword pair). */
    if (len == 2u) {
        uint16_t v = (uint16_t)new_bytes[0] | ((uint16_t)new_bytes[1] << 8);
        mod_write_u16_dual(lo, v);
    } else if (len == 4u) {
        uint32_t v = (uint32_t)new_bytes[0] |
                     ((uint32_t)new_bytes[1] << 8) |
                     ((uint32_t)new_bytes[2] << 16) |
                     ((uint32_t)new_bytes[3] << 24);
        if ((lo & 3u) != 0u) {
            uint32_t cpsr;
            __asm__ volatile("mrs %0, cpsr\n\tcpsid i" : "=r"(cpsr) :: "memory");
            mod_write_u32_dual(lo, v);
            __asm__ volatile("msr cpsr_c, %0" :: "r"(cpsr) : "memory");
        } else {
            mod_write_u32_dual(lo, v);
        }
    } else {
        mod_write_bytes_dual(lo, new_bytes, len);
    }
    mod_hook_unlock();
    return 1;
}

static inline int mod_hook_patch_u16(uint8_t mod_id, uint32_t va, uint16_t val) {
    uint8_t b[2] = { (uint8_t)(val & 0xFFu), (uint8_t)((val >> 8) & 0xFFu) };
    return mod_hook_patch_bytes(mod_id, va, b, 2u);
}

static inline int mod_hook_patch_u32(uint8_t mod_id, uint32_t va, uint32_t val) {
    uint8_t b[4] = {
        (uint8_t)(val & 0xFFu),
        (uint8_t)((val >> 8) & 0xFFu),
        (uint8_t)((val >> 16) & 0xFFu),
        (uint8_t)((val >> 24) & 0xFFu),
    };
    return mod_hook_patch_bytes(mod_id, va, b, 4u);
}

static inline int mod_hook_patch_bl(uint8_t mod_id, uint32_t src_va, uint32_t dst_va) {
    uint32_t enc = mod_thumb_branch_u32(src_va, dst_va, 1);
    return enc ? mod_hook_patch_u32(mod_id, src_va, enc) : 0;
}

static inline int mod_hook_patch_bw(uint8_t mod_id, uint32_t src_va, uint32_t dst_va) {
    uint32_t enc = mod_thumb_branch_u32(src_va, dst_va, 0);
    return enc ? mod_hook_patch_u32(mod_id, src_va, enc) : 0;
}

static inline void mod_hook_restore_slot(ModHookRecord *r) {
    if (!r || !r->active) return;
    uint32_t lo = r->low_va;
    if (r->len == 2u) {
        uint16_t v = (uint16_t)r->orig_bytes[0] | ((uint16_t)r->orig_bytes[1] << 8);
        mod_write_u16_dual(lo, v);
    } else if (r->len == 4u) {
        uint32_t v = (uint32_t)r->orig_bytes[0] |
                     ((uint32_t)r->orig_bytes[1] << 8) |
                     ((uint32_t)r->orig_bytes[2] << 16) |
                     ((uint32_t)r->orig_bytes[3] << 24);
        if ((lo & 3u) != 0u) {
            uint32_t cpsr;
            __asm__ volatile("mrs %0, cpsr\n\tcpsid i" : "=r"(cpsr) :: "memory");
            mod_write_u32_dual(lo, v);
            __asm__ volatile("msr cpsr_c, %0" :: "r"(cpsr) : "memory");
        } else {
            mod_write_u32_dual(lo, v);
        }
    } else {
        mod_write_bytes_dual(lo, r->orig_bytes, r->len);
    }
    r->active = 0u;
}

static inline uint32_t mod_hook_rollback_module(uint8_t mod_id) {
    uint32_t restored = 0u;
    mod_hook_lock();
    for (int i = (int)g_mod_hook_count - 1; i >= 0; --i) {
        if (g_mod_hooks[i].active && g_mod_hooks[i].mod_id == mod_id) {
            mod_hook_restore_slot(&g_mod_hooks[i]);
            restored++;
        }
    }
    mod_hook_unlock();
    return restored;
}

static inline uint32_t mod_hook_rollback_all(void) {
    uint32_t restored = 0u;
    mod_hook_lock();
    for (int i = (int)g_mod_hook_count - 1; i >= 0; --i) {
        if (g_mod_hooks[i].active) {
            mod_hook_restore_slot(&g_mod_hooks[i]);
            restored++;
        }
    }
    mod_hook_unlock();
    return restored;
}

static inline uint32_t mod_hook_active_count(void) {
    uint32_t n = 0u;
    for (uint32_t i = 0; i < g_mod_hook_count; ++i) {
        if (g_mod_hooks[i].active) n++;
    }
    return n;
}

static inline uint32_t mod_hook_redline_blocked(void) {
    return g_mod_redline_blocked;
}

#endif /* MOD_HOOK_H */
