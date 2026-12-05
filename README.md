[中文](README.md) | [English](README.en.md)

# Panasonic Lumix DC-S5 (FW V2.90) 全功能开源增强固件 · All-in-One V2

> **6 大分类页面 · 42 项机内控制功能 · 极简常驻安全底座 + SD 卡热加载 `S5_MOD.BIN` · 完整 QEMU/Unicorn 离线仿真与防变砖强校验**

---

## 控制中心实机画面预览（QEMU ARMv7-A OpenVG 实时仿真渲染）

以下所有界面均由编译产物 `S5_MOD.BIN` 在 **QEMU ARMv7-A（双别名 MMU）** 中直接运行松下 `03_program.bin` `cc_egl_swap_overlay`（`960×640` OpenVG）真实渲染捕获，无任何 PS 拼图：

<p align="center">
  <img src="docs/screenshots/cc_overview_grid.png" alt="控制中心 6 页总览" width="100%"/>
</p>

| 视频画质（第 1 页） | 拍照与计算摄影（第 2 页） | LUT 与胶片格式（第 3 页） |
| :---: | :---: | :---: |
| <img src="docs/screenshots/cc_page1.png" width="290"/> | <img src="docs/screenshots/cc_page2.png" width="290"/> | <img src="docs/screenshots/cc_page3.png" width="290"/> |
| **闪光与预览（第 4 页）** | **监看与硬件（第 5 页）** | **系统与诊断（第 6 页）** |
| <img src="docs/screenshots/cc_page4.png" width="290"/> | <img src="docs/screenshots/cc_page5.png" width="290"/> | <img src="docs/screenshots/cc_page6.png" width="290"/> |

**S5II 同款底部实时 LUT 快捷栏（按 `Fn` 键呼出，不遮挡取景画面）：**

<p align="center">
  <img src="docs/screenshots/cc_lut_bar.png" alt="S5II 底部实时 LUT 快捷栏" width="680"/>
</p>

---

## 一、快速上手使用教程（小白也能一步步完成）

### 0. 刷前必读：适用机型与安全须知

- **仅限机型**：**Panasonic Lumix DC-S5（初代 S5，机身代号 `MC801`）**，基于官方 V2.90 基线；**S5M2 / S5M2X 不可刷入**。
- **离线验证声明**：V2 全部固件、安全护栏与控制中心已在 QEMU ARMv7-A 与 Unicorn 中全项通过（`verification_summary.json` 全部通过，`hardware_tested: false`）。请先准备备用电池（电量 `>= 70%`）并按指南先在常用 SD 卡上小范围验证。
- **架构优势（不怕坏块、拔卡即恢复）**：**常驻底座仅负责“按需读取 SD 卡并注入”**。平时写入 NAND 闪存的是**只含引导加载器的精简底座**（官方核心早期启动与救砖区保持 **100% 原厂未修改**），42 项功能全部放在 SD 卡根目录的 **`S5_MOD.BIN`**（`~94 KB`）中，开机首次按实体按键或打开控制中心时自动加载。
  - 若触发异常：系统自带**连续开机崩溃 2 次自动熔断（Safe Mode）**；或者直接在计算机上删掉 SD 卡 `S5_MOD.BIN` 即可瞬间回到纯原厂行为！

---

### 1. 准备工作与 SD 卡目录结构

将 SD 卡用相机格式化后，在计算机中把文件拷贝到 **SD 卡 1（卡槽 A）根目录**：

```text
SD卡根目录 (A:\)
├── S5___V30.bin          <-- 主固件镜像（仅刷机时放置，刷完可删）
├── S5_MOD.BIN            <-- 核心功能模块（必须长期保留在卡内，V2 约 94 KB）
├── S5_CC.CFG             <-- [自动生成] 控制中心 v5 配置文件（128 B，兼容旧版 v3/v4 自动升级）
├── MENU_BG.BIN           <-- [可选] 自定义菜单背景资源（10.5 KB）
├── SOUNDS\
│   └── 00.wav ~ 27.wav   <-- [可选] 自定义开机/对焦提示音
└── LUT\
    ├── LIST.TXT          <-- [可选] 每行一个文件名，最多支持 100 个 LUT
    └── Kodak_2383.cube   <-- [可选] .cube 或 .vlt 格式 LUT（自动烘焙为直出 YCbCr）
```

