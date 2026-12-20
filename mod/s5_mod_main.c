// RULES-ACTIVE-GLOBAL
#include <stdint.h>
#include "../loader/s5_mod_abi.h"

/* Hot-pluggable Core Module S5_MOD.BIN (linked at 0x07100000, max 320 KB).
 * v1.2.0 Dual-Ecosystem Modular Architecture:
 *  - Core hosts: Control Center UI (LUMIX Amber style, 24x24 modern font, dirty-strip
 *    scratch @ 0x0724D000), unified half-shutter / dual-dial / rear-touch input bus,
 *    centralized mod_hook atomic rollback engine, managed 16 MiB DRAM heap,
 *    8 ABI v4 plugins (A:\S5_MODS\*.S5P), AND Luminol ABI v3 relocatable S5P3 runtime
 *    (A:\MODS\LIST.TXT + *.s5p, KV3 A/B store, chained HOK3, SCH3 scheduler).
 *  - Default ALL-OFF cold start policy for clean feature-by-feature real-camera testing.
 */

#define S5_MOD_BUILD         1
#define CC_STATE_ADDR        S5_MOD_STATE_ADDR             /* 0x07200000 (CcState <= 256B) */
#define CC_SD_LUT_BUF_ADDR   (S5_MOD_STATE_ADDR + 0x2200u) /* 0x07202200 (2920 B 0xBEEF) */
#define HOOK_CC_STATE_ADDR   CC_STATE_ADDR
#define HOOK_SD_LUT_BUF_ADDR CC_SD_LUT_BUF_ADDR

#include "mod_mem.h"
#include "mod_hook.h"
#include "mod_heap.h"
#include "mod_diag.h"
#include "mod_s5p3.c"
#include "../src/control_center.c"
#include "../src/hook.c"

static int mod_on_setup_menu(void) {
    cc_open_from_setup_menu();
    return 1;
}

/* Freestanding ARM EABI helpers with 32-bit word fast path (~4x faster struct/strip copies) */
void __aeabi_memcpy(void *dst, const void *src, uint32_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if ((((uintptr_t)d | (uintptr_t)s) & 3u) == 0u) {
        uint32_t *dw = (uint32_t *)d;
        const uint32_t *sw = (const uint32_t *)s;
        while (n >= 16u) {
            dw[0] = sw[0]; dw[1] = sw[1]; dw[2] = sw[2]; dw[3] = sw[3];
            dw += 4; sw += 4; n -= 16u;
        }
        while (n >= 4u) { *dw++ = *sw++; n -= 4u; }
        d = (uint8_t *)dw; s = (const uint8_t *)sw;
    }
    while (n--) *d++ = *s++;
}
void __aeabi_memcpy4(void *dst, const void *src, uint32_t n) { __aeabi_memcpy(dst, src, n); }
void __aeabi_memcpy8(void *dst, const void *src, uint32_t n) { __aeabi_memcpy(dst, src, n); }
void __aeabi_memset(void *dst, uint32_t n, int c) {
    uint8_t *d = (uint8_t *)dst;
    uint8_t b = (uint8_t)c;
    if (((uintptr_t)d & 3u) == 0u && n >= 4u) {
        uint32_t w = (uint32_t)b | ((uint32_t)b << 8) | ((uint32_t)b << 16) | ((uint32_t)b << 24);
        uint32_t *dw = (uint32_t *)d;
        while (n >= 16u) {
            dw[0] = w; dw[1] = w; dw[2] = w; dw[3] = w;
            dw += 4; n -= 16u;
        }
        while (n >= 4u) { *dw++ = w; n -= 4u; }
        d = (uint8_t *)dw;
    }
    while (n--) *d++ = b;
}
void __aeabi_memclr(void *dst, uint32_t n) { __aeabi_memset(dst, n, 0); }
void __aeabi_memclr4(void *dst, uint32_t n) { __aeabi_memset(dst, n, 0); }
void __aeabi_memclr8(void *dst, uint32_t n) { __aeabi_memset(dst, n, 0); }

/* Entry point called once by resident s5_loader.c after loading & verifying CRC32. */
__attribute__((section(".text.entry")))
void s5_mod_main(volatile S5ModTable *tbl) {
    volatile CcState *st = cc_get_state();
    cc_boot_autoload_once(tbl, st);

    tbl->on_key           = 0;
    tbl->on_egl_swap      = cc_egl_swap_overlay;
    tbl->on_setup_menu    = mod_on_setup_menu;
    tbl->on_fn_lut        = cc_fn_lut_select_handler;
    tbl->on_lv_style_gate = cc_lv_style_gate;
    tbl->on_jpeg_image    = image_hook_body;
    tbl->on_ui_event      = cc_ui_event_hook;
    tbl->on_rear_touch    = cc_rear_touch_hook;
    tbl->on_raw_input     = cc_on_raw_input;
    tbl->reserved_fav_unused = 0;
}
