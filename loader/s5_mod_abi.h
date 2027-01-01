// RULES-ACTIVE-GLOBAL
#ifndef S5_MOD_ABI_H
#define S5_MOD_ABI_H

#include <stdint.h>

/* Memory map in 03_program.bin tail cave (0x070DC95C..0x07267000, 1,576 KiB pure 0xFF, RWX):
 * - 0x070DD000 .. 0x070F7FFF (108 KiB): S5P3 Relocatable Plugin Arena 2 (Luminol ABI v3!)
 * - 0x070F8000 .. 0x070FBFBF ( 16 KiB): Resident s5_loader.c code (permanent in NAND)
 * - 0x070FBFC0 .. 0x070FBFFF (   64 B): Static S5BaseIdentity block ("S5BV" + S5VR fingerprint)
 * - 0x070FC000 .. 0x070FCFFF (  4 KiB): Resident S5ModTable + Telemetry + Live BaseIdentity + 2 KiB DMA IO
 * - 0x07100000 .. 0x0714FFFF (320 KiB): Hot-pluggable Core S5_MOD.BIN (Control Center + Plugin Mgr + S5P3)
 * - 0x07150000 .. 0x071F7FFF (672 KiB): 8 independent ABI v4 .S5P plugin slots (A:\S5_MODS\*.S5P)
 * - 0x071F8000 .. 0x071F8FFF (  4 KiB): S5PluginStatusTable (8 ABI v4 live slots)
 * - 0x071F9000 .. 0x071F9FFF (  4 KiB): S5AfLiveBus (AI boxes + Tap-to-Track mailbox + LiDAR telemetry)
 * - 0x071FA000 .. 0x071FBFFF (  8 KiB): Unified Debug Log Ring (A:\S5_DK.LOG, default OFF)
 * - 0x071FC000 .. 0x071FCFFF (  4 KiB): S5P3 Relocatable Plugin Ledger (up to 24 loaded .s5p)
 * - 0x071FD000 .. 0x071FDFFF (  4 KiB): S5V12ExtState (v1.2.0 extended state; CcDiskCfg v6 stays 128B!)
 * - 0x07200000 .. 0x07203FFF ( 16 KiB): CcState, SD LUT 0xBEEF buf, BootGuard, HeapSentinel
 * - 0x07204000 .. 0x07204FFF (  4 KiB): S5P3 Low-VA Hook Trampoline Pool (128 x 32 B)
 * - 0x07205000 .. 0x0724CFFF (288 KiB): S5P3 Relocatable Plugin Arena 0 (396 KiB total w/ Arena 2!)
 * - 0x0724D000 .. 0x07260FFF ( 80 KiB): Core Scratch Pool (64 KiB strip + 16 KiB UI cmds/text/touch)
 * - 0x0726102E .. 0x07266C5A ( ~23 KiB): Reserved exclusively for MBG3 wallpaper caves (ZERO overlap!)
 */
#include "s5_ver_generated.h"

#define S5_P3_ARENA2_BASE         0x070DD000u
#define S5_P3_ARENA2_SIZE         0x0001B000u  /* 108 KiB */
#define S5_LOADER_CODE_ADDR       0x070F8000u
#define S5_BASE_ID_STATIC_ADDR    0x070FBFC0u  /* 64B static base version block inside 03_program */
#define S5_MOD_TABLE_ADDR         0x070FC000u
#define S5_LOADER_LOCK_ADDR       0x070FC040u
#define S5_LOADER_READY_MASK_ADDR 0x070FC044u
#define S5_LOADER_TELEM_ADDR      0x070FC050u
#define S5_BASE_ID_LIVE_ADDR      0x070FC090u  /* 64B mirrored live base version block */
#define S5_LOADER_IO_BUF_ADDR     0x070FC400u  /* 2048 B 32B-aligned DMA buffer */

