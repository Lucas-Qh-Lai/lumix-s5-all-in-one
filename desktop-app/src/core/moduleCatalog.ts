import { createDefaultCcConfigV5, type CcConfigV5 } from "./ccConfigV5";

export type FeatureCategory =
  | "video"
  | "photo"
  | "color"
  | "flash"
  | "monitor"
  | "system"
  | "experimental";

export type RiskBadge = "stable" | "experimental" | "warning" | "blocked";

export interface FeatureModuleItem {
  readonly id: string;
  readonly page: 1 | 2 | 3 | 4 | 5 | 6 | 7;
  readonly category: FeatureCategory;
  readonly titleZh: string;
  readonly titleEn: string;
  readonly descZh: string;
  readonly descEn: string;
  readonly badge: RiskBadge;
  readonly defaultEnabled: boolean;
  readonly lockedBlocked?: boolean;
  readonly estimatedBytes: number;
  readonly hookSlots: number;
  readonly conflictsWith?: readonly string[];
  readonly safetyNoteZh?: string;
  readonly safetyNoteEn?: string;
}

export const CATEGORY_LABELS: Record<
  FeatureCategory,
  { zh: string; en: string; page: number }
> = {
  video: { zh: "视频画质增强", en: "Video & Cinema", page: 1 },
  photo: { zh: "计算摄影 & 语种", en: "Computational Photo", page: 2 },
  color: { zh: "LUT 与胶片格式", en: "Live LUT & Formats", page: 3 },
  flash: { zh: "TTL 闪光与预览", en: "Flash & Preview", page: 4 },
  monitor: { zh: "监看 HUD & 硬件", en: "Monitoring & Hardware", page: 5 },
  system: { zh: "系统定制 & 资源", en: "System & Media Assets", page: 6 },
  experimental: { zh: "实验性功能（谨慎启用）", en: "Experimental (Use with Caution)", page: 7 },
};

