[中文](README.md) | [English](README.en.md)

# Panasonic Lumix DC-S5 (FW V2.90) 全功能开源增强固件 · All-in-One V2

> **6 大分类页面 · 42 项机内控制功能 · 跨平台桌面伴侣 APP（图形化向导 + 自由裁剪） · 极简常驻安全底座 + SD 卡热加载 `S5_MOD.BIN` · 10 套离线 QEMU/Unicorn 仿真全通过**

---

## 控制中心与桌面伴侣 APP 实机画面预览

> 以下机内界面均由编译产物 `S5_MOD.BIN` 在 **QEMU ARMv7-A（双别名 MMU）** 中运行官方 `03_program.bin` OpenVG 实时渲染捕获；桌面伴侣界面为 Chromium 实渲染截图。

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="控制中心 6 页总览" width="100%"/>
</p>

| 视频画质（第 1 页） | 拍照与计算摄影（第 2 页） | LUT 与胶片格式（第 3 页） |
| :---: | :---: | :---: |
| <img src="docs/screenshots/cc_page1.png" width="290"/> | <img src="docs/screenshots/cc_page2.png" width="290"/> | <img src="docs/screenshots/cc_page3.png" width="290"/> |
| **闪光与预览（第 4 页）** | **监看与硬件（第 5 页）** | **系统与诊断（第 6 页）** |
| <img src="docs/screenshots/cc_page4.png" width="290"/> | <img src="docs/screenshots/cc_page5.png" width="290"/> | <img src="docs/screenshots/cc_page6.png" width="290"/> |

| S5II 同款底部实时 LUT 快捷栏（`Fn` 键呼出） | 跨平台桌面伴侣 APP（Windows / macOS 向导与裁剪） |
| :---: | :---: |
| <img src="docs/screenshots/cc_lut_bar.png" width="440"/> | <img src="docs/screenshots/desktop_app_overview.png" width="440"/> |

---

## 一、核心功能亮点全景（42 项机内功能 + 桌面端伴侣）

### 1. 视频画质全面进化（控制中心 第 1 页）
- **电影分辨率与帧率全量解禁**：置顶 **6K Open Gate（3:2 全传感器）**、5.9K / 4K-A 150M / **True 24.00p**，解除 4K/FullHD 录制时长限制与 Live HDMI 断流限制。
- **全宽 CinemaScope 变形宽银幕**：解锁 CS6K / CS4K / UHD Wide / CS3K（24p/25p 及可选高帧率模式），并与 Open Gate 隔离防止越界花屏。
- **ALL-I 帧内高码率 & 10-bit S&Q**：开放 **13 档 ALL-I（最高 400Mbps 4K/C4K、200Mbps 1080p）**，以及 NTSC **10-bit 1080p S&Q 慢动作（`QID 0x0026`）**。
- **5.9K HEVC 提速 265Mbps + 91 MiB 红线护栏**：突破原厂 200M 限制至 250M/265M，同时对 6K OG (`0x00ED`) 强制锁死原厂安全上限，防硬件溢帧。
- **Cinema Mode 真零锐化零降噪**：12 半字原生寄存器清零机内涂抹与人工锐化，彻底释放 V-Log 原生质感。
- **物理级安全屏蔽 `5.4K Open Gate`**：明确剔除实机必黑屏挂死的 `0x00EF/0x00F0`，绝不冒险。

