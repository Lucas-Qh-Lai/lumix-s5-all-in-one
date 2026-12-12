<p align="center">
  <img src="public/logo.svg" width="84" height="84" alt="LumiPrism 光棱 Logo" />
</p>

<h1 align="center">LumiPrism（「光棱」）<code>v1.1.0</code></h1>

<p align="center">
  <b>简体中文</b> | <a href="README.en.md">English</a>
</p>

<p align="center">
  松下初代 Lumix DC-S5 多文件模块化插件管理、一键写卡、版本探测与配置同步原生桌面客户端（macOS / Windows）
</p>

---

## 核心特性

1. **自动探测底座与插件版本**：插入存储卡或通过 USB 连接相机后，自动识别当前是「原厂固件 / 旧版 `v1.0.x` / `v1.1.0` 标准版或免绕过版」，智能引导“全量升级”或“单插件增量替换”。
2. **8 大独立 `.S5P` 插件可视化管理**：支持按分类勾选与单独更新单个插件文件；初期默认所有功能开关保持关闭，方便真机逐项验证后一键读取存储卡中的 `S5_CC.CFG` 并导出 JSON / CFG 配置回传固化。
3. **Windows 全面加固，开箱即用**：
   - 不依赖本机外装 Python 环境，直接通过内建原生通道完成 USB 服务模式与存储卡操作；
   - 自动检测 Windows WinUSB 驱动状态并提供一键 Zadig 配置引导；
   - 修复无边框窗口顶部控件遮挡、多地区机型状态位清理及存储卡安全弹出校验问题。
4. **素材管理与安全救砖**：支持批量导入管理 `.cube` LUT、自定义壁纸与音效，并提供离线安全恢复指引与只读健康体检。
5. **内建完整开源社区致谢页**：在应用内「关于与致谢」标签页完整署名致谢所有上游项目与贡献者。

## 开发者本地运行与双平台打包

```bash
npm install
npm run typecheck
npm test
npm run build
# macOS Apple Silicon (仅 arm64) DMG:
npm run dist:mac
# Windows x64 安装包 (.exe):
npm run dist:win
```

> 双仓库配套协议与发版规范详见 [RELEASE_CONTRACT.md](RELEASE_CONTRACT.md)；底层固件架构与完整社区致谢清单请查看主仓库 `lumix-s5-all-in-one`。
