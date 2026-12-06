[中文](README.md) | [English](README.en.md)

# LUMIX DC-S5 开源伴侣工具（Desktop Companion App V2）

面向初代松下 **Panasonic Lumix DC-S5 (`MC801` / FW V2.90)** 开源增强固件的跨平台桌面端图形化伴侣工具，支持 **macOS (Apple Silicon / Intel，深浅色自适应)** 与 **Windows (x64)**，提供 **简体中文 / English** 双语向导。

---

## 核心功能一览

1. **前置检查 & 官方 V2.90 SHA-256 核验**：零内嵌版权二进制，本地流式校验用户自备 `S5___V29.bin`（`b2ec4aee...0827e1`）与 Mode-A 底座选择。
2. **SVG 机身图文向导（USB 服务模式 `04DA:2370`）**：直观高亮右肩 `P` 档、左肩 `Single` 档、后背 `PLAY + AF ON` 组合键，支持 `0xD021` 只读识别。
3. **无重启安全跳签引导**：醒目红框提示「断开 USB → 拔线 → **切勿关机重启** → 直接进相机菜单更新」。
4. **42 项功能模块自由裁剪 & SD 卡写入回读校验**：
   - 默认全选稳健生产模块；支持运行期互斥联动（例如开启 `SpektraFilm [Beta]` 自动挂起 `Live LUT`）与体积估算。
   - 自动生成 128 字节 `S5_CC.CFG` v5（与 `src/control_center.c` 校验和逐比特一致）与 `S5_MODS.LST`，macOS 下自动清理 `._*` AppleDouble 边车文件并做写后 SHA-256 全文件回读校验。
5. **常驻四级「应急救砖工具箱」**：支持校验生成 `MC801.upd` 恢复盘，并附带通道 4 冷插电池盲刷图文步骤。

---

## 安装与构建（Human & Agent）

### Human 开发者

```bash
cd desktop-app
npm install --no-audit --no-fund
npm run typecheck
npm test
npm run build
```

### AI Agent 说明

- 纯 TypeScript 核心逻辑位于 `src/core/`（零 Electron 运行时依赖），全部可直接通过 `npm test` 验证：
  - `ccConfigV5.ts` 必须始终保持与主仓 [control_center.c](../src/control_center.c) 完全一致的 128 字节布局和 `cc_cfg_checksum_words` 算法。
- 仓库严禁包含松下官方原厂二进制（`S5___V29.bin` 等）或任何密钥/本机路径。

---

## 致谢

本桌面工具配套主仓 `lumix-s5-all-in-one`，诚挚致谢上游开源社区先驱：`LumiMod` / `williamwu1234` / `rileydeacon` / `huaimin233` / `CeciliaSong` / `shejicat` / `yis2014` / `Siegfried82`。