### 2. 计算摄影与全球 27 语种（控制中心 第 2 页）
- **手持 9600 万高像素 (`0x501` 8 帧防抖)** + 扩展曝光至 `60s ~ 1/8000s`（严格避开卡死 13% 的危险 `0x502` 路径）。
- **Live ND 实时电子减光 (`ND2 ~ ND16`)**：无需物理镜片，多帧平均值合成慢门流水直出 RAW+JPEG。
- **延时摄影 AE 优先规则延长至 `30s`**、**双原生 ISO（AUTO / LCG / HCG）` `LDREX/STREX` 原子锁定**。
- **全区域 27 国菜单语言解锁（纯 RAM）**：无需改写 NAND 分区，即刻自由切换简体中文 / 繁体中文 / 日文 / 英文等全语种。
- **社区探索开关 `[实验]`**：SD 流式 AI 对焦增强（`af_boost`）与 DJI LiDAR 跟焦伪装（`lidareye`，显式标记默认关闭）。

### 3. 机内色彩实验室、实时 LUT 与格式工厂（控制中心 第 3 页）
- **100 个 SD 卡实时 3D LUT（`.cube` / `.vlt`）+ S5II 同款底部快捷条**：机内实时预览、Direct-YCbCr 直出烘焙、**0%–100% 混合强度控制**与按照片格调绑定。
- **回放 LUT 防双叠修复（`0x866AE770`）**：修复回放时 View Assist 重复叠加导致的严重过曝与偏色。
- **机内流式格式工厂 `FMTFAC`**：支持 **HLG `.HSP → 10-bit HEIC/HIF`**、**S5 `.RW2 → S5M2 .RW2`** 以及 **iOS / 小红书 / OPPO 通用 3 秒实况照片（Live Photo）**。
- **SpektraFilm 物理胶片模拟 `[Beta]` & 日期画框水印**：内建防冲突互斥保护，开启 `SpektraFilm` 时自动安全挂起 3D LUT 烘焙并弹窗提示。

### 4. TTL 闪光速度革命与连拍突破（控制中心 第 4 页）
- **TTL 自适应降延迟 `v4.5`**：将原厂 110–130ms 冗余预闪等待压缩至 **19–35ms** 级瞬发（支持稳妥单闪、旧副厂兼容；开启 HSS 高速同步时务必切回原厂关闭）。
- **M 档闪光连拍不降速（`MBURST v1.4`）**：专用 `0x86378700` 洞穴 8 Hook，消除原厂插灯连拍从 `6.66 fps` 跌至 `3.55 fps` 的人为瓶颈。
- **插灯解锁 120fps 高帧率取景 + `Fn2` 闪光环境光实时预览**（含 ISO 到顶不退出修复与 DFD 保护）。

### 5. 专业监看仪表盘 & 原厂底层缺陷修复（控制中心 第 5 & 6 页）
- **OpenVG 硬件级波形图（WFM）/ 矢量示波器（VSC）** + 4 角停靠与 5 级尺寸控制。
- **电影监看 HUD**：红框提示、多种宽银幕/竖屏安全框比例（`2.39:1` / `9:16` / 双框 / `4:5`）、顶/底部 **主板 NTC 实时摄氏温度与长录计时**。
- **关机一键闭合快门帘防尘（`shutoff`）**：附带电池电压与物理开关双重安全校验。
- **SD 卡槽 200mA 限流突破至 600/800mA + 槽 1 盲探提速**：严格通过安全点 `0x064BBE6A` / `0x063CA3AE` 实现（绝不碰禁区 `0x063C1982`，绝不超频危险的 `SDR104 200MHz`）。
- **个性定制与一键退回原厂**：`MBG3` 自定义菜单壁纸、28 组自定义开关机/对焦 WAV 音效、3 套主题配色与第 6 页 **一键原子全撤回**。

### 6. 跨平台桌面端伴侣 APP（`desktop-app/`，Windows + macOS）
- **官方 V2.90 SHA-256 本地核验**（不内嵌任何版权固件，自动比对 `b2ec4aee...0827e1`）。
- **SVG 相机机身交互式图文向导**：明确指引 `P` 档 + `Single` + `PLAY + AF ON` 服务模式及「**断开 USB → 拔线 → 绝不关机重启 → 直接进菜单更新**」。
- **42 项功能自由勾选与物理裁剪**：取消勾选不想要的功能即可物理剔除多余资源包，自动生成 `128 B` 二进制匹配校验和的 `S5_CC.CFG` v5，macOS 自动清理 `._*` 边车文件并做**全文件 SHA-256 写后回读校验**。
- **常驻四级「应急救砖工具箱」**：一键验证制备 `MC801.upd` 通道 4 盲刷恢复卡。

---

## 二、快速部署与安装教程

> **适用机型与现状诚实声明**：仅限初代 **Panasonic Lumix DC-S5（`MC801` / 官方固件 `V2.90`）**，严禁刷入 S5M2 / S5M2X / S1。V2 全套代码与配置编码器已通过 **10 套离线 QEMU / Unicorn / Boot 完整性校验**（`all_passed: true`，`hardware_tested: false`——尚未完成实体真机上电实测）。首次上机请使用电量 `>= 70%` 原厂电池。

### 路径 A：使用桌面端伴侣 APP 一键向导（推荐给摄影用户）

```bash
cd desktop-app
npm install --no-audit --no-fund
npm run dev          # 或 npm run build && npm run pack 本地打包
```

1. **校验官方固件并选底座**：拖入您自备的官方 `S5___V29.bin`，核验 SHA-256 通过后选择最稳妥的 **`S5___V30_stock_ecdsa.bin`**（零永久签名改动）。
2. **自定义裁剪并一键写入 SD 卡**：在面板自由勾选功能（默认已全选稳健项），选择相机槽 1 格式化后的 SD 卡写入，等待全部文件通过写后 SHA-256 回读核验。
3. **USB 服务模式安全跳签**：按 APP 机身示意图操作相机进入 `04DA:2370` 服务模式（Windows 需先用 Zadig 给该设备绑定 `WinUSB`），执行绕过并严格按红框提示操作：**断开工具 → 拔掉 USB → 切勿关机重启 → 直接进相机「设置 → 版本显示 → 固件更新」完成升级**。

### 路径 B：手动准备 SD 卡文件与目录结构

```text
SD 卡根目录 (A:\，相机卡槽 1)
├── S5___V30_stock_ecdsa.bin  # 主固件底座（推荐零签名修改版，刷完可删）
├── S5_MOD.BIN                # 核心热加载模块（必须长期保留，V2 约 94.7 KB）
├── S5_CC.CFG                 # [自动或伴侣生成] 128 B 控制中心 v5 配置（兼容 v3/v4）
├── MENU_BG.BIN               # [可选] MBG3 自定义菜单背景（10.5 KB）
├── SOUNDS\00.wav ~ 27.wav    # [可选] 自定义提示音
└── LUT\LIST.TXT & *.cube     # [可选] 最多 100 个机内实时 LUT
```

- **控制中心入口**：开机后按一下任意物理按键触发 10ms 无感加载，随后进入 **`设置 (扳手) -> 控制中心`**（原「像素更新」处）；取景时按 **`Fn`** 可直接呼出 S5II 风格底部实时 LUT 快捷栏。
- **操作按键**：`上下` 切行自动翻页，`左右` 切换开关/档位，`SET` 快速步进 LUT `+10` 或保存/触发动作，`PLAY` 退出。

### 应急恢复与四级救砖策略

| 级别 | 触发方式 | 适用场景与动作 |
| :---: | :--- | :--- |
| **1 级** | 控制中心 第 6 页 → **`恢复原厂全撤回`** | 纯 RAM 级将全部动态钩子与参数按快照逐字节回滚至原厂 |
| **2 级** | 关机拔卡删掉 **`A:\S5_MOD.BIN`** | 常驻底座找不到模块直接以 100% 原厂逻辑开机（连续 2 次失败亦会触发 **Safe Mode** 自动熔断） |
| **3 级** | USB 服务模式运行 **`tools/recover.py --apply`** | 写 RAM `ver=0x0200` + `bypass=1` 后热更官方 `S5___V29.bin`（跳过重启直接进菜单更新） |
| **4 级** | **通道 4 冷插电池盲刷 (`MC801.upd`)** | 将验证过的官方 `S5___V29.bin` 重命名为 `MC801.upd` 放卡根目录 → **拔出电池 → 拨盘至自拍计时 → 电源先拨 ON → 按住 `AF-ON + PLAY` → 插入电池自动盲刷官方 V2.90** |

---

## 三、技术细节、内存版图与离线验证体系

### 1. Mode-A V2 内存版图与双别名架构

```text
  0x06280000 .. 0x064759BE   [NAND 100% 原厂保留] 异常向量、早启动、驱动与通道 4 门禁
  0x06642F5C                 [常驻 Hook] 非叶子实体按键入口 (bl 0x066BFD22 -> ldr_phys_key_hook)
  0x064759BE / 0x064759C6    [常驻 Hook] Raw Input / Soft Key
  0x066BEEA6 / 0x068596AE    [常驻 Hook] UI Event / 设置菜单 (0x01B5 控制中心)
  0x0686A074 / 0x066AE7C4    [常驻 Hook] Fn->LUT / LiveView LUT Gate / eglSwapBuffers
  -----------------------------------------------------------------------------------------
  0x070F8000 .. 0x070FBFFF   [16 KB] 常驻 s5_loader.c (ABI v3, DCCIMVAC + ICIALLUIS, 零 VFP)
  0x070FC000 .. 0x070FCFFF   [ 4 KB] S5ModTable + S5LoaderTelem (@ +0x50) + DMA 缓冲
  0x07100000 .. 0x071FFFFF   [ 1 MB] SD 热加载 S5_MOD.BIN (V2 实占 94,752 B + 43,328 B BSS)
  0x07200000 .. 0x07203FFF   [16 KB] CcState + LUT 表 + S5BootGuard (@ 0x07203000 两次熔断)
  -----------------------------------------------------------------------------------------
  0x86370000 .. 0x86377FFF   Fn2 闪光实时预览专用洞
  0x86378000 .. 0x863786FF   TTL ADAPTIVE v4.5 + FLASH120 专用洞
  0x86378700 .. 0x863788FF   MBURST v1.4 (512B 专用洞，8 Hook，零冲突)
  0x879F7900 (07_postboot3)  pb3_stub (Direct-YCbCr JPEG 烘焙入口)
