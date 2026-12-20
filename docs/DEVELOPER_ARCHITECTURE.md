> **简体中文** | [English](./DEVELOPER_ARCHITECTURE.en.md)

# LUMIX S5 All-in-One `v1.2.0` — 开发者技术架构与逆向工程手册

> 本文档面向固件逆向研究员、ARMv7-A 底层开发者及希望扩展插件的贡献者。普通摄影师请直接阅读简洁的 [README.md](../README.md) 与 [安装与升级指南](INSTALL_GUIDE.md)。

---

## 1. 目标硬件与安全红线

- **目标机身**：Panasonic Lumix DC-S5（型号代码 `MC801`，官方固件基线 **`V2.90`**）
- **CPU 架构**：ARMv7-A（Cortex-A7/A9 混合），Thumb-2 编码
- **工具链硬约束**：
  `-target armv7-none-eabi -mthumb -mno-movt -mfpu=none -mfloat-abi=soft -fno-vectorize -fno-slp-vectorize`
  - 全链路严格 **0 条 FPU/VFP 指令**（防止 RTOS 非 VFP 任务上下文切换破坏寄存器或触发未定义异常）。
  - 热修补低地址可执行内存时必须执行完整缓存同步序列：**`DCCIMVAC (c7,c14,1)` + `ICIALLUIS` + `ICIALLU` + `BPIALL` + `dsb sy` + `isb`**。

### 不可违背的硬件安全红线（`mod/mod_mem.h` & `tools/boot_integrity_policy.json`）

1. **禁止静态写入 NAND 保护区与硬锁分区**：
   - `03_program.bin` 的 `[0x06280000, 0x064759BE)` 区间禁止任何静态修改（特别是 **`0x063C1982`** 绝不可动）。
   - `00_loader1.bin`、`01_loader2.bin`、`02_loader3.bin` 以及 23 个硬锁校准/引导分区必须保持与官方字节逐位一致。
   - 统一底座（`S5___V30.bin`）严禁改动 `[30] rootfs1`、`[31] rootfs2`、`05_postboot1`、`09_postboot5`；所有 Linux / SSH / CPU3 无线实验代码已物理隔离在 [`extras/net-devkit/`](../extras/net-devkit/)，绝不进入默认构建。
2. **禁止修改物理按键叶子函数 `0x066BFD22`**：
   - 处于待机小栈上下文；物理按键挂接仅允许使用非叶子调用点 `0x06642F5C`，且待机期间禁止重型 SD I/O。
3. **永久封禁的硬件死机/损坏路径**：
   - **5.4K Open Gate (`0x00EF` / `0x00F0`)**：实机必现黑屏挂死；
   - **手持高像素 `0x502`**：16 帧融合卡死 13%；仅使用 `0x501` 8 帧防抖方案；
   - **强开 SD 卡 `SDR104 (200 MHz)`**：S5 缺失 CMD19 采样相位校准代码，存在静默写损坏风险。
4. **长期 USB-C 供电硬件风险警示**（引自 `mide233/lumix_s5_research`）：
   - 严禁依赖机身 USB-C PD 供电执行长时间连续录制或通宵挂载，以免电源管理电路与电池过热受损。

---

## 2. `v1.2.0` 多文件模块化插件架构（ABI v4 + S5P3 ABI v3）

### 2.1 内存布局与常驻底座

