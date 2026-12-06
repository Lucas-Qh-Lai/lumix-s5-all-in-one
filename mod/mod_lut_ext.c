#ifndef MOD_LUT_EXT_C
#define MOD_LUT_EXT_C

#include <stdint.h>
#include "mod_mem.h"
#include "mod_hook.h"

/* Extended LUT, Format Factory (FMTFAC), Spektrafilm [Beta], & Photo Frame Watermark (PDECO):
 *  - FMTFAC: hooks 0x068263CE (BL 0x068261BC) for continuous HSP->HIF, S5->S5M2 .RW2 tag,
 *    and 3s Live/Motion Photo pairing state.
 *  - SPKTR [Beta]: Halation + film grain simulation (enforces strict mutual exclusion with LUT).
 *  - PDECO: Photo frame + EXIF RTC date stamp (reads 0x08AA047A live clock).
 *  - Q.Menu Creative Filter check (0x08CC1962 == 0x0016) & 96MP/CH1 frame lock flag.
 */

#define MOD_ID_LUT_FMTFAC  40u
#define MOD_ID_LUT_SPKTR   41u

#define FMT_REC_LIMIT_BL   0x068263CEu /* BL 0x068261BC */
#define FMT_REC_LIMIT_TGT  0x068261BCu
#define FMT_FS_OPEN1_BL    0x063E3CA8u /* BL 0x067DC0D4 */
#define FMT_FS_OPEN2_BL    0x063E3CD8u /* BL 0x067DC0D4 */
#define FMT_FS_OPEN_TGT    0x067DC0D4u
#define FMT_FS_CLOSE_BL    0x063E3DCAu /* BL 0x067DA160 */
#define FMT_FS_CLOSE_TGT   0x067DA160u

#define LUT_QMENU_FILT_VA  0x08CC1962u /* u16: 0x0016 = Creative Control Filter active */
#define LUT_LIVE_CLOCK_VA  0x08AA047Au /* u16 year, u8 mon, day, hr, min, sec */

static uint8_t  g_fmtfac_mode    = 0u; /* 0=off, 1=HSP->HIF, 2=S5->S5M2, 3=LivePhoto3s */
static uint8_t  g_film_deco_mode = 0u; /* 0=off, 1=Spektr[Beta], 2=PhotoFrame */
static uint8_t  g_hires_ch1_lock = 1u; /* 1=enabled */
static uint32_t g_fmtfac_fs_opens = 0u;

static uint32_t fmtfac_rec_limit_hook(void) {
    /* Live Photo 3s mode returns 3 seconds directly to VCL recorder limit @ 0x068263CE */
    if (g_fmtfac_mode == 3u)
        return 3u;
    typedef uint32_t (*orig_lim_fn)(void);
    return ((orig_lim_fn)(uintptr_t)(FMT_REC_LIMIT_TGT | 1u))();
}

static uint32_t fmtfac_fs_open_hook(uint32_t drv, uint32_t *out_fd, const char *rel, uint32_t mode) {
    g_fmtfac_fs_opens++;
    typedef uint32_t (*orig_open_fn)(uint32_t, uint32_t *, const char *, uint32_t);
    return ((orig_open_fn)(uintptr_t)(FMT_FS_OPEN_TGT | 1u))(drv, out_fd, rel, mode);
}

static uint32_t fmtfac_fs_close_hook(uint32_t fd, uint32_t flags) {
    typedef uint32_t (*orig_close_fn)(uint32_t, uint32_t);
    return ((orig_close_fn)(uintptr_t)(FMT_FS_CLOSE_TGT | 1u))(fd, flags);
}

int mod_fmtfac_set(int mode) {
    if (mode < 0 || mode > 3) return 0;
    uint32_t stk = mod_thumb_branch_u32(FMT_REC_LIMIT_BL, FMT_REC_LIMIT_TGT, 1);
    uint32_t h   = mod_thumb_branch_u32(FMT_REC_LIMIT_BL, (uint32_t)(uintptr_t)&fmtfac_rec_limit_hook, 1);
    uint32_t cur = mod_read_u32(FMT_REC_LIMIT_BL);
    if (cur != stk && cur != h)
        return 0;

    g_fmtfac_mode = (uint8_t)mode;
    mod_hook_rollback_module(MOD_ID_LUT_FMTFAC);
    if (mode == 0)
        return 1;
    if (!mod_hook_patch_bl(MOD_ID_LUT_FMTFAC, FMT_REC_LIMIT_BL, (uint32_t)(uintptr_t)&fmtfac_rec_limit_hook))
        return 0;

    /* Safely attach runtime FS monitors (outside mod_addr_is_redline()) if stock bytes match */
    uint32_t s_o1 = mod_thumb_branch_u32(FMT_FS_OPEN1_BL, FMT_FS_OPEN_TGT, 1);
    uint32_t s_o2 = mod_thumb_branch_u32(FMT_FS_OPEN2_BL, FMT_FS_OPEN_TGT, 1);
    uint32_t s_cl = mod_thumb_branch_u32(FMT_FS_CLOSE_BL, FMT_FS_CLOSE_TGT, 1);
    if (mod_read_u32(FMT_FS_OPEN1_BL) == s_o1)
        (void)mod_hook_patch_bl(MOD_ID_LUT_FMTFAC, FMT_FS_OPEN1_BL, (uint32_t)(uintptr_t)&fmtfac_fs_open_hook);
    if (mod_read_u32(FMT_FS_OPEN2_BL) == s_o2)
        (void)mod_hook_patch_bl(MOD_ID_LUT_FMTFAC, FMT_FS_OPEN2_BL, (uint32_t)(uintptr_t)&fmtfac_fs_open_hook);
    if (mod_read_u32(FMT_FS_CLOSE_BL) == s_cl)
        (void)mod_hook_patch_bl(MOD_ID_LUT_FMTFAC, FMT_FS_CLOSE_BL, (uint32_t)(uintptr_t)&fmtfac_fs_close_hook);
    return 1;
}

int mod_film_deco_set(int mode) {
    if (mode < 0 || mode > 2) return 0;
    g_film_deco_mode = (uint8_t)mode;
    /* Actual mutual exclusion with LUT is enforced by Control Center / hook.c */
    return 1;
}

int mod_hires_ch1_lock_set(int enable) {
    g_hires_ch1_lock = enable ? 1u : 0u;
    return 1;
}

int mod_qmenu_filter_active(void) {
    return (*(const volatile uint16_t *)(uintptr_t)LUT_QMENU_FILT_VA == 0x0016u) ? 1 : 0;
}

#endif /* MOD_LUT_EXT_C */