export const FEATURE_CATALOG: readonly FeatureModuleItem[] = [
  // Page 1: Video
  {
    id: "video_unlock_v2",
    page: 1,
    category: "video",
    titleZh: "6K Open Gate / True 24p / 全画幅电影格式解锁",
    titleEn: "6K Open Gate / True 24.00p / Cinema Formats",
    descZh: "置顶全传感器 6K、5.9K 与真 24p 电影帧率，解除录制时长与外接监看限制",
    descEn: "Unlocks 6K Open Gate, 5.9K, True 24p, unlimited recording, and uninterrupted HDMI output",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 12800,
    hookSlots: 6,
  },
  {
    id: "cinemascope",
    page: 1,
    category: "video",
    titleZh: "2.39:1 宽银幕 CinemaScope 画幅",
    titleEn: "2.39:1 CinemaScope Widescreen",
    descZh: "直出超宽电影构图比例，无需后期裁切，画面干净无条纹",
    descEn: "Native anamorphic widescreen presets isolated cleanly from Open Gate slots",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 4200,
    hookSlots: 2,
  },
  {
    id: "alli_13",
    page: 1,
    category: "video",
    titleZh: "ALL-I 帧内高码率编码（最高 400Mbps）",
    titleEn: "ALL-I Intra-Frame (Up to 400Mbps)",
    descZh: "开放 4K 400M 与 1080p 200M 高规格帧内编码，大幅提升后期剪辑流畅度与细节",
    descEn: "Unlocks 4K/C4K 400Mbps and 1080p 200Mbps ALL-I intra-frame presets",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 3600,
    hookSlots: 2,
  },
  {
    id: "sq_10bit",
    page: 1,
    category: "video",
    titleZh: "S&Q 10-bit 升格慢动作",
    titleEn: "10-bit S&Q Slow Motion",
    descZh: "在 NTSC 制式下开启 10-bit 1080p 慢动作，并保留 PAL 原厂配置",
    descEn: "Enables 10-bit S&Q slow-motion in NTSC while preserving PAL defaults",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 2400,
    hookSlots: 1,
  },
  {
    id: "hevc_265m",
    page: 1,
    category: "video",
    titleZh: "5.9K 高码率强化（最高 265Mbps）",
    titleEn: "5.9K High Bitrate Boost (Up to 265Mbps)",
    descZh: "提升 5.9K HEVC 码率上限，6K Open Gate 自动锁稳防溢出安全值",
    descEn: "Boosts 5.9K HEVC ceiling while keeping 6K Open Gate within safe encoder limits",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 2200,
    hookSlots: 1,
  },
  {
    id: "cinema_mode",
    page: 1,
    category: "video",
    titleZh: "Cinema Mode 电影级零锐化零降噪",
    titleEn: "Cinema Mode True-Zero NR & Sharpening",
    descZh: "彻底去除 V-Log 机内数码锐化与抹平感，保留自然有机电影颗粒",
    descEn: "Removes in-camera V-Log edge sharpening and noise-reduction smearing",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 1800,
    hookSlots: 2,
  },
  {
    id: "blocked_54k",
    page: 1,
    category: "video",
    titleZh: "5.4K Open Gate（硬件屏蔽）",
    titleEn: "5.4K Open Gate (Blocked)",
    descZh: "实机录影必黑屏死机，已在固件层永久封禁",
    descEn: "Guaranteed black-screen hang on hardware; permanently disabled",
    badge: "blocked",
    defaultEnabled: false,
    lockedBlocked: true,
    estimatedBytes: 0,
    hookSlots: 0,
  },

  // Page 2: Photo
  {
    id: "hhrs_96mp",
    page: 2,
    category: "photo",
    titleZh: "手持 9600 万高像素 + 60 秒长曝光",
    titleEn: "Handheld 96MP Hi-Res + 60s Long Exposure",
    descZh: "稳定 8 帧防抖合成，支持最慢 60 秒长曝且避开原厂卡死路径",
    descEn: "Stable 8-frame handheld high-resolution composite up to 60s shutter",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 6400,
    hookSlots: 3,
  },
  {
    id: "live_nd",
    page: 2,
    category: "photo",
    titleZh: "机内 Live ND 电子减光 + 30 秒延时 AE",
    titleEn: "Electronic Live ND (ND2-ND16) + 30s Timelapse AE",
    descZh: "免外挂滤镜直出 ND2~ND16 慢门流水；延时自动曝光慢门开放至 30 秒",
    descEn: "In-camera ND2-ND16 long-exposure effect plus 30s auto timelapse shutter range",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 7200,
    hookSlots: 3,
  },
  {
    id: "dual_iso",
    page: 2,
    category: "photo",
    titleZh: "双原生 ISO 手动锁定（低增益 / 高增益）",
    titleEn: "Manual Dual Native ISO Lock (LCG / HCG)",
    descZh: "自由锁定高/低原生电路增益，避免拍摄时噪点或动态范围突然跳变",
    descEn: "Manually lock Low or High Native ISO base circuit for consistent noise & DR",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 3100,
    hookSlots: 2,
  },
  {
    id: "cn_lang_27",
    page: 2,
    category: "photo",
    titleZh: "全区域 27 国菜单语言解锁",
    titleEn: "All-Region 27 Menu Languages",
    descZh: "日版或海外水货机身无需拆改即可切换完整简体/繁体中文并持久化保存",
    descEn: "Unlocks all 27 Panasonic menu languages safely in runtime memory",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 2800,
    hookSlots: 3,
  },

  // Page 3: Color
  {
    id: "live_lut_100",
    page: 3,
    category: "color",
    titleZh: "100 个实时 LUT 直出 + 纯黑快捷选色栏",
    titleEn: "100 Live 3D LUTs + Native Quick Bar",
    descZh: "支持 0~100% 混合强度、按格调独立绑定、机身按键呼出，并修复回放偏色过曝",
    descEn: "100 .cube/.vlt LUTs with blending strength, per-style binding, and playback exposure fix",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 18500,
    hookSlots: 5,
    conflictsWith: ["spektrafilm"],
  },
  {
    id: "fmtfac",
    page: 3,
    category: "color",
    titleZh: "机内实况照片（3 秒）与格式转换",
    titleEn: "In-Camera 3s Live Photo & Format Converter",
    descZh: "相机直接生成兼容苹果 / 小红书 / 安卓相册的 3 秒实况照片或 10-bit HEIC",
    descEn: "Saves 3-second motion photos and 10-bit HEIC directly in camera",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 8400,
    hookSlots: 4,
  },
  {
    id: "spektrafilm",
    page: 3,
    category: "color",
    titleZh: "经典胶片日期水印（与实时 LUT 互斥）",
    titleEn: "Retro Film Date Stamp (Mutex with Live LUT)",
    descZh: "按机身时钟在成片角落直印胶片风日期，启用时自动暂停实时 LUT 避免冲突",
    descEn: "Stamps YYYY.MM.DD date cleanly onto JPEGs; suspends Live LUT while active",
    badge: "warning",
    defaultEnabled: false,
    estimatedBytes: 6200,
    hookSlots: 3,
    conflictsWith: ["live_lut_100"],
    safetyNoteZh: "启用日期水印模式时，将自动暂时关闭实时 LUT。",
    safetyNoteEn: "Enabling date stamp automatically pauses Live 3D LUT mode.",
  },

  // Page 4: Flash
  {
    id: "ttl_v45",
    page: 4,
    category: "flash",
    titleZh: "TTL 闪光降延迟与旧灯兼容",
    titleEn: "Fast TTL Pre-Flash & Legacy Strobe Compat",
    descZh: "将 TTL 闪光按下快门延迟降至毫秒级；使用高速同步（HSS）前请在机内切回关闭",
    descEn: "Reduces TTL pre-flash shutter lag dramatically (turn OFF before using HSS)",
    badge: "warning",
    defaultEnabled: true,
    estimatedBytes: 5100,
    hookSlots: 4,
    safetyNoteZh: "使用高速同步（HSS）闪光时，请先在机内将 TTL 优化切回原厂关闭。",
    safetyNoteEn: "Turn TTL optimization OFF in-camera before using High-Speed Sync (HSS).",
  },
  {
    id: "mburst_v14",
    page: 4,
    category: "flash",
    titleZh: "M 档闪光全速连拍不降速（6.66 fps）",
    titleEn: "Full-Speed Manual Flash Burst (6.66 fps)",
    descZh: "解除外接闪光灯下 M 档机械快门被限速的问题，恢复满血连拍体验",
    descEn: "Restores full 6.66 fps mechanical burst speed when using manual flash",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 4200,
    hookSlots: 8,
  },
  {
    id: "flash120_fn2",
    page: 4,
    category: "flash",
    titleZh: "插灯 120Hz 高刷取景 + Fn2 环境光预览",
    titleEn: "120fps Flash Viewfinder + Fn2 Ambient Preview",
    descZh: "外闪下保持 120fps 顺滑取景与追焦，按下 Fn2 即可实时对比现场环境光线",
    descEn: "Keeps 120fps EVF & tracking responsive with flash; adds instant Fn2 ambient preview",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 5800,
    hookSlots: 6,
  },

  // Page 5: Monitor & Hardware
  {
    id: "wfm_cinhud",
    page: 5,
    category: "monitor",
    titleZh: "波形图 / 矢量示波器 + 电影监看安全框",
    titleEn: "Waveform / Vectorscope + Cinema Guides",
    descZh: "支持 3 档透明度调节、角落停靠、2.39:1 / 9:16 安全框与主板实时温度显示",
    descEn: "Adjustable WFM/VSC overlays, 3 opacity levels, aspect frame guides, and live body temp",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 9400,
    hookSlots: 6,
  },
  {
    id: "sd_600ma_fix",
    page: 5,
    category: "monitor",
    titleZh: "SD 卡/相册回放卡顿修复 + 关机合幕防尘",
    titleEn: "SD/Album Playback Lag Fix + Dust-Shutter Guard",
    descZh: "解除开机 SD 卡功耗限流并优化寻址缓存以缓解相册卡顿；安全电压下关机自动合幕",
    descEn: "Removes SD boot power throttling & laggy probe cache to smooth playback; auto-closes shutter safely",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 4600,
    hookSlots: 4,
  },

  // Page 6: System & Assets
  {
    id: "menu_bg_sfx",
    page: 6,
    category: "system",
    titleZh: "自定义菜单壁纸与对焦/开关机音效",
    titleEn: "Custom Menu Wallpaper & Camera Sounds",
    descZh: "写入 SD 卡自定义菜单底图与 28 组音效文件，支持机内静音对焦提示音",
    descEn: "Includes custom menu background artwork and 28 sound slots for SD deployment",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 14800,
    hookSlots: 2,
  },
  {
    id: "pack_sd_luts",
    page: 6,
    category: "system",
    titleZh: "创建 SD 卡 LUT 文件夹与索引清单",
    titleEn: "Create LUT Folder & Index on SD Card",
    descZh: "在存储卡根目录自动准备好 LUT 目录模板，拖入 .cube 文件即可直接加载",
    descEn: "Initializes LUT/ directory and index ready for drag-and-drop .cube LUT files",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 4096,
    hookSlots: 0,
  },

  // Page 7: Dedicated Experimental Menu
  {
    id: "af_boost",
    page: 7,
    category: "experimental",
    titleZh: "AI 对焦追焦增强 [实验·谨慎]",
    titleEn: "AI AF Tracking Boost [Experimental]",
    descZh: "尝试强化连续追踪对焦灵敏度；尚未完成全镜头实机标定，默认安全关闭",
    descEn: "Experimental AF tracking tuning; uncalibrated across all lenses, default off",
    badge: "experimental",
    defaultEnabled: false,
    estimatedBytes: 3400,
    hookSlots: 2,
    safetyNoteZh: "实验性功能，默认关闭，尚未完成全量实机标定，启用风险自负。",
    safetyNoteEn: "Experimental feature; disabled by default, use at your own risk.",
  },
  {
    id: "lidareye",
    page: 7,
    category: "experimental",
    titleZh: "DJI LiDAR 激光跟焦支持 [实验]",
    titleEn: "DJI LiDAR Focus Bridge [Experimental]",
    descZh: "面向外接大疆如影 LiDAR 跟焦器的测试支持，未经真机雷达上电验证，默认关闭",
    descEn: "Experimental external DJI LiDAR focus support; untested on real LiDAR units, default off",
    badge: "experimental",
    defaultEnabled: false,
    estimatedBytes: 2900,
    hookSlots: 7,
    safetyNoteZh: "明确标注未经雷达实机验证，默认关闭。",
    safetyNoteEn: "Untested on real LiDAR hardware; disabled by default.",
  },
  {
    id: "wifi_uhs2",
    page: 7,
    category: "experimental",
    titleZh: "Wi-Fi 开启时保持 UHS-II 高速传图 [实验]",
    titleEn: "Keep UHS-II SD Speed Over Wi-Fi [Experimental]",
    descZh: "阻止连接无线图传时将卡槽 1 自动降速，可能略微增加机身发热或影响无线吞吐",
    descEn: "Prevents Slot-1 downclocking during Wi-Fi; may slightly affect Wi-Fi throughput or thermals",
    badge: "experimental",
    defaultEnabled: false,
    estimatedBytes: 1600,
    hookSlots: 1,
    safetyNoteZh: "实验性选项，默认关闭，无线传输稳定性请自测。",
    safetyNoteEn: "Experimental toggle; disabled by default.",
  },
];

