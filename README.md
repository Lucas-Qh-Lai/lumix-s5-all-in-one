<p align="center">
  <img src="desktop-app/public/logo.svg" width="96" height="96" alt="LumiPrism 光棱 Logo" />
</p>

<h1 align="center">LUMIX S5 All-in-One <code>v1.1.0</code></h1>

<p align="center">
  <b>松下初代 Lumix DC-S5 开源全能插件整合包 &amp; LumiPrism（「光棱」）桌面助手</b>
</p>

<p align="center">
  <b>简体中文</b> | <a href="README.en.md">English</a>
</p>

<p align="center">
  <a href="docs/INSTALL_GUIDE.md">📖 新手安装与升级教程（含手动拷贝）</a> ·
  <a href="docs/REAL_CAMERA_TEST_GUIDE.md">✅ 实机验收清单</a> ·
  <a href="docs/CONFLICT_MATRIX.md">⚖️ 功能兼容说明</a> ·
  <a href="CHANGELOG.md">📝 更新日志</a> ·
  <a href="docs/DEVELOPER_ARCHITECTURE.md">🛠️ 开发者技术文档</a>
</p>

---

> [!IMPORTANT]
> **仅适用于松下初代 Lumix DC-S5（官方固件 V2.90 基线）**。不适用于 S5II / S5IIX / S5D。
> `v1.1.0` 所有增强功能在**首次开机时默认全部关闭**，方便你在真机上逐项开启验证，满意后再一键保存配置（并可通过光棱桌面端导出配置存档）。

## 为什么选择 `v1.1.0`？

- **独立模块化插件，升级无需反复刷机**：底座只刷一次，8 大类功能各自独立存放在存储卡 `S5_MODS/` 文件夹中。日后更新只需替换核心与 `.S5P` 插件，保留原有配置，无需重刷底座。
- **全新 LumiPrism（「光棱」）高清 60fps 中文机内控制中心**：在相机菜单点击 **「设置 → 在线手册」** 即可呼出。采用四阶抗锯齿 24px 现代中文字体与硬件帧缓存，**LCD (960×640) 与 EVF (1024×768) 各自独立满屏适配零裁切**，支持前/后拨盘换页、后转轮选行、触屏点选与连续滑动、按 `DISP` 查看全 87 项详细中文说明、半按快门秒退、**退出自动保存、每次开机免按键自动加载**。
- **LumiPrism 桌面端与相机控制中心 1:1 同步**：桌面端提供「首次安装 / 旧版本升级」分步向导、与相机 1:1 一致的 8 分类逐项开关（菜单名下方附小字说明）、42 项视频规格收藏夹（含 3K 片门全开 48/50/60p）及手动拷贝备用方案。
- **内置一键恢复原厂**：控制中心内一键撤回全部改动，立刻回到原厂状态；随时可通过官方 V2.90 固件无损还原。

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="LUMIX S5 v1.1.0 八大分类机内控制中心总览" width="100%" />
</p>

---

## 核心功能一览（8 大独立插件）