```text
0x070F8000 - 0x070FBFBF  (16 KB)   s5_loader.c 常驻底座（含 BootGuard @ 0x07203000）
0x070FBFC0 - 0x070FBFFF  (64 B)    S5BaseIdentity ("S5BV") 静态版本探测印记
0x070FC000 - 0x070FC08F  (144 B)   S5ModTable (ABI v4, 含 +0x38 on_raw_input)
0x070FC090 - 0x070FC0CF  (64 B)    S5BaseIdentity 实时 RAM 镜像（供机内与 USB 探测）
0x07100000 - 0x0714FFFF  (320 KB)  Core S5_MOD.BIN（控制中心 UI + 24px 中文字库 + 插件管理器 + Hook 引擎）
0x07150000 - 0x07167FFF  (96 KB)   Slot 0: A:\S5_MODS\S5_VID.S5P   （视频、码率、音频、电影模式）
0x07168000 - 0x07177FFF  (64 KB)   Slot 1: A:\S5_MODS\S5_AF.S5P    （AF 对焦增强与抗抽搐）
0x07178000 - 0x0718BFFF  (80 KB)   Slot 2: A:\S5_MODS\S5_PHOTO.S5P （手持 96MP / 连拍 / Live ND / HZOOM / 美颜）
0x0718C000 - 0x071A7FFF  (112 KB)  Slot 3: A:\S5_MODS\S5_COLOR.S5P （17³ Direct-YCbCr LUT / SpektraFilm / 拍立得）
0x071A8000 - 0x071BBFFF  (80 KB)   Slot 4: A:\S5_MODS\S5_LIVE.S5P  （真·实况照片 / HLG→HEIC / RW2→S5M2）
0x071BC000 - 0x071CBFFF  (64 KB)   Slot 5: A:\S5_MODS\S5_FLASH.S5P （TTL v4.5 / HSS 自动旁路 / FLASH120 / MBURST）
0x071CC000 - 0x071DFFFF  (80 KB)   Slot 6: A:\S5_MODS\S5_MON.S5P   （WFM/VSC / HUD / Synchro / Gyroflow / 伪色 / 关机合幕）
0x071E0000 - 0x071F7FFF  (96 KB)   Slot 7: A:\S5_MODS\S5_SYS.S5P   （PR #103 回放 / SD 供电 / 安全格式化 / 27 语言 / 壁纸音效 / GPS）
0x071F8000 - 0x071FFFFF  (32 KB)   S5PluginStatusTable（8×44B 实时状态、原因码、Hook 命中计数器）
0x07200000 - 0x072000FF  (256 B)   CcState 共享运行状态（冷启动全功能开关默认 = 0）
0x07200100 - 0x07202FFF            SD LUT 目录缓存（最多 100 槽）
0x07203000 - 0x07203FFF            BootGuard 崩溃计数与安全降级哨兵
```

### 2.2 独立插件二进制格式（`S5PluginHeader`, 64 B）