export type SelectionMap = Record<string, boolean>;

export function createDefaultSelection(): SelectionMap {
  const map: SelectionMap = {};
  for (const item of FEATURE_CATALOG) {
    map[item.id] = item.defaultEnabled;
  }
  return map;
}

export function disableAllExperimental(current: SelectionMap): SelectionMap {
  const next: SelectionMap = { ...current };
  for (const item of FEATURE_CATALOG) {
    if (item.category === "experimental") {
      next[item.id] = false;
    }
  }
  return next;
}

export interface PruneSummary {
  enabledCount: number;
  totalSelectableCount: number;
  activeHookSlots: number;
  trimmedModPayloadBytes: number;
  stockPayloadBytes: number;
  savedBytes: number;
  deployMenuBg: boolean;
  deployLutDir: boolean;
  deploySoundsDir: boolean;
  warnings: string[];
  configV5: CcConfigV5;
}

const BASE_LOADER_MOD_BYTES = 18600; // Core CcUI + Control Center framework

export function toggleFeatureWithMutex(
  current: SelectionMap,
  featureId: string,
  nextValue: boolean,
  lang: "zh" | "en" = "zh",
): { next: SelectionMap; notices: string[] } {
  const item = FEATURE_CATALOG.find((x) => x.id === featureId);
  if (!item || item.lockedBlocked) {
    return { next: { ...current }, notices: [] };
  }
  const next: SelectionMap = { ...current, [featureId]: nextValue };
  const notices: string[] = [];

  if (nextValue && item.conflictsWith) {
    for (const conflictId of item.conflictsWith) {
      if (next[conflictId]) {
        next[conflictId] = false;
        const other = FEATURE_CATALOG.find((x) => x.id === conflictId);
        if (other) {
          notices.push(
            lang === "zh"
              ? `互斥联动：已自动取消「${other.titleZh}」以避免与「${item.titleZh}」冲突`
              : `Mutex rule: automatically disabled "${other.titleEn}" to prevent conflict with "${item.titleEn}".`,
          );
        }
      }
    }
  }
  if (nextValue && (item.safetyNoteZh || item.safetyNoteEn)) {
    notices.push(lang === "zh" ? item.safetyNoteZh! : item.safetyNoteEn!);
  }
  return { next, notices };
}

