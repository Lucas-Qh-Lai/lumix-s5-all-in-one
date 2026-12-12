# 双仓库配套契约（固件仓 ↔ 桌面端独立仓）

本文档定义 **固件主仓 (`lumix-s5-all-in-one`)** 与 **桌面端独立仓（当前代号 `LumiPrism`，支持后续一键更名）** 之间的版本契约、文件接口、在线同步与发版联动规范，使两个仓库可以独立开发、独立发版，同时对用户无缝协同。

---

## 1. 仓库职责边界

| 仓库 | 定位与职责 | 发布产物 |
|---|---|---|
| **固件主仓 (`lumix-s5-all-in-one`)** | 松下初代 DC-S5 (MC801 · V2.90) 底座 Loader、Core 控制中心、8 个独立 `.S5P` 插件、CDNN 模型工具与 QEMU 仿真验证套件 | `S5___V30.bin`（免绕过底座）、`S5___V30_stock_ecdsa.bin`（标准安全底座）、`S5_MOD.BIN`、`S5_MODS/S5_*.S5P`（8 个独立插件）、`SHA256SUMS.txt` |
| **桌面端独立仓 (`LumiPrism` / 备选新名)** | 跨平台原生桌面客户端（Electron + React 19 + TypeScript）：自动探测底座与插件版本、图形化开关与配置导出导入、LUT/壁纸/音效管理、单插件增量写卡、自动安全弹出、Windows WinUSB 驱动体检与离线救砖 | **macOS Apple Silicon (`arm64` ONLY)**: `*-mac-arm64.dmg`<br>**Windows (`x64`)**: `*-win-x64-Setup.exe` |

---

## 2. 强版本同步契约（跨仓库不变量）

两个仓库之间通过 **3 份稳定二进制协议** 耦合，任意一方升级主协议号时必须同步更新另一方：

1. **底座身份探针 `S5BaseIdentity` (`"S5BV"`, 64 B)**：
   - 静态偏移：`0x070FBFC0`（`03_program.bin`）；实时 RAM：`0x070FC090`。
   - 字段：`magic="S5BV"`, `abi_version=4`, `base_version_u32=0x00010100`, `variant` (`1=SAFE`, `2=PERM`), `capabilities_mask`。
   - 桌面端据此识别相机处于「原厂未改 / `v1.0.x` 旧底座 / `v1.1.0` 新底座」，自动给出「首次全量刷底座」或「仅增量替换 1～2 个 `.S5P` 插件」引导。
2. **多文件插件头 `S5PluginHeader` (`"S5P1"`, 64 B)**：
   - 8 个标准文件名固定存放于存储卡 `S5_MODS/`：
     `S5_VID.S5P`, `S5_AF.S5P`, `S5_PHOTO.S5P`, `S5_COLOR.S5P`, `S5_LIVE.S5P`, `S5_FLASH.S5P`, `S5_MON.S5P`, `S5_SYS.S5P`。
   - 桌面端写入前强制校验 `magic=="S5P1"`、`abi_version==4` 与全量 `CRC32`。
3. **机内配置文件 `S5_CC.CFG` (`CcDiskCfg v6`, 严格 128 B)**：
   - C 定义：`lumix-s5-all-in-one/mod/s5_shared_state.h`
   - TS 定义：`desktop-app/src/core/ccConfigV5.ts`
   - 校验和：`0x7C` 处 32-bit `rotl5 ^ word`（初值 `0x5A5A1234`，前 31 字）。
   - **安全铁律**：`live_photo_mode` 严禁写入 128 字节配置文件（永远开机默认关闭）；冷启动全部功能开关默认 `0`（全关）。

---

## 3. 桌面端获取固件包的 3 种配套模式

1. **内置离线快照（随 `.dmg` / `.exe` 打包）**：构建桌面端安装包时从固件仓最新 Release（或本地 `../dist/`）拉入 `S5_MOD.BIN`、`S5_MODS/*.S5P`、双底座包与 `SHA256SUMS.txt` 至 `resources/dist/`，普通用户断网也能直接写卡。
2. **在线单插件增量检测**：桌面端启动后可查询固件主仓 GitHub Releases API，对比 `SHA256SUMS.txt` 中每个 `.S5P` 插件的哈希，发现单个插件有更新时仅下载对应 `.S5P` 并提示增量覆盖。
3. **手动本地导入**：支持用户直接拖入本地测试版 `S5_MOD.BIN` / `*.S5P` / `S5___V30*.bin`，自动校验签名头与 SHA-256 后写卡。

---

## 4. 从主仓导出为独立 Git 仓库

在主仓根目录执行：

```bash
.venv/bin/python tools/export_lumiprism_repo.py
```

脚本会在 `work/lumiprism-standalone-repo/` 生成一个干净、独立、已初始化 Git 且通过 `npm run typecheck && npm test` 的独立仓库副本，确认仓库名与远端地址后即可直接推送发布。
