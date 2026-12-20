#ifndef S5_P3_ABI_H
#define S5_P3_ABI_H

#include <stdint.h>

/* ============================================================================
 * Luminol Relocatable Plugin ABI v3 ("S5P3") Bidirectional Interop Header
 *
 * Byte-exact subset of LumiMod/Luminol sdk/include/s5_plugin_abi.h (ABI 3.x)
 * so:
 *   1. Community Luminol pure-integer .s5p plugins drop directly into A:\MODS\
 *      and run unmodified inside lumix-s5-all-in-one v1.2.0!
 *   2. Our standalone official .s5p packages (dist/MODS/ s5p files) load cleanly
 *      inside BOTH lumix-s5-all-in-one v1.2.0 AND vanilla LumiMod/Luminol!
 *
 * Zero VFP/NEON required in Core or official plugins; community plugins with
 * S5_PLG_FLAG_ALLOW_NEON run natively on Cortex-A7 hardware (informational).
 * ============================================================================ */

#define S5P3_HDR_MAGIC        0x33503553u  /* "S5P3" */
#define S5P3_DESC_MAGIC       0x33443553u  /* "S5D3" */
#define S5P3_ABI_MAJOR        3u
#define S5P3_ABI_MINOR        1u
#define S5P3_VER_MAGIC        0x52563553u  /* "S5VR" */

#define S5P3_MAX_COUNT        24u
#define S5P3_CATALOG_MAX      32u
#define S5P3_NAME_MAX         32u
#define S5P3_MAX_RELOCS       4096u
#define S5P3_LEDGER_MAGIC     0x474C5053u  /* "SPLG" */

/* Service FourCC IDs (byte-exact with LumiMod/Luminol s5_service_abi.h) */
#define S5P3_SVC_SYS          0x33535953u  /* "SYS3" */
#define S5P3_SVC_SCHED        0x33484353u  /* "SCH3" */
#define S5P3_SVC_HOOK         0x334B4F48u  /* "HOK3" */
#define S5P3_SVC_HEAP         0x33504548u  /* "HEP3" */
#define S5P3_SVC_FS           0x20335346u  /* "FS3 " */
#define S5P3_SVC_KV           0x2033564Bu  /* "KV3 " */
#define S5P3_SVC_UI           0x20334955u  /* "UI3 " */
#define S5P3_SVC_KEY          0x3359454Bu  /* "KEY3" */
#define S5P3_SVC_PHOTO        0x334F4850u  /* "PHO3" */

/* Load status codes */
#define S5P3_OK               0u
#define S5P3_ERR_OPEN         1u
#define S5P3_ERR_HDR          2u
#define S5P3_ERR_CRC          3u
#define S5P3_ERR_OOM          4u
#define S5P3_ERR_RELOC        5u
#define S5P3_ERR_INIT         6u
#define S5P3_UNLOADED         7u
#define S5P3_QUIESCING        8u
#define S5P3_ERR_VER          9u

/* Hook error codes */
#define S5P3_HOOK_OK          (0)
#define S5P3_HOOK_ERR_INVAL   (-1)
#define S5P3_HOOK_ERR_PROT    (-2)
#define S5P3_HOOK_ERR_NOT_BL  (-3)
#define S5P3_HOOK_ERR_RANGE   (-4)
#define S5P3_HOOK_ERR_UNSAFE  (-5)
#define S5P3_HOOK_ERR_FULL    (-6)
#define S5P3_HOOK_ERR_CONF    (-7)

/* Deinit reasons */
typedef enum {
    S5P3_DEINIT_UNLOAD    = 0u,
    S5P3_DEINIT_POWER_OFF = 1u,
} s5p3_deinit_reason_t;

/* Standard 32-byte S5P3 header (plus optional PR#141 48-byte extended header) */
typedef struct {
    uint32_t magic;        /* +0x00: "S5P3" */
    uint32_t abi_major;    /* +0x04: 3 */
    uint32_t entry_off;    /* +0x08: Thumb offset from load_base (|1) */
    uint32_t payload_size; /* +0x0C: 4B-aligned progbits size */
    uint32_t bss_size;     /* +0x10: zero-init bytes after payload */
    uint32_t reloc_count;  /* +0x14: uint32_t R_ARM_ABS32 offsets after payload */
    uint32_t crc32;        /* +0x18: IEEE CRC32 over payload || relocs */
    uint32_t flags;        /* +0x1C: bit0=ext48_hdr (optional) or 0 */
} S5P3Header;

