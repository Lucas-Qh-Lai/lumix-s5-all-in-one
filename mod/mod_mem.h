#ifndef MOD_MEM_H
#define MOD_MEM_H

#include <stdint.h>

/* Memory & cache coherency primitives for DC-S5 (MC801 / FW V2.9) Cortex-A7/A9.
 * Every dynamic patch verifies expected original/known bytes before writing,
 * cleans D-Cache, and broadcasts SMP I-Cache invalidation (ICIALLUIS).
 */

static inline void mod_dcache_clean(uint32_t addr, uint32_t bytes) {
    uint32_t p = addr & ~31u;
    uint32_t end = (addr + bytes + 31u) & ~31u;
    __asm__ volatile("dsb sy" ::: "memory");
    for (; p < end; p += 32u) {
        __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(p) : "memory");
    }
    __asm__ volatile("dsb sy" ::: "memory");
}

static inline void mod_dcache_clean_inv(uint32_t addr, uint32_t bytes) {
    uint32_t p = addr & ~31u;
    uint32_t end = (addr + bytes + 31u) & ~31u;
    __asm__ volatile("dsb sy" ::: "memory");
    for (; p < end; p += 32u) {
        __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(p) : "memory");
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
    return *(const volatile uint32_t *)(uintptr_t)(va & 0x7FFFFFFFu);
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
 * short branch bypass (e.g. 0xE000 = `b +4` skipping 2nd halfword, or
 * 0xE001 = `b +6` skipping 4-byte instruction). */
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

/* Encode Thumb-2 32-bit B.W (is_bl=0) or BL (is_bl=1) as little-endian u32
 * (low16 = hw1, high16 = hw2). */
static inline uint32_t mod_thumb_branch_u32(uint32_t src_va, uint32_t dst_va, int is_bl) {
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

/* Strictly enforce S5 runtime safety redlines against forbidden addresses:
 *  - [0x06280000, 0x063C9000): RTOS exception vectors, early-boot init, ch4 gate, SD 0x063C1982 PHY
 *                              (DualISO volatile DRAM word 0x063029D0 uses dedicated CAS API only)
 *  - [0x063CA778, 0x063CA960): Channel-4 SD mount & emergency recovery launcher
 *  - [0x06403540, 0x06433350): NAND/eMMC, CPU cache, SDMMC PHY & core FS FAT/exFAT drivers
 *  - [0x066BFD22, 0x066BFD40): forbidden leaf physical-key helper 0x066BFD22
 *  - [0x0F000000, 0x0F2F0000): audio/sound pool (must never collide with heap or overlays)
 */
static inline int mod_addr_is_redline(uint32_t va, uint32_t bytes) {
    uint32_t lo = va & 0x7FFFFFFFu;
    uint32_t hi = lo + (bytes ? bytes : 1u);
    if (hi < lo) return 1;
    if (lo < 0x063C9000u && hi > 0x06280000u) return 1;
    if (lo < 0x063CA960u && hi > 0x063CA778u) return 1;
    if (lo < 0x06433350u && hi > 0x06403540u) return 1;
    if (lo < 0x066BFD40u && hi > 0x066BFD22u) return 1;
    if (lo < 0x0F2F0000u && hi > 0x0F000000u) return 1;
    return 0;
}

/* Atomic LDREX/STREX CAS update strictly allowlisted for volatile DRAM DualISO EEPROM word (0x063029D0). */
static inline int mod_cas_volatile_eeprom_u32(uint32_t va, uint32_t clear_mask, uint32_t set_mask) {
    uint32_t lo = va & 0x7FFFFFFFu;
    if (lo != 0x063029D0u) return 0;
    volatile uint32_t *ptr = (volatile uint32_t *)(uintptr_t)lo;
    uint32_t oldv, newv, fail;
    for (uint32_t tries = 0; tries < 64u; ++tries) {
        __asm__ volatile("ldrex %0, [%1]" : "=&r"(oldv) : "r"(ptr) : "memory");
        newv = (oldv & ~clear_mask) | set_mask;
        __asm__ volatile("strex %0, %2, [%1]" : "=&r"(fail) : "r"(ptr), "r"(newv) : "memory");
        if (!fail) {
            mod_dcache_clean_inv(lo, 4u);
            return 1;
        }
    }
    return 0;
}

#endif /* MOD_MEM_H */
