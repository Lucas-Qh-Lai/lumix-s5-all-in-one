> **简体中文** | [English](./README.en.md)

# LUMIX S5 All-in-One (`v1.1.0`)

**面向松下 Lumix DC-S5 / DC-S5D（原厂固件 `V2.90`）的开源模块化增强固件。**

采用「**统一底座 `S5___V30.bin` + 核心 `S5_MOD.BIN` + 8 个独立 `.S5P` 插件**」架构：所有增强功能均以纯内存热插拔方式运行，支持随时一键恢复原厂，拔卡即回纯净官方状态。

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="LumiPrism 光棱 机内控制中心界面" width="920" />
</p>

---

## 核心特性

- **视频规格与音频**
  - 解锁 **6K OG 3:2**（`5952×3968`）、**5.9K Full**（`5888×3312`）、**3K OG 3:2 48/50/60p**（`2880×1920` 全传感 2×2 合并，果冻 12.4–14.8ms）、**4K-A APS-C 4:3**、**C4K 60p 10bit**、**电影真 24.00p**、**ALL-I 400M/200M**、**10bit 4:2:2 慢快动作**。
  - 新增原生 **1080p Full 119.88p / 100.00p PAL**（10bit HEVC 150Mbps，支持 48kHz LPCM 正常录音）。
  - 独立「解除视频录制限时」开关；44 档 MOV 规格全标明英文传感器画幅（`OG 3:2` / `Full` / `APS-C` / `APS-C 4:3`），支持机内收藏筛选原生菜单。
  - MOV 24bit 48kHz LPCM 录音、HDMI 录不断流 / 锁 1080p、变形反挤压（`1.25x` / `1.65x`）、V-Log 零锐化零降噪与全局 3D 降噪开关。
- **对焦与开源 AI 主体识别**
  - AF-C 连续跟焦视频防抽搐、AF-S 单次对焦提速与微步精准优化。
  - 内置 11 档自由分类 AI 主体识别（综合全主体 / 人眼人脸 / 猫狗 / 鸟类 / 汽车 / 摩托 / 飞机 / 火车 / 远距小目标），热切换 SD 卡 `S5_AF/*.BIN` v4 36 层深度学习模型并直接接管对焦区域；支持多目标点选与任意点触追踪。
- **摄影连拍与计算摄影**
  - 手持 9600 万高像素与 60 秒长曝、驱动拨盘 II 专属 H+ 高速电快、电子快门与 AF-C 连拍提速、包围曝光连拍提速、电子快门提示音、6K 照片 260M 短 GOP 强化、机内 14-bit Live ND（`ND2–ND16`）、30 秒延时 AE、双原生 ISO 锁定与 `1.00×–3.00×` 无级混合变焦。
- **色彩胶片与实况工坊**
  - 实时 3D LUT（内置 15 枚含 **ARRI LogC3 / K1S1** + 最多 100 枚 SD 卡 `.cube`）、4×4 防断层抖动、双 LUT 串联、照片格调绑定、回放防双叠偏色、Fn 快捷栏、81 波长物理胶片模拟、拍立得相纸边框与 **人像面部美颜**。
  - 拍照模式真·实况照片（兼容 iOS + 小红书/安卓 MotionPhoto v2，重启自动关闭不干扰正常录像）、HLG `.HSP` 转 10bit HDR `.HEIC`、RW2 兼容标识。
- **闪光、专业监看与系统优化**
  - TTL 预闪降延迟（自动 HSS 保护）、120Hz 高刷取景、M/TTL 闪光高速连拍、硬件波形图/矢量示波器、录制红框与安全构图框、同步扫描抗频闪、500Hz Gyroflow 陀螺仪轨迹、LCD 伪色、景深热力图、精准电量与三温、关机自动闭合机械快门帘。
  - 相册回放 **3.77× 提速**、SD 卡槽 `400–800mA` 供电、卡槽 1 快速探测、机内安全格式化保护、27 国语言、自定义壁纸/提示音、USB-C 有线手机监视器（LUMIX Flow）与 GPS 写入。
- **LumiPrism（「光棱」）机内控制中心**
  - 双分辨率自适应（后背屏 `960×640` / 取景器 `1024×768`）、高清抗锯齿 24px 中文字体、RGB565 硬件缓存流畅渲染、后背屏点击与连续滑动、贴眼防误触、每项均带 `DISP` 键中文说明、退出自动保存配置且开机自动加载。

---

## 快速开始

