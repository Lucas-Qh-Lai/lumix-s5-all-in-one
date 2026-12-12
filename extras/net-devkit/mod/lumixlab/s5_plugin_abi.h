#ifndef S5_PLUGIN_ABI_H
#define S5_PLUGIN_ABI_H

/* Adapter ABI bridging Luminol LUMIX Lab headers into lumix-s5-all-in-one S5_MOD.BIN */

#include <stdint.h>
#include "../s5_net_abi.h"
#include "../s5_bt_abi.h"

#ifndef S5_FOPEN_READ
#define S5_FOPEN_READ    0u
#define S5_FOPEN_WRITE   1u
#define S5_FOPEN_MKDIR   2u
#define S5_SEEK_SET      0u
#define S5_SEEK_CUR      1u
#define S5_SEEK_END      2u
#endif

#ifndef S5_DIR_NAME_MAX
#define S5_DIR_ATTR_RDONLY  0x01u
#define S5_DIR_ATTR_HIDDEN  0x02u
#define S5_DIR_ATTR_SYSTEM  0x04u
#define S5_DIR_ATTR_VOLUME  0x08u
#define S5_DIR_ATTR_DIR     0x10u
#define S5_DIR_ATTR_ARCHIVE 0x20u
#define S5_DIR_NAME_MAX     64u

typedef struct {
    char     name[S5_DIR_NAME_MAX];
    uint64_t size;
    uint32_t attr;
    uint16_t year;
    uint16_t month;
    uint16_t day;
    uint16_t hour;
    uint16_t minute;
    uint16_t second;
} S5DirEntry;

typedef int (*s5_dir_cb)(const S5DirEntry *entry, void *ctx);
#endif

/* Verified DC-S5 V2.90 09_postboot5.bin USB PTP Runtime Addresses & Messages */
#define S5_VA_PTP_MSG_CALLSITE        0x07F6943Eu
#define S5_PTP_MSG_CALLSITE_STOCK     0xF89BF018u /* bl 0x07F81578 (18 f0 9b f8) */
#define S5_VA_PTP_MSG_HANDLER         0x07F81578u
#define S5_VA_PTP_SEND_RESP           0x07F78ABCu
#define S5_VA_USB_GET_WORK_BUF        0x07F68F22u
#define S5_VA_USB_MAP_UNCACHED        0x07311CA8u
#define S5_VA_USB_DCACHE_CLEAN        0x07311CA4u
#define S5_VA_RTOS_POST_MSG           0x07748334u
#define S5_VA_PTP_CMD_HDR             0x0C2232C0u
#define S5_VA_PTP_RESP_HDR            0x0C2232E0u
#define S5_VA_PTP_TX_REQ              0x0C223320u
#define S5_VA_PTP_TX_CTX              0x0C223058u
#define S5_VA_PTP_RX_CTX              0x0C223080u

#define S5_PTP_MSG_CMD                0x0009C037u
#define S5_PTP_MSG_DATA_RX_A          0x0009C038u
#define S5_PTP_MSG_TX_DATA_IN         0x0009C039u
#define S5_PTP_MSG_TX_RESP            0x0009C03Au
#define S5_PTP_MSG_ARM_DATA_OUT       0x0009C03Bu
#define S5_PTP_MSG_DATA_RX_B          0x0009C03Cu
#define S5_PTP_MSG_DATA_DONE          0x0009C05Au
#define S5_PTP_MSG_RESP_DONE          0x0009C05Bu

#define S5_PTP_RC_OK                  0x2001u
#define S5_PTP_RC_GENERAL_ERROR       0x2002u
#define S5_PTP_RC_OP_NOT_SUPPORTED    0x2005u
#define S5_PTP_RC_OBJ_NOT_FOUND       0x2009u
#define S5_PTP_RC_STORE_FULL          0x200Cu
#define S5_PTP_RC_DEVICE_BUSY         0x2019u
#define S5_PTP_RC_INVALID_PARAM       0x201Du

