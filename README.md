[中文](README.md) | [English](README.en.md) | [实机测试清单](docs/REAL_CAMERA_TEST_GUIDE.md) | [开发交接 (HANDOFF)](HANDOFF.md)

# Panasonic Lumix DC-S5 (FW V2.9) 全功能开源整合固件 (Mode-A)

> [!CAUTION]
> **⚠️ 免责声明与变砖风险警告（刷机前必读）**
> 1. **法律与保修声明**：本项目为面向个人自有设备的纯开源学习与工程整合成果，与 **Panasonic（松下）无任何关联**。非官方固件修改、服务模式写内存及绕过签名校验将导致**官方保修失效、系统异常甚至永久损坏（变砖）风险**；本仓库按“现状 (`AS IS`)”提供，不作任何明示或暗示担保，**刷机及使用的一切后果均由操作者自行承担**。
> 2. **严格适用机型**：**仅限一代 Panasonic Lumix DC-S5 (`MC801` / `pvc03v`) 且机身当前已升级至官方 `FW V2.9`**！**严禁**刷入 S5II / S5IIX / S5D / S1 / S1H 或低于 V2.9 / 来源不明的系统，否则极大概率直接变砖。
> 3. **实机测试状态诚实披露（底座已真机上机，`S5_MOD.BIN` 待续测）**：全部底座与 `S5_MOD.BIN` 已通过 **10 个离线验证套件**（静态守卫、双底座 Boot 完整性、QEMU ARMv7-A 双别名仿真与 Unicorn CPU 指令仿真，见第八章）。在实机 DC-S5 (V2.9) 上，**极薄 Mode-A NAND 底座已完成实机刷入与开机验证**（设置菜单成功出现「控制中心」，版本显示仍为 `2.9` 属正常设计），**`S5_MOD.BIN` 实机热加载联调尚待下轮排查（见 [HANDOFF.md](HANDOFF.md)）**。首次上机仍请按 [实机分级测试清单](docs/REAL_CAMERA_TEST_GUIDE.md) 的 **Phase 1（纯底座不含 `S5_MOD.BIN`）** 起步！
> 4. **不可绕过的硬件边界（不要被“永不变砖”误导）**：
>    - 即使与官方对比 `00..02_loader1..3.bin` 保持 0 字节差异，**松下原厂固件更新器写入时仍可能擦写重刷包内 `loader1/2/3`**；一旦在写入阶段**断电、拔卡、拔电池或强行关机，依然可能永久变砖**。
>    - 共享版本检查 `0x06867D12` 保持原厂未改；刷成 `V3.0` 版本号后，常规菜单不会直接允许退回同版或低版本 `V2.9` 原厂包，需要恢复通道或绕过工具配合。
>    - 通道 4 恢复入口与主体位于 `03_program` 而非独立掩膜 ROM，仍依赖基本引导、供电与 Flash 完好。
> 5. **拍摄安全（HSS 过曝警告）**：使用高速同步 (**HSS**) 闪光摄影时，**必须**先将控制中心 `第 7 项（TTL 闪光延迟优化）` 切回 **`原厂关闭`**，否则单预闪/自适应逻辑将导致严重过曝！

---

## 一、使用教程与快速上手（User Guide）

### 1.1 准备文件与选择哪个刷机包？

构建产物位于本仓库 `dist/` 目录（请对比 `dist/SHA256SUMS.txt` 校验完整性）：