每个 `A:\S5_MODS\S5_*.S5P` 文件由 `64 B` 文件头 + 零 VFP 原始代码/只读数据段组成：
- `magic = "S5P1"` (`0x31503553`)，`abi_version = 4`，`plugin_id = 0..7`，`version_u32 = 0x00010200`
- `load_addr`（固定非重叠槽位基址）、`entry_offset`（`.text.entry` 入口偏移）、`payload_size`、`bss_size`、`crc32`
- 插件管理器（`mod/mod_plugin_mgr.c`）在加载前校验 Magic / ABI / 槽位边界 / 全量 CRC32，清零 `.bss` 并同步双别名 I-Cache，向插件注入只读 `S5CoreApi` 回调表（含红线防火墙包装的 `hook_patch_*`、`hook_rollback_module`、`fs_read_file`、`fs_write_file`、`report_status`）。
- **局部增量升级原理**：改进单个功能时只需重编对应 `.S5P` 文件并替换 SD 卡 `S5_MODS\` 中同名文件，无需重刷底座或替换其它插件。

### 2.3 配置格式同步契约（`CcDiskCfg v6`, 128 B）

- C 定义：[`mod/s5_shared_state.h`](../mod/s5_shared_state.h)（`magic = "S5CF"`, `version = 6`, 128 B, 末尾 `0x7C` 为前 31 个 32-bit 字的 `rotl5 ^ word` 校验和，初值 `0x5A5A1234`）。
- TypeScript 镜像：[`desktop-app/src/core/ccConfigV5.ts`](../desktop-app/src/core/ccConfigV5.ts)。
- **强制非持久化设计**：`live_photo_mode` 故意不包含在 128 字节 `CcDiskCfg v6` 结构体中，保证断电重启后实况模式永远自动回到关闭态。
- 已通过真实 ARMv7-A QEMU 写出 `S5_CC.CFG` → Node/TS `decodeCcDiskCfgV6` → `encodeCcDiskCfgV6` 的 **128 字节零差异闭环校验**。

---

## 3. 实机 7 项核心缺陷的底层根因与修复详情

| # | 现象 | 底层根因 | `v1.1.0` 精准修复 |
|---|---|---|---|
| **Bug 1** | 视频增强开启后 6K/部分档位变灰或丢失 | 旧版粗暴覆盖视频格式表指针且未放宽 NTSC 帧率准入检查，部分条目越界或触发 WL 缓冲受限 | `plugins/p_vid.c` 以无损扩展表保留全部官方 NTSC/PAL 档位并追加 6K OG / 5.9K / 3K OG（含 Issue #123 `0x0B397588 bit2` 拍照画幅保护）/ True 24p / S35 48p / ALL-I 13 档，同时打通 `0x066B7898` 帧率准入并永久剔除 `0x00EF/0x00F0` |
| **Bug 2** | 相册回放无明显提速 | 旧版仅做了 SD 供电与槽 1 盲探，未合入回放切卡重挂载修复 | `plugins/p_sys.c` 合入 `Luminol PR #103` 核心 Hook（`0x064335AA BL 0x06427E60`）：进回放 `mode==2` 时经驱动 ioctl #7 查询卡信息，现代 UHS-I 卡（`OCR[29]==0`）跳过 ~600 ms 无效 UHS-II 掉电重挂载（~814 ms → ~216 ms）；真 UHS-II 卡原样透传 |
| **Bug 3** | LUT 快捷键退出一次后再按失效 | `ldr_fn_lut_trampoline` 误跳 `0x0686A0EB`，跳过了官方 `0x0686A0E4 (movs r0,#0x53; bl 0x066370fc)` Fn UI 状态清理逻辑 | `loader/s5_loader.c` 改为严格跳回 `0x0686A0E5`，完整执行官方 Fn 状态机清理，QEMU 5 次连续开关压测通过 |
| **Bug 4** | 功能“黑盒”，不知是否真正生效 | 旧版仅回显配置变量，缺乏插件级执行态与命中统计 | 新增 `0x071F8000` `S5PluginStatusTable`，每插件实时上报 `未加载 / 待命(全关) / 已生效 / 等待条件 / 互斥让渡 / 错误` + 钩子命中数，控制中心页签 8 与底栏透明展示 |
| **Bug 5** | EVF 取景器下菜单右侧/底部透出原生画面 | 旧渲染代码将 `1024×768` 裁切至 `960×640` 且未清屏整个物理 Surface | `src/control_center.c` 按 `eglQuerySurface` 返回的完整 `(sw, sh)` 首先执行 `vgClear(0, 0, sw, sh)` 全屏不透明纯黑底清屏，再在中央居中绘制 960×640 面板 |
| **Bug 6** | 实况模式误将普通录像也限制为 3 秒 | 旧版直接在 `0x068263CE` 挂钩截断所有录像 | `plugins/p_live.c` **彻底移除对 `0x068263CE` 的任何 Hook**，正常视频档位 100% 无限制；实况模式仅在拍照档位（`0x0B397588 bit2 == 0`）介入 6K 24p 3 秒动态照片封装，叠加取景器「实况模式」常驻提示，重启自动清零 |
| **Bug 7** | 关机合幕仅生效一次 | 暖重启周期保留 `.bss` 中 `g_shutoff_done = 1` | `plugins/p_mon.c` 新增 3 档模式（关 / 仅下次关机 / 每次关机常驻），在常驻模式下经 `psys/pmon tick` 检测到电源开关位 `0x08CA96AC & 1 == 1` 后自动重置 `g_shutoff_done = 0` 重新上膛 |

### P15 对焦增强（`plugins/p_af.c`）重写要点

- 彻底放弃无效的盲写参数，改为直接挂接已反汇编验证的 V2.90 实时对焦马达驱动调用点 **`0x0661148E (BL 0x066267B8)`**，直接治理 `0x08B30E10`（`step`/`drive` 结构体）：
  - **交替抽搐单调阻尼**：检测连续反向脉冲（正→负→正），按 3 档阻尼力度对反向过冲施加渐进衰减（`0.75× → 0.56× → 0.42×`）；
  - **单向追焦 3 票零延迟释放**：连续 3 帧同向大位移信号立即清零阻尼、100% 满速释放马达，确保主体移动时不拖沓；
  - 提供 **原厂 / 视频抗抽搐 / 抓拍提速 / 均衡** 4 档策略，并支持可选 SD 卡增强主体识别模型（`0x067E077A` / `0x067E07A6`）。

---

## 4. 构建与全量离线仿真验证流水线

### 4.1 构建产物（零警告、零 VFP）

```bash
.venv/bin/python tools/build_all.py
```

输出位于 `dist/`：
- `S5___V30.bin`（统一常驻底座，含 `S5BV` 印记）
- `S5_MOD.BIN`（核心控制中心 + 插件管理器 + 24px 抗锯齿中文字库）
- `S5_MODS/S5_{VID,AF,PHOTO,COLOR,LIVE,FLASH,MON,SYS}.S5P`（8 个独立插件）
- `SHA256SUMS.txt`

