[中文](README.md) | [English](README.en.md)

# Panasonic Lumix DC-S5 (FW V2.9) 全功能开源整合固件 (Mode-A)

> ⚠️ **开源整合与致谢声明（必读）**
> 本项目**不是原创底层逆向工程**，而是对社区已有优秀开源逆向成果与独立功能模块的**工程化整合、安全重架构（Mode-A）与离线仿真验证**：
> - 所有底层固件符号分析、Boot 完整性规则、TTL 闪光算法、Fn2 实时预览、自定义菜单背景引擎、Direct-YCbCr LUT 烘焙、Cinema Mode 及固件加解密工具均归功于以下原作者与上游仓库。
> - 如果本项目对你有帮助，**请优先前往下方各上游仓库点 Star 并阅读原作者技术文档**！

---

## 一、上游开源致谢与引用清单

| 仓库 | 原作者 | 在本整合版中集成 / 引用的核心工作 |
|---|---|---|
| [lumimod/lumix-s5](https://github.com/lumimod/lumix-s5) | lumimod | 控制中心 UI 框架、SD `.cube` 解析、S5II 式底部 LUT 快捷栏、Direct-YCbCr JPEG LUT 烘焙 (`hook.c` + `pb3_stub.c`)、回放双 LUT 修复 (`0x866AE770`)、Live HDMI 补丁 |
| [lumimod/S5UpdateBypass](https://github.com/lumimod/S5UpdateBypass) | lumimod | `S5UpdateBypass v0.1.3` 免校验升级链与持久化 ECDSA 绕过方案 (`0x068C704E`) |
| [lumimod/Lumix_Tool](https://github.com/lumimod/Lumix_Tool) | lumimod | 自定义音效表 (`0x06E35100`)、四级变砖救援文档与 `recover.py` / `s5svc.py` 工具链 |
| [lumimod/S5-reverse-engineering-core](https://github.com/lumimod/S5-reverse-engineering-core) | lumimod | MC801 V2.9 官方 SHA-256、函数地址表、Cinema Mode 12 半字 V-Log 零处理参数 |
| [lumimod/s5-emulator](https://github.com/lumimod/s5-emulator) | lumimod | QEMU ARMv7 双别名 MMU (`0x8xxxxxxx <-> 0x0xxxxxxx`) 固件仿真方法 |
| [lumimod/s5-unlocker](https://github.com/lumimod/s5-unlocker) | lumimod | 视频菜单置顶排序扩容数组 (`UI`/`WL`)、未通过/排除模式研究清单 |
| [huaimin233/DC-S5-Flash-Delay-Fix](https://github.com/huaimin233/DC-S5-Flash-Delay-Fix) | huaimin233 | TTL 闪光快门延迟优化 `ADAPTIVE v4.5` / `SAFE-SINGLE` / `STOCK-OPT` 与 `FLASH120` 插灯自动 120fps |
| [huaimin233/Panasonic-S5-flash-with-real-time-preview-](https://github.com/huaimin233/Panasonic-S5-flash-with-real-time-preview-) | huaimin233 | Fn2 按键切换闪光摄影环境实时预览双 Hook 引擎 (`0x86370000` + `0x86373D00`) |
| [huaimin233/S5-Custom-Menu-Background](https://github.com/huaimin233/S5-Custom-Menu-Background) | huaimin233 | `MBG3` 自定义菜单壁纸引擎（LZ77 压缩 + OSD 重绘自愈 + 4 通道菜单文字/图标调色） |
| [lumimod/panasonic-aes5](https://github.com/lumimod/panasonic-aes5) | lumimod | Panasonic AES-5 官方 `.bin` 固件解包/打包工具 |

---

## 二、核心架构：Mode-A 极薄常驻底座 + 全运行时热加载 (`S5_MOD.BIN`)

传统定制固件往往将数十项补丁硬编码写入主板 NAND（甚至包含位于 `[0x06280000, 0x064759BE)` 受保护启动区的 `0x06462C34` / `0x06462C40`），既难以升级调试，又提高变砖风险。

本仓库采用 **Mode-A 分离式热加载架构**：
1. **极薄常驻底座 (`S5___V30_stock_ecdsa.bin` / `S5___V30.bin`)**：
   - `03_program.bin` 仅在安全尾部代码洞 (`0x070F8000`) 写入 `1,424 B` 加载器 `s5_loader.c` 与 7 处 `>= 0x064759BE` 最小分支 Hook；
   - `07_postboot3.bin` 仅写入 `80 B` 回调桩 `pb3_stub.c` (`0x879F7900`)；
   - `20_osdover.bin` 仅将设置菜单末项等长替换为 `控制中心` / `ControlCenter`；
   - **`00..02_loader1..3.bin` 与 `05_postboot1.bin` 100% 原厂零改动**，且 **`03_program.bin` 不包含任何静态视频白名单改写**。
2. **全功能热插拔模块 (`dist/S5_MOD.BIN`, `62,156 B`)**：
   - 随 SD 卡根目录 (`A:\S5_MOD.BIN`，兼容 `B:\S5_MOD.BIN`) 在首次实体按键或进入"设置 -> 控制中心"时热加载进 DRAM (`0x07100000`)；
   - 通过 `verify_boot_integrity` 风格写前校验 + Cortex-A D-Cache/SMP `ICIALLUIS` 同步执行内存补丁；
   - **拔卡重启（或卡内无 `S5_MOD.BIN`）即 100% 退还原厂 V2.9 运行时行为**，后续升级只需替换 SD 卡上的 `S5_MOD.BIN` 无需重刷机身。

### 两套刷机底座镜像对比

| 文件名 | 适用场景 | 受保护启动/升级审计 (`verify_boot_integrity.py`) |
|---|---|---|
| `dist/S5___V30_stock_ecdsa.bin` (**推荐**) | 日常安全使用；每次刷机通过 SD 卡上临时 ECDSA 绕过进行升级 | `3/3` Bootloader + `15/15` 受保护程序段 **0 字节差异** (`PASS`) |
| `dist/S5___V30.bin` (`--permanent-ecdsa`) | 需要机内永久免签直接刷写后续未签名改包 | `3/3` Bootloader + `14/15` 原厂一致 + 仅按声明修改 `0x068C704E` 2B (`D021->E023`) (`PASS`) |

> ⚠️ **离线验证声明**: 本仓库全部构建产物已通过 **8 个离线验证套件**（静态守卫、双底座 Boot 完整性、QEMU ARMv7-A 双别名仿真与 Unicorn CPU 指令仿真，`hardware_tested: false`）。截至当前提交，**尚未在实体 Lumix DC-S5 机身上实机上电测试**；所有真机测试反馈请通过 Issue 补充。

---

## 三、已集成功能与 2 页中文控制中心布局

进入路径：**相机菜单 → 设置 (`Setup`) → 控制中心**（原"像素更新"入口已重定向）。

### 控制中心功能总览 (2 页 × 7 项 = 14 项)

#### 第 1 页 `[1/2]`：画质、LUT、视频扩容与界面
| 行号 | 控制中心条目 | 可选值与详细说明 |
|---|---|---|
| 0 | `实时 LUT 槽位` | `关闭 (纯V-Log)` / `机内 1..4` / `SD01..SD100`（读取 `A:\LUT\LIST.TXT` 下最多 100 个 `.cube` 3D LUT 并实时叠加至 Live View + 直出 JPEG） |
| 1 | `LUT 快捷键` | `关闭 (原厂)` / `Fn: 实时选LUT` (默认 S5II 式底部实时预览选单条) / `Fn: 打开面板`（绑定机背 LUT Fn 键 `@0x0686A074`） |
| 2 | `LUT 格调与防双叠` | `全格调+防双叠` / `仅V-Log+防双叠` / `仅V-Log(原回放)`（通过 `@0x866AE770` 消除照片回放与拍摄预览 V-Log View Assist 双重叠加） |
| 3 | `6K/5.9K扩容+不限时` | `已开启 (4档置顶)` / `原厂关闭`（动态重定向 MOV 表至置顶 4 档 + 移除录像时长限制 `@0x868261B6` + 开启 Live HDMI 输出） |
| 4 | `Cinema Mode 零处理` | `开启 (真0处理)` / `关闭`（John Druzbik 12 半字 V-Log 去锐化 + 2D/3D 降噪零干预补丁，滑块 `0.0` 即真直出，`+0.5..+10.0` 仍保持原厂） |
| 5 | `相机提示音模式` | `原厂提示音` / `静音对焦音` / `SD自定义音效`（读取 `A:\SOUNDS\00.wav .. 27.wav` 44.1kHz 16-bit 单声道 PCM，严格限域 `< 0x0F2F0000`） |
| 6 | `菜单主题配色` | `青蓝` / `琥珀` / `翠绿`（即时切换控制中心与底部 LUT 条高亮色） |

#### 第 2 页 `[2/2]`：闪光延迟优化、Fn2 预览与自定义菜单壁纸
| 行号 | 控制中心条目 | 可选值与详细说明 |
|---|---|---|
| 7 | `TTL 闪光延迟优化` | `原厂关闭` / `自适应 v4.5` (`~19-35ms` APEX R 动态微预闪 + 跳闪/近距防过曝 + `out=6` 拦截) / `稳妥单闪` (`~45-59ms`) / `双闪提速` (`~80-95ms`) |
| 8 | `插灯自动 120fps` | `关闭 (60p)` / `EVF 120fps` / `DFD 120fps`（检测到热靴闪光灯开启时自动将预快门 EVF/LCD 提速至 120fps，拔灯/关灯自动降回 60fps） |
| 9 | `旧副厂灯兼容模式` | `标准 (自动跳闪)` / `开启 (无跳闪)`（针对不回传灯头跳闪角状态字节的第三方副厂灯强制关闭 `bounce_report`，避免误判） |
| 10 | `Fn2 闪光实时预览` | `关闭` / `开启 Fn2 预览`（按 Fn2 开关现场环境光曝光实时预览，变 ISO 自动重武装，半按/全按快门瞬间还原并稳定下发真实闪光指令） |
| 11 | `自定义菜单背景` | `关闭` / `已加载背景+配色`（加载 `A:\MENU_BG.BIN` MBG3 壁纸与 4 通道菜单字体/图标色板，支持 OSD 刷新自愈） |
| 12 | `恢复默认 / 全部关闭` | 一键将全部运行时模块安全回滚至 100% 原厂寄存器与 RAM 状态并恢复默认快捷方式 |
| 13 | `保存配置并退出` | 将全部状态写入 `A:\S5_CC.CFG` (`80 B` v4 二进制配置，向后兼容 v3) 并关闭控制中心 |

### ⚠️ 闪光模块重要安全提示（必读）

- **高速同步 (HSS) 过曝警告**：使用高速同步 (**HSS**) 时，**必须**将控制中心 `第 7 项 (TTL 闪光延迟优化)` 切换回 **`原厂关闭`**！开启低延迟单预闪 / `ADAPTIVE v4.5` 下拍摄 HSS 会导致测光链路异常引起严重过曝（控制中心选中第 7~9 项时底部亦会常驻琥珀色警示条）。
- **Fn2 闪光实时预览前置条件**：开启 `Fn2 闪光实时预览` 时，请确保机身菜单中 **`Fn2 功能 = OFF`** 且 **`始终显示预览 (Constant Preview) = ON`**，在 **M 档 + 强制闪光** 下通过 Fn2 切换现场光曝光预览。

---

## 四、视频规格扩容明细与“严禁纳入名单”说明

### 4.1 已置顶开放的 4 档高规格模式（全保留原厂 17 NTSC + 11 PAL 档位）

开启"6K/5.9K 扩容 + 不限时"后，仅将以下 **4 档经过上游实机验证稳定**的新增 MOV 规格置于列表最顶部；原厂 **17 档 NTSC + 11 档 PAL** MOV 模式全部完整保留在下方：

| 制式 | QID | 规格说明 | ROM 描述符地址 | 状态 |
|---|---|---|---|---|
| **NTSC** | `0x00ED` (`0x80ED`) | **6K Open Gate (`5952×3968`, 3:2) 23.98p** 10-bit 4:2:0 H.265 200M | `0x070C6F50` | **已置顶启用** |
| **NTSC** | `0x00F4` (`0x80F4`) | **5.9K (`5888×3312`, 16:9) 29.97p** 10-bit 4:2:0 H.265 200M | `0x070C7040` | **已置顶启用** |
| **NTSC** | `0x00F1` (`0x80F1`) | **5.9K (`5888×3312`, 16:9) 23.98p** 10-bit 4:2:0 H.265 200M | `0x070C6FF0` | **已置顶启用** |
| **PAL** | `0x00F3` (`0x80F3`) | **5.9K (`5888×3312`, 16:9) 25.00p** 10-bit 4:2:0 H.265 200M | `0x070C7068` | **已置顶启用** |

> 💡 **冷启动处于 `0x00ED` (`6K OG`) 档位说明**: 详见 [reports/coldboot_video_analysis.md](reports/coldboot_video_analysis.md)。由于 `S5_MOD.BIN` 采用延迟按键/菜单热加载，建议每次拔卡前先切换回原厂 4K 档位；若带 `S5_MOD.BIN` 停留在 `0x00ED` 关机，开机后按下任意实体键即可触发热加载并刷新 `LIVE_UI_BASE (0x08A6836C)`。

### 4.2 明确排除 / 未纳入模式清单（仅留档，严禁写入视频菜单）

以下模式在上游项目（`lumimod/s5-unlocker`、`S5-reverse-engineering-core`）中被证实存在编码超时、卡死、传感器异常或缺失描述符，**本固件明确禁止将其暴露于视频规格列表**：
- **`0x00B7`**（5.9K MP4 低稳定性档位）
- **5 个 ALL-I 候选模式**（未经真机长期录制与码率/缓存稳定验证）
- **4 个存在启动/退出停滞问题的模式**: `0x00EF`、`0x00F0`、`0x00EE`、`0x00F2`
- **S1H 硬件波形图 (`AVIO_SetWfm` @ `0x0678DA82`)**：静态反汇编证实其为 **5 参数函数**且强绑定信号量 `#0x0C` 与未公开私有结构体，参数全集尚未明确前暂不盲调（详见 [HANDOFF.md](HANDOFF.md) Backlog）。

---

## 五、刷机安装指南 (`S5UpdateBypass v0.1.3`)

> ⚠️ **硬性操作纪律**：在烧录前后均需确保电池电量 > 70%，并使用纯 FAT32 / exFAT 主卡槽 (`Slot 1 / A:`)。**严禁同时将两个底座 `.bin` 放入 SD 卡**，每次只能放置一个 `S5___V30.bin`（或重命名后的目标 `.bin`）。

### 方法 A：刷入底座（使用 `S5UpdateBypass v0.1.3` 免签通道）

1. 将官方相机升级至 **Lumix DC-S5 FW V2.9** 原厂底座（若已是 V2.9 可跳过）。
2. 按 [lumimod/S5UpdateBypass](https://github.com/lumimod/S5UpdateBypass) `v0.1.3` 说明制备触发工程模式并临时开启 ECDSA 更新绕过（或使用 `--permanent-ecdsa` 版之后不再需要重复触发）。
3. **关键保命步骤（必须严格遵守）**：在触发进入 Service / Bypass 模式后，**必须先拔除全部 USB 数据线**，并**在不拆电池的前提下通过机身电源开关关闭再重新开机**，彻底退出服务模式后再执行播放键菜单 Firmware Update！直接在 USB 连接或服务态下硬写极易卡死更新器。
4. 将以下文件拷贝至已格式化的 SD 卡（Slot 1）：
   - `S5___V30_stock_ecdsa.bin` **重命名为 `S5___V30.bin`**（或直接选用永久 bypass 版 `dist/S5___V30.bin`），放入 SD 卡**根目录** (`A:\S5___V30.bin`)；
   - 将 `dist/S5_MOD.BIN` 放入 SD 卡**根目录** (`A:\S5_MOD.BIN`)；
   - *(可选)* 放入 `A:\MENU_BG.BIN`、`A:\LUT\LIST.TXT` + `*.cube`、`A:\SOUNDS\00..27.wav`。
5. 插入 SD 卡，进入相机 **设置 → 版本显示 → Firmware Update**，确认升级至 **`V3.0`**，静待约 2–3 分钟自动完成并重启，过程中切勿碰电源开关或拔电池。

### 四级变砖救援阶梯 (4-Tier Recovery)

得益于本仓库底座对 `00..02_loader1..3.bin`、`05_postboot1.bin` 及 `[0x06280000, 0x064759BE)` 的完整保护：

| 等级 | 触发场景 | 恢复方式 |
|---|---|---|
| **Tier 1** | 某个新加功能导致黑屏 / 花屏 / 闪光异常 | **直接拔出 SD 卡并重启相机**：底座找不到 `S5_MOD.BIN`，自动回到 100% 原厂 V2.9 运行时状态（无需重刷机身） |
| **Tier 2** | 配置文件损坏或误配选项 | 删除或重命名 SD 卡上的 `A:\S5_CC.CFG`，或按住回放进入控制中心第 12 项 `[重置全关]` |
| **Tier 3** | 想彻底还原原厂未改固件 | 借 SD 更新入口直接刷回官方 `S5___V29.bin`（或经 `tools/recover.py` 指导触发强制恢复升级流程） |
| **Tier 4** | USB MTP 服务模式交互诊断 | 参考上游 [Lumix_Tool](https://github.com/lumimod/Lumix_Tool) 使用内置 `tools/recover.py` 与 `tools/s5svc.py` 通过服务通道救回或导出状态 |

---

## 六、辅助工具使用：菜单背景壁纸与自定义音效

### 6.1 生成 `MENU_BG.BIN`（自定义菜单壁纸 + 4 通道文字配色）

`tools/make_menu_bg.py` 可将任意图片裁剪/缩放并量化压缩为相机可用的 `MBG3` 容器：

```bash
.venv/bin/python tools/make_menu_bg.py \
  --input your_wallpaper.png \
  --out dist/MENU_BG.BIN \
  --cat-icon "#FFFFFF" \
  --sub-icon "#DCDCDC" \
  --title-text "#FFFFFF" \
  --list-text "#EAEAEA"
```

然后将生成的 `dist/MENU_BG.BIN` 复制到相机 SD 卡根目录 `A:\MENU_BG.BIN`，在控制中心第 2 页开启第 11 项即可生效。

### 6.2 自定义提示音 (`A:\SOUNDS\00.wav .. 27.wav`)

- 在 SD 卡创建 `A:\SOUNDS\` 目录，放入 **`44100 Hz` / `1ch 单声道` / `16-bit LE` PCM `.wav`** 文件（按序号 `00.wav` 至 `27.wav` 对应 `0x06E35100` 28 项声音表）。
- 全部音频合计暂存上限严格保护为 **`3 MiB` (`[0x0F000000, 0x0F2F0000)`)**，确保绝对不越界碰撞 Fn2 实时预览内存 (`0x8F301014`)。

---

## 七、人机协同构建与验证指南 (Human & Agent Guides)

### 7.1 环境要求

- **Clang + LLD**：支持 `--target=armv7-none-eabi` 的 LLVM 工具链（必需硬编译参数：`-mno-movt -mfpu=none -mfloat-abi=soft -fno-vectorize -fno-slp-vectorize`）。
- **AES-5 加解密工具**：从 [lumimod/panasonic-aes5](https://github.com/lumimod/panasonic-aes5) 编译 `panasonic-aes5` 可执行文件并放置于 `tools/panasonic-aes5`。
- **Python ≥ 3.10**：`.venv` 依赖 `capstone`、`unicorn`、`pillow`、`pycryptodome`。
- **Docker**（用于 QEMU ARMv7-A 仿真镜像 `s5-qemu:alpine` 内的 `qemu-system-arm 11.0.3`）。

### 7.2 人类开发者一键构建与测试

```bash
# 1. 解包官方 S5___V29.bin 到 work/s5_v29_decrypted/
.venv/bin/python tools/unpack_official.py

# 2. 编译常驻底座 (stock + permanent-ecdsa) 与 hot-load 模块 S5_MOD.BIN
.venv/bin/python tools/build_all.py

# 3. 运行静态守卫与 Boot 完整性校验
.venv/bin/python tests/test_static_guards.py
PYTHONPATH=tools .venv/bin/python -m unittest -v tools/test_boot_integrity.py
.venv/bin/python tools/verify_boot_integrity.py --candidate dist/S5___V30_stock_ecdsa.bin --official-bin work/official/S5___V29.bin --report reports/boot_integrity_stock_ecdsa.json
.venv/bin/python tools/verify_boot_integrity.py --candidate dist/S5___V30.bin --official-bin work/official/S5___V29.bin --permanent-ecdsa --report reports/boot_integrity_permanent_ecdsa.json

# 4. 运行 QEMU ARMv7-A 全流程仿真 & Unicorn CPU 指令仿真
docker run --rm -v "$PWD:/ws" -w /ws s5-qemu:alpine python3 tests/test_video_qemu.py
docker run --rm -v "$PWD:/ws" -w /ws s5-qemu:alpine python3 tests/test_control_center_qemu.py
docker run --rm -v "$PWD:/ws" -w /ws s5-qemu:alpine python3 tests/test_menu_bg_qemu.py
.venv/bin/python tests/test_ttl_unicorn.py
.venv/bin/python tests/test_fn2_unicorn.py

# 5. 生成总校验摘要与 SHA256SUMS
.venv/bin/python tools/gen_verification_summary.py
```

### 7.3 AI Coding Agent 操作约定

- 修改 `src/` / `mod/` 后不得修改 `loader/` 之外的 NAND 地址边界；若修改常驻 ABI 必须同步提升 `S5_MOD_ABI_VERSION`（当前 `2`）。
- 所有构建、校验、仿真汇总保存在 [reports/verification_summary.json](reports/verification_summary.json)，详见 [HANDOFF.md](HANDOFF.md)。

---

## 八、实测构建指纹 (`dist/SHA256SUMS.txt`) 与离线验证报告

### 8.1 构建产物 SHA-256

| 产物文件名 | 大小 (`Bytes`) | SHA-256 |
|---|---|---|
| `dist/S5___V30.bin` | `90,238,464` | `bedcbd46cde181ff3202e61162e82128b5c8bdbb995e7a3c4d6cc1582b76d1e5` |
| `dist/S5___V30_stock_ecdsa.bin` | `90,238,464` | `4acd137c2f64e3a015c4d400944e259285280a53ad485d89a5ba569301fabdd7` |
| `dist/S5_MOD.BIN` | `62,156` | `bdc8e9bae1faa1c7ce8132a1fdaa1824dfc55a837b04d96fb0d3a0cab4bd41e5` |
| `dist/MENU_BG.BIN` (示例打包) | `10,544` | `a4db862e69c3a3a9395f55fbdca30971f3346471e0ecdd3d86d0fd2aa23822df` |

### 8.2 离线验证结果汇总（来自 `reports/verification_summary.json`）

| 验证套件 | 范围与内容 | 结果 | 报告文件 |
|---|---|---|---|
| 静态指令守卫与代码洞 | 70 处固件原厂字节守卫 + 9 个代码洞冲突边界检查 | **70/70 & 9/9 PASS** | [reports/static_audit.json](reports/static_audit.json) |
| Boot 完整性（单元测试） | 完整性策略、声明补丁与防篡改校验单测 | **7 tests OK** | `tools/test_boot_integrity.py` |
| Boot 完整性 (`stock_ecdsa`) | `3/3` Bootloader + `15/15` 受保护程序区逐字节比对 | **PASS (15/15 原厂一致)** | [reports/boot_integrity_stock_ecdsa.json](reports/boot_integrity_stock_ecdsa.json) |
| Boot 完整性 (`permanent_ecdsa`) | `3/3` Bootloader + `14/15` 原厂一致 + `0x068C704E` 2B 声明补丁 | **PASS** | [reports/boot_integrity_permanent_ecdsa.json](reports/boot_integrity_permanent_ecdsa.json) |
| 视频解锁 QEMU 仿真 | 首键热加载、4 档 QID 原生验证 (`0x064629B2`)、17+11 保留与回滚 | **5 checks, 8 QID evals PASS** | [reports/video_qemu_report.json](reports/video_qemu_report.json) |
| 控制中心 QEMU 仿真 | `S5_CC.CFG` v4、100 LUT、`pb3_stub`、Cinema、音效、`VG_SCISSORING=0x1131` | **9 checks PASS** | [reports/control_center_qemu_report.json](reports/control_center_qemu_report.json) |
| 自定义背景 QEMU 仿真 | `MBG3` 解码、6 处半字 Hook、`pal[421]` 自愈与全量回滚 | **4 checks PASS** | [reports/menu_bg_qemu_report.json](reports/menu_bg_qemu_report.json) |
| TTL + FLASH120 Unicorn 仿真 | 直接调用 `S5_MOD.BIN` 触发 `ADAPTIVE v4.5` / `SAFE` / `FLASH120` 与回滚 | **20/20 PASS** | [reports/ttl_unicorn_report.json](reports/ttl_unicorn_report.json) |
| Fn2 预览 Unicorn 仿真 | 直接调用 `S5_MOD.BIN` 触发双 Hook 状态机、11 组设置包与回滚 | **21/21 PASS** | [reports/fn2_unicorn_report.json](reports/fn2_unicorn_report.json) |

---

## 九、参与贡献 (Contributing)

欢迎为 **Lumix S5 V2.9 Mode-A 生态** 提交 PR 或实机验证反馈：
1. 新增运行模块请放入 `mod/` 并挂载至 `src/control_center.c`，**严禁**扩大 NAND `03_program.bin` 常驻写入区或触碰 `[0x06280000, 0x064759BE)`。
2. 所有内存读写务必通过 `mod_mem.h` 的双别名与 `ICIALLUIS` 同步原语。
3. 提交 PR 前请附带完整离线 QEMU/Unicorn 复现测试，并在描述中注明是否为实机测试或纯离线仿真验证。
4. 切勿将官方 AES 完整私钥、个人机器路径或版权字体/闭源固件镜像提交进仓库。