| SD 卡文件位置 | 源文件 / 说明 | 适用推荐 |
|---|---|---|
| `A:\S5___V30.bin` | 将 **`dist/S5___V30_stock_ecdsa.bin`** 重命名为 `S5___V30.bin` | ⭐ **强烈推荐首次与日常使用**：`3/3` Bootloader + `15/15` 受保护区与官方 V2.9 **0 字节差异** |
| *(或二选一)* `A:\S5___V30.bin` | `dist/S5___V30.bin`（`--permanent-ecdsa` 版） | 仅在你需要永久保持 ECDSA 签名绕过（`0x068C704E` 2 字节补丁）以便日后直接机内刷未签改包时选用；**切勿与上一版本混用或同时拷入** |
| `A:\S5_MOD.BIN` | `dist/S5_MOD.BIN` (`62,156 B`) | **核心功能模块**（全部 8 大功能都在此文件里；拔掉它即回到原厂运行时状态） |
| *(可选)* `A:\LUT\` | `A:\LUT\LIST.TXT` + `*.cube` / `*.vlt` | 最多支持 **100 个 3D LUT**；无 `LIST.TXT` 时自动探测 `001.CUBE` / `001.VLT` .. `100.CUBE` |
| *(可选)* `A:\MENU_BG.BIN` | 由 `tools/make_menu_bg.py` 生成 | `MBG3` 自定义菜单背景图 + 4 通道菜单字体/图标调色 |
| *(可选)* `A:\SOUNDS\00.wav .. 27.wav` | 44.1kHz / 单声道 / 16-bit LE PCM `.wav` | 自定义对焦/操作提示音（总大小限制 `<= 3 MiB`） |

> 💡 **测试技巧**：首次刷机验证时，建议**先只放 `A:\S5___V30.bin` 刷底座并开机确认正常**（即 [实机测试清单](docs/REAL_CAMERA_TEST_GUIDE.md) Phase 1），删除 `S5___V30.bin` 后再放入 `A:\S5_MOD.BIN` 逐步体验全部功能！

---

### 1.2 刷入底座步骤（配合 `S5UpdateBypass v0.1.3`）

1. **检查基础固件与供电**：开机确认机身菜单 `设置 → 其他 → 版本显示` 为 **`2.9`**；电池电量 **> 70%**（建议满电）；准备好已按相机格式化、可稳定读写的卡槽 1 (`A:\`) SD 卡。
2. **放入固件**：将 `S5___V30_stock_ecdsa.bin`（改名为 `S5___V30.bin`）与 *(阶段 2 再放或一同放入)* `S5_MOD.BIN` 复制到 SD 卡**根目录**，安全弹出后插入相机卡槽 1。
3. **进入临时 USB 服务模式 (`04DA:2370`)**：
   - 将相机**关机**；
   - **右肩模式转盘拨到 `P` 档**、**左肩驱动模式拨盘拨到 `单拍 (Single)`**；
   - **同时按住 `PLAY（回放）+ AF ON` 键**打开电源开关，随后用 USB-C 线连接电脑。
   - *(Windows 用户若提示无驱动：请使用 [Zadig](https://github.com/pbatard/libwdi/wiki/Zadig) 确认仅选中设备 ID **`04DA:2370`** 并安装 `WinUSB`，切勿改写键盘/鼠标/读卡器驱动。)*
4. **临时关闭更新验签**：
   - 运行 [**S5UpdateBypass v0.1.3**](https://github.com/LumiMod/s5-update-bypass/releases/tag/v0.1.3)，点击「连接相机」；
   - 核对回读状态显示 `layout = V2.9`、`code = 0xD021`、`switch = 0x0000`（若出现 `unknown` 或报错请**立即中止**）；
   - 保留默认 **`full` / 全部跳过（固件开关）**，点击「关闭验签并解除服务锁」，等待设置与完整半字回读成功。
5. **⚠️ 实机重要经验：不要关机重启！断开拔线后直接更新（同会话内执行）**：
   - 实机验证（通过 `S5UpdateBypass` 重连回读证实）：在部分 DC-S5 机身上，即使保留电池用电源开关关机再开机，也会重载 `03_program.bin` 并把内存里的 `0x8631801A` 清回 `0x0000`（导致随后的更新在 2~3 秒内因 ECDSA 验签失败退出并提示「关闭相机，再重新启动」）。
   - **正确做法**：在工具里点 **「断开」** → **拔掉 USB 数据线** → **绝对不要关机或重启，也不要拔电池**，直接在当前会话里按机身 **`MENU` → 设置 → 其他 → 版本显示 → 固件更新**。因为第 4 步 `full` 模式已经同时清除了服务模式菜单锁 (`0x88AA0DE4 = 0`)，「固件更新」可直接点击并保持 `0x8631801A = 1` 存活。
6. **执行机身固件更新**：
   - 确认升级至 **`V3.0`**；写入期间约 2–3 分钟，**绝不触碰电源、SD 卡或电池**，也不得按固定时间估算强行中断，静待相机自动完成重启（刷完后 `版本显示` 仍显示 **`2.9`** 属于预期行为，因为 `0x063B0000`/`0x063181E2` 保持原厂字段）。
   - *(如你极少数机身确实在当前会话内菜单仍置灰无法直接点「固件更新」，再尝试「保留电池电源开关关机再开机后重连 `S5UpdateBypass` 验证 `switch` 是否仍为 `0x0001`」)。*
7. **清理安装包**：确认能正常开机后，**从 SD 卡删掉 `A:\S5___V30.bin`**（保留 `A:\S5_MOD.BIN` 即可，避免每次开机或进版本界面重复识别安装包）。

---

### 1.3 日常操作与控制中心功能详表 (2 页 × 7 项 = 14 项)

- **打开完整控制中心**：相机 **`设置 (Setup)` 菜单末尾 → `控制中心` (`ControlCenter`)**（原"像素更新"入口已重定向）。
- **控制中心按键**：`上 / 下` 移动光标与自动跨页 (`[1/2] <-> [2/2]`)，`左 / 右` 切换选项，`SET / 确认` 快速切换或确认，**`回放 / Q`** 退出面板。
- **底部快捷 LUT 条（S5II 风格）**：当第 1 项设为 `Fn: 实时选LUT`（默认）时，按下机背 Fn 键映射的原 **`LUT 选择`** 即可直接在画面底部横向滚动切换所有内置 + SD LUT（`左/右` 单步，`上/下` 跨 10 个跳转）。

#### 第 1 页 `[1/2]`：LUT、视频扩容、Cinema Mode 与音效
| # | 菜单项目 | 状态与选项 | 详细使用说明 |
|---|---|---|---|
| 0 | `实时 LUT 槽位` | `关闭 (纯V-Log)` / `机内 1..4` / `SD01..SD100` | 加载 `A:\LUT\LIST.TXT` 中最多 100 个 `.cube`/`.vlt`（支持中文文件名，建议文件短名；无 `LIST.TXT` 时自动搜 `001..100`）；**Live View 实时预览与 JPEG 直出同步生效** |
| 1 | `LUT 快捷键` | `关闭 (原厂)` / `Fn: 实时选LUT` / `Fn: 打开面板` | 绑定机身 **`Fn -> LUT 选择`** 按钮的行为 |
| 2 | `LUT 格调与防双叠` | `全格调+防双叠` / `仅V-Log+防双叠` / `仅V-Log(原回放)` | 控制 3D LUT 是否作用于全部照片格调（而不限于 V-Log），并在回放查看直出 LUT 照片时修复 `0x866AE770` **防止 View Assist 二次叠加变暗/偏色** |
| 3 | `6K/5.9K扩容+不限时` | `已开启 (4档置顶)` / `原厂关闭` | 将 **4 档实机稳定 6K/5.9K** 置于 `MOV` 视频规格菜单**最顶部**，保留全部 17 NTSC + 11 PAL 原厂档位；同时移除录像时间限制 (`0x868261B6`) 并解锁 **Live HDMI 输出** |
| 4 | `Cinema Mode 零处理` | `开启 (真0处理)` / `关闭` | 开启后在 **V-Log 滑块设 `0.0`** 时彻底关闭机内锐化、2D 降噪与硬件 3D 时域降噪 (`yctdnr`)；将滑块调到 `+0.5..+10.0` 仍走原厂算法 |
| 5 | `相机提示音模式` | `原厂提示音` / `静音对焦音` / `SD自定义音效` | 支持静音对焦提示音，或加载 `A:\SOUNDS\00.wav .. 27.wav` 替换系统音效 |
| 6 | `菜单主题配色` | `青蓝` / `琥珀` / `翠绿` | 切换控制中心与底部 LUT 条高亮主色 |

#### 第 2 页 `[2/2]`：TTL 闪光延迟优化、Fn2 预览与菜单壁纸
| # | 菜单项目 | 状态与选项 | 详细使用说明 |
|---|---|---|---|
| 7 | `TTL 闪光延迟优化` | `原厂关闭` / `自适应 v4.5` / `稳妥单闪` / `双闪提速` | 将原厂约 `165–185ms` TTL 预闪延迟压缩至 **`~19–35ms` (`自适应 v4.5`)** 或 `~45–59ms` (`稳妥单闪`) / `~80–95ms` (`双闪提速`)。⚠️ **开 HSS 高速同步时务必切回 `原厂关闭`** |
| 8 | `插灯自动 120fps` | `关闭 (60p)` / `EVF 120fps` / `DFD 120fps` | 热靴检测到闪光灯开启时自动将预快门取景切为 120fps，关灯或拔灯自动回落 60fps |
| 9 | `旧副厂灯兼容模式` | `标准 (自动跳闪)` / `开启 (无跳闪)` | 若第三方引闪器不回传灯头跳闪角信息，开启此项关闭 `bounce_report` 避免自适应误判 |
| 10 | `Fn2 闪光实时预览` | `关闭` / `开启 Fn2 预览` | 需预设机身 **`Fn2 = OFF` 且 `始终显示预览 = ON`**，在 **M 档 + 强制闪光** 下按 Fn2 开关现场环境光实时曝光预览；半按/全按快门瞬间自动恢复并稳定发布闪光命令 |
| 11 | `自定义菜单背景` | `关闭` / `已加载背景+配色` | 加载 `A:\MENU_BG.BIN` (`MBG3`) 自定义菜单壁纸及 4 通道字体/图标色板，支持不拔电池开关机热重启自愈 |
| 12 | `恢复默认 / 全部关闭` | `[重置全关]` | 在运行时**逐字节回滚**全部内存钩子、代码洞与功能开关至 100% 原厂状态 |
| 13 | `保存配置并退出` | `[保存退出]` | 将第 1–2 页所有设置写入 **`A:\S5_CC.CFG`**（80 B v4 格式，向下兼容 v1/v3）并在开机首键时自动加载 |

---

### 1.4 配套工具：制作自定义背景 (`MENU_BG.BIN`) 与音效

#### 生成自定义菜单背景与文字配色 (`tools/make_menu_bg.py`)
```bash
.venv/bin/python tools/make_menu_bg.py \
  --input your_wallpaper.png \
  --out dist/MENU_BG.BIN \
  --cat-icon "#FFFFFF" \
  --sub-icon "#DCDCDC" \
  --title-text "#FFFFFF" \
  --list-text "#EAEAEA"
