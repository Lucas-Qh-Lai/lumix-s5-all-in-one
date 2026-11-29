# LUMIX DC-S5 (MC801 / FW V2.9) 开发者交接文档 (HANDOFF)

> [中文 README](README.md) | [English README](README.en.md) | [实机测试指南](docs/REAL_CAMERA_TEST_GUIDE.md)

本文档记录 **Mode-A 极薄常驻底座 + 全运行时热加载 (`S5_MOD.BIN`)** 的完整内存分布、ABI 规范、分区差分边界、代码洞地图、已审计未接入的硬件发现及后续 Backlog，供后续维护者与自动化 Agent 直接接手开发。

---

## 1. 架构总览与构建产物

- **目标硬件 / 基础版本**: Panasonic Lumix **DC-S5 Mark I (`MC801` / `pvc03v`)**，官方基准固件 **`V2.9`**（`S5___V29.bin`，`90,238,464 B`，SHA-256 `b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1`）。
- **核心设计原则**:
  - **Mode-A 极薄 NAND 底座**: 仅将 `s5_loader.c` (`0x070F8000`)、`pb3_stub.c` (`0x879F7900`)、7 个最小分支 Hook (`>= 0x064759BE`)、2 处版本展示门控 (`0x0681E9A2/E9DE`) 与 `20_osdover.bin` 等长标签替换写入 Flash；**绝不在 NAND 中静态修改视频白名单指针 `0x06462C34` / `0x06462C40`**，保留 `[0x06280000, 0x064759BE)` 受保护区、`00..02_loader1..3.bin`、`05_postboot1.bin` 及全部其余 24/27 容器分区 **零改动**。
  - **两套镜像输出**:
    - `dist/S5___V30_stock_ecdsa.bin`: `3/3` Bootloader + `15/15` 受保护程序段 + `24/27` 容器分区均与官方 V2.9 完全一致（**首次测试与日常推荐**）。
    - `dist/S5___V30.bin` (`--permanent-ecdsa`): `14/15` 受保护程序段与官方一致，仅按声明改动 `0x068C704E` (`D021->E023`, 2 B) 持久化跳过包级 ECDSA 验签；共享版本门控 `0x06867D12` 保持原厂不动。
  - **全功能热插拔模块 (`dist/S5_MOD.BIN`, `62,156 B`)**: 随 SD 卡 `A:\S5_MOD.BIN` (优先) 或 `B:\S5_MOD.BIN` 在开机首个实体按键或打开设置菜单时延迟加载到 DRAM (`0x07100000`)；拔卡重启即恢复 100% 原厂运行时行为（但 NAND 常驻底座仍保留在机内）。

### 1.1 27 分区 `.bin` 容器差分边界（两版底座完全一致）

| 容器索引 / 分区 | 大小 (`Bytes`) | 改动明细 |
|---|---|---|
| `[0, 1, 2]` (`loader1..3`) | `4096`, `38912`, `49152` | **0 字节改动**（注意：松下官方更新器写入时仍可能擦写原内容） |
| `[3]` (`03_program.bin`) | `16,674,816` | `s5_loader.c` (`0x070F8000`, `1,424 B`) + `S5ModTable` (`0x070FC000`) + `CcState` 零区 (`0x07200000`) + 7 处 Hook + 2 处 UI 版本门控（+ `--permanent-ecdsa` 时 `0x068C704E` 2B） |
| `[5]` (`05_postboot1.bin`) | `4,718,592` | **NAND 中 0 字节改动**（`MBG3` 6 处 Hook 与配色重定向均在 DRAM 运行期写入） |
| `[7]` (`07_postboot3.bin`) | `8,257,536` | `off=0x4C7A2` (`BL 0x879F7900`, 4 B) + `off=0x2F0900` (`pb3_stub.c`, `80 B`, VA `0x879F7900`) |
| `[20]` (`20_osdover.bin`) | `10,485,760` | 等长 UTF-16LE 标签替换：`off=0x551654` (`Pixel Refresh -> ControlCenter`) 与 `off=0x876436` (`像素更新 -> 控制中心`) |
| 其余 24 个分区 | — | **0 字节改动**（容器头更新 `BCD 0x0300`、组件 SHA-256 及 `0x40` 整包 CRC32） |

---

## 2. 真实地址空间与 RAM / 代码洞地图

> **重要物理内存别名规律**：Lumix DC-S5 Cortex-A7/A9 MMU 将 `0x80000000 .. 0x9FFFFFFF` 映射为物理低址 `0x00000000 .. 0x1FFFFFFF` 的非缓存/别名视图（例如 `0x07267000 <-> 0x87267000`）。

