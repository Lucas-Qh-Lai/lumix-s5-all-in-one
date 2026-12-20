export const APP_NAME = "LumiPrism";
export const APP_CN_NAME = "光棱";
export const APP_VERSION = "1.2.0";
export const APP_AUTHOR = "Lucas-Qh-Lai";
export const REPO_URL = "https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one";
export const RELEASES_API_URL =
  "https://api.github.com/repos/Lucas-Qh-Lai/lumiprism/releases/latest";
export const RELEASES_PAGE_URL =
  "https://github.com/Lucas-Qh-Lai/lumiprism/releases";
export const ZADIG_URL = "https://zadig.akeo.ie/";
export const PANASONIC_V29_URL =
  "https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/index4.html";

export const OFFICIAL_V29_SHA256 =
  "b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1";
export const OFFICIAL_V29_BYTES = 90_238_464;
export const OFFICIAL_S5_V29_SHA256 = OFFICIAL_V29_SHA256;
export const OFFICIAL_S5_V29_SIZE = OFFICIAL_V29_BYTES;
export const EXPECTED_MOD_ABI = 4;

export interface UpstreamCredit {
  category: "core" | "research" | "companion";
  project: string;
  projectEn?: string;
  author: string;
  url: string;
  contributionZh: string;
  contributionEn: string;
}

