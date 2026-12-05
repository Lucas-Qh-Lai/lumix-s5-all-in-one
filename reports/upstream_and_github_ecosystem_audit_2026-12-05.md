# 松下 LUMIX DC-S5 开源破解生态上游更新与 GitHub 近一周新项目深度审计报告

- **审计基准时间**：`2026-12-05`（对比本地仓库 `Lucas-Qh-Lai/lumix-s5-all-in-one` 基线提交 `ace9b91`，`2026-11-29 17:29:03 +0800`）
- **覆盖时间窗口**：`2026-11-29` ～ `2026-12-05`（最近一周）
- **数据来源**：GitHub REST / Search API 实时拉取之仓库元数据、提交记录、Release 说明、分支差异、PR/Issue 讨论及一手源码注释

---

## 一、执行摘要（Executive Summary）

在 `2026-11-29` 至 `2026-12-05` 的短短一周内，松下 **LUMIX DC-S5（一代 `MC801` / 固件 `V2.90`）** 开源破解生态发生了**代际级架构演进与技术井喷**：

1. **核心基座仓库更替与插件化爆发**：原基座仓库 `LumiMod/lumix-s5-v29-firmware` 已从 GitHub 下线（HTTP 404，仅第三方存档库 `ybh8341/lumix-s5-v29-firmware` 保留至 11 月 28 日快照），由同组织于 `2026-11-29` 创建的 **`LumiMod/Luminol`**（截至本报告时已达 **219 Stars**，最新推送 `2026-12-05`）全面接棒。`Luminol` 从单体 `S5_MOD.BIN` 演进为 **`Base ROM (Safe-Updater v2.1) + S5_DK.BIN (核心微内核) + A:\MODS\*.s5p (可重定位插件)`** 三层架构，并引入 `16 MiB` 托管动态堆、硬件波形图/矢量示波器（`wfm.s5p`）、81 波长全光谱胶片模拟（`spktr.s5p`）、关机闭合快门帘（`shutoff.s5p`）、跨核 Wi-Fi/BLE 网络底座与 LUMIX Lab 兼容等大量新模块。
2. **三大原有上游工具链均已发布重要新版本**：
   - **`rileydeacon/s5-unlocker`**：从 `v1.7` 连续跃升至 **`v2.2.1`**（`2026-12-03`），新增全宽 **CinemaScope**（含 47.95p/48p/50p/59.94p 高帧率）、多档超采 **Open Gate**（6K/4.6K/4.2K/3.84K/2.88K）、原生 **True `24.00p`**、**13 组 400M/200M ALL-I**、**True 10-bit 4:2:2 1080p S&Q**，并将持久化方案迁移至 **8 KiB `postboot2`**。
   - **`LumiMod/Lumix_Tool`**：演进至 **`v0.5.0`**（`2026-12-05`，102 Stars），打通了**免刷 `03_program.bin` 的 `postboot2`（2 KiB）一键 SD 扩展**、**LUT 引擎 v3.8**（新增 CDU CH1 静态通道 + 跨任务帧锁，解决 FINE 连拍漏套问题）、EEPROM 校准备份及一键官固恢复卡制作；其实机排障文档还揭露了 **`0x064759C6` vs `0x06642F5C` 按键路径差异**、**`DCCISW` 缓存一致性陷阱**与**冷插电池通道 4 救砖法**。
   - **`huaimin233/DC-S5-Flash-Delay-Fix`**：发布 **`v1.1.0`**（`2026-11-29` 深夜，晚于本仓整合），新增 **`MBURST v1.4`** 修复外闪 M 档机械高速连拍降速（AF-S 3.55 fps → ~6.66 fps），并在 `huaimin233/Luminol` 分支新增 **AF-only 120fps** 与 DFD 退出短路防护。
   - **`LumiMod/s5-update-bypass`**：发布 **`v0.1.4-exp1`**（`2026-11-29`），新增“不重启原地解灰”受控实验（写 `0x8631801A`、`0x88AA0DE4`、`0x88A749BE`）。
3. **社区衍生技术与近一周新仓库百花齐放**：过去 7 天内围绕 `Luminol` 与 S5 生态新涌现出 **`CeciliaSong/Luminol-S5D`**（1:1 原厂 UI、零 EEPROM 27 国语言解锁、电子快门 RAW Live ND、手持高分辨率、延时 AE 规则）、**`shejicat/Luminol-FormatFactory`**（机内流式 `.HSP→.HIF` / S5→S5M2 `.RW2` / iOS+安卓 Live Photo）、**`yis2014/Lumix_Tool` (`feat/af-boost-streaming`)**（SD 卡流式切换 AF 模型 + 只读遥测）、**`zhy-666-6/luminol-lut-binding`**（按照片格调绑定 LUT/强度/快捷键）、**`a2972693369-cloud/lumix-sync-modded`**（魔改官方 LUMIX Sync）、**`qh7574/lumix-gen1-fw-key-guide`**、**`bobelmassri-cpu/Lumix-Monitor`** 等多个新项目。
4. **必须高度警惕的新风险项**：
   - **`LumiMod/Luminol` 的网络底座 `S5___V29_DEVKIT_NET.bin`** 已有实机严重故障反馈（Issue #76 / #79：无法关机、无法进 USB 服务模式、常规通道 4 失效、LUMIX Lab 闪退），**现阶段严禁盲目合入或推荐刷入**；
   - **5.4K Open Gate (`0x00EF`/`0x00F0`)** 已由真机反馈（Luminol Issue #55）实证 9/9 开录黑屏挂死，已被上游 PR #64 移除；
   - **隐藏手持高像素 `0x502` 路径**已由真机实测（`hhrs.c`）证实硬件 Job `0x76` 永远不触发完成中断（卡死在 13%），不可使用。

---

## 二、已追踪上游仓库更新核查（12 个基线仓库）

> 本地基线参考：`README.md` 与 `lumix-s5-all-in-one-firmware-dev-prompt.md`（截至 `2026-11-29`）。

