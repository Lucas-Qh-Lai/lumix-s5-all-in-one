# AGENTS.md — AI Coding Agent 开发与验证指南（v1.2.0）

本文件专为使用 **Codex / Antigravity / Claude Code / Cursor** 等 AI 编程代理继续开发与扩展 `lumix-s5-all-in-one`（松下初代 **Lumix DC-S5 · `MC801` · FW V2.90** 多文件模块化整合固件及 **LumiPrism「光棱」** 桌面端）的社区开发者编写。

---

## 1. 仓库结构与职责分工（v1.2.0 ABI v4 + S5P3 ABI v3）

```text
lumix-s5-all-in-one/
├── loader/
│   ├── s5_mod_abi.h         # Loader <-> Core <-> 8 .S5P 插件 ABI v4 契约、S5BaseIdentity("S5BV") 与 8 槽位内存布局
│   ├── s5_loader.c          # 常驻 Loader（0x070F8000，零 VFP，DCCIMVAC+ICIALLUIS，BootGuard @ 0x07203000，Fn 干净退出 0x0686A0E5）
│   └── pb3_stub.c           # Direct-YCbCr JPEG 实时 LUT 烘焙跳板（07_postboot3）
├── mod/
│   ├── s5_shared_state.h    # CcState(<=256B, 默认全关, live_photo_mode 仅驻内存) & CcDiskCfg v6(严格 128B)
│   ├── mod_mem.h            # 红线防火墙 mod_addr_is_redline() 与双别名 Cache 同步原语
│   ├── mod_hook.h           # 集中式动态链式 Hook 引擎 + 原子回滚快照表
│   ├── mod_heap.h           # 动态 DRAM 分配器与热重启哨兵
│   ├── mod_plugin_mgr.c     # 多文件插件加载器（A:\S5_MODS\*.S5P CRC32 校验、S5CoreApi 导出、独立热卸载、0x071F8000 状态表）
│   └── s5_mod_main.c        # Core S5_MOD.BIN 统一入口（ABI v4 分派、开机默认全关策略）
├── plugins/                 # 8 个独立零 VFP .S5P 插件源码（支持单文件局部替换升级）
│   ├── p_vid.c              # S5_VID.S5P   @ 0x07150000（6K/3K OG、True 24p、S35 48p、ALL-I、S&Q、HEVC/MP4 Lite、反挤压、LPCM24、Cinema/3D NR）
│   ├── p_af.c               # S5_AF.S5P    @ 0x07168000（0x0661148E 实时马达防抽搐单调阻尼 + 3 票零延迟释放 + SD CDNN 模型）
│   ├── p_photo.c            # S5_PHOTO.S5P @ 0x07178000（HHRS 0x501、PR #111 电子快门连拍、14-bit Live ND16、TL-AE 30s、DualISO、HZOOM、人像美颜）
│   ├── p_color.c            # S5_COLOR.S5P @ 0x0718C000（17³ YCbCr LUT + 4x4 抖动 + 双 LUT + 照片格调绑定 + 回放保护 + 81 波长胶片 + 拍立得）
│   ├── p_live.c             # S5_LIVE.S5P  @ 0x071A8000（仅拍照 6K 24p 3s 真·实况照片、MotionPhoto v2、HLG→HEIC、RW2→S5M2；严禁钩 0x068263CE）
│   ├── p_flash.c            # S5_FLASH.S5P @ 0x071BC000（TTL v4.5 + HSS 实时自动旁路警告、FLASH120、MBURST v1.4 + TTL 连拍）
│   ├── p_mon.c              # S5_MON.S5P   @ 0x071CC000（WFM/VSC、10 点电量+三温 HUD、Synchro Scan、Gyroflow .gcsv、伪色、景深图、常驻关机合幕）
│   └── p_sys.c              # S5_SYS.S5P   @ 0x071E0000（PR #103 回放 3.77x、SD 供电 400-800mA、槽1盲探、安全格式化、27 语言、MBG3 防闪、48kHz 音效、Flow、GPS）
├── src/
│   ├── control_center.c     # 8 分类中文控制中心（全屏物理分辨率清屏修 EVF 透底、双拨盘、增强触控+贴眼屏蔽、半按快门秒退、状态栏）
│   ├── cc_font_zh.h         # 24px 现代高清中英文字库（377 CJK + 95 ASCII，2× 超采样，由 tools/gen_zh_font.py 生成）
│   ├── hook.c               # LiveView LUT Gate / eglSwapBuffers / OSD 覆盖总线
│   └── lut_tables.h         # 内置 LUT 与色彩查找表
├── extras/net-devkit/       # 已隔离的高风险 CPU3 Linux / SSH / 无线实验原型（绝不进入默认安全构建）
├── tools/
│   ├── build_all.py         # 一键编译双底座（含 S5BV 印记）+ Core S5_MOD.BIN + 8 个 S5_MODS/*.S5P + SHA256SUMS.txt
│   ├── boot_integrity_policy.json  # Safe-Updater v2.1 全保护策略（54 程序区 + 23 硬锁分区 + 9 魔数）
│   ├── verify_boot_integrity.py / test_boot_integrity.py  # 打包后双镜像 Boot 完整性门禁与 7 项篡改注入自检
│   ├── gen_zh_font.py       # 扫描 UI 字符串并生成最小充分 24px 现代字库 src/cc_font_zh.h
│   ├── gen_verification_summary.py # 汇总全部验证结果与 11 个产物哈希至 reports/verification_summary.json
│   ├── capture_emulator_ui.py      # Docker QEMU 抓帧并渲染 8 页 LCD + EVF 1024x768 + LUT 栏 + HUD 截图
│   └── s5svc.py / recover.py       # 跨平台只读 USB 服务模式工具（含 probe_base_identity）与恢复助手
├── tests/
│   ├── test_static_guards.py       # 172 项静态字节守卫 + 9 项 Cave 边界校验
│   ├── qemu_harness.py             # Docker QEMU ARMv7-A 双别名 MMU 仿真底座（自动挂载 8 个 .S5P）
│   └── test_v110_full_qemu.py      # 21 项端到端 ARMv7-A 全插件仿真与 7 Bug 回归测试套件
├── desktop-app/             # LumiPrism（「光棱」v1.2.0，Electron + React 19 + TypeScript 原生 macOS/Windows 应用）
│   ├── src/core/            # 纯 TS 领域层：CcDiskCfg v6 (128B)、模块目录、WebUSB/WinUSB 协议、增量 SD 部署、致谢清单
│   ├── electron/            # 主进程（macOS vibrancy + Windows 无边框控件避让 + 真安全弹出校验）
│   └── tests/desktopCore.test.ts   # LumiPrism 自动化单测
└── docs/                    # REAL_CAMERA_TEST_GUIDE.md / CONFLICT_MATRIX.md / DEVELOPER_ARCHITECTURE.md / screenshots/
```

