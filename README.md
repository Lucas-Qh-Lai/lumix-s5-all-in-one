[中文](README.md) | [English](README.en.md)

# Panasonic Lumix DC-S5 (FW V2.90) 全功能开源增强固件 · All-in-One V2

> **纯黑松下原厂风格触控 UI · 7 大分类页面 42 项全可调控制（移除全部只读占位 · 第 7 页独立实验区） · 替换「在线使用手册」入口（保留原厂像素刷新） · LumiDeck「光匣」v1.0.1（强制先底座后 Mod 流程 · 直接内置两版底座固件无需官网下原厂验证 · 写卡自动弹出 SD · 修复控制中心空菜单与 USB 绕过逻辑） · 全套离线 QEMU/Unicorn 仿真通过**

> [!WARNING]
> **免责声明 / Legal & Safety Disclaimer**：本项目为独立开源社区技术研究与验证项目，与松下（Panasonic）无任何官方关联，软件按「现状（AS-IS）」提供。固件已通过 10 套离线 QEMU / Unicorn 仿真校验，但尚未经过实体真机全量上电实测（`hardware_tested: false`）。**任何刷机操作及启用第 7 页实验性功能之风险均由用户自行承担**；严禁跨机型刷入（仅限初代 DC-S5 `MC801` V2.90）。

---

## 控制中心与 LumiDeck（「光匣」）实机界面预览

> 以下机内界面均由编译产物 `S5_MOD.BIN` 在 **QEMU ARMv7-A（双别名 MMU）** 中运行官方 `03_program.bin` OpenVG 实时渲染捕获；桌面应用界面为 LumiDeck 实渲染截图。

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="控制中心 7 页与 LUT 栏总览" width="100%"/>
</p>

| 视频画质（第 1 页） | 拍照与计算摄影（第 2 页） | LUT 与胶片格式（第 3 页） |
| :---: | :---: | :---: |
| <img src="docs/screenshots/cc_page1.png" width="290"/> | <img src="docs/screenshots/cc_page2.png" width="290"/> | <img src="docs/screenshots/cc_page3.png" width="290"/> |
| **闪光与预览（第 4 页）** | **监看与 SD/相册修复（第 5 页）** | **系统与诊断（第 6 页）** |
| <img src="docs/screenshots/cc_page4.png" width="290"/> | <img src="docs/screenshots/cc_page5.png" width="290"/> | <img src="docs/screenshots/cc_page6.png" width="290"/> |
| **实验性功能独立页（第 7 页）** | **底部黑底 LUT 触控快捷栏** | **电影安全框 + NTC + WFM HUD** |
| <img src="docs/screenshots/cc_page7.png" width="290"/> | <img src="docs/screenshots/cc_lut_bar.png" width="290"/> | <img src="docs/screenshots/cc_hud_overlay.png" width="290"/> |

| LumiDeck 光匣 · 官网 V2.90 一键下载 | LumiDeck · 真机实拍按键引导 | LumiDeck · 关于、查更与致谢 |
| :---: | :---: | :---: |
| <img src="docs/screenshots/desktop_app_overview.png" width="290"/> | <img src="docs/screenshots/desktop_app_usb_guide.png" width="290"/> | <img src="docs/screenshots/desktop_app_about.png" width="290"/> |

---

## 一、完整功能与整合清单（7 页 42 项全可调开关 + LumiDeck 光匣）

> 我们坚持**诚实透明工程原则**：以下明确区分稳健功能（第 1–6 页）、独立隔离的实验功能（第 7 页，默认全关）以及因架构/硬件安全红线未并入的项目。