export const UPSTREAM_CREDITS: UpstreamCredit[] = [
  /* 核心固件 / 插件 / 工具底座生态 */
  {
    category: "core",
    project: "LumiMod/Luminol",
    author: "LumiMod 社区 · LIU-Y-K · Ma8967 · yuntingshanxia · cnpg666 · zwx3143384922 · liull2023 · choedak94 · xibaibaibai 等",
    url: "https://github.com/LumiMod/Luminol",
    contributionZh: "核心插件架构、视频 v_patch、回放 3.77× 提速 (PR #103)、电子快门连拍 (PR #111)、混合变焦 hzoom (PR #85)、景深焦点图 dofhud (PR #125)、4×4 抖动/双 LUT 预烘焙、81 波长 SpektraFilm、关机合幕、27 国语言、硬件波形图、48kHz 音效与有线手机监视器等主线生态",
    contributionEn: "Core modular plugin architecture, video v_patch, 3.77x playback speedup (PR #103), e-shutter burst (PR #111), hzoom (PR #85), dofhud (PR #125), 4x4 dithering, dual-LUT pre-bake, SpektraFilm, shutoff, 27-language, WFM, 48kHz SFX & wired monitor",
  },
  {
    category: "core",
    project: "LumiMod/LumixTool",
    author: "LumiMod (原 Lumix_Tool / s5-emulator)",
    url: "https://github.com/LumiMod/LumixTool",
    contributionZh: "QEMU ARMv7-A 仿真环境、USB 服务模式交互协议与 LUT 同步参考",
    contributionEn: "QEMU ARMv7-A emulator harness, USB Service Mode protocol & LUT sync reference",
  },
  {
    category: "core",
    project: "rileydeacon/s5-unlocker",
    author: "rileydeacon",
    url: "https://github.com/rileydeacon/s5-unlocker",
    contributionZh: "3K 片门高帧率、Super35 48p、1.65×/1.25× 变形反挤压、全套 True 24p、全局 3D 降噪关闭、Synchro Scan、Gyroflow 500Hz 与 LCD 伪色监看机制参考",
    contributionEn: "3K Open Gate high-fps, Super35 48p, 1.65x/1.25x anamorphic desqueeze, full True 24p, 3D NR off, Synchro Scan, Gyroflow 500Hz & False Color reference",
  },
  {
    category: "core",
    project: "GialliDev/s5-unlocker",
    author: "GialliDev",
    url: "https://github.com/GialliDev/s5-unlocker",
    contributionZh: "MOV 24-bit 48 kHz 无损音频补丁参考",
    contributionEn: "MOV 24-bit 48 kHz LPCM lossless audio patch reference",
  },
  {
    category: "core",
    project: "CeciliaSong/Luminol-S5D",
    author: "CeciliaSong",
    url: "https://github.com/CeciliaSong/Luminol-S5D",
    contributionZh: "精密锂电曲线与三路温度监控、安全格式化保护、高画质 Live ND 与控制中心优化参考",
    contributionEn: "Precision Li-ion battery curve & 3-sensor temps, Safe Format, high-quality Live ND & Control Center reference",
  },
  {
    category: "core",
    project: "shejicat/Luminol & Luminol-FormatFactory",
    author: "shejicat",
    url: "https://github.com/shejicat/Luminol-FormatFactory",
    contributionZh: "机内格式工坊（HLG→HEIC、RW2→S5M2、实况照片容器封装）与 MP4 Lite 省卡低码率模式参考",
    contributionEn: "In-camera Format Factory (HLG->HEIC, RW2->S5M2, Live Photo container) & MP4 Lite card-saving bitrate reference",
  },
  {
    category: "core",
    project: "lifewxy/Luminol",
    author: "lifewxy",
    url: "https://github.com/lifewxy/Luminol",
    contributionZh: "视频 AF-C 抗抽搐与对焦阻尼微调研究 (af_tune)",
    contributionEn: "Video AF-C anti-pulse & wobble damping tuning research (af_tune)",
  },
  {
    category: "core",
    project: "DC-S5-Flash-Delay-Fix & S5-Custom-Menu-Background",
    author: "huaimin233",
    url: "https://github.com/huaimin233/DC-S5-Flash-Delay-Fix",
    contributionZh: "TTL 自适应 v4.5 降延迟、MBURST 连拍、FLASH120 120Hz 高刷取景与 MBG3 自定义菜单壁纸",
    contributionEn: "TTL Adaptive v4.5 lag reduction, MBURST continuous flash, FLASH120 120Hz EVF & MBG3 custom wallpaper",
  },
  {
    category: "core",
    project: "zhy-666-6/luminol-lut-binding",
    author: "zhy-666-6",
    url: "https://github.com/zhy-666-6/luminol-lut-binding",
    contributionZh: "100 槽 SD 卡实时 LUT 与照片格调自动绑定映射参考",
    contributionEn: "100-slot SD real-time LUT per-PhotoStyle binding reference",
  },

  /* 底层逆向、仿真研究与安全规范 */
  {
    category: "research",
    project: "mide233/lumix_s5_research",
    author: "mide233",
    url: "https://github.com/mide233/lumix_s5_research",
    contributionZh: "DC-S5 底层全栈工程手册、硬件安全红线实证（含长期 USB-C 供电硬件风险警示）与 QEMU 外设研究",
    contributionEn: "DC-S5 full-stack hardware handbook, safety redlines (incl. USB-C power warning) & QEMU peripheral research",
  },
  {
    category: "research",
    project: "S5-reverse-engineering-core & S5-reverse-engineering",
    author: "williamwu1234",
    url: "https://github.com/williamwu1234/S5-reverse-engineering-core",
    contributionZh: "初代 S5 核心逆向分析与固件内存布局研究",
    contributionEn: "DC-S5 core reverse engineering & firmware memory layout research",
  },
  {
    category: "research",
    project: "yis2014/Lumix_S5",
    author: "yis2014",
    url: "https://github.com/yis2014/Lumix_S5",
    contributionZh: "RAM 验签绕过机制与主体识别模型流式加载研究",
    contributionEn: "RAM signature bypass & streaming subject-detection model research",
  },
  {
    category: "research",
    project: "lumix-gen1-fw-key-guide · lumix-fullframe-reverse · s5-qemu-research",
    author: "qh7574 · ShaoCI-Hz · Siegfried82 · iampaulc · flickering-star · gavenomix",
    url: "https://github.com/qh7574/lumix-gen1-fw-key-guide",
    contributionZh: "松下初代全画幅固件加解密原理、USB 服务模式协议与 QEMU 实验室基础研究",
    contributionEn: "Panasonic Gen-1 firmware encryption, USB Service Mode protocol & QEMU lab research",
  },

  /* 温度 / LUT 伴生工具与互联生态 */
  {
    category: "companion",
    project: "RokiCinema/ROKI-TEMP",
    author: "RokiCinema",
    url: "https://github.com/RokiCinema/ROKI-TEMP",
    contributionZh: "机身三路温度传感器 OSD 实时监看参考",
    contributionEn: "Three-channel body/sensor temperature OSD telemetry reference",
  },
  {
    category: "companion",
    project: "LUMIX-LUT-Manager · SongxiaImage-lut · S5-LUT-Tag-Converter",
    author: "lhsheung · ybh8341 · xibaibaibai · John Druzbik",
    url: "https://github.com/lhsheung/LUMIX-LUT-Manager",
    contributionZh: "LUT 管理器、格调标签转换工具与色彩匹配 LUT 生态参考",
    contributionEn: "LUT manager, PhotoStyle tag converter & color-matched LUT ecosystem",
  },
  {
    category: "companion",
    project: "互联监看与定位生态工具集",
    projectEn: "Tethering, Monitoring & GPS Companion Tools",
    author: "sapoepsilon · BorisPatloch · bobelmassri-cpu · SYZ-0319 · velkilllmer · a2972693369-cloud · USER-HFC · tobiasbrummer",
    url: "https://github.com/SYZ-0319/Lumix-S5-Tether",
    contributionZh: "涵盖 lumix-remote、lumix-monitor、Lumix-S5-Tether、USB-tether-monitor-android、lumix-sync-modded、moment-s5 与 lux-lat-long-log GPS 工具",
    contributionEn: "Includes lumix-remote, lumix-monitor, Lumix-S5-Tether, USB-tether-monitor-android, lumix-sync-modded, moment-s5 & lux-lat-long-log GPS",
  },
];