---

## 2. 不可违背的硬件安全红线（所有 Agent 改动前必读）

任何修改在提交或运行前，**必须同时满足以下硬件不变式**：

1. **禁止静态触碰 NAND 保护区与硬锁分区**：
   - 严禁在 `03_program.bin` 的 **`[0x06280000, 0x064759BE)`** 内静态写入任何代码或指针（特别是 **`0x063C1982`** 禁止修改）。
   - 严禁修改 `00_loader1.bin`、`01_loader2.bin`、`02_loader3.bin` 以及 23 个硬锁校准/引导分区（`tools/boot_integrity_policy.json`）。
   - 不在默认安全构建里修改 `[30] rootfs1` / `[31] rootfs2` / `05_postboot1` / `09_postboot5`；禁止将 `extras/net-devkit/` 引入默认包。
2. **禁止修改物理按键叶子函数 `0x066BFD22`**，禁止静态或动态拦截普通录像限长函数 **`0x068263CE`**。
3. **永久封禁的硬件死机/损坏路径**：
   - **禁止合入 `5.4K Open Gate`（`0x00EF` / `0x00F0`）**：实机必现黑屏挂死；
   - **禁止使用手持高像素 `0x502`**：必卡 13%；只能使用 `0x501` 8 帧防抖方案；
   - **禁止强开 SD 卡 `SDR104 (200 MHz)`**：存在静默写损坏风险。
