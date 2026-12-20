> **简体中文** | [English](./README.en.md)

# LUMIX S5 All-in-One `v1.2.0-beta`

面向松下 Lumix DC-S5 / DC-S5D（原厂固件 `V2.90`）的开源模块化增强固件与 Luminol `S5P3` 兼容生态。

采用「统一底座 `S5___V30.bin` + 核心 `S5_MOD.BIN` + 8 个核心 `.S5P` 插件 + 可选 `MODS/` 扩展插件」架构。
全部功能开机默认关闭、纯内存运行，支持随时一键恢复原厂，拔卡即回纯净官方状态。

> ⚠️ **Beta 测试版提示（未经充分实测 · 请谨慎使用）**  
> 当前 `v1.2.0-beta` 为公开测试版，**尚未经过充分的实机长期测试**。实测反馈已知存在**较多 Bug**，部分场景或组合设置下**可能出现死机、卡顿或自动重启**（可通过拔电池重装或刷回官方 V2.90 还原卡恢复）。离线门禁已通过（56/56 Boot 完整性、179/179 静态红线守卫、37/37 ARMv7-A QEMU 回归、宿主机 Dual-33³ 单测、8/8 LumiPrism 单测），但**仍请务必谨慎刷入**，重要或商业拍摄切勿依赖，操作前请提前备好官方 `S5___V29.bin` 还原卡并确保电量 ≥ 50%。  
> 本项目基于宽松开源协议发布，**非常欢迎有能力的开发者与社区大佬继续二次开发、排查修复问题或提交 PR**，共同完善松下 S5 开源生态。

> 🚫 **严禁混刷**：若机身此前刷过 Luminol 或其他第三方固件，切勿直接覆盖刷入。
> 请先刷回官方 `S5___V29.bin`（SHA-256：`b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1`），并清理旧 SD 卡上的 `S5_MOD.BIN`、`S5_CC.CFG` 与 `MODS/`。

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="LumiPrism 光棱 v1.2.0 机内控制中心界面" width="920" />
</p>

---

## `v1.2.0` 核心亮点

