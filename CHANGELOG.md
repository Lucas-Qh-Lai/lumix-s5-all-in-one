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
- **控制中心正式更名为 LumiPrism（「光棱」）+ 真机实测打磨与全面重制**：
  - 全 83 项菜单均撰写精准简洁的 3 行中文说明（`src/cc_help_zh.h`），选中任意选项按 **`DISP`（`0x09`）** 或触控右上角 **`DISP详情`** 即弹出说明卡；
  - 底部常驻双层动态按键图例（随主菜单/说明窗/收藏夹/确认窗自动切换）；
  - **基于真机首轮实测反馈完成 6 项深度优化**：修正上下/左右键方向；统一**前拨盘（`0x1E/0x1F`）与后顶拨盘（`0x10/0x11`）= 切分类页、后转轮（`0x0E/0x0F`）= 上下选行**；移除平移动画，新增 **2D 最大矩形合并文字渲染 + OpenVG 色彩缓存**（每帧绘制调用由 ~6,900 次降至 ~3,100 次，流畅度提升 2× 以上）；修正背面 LCD 顶格左上 `960×640` 视口（消除上/左黑边与右/下裁切，同时保持 EVF `1024×768` 居中不透底）；重构**原生级连续滑屏触控引擎**（修正为反汇编实证 EVF 标志位 `0x08C98790`，支持手指按住不抬手流畅滑切分类栏、列表滚动与值胶囊滑块调档）。
- **40 档视频规格收藏夹与隐藏/显示 + 释放原生隐藏 C4K 60p 10-bit（`S5_VID.S5P` + `mod/s5_vid_catalog.h`）**：
  - 开发阶段默认 **`仅官方原厂（preset=0）`**，用户可在机内 6 分组收藏夹或光棱桌面端自由勾选/隐藏 40 档 MOV 规格，并在原机视频菜单中只显示收藏项（始终保护当前在用 QID）；
  - 修复历史虚幻 QID `0x00BD` → `0x00D4`、补齐 `0x00AE/0x00AF/0x00B4/0x00D4` 跳表 `0x03FA→0x03FC`，并首次释放官方原厂已内置但被隐藏的 **C4K 59.94p (`0x008B`) 与 C4K 50p (`0x008C`) 10-bit HEVC**。
- **22-Hook AF-S/AF-C 双核对焦 + 实时 AI 框选/点触任意物体追焦 + v3 联邦 CEVA-XM4 AI 模型（`S5_AF.S5P` + 独立仓库 `lumix-s5-ai-af-models`）**：
  - 完整破译 CEVA-XM4 统一 4×4 SIMD INT16 权重打包与 5 层空间 RPN 颈部（`1.31 MiB` 卷积权重），基于 **VOC07+12 + COCO2017-val + CUB-200-2011 + Oxford-IIIT Pet + FGVC-Aircraft + Disk-PSF 光学失焦（42,877 训练样本）** 完成 v3 联邦 QAT 实训，交付 **`ALL_SUBJECTS.BIN` / `VEHICLE.BIN` / `WILDLIFE.BIN`** 三个 4 MiB 模型：清晰与 `r=4px` 失焦下猫狗/鸟/汽车/摩托/飞机/火车全面突破（例如 `ALL_SUBJECTS` 清晰猫狗命中 93.0% / 摩托 88.6% / 汽车 79.4% / 火车 75.0% / 飞机 69.2%·95.0% 精确率；失焦 `r=4px` 猫狗 67.8% 对比原厂 32.2% 暴涨 +35.6 个百分点），同时保持原厂人物/人眼高精度；
  - 机内菜单提供 **11 种自由可选主体分类**（通过 ARM 6-bit 槽位掩码 + 孤儿 Group-3→Group-2 晋升 + 硬件人脸检测器互斥抑制实现）；
  - 新增 **照片/视频全时实时 AI 框选 + 多主体触摸点选切换**，以及**无 AI 主体时点触屏幕任意物体自动估算轮廓并持续跟焦（`0x067F380C` 实拍 Y 平面零开销 NCC + 边缘梯度追踪，注入 `S5AfLiveBus` 与原厂 AF 引擎）**；
  - 修复 `AF_CDNN_BOX_VA` 按 `uint16_t` 错读 Bug（实为 4×`uint32_t` + `valid@+0x10`），新增 AF-S 大光圈微步精准（`0x0661154C`）、AF-S 合焦确认提速与暗部防误锁（`0x065FF0BA`）及 AF-C 4 帧编码器速度前馈预测（`0x06602560`）。
- **普通拍照模式专属 `H+` 电子快门提速 + 普通拍照预连拍 + 机械/电快 AF-C 连拍增强（`S5_PHOTO.S5P`）**：
  - 保留原厂连拍拨盘 I 的普通 `H` 模式，新增连拍拨盘 II 专属 **`H+` 高速电子快门模式**（自动切 12-bit 校准电快，LiveView 亮 `H+ 12b` 徽章）与**普通拍照预连拍开关**（半按快门零丢帧环形缓冲 6 帧 RAW / 12 帧 JPG，LiveView 亮 `PRE` / `PRE*` 徽章），不再局限于 6K 照片模式；
  - 修复 `0x600` 包围模式指针解引用 Bug；新增 AF-C 帧间等待缩减（`0x067360E8`，3 VD → 1–2 VD，约 5fps → 6.3–6.8fps，绝不触碰 50ms 机械帘幕稳定红线）；新增 6K 照片 `260Mbps + GOP=3` 画质增强。
- **真数学 ARRI LogC3 / AWG3 与 ARRI K1S1 监看（`S5_COLOR.S5P`）**、**全时常驻 120Hz LCD+EVF（`S5_FLASH.S5P`）**、**真硬件 IRE 伪色与原厂快门次数/DRAM 诊断条（`S5_MON.S5P`）**、**真 `LUMIX Flow` 补丁（`S5_SYS.S5P`）**。
- **深度硬件逆向调研报告（`reports/s5_deep_re_and_lumiprism_upgrade_report.md`）**：以二进制与硬件实证完整回答 S1/S1H vs S5（6K30 / 5.9K / 5.4K 缺失传感器键 `0x2D..0x2F` 根因）、USB-C 外录 NVMe SSD（DWC3 纯 Peripheral + 无 VBUS 升压）、机内低码率 RAW 带宽/算力极限，以及机械/电快连拍物理上限。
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