### 1. 原厂级触控 UI 与交互入口
- **安全入口绑定**：替换 **`设置（扳手）→ 其他 → 控制中心`**（原「在线使用手册 / `Online Manual`」入口 `0x0685942A`），**100% 完整保留原厂「像素刷新」(`0x068596AE`)**。
- **纯黑 `#000000` 松下原厂美学 + 机背液晶屏全触控**：左侧 7 页分类导航栏 + 斑马底纹行 + 原厂琥珀/青蓝/翠绿主题切换 + 大面积 `>= 48px` 触控热区 + EVF/HDMI 防误触护栏（`0x0B14BFC0`），支持指触直接选页、调值与弹窗确认全撤回；内置 `318` 枚汉字点阵。

### 2. 第 1 页：视频与电影画质（稳定）
- **电影分辨率与帧率全量解禁**：置顶 **6K Open Gate（3:2 全传感器）**、5.9K / 4K-A 150M / **True 24.00p**，解除 4K/FHD 录制时长限制与 Live HDMI 断流限制。
- **全宽 CinemaScope 变形宽银幕**：解锁 CS6K / CS4K / UHD Wide / CS3K（24p/25p 及高帧率模式），与 Open Gate 物理隔离防越界花屏。
- **ALL-I 帧内高码率（13 档）& 10-bit S&Q**：开放 **4K/C4K 400Mbps、1080p 200Mbps ALL-I** 与 **NTSC 10-bit 1080p S&Q（`0x0026`）**（保护 PAL 原厂 S&Q）。
- **5.9K HEVC 提速 265Mbps + 91 MiB 红线护栏**：`0x00ED` 6K OG 强制锁定原厂安全上限防溢帧。
- **Cinema Mode 真零锐化零降噪**：12 半字原生寄存器清空 V-Log 机内涂抹感与人工过锐。
- **安全物理屏蔽**：永久剔除实机必黑屏挂死的 **`5.4K Open Gate`（`0x00EF/0x00F0`）**。

### 3. 第 2 页：计算摄影与 27 国菜单语言（稳定 + 实验标记）
- **手持 9600 万高像素 (`0x501` 8 帧防抖 + MODE2 融合 4 Hook)** + `60s` 扩展曝光（严格屏蔽卡死 13% 的危险 `0x502`）。
- **Live ND 电子减光 (`ND2 ~ ND16`)**：机内多帧合成为 RAW+JPEG 慢门丝滑流水效果。
- **延时摄影 AE 优先扩展至 `30s`**：完整移植整数 Shutter-First / ISO-First Planner，打破原厂 `1s` 快门上限。
- **双原生 ISO 原子锁定 (`AUTO / LCG / HCG`)**：通过 `LDREX/STREX` 原子写 `0x063029D0`，杜绝多核竞态。
- **全区域 27 国菜单语言解锁（纯 RAM + PB1 自愈 BL）**：无需修改 NAND 字库，开机即切全部 27 国语言并支持持久生效。
- *注*：所有只读状态占位行已彻底移除，第 2 页共 5 项全部为真实可调/可选开关；实验性功能已全部独立移至 **第 7 页**。

### 4. 第 3 页：纯黑底 LUT 系统与格式工厂（稳定 + 互斥护栏）
- **100 个 SD 卡实时 3D LUT（`.cube/.vlt`）+ 黑底原厂触控快捷栏**：`Fn` 键 / `Q.Menu` 呼出，`Direct-YCbCr` JPEG 直出烘焙、**0%–100% 强度融合**、**按照片格调绑定**、扩展至全原生照片格调与 **`0x866AE770` 回放防双叠过曝修复**。
- **机内流式格式工厂 `FMTFAC`**：支持 **HLG `.HSP → 10-bit HEIC/HIF`**、**S5 `.RW2 → S5M2 .RW2`** 与 **iOS/小红书/OPPO 通用 3 秒实况照片**（带运行时 FS 保活监控）。
- **`PDeco` 纯整数 RTC 日期画框水印 & 互斥保护**：按实时时钟在图片角落直印 `YYYY.MM.DD`；激活互斥模式时自动安全关闭实时 LUT 烘焙并弹底部黄条提示。