> **版本选择说明**：
> - `S5___V30_stock_ecdsa.bin`：**零永久签章修改版**。保持原厂签名检查，配合电脑端 `S5UpdateBypass` 临时跳过版本号/签章验证刷入；最推荐、安全性最高。
> - `S5___V30.bin`（`--permanent-ecdsa`）：在 `0x068C704E` 修改 2 字节使后续本地调试包可从机身菜单直接更新（其余 53 个受保护程序区与 23 个硬锁分区 100% 保持原厂）。

---

### 2. 三步刷入相机（安全更新流程）

1. **备份与供电**：使用电量 `>= 70%` 的原厂电池；在相机上确认版本号为 V2.x，将 `S5___V30_stock_ecdsa.bin` 和 `S5_MOD.BIN` 复制到 SD 卡 1 根目录。
2. **USB 绕过版本/签名检查（以 Stock-ECDSA 版为例）**：
   - 将相机拨盘转至 **P 档**（非 iA），开启机身并连接 USB-C 数据线到电脑（相机弹出提示选择 **PC(Tether) / 电脑控制**）。
   - Windows 用户如未识别设备，用 [Zadig](https://github.com/pbatard/libwdi/wiki/Zadig) 仅对设备 ID `04DA:2370` 安装 `WinUSB` 驱动。
   - 运行 [**S5UpdateBypass**](https://github.com/LumiMod/s5-update-bypass/releases) → 点击「连接相机」→ 点击「解锁固件更新检查」。
3. **机内升级**：
   - 保持电量充足且**严禁在刷机过程中断电/拔电池**。
   - 进入相机 **`设置 (扳手) -> 版本显示 -> 固件更新`**，确认界面出现 `S5___V30_stock_ecdsa.bin` 后确认开始更新。
   - 更新完毕相机自动重启，**首次开机按一下任意实体按键或进入菜单**，`S5_MOD.BIN` 即在 10 毫秒内完成无感热加载。

---

### 3. 控制中心日常操作说明（6 大页面 · 42 项功能）

- **打开完整控制中心**：进入相机 **`设置 (扳手图标) -> 控制中心`**（原「像素更新」位置，简/繁体中文及英文界面均已本地化改名）。
- **快捷呼出底部 LUT 栏**：在取景界面直接按下设置的 **`Fn` 键**（或按 `LUT 快捷键映射` 中设为 Q 键接管），即可在不遮挡构图的情况下用左右键切换 100 个 SD 卡 LUT。
- **控制中心操作按键**：
  - `上 / 下`：移动光标选择功能行，跨行自动切换到对应分类页（`1 视频` .. `6 系统`）
  - `左 / 右`：实时切换开关或参数档位（立即生效并登记至原子回滚表）
  - `SET / OK`：在 LUT 槽位快速步进 `+10`；在操作项触发重扫 SD、保存配置、或原子恢复原厂
  - `PLAY (回放)`：关闭面板返回取景

#### 6 大页面功能速查表

| 页面 | 包含功能（共 42 项） | 重点说明 / 注意事项 |
| :--- | :--- | :--- |
| **1/6 视频画质** | `视频格式解锁`(原厂/稳定4档6K/全量电影True24p) · `宽银幕 CinemaScope` · `ALL-I 帧内编码(13档)` · `S&Q 10-bit 1080` · `HEVC 高码率(200/250/265M)` · `HDMI 与录制时长` · `Cinema Mode 零锐化零降噪` | **严禁且已物理屏蔽 `5.4K Open Gate` (`0x00EF/0x00F0`)**；250/265M 严格受 **91 MiB 码率池红线**约束（`0x00ED/1058/1059` 强制锁 `<=200M`）。 |
| **2/6 拍照与计算** | `手持高像素 96MP (0x501 8帧 60s)` · `实时电子减光 Live ND2..16` · `延时摄影 AE 优先(最长30s)` · `双原生 ISO 锁定(AUTO/LCG/HCG)` · `机身语言包切换` · `AI 对焦追焦 [实验]` · `LiDAR 跟焦 [实验/未实机]` | 手持高分严格使用原厂 **`0x501` 8 帧防抖路径**，绝不触发会死锁的 `0x502`；DualISO 使用 `LDREX/STREX` 原子改写易失 RAM。带 `[实验]` 标签默认关闭。 |
| **3/6 LUT 与胶片** | `内置/100个SD卡 LUT 槽位` · `按格调绑定 LUT` · `LUT 混合强度(100/75/50/25/0%)` · `Fn/Q键快捷映射` · `流式改写 FMTFAC (HSP转HIF / S5改S5M2 / 实况3s)` · `Spektr [Beta] / 日期画框水印` · `全局格调通用` | 开启 `Spektr [Beta]` 时会触发互斥保护并自动关闭 LUT 烘焙（底部提示条明确提醒）；支持机内直出 JPEG Direct-YCbCr 烘焙并防回放双叠。 |
| **4/6 闪光与预览** | `TTL 预闪降延迟(自适应v4.5/安全单闪/双闪提速)` · `插灯自动 120fps(EVF/DFD)` · `M档连拍降速修复(MBURST v1.4)` · `旧副厂灯兼容` · `Fn2 实时曝光预览` · `开机音与静音/SD WAV` · `自定义菜单背景(MENU_BG.BIN)` | **安全提示：开启高速同步（HSS）前，请先将「TTL 闪光降延迟」切回原厂关闭**，以防过曝。 |
| **5/6 监看与硬件** | `硬件波形图 WFM / 矢量图 VSC` · `波形位置与尺寸(4角+大图)` · `电影监看 HUD(红框/NTC温度/电量/计时)` · `安全框比例引导(2.39/9:16/双框/16:9/4:5)` · `关机一键合幕保护` · `SD 卡功耗盲探修(400/600/800mA)` · `Wi-Fi 维持 UHS-II [实验]` | NTC 传感器直接读取主板/机身 ADC 并换算摄氏度；SD 修复绝不修改禁区 `0x063C1982` 与超频 `SDR104`；合幕带电池 `>=6.8V` 与物理开关校验。 |
| **6/6 系统与诊断** | `控制中心主题配色(青蓝/琥珀/翠绿)` · `回放双 LUT 防过曝修复` · `96MP/CH1 锁帧修` · `重扫 SD 与配置` · `保存 v5 配置退出` · `一键原子回滚恢复原厂` · `运行状态遥测 (Hook/Heap/SD mA)` | **一键恢复原厂** 通过 `mod_hook_rollback_all()` 将所有动态 Patch 字节按原厂快照**逐字节原子还原**并广播 `DCCIMVAC + ICIALLUIS`。 |

---

### 4. 如何退出 / 彻底恢复原厂

| 层级 | 操作方法 | 效果 |
| :--- | :--- | :--- |
| **临时还原所有参数** | 控制中心 第 6 页 → **`恢复原厂全撤回`**（按 `SET`） | RAM 内所有动态 Hook、表格、缓存全部原子恢复为原厂默认状态 |
| **免电脑无损停用模块** | 关机取出 SD 卡，在电脑重命名或删除卡内 `S5_MOD.BIN` | 常驻底座找不到模块，开机 100% 零开销、纯原厂逻辑运行 |
| **刷回官方纯净 V2.90 镜像** | 用 [S5UpdateBypass](https://github.com/LumiMod/s5-update-bypass/releases) 绕过版本检查后，刷回松下官方 `S5___V29.bin` | NAND 闪存 100% 还原出厂比特 |

---

## 二、站在巨人的肩膀上 & 欢迎社区继续开发

本项目（`lumix-s5-all-in-one`）**并非凭空发明**，而是建立在松下逆向社区多年来开源分享、实机踩坑与深度文档之上的集成工程。向以下所有上游项目、原作者和一线测试者致以最诚挚的敬意：

| 上游项目 / 作者 | 核心贡献与本仓库借鉴点 |
| :--- | :--- |
| [**LumiMod/Luminol**](https://github.com/LumiMod/Luminol) | 新一代插件与 SDK 架构、`v_patch.c` 6-Hook 视频扩容与 91 MiB 码率护栏、`Safe-Updater v2.1`（48 保护区 + 23 硬锁分区防变砖校验）、`wfm.c` / `cinhud.c` / `dualiso.c` / `shutoff.c` / `lut17.c` / `spktr.c` / `lidareye.c` 及 DRAM 堆管理 `s5_heap.c` 与 SD 提速分支 (`fix/sd-speed-analysis`) |
| [**LumiMod/Lumix_Tool**](https://github.com/LumiMod/Lumix_Tool) & [**LumiMod/s5-emulator**](https://github.com/LumiMod/s5-emulator) | `postboot2` 真机死机/物理按键 RCA（揭示 `0x06642F5C` 非叶子入口与 **`DCCIMVAC` (`c7,c14,1`) + `ICIALLUIS`** 缓存一致性根因）、`0x06E35100` 声音表、救砖流程及 QEMU 双别名 MMU 仿真器 |
| [**CeciliaSong/Luminol-S5D**](https://github.com/CeciliaSong/Luminol-S5D) | 原生 27 国语言解锁 (`cn_lang` @ `05_postboot1 0x0736368A`)、电子减光 **Live ND (`lvcnd`)**、**手持 96MP `0x501` (`hhrs`)** 实证、以及延时摄影 AE 优先 **(`timelaps`)** |
| [**shejicat/Luminol-FormatFactory**](https://github.com/shejicat/Luminol-FormatFactory) | **机内流式格式工厂 `fmtfac`**（`.HSP->.HIF`、`S5->S5M2 .RW2`、3 秒智能限录 Live Photo）与 **`Luminol-Flash`** MIT 合集 |
| [**zhy-666-6/luminol-lut-binding**](https://github.com/zhy-666-6/luminol-lut-binding) | 按照片格调独立绑定 LUT 与 **0%–100% 混合强度**控制思路 |
| [**huaimin233/DC-S5-Flash-Delay-Fix**](https://github.com/huaimin233/DC-S5-Flash-Delay-Fix) | **TTL 闪光时滞优化 (`ADAPTIVE v4.5` / `SAFE-SINGLE` / `STOCK-OPT`)**、**`FLASH120`** 无撕裂 120fps 自动切换，以及 V2 新集成的 **`MBURST v1.4`**（修复 M 档闪光连拍降速，8 Hook + `0x86378700`） |
| [**huaimin233/Panasonic-S5-flash-with-real-time-preview-**](https://github.com/huaimin233/Panasonic-S5-flash-with-real-time-preview-) | **Fn2 闪光环境光实时预览**双 Hook 状态机（与闪光延迟工具同区共存、互不干涉） |
| [**huaimin233/S5-Custom-Menu-Background**](https://github.com/huaimin233/S5-Custom-Menu-Background) | **`MBG3`** 自定义菜单背景引擎与 4 通道 UI 字体配色重构 |
| [**rileydeacon/s5-unlocker**](https://github.com/rileydeacon/s5-unlocker) | WebUSB RAM 解锁工具与 V2.2.1 `ALL-I 13 档`、`CinemaScope`、`True24p`、`10-bit S&Q`、`1080p Live HDMI` 参数表与风险格式隔离清单 |
| [**John Druzbik**](https://github.com/williamwu1234/S5-reverse-engineering-core) & **williamwu1234** | V-Log **Cinema Mode** 12 半字零锐化/零降噪研究与 MC801 V2.90 逆向工程基线文档 |
| [**yis2014/Lumix_Tool (`feat/af-boost-streaming`)**](https://github.com/yis2014/Lumix_Tool) | CEVA-XM4 `hm_d_nw` AI 追焦流式增强实验研究 |
| [**LumiMod/s5-update-bypass**](https://github.com/LumiMod/s5-update-bypass) & **lumix-s5-v29-firmware** | `Mode-A` 引导底座、`pb3_stub.c`、Direct-YCbCr JPEG 烘焙核心、AES-5 加解密工具与 USB 跳签器 |
| [**qh7574/lumix-gen1-fw-key-guide**](https://github.com/qh7574/lumix-gen1-fw-key-guide) · [**ybh8341**](https://github.com/ybh8341/lumix-s5-v29-firmware) · [**a2972693369-cloud**](https://github.com/a2972693369-cloud/lumix-sync-modded) · [**lhsheung/LUMIX-LUT-Manager**](https://github.com/lhsheung/LUMIX-LUT-Manager) | 松下一代机 AES-5 密钥/容器结构文档化、开源存档、移动端 LUT/Otg 生态、桌面 LUT 管理工具及所有参与逆向测试的社区开发者 |

### 🤝 欢迎社区继续开发与提交 PR！

如果你熟悉 ARMv7-A Thumb-2、逆向工程、OpenVG/UI 动效、或者拥有 S5 实机测试条件，非常欢迎继续扩展：
1. 开发新模块时请参考 `mod/mod_hook.h`（自动接入 `MOD_ID_*` 原子快照与「一键恢复原厂」）与 `mod/mod_mem.h` 的地址红线守护 `mod_addr_is_redline()`。
2. 所有物理/功能提交前，请务必运行完整离线门禁：`tests/test_static_guards.py`、`tools/test_boot_integrity.py`、以及 Docker `s5-qemu:alpine` 中的 5 套 QEMU 测试和 Unicorn 测试。
3. 非常欢迎补充真机实拍反馈（日志、兼容性列表、LUT 推荐、以及 `[实验]` 模块的实机调优参数）。

---

## 三、技术架构、安全红线与构建验证细节

### 1. Mode-A V2 内存版图（`03_program.bin` 尾空洞 + 热加载）

```text
  0x06280000 .. 0x064759BE   [NAND 100% 原厂未修改] 异常向量、早启动、驱动与通道 4 门禁
  0x06642F5C                 [常驻 Hook] 非叶子实体按键入口 (bl 0x066BFD22 -> ldr_phys_key_hook)
  0x064759BE / 0x064759C6    [常驻 Hook] Raw Input / Soft Key
  0x066BEEA6 / 0x068596AE    [常驻 Hook] UI Event 接管 / 设置菜单 (0x01B5 控制中心)
  0x0686A074 / 0x066AE7C4    [常驻 Hook] Fn->LUT 快捷 / LiveView LUT Gate / eglSwapBuffers (0x064C3CDA)
  -----------------------------------------------------------------------------------------
  0x070F8000 .. 0x070FBFFF   [16 KB] 常驻 s5_loader.c (ABI v3, DCCIMVAC + ICIALLUIS, 零 VFP)
  0x070FC000 .. 0x070FCFFF   [ 4 KB] S5ModTable (+0x00..0x3F) + S5LoaderTelem (+0x50) + DMA 缓冲 (+0x400)
  0x07100000 .. 0x071FFFFF   [ 1 MB] SD 卡热加载 S5_MOD.BIN (V2 实占 94.7 KB + 43.3 KB BSS = 138 KB)
  0x07200000 .. 0x07203FFF   [16 KB] CcState 128B + 100 LUT 列表 + DMA I/O + 0xBEEF + S5BootGuard @ 0x07203000 + HeapSentinel @ 0x07203040
  -----------------------------------------------------------------------------------------
  0x86370000 .. 0x86377FFF   Fn2 闪光实时预览专用洞
  0x86378000 .. 0x863786FF   TTL ADAPTIVE v4.5 + STUB + FLASH120 专用洞
  0x86378700 .. 0x863788FF   MBURST v1.4 (512B 专用洞，8 Hook，零冲突)
  0x879F7900 (07_postboot3)  pb3_stub (Direct-YCbCr JPEG 烘焙入口)
```

### 2. V2 安全红线与防变砖底座升级

1. **物理按键路径与缓存一致性修复**：
   - 修复 V1 仅做 D-Cache Clean (`c7,c10,1`) 导致的多核 L1/L2 陈旧指令卡死问题：V2 在 `loader/s5_loader.c` 与 `mod/mod_mem.h` 全线启用 **`DCCIMVAC (c7,c14,1)` + `ICIALLUIS` + `ICIALLU` + `BPIALL` + `dsb sy` + `isb`**。
   - 新增非叶子物理按键触发点 `0x06642F5C`（避开禁止修改的叶子小栈函数 `0x066BFD22`）。
2. **连续重启熔断器（`S5BootGuard` @ `0x07203000`）**：连续 2 次对同一 `CRC32` 的 `S5_MOD.BIN` 入口未正常返回即自动切入 **Safe Mode (`load_err = 5`)**，完全旁路模块加载直回原厂逻辑。
3. **Safe-Updater v2.1 同口径强校验（`tools/boot_integrity_policy.json`）**：覆盖 `loader1~3`、`03_program.bin` 全 **54 个非重叠安全保护子区间**（完全覆盖官方/Luminol 48 大关键代码数据区）、**23 个硬锁分区**（`BOOT` / `HW_CAL` / `HW_MCU` / `PERSIST_DB`）、**9 个分区头魔数**（LOAD / FDL Font / zImage / SquashFS / CDNN），并强制拦截 `0x0681E9DE == 0xE009` 死循环 Bug。
4. **运行时地址与功能红线**：
   - **禁止列表**：`0x063C1982`（SD UHS-II 物理层）、`0x066BFD22`（物理按键叶子）、`0x00EF/0x00F0`（5.4K Open Gate）、`0x502`（16帧高分死锁路径）、`SDR104 200MHz` 超频、`[0x0F000000, 0x0F2F0000)` 音频池越界、`[30] rootfs1` / `DEVKIT_NET` 均被代码与测试双重封死。

### 3. 本机复现构建与全量验证结果

```bash
# 1. 创建独立 Python 虚拟环境并安装依赖 (macOS / Linux)
python3 -m venv .venv
.venv/bin/python -m pip install capstone unicorn pillow pycryptodome

# 2. 解包官方 V2.90 固件并一键编译打包 (需自备 official/S5___V29.bin 与 tools/panasonic-aes5)
.venv/bin/python tools/unpack_official.py
.venv/bin/python tools/build_all.py

# 3. 运行静态红线 + Boot 完整性 + Unicorn 离线验证
.venv/bin/python tests/test_static_guards.py
.venv/bin/python tools/test_boot_integrity.py -v
.venv/bin/python tests/test_ttl_unicorn.py
.venv/bin/python tests/test_fn2_unicorn.py

# 4. 运行 5 套 Docker QEMU ARMv7-A 全链仿真验证与截图生成
docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine sh -c \
  "python3 tests/test_video_qemu.py && python3 tests/test_control_center_qemu.py && \
   python3 tests/test_menu_bg_qemu.py && python3 tests/test_v2_modules_qemu.py && \
   python3 tests/test_full_coexistence_qemu.py && python3 tools/capture_emulator_ui.py --capture"
.venv/bin/python tools/capture_emulator_ui.py --render
.venv/bin/python tools/gen_verification_summary.py
```

**当前已验证汇总（`reports/verification_summary.json` -> `all_passed: true`）：**

| 验证套件 | 覆盖内容 | 结果 |
| :--- | :--- | :--- |
| `static_guards` | 固件原厂字节指纹、10+ 模块调用点、Cave 边界与 V2 扩展桩校验 | **86/86 + 9/9 PASS** |
| `test_boot_integrity` & `verify_boot_integrity` | 错误注入拒绝 + 双容器（Stock-ECDSA / Perm-ECDSA）3 Loader + 54 程序区 + 23 硬锁区 + 9 魔数 | **7/7 + PASS** |
| `video_qemu` | 4 档+True24p+HDMI、原厂 `0x064629B2`/`0x06825296` 校验与回滚 | **5/5 Checks (8 QID evals)** |
| `control_center_qemu` | 0x068596AE/0x0686A074、100 SD `.cube`、JPEG 烘焙、`VG_SCISSORING=0x1131`、v5 配置冷启动 | **9/9 Checks PASS** |
| `menu_bg_qemu` | `MBG3` 引擎、4 通道颜色与热重启恢复 | **4/4 Checks PASS** |
| `v2_modules_qemu` | `0x06642F5C` 触发、2 次故障熔断 Safe Mode、V2 全模块开关/互斥/CAS/红线/Reset-All | **8/8 Checks PASS** |
| `full_coexistence_qemu` | 全部核心模块同机激活零冲突 + `Reset All` 逐比特快照级回滚 | **10/10 Checks PASS** |
| `ttl_flash120_unicorn` & `fn2_preview_unicorn` | `ADAPTIVE v4.5`、`FLASH120`、`MBURST` 基础 + Fn2 状态机与 ISO 护栏 | **20/20 + 21/21 PASS** |
