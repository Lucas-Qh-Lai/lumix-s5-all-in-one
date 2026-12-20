> **简体中文** | [English](./RELEASE_CONTRACT.en.md)

# 双仓库配套契约（固件仓 ↔ LumiPrism 桌面端）

本文档定义固件主仓 `lumix-s5-all-in-one` 与桌面端仓 `lumiprism` 之间的二进制协议、文件清单与协同发版规范。

---

## 1. 仓库职责边界

| 仓库 | 定位与职责 | 发布产物 |
|---|---|---|
| `lumix-s5-all-in-one` | 松下初代 DC-S5 (MC801 · V2.90) 统一底座 `S5___V30.bin`、Core 控制中心、8 个核心 `.S5P` 插件、`MODS/*.S5P` 动态可选插件与离线/QEMU 门禁 | `S5___V30.bin`、`S5_MOD.BIN`、`S5_MODS/S5_*.S5P`、`MODS/*.S5P`、`SHA256SUMS.txt` |
| `lumiprism` | 原生跨平台桌面客户端（Electron + React 19 + TypeScript）：首次 USB-C 解锁与写卡引导、日常增量更新、机内同款中英配置编辑、LUT/壁纸/音效/AI 模型管理 | `LumiPrism-1.2.0-mac-arm64.dmg`<br>`LumiPrism-1.2.0-win-x64-Setup.exe` |

---

## 2. 二进制同步契约（跨仓库不变量）

1. **底座身份探针 `S5BaseIdentity` (`"S5BV"`, 64 B)**：
   - 静态偏移：`0x070FBFC0`（`03_program.bin`）；运行期 RAM：`0x070FC090`。
   - 字段：`magic="S5BV"`, `abi_version=4`, `base_version_u32=0x00010200`, `variant=2`, `capabilities_mask`。
2. **多文件插件头 `S5PluginHeader` (`"S5P1"`, 64 B)**：
   - 8 个标准文件名位于 SD 卡 `S5_MODS/`：
     `S5_VID.S5P`, `S5_AF.S5P`, `S5_PHOTO.S5P`, `S5_COLOR.S5P`, `S5_LIVE.S5P`, `S5_FLASH.S5P`, `S5_MON.S5P`, `S5_SYS.S5P`。
   - 桌面端写入前强制校验 `magic=="S5P1"`、`abi_version==4` 与全量 `CRC32`。
3. **机内配置文件 `S5_CC.CFG` (`CcDiskCfg v6`, 128 B)**：
   - C 定义：`lumix-s5-all-in-one/mod/s5_shared_state.h`
   - TS 定义：`desktop-app/src/core/ccConfigV5.ts`
   - 校验和：`0x7C` 处 32-bit `rotl5 ^ word`（初值 `0x5A5A1234`，前 31 字）。
   - `live_photo_mode` 不写入磁盘（重启自动复位）；`video_unlimit_rec` 独立编码在 `+0x0A` bit 4。

---

## 3. 固件包获取方式

1. **内置离线快照**：构建桌面端安装包时将 `S5_MOD.BIN`、`S5_MODS/*.S5P`、`MODS/*.S5P`、`MODS/LIST.TXT`、`S5___V30.bin` 与 `SHA256SUMS.txt` 打包至 `resources/dist/`，断网可用。
2. **本地导入**：支持拖入本地 `S5_MOD.BIN` / `*.S5P` / `S5___V30.bin`，校验头与 SHA-256 后写入 SD 卡。

---

## 4. 从主仓导出独立 Git 仓库

```bash
.venv/bin/python tools/export_lumiprism_repo.py
```

导出目录位于 `work/lumiprism-standalone-repo/`，已剥离官方固件与构建缓存，可直接检查后推送至独立远端仓库。