| 基线仓库 | 原基线状态 | 当前最新状态（2026-12-05） | 是否有实质更新 | 核心变化摘要 |
|---|---|---|---|---|
| `LumiMod/lumix-s5-v29-firmware` | `all-intra-ecdsa-exp1-20261129` | **HTTP 404（已下线/替代）** | **已更替为 `LumiMod/Luminol`** | 原仓库不可访问（`ybh8341/lumix-s5-v29-firmware` 保留了至 `2026-11-28T23:16Z` 的快照）；同日新建 `LumiMod/Luminol` 全面升级为插件化 SDK 架构 |
| `LumiMod/Lumix_Tool` | `v0.2.0` 前后参考 | **`v0.5.0`**（`2026-12-05T09:44Z`，102★） | **重大更新** | 新增 `postboot2` 免刷机一键 SD 扩展向导、LUT v3.8 双通道+帧锁、Safe-Updater v2.1、EEPROM 校准备份、恢复卡制备、`s5-unlocker v1.4~v1.7` 整合 |
| `LumiMod/s5-update-bypass` | `v0.1.3` | **`v0.1.4-exp1`**（`2026-11-29T15:52Z`） | **有更新** | 分支 `fix/no-reboot-experiment` 新增受控“不重启原地解灰”实验，写 `0x88A749BE` 低字节为 `4` 并保存诊断 JSON |
| `LumiMod/s5-emulator` | `2026-11-27` | `974416e4f1`（`2026-11-27T09:00Z`） | 无更新 | 仿真器研究与测试底座能力已合并演进至 `LumiMod/Luminol/qemu/` |
| `LumiMod/s5-autofocus-research` | `af-handoff-2026-11-27` | `4bd563d256`（`2026-11-27T18:32Z`） | 无更新 | 原仓库冻结；后续 AF 研究转向 `yis2014/Lumix_Tool` 的 `AF-Boost v5.0`（SD 卡流式替换与只读遥测） |
| `rileydeacon/s5-unlocker` | `v1.7`（`2026-11-27`） | **`v2.2.1`**（`2026-12-03T22:43Z`，128★） | **重大更新** | 经 `v2.0 → v2.1 → v2.2 → v2.2.1` 连续迭代：CinemaScope 全宽 24/25/48/50/60p、5 档超采 Open Gate、True 24.00p、13 组 ALL-I、10-bit 4:2:2 1080p S&Q、8 KiB `postboot2` 加载器 |
| `huaimin233/DC-S5-Flash-Delay-Fix` | `v1.0.0`（`ADAPTIVE v4.5`） | **`v1.1.0`**（`2026-11-29T16:14Z`，10★） | **重大更新** | 新增 `MBURST v1.4`（修复闪光灯 M 档机械快门 H 连拍降速）；另在 `huaimin233/Luminol` 提交多项闪光修复与 AF-only 120fps |
| `huaimin233/Panasonic-S5-flash-with-real-time-preview-` | `v1.0.0`（`2026-11-28`） | `081ce5c235`（`2026-11-28T13:01Z`，11★） | 独立仓无更新 | 主仓库未再更新；但作者将其与 TTL 优化合并入 `Luminol/plugins/flash.c`，并在 `feat/flash-ttl-burst-fn2-iso` 等分支修复了 ISO 上限退出等问题 |
| `huaimin233/S5-Custom-Menu-Background` | `v1.0.0`（`2026-11-28`） | `22cb929481`（`2026-11-28T15:36Z`，4★） | 独立仓无更新 | 独立仓无更新；`Luminol/plugins/menu_bg.c` 已将其演化为 `960×640` `.S5B` 资产 + NEON 混合 + LiveView 自动停用 |
| `williamwu1234/S5-reverse-engineering-core` | `2026-10-14` | `0f5703ea99`（`2026-10-14T17:19Z`，2★） | 无更新 | 作者近期无新增公开提交 |
| `yis2014/Lumix_S5` | `2026-11-25` | `224d85eeba`（`2026-11-25T16:56Z`，98★） | 原仓无更新 | 原仓库无更新；但作者于 `2026-12-02` Fork `LumiMod/Lumix_Tool` 并新建 `feat/af-boost-streaming` 分支推出 **`AF-Boost v5.0`** |
| `Siegfried82/s5-qemu-research` | `handoff-full-20261125` | `60d8167ab6`（`2026-11-25T09:53Z`） | 原仓无更新 | 主力工作已转入 `LumiMod/s5-update-bypass`、`Luminol` 与 `Siegfried82/lumix-s1m2-research`（`12-03` 更新 PR #9 S5/S5M2 证据对齐及 PR #12/#14 校验） |

---

## 三、已知上游更新与作者新技术深度解析

### 3.1 `LumiMod/Luminol`（取代 `lumix-s5-v29-firmware`，219 Stars）

`LumiMod/Luminol` 是 `LumiMod` 组织（核心维护者 `@mide233`、`@USER-HFC`、`@Liiii007`、`@dsh` 协作及众多社区 PR 贡献者）在 `2026-11-29` 推出的新一代模块化固件开发套件（DevKit），架构与本仓库当前采用的 `Mode-A` 相比有以下核心代差：