#define S5_MOD_LOAD_ADDR          0x07100000u
#define S5_MOD_CORE_MAX_SIZE      0x00050000u  /* 320 KB max Core S5_MOD.BIN payload + bss */
#define S5_MOD_MAX_SIZE           0x00100000u  /* 1 MB total Core + Plugins arena */
#define S5_PLUGIN_ARENA_BASE      0x07150000u
#define S5_PLUGIN_ARENA_END       0x071F8000u
#define S5_DK_LOG_RING_BASE       0x071FA000u  /* 8 KiB unified debug log ring */
#define S5_P3_LEDGER_BASE         0x071FC000u  /* 4 KiB S5P3 loaded plugin ledger */
#define S5_V12_EXT_STATE_BASE     0x071FD000u  /* 4 KiB v1.2.0 extended state */
#define S5_MOD_STATE_ADDR         0x07200000u
#define S5_P3_TRAMP_BASE          0x07204000u  /* 4 KiB (128 x 32B) Low-VA hook trampoline pool */
#define S5_P3_ARENA0_BASE         0x07205000u
#define S5_P3_ARENA0_SIZE         0x00048000u  /* 288 KiB (avoids MBG3 caves @ 0x0726102E..0x07266C5A) */
#define S5_CORE_SCRATCH_BASE      0x0724D000u  /* 80 KiB (64 KiB strip + 16 KiB UI cmds/text/touch; ends 0x07261000 < MBG3 0x0726102E!) */
#define S5_CORE_SCRATCH_SIZE      0x00014000u

#define S5_ENTRY_ERR_VER_MISMATCH (-2)
#define S5_LOAD_ERR_VER_MISMATCH  6u

#define S5_MOD_HDR_MAGIC          0x444D3553u  /* "S5MD" */
#define S5_MOD_TBL_MAGIC          0x544D3553u  /* "S5MT" */
#define S5_BOOT_GUARD_MAGIC       0x42473553u  /* "S5BG" */
#define S5_BASE_ID_MAGIC          0x56423553u  /* "S5BV" */
#define S5_PLUGIN_HDR_MAGIC       0x31503553u  /* "S5P1" */

#define S5_MOD_ABI_VERSION        4u
#define S5_BASE_VER_MAJOR         1u
#define S5_BASE_VER_MINOR         2u
#define S5_BASE_VER_PATCH         0u
#define S5_BASE_VER_PACKED        ((S5_BASE_VER_MAJOR << 16) | (S5_BASE_VER_MINOR << 8) | S5_BASE_VER_PATCH)

/* Base firmware variant identifiers */
#define S5_BASE_VARIANT_STOCK_ECDSA     1u  /* Standard Safe Base (stock ECDSA) */
#define S5_BASE_VARIANT_PERMANENT_ECDSA 2u  /* Permanent Bypass Base (2B ECDSA bypass) */
#define S5_BASE_VARIANT_EXTENDED_NET    3u  /* Isolated optional NET base */

/* Base capability bitmask */
#define S5_BASE_CAP_FN_CLEAN_EXIT (1u << 0) /* 0x0686A0E5 cleans 0x53 Fn UI state */
#define S5_BASE_CAP_REAR_TOUCH    (1u << 1) /* 0x06475BCC rear touch interception */
#define S5_BASE_CAP_RAW_CALLBACK  (1u << 2) /* on_raw_input callback in S5ModTable */
#define S5_BASE_CAP_MULTI_PLUGIN  (1u << 3) /* Supports Core + A:\S5_MODS\*.S5P */
#define S5_BASE_CAP_ALL_V110      (S5_BASE_CAP_FN_CLEAN_EXIT | S5_BASE_CAP_REAR_TOUCH | \
                                   S5_BASE_CAP_RAW_CALLBACK  | S5_BASE_CAP_MULTI_PLUGIN)

#define S5_BOOT_GUARD_ADDR        0x07203000u
#define S5_HEAP_SENTINEL_ADDR     0x07203040u

typedef void (*s5_on_key_fn)(uint32_t *ev);
typedef void (*s5_on_egl_swap_fn)(uint32_t dpy, uint32_t surf);
typedef int  (*s5_on_setup_menu_fn)(void);
typedef int  (*s5_on_fn_lut_fn)(void);
typedef int  (*s5_on_lv_style_gate_fn)(uint32_t style);
typedef int  (*s5_on_jpeg_image_fn)(int status, uint32_t image_id, unsigned char *description);
typedef int  (*s5_on_ui_event_fn)(uint32_t event, uint32_t param, uint32_t extra);
typedef int  (*s5_on_rear_touch_fn)(uint16_t *packet);
typedef void (*s5_on_raw_input_fn)(uint32_t source, const uint32_t *state);