export function evaluateSelection(
  sel: SelectionMap,
  lang: "zh" | "en" = "zh",
): PruneSummary {
  const cfg = createDefaultCcConfigV5();
  const warnings: string[] = [];
  let enabledCount = 0;
  let totalSelectableCount = 0;
  let activeHookSlots = 0;
  let trimmedModPayloadBytes = BASE_LOADER_MOD_BYTES;
  let stockPayloadBytes = BASE_LOADER_MOD_BYTES;

  for (const item of FEATURE_CATALOG) {
    if (item.lockedBlocked) continue;
    totalSelectableCount += 1;
    stockPayloadBytes += item.estimatedBytes;
    if (sel[item.id]) {
      enabledCount += 1;
      activeHookSlots += item.hookSlots;
      trimmedModPayloadBytes += item.estimatedBytes;
    }
  }

  // Map selection flags onto CcConfigV5 byte-for-byte
  cfg.videoUnlock = sel.video_unlock_v2 ? 1 : 0;
  cfg.videoUnlockV2 = sel.video_unlock_v2 ? 2 : 0;
  cfg.cinemascopeMode = sel.cinemascope ? 1 : 0;
  cfg.alliEnable = sel.alli_13 ? 1 : 0;
  cfg.sq10bitEnable = sel.sq_10bit ? 1 : 0;
  cfg.hevcBitrate = sel.hevc_265m ? 2 : 0;
  cfg.cinemaMode = sel.cinema_mode ? 1 : 0;

  cfg.hhrsEnable = sel.hhrs_96mp ? 1 : 0;
  cfg.lvcndStops = sel.live_nd ? 2 : 0;
  cfg.timelapsAe = sel.live_nd ? 1 : 0;
  cfg.dualisoMode = sel.dual_iso ? 0 : 0;
  cfg.cnLangMode = sel.cn_lang_27 ? 1 : 0;
  cfg.afBoostEnable = sel.af_boost ? 1 : 0;
  cfg.lidareyeEnable = sel.lidareye ? 1 : 0;

  if (sel.spektrafilm) {
    cfg.filmDecoMode = 1;
    cfg.lutHotkey = 0;
    cfg.playbackLutFix = sel.live_lut_100 ? 1 : 0;
  } else {
    cfg.filmDecoMode = 0;
    cfg.lutHotkey = sel.live_lut_100 ? 1 : 0;
    cfg.playbackLutFix = sel.live_lut_100 ? 1 : 0;
  }
  cfg.fmtfacMode = sel.fmtfac ? 3 : 0;

  cfg.ttlMode = sel.ttl_v45 ? 1 : 0;
  cfg.ttlCompat = sel.ttl_v45 ? 1 : 0;
  cfg.mburstEnable = sel.mburst_v14 ? 1 : 0;
  cfg.flash120Mode = sel.flash120_fn2 ? 1 : 0;
  cfg.fn2Preview = sel.flash120_fn2 ? 1 : 0;

  cfg.wfmMode = sel.wfm_cinhud ? 1 : 0;
  cfg.wfmOpacityIdx = 0; // Default 75% (SET in Control Center cycles 75%/100%/50%)
  cfg.cinhudMode = sel.wfm_cinhud ? 2 : 0;
  cfg.cinhudAspect = sel.wfm_cinhud ? 1 : 0;
  cfg.sdFixMode = sel.sd_600ma_fix ? 2 : 0;
  cfg.shutoffEnable = sel.sd_600ma_fix ? 1 : 0;
  cfg.wifiUhs2Keep = sel.wifi_uhs2 ? 1 : 0;

  cfg.menuBg = sel.menu_bg_sfx ? 1 : 0;
  cfg.soundMode = sel.menu_bg_sfx ? 2 : 0;

  if (sel.ttl_v45) {
    warnings.push(
      lang === "zh"
        ? "提醒：已启用 TTL 自适应 v4.5；使用高速同步（HSS）闪光前请先切回原厂关闭。"
        : "Note: Adaptive TTL v4.5 is active; switch it OFF before using High-Speed Sync (HSS).",
    );
  }
  if (sel.af_boost || sel.lidareye || sel.wifi_uhs2) {
    warnings.push(
      lang === "zh"
        ? "免责声明：已启用第 7 页 [实验性功能] 开关，尚未完成全量实机标定，请谨慎评估风险。"
        : "Disclaimer: Experimental Page-7 toggles enabled; uncalibrated on full hardware, use at your own risk.",
    );
  }

  return {
    enabledCount,
    totalSelectableCount,
    activeHookSlots,
    trimmedModPayloadBytes,
    stockPayloadBytes,
    savedBytes: Math.max(0, stockPayloadBytes - trimmedModPayloadBytes),
    deployMenuBg: Boolean(sel.menu_bg_sfx),
    deployLutDir: Boolean(sel.pack_sd_luts && sel.live_lut_100),
    deploySoundsDir: Boolean(sel.menu_bg_sfx),
    warnings,
    configV5: cfg,
  };
}

export function buildTrimmedManifestText(sel: SelectionMap): string {
  const lines = [
    "# S5_MODS.LST - Trimmed module manifest generated by LumiDeck",
    "# Mode: Runtime selective activation paired with S5_CC.CFG v5",
  ];
  for (const item of FEATURE_CATALOG) {
    if (item.lockedBlocked) continue;
    lines.push(`${sel[item.id] ? "ON " : "OFF"} ${item.id} page=${item.page} hooks=${item.hookSlots}`);
  }
  return lines.join("\n") + "\n";
}