4. **ARMv7-A 编译链与缓存一致性铁律**：
   - 固定 `-target armv7-none-eabi -mthumb -mno-movt -mfpu=none -mfloat-abi=soft -fno-vectorize -fno-slp-vectorize`，保证底座、Core 与全部 8 个 `.S5P` **零 FPU/VFP 指令**。
   - 热修补/回滚必须执行 **`DCCIMVAC (c7,c14,1)` + `ICIALLUIS` + `ICIALLU` + `BPIALL` + `dsb sy` + `isb`**。
5. **配置二进制同步约束（跨 C 与 TypeScript）**：
   - 若修改 `mod/s5_shared_state.h` 中的 `CcDiskCfg v6`（严格 `128 B`）字段或校验算法，**必须同步更新** `desktop-app/src/core/ccConfigV5.ts` 并通过 QEMU 写出 `S5_CC.CFG` ↔ TS 编解码 0 字节差异校验；`live_photo_mode` 严禁写入磁盘。
6. **版权与仓库卫生**：
   - 严禁提交官方原厂固件镜像（`S5___V29.bin`）、私钥、Token 或本机绝对路径（`/Users/...`）。
   - 禁止使用 `rm -rf` / `rm -f`；使用显式 `rm -r`、`git rm` 或 Python `shutil.rmtree()`。

---

## 3. Agent 标准开发与验证流水线

### A. 修改固件 C / 插件代码或 UI 文案后

```bash
# 1. 若 UI 改动中文字符，重生成 24px 字库（build_all.py 也会自动调用）
.venv/bin/python tools/gen_zh_font.py

# 2. 重新编译双底座 + Core S5_MOD.BIN + 8 个独立 .S5P 插件
.venv/bin/python tools/build_all.py

# 3. 全量离线门禁（缺一不可）
.venv/bin/python tests/test_static_guards.py
.venv/bin/python tools/test_boot_integrity.py -v
.venv/bin/python tools/s5svc.py selftest
docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine python3 tests/test_v110_full_qemu.py

# 4. 若改动控制中心 UI，重抓 8 页 LCD + EVF 1024x768 截图并视觉检查
docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine python3 tools/capture_emulator_ui.py --capture
.venv/bin/python tools/capture_emulator_ui.py --render
cp docs/screenshots/cc_*.png desktop-app/public/screenshots/
.venv/bin/python tools/gen_verification_summary.py
```

### B. 修改 LumiPrism（「光棱」）桌面端 (`desktop-app/`) 后

```bash
cd desktop-app
npm run typecheck
npm test
npm run build
```

### C. 添加一个新控制中心功能的标准 Checklist

1. 在对应的 `plugins/p_*.c` 中通过 `api->hook_patch_*()` 挂接 Hook（自动受 `mod_addr_is_redline()` 与“一键恢复原厂”原子快照链保护），并通过 `api->report_status()` 诚实上报实时状态与命中次数。
2. 在 `mod/s5_shared_state.h` 使用预留字段扩展 `CcState` / `CcDiskCfg v6`（总长保持 `128 B`，默认值保持 `0`），在 `src/control_center.c` 注册菜单行与触控区域。
3. 在 `tests/test_static_guards.py` 增加目标函数字节守卫，在 `tests/test_v110_full_qemu.py` 补齐开启、隔离、回滚验证。
4. 在 `desktop-app/src/core/moduleCatalog.ts` 与 `ccConfigV5.ts` 同步更新并验证 C↔TS 128 字节一致性。
