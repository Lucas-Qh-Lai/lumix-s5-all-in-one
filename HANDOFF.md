# LUMIX DC-S5 (MC801 / FW V2.9) 开发者交接文档 (HANDOFF)

> [中文 README](README.md) | [English README](README.en.md)

本文档记录 **Mode-A 极薄常驻底座 + 全运行时热加载 (`S5_MOD.BIN`)** 的完整内存分布、ABI 规范、代码洞地图、配置二进制布局、已审计未接入的硬件发现及后续 Backlog，供后续维护者与自动化 Agent 直接接手开发。

---

## 1. 架构总览与构建产物

- **目标硬件 / 基础版本**: Panasonic Lumix **DC-S5 (MC801)**，官方基准固件 **`V2.9`**（`S5___V29.bin`，`90,238,464 B`，SHA-256 `b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1`）。
- **核心设计原则**:
  - **Mode-A 极薄 NAND 底座**: 仅将 `s5_loader.c` (`0x070F8000`)、`pb3_stub.c` (`0x879F7900`)、7 个最小分支跳转 (`>= 0x064759BE`) 与两处 UI 文字替换写入 Flash；**绝不在 NAND 中静态修改视频白名单指针 `0x06462C34` / `0x06462C40`**，保留 `[0x06280000, 0x064759BE)` 受保护区与 `00..02_loader1..3.bin` / `05_postboot1.bin` **零改动**。
  - **两套镜像输出**:
    - `dist/S5___V30_stock_ecdsa.bin`: `15/15` 受保护程序段 + `3/3` Bootloader 与官方 V2.9 字节完全一致（推荐日常使用）。
    - `dist/S5___V30.bin` (`--permanent-ecdsa`): `14/15` 与官方一致，仅按声明改动 `0x068C704E` (`D021 -> E023`, 2 B) 以持久化固件校验绕过。
  - **全功能热插拔模块 (`dist/S5_MOD.BIN`)**: 随 SD 卡 `A:\S5_MOD.BIN` (优先) 或 `B:\S5_MOD.BIN` 在开机首个实体按键或打开设置菜单时延迟加载到 DRAM；拔卡重启即恢复 100% 原厂运行时行为。

---

## 2. 地址空间与 RAM / 代码洞总图

### 2.1 `03_program.bin` / DRAM 主区域 (`0x06xxxxxx` 缓存别名 <-> `0x86xxxxxx` 非缓存别名)

| 地址范围 | 大小 | 用途与归属 |
|---|---|---|
| `0x06280000 .. 0x064759BD` | ~2.0 MB | **只读受保护启动与升级校验区**（`S5___V30_stock_ecdsa.bin` 内 0 字节改动；`0x06462C34/40` 仅由 `S5_MOD.BIN` 在 DRAM 动态改写） |
| `0x070F8000 .. 0x070FBFFF` | 16 KB | 常驻 `s5_loader.c` (`1,424 B`) |
| `0x070FC000 .. 0x070FC3FF` | 1 KB | 常驻 `S5ModTable` v2 调度表 (`0x070FC000`) 与模块互锁状态 |
| `0x070FC400 .. 0x070FCBFF` | 2 KB | `S5_LOADER_IO_BUF_ADDR`（32 B 对齐 SDMMC DMA 缓冲区） |
| `0x07100000 .. 0x071FFFFF` | 1 MB | `S5_MOD.BIN` 运行时加载区（当前实测 `62,124 B` payload + `6,412 B` `.bss`，合计文件 `62,156 B`） |
| `0x07200000 .. 0x07203FFF` | 16 KB | `S5_MOD_STATE_ADDR`：`CcState` (`64 B` @ `0x07200000`)、100 个 SD LUT 列表、0xBEEF 临时解析槽 |
| `0x870DD200 .. 0x870DD510` | ~784 B | 运行时展开的 Top-of-Menu MOV 表 (`NTSC UI`/`PAL UI`/`NTSC WL`/`PAL WL`) |
| `0x870D5000 .. 0x870DC7FF` | ~30 KB | **MBG3 专属区域**：`engine` (`0x870D5000`)、`tramp` (`0x870D6000`)、颜色/状态 (`0x870D6200`)、LZ 像素与调色板 (`0x870D6400..0x870D6800`) |
| `0x86370000 .. 0x863702FF` | 516 B | Fn2 实时预览调度 Hook 代码洞 (`PAY_FN2_DISPATCH`) |
| `0x86373900 .. 0x8637390F` | 16 B | Fn2 实时预览运行追踪状态 (`FN2_TRACE_CAVE_VA`) |
| `0x86373D00 .. 0x86373DFF` | 212 B | Fn2 设置包拦截代码洞 (`PAY_FN2_SETTINGS`) |
| `0x86378000 .. 0x8637800F` | 16 B | TTL 闪光安全单闪跳桩 (`PAY_TTL_STUB_16B`) |
| `0x86378400 .. 0x863784FF` | 256 B | `FLASH120` 插灯自动 120fps 代码洞 (`+0xF0` 为运行状态) |
| `0x86378500 .. 0x863786FF` | 512 B | `TTL ADAPTIVE v4.5` 代码洞 (`+0x1E0` 为 `ADAPTIVE_STATE` 运行状态) |

