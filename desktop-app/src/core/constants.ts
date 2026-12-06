export const OFFICIAL_S5_V29_SHA256 =
  "b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1";
export const OFFICIAL_S5_V29_SIZE = 90_238_464;

export const APP_VERSION = "1.0.1";
export const AUTHOR_GITHUB_NAME = "Lucas-Qh-Lai";
export const AUTHOR_GITHUB_URL = "https://github.com/Lucas-Qh-Lai";
export const PROJECT_REPO_SLUG = "Lucas-Qh-Lai/lumix-s5-all-in-one";
export const PROJECT_REPO_URL = "https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one";
export const PROJECT_RELEASES_URL = "https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one/releases";

export const OFFICIAL_S5_V29_DOWNLOAD_URL =
  "https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/ff/dl/s5_dl.html";
export const OFFICIAL_S5_V29_INFO_URL =
  "https://av.jpn.support.panasonic.com/support/global/cs/dsc/download/ff/dl/s5.html";
export const PROJECT_README_URL = PROJECT_REPO_URL;

export interface UpstreamCredit {
  readonly name: string;
  readonly author: string;
  readonly url: string;
  readonly roleZh: string;
  readonly roleEn: string;
}

export const UPSTREAM_CREDITS: readonly UpstreamCredit[] = [
  {
    name: "LumiMod/Luminol",
    author: "LumiMod",
    url: "https://github.com/LumiMod/Luminol",
    roleZh: "核心开源框架与 6K Open Gate / Cinema Mode / 音频 / LUT 等基础设施研究",
    roleEn: "Core firmware mod framework, 6K Open Gate, Cinema Mode, audio & LUT architecture",
  },
  {
    name: "LumiMod/Lumix_Tool",
    author: "LumiMod",
    url: "https://github.com/LumiMod/Lumix_Tool",
    roleZh: "USB 服务模式工具、s5-emulator 仿真环境与清晰直观的相机按键引导参考",
    roleEn: "USB service mode tooling, s5-emulator, and camera button guide inspiration",
  },
  {
    name: "CeciliaSong/Luminol-S5D",
    author: "CeciliaSong",
    url: "https://github.com/CeciliaSong/Luminol-S5D",
    roleZh: "S5D / S5 机内控制中心及相册回放/系统增强研究参考",
    roleEn: "In-camera Control Center, playback optimization & system enhancements reference",
  },
  {
    name: "shejicat/Luminol-FormatFactory",
    author: "shejicat",
    url: "https://github.com/shejicat/Luminol-FormatFactory",
    roleZh: "格调自由替换（FormatFactory）与录制规格扩展设计思路",
    roleEn: "FormatFactory profile binding & recording format expansion design",
  },
  {
    name: "zhy-666-6/luminol-lut-binding",
    author: "zhy-666-6",
    url: "https://github.com/zhy-666-6/luminol-lut-binding",
    roleZh: "100 槽 SD 卡实时 LUT 绑定与照片格调映射参考",
    roleEn: "100-slot SD real-time LUT binding & photo-style mapping reference",
  },
  {
    name: "huaimin233/DC-S5-Flash-Delay-Fix",
    author: "huaimin233",
    url: "https://github.com/huaimin233/DC-S5-Flash-Delay-Fix",
    roleZh: "TTL 闪光延迟修复与机顶/机械连拍优化研究",
    roleEn: "TTL flash delay fix & mechanical burst optimization research",
  },
  {
    name: "rileydeacon/s5-unlocker",
    author: "rileydeacon",
    url: "https://github.com/rileydeacon/s5-unlocker",
    roleZh: "Open Gate 录制模式、手持高像素与传感器码率对照调研",
    roleEn: "Open Gate, handheld high-res & sensor/bitrate exploration",
  },
  {
    name: "williamwu1234/S5-reverse-engineering-core",
    author: "williamwu1234",
    url: "https://github.com/williamwu1234/S5-reverse-engineering-core",
    roleZh: "DC-S5 固件逆向文档、内存地址地图与分析工具链",
    roleEn: "DC-S5 firmware reverse engineering documentation, memory map & tooling",
  },
  {
    name: "yis2014/Lumix_Tool",
    author: "yis2014",
    url: "https://github.com/yis2014/Lumix_Tool",
    roleZh: "Lumix Tool 社区衍生扩展与固件适配经验",
    roleEn: "Lumix Tool community extensions & firmware adaptation insights",
  },
] as const;

export const COMMUNITY_CONTRIBUTORS = [
  "Siegfried82",
  "qh7574",
  "ybh8341",
  "a2972693369-cloud",
  "lhsheung",
] as const;