/* 64-byte Base Firmware Identity block (@ 0x070FBFC0 static & 0x070FC090 live).
 * Allows Control Center, Core, and LumiDeck (via USB 0x9B) to accurately probe
 * whether the camera runs stock firmware, v1.0.x base, or v1.1.0 base + variant. */
typedef struct {
    uint32_t magic;        /* +0x00: S5_BASE_ID_MAGIC ("S5BV") */
    uint32_t abi_version;  /* +0x04: S5_MOD_ABI_VERSION (4) */
    uint32_t version_u32;  /* +0x08: (major<<16)|(minor<<8)|patch (0x00010100 = v1.1.0) */
    uint32_t variant;      /* +0x0C: S5_BASE_VARIANT_* */
    uint32_t caps_mask;    /* +0x10: S5_BASE_CAP_* */
    uint32_t loader_size;  /* +0x14: actual compiled loader payload bytes */
    uint32_t loader_crc32; /* +0x18: CRC32 over loader code */
    uint32_t reserved0;    /* +0x1C */
    char     build_tag[24];/* +0x20: NUL-terminated ASCII e.g. "AIO-v1.1.0-SAFE" */
    uint32_t header_crc32; /* +0x38: IEEE CRC32 over bytes [0..0x38) */
    uint32_t reserved1;    /* +0x3C */
} S5BaseIdentity;

_Static_assert(sizeof(S5BaseIdentity) == 64, "S5BaseIdentity must be exactly 64 bytes");

/* Resident dispatch table @ 0x070FC000 (shared by s5_loader, pb3_stub, and S5_MOD.BIN). */
typedef struct {
    uint32_t               magic;            /* +0x00: S5_MOD_TBL_MAGIC once initialized */
    uint32_t               abi_version;      /* +0x04: S5_MOD_ABI_VERSION */
    uint8_t                loaded;           /* +0x08: 1 if S5_MOD.BIN loaded & initialized */
    uint8_t                probed;           /* +0x09: 1 once boot SD probe ran */
    uint8_t                load_err;         /* +0x0A: 0=ok, 1=not_found, 2=bad_hdr, 3=bad_crc, 4=io_err, 5=safe_mode */
    uint8_t                drive_idx;        /* +0x0B: 0='A', 1='B' */
    uint32_t               mod_size;         /* +0x0C: loaded payload_size */
    uint32_t               mod_crc32;        /* +0x10: verified IEEE CRC32 */
    s5_on_key_fn           on_key;           /* +0x14 */
    s5_on_egl_swap_fn      on_egl_swap;      /* +0x18 */
    s5_on_setup_menu_fn    on_setup_menu;    /* +0x1C: return 1 if handled, 0 for stock fallback */
    s5_on_fn_lut_fn        on_fn_lut;        /* +0x20: return 1 if handled, 0 for stock fallback */
    s5_on_lv_style_gate_fn on_lv_style_gate; /* +0x24 */
    s5_on_jpeg_image_fn    on_jpeg_image;    /* +0x28 */
    s5_on_ui_event_fn      on_ui_event;      /* +0x2C: 1 consumes event, 0 passes through */
    uint8_t                safe_mode;        /* +0x30: 1 if boot-loop breaker tripped */
    uint8_t                base_variant;     /* +0x31: mirrored from S5BaseIdentity.variant */
    uint16_t               base_ver_u16;     /* +0x32: (major<<8)|minor e.g. 0x0101 = v1.1 */
    s5_on_rear_touch_fn    on_rear_touch;    /* +0x34: 1 consumes & releases packet, 0 passes to stock */
    s5_on_raw_input_fn     on_raw_input;     /* +0x38: optional lightweight raw-input observer */
    s5_on_setup_menu_fn    reserved_fav_unused; /* +0x3C: reserved (Fav Menu removed) */
} S5ModTable;