_Static_assert(sizeof(S5P3Header) == 32u, "S5P3Header must be 32 bytes");

/* Optional PR #141 48-byte header check */
typedef struct {
    S5P3Header base;
    uint32_t   ver_magic;        /* "S5VR" */
    uint32_t   req_base_version; /* 0 = any */
    uint32_t   req_core_version; /* 0 = any */
    uint32_t   reserved;
} S5P3Header48;

_Static_assert(sizeof(S5P3Header48) == 48u, "S5P3Header48 must be 48 bytes");

typedef struct S5P3Ctx {
    uint32_t    abi_major;
    uint32_t    abi_minor;
    int32_t     plugin_slot;
    const char *plugin_name;
    const void *(*query_service)(uint32_t fourcc, uint32_t min_ver);
    int         (*register_service)(uint32_t fourcc, uint32_t ver, const void *vtable);
    int         (*unregister_service)(uint32_t fourcc);
} S5P3Ctx;

typedef struct S5P3Desc {
    uint32_t    magic;     /* "S5D3" */
    uint32_t    abi_major; /* 3 */
    const char *name;
    uint32_t    flags;
    int  (*on_register)(const S5P3Ctx *ctx);
    void (*on_config_ready)(const S5P3Ctx *ctx);
    void (*on_deinit)(const S5P3Ctx *ctx, s5p3_deinit_reason_t reason);
} S5P3Desc;

typedef const S5P3Desc *(*s5p3_entry_fn)(void);

/* --- Shared ABI value types (byte-exact with Luminol) --- */
typedef int32_t S5P3Handle;
#define S5P3_INVALID_HANDLE (-1)

typedef struct {
    char     name[64];
    uint64_t size;
    uint32_t attr;
    uint16_t year, month, day, hour, minute, second;
} S5P3DirEntry;

typedef int (*s5p3_dir_cb)(const S5P3DirEntry *entry, void *ctx);
typedef void (*s5p3_timer_cb)(void *ctx, uint32_t now_ms);
typedef void (*s5p3_job_cb)(void *ctx);

typedef struct {
    uint32_t active_timers, pending_jobs, timers_fired, jobs_run, budget_yields, last_tick_ms;
} S5P3SchedStats;

typedef struct {
    uint32_t backend, pool_base, pool_size, used_bytes, free_bytes, largest_free;
    uint32_t alloc_count, peak_used_bytes, official_handle, warm_reclaims;
} S5P3HeapStats;

/* UI item descriptor (matches Luminol S5UiItemSpec exactly!) */
typedef struct S5P3UiItemSpec {
    uint32_t           plugin_fourcc;
    uint16_t           item_id;
    uint8_t            kind; /* 0=TOGGLE,1=ENUM,2=INT,3=ACTION,4=SUBPAGE,5=INFO */
    uint8_t            flags;
    const char        *label;
    const char *const *enum_labels;
    uint8_t            enum_count;
    uint8_t            reserved[3];
    int16_t            int_min, int_max, int_step, int_fast_step;
    const char        *int_unit;
    S5P3Handle         target_page;
    uint16_t           refresh_ms;
    uint16_t           reserved2;
    void              *ctx;
    int32_t          (*get_val)(void *ctx);
    void             (*set_val)(void *ctx, int32_t new_val);
    void             (*on_action)(void *ctx);
    void             (*format_val)(void *ctx, char *buf, uint32_t max_len);
    int              (*is_visible)(void *ctx);
} S5P3UiItemSpec;

typedef struct S5P3UiHudSpec {
    uint32_t    plugin_fourcc;
    const char *name;
    uint16_t    refresh_ms;
    uint16_t    reserved;
    void       *ctx;
    void      (*on_render)(void *ctx, int32_t surf_w, int32_t surf_h);
    int       (*on_key)(void *ctx, uint32_t key);
} S5P3UiHudSpec;

