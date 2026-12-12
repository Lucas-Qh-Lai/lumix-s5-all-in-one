# ⚠️ 高风险可选实验扩展包：CPU3 Linux 无线网络 / SSH / LUMIX Lab (`extras/net-devkit`)

> **强烈警告（请务必阅读）**
> 本目录中的代码属于**完全独立隔离的可选高风险实验扩展**，**默认安全底座与 `v1.1.0` 标准发行版绝对不包含、也不加载本目录中的任何内容**。

## 为什么默认隔离？
1. **触碰 Linux 根文件系统 (`[30] rootfs1`)**：启用本扩展需要修改并重打包相机 CPU3 的 `30_rootfs1.bin`（LZO SquashFS），不同于默认安全底座仅修改非关键尾部空洞与热加载 SD 插件，历史上社区类似改动曾引发刷机变砖案例（`LumiMod/Luminol` Issue #76）。
2. **硬件供电风险警示**：根据社区硬件实证（`mide233/lumix_s5_research` & `LumiMod/Luminol` Issue #124），长时间通过 USB-C 供电进行 Wi-Fi/SSH 连续调试存在导致初代 DC-S5 电源管理/供电模块过热损坏的风险。
3. **跨平台兼容性未完全稳定**：上游社区在部分安卓机型与无线环境下仍有 HTTP 握手与断流问题（Issue #100 / #120）。

## 目录清单
- `linux/`：CPU3 Linux 3.18.18 零 glibc 守护进程 `s5netd` 与 MT6630 `s5_sae.ko` WPA3-SAE 内核补丁模块
- `mod/`：RTOS 侧 `0xC002` ICC 跨核共享内存 ABI 与 LUMIX Lab 适配头文件
- `tools/`：独立的 `build_net_base.py` 与 `verify_s5_sae.py` 离线交叉审计脚本

仅建议具备完整救砖能力与底层调试经验的开发者在充分了解风险后自行研究使用。