```

### 2. 核心工程安全改进（V2）
- **缓存一致性彻底对齐**：`loader/s5_loader.c` 与 `mod/mod_mem.h` 全线改为 **`DCCIMVAC (c7,c14,1)` + `ICIALLUIS` + `ICIALLU` + `BPIALL` + `dsb sy` + `isb`**，杜绝多核 L1/L2 陈旧指令卡死。
- **`S5BootGuard` 连续重启熔断（`0x07203000`）**：对同一 `CRC32` 的 `S5_MOD.BIN` 连续 2 次入口未安全返回自动进入 `Safe Mode`（`load_err = 5`）。
- **Safe-Updater v2.1 全保护校对（`tools/boot_integrity_policy.json`）**：强制校对 `loader1~3`、`03_program.bin` **54 个无重叠安全保护区间**（涵盖官方/Luminol 48 个核心区）、**23 个硬锁分区**与 **9 个分区头魔数**，同时阻断 `0x0681E9DE == 0xE009` 异常。
- **编译器零 VFP 约束**：全程使用 `clang --target=armv7-none-eabi -mthumb -mno-movt -mfpu=none -mfloat-abi=soft -fno-vectorize -fno-slp-vectorize`，并通过 Capstone 二进制扫描核实零浮点指令。

### 3. 本地一键构建与 10 套离线验证复现

```bash
# 1. 创建独立 Python 虚拟环境
python3 -m venv .venv
.venv/bin/python -m pip install capstone unicorn pillow pycryptodome

