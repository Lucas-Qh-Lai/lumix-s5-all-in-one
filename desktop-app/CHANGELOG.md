# 更新日志 / Changelog (LumiPrism Desktop App)

## [1.1.0] — 2026-12-13

- **全新极简高辨识度 Logo**：磨砂黑机身圆角矩形 + 钛金属 L 卡口环 + 标志性红点 + 双色光学棱镜 “L”，提供透明圆角 macOS `.icns` 与多尺寸 Windows `.ico`。
- **完整支持 `v1.1.0` 多文件 `.S5P` 插件增量部署**：支持按需替换 `S5_MODS/` 下单个插件文件，自动校验 `S5P1` 文件头与 CRC32。
- **底座版本自动探测**：自动识别原厂固件、`v1.0.x` 旧底座与 `v1.1.0` 新底座（标准安全版 / 永久免绕过版）。
- **全面同步 `v1.1.0` 硬件极限新功能**：支持原生视频菜单智能排序/精选预设、ARRI LogC3 / AWG3 与 ARRI K1S1 电影监看 LUT、全时常驻 120Hz LCD+EVF、多包 SD CDNN 对焦模型与初始默认全关配置导入/导出（`S5_CC.CFG` v6 128B 与 JSON 双向无损互转）。
- **Windows 体验彻底修复**：零外装 Python 依赖、WinUSB 驱动检测与一键指引、无边框窗口顶部避让、SD 卡写入校验与真安全弹出。
- **精简 macOS 构建目标**：macOS 仅构建 Apple Silicon (`arm64`) `.dmg`，移除旧 `x64` 目标；Windows 构建 `x64` NSIS `.exe` 安装包。
- **独立仓库发版就绪**：补齐 `LICENSE`、`RELEASE_CONTRACT.md`、`.github/workflows/release.yml` 与完整社区致谢。