### 5. 第 4 页：TTL 闪光与高帧率取景（稳定）
- **TTL 自适应降延迟 `v4.5`**：将原厂 `110~130ms` 冗余预闪压缩至 **`19~35ms`** 级瞬发（支持稳妥单闪与旧副厂兼容；**使用 HSS 高速同步前请切回原厂关闭以防过曝**）。
- **M 档闪光连拍不降速（`MBURST v1.4`）**：专用 `0x86378700` 洞穴 8 Hook 恢复 `6.66 fps` 机械连拍。
- **插灯解锁 EVF `120fps / AF120` + `DFD 退出保护 (0x06664348)` + `Fn2` 环境光实时预览**（含 ISO 到顶不退出修复）。

### 6. 第 5 & 6 页：专业监看 HUD、SD 提速、定制与原子撤回（稳定）
- **硬件 WFM 波形图 / VSC 矢量图**：遵循原厂离散尺寸（`488x198 / 732x264` 等）、OSD 互斥门控、`50% / 75% / 100%` 三档透明度调节。
- **电影监看 HUD**：顶部/底部 **主板 NTC 实时摄氏温度 + 电池电压 + 计时**、`2.39:1 / 9:16 / 双框 / 4:5` 安全框引导。
- **两段式关机合幕保护（`MSHUT`）**：拔电源且电量 `>= 6.8V` 自动闭合机械快门帘防尘。
- **SD/相册回放卡顿修复 & 功耗热升级（`mod/mod_sd_fix.c`）**：
  - **已挂载槽 1 / 槽 2 开机热升级**：针对初代 S5 启动时 `S5_MOD.BIN` 尚未接管前 SD 卡已在 `200mA` 限流状态下完成挂载的问题，开启后自动读取 `SddHandleForDriver (0x08AF6018)` 并通过原厂 `SDD_Ioctl (0x063BFE16)` `ioctl=0x33` 阶梯协商 `800/600/400mA`（无需拔卡重启），缓解高速 V30/V60 卡相册浏览与缓冲区回读卡顿。
  - **盲探缓存 `0x41 -> 0x21` + SDR50 快速回落**：修正 `[0x08AB0774 + 0x2C]` 遗留 `0x41` UHS-II 盲探标志避免每次重挂载空等 `85+ ms`，并在 SDR50 重试失败时快速回落至 SDR25。
  - **硬安全红线**：**严禁修改 `0x063C1982`、严禁开启危险 `SDR104 200MHz`**（S5 无 CMD19 动态采样相位代码）。
- **个性定制 & 一键原子撤回**：`MBG3` 自定义壁纸、28 组自定义开关机/对焦 WAV 音效、3 套主题配色，及第 6 页弹窗确认 **一键原子全撤回**。

### 7. 第 7 页：独立实验性功能菜单（默认全关 · 请谨慎启用）
- 在控制中心左侧栏高亮琥珀色 **「7 实验」** 与顶部/底部 **红琥珀免责声明条**，集中隔离以下尚未完成全量实机标定的功能：
  1. **`AI 对焦追焦增强`**（`af_boost`，双调用点 Hook `0x067E077A/A6`）
  2. **`LiDAR 跟焦开关`**（`lidareye`，`0x03010031/32 -> 0x065D2710` + PB5 伪装槽）
  3. **`Wi-Fi 保持 UHS-II`**（`wifi_uhs2_keep`，在 `0x063E5EF4` 拦截 `a1 == 1` 降速，保持无线传输期间 UHS-II 速率）
- 内置 **`一键关闭全部实验项`**（安全撤回全部 3 个实验 Hook 同时保留稳健模块与 SD 修复）以及 **实时激活计数（默认 `0/3`）**。