1. **三层解耦架构与 SSOT 注册表 (`registry/s5_v29.json`)**：
   - **Layer 0 底座固件 (`S5___V29_DEVKIT_BASE.bin`)**：UPD 外壳为 `0x0300`（`S5___V30.BIN`），机身显示为 `0x0200`（`0x063B0000/02` 改为 `Ver.2.0`，从而允许日常直接放官方 `S5___V29.bin` 在常规菜单一键降回原厂，无需绕过版本门控）。在 `0x070F8000` 植入 **Safe-Updater v2.1 机内防变砖硬门禁（`5,224 B`）**，在 `0x070FA000` 植入超薄 Stage-1 Loader，**47/48 分区与官方 V2.90 零字节差异**。
   - **Layer 1 热加载核心 (`A:\S5_DK.BIN`, ABI v3)**：加载到 `0x07100000`（`256 KiB` 槽位），包含：
     - **链式动态 Hook 引擎 (`s5_hook.c`)**：支持 `128` 个 Hook 站 / `256` 个节点尾插式串联，并自带 `49` 条固件红线防火墙（`s5_redlines.h`），所有功能 Hook 不再写死 NAND，全部运行期挂载与原子卸载；
     - **核心托管 `16 MiB` DRAM 堆 (`s5_heap`)**：向官方 `0x067E2E80` 分配器批发 1 个大句柄（附 `0x07200000` `"S5HP"` 热重启防泄漏守卫，早启动/QEMU 回退至 `07_postboot3` 尾洞 `0x079FC000..0x07EE6FFF` 的 `4.92 MiB`），彻底解除以往插件/音效 3 MiB 的静态内存窘境；
     - **多段插件竞技场（`1,012 KiB`）**：`Arena 0 (0x07205000, 392K) + Arena 1 (0x07140000, 512K) + Arena 2 (0x070DD000, 108K)`，支持最多 `16` 个插件共存；
     - **原生 FDL 矢量字库 UI + 统一按键服务 `s5_key` + KV 存储 + USB-C PTP DevLink (`0x07F6943E`)**：不再打包外部 TTF 字库，直接调用机内 `20_osdover.bin` 原厂矢量字体，并支持 USB-C 免拔卡热更新与遥测调试；
     - **连续启动崩溃熔断 (`0x07202000`)**：连续 2 次加载失败自动进入 `safe_mode`。
   - **Layer 2 可重定位插件 (`A:\MODS\*.s5p`, `S5P1` ABI v2)**：按 `A:\MODS\LIST.TXT` 顺序加载（严格 FAT32 8.3 短文件名）。

2. **Safe-Updater v2.1（PC 端 + 机内双向防变砖门禁）**：
   - `safe-updater/tools/verify_s5_v29_flash_safety.mjs` 硬锁全部 **23 个不可解锁分区**（含 `loader1~3`、`storage`、全部 `eep_*` 校准、`usbcharge` 外部 STM32 MCU、`zboot`、`dtb` 等）以及 `03_program.bin` 的 **48 个保护区间（`1,965,678 B`）**。
   - 机内门禁在常规菜单/服务模式更新时由相机 CPU 自检拦截异常包，而通道 4（`MC801.upd`）与附件 UPD 解包器直通跳过，保证任何时候能纯离线救砖。

3. **重点新增与升级插件能力**：
   - **`v_patch.s5p`（融合视频解锁）**：详见 `docs/VPATCH_OPENGATE_PITFALLS.md`。Luminol 总结了 6 个踩坑根因——**放弃修改 `0x06462C34` / `0x066931B8` 等全局指针并在 `.bss` 扩表**（因为 `03_program.bin` 有 74 处硬编码依赖 `0x08A68300..0x08A68D50` 布局），改用 **6 处 Clean Hook + 零 Hook 直写 `0x067E6DD8` 格式跳表 + 实时同步 `0x08A6836C`（上限 92 项）**，在保留 100% 原厂档位下扩展 **64 项 NTSC/PAL MOV 菜单**、**6 组 400M ALL-I + 3 组 FHD ALL-I**、99h59m59s 不限时与 **91.00 MiB 固定 HEVC 池红线保护**（允许 `0x1054/56` 265M、`0x1055/57` 210M，严锁 `0x1058/59` 与 `0x00ED` 在原厂 200M / VBV2=182,400）。同时在其 `fix/stability-net-lumixlab` 分支合入 **PR #64 移除了必现黑屏挂死的 5.4K Open Gate (`0x00EF`/`0x00F0`)**。
   - **`wfm.s5p`（硬件波形图与矢量示波器）**：突破了本仓 `HANDOFF.md` 第 4.2 节此前“未证伪前严禁盲调”的阻碍！`plugins/wfm.c` Hook `05_postboot1` @ `0x0727BEC2`（`0x0733E5C8` 的唯一调用点，原厂每帧强关硬件示波器），直接在松下 OSD 任务内调用 `AVIO_SetWfm @ 0x0678DA82` 与 `WFM_SetConfig @ 0x0658BE58` / `VSC_SetConfig @ 0x0658C04A`，实现 **零 CPU 像素开销** 的亮度波形图与矢量示波器，支持 3 种尺寸、50%/75%/100% 硬件透明度、四角停靠、LCD (`960×640`)/EVF (`1024×768`) 自适应及可选 1px OpenVG 外部 IRE 刻度。
   - **`lut17.s5p`（大幅提速与格调联动）**：升级至 **`pri=222` 三核 SMP + 交错 NEON + 黑白单通道快路径 + 64B 条带缓存**（24MP JPEG 直出实测 ~450 ms/张）；支持原生枚举目录与直接解析 `.VLT`/`.CUB`/`.S5L`（免 PC 端预烘焙）；PR #45 增加**「匹配当前格调」**按 LUT 标签自动过滤；PR #65 修复高分辨率模式 96MP JPEG 漏套 LUT；PR #75 补齐 V2.90 照片格调映射。
   - **`shutoff.s5p`（PR #50 已合入）**：纯 RAM 单次触发、零 SD I/O，在物理关机时闭合机械焦平面后帘防尘，下次开机由原厂 `task67` 自动重上弦恢复（带电池电压与 `MSHUT` 硬件锁安全检测）。
   - **`cinhud.s5p` & `dualiso.s5p`（PR #13 已合入）**：`cinhud` 提供录制红框、多画幅参考线与顶部/底部状态栏（含 NTC 温度/高温告警/10h+ 计时）；`dualiso` 基于 32-bit 原子 CAS 手动锁定双原生 ISO 档位。
   - **`spktr.s5p` [Beta]（PR #42 已合入）**：81 波长全光谱物理胶片/放大机/相纸模拟管线（20 胶卷 × 8 相纸，CAM16-UCS 色域压缩、10-bit HLG `.HSP`、9³ 实时监看），与 `lut17` 互斥。
   - **`sfx.s5p`**：借助 16 MiB 核心堆支持 28 个槽位自定义 `48 kHz .WAV`，断电持久化；`PR #53` 修复 WAV 重采样溢出。
   - **`lidareye.s5p` [不稳定测试版]**：在 `09_postboot5.bin` 绕过 `0x07F60C80..0x07F60C96` 的 S5D 专属 PTP 门禁（`0x03010031/32` → `0x065D2710` cmd `0x68/0x69`），并通过重定向 5 处指针纯 RAM 伪装为 `DC-S5D`（零改写 `eep_fix`），试图让老 S5 支持 DJI LiDAR 激光跟焦（目前仅 QEMU 通过，未实机联调）。
   - **`netssh.s5p` + `lumixlab.s5p` + `S5___V29_DEVKIT_NET.bin` [⚠️ 高风险警告]**：利用 CPU3 Linux 3.18.18 独占的 MT6630 Wi-Fi/BT 与空闲 ICC 通道 `0xC002`（`/dev/icc2`）+ `0x87A00000` 384 KiB 共享内存，实现 Wire v2.0 远程调试及 LUMIX Lab v3.1.0 免改 App 兼容。但 **Issue #76 / #79 报告多位实机用户刷入 `DEVKIT_NET.bin` 后出现无法关机、无法进 USB 服务模式、常规无法进通道 4、连接闪退/断流等严重问题**，`fix/stability-net-lumixlab` 分支正在紧急修补，**现阶段严禁轻易合入或向用户推荐**。
   - **值得关注的 Open PRs & Issues**：
     - **PR #73**（`@choedak94`）：LUMIX Flow USB 实时取景模式（将 S5 伪装为 `DC-S9` PID `0x2384` 对接官方 LUMIX Flow App）；
     - **PR #80**（`@CeciliaSong`）：`lvcnd.s5p` 电子快门 RAW Live ND；
     - **Issue #82**（`@wangwwwc`）：证实开机后 HUD 与实时 LUT 需按一次实体键才生效（根因与我们 `HANDOFF.md` 遗留问题同源！）；
     - **Issue #83**（`@wangwwwc`）：提议劫持 Q.Menu「滤镜效果」格（`0x08CC1962 == 0x0016` + `0x08CC1C08`）作为免退取景的 LUT 快速选择条。
   - **未合并分支**：`feat/photo-frame`（`pdeco.s5p` 机内相框/水印插件）、`fix/sd-speed-analysis`（`docs/SD_DRIVER_SPEED_ANALYSIS.md` S5 SD 驱动逆向与提速分析）、`fix/stability-net-lumixlab`（28 个稳定化与社区 PR 合集提交，尚未合入 `main`）。