### 4.2 强制验证门禁

```bash
# 1. 静态字节指纹守卫（172 项）+ Code Cave 边界校验（9 项）
.venv/bin/python tests/test_static_guards.py

# 2. Boot 完整性与 7 项篡改注入自检
.venv/bin/python tools/test_boot_integrity.py -v

# 3. USB 服务模式协议自检
.venv/bin/python tools/s5svc.py selftest

# 4. Docker QEMU ARMv7-A 20 项端到端全插件仿真（真实双别名 MMU）
docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine python3 tests/test_v110_full_qemu.py

# 5. QEMU OpenVG 抓帧 + 视觉渲染（LCD 960x640 8页 + EVF 1024x768 + LUT栏 + HUD）
docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine python3 tools/capture_emulator_ui.py --capture
.venv/bin/python tools/capture_emulator_ui.py --render

# 6. 汇总验证报告
.venv/bin/python tools/gen_verification_summary.py

# 7. LumiPrism 桌面端类型检查、单测与生产构建
cd desktop-app && npm run typecheck && npm test && npm run build
```

---

## 5. 上游生态参考与诚挚致谢

本项目的固件工程、插件化体系与逆向验证建立在开源社区前辈们的长期探索之上，特此向以下所有开源项目与贡献者致以最诚挚的感谢：

