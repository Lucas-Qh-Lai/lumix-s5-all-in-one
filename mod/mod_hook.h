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
#define MOD_ID_CDU_PIPE 11u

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
static volatile uint32_t g_mod_redline_blocked = 0u;
static volatile uint32_t g_mod_hook_lock = 0u;

static inline uint32_t mod_hook_lock(void) {
    return mod_irq_lock_acquire(&g_mod_hook_lock);
}

static inline void mod_hook_unlock(uint32_t irq_flags) {
    mod_irq_lock_release(&g_mod_hook_lock, irq_flags);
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

/* Caller holds mod_hook_lock; retain the existing halfword/word write
 * and cache-sync paths for instruction patches. */
static inline void mod_hook_write_locked(uint32_t lo, const uint8_t *bytes, uint8_t len) {
    if (len == 2u) {
        uint16_t v = (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
        mod_write_u16_dual(lo, v);
    } else if (len == 4u) {
        uint32_t v = (uint32_t)bytes[0] |
                     ((uint32_t)bytes[1] << 8) |
                     ((uint32_t)bytes[2] << 16) |
                     ((uint32_t)bytes[3] << 24);
        mod_write_u32_dual(lo, v);
    } else {
        mod_write_bytes_dual(lo, bytes, len);
    }
}

static inline int mod_hook_matches_uncached(uint32_t lo, const uint8_t *bytes, uint8_t len) {
    const volatile uint8_t *hi = (const volatile uint8_t *)(uintptr_t)(lo | 0x80000000u);
    for (uint8_t k = 0u; k < len; ++k)
        if (hi[k] != bytes[k]) return 0;
    return 1;
}

static inline int mod_hook_patch_bytes(uint8_t mod_id, uint32_t va, const uint8_t *new_bytes, uint8_t len) {
    if (!new_bytes || len == 0u || len > 8u) return 0;
    if (mod_addr_is_redline(va, len)) {
        __sync_fetch_and_add(&g_mod_redline_blocked, 1u);
        return 0;
    }
    uint32_t lo = va & 0x7FFFFFFFu;
    uint32_t irq_flags = mod_hook_lock();
    int idx = mod_hook_find_slot(lo, len);
    if (idx == -2) {
        mod_hook_unlock(irq_flags);
        return 0;
    }
    if (idx >= 0 && g_mod_hooks[idx].mod_id != mod_id) {
        mod_hook_unlock(irq_flags);
        return 0; /* Do not steal active patch ownership from another module */
    }
    const int already_active = idx >= 0;
    uint8_t before[8], desired[8];
    for (uint8_t k = 0u; k < len; ++k) {
        before[k] = *(const volatile uint8_t *)(uintptr_t)(lo + k);
        desired[k] = new_bytes[k];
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
                mod_hook_unlock(irq_flags);
                return 0;
            }
            idx = (int)g_mod_hook_count++;
        }
        g_mod_hooks[idx].low_va = lo;
        g_mod_hooks[idx].len = len;
        for (uint8_t k = 0; k < len; ++k) {
            g_mod_hooks[idx].orig_bytes[k] = before[k];
        }
    }
    g_mod_hooks[idx].mod_id = mod_id;
    __asm__ volatile("dmb sy" ::: "memory");
    g_mod_hooks[idx].active = 1u;

    /* Dual-alias coherent write (IRQ already masked by mod_hook_lock for tear-free Thumb-2 writes).
     * A requested write is not success until uncached readback confirms it. */
    mod_hook_write_locked(lo, desired, len);
    if (!mod_hook_matches_uncached(lo, desired, len)) {
        /* For a repeated same-owner patch, restore the previous effective
         * bytes, not the original stock snapshot. Preserve the original
         * rollback record. If restoring fails, keep that record active so
         * Reset All can still attempt stock recovery; return failure. */
        mod_hook_write_locked(lo, before, len);
        if (!already_active && mod_hook_matches_uncached(lo, before, len))
            g_mod_hooks[idx].active = 0u;
        mod_hook_unlock(irq_flags);
        return 0;
    }
    mod_hook_unlock(irq_flags);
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

/* Self-heal a stale orphaned volatile-arena BL left in retained DRAM from a prior boot.
 * Returns 1 if healed back to stock_word, 0 otherwise. */
static inline int mod_hook_heal_stale_bl(uint32_t va, uint32_t stock_word) {
    if ((va & 1u) != 0u || mod_addr_is_redline(va, 4u)) return 0;
    uint32_t lo = va & 0x7FFFFFFFu;
    uint32_t irq_flags = mod_hook_lock();
    int healed = 0;
    if (mod_hook_find_slot(lo, 4u) < 0) {
        mod_dcache_clean_inv(lo, 4u);
        uint32_t cur = mod_read_u32(lo);
        uint32_t tgt = mod_decode_thumb_bl(lo, cur);
        if (cur != stock_word && tgt != 0u && mod_is_volatile_code_va(tgt)) {
            mod_write_u32_dual(lo, stock_word);
            healed = 1;
        }
    }
    mod_hook_unlock(irq_flags);
    return healed;
}

static inline uint32_t mod_hook_rollback_module(uint8_t mod_id) {
    uint32_t restored = 0u;
    uint32_t irq_flags = mod_hook_lock();
    for (int i = (int)g_mod_hook_count - 1; i >= 0; --i) {
        if (g_mod_hooks[i].active && g_mod_hooks[i].mod_id == mod_id) {
            mod_hook_restore_slot(&g_mod_hooks[i]);
            restored++;
        }
    }
    mod_hook_unlock(irq_flags);
    return restored;
}

static inline uint32_t mod_hook_rollback_all(void) {
    uint32_t restored = 0u;
    uint32_t irq_flags = mod_hook_lock();
    for (int i = (int)g_mod_hook_count - 1; i >= 0; --i) {
        if (g_mod_hooks[i].active) {
            mod_hook_restore_slot(&g_mod_hooks[i]);
            restored++;
        }
    }
    mod_hook_unlock(irq_flags);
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
