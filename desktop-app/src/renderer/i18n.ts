export type Lang = "zh" | "en";

export const UI_TEXT = {
  zh: {
    appName: "LUMIX S5 开源伴侣",
    appSub: "MC801 · FW V2.90 · All-in-One V2",
    nav: [
      { id: "preflight", label: "1. 前置检查与核验", short: "固件核验" },
      { id: "usb", label: "2. USB 服务模式", short: "连接识别" },
      { id: "bypass", label: "3. 安全跳签与更新", short: "跳签引导" },
      { id: "prune", label: "4. 模块裁剪与写入", short: "部署 SD 卡" },
      { id: "ui", label: "5. 控制中心图解", short: "机内菜单" },
      { id: "rescue", label: "6. 四级救砖工具箱", short: "应急救砖" },
    ],
    themeLabels: { dark: "深色", light: "浅色", system: "自动" },
    hardwareNotice:
      "诚实边界：全部固件与配置编码器已通过 10 套离线 QEMU/Unicorn 仿真，桌面工具支持完整 Mock 预演；实体真机上电前请先确认电量 ≥ 70%。",
    preflightTitle: "前置检查与官方固件 V2.90 核验",
    preflightDesc:
      "本工具严禁内嵌版权固件。请载入您自备的松下官方 S5___V29.bin，工具将在本地计算 SHA-256 并确认底座方案。",
    pickOfficialBtn: "选择官方 S5___V29.bin",
    simulateOfficialBtn: "使用测试固件特征预演 (Mock)",
    baseSelectTitle: "选择要写入机身的 Mode-A 极薄底座",
    baseOptions: [
      {
        id: "stock_ecdsa" as const,
        name: "S5___V30_stock_ecdsa.bin（最推荐）",
        badge: "零永久签章修改",
        desc: "保留 100% 原厂签名校验门禁，每次刷入均由 USB 服务模式临时安全放行。",
      },
      {
        id: "permanent_ecdsa" as const,
        name: "S5___V30.bin（--permanent-ecdsa）",
        badge: "便捷连续调试",
        desc: "在 0x068C704E 修改 2 字节允许菜单直接复刷（其余 54 保护区 + 23 硬锁分区全保留）。",
      },
      {
        id: "mod_only" as const,
        name: "仅更新 SD 卡 S5_MOD.BIN（已刷底座）",
        badge: "免重刷底座",
        desc: "仅写入裁剪后的 S5_MOD.BIN 与 S5_CC.CFG v5，底座未改动。",
      },
    ],
    usbTitle: "进入 USB 服务模式（04DA:2370）",
    usbDesc:
      "按下方机身图文指引组合按键，将相机调至服务连接模式，然后执行只读指纹核验（0xD021）。",
    usbIdentifyBtn: "连接并读取机身指纹 (0xD021)",
    bypassTitle: "安全跳签、断连提示与机内升级",
    bypassDesc:
      "写入 RAM 临时版本号 0x0200 与签名旁路开关（0x8631801A = 1），完成后严格按红框步骤操作。",
    bypassBtn: "一键写入 RAM 跳签并安全断开 USB",
    criticalBannerTitle: "真机实测铁律 · 绝不能关机重启！",
    criticalBannerSteps:
      "1. 点击上方安全断开 → 2. 拔掉 USB 数据线 → 3. 切勿拔电池或关机重启 → 4. 直接进入相机菜单：设置 → 版本显示 → 固件更新",
    pruneTitle: "自定义模块裁剪 & SD 卡一键部署",
    pruneDesc:
      "默认全选全部稳健模块；取消勾选即可在写入时物理剔除对应资源并同步生成 S5_CC.CFG (v5 128B) 与 S5_MODS.LST，macOS 自动清理 ._* 垃圾文件并执行写后回读校验。",
    selectAllBtn: "全选稳健项",
    minimalBtn: "精简模式（核心视频+LUT）",
    deployBtn: "选择 SD 卡目录并写入 + 写后校验",
    deployMockBtn: "写入虚拟测试卡 (Mock Pre-flight)",
    uiTitle: "原生中文控制中心（6 页 42 项）与快捷键图解",
    uiDesc:
      "下方画面均为 QEMU ARMv7-A 直接运行编译后 S5_MOD.BIN OpenVG 引擎渲染所得，非 PS 合成图。",
    rescueTitle: "常驻四级「应急救砖工具箱」与通道 4 盲刷",
    rescueDesc:
      "从单键 RAM 全撤回到冷插电池盲刷，层层兜底确保极端情况下仍可无损回到官方 V2.90。",
    buildMc801Btn: "选择官方 V2.90 + SD 卡一键生成 MC801.upd 急救盘",
  },
  en: {
    appName: "LUMIX S5 Companion",
    appSub: "MC801 · FW V2.90 · All-in-One V2",
    nav: [
      { id: "preflight", label: "1. Preflight & SHA-256", short: "Preflight" },
      { id: "usb", label: "2. USB Service Mode", short: "USB Connect" },
      { id: "bypass", label: "3. Safe Bypass & Flash", short: "Bypass" },
      { id: "prune", label: "4. Prune & SD Deploy", short: "Deploy SD" },
      { id: "ui", label: "5. Control Center Guide", short: "In-Cam UI" },
      { id: "rescue", label: "6. 4-Tier Rescue Toolbox", short: "Rescue" },
    ],
    themeLabels: { dark: "Dark", light: "Light", system: "Auto" },
    hardwareNotice:
      "Honest boundary: All firmware and S5_CC.CFG v5 codecs pass 10 offline QEMU/Unicorn suites, with full Mock USB preview here. Ensure battery >= 70% before flashing real hardware.",
    preflightTitle: "Preflight Checklist & Official V2.90 Verifier",
    preflightDesc:
      "No copyrighted Panasonic binary is bundled. Drop your own official S5___V29.bin to compute SHA-256 locally and pick your Mode-A thin base.",
    pickOfficialBtn: "Browse Official S5___V29.bin",
    simulateOfficialBtn: "Preview with Official Hash (Mock)",
    baseSelectTitle: "Select Mode-A Thin Resident Base",
    baseOptions: [
      {
        id: "stock_ecdsa" as const,
        name: "S5___V30_stock_ecdsa.bin (Recommended)",
        badge: "Zero Signature Patch",
        desc: "Keeps 100% stock ECDSA gates intact; relies on temporary USB RAM bypass only during install.",
      },
      {
        id: "permanent_ecdsa" as const,
        name: "S5___V30.bin (--permanent-ecdsa)",
        badge: "Developer Iteration",
        desc: "2-byte ECDSA convenience bypass at 0x068C704E while locking all 54 program & 23 hard-locked partitions.",
      },
      {
        id: "mod_only" as const,
        name: "SD Card S5_MOD.BIN Only (Base Installed)",
        badge: "No Re-Flash",
        desc: "Updates only your pruned S5_MOD.BIN & S5_CC.CFG v5 config on the SD card.",
      },
    ],
    usbTitle: "Enter USB Service Mode (04DA:2370)",
    usbDesc:
      "Follow the highlighted Lumix DC-S5 top & rear diagrams below, attach USB-C, and verify the read-only 0xD021 fingerprint.",
    usbIdentifyBtn: "Identify Camera & Verify 0xD021",
    bypassTitle: "RAM Bypass & No-Reboot Update Protocol",
    bypassDesc:
      "Writes RAM version=0x0200 and bypass=1 (0x8631801A), then follow the red step-by-step rule strictly.",
    bypassBtn: "Apply RAM Bypass & Clean Disconnect",
    criticalBannerTitle: "Real-Hardware Verified Rule — DO NOT REBOOT!",
    criticalBannerSteps:
      "1. Click Clean Disconnect -> 2. Unplug USB Cable -> 3. DO NOT power off or pull battery -> 4. Go directly to Menu -> Setup -> Version -> Firmware Update",
    pruneTitle: "Feature Pruning & Verified SD Deployment",
    pruneDesc:
      "All production modules start checked [✓]. Uncheck items to strip assets, generate 128B S5_CC.CFG v5 + S5_MODS.LST, purge macOS ._* sidecars, and run byte-for-byte readback.",
    selectAllBtn: "Select All Stable",
    minimalBtn: "Minimal (Video + LUT)",
    deployBtn: "Choose SD Folder & Deploy + Verify",
    deployMockBtn: "Dry-Run Deploy (Browser Mock)",
    uiTitle: "Control Center (6 Pages / 42 Items) Visual Guide",
    uiDesc:
      "All captures below are live QEMU ARMv7-A OpenVG framebuffer outputs from the compiled S5_MOD.BIN.",
    rescueTitle: "Always-On 4-Tier Emergency Rescue Toolbox",
    rescueDesc:
      "Four progressive recovery layers down to Channel-4 cold-battery blind-flashing back to stock V2.90.",
    buildMc801Btn: "Build Verified MC801.upd Recovery SD Card",
  },
} as const;