typedef struct {
    uint32_t length;
    uint16_t type;     /* 1=Command, 2=Data, 3=Response */
    uint16_t opcode;
    uint32_t trans_id;
    uint32_t param[5];
} S5PtpHdr;

typedef struct {
    uint8_t  is_last;
    uint8_t  pad[3];
    uint32_t buf_va;
    uint32_t len;
} S5PtpXferReq;

typedef struct {
    uint8_t  is_last;
    uint8_t  pad[3];
#ifdef S5_HOST_TEST
    uintptr_t buf_va;
#else
    uint32_t  buf_va;
#endif
    uint32_t len;
} S5PtpRxInfo;

typedef struct {
    uint32_t w0;
    uint32_t w1;
    uint32_t msg_id;
    void    *param;
    uint32_t type;     /* 4 = valid PTP event */
} S5PtpMsg;

typedef struct S5CoreApi {
    uint32_t struct_size;
    /* Cache & RTOS primitives */
    void     (*dcache_clean)(uint32_t addr, uint32_t bytes);
    void     (*dcache_clean_inv)(uint32_t addr, uint32_t bytes);
    void     (*dcache_inval)(uint32_t addr, uint32_t bytes);
    void     (*icache_sync_smp)(uint32_t addr, uint32_t bytes);
    void     (*yield_ms)(uint32_t ms);
    /* Firmware hardware SHA-256 */
    void     (*fw_sha256)(const void *data, uint32_t len, uint8_t out32[32]);
    /* Streaming Filesystem & Directory Enumeration */
    int      (*file_open)(const char *path, uint32_t flags, uint32_t *out_fd);
    uint32_t (*file_read)(uint32_t fd, void *dst, uint32_t len);
    int      (*file_write)(uint32_t fd, const void *data, uint32_t len);
    int      (*file_seek)(uint32_t fd, int32_t offset, uint32_t whence);
    void     (*file_close)(uint32_t fd);
    int      (*dir_list)(const char *dir_path, s5_dir_cb cb, void *ctx);
    /* Dynamic Large DRAM Heap (Bank-0 Slab + PB3 Tail Fallback) */
    void    *(*heap_alloc)(uint32_t size, uint32_t align);
    void     (*heap_free)(void *ptr);
    /* Cross-CPU Network Transport */
    int      (*net_set_enabled)(int enable);
    int      (*net_is_enabled)(void);
    int      (*net_get_status)(S5NetStatus *out);
    int      (*net_poll)(void);
    int      (*net_tcp_listen)(uint16_t port, s5_net_accept_cb on_accept, s5_net_event_cb on_event, void *ctx);
    int      (*net_tcp_unlisten)(int32_t listener_id);
    int      (*net_tcp_send)(int32_t conn_id, const void *data, uint32_t len);
    int      (*net_tcp_close)(int32_t conn_id);
    int      (*net_send_phys)(int32_t handle, const S5NetSendPhysDesc *desc);
    int      (*net_wifi_ctrl)(const S5NetWifiCtrlReq *req);
    /* BLE HCI/ATT Transport */
    int      (*bt_set_enabled)(int enable, uint32_t mode_flags);
    int32_t  (*bt_register_cb)(s5_bt_event_cb cb, void *ctx);
    int      (*bt_unregister_cb)(int32_t cb_id);
    int      (*bt_adv_raw)(uint8_t enable, uint16_t interval_ms,
                           const uint8_t *adv, uint8_t adv_len,
                           const uint8_t *scan_rsp, uint8_t scan_rsp_len);
    int      (*bt_adv_stop)(void);
    int      (*bt_hci_send)(const uint8_t *pkt, uint16_t len);
    int      (*bt_get_status)(S5BtStatus *out);
    /* UI & Integration callbacks */
    void     (*log_str)(const char *msg);
    int      (*ui_is_open)(void);
    void     (*ui_invalidate)(void);
    void     (*on_lut_changed)(void);
} S5CoreApi;

#endif /* S5_PLUGIN_ABI_H */