### 8. LumiDeck（「光匣」，`desktop-app/`）v1.0.1 原生跨平台桌面端与一键安装包
- **严格分步向导 + 免下载直接内置双底座**：强制引导顺序 **① 先刷底座（内置 `S5___V30_stock_ecdsa.bin` 安全版 与 `S5___V30.bin` 永久免绕过版，无需用户自己去松下官网下载官方 V2.90 核验） → ② 再写入 `S5_MOD.BIN` 与配置**，彻底杜绝步骤误导；官方 V2.90 下载仅保留在「四级应急救砖箱」中。
- **跨平台真机 USB 服务模式 + 写卡自动弹出 SD**：集成内置 **WebUSB (`04DA:2370`)** + Python WinUSB/libusb 双通道，完整执行锚点校验、无线安全门检查与 5 项 USB 阻断门清除（移除默认假连 Mock）；底座与 Mod 写入校验完成后自动安全弹出 SD 卡（macOS `diskutil eject` / Windows Shell 弹出 / Linux `udisksctl`）。
- **「关于与检查更新」与安装包**：采用 macOS vibrancy 与 Windows 暗浅自适应视觉规范，支持 GitHub Release 更新检查与打包产物（`LumiDeck-1.0.1-mac-arm64.dmg`、`LumiDeck-1.0.1-mac-x64.dmg`、`LumiDeck-1.0.1-win-x64-Setup.exe`）。

### 9. 未纳入本版固件的功能与原因总表（含 S9 / 社区调研对照）

| 调研/社区功能 | 结论分类 | 未纳入或屏蔽的具体原因 |
| :--- | :--- | :--- |
| **松下 S9 同款 `3K 120fps` / `6K XPAN 48p`** | **硬件不支持** | S9 搭载新一代 **64 位 L² Venus Engine**（高带宽 ISP / MIPI / HEVC 管线）；初代 S5（2020）为 **32 位 Cortex-A7** 且受制于 **91 MiB 双核 HEVC 编码池** 上限，硬件上无法实现 `3K 120fps` |
| **社区 `s5-unlocker v2.3` `3K OG 48/50/59.94p` & 多分辨率 `6K OG`** | **深度改写启动分区 · 暂未纳入** | 上游已在 S5 实证 2×2 像素合并（`2880×1920`，`12.4ms`），但需对 `07_postboot3`（`0x077C1824..`）与传感表做 15+ 处内联跳板；为坚守零 Boot 越界与全离线 QEMU 回归红线暂未合入 |
| **`5.4K Open Gate`（`0x00EF/0x00F0`）** | **存在死机危险（永久封禁）** | 社区实机已反复验证选中即黑屏挂死，代码中物理屏蔽 |
| **16 帧手持高像素 `0x502`** | **存在卡死危险（永久封禁）** | 实机合成必卡死在 13%；本版改用稳健 `0x501` 8 帧防抖方案 |
| **SD 卡 `SDR104 (200 MHz)` 超频** | **存在写坏危险（永久封禁）** | 初代 S5 缺乏 CMD19 动态采样相位校准，存在静默写损坏风险，代码物理拦截 |
| **完整 81 波长 `SpektraFilm` 胶片光谱仿真** | **违反零浮点架构冲突** | 上游依赖 `<arm_neon.h>` float32/NEON 运算，违反 `S5_MOD.BIN` 全模块 **零 VFP/NEON** 安全铁律 |
| **相册 `>2×` 放大高锐度重解码** | **上游尚无成熟方案** | 原厂机内放大仅读取 `1920×1280` MPF 预览图（`Luminol#70`），目前尚无稳定 1:1 重解码插件；本版已修复快卡浏览/清缓存卡顿 |
| **扩展远摄 `ExTele / Crop Zoom (hzoom)` 强解锁** | **协议缺失 · 暂未纳入** | 本地参考库缺完整寄存器协议源码，且传感器裁切实用性有限 |
| **`DEVKIT_NET` 无线调试 / LUMIX Lab Wi-Fi 强改** | **存在死机/变砖危险** | 需改写 `rootfs1/rootfs2` 或 `05_postboot1` 且上游存在已知死机风险（`Luminol#76`），默认包禁止纳入 |

---

## 二、快速部署与逐项真机实测

