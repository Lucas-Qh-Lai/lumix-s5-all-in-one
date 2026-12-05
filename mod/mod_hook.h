#ifndef MOD_HOOK_H
#define MOD_HOOK_H

#include <stdint.h>
#include "mod_mem.h"

/* Centralized runtime patch & stock-snapshot rollback manager (V2).
 * Every dynamic firmware write registers its module ID, low-VA address, length,
 * and original stock bytes (snapshotted on first patch) so single modules or the
 * entire Control Center ("Reset All") can atomically restore factory bytes and
 * broadcast DCCIMVAC + ICIALLUIS.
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

static ModHookRecord g_mod_hooks[MOD_HOOK_MAX_RECORDS];
static uint32_t      g_mod_hook_count = 0u;
static uint32_t      g_mod_redline_blocked = 0u;

static inline int mod_hook_find_slot(uint32_t low_va, uint8_t len) {
    for (uint32_t i = 0; i < g_mod_hook_count; ++i) {
        if (g_mod_hooks[i].low_va == low_va && g_mod_hooks[i].len == len)
            return (int)i;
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
    int idx = mod_hook_find_slot(lo, len);
    if (idx < 0) {
        for (uint32_t i = 0; i < g_mod_hook_count; ++i) {
            if (!g_mod_hooks[i].active) {
                idx = (int)i;
                break;
            }
        }
        if (idx < 0) {
            if (g_mod_hook_count >= MOD_HOOK_MAX_RECORDS) return 0;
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

    /* Dual-alias coherent write */
    uint32_t hi = (lo | 0x80000000u);
    if (len == 2u) {
        uint16_t v = (uint16_t)new_bytes[0] | ((uint16_t)new_bytes[1] << 8);
        mod_write_u16_dual(lo, v);
    } else if (len == 4u) {
        uint32_t v = (uint32_t)new_bytes[0] |
                     ((uint32_t)new_bytes[1] << 8) |
                     ((uint32_t)new_bytes[2] << 16) |
                     ((uint32_t)new_bytes[3] << 24);
        mod_write_u32_dual(lo, v);
    } else {
        for (uint8_t k = 0; k < len; ++k) {
            *(volatile uint8_t *)(uintptr_t)(lo + k) = new_bytes[k];
            *(volatile uint8_t *)(uintptr_t)(hi + k) = new_bytes[k];
        }
        mod_sync_icache(lo, len);
        mod_sync_icache(hi, len);
    }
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
    return mod_hook_patch_u32(mod_id, src_va, mod_thumb_branch_u32(src_va, dst_va, 1));
}

static inline int mod_hook_patch_bw(uint8_t mod_id, uint32_t src_va, uint32_t dst_va) {
    return mod_hook_patch_u32(mod_id, src_va, mod_thumb_branch_u32(src_va, dst_va, 0));
}

/* Restore a single snapshot slot back to original bytes */
static inline void mod_hook_restore_slot(ModHookRecord *r) {
    if (!r || !r->active) return;
    uint32_t lo = r->low_va;
    uint32_t hi = lo | 0x80000000u;
    if (r->len == 2u) {
        uint16_t v = (uint16_t)r->orig_bytes[0] | ((uint16_t)r->orig_bytes[1] << 8);
        mod_write_u16_dual(lo, v);
    } else if (r->len == 4u) {
        uint32_t v = (uint32_t)r->orig_bytes[0] |
                     ((uint32_t)r->orig_bytes[1] << 8) |
                     ((uint32_t)r->orig_bytes[2] << 16) |
                     ((uint32_t)r->orig_bytes[3] << 24);
        mod_write_u32_dual(lo, v);
    } else {
        for (uint8_t k = 0; k < r->len; ++k) {
            *(volatile uint8_t *)(uintptr_t)(lo + k) = r->orig_bytes[k];
            *(volatile uint8_t *)(uintptr_t)(hi + k) = r->orig_bytes[k];
        }
        mod_sync_icache(lo, r->len);
        mod_sync_icache(hi, r->len);
    }
    r->active = 0u;
}

static inline uint32_t mod_hook_rollback_module(uint8_t mod_id) {
    uint32_t restored = 0u;
    for (int i = (int)g_mod_hook_count - 1; i >= 0; --i) {
        if (g_mod_hooks[i].active && g_mod_hooks[i].mod_id == mod_id) {
            mod_hook_restore_slot(&g_mod_hooks[i]);
            restored++;
        }
    }
    return restored;
}

static inline uint32_t mod_hook_rollback_all(void) {
    uint32_t restored = 0u;
    for (int i = (int)g_mod_hook_count - 1; i >= 0; --i) {
        if (g_mod_hooks[i].active) {
            mod_hook_restore_slot(&g_mod_hooks[i]);
            restored++;
        }
    }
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