- **启动与菜单流畅度重构**：引入查表 CRC32、增量单插件应用、`MENU_BG.BIN`/WAV 扫描缓存、OpenVG 上下文校验与单条带 `vgFinish()` 兜底，搭配 32 px 脏条带差量渲染（静止帧零上传），显著降低 GPU 上传量并根治偶发菜单卡住与半屏渲染。
- **竖排快捷选择与清爽交互**：所有 4 项以上选项支持按 `SET` 弹出原生风格纵向滚动列表直选；精简界面文案与冗余参数说明，操作更直观。
- **AI 对焦实机接管与防抖追踪重构**：开启自定义 AI 模式（1–10）时彻底关闭原厂硬件人脸检测与 Pipe 2，真正重启 CEVA-XM4 DSP 加载新权重，并通过 Focus-Window 后置钩子让识别框实际驱动相机对焦；内置双阈值置信度过滤、多主体高置信度优先、防跳变粘性锁定与 1 秒遮挡记忆。
- **完整中英文双语体验**：机内界面自动跟随相机语言切换简中/英文（可手动覆盖），涵盖全部 8 页菜单与 108 项 `DISP` 帮助说明。
- **流式 SD `.cube` 与高精度双 33³ LUT**：支持 `9³ / 17³ / 33³ / 65³` 自定义 `.cube` 流式加载，双 LUT 串联改用 12-bit Q4 双 33³ 算法，Log→Rec.709 均值误差较双 17³ 降低 67.7%。
- **AI 对焦模型与主体路由升级**：5 个 `v1.2` 专精模型（全主体、人眼人脸、动物飞鸟、交通车辆、远距小目标）独立发布于 [`lumix-s5-ai-af-models`](https://github.com/Lucas-Qh-Lai/lumix-s5-ai-af-models)，并已内置在 LumiPrism 桌面端默认自动同步。
- **Luminol `S5P3` 双向兼容**：内置 13 个可选单文件插件（默认关闭，含拍摄前自检 `PREFLIGHT.S5P`、AI 对焦微调 `AFTUNE.S5P` 及若干明确标注 `[实验]` 的探索性插件）。
- **胶片模拟 3 步上手**：进「色彩胶片」第 1 行切「胶片模拟」→ 选胶卷配方 → 调混合强度即可直出 JPEG，RAW 原片不受影响。
- **多项实机问题修复**：根治手持 9600 万参数丢失、Bank 0/1 缓存同步遗漏、旧版红线写与 OSD 字库误写，并修正桌面端官方 V2.90 哈希校验与 Windows 盘符根目录报错。

---

## 快速开始

| 场景 | 操作步骤 |
|---|---|
| **首次安装** | 1. 用 LumiPrism 桌面端将固件、插件与 AI 模型写入 SD 卡，插回相机**卡槽 1**<br>2. 关闭 Wi-Fi/蓝牙 → 切单拍 `S` + `P` 档 → 按住 `回放 ▶ + AF-ON` 开机进服务模式 → 连 USB-C 完成一次解锁<br>3. 保持开机拔掉 USB 线，在相机「设置 → 版本显示 → 版本更新」刷入（约 3 分钟） |
| **日常升级** | 直接用桌面端覆盖更新 `S5_MOD.BIN` 与 `S5_MODS/`，默认保留既有 `S5_CC.CFG` 与 `LUT/`，无需再连电脑 |
| **极简 LUT 直出** | 在机内第 8 页或桌面端一键套用「极简直出 LUT」预设，仅启用色彩插件 |

---

## 可选 `S5P3` 扩展插件（`A:\MODS\LIST.TXT`，默认关闭）

| 插件 | 类型 | 说明 |
|---|---|---|
| `PREFLIGHT.S5P` | 常规 | 100% 只读拍摄前自检诊断面板 |
| `AFTUNE.S5P` | 常规 | 实时微调 AI 置信度、平滑度与防抽搐释放票数，卸载自动还原 |
| `LIDAREYE.S5P` / `MFASST.S5P` | 常规 | DJI LiDAR 跟焦解锁 / 手动镜头半按放大辅助 |
| `CLEANSD.S5P` / `MENUKEY.S5P` / `PBBATCH.S5P` / `HELLO.S5P` | 常规 | 白名单清卡 / 自定义菜单热键 / 回放区间删图 / 示例插件 |
| `ARIA.S5P` / `HDRGM.S5P` / `ABFOCUS.S5P` / `RECMAG.S5P` / `LUMIXLAB.S5P` | **实验性** | 近似 LogC3（非官方 ARRI 认证）、ISO HDR 增益图、AB 拉焦、录像放大探针、LUMIX Lab 安全探针 |

编译自定义 `S5P3` 插件：

```bash
.venv/bin/python tools/build_s5p3.py examples/hello_s5p3.c -o dist/MODS/MYMOD.S5P
```

---

## 配套仓库与开源协议

三个仓库均采用宽松商业友好且完全免责的开源协议：

| 项目 | 仓库 | 协议 |
|---|---|---|
| 固件与整合包 | [`Lucas-Qh-Lai/lumix-s5-all-in-one`](https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one) | MIT License |
| LumiPrism 桌面端 | [`Lucas-Qh-Lai/lumiprism`](https://github.com/Lucas-Qh-Lai/lumiprism) | MIT License |
| AI 对焦识别模型 | [`Lucas-Qh-Lai/lumix-s5-ai-af-models`](https://github.com/Lucas-Qh-Lai/lumix-s5-ai-af-models) | Apache License 2.0 |

---

## 文档导航

- [更新日志](CHANGELOG.md) · [安装与升级指南](docs/INSTALL_GUIDE.md) · [功能互斥与兼容说明](docs/CONFLICT_MATRIX.md) · [真机验收清单](docs/REAL_CAMERA_TEST_GUIDE.md) · [开发者架构手册](docs/DEVELOPER_ARCHITECTURE.md)

## 免责声明与致谢

本项目与松下官方无任何关联，刷机前请确保电池电量 ≥ 50% 且全程不断电、不拔卡。
使用本项目即表示您理解并自行承担一切硬件、数据与保修风险。

致谢 `LumiMod/Luminol`、`LumiMod/LumixTool`、`rileydeacon/s5-unlocker`、`GialliDev`、`CeciliaSong/Luminol-S5D`、`shejicat`、`lifewxy`、`huaimin233`、`mide233`、`williamwu1234` 等社区开源贡献者。
