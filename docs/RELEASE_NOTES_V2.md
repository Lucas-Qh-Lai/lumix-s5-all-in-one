> **简体中文** | [English](./RELEASE_NOTES_V2.en.md)

# LUMIX S5 All-in-One V2 历史发布说明（归档）

> 本文档为早期 `V2`（`ABI v3`）架构的发布记录归档；当前最新版请见 [README.md](../README.md) 与 [安装与升级指南](INSTALL_GUIDE.md)。

## 主要变更

1. **底座与加载安全加固**（`loader/s5_loader.c`、`loader/s5_mod_abi.h`）
   - 缓存一致性修复：加载器与 `mod_mem.h` 统一采用 `DCCIMVAC`（`c7,c14,1`）+ `ICIALLUIS` + `BPIALL`。
   - 物理按键入口加固：挂接非叶子调用点 `0x06642F5C`，不修改叶子函数 `0x066BFD22`。
   - BootGuard 崩溃熔断（`0x07203000`）：同一 `S5_MOD.BIN` 连续 2 次异常启动自动降级原厂安全模式。
   - Safe-Updater v2.1 完整性门禁：锁死 3 个引导分区、54 个程序保护段与 23 个校准分区。
2. **早期 6 页控制中心与 `CcDiskCfg v5` (`128 B`)**
   - 整合视频画质（6K/5.9K/True24p/ALL-I/10bit S&Q/HEVC 265M/Live HDMI）、拍照计算（手持 96MP `0x501`/Live ND/30s 延时/双原生 ISO）、LUT 与胶片、闪光与预览（TTL/FLASH120/MBURST）、硬件波形图与关机合幕、SD 供电加速等基础能力。
3. **离线构建与校验**
   - 全链路零 VFP 指令，经静态守卫与 QEMU 离线门禁验证。