| 场景 | 操作方式 |
|---|---|
| **首次安装**（原厂 V2.90 机身） | 1. 将统一底座 `S5___V30.bin` + 核心 `S5_MOD.BIN` + `S5_MODS/` + `S5_AF/` 写入 SD 卡并插回**卡槽 1**<br>2. 关闭相机 Wi-Fi/蓝牙 → 关机切 **单拍 `S` + `P` 档** → 按住 **`回放 ▶ + AF-ON`** 开机进**服务模式**，用 **LumiPrism** 完成一次 USB-C 解锁<br>3. **保持开机勿关机**，拔掉 USB 线，进相机菜单 **「设置 → 版本显示 → 版本更新」** 确认刷入（约 3 分钟重启生效） |
| **日常更新**（已装过底座） | **无需连电脑、无需进服务模式**！直接覆盖 SD 卡上的 `S5_MOD.BIN`、`S5_MODS/` 与 `S5_AF/` 即可（默认保留 `S5_CC.CFG` 与 `LUT/`）；如需升级新版底座，拷贝 `S5___V30.bin` 后开机进 **「设置 → 版本显示 → 版本更新」** 直接升级 |

详细图文与手动拷贝步骤请见 **[安装与升级指南](docs/INSTALL_GUIDE.md)**。

---

## 配套开源项目

| 项目 | 说明 |
|---|---|
| **LumiPrism（「光棱」）桌面端** | [`Lucas-Qh-Lai/lumiprism`](https://github.com/Lucas-Qh-Lai/lumiprism) — macOS (Apple Silicon) / Windows 图形化工具：首次安装引导、一键写卡升级、与机内 1:1 同步配置编辑、素材同步与官方固件无损还原 |
| **Lumix S5 Open AI AF Models** | [`Lucas-Qh-Lai/lumix-s5-ai-af-models`](https://github.com/Lucas-Qh-Lai/lumix-s5-ai-af-models) — 专为 CEVA-XM4 DSP 训练的开源 v4 36 层主体识别模型（`ALL_SUBJECTS.BIN` / `VEHICLE.BIN` / `WILDLIFE.BIN` / `SMALL_EYE.BIN`）与完整训练/逆向代码 |

---

## 文档导航

| 文档（简体中文） | English | 内容 |
|---|---|---|
| [更新日志](CHANGELOG.md) | [Changelog](CHANGELOG.en.md) | `v1.1.0` 完整变更记录与社区致谢 |
| [安装与升级指南](docs/INSTALL_GUIDE.md) | [Install & Upgrade Guide](docs/INSTALL_GUIDE.en.md) | 首次 USB-C 解锁安装、日常升级、手动拷贝兜底、按键速查与免责声明 |
| [功能互斥与兼容说明](docs/CONFLICT_MATRIX.md) | [Conflict & Compatibility Matrix](docs/CONFLICT_MATRIX.en.md) | 各功能组合的互斥关系与自动安全保护机制 |
| [真机验收与测试清单](docs/REAL_CAMERA_TEST_GUIDE.md) | [Real-Camera Test Guide](docs/REAL_CAMERA_TEST_GUIDE.en.md) | 逐项实机功能测试与回退验收流程 |
| [开发者技术架构手册](docs/DEVELOPER_ARCHITECTURE.md) | [Developer Architecture Guide](docs/DEVELOPER_ARCHITECTURE.en.md) | ARMv7-A ABI v4 内存布局、安全红线、缓存一致性与二次开发指南 |
| [V2 历史发布说明](docs/RELEASE_NOTES_V2.md) | [V2 Archive Release Notes](docs/RELEASE_NOTES_V2.en.md) | 早期 V2 架构变更归档 |

---

## 免责声明与开源致谢

本项目为社区开源项目，与松下（Panasonic）官方无任何关联，适用于 **Lumix DC-S5 与 DC-S5D（V2.90）**。本项目已通过实机安装与启动测试：按正确步骤操作不会导致相机变砖（刷机前请确保电池电量 ≥ 50% 且全程不断电不拔卡），但不保证所有功能在所有镜头、存储卡及拍摄环境下均正常可用，请在充分测试后再用于重要拍摄。使用本项目即代表你理解并自行承担相应风险。

感谢开源社区先驱与参考项目：`LumiMod/Luminol`、`rileydeacon/s5-unlocker`、`mide233/lumix_s5_research` 与 `GialliDev`。采用 **MIT License** 开源。
