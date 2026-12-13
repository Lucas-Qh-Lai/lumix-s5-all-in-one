> **简体中文** | [English](./CHANGELOG.en.md)

# 更新日志

本文件记录 **LUMIX S5 All-in-One**（适用于松下 Lumix DC-S5 / DC-S5D · V2.90）各版本主要更新。

---

## [1.1.0] — 2026-12-13

### 架构与安装升级
- **多文件模块化插件架构（ABI v4）**：拆分为统一底座 `S5___V30.bin` + 核心 `S5_MOD.BIN` + 8 个独立 `.S5P` 插件（`S5_MODS/S5_{VID,AF,PHOTO,COLOR,LIVE,FLASH,MON,SYS}.S5P`），单功能修复可增量替换单个 `.S5P`，无需重刷底座。
- **统一底座 `S5___V30.bin`**：首次安装通过 USB-C 连接电脑完成一次解锁并刷入底座后，后续日常更新及新版底座升级均可直接在机内完成，无需再连电脑。
- **推荐默认配置与自动保存**：退出控制中心自动保存至 SD 卡 `S5_CC.CFG`（128 B），开机自动加载；默认解锁并收藏 1080p 120p 含音频与常用 6K/5.9K/3K OG 规格。
- **配套独立仓库拆分布局**：
  - 桌面端客户端独立为 [`Lucas-Qh-Lai/lumiprism`](https://github.com/Lucas-Qh-Lai/lumiprism)（macOS Apple Silicon `arm64` + Windows `x64`）
  - 开源 AI 对焦主体识别模型独立为 [`Lucas-Qh-Lai/lumix-s5-ai-af-models`](https://github.com/Lucas-Qh-Lai/lumix-s5-ai-af-models)

### 核心新功能与实机优化
- **视频规格与音频（`S5_VID.S5P`）**：
  - 解锁 6K OG 3:2、5.9K Full、3K OG 3:2 48/50/60p、4K-A APS-C 4:3、C4K 60p 10-bit、电影真 24.00p、ALL-I 400M/200M 与 10-bit S&Q；
  - 新增原生 **1080p Full 119.88p / 100.00p PAL 10-bit HEVC 含 48kHz LPCM 录音**；
  - **解除视频录制限时**拆分为独立开关，44 档 MOV 规格全标明英文传感器画幅（`OG 3:2` / `Full` / `APS-C` / `APS-C 4:3`）并支持机内收藏夹筛选。
- **对焦提升与开源 AI 主体识别（`S5_AF.S5P`）**：
  - AF-C 视频防抽搐阻尼 + AF-S 单次合焦提速与微步优化；
  - 集成 v4 36 层 CEVA-XM4 DSP 模型（`ALL_SUBJECTS` / `VEHICLE` / `WILDLIFE` / `SMALL_EYE`），支持 11 档主体自由分类、直接接管对焦区域、多目标触屏切换与任意点触追踪；进入菜单与回放自动隐藏识别框。
- **摄影连拍与计算摄影（`S5_PHOTO.S5P`）**：
  - 驱动拨盘 II 专属 `H+` 高速电子快门、独立拆分的电子快门提速 / AF-C 连拍提速 / 包围连拍提速与电子快门提示音，修复连拍后屏幕彩色条纹花屏；
  - 支持手持 96MP 与长曝、6K 照片 260M 强化、14-bit Live ND（ND2–ND16）、30s 延时 AE、双原生 ISO 锁定与混合变焦。
- **色彩胶片与实况工坊（`S5_COLOR.S5P` / `S5_LIVE.S5P`）**：
  - 内置 15 枚 LUT（含 ARRI LogC3 / K1S1）+ 最多 100 枚 SD 卡 `.cube`，4×4 抖动、双 LUT 串联、照片格调绑定、回放防双叠、81 波长胶片、拍立得边框与移至色彩胶片页的**人像面部美颜**；
  - 仅拍照模式真·实况照片（与普通录像彻底隔离，重启自动重置）、HLG `.HSP` 转 10-bit `.HEIC`。
- **闪光、监看与系统优化（`S5_FLASH` / `S5_MON` / `S5_SYS`）**：
  - TTL 降延迟与 HSS 自动保护、120Hz 高刷取景、M/TTL 闪光连拍、波形图/矢量示波器、伪色、500Hz Gyroflow、常驻关机合幕；
  - 相册回放 **3.77× 提速**（PR #103）、SD 卡供电增强、安全格式化、27 国语言、自定义壁纸/音效与 LUMIX Flow 有线监看。
- **LumiPrism（「光棱」）控制中心重制**：
  - 24px 抗锯齿高清字体 + RGB565 硬件帧缓存、后背屏 `960×640` 与 EVF `1024×768` 独立完美适配、拨盘换页 / 后转轮选行 / 连续滑动触控、每项 `DISP` 三行中文说明、半按快门秒退。

### 实机测试说明
- 已通过实机安装与启动测试：按正确步骤操作不会导致相机变砖；由于模块众多且受镜头、卡速与场景影响，不保证所有功能均 100% 正常可用。

### 上游开源致谢
感谢 `LumiMod/Luminol`（`LIU-Y-K`、`Ma8967`、`yuntingshanxia`、`cnpg666`、`zwx3143384922`、`liull2023`、`choedak94`、`xibaibaibai` 等）、`LumiMod/LumixTool`、`rileydeacon/s5-unlocker`、`GialliDev/s5-unlocker`、`CeciliaSong/Luminol-S5D`、`shejicat/Luminol`、`lifewxy/Luminol`、`huaimin233`、`zhy-666-6`、`mide233/lumix_s5_research`、`williamwu1234`、`yis2014`、`qh7574`、`ShaoCI-Hz`、`Siegfried82`、`iampaulc` 及所有开源社区贡献者。

---

## [1.0.x] — 历史版本
- `v1.0.1` / `v1.0.0`：初代单体整合版（`S5_MOD.BIN`）与第一代桌面客户端发布。