export const RESCUE_LEVELS = [
  {
    level: 1,
    titleZh: "控制中心一键恢复原厂",
    titleEn: "Control Center Reset-All",
    detailZh: "进入相机「控制中心 → 6 系统 → 恢复原厂全撤回」，当场清空全部功能恢复出厂状态。",
    detailEn: "In-camera Control Center -> Page 6 System -> Reset All: restores stock state instantly.",
  },
  {
    level: 2,
    titleZh: "拔卡无痛退回原厂",
    titleEn: "SD Card Removal Revert",
    detailZh: "关机取出卡槽 1 存储卡，删除卡根目录的 S5_MOD.BIN；系统两次启动异常也会自动熔断回原厂。",
    detailEn: "Power off, remove Slot-1 SD card, delete S5_MOD.BIN (or auto-safe-mode after 2 faults).",
  },
  {
    level: 3,
    titleZh: "USB 服务模式无损重刷官方固件",
    titleEn: "USB Service Safe Downgrade",
    detailZh: "按第 2 页图示进入 USB 服务模式并完成连接放行，不关机直接进相机菜单刷回官方 V2.90。",
    detailEn: "Enter USB service mode via Step 2, apply bypass, keep power on, and update to V2.90.",
  },
  {
    level: 4,
    titleZh: "通道 4 冷插电池终极盲刷（MC801.upd）",
    titleEn: "Channel-4 Cold-Battery Blind Flash",
    detailZh: "极端无法开机时使用：按本页步骤准备 MC801.upd 急救卡并按顺序冷插电池自动恢复官方固件。",
    detailEn: "Last-resort rescue: build MC801.upd recovery card below and cold-insert battery.",
  },
] as const;

export const TECH_EXCLUSIONS = [
  {
    nameZh: "松下 S9 同款 3K 120fps / 6K XPAN 48p",
    nameEn: "Lumix S9 3K 120fps / 6K XPAN 48p",
    reasonTypeZh: "硬件不支持",
    reasonTypeEn: "Hardware Limit",
    detailZh:
      "S9 搭载新一代 64 位 L² Venus 引擎与高带宽 ISP/编码管线；初代 S5 为 32 位 Cortex-A7，编码上限被 91 MiB 内存池硬件封顶，无法实现 3K 120fps。",
    detailEn:
      "S9 uses a newer 64-bit L2 Venus Engine; original S5 has a 32-bit Cortex-A7 and 91 MiB HEVC pool hardware ceiling.",
  },
  {
    nameZh: "社区 3K Open Gate 48/50/60p (s5-unlocker v2.3)",
    nameEn: "Community 3K Open Gate 48/50/60p",
    reasonTypeZh: "深度改写启动分区 · 暂未纳入",
    reasonTypeEn: "Deep Boot Patch · Omitted",
    detailZh:
      "需对 07_postboot3 与传感模式表做 15 处以上深度内联跳转；为保证本版零 Boot 越界篡改与全量 QEMU 验证通过，暂不在固件内置，详见仓库 README。",
    detailEn:
      "Requires 15+ inline hooks into 07_postboot3 and sensor tables; omitted to uphold Safe-Updater & QEMU guarantees.",
  },
  {
    nameZh: "5.4K Open Gate / 16 帧手持高像素 (0x502) / SD SDR104 超频",
    nameEn: "5.4K Open Gate / 0x502 Hi-Res / SDR104 200MHz",
    reasonTypeZh: "存在死机或写坏危险",
    reasonTypeEn: "Hang / Corruption Risk",
    detailZh:
      "社区实机已证实 5.4K 录影必黑屏挂死、0x502 合成必卡死在 13%、SDR104 缺乏 CMD19 相位校准存在写坏风险，本版永久封禁。",
    detailEn:
      "5.4K hangs on record, 0x502 freezes at 13%, and SDR104 lacks CMD19 phase tuning on original S5 — permanently blocked.",
  },
  {
    nameZh: "完整 81 波长 SpektraFilm 胶片光谱 / 无线 DEVKIT_NET / 2x 放大重解码",
    nameEn: "NEON SpektraFilm / DEVKIT_NET Wi-Fi / 2x Zoom Re-Decode",
    reasonTypeZh: "架构冲突 / 变砖风险 / 上游缺失",
    reasonTypeEn: "ABI / Risk / Missing Upstream",
    detailZh:
      "SpektraFilm 依赖 NEON 浮点违反零浮点安全铁律；DEVKIT_NET 存在已知死机风险；相册 >2x 模糊源自原厂仅读 1920x1280 预览图，尚无成熟插件。",
    detailEn:
      "NEON SpektraFilm breaks zero-VFP rule; DEVKIT_NET carries crash risk; >2x zoom blur reads stock MPF preview.",
  },
] as const;
