export type Lang = "zh" | "en";

export const UI_TEXT = {
  zh: {
    appName: "LumiDeck",
    appCnName: "光匣",
    appSub: "LUMIX DC-S5 · V2.90 专用管理向导",
    nav: [
      { id: "preflight", label: "开始检查与下载固件", short: "开始核验" },
      { id: "usb", label: "相机按键与 USB 连接", short: "连接相机" },
      { id: "bypass", label: "写入引导并升级底座", short: "升级底座" },
      { id: "prune", label: "功能选配与写 SD 卡", short: "写 SD 卡" },
      { id: "experimental", label: "实验性功能（谨慎）", short: "实验功能" },
      { id: "ui", label: "机内控制中心预览", short: "机内界面" },
      { id: "rescue", label: "四级应急救砖箱", short: "应急救砖" },
      { id: "tech", label: "技术说明与边界", short: "技术说明" },
      { id: "about", label: "关于与检查更新", short: "关于更新" },
    ],
    themeLabels: { dark: "深色", light: "浅色", system: "自动" },
    hardwareNotice:
      "免责声明：本工具为开源社区项目，按「现状」提供，刷机及启用实验性功能风险由用户自行承担。当前仅支持初代松下 DC-S5 (V2.90)，实体上电前请保证电量 ≥ 70%。",
    readDisclaimerBtn: "免责声明",
    disclaimerModalTitle: "LumiDeck（光匣）使用与安全免责声明",
    disclaimerModalBody: [
      "1. 本项目由开源社区独立维护，与松下（Panasonic）无任何官方关联，软件本体不含松下官方版权固件。",
      "2. 仅适用于初代松下 Lumix DC-S5 机身（FW V2.90），切勿尝试向 S5M2 / S1 / S9 等其他型号刷入。",
      "3. 写入前请务必使用松下原厂满电电池（建议电量 ≥ 70%）与经过相机格式化的正规存储卡。",
      "4. 「实验性功能」分页中的开关未经过全量真机与全镜头标定，默认全部保持关闭，开启前请自行评估风险。",
      "5. 更多底层技术细节、离线测试结果以及未收入本版的功能对比，请在「技术说明」分页或项目 README 中查看。",
    ],
    preflightTitle: "第一步：核验松下官方 V2.90 固件与选择安装方式",
    preflightDesc:
      "LumiDeck 不直接打包松下版权固件。如果您电脑里还没有官方 V2.90，可点击下方按钮一键直达松下官方下载页获取，再载入解压后的 S5___V29.bin 完成校验。",
    downloadOfficialBtn: "前往松下官网一键下载 V2.90",
    downloadHint: "下载压缩包 S5___V29.zip（约 84 MB）并解压，随后点击左侧按钮选择其中的 S5___V29.bin",
    pickOfficialBtn: "选择本地 S5___V29.bin 核验",
    simulateOfficialBtn: "无固件体验预览 (Mock)",
    baseSelectTitle: "选择安装方式",
    baseOptions: [
      {
        id: "stock_ecdsa" as const,
        name: "安全原厂校验版（最推荐）",
        badge: "不改动机身签章",
        desc: "完全保留相机出厂安全校验机制，每次更新均通过 USB 服务模式临时放行，最稳妥。",
      },
      {
        id: "permanent_ecdsa" as const,
        name: "便捷复刷版",
        badge: "适合频繁折腾调试",
        desc: "允许后续直接在相机菜单里重复升级刷写，省去每次重新接电脑的麻烦。",
      },
      {
        id: "mod_only" as const,
        name: "仅更新 SD 卡增强插件",
        badge: "已装底座专用",
        desc: "机身已安装过引导底座时选此项，直接写入新版插件与设置到 SD 卡即可。",
      },
    ],
    usbTitle: "第二步：按图示让相机进入 USB 连接模式",
    usbDesc:
      "参照下方实机机背图与动画演示，按键开机并插入 USB-C 数据线，随后点击检测确认相机已就绪。",
    usbIdentifyBtn: "检测已连接的相机",
    bypassTitle: "第三步：安全放行与相机菜单升级（请务必按红框操作）",
    bypassDesc:
      "点击下方按钮完成临时放行并安全断开连接，随后直接在相机机身屏幕上操作更新。",
    bypassBtn: "执行安全放行并断开连接",
    criticalBannerTitle: "重要操作提醒 · 千万不要关机或拔电池！",
    criticalBannerSteps:
      "1. 点击上方断开连接 → 2. 拔掉 USB 线 → 3. 保持相机开机，绝不关机或拔电池 → 4. 直接进入相机菜单：设置 → 版本显示 → 固件更新",
    pruneTitle: "第四步：自由勾选相机功能并写入 SD 卡",
    pruneDesc:
      "以下均为可真实开关与调参的功能（第 1~6 页）。您可以按拍摄习惯自由增减；写卡时会自动清理 macOS 隐藏垃圾文件并完成全盘校验。",
    selectAllBtn: "全选稳健功能",
    minimalBtn: "精简模式（仅电影+LUT）",
    deployBtn: "选择 SD 卡目录一键写入",
    deployMockBtn: "虚拟 SD 卡写卡预演",
    expTitle: "实验性功能专区（第 7 页 · 请谨慎启用）",
    expDesc:
      "为了普通用户的稳定拍摄，以下 3 项尚未完成全量实机测试的实验开关已完全独立隔离，出厂与默认全部关闭。",
    expAckLabel: "我已了解实验风险：仅供测试评估，如遇异常将立即关闭",
    expDisableAllBtn: "一键关闭全部实验功能",
    uiTitle: "相机端黑底中文控制中心预览（7 页 42 项真实可调）",
    uiDesc:
      "装入存储卡后在相机「设置 → 控制中心（原在线使用手册位置）」开启，全程支持机身触控与拨轮操作，所有只读占位项已全部移除。",
    rescueTitle: "应急救砖工具箱（四重保障退回官方固件）",
    rescueDesc:
      "无论遇到什么问题，均可通过以下四步从软件撤回到冷插电池盲刷，无损恢复松下官方 V2.90 固件。",
    buildMc801Btn: "选择本地 V2.90 + SD 卡制作 MC801.upd 急救盘",
    techTitle: "技术说明、安全红线与未纳入功能边界（开发者与高阶用户参考）",
    techDesc:
      "普通日常拍摄无需关注以下底层细节；若您好奇本固件与松下 S9 / 其他社区方案的差异或代码验证标准，可在此快速查阅（完整细节见仓库 README）。",
    checklistTitle: "刷前四项确认清单",
    checklistBody:
      "✓ 仅限初代松下 DC-S5 相机（严禁用于 S5M2 / S1 / S9）\n✓ 使用原厂电池且保持电量 70% 以上\n✓ SD 卡已在相机内格式化并插在卡槽 1\n✓ 官方 V2.90 安装包核验通过",
    guardrailsTitle: "光匣自带保护措施",
    guardrailsBody:
      "● 自动屏蔽已证实必死机或存在损坏风险的高危功能\n● 自动清理 macOS 在存储卡中残留的隐藏垃圾文件\n● 写卡完毕自动执行逐文件校验，确保卡内文件完整\n● 随时可在相机控制中心内一键原子退回原厂状态",
    aboutTitle: "关于 LumiDeck（光匣）与版本更新",
    aboutDesc:
      "查看当前版本、连接 GitHub Release 一键检查与下载更新，以及了解项目作者和所引用的松下开源社区上游致谢名单。",
    aboutCheckBtn: "刷新检查 GitHub 更新",
    aboutCheckingBtn: "正在查询 GitHub Release...",
    aboutDownloadUpdateBtn: "一键下载新版安装包",
    aboutOpenReleasesBtn: "前往 GitHub Releases 页面",
    aboutUpToDateTitle: "当前已是最新版本",
    aboutNoReleaseTitle: "仓库尚未发布正式 Release，当前为开发基准版",
    aboutAuthorTitle: "作者与开源项目仓库",
    aboutCreditsTitle: "参考上游作者与开源社区致谢",
    aboutCreditsIntro:
      "本项目在逆向研究、工具链与功能设计上站在了众多松下 Lumix 开源先驱的肩膀上。在此向以下全部上游项目及贡献者致以诚挚感谢（点击可直达对应开源仓库）：",
    aboutContributorsLabel: "独立研究与实测贡献者致谢：",
  },
  en: {
    appName: "LumiDeck",
    appCnName: "光匣",
    appSub: "LUMIX DC-S5 · V2.90 Companion Wizard",
    nav: [
      { id: "preflight", label: "Preflight & Official V2.90", short: "Preflight" },
      { id: "usb", label: "Camera Keys & USB Connect", short: "USB Connect" },
      { id: "bypass", label: "Safe Bypass & Flash", short: "Bypass" },
      { id: "prune", label: "Features & SD Card Write", short: "Write SD" },
      { id: "experimental", label: "Experimental (Caution)", short: "Experimental" },
      { id: "ui", label: "In-Camera 7-Page Preview", short: "Camera UI" },
      { id: "rescue", label: "4-Tier Recovery Kit", short: "Recovery" },
      { id: "tech", label: "Tech Notes & Exclusions", short: "Tech Notes" },
      { id: "about", label: "About & Updates", short: "About" },
    ],
    themeLabels: { dark: "Dark", light: "Light", system: "Auto" },
    hardwareNotice:
      "Disclaimer: Open-source research project provided AS-IS. You assume all risk when flashing or enabling experimental toggles. Original DC-S5 (V2.90) only; keep battery >= 70%.",
    readDisclaimerBtn: "Disclaimer",
    disclaimerModalTitle: "LumiDeck Safety & Legal Disclaimer",
    disclaimerModalBody: [
      "1. Independent community tool with zero Panasonic affiliation. Never bundles official Panasonic firmware binaries.",
      "2. Strictly for original Panasonic Lumix DC-S5 (V2.90). Never flash onto S5II, S1, or S9.",
      "3. Always use a healthy battery (>= 70%) and an in-camera formatted SD card before flashing.",
      "4. Page 7 experimental toggles lack full real-hardware calibration and stay OFF by default.",
      "5. Detailed memory maps, QEMU suites, and omitted community features live in Tech Notes & README.",
    ],
    preflightTitle: "Step 1: Download & Verify Official Panasonic V2.90 Firmware",
    preflightDesc:
      "LumiDeck never bundles Panasonic binaries. Download official V2.90 directly from Panasonic's support page below, extract S5___V29.bin, and verify it locally.",
    downloadOfficialBtn: "Open Official Panasonic V2.90 Download Page",
    downloadHint: "Download S5___V29.zip (~84 MB), unzip it, then pick S5___V29.bin using the button on the left.",
    pickOfficialBtn: "Verify Local S5___V29.bin",
    simulateOfficialBtn: "Preview Mode (Mock)",
    baseSelectTitle: "Choose Installation Mode",
    baseOptions: [
      {
        id: "stock_ecdsa" as const,
        name: "Stock Security Gate (Recommended)",
        badge: "Zero Signature Patch",
        desc: "Keeps factory signature checks intact and uses temporary USB bypass per flash.",
      },
      {
        id: "permanent_ecdsa" as const,
        name: "Developer Convenience Mode",
        badge: "Easy Menu Re-Flash",
        desc: "Allows direct menu firmware re-flashes without needing USB bypass every time.",
      },
      {
        id: "mod_only" as const,
        name: "Update SD Card Add-ons Only",
        badge: "Base Installed",
        desc: "Writes only updated SD runtime modules & config when your camera already has the base.",
      },
    ],
    usbTitle: "Step 2: Enter Camera USB Service Mode",
    usbDesc:
      "Follow the real Lumix DC-S5 button demonstration below, plug in USB-C, and detect your camera.",
    usbIdentifyBtn: "Detect Connected Camera",
    bypassTitle: "Step 3: Safe Bypass & In-Camera Menu Update",
    bypassDesc:
      "Apply temporary bypass and disconnect cleanly, then finish updating inside the camera menu.",
    bypassBtn: "Apply Safe Bypass & Disconnect",
    criticalBannerTitle: "Important — DO NOT Power Off or Pull Battery!",
    criticalBannerSteps:
      "1. Click Disconnect above -> 2. Unplug USB cable -> 3. Keep camera ON (do NOT reboot) -> 4. Go to Menu -> Setup -> Version -> Firmware Update",
    pruneTitle: "Step 4: Customize Features & Write SD Card",
    pruneDesc:
      "Every item below is genuinely adjustable (Pages 1–6). LumiDeck automatically strips macOS sidecar files and verifies every written file.",
    selectAllBtn: "Select All Stable",
    minimalBtn: "Minimal (Cinema + LUT)",
    deployBtn: "Choose SD Folder & Write",
    deployMockBtn: "Dry-Run SD Write (Mock)",
    expTitle: "Experimental Menu (Page 7 · Use with Caution)",
    expDesc:
      "Strictly separated from stable features. These 3 toggles are uncalibrated on full hardware and default OFF.",
    expAckLabel: "I understand the risks: testing only, disable immediately if unstable",
    expDisableAllBtn: "Disable All Experimental",
    uiTitle: "In-Camera Touch Control Center (7 Pages / 42 Actionable Items)",
    uiDesc:
      "Open via Menu -> Setup -> ControlCenter (Online Manual slot). All read-only placeholder rows were removed.",
    rescueTitle: "4-Tier Recovery Kit",
    rescueDesc:
      "Four progressive safety nets down to Channel-4 cold-battery recovery back to official V2.90.",
    buildMc801Btn: "Build MC801.upd Recovery SD Card",
    techTitle: "Technical Notes, Safety Guardrails & Omitted Features",
    techDesc:
      "For developers and power users: hardware ceiling comparisons (Lumix S9 3K 120p vs S5), omitted community patches, and offline verification evidence.",
    checklistTitle: "4-Point Checklist",
    checklistBody:
      "✓ Original Panasonic DC-S5 (MC801) only\n✓ Genuine battery >= 70% charged\n✓ In-camera formatted SD card in Slot 1\n✓ Official V2.90 file verified",
    guardrailsTitle: "Built-In Safety Guardrails",
    guardrailsBody:
      "● Physically blocks known hang/corruption paths\n● Auto-cleans macOS ._* sidecar files on SD\n● Verifies every SD file after writing\n● 1-click Reset-All inside the camera Control Center",
    aboutTitle: "About LumiDeck & GitHub Updates",
    aboutDesc:
      "Check GitHub Releases for newer LumiDeck builds with one-click installer download, view author links, and explore upstream open-source acknowledgements.",
    aboutCheckBtn: "Check for Updates",
    aboutCheckingBtn: "Checking GitHub Releases...",
    aboutDownloadUpdateBtn: "Download Latest Installer",
    aboutOpenReleasesBtn: "Open GitHub Releases",
    aboutUpToDateTitle: "You are on the latest version",
    aboutNoReleaseTitle: "No published GitHub Release yet — running dev baseline",
    aboutAuthorTitle: "Author & Open-Source Repository",
    aboutCreditsTitle: "Upstream Authors & Community Acknowledgements",
    aboutCreditsIntro:
      "Sincere gratitude to every pioneer and open-source contributor in the Panasonic Lumix modding community. Click any card below to visit its upstream repository:",
    aboutContributorsLabel: "Individual contributors & researchers:",
  },
} as const;
