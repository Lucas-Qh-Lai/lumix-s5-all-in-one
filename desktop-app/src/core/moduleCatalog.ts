import { createDefaultCcConfigV5, type CcConfigV5 } from "./ccConfigV5";

export type FeatureCategory =
  | "video"
  | "photo"
  | "color"
  | "flash"
  | "monitor"
  | "system";

export type RiskBadge = "stable" | "experimental" | "warning" | "blocked";

export interface FeatureModuleItem {
  readonly id: string;
  readonly page: 1 | 2 | 3 | 4 | 5 | 6;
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
};

export const FEATURE_CATALOG: readonly FeatureModuleItem[] = [
  // Page 1: Video
  {
    id: "video_unlock_v2",
    page: 1,
    category: "video",
    titleZh: "6K Open Gate / True 24p / 4K-A 150M 全量解锁",
    titleEn: "6K Open Gate / True 24.00p / 4K-A 150M",
    descZh: "6 处 Clean Hook + 91 MiB HEVC 码率池守卫，置顶常用电影格式",
    descEn: "6 clean hooks + 91 MiB HEVC pool guardrail, top-of-menu cinema formats",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 12800,
    hookSlots: 6,
  },
  {
    id: "cinemascope",
    page: 1,
    category: "video",
    titleZh: "宽银幕 CinemaScope 24p/25p 画幅",
    titleEn: "CinemaScope Anamorphic 24p/25p",
    descZh: "CS6K / CS4K / UHD Wide / CS3K 全宽比例，物理隔离 Open Gate 越界",
    descEn: "Full-width CinemaScope formats isolated cleanly from Open Gate slots",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 4200,
    hookSlots: 2,
  },
  {
    id: "alli_13",
    page: 1,
    category: "video",
    titleZh: "ALL-I 帧内编码（13 档 400M/200M）",
    titleEn: "ALL-I Intra-Frame (13 Presets 400M/200M)",
    descZh: "解锁 4K / C4K 400Mbps 与 1080p 200Mbps 高质量帧内编码",
    descEn: "Unlocks 4K/C4K 400Mbps and 1080p 200Mbps ALL-I presets",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 3600,
    hookSlots: 2,
  },
  {
    id: "sq_10bit",
    page: 1,
    category: "video",
    titleZh: "S&Q 10-bit 1080p (NTSC 0x0026)",
    titleEn: "S&Q 10-bit 1080p (NTSC 0x0026)",
    descZh: "解锁 10-bit 慢动作采样并完整保留 PAL 原厂 S&Q",
    descEn: "Enables 10-bit S&Q slow-motion while protecting PAL S&Q",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 2400,
    hookSlots: 1,
  },
  {
    id: "hevc_265m",
    page: 1,
    category: "video",
    titleZh: "5.9K HEVC 提速（最高 265Mbps）",
    titleEn: "5.9K HEVC High Bitrate (up to 265Mbps)",
    descZh: "0x00ED 6K OG 强制锁定 <=200M 安全红线，防止硬件溢帧",
    descEn: "Boosts 5.9K bitrate while clamping 0x00ED 6K OG safely to <=200M",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 2200,
    hookSlots: 1,
  },
  {
    id: "cinema_mode",
    page: 1,
    category: "video",
    titleZh: "Cinema Mode 真零锐化零降噪",
    titleEn: "Cinema Mode True-Zero NR & Sharpening",
    descZh: "12 半字原生寄存器清空 V-Log 机内涂抹感与人工锐化",
    descEn: "12-halfword zeroing of in-camera V-Log noise reduction & edge sharpening",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 1800,
    hookSlots: 2,
  },
  {
    id: "blocked_54k",
    page: 1,
    category: "video",
    titleZh: "5.4K Open Gate (0x00EF/0x00F0) — 永久屏蔽",
    titleEn: "5.4K Open Gate (0x00EF/0x00F0) — Hardware Blocked",
    descZh: "上游实机 9/9 开录黑屏挂死，固件层与桌面端双重永久封禁",
    descEn: "9/9 guaranteed black-screen hang on real hardware; permanently disabled",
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
    titleZh: "手持 9600 万高像素 (0x501 8 帧) + 60s 扩展",
    titleEn: "Handheld 96MP Hi-Res (0x501 8-Frame) + 60s Exp",
    descZh: "走安全 0x501 路径与防抖补偿（物理屏蔽卡死 13% 的 0x502）",
    descEn: "Uses safe 0x501 handheld pipeline (blocks deadlocking 0x502 path)",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 6400,
    hookSlots: 3,
  },
  {
    id: "live_nd",
    page: 2,
    category: "photo",
    titleZh: "Live ND 电子减光 (ND2 ~ ND16) + 延时 AE 30s",
    titleEn: "Electronic Live ND (ND2-ND16) + 30s Timelapse AE",
    descZh: "无需外挂 ND 镜直出慢门流水合成，延时 AE 最慢开放至 30s",
    descEn: "Multi-frame electronic ND simulation plus 30s AE-priority timelapse",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 7200,
    hookSlots: 3,
  },
  {
    id: "dual_iso",
    page: 2,
    category: "photo",
    titleZh: "双原生 ISO 手动锁定 (AUTO / LCG / HCG)",
    titleEn: "Manual Dual Native ISO Lock (AUTO / LCG / HCG)",
    descZh: "通过 LDREX/STREX 原子操作切换，杜绝多核竞态",
    descEn: "Lock low/high gain circuits safely via atomic LDREX/STREX writes",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 3100,
    hookSlots: 2,
  },
  {
    id: "cn_lang_27",
    page: 2,
    category: "photo",
    titleZh: "全区域 27 国菜单语言解锁 (纯 RAM)",
    titleEn: "All-Region 27 Menu Languages (RAM Only)",
    descZh: "零 NAND 修改即时切换简中 / 繁中 / 日 / 英等全语种",
    descEn: "Unlocks all 27 Panasonic menu languages in RAM without NAND edits",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 2800,
    hookSlots: 1,
  },
  {
    id: "af_boost",
    page: 2,
    category: "photo",
    titleZh: "SD 流式 AI 对焦追焦增强 [实验]",
    titleEn: "SD Streaming AI AF Boost [Experimental]",
    descZh: "默认关闭；勾选后开启实验性追踪增强开关",
    descEn: "Default off; enables experimental CEVA tracking parameter patch",
    badge: "experimental",
    defaultEnabled: false,
    estimatedBytes: 3400,
    hookSlots: 2,
    safetyNoteZh: "实验性功能，默认关闭，尚未真机上电标定。",
    safetyNoteEn: "Experimental feature; disabled by default pending real-camera validation.",
  },
  {
    id: "lidareye",
    page: 2,
    category: "photo",
    titleZh: "DJI LiDAR 跟焦支持 [实验/未实机]",
    titleEn: "DJI LiDAR Focus Support [Experimental]",
    descZh: "默认关闭；开启 S5D 伪装与 PTP 门禁旁路，实机未测",
    descEn: "Default off; experimental S5D PTP spoofing for external LiDAR",
    badge: "experimental",
    defaultEnabled: false,
    estimatedBytes: 2900,
    hookSlots: 2,
    safetyNoteZh: "明确标注为 [未实机验证]，默认关闭。",
    safetyNoteEn: "Explicitly marked untested on real hardware; disabled by default.",
  },

  // Page 3: Color
  {
    id: "live_lut_100",
    page: 3,
    category: "color",
    titleZh: "100 个 SD 卡实时 3D LUT + S5II Fn 快捷栏",
    titleEn: "100 SD Card Live 3D LUTs + S5II Quick Bar",
    descZh: "含 0%–100% 强度融合、按格调绑定、Direct-YCbCr 直出烘焙与防回放双叠",
    descEn: "100 .cube/.vlt slots, opacity blending, Fn quick bar & playback anti-double fix",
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
    titleZh: "机内流式格式工厂 FMTFAC (HSP→HIF / S5M2 RW2 / 实况 3s)",
    titleEn: "Format Factory FMTFAC (HLG->HEIC / S5M2 RW2 / 3s Live)",
    descZh: "机内直接生成 iOS / 小红书 / OPPO 通用 3 秒实况照片",
    descEn: "Writes 3-second motion photos and modernized container metadata in-camera",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 8400,
    hookSlots: 3,
  },
  {
    id: "spektrafilm",
    page: 3,
    category: "color",
    titleZh: "SpektraFilm 物理胶片模拟 [Beta]",
    titleEn: "SpektraFilm Physical Emulation [Beta]",
    descZh: "与实时 3D LUT 引擎运行期互斥；勾选将自动挂起实时 LUT 烘焙",
    descEn: "Mutually exclusive with Live 3D LUT at runtime; enabling suspends LUT baking",
    badge: "warning",
    defaultEnabled: false,
    estimatedBytes: 6200,
    hookSlots: 3,
    conflictsWith: ["live_lut_100"],
    safetyNoteZh: "开启 SpektraFilm [Beta] 时，机内与配置将自动关闭实时 LUT 烘焙以避免冲突。",
    safetyNoteEn: "Enabling SpektraFilm [Beta] automatically suspends Live 3D LUT baking.",
  },

  // Page 4: Flash
  {
    id: "ttl_v45",
    page: 4,
    category: "flash",
    titleZh: "TTL 闪光自适应 v4.5 (110~130ms → 19~35ms) + 旧灯兼容",
    titleEn: "Adaptive TTL v4.5 Latency Fix (19-35ms) + Legacy Compat",
    descZh: "大幅缩短预闪延时；使用高速同步（HSS）时请先在控制中心切回原厂关闭",
    descEn: "Dramatically reduces TTL pre-flash lag; turn OFF before using HSS",
    badge: "warning",
    defaultEnabled: true,
    estimatedBytes: 5100,
    hookSlots: 4,
    safetyNoteZh: "使用高速同步（HSS）闪光时务必先关闭 TTL 优化，否则会过曝。",
    safetyNoteEn: "Must switch back to Stock OFF before using High-Speed Sync (HSS).",
  },
  {
    id: "mburst_v14",
    page: 4,
    category: "flash",
    titleZh: "MBURST v1.4 M 档闪光连拍不降速 (3.55 → 6.66 fps)",
    titleEn: "MBURST v1.4 Manual Flash Burst Fix (6.66 fps)",
    descZh: "专用 0x86378700 洞穴 8 Hook，零冲突消除 M 档连拍降速",
    descEn: "Dedicated 0x86378700 cave (8 hooks) restoring full mechanical burst speed",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 4200,
    hookSlots: 8,
  },
  {
    id: "flash120_fn2",
    page: 4,
    category: "flash",
    titleZh: "插灯解锁 EVF 120fps + Fn2 闪光环境光实时预览",
    titleEn: "120fps Flash EVF + Fn2 Live Ambient Preview",
    descZh: "含 DFD 退出保护、TBL18 修复与 ISO 到顶不退出修补",
    descEn: "Includes DFD exit guard, TBL18 fix, and Fn2 ISO ceiling fix",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 5800,
    hookSlots: 5,
  },

  // Page 5: Monitor & Hardware
  {
    id: "wfm_cinhud",
    page: 5,
    category: "monitor",
    titleZh: "硬件 WFM 波形图 / 矢量图 + 电影 HUD (NTC 温度/安全框)",
    titleEn: "Hardware Waveform / Vectorscope + Cinema HUD (NTC Temp)",
    descZh: "OpenVG 硬件级示波器叠加四角停靠，实时换算主板温度与 2.39:1 框线",
    descEn: "Hardware luminance waveform/vectorscope plus NTC thermal & frame-guide HUD",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 9400,
    hookSlots: 4,
  },
  {
    id: "sd_600ma_fix",
    page: 5,
    category: "monitor",
    titleZh: "SD 槽 600mA 限流突破 + 盲探优化 + 关机防尘合幕",
    titleEn: "SD 600mA Power Fix + Quick Fallback + Safe Curtain",
    descZh: "安全 Hook 0x064BBE6A/0x063CA3AE，绝不超频 SDR104、绝不改禁区 0x063C1982",
    descEn: "Safe runtime UHS-I current negotiation (no SDR104 overclock, no 0x063C1982 edit)",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 4600,
    hookSlots: 3,
  },
  {
    id: "wifi_uhs2",
    page: 5,
    category: "monitor",
    titleZh: "Wi-Fi 开启时维持槽 1 UHS-II 速率 [实验]",
    titleEn: "Keep UHS-II Speed During Wi-Fi [Experimental]",
    descZh: "默认关闭；开启后屏蔽 Wi-Fi 触发的槽 1 降速，可能略影响 2.4GHz 吞吐",
    descEn: "Default off; bypasses UHS-II downclocking when Wi-Fi is active",
    badge: "experimental",
    defaultEnabled: false,
    estimatedBytes: 1600,
    hookSlots: 1,
    safetyNoteZh: "实验性选项，默认关闭。",
    safetyNoteEn: "Experimental toggle; disabled by default.",
  },

  // Page 6: System & Assets
  {
    id: "menu_bg_sfx",
    page: 6,
    category: "system",
    titleZh: "自定义菜单壁纸 (MENU_BG.BIN) + 28 组自定义音效",
    titleEn: "Custom Menu Wallpaper (MENU_BG.BIN) + 28 WAV Sounds",
    descZh: "取消勾选则在部署 SD 卡时同步剔除 MENU_BG.BIN 与音效目录",
    descEn: "Unchecking trims MENU_BG.BIN and SOUNDS/ from SD deployment",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 14800,
    hookSlots: 2,
  },
  {
    id: "pack_sd_luts",
    page: 6,
    category: "system",
    titleZh: "生成 SD 卡 LUT\\ 示例槽位与 LIST.TXT 目录清单",
    titleEn: "Deploy Sample LUT\\ Directory & LIST.TXT",
    descZh: "随卡创建兼容 100 槽位的 LUT/LIST.TXT，可随时拖入 .cube/.vlt",
    descEn: "Creates LUT/LIST.TXT scaffolding for up to 100 SD LUTs",
    badge: "stable",
    defaultEnabled: true,
    estimatedBytes: 4096,
    hookSlots: 0,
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
  if (sel.af_boost || sel.lidareye) {
    warnings.push(
      lang === "zh"
        ? "已勾选 [实验] 对焦/LiDAR 模块，尚未完成实体真机实测。"
        : "Experimental AF/LiDAR modules enabled; not yet validated on real hardware.",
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
    "# S5_MODS.LST - Trimmed module manifest generated by LUMIX S5 Companion V2",
    "# Mode: Runtime selective activation paired with S5_CC.CFG v5",
  ];
  for (const item of FEATURE_CATALOG) {
    if (item.lockedBlocked) continue;
    lines.push(`${sel[item.id] ? "ON " : "OFF"} ${item.id} page=${item.page} hooks=${item.hookSlots}`);
  }
  return lines.join("\n") + "\n";
}