### 2.2 其他 RAM / 分区区域

| 地址范围 | 用途与防碰撞约束 |
|---|---|
| `0x879F7900 .. 0x879F7950` | `07_postboot3.bin` 常驻 `pb3_stub.c` (`80 B`)，在 `0x877537A2` 挂载 Direct-YCbCr JPEG 烘焙回调 |
| `0x0F000000 .. 0x0F2EFFFF` | **自定义音效 PCM 暂存区（严格 < `0x0F2F0000`，共 3 MiB 上限）** |
| `0x8F301014 .. 0x8F301037` | **Fn2 预览核心状态 RAM**（物理 `0x0F301014`；由 `SND_STAGE_LIMIT_VA` 守卫保证与音效区零重叠） |
| `0x08A6836C` | `LIVE_UI_BASE`：切换视频解锁开关后必须刷新，否则菜单立即切档会滞后 |
| `0x06E35100` | 原厂 28 项提示音表（每项 `32 B`） |

### 2.3 NAND 常驻 Hook 点（全部位于 `>= 0x064759BE`）

| 地址 (`03_program.bin`) | 原厂字节 / 目标 | Base Hook 用途 |
|---|---|---|
| `0x064759BE` | `BL 0x06642D22` | `ldr_raw_input_hook`：首个按键检测 SD 挂载并热加载 `S5_MOD.BIN` |
| `0x064759C6` | `BL 0x06643680` | 按键分发拦截，转发至 `tbl->on_key` |
| `0x066BEEA6` | `2de9f041` (`PUSH.W {R4-R8, LR}`) | UI 事件入口 trampoline -> `tbl->on_ui_event` |
| `0x068596AE` | `BL 0x06825F18` | 设置菜单"像素更新 -> 控制中心"入口 -> `tbl->on_setup_menu` |
| `0x0686A074` | `BL 0x06465A02` | `Fn` LUT 快捷键拦截 -> `tbl->on_fn_lut` |
| `0x066AE7C4` | `BL 0x066A07F4` | Live-View 格调 LUT 门控 -> `tbl->on_lv_style_gate` |
| `0x064C3CDA` | `2de9f041` (`PUSH.W {R4-R8, LR}`) | `eglSwapBuffers` 叠加绘制入口 -> `tbl->on_egl_swap` |

---

## 3. 核心 ABI 与持久化配置规范

### 3.1 `S5ModTable` v2 (`0x070FC000`) & `S5ModHeader` (`A:\S5_MOD.BIN` 前 32 B)

- `S5ModHeader` (`loader/s5_mod_abi.h`):
  - `+0x00`: `magic = 0x444D3553` (`"S5MD"`)
  - `+0x04`: `abi_version = 2`（底座与模块必须严格一致）
  - `+0x08`: `load_addr = 0x07100000`
  - `+0x0C`: `entry_addr`（Thumb 地址，当前为 `0x07107869`）
  - `+0x10`: `payload_size`、`+0x14`: `bss_size`、`+0x18`: IEEE `crc32`、`+0x1C`: `flags (0)`
- `S5ModTable` (`0x070FC000`, `<= 0x40 B`):
  - `magic = 0x544D3553` (`"S5MT"`), `abi_version = 2`, 状态字节 `(loaded, probed, load_err, drive_idx)`, `mod_size`, `mod_crc32`, 以及 7 个回调指针 (`on_key`, `on_egl_swap`, `on_setup_menu`, `on_fn_lut`, `on_lv_style_gate`, `on_jpeg_image`, `on_ui_event`)。

### 3.2 `S5_CC.CFG` v4 二进制格式（固定 `80 B`，向后兼容 v3）