### 2.1 `03_program.bin` / DRAM 主区域 (`0x06280000 .. 0x07266FFF`，`16,674,816 B`)

| VA 地址范围 | 所属分区/特性 | 大小 | 用途与归属 |
|---|---|---|---|
| `0x06280000 .. 0x064759BD` | 原厂只读受保护区 | ~2.0 MB | **NAND 内禁止改动**；`0x06462C34/40` 仅由 `S5_MOD.BIN` 在 DRAM 动态改写 |
| `0x06370000 .. 0x06370203` | `03_program` 全 `0xFF` 尾隙 | 516 B | Fn2 实时预览调度 Hook 代码洞 (`PAY_FN2_DISPATCH`) |
| `0x06373900 .. 0x0637390F` | `03_program` 全 `0xFF` 尾隙 | 16 B | Fn2 实时预览运行追踪状态 (`FN2_TRACE_CAVE_VA`) |
| `0x06373D00 .. 0x06373DD3` | `03_program` 全 `0xFF` 尾隙 | 212 B | Fn2 设置包拦截代码洞 (`PAY_FN2_SETTINGS`) |
| `0x06378000 .. 0x0637800F` | `03_program` 全 `0xFF` 尾隙 | 16 B | TTL 闪光安全单闪跳桩 (`PAY_TTL_STUB_16B`) |
| `0x06378400 .. 0x063784FF` | `03_program` 全 `0xFF` 尾隙 | 256 B | `FLASH120` 插灯自动 120fps 代码洞（`+0xF0` 状态） |
| `0x06378500 .. 0x063786FF` | `03_program` 全 `0xFF` 尾隙 | 512 B | `TTL ADAPTIVE v4.5` 代码洞（`+0x1E0` `ADAPTIVE_STATE`） |
| `0x070DD200 .. 0x070DD51F` | `03_program` 全 `0xFF` 尾隙 | 800 B | 运行时展开的 Top-of-Menu MOV 表 (`NTSC UI`/`PAL UI`/`NTSC WL`/`PAL WL`) |
| `0x070F8000 .. 0x070FBFFF` | `03_program` 常驻 NAND | 16 KB | 常驻 `s5_loader.c` (`1,424 B`) |
| `0x070FC000 .. 0x070FC3FF` | `03_program` 常驻表 | 1 KB | 常驻 `S5ModTable` v2 调度表 +  loader 锁 (`0x070FC040/44`) |
| `0x070FC400 .. 0x070FCBFF` | `03_program` 常驻 DMA 缓冲 | 2 KB | `S5_LOADER_IO_BUF_ADDR`（32 B 对齐 SDMMC DMA 缓冲区） |
| `0x07100000 .. 0x071FFFFF` | `03_program` DRAM 覆盖槽 | 1 MB | `S5_MOD.BIN` 加载区（当前 `62,124 B` payload + `6,412 B` `.bss`） |
| `0x07200000 .. 0x07203FFF` | `03_program` 状态区 | 16 KB | `S5_MOD_STATE_ADDR`：`CcState` (`64 B`)、100 个 SD LUT 列表、0xBEEF 解析槽 |
| `0x0726102E .. 0x07266C7F` (`0x8726xxxx`) | `03_program` 尾端全 `0xFF` 区 | ~23 KB | **MBG3 引擎运行区**（加载前全 `0xFF`）：`MBG_SIDEBAR` (`0x8726102E`)、`MBG_PAGE` (`0x87261354`)、`MBG_CONFIG` (`0x87261E64`)、`MBG_STATE` (`0x87261E9C`)、`MBG_ROW` (`0x87266AA6`)、`MBG_CLEAR` (`0x87266C40`) |

### 2.2 其他 RAM / `05_postboot1` / `07_postboot3` 区域

| 地址范围 | 归属 | 用途与防碰撞约束 |
|---|---|---|
| `0x87267000 .. 0x876E6FFF` | `05_postboot1.bin` | **NAND 零改动**；`MBG3` 启用后仅在 DRAM 修改 6 处单半字 BL (`0x8736xxxx/8737xxxx`) 与 9 u32 + 8 u16 配色引用 (`0x8736xxxx/8744xxxx`) |
| `0x87707000 .. 0x87EE6FFF` | `07_postboot3.bin` | 常驻 `pb3_stub.c` (`80 B` @ `0x879F7900`)，由 `0x877537A2` (`off=0x4C7A2`) 跳转 |
| `0x87C10000 .. 0x87CC0000` | 高端 Scratch DRAM | **MBG3 纹理工作区**：`0x87C10000` (64 KiB LZ 资产) -> `0x87C20000` (128 KiB 索引) -> `0x87C40000` (512 KiB RGBA32 staging) |
| `0x0B37430C` | OpenVG 运行时调色板 | 双 Bank 512 项调色板；自定义槽 `420/422/250/423` + **热重启哨兵 `pal[421] = 0x4D424733` (`MBG3`)** |
| `0x0F000000 .. 0x0F2EFFFF` | 自定义音效 DMA 暂存区 | **严格限定 `< 0x0F2F0000`（上限 3 MiB）** |
| `0x8F301014 .. 0x8F301037` | Fn2 预览核心状态 RAM | 物理 `0x0F301014`；由 `SND_STAGE_LIMIT_VA` 守卫保证与音效区绝对零碰撞 |
| `0x08A6836C` | `LIVE_UI_BASE` | 切换视频解锁开关后必须刷新，否则菜单立即切档会滞后 |
| `0x06E35100` | 原厂提示音表 | 28 项 × `32 B` |

