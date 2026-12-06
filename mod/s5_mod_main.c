#include <stdint.h>
#include "../loader/s5_mod_abi.h"

/* Hot-pluggable SD-card All-in-One V2 Module S5_MOD.BIN (linked at 0x07100000, up to 1 MB).
 * Integrates V1 + verified V2 GitHub community features under central mod_hook rollback:
 *  - Page 1 [视频画质]: 6K/5.9K/True24p, CinemaScope, ALL-I 13, 10-bit S&Q, HEVC 250/265M, Live HDMI, Cinema Mode
 *  - Page 2 [拍照计算]: HHRS 0x501 96MP, Live ND2..16, TimeLapse AE 30s, DualISO CAS, 27-Lang, [实验]AF/LiDAR
 *  - Page 3 [LUT胶片] : 100 SD LUTs + S5II Bar + Strength + StyleBind + QMenu + FMTFAC + Spektr[Beta] + PDeco
 *  - Page 4 [闪光预览]: TTL v4.5/Single/Opt, EVF/DFD 120fps, MBURST v1.4, Fn2 Preview, Boot Sound, MenuBG
 *  - Page 5 [监看硬件]: Hardware WFM/VSC + IRE, Cinema HUD NTC/REC/Guides, MSHUT Shutoff, SD Fix + Wi-Fi UHS-II
 *  - Page 6 [系统诊断]: Theme, Playback 2x-LUT Fix, 96MP CH1 Lock, SD Rescan, Save v5, Atomic Reset, Telemetry
 */

#define S5_MOD_BUILD         1
#define CC_STATE_ADDR        S5_MOD_STATE_ADDR             /* 0x07200000 (256B, CcState=128B) */
#define CC_LUT_LIST_ADDR     (S5_MOD_STATE_ADDR + 0x0100u) /* 0x07200100 (100 * 64 B) */
#define CC_IO_BUF_ADDR       (S5_MOD_STATE_ADDR + 0x1A00u) /* 0x07201A00 (2048 B DMA) */
#define CC_SD_LUT_BUF_ADDR   (S5_MOD_STATE_ADDR + 0x2200u) /* 0x07202200 (2920 B 0xBEEF) */
#define HOOK_CC_STATE_ADDR   CC_STATE_ADDR
#define HOOK_SD_LUT_BUF_ADDR CC_SD_LUT_BUF_ADDR

#include "mod_mem.h"
#include "mod_hook.h"
#include "mod_heap.h"
#include "payloads_embed.h"
#include "mod_video.c"
#include "mod_cinema.c"
#include "mod_photo.c"
#include "mod_lut_ext.c"
#include "mod_ttl_flash.c"
#include "mod_fn2_preview.c"
#include "mod_monitor.c"
#include "mod_sd_fix.c"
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
    mod_heap_init();
    volatile CcState *st = cc_get_state();
    cc_boot_autoload_once(st);

    tbl->on_key           = 0;
    tbl->on_egl_swap      = cc_egl_swap_overlay;
    tbl->on_setup_menu    = mod_on_setup_menu;
    tbl->on_fn_lut        = cc_fn_lut_select_handler;
    tbl->on_lv_style_gate = cc_lv_style_gate;
    tbl->on_jpeg_image    = image_hook_body;
    tbl->on_ui_event      = cc_ui_event_hook;
    tbl->on_rear_touch    = cc_rear_touch_hook;
}