---

### 3.2 `rileydeacon/s5-unlocker`（`v1.7` → `v2.2.1`）

`rileydeacon` 在 `2026-12-01` 至 `2026-12-03` 连续发布了 **`v2.0`、`v2.1`、`v2.2`、`v2.2.1`** 四个大版本更新（共 31 个提交），技术变化非常显著：

1. **全新的媒体模式矩阵**：
   - **5 档超采样 Open Gate（3:2，10-bit 4:2:0 HEVC）**：新增除 `6K (5952×3968)` 之外的 **`4.6K (4608×3072)`、`4.2K (4224×2816)`、`3.84K (3840×2560)`、`2.88K (2880×1920)`**，支持 `23.98p`、**True `24.00p`**（NTSC）和 **`25.00p`**（PAL），以及 `200M / 150M / 100M / 72M` 码率可选（解决了早期 PAL 25p Open Gate 重启掉回 FHD 50p 的 BUG-005）。
   - **全宽 CinemaScope（约 15 ms 果冻效应，IMX410 全宽无水平裁切）**：
     - `24p / 25p`：`CS6K (5952×2432)`、`CS4K (4096×1664)`、`UHD Wide (3840×1536)`、`CS3K (2880×1152)`；
     - **High-FPS CinemaScope（可选，替换原厂 4K 50p/60p 10-bit 槽位）**：`3840×1600 @ 47.95p / 48.00p`（NTSC）、`3840×1664 @ 59.94p`（NTSC）/ `50p`（PAL）。
   - **原生 True `24.00p` 4K UHD**：`4K 24.00p 150M 10-bit 4:2:2 LongGOP`（不替换原厂档位）。
   - **13 组原生 NTSC ALL-I（10-bit 4:2:2）**：400M 档覆盖 C4K、4K UHD 及 **4K Anamorphic 4:3 (`3328×2496`)** 的 `23.98p / 24.00p / 29.97p`，加 200M 1080p（`23.98p / 24.00p / 29.97p / 59.94p`）。
   - **True 10-bit 4:2:2 1080p S&Q（`QID 0x0026`，仅限 NTSC 23.98p）**：最高 120fps，实际输出真 10-bit 4:2:2 H.264（菜单仍显示 `8-bit 4:2:0`；已修复早期误伤 PAL S&Q 导致 25p 120fps 损坏的 Issue #23）。
2. **持久化载体与缓存修复**：
   - **Always On 模式改写 8 KiB 加载器到 `postboot2`**（`0x070DD000` / `0x870DD000` 16 扇区 `FLASH_STUB_8K`，Hook 位于 `0x866930EA` 录制质量入口，需进一次 `Menu → Video → Rec Quality` 激活）；
   - 在持久化与纯 RAM 桩代码中使用 **`0x0640FE02` (`DCCISW` clean+invalidate)**；
   - `v2.2.1` 热修复 Issue #25：关闭 CinemaScope High-FPS 时非 CinemaScope 模式（含 6K Open Gate）误落入 `6000×2436` 裁剪导致竖向拉伸/开录死机的问题。
3. **遗留已知问题**：Issue #26（open）报告 `v2.2.1` NTSC 下开启 CinemaScope 24+48 时手动对焦放大取景会出现画面异常。

---

### 3.3 `LumiMod/Lumix_Tool`（`v0.2.0` → `v0.5.0`）

由 `@USER-HFC` 主导（与 `@Liiii007` 协作），在 `2026-12-01` ~ `2026-12-05` 密集迭代至 **`v0.5.0` 正式版**（Windows + Android 双端），核心技术突破包括：