> **适用机型与现状诚实声明**：仅限初代 **Panasonic Lumix DC-S5（`MC801` / FW `V2.90`）**，严禁刷入 S5M2 / S5M2X / S1。全套固件、触控入口与 LumiDeck 配置编码器已通过 **10 套离线 QEMU / Unicorn / Boot 完整性套件校验**（`all_passed: true`，`hardware_tested: false`——尚未经过实体真机上电实测）。
>
> 📖 **逐项打卡清单**：点击查看完整真机测试指南 → **[docs/REAL_CAMERA_TEST_GUIDE.md](docs/REAL_CAMERA_TEST_GUIDE.md)**（含 T1–T21 逐项操作、预期现象与失败回滚方法）。
>
> 🔗 **松下官方 V2.90 原厂固件一键直达下载**（LumiDeck 软件内也已内置一键跳转按钮）：
> - 下载页面：**[Panasonic 官方 DC-S5 V2.90 固件下载页 (`s5_dl.html`)](https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/ff/dl/s5_dl.html)**（更新日志与说明：[`s5.html`](https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/ff/dl/s5.html)）
> - 下载 `S5___V29.zip`（约 84 MB）并解压出 `S5___V29.bin`（`90,238,464 B`，SHA-256 `b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1`）即可在 LumiDeck 中一键校验或制作救砖盘。

### 路径 A：使用 LumiDeck（「光匣」）v1.0.1 桌面向导（强制严格两步顺序）

- 直接安装 GitHub Release 发布的 **`LumiDeck-1.0.1-mac-arm64.dmg`** / **`mac-x64.dmg`**（macOS）或 **`LumiDeck-1.0.1-win-x64-Setup.exe`**（Windows），也可源码启动：
```bash
cd desktop-app
npm install --no-audit --no-fund
npm run dev          # 或 npm run typecheck && npm test && npm run build
```

1. **第一步 · 刷入内置底座固件（1A → 1B → 1C）**：
   - **1A 选底座写 SD（免官网下载）**：在 LumiDeck 第 1 页直接二选一内置底座——推荐 **`S5___V30_stock_ecdsa.bin`**（不改签章），或选 **`S5___V30.bin`**（永久免绕过）——选定卡槽 1 SD 卡后一键写入并校验，软件完成后**自动弹出 SD 卡**。
   - **1B 相机进 USB 服务模式并绕过验证**：SD 卡插回相机**卡槽 1**；**先在相机菜单关闭 Wi-Fi 与蓝牙**；关机后右肩 `P` 档 + 左肩 `Single` + 按住 **`PLAY + AF-ON`** 开机并连接 USB-C（`04DA:2370`），点击检测与绕过（写入 `0x0200` + `0x8631801A=1` + `0x8631801C=1` + 清除 5 项阻断门 + 解锁更新按钮）后干净断开 USB。
   - **1C 保持开机机内升级**：**⚠️ 切勿开关机或拔电池！** 拔掉 USB 线 → 进相机菜单 **`设置 → 版本显示 → 固件更新`** 完成刷写；重启后在「设置」中确认看到「**控制中心**」入口再点击确认解锁第二步。
2. **第二步 · 放置并配置 `S5_MOD.BIN`（写完自动弹出）**：
   - 切到 LumiDeck 第二步自由选配功能 → 写入 `S5_MOD.BIN`、`S5_CC.CFG` (v5) 等至卡槽 1 SD 卡 → 校验 SHA-256 并自动清 `._*` 后**自动安全弹出 SD 卡** → 插回相机开机即可使用。

### 四级应急救砖与冲突架构图
- 详情见 **[docs/CONFLICT_MATRIX.md](docs/CONFLICT_MATRIX.md)** 与 **[docs/REAL_CAMERA_TEST_GUIDE.md](docs/REAL_CAMERA_TEST_GUIDE.md)**：支持 1 级控制中心一键全撤回、2 级拔卡/2 次崩坏自动 `Safe Mode`、3 级 USB 热更恢复、4 级 `MC801.upd` 冷插电池盲刷（官网 `S5___V29.bin` 下载校验入口在 LumiDeck「四级应急救砖箱」内）。