_Static_assert(sizeof(S5ModTable) <= 0x40, "Dispatch table overlaps loader lock");
_Static_assert(__builtin_offsetof(S5ModTable, on_rear_touch) == 0x34, "on_rear_touch offset mismatch");
_Static_assert(__builtin_offsetof(S5ModTable, on_raw_input)  == 0x38, "on_raw_input offset mismatch");
_Static_assert(__builtin_offsetof(S5ModTable, reserved_fav_unused) == 0x3C, "reserved_fav_unused offset mismatch");

/* Resident telemetry @ 0x070FC050 (64 bytes, right before S5BaseIdentity @ 0x070FC090) */
typedef struct {
    uint32_t raw_input_hits;
    uint32_t phys_key_hits;
    uint32_t key_hits;
    uint32_t setup_hits;
    uint32_t fn_lut_hits;
    uint32_t egl_swap_hits;
    uint32_t boot_fail_count;
    uint8_t  safe_mode_active;
    uint8_t  last_load_err;
    uint16_t abi_ver;
    uint32_t rear_touch_hits;
} S5LoaderTelem;

_Static_assert(sizeof(S5LoaderTelem) <= 0x40, "Loader telemetry overlaps BaseIdentity");

/* Boot-loop circuit breaker @ 0x07203000 (2 consecutive entry faults -> Safe Mode) */
typedef struct {
    uint32_t magic;       /* S5_BOOT_GUARD_MAGIC */
    uint32_t last_crc32;  /* CRC32 of S5_MOD.BIN under guard */
    uint8_t  in_progress; /* 1 while entry() is executing */
    uint8_t  fail_count;  /* consecutive incomplete entries */
    uint8_t  safe_mode;   /* 1 once tripped */
    uint8_t  reserved;
} S5BootGuard;

/* 32-byte header at offset 0 of A:\S5_MOD.BIN / B:\S5_MOD.BIN */
typedef struct {
    uint32_t magic;        /* S5_MOD_HDR_MAGIC ("S5MD") */
    uint32_t abi_version;  /* S5_MOD_ABI_VERSION; base and SD module must match */
    uint32_t load_addr;    /* must equal S5_MOD_LOAD_ADDR (0x07100000) */
    uint32_t entry_addr;   /* Thumb address (|1) of s5_mod_main(S5ModTable *tbl) */
    uint32_t payload_size; /* bytes immediately following this 32B header */
    uint32_t bss_size;     /* bytes to zero at load_addr + payload_size */
    uint32_t crc32;        /* IEEE 802.3 CRC32 over payload[0..payload_size) */
    uint32_t flags;        /* [15:0]=core_ver_packed (0x0110), [31:16]=reserved */
} S5ModHeader;

typedef void (*s5_mod_entry_fn)(volatile S5ModTable *tbl);

/* ---- Independent Multi-File Plugin ABI (A:\S5_MODS\*.S5P) ---- */
#define S5_PLUGIN_COUNT 8u

#define S5_PID_VIDEO    0u /* S5_VID.S5P   @ 0x07150000 (96 KB)  */
#define S5_PID_AF       1u /* S5_AF.S5P    @ 0x07168000 (64 KB)  */
#define S5_PID_PHOTO    2u /* S5_PHOTO.S5P @ 0x07178000 (80 KB)  */
#define S5_PID_COLOR    3u /* S5_COLOR.S5P @ 0x0718C000 (112 KB) */
#define S5_PID_LIVE     4u /* S5_LIVE.S5P  @ 0x071A8000 (80 KB)  */
#define S5_PID_FLASH    5u /* S5_FLASH.S5P @ 0x071BC000 (64 KB)  */
#define S5_PID_MONITOR  6u /* S5_MON.S5P   @ 0x071CC000 (80 KB)  */
#define S5_PID_SYSTEM   7u /* S5_SYS.S5P   @ 0x071E0000 (96 KB)  */