```
生成后复制到 `A:\MENU_BG.BIN`，在控制中心第 2 页开启第 11 项即可。

#### 自定义音效 (`A:\SOUNDS\00.wav .. 27.wav`)
将严格匹配 **`44100 Hz`、`1ch`（单声道）、`16-bit LE` PCM** 的 `.wav` 放入 `A:\SOUNDS\`（编号 `00.wav..27.wav` 对应 `0x06E35100` 声音表，全部分配空间上限 `3 MiB`）。

---

### 1.5 四级救砖与退出方法（含真实限制说明）

| 等级 | 触发场景 | 操作方法与真实边界 |
|---|---|---|
| **Tier 1** | 某个扩展功能异常/黑屏/兼容性问题 | **直接拔出 SD 卡并重启相机**：底座找不到 `A:\S5_MOD.BIN` 会完全跳过所有模块加载，恢复 100% 原厂运行时行为 *(注意：NAND 中的底座与 hooks 仍存在)* |
| **Tier 2** | 某项开关存死导致开机自动生效 | 删除或重命名 SD 卡 `A:\S5_CC.CFG`，或进控制中心执行第 12 项 `[重置全关]` |
| **Tier 3** | 想彻底刷回 100% 纯原厂 V2.9 | 使用 [S5UpdateBypass v0.1.3](https://github.com/LumiMod/s5-update-bypass/releases/tag/v0.1.3) 或参考 [Lumix_Tool](https://github.com/LumiMod/Lumix_Tool) / `tools/recover.py` 指导在版本检查绕过后刷回官方 `S5___V29.bin` *(因 `0x06867D12` 保持原厂，普通菜单不直接允许 V3.0 降回 V2.9)* |
| **Tier 4** | USB 服务模式 (`04DA:2370`) 诊断与紧急救援 | 参考 `tools/recover.py` 与 `tools/s5svc.py` 通过服务通道检查状态；**依赖供电与通道 4 所在 `program` 区未物理损坏** |

---

## 二、开源整合声明与已核验上游致谢清单

> ⚠️ **开源贡献说明**：本项目**不是原创底层逆向**，所有底层固件指针、密钥加解密工具链、闪光优化算法、实时预览双 Hook、菜单背景渲染器、Cinema Mode、Direct-YCbCr LUT 烘焙及 QEMU 仿真体系均来自社区开源先驱。下文全部 URL 均已通过本机 `curl` HTTP-200 实测核验：

| 上游开源仓库（点击访问） | 原作者 | 在本项目中的对应贡献 |
|---|---|---|
| [LumiMod/lumix-s5-v29-firmware](https://github.com/LumiMod/lumix-s5-v29-firmware) | `LumiMod` | Mode-A `s5_loader.c` + `pb3_stub.c`、控制中心 UI 框架、SD LUT + Direct-YCbCr JPEG (`hook.c`)、S5II 底部 LUT 条、`0x866AE770` 防双叠、Live HDMI、`pack_firmware.py` 与随库工具 `panasonic-aes5` |
| [LumiMod/s5-update-bypass](https://github.com/LumiMod/s5-update-bypass) | `LumiMod` | `S5UpdateBypass v0.1.3` USB 临时跳签 + 服务锁 (`0x88AA0DE4`) 清除工具 |
| [LumiMod/Lumix_Tool](https://github.com/LumiMod/Lumix_Tool) | `LumiMod` | 自定义音效表 (`0x06E35100`)、`recover.py` / `s5svc.py` 工具链与四级救砖研究 |
| [LumiMod/s5-emulator](https://github.com/LumiMod/s5-emulator) | `LumiMod` | QEMU ARMv7-A 双别名 MMU (`0x8xxxxxxx <-> 0x0xxxxxxx`) 固件离线仿真架构 |
| [williamwu1234/S5-reverse-engineering-core](https://github.com/williamwu1234/S5-reverse-engineering-core) | `williamwu1234` | DC-S5 V2.9 官方 SHA-256 基线、固件符号逆向文档、Cinema Mode (`John Druzbik` 等) 与 S1H WFM 研究 |
| [rileydeacon/s5-unlocker](https://github.com/rileydeacon/s5-unlocker) | `rileydeacon` | Top-of-menu 视频扩展 UI/WL 数组 (`0x00ED/F4/F1/F3`)、Cinema Mode 整理与不稳定模式排查清单 |
| [huaimin233/DC-S5-Flash-Delay-Fix](https://github.com/huaimin233/DC-S5-Flash-Delay-Fix) | `huaimin233` | TTL 闪光快门时滞优化 (`ADAPTIVE v4.5` / `SAFE-SINGLE` / `STOCK-OPT`) 与 `FLASH120` 自动 120fps |
| [huaimin233/Panasonic-S5-flash-with-real-time-preview-](https://github.com/huaimin233/Panasonic-S5-flash-with-real-time-preview-) | `huaimin233` | Fn2 闪光环境光实时预览双 Hook 状态机 (`0x86370000` + `0x86373D00`) |
| [huaimin233/S5-Custom-Menu-Background](https://github.com/huaimin233/S5-Custom-Menu-Background) | `huaimin233` | `MBG3` 自定义菜单背景渲染引擎 + 热重启自愈哨兵 + 4 通道界面字体配色 |
| [yis2014/Lumix_S5](https://github.com/yis2014/Lumix_S5) | `yis2014` | DC-S5 固件研究整理与整合参考 |
| [Siegfried82/s5-qemu-research](https://github.com/Siegfried82/s5-qemu-research) | `Siegfried82` | S5 QEMU 启动与外设模拟早期研究 |

---

## 三、技术细节、架构设计与完整验证数据

### 3.1 为什么坚持 Mode-A 运行时注入，而不在 NAND 中写静态大补丁？

1. **绕开受保护启动区 `[0x06280000, 0x064759BE)`**：反汇编 `0x06462A1A` 确认视频 MOV 白名单指针 `VID_PTR_NTSC_WL (0x06462C34)` 与 `VID_PTR_PAL_WL (0x06462C40)` **正落在 `verify_boot_integrity.py` 的第一段受保护区间内**。将其移入 `S5_MOD.BIN` 在 DRAM 动态改写，使得 `03_program.bin` 在该区域保持 100% 原厂。详见 [reports/coldboot_video_analysis.md](reports/coldboot_video_analysis.md)。
2. **27 个容器分区仅改 3 个 (`program`, `postboot3`, `osdover`)**：
   - `00..02_loader1..3` 与 `05_postboot1` 等共 **24/27 个容器分区与官方 V2.9 字节完全一致**。
   - `03_program.bin` 写入区仅为：头部 7 个 `>= 0x064759BE` Hook（`0x064759BE`, `0x064759C6`, `0x064C3CDA`, `0x066AE7C4`, `0x066BEEA6`, `0x068596AE`, `0x0686A074`）、2 处 UI 版本显示门控（`0x0681E9A2`, `0x0681E9DE`）、以及尾部全 `0xFF` 空洞 `0x070F8000` (`s5_loader.c`, `1,424 B`)、`0x070FC000` (`S5ModTable` v2)、`0x07200000` (`CcState` 零区)。（`--permanent-ecdsa` 仅追加 `0x068C704E: 21d0 -> 23e0` 共 2B）。
   - `07_postboot3.bin` 仅在 `0x877537A2` (`off=0x4C7A2`) 改 4B `BL 0x879F7900` 并在 `0x879F7900` (`off=0x2F0900`) 写入 `80 B` 的 `pb3_stub.c`。
   - `20_osdover.bin` 仅等长替换 UTF-16LE：`off=0x551654` (`Pixel Refresh` -> `ControlCenter`) 与 `off=0x876436` (`像素更新` -> `控制中心`)。

### 3.2 视频规格开放范围与明确排除名单

| 制式 | QID | 规格 | ROM 40B 描述符 | 原厂菜单位置 |
|---|---|---|---|---|
| **NTSC** | `0x00ED` (`0x80ED`) | **6K Open Gate (`5952×3968`, 3:2) 23.98p** 10-bit 4:2:0 H.265 200M | `0x070C6F50` | 置顶第 1 项（下保留 17 档原厂） |
| **NTSC** | `0x00F4` (`0x80F4`) | **5.9K (`5888×3312`, 16:9) 29.97p** 10-bit 4:2:0 H.265 200M | `0x070C7040` | 置顶第 2 项 |
| **NTSC** | `0x00F1` (`0x80F1`) | **5.9K (`5888×3312`, 16:9) 23.98p** 10-bit 4:2:0 H.265 200M | `0x070C6FF0` | 置顶第 3 项 |
| **PAL** | `0x00F3` (`0x80F3`) | **5.9K (`5888×3312`, 16:9) 25.00p** 10-bit 4:2:0 H.265 200M | `0x070C7068` | 置顶第 1 项（下保留 11 档原厂） |

- **明确排除不纳入列表的危险/未成熟模式**：`0x00B7`、5 个 ALL-Intra 候选、`0x00EF` / `0x00F0` / `0x00EE` / `0x00F2`（上游已知录制停滞或未完成稳定性证明），以及 **S1H 硬件波形图 (`AVIO_SetWfm` @ `0x0678DA82`)**（反汇编证实需 5 参 + 信号量 `#0x0C` + 私有结构体，详情见 [HANDOFF.md](HANDOFF.md)）。
- **冷启动 `0x00ED` 注意**：如带 `S5_MOD.BIN` 在 `6K OG (0x00ED)` 关机，下次开机只需按任一实体键触发热加载即可刷新 `LIVE_UI_BASE (0x08A6836C)`；建议拔卡前切回原厂 4K。

