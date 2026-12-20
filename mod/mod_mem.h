#ifndef MOD_MEM_H
#define MOD_MEM_H

#include <stdint.h>

/* Memory & cache coherency primitives for DC-S5 (MC801 / FW V2.90) Cortex-A7.
 * Every dynamic patch verifies expected original/known bytes before writing,
 * cleans D-Cache, writes both cached (lo) and uncached (hi) aliases, and
 * broadcasts SMP I-Cache invalidation (DCCIMVAC + ICIALLUIS + ICIALLU + BPIALL).
 */

static inline void mod_dcache_clean(uint32_t addr, uint32_t bytes) {
    if (bytes == 0u) return;
    uint32_t p = addr & ~31u;
    uint32_t end = (addr + bytes + 31u) & ~31u;
    __asm__ volatile("dsb sy" ::: "memory");
    for (; p < end; p += 32u) {
        __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(p) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

static inline void mod_dcache_clean_inv(uint32_t addr, uint32_t bytes) {
    if (bytes == 0u) return;
    uint32_t p = addr & ~31u;
    uint32_t end = (addr + bytes + 31u) & ~31u;
    __asm__ volatile("dsb sy" ::: "memory");
    for (; p < end; p += 32u) {
        __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(p) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

static inline void mod_dcache_inv_only(uint32_t addr, uint32_t bytes) {
    /* Read-only DMA invalidate (avoids flushing dirty CPU lines over live DMA buffers).
     * Align inward only if caller guarantees cache-line alignment; clean edges safely. */
    if (bytes == 0u) return;
    uint32_t start = addr & ~31u;
    uint32_t end = (addr + bytes + 31u) & ~31u;
    __asm__ volatile("dsb sy" ::: "memory");
    if (start != addr) {
        __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(start) : "memory");
        start += 32u;
    }
    uint32_t last = end - 32u;
    if ((addr + bytes) != end && last >= start) {
        __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(last) : "memory");
        end -= 32u;
    }
    for (uint32_t p = start; p < end; p += 32u) {
        __asm__ volatile("mcr p15, 0, %0, c7, c6, 1" :: "r"(p) : "memory"); /* DCIMVAC */
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

static inline void mod_sync_icache(uint32_t addr, uint32_t bytes) {
    mod_dcache_clean_inv(addr, bytes);
    uint32_t z = 0u;
    __asm__ volatile(
        "mcr p15, 0, %0, c7, c1, 0\n\t" /* ICIALLUIS */
        "mcr p15, 0, %0, c7, c5, 0\n\t" /* ICIALLU   */
        "mcr p15, 0, %0, c7, c5, 6\n\t" /* BPIALL    */
        "dsb sy\n\t"
        "isb"
        :: "r"(z) : "memory"
    );
}

static inline uint16_t mod_read_u16(uint32_t va) {
    return *(const volatile uint16_t *)(uintptr_t)(va & 0x7FFFFFFFu);
}

static inline uint32_t mod_read_u32(uint32_t va) {
    uint32_t lo = va & 0x7FFFFFFFu;
    if ((lo & 3u) != 0u) {
        uint32_t hw1 = (uint32_t)*(const volatile uint16_t *)(uintptr_t)lo;
        uint32_t hw2 = (uint32_t)*(const volatile uint16_t *)(uintptr_t)(lo + 2u);
        return hw1 | (hw2 << 16);
    }
    return *(const volatile uint32_t *)(uintptr_t)lo;
}

static inline void mod_write_u16(uint32_t va, uint16_t val) {
    uint32_t lo = va & 0x7FFFFFFFu;
    *(volatile uint16_t *)(uintptr_t)lo = val;
    mod_sync_icache(lo, 2u);
}

static inline void mod_write_u32(uint32_t va, uint32_t val) {
    uint32_t lo = va & 0x7FFFFFFFu;
    *(volatile uint32_t *)(uintptr_t)lo = val;
    mod_sync_icache(lo, 4u);
}

/* Write to both cached (0x0xxxxxxx) and uncached (0x8xxxxxxx) RAM aliases. */
static inline void mod_write_u16_dual(uint32_t va, uint16_t val) {
    uint32_t lo = va & 0x7FFFFFFFu;
    uint32_t hi = va | 0x80000000u;
    *(volatile uint16_t *)(uintptr_t)lo = val;
    mod_dcache_clean_inv(lo, 2u);
    *(volatile uint16_t *)(uintptr_t)hi = val;
    mod_sync_icache(lo, 2u);
}

static inline void mod_write_u32_dual(uint32_t va, uint32_t val) {
    uint32_t lo = va & 0x7FFFFFFFu;
    uint32_t hi = va | 0x80000000u;
    if ((lo & 3u) != 0u) {
        /* Safe unaligned 32-bit Thumb-2 instruction write: two 16-bit halfwords (no Alignment Fault!) */
        mod_write_u16_dual(lo, (uint16_t)(val & 0xFFFFu));
        mod_write_u16_dual(lo + 2u, (uint16_t)((val >> 16) & 0xFFFFu));
        return;
    }
    *(volatile uint32_t *)(uintptr_t)lo = val;
    mod_dcache_clean_inv(lo, 4u);
    *(volatile uint32_t *)(uintptr_t)hi = val;
    mod_sync_icache(lo, 4u);
}

static inline void mod_write_bytes_dual(uint32_t va, const uint8_t *src, uint32_t len) {
    uint32_t lo = va & 0x7FFFFFFFu;
    uint32_t hi = va | 0x80000000u;
    volatile uint8_t *dlo = (volatile uint8_t *)(uintptr_t)lo;
    volatile uint8_t *dhi = (volatile uint8_t *)(uintptr_t)hi;
    for (uint32_t i = 0u; i < len; ++i) {
        dlo[i] = src[i];
    }
    mod_dcache_clean_inv(lo, len);
    for (uint32_t i = 0u; i < len; ++i) {
        dhi[i] = src[i];
    }
    mod_sync_icache(lo, len);
}

static inline void mod_zero_bytes_dual(uint32_t va, uint32_t len) {
    uint32_t lo = va & 0x7FFFFFFFu;
    uint32_t hi = va | 0x80000000u;
    volatile uint8_t *dlo = (volatile uint8_t *)(uintptr_t)lo;
    volatile uint8_t *dhi = (volatile uint8_t *)(uintptr_t)hi;
    for (uint32_t i = 0u; i < len; ++i) {
        dlo[i] = 0u;
    }
    mod_dcache_clean_inv(lo, len);
    for (uint32_t i = 0u; i < len; ++i) {
        dhi[i] = 0u;
    }
    mod_sync_icache(lo, len);
}

/* Tear-free 3-step 16-bit staged Thumb-2 replacement using an unconditional
 * short branch bypass (e.g. 0xE000 = `b +4`, 0xE001 = `b +6`). */
static inline int mod_patch_staged_u32(
    uint32_t va,
    uint16_t stage_hw1,
    uint16_t exp_hw1, uint16_t exp_hw2,
    uint16_t alt_hw1, uint16_t alt_hw2,
    uint16_t new_hw1, uint16_t new_hw2
) {
    uint32_t lo = va & 0x7FFFFFFFu;
    uint16_t cur1 = *(const volatile uint16_t *)(uintptr_t)lo;
    uint16_t cur2 = *(const volatile uint16_t *)(uintptr_t)(lo + 2u);

    if (cur1 == new_hw1 && cur2 == new_hw2)
        return 1;
    int valid = ((cur1 == exp_hw1 && cur2 == exp_hw2) ||
                 (cur1 == alt_hw1 && cur2 == alt_hw2) ||
                 (cur1 == stage_hw1 && (cur2 == exp_hw2 || cur2 == alt_hw2 || cur2 == new_hw2)));
    if (!valid)
        return 0;

    if (cur1 == new_hw1) {
        mod_write_u16_dual(lo + 2u, new_hw2);
        return 1;
    }
    if (cur1 != stage_hw1) {
        mod_write_u16_dual(lo, stage_hw1);
    }
    if (cur2 != new_hw2) {
        mod_write_u16_dual(lo + 2u, new_hw2);
    }
    mod_write_u16_dual(lo, new_hw1);
    return 1;
}

/* Return 1 if Thumb-2 BL/B.W distance fits in [-16 MiB, +16 MiB - 2]. */
static inline int mod_thumb_branch_in_range(uint32_t src_va, uint32_t dst_va) {
    int64_t delta = (int64_t)(dst_va & ~1u) - (int64_t)((src_va & ~1u) + 4u);
    return (delta >= -16777216LL && delta <= 16777214LL) ? 1 : 0;
}

/* Encode Thumb-2 32-bit B.W (is_bl=0) or BL (is_bl=1) as little-endian u32.
 * Returns 0 if target is out of +-16 MiB range. */
static inline uint32_t mod_thumb_branch_u32(uint32_t src_va, uint32_t dst_va, int is_bl) {
    if (!mod_thumb_branch_in_range(src_va, dst_va)) return 0u;
    int32_t delta = (int32_t)((dst_va & ~1u) - ((src_va & ~1u) + 4u));
    uint32_t u = (uint32_t)delta;
    uint32_t sign = (u >> 24) & 1u;
    uint32_t i1   = (u >> 23) & 1u;
    uint32_t i2   = (u >> 22) & 1u;
    uint32_t imm10 = (u >> 12) & 0x3FFu;
    uint32_t imm11 = (u >> 1) & 0x7FFu;
    uint32_t j1 = ((i1 ^ 1u) & 1u) ^ sign;
    uint32_t j2 = ((i2 ^ 1u) & 1u) ^ sign;
    uint32_t hw1 = 0xF000u | (sign << 10) | imm10;
    uint32_t hw2 = (is_bl ? 0xD000u : 0x9000u) | (j1 << 13) | (j2 << 11) | imm11;
    return hw1 | (hw2 << 16);
}

/* Hardware Redline Firewall (v1.2.0 hardened):
 *  - [0x00000000, 0x00021000): ARM exception vectors & ThreadX kernel
 *  - [0x06270000, 0x06280000): L1 MMU page tables
 *  - [0x06280000, 0x063C9000): Early boot, ch4 gate, live EEPROM/history/lens_hist, SD 0x063C1982
 *                              (DualISO volatile DRAM 0x063029D0 uses dedicated CAS API only)
 *  - [0x063CA778, 0x063CA960): Channel-4 SD mount & emergency recovery launcher
 *  - [0x06403540, 0x06433350): NAND/eMMC, CPU cache, SDMMC PHY & core FS FAT/exFAT drivers
 *  - [0x066BFD22, 0x066BFD40): Forbidden leaf physical-key helper 0x066BFD22
 *  - [0x066BFE9A, 0x066BFEF0): Power-off EEPROM flush routine
 *  - [0x068263CE, 0x06826400): Forbidden normal movie recording limit function 0x068263CE
 *  - [0x070F8000, 0x070FC000): Resident Stage-1 loader + S5BaseIdentity ("S5BV")
 *  - [0x073111F0, 0x07311E40): 05_postboot1 788-entry jump island
 *  - [0x0F000000, 0x0FA00000): Entire 20_osdover.bin 10 MiB font/string/audio pool
 */
static inline int mod_addr_is_redline(uint32_t va, uint32_t bytes) {
    uint32_t lo = va & 0x7FFFFFFFu;
    uint32_t span = bytes ? bytes : 1u;
    uint32_t hi = lo + span;
    if (hi < lo) return 1;
    if (lo < 0x00021000u) return 1;
    if (lo < 0x06280000u && hi > 0x06270000u) return 1;
    if (lo < 0x063C9000u && hi > 0x06280000u) return 1;
    if (lo < 0x063CA960u && hi > 0x063CA778u) return 1;
    if (lo < 0x06433350u && hi > 0x06403540u) return 1;
    if (lo < 0x066BFD40u && hi > 0x066BFD22u) return 1;
    if (lo < 0x066BFEF0u && hi > 0x066BFE9Au) return 1;
    if (lo < 0x06826400u && hi > 0x068263CEu) return 1;
    if (lo < 0x070FD000u && hi > 0x070F8000u) return 1; /* Stage-1 loader + S5ModTable/Lock/DMA IO */
    if (lo < 0x07311E40u && hi > 0x073111F0u) return 1;
    if (lo < 0x0FA00000u && hi > 0x0F000000u) return 1;
    return 0;
}

/* Atomic LDREX/STREX CAS update strictly allowlisted for volatile DRAM DualISO word (0x063029D0). */
static inline int mod_cas_volatile_eeprom_u32(uint32_t va, uint32_t clear_mask, uint32_t set_mask) {
    uint32_t lo = va & 0x7FFFFFFFu;
    if (lo != 0x063029D0u) return 0;
    volatile uint32_t *ptr = (volatile uint32_t *)(uintptr_t)lo;
    uint32_t oldv, newv, fail;
    __asm__ volatile("dmb sy" ::: "memory");
    for (uint32_t tries = 0; tries < 64u; ++tries) {
        __asm__ volatile("ldrex %0, [%1]" : "=&r"(oldv) : "r"(ptr) : "memory");
        newv = (oldv & ~clear_mask) | set_mask;
        __asm__ volatile("strex %0, %2, [%1]" : "=&r"(fail) : "r"(ptr), "r"(newv) : "memory");
        if (!fail) {
            __asm__ volatile("dmb sy" ::: "memory");
            mod_dcache_clean_inv(lo, 4u);
            return 1;
        }
    }
    return 0;
}

#endif /* MOD_MEM_H */