### 2.3 NAND 常驻 Hook 与门控（全部位于 `>= 0x064759BE`）

| 地址 (`03_program.bin`) | 原厂字节 / 目标 | Base 用途 |
|---|---|---|
| `0x064759BE` | `BL 0x06642D22` | `ldr_raw_input_hook`：首个按键检测 SD 挂载并热加载 `S5_MOD.BIN` |
| `0x064759C6` | `BL 0x06643680` | 按键分发拦截，转发至 `tbl->on_key` |
| `0x066BEEA6` | `2de9f041` | UI 事件入口 trampoline -> `tbl->on_ui_event` |
| `0x068596AE` | `BL 0x06825F18` | 设置菜单"像素更新 -> 控制中心"入口 -> `tbl->on_setup_menu` |
| `0x0686A074` | `BL 0x06465A02` | `Fn` LUT 快捷键拦截 -> `tbl->on_fn_lut` |
| `0x066AE7C4` | `BL 0x066A07F4` | Live-View 格调 LUT 门控 -> `tbl->on_lv_style_gate` |
| `0x064C3CDA` | `2de9f041` | `eglSwapBuffers` 叠加绘制入口 -> `tbl->on_egl_swap` |
| `0x0681E9A2` / `0x0681E9DE` | `d100 -> bf00` / `09d0 -> 0ae0` | 可选版本显示 UI 门控（允许版本显示界面进入本地同版本/自定义版本菜单；非 `0x06867D12` 校验门控） |

---

## 3. 核心 ABI 与持久化配置规范

### 3.1 `S5ModTable` v2 (`0x070FC000`) & `S5ModHeader` (`A:\S5_MOD.BIN` 前 32 B)
- `S5ModHeader`: `magic = 0x444D3553` (`"S5MD"`), `abi_version = 2`, `load_addr = 0x07100000`, `entry_addr` (Thumb, 当前 `0x07107869`), `payload_size`, `bss_size`, IEEE `crc32`, `flags (0)`。
- `S5ModTable` (`<= 0x40 B`): `magic = 0x544D3553` (`"S5MT"`), `abi_version = 2`, `(loaded, probed, load_err, drive_idx)`, `mod_size`, `mod_crc32`, 7 个回调指针 (`on_key`, `on_egl_swap`, `on_setup_menu`, `on_fn_lut`, `on_lv_style_gate`, `on_jpeg_image`, `on_ui_event`)。

### 3.2 `S5_CC.CFG` v4 二进制格式（固定 `80 B`，向下兼容 v1/v3）
- `magic`: `0x46433553` (`"S5CF"`), `version`: `4`（读取 `1`/`3` 时自动填充 v4 扩展默认值）。
- 字段依次为：`lut_slot`, `sd_lut_active`, `lut_all_styles`, `beep_muted`, `theme`, `lut_hotkey`, `video_unlock`, `playback_lut_fix`, `sd_fname[44]`, `cinema_mode`, `sound_mode`, `ttl_mode`, `flash120_mode`, `ttl_compat`, `fn2_preview`, `menu_bg`, `v4_pad`, `reserved[2]`, 末尾 `+0x4C` 为前 `76 B` 校验和。

### 3.3 控制中心关键修复备忘
- **OpenVG `VG_SCISSORING` 常数**: 对 `0x064DD40C`/`0x064DD4F0` 反汇编证实原厂枚举基址为 `0x1121` (`VG_CLEAR_COLOR`) + `0x10` = **`0x1131`**（`0x1102` 为 `VG_IMAGE_QUALITY`）。已在 [src/control_center.c](src/control_center.c) 修正并通过 QEMU Hook 实测。

---

## 4. 已验证上游仓库与 Backlog