---

## 三、故障排查指南（Troubleshooting）

| 常见故障现象 | 根本原因排查 | 解决操作步骤 |
| :--- | :--- | :--- |
| **1. 设置里已出现「控制中心」，但点进去没有菜单 / 闪退** | **v1.0.0 已知严重缺陷（已在 v1.0.1 修复）**：`FS_MODE_READ` 误为 `0x0401` 被真机 `0x067DBE96` 以 `0xA403` 拒读导致 `S5_MOD.BIN` 未加载；以及 `mod_heap` 句柄/OpenVG 视口状态差异。另外若卡内无 `S5_MOD.BIN` 或残留 macOS `._*` 也会不加载。 | 1. 升级并重刷 **`v1.0.1`** 底座；<br>2. 用 LumiDeck v1.0.1 第二步重新写入新版 **`S5_MOD.BIN`** 到**卡槽 1** 根目录；<br>3. 开机后轻按任意物理按键唤醒 Loader 10ms 热加载，再进 `设置 → 控制中心`。 |
| **2. USB 绕过后相机菜单「固件更新」仍灰色点不动 / 报无效文件** | ① 绕过后误关机重启导致内存 `0x8631801A` 清零；<br>② 旧版 `recover.py`/软件未清除 `0x88AA0DE4 / 0x88CC0DCC / 0x88CC0DCB / 0x88CA96AC / 0x88CC1DA0` 5 项 USB 阻断门及未置 `0x88A749BE=4`；<br>③ 相机仍开着 Wi-Fi/蓝牙触发安全锁；<br>④ 卡根目录存在多个 `.bin` 或 `._S5___V30*.bin`。 | 1. 相机菜单先关掉 **Wi-Fi 与蓝牙**；<br>2. 重新进 `PLAY + AF-ON` 服务模式并用 LumiDeck v1.0.1 或 `tools/recover.py --apply` 执行绕过；<br>3. **绝不关机或拔电池**，直接拔掉 USB 线 → `设置 → 版本显示 → 固件更新`；<br>4. 确认卡槽 1 只留 1 个目标底座 `.bin`。 |
| **3. 连接 USB 服务模式识别不到相机 (`04DA:2370`)** | 拨盘不在 `P + Single`、使用了仅充电线、或 Windows 未对 `04DA:2370` 安装 WinUSB。 | ① 确认用支持数据传输的 USB-C 线；② 拨盘调至 **单拍 `S` + `P` 档** 按住 `PLAY + AF-ON` 开机再插线；③ **Windows** 用 **Zadig**（`Options → List All Devices`）把 `04DA:2370` 设为 **`WinUSB`**；④ **macOS / Linux** 直接使用 LumiDeck 内置 WebUSB（CLI `s5svc.py` 需 `pyusb + libusb`）。 |
| **4. 自动弹出 SD 卡提示未能弹出 / 触发开机 Safe Mode** | Finder / 资源管理器 / 杀毒软件正在占用 SD 卡卷；或 SD 卡根目录残留损坏的 `S5_CC.CFG`。 | ① 先关闭预览图窗口再手动在 Finder/资源管理器「安全推出」；<br>② 若连续两次加载失败熔断进原厂 `Safe Mode`，拔卡删掉 `S5_CC.CFG` 并重新用 LumiDeck 写卡。 |
| **5. 需要彻底恢复出厂原厂官方固件** | 正常使用直接删卡上 `S5_MOD.BIN` 即可回原厂接口；如需彻底退回官方未改底座或极端救砖。 | 打开 LumiDeck **「四级应急救砖箱」**，按指引从松下官网下载并核验 `S5___V29.bin`（SHA-256 `b2ec4aee...0827e1`）：可通过 USB 绕过在线刷回，或改名 `MC801.upd` 走通道 4 冷插电池盲刷恢复。 |

