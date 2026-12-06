# AGENTS.md — AI Coding Agent 开发与验证指南

本文件专为使用 **Codex / Antigravity / Claude Code / Cursor** 等 AI 编程代理继续开发与扩展 `lumix-s5-all-in-one`（松下初代 **Lumix DC-S5 · `MC801` · FW V2.90** 全能开源整合固件及 **LumiDeck「光匣」** 原生跨平台桌面端）的社区开发者编写。

---

## 1. 仓库结构与职责分工

```text
lumix-s5-all-in-one/
├── loader/
│   ├── s5_mod_abi.h         # Loader <-> S5_MOD ABI v3 契约与内存布局定义
│   ├── s5_loader.c          # 常驻 Loader（0x070F8000，零 VFP，DCCIMVAC + ICIALLUIS，BootGuard @ 0x07203000）
│   └── pb3_stub.c           # Direct-YCbCr JPEG 实时 LUT 烘焙跳板（07_postboot3）
├── mod/
│   ├── mod_mem.h            # 红线防火墙 mod_addr_is_redline() 与 Cache 同步原语
│   ├── mod_hook.h           # 集中式动态链式 Hook 引擎 + 原子回滚快照表
│   ├── mod_heap.h           # 官方向后兼容动态 DRAM 分配器与热重启哨兵
│   ├── s5_mod_main.c        # S5_MOD.BIN 模块统一入口（ABI v3 分派与状态汇总）
│   ├── mod_video.c          # 6K OG / CinemaScope / ALL-I 13 档 / 10-bit S&Q / 91M 码率池
│   ├── mod_cinema.c         # Cinema Mode 12 半字零锐化零降噪
│   ├── mod_photo.c          # 手持 96MP (0x501) / Live ND16 / 延时 AE 30s / DualISO / 27 国语言
│   ├── mod_lut_ext.c        # 100 SD LUT / LUT 强度 / 按格调绑定 / FMTFAC / Spektr [Beta]
│   ├── mod_ttl_flash.c      # TTL 自适应 v4.5 / FLASH120 / MBURST v1.4 (0x86378700)
│   ├── mod_fn2_preview.c    # Fn2 闪光环境光实时预览与 ISO 到顶护栏
│   ├── mod_monitor.c        # 硬件 WFM / VSC / 电影 HUD (NTC 温度/安全框) / 关机合幕
│   ├── mod_sd_fix.c         # SD 200mA -> 600/800mA 热升级与相册回放卡顿修复 / 槽1盲探加速（严格禁改 0x063C1982 & SDR104）
│   └── mod_menu_bg.c        # MBG3 自定义菜单背景与 28 组自定义音效
├── src/
│   ├── control_center.c     # 7 页 42 项纯可调黑底中文控制中心（0 只读占位，第7页独立实验区）& CcDiskCfg v5 (128B)
│   ├── cc_font_zh.h         # 318 枚内嵌中文 UI 点阵字模 + 95 ASCII（由 tools/gen_zh_font.py 生成）
│   ├── hook.c               # LiveView LUT Gate / eglSwapBuffers / PDeco RTC / OSD 覆盖总线
│   └── lut_tables.h         # 内置 LUT 与色彩查找表
├── tools/
│   ├── build_all.py         # 一键编译 armv7-none-eabi 底座 + S5_MOD.BIN + 双容器打包（0x0685942A 在线使用手册 -> 控制中心；0x06475BCC 机背触控）
│   ├── boot_integrity_policy.json  # Safe-Updater v2.1 全保护策略（54 程序区 + 23 硬锁分区 + 9 魔数）
│   ├── verify_boot_integrity.py    # 打包后双镜像 Boot 完整性门禁检查
│   ├── test_boot_integrity.py      # 7 项篡改注入自检
│   ├── gen_zh_font.py       # 扫描 UI 字符串并生成最小充分字库 src/cc_font_zh.h
│   ├── gen_verification_summary.py # 汇总 10 套验证输出至 reports/verification_summary.json
│   ├── capture_emulator_ui.py      # Docker QEMU 自动化抓帧并渲染 docs/screenshots/cc_*.png
│   └── s5svc.py / recover.py       # 只读 USB 服务模式客户端与 RAM 恢复助手
├── tests/
│   ├── test_static_guards.py       # 104 项静态字节守卫 + 9 项 Cave 边界校验
│   ├── test_ttl_unicorn.py         # Unicorn TTL + MBURST v1.4 指令级测试（20 项）
│   ├── test_fn2_unicorn.py         # Unicorn Fn2 预览状态机测试（21 项）
│   └── test_*_qemu.py              # 5 套 Docker QEMU ARMv7-A 真机镜像仿真测试
├── desktop-app/             # LumiDeck（「光匣」，Electron + React 19 + TypeScript 原生 macOS/Windows 应用）
│   ├── src/core/            # 纯 TS 领域层：CcDiskCfg v5 编解码、模块裁剪、SHA-256、SD 部署与救砖
│   ├── electron/            # 主进程（macOS vibrancy + Windows Mica/titleBarOverlay）与安全 Preload IPC
│   └── tests/desktopCore.test.ts   # LumiDeck 核心自动化单测
└── docs/                    # REAL_CAMERA_TEST_GUIDE.md / CONFLICT_MATRIX.md / screenshots/
```

---