#define S5_PSLOT_VIDEO_ADDR    0x07150000u
#define S5_PSLOT_VIDEO_SIZE    0x00018000u
#define S5_PSLOT_AF_ADDR       0x07168000u
#define S5_PSLOT_AF_SIZE       0x00010000u
#define S5_PSLOT_PHOTO_ADDR    0x07178000u
#define S5_PSLOT_PHOTO_SIZE    0x00014000u
#define S5_PSLOT_COLOR_ADDR    0x0718C000u
#define S5_PSLOT_COLOR_SIZE    0x0001C000u
#define S5_PSLOT_LIVE_ADDR     0x071A8000u
#define S5_PSLOT_LIVE_SIZE     0x00014000u
#define S5_PSLOT_FLASH_ADDR    0x071BC000u
#define S5_PSLOT_FLASH_SIZE    0x00010000u
#define S5_PSLOT_MONITOR_ADDR  0x071CC000u
#define S5_PSLOT_MONITOR_SIZE  0x00014000u
#define S5_PSLOT_SYSTEM_ADDR   0x071E0000u
#define S5_PSLOT_SYSTEM_SIZE   0x00018000u

/* Plugin runtime status codes (transparent feedback, zero black-box) */
#define S5_PSTAT_NOT_LOADED     0u /* .S5P file missing or disabled */
#define S5_PSTAT_IDLE_OFF       1u /* Loaded, all features currently OFF */
#define S5_PSTAT_ACTIVE         2u /* Loaded & actively patched/running */
#define S5_PSTAT_WAITING        3u /* Enabled, waiting for trigger condition (e.g. still mode / flash / SD mount) */
#define S5_PSTAT_CONFLICT_PAUSE 4u /* Paused due to mutual exclusion with another feature */
#define S5_PSTAT_LOAD_ERROR     5u /* Header/CRC/slot validation or INIT failed */

/* 64-byte header at offset 0 of each A:\S5_MODS\*.S5P */
typedef struct {
    uint32_t magic;        /* +0x00: S5_PLUGIN_HDR_MAGIC ("S5P1") */
    uint32_t abi_version;  /* +0x04: S5_MOD_ABI_VERSION (4) */
    uint32_t plugin_id;    /* +0x08: S5_PID_* (0..7) */
    uint32_t version_u32;  /* +0x0C: (major<<16)|(minor<<8)|patch (0x00010100 = v1.1.0) */
    uint32_t load_addr;    /* +0x10: exact slot address S5_PSLOT_*_ADDR */
    uint32_t slot_max_size;/* +0x14: max slot size */
    uint32_t entry_addr;   /* +0x18: Thumb entry (|1) of s5_plugin_entry(const S5CoreApi *api, uint32_t cmd, void *arg) */
    uint32_t payload_size; /* +0x1C: payload bytes after 64B header */
    uint32_t bss_size;     /* +0x20: bss bytes to zero after payload */
    uint32_t crc32;        /* +0x24: IEEE CRC32 over payload[0..payload_size) */
    char     short_name[16];/* +0x28: e.g. "S5_VID.S5P" */
    uint32_t flags;        /* +0x38: bit0=requires_reboot_note, etc. */
    uint32_t reserved;     /* +0x3C */
} S5PluginHeader;

_Static_assert(sizeof(S5PluginHeader) == 64, "S5PluginHeader must be 64 bytes");

/* Plugin entry commands */
#define S5_PCMD_INIT           1u /* arg = CcState* (register/probe only, respect default-all-off; >0 = ready) */
#define S5_PCMD_APPLY          2u /* arg = CcState* (apply or rollback according to state fields) */
#define S5_PCMD_UNLOAD         3u /* arg = CcState* (rollback all hooks & restore stock) */
#define S5_PCMD_TICK           4u /* arg = CcState* (lightweight periodic / raw-input / frame tick) */
#define S5_PCMD_QUERY          5u /* arg = S5PluginLiveInfo* (fill honest live telemetry) */
#define S5_PCMD_CUSTOM         6u /* arg = plugin-specific action struct */

