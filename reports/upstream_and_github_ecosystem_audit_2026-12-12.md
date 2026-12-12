# 松下 LUMIX DC-S5 开源破解生态上游更新、Luminol 插件与整合评估报告

- **审计基准时间**：`2026-12-12`（对比本地仓库 `lumix-s5-all-in-one` 当前主干 `f091b42` / `v1.0.1`，上次基线审计为 `2026-12-05`）
- **覆盖时间窗口**：`2026-12-06` ～ `2026-12-12`（近一周全量核查）
- **数据来源**：GitHub REST / Search API 实时拉取之仓库元数据、提交历史、PR/Issue 讨论、Release 说明与一线 C/Python/JS 源码审读

---

## 一、执行摘要（Executive Summary）

自 `2026-12-05` 上次生态盘点至今短短 7 天内，松下 **LUMIX DC-S5（初代 `MC801` / V2.90）** 及周边开源生态再度经历了一轮高强度技术爆发，核心趋势可概括为四点：

1. **Luminol 主线突破两项核心架构红线并收敛统一底座**：
   - `LumiMod/Luminol`（Stars `219 → 305`）于 `12-09` 合入 **`PR #112`**：经反汇编与实机 `neontst.s5p` 验证 DC-S5 RTOS 在任务/中断切换时无条件保存 `d0..d31` 与 `FPSCR` 且原生采用 `softfp`，主线正式为 Stage-2 Core 与全部 `.s5p` 插件**默认启用硬件 VFPv4/NEON (`softfp`)**（仅 Stage-1 Loader 与 CPU3 Linux 保留 Zero-FPU）；
   - `12-10` 合入 **`PR #117`**：完成全栈硬件审计加固（55 区间运行时红线、高/低 VA 别名缓存序强化、`dram_sleep` 纯内存无阻塞卸载），并将对外发布的底座固件**统一收敛至 `S5___V29_DEVKIT_NET.bin`**；
   - 主线新合入 **`burst.s5p`（电子快门 H 档连拍提速）**、**`hdrgm.s5p`（ISO 21496-1 / Ultra HDR 增益图直出）**、**`vp_og3k`（3K Open Gate 48/50/60p）**、**`sd_fix`（LV→回放 3.77× 提速）**、**`lut17`（4×4 Bayer 2D 色度抗断层）** 与 **`cn_lang`（27 国语言解锁）**。
2. **`rileydeacon/s5-unlocker` 迈入开放插件平台时代（`v2.2.1 → v2.5.2`）**：
   - `12-05` 发布 `v2.3` 带来 **3K Open Gate 48/50/60p** 与 **Super35 4K 48p**；`12-10` 发布 `v2.4` 新增 **1.65×/1.25× 变形宽银幕屏幕反挤压**；同日发布 **`v2.5` + S5 Plugins SDK v1.0/v1.1**（`S5U.BIN + S5PLUG/S5UCORE.BIN + *.S5P` 纯 RAM 插件体系），自带 **±0.1 Hz 实时同步扫描 (`SYNCHRO.S5P`)**、**Gyroflow 500 Hz `.gcsv` 伴随记录 (`GYROFLOW.S5P`)**、**Fn 一键伪色 (`FALSECLR.S5P`)** 与 **双原生 ISO (`DUALISO.S5P`)**，并在 `12-11` 催生首个第三方温度插件 `RokiCinema/ROKI-TEMP`，以及 Fork 分支 `GialliDev/s5-unlocker` 的 **24-bit 48 kHz LPCM 音频解锁**。
3. **Luminol 社区插件与跨项目研究出现井喷**：
   - 过去一周内 `Luminol` 的开放 PR 与活跃 Fork 涌现出大量实机可运行的高价值插件：**`hzoom.s5p v2.5`**（1.00×–3.00× 无级裁切/混合变焦 + EXIF 同步，PR #85）、**`cropzoom.s5p v9.1`**（44 处钩子打通 8 帧 14-bit RAW 手持多帧超分通路，Issue #91）、**`dofhud.s5p`**（DFD 24×15 相对深度三色/五色焦点图，PR #125）、**`nroff.s5p`**（视频 0% NR/锐化独立开关，PR #116）、**`beauty.s5p` / `faceskin.s5p`**（机内去瑕疵/提亮/磨皮美白，PR #127）、**`range.s5p`**（日期筛选+星标保护首尾批量删图，PR #126）、**`lumixlflow`**（USB-C 伪装 S9 连接官方 LUMIX Flow App 外接手机监视器，PR #73）、**`mp4l.s5p`**（4K/5K/6K 三表同步低码率开关）、**`af_tune.s5p`**（视频 AF-C 抗抽搐阻尼）、**`hwmon.s5p` / `safefmt.s5p`**（精密电池曲线+安全格式化，出自 `Luminol-S5D`）等。
4. **GitHub 近一周（`12-06 ~ 12-12`）新增多个 S5 专属研究仓与全机型工具链**：
   - 包括 **`SanJoeng/lumix-s5-logc3-research`**（初代 S5 机内 48 段 LogC3 Gamma 实证数据与 AWG3 色域转换研究）、**`RokiCinema/ROKI-TEMP`**（CMOS/BODY1/BODY2 三路温度 OSD 插件）、**`ybh8341/SongxiaImage-lut`**（松影 LUT 1.3.0 Android 管理工程）、**`iampaulc/lumix-s5-firmware-tools`**（S5 V2.90 拆包与 Ghidra 元数据）等；此外 S5M2/S9/GX9/GM1 等相邻机型也同期爆发了 `lumen`、`novax9`、`lumix-s9-mod` 等独立工具（与初代 S5 硬件不通用，仅作生态观察）。

---

## 二、已追踪上游项目与核心作者动态核查（`2026-12-06` ～ `2026-12-12`）