## 2. 不可违背的硬件安全红线（所有 Agent 改动前必读）

任何修改在提交或运行前，**必须同时满足以下硬件不变式**：

1. **禁止触碰 NAND 保护区与硬锁分区**：
   - 严禁在 `03_program.bin` 的 **`[0x06280000, 0x064759BE)`** 内写入任何代码或指针（例如 **`0x063C1982`** 禁止修改）。
   - 严禁修改 `00_loader1.bin`、`01_loader2.bin`、`02_loader3.bin` 以及 23 个硬锁校准/引导分区（`tools/boot_integrity_policy.json`）。
   - 不在默认安全构建里修改 `[30] rootfs1` / `[31] rootfs2` / `05_postboot1` / `09_postboot5`；禁止引入 `DEVKIT_NET` 进默认包。
2. **禁止修改物理按键叶子函数 `0x066BFD22`**：
   - 该函数处于待机小栈上下文；物理按键挂接**只能**使用受控非叶子调用点 `0x06642F5C`，且待机期间禁止重型 SD I/O。
3. **永久封禁的硬件死机路径**：
   - **禁止合入 `5.4K Open Gate`（`0x00EF` / `0x00F0`）**：实机必现黑屏挂死；
   - **禁止使用手持高像素 `0x502`**：必卡 13%；只能使用 `0x501` 8 帧防抖方案；
   - **禁止强开 SD 卡 `SDR104 (200 MHz)`**：S5 无 CMD19 动态采样相位代码，存在静默写损坏风险。
4. **ARMv7-A 编译链与缓存一致性铁律**：
   - 编译工具链固定 `-target armv7-none-eabi -mthumb -mno-movt -mfpu=none -mfloat-abi=soft -fno-vectorize -fno-slp-vectorize`，保证产物 **零 FPU/VFP 指令**。
   - 热修补/回滚低址可执行区必须同时执行 **`DCCIMVAC (c7,c14,1)` + `ICIALLUIS` + `ICIALLU` + `BPIALL` + `dsb sy` + `isb`**。
5. **配置二进制同步约束（跨 C 与 TypeScript）**：
   - 若修改 `src/control_center.c` 中的 `CcDiskCfg`（`128 B`）字段或校验算法 `cc_cfg_checksum_words`，**必须同步更新** `desktop-app/src/core/ccConfigV5.ts` 及其单测 `desktop-app/tests/desktopCore.test.ts` 并做跨语言一致性校验。
6. **版权与仓库卫生**：
   - 严禁提交任何松下官方原厂固件镜像（如 `S5___V29.bin`）、私钥、API Token 或用户本机绝对路径（`/Users/...`）。
   - 禁止使用 `rm -rf` / `rm -f`；使用显式 `rm -r` 或 Python `shutil.rmtree()`。

---

## 3. Agent 标准开发与验证流水线

### A. 修改固件 C 代码或 UI 文案后的标准动作

1. **如 UI 新增或改动了任何中文字符**，必须重跑字库扫描器，否则控制中心显示会缺字：
   ```bash
   .venv/bin/python tools/gen_zh_font.py
   ```
2. **重新编译底座与 `S5_MOD.BIN`**：
   ```bash
   .venv/bin/python tools/build_all.py
   ```
3. **运行全量离线门禁（缺一不可）**：
   ```bash
   .venv/bin/python tests/test_static_guards.py
   .venv/bin/python tools/test_boot_integrity.py -v
   .venv/bin/python tests/test_ttl_unicorn.py
   .venv/bin/python tests/test_fn2_unicorn.py
   docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine sh -c \
     "python3 tests/test_video_qemu.py && \
      python3 tests/test_control_center_qemu.py && \
      python3 tests/test_menu_bg_qemu.py && \
      python3 tests/test_v2_modules_qemu.py && \
      python3 tests/test_full_coexistence_qemu.py"
   ```
4. **若修改了控制中心 UI，必须重抓仿真截图并视觉检查**：
   ```bash
   docker run --rm -v "$PWD":/work -w /work s5-qemu:alpine python3 tools/capture_emulator_ui.py --capture
   .venv/bin/python tools/capture_emulator_ui.py --render
   .venv/bin/python tools/gen_verification_summary.py
   ```

### B. 修改 LumiDeck（「光匣」）桌面端 (`desktop-app/`) 后的标准动作

```bash
cd desktop-app
npm run typecheck
npm test
npm run build
```

### C. 添加一个新控制中心功能的标准 Checklist

1. 在 `mod/mod_*.c` 中通过 `mod_hook_install()`（来自 `mod/mod_hook.h`）挂接 Hook，确保自动进入“一键恢复原厂”原子快照回滚链，并先经过 `mod_addr_is_redline()` 检查。
2. 在 `src/control_center.c` 扩展 `CcState` / `CcDiskCfg` 预留字节（总长保持 `128 B`），注册对应页面条目与 `CcTouchRegion` 触控热区。
3. 在 `tests/test_static_guards.py` 增加目标函数指纹守卫；在 `tests/test_v2_modules_qemu.py` 与 `tests/test_full_coexistence_qemu.py` 补全开启、冲突互斥与全撤回验证。
4. 如需在 LumiDeck（「光匣」）中支持裁剪，在 `desktop-app/src/core/moduleCatalog.ts` 与 `ccConfigV5.ts` 同步增加开关、互斥提示及单测。