### 3.3 防冲突内存地图与关键修复

- **OpenVG `VG_SCISSORING` 修复**：对 `0x064DD40C`/`0x064DD4F0` 反汇编证实正确常量为 `0x1131`（旧版误用的 `0x1102` 实际为 `VG_IMAGE_QUALITY`），已修复并在 QEMU 控制中心测试中对 `vgGeti`/`vgSeti` 实测捕获。
- **零碰撞 RAM 分区**：
  - TTL / FLASH120 / Fn2 代码洞严格分置在 `0x86370000` (Fn2 516B)、`0x86373900` (Fn2 Trace 16B)、`0x86373D00` (Fn2 Sett 212B)、`0x86378000` (TTL 16B)、`0x86378400` (FLASH120 256B)、`0x86378500` (TTL ADAPTIVE 512B)。
  - `Fn2 settings hook (0x86805A4C, 4B)` 与 `FLASH120 hook (0x86805A5E, 4B)` 各自独立且采用 `0xE001` / `0xE000` 原子跳桩写法。
  - 自定义音效 DMA 暂存区严格限制在 `[0x0F000000, 0x0F2F0000)`，与 `Fn2` 状态区 `0x8F301014` (`0x0F301014`) 彻底隔离。
  - `MBG3` 引擎区与配置位于 `0x8726102E..0x87266C7F`（全 `0xFF` 原厂尾部）、资产Staging 在 `0x87C10000..0x87CBFFFF`、运行时 6 处单半字 Hook 作用于 `05_postboot1` RAM、`pal[421]` 哨兵位于 `0x0B37430C`。
  - 完整地址图与开发约定见 [HANDOFF.md](HANDOFF.md)。