| 项目 / 仓库 | 上次状态（12-05） | 最新状态（12-12） | Stars | 核心更新与作者新动态 |
| :--- | :--- | :--- | :---: | :--- |
| **[LumiMod/Luminol](https://github.com/LumiMod/Luminol)** | `main` (12-05) | `292e96e3` (`12-10`) | **305** | 合入 **PR #117**（硬件审计加固 + 统一 `DEVKIT_NET` 底座）、**PR #112**（默认 `softfp` VFPv4/NEON）、**PR #111**（`burst.s5p`）、**PR #110**（3K OG 48/50/60p）、**PR #109**（UI 重设计）、**PR #104**（`lut17` 4×4 Bayer 抗断层）、**PR #103**（`sd_fix` 回放提速 3.77×）、**PR #96**（`hdrgm.s5p`）、**PR #25**（`cn_lang`）；另新建 `feat/lumixlab-geotagging` 分支。 |
| **[LumiMod/LumixTool](https://github.com/LumiMod/LumixTool)** | `v0.5.0` (12-05) | **`v0.5.1`** (`12-09`)<br>+ Open **PR #34** | **126** | 仓库名由 `Lumix_Tool` 规范为 `LumixTool`；`v0.5.1` 新增内置/本地自定义 LUT 自动规范化拷贝同步与已激活机身免重刷传 LUT，合并 macOS IOKit USB 后端（PR #32）；开放 **PR #34** 推进「7 步一键安装 Luminol 向导」。 |
| **[rileydeacon/s5-unlocker](https://github.com/rileydeacon/s5-unlocker)** | `v2.2.1` (12-03) | **`v2.5.2`** (`12-12`) | **160** | 连续发布 **`v2.3`、`v2.4`、`v2.5`、`v2.5.1`、`v2.5.2`** 及 **`plugins-v1.0`/`v1.1`**：3K OG 48/50/60p、Super35 4K 48p、1.65×/1.25× 反挤压、`.S5P` 开放插件平台与 SDK v1.1（`SYNCHRO`/`GYROFLOW`/`FALSECLR`/`DUALISO`）；另 `v2.5.2` 禁止在已加载 SD 插件时直接改写 Always On/RAM。 |
| **[CeciliaSong/Luminol-S5D](https://github.com/CeciliaSong/Luminol-S5D)** | `12-05` 60 commits | `01359397` (`12-12`) | **4** | 新增 **`hwmon.s5p`**（精确电池放电曲线+三温度+充电后拍摄张数）、**`safefmt.s5p`**（机内格式化保留 Luminol 文件）、**`lvcnd`** 17-bit NEON 累加加速（645→454ms）、`hlg_gainmap.py` 工具；移除失效的 `0x502` 实验；跟进上游 `sd_fix`、`lut17` 4×4 抖动与 3K OG 59.94p（标注 PAL 列表异常待查）。 |
| **[huaimin233](https://github.com/huaimin233)** | `Flash-Delay v1.1.0` | `Issue #91` 交接包 (`12-06 ~ 12-09`) | — | 原 4 个独立仓库近一周无提交；但作者于 `LumiMod/Luminol` **Issue #91** 公开 **`cropzoom.s5p v9.1` 完整源码与交接包**（44 处钩子、20–30fps 连拍、3 核手持多帧超分原型及真实 8 帧 RAW 数据集），目前社区（`@waliean`、`@cnpg666`）正接力优化其偏色/配准算法。 |
| **[shejicat](https://github.com/shejicat)** | `FormatFactory v1.0.0` | `shejicat/Luminol` (`ahead=7`) | **2** | 独立 `FormatFactory`/`Flash` 仓无新提交；重点转入自维护 Fork `shejicat/Luminol`：将 `mp4l.c`（MP4 Lite 三表同步低码率）并入 `v_patch V2.2.2`、新增 SD 插件自动发现开关、扩展 UI 容量至 384 项/80 页、GitHub Actions OTA 滚动打包及 `lstore` 插件商店雏形（暂未公开）。 |
| **[yis2014](https://github.com/yis2014)** | `af-boost-streaming` | 无新增提交 | **98** | `Lumix_S5` 与 `Lumix_Tool` 分支在 `12-06 ~ 12-12` 期间无更新。 |
| **[zhy-666-6](https://github.com/zhy-666-6)** | `luminol-lut-binding` | 无新增提交 | **3** | 方案已被多家 Fork 借鉴，原仓无新提交。 |
| **[ybh8341](https://github.com/ybh8341)** | `lumix-s5-v29-firmware` 存档 | 新建 **`SongxiaImage-lut`** (`12-09`) | **7** | 保留 `lumix-s5-v29-firmware` 历史快照；`12-09` 新建 `ybh8341/SongxiaImage-lut`（发布 `v1.3.0`，松影 LUT Android 工程及富士模拟 `.cube` 与实拍对比素材）。 |
| **[lhsheung](https://github.com/lhsheung)** | `LUMIX-LUT-Manager v1.4.2` | **`v1.4.5`** (`12-12`) | **18** | 升级本地 LUT 管理工具至 `v1.4.5`，增加重复下载检测、照片格调分组排序、文件夹持久化及 WebView2 GPU 黑屏修复。 |
| **[mide233](https://github.com/mide233)** | `lumix_s5_research` | `07041707` (`12-10`) | **1** | 在 `mide233/lumix_s5_research` 发布 8 篇全量二进制实证工程手册、**49 项双仓勘误总账**，并将 QEMU `pvc03v` 中 XM4/IMX410 地址与 Bank-0 DDR 分离、修正 AVIO WAV 48 kHz 采样率；同时在 `Luminol Issue #124` 警示**长时间 USB-C 调试存在烧毁机身供电导致黑砖的风险**。 |
| **[qh7574](https://github.com/qh7574)** | `lumix-gen1-fw-key-guide` | `qh7574/s1-emulator` (`12-07`) | **2** | 继续推进一代全画幅（`pvc03v`）兄弟机型 S1 的 QEMU 仿真研究（`s1-emulator`）。 |
| **其他追踪作者** | `williamwu1234`、`Siegfried82`、`a2972693369-cloud` | 近一周均无新公开提交 | — | `Siegfried82/lumix-s1m2-research` 最近一次推送仍为 `12-03`；`LumiMod/{s5-update-bypass, s5-emulator, s5-autofocus-research}` 均已归档 (`archived: true`)。 |

---

## 三、GitHub 近一周（`2026-12-05` ～ `2026-12-12`）新项目全景

### 3.1 直接面向初代 DC-S5 的新仓库与关键衍生分支

| 仓库 / 来源 | 创建 / 最新推送 | Stars | 核心技术内容与价值评估 |
| :--- | :---: | :---: | :--- |
| **[SanJoeng/lumix-s5-logc3-research](https://github.com/SanJoeng/lumix-s5-logc3-research)** | `12-08` / `12-08` | 0 | **初代 S5 机内 LogC3 与 AWG3 色彩研究**：实证通过修改机内 48 段 Gamma 曲线可使 C4K 内录直接记录 LogC3 EI 800 曲线（分块 RMS 实测有效），同时坦诚披露当前 **LIMAT 色彩矩阵（AWG3）尚未通过彩色实拍验收**（v9 仅近似调色度导致饱和红/蓝亮度偏移 `-94 / +40` 码），随仓附带 `LogC3_VGamut_to_AWG3.dctl` 与纯 Python 复算验证脚本。 |
| **[RokiCinema/ROKI-TEMP](https://github.com/RokiCinema/ROKI-TEMP)** | `12-11` / `12-11` | 0 | **温度 OSD 插件（面向 S5 Unlocker v2.5 SDK v1.1）**：利用 Host API 2 Hz 采样并绘制 `CMOS`、`BODY1`、`BODY2` 三路摄氏温度（小数点后 1 位）至 `512×384` CLUT OSD，自动在菜单与回放隐藏；作者声明已通过编译检查但尚未完成真机最终验证。 |
| **[ybh8341/SongxiaImage-lut](https://github.com/ybh8341/SongxiaImage-lut)** | `12-09` / `12-09` | 0 | **松影 LUT 1.3.0 Android 工程**：包含 `classic_chrome_std.cube`、`classic_neg_std.cube` 等富士胶片模拟 LUT 与实拍预览/对比图资源。 |
| **[iampaulc/lumix-s5-firmware-tools](https://github.com/iampaulc/lumix-s5-firmware-tools)** | `12-10` / `12-10` | 0 | **S5 V2.90 拆包与逆向辅助仓**：由同期高热度通用工具 **[iampaulc/open-camera-firmware](https://github.com/iampaulc/open-camera-firmware)**（11-30 创建，99★，支持 200+ 款相机解包）自动生成，内含 `S5___V29.bin` 38 个只读明文分区元数据与 Ghidra 12.2 导出框架（*注：该仓库直接提交了官方固件二进制，本仓严禁引用或镜像官方固件文件*）。 |
| **[GialliDev/s5-unlocker](https://github.com/GialliDev/s5-unlocker)**（活跃 Fork） | `12-02` / `12-10` | 0 | **新增 24-bit 48 kHz LPCM 音频支持（MOV 内置及 3.5mm 麦克风，旁路风噪抑制）**：比上游 `s5-unlocker v2.4` 多出 10 个提交，公开了 5 处 `u32` + 3 处 `u16` 补丁地址并附带 macOS 原生 CLI 构建工具链。 |
| **[LeeJiaMing1192/CINEMODE_LumixS5Mk1_3KOpengate_attempt](https://github.com/LeeJiaMing1192/CINEMODE_LumixS5Mk1_3KOpengate_attempt)** | `12-09` / `12-09` | 0 | 仅包含空标题 `README.md`，尚无实际代码或研究产出。 |

### 3.2 同期新建的非初代 S5 松下破解仓（生态动向参考，硬件不通用）

为避免跨机型误移植，以下近一周新建高活跃项目明确标注为**不适用于初代 S5（`MC801`）**：
- **S5M2 / S5M2X（AArch64 L² Venus Engine）**：`wynnmod/lumen`（12-12 创建，S5M2 RTOS 微加载器、L3 热插件与 QEMU）、`LoredCast/lightbulb`（12-03 创建，12-10 更新，32★，S5 II 自定义固件与 0% NR 探索）；
- **LUMIX S9（AArch64）**：`wlxz-v/lumix-s9-mod`（12-08 创建，19★，纯 RAM 解锁 14 种模式 + ProRes 422/HQ + 0% NR）、`wlxz-v/lumix-s9-act` / `lumix-s9-photo-mod` / `lumix-s9-nr0`、`FilipNone/hesperus-novem`（12-07 创建，Rust 编写的 S9 硬件级仿真器）；
- **LUMIX GX9（MC282）**：`hoangphi01/novax9`（12-09 创建，27★，SD 卡实时胶片 LUT 与屏幕胶片菜单）、`angelevil-code/gx9-nova-menu`（12-08 创建，7★）、`FuchaZ/gx9-firmware-lab`（12-08 创建，9★）、`Mujito123/NAJMAH---Lumix-GX9-mod-inspired-by-NOVA`（12-10 创建）；
- **LUMIX GM1**：`JoshuaStorm/gm-storm1`（12-11 创建，`#![no_std]` Rust 实时 LUT/颗粒/UI）、`ShawnMayer/Panasonic-DMC-GM1-Add-on-Patches`（12-12 创建）。

---

## 四、支持加载到 Luminol 里的全部插件全景盘点

目前 `Luminol` 生态的 `.s5p` 插件（基于 Core ABI v3 `S5P3`）已形成「**18 个主仓库内置插件 + 2 个主仓库分支插件 + 13 个 PR/社区 Fork 扩展插件**」的庞大阵容；同时 `s5-unlocker v2.5` 也独立推出了 5 个不直接二进制兼容、但固件原理相通的 `.S5P` 插件。

### 4.1 Luminol 主仓库官方与待合分支插件（20 个）

| 插件名 | 归属 / 状态 | 核心技术原理与实机表现 | 与本仓 (`lumix-s5-all-in-one`) 当前对比 |
| :--- | :--- | :--- | :--- |
| **`lut17.s5p`** | 主线已合入 | 17³/33³ Direct-YCbCr 四面体插值 + 3 核 SMP + NEON（~450ms/张），支持 `.S5L`/`.VLT`/`.CUB`、格调绑定、96MP 补丁、**PR #104 升级为 4×4 Bayer 2D 色度防断层（V-Log 自动增强 ±1.50 LSB）**。 | 本仓有 LUT 基础版与格调绑定；**缺 4×4 Bayer 2D 色度防断层、33³ 高精度 NEON 加速及双 LUT**。 |
| **`v_patch.s5p`** | 主线已合入 | 6 处 Clean Hook + 直写 `0x067E6DD8` 跳表 + `0x08A6836C`（≤92 项）+ 91M 红线；**PR #110 新增 3K Open Gate 48/50/60p (`vp_og3k.h`)**（注 Issue #123：切回照片档 16:9 需补判 `0x0B397588 bit2`）。 | 本仓有 6K OG/CS/ALL-I/10-bit S&Q；**仍用旧指针改写且缺 3K OG 48/50/60p**。 |
| **`burst.s5p`** | **PR #111 新合入** | 链式 BL Hook `0x064A847C`（`wait_vds` 查表）与 `0x064A7428`/`0x064A64D6`，仅对**电子快门 + H 档 + AFS/MF** 将 `wait_vds` 从 `4` 降至 `0/1/2`；**实机提速 `7.15 → 9.40 fps`（139.9→106.3 ms）**，支持 `A:\BURST.LOG` 遥测。 | **本仓完全缺失**（仅有机械快门闪光连拍 `MBURST v1.4`）。 |
| **`hdrgm.s5p`** | **PR #96 新合入** | 从 V-Log/HLG 抽取 1/8 分辨率（750×500）高光增益图，后台 sibling-core (`pri=219`) 异步封装兼容 **iOS 18+ ISO/TS 21496-1 + Android Ultra HDR** 的 `Hxxxxxxx.JPG`（保留 1920×1280 MPF），可与 `lut17` 串联叠加。 | **本仓完全缺失**。 |
| **`sd_fix.s5p`** | **PR #103 新合入** | 除 `200mA→800mA`、`0x41→0x21`、`wifi_uhs2_keep` 外，新增 **Hook `0x064335AA BL 0x06427E60` 修复回放误触发 UHS-II 断电重挂 Bug**，**实机 LV→回放由 `~814ms` 降至 `~216ms`（提速 3.77×）**。 | 本仓 `mod_sd_fix.c` 已有前 3 项，**唯独缺 `0x064335AA` 回放 3.77× 提速修复**。 |
| **`cn_lang.s5p`** | **PR #25 新合入** | 纯 RAM Hook `05_postboot1` (`0x0727B8F4`/`0x073635D8 -> 0x0736368A`) 解锁全部 27 国语言，原厂语言菜单优先退出。 | 本仓 `mod_photo.c` 已整合。 |
| **`shutoff.s5p`** | 主线更新 | 两段式关机合幕保护，新增「关 / 仅下一次 / **每次关机（默认持久化）**」三档选项。 | 本仓已整合基础功能，缺「仅一次 vs 每次持久化」区分。 |
| **`flash.s5p`** | 主线已合入 | TTL v4.5 + EVF 120fps + AF120 + DFD 退出保护 + Fn2 实时预览（含 ISO 护栏）+ M 档闪光连拍 `MBURST v1.4`。 | 本仓 `mod_ttl_flash.c` / `mod_fn2_preview.c` 已全面整合。 |
| **`wfm.s5p`** | 主线已合入 | Hook `0x0727BEC2` 调用硬件 `AVIO_SetWfm` / `VSC`，3 档尺寸+透明度+四角停靠。 | 本仓 `mod_monitor.c` 已全面整合。 |
| **`cinhud.s5p`** | 主线已合入 | 录制红框、安全框、NTC 温度、电池电压、10h+ 计时。 | 本仓 `mod_monitor.c` 已整合。 |
| **`dualiso.s5p`** | 主线已合入 | 手动锁定 LCG/HCG；Luminol 主线使用 `eep_fix` + PR #117 锁保护。 | 本仓用 `LDREX/STREX` 原子写 `0x063029D0`（更轻量无擦写）。 |
| **`sfx.s5p`** | 主线已合入 | 28 组自定义 48 kHz `.WAV` 提示音。 | 本仓 `mod_extras.c` 已整合。 |
| **`menu_bg.s5p`** | 主线已合入 | `.S5B` 自定义菜单壁纸 + 混合背景（注 Issue #121：单拍后取景偶现闪壁纸）。 | 本仓 `mod_menu_bg.c` (`MBG3`) 已整合。 |
| **`spktr.s5p`** | 主线 [Beta] | 81 波长全光谱物理胶片/相纸模拟 + CAM16-UCS + 10-bit `.HSP`（依赖 NEON/VFP）。 | 本仓因 Zero-VFP 约束仅留占位状态位，未包含算法本体。 |
| **`lidareye.s5p`** | 主线 [实验] | 绕过 `09_postboot5` 伪装 `DC-S5D` 对接 DJI LiDAR（QEMU 通过，未实机联调）。 | 本仓已纳入第 7 页实验区。 |
| **`lumixlab.s5p` / `netssh.s5p`** | 主线 (DEVKIT_NET) | CPU3 Linux `s5netd` + `0xC002` ICC 对接官方 LUMIX Lab / 无线 SSH；`PR #117` 加固了超时与卸载，但 Issue #100/#120 仍有部分安卓端 BLE 握手后无 HTTP 问题。 | 本仓已有底层原型目录，但因风险与体积未进默认包。 |
| **`neontst.s5p`** | 主线测试工具 | 15 项 Cortex-A7 VFPv4/NEON 上下文切换压力测试插件。 | 仅用于内核浮点保存验证，可作移植 `softfp` 前置校验工具。 |
| **`pdeco.s5p`** | 分支 `feat/photo-frame` | 拍后 SOOC 拍立得白边/4:5 竖屏框/阴影与实时时钟日期水印。 | 本仓 `mod_lut_ext.c` 仅含简单日期/占位标志，无完整白边相框渲染。 |
| **`lumixlab` Geotag** | 分支 `feat/lumixlab-geotagging` | 对接 BLE (16B) 与 USB-C PTP (30B) GPS 包写入原厂 `0x066F0D72` (`s5_fw_gps_apply_16b`) 与时钟同步。 | **本仓缺失**（若未来接无线/USB GPS 同步可直接复用该原生入口）。 |

### 4.2 Luminol Open PRs 与社区 Fork 衍生插件（13 个重点项目）

| 插件 / 项目 | 作者与来源 | 核心技术细节与安全评估 |
| :--- | :--- | :--- |
| **`hzoom.s5p v2.5`** | `LIU-Y-K` ([PR #85](https://github.com/LumiMod/Luminol/pull/85)) | **实机验证 1.00×–3.00× 无级裁切与混合变焦**：仅用 **8 处纯 32-bit Thumb-2 BL Hook**（无内联补丁），覆盖取景器 (`0x065C14B8`)、第二裁切框 (`0x0653D744` 过滤静态调用防倍率平方)、AF/测光缩放 (`0x06525B0A`)、JPEG 描述符 (`0x067425A6`/`0x06743044`) 与 `07_postboot3` EXIF `0xA405` 等效焦距实时回写 (`0x07804CB6`/`CE4`)；纯整数、开机默认关、长按快捷键或中键一键回 1.00×。 |
| **`cropzoom.s5p v9.1`** | `huaimin233` ([Issue #91](https://github.com/LumiMod/Luminol/issues/91)) | **裁切变焦 + 手持多帧 RAW 超分通路**：挂载 **44 处 V2.90 钩子**，彻底绕过已证实死锁的原厂 CEVA-XM4 `HandHeldModeSW=1`，实现 20–30 fps 抓取 8 帧 14-bit RAW 并在 15 MiB 共享堆三核 CPU 完成合并；作者坦承当前算法降噪明显但**偏色/色散偏重且解析力提升有限**，已公开完整交接包与真实 8 帧 RAW 数据集由 `@waliean` 等接手改进。 |
| **`nroff.s5p`** | `Ma8967` ([PR #116](https://github.com/LumiMod/Luminol/pull/116)) | 独立安全的视频 0% NR/锐化插件：封装与本仓 `mod_cinema.c` 相同的 6 位点 / 12 半字补丁，特色在于强制「开机生效、退出菜单提示重启、录像/取景中拒绝热卸载」的极保守安全状态机。 |
| **`dofhud.s5p`** | `Ma8967` ([PR #125](https://github.com/LumiMod/Luminol/pull/125)) | **可视化景深焦点图（类似索尼 Focus Map）**：实证 S5 DFD 引擎在 DRAM **`0x08B317F8`** 实时输出 **24×15 相对对数深度码图**（`code = 8 + 4.5·log2(物距/对焦距离)`，`code=8` 合焦、`<8` 前景、`>8` 后景、`0x1F` 无效）；经 3×3 中值 + 3:1 IIR + 48×30 定点上采样 + 矩形合并渲染五色景深叠加（Q3 纯整数无浮点，小光圈无效）。 |
| **`beauty.s5p`** | `yuntingshanxia` ([PR #127](https://github.com/LumiMod/Luminol/pull/127)) | **机内去瑕疵与肤色提亮**：在照片管线注册 4.5 MiB 工作区（注册时一次性分配防锁序死锁），通过 1/8~1/4 低分辨率局部极值掩膜 + 大尺度盒滤填充羽化 + 保纹理单遍融合，提供 4 档预设与保留痣开关，EXIF 写 `BTY` 标记，**已过 DC-S5 真机单拍/连拍实测**。 |
| **`faceskin.s5p`** | `yuntingshanxia` (`yuntingshanxia/Luminol`) | **纯整数像素级磨皮美白**：挂接 CDU JPEG 编码点 (`0x0677A6E6`/`0x06890D38`) 在 `lut17` 之后执行，将主图切分 32×32 网格做 YCbCr 肤色命中膨胀掩膜（封顶 48 格保性能），做 3×3 保边磨皮与轻微白点提亮。 |
| **`range.s5p`** | `alimelissa41` ([PR #126](https://github.com/LumiMod/Luminol/pull/126)) | **区间首尾批量删图**：支持按全部 / 近 3 天 / 近 7 天 / 7 天以前筛选文件，单次最多删 100 组并自动跳过加星/只读保护文件且联动检查 JPG+RW2 同名伴生文件。 |
| **`hrexp.s5p` & `highres`** | `cnpg666` ([PR #89](https://github.com/LumiMod/Luminol/pull/89) & `feat/shake8-stabilization`) | `hrexp` 单独解锁原厂高分辨率模式快门（`60s`）与手动 ISO（最高至 `204800`）/ Auto ISO（`51200`）；`shake8` 探索手持 8 帧防抖与跨镜头保持（本仓 `mod_photo.c` 已有 `0x501` 与 `60s`）。 |
| **`timelaps.s5p`** | `cnpg666` ([PR #66](https://github.com/LumiMod/Luminol/pull/66)) | 延时摄影 A 档+Auto ISO 自定义曝光规则（本仓 `mod_photo.c` 已整合同类算法）。 |
| **`lvcnd.s5p`** | `CeciliaSong` (`Luminol-S5D`, PR #80) | 最新版本新增 **17-bit 帧间累加模式**（降暗部噪点 ~5%）+ **NEON 14-bit 叶函数预取优化**（耗时从 `645ms→454ms` / 17-bit `926ms→718ms`），并移除无效 Status 行直接以帧数 N 对应 ND N。 |
| **`hwmon.s5p` & `safefmt.s5p`** | `CeciliaSong` (`Luminol-S5D`) | `hwmon` 读取 `0x062A9200` 电池电压做**分段锂电非线性放电曲线电量估算** + 充电后拍摄张数（`0x062BF004`）+ 主板/机身/电池三路温度；`safefmt` Hook `0x063EAE94` 使机内格式化只清空 `\DCIM` 与缩略图缓存（含防 `0x063E9BE8` 栈表溢出深扫保护），保留 Mod 与 LUT。 |
| **`lumixlflow` (in `lumixlab`)** | `choedak94` ([PR #73](https://github.com/LumiMod/Luminol/pull/73)) | 将 S5 USB-C 枚举伪装为 DC-S9（PID `0x2384`, DeviceVersion `"2.1"`），免额外硬件直接把 iPhone/iPad/Mac 上的官方 **LUMIX Flow App** 变成 `1024×576@30fps` 有线外接监看屏并显示参数。 |
| **`mp4l.s5p`** | `shejicat` (`shejicat/Luminol`) | **MP4 Lite 低码率插件**（及合并入 `v_patch V2.2.2`）：同步缩放 `0x065AF25C` (RCP)、`0x065A6742` (rc12)、`0x065A3D40` (rc74c) 三张耦合表，防止 `Max < Avg` 死机，提供 4K/C4K `15~50M` 与 5.4K~6K `25~100M` 轻量模式。 |
| **`af_tune.s5p`** | `lifewxy` (`lifewxy/Luminol@feat/af-tuning`) | **视频 AF-C 抗抽搐插件**：修改 `eep_fix` RAM 中 State-2 Wobble 系数并 Hook `0x0661148E -> 0x066267B8` 做单调阻尼衰减（检测到方向交替即衰减摆幅，单向 3 票立即零延迟释放）。 |
| **`lut17` 双 LUT 串联** | `zwx3143384922` ([PR #84](https://github.com/LumiMod/Luminol/pull/84)) & `alimelissa41` | **加载阶段预烘焙双 LUT 叠加**：在 `ycbcr_raw` 合成 `B'(A'(x))`（含 LUT1/LUT2 独立强度与总强度）并清除 `S5L_FLAG_BEEF9` 使预览表重算，**拍照热路径仍只查一次表（零额外运行时开销）**。 |
| **`shutx.s5p`** | `627482952` ([PR #108](https://github.com/LumiMod/Luminol/pull/108) / Fork) | **机械快门/前帘追加快门提示音**：原厂仅电子快门播放提示音（`AUDIO_PlaySound @ 0x06479B38`）；本插件在 `SHUTTER_FULL` 加 150ms 去抖调用，零固件补丁实现单响提示（含不可连拍排队防堆积结论）。 |
| **长曝光实时预览提速（原型）** | `xibaibaibai` ([Issue #114](https://github.com/LumiMod/Luminol/issues/114)) | 解决 M 档开启「光圈和快门实时预览」且快门 `>1s` 时预览刷新极慢与 Q.Menu 卡顿问题，真机原型支持设 `1s / 1/2s / 1/4s / 1/8s` 刷新率（待提交 PR）。 |
| **Core `Fn2` 共享路由 / SD 插件自发现** | `liull2023` ([PR #38](https://github.com/LumiMod/Luminol/pull/38)) & `shejicat` | `PR #38` 实现 Core 层 `Fn2` 单所有权切换 HUD（LUT/闪光灯共享 Fn2 不抢键）；`shejicat` 分支实现自动发现 `MODS/*.s5p`、UI 384 项扩容与 OTA 增量更新。 |
| **`fmtfac.s5p`** | `shejicat` (`Luminol-FormatFactory`) | 机内 `.HSP→.HIF/.HEIC`、`.RW2→S5M2` 及 3 秒实况照片（本仓 `mod_lut_ext.c` 已整合状态控制）。 |

*(注：另有 **`S5 Unlocker v2.5` 体系插件** `SYNCHRO.S5P`、`GYROFLOW.S5P`、`FALSECLR.S5P`、`DUALISO.S5P` 与 `ROKITEMP.S5P`，采用 `S5UCORE.BIN` Host API v1.1 格式，不能直接丢进 Luminol 加载，但其 **0.1 Hz 同步扫描 `set_shutter_synchro`**、**500 Hz IMU `.gcsv` 伴随写入**、**View Assist 一键伪色切换** 与 **CMOS/BODY1/BODY2 三温读写** 的固件 Hook 原理均已随仓库开源，可直接移植为本仓原生模块。)*

---

## 四之二、GitHub 全时间线初代 S5 逆向仓与外部软硬件生态全景（含历史项目）

除前述固件内补丁与插件外，本次全站 301 仓 + 代码级检索还完整盘点了 GitHub 上其余与初代 DC-S5 相关的**逆向总仓、无线/有线监看、图传、GPS 与后期增强项目**：

| 项目类别 | 仓库 | Stars | 核心技术特性与对本仓的参考价值 |
| :--- | :--- | :---: | :--- |
| **底层逆向与架构资料** | **[mide233/lumix_s5_research](https://github.com/mide233/lumix_s5_research)** | 1 | 全栈实证工程库（8 篇手册 + 49 项跨仓勘误 + `pvc03v` QEMU + Service-USB）；权威记录了长时 USB-C 调试供电风险及 XM4/IMX410 地址分离。 |
| **底层逆向与架构资料** | **[yis2014/Lumix_S5](https://github.com/yis2014/Lumix_S5)** | 98 | 早期 S5 验签绕过（`0x8631801A`）、分区表、Reset CFG 与持久化可行性研究起点仓。 |
| **底层逆向与架构资料** | **[williamwu1234/S5-reverse-engineering-core](https://github.com/williamwu1234/S5-reverse-engineering-core)** / `S5-reverse-engineering` | 2 / 6 | `MC801` 隐藏录制格式、固件 AES 边界、Wi-Fi/PTP/USB 攻击面测绘及 `S5-wireless-monitor`。 |
| **底层逆向与架构资料** | **[qh7574/lumix-gen1-fw-key-guide](https://github.com/qh7574/lumix-gen1-fw-key-guide)** & **[ShaoCI-Hz/lumix-fullframe-reverse](https://github.com/ShaoCI-Hz/lumix-fullframe-reverse)** | 0 / 32 | 一代全画幅 UPD 容器、5 轮 AES-128-CBC、ECDSA `+0x220`、L 卡口 `.plf` 镜头固件分析与跨机型对比。 |
| **底层逆向与架构资料** | **[Siegfried82/s5-qemu-research](https://github.com/Siegfried82/s5-qemu-research)** | 0 | 初代 S5 QEMU 多核启动、原厂 UI 与外设模型研究。 |
| **USB 有线监看/图传/实况** | **[SYZ-0319/Lumix-S5-Tether](https://github.com/SYZ-0319/Lumix-S5-Tether)** | 12 | 安卓 USB MTP 即拍即传原图到相册（无云端中转）。 |
| **USB 有线监看/图传/实况** | **[velkilllmer/lumix-USB-tether-monitor-android](https://github.com/velkilllmer/lumix-USB-tether-monitor-android)** | 4 | 安卓免采集卡 USB PTP `1024×576` 实时监看与参数遥控。 |
| **USB 有线监看/图传/实况** | **[a2972693369-cloud/lumix-sync-modded](https://github.com/a2972693369-cloud/lumix-sync-modded)** | 0 | 魔改官方 LUMIX Sync（`classes3.dex` 注入），支持 USB-C 监看与手机端 OTG 一键进服务模式写 6K/5.9K RAM 补丁。 |
| **USB 有线监看/图传/实况** | **[USER-HFC/moment-s5](https://github.com/USER-HFC/moment-s5)** | 5 | 安卓 USB 实况照片（Motion Photo）取景与回放伴侣。 |
| **无线控制/监看/GPS** | **[sapoepsilon/lumix-remote](https://github.com/sapoepsilon/lumix-remote)** | 15 | Mac 开源 LUMIX Sync 替代品（Web + CLI，`cam.cgi` + BLE 电源控制，已在 S5 实测通过，12-07 仍在更新）。 |
| **无线控制/监看/GPS** | **[BorisPatloch/lumix-monitor](https://github.com/BorisPatloch/lumix-monitor)** & **[bobelmassri-cpu/Lumix-Monitor](https://github.com/bobelmassri-cpu/Lumix-Monitor)** | 11 / 2 | 安卓 S5 无线 UDP 导演监看 App（`.cube` 分屏擦除、伪色、波形/矢量、V-Log 还原与代理录屏）。 |
| **无线控制/监看/GPS** | **[tobiasbrummer/lux-lat-long-log](https://github.com/tobiasbrummer/lux-lat-long-log)** | 4 | 逆向 LUMIX S5 BLE 定位协议的 ESP32 硬件独立 GPS 写入器（无需手机 App）。 |
| **桌面 LUT & 后期增强** | **[lhsheung/LUMIX-LUT-Manager](https://github.com/lhsheung/LUMIX-LUT-Manager)** | 18 | Windows LUMIX Lab 本地 LUT 库管理/`.S5L` 烘焙，且内置 S5 服务模式 `0x8631801A` 内存解锁面板（`v1.4.5`）。 |
| **桌面 LUT & 后期增强** | **[xibaibaibai/S5-LUT-Tag-Converter](https://github.com/xibaibaibai/S5-LUT-Tag-Converter)** / **[Simonxdd/S5-ultrahdr](https://github.com/Simonxdd/S5-ultrahdr)** / **[ultrachroma/dblr](https://github.com/ultrachroma/dblr)** | 0 / 1 / 0 | 分别对应带格调标签的 `.S5L` 转换器、基于 darktable 的 S5 Ultra HDR 导入及 S5 RAW 去模糊转 DNG。 |

---

## 五、可整合进本仓库 (`lumix-s5-all-in-one`) 的技术功能与优先级路线图

对比本地仓库现有 `loader/`、`mod/`、`src/` 与 `desktop-app/`，建议按以下 **P0 → P3 优先级** 推进下一轮集成与重构：

### 关键前置架构决策（先读再动）

1. **是否从「全模块 Zero-FPU」升级为「Loader Zero-FPU + `S5_MOD.BIN` 启用 `softfp` VFPv4/NEON」？**
   - 本仓 `AGENTS.md` 当前仍强制要求 `S5_MOD.BIN` 零 FPU/NEON；但上游 `Luminol PR #112` 与 `neontst.s5p` 已实证 DC-S5 原生 `03_program` / `05_postboot1` 本身大量使用 VFP 且 RTOS 调度器完整保存 `d0..d31` 与 `FPSCR`。
   - 若坚持 Zero-VFP，我们将无法高性能合入 **`hdrgm`、`lvcnd` 17-bit NEON 加速、`lut17` 33³ 加速、`spktr` 81 波长胶片仿真**；**建议**：保留 `s5_loader.c`（`0x070F8000`）严格 Zero-FPU，允许 `S5_MOD.BIN` 在通过类似 Gate 3 `SoftFP-ABI` 检查（严禁 `hard-float` 与外部 `libm`）的前提下开启 `-mfpu=neon-vfpv4 -mfloat-abi=softfp`。
2. **评估 `mod_video.c` 扩表迁移至 Pure `0x067E6DD8` + `0x08A6836C`**：
   - `mod_video.c` 目前仍保留 `VID_PTR_NTSC_WL (0x06462C34)` / `VID_PTR_NTSC_UI (0x066931B8)` 指针重定向；上游已证实该区域周边存在 74 处硬编码偏移假设。后续修改视频模块时建议对齐 `Luminol v_patch` 的 6 Clean Hook + 跳表直写方式。

---

### P0（最高优先级 · 低风险高收益、即刻补齐现有短板）

1. **补全 `mod/mod_sd_fix.c` 的「回放防误重挂」Hook（3.77× 提速）**：
   - 接入 `0x064335AA BL 0x06427E60` Hook（仅在 `OCR[29]==0` 的现代 UHS-I 卡跳过进相册时的虚假 UHS-II 断电重挂，对真 UHS-II 卡 100% 透传），消除实机按 `PLAY` 键进回放时的 `~600 ms` 卡顿（`~814 ms → ~216 ms`），与现有 `mod_sd_fix.c` 零冲突。
2. **新增「电子快门 H 档连拍提速 (`burst`)」开关**：
   - 在 `mod/mod_ttl_flash.c` 或 `mod_photo.c` 挂接 `0x064A847C -> 0x064A7FFA`，将电子快门 H 档 AFS/MF 的 `wait_vds` 由原厂 `4` 改为 `0/1/2`（实机 `7.15 → 9.40 fps`），严格透传机械快门/EFC/AFC 与 1000 张热保护，补全“机械闪光连拍 (`MBURST`) + 电子高速连拍”双连拍矩阵。
3. **补强 `src/hook.c`、`mod_monitor.c` 与安全防线**：
   - **LUT 4×4 Bayer 2D 色度抗断层**：升级 `hook.c` 抖动矩阵，在 V-Log 格调下自动增强至 `±1.50 LSB` 消除天空/肤色断层；
   - **`shutoff` 持久化模式拆分**：提供「关 / 仅下次关机 / 每次关机」；
   - **基于 `PR #117` 审计成果加固 `mod_mem.h` / `mod_hook.h`**：核对 55 区间红线表、为 `4n+2` 拆分写补丁加关中断临界区与 Thumb-2 序言校验；
   - **文档补入 Issue #124 硬件警示**：在刷机/调试手册中醒目提示**勿长时间插 USB-C 供电调试，防止机身供电硬件损坏**。
4. **轻量视频功能补齐（`s5-unlocker v2.4` + `GialliDev`）**：
   - 合入 **1.65× / 1.25× 变形宽银幕屏幕反挤压** 与 **24-bit 48 kHz LPCM 音频（MOV）** 独立开关（纯配置/轻量指令补丁，先在 QEMU 与静态守卫中验证地址指纹无冲突）。

### P1（高优先级 · 显著增强摄影/视频核心能力）

1. **稳健移植「3K Open Gate (`2880×1920` 48/50/60p)」**：
   - 借鉴 `Luminol/vp_og3k.h`，**避免 `s5-unlocker` 写死 `0x070DDxxx` 启动分区**，将克隆的 `DIR1`（41 项）与 `48p TG` 表放入本仓持久状态区或 `mod_heap` 并加定时自愈；**必须同步合入 Issue #123 的 `0x0B397588 bit2` 视频档校验**，防止切回照片档 16:9 时取景被错误拉成 3:2。
2. **合入 `hzoom`（1.00×–3.00× 无级裁切/混合变焦）**：
   - 采用 `LIU-Y-K` `PR #85` 的 **8 处纯 BL Hook** 方案（先跳过 44 Hook 的 `cropzoom`），即可安全提供取景/录像 1:1 裁切变焦、单手混合变焦与 EXIF `0xA405` 实时回写。
3. **合入 `dofhud`（DFD 焦点图）与 `hwmon / ROKI-TEMP`（硬件状态面板）**：
   - 只读读取 `0x08B317F8` 24×15 DFD 相对深度图并绘制 3/5 色景深带；同时在控制中心状态栏或 HUD 补充 **分段锂电精确百分比估算** 与 **CMOS / BODY1 / BODY2 三路温度**。
4. **合入 `mp4l`（三表同步低码率开关）与 `safefmt`（安全格式化）**：
   - `mp4l` 通过同步缩放 `0x065AF25C`/`0x065A6742`/`0x065A3D40` 为日常/长录用户提供 4K `15~50M` 与 6K `25~100M` 省卡模式；`safefmt` Hook `0x063EAE94` 避免用户误用机内格式化清空 `S5_MOD.BIN`、控制中心配置与 100 个 LUT。

### P2（中优先级 · 需配套开启 `softfp` NEON 或较复杂交互）

1. **开启 `S5_MOD.BIN` 的 `softfp` VFPv4/NEON 支持并接入算力型模块**：
   - 移植 **`hdrgm`（ISO 21496-1 / Ultra HDR 增益图直出）**、升级 **`lvcnd` 至 17-bit NEON 加速版**，并按需在可控内存中评估 **`beauty` / `faceskin` 机内人像美肤** 与 **`spktr` 完整 81 波长胶片模拟**。
2. **移植 `s5-unlocker v2.5` 三大视频创作辅助能力**：
   - **`Synchro Scan`（±0.1 Hz 实时频闪消除微调）**、**`Gyroflow`（500 Hz IMU `.gcsv` 伴随写入，极适合后期增稳）** 与 **`False Color`（View Assist Fn 一键伪色切换）**。
3. **互联与配套生态升级**：
   - 移植 `PR #73` **`LUMIX Flow` USB-C 外接手机监视器模式（PID `0x2384`）**；
   - 升级 **LumiDeck「光匣」**：新增「仅同步更新 `S5_MOD.BIN` / 转换带格调标签的 `.S5L` LUT」快捷通道（吸收 `LumixTool v0.5.1` 与 `LUMIX-LUT-Manager` 优点），并预置 `mc801` 安全格式化保护提示。

### P3（持续观察 / 暂入第 7 页实验区或继续封禁）

- **第 7 页实验区观察候选**：`af_tune`（视频 AF-C 抗抽搐阻尼）、`range`（区间批量删图，需极其严谨的文件系统与星标保护测试）、`cropzoom v9.1`（等待 `@waliean` 等在上游修复偏色/色散及配准问题后再评估）、`LogC3` 48 段 Gamma 曲线（待 `SanJoeng` 完成 AWG3 矩阵实拍闭环）、`xibaibaibai` 长曝光实时预览刷新提速（[Issue #114](https://github.com/LumiMod/Luminol/issues/114) 待发 PR），以及社区早期讨论 RFC（`Issue #72` AFC 人脸框、`Issue #119` 曝光包围融合）。
- **继续严禁合入**：
  - **`DEVKIT_NET`（`s5netd` / `lumixlab`）**：尽管 `PR #117` 进行了重度安全加固，但近期仍有安卓端连接问题（Issue #100/#120）且需改写 `[30] rootfs1` 并伴随 USB-C 供电老化风险（Issue #124），本仓继续保持纯安全底座定位，暂不纳入；
  - **永久硬红线保持不变**：严禁 **`5.4K Open Gate (0x00EF/0x00F0)`**、**`0x502` 16 帧手持高像素**、**`SDR104` 超频**、**`0x063C1982`**、**`0x066BFD22` 叶子改写** 与 **`MC801e.upd`**。