typedef struct S5P3UiDialogSpec {
    const char *title, *message, *btn_left, *btn_right;
    uint8_t     default_btn;
    uint8_t     reserved[3];
    void       *ctx;
    void      (*on_result)(void *ctx, int32_t btn_idx);
} S5P3UiDialogSpec;

typedef struct {
    const char *key;
    uint8_t     lang_id;
    uint8_t     pad[3];
    const char *text;
} S5P3TrEntry;

/* Key service event types */
typedef struct {
    uint32_t scope_mask;
    uint16_t screen_id;
    uint8_t  disp_mode;
    uint8_t  is_live_shooting;
} S5P3ScreenState;

typedef struct {
    uint32_t    id;
    uint8_t     bank, ui_key;
    uint16_t    pad;
    uint32_t    mask, fw_lv_va;
    const char *name, *label;
} S5P3KeyDesc;

typedef struct {
    uint32_t key_id, ui_key, ev_flags, screen_mask;
    uint16_t screen_id;
    uint8_t  disp_mode, pad;
    uint32_t b0_held, b0_trig, b0_rep, b0_rel;
    uint32_t b1_held, b1_trig, b1_rep, b1_rel;
    uint32_t b2_held, b2_trig, b2_rep, b2_rel;
    uint32_t touch_ev;
    int8_t   ctrl_dial_delta, front_dial_delta, rear_dial_delta;
    uint8_t  mode_dial, drive_dial, focus_lever, fn_lever, pad2;
    uint16_t hold_ms, pad3;
} S5P3KeyEvent;

typedef int (*s5p3_key_cb)(void *ctx, const S5P3KeyEvent *ev);

typedef struct {
    uint32_t    plugin_fourcc, key_id, scope_mask, ev_mask;
    int8_t      priority;
    uint8_t     pad[3];
    uint32_t    b0_mask, b1_mask, b2_mask;
    void       *ctx;
    s5p3_key_cb on_key;
    uint32_t    hold_key_id;
    uint16_t    long_press_ms, pad2;
} S5P3KeyHookSpec;

typedef struct {
    uint32_t    plugin_fourcc;
    uint16_t    action_id, long_press_ms;
    const char *label;
    uint32_t    default_key_id, default_hold_id, scope_mask, ev_mask;
    int8_t      priority;
    uint8_t     pad[3];
    void       *ctx;
    s5p3_key_cb on_action;
} S5P3KeyActionSpec;

typedef struct {
    uint32_t plugin_fourcc;
    uint16_t action_id;
    uint8_t  has_conflict, pad;
    uint32_t key_id, hold_key_id, default_key_id, default_hold_id, scope_mask;
} S5P3KeyBindingInfo;

typedef struct {
    uint32_t key_id, ui_key, mask, hold_key_id;
    uint16_t screen_id;
    uint8_t  bank, disp_mode;
} S5P3KeyCaptureInfo;

/* Named Service Tables (exact field ordering matching Luminol s5_service_abi.h) */
typedef struct {
    uint32_t version, struct_size;
    void     (*dcache_clean)(uint32_t addr, uint32_t bytes);
    void     (*dcache_clean_inv)(uint32_t addr, uint32_t bytes);
    void     (*icache_sync_smp)(uint32_t addr, uint32_t bytes);
    void     (*yield_ms)(uint32_t ms);
    uint32_t (*tick_ms)(void);
    void     (*log_str)(const char *msg);
    void     (*trace_push)(char tag);
    void     (*fw_sha256)(const void *data, uint32_t len, uint8_t *out32);
    void     (*hw_cold_reboot)(void);
    int      (*log_is_enabled)(void);
    int      (*log_flush)(void);
} S5P3SysSvc;

typedef struct {
    uint32_t   version, struct_size;
    S5P3Handle (*add_timer)(uint32_t interval_ms, s5p3_timer_cb cb, void *ctx);
    int        (*del_timer)(S5P3Handle h);
    int        (*set_timer_enabled)(S5P3Handle h, int enabled);
    int        (*post_deferred)(uint32_t delay_ms, uint8_t prio, s5p3_job_cb cb, void *ctx);
    void       (*get_stats)(S5P3SchedStats *out_stats);
} S5P3SchedSvc;