typedef struct {
    uint8_t  loaded;       /* 1 if binary verified and INIT succeeded */
    uint8_t  enabled;      /* 1 if enabled in plugin_enable_mask */
    uint8_t  state_code;   /* S5_PSTAT_* */
    uint8_t  reason_code;  /* 0=none, 1=mut_excl, 2=wait_still_mode, 3=wait_pb1, 4=crc_err, 5=missing_file, 6=hss_warn, 7=wait_card, 8=init_failed */
    uint32_t version_u32;  /* from S5PluginHeader */
    uint32_t payload_bytes;/* binary payload + bss size */
    uint32_t hit_count;    /* real runtime hits (e.g., skips, af clamps, live wraps, lut bakes) */
    uint32_t aux0;         /* plugin-specific metric 0 */
    uint32_t aux1;         /* plugin-specific metric 1 */
    uint32_t aux2;         /* plugin-specific metric 2 */
    char     filename[16]; /* e.g. "S5_VID.S5P" */
} S5PluginLiveInfo;

/* ---- Unified Photo CDU Pipeline ABI (100% binary-compatible with Luminol s5_photo_abi.h) ---- */
typedef int32_t S5PhotoHandle;

#define S5_PHOTO_INVALID_HANDLE      (-1)
#define S5_PHOTO_MAX_EFFECTS         8u
#define S5_PHOTO_MAX_SLICES          8u
#define S5_PHOTO_EXIF_NOTE_MAX       48u
#define S5_PHOTO_EXIF_SW_MAX         64u

#define S5_PHOTO_FLAG_DECIMATED_NV16 (1u << 0)
#define S5_PHOTO_FLAG_NV12           (1u << 1)
#define S5_PHOTO_FLAG_NO_DAG_SERIAL  (1u << 2)
#define S5_PHOTO_FLAG_96MP_JPEG      (1u << 3)
#define S5_PHOTO_FLAG_HIGHRES_JPEG   (1u << 4)

enum {
    S5_PHOTO_ACT_BAKE_FULL      = 2u,
    S5_PHOTO_ACT_BAKE_EST       = 3u,
    S5_PHOTO_ACT_BAKE_REMAINDER = 4u,
};

typedef struct {
    uint32_t y_va;
    uint32_t c_va;
    uint32_t h;
    uint32_t ys;
    uint32_t cs;
    uint32_t dith_mul;
    uint32_t dith_add;
    uint32_t phys_row0;
    uint32_t phys_step;
} S5PhotoSlice;

typedef struct S5PhotoPass S5PhotoPass;
typedef void (*s5_photo_set_exif_fn)(S5PhotoPass *pass, const char *note);

struct S5PhotoPass {
    uint32_t     y_va;
    uint32_t     c_va;
    uint32_t     y_phys;
    uint32_t     c_phys;
    uint32_t     w;
    uint32_t     h;
    uint32_t     raw_h;
    uint32_t     phys_h;
    uint32_t     y_stride;
    uint32_t     c_stride;
    uint32_t     row_span;

    uint8_t      ch;
    uint8_t      site;
    uint8_t      is_nv16;
    uint8_t      is_est;
    uint8_t      decimated;
    uint8_t      est_k;
    uint8_t      y_cached;
    uint8_t      c_cached;
    uint8_t      photo_style;
    uint8_t      action;
    uint8_t      skip_step;
    uint8_t      slice_count;
    S5PhotoSlice slices[S5_PHOTO_MAX_SLICES];

    uint8_t      modified;
    uint8_t      touched_partial;
    uint8_t      extended_geometry;
    uint8_t      pad;

    s5_photo_set_exif_fn set_exif;
    int32_t              _slot;
};

typedef void (*s5_photo_process_fn)(void *ctx, S5PhotoPass *pass);
typedef void (*s5_photo_exif_fn)(void *ctx, char *out_note, uint32_t cap);

typedef struct {
    uint32_t            plugin_fourcc;
    uint32_t            flags;
    uint16_t            min_w;
    uint16_t            min_h;
    void               *ctx;
    s5_photo_process_fn process;
    s5_photo_exif_fn    on_exif;
} S5PhotoEffectSpec;