1. **免刷 `03_program.bin` 的「一键 SD 扩展」（Dual-Mode Flash-Free Loader）**：
   - 提供 **Pure RAM（临时）** 与 **`postboot2` 2 KiB 引导器（电池持久，不刷 `program.bin`）** 两种模式，将扩展触发入口挂在「在线使用手册」（`0x068A35A4`）下，配合 5 步全屏向导完成 SD 卡准备与 `S5_DK.BIN` 装载。
   - **两篇极具价值的实机排雷 RCA 文档**（对任何 S5 开发者都必读）：
     - [`docs/LUMINOL_POSTBOOT2_POSTMORTEM.md`](https://github.com/LumiMod/Lumix_Tool/blob/main/docs/LUMINOL_POSTBOOT2_POSTMORTEM.md)：证实 **`0x064759C6 → 0x06643680` 仅处理串口/脚本模拟按键（`queue 115`），真机所有物理按键走 `0x06642F5C → 0x066BFD22`**；v2 直接 Hook 叶子函数 `0x066BFD22` 导致待机电源监测小栈溢出，电源开关 OFF 时黑屏不开机、ON 时按键全失灵，并验证了**「冷插电池通道 4 救砖法」**（卡插 `MC801.upd` → 拔电池 → 拨盘转自拍计时 → **开关先拨 `ON`** → 按住 `AF-ON + PLAY` → 插入电池直入通道 4 盲刷）。
     - [`docs/LUMINOL_POSTBOOT2_V3_FREEZE_RCA.md`](https://github.com/LumiMod/Lumix_Tool/blob/main/docs/LUMINOL_POSTBOOT2_V3_FREEZE_RCA.md)：解释 v3「点在线手册即卡死」根因——**在运行中 RTOS 用 High-VA (`0x86xxxxxx`) 修改 Cached Low-VA (`0x06xxxxxx`) 代码后，仅调用 `0x0640FF76` (`DCCSW` clean-only) 而未作废 L2 缓存，导致 I-Cache 重取命中 L2 陈旧指令并无限重入**。v4 修正后实机通过。
2. **LUT 引擎 v3.8**：针对 Issue #27（FINE 连拍每两张有一张未套 LUT），新增 **CDU CH1 静态 JPEG 通道支持与跨任务帧锁**，避免双通道并发覆盖。
3. **安全更新与救砖工具箱**：整合 `Safe-Updater v2.1`、EEPROM 只读校准备份、`feat(restore)` 内置协议下载官方 V2.9 并自动制备 `S5___V29.bin` / `MC801.upd` 恢复卡，同时修复了 Issue #17（`0x08A6844C` 锚点误判官方 V2.9 机身的问题）。

---

### 3.4 `huaimin233` 闪光灯系列与 `Luminol` 分支（`v1.1.0` + 社区分支）

1. **`huaimin233/DC-S5-Flash-Delay-Fix` `v1.1.0`（`2026-11-29T15:51Z`，晚于本仓 `14:32` 构建）**：
   - 新增 **`MBURST v1.4`（修复外置闪光灯 M 档机械高速连拍降速）**：
     - 实测 AF-S 机械快门 H 连拍从原厂 **`3.55 fps (281.5 ms)` 提升至 `~6.66 fps (150.2 ms)`**（神牛 iT32 1/128 功率 85 张连拍零黑帧/零漏闪），AF-C 解除强制降单拍恢复至 ~5 fps；
     - 技术实现：使用 `0x86378700..0x863788FF`（512 B 独立代码洞，`MBURST_STATE @ 0x86378880`，**与本仓现有一切代码洞零重叠**）+ 8 处 BL Hook（含 `0x86819028` `compute_capture_mode`、`0x867207F4` 连拍 LV 模式选择、`0x86710F66` 帧帧重臂 `[0x08B441EC+0x232]` `ARM_MAIN_FLASH` 以维持硬件 X-sync），带 5 重硬件门禁，切回 TTL 或关灯 100% 透传原厂。
2. **`huaimin233/Luminol` 分支新增改进**：
   - **`PR #23`（已并入 Luminol）**：解耦闪光灯跳闪汇报与镜头对焦距离，移除体验不佳的 `DFD120` 帧率模式，新增机内帮助页；
   - **`PR #48`（已并入 Luminol）**：在 `EVF120` 模式下保留 `TBL18` 原厂 `cfg` 指针，修复 AF 异常；
   - **`PR #37`（已并入 Luminol）**：新增 TTL 首张测光极速连拍模式，并修复 `Fn2` 实时预览中 ISO 到顶继续加导致意外退出的问题；
   - **`fix/flash-dfd-exit-af120-v2`（PR #54，已进入 `Luminol/fix/stability-net-lumixlab`）**：防护 120fps DFD 退出短路（`0x866646B4`），并新增 **AF-only 120fps**（仅在对焦期间动态拉升 120fps）。

---

### 3.5 `LumiMod/s5-update-bypass`（`v0.1.3` → `v0.1.4-exp1`）

- 在 `2026-11-29` 发布预发布版 **`v0.1.4-exp1`**（`fix/no-reboot-experiment` 分支）：
  - 为排查部分机身（约 25% 反馈）保留电池开关机重启仍清除 `0x8631801A` 的问题，新增实验性按钮「实验：全跳签 + 不重启原地解灰」，除写 `0x8631801A=1` 和清 `0x88AA0DE4` 低字节外，额外修改 **`0x88A749BE` 低字节为 `4`**（保留高字节）以使“固件更新”菜单原地解灰，并保存准备阶段诊断 JSON 至 `Downloads/S5UpdateBypass-diagnostics/`。
  - 注意：`v0.1.4-exp1` 文档明确强调该路径尚属待实机验证实验；而本仓库 `ace9b91` 已针对 `v0.1.3` 实机总结出**「断开 → 拔 USB → 不重启直接进固件更新」**的等价无重启实机可行流程。

---

### 3.6 `yis2014/Lumix_Tool`（`feat/af-boost-streaming`）

- 原 `yis2014/Lumix_S5` 仓库无新提交，但作者于 `2026-12-02` Fork `LumiMod/Lumix_Tool` 并在 `feat/af-boost-streaming` 分支推出 **`AF-Boost v5.0`**（`af_boost.s5p` + 桌面配套工具）：
  - **零 NAND 改写 SD 卡流式切换 AI 模型**：Hook `0x067E077A`（6 类模型）与 `0x067E07A6`（人像模型）加载调用点 `0x068099B6`，按 `32 KiB` 分片（每 `256 KiB` 让出 CPU）从 SD 卡流式加载增强版模型（`V4 Ultimate 0.75f` / `V3 Portrait`），并支持一键切回 100% 原厂 NAND 模型；
  - **只读 CEVA-XM4 遥测**：仅在 `0x067D1830` 挂载只读统计钩子，**绝不篡改 `ceva_raw` 槽位**（规避了此前 `s5-autofocus-research` 误报飙升问题），自动记录 `A:\MODS\AF\BENCH_ST.CSV`、`BENCH_US.CSV` 与对比报告 `COMPARE.TXT`。

---

## 四、近一周（2026-11-29 ～ 2026-12-05）GitHub 新项目全景

通过 GitHub 全站多维度检索与核心贡献者账号追踪，过去 7 天新创建且与松下 S5 破解/工具链直接相关的公开仓库汇总如下：

### 4.1 直接面向 DC-S5 固件破解与机内插件的新仓库（7 个）

| 仓库 | 创建 / 最新推送 | Stars | 定位与核心技术亮点 |
|---|---|---|---|
| **[LumiMod/Luminol](https://github.com/LumiMod/Luminol)** | `11-29` / `12-05` | 219 | **新一代总底座与插件生态**（详见第 3.1 节）。含 14+ 插件、Safe-Updater v2.1、16 MiB 堆、QEMU `pvc03v` 全链仿真。 |
| **[CeciliaSong/Luminol-S5D](https://github.com/CeciliaSong/Luminol-S5D)** | `12-01` / `12-05` | 2 | **基于 Luminol 的原厂风格旗舰精简版**（60 提交超前上游，真机 DC-S5D 验证；兼容原版底座免重刷替换 `S5_DK.BIN`）：<br>1) **1:1 复刻松下原厂 Sub-Page 菜单**（后屏滑动高亮/松手进入、EVF/HDMI 自动屏蔽触控、三拨盘方向对齐、EVF `1024×768` 等比缩放、`DISP.` 气泡）；<br>2) **`cn_lang.s5p`**：纯 RAM 零 EEPROM 解锁机内全部 **27 国原生语言**（Hook `05_postboot1` @ `0x0736368A` `osd_set_lang`）；<br>3) **`lvcnd.s5p`（PR #80）**：Hook 实时视图合成三核 Bayer 叶函数 `0x06794B3E`，将“取亮”改为随机舍入“逐帧平均”，实现**电子快门无限帧 RAW Live ND**；<br>4) **`hhrs.s5p`**：实证 `0x502` 手持路径硬件 Job `0x76` 死锁后，基于 **原厂 `0x501` 8 帧方案 + 放开 IBIS 门禁 + `MODE2`** 实现真正可用手持高像素，并解锁高分快门 `60s..1/8000s` 与原生最高 ISO；<br>5) **`timelaps.s5p`（PR #66）**：打破延时摄影 A 档+Auto ISO `1s` 快门封顶，支持 ISO 优先/快门优先（最高 `30s`）。 |
| **[shejicat/Luminol-FormatFactory](https://github.com/shejicat/Luminol-FormatFactory)** | `12-02` / `12-02` | 0 | **机内 O(1) 流式格式工厂插件 `fmtfac.s5p`**：<br>1) HLG `.HSP` → 标准 10-bit HEIF（`.HIF`/`.HEIC`，无损重封装保留 BT.2020 `nclx`）；<br>2) DC-S5 `.RW2` → DC-S5M2 `.RW2`（2-Pass 流式改 `RawFormat 6→8`，让 Lightroom 直接按 S5M2 色彩配置识别）；<br>3) **机内实况照片（Live/Motion Photo）**：支持 iOS 配对 `.JPG+.MOV` 与安卓/小红书/OPPO ColorOS 16 单文件 Motion Photo，Hook `0x068263CE` 实现 3 秒智能限录。 |
| **[shejicat/Luminol-Flash](https://github.com/shejicat/Luminol-Flash)** | `12-02` / `12-03` | 0 | `Luminol` 生态独立开源的 4 合 1 闪光优化插件源码仓库（MIT，已同步 V0.9.6 表驱动 TTL/burst/Fn2 分发）。 |
| **[zhy-666-6/luminol-lut-binding](https://github.com/zhy-666-6/luminol-lut-binding)** | `12-01` / `12-03` | 3 | 基于 `Luminol` 的补丁（`lut17-style-binding.patch` + 预编译 `S5_DK.BIN` & `lut17.s5p`）：允许标准及自定 1–4 每种照片格调**分别独立保存 LUT 文件、强度（0%~100%）以及“切 LUT”/“调强度”两个实体快捷键**。 |
| **[xibaibaibai/S5-LUT-Tag-Converter](https://github.com/xibaibaibai/S5-LUT-Tag-Converter)** | `12-04` / `12-04` | 0 | Windows 工具，用于将 `.cube` 转换为带 `Luminol` 照片格调标签（Photo Style Tag）的 `.S5L` 文件。 |
| **[ybh8341/lumix-s5-v29-firmware](https://github.com/ybh8341/lumix-s5-v29-firmware)** | `11-29` / `11-28` | 6 | 已下线 `LumiMod/lumix-s5-v29-firmware` 的公开代码与预编译二进制备份存档（`Siegfried82` 提交至 `1d1399bb`）。 |

### 4.2 近一周新推出的 S5 配套工具、逆向笔记与监看 App（4 个）

| 仓库 | 创建 / 最新推送 | Stars | 说明与技术价值 |
|---|---|---|---|
| **[a2972693369-cloud/lumix-sync-modded](https://github.com/a2972693369-cloud/lumix-sync-modded)** | `12-01` / `12-01` | 0 | 基于官方 Android `LUMIX Sync v2.0.15` 注入 `classes3.dex`（`v1.0.0`）：提供 USB-C PTP 直连监看（受机身限制 `1024×576@30`）、UVC 采集卡监看、以及手机 OTG 进服务模式写 **19 半字 6K/5.9K RAM 解锁 + ID1 提示音替换**。（其致谢清单中已引用本仓库 `Lucas-Qh-Lai/lumix-s5-all-in-one`）。 |
| **[qh7574/lumix-gen1-fw-key-guide](https://github.com/qh7574/lumix-gen1-fw-key-guide)** | `11-30` / `11-30` | 0 | 系统化记录松下一代全画幅（`pvc03v`：S1/S1R/S1H/S5）UPD v2 容器偏移规则（数据偏移相对 `0x200`）、**5 轮 AES-128-CBC** 判据与只读 USB 服务模式提取明文密钥表的方法论（不含密钥与固件），作者随后于 `12-04` 又新建了 [qh7574/s1-emulator](https://github.com/qh7574/s1-emulator)。 |
| **[bobelmassri-cpu/Lumix-Monitor](https://github.com/bobelmassri-cpu/Lumix-Monitor)** | `11-29` / `11-29` | 2 | Android OpenGL ES 3.0 Cinema 无线监看 App（针对 S5 Wi-Fi UDP 流，衍生自 `BorisPatloch/lumix-monitor` 架构）：支持 17/33/64³ `.cube` 分屏擦除、EL Zone、波形/RGB Parade/矢量（含肤色线）/直方图、洋葱皮、帧导出 EXIF 及机内 H.264 代理录屏。 |
| **[lhsheung/LUMIX-LUT-Manager](https://github.com/lhsheung/LUMIX-LUT-Manager)** | `12-02` / `12-03` | 15 | 本地 LUMIX LUT 管理工具（当前 `v1.4.2`），支持按照片格调自动重命名、目录下载缓存与管理（`ybh8341` 亦已 Fork）。 |

*(注：另有相邻机型同期新建仓库可供了解生态动向，但**不适用于一代 S5**：`LoredCast/lightbulb` [S5 II，12-03 创建]、`Gordon-shin/lumix-s5m2x-research` [S5M2X，12-02 创建]、`iampaulc/open-camera-firmware` [126 款机型通用解析工具，11-30 创建，57★]。)*

---

## 五、对本仓库 (`lumix-s5-all-in-one`) 架构与悬案的直接启示

1. **解释并定位本仓库 `HANDOFF.md` 4.3 节「控制中心点击退回像素刷新 / `S5_MOD.BIN` 未生效」悬案**：
   - 本仓 [loader/s5_loader.c](../loader/s5_loader.c) 仅在底座挂接了 `0x064759BE`（`0x11F001` raw input）、`0x064759C6`（`0x11F002` 软键）和 `0x068596AE`（`像素更新 -> 控制中心`）；而 `Lumix_Tool` 实机逆向与 `Luminol` 已证实：
     - 软键路径 `0x064759C6` 在真机物理操作下不触发，真机物理按键走 `0x06642F5C -> 0x066BFD22`；
     - 且 `Luminol#82` 亦证实真机在**第一次物理按键前**取景/OSD 钩子未触发，而 `ldr_raw_input_hook (0x064759BE)` 若因 `ldr_ready_drives()` 首检或状态位判断设下 `probed=1` 或进入设置菜单时 `FN_FS_CHECK_DRIVE` 表现与预期不同，也会导致 `S5_MOD.BIN` 未被装载而透明回退。
   - **同时必须汲取上游血泪教训**：绝不可直接 Hook 叶子函数 `0x066BFD22`（会引发待机任务栈溢出变砖），而应在 `0x06642F5C` 做严格上下文检查；在运行期修改 Low-VA 代码后必须使用 **`0x0640FE02` (`DCCISW` clean+invalidate)** 而不是仅 clean，避免 L2 陈旧缓存死锁。
2. **视频解锁方案需要重新评估**：
   - 我方目前 `mod/mod_video.c` 借鉴的 `s5-unlocker v1.7` 指针重定向扩表（`0x06462C34` / `0x066931B8`），已被 `Luminol` 实机排查文档列为**“坑 1：存在 74 处原厂布局假设与边界风险”**，且上游 `Luminol` 已转向 **6 Hook + `0x067E6DD8` 格式表直写 + 实时刷新 `0x08A6836C`（≤92 项）+ 91 MiB HEVC 红线**；而 `s5-unlocker v2.2.1` 则展示了下采样 Open Gate、CinemaScope、True 24.00p、400M ALL-I 与 10-bit S&Q 的实机可行性。
3. **本仓 `HANDOFF.md` Backlog 中的两项难题已被上游攻克**：
   - **S1H 硬件波形图 (`AVIO_SetWfm @ 0x0678DA82`)**：参数契约与 OSD 任务调法 (`0x0727BEC2`) 已在 `Luminol/plugins/wfm.c` 完全解开；
   - **ALL-I / 1080p 高帧率 / 手持高像素**：`Luminol` (`v_patch.c`) 与 `s5-unlocker v2.2.1` 已实机跑通 13 组 ALL-I + 10-bit 1080p S&Q，`CeciliaSong/Luminol-S5D` (`hhrs.c`) 已证实可用 `0x501` 路线实现手持高像素。

---

## 六、明确优先级的升级建议（Roadmap）

### P0（最高优先级 · 立即执行：安全性与实机加载闭环）
1. **实机排查 `S5_MOD.BIN` 加载状态并修复物理键/缓存同步基线**：
   - 按 `HANDOFF.md` 优先用服务模式只读 `0x870FC000` (`S5ModTable`) 确认实机 `loaded / probed / load_err / drive_idx`；
   - 核对并评估将底座物理键入口对齐至 `0x06642F5C`（严格遵循非叶子函数调用点与大栈条件，严禁 Hook `0x066BFD22`），并检查 `mod/mod_mem.h` 对已执行代码的缓存操作是否升级为 `DCCISW (0x0640FE02)`，消除任何高/低 VA 别名 L2 陈旧缓存隐患。
2. **立即更新刷机/救砖文档与外部依赖链接**：
   - 将 `S5UpdateBypass` 引用更新至 **`v0.1.4-exp1`**（保留现有实测有效的“断开→拔 USB→不重启直接进固件更新”，将不重启原地解灰标注为实验选项）；
   - 在 [docs/REAL_CAMERA_TEST_GUIDE.md](../docs/REAL_CAMERA_TEST_GUIDE.md) 与 `README.md` 的 Tier 4 救砖流程中补充已真机验证的**「冷插电池通道 4 盲刷法」**（对付开机黑屏/按键挂死情况），并明确标注 **`DEVKIT_NET` 网络底座当前存在严重变砖/卡死风险（Issue #76）、`5.4K Open Gate (0x00EF/0x00F0)` 必死、手持高像素 `0x502` 路径硬件 IRQ 永不返回**；
   - 将原失效链接 `LumiMod/lumix-s5-v29-firmware` 更新标注为“已下线并由 `LumiMod/Luminol` 接替（旧基线归档参考 `ybh8341/lumix-s5-v29-firmware`）”。
3. **用 `Safe-Updater v2.1` 安全校验器交叉审计本仓双底座镜像**：
   - 引入或对照 `LumiMod/Luminol/safe-updater/tools/verify_s5_v29_flash_safety.mjs` 的 23 个硬锁分区 + 48 个 `03_program.bin` 核心保护区规则，在本地对 `dist/S5___V30_stock_ecdsa.bin` 与 `dist/S5___V30.bin` 做独立二次核验。

### P1（高优先级 · 低风险高回报功能合入与底座无损升级）
1. **合入 `huaimin233` `MBURST v1.4`（M 档闪光连拍修复）+ `AF-only 120fps` + `PR #48`**：
   - `MBURST v1.4` 占用 `0x86378700..0x863788FF`，与本仓库现有 `0x86370000..0x863786FF` 闪光代码洞完全无碰撞；同时合入 `huaimin233/Luminol` 的 `DFD` 退出短路防护与 `TBL18 cfg` 保留修复，直接在 `mod/mod_ttl_flash.c` 与控制中心新增 `M 档连拍提速` 开关及 `AF-only 120fps` 选项。
2. **重构/升级 `mod/mod_video.c` 视频解锁架构**：
   - 借鉴 `Luminol/plugins/v_patch.c` 的 **6 Hook + `0x067E6DD8` 格式跳表直写 + 91 MiB HEVC 红线**，彻底消除对 `0x06462C34/40` 等旧指针改写路径的隐患；
   - 对照 `rileydeacon/s5-unlocker v2.2.1`，经由 QEMU 与实机验证后逐步开放 **True `24.00p`、10-bit 4:2:2 1080p S&Q (`QID 0x0026`)、稳定 ALL-I 400M/200M 档位及全宽 CinemaScope**（作为控制中心可选模式，保留原厂全部档位且确保与 Open Gate 严格隔离，避免 `v2.2.1` #25/#26 类越界裁剪问题）。
3. **接入硬件波形图/矢量示波器 (`wfm`) 与关机快门帘 (`shutoff`)**：
   - 两者均已由 `Luminol` 在真机跑通且与本仓库 `Mode-A` 内存布局兼容（`wfm` Hook `0x0727BEC2` 调用 `AVIO_SetWfm @ 0x0678DA82` 零 CPU 开销；`shutoff` 纯 RAM 零 SD I/O），可直接以独立开关形式加入 `S5_MOD.BIN` 与控制中心。

### P2（中优先级 · 摄影创作增强与 LUT 管线现代化）
1. **移植独立纯 RAM 创作插件**：
   - 从 `CeciliaSong/Luminol-S5D` 评估移植 **`lvcnd`（电子快门 RAW Live ND）**、**`hhrs`（`0x501` 8 帧手持高像素 + 60s/扩展 ISO）**、**`timelaps`（延时摄影 AE 优先规则）** 与 **`cn_lang`（零 EEPROM 27 国语言解锁，方便海外/日版机器）**。
2. **升级 LUT 管线与控制中心交互**：
   - 借鉴 `Luminol` `lut17` 的 3 核 SMP + NEON 提速、直接解析 `.VLT`/`.CUB`（减少对 PC 端预烘焙依赖）、高分辨率模式漏套修复（PR #65），以及 `zhy-666-6` 的按照片格调绑定独立 LUT/强度能力；同时关注 `Issue #83` 劫持 Q.Menu「滤镜效果」格的高效交互方案。
3. **长期架构路线决策（保持 `Mode-A` 整合 vs 对接 `Luminol` `S5P1` 插件生态）**：
   - 评估是否在保留本仓极薄 Mode-A 底座与离线验证矩阵的基础上，让 `s5_loader.c` / `S5_MOD.BIN` 兼容加载外部 `.s5p`（`S5P1` ABI v2）插件，或同时适配 `Lumix_Tool v0.5.0` 的 `postboot2` 免刷 `03_program.bin` 方案以进一步降低用户首次刷机门槛。

### P3（低优先级 · 持续观察暂不合入）
- **暂缓合入 `DEVKIT_NET`（`s5netd` / `lumixlab` / `netssh`）与 `lidareye`**：待 `LumiMod/Luminol` 的 `fix/stability-net-lumixlab` 分支合入并经大量实机确认解决死机/无法关机（Issue #76）后再行评估；
- **持续观望模块**：`spktr`（SpektraFilm Beta）、`fmtfac`（机内格式工厂）、`af_boost`（SD 卡流式 AF 模型）及 `PR #73`（LUMIX Flow USB 监看），待各自在上游收敛稳定后按需引入。
