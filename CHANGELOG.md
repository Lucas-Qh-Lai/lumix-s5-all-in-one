# 更新日志 / Changelog

All notable changes to **LUMIX S5 All-in-One** and **LumiPrism（「光棱」）** are documented here.

---

## [1.1.0] — 2026-12-13（待真机验收后正式发布）

### 架构与底座重大升级
- **真正的多文件模块化插件架构（ABI v4）**：拆分为「轻量化常驻底座 + 核心调度控制中心 `S5_MOD.BIN` + 8 个独立 `.S5P` 插件（`A:\S5_MODS\S5_{VID,AF,PHOTO,COLOR,LIVE,FLASH,MON,SYS}.S5P`）」，每个插件独占无重叠运行槽并经 CRC32 校验加载，日后单点修复只需替换 1～2 个小插件文件，无需重刷底座。
- **全链路底座版本探测**：常驻底座与运行内存写入统一身份印记，机内控制中心与 LumiPrism 桌面端可自动识别「原厂未改 / `v1.0.x` 旧底座 / `v1.1.0` 标准版或免绕过版」。
- **初期全功能默认全关（Default ALL-OFF）**：首次冷启动全部功能开关默认为关闭（活跃钩子数为 0），方便在实机逐项开启测试，并支持 128 字节 `S5_CC.CFG` v6 配置文件与 JSON 双向导入导出。
- **高风险无线实验隔离**：原有 CPU3 Linux / SSH / LUMIX Lab 无线原型完整剥离至 `extras/net-devkit/`，严禁进入默认安全构建。

### 精简与移除（零冗余、零坏功能）
- 移除 **Fn2 闪光灯环境光实时预览**（无实用价值）。
- 移除 **CinemaScope 2.35:1 变形视频档位**（画幅与画面比例异常）。
- 移除 **LiDAR 激光雷达对焦**（无硬件外设）。

### 修复 7 项实机核心 Bug
1. **修复视频增强开启后格式变灰/丢失**：改用无损扩展格式表并打通 NTSC 帧率准入，永久封禁会死机的 5.4K 片门；同步修复 3K 片门对拍照画幅的副作用。
2. **修复相册回放无明显提速**：合入 `Luminol PR #103` 核心优化，为现代 UHS-I 存储卡跳过 ~600 ms 无效掉电重挂载（提速最高约 3.77 倍），同时保持 UHS-II 卡原样兼容且严守不触碰 `0x063C1982` 红线。
3. **修复 LUT 快捷键退出一次后再按失效**：修复底座跳板退出目标，完整执行官方 Fn 状态清理，多次连续开关稳定可用。
4. **终结“黑盒开关”盲猜**：新增 8 插件实时状态与命中次数汇报栏，清晰展示 `已生效 / 待命(全关) / 等待条件 / 互斥让渡 / 错误`。
5. **修复 EVF 取景器菜单透出原画面**：改按物理屏幕真实分辨率（`960×640` LCD 与 `1024×768` EVF）全屏纯黑底清屏后居中绘制，彻底消除右侧与底部透底。
6. **重构真·实况照片，彻底隔离普通录像**：移除对正常录像时长接口的拦截，普通录像 100% 不受 3 秒限制；实况模式仅在拍照档位激活 6K 24p 3 秒动态照片封装，叠加取景器「实况模式」醒目提示，且**绝不写入持久配置，重启自动关闭**。
7. **修复关机合幕仅生效一次**：新增「关 / 仅下次关机 / 每次关机常驻」三档模式，暖重启重新开机后自动复位上膛。