/* Stable API table exported by Core (S5_MOD.BIN) to all independent .S5P plugins */
typedef struct S5CoreApi {
    uint32_t abi_version;
    int      (*addr_is_redline)(uint32_t va, uint32_t bytes);
    int      (*hook_patch_bytes)(uint8_t mod_id, uint32_t va, const uint8_t *bytes, uint8_t len);
    int      (*hook_patch_u16)(uint8_t mod_id, uint32_t va, uint16_t val);
    int      (*hook_patch_u32)(uint8_t mod_id, uint32_t va, uint32_t val);
    int      (*hook_patch_bl)(uint8_t mod_id, uint32_t src_va, uint32_t dst_va);
    int      (*hook_patch_bw)(uint8_t mod_id, uint32_t src_va, uint32_t dst_va);
    uint32_t (*hook_rollback_module)(uint8_t mod_id);
    int      (*cas_eeprom_u32)(uint32_t va, uint32_t clear_mask, uint32_t set_mask);
    void     (*dcache_clean_inv)(uint32_t addr, uint32_t bytes);
    void     (*sync_icache)(uint32_t addr, uint32_t bytes);
    void    *(*heap_alloc)(uint32_t bytes, uint32_t align);
    void     (*heap_reset)(void);
    int      (*fs_read_file)(const char *path, uint8_t *dst, uint32_t max_len, uint32_t *out_len);
    int      (*fs_write_file)(const char *path, const uint8_t *src, uint32_t len);
    void     (*report_status)(uint32_t plugin_id, uint8_t state_code, uint8_t reason_code,
                              uint32_t hits, uint32_t aux0, uint32_t aux1, uint32_t aux2);
    volatile S5ModTable *mod_table;
    void    *cc_state;
    /* v1.2.0 appended fields (backward-compatible with ABI v4 .S5P plugins!) */
    void    *ext_state;          /* S5V12ExtState* @ 0x071FD000 */
    void    (*dcache_inv_only)(uint32_t addr, uint32_t bytes);
    void    (*heap_free)(void *ptr);
    void    (*diag_log)(const char *msg);
    int     (*diag_is_enabled)(void);
    int     (*fs_unlink)(const char *path);
    int     (*fs_dir_list)(const char *dir_path, int (*cb)(const void *entry, void *ctx), void *ctx);
    uint32_t core_fingerprint;   /* S5_CORE_FINGERPRINT */
    uint32_t base_fingerprint;   /* S5_BASE_FINGERPRINT */
    /* v1.2.1 unified Photo CDU pipeline API (appended, ABI v4 compatible) */
    S5PhotoHandle (*photo_register)(const S5PhotoEffectSpec *spec);
    int           (*photo_unregister)(S5PhotoHandle h);
    int           (*photo_set_active)(S5PhotoHandle h, int active);
    void          (*photo_notify_cfg_changed)(S5PhotoHandle h);
    uint32_t      (*photo_get_dag_stats)(uint32_t *out_refcount);
} S5CoreApi;

typedef int (*s5_plugin_entry_fn)(const S5CoreApi *api, uint32_t cmd, void *arg);

/* v1.2.0 extended runtime/persistent state @ S5_V12_EXT_STATE_BASE (0x071FD000).
 * Keeps legacy CcDiskCfg v6 (128 B) 100% byte-identical while persisting all v1.2.0
 * features cleanly via A:\S5_UD_A.BIN / B.BIN (KV3) under namespace "__core__". */
