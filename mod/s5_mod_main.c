#include <stdint.h>
#include "../loader/s5_mod_abi.h"

/* Hot-pluggable SD-card All-in-One Module S5_MOD.BIN (linked at 0x07100000, up to 1 MB).
 * Bundles:
 *  - 2-page Chinese Control Center + S5II Live LUT Bar + 100 SD LUTs + Direct-YCbCr JPEG baker
 *  - Video expansion (4 verified top-of-menu modes, all stock preserved, unlimited, Live HDMI, playback double-LUT fix)
 *  - Cinema Mode (12 verified halfwords for true zero V-Log NR & sharpening)
 *  - TTL Flash Shutter-Lag Optimizer (ADAPTIVE v4.5 / SAFE-SINGLE / STOCK-OPT) + FLASH120
 *  - Fn2 Flash Ambient Live Exposure Preview
 *  - MBG3 OpenVG Custom Menu Background + 4-channel UI Colors (via A:\MENU_BG.BIN)
 *  - Custom Sound Replacement Loader (via A:\SOUNDS\00..27.wav)
 */

#define S5_MOD_BUILD         1
#define CC_STATE_ADDR        S5_MOD_STATE_ADDR             /* 0x07200000 */
#define CC_LUT_LIST_ADDR     (S5_MOD_STATE_ADDR + 0x0100u) /* 0x07200100 (100 * 64 B) */
#define CC_IO_BUF_ADDR       (S5_MOD_STATE_ADDR + 0x1A00u) /* 0x07201A00 (2048 B DMA) */
#define CC_SD_LUT_BUF_ADDR   (S5_MOD_STATE_ADDR + 0x2200u) /* 0x07202200 (2920 B 0xBEEF) */
#define HOOK_CC_STATE_ADDR   CC_STATE_ADDR
#define HOOK_SD_LUT_BUF_ADDR CC_SD_LUT_BUF_ADDR

#include "mod_mem.h"
#include "payloads_embed.h"
#include "mod_video.c"
#include "mod_cinema.c"
#include "mod_ttl_flash.c"
#include "mod_fn2_preview.c"
#include "mod_menu_bg.c"
#include "mod_extras.c"

#include "../src/control_center.c"
#include "../src/hook.c"

static int mod_on_setup_menu(void) {
    cc_open_from_setup_menu();
    return 1;
}

/* Entry point called once by resident s5_loader.c after loading & verifying CRC32. */
void s5_mod_main(volatile S5ModTable *tbl) {
    volatile CcState *st = cc_get_state();
    cc_boot_autoload_once(st);

    tbl->on_key           = 0;
    tbl->on_egl_swap      = cc_egl_swap_overlay;
    tbl->on_setup_menu    = mod_on_setup_menu;
    tbl->on_fn_lut        = cc_fn_lut_select_handler;
    tbl->on_lv_style_gate = cc_lv_style_gate;
    tbl->on_jpeg_image    = image_hook_body;
    tbl->on_ui_event      = cc_ui_event_hook;
}