typedef struct {
    uint32_t version, struct_size;
    int      (*hook_bl)(uint32_t callsite, void *replacement, S5P3Handle *out_id, void **next_fn_slot);
    int      (*hook_inline)(uint32_t func_addr, void *replacement, S5P3Handle *out_id, void **next_fn_slot);
    int      (*hook_remove)(S5P3Handle id);
    uint32_t (*hook_active_count)(void);
} S5P3HookSvc;

typedef struct {
    uint32_t version, struct_size;
    void    *(*alloc)(uint32_t size, uint32_t align);
    void     (*free)(void *ptr);
    void     (*get_stats)(S5P3HeapStats *out_stats);
} S5P3HeapSvc;

typedef struct {
    uint32_t version, struct_size;
    int      (*read_all)(const char *path, void *dst, uint32_t max_len, uint32_t *out_read);
    int      (*write_all)(const char *path, const void *data, uint32_t len);
    int      (*open)(const char *path, uint32_t flags, uint32_t *out_fd);
    uint32_t (*read)(uint32_t fd, void *dst, uint32_t len);
    int      (*write)(uint32_t fd, const void *data, uint32_t len);
    int      (*seek)(uint32_t fd, int32_t offset, uint32_t whence);
    void     (*close)(uint32_t fd);
    int      (*dir_list)(const char *dir_path, s5p3_dir_cb cb, void *ctx);
    int      (*validate_83)(const char *path);
    int      (*unlink)(const char *path);
    int      (*file_exists)(const char *path);
    int      (*dir_exists)(const char *dir_path);
    int      (*size64)(uint32_t fd, uint64_t *out_size);
} S5P3FsSvc;

typedef struct {
    uint32_t    version, struct_size;
    S5P3Handle  (*open_self)(void);
    const char *(*mod_name)(S5P3Handle h);
    int         (*get_i32)(S5P3Handle h, const char *key, int32_t *out_val);
    int         (*set_i32)(S5P3Handle h, const char *key, int32_t val);
    int         (*get_u32)(S5P3Handle h, const char *key, uint32_t *out_val);
    int         (*set_u32)(S5P3Handle h, const char *key, uint32_t val);
    int         (*get_i64)(S5P3Handle h, const char *key, int64_t *out_val);
    int         (*set_i64)(S5P3Handle h, const char *key, int64_t val);
    int         (*get_str)(S5P3Handle h, const char *key, char *dst, uint32_t cap, uint32_t *out_len);
    int         (*set_str)(S5P3Handle h, const char *key, const char *str);
    int         (*get_blob)(S5P3Handle h, const char *key, void *dst, uint32_t cap, uint32_t *out_len);
    int         (*set_blob)(S5P3Handle h, const char *key, const void *src, uint32_t len);
    int         (*exists)(S5P3Handle h, const char *key, uint8_t *out_type, uint32_t *out_len);
    int         (*del)(S5P3Handle h, const char *key);
    int         (*clear_self)(S5P3Handle h);
    int         (*flush)(void);
} S5P3KvSvc;