- `magic`: `0x43433553` (`"S5CC"`)，`version`: `4`（兼容读取 `1`/`3` 并自动填充默认扩展字段）
- 主字段：`lut_slot`, `sd_lut_active`, `lut_all_styles`, `beep_muted`, `theme`, `lut_hotkey`, `video_unlock`, `playback_lut_fix`, `sd_fname[44]`
- v4 新增功能字段（复用原 `reserved` 区域）：`cinema_mode`, `sound_mode`, `ttl_mode`, `flash120_mode`, `ttl_compat`, `fn2_preview`, `menu_bg`, `v4_pad`, `reserved[2]`, 末尾 `+0x4C` 为结构体前 `76 B` 校验和。

### 3.3 控制中心关键修复备忘

- **OpenVG `VG_SCISSORING` 常数**: 对 `0x064DD40C`/`0x064DD4F0` 反汇编证实原厂枚举基址为 `0x1121` (`VG_CLEAR_COLOR`) + `0x10` = **`0x1131`**（旧资料中的 `0x1102` 实际对应 `VG_IMAGE_QUALITY`）。已在 `src/control_center.c` 修正并通过 QEMU Hook 实测。

---

## 4. 已审计未接入功能与后续 Backlog

### 4.1 S1H 硬件波形图 (`AVIO_SetWfm` @ `0x0678DA82`) 反汇编审计结论

对 `03_program.bin` @ `0x0678DA82` 反汇编（`reports/` 与本次静态验证一致）：
- 函数签名（5 参数）：`AVIO_SetWfm(r0=enable, r1->[sb+0x08], r2->[sb+0x0c], r3->[sb+0x10], stack[sp+#0x30]->[sb+0x14])`
- 运行机制：首先通过 `0x0668076C(0x0c)` 获取信号量 `#0x0c`，比对私有控制块 `[sb+0x04..+0x14]` 是否变更，随后调用 `0x0678DB82` 并通过 `strd` 更新私有结构，最后 `0x066807E4(0x0c, flag)` 释放信号量。
- **决策**: 由于 `r1..r3` 与第 5 个栈参数及其背后的信号量/私有结构完整初始化链路尚未在实机与文档中全部证伪完毕，**本仓库严禁盲调或硬编码该 5 参调用**，保留于下表 Backlog。

### 4.2 后续待办 (Backlog)

1. **实机真机验证 (MC801 S5 V2.9)**: 当前 8 个离线套件（含 QEMU 与 Unicorn）均以 `hardware_tested: false` 通过，需使用真实 S5 机身完成实机冷启动、`S5_MOD.BIN` 热加载、TTL 闪光与 Fn2 实测闭环。
2. **S1H 硬件波形图 (`0x0678DA82`)**: 继续逆向 `0x0678DB82` 及其上游 UI/OSD 调用方，明确 5 个参数域值与硬件图层绑定条件后再尝试安全接入。
3. **1080p 高帧率 / HLG / Anamorphic 其他视频模式**: 目前仅置顶开放 4 档实机验证稳定的 6K/5.9K 模式（`0x00ED/F4/F1/F3`）；其余 `0x00B7`、5 个 ALL-I 候选及 `0x00EF/F0/EE/F2` 若要重新启用，需先在真机排障卡死与花屏原因。
4. **USB `s5svc` 热更新流**: 在 `tools/s5svc.py` 基础上实现通过 USB MTP 厂商命令直接热推更新 `S5_MOD.BIN` 到相机内存/SD。

---

## 5. 下一任开发者 / Agent 接手提示词

```text
请接手 LUMIX S5 (MC801 / FW V2.9) Mode-A 全功能整合固件仓库。请先阅读 HANDOFF.md 与 reports/verification_summary.json。
硬约束：
1) 保持 03_program.bin 底座极薄：严禁在 NAND 写入任何静态视频白名单指针 (0x06462C34/40 属于受保护区间 [0x06280000, 0x064759BE)) 或修改 00..02_loader1..3.bin / 05_postboot1.bin；
2) 所有新增代码与热修改放进 mod/ 与 src/ 编入 S5_MOD.BIN (S5ModTable ABI v2)，并通过 mod_mem.h 的验证写+双别名+ICIALLUIS 同步；
3) 任何 ARM 编译必须使用 clang --target=armv7-none-eabi -mthumb -mno-movt -mfpu=none -mfloat-abi=soft -fno-vectorize -fno-slp-vectorize；
4) VG_SCISSORING 已确认为 0x1131；CUSTOM SOUND 缓冲区严格限于 [0x0F000000, 0x0F2F0000)，禁止触碰 0x8F301014 (Fn2 预览状态)；
5) 每次修改后必须运行 .venv/bin/python tools/build_all.py，并重跑 tests/test_static_guards.py、tools/test_boot_integrity.py、verify_boot_integrity.py、QEMU 套件 (s5-qemu:alpine) 与 Unicorn 套件，最后更新 reports/verification_summary.json。
```