#define S5_V12_EXT_MAGIC  0x32315635u /* "5V12" */
typedef struct {
    uint32_t magic;
    uint8_t  lidar_en;            /* 0=off, 1=DJI Focus Pro LiDAR DC-S5D shadow unlock */
    uint8_t  lidar_osd_en;        /* 0=off, 1=AF-ON+dial toast/HUD */
    int16_t  lidar_offset;        /* signed -1000..+1000 distance offset calibration */
    uint32_t lidar_pkt_hits;      /* real 0x03010031 packet counter */
    uint32_t lidar_pkt_errs;      /* error counter */
    uint32_t lidar_last_raw;      /* last raw LiDAR distance */
    uint32_t lidar_last_adj;      /* last adjusted distance */

    uint8_t  mfasst_en;           /* 0=off, 1=half-shutter auto MF magnify assist */
    uint8_t  mfasst_mf_gate;      /* 0=any, 1=require MF mode [0x08CC1818]==2 (0x08CC84E2 was LCD flip!) */
    uint8_t  aria_log_en;         /* 0=off, 1=experimental ARIA LogC3 V-Log 30-word curve */
    uint8_t  lut_follow_style;    /* 0=off, 1=follow Photo Style binding */
    uint8_t  lut_fav_only;        /* 0=All page, 1=Favorites page inside LUT quick bar */
    uint8_t  lut_max_cap_hi;      /* 0=100, 1=256, 2=512 SD LUT catalog cap */
    uint8_t  hdrgm_ev;            /* 0=off, 1=+2EV, 2=+3EV, 3=+4EV [EXPERIMENTAL] */
    uint8_t  wm_mode;             /* 0=off, 1=white, 2=black, 3=sig-white, 4=cinema, 5=amber-date */
    uint8_t  wm_half_frame;       /* 0=off, 1=half-frame dual-shot stitch */
    uint8_t  wm_pose_auto;        /* 0=off, 1=0x08B18D94 accelerometer pose auto-rotate */
    uint8_t  flash_fn2_preview;   /* 0=off, 1=Fn2 flash ambient preview (opt-in!) */
    uint8_t  cleansd_priv;        /* 0=DCIM only, 1=DCIM+PRIVATE/AVCHD */
    uint8_t  cleansd_skip_lock;   /* 1=skip RDONLY protected files (default 1) */
    uint8_t  debug_log_en;        /* 0=off (default, zero overhead), 1=A:\S5_DK.LOG */
    uint8_t  ui_lang;             /* 0=auto(camera SC/TC->ZH, else EN), 1=zh, 2=en */
    uint8_t  s5d_detected;        /* 1 if 0x062B5C00 == 2 (DC-S5D hardware) */
    uint8_t  flare_mode;          /* 0=off, 1..6 optical flare/halation (optional plugin) */
    uint8_t  pbbatch_en;          /* 0=off, 1=range/multi-delete shift-select */
    uint8_t  synchro_lock_rec;    /* 1=auto-lock Synchro Scan during recording */
    uint8_t  gyro_orient_idx;     /* default 6 ("Zxy") */
    uint8_t  dirty;               /* 1 if KV flush needed */
    uint8_t  pad[3];
    uint32_t s5p3_loaded_cnt;     /* loaded Luminol S5P3 plugins */
    uint32_t s5p3_arena_used;     /* used bytes in Arena 0 + Arena 2 */
    uint32_t base_fp;             /* S5_BASE_FINGERPRINT */
    uint32_t core_fp;             /* S5_CORE_FINGERPRINT */
    uint32_t ui_frame_us;         /* last dirty menu frame time (simulated/tick) */
    uint32_t ui_dirty_strips;     /* last dirty strip count */
    uint32_t ui_idle_skips;       /* idle frames skipped with zero rasterization */
    uint32_t cleansd_deleted;     /* last cleansd run count */
    uint32_t af_filt_hits;        /* One-Euro / ByteTrack-lite filter hits */
    uint32_t af_lidar_assists;    /* LiDAR distance prior assists */
    /* v1.2.0 optional AFTUNE.S5P bridge */
    uint8_t  af_tune_active;      /* 0=built-in defaults (0.45), 1=AFTUNE override active */
    uint8_t  af_tune_conf_lvl;    /* 0=sensitive(0.35), 1=std(0.45), 2=strict(0.55) */
    uint8_t  af_tune_smooth_lvl;  /* 0=snappy, 1=balanced, 2=cinema-smooth */
    uint8_t  af_tune_vote_lvl;    /* 0=2-vote fast, 1=3-vote std, 2=4-vote steady */
    /* v1.2.1 Core Photo CDU pipeline live telemetry (replaces 18B reserved_fav, 4B aligned) */
    uint32_t cdu_baked_cnt;
    uint32_t cdu_est_cnt;
    uint32_t cdu_dag_edges;
    uint8_t  cdu_mounted;
    uint8_t  cdu_last_skip_reason;
    uint8_t  reserved_fav[4];
} S5V12ExtState;

_Static_assert(sizeof(S5V12ExtState) <= 0x100u, "S5V12ExtState fits in 256B");

#endif /* S5_MOD_ABI_H */