### 重点新增与深度硬件极限突破
- **原生视频菜单智能整理（`S5_VID.S5P`）**：Hook 原生菜单拷贝点提供「原厂排序 / 智能分组排序 / 电影创作精选 / 日常精简」4 档视图，自动按 `6K→5.9K→3K→C4K→4K→FHD` 排序且始终保护当前选定档位；同步补齐 `0x00EE`（6K 片门 24.00p）与 `0x00F2`（5.9K 24.00p）。
- **真数学 ARRI LogC3 / AWG3 与 ARRI K1S1 监看（`S5_COLOR.S5P`）**：内置精确 D65 线性 `V-Gamut → AWG3` 3×3 矩阵 + ARRI LogC3 EI 800（槽位 14）与 ARRI K1S1 Rec.709 电影监看 LUT（槽位 15），零误差中性灰保持。
- **9-Hook 深度视频连续跟焦引擎 + CDNN 主体识别工具链（`S5_AF.S5P` + `tools/s5_cdnn_studio.py`）**：完整覆盖 State-2 抗抽搐保信噪比、State-2→3 快速跃迁、State-3 峰值防过冲刹车与中段 DFD 复活、State-4 抗频闪粘性与非对称快进慢出 CDNN 追焦；0 字节残差破译官方 CEVA-XM4 CDNN v3 `PVANET-lite` 117 层格式，支持多包 6 槽位 SD 模型热切换（小目标眼鸟 / 交通工具 / 宠物鸟类）与 PyTorch 训练导出流水线。
- **全时常驻 120Hz LCD+EVF（`S5_FLASH.S5P`）与包围连拍提速（`S5_PHOTO.S5P`）**：无需插灯即可解锁 LCD+EVF 120Hz 高刷并令快门响应周期减半（16.7ms → 8.3ms）；电子快门 9.4fps 连拍新增 `mode 0x600` 包围连拍提速。
- **真硬件伪色（`S5_MON.S5P`）、原厂机身档案体检（第 8 页）与真 `LUMIX Flow` 补丁（`S5_SYS.S5P`）**：消除所有旧版假计数与半实现，直接写入 9³ `0xBEEF` IRE 伪色硬件 LUT，并在第 8 页只读展示原厂机械快门次数与三星/美光 DRAM 颗粒。
- **独立桌面端发版就绪**：全新极简高辨识度 Logo、macOS 精简为纯 `arm64` DMG + Windows `x64` Setup EXE、补齐独立仓库契约 `RELEASE_CONTRACT.md` 与 `tools/export_lumiprism_repo.py`。

### 控制中心交互与视觉大改版
- **高清现代无衬线字体重制**：彻底淘汰有断笔缺画的旧 16px 点阵，采用 2× 超采样生成的 24px 现代高清中英文字库，大幅拉开行距与留白，基线整齐。
- **流畅直觉操控**：全界面支持**半按快门零延迟秒退拍照**、**前拨盘换页 / 后拨盘选行**、大幅增强背面触控体验并完善 EVF 贴眼误触屏蔽。

### LumiPrism（「光棱」）桌面端 `v1.1.0`
- **全面修复 Windows 兼容性**：加固 WinUSB 管道复位与双 GUID 识别、放宽地区机型状态位清理、移除对本机外装 Python 环境的硬依赖、加固卡盘弹出真校验与 Windows 标题栏避让。
- **全新品牌视觉**：原创极简 L 卡口 × 光学棱镜矢量 Logo 与 macOS/Windows 全尺寸应用图标，重新梳理 5 步直观向导（版本探测 → 模块配置与预设导入导出 → 素材管理 → 一键增量写卡 → 救砖体检与致谢）。

### 上游生态致谢
诚挚感谢以下所有开源项目与社区贡献者：
- `LumiMod/Luminol`（`LIU-Y-K`、`Ma8967`、`yuntingshanxia`、`cnpg666`、`zwx3143384922`、`liull2023`、`choedak94`、`xibaibaibai` 等）、`LumiMod/LumixTool`、`rileydeacon/s5-unlocker`、`GialliDev/s5-unlocker`、`CeciliaSong/Luminol-S5D`、`shejicat/Luminol` & `Luminol-FormatFactory`、`lifewxy/Luminol`、`huaimin233/DC-S5-Flash-Delay-Fix` & `S5-Custom-Menu-Background`、`zhy-666-6/luminol-lut-binding`
- `mide233/lumix_s5_research`、`williamwu1234/S5-reverse-engineering-core` & `S5-reverse-engineering`、`yis2014/Lumix_S5`、`qh7574/lumix-gen1-fw-key-guide`、`ShaoCI-Hz/lumix-fullframe-reverse`、`Siegfried82/s5-qemu-research`、`iampaulc/lumix-s5-firmware-tools`、`RokiCinema/ROKI-TEMP`、`lhsheung/LUMIX-LUT-Manager`、`ybh8341/SongxiaImage-lut`、`xibaibaibai/S5-LUT-Tag-Converter`、`John Druzbik`、`sapoepsilon/lumix-remote`、`BorisPatloch/lumix-monitor`、`bobelmassri-cpu/Lumix-Monitor`、`SYZ-0319/Lumix-S5-Tether`、`velkilllmer/lumix-USB-tether-monitor-android`、`a2972693369-cloud/lumix-sync-modded`、`USER-HFC/moment-s5`、`tobiasbrummer/lux-lat-long-log`

---

## [1.0.x] — 历史版本
- 初代单体整合版（`S5_MOD.BIN`）与第一代 LumiPrism 桌面端发布。
