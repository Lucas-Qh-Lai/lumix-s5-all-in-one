> **简体中文** | [English](./CHANGELOG.en.md)

# 更新日志

本文件记录 **LUMIX S5 All-in-One**（适用于松下 Lumix DC-S5 / DC-S5D · V2.90）各版本主要更新。

---

## [1.1.1-beta] — 2026-12-13（实验性测试版 / Pre-Release）

> ⚠️ **测试版免责声明**：本版本为针对 `v1.1.0` 实机反馈的实验性修复测试版，**尚未经过完整实机回归验证**。部分修复可能无效，甚至可能引入其他功能的异常或不稳定，请勿用于重要商业/关键拍摄任务；如遇异常可随时回退至稳定版 `v1.1.0`（直接覆盖 SD 卡 `S5_MOD.BIN` 与 `S5_MODS/*.S5P` 即可）。

### 本次实验性修复与新增内容
- **内置 15 款社区实测 & 胶片风格 LUT（开机即用，无需拷贝 `.cube`）**：
  - 集成真实开源 `.cube` 社区风格（富士 CC / 富士 NC / 电影暖调 / 徕卡单色 / 青橙电影）与经典胶片/ARRI 曲线（富士 Velvia / 富士 Eterna / 柯达 Portra 400 / 柯达 Gold 200 / 柯达 2383 / 理光正片 / 森系胶片 / 日系清透 / ARRI LogC3 / ARRI K1S1）；
  - 补全 `S5_COLOR.S5P` 硬件 9×9×9 `0xBEEF, 1` 八分体实时取景 ISP 推送与 17×17×17 Direct-YCbCr JPEG 烘焙双通路同步。
- **修复 LUT 快捷键不启用（支持全照片格调一键呼出 + 滚动即时预览）**：
  - 除保留原厂 Fn「选择 LUT」接管外，新增纯取景画面物理键直呼（默认 `Fn2 前键 + 选 LUT`，可选 `Fn1 删除键 + 选 LUT` 或 `仅原厂 Fn`），不再受原厂 V-Log 照片格调限制；
  - 在快捷栏左右/拨盘/滑动切换时实时刷新取景画面 LUT（<0.1ms 9³ 预览），按 SET 确认保存、按返回自动还原。
- **修复偶发无操作色彩突然跳变且重启仍异常（需拔电池）**：
  - 修复 `cc_lv_style_gate` 在 `lut_slot == 0`（关闭 LUT）时仅因 `lut_all_styles == 1` 就误返回 `1` 导致硬件 AVIO 3D-LUT 误开启的根因，并同步阻断 `hook.c` 在 LUT 关闭时的旁路烘焙；
  - 完整移植硬件验证的 `s5_lv_lut` 三钩子状态机（`0x066AE702` / `0x066AE7C4` / `0x066AE7DC`）与回放防双叠恢复逻辑，关闭 LUT 时规范执行 `force_dirty + lv_lut_apply(0,0,0)`；
  - 修复 `S5_MON.S5P` 伪色 LUT 头（`{0xBEEF, 9}` → 正确 `{0xBEEF, 1}` 八分体打包）。
- **尝试修复偶发进入原厂菜单卡死（半按对焦拍摄正常、需拔电池）**：
  - 退出 LumiPrism 控制中心时立即 `vgDestroyImage()` 释放 1.5 MiB OpenVG 缓存，避免与原厂菜单争抢 GPU 表面句柄；
  - 将 SD 卡自动保存彻底移出 `eglSwapBuffers` GPU 渲染线程，改为安全非重入上下文写入；
  - 限制插件 `tick` 频率并在原厂菜单/回放界面禁止运行 3K OG 实时代码自愈（`ICIALLUIS`）；
  - 相机切入原厂菜单或回放时自动关闭悬浮 LUT 快捷栏并透传按键，视频菜单排序钩子 `tmp[92]` 移出 UI 栈改为静态区。
- **修复开源 AI 识别出主体后未真正接管机内对焦**：
  - 反汇编定位到 `0x06702382` 实为 CEVA-XM4 CDNN 结果送入松下对焦追踪器（`0x090C74C4`）的唯一入口，此前钩子误跳过该函数导致所有 AI 识别框被丢弃；现改为先执行 `0x06702382` 将 AI 框送入对焦追踪器，再单独清空独立硬件人脸缓冲区（`0x090C714C`）；
  - 同步挂接 `0x066FAF5E` 对焦区域接管门控的全部两处调用点（`0x06702C6A` 与 `0x06702E00`），并修复 `0x06703208` 使全部 10 个自定义 AI 档位（含仅人眼）均可完整进入 4 组对焦追踪器。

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