| 分类 | 插件文件 | 实用亮点（默认全关，按需开启） |
|---|---|---|
| **视频音频** | `S5_VID.S5P` | **42 项视频规格收藏夹与隐藏/显示**、**真 3K 片门全开 (`2880×1920 3:2 48/50/60p`，低果冻 + 拍照画幅保护)**、6K 片门（23.98p & 24.00p）/ 5.9K（含 24.00p）/ 4K-A 4:3 / C4K 60p 10-bit、解除 30 分钟限时、真 24.00p 全套、Super35 4K 48p、ALL-I 13 档、10-bit 4:2:2 S&Q、HEVC 高码率与 MP4 Lite、1.25×/1.65× 反挤压、HDMI 监看、24-bit 无损录音、V-Log 零锐化零降噪与关闭 3D 降噪 |
| **对焦 AI** | `S5_AF.S5P` | AF-C 连续跟焦增强（防抽搐阻尼 + 疾速抓拍 + 均衡）与 AF-S 极速精准微步、**11 档自定义 AI 主体识别**（`ALL_SUBJECTS` / `VEHICLE` / `WILDLIFE` / `SMALL_EYE` 36 层深度 QAT 模型，启用后自动屏蔽原机人脸与默认 2 类模型并直接接管硬件对焦框、支持机内热切换免重启、进入原厂菜单自动隐藏框线、默认触屏 0 冲突原厂点选） |
| **摄影连拍** | `S5_PHOTO.S5P` | 手持 9600 万高像素 (0x501)、60 秒长曝与高 ISO、**6 个完全独立可叠加的连拍开关**（拨盘 II 专属 H+、原厂电快提速、AF-C 机械+电快连拍提速、包围连拍提速、**电子快门高速连拍模拟提示音**、6K 照片 260M 短 GOP）、机内 Live ND2–ND16、延时 AE 30 秒、双原生 ISO 锁定、1.00×–3.00× 混合变焦、人像自然美颜 |
| **色彩胶片** | `S5_COLOR.S5P` | **内置精确数学 ARRI LogC3 / AWG3（槽位 14）与 ARRI K1S1 Rec.709 电影监看（槽位 15）**、最多 100 槽存储卡自定义 `.cube` 实时 LUT（预览+直出）、4×4 抗色带断层抖动、强度四档可调、双 LUT 串联、按照片格调自动记忆绑定、相册回放防二次叠加、Fn 快捷键随时调出 LUT 快捷栏、8 款物理胶片模拟、拍立得白边与日期水印 |
| **实况工坊** | `S5_LIVE.S5P` | **真·实况照片**：仅在拍照档位生效，拍摄 6K 24p 3 秒动态照片，兼容小红书 / iOS / 安卓分享；屏幕右上角常驻「实况模式」醒目提示，**完全不影响普通录像时长**，且重启后自动关闭；另含 HLG 转 10-bit HEIC 与 RAW 机型标识兼容 |
| **闪光监看** | `S5_FLASH.S5P` + `S5_MON.S5P` | **全时常驻 120Hz LCD+EVF 高刷取景（无需插灯即可令快门时滞减半）**、TTL 预闪降延迟（自动识别高速同步 HSS 并安全退回原厂防黑边）、M 档与 TTL 高速连拍；硬件波形图与矢量示波器（多位置/透明度）、**真硬件 LCD 独立伪色曝光辅助**、峰值对焦与双斑马纹、电影安全框与录制计时、精密电量百分比与三路温度监控、同步扫描防频闪、对焦景深分布图、**关机自动合幕护灰（支持每次关机常驻）** |
| **系统互联** | `S5_SYS.S5P` | **相册回放提速（最高约 3.77 倍）**、存储卡供电热升级（400/600/800 mA）与卡槽 1 识别提速、**机内安全格式化**（格式化照片时保护你的插件与 LUT 不丢失）、27 国全区域菜单语言解锁、自定义菜单壁纸（已防闪烁）、28 组自定义机身音效与一键静音对焦滴声、有线 USB-C LUMIX Flow 手机监视器、外部 GPS 坐标写入 |
| **插件底座** | 内置于核心 | 查看机身底座版本与类型、**原厂只读机身档案（机械快门次数 / 三星或美光内存颗粒）**、独立启用/停用 8 个插件、查看实时状态与生效次数、保存/重载卡内配置、一键安全恢复原厂 |

---

## 3 分钟快速上手（面向摄影师）

### 方式 A：使用 LumiPrism（「光棱」）桌面助手（推荐）