typedef struct {
    uint32_t   version, struct_size;
    void       (*gfx_rect_rgba8)(int32_t x, int32_t y, int32_t w, int32_t h,
                                 uint8_t r, uint8_t g, uint8_t b, uint8_t a);
    void       (*gfx_fill_rrect)(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint32_t rgba8);
    void       (*gfx_draw_text)(int32_t x, int32_t y, uint8_t style, uint8_t color_id, const char *utf8);
    int32_t    (*gfx_measure_text)(uint8_t style, const char *utf8);
    uint32_t   (*fw_egl_query_surface)(uint32_t dpy, uint32_t surf, uint32_t attr, int32_t *val);
    void       (*fw_commit_ui)(void);
    S5P3Handle (*add_l1_tab)(const char *title, uint32_t plugin_fourcc);
    S5P3Handle (*add_l2_tab)(S5P3Handle l1_tab, const char *title);
    S5P3Handle (*create_page)(const char *title, uint32_t plugin_fourcc);
    S5P3Handle (*register_item)(S5P3Handle page, const S5P3UiItemSpec *spec);
    int        (*unregister_item)(S5P3Handle item);
    S5P3Handle (*register_hud)(const S5P3UiHudSpec *spec);
    int        (*set_hud_visible)(S5P3Handle hud, int visible);
    void       (*invalidate)(void);
    void       (*mark_cfg_dirty)(void);
    void       (*toast)(const char *utf8_msg, uint16_t duration_ms);
    int        (*show_dialog)(const S5P3UiDialogSpec *spec);
    void       (*close_dialog)(void);
    int        (*is_open)(void);
    void       (*open)(S5P3Handle page);
    void       (*close)(int save_cfg);
    uint8_t    (*get_lang)(void);
    uint8_t    (*get_lang_mode)(void);
    int        (*set_lang_mode)(uint8_t mode);
    int        (*register_translations)(const S5P3TrEntry *entries, uint32_t count);
    const char *(*tr)(const char *key);
} S5P3UiSvc;

typedef struct {
    uint32_t          version, struct_size;
    S5P3Handle        (*register_hook)(const S5P3KeyHookSpec *spec);
    int               (*unregister_hook)(S5P3Handle h);
    int               (*set_active)(S5P3Handle h, int active);
    uint32_t          (*get_screen_state)(S5P3ScreenState *out_state);
    const S5P3KeyDesc *(*get_desc)(uint32_t key_id);
    uint32_t          (*desc_count)(void);
    int               (*is_live_shooting_view)(void);
    S5P3Handle        (*register_action)(const S5P3KeyActionSpec *spec);
    int               (*unregister_action)(S5P3Handle action_h);
    int               (*action_set_binding)(S5P3Handle action_h, uint32_t key_id, uint32_t hold_key_id);
    int               (*action_get_binding)(S5P3Handle action_h, S5P3KeyBindingInfo *out_info);
    int               (*learn_start)(void (*cb)(void *, const S5P3KeyCaptureInfo *), void *ctx);
    void              (*learn_cancel)(void);
    int               (*get_last_capture)(S5P3KeyCaptureInfo *out_cap);
} S5P3KeySvc;

typedef struct {
    uint32_t   version, struct_size;
    S5P3Handle (*register_effect)(const void *spec);
    int        (*unregister_effect)(S5P3Handle h);
    int        (*set_active)(S5P3Handle h, int active);
    void       (*notify_cfg_changed)(S5P3Handle h);
    uint32_t   (*get_dag_stats)(uint32_t *out_refcount);
    int        (*set_exif)(S5P3Handle h, const char *note);
} S5P3PhotoSvc;

/* Observable S5P3 Runtime Ledger @ S5_P3_LEDGER_BASE (0x071FC000, <= 4 KiB) */
typedef struct {
    char     filename[16];
    char     mod_name[24];
    uint32_t load_base;
    uint32_t image_bytes;
    uint32_t crc32;
    uint8_t  status;    /* S5P3_OK .. S5P3_ERR_VER */
    uint8_t  enabled;   /* 1=enabled in LIST.TXT, 0=disabled (#) */
    uint8_t  arena_id;  /* 0=Arena0, 2=Arena2 */
    uint8_t  pad;
} S5P3SlotLedger;

typedef struct {
    uint32_t       magic;          /* S5P3_LEDGER_MAGIC */
    uint32_t       loaded_count;
    uint32_t       catalog_count;
    uint32_t       arena0_used;
    uint32_t       arena2_used;
    uint32_t       drive_idx;      /* 0='A', 1='B' */
    S5P3SlotLedger slots[S5P3_MAX_COUNT];
} S5P3Ledger;

_Static_assert(sizeof(S5P3Ledger) <= 0x1000u, "S5P3Ledger fits in 4 KiB");

/* Observable S5P3 Dynamic UI Registration Table (compact, zero malloc) */
#define S5P3_UI_MAX_ITEMS 32u
#define S5P3_UI_MAX_PAGES 12u
#define S5P3_UI_MAX_HUDS  8u

#endif /* S5_P3_ABI_H */