# 2. 解包官方 V2.90 固件并一键构建双底座与 S5_MOD.BIN (需自备 official/S5___V29.bin 与 tools/panasonic-aes5)
.venv/bin/python tools/unpack_official.py
.venv/bin/python tools/build_all.py

# 3. 运行静态守卫 + Safe-Updater Boot 完整性 + Unicorn 指令测试
.venv/bin/python tests/test_static_guards.py
.venv/bin/python tools/test_boot_integrity.py -v
.venv/bin/python tests/test_ttl_unicorn.py
.venv/bin/python tests/test_fn2_unicorn.py

# 4. 运行 5 套 Docker QEMU ARMv7-A 全链仿真与截图生成
docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine sh -c \
  "python3 tests/test_video_qemu.py && python3 tests/test_control_center_qemu.py && \
   python3 tests/test_menu_bg_qemu.py && python3 tests/test_v2_modules_qemu.py && \
   python3 tests/test_full_coexistence_qemu.py && python3 tools/capture_emulator_ui.py --capture"
.venv/bin/python tools/capture_emulator_ui.py --render
.venv/bin/python tools/gen_verification_summary.py

# 5. 运行桌面端伴侣单元测试与编译
(cd desktop-app && npm install --no-audit --no-fund && npm run typecheck && npm test && npm run build)
```

| 验证套件 | 覆盖范围 | 实测结果 |
| :--- | :--- | :--- |
| `static_guards` | 原厂字节指纹、调用点签名、Cave 边界与 V2 扩展桩校验 | **86/86 + 9/9 PASS** |
| `test_boot_integrity` & `verify_boot_integrity` | 篡改注入拦截 + 双底座 3 Loader + 54 程序保护区 + 23 硬锁区 + 9 魔数 | **7/7 + PASS** |
| `video_qemu` / `control_center_qemu` / `menu_bg_qemu` | 视频解锁回滚、100 SD LUT、v5 配置冷启、`MBG3` 自定义背景 | **5/5 + 9/9 + 4/4 PASS** |
| `v2_modules_qemu` & `full_coexistence_qemu` | `0x06642F5C`、2 次熔断 Safe Mode、V2 全模块开启共存与逐比特全撤回 | **8/8 + 10/10 PASS** |
| `ttl_flash120_unicorn` & `fn2_preview_unicorn` | `ADAPTIVE v4.5`、`FLASH120`、`MBURST` 基础 + Fn2 状态机与 ISO 护栏 | **20/20 + 21/21 PASS** |
| `desktop-app` (`npm test`) | `CcDiskCfg` 128B 编解码与 C 校验和一致、互斥裁剪、Mock USB、SD 回读、`MC801.upd` | **5/5 PASS** |

---

## 四、欢迎社区继续开发 & 站在巨人的肩膀上

### 🤝 欢迎人类开发者 & AI Coding Agent 共建

本项目**高度欢迎社区继续二次开发与提交 PR**：
- 我们专门编写了 **[AGENTS.md](AGENTS.md)**（面向 Codex / Antigravity / Claude Code / Cursor 等 AI 编程代理），详细列出了仓库内存地图、禁止触碰的硬件红线、`gen_zh_font.py` 自动补字库流程以及全部 10 套离线验证命令，欢迎您直接使用 AI 辅助扩展新模块、新机型调研或实机日志校准。
- 如您有初代 S5 实机测试环境，欢迎在 Issue 提交兼容性记录、LUT 实拍色彩对比或实机 UART/遥测诊断日志。

### 🏆 站在巨人的肩膀上 · 上游开源先驱致谢

本项目（`lumix-s5-all-in-one`）建立在松下相机逆向开源社区多年积累、无私分享文档与实机试错之上，在此向以下所有上游项目及贡献者致以最诚挚的敬意：

| 上游项目 / 作者 | 核心贡献与本项目借鉴点 |
| :--- | :--- |
| [**LumiMod/Luminol**](https://github.com/LumiMod/Luminol) | 新一代插件与 SDK 架构、`v_patch.c` 6-Hook 视频扩容与 91 MiB 码率护栏、`Safe-Updater v2.1`、`wfm` / `cinhud` / `dualiso` / `shutoff` / `lut17` / `spktr` / `lidareye`、`s5_heap` 及 SD 提速分支 (`fix/sd-speed-analysis`) |
| [**LumiMod/Lumix_Tool**](https://github.com/LumiMod/Lumix_Tool) & [**LumiMod/s5-emulator**](https://github.com/LumiMod/s5-emulator) | `postboot2` 真机物理按键 RCA（揭示 `0x06642F5C` 与 `DCCIMVAC + ICIALLUIS` 根因）、通道 4 冷插电池救砖流程、`0x06E35100` 声音表与 QEMU 双别名仿真器 |
| [**CeciliaSong/Luminol-S5D**](https://github.com/CeciliaSong/Luminol-S5D) | 纯 RAM 27 国语言解锁 (`cn_lang`)、电子减光 **Live ND (`lvcnd`)**、**手持 96MP `0x501` (`hhrs`)** 实证与延时摄影 AE 30s (`timelaps`) |
| [**shejicat/Luminol-FormatFactory**](https://github.com/shejicat/Luminol-FormatFactory) | 机内流式格式工厂 **`fmtfac`**（`.HSP->.HIF`、`S5->S5M2 .RW2`、3s 实况照片） |
| [**zhy-666-6/luminol-lut-binding**](https://github.com/zhy-666-6/luminol-lut-binding) | 按照片格调独立绑定 LUT 与 0%–100% 混合强度控制思路 |
| [**huaimin233/DC-S5-Flash-Delay-Fix**](https://github.com/huaimin233/DC-S5-Flash-Delay-Fix) & **Fn2 / MBG3** | **TTL 闪光降延迟 (`ADAPTIVE v4.5`)**、**`FLASH120`**、**`MBURST v1.4`**（M 档连拍提速）、**Fn2 闪光实时预览**与 **`MBG3`** 自定义菜单背景 |
| [**rileydeacon/s5-unlocker**](https://github.com/rileydeacon/s5-unlocker) | V2.2.1 `ALL-I 13 档`、`CinemaScope`、`True24p`、`10-bit S&Q` 参数表与风险格式隔离 |
| [**John Druzbik**](https://github.com/williamwu1234/S5-reverse-engineering-core) · **williamwu1234** | V-Log **Cinema Mode** 12 半字零锐化/零降噪研究与 MC801 V2.90 逆向基线文档 |
| [**yis2014/Lumix_Tool**](https://github.com/yis2014/Lumix_Tool) & [**LumiMod/s5-update-bypass**](https://github.com/LumiMod/s5-update-bypass) (`Siegfried82`) | AI 追焦流式增强实验、`Mode-A` 引导架构、Direct-YCbCr 烘焙与 USB 跳签解锁工具 |
| [**qh7574**](https://github.com/qh7574/lumix-gen1-fw-key-guide) · [**ybh8341**](https://github.com/ybh8341/lumix-s5-v29-firmware) · [**a2972693369-cloud**](https://github.com/a2972693369-cloud/lumix-sync-modded) · [**lhsheung**](https://github.com/lhsheung/LUMIX-LUT-Manager) | 松下一代机 AES-5 密钥/容器文档、历史开源快照与移动端/桌面 LUT 生态探索 |