1. 从本项目的 [Releases 页面](https://github.com/System114514/lumix-s5-all-in-one/releases) 下载对应系统的 **LumiPrism（macOS / Windows）** 安装包并打开（Windows 用户无需配置任何开发工具，界面内自带驱动检测与一键指引）。
2. 插入一张格式化好的存储卡，在光棱中：
   - **第 1 步（探测）**：自动识别机身当前是否仍是原厂、旧版底座还是 `v1.1.0` 新底座；
   - **第 2 步（配置）**：勾选需要的插件（首次部署保持全部开关关闭即可），也可导入自定义 `.cube` LUT、菜单壁纸或自定义音效；
   - **第 3 步（写卡）**：点击一键写入存储卡并等待自动安全弹出。
3. **首次刷入底座**（仅第一次需要）：确认相机电池电量 **≥ 70%**，将存储卡插入 **卡槽 1**，开机进入 `菜单 → 扳手 → 版本显示 → 固件更新` 完成升级。
4. **日常使用**：开机后在相机菜单里点击 **「在线使用手册」** 即可打开中文控制中心，按需逐项开启功能！
5. **后续单独升级某 1～2 个插件**：直接把新版本 `.S5P` 插件文件放进存储卡 `S5_MODS/` 覆盖即可，无需再次刷机。

> 详细图文步骤与逐项真机验收清单，请阅读 [📖 新手安装与实机验收指南](docs/REAL_CAMERA_TEST_GUIDE.md)。

### 方式 B：面向 AI 编程助手 / 开发者（源码构建）

如果你使用 Codex / Antigravity / Claude Code 等 AI 代理协助二次开发或源码编译：

```bash
# 1. 克隆仓库并准备 Python 虚拟环境
git clone https://github.com/System114514/lumix-s5-all-in-one.git
cd lumix-s5-all-in-one
python3 -m venv .venv
.venv/bin/pip install capstone unicorn pillow pycryptodome pyusb

# 2. 放入自备的松下官方 S5 V2.90 原厂固件（仓库不包含任何官方固件文件）
#    路径：work/S5___V29.bin

# 3. 一键编译双底座、核心 S5_MOD.BIN 及 8 个独立 .S5P 插件
.venv/bin/python tools/build_all.py

# 4. 运行离线安全与 QEMU 全链路校验
.venv/bin/python tests/test_static_guards.py
.venv/bin/python tools/test_boot_integrity.py -v
docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine python3 tests/test_v110_full_qemu.py

# 5. 构建 LumiPrism 桌面端
cd desktop-app && npm install && npm run typecheck && npm test && npm run build
```

底层架构、内存分布、7 项缺陷的根因分析与插件开发规范全部独立整理在 [🛠️ 开发者技术文档](docs/DEVELOPER_ARCHITECTURE.md) 与 [AGENTS.md](AGENTS.md) 中。

---

## 安全提醒与免责声明

- 本项目为免费社区开源项目，与松下（Panasonic）官方无任何关联，按「现状」提供，使用前请充分理解操作步骤并自愿承担风险。
- 刷入底座前请务必使用电量 **≥ 50%** 的健康原厂电池，升级过程中切勿断电或拔卡。
- 随时可在控制中心一键恢复原厂，或刷回松下官方 V2.90 固件无损还原。详细图文安装与手动拷贝指引见 [📖 新手安装与升级教程](docs/INSTALL_GUIDE.md)。

---

## 社区致谢与上游参考

本项目的诞生离不开松下 Lumix 开源逆向与插件社区众多作者的无私分享与持续深耕。在此向以下所有上游开源项目与贡献者致以最诚挚的感谢：

### 核心固件、插件与工具底座生态
- **[LumiMod/Luminol](https://github.com/LumiMod/Luminol)** — 核心插件体系，以及视频、LUT、SD 卡、相册回放加速（PR #103）、高速连拍（PR #111）、无损数码变焦（PR #85）、关机合幕、多语言、硬件波形与物理胶片等主线插件生态；特别鸣谢主线与 PR 贡献者 `LIU-Y-K`、`Ma8967`、`yuntingshanxia`、`cnpg666`、`zwx3143384922`、`liull2023`、`choedak94`、`xibaibaibai` 等
- **[LumiMod/LumixTool](https://github.com/LumiMod/LumixTool)** — 原 `Lumix_Tool` / `s5-emulator` 仿真环境、USB 工具与 LUT 同步交互参考
- **[rileydeacon/s5-unlocker](https://github.com/rileydeacon/s5-unlocker)** — 3K 片门 48/50/60p、Super35 48p、1.65×/1.25× 反挤压、全套真 24p、全局 3D 降噪关闭、同步扫描、Gyroflow 陀螺仪轨迹、伪色监看与开放插件研究
- **[GialliDev/s5-unlocker](https://github.com/GialliDev/s5-unlocker)** — MOV 24-bit 48 kHz 无损音频支持
- **[CeciliaSong/Luminol-S5D](https://github.com/CeciliaSong/Luminol-S5D)** — 精密电池曲线与三路温度、机内安全格式化、Live ND 优化与控制中心参考
- **[shejicat/Luminol](https://github.com/shejicat/Luminol)** & **[shejicat/Luminol-FormatFactory](https://github.com/shejicat/Luminol-FormatFactory)** — 机内格式工厂、MP4 Lite 轻量化码率与多插件分类参考
- **[lifewxy/Luminol](https://github.com/lifewxy/Luminol)** — 视频连续对焦抗抽搐与对焦阻尼微调研究
- **[huaimin233/DC-S5-Flash-Delay-Fix](https://github.com/huaimin233/DC-S5-Flash-Delay-Fix)** & **[huaimin233/S5-Custom-Menu-Background](https://github.com/huaimin233/S5-Custom-Menu-Background)** — TTL 预闪降延迟、闪光高速连拍、120Hz 闪光取景及自定义菜单壁纸
- **[zhy-666-6/luminol-lut-binding](https://github.com/zhy-666-6/luminol-lut-binding)** — 100 槽存储卡实时 LUT 绑定与照片格调映射参考

### 底层逆向、仿真研究、伴生工具与互联生态
- **[mide233/lumix_s5_research](https://github.com/mide233/lumix_s5_research)** — DC-S5 工程手册、社区勘误审计、外设仿真与硬件安全红线实证（含长期 USB-C 供电风险警示）
- **[williamwu1234/S5-reverse-engineering-core](https://github.com/williamwu1234/S5-reverse-engineering-core)** & **[S5-reverse-engineering](https://github.com/williamwu1234/S5-reverse-engineering)**
- **[yis2014/Lumix_S5](https://github.com/yis2014/Lumix_S5)** / `Lumix_Tool`、**[qh7574/lumix-gen1-fw-key-guide](https://github.com/qh7574/lumix-gen1-fw-key-guide)**、**[ShaoCI-Hz/lumix-fullframe-reverse](https://github.com/ShaoCI-Hz/lumix-fullframe-reverse)**、**[Siegfried82/s5-qemu-research](https://github.com/Siegfried82/s5-qemu-research)**、**[iampaulc/lumix-s5-firmware-tools](https://github.com/iampaulc/lumix-s5-firmware-tools)**
- **[RokiCinema/ROKI-TEMP](https://github.com/RokiCinema/ROKI-TEMP)**（三路温度监看）、**[lhsheung/LUMIX-LUT-Manager](https://github.com/lhsheung/LUMIX-LUT-Manager)**、**[ybh8341/SongxiaImage-lut](https://github.com/ybh8341/SongxiaImage-lut)**、**[xibaibaibai/S5-LUT-Tag-Converter](https://github.com/xibaibaibai/S5-LUT-Tag-Converter)**、`John Druzbik`（BMCC6K 匹配 LUT 与零降噪研究）
- 外接互联与监看参考：**[sapoepsilon/lumix-remote](https://github.com/sapoepsilon/lumix-remote)**、**[BorisPatloch/lumix-monitor](https://github.com/BorisPatloch/lumix-monitor)**、**[bobelmassri-cpu/Lumix-Monitor](https://github.com/bobelmassri-cpu/Lumix-Monitor)**、**[SYZ-0319/Lumix-S5-Tether](https://github.com/SYZ-0319/Lumix-S5-Tether)**、**[velkilllmer/lumix-USB-tether-monitor-android](https://github.com/velkilllmer/lumix-USB-tether-monitor-android)**、**[a2972693369-cloud/lumix-sync-modded](https://github.com/a2972693369-cloud/lumix-sync-modded)**、**[USER-HFC/moment-s5](https://github.com/USER-HFC/moment-s5)**、**[tobiasbrummer/lux-lat-long-log](https://github.com/tobiasbrummer/lux-lat-long-log)**

---

## 开源许可与免责声明

本项目仅包含开源代码、工具与文档，**不包含任何松下官方原厂固件镜像**。请遵守所在地区法规，并自行承担在个人设备上安装与测试第三方插件的风险。