---

## 四、全量构建与 10 套离线验证结果

```bash
# 1. 重建字库、模式 A 底座、S5_MOD.BIN 与双镜像打包校验
.venv/bin/python tools/gen_zh_font.py
.venv/bin/python tools/build_all.py

# 2. 运行静态守卫 + Safe-Updater 完整性 + Unicorn + 5 套 Docker QEMU + LumiDeck 单测
.venv/bin/python tests/test_static_guards.py
.venv/bin/python tools/test_boot_integrity.py -v
.venv/bin/python tests/test_ttl_unicorn.py
.venv/bin/python tests/test_fn2_unicorn.py
docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine sh -c \
  "python3 tests/test_video_qemu.py && python3 tests/test_control_center_qemu.py && \
   python3 tests/test_menu_bg_qemu.py && python3 tests/test_v2_modules_qemu.py && \
   python3 tests/test_full_coexistence_qemu.py"
.venv/bin/python tools/gen_verification_summary.py
(cd desktop-app && npm run typecheck && npm test && npm run build)
```

| 验证套件 | 覆盖范围 | 实测结果 |
| :--- | :--- | :--- |
| `static_guards` | 原厂指纹、`0x0685942A`、`0x06475BCC`、`0x06664348` 与 9 处 Cave 边界 | **104/104 + 9/9 PASS** |
| `test_boot_integrity` & `verify_boot_integrity` | 篡改拦截 + 双底座 3 Loader + 54 程序保护区 + 23 硬锁区 + 9 魔数 | **7/7 + PASS** |
| `video_qemu` / `control_center_qemu` / `menu_bg_qemu` | 视频解锁回滚、100 SD LUT、机背触控与 EVF 防误触、`MBG3` | **5/5 + 9/9 + 4/4 PASS** |
| `v2_modules_qemu` & `full_coexistence_qemu` | `0x06642F5C`、2 次熔断、第 7 页实验隔离一键关闭、V2 全共存与回滚 | **9/9 + 10/10 PASS** |
| `ttl_flash120_unicorn` & `fn2_preview_unicorn` | `ADAPTIVE v4.5`、`FLASH120`、`MBURST` 与 Fn2 状态机及 ISO 护栏 | **20/20 + 21/21 PASS** |
| **LumiDeck (`desktop-app`)** | `CcDiskCfg v5` 128B、内置双底座、SD 自动弹出、WebUSB `04DA:2370` 5 门 RMW、`MC801.upd` | **8/8 PASS** |

---

## 五、欢迎共建 & 致谢上游社区

- 欢迎人类与 AI Agent 参考 **[AGENTS.md](AGENTS.md)** 共同完善与提交实机兼容性测试报告。
- 诚挚致谢松下开源相机社区全部先驱：[**LumiMod/Luminol**](https://github.com/LumiMod/Luminol)、[**Lumix_Tool / s5-emulator**](https://github.com/LumiMod/Lumix_Tool)、[**CeciliaSong/Luminol-S5D**](https://github.com/CeciliaSong/Luminol-S5D)、[**shejicat/Luminol-FormatFactory**](https://github.com/shejicat/Luminol-FormatFactory)、[**zhy-666-6/luminol-lut-binding**](https://github.com/zhy-666-6/luminol-lut-binding)、[**huaimin233/DC-S5-Flash-Delay-Fix**](https://github.com/huaimin233/DC-S5-Flash-Delay-Fix)、[**rileydeacon/s5-unlocker**](https://github.com/rileydeacon/s5-unlocker)、[**williamwu1234**](https://github.com/williamwu1234/S5-reverse-engineering-core)、[**yis2014**](https://github.com/yis2014/Lumix_Tool)、**Siegfried82**、**qh7574**、**ybh8341**、**a2972693369-cloud** 与 **lhsheung**。
