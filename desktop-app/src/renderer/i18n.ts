export type Lang = "zh" | "en";

export const UI_TEXT = {
  zh: {
    appName: "LumiDeck",
    appCnName: "光匣",
    appSub: "LUMIX DC-S5 · V2.90 专用管理向导",
    nav: [
      { id: "step1_base", label: "① 刷入底座 (内置双版本)", short: "① 刷底座" },
      { id: "step2_mod", label: "② 放 Mod 与功能选配", short: "② 放Mod" },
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
      "1. 本项目由开源社区独立维护，与松下（Panasonic）无任何官方关联。LumiDeck v1.0.1 内置由本仓库安全编译并经 Boot 完整性检查通过的两版底座固件，正常安装无需再去官网下载验证；官方 V2.90 仅用于救砖箱终极恢复。",
      "2. 仅适用于初代松下 Lumix DC-S5 机身（FW V2.90），切勿尝试向 S5M2 / S1 / S9 等其他型号刷入。",
      "3. 写入前请务必使用松下原厂满电电池（建议电量 ≥ 70%）与经过相机格式化的正规存储卡。",
      "4. 所有代码虽已通过多套 QEMU 仿真测试，但 hardware_tested 仍为 false（未完成全量实机测试），请务必确认已了解风险再刷写。",
      "5. 「实验性功能」分页中的开关未经过全量真机与全镜头标定，默认全部保持关闭。",
    ],
    step1Title: "第一步：写入内置底座并通过 USB 服务模式刷入机身",
    step1Desc:
      "请严格按 1A → 1B → 1C 顺序操作！软件已直接内置两个编译验证好的底座固件，不需要您自己去松下官网下载或核验原厂固件。",
    baseSelectTitle: "1A. 选择软件内置的底座固件版本（已内置，免官网下载）",
    baseOptions: [
      {
        id: "stock_ecdsa" as const,
        name: "安全原厂校验版（强烈推荐）",
        filename: "S5___V30_stock_ecdsa.bin",
        badge: "0 改动签名门禁 · 最稳妥",
        desc: "完整保留松下原厂 ECDSA 与启动链检查，只安装轻量化控制中心与 Mod 引导，每次刷写底座需通过下面 1B 的 USB 服务模式放行。",
      },
      {
        id: "permanent_ecdsa" as const,
        name: "永久免绕过便利版（进阶玩家）",
        filename: "S5___V30.bin",
        badge: "支持后续机内直接复刷底座",
        desc: "在安全底座基础上同时放行官方升级菜单，以后再更新底座版本可直接进相机菜单刷写，无需再次接电脑绕过（同样不改动 54+23 硬锁分区）。",
      },
    ],
    writeBaseBtn: "选择 SD 卡写入所选底座（写完自动弹出）",
    step1UsbTitle: "1B. 将相机切入 USB 服务模式并执行绕过验证",
    step1UsbDesc:
      "先把写入好底座的 SD 卡插回相机【卡槽 1】，并在相机菜单里关闭 Wi-Fi 与蓝牙。随后参照下方机背动图，关机按住按键开机，再用 USB-C 数据线连接电脑。",
    usbIdentifyBtn: "检测已连接的相机 (04DA:2370)",
    bypassBtn: "执行 USB 绕过并解锁更新菜单",
    usbDemoBtn: "无真机：模拟演示模式",
    criticalBannerTitle: "1C. 重要操作 · 切勿关机或拔电池！保持开机在机身刷写",
    criticalBannerSteps:
      "1. 点击上方「执行 USB 绕过」确认成功 → 2. 直接拔掉 USB-C 线（绝对不要拨电源开关或抠电池，断电会清零内存绕过标志！） → 3. 进入相机菜单：设置（扳手图标）→ 版本显示 → 固件更新 → 4. 等待升级完成重启后，进入「设置」确认已出现「控制中心」入口。",
    confirmBaseBtn: "✓ 我已完成底座刷入，并确认看到「控制中心」→ 前往第二步放 Mod",
    step2Title: "第二步：配置扩展功能并放入 S5_MOD.BIN（写完自动弹出）",
    step2Desc:
      "只有机身刷完第一步底座后，相机开机时才会加载卡槽 1 里的 S5_MOD.BIN。以下功能均对应控制中心第 1~6 页，写卡完成并校对 SHA-256 后软件会自动为您弹出 SD 卡。",
    step2GuardTitle: "请先完成【第一步：刷入底座固件】！",
    step2GuardDesc:
      "检测到您尚未在本轮向导中确认完成底座刷入。如果您还没给相机刷过底座，只把 S5_MOD.BIN 放进 SD 卡不会产生任何效果，甚至会让您误以为安装失败。",
    step2BackTo1Btn: "← 返回第一步刷写底座固件",
    step2SkipConfirmBtn: "我的相机以前已经刷过底座（现在只更新/配置 Mod）",
    selectAllBtn: "全选稳健功能",
    minimalBtn: "精简模式（仅电影+LUT）",
    deployBtn: "选择 SD 卡写入 S5_MOD.BIN 与配置（写完自动弹出）",
    deployMockBtn: "虚拟 SD 卡写卡预演",
    expTitle: "实验性功能专区（第 7 页 · 请谨慎启用）",
    expDesc:
      "为了普通用户的稳定拍摄，以下 3 项尚未完成全量实机测试的实验开关已完全独立隔离，出厂与默认全部关闭。",
    expAckLabel: "我已了解实验风险：仅供测试评估，如遇异常将立即关闭",
    expDisableAllBtn: "一键关闭全部实验功能",
    uiTitle: "相机端黑底中文控制中心预览（7 页 42 项真实可调）",
    uiDesc:
      "刷好底座并把 S5_MOD.BIN 写入卡槽 1 后，在相机「设置 → 控制中心（原在线使用手册位置）」开启，全程支持机身触控与拨轮操作。",
    rescueTitle: "应急救砖工具箱（四重保障退回官方固件）",
    rescueDesc:
      "只有触发极端恢复或想完全还原成松下出厂原版固件时，才需要从此页面下载并校验官方 V2.90 固件包（正常安装无需下载）。",
    downloadOfficialBtn: "前往松下官网下载官方 V2.90 (仅救砖用)",
    buildMc801Btn: "选择本地 V2.90 + SD 卡制作 MC801.upd 急救盘",
    techTitle: "技术说明、安全红线与未纳入功能边界",
    techDesc:
      "展示硬件能力差异（S9 3K 120p 与初代 S5 对比）、主动封禁的危险项以及 1.0.1 修复内容与离线仿真状态（hardware_tested: false）。",
    checklistTitle: "刷前四项必查清单",
    checklistBody:
      "✓ 仅限初代松下 DC-S5 相机（MC801，严禁用于 S5M2 / S1 / S9）\n✓ 使用原厂电池且保持电量 70% 以上\n✓ SD 卡已在相机内格式化并插在卡槽 1（建议 32GB/FAT32 或正版卡）\n✓ USB 绕过前已在相机菜单里关闭 Wi-Fi 与蓝牙",
    guardrailsTitle: "v1.0.1 关键修复与保护",
    guardrailsBody:
      "● 修复控制中心入口出现但打开无菜单的 FS_MODE_READ(0x0001) 与渲染问题\n● 修复 USB 绕过遗漏清除 5 项阻断门与错提示暖重启的逻辑缺陷\n● 内置两版底座二进制，写底座与写 Mod 完成后均自动安全弹出 SD 卡\n● 严格保留 hardware_tested: false 与全部硬件红线保护",
    aboutTitle: "关于 LumiDeck（光匣）与版本更新",
    aboutDesc:
      "查看当前版本、连接 GitHub Release 一键检查与下载更新，以及了解项目作者和开源社区致谢名单。",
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
      { id: "step1_base", label: "① Flash Base (Built-in)", short: "① Base" },
      { id: "step2_mod", label: "② Deploy Mod & Config", short: "② Mod" },
      { id: "experimental", label: "Experimental (Caution)", short: "Experimental" },
      { id: "ui", label: "In-Camera 7-Page Preview", short: "Camera UI" },
      { id: "rescue", label: "4-Tier Recovery Kit", short: "Recovery" },
      { id: "tech", label: "Tech Notes & Exclusions", short: "Tech Notes" },
      { id: "about", label: "About & Updates", short: "About" },
    ],
    themeLabels: { dark: "Dark", light: "Light", system: "Auto" },
    hardwareNotice:
      "Disclaimer: Open-source research project provided AS-IS (hardware_tested: false). Original DC-S5 (V2.90) only; keep battery >= 70%.",
    readDisclaimerBtn: "Disclaimer",
    disclaimerModalTitle: "LumiDeck Safety & Legal Disclaimer",
    disclaimerModalBody: [
      "1. Independent community tool with zero Panasonic affiliation. Two pre-built verified base firmware files are bundled inside LumiDeck v1.0.1 so users never need to download V2.90 manually except for emergency Recovery.",
      "2. Strictly for original Panasonic Lumix DC-S5 (V2.90). Never flash onto S5II, S1, or S9.",
      "3. Always use a healthy battery (>= 70%) and an in-camera formatted SD card before flashing.",
      "4. Offline QEMU & Unicorn suites pass, while hardware_tested remains false; you assume all risks.",
      "5. Page 7 experimental toggles default OFF.",
    ],
    step1Title: "Step 1: Write Built-in Base to SD & Flash via USB Service Mode",
    step1Desc:
      "Follow 1A -> 1B -> 1C strictly in order. Both base firmware builds are bundled inside LumiDeck — no manual Panasonic website download or V2.90 verification required.",
    baseSelectTitle: "1A. Pick Built-in Base Firmware Version (Pre-bundled)",
    baseOptions: [
      {
        id: "stock_ecdsa" as const,
        name: "Stock Security Gate (Recommended)",
        filename: "S5___V30_stock_ecdsa.bin",
        badge: "Zero ECDSA / rootfs1 Edits",
        desc: "Keeps factory signature checks intact and only installs the thin loader + 8 controlled callsites. Future base flashes use USB bypass.",
      },
      {
        id: "permanent_ecdsa" as const,
        name: "Developer Re-Flash Convenience Base",
        filename: "S5___V30.bin",
        badge: "Allows In-Menu Base Re-Flashes",
        desc: "Enables subsequent in-camera base updates without repeating USB bypass, while still keeping all 54+23 protected zones intact.",
      },
    ],
    writeBaseBtn: "Choose SD Card & Write Base (Auto-Eject)",
    step1UsbTitle: "1B. Enter USB Service Mode & Apply Full RAM Bypass",
    step1UsbDesc:
      "Insert the base SD card into Slot 1, turn OFF Wi-Fi & Bluetooth in the camera menu, enter USB Service Mode (PLAY + AF-ON + Power ON), then connect USB-C.",
    usbIdentifyBtn: "Detect Camera (04DA:2370)",
    bypassBtn: "Apply USB Bypass & Unlock Update Menu",
    usbDemoBtn: "No Camera: Demo Preview",
    criticalBannerTitle: "1C. DO NOT Power Off or Pull Battery — Update In Camera Menu!",
    criticalBannerSteps:
      "1. Confirm USB Bypass succeeded -> 2. Unplug USB-C WITHOUT turning power OFF (reboot clears RAM bypass!) -> 3. Camera Menu -> Setup -> Version Disp. -> Firmware Update -> 4. After reboot, verify Setup shows 'ControlCenter' before Step 2.",
    confirmBaseBtn: "✓ Base Flashed & 'ControlCenter' Visible -> Continue to Step 2",
    step2Title: "Step 2: Configure Add-ons & Write S5_MOD.BIN (Auto-Eject)",
    step2Desc:
      "Only after Step 1 Base is flashed will the camera load S5_MOD.BIN from Slot 1. After SHA-256 verification and cleanup, LumiDeck automatically ejects your SD card.",
    step2GuardTitle: "Please Complete Step 1 (Flash Base Firmware) First!",
    step2GuardDesc:
      "Without Step 1 Base flashed onto the body, placing S5_MOD.BIN onto an SD card will do nothing. Finish Step 1 or confirm below if your camera already has the base.",
    step2BackTo1Btn: "← Go Back to Step 1 (Base)",
    step2SkipConfirmBtn: "My camera already has Base installed (Deploy Mod Only)",
    selectAllBtn: "Select All Stable",
    minimalBtn: "Minimal (Cinema + LUT)",
    deployBtn: "Choose SD Folder & Write S5_MOD.BIN (Auto-Eject)",
    deployMockBtn: "Dry-Run SD Write (Mock)",
    expTitle: "Experimental Menu (Page 7 · Use with Caution)",
    expDesc:
      "Strictly separated from stable features. These 3 toggles are uncalibrated on full hardware and default OFF.",
    expAckLabel: "I understand the risks: testing only, disable immediately if unstable",
    expDisableAllBtn: "Disable All Experimental",
    uiTitle: "In-Camera Touch Control Center (7 Pages / 42 Actionable Items)",
    uiDesc:
      "Open via Menu -> Setup -> ControlCenter (Online Manual slot) after both Step 1 and Step 2 are completed.",
    rescueTitle: "4-Tier Recovery Kit",
    rescueDesc:
      "Only needed if recovering to stock Panasonic V2.90 via Channel-4 cold-battery MC801.upd.",
    downloadOfficialBtn: "Open Panasonic Official V2.90 Page (Rescue Only)",
    buildMc801Btn: "Build MC801.upd Recovery SD Card",
    techTitle: "Technical Notes, Safety Guardrails & Omitted Features",
    techDesc:
      "For developers and power users: v1.0.1 bugfixes, hardware ceiling comparisons, omitted patches, and offline verification status (hardware_tested: false).",
    checklistTitle: "4-Point Checklist",
    checklistBody:
      "✓ Original Panasonic DC-S5 (MC801) only\n✓ Genuine battery >= 70% charged\n✓ In-camera formatted SD card in Slot 1\n✓ Wi-Fi & Bluetooth turned OFF before USB bypass",
    guardrailsTitle: "v1.0.1 Fixes & Guardrails",
    guardrailsBody:
      "● Fixed empty Control Center menu (FS_MODE_READ 0x0001 & OpenVG viewport/state save)\n● Fixed USB bypass clearing all 5 blocking gates + no false reboot prompt\n● Bundled both bases internally & auto-ejects SD card after write\n● Keeps hardware_tested: false & all safety redlines",
    aboutTitle: "About LumiDeck & GitHub Updates",
    aboutDesc:
      "Check GitHub Releases for newer LumiDeck builds, view author links, and explore upstream open-source acknowledgements.",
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