export const RESCUE_LEVELS = [
  {
    level: "L1",
    titleZh: "一键恢复原厂（机内控制中心）",
    titleEn: "One-Click Factory Reset (In-Camera)",
    stepsZh: "进入「插件底座」页选择「一键恢复全部原厂状态」，立刻原子撤销全部已加载插件，不删照片与 LUT。",
    stepsEn: "Open Plugins & Base tab -> Factory Reset to atomically roll back all runtime hooks without deleting photos or LUTs.",
  },
  {
    level: "L2",
    titleZh: "安全熔断与拔卡恢复",
    titleEn: "Safe-Mode Auto-Bypass / Remove SD",
    stepsZh: "若连续 2 次启动异常将自动熔断退回原厂；或直接拔出 SD 卡/重命名 S5_MOD.BIN 即可 100% 恢复纯原厂。",
    stepsEn: "Two consecutive boot faults trigger Safe Mode automatically; removing the SD card or renaming S5_MOD.BIN restores 100% stock immediately.",
  },
  {
    level: "L3",
    titleZh: "刷回官方 V2.90 完整固件",
    titleEn: "Reflash Official V2.90 Firmware",
    stepsZh: "将官方原版 S5___V29.bin 放入卡根目录，通过相机「版本显示 → 固件更新」直接刷回纯原厂固件。",
    stepsEn: "Copy official S5___V29.bin to SD root and run Firmware Update from Version Display.",
  },
  {
    level: "L4",
    titleZh: "通道 4 底层硬件救砖 (MC801.upd)",
    titleEn: "Channel-4 Hardware Rescue (MC801.upd)",
    stepsZh: "本软件内置一键制作 MC801.upd 救砖卡；按住「回放 + AF/AE Lock」拨动开机强制重写全机固件（完整保留所有出厂引导区）。",
    stepsEn: "Use the built-in Rescue Kit to create MC801.upd on SD root, then hold PLAY + AF/AE Lock while powering on.",
  },
];