---

### 3.4 开发者一键构建与全项仿真验证 (Human & Agent Build Guide)

- **Clang + LLD**：`clang --target=armv7-none-eabi`（必须包含 `-mno-movt -mfpu=none -mfloat-abi=soft -fno-vectorize -fno-slp-vectorize`）。
- **AES-5 加解密工具**：从 [LumiMod/lumix-s5-v29-firmware](https://github.com/LumiMod/lumix-s5-v29-firmware) 的 `tools/panasonic-aes5` 获取（本地构建时置于 `tools/panasonic-aes5`，已从 Git 忽略）。
- **Python 依赖 + Docker**：`.venv` 含 `capstone`、`unicorn`、`pillow`、`pycryptodome`；Docker 镜像 `s5-qemu:alpine` 内置 `qemu-system-arm 11.0.3`。

```bash
# 1. 解包官方 S5___V29.bin 与完整构建双底座 + S5_MOD.BIN
.venv/bin/python tools/unpack_official.py
.venv/bin/python tools/build_all.py

# 2. 静态守卫、单元测试与 Boot 完整性校验
.venv/bin/python tests/test_static_guards.py
PYTHONPATH=tools .venv/bin/python -m unittest -v tools/test_boot_integrity.py
.venv/bin/python tools/verify_boot_integrity.py --candidate dist/S5___V30_stock_ecdsa.bin --official-bin work/official/S5___V29.bin --report reports/boot_integrity_stock_ecdsa.json
.venv/bin/python tools/verify_boot_integrity.py --candidate dist/S5___V30.bin --official-bin work/official/S5___V29.bin --permanent-ecdsa --report reports/boot_integrity_permanent_ecdsa.json

# 3. QEMU ARMv7-A 仿真 (单模块 + 全模块共存/容错/冷启动/bit-exact回滚) + Unicorn 指令仿真
docker run --rm -v "$PWD:/ws" -w /ws s5-qemu:alpine python3 tests/test_video_qemu.py
docker run --rm -v "$PWD:/ws" -w /ws s5-qemu:alpine python3 tests/test_control_center_qemu.py
docker run --rm -v "$PWD:/ws" -w /ws s5-qemu:alpine python3 tests/test_menu_bg_qemu.py
docker run --rm -v "$PWD:/ws" -w /ws s5-qemu:alpine python3 tests/test_full_coexistence_qemu.py
.venv/bin/python tests/test_ttl_unicorn.py
.venv/bin/python tests/test_fn2_unicorn.py

# 4. 生成总校验摘要
.venv/bin/python tools/gen_verification_summary.py
```

---

### 3.5 实测构建指纹 (`dist/SHA256SUMS.txt`) 与 10 项全通过报告

| 产物文件名 | 大小 (`Bytes`) | SHA-256 |
|---|---|---|
| `dist/S5___V30.bin` | `90,238,464` | `bedcbd46cde181ff3202e61162e82128b5c8bdbb995e7a3c4d6cc1582b76d1e5` |
| `dist/S5___V30_stock_ecdsa.bin` | `90,238,464` | `4acd137c2f64e3a015c4d400944e259285280a53ad485d89a5ba569301fabdd7` |
| `dist/S5_MOD.BIN` | `62,156` | `bdc8e9bae1faa1c7ce8132a1fdaa1824dfc55a837b04d96fb0d3a0cab4bd41e5` |
| `dist/MENU_BG.BIN` (示例壁纸) | `10,544` | `a4db862e69c3a3a9395f55fbdca30971f3346471e0ecdd3d86d0fd2aa23822df` |

| 验证套件 | 覆盖内容 | 实测结果 | 详细报告 |
|---|---|---|---|
| 静态守卫与代码洞 | 70 处固件原厂字节守卫 + 9 个代码洞 | **70/70 & 9/9 PASS** | [reports/static_audit.json](reports/static_audit.json) |
| Boot 完整性单测 | 策略与防篡改回归单元测试 | **7 tests OK** | `tools/test_boot_integrity.py` |
| Boot 完整性 (`stock_ecdsa`) | `3/3` Bootloader + `15/15` 受保护程序段 0 字节差异 | **PASS** | [reports/boot_integrity_stock_ecdsa.json](reports/boot_integrity_stock_ecdsa.json) |
| Boot 完整性 (`permanent_ecdsa`) | `3/3` Bootloader + `14/15` 原厂 + `0x068C704E` 2B 声明补丁 | **PASS** | [reports/boot_integrity_permanent_ecdsa.json](reports/boot_integrity_permanent_ecdsa.json) |
| 视频解锁 QEMU | 4 档原生 QID 校验 (`0x064629B2`)、17+11 保留与回滚 | **5 checks, 8 QIDs PASS** | [reports/video_qemu_report.json](reports/video_qemu_report.json) |
| 控制中心 QEMU | 100 LUT、`pb3_stub`、Cinema、音效、`VG_SCISSORING=0x1131` | **9 checks PASS** | [reports/control_center_qemu_report.json](reports/control_center_qemu_report.json) |
| 自定义背景 QEMU | `MBG3` 解码、6 处半字 Hook、`pal[421]` 自愈与回滚 | **4 checks PASS** | [reports/menu_bg_qemu_report.json](reports/menu_bg_qemu_report.json) |
| **全模块共存 + 容错 QEMU** | **27 分区审计 + 4 项异常加载容错 + 8 模块全开共存 + 100% 还原** | **10 checks PASS** | [reports/coexistence_qemu_report.json](reports/coexistence_qemu_report.json) |
| TTL + FLASH120 Unicorn | `ADAPTIVE v4.5` / `SAFE-SINGLE` / `STOCK-OPT` / `FLASH120` 与回滚 | **20/20 PASS** | [reports/ttl_unicorn_report.json](reports/ttl_unicorn_report.json) |
| Fn2 预览 Unicorn | 双 Hook 状态机、11 组设置包 (`0x86805A4C`) 与回滚 | **21/21 PASS** | [reports/fn2_unicorn_report.json](reports/fn2_unicorn_report.json) |

---

## 四、参与贡献 (Contributing)

欢迎提交实机测试日志或功能 PR：新增运行时功能请放入 `mod/` 并经 `mod_mem.h` 同步；禁止修改 `[0x06280000, 0x064759BE)` 的 NAND 内容；提交 PR 前需全部通过上述 10 个验证套件并不得包含本机绝对路径或版权镜像。
