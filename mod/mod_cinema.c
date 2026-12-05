#ifndef MOD_CINEMA_C
#define MOD_CINEMA_C

#include <stdint.h>
#include "mod_mem.h"
#include "mod_hook.h"

/* Cinema Mode (John Druzbik — Raw-Lite V-Log, MC801 FW 2.9):
 * - 11 halfwords zero V-Log sharpening & 2D/RAW NR at slider 0.0 (+0.5..+10.0 stays stock)
 * - 1 atomic halfword (0x86514FBC) bypasses global hardware 3D temporal NR (yctdnr)
 */

typedef struct {
    uint32_t va;
    uint16_t stock;
    uint16_t patch;
} CinemaPatch;

static const CinemaPatch k_cinema_patches[12] = {
    { 0x06514FBCu, 0xD006u, 0xE006u }, /* yctdnr_hw_bypass */
    { 0x0652DA84u, 0x201Du, 0x200Bu }, /* vlog_main_yc_sharp */
    { 0x067CD284u, 0x201Eu, 0x200Bu }, /* vlog_sec_edge_sharp */
    { 0x065256B4u, 0x4879u, 0x2301u }, /* vlog_nr_55c6_0 */
    { 0x065256B6u, 0xF24Du, 0xE7F9u }, /* vlog_nr_55c6_1 */
    { 0x065256B8u, 0x433Cu, 0xBF00u }, /* vlog_nr_55c6_2 */
    { 0x067C936Au, 0x488Bu, 0x2001u }, /* vlog_nr_9332_0 */
    { 0x067C936Cu, 0xF64Du, 0xE0B5u }, /* vlog_nr_9332_1 */
    { 0x067C936Eu, 0x734Eu, 0xBF00u }, /* vlog_nr_9332_2 */
    { 0x06524AA8u, 0x4891u, 0x2001u }, /* vlog_nr_4572_0 */
    { 0x06524AAAu, 0xF64Eu, 0xE006u }, /* vlog_nr_4572_1 */
    { 0x06524AACu, 0x61F4u, 0xBF00u }, /* vlog_nr_4572_2 */
};

int mod_cinema_set(int enable) {
    for (uint32_t i = 0u; i < 12u; ++i) {
        uint16_t cur = mod_read_u16(k_cinema_patches[i].va);
        if (cur != k_cinema_patches[i].stock && cur != k_cinema_patches[i].patch)
            return 0;
    }
    if (!enable) {
        mod_hook_rollback_module(MOD_ID_CINEMA);
        for (uint32_t i = 0u; i < 12u; ++i) {
            if (mod_read_u16(k_cinema_patches[i].va) != k_cinema_patches[i].stock) {
                mod_write_u16_dual(k_cinema_patches[i].va, k_cinema_patches[i].stock);
            }
        }
        return 1;
    }
    for (uint32_t i = 0u; i < 12u; ++i) {
        if (!mod_hook_patch_u16(MOD_ID_CINEMA, k_cinema_patches[i].va, k_cinema_patches[i].patch))
            return 0;
    }
    return 1;
}

#endif /* MOD_CINEMA_C */