### 4.1 已核验 HTTP 200 上游来源
- `https://github.com/LumiMod/lumix-s5-v29-firmware`、`https://github.com/LumiMod/s5-update-bypass`、`https://github.com/LumiMod/Lumix_Tool`、`https://github.com/LumiMod/s5-emulator`
- `https://github.com/williamwu1234/S5-reverse-engineering-core`、`https://github.com/rileydeacon/s5-unlocker`、`https://github.com/yis2014/Lumix_S5`、`https://github.com/Siegfried82/s5-qemu-research`
- `https://github.com/huaimin233/DC-S5-Flash-Delay-Fix`、`https://github.com/huaimin233/Panasonic-S5-flash-with-real-time-preview-`、`https://github.com/huaimin233/S5-Custom-Menu-Background`

### 4.2 S1H 硬件波形图 (`AVIO_SetWfm` @ `0x0678DA82`) 反汇编审计结论
对 `03_program.bin` @ `0x0678DA82` 反汇编证实其为 **5 参数信号量函数**（`r0=enable`, `r1..r3 -> sb+0x08..0x10`, `[sp+0x30] -> sb+0x14`，信号量 `#0x0C` @ `0x0668076C/0x066807E4`，内部调用 `0x0678DB82`）。参数完整域值未证伪前**严禁盲调**。

### 4.3 后续待办 (Backlog)
1. **实机进展与 `S5_MOD.BIN` 加载排查 (MC801 S5 V2.9)**：
   - **已实机验证**：(a) `S5UpdateBypass v0.1.3` `full` 模式写 `0x8631801A=1` + 清 `0x88AA0DE4=0` 后，保留电池重启会把 `0x8631801A` 清零，`断开 -> 拔 USB -> 不重启直接点固件更新` 实机成功进入 2~3 分钟 NAND 烧录并完成更新；(b) 底座已成功写入 NAND 并正常开机（设置菜单末尾已显示「控制中心」，`版本显示` 保持 `2.9` 属正常设计）。
   - **当前待排查**：卡内已放 `S5_MOD.BIN` 时，点击「控制中心」仍透明退回原厂「像素刷新」。下一轮进入服务模式优先只读 `0x870FC000` (`S5ModTable`) 中的 `loaded / probed / load_err / drive_idx`（`1=not_found / 2=bad_hdr_or_abi / 3=bad_crc / 4=io_err`），确认是 `S5_MOD.BIN` ABI 版本/文件路径还是实机 `FN_FS_*` / `FN_FS_CHECK_DRIVE` 行为差异；并核对繁体中文 (`畫素更新 @ 0x92DDE4`) 等多语言 OSD 入口替换需求。
2. **其余实机功能闭环**：按 [docs/REAL_CAMERA_TEST_GUIDE.md](docs/REAL_CAMERA_TEST_GUIDE.md) 完成各模块实拍稳定性数据收集。
3. **S1H 硬件波形图 (`0x0678DA82`)**：逆向 `0x0678DB82` 及其上游 OSD 图层绑定条件。
4. **ALL-Intra / 1080p 高帧率模式**：排查 `0x00B7`、5 个 ALL-I 候选与 `0x00EF/F0/EE/F2` 卡死/停滞问题后再决定是否开放。
5. **USB `s5svc` 热更新流**：基于 `tools/s5svc.py` 实现 USB 直接更新 `S5_MOD.BIN`。

---

## 5. 下一任开发者 / Agent 接手提示词

```text
请接手 LUMIX S5 (MC801 / FW V2.9) Mode-A 全功能整合固件仓库。请先阅读 HANDOFF.md、docs/REAL_CAMERA_TEST_GUIDE.md 与 reports/verification_summary.json。
硬约束：
1) 保持 03_program.bin 底座极薄：严禁在 NAND 写入任何静态视频白名单指针 (0x06462C34/40 属于受保护区间 [0x06280000, 0x064759BE)) 或修改 00..02_loader1..3.bin / 05_postboot1.bin；
2) 所有新增代码与热修改放进 mod/ 与 src/ 编入 S5_MOD.BIN (S5ModTable ABI v2)，并通过 mod_mem.h 的验证写+双别名+ICIALLUIS 同步；
3) ARM 编译参数固定：clang --target=armv7-none-eabi -mthumb -mno-movt -mfpu=none -mfloat-abi=soft -fno-vectorize -fno-slp-vectorize；
4) VG_SCISSORING = 0x1131；自定义音效严格限于 [0x0F000000, 0x0F2F0000)，禁止触碰 0x8F301014 (Fn2 预览状态)；
5) 每次修改后必须运行 tools/build_all.py，并重跑全部 10 个验证套件（含 tests/test_full_coexistence_qemu.py、TTL/Fn2 Unicorn 与 boot integrity），最后更新 reports/verification_summary.json。
```
