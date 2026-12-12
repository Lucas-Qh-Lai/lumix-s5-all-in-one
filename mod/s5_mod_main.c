// RULES-ACTIVE-GLOBAL
#include <stdint.h>
#include "../loader/s5_mod_abi.h"

/* Hot-pluggable Core Module S5_MOD.BIN (linked at 0x07100000, max 320 KB).
 * v1.1.0 Multi-File Modular Architecture:
 *  - Core hosts: Control Center UI (8 categories, EVF/LCD adaptive, 24x24 modern font),
 *    unified half-shutter / dual-dial / rear-touch input bus, centralized mod_hook
 *    atomic rollback engine, managed DRAM heap, and S5_MODS\*.S5P plugin manager.
 *  - 8 independent .S5P plugins live on SD card under A:\S5_MODS\*.S5P so users can
 *    upgrade individual features by replacing a single .S5P file without reflashing base!
 *  - Default ALL-OFF cold start policy for clean feature-by-feature real-camera testing.
 */

#define S5_MOD_BUILD         1
#define CC_STATE_ADDR        S5_MOD_STATE_ADDR             /* 0x07200000 (CcState <= 256B) */
#define CC_LUT_LIST_ADDR     (S5_MOD_STATE_ADDR + 0x0100u) /* 0x07200100 (100 * 88 B) */
#define CC_IO_BUF_ADDR       (S5_MOD_STATE_ADDR + 0x1A00u) /* 0x07201A00 (2048 B DMA) */
#define CC_SD_LUT_BUF_ADDR   (S5_MOD_STATE_ADDR + 0x2200u) /* 0x07202200 (2920 B 0xBEEF) */
#define HOOK_CC_STATE_ADDR   CC_STATE_ADDR
#define HOOK_SD_LUT_BUF_ADDR CC_SD_LUT_BUF_ADDR

#include "mod_mem.h"
#include "mod_hook.h"
#include "mod_heap.h"
#include "../src/control_center.c"
#include "../src/hook.c"

static int mod_on_setup_menu(void) {
    cc_open_from_setup_menu();
    return 1;
}

/* Entry point called once by resident s5_loader.c after loading & verifying CRC32. */
__attribute__((section(".text.entry")))
void s5_mod_main(volatile S5ModTable *tbl) {
    mod_heap_init();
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
}