### 核心固件、插件与工具底座生态
- **[LumiMod/Luminol](https://github.com/LumiMod/Luminol)** — 核心插件体系、视频/LUT/SD/回放（PR #103）/连拍（PR #111）/无损数码变焦（PR #85）/关机/语言/波形/物理胶片等主线插件，以及主线与 PR 贡献者 `LIU-Y-K`、`Ma8967`、`yuntingshanxia`、`cnpg666`、`zwx3143384922`、`liull2023`、`choedak94`、`xibaibaibai` 等
- **[LumiMod/LumixTool](https://github.com/LumiMod/LumixTool)** — 原 `Lumix_Tool` / `s5-emulator` QEMU 仿真环境、USB 服务模式协议与 LUT 同步交互参考
- **[rileydeacon/s5-unlocker](https://github.com/rileydeacon/s5-unlocker)** — 3K Open Gate 48/50/60p、Super35 48p、1.65×/1.25× 反挤压、全套 True 24p、全局 3D NR、Synchro Scan、Gyroflow 500Hz `.gcsv`、False Color 伪色与开放插件 SDK 研究
- **[GialliDev/s5-unlocker](https://github.com/GialliDev/s5-unlocker)** — MOV `24-bit 48 kHz LPCM` 无损音频补丁
- **[CeciliaSong/Luminol-S5D](https://github.com/CeciliaSong/Luminol-S5D)** — `hwmon` 10 点锂电曲线与三温、`safefmt` 安全格式化、`lvcnd` 14-bit/17-bit Live ND 优化、回放与控制中心参考
- **[shejicat/Luminol](https://github.com/shejicat/Luminol)** & **[shejicat/Luminol-FormatFactory](https://github.com/shejicat/Luminol-FormatFactory)** — `fmtfac` 机内格式工厂、`mp4l` MP4 Lite 低码率、多插件扩容与分类设计参考
- **[lifewxy/Luminol](https://github.com/lifewxy/Luminol)** — `af_tune` 视频 AF-C 抗抽搐与对焦阻尼微调研究
- **[huaimin233/DC-S5-Flash-Delay-Fix](https://github.com/huaimin233/DC-S5-Flash-Delay-Fix)** & **[huaimin233/S5-Custom-Menu-Background](https://github.com/huaimin233/S5-Custom-Menu-Background)** — TTL 预闪降延迟、`MBURST` 连拍、`FLASH120` 高刷及 `MBG3` 自定义菜单壁纸
- **[zhy-666-6/luminol-lut-binding](https://github.com/zhy-666-6/luminol-lut-binding)** — 100 槽 SD 卡实时 LUT 绑定与照片格调映射参考

### 底层逆向、QEMU 实验室、温度/LUT 伴生工具与互联研究
- **[mide233/lumix_s5_research](https://github.com/mide233/lumix_s5_research)** — DC-S5 全栈工程手册、双仓勘误审计、QEMU `pvc03v` 外设仿真与硬件安全红线实证（含长期 USB-C 供电警示）
- **[williamwu1234/S5-reverse-engineering-core](https://github.com/williamwu1234/S5-reverse-engineering-core)** & **[S5-reverse-engineering](https://github.com/williamwu1234/S5-reverse-engineering)**
- **[yis2014/Lumix_S5](https://github.com/yis2014/Lumix_S5)** / `Lumix_Tool`、**[qh7574/lumix-gen1-fw-key-guide](https://github.com/qh7574/lumix-gen1-fw-key-guide)**、**[ShaoCI-Hz/lumix-fullframe-reverse](https://github.com/ShaoCI-Hz/lumix-fullframe-reverse)**、**[Siegfried82/s5-qemu-research](https://github.com/Siegfried82/s5-qemu-research)**、**[iampaulc/lumix-s5-firmware-tools](https://github.com/iampaulc/lumix-s5-firmware-tools)**
- **[RokiCinema/ROKI-TEMP](https://github.com/RokiCinema/ROKI-TEMP)**（三路温度监控）、**[lhsheung/LUMIX-LUT-Manager](https://github.com/lhsheung/LUMIX-LUT-Manager)**、**[ybh8341/SongxiaImage-lut](https://github.com/ybh8341/SongxiaImage-lut)**、**[xibaibaibai/S5-LUT-Tag-Converter](https://github.com/xibaibaibai/S5-LUT-Tag-Converter)**、`John Druzbik`（BMCC6K 匹配 LUT 与 0% NR 贡献）
- 外接互联与监看研究：**[sapoepsilon/lumix-remote](https://github.com/sapoepsilon/lumix-remote)**、**[BorisPatloch/lumix-monitor](https://github.com/BorisPatloch/lumix-monitor)**、**[bobelmassri-cpu/Lumix-Monitor](https://github.com/bobelmassri-cpu/Lumix-Monitor)**、**[SYZ-0319/Lumix-S5-Tether](https://github.com/SYZ-0319/Lumix-S5-Tether)**、**[velkilllmer/lumix-USB-tether-monitor-android](https://github.com/velkilllmer/lumix-USB-tether-monitor-android)**、**[a2972693369-cloud/lumix-sync-modded](https://github.com/a2972693369-cloud/lumix-sync-modded)**、**[USER-HFC/moment-s5](https://github.com/USER-HFC/moment-s5)**、**[tobiasbrummer/lux-lat-long-log](https://github.com/tobiasbrummer/lux-lat-long-log)**

---

## `v1.2.0` 架构升级补充（ABI v4 + Luminol ABI v3 `S5P3`）

- **Luminol `S5P3` 运行时**：`mod/s5_p3_abi.h` 与 `mod/mod_s5p3.c` 支持 32B `S5P3` 与 48B PR#141 `S5VR` 扩展头（`flags=0`、`S5VR` magic @ `+0x20`），通过 `A:\MODS\LIST.TXT` 开机加载（默认全部 `#` 注释关闭）；`KV3` A/B 持久化保存 `S5V12ExtState`（`__core__`, 24B）。
- **MC801 Bank 0/1 DRAM 安全规则（`src/hook.c`）**：
  - Bank 0 (`0x06000000..0x3FFFFFFF`): cached 直访，`0x86xxxxxx` uncached 回映射到 cached VA 再执行 D-Cache 维护；
  - Bank 1 (`0x40000000..0x7FFFFFFF`): **强制 `+0x80000000` uncached 别名读写且跳过 D-Cache 维护**。
- **渲染条带与 scratch 布局（`src/control_center.c`）**：`CC_STRIP_H = 32` 复用 `0x0724D000`（`S5_CORE_SCRATCH_BASE`），省 32 KiB Core `.bss`；逐条带 hash diff + 静止快速路径 + 双缓冲触控表 + 延后异步写盘 + `MODS/` 懒扫描。
- **已根除红线写与新增守卫**：`tests/test_static_guards.py`（172/172）新增源码级禁写 `0x86378xxx`（`p_flash.c`）、`0x0F000000`（`p_sys.c`）、`p_photo.c` HHRS 3 参数签名及 `dist/MODS/*.S5P` CRC/零 VFP 检查。
- **SDK 速查**：使用 `.venv/bin/python tools/build_s5p3.py <src.c> <out.S5P>` 构建零 VFP 兼容插件（参考 `examples/hello_s5p3.c` 与 `s5p3_pkgs/*.c`）。
