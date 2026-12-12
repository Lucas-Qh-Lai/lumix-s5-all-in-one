#ifndef MOD_NET_H
#define MOD_NET_H

#include <stdint.h>
#include <stddef.h>
#include "mod_hook.h"
#include "lumixlab/s5_plugin_abi.h"

/* Core integration callbacks provided by src/control_center.c */
typedef void (*mod_net_heartbeat_cb)(uint32_t dt_ms);
typedef void (*mod_net_void_cb)(void);

void mod_net_set_callbacks(mod_net_heartbeat_cb on_hb,
                           mod_net_void_cb on_pwr_off,
                           mod_net_void_cb on_lut_changed,
                           int (*ui_is_open_fn)(void),
                           void (*ui_invalidate_fn)(void));

void mod_net_init(void);
void mod_net_prepare_shutdown(void);
void mod_net_shutdown(void);
void mod_net_ensure_sys_hooks(void);
void mod_net_release_sys_hooks(void);

int  mod_net_set_enabled(int enable);
int  mod_net_is_enabled(void);
int  mod_net_get_status(S5NetStatus *out);
int  mod_net_poll(void);
int  mod_net_wifi_ctrl(const S5NetWifiCtrlReq *req);

int  mod_bt_set_enabled(int enable, uint32_t flags);
int  mod_bt_get_status(S5BtStatus *out);

const S5CoreApi *mod_net_get_core_api(void);
void mod_net_notify_ui_dirty(void);
void mod_net_notify_lut_changed(void);

/* Shared FS/Dir helpers */
int  mod_fs_open(const char *path, uint32_t flags, uint32_t *out_fd);
uint32_t mod_fs_read(uint32_t fd, void *dst, uint32_t len);
int  mod_fs_write(uint32_t fd, const void *data, uint32_t len);
int  mod_fs_seek(uint32_t fd, int32_t offset, uint32_t whence);
void mod_fs_close(uint32_t fd);
int  mod_fs_dir_list(const char *dir_path, s5_dir_cb cb, void *ctx);

/* Large DRAM allocator (Bank-0 Slab + 07_postboot3 Tail Fallback, zero collision with MBG3) */
void *mod_large_alloc(uint32_t size, uint32_t align);
void  mod_large_free(void *ptr);

/* Freestanding memcpy/memset used across S5_MOD.BIN */
void *memcpy(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);

#endif /* MOD_NET_H */
