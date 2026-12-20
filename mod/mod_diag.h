#ifndef MOD_DIAG_H
#define MOD_DIAG_H

#include <stdint.h>
#include "../loader/s5_mod_abi.h"

/* Unified global debug log (A:\S5_DK.LOG, inspired by LumiMod/Luminol PR #134).
 * Default OFF (0): ZERO RAM/SD overhead in normal operation.
 * When enabled (debug_log_en == 1), appends to 8 KiB ring @ S5_DK_LOG_RING_BASE (0x071FA000).
 * Flush strictly from task context / manual UI action — NEVER inside GPU thread or POWER_OFF!
 */

#define S5_DIAG_MAGIC      0x474C4B44u /* "DKLG" */
#define S5_DIAG_RING_SIZE  0x1FC0u     /* 8128 B payload inside 8 KiB block */

typedef struct {
    uint32_t magic;
    uint32_t write_pos;
    uint32_t total_bytes;
    uint32_t flush_count;
    uint8_t  enabled;
    uint8_t  dirty;
    uint8_t  trace_head;
    uint8_t  pad;
    char     trace[32];
    char     buf[S5_DIAG_RING_SIZE];
} S5DiagRing;

_Static_assert(sizeof(S5DiagRing) <= 0x2000u, "S5DiagRing must fit in 8 KiB");

static inline volatile S5DiagRing *s5_diag_ring(void) {
    return (volatile S5DiagRing *)(uintptr_t)S5_DK_LOG_RING_BASE;
}

static inline void s5_diag_init(uint8_t enabled) {
    volatile S5DiagRing *r = s5_diag_ring();
    if (r->magic != S5_DIAG_MAGIC) {
        r->magic = S5_DIAG_MAGIC;
        r->write_pos = 0u;
        r->total_bytes = 0u;
        r->flush_count = 0u;
        r->dirty = 0u;
        r->trace_head = 0u;
        for (uint32_t i = 0u; i < 32u; ++i) r->trace[i] = 0;
    }
    r->enabled = enabled ? 1u : 0u;
}

static inline int s5_diag_is_enabled(void) {
    volatile S5DiagRing *r = s5_diag_ring();
    return (r->magic == S5_DIAG_MAGIC && r->enabled) ? 1 : 0;
}

static inline void s5_diag_set_enabled(uint8_t enabled) {
    s5_diag_init(enabled);
}

static inline void s5_diag_trace(char tag) {
    volatile S5DiagRing *r = s5_diag_ring();
    if (r->magic != S5_DIAG_MAGIC || !r->enabled) return;
    uint8_t p = r->trace_head & 31u;
    r->trace[p] = tag;
    r->trace_head = (uint8_t)((p + 1u) & 31u);
}

static inline void s5_diag_log(const char *msg) {
    if (!msg) return;
    volatile S5DiagRing *r = s5_diag_ring();
    if (r->magic != S5_DIAG_MAGIC || !r->enabled) return;
    uint32_t wp = r->write_pos;
    for (uint32_t i = 0u; msg[i] && i < 256u; ++i) {
        r->buf[wp] = msg[i];
        wp = (wp + 1u) % S5_DIAG_RING_SIZE;
        r->total_bytes++;
    }
    r->buf[wp] = '\n';
    wp = (wp + 1u) % S5_DIAG_RING_SIZE;
    r->total_bytes++;
    r->write_pos = wp;
    r->dirty = 1u;
}

#endif /* MOD_DIAG_H */
