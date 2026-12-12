# 更新日志 / Changelog

All notable changes to **LUMIX S5 All-in-One** and **LumiDeck（「光匣」）** are documented here.

---

## [1.1.0] — 2026-12-13（待真机验收后正式发布）

### 架构与底座重大升级
- **真正的多文件模块化插件架构（ABI v4）**：拆分为「轻量化常驻底座 + 核心调度控制中心 `S5_MOD.BIN` + 8 个独立 `.S5P` 插件（`A:\S5_MODS\S5_{VID,AF,PHOTO,COLOR,LIVE,FLASH,MON,SYS}.S5P`）」，每个插件独占无重叠运行槽并经 CRC32 校验加载，日后单点修复只需替换 1～2 个小插件文件，无需重刷底座。
- **全链路底座版本探测**：常驻底座与运行内存写入统一身份印记，机内控制中心与 LumiDeck 桌面端可自动识别「原厂未改 / `v1.0.x` 旧底座 / `v1.1.0` 标准版或免绕过版」。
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

### 重点新增与重写功能
- **重写 P15 对焦增强（`S5_AF.S5P`）**：直接作用于实时对焦马达驱动，提供视频抗抽搐（连续反向脉冲单调阻尼 + 3 票单向移动零延迟满速释放）、抓拍提速、均衡、原厂 4 档策略，外加 3 档阻尼与可选 SD 卡增强主体识别模型。
- **视频音频全集（`S5_VID.S5P`）**：新增 3K 片门 48/50/60p、全套真 24.00p、Super35 4K 48p、MP4 Lite 轻量化码率、1.25×/1.65× 变形宽银幕反挤压、HDMI 监看优化、24-bit 48 kHz 无损 LPCM 音频与关闭全局 3D 降噪。
- **摄影计算全集（`S5_PHOTO.S5P`）**：新增电子快门 H 档高速连拍、1.00×–3.00× 无损数码变焦（含 EXIF 同步）、机内自然人像美颜、14-bit Live ND2–ND16 优化及高像素 60s/ISO 扩展。
- **色彩与胶片全集（`S5_COLOR.S5P`）**：4×4 抗色带断层抖动、双 LUT 串联预烘焙、按照片格调自动绑定、8 款物理胶片模拟（机内无感切换）与拍立得白边/日期水印。
- **实况工坊（`S5_LIVE.S5P`）**：MotionPhoto v2 动态照片封装（兼容小红书/安卓/iOS）、HLG 无损转 10-bit HEIC、RAW 机型兼容标识（S5→S5M2）。
- **闪光与专业监看（`S5_FLASH.S5P` + `S5_MON.S5P`）**：TTL 开启前弹出禁配高速同步确认并在实拍开启 HSS 时自动旁路防黑边、TTL 高速连拍、10 点精密电池百分比与三温健康、同步扫描 ±0.1Hz、500Hz Gyroflow `.gcsv`、屏幕伪色与对焦景深分布图。
- **系统与互联（`S5_SYS.S5P`）**：机内安全格式化（保护插件与 LUT）、菜单壁纸防闪烁门禁、48 kHz 自动重采样 28 组自定义音效与一键静音对焦滴声、有线 USB-C 手机监看模式、外部 GPS 坐标注入。

### 控制中心交互与视觉大改版
- **高清现代无衬线字体重制**：彻底淘汰有断笔缺画的旧 16px 点阵，采用 2× 超采样生成的 24px 现代高清中英文字库，大幅拉开行距与留白，基线整齐。
- **流畅直觉操控**：全界面支持**半按快门零延迟秒退拍照**、**前拨盘换页 / 后拨盘选行**、大幅增强背面触控体验并完善 EVF 贴眼误触屏蔽。

### LumiDeck（「光匣」）桌面端 `v1.1.0`
- **全面修复 Windows 兼容性**：加固 WinUSB 管道复位与双 GUID 识别、放宽地区机型状态位清理、移除对本机外装 Python 环境的硬依赖、加固卡盘弹出真校验与 Windows 标题栏避让。
- **全新品牌视觉**：原创极简 L 卡口 × 光学棱镜矢量 Logo 与 macOS/Windows 全尺寸应用图标，重新梳理 5 步直观向导（版本探测 → 模块配置与预设导入导出 → 素材管理 → 一键增量写卡 → 救砖体检与致谢）。

### 上游生态致谢
诚挚感谢以下所有开源项目与社区贡献者：
- `LumiMod/Luminol`（`LIU-Y-K`、`Ma8967`、`yuntingshanxia`、`cnpg666`、`zwx3143384922`、`liull2023`、`choedak94`、`xibaibaibai` 等）、`LumiMod/LumixTool`、`rileydeacon/s5-unlocker`、`GialliDev/s5-unlocker`、`CeciliaSong/Luminol-S5D`、`shejicat/Luminol` & `Luminol-FormatFactory`、`lifewxy/Luminol`、`huaimin233/DC-S5-Flash-Delay-Fix` & `S5-Custom-Menu-Background`、`zhy-666-6/luminol-lut-binding`
- `mide233/lumix_s5_research`、`williamwu1234/S5-reverse-engineering-core` & `S5-reverse-engineering`、`yis2014/Lumix_S5`、`qh7574/lumix-gen1-fw-key-guide`、`ShaoCI-Hz/lumix-fullframe-reverse`、`Siegfried82/s5-qemu-research`、`iampaulc/lumix-s5-firmware-tools`、`RokiCinema/ROKI-TEMP`、`lhsheung/LUMIX-LUT-Manager`、`ybh8341/SongxiaImage-lut`、`xibaibaibai/S5-LUT-Tag-Converter`、`John Druzbik`、`sapoepsilon/lumix-remote`、`BorisPatloch/lumix-monitor`、`bobelmassri-cpu/Lumix-Monitor`、`SYZ-0319/Lumix-S5-Tether`、`velkilllmer/lumix-USB-tether-monitor-android`、`a2972693369-cloud/lumix-sync-modded`、`USER-HFC/moment-s5`、`tobiasbrummer/lux-lat-long-log`

---

## [1.0.x] — 历史版本
- 初代单体整合版（`S5_MOD.BIN`）与第一代 LumiDeck 桌面端发布。
