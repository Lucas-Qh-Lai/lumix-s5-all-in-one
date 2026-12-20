import { CcDiskCfgV6, createDefaultCcConfigV6 } from "./ccConfigV5.js";

export type ModuleCategory =
  | "video"
  | "af"
  | "photo"
  | "color"
  | "live"
  | "flash"
  | "monitor"
  | "system";

export interface PluginFileSpec {
  id: number;
  filename: string;
  category: ModuleCategory;
  nameZh: string;
  nameEn: string;
  slotAddr: string;
}

export const PLUGIN_FILES: PluginFileSpec[] = [
  { id: 0, filename: "S5_VID.S5P",   category: "video",   nameZh: "视频音频插件", nameEn: "Video & Audio",         slotAddr: "0x07150000" },
  { id: 1, filename: "S5_AF.S5P",    category: "af",      nameZh: "对焦增强插件", nameEn: "AF Enhancement",        slotAddr: "0x07168000" },
  { id: 2, filename: "S5_PHOTO.S5P", category: "photo",   nameZh: "摄影计算插件", nameEn: "Photo & Computational", slotAddr: "0x07178000" },
  { id: 3, filename: "S5_COLOR.S5P", category: "color",   nameZh: "色彩胶片插件", nameEn: "Color LUT & Film",      slotAddr: "0x0718C000" },
  { id: 4, filename: "S5_LIVE.S5P",  category: "live",    nameZh: "实况工坊插件", nameEn: "Live Photo & Formats",  slotAddr: "0x071A8000" },
  { id: 5, filename: "S5_FLASH.S5P", category: "flash",   nameZh: "闪光优化插件", nameEn: "Flash Optimizer",       slotAddr: "0x071BC000" },
  { id: 6, filename: "S5_MON.S5P",   category: "monitor", nameZh: "监看合幕插件", nameEn: "Pro Monitor & Shutoff", slotAddr: "0x071CC000" },
  { id: 7, filename: "S5_SYS.S5P",   category: "system",  nameZh: "存储互联插件", nameEn: "Storage & Connectivity",slotAddr: "0x071E0000" },
];

export interface ModuleItem {
  id: string;
  pluginId: number;
  category: ModuleCategory;
  nameZh: string;
  nameEn: string;
  summaryZh: string;
  summaryEn: string;
  defaultEnabled: boolean; // v1.2.0: ALWAYS false (clean all-off testing baseline!)
  warningZh?: string;
  warningEn?: string;
}

export const MODULE_CATALOG: ModuleItem[] = [
  /* 0. Video & Audio (S5_VID.S5P) */
  {
    id: "video_menu_preset",
    pluginId: 0,
    category: "video",
    nameZh: "原生视频菜单智能分类与精简排序",
    nameEn: "Native Video Menu Smart Sort & Curated Views",
    summaryZh: "自动将相机原生视频格式列表按 6K→5.9K→3K→C4K→4K→FHD 分组排序，支持电影精选/日常精简视图，选格式更直观快捷。",
    summaryEn: "Auto-sorts the native REC QUALITY menu (6K→5.9K→3K→C4K→4K→FHD) with Cinema/Compact curated views.",
    defaultEnabled: false,
  },
  {
    id: "video_unlock",
    pluginId: 0,
    category: "video",
    nameZh: "6K 片门全开 / 5.9K / 解除 30 分钟限制",
    nameEn: "6K Open Gate / 5.9K / Unlimited REC",
    summaryZh: "完整保留全部原厂视频档位，同时新增 6K 片门全开、5.9K 全画幅并解除 30 分钟单段录影上限。",
    summaryEn: "Unlocks 6K Open Gate, 5.9K Full Frame and unlimited recording while keeping all factory modes.",
    defaultEnabled: false,
  },
  {
    id: "video_3k_og",
    pluginId: 0,
    category: "video",
    nameZh: "3K 片门全开高帧率 (48/50/60p)",
    nameEn: "3K Open Gate High-FPS (48/50/60p)",
    summaryZh: "低果冻高帧率全传感器录影，并已修正切换回拍照模式时的画幅比例保护。",
    summaryEn: "Low rolling-shutter high-fps Open Gate with still-photo aspect ratio protection.",
    defaultEnabled: false,
  },
  {
    id: "video_true24p",
    pluginId: 0,
    category: "video",
    nameZh: "全套 True 24.00p 电影帧率",
    nameEn: "Full True 24.00p Cinema Suite",
    summaryZh: "解锁片门全开、C4K、4K UHD 与 4K 4:3 的真 24.00p 电影帧率，菜单正常亮起不灰显。",
    summaryEn: "Unlocks true 24.00p across Open Gate, C4K, 4K UHD & 4K 4:3 with proper NTSC menu admission.",
    defaultEnabled: false,
  },
  {
    id: "video_s35_48p",
    pluginId: 0,
    category: "video",
    nameZh: "Super35 4K 48p",
    nameEn: "Super35 4K 48p",
    summaryZh: "APS-C 裁切下 4K 48p 升格录制，兼顾电影感与长焦视角。",
    summaryEn: "APS-C / Super35 4K 48p recording mode.",
    defaultEnabled: false,
  },
  {
    id: "video_alli",
    pluginId: 0,
    category: "video",
    nameZh: "ALL-I 13 档帧内高码率",
    nameEn: "ALL-I 13 Intra-Frame Modes",
    summaryZh: "解锁 13 档全帧内编码 MOV 规格，后期剪辑更流畅（建议搭配 V60/V90 存储卡）。",
    summaryEn: "Unlocks 13 ALL-I intra-frame MOV formats (V60/V90 card recommended).",
    defaultEnabled: false,
  },
  {
    id: "video_sq10bit",
    pluginId: 0,
    category: "video",
    nameZh: "10-bit 4:2:2 慢动作 S&Q",
    nameEn: "10-bit 4:2:2 S&Q Slow Motion",
    summaryZh: "将 1080p S&Q 升格慢动作由 8-bit 升级为 10-bit 4:2:2 色深。",
    summaryEn: "Upgrades 1080p S&Q slow motion from 8-bit to 10-bit 4:2:2.",
    defaultEnabled: false,
  },
  {
    id: "video_hevc_boost",
    pluginId: 0,
    category: "video",
    nameZh: "HEVC 250M/265M 高码率突破",
    nameEn: "HEVC High Bitrate (250/265M)",
    summaryZh: "在严格保护缓存安全的前提下提升 5.9K 编码码率，画面暗部细节更扎实。",
    summaryEn: "Safely lifts 5.9K HEVC bitrate while keeping 6K OG within safe buffer ceilings.",
    defaultEnabled: false,
  },
  {
    id: "video_mp4_lite",
    pluginId: 0,
    category: "video",
    nameZh: "MP4 Lite 省卡低码率模式",
    nameEn: "MP4 Lite Card-Saving Mode",
    summaryZh: "大幅节省录制空间与写卡压力，适合长时间会议、花絮与旅行记录（与高码率互斥）。",
    summaryEn: "Reduces video bitrate safely for long-form shoots (mutually exclusive with High Bitrate).",
    defaultEnabled: false,
  },
  {
    id: "video_desqueeze",
    pluginId: 0,
    category: "video",
    nameZh: "1.65× / 1.25× 变形镜头实时反挤压",
    nameEn: "1.65x / 1.25x Anamorphic Desqueeze",
    summaryZh: "机内实时拉伸变形宽银幕预览画面，设置自动持久保存。",
    summaryEn: "Persistent in-camera 1.65x / 1.25x anamorphic liveview desqueeze.",
    defaultEnabled: false,
  },
  {
    id: "video_hdmi",
    pluginId: 0,
    category: "video",
    nameZh: "录影不断流 HDMI & 1080p 兼容输出",
    nameEn: "Live HDMI & 1080p Output",
    summaryZh: "6K/5.9K 录影时保持外接监视器画面不断流，兼容仅支持 1080p 的图传与监视器。",
    summaryEn: "Keeps HDMI live during 6K/5.9K recording with 1080p compatibility.",
    defaultEnabled: false,
  },
  {
    id: "video_lpcm24",
    pluginId: 0,
    category: "video",
    nameZh: "24-bit 48 kHz 无损音频录制",
    nameEn: "24-bit 48 kHz Lossless Audio",
    summaryZh: "在 MOV 录制中为内置与外接 3.5mm 麦克风启用 24-bit 宽动态无损录音。",
    summaryEn: "Enables 24-bit 48 kHz LPCM audio for internal & 3.5mm mics in MOV.",
    defaultEnabled: false,
  },
  {
    id: "cinema_mode",
    pluginId: 0,
    category: "video",
    nameZh: "Cinema Mode (V-Log 零锐化零降噪) + 3D 降噪关闭",
    nameEn: "Cinema Mode (0% Sharp/NR) + 3D NR Off",
    summaryZh: "去除数码味锐化与涂抹降噪，保留纯净胶片质感颗粒。",
    summaryEn: "Disables artificial sharpening, 2D NR & hardware 3D temporal NR for clean organic footage.",
    defaultEnabled: false,
  },

  /* 1. AF Enhancement (S5_AF.S5P) */
  {
    id: "af_enhance",
    pluginId: 1,
    category: "af",
    nameZh: "AF 对焦增强（视频抗抽搐 / 疾速抓拍 / 均衡）",
    nameEn: "AF Enhancement (Anti-Pulse / Snap / Balanced)",
    summaryZh: "抑制视频追焦前后细微呼吸与拉风箱，同时在主体真实移动时零延迟果断跟焦，支持 4 种风格即时切换。",
    summaryEn: "Suppresses video AF-C pulsing/hunting with zero-latency release on real motion; 4 selectable profiles.",
    defaultEnabled: false,
  },
  {
    id: "af_afs_enhance",
    pluginId: 1,
    category: "af",
    nameZh: "AF-S 单次对焦极速精准（微步细化 + 防假绿框）",
    nameEn: "AF-S Fast & Precision (Micro-Step + Anti-False-Lock)",
    summaryZh: "远距加速粗跳、近峰细化 25% 微步长提升大光圈精度，高信噪比快锁且暗光抑制假合焦。",
    summaryEn: "Boosts long-defocus jump, refines near-peak micro-step by 25% for fast primes & prevents dim false-locks.",
    defaultEnabled: false,
  },
  {
    id: "af_cdnn_sd",
    pluginId: 1,
    category: "af",
    nameZh: "AI 主体识别模型（接管对焦并屏蔽原厂识别）",
    nameEn: "Custom AI Subject Recognition (Overrides Stock Detectors)",
    summaryZh: "自由选择 11 档对焦主体（机内支持纵向快捷子菜单直选），模式 2 接入 HUMAN_EYE.BIN 专精模型（缺失时自动回退至人/眼掩码），模式 3 仅限猫狗（0x0C），模式 0 保留原厂 NAND 备用。",
    summaryEn: "11 selectable subject modes with a native-style vertical quick-picker. Mode 2 uses HUMAN_EYE.BIN (graceful fallback to SMALL_EYE/ALL_SUBJECTS 0x03), Mode 3 is pure mammal 0x0C, and Mode 0 keeps stock NAND backup.",
    defaultEnabled: false,
  },
  {
    id: "af_box_osd_hide",
    pluginId: 1,
    category: "af",
    nameZh: "纯净取景（隐藏 AI 识别框但保持对焦）",
    nameEn: "Clean LiveView (Hide AI Boxes While Tracking)",
    summaryZh: "隐藏屏幕上的 AI 框线叠加层，同时后台继续正常识别与追焦；进入原厂菜单时始终自动隐藏框线。",
    summaryEn: "Hides AI box OSD overlays while keeping AF tracking active; native Panasonic menus always auto-hide overlays.",
    defaultEnabled: false,
  },
  {
    id: "af_touch_track",
    pluginId: 1,
    category: "af",
    nameZh: "多目标 AI 框触控切换（不干扰原厂点选对焦）",
    nameEn: "Multi-Target AI Box Tap-Switch (Zero Touch-AF Conflict)",
    summaryZh: "仅在画面存在 ≥2 个 AI 目标且直接点中副目标框时切换主对焦，其余区域 100% 透传给原厂触摸对焦。",
    summaryEn: "Only intercepts direct taps on secondary AI boxes when >=2 targets exist; all other touches pass straight to stock Touch AF.",
    defaultEnabled: false,
  },

  /* 2. Photo & Computational (S5_PHOTO.S5P) */
  {
    id: "hhrs_96mp",
    pluginId: 2,
    category: "photo",
    nameZh: "手持 9600 万高像素 + 60 秒长曝 / 高 ISO 扩展",
    nameEn: "Handheld 96MP + 60s Long Exposure / High ISO",
    summaryZh: "采用稳健 8 帧防抖合成方案，支持手持拍摄 96MP 高分辨率照片，并扩展长曝光至 60 秒与更高 ISO。",
    summaryEn: "Stable 8-frame handheld 96MP mode plus 60s exposure & ISO 204800 / Auto 51200 extension.",
    defaultEnabled: false,
  },
  {
    id: "burst_hplus_dial2",
    pluginId: 2,
    category: "photo",
    nameZh: "驱动拨盘 II 专属 H+ 高速电快（保留原厂 H）",
    nameEn: "Drive Dial II Dedicated H+ Mode (Stock H Preserved)",
    summaryZh: "驱动拨盘 I 100% 保持原厂 H；拨盘 II 自动切换为静默 12-bit 电子快门高速连拍，可与 AF-C 提速同时开启。",
    summaryEn: "Keeps Dial I 100% stock H while Dial II engages silent 12-bit E-Shutter H+ burst; freely combinable with AF-C speedup.",
    defaultEnabled: false,
  },
  {
    id: "burst_es",
    pluginId: 2,
    category: "photo",
    nameZh: "电子快门 12-bit 高速连拍提速 (~10–12fps)",
    nameEn: "12-bit E-Shutter High-Speed Burst (~10–12fps)",
    summaryZh: "移除电子快门帧间人工等待并启用 12-bit 模式，显著提升电子快门连拍速度（不与其他连拍开关冲突）。",
    summaryEn: "Removes artificial inter-frame E-Shutter waits and uses calibrated 12-bit readout (~10–12 fps, independent toggle).",
    defaultEnabled: false,
  },
  {
    id: "burst_afc_12bit",
    pluginId: 2,
    category: "photo",
    nameZh: "AF-C 连续追焦连拍提速（机械 + 电快双生效）",
    nameEn: "AF-C Continuous Burst Speedup (Mech + E-Shutter)",
    summaryZh: "缩短 AF-C 连拍帧间 3-VD 同步等待并允许机械与电子快门同时提速，可与 12-bit 电快和 H+ 自由叠加。",
    summaryEn: "Cuts AF-C inter-frame 3-VD sync holds for both mechanical & electronic shutters; freely combinable with E-Shutter speedup.",
    defaultEnabled: false,
  },
  {
    id: "burst_bracket_fast",
    pluginId: 2,
    category: "photo",
    nameZh: "包围曝光高速连拍（AEB 帧间零延迟）",
    nameEn: "Fast Exposure Bracketing (Zero AEB Delay)",
    summaryZh: "缩短自动包围曝光（AEB）每张照片之间的间隔等待，独立开关可随时叠加开启。",
    summaryEn: "Minimizes inter-frame delay during Auto Exposure Bracketing (independent toggle).",
    defaultEnabled: false,
  },
  {
    id: "burst_eshut_sound",
    pluginId: 2,
    category: "photo",
    nameZh: "电子快门高速连拍提示音（独立音效通道）",
    nameEn: "Electronic Shutter Burst Click Sound",
    summaryZh: "高速电子快门连拍时通过独立非阻塞音效通道播放清脆快门声，避免无声误判是否出片。",
    summaryEn: "Plays a crisp non-blocking shutter click via the hardware SFX mailbox during silent E-Shutter bursts.",
    defaultEnabled: false,
  },
  {
    id: "burst_6k_boost",
    pluginId: 2,
    category: "photo",
    nameZh: "6K 照片 260M 高画质 / GOP3 预连拍增强",
    nameEn: "6K Photo 260M High-Bitrate / GOP3 Pre-Burst",
    summaryZh: "提升 6K 照片与 6K 预连拍模式码率至 260M 并缩短 GOP 长度，单帧抓拍细节更清晰。",
    summaryEn: "Boosts 6K Photo & 6K Pre-Burst bitrate to 260 Mbps with shorter GOP3 structure for cleaner stills.",
    defaultEnabled: false,
  },
  {
    id: "live_nd",
    pluginId: 2,
    category: "photo",
    nameZh: "高画质高速机内 Live ND (ND2–ND16)",
    nameEn: "High-Quality In-Camera Live ND (ND2–ND16)",
    summaryZh: "免外挂减光镜直接拍出丝滑水流与拉丝云彩，采用随机舍入高精度 14-bit RAW 合成。",
    summaryEn: "Built-in electronic ND2..ND16 via stochastic-rounded 14-bit Bayer RAW averaging.",
    defaultEnabled: false,
  },
  {
    id: "timelapse_ae",
    pluginId: 2,
    category: "photo",
    nameZh: "延时摄影 AE 优先扩展至 30 秒",
    nameEn: "Time-Lapse AE Priority (up to 30s)",
    summaryZh: "日转夜大光比延时拍摄自动平稳过渡曝光，最长支持 30 秒快门。",
    summaryEn: "Smooth day-to-night holy-grail time-lapse auto-exposure down to 30 seconds.",
    defaultEnabled: false,
  },
  {
    id: "dual_iso",
    pluginId: 2,
    category: "photo",
    nameZh: "手动双原生 ISO 安全锁定",
    nameEn: "Manual Dual Native ISO Lock",
    summaryZh: "按需手动锁定低增益或高增益电路，纯内存原子切换不擦写机身芯片。",
    summaryEn: "Manually locks Low or High native ISO gain circuit safely in RAM.",
    defaultEnabled: false,
  },
  {
    id: "hzoom",
    pluginId: 2,
    category: "photo",
    nameZh: "1.00×–3.00× 无级裁切与混合变焦",
    nameEn: "1.00x–3.00x Stepless Hybrid Crop Zoom",
    summaryZh: "定焦镜头也能实现 1.00×–3.00× 顺滑变焦，自动写入真实等效焦距 EXIF，按确定键可快捷归位。",
    summaryEn: "Stepless 1.00x–3.00x crop zoom with accurate equivalent focal length EXIF & quick reset.",
    defaultEnabled: false,
  },
  {
    id: "beauty",
    pluginId: 2,
    category: "photo",
    nameZh: "机内人像美肤 / 去瑕疵",
    nameEn: "In-Camera Portrait Beauty Retouch",
    summaryZh: "保留自然皮肤纹理的轻度人像修饰，支持自然/柔肤/精修三档，关闭即释放内存。",
    summaryEn: "Texture-preserving skin retouch in 3 levels with on-demand memory release.",
    defaultEnabled: false,
  },

  /* 3. Color LUT & Film (S5_COLOR.S5P) */
  {
    id: "lut_system",
    pluginId: 3,
    category: "color",
    nameZh: "SD 流式 .cube LUT + 双 33^3 串联 + 4×4 抖动 + 防双叠 + Fn 栏",
    nameEn: "Streaming SD .cube + Dual-33^3 + 4x4 Dither + Fn Bar",
    summaryZh: "2 KiB 流式解析 A:\\LUT\\*.cube（17/33/65 阶）；双 LUT 启用 12-bit Q4 双 33^3 串联（实测 Log→709 均值误差降 67.7%），支持格调绑定与回放防双叠。",
    summaryEn: "2 KiB streaming A:\\LUT\\*.cube parser (17/33/65) with Q4 12-bit Dual-33^3 chaining (-67.7% mean error vs 17^3 pre-bake), style bind & playback fix.",
    defaultEnabled: false,
  },
  {
    id: "spektrafilm",
    pluginId: 3,
    category: "color",
    nameZh: "81 波长 SpektraFilm 物理胶片模拟 + 拍立得画框与日期",
    nameEn: "81-Wavelength SpektraFilm + Polaroid Frame & Date",
    summaryZh: "8 款经典物理胶片色彩与复古拍立得白边/4:5 竖框/日期水印，菜单内可直接与实时 LUT 无感切换无需重启。",
    summaryEn: "8 physical film simulations & Polaroid white/4:5 frames with quartz date, switchable in-menu without reboot.",
    defaultEnabled: false,
  },

  /* 4. Live Photo & Format Factory (S5_LIVE.S5P) */
  {
    id: "fmtfac",
    pluginId: 4,
    category: "live",
    nameZh: "真·实况照片工坊 + HLG 转 10-bit HEIC + RW2 兼容标识",
    nameEn: "True Live Photo + HLG->HEIC + RW2 Compatibility",
    summaryZh: "拍照模式可开启 6K 24p 3 秒实况照片（屏幕显示「实况模式」、重启自动关闭，绝不影响正常录像时长），并支持 HLG 转 HEIC 与 RW2 兼容。",
    summaryEn: "Still-mode 6K 24p 3s Live Photo (auto-OFF on reboot, zero impact on normal video), plus HLG->HEIC & RW2 S5M2 tag.",
    defaultEnabled: false,
  },

  /* 5. Flash & Pro Monitoring (S5_FLASH.S5P & S5_MON.S5P) */
  {
    id: "ttl_flash",
    pluginId: 5,
    category: "flash",
    nameZh: "TTL 预闪降延迟 + 副厂兼容 + 120Hz 取景 + M/TTL 全速连拍",
    nameEn: "TTL Lag Fix + 3rd-Party Compat + 120Hz EVF + Fast Burst",
    summaryZh: "大幅缩短外闪快门延迟、插灯自动 120Hz 高刷取景、M 档与 TTL 外闪高速连拍（含开启前 HSS 安全警告）。",
    summaryEn: "Cuts TTL lag, auto 120Hz EVF with flash, M/TTL continuous flash burst with automatic HSS safety warning.",
    defaultEnabled: false,
    warningZh: "使用高速同步 (HSS) 拍摄前请务必关闭 TTL 预闪降延迟优化，以免画面过曝。",
    warningEn: "Always disable TTL lag optimization before shooting High-Speed Sync (HSS) to avoid overexposure.",
  },
  {
    id: "pro_monitor",
    pluginId: 6,
    category: "monitor",
    nameZh: "硬件波形图 / 矢量图 / 电影 HUD / 5 档安全框 / 电量三温面板",
    nameEn: "Hardware WFM/VSC + Cinema HUD + 5 Guides + Battery/Temp",
    summaryZh: "四角可停靠硬件示波器、全套 5 种安全框（含 16:9 与 4:5）、非线性真实电量百分比与三路机身/传感器温度。",
    summaryEn: "Hardware waveform/vectorscope, all 5 frame guides (incl. 16:9 & 4:5), true Li-ion % & 3-sensor temperatures.",
    defaultEnabled: false,
  },
  {
    id: "cinema_assist",
    pluginId: 6,
    category: "monitor",
    nameZh: "同步扫描 ±0.1Hz + Gyroflow 500Hz + LCD 伪色 + 景深焦点图",
    nameEn: "Synchro Scan +-0.1Hz + Gyroflow 500Hz + False Color + Focus Map",
    summaryZh: "消除灯光频闪条纹、随片生成 Gyroflow 防抖运动轨迹、仅 LCD 生效的纯净伪色监看以及直观色带景深焦点图。",
    summaryEn: "Eliminates flicker via +-0.1Hz Synchro Scan, 500Hz Gyroflow logs, LCD-only False Color & visual Focus Map.",
    defaultEnabled: false,
  },
  {
    id: "shutoff",
    pluginId: 6,
    category: "monitor",
    nameZh: "每次关机自动闭合快门帘护尘",
    nameEn: "Persistent Shutter Close on Power-Off",
    summaryZh: "彻底修复旧版只关一次的问题，支持「仅下次关机」与「每次关机自动合幕」，换镜头有效防尘。",
    summaryEn: "Fixed warm-reboot re-arm bug; reliably closes mechanical shutter on every power-off to protect the sensor.",
    defaultEnabled: false,
  },

  /* 6. Storage, System & Connectivity (S5_SYS.S5P) */
  {
    id: "sd_speed_pb",
    pluginId: 7,
    category: "system",
    nameZh: "相册回放 3.77× 极速加速 + SD 供电提速 + 安全格式化保护",
    nameEn: "3.77x Playback Speedup + SD Power Boost + Safe Format",
    summaryZh: "彻底消除进相册与切图卡顿，加速存储卡读写，并在机内误点格式化时保护插件、配置与 100 个 LUT 不丢失。",
    summaryEn: "Eliminates playback lag (3.77x faster), boosts SD power safely, and protects mods/LUTs from accidental format.",
    defaultEnabled: false,
  },
  {
    id: "lang_theme_sfx",
    pluginId: 7,
    category: "system",
    nameZh: "27 国语言 + 自定义壁纸（防闪烁）+ 28 组音效重采样 + 静音",
    nameEn: "27 Languages + Anti-Flicker Wallpaper + 48kHz SFX + Mute",
    summaryZh: "无缝解锁全区域菜单语言、支持自定义菜单壁纸防单拍闪烁、任意常用采样率 WAV 提示音自动适配。",
    summaryEn: "Unlocks 27 menu languages, anti-flicker custom wallpaper, auto-resampled 48kHz WAV sounds & one-touch mute.",
    defaultEnabled: false,
  },
  {
    id: "usb_flow_gps",
    pluginId: 7,
    category: "system",
    nameZh: "有线手机监视器 (USB-C) + 外设 GPS 经纬度写入",
    nameEn: "Wired USB-C Phone Monitor + External GPS Tagging",
    summaryZh: "免采集卡直接用 USB-C 线连接官方手机监看软件，支持写入相片 GPS 经纬度与时钟同步。",
    summaryEn: "Direct USB-C wired phone monitor (LUMIX Flow) without capture card plus GPS coordinate tagging.",
    defaultEnabled: false,
  },
  {
    id: "arri_logc3",
    pluginId: 3,
    category: "color",
    nameZh: "实验性 ARIA LogC3 / AWG3 与 K1S1 风格 LUT",
    nameEn: "Experimental ARIA LogC3 / AWG3 & K1S1 Style LUT",
    summaryZh: "基于 V-Log 30 字曲线近似拟合的 LogC3（槽位 14）与 K1S1 风格 Rec.709 监看 LUT（槽位 15）。",
    summaryEn: "Experimental V-Log-to-LogC3 (slot 14) & K1S1 Rec.709 monitoring LUT (slot 15).",
    warningZh: "非官方 ARRI 认证：基于社区研究，AWG3 色度在高饱和区存在约 -94/+40 码误差，专业调色请自行校验。",
    warningEn: "Unofficial approximation: AWG3 chroma differs by approx. -94/+40 code values on saturated hues.",
    defaultEnabled: false,
  },
  {
    id: "always_on_120hz",
    pluginId: 5,
    category: "flash",
    nameZh: "全时常驻 120Hz LCD+EVF（快门时滞减半）",
    nameEn: "Always-On 120Hz LCD+EVF (Half Shutter Lag)",
    summaryZh: "无需插闪光灯即可全局解锁 LCD+EVF 120fps 高刷取景，将快门触发周期从 16.7ms 降至 8.3ms（略增功耗）。",
    summaryEn: "Unlocks 120fps LiveView on both LCD and EVF without a flash mounted, cutting shutter cadence from 16.7ms to 8.3ms.",
    defaultEnabled: false,
  },
];

export interface OptionalS5p3Spec {
  filename: string;
  nameZh: string;
  nameEn: string;
  experimental: boolean;
  summaryZh: string;
  summaryEn: string;
}

/** Optional Luminol ABI v3 (S5P3) plugins shipped in dist/MODS/ (ALL default OFF '#').
 * Safe items have no warning badge; risky/unverified items are explicitly marked experimental. */
export const OPTIONAL_S5P3_PLUGINS: OptionalS5p3Spec[] = [
  { filename: "HELLO.S5P",     nameZh: "ABI 连通性示例",           nameEn: "ABI Hello Sample",           experimental: false, summaryZh: "最小 S5P3 服务连通性演示插件。", summaryEn: "Minimal S5P3 loader sanity plugin." },
  { filename: "PREFLIGHT.S5P", nameZh: "拍摄前自检诊断面板",       nameEn: "Pre-Shoot Self-Check",       experimental: false, summaryZh: "100% 只读自检：汇总 8 核心插件、AI 对焦总线、SD 供电保护与 S5P3 内存状态。", summaryEn: "100% read-only diagnostics: 8 core plugins, AI AF bus, SD power/safefmt & S5P3 arena." },
  { filename: "AFTUNE.S5P",    nameZh: "AI 对焦手感微调面板",      nameEn: "AI AF Tuning Panel",         experimental: false, summaryZh: "实时安全微调 AI 置信度门槛、One-Euro 平滑阻尼与防抽搐释放票数（卸载即还原）。", summaryEn: "Live clamped AI confidence gate, One-Euro smoothing & release vote tuning (clean reset on unload)." },
  { filename: "LIDAREYE.S5P",  nameZh: "DJI LiDAR 跟焦解锁",       nameEn: "DJI Focus Pro LiDAR",        experimental: false, summaryZh: "零 EEPROM 写入映射 DC-S5D LiDAR 测距协议。", summaryEn: "Zero-EEPROM-write DC-S5D LiDAR unlock." },
  { filename: "MFASST.S5P",   nameZh: "手动镜半按放大辅助",       nameEn: "MF Half-Press Magnify",      experimental: false, summaryZh: "基于 [0x08CC1818]==2(MF) 校验的手动头放大辅助。", summaryEn: "MF assist gated on [0x08CC1818]==2 (MF)." },
  { filename: "CLEANSD.S5P",  nameZh: "白名单安全清理 SD 卡",     nameEn: "Whitelist Clean SD Media",   experimental: false, summaryZh: "仅清理 DCIM(+PRIVATE)，保留配置与 LUT。", summaryEn: "Cleans DCIM(+PRIVATE); keeps mods and LUTs." },
  { filename: "MENUKEY.S5P",  nameZh: "自定义菜单呼出热键",       nameEn: "Custom Menu Hotkey",         experimental: false, summaryZh: "支持自定义组合键呼出扩展菜单。", summaryEn: "Custom hotkey combo for opening the menu." },
  { filename: "PBBATCH.S5P",  nameZh: "回放区间批量删除",         nameEn: "Playback Range Delete",      experimental: false, summaryZh: "相册范围选择快速批量删除。", summaryEn: "Fast range selection deletion in playback." },
  { filename: "ARIA.S5P",     nameZh: "ARIA LogC3 [实验性]",      nameEn: "ARIA LogC3 [EXPERIMENTAL]",  experimental: true,  summaryZh: "近似拟合曲线（AWG3 色度高饱和区误差 -94/+40）。", summaryEn: "Approximate curve (AWG3 chroma err -94/+40)." },
  { filename: "HDRGM.S5P",    nameZh: "ISO HDR 增益图 [实验性]",  nameEn: "ISO HDR Gain Map [EXP]",     experimental: true,  summaryZh: "实验性 JPEG ISO 21496 增益图写入。", summaryEn: "Experimental ISO 21496 HDR gain map writer." },
  { filename: "ABFOCUS.S5P",  nameZh: "AB 对焦平滑过渡 [实验性]", nameEn: "AB Focus Transition [EXP]",  experimental: true,  summaryZh: "基于 0x06661248 与 0x0664F5BA(0x1D/0x22) 的纯整数 S 曲线跟焦（需 MF 电子镜，待实机标定）。", summaryEn: "Pure-int Q15 smoothstep rack focus via 0x06661248/0x0664F5BA (MF elec lens, camera test pending)." },
  { filename: "RECMAG.S5P",   nameZh: "录像放大门控探针 [实验性]",nameEn: "RecMag Gate Probe [EXP]",    experimental: true,  summaryZh: "100% 只读诊断探测器（绝不篡改 0x0B3939D8 REC 标志），用于实机定位门控。", summaryEn: "100% read-only diagnostic probe (never writes 0x0B3939D8 REC flag)." },
  { filename: "LUMIXLAB.S5P", nameZh: "LUMIX Lab 桥接 [实验性]",  nameEn: "LUMIX Lab Bridge [EXP]",     experimental: true,  summaryZh: "双层能力探测；在默认安全底座上安全退回仅 USB-C，BLE/Wi-Fi 需刷入 DEVKIT_NET 底座。", summaryEn: "2-layer probe; falls back safely to USB-C on safe base (BLE/Wi-Fi needs DEVKIT_NET)." },
];

export type ModuleSelection = Record<string, boolean>;

/** v1.2.0 Default Selection: STRICTLY ALL OFF for clean逐项实测 baseline */
export function createDefaultSelection(): ModuleSelection {
  const sel: ModuleSelection = {};
  for (const m of MODULE_CATALOG) {
    sel[m.id] = false;
  }
  return sel;
}

export function applySelectionToConfigV6(
  sel: ModuleSelection,
  pluginMask: number,
  baseCfg?: CcDiskCfgV6
): CcDiskCfgV6 {
  const cfg: CcDiskCfgV6 = baseCfg
    ? { ...baseCfg, styleLutMap: [...baseCfg.styleLutMap], vidFavMask: [...(baseCfg.vidFavMask ?? [0, 0, 0, 0, 0, 0])] }
    : createDefaultCcConfigV6();
  cfg.pluginEnableMask = pluginMask & 0xff;

  cfg.videoUnlock = sel.video_unlock ? 1 : 0;
  cfg.videoMenuPreset = sel.video_menu_preset ? (baseCfg?.videoMenuPreset || 1) : 0;
  cfg.video3kOg = sel.video_3k_og ? 1 : 0;
  cfg.videoTrue24p = sel.video_true24p ? 1 : 0;
  cfg.videoS3548p = sel.video_s35_48p ? 1 : 0;
  cfg.videoAlli = sel.video_alli ? 1 : 0;
  cfg.videoSq10bit = sel.video_sq10bit ? 1 : 0;
  // Mutually exclusive: MP4 Lite vs HEVC High Bitrate
  cfg.videoHevcMode = sel.video_mp4_lite ? 2 : sel.video_hevc_boost ? 1 : 0;
  cfg.videoDesqueeze = sel.video_desqueeze ? 2 : 0;
  cfg.videoHdmiMode = sel.video_hdmi ? 2 : 0;
  cfg.videoLpcm24 = sel.video_lpcm24 ? 1 : 0;
  cfg.cinemaMode = sel.cinema_mode ? 1 : 0;
  cfg.video3dnrOff = sel.cinema_mode ? 1 : 0;

  cfg.afEnhanceMode = sel.af_enhance ? 3 : 0;
  cfg.afAfsMode = sel.af_afs_enhance ? 3 : 0;
  cfg.afCdnnSdEn = sel.af_cdnn_sd ? 1 : 0;
  cfg.afBoxOsdHide = sel.af_box_osd_hide ? 1 : 0;
  cfg.afTouchTrackEn = sel.af_touch_track ? 1 : 0;

  cfg.hhrsMode = sel.hhrs_96mp ? 1 : 0;
  cfg.hhrsExtExp = sel.hhrs_96mp ? 1 : 0;
  cfg.burstHplusDial2 = sel.burst_hplus_dial2 ? 1 : 0;
  cfg.burstEsMode = sel.burst_es ? 2 : 0;
  cfg.burstAfcMode = sel.burst_afc_12bit ? 2 : 0;
  cfg.burstBracketFast = sel.burst_bracket_fast ? 1 : 0;
  cfg.burstEshutSound = sel.burst_eshut_sound ? 1 : 0;
  cfg.burst6kBoost = sel.burst_6k_boost ? 1 : 0;
  cfg.livendMode = sel.live_nd ? 2 : 0;
  cfg.timelapseAe = sel.timelapse_ae ? 1 : 0;
  cfg.dualisoMode = sel.dual_iso ? 1 : 0;
  cfg.hzoomStep = sel.hzoom ? 5 : 0;
  cfg.beautyMode = sel.beauty ? 1 : 0;

  cfg.lutHotkey = sel.lut_system ? 1 : 0;
  cfg.playbackLutFix = sel.lut_system ? 1 : 0;
  cfg.lutDitherOn = sel.lut_system ? 1 : 0;
  cfg.lutAllStyles = sel.lut_system ? 1 : 0;
  cfg.colorEngineMode = sel.spektrafilm ? 1 : 0;
  if (sel.arri_logc3) {
    cfg.lutSlot = 15; // ARRI K1S1 Rec.709 monitoring LUT (slot 14 = LogC3/AWG3)
  } else if (cfg.lutSlot === 14 || cfg.lutSlot === 15) {
    cfg.lutSlot = 0;
  }

  cfg.fmtfacHspHeic = sel.fmtfac ? 1 : 0;
  cfg.fmtfacRw2S5m2 = sel.fmtfac ? 1 : 0;

  cfg.ttlMode = sel.ttl_flash ? 1 : 0;
  cfg.flash120Mode = sel.always_on_120hz ? 2 : (sel.ttl_flash ? 1 : 0);
  cfg.mburstMode = sel.ttl_flash ? 2 : 0;

  cfg.wfmMode = sel.pro_monitor ? 1 : 0;
  cfg.cinhudMode = sel.pro_monitor ? 2 : 0;
  cfg.hwmonMode = sel.pro_monitor ? 1 : 0;
  cfg.synchroScanEn = sel.cinema_assist ? 1 : 0;
  cfg.gyroflowEn = sel.cinema_assist ? 1 : 0;
  cfg.falseColorEn = sel.cinema_assist ? 1 : 0;
  cfg.dofhudMode = sel.cinema_assist ? 1 : 0;
  cfg.shutoffMode = sel.shutoff ? 2 : 0;

  cfg.sdPlaybackFix = sel.sd_speed_pb ? 1 : 0;
  cfg.sdPowerMode = sel.sd_speed_pb ? 3 : 0;
  cfg.sdSlot1Fast = sel.sd_speed_pb ? 1 : 0;
  cfg.sdSafefmtEn = sel.sd_speed_pb ? 1 : 0;
  cfg.langUnlock = sel.lang_theme_sfx ? 1 : 0;
  cfg.menuBgEn = sel.lang_theme_sfx ? 1 : 0;
  cfg.customSfxEn = sel.lang_theme_sfx ? 1 : 0;
  cfg.usbFlowMonitor = sel.usb_flow_gps ? 1 : 0;
  cfg.gpsInjectEn = sel.usb_flow_gps ? 1 : 0;

  return cfg;
}

/** Reverse-map a real camera S5_CC.CFG v6 back into UI module toggles! */
export function configV6ToSelection(cfg: CcDiskCfgV6): ModuleSelection {
  return {
    video_menu_preset: cfg.videoMenuPreset > 0,
    video_unlock: cfg.videoUnlock > 0,
    video_3k_og: cfg.video3kOg > 0,
    video_true24p: cfg.videoTrue24p > 0,
    video_s35_48p: cfg.videoS3548p > 0,
    video_alli: cfg.videoAlli > 0,
    video_sq10bit: cfg.videoSq10bit > 0,
    video_hevc_boost: cfg.videoHevcMode === 1,
    video_mp4_lite: cfg.videoHevcMode === 2,
    video_desqueeze: cfg.videoDesqueeze > 0,
    video_hdmi: cfg.videoHdmiMode > 0,
    video_lpcm24: cfg.videoLpcm24 > 0,
    cinema_mode: cfg.cinemaMode > 0 || cfg.video3dnrOff > 0,
    af_enhance: cfg.afEnhanceMode > 0,
    af_afs_enhance: (cfg.afAfsMode ?? 0) > 0,
    af_cdnn_sd: cfg.afCdnnSdEn > 0,
    af_box_osd_hide: (cfg.afBoxOsdHide ?? 0) > 0,
    af_touch_track: (cfg.afTouchTrackEn ?? 0) > 0,
    hhrs_96mp: cfg.hhrsMode > 0 || cfg.hhrsExtExp > 0,
    burst_hplus_dial2: (cfg.burstHplusDial2 ?? 0) > 0,
    burst_es: cfg.burstEsMode > 0,
    burst_afc_12bit: (cfg.burstAfcMode ?? 0) > 0,
    burst_bracket_fast: (cfg.burstBracketFast ?? 0) > 0,
    burst_eshut_sound: (cfg.burstEshutSound ?? 0) > 0,
    burst_6k_boost: (cfg.burst6kBoost ?? 0) > 0,
    live_nd: cfg.livendMode > 0,
    timelapse_ae: cfg.timelapseAe > 0,
    dual_iso: cfg.dualisoMode > 0,
    hzoom: cfg.hzoomStep > 0,
    beauty: cfg.beautyMode > 0,
    lut_system: cfg.lutHotkey > 0 || cfg.playbackLutFix > 0 || cfg.lutDitherOn > 0 || cfg.lutSlot > 0,
    spektrafilm: cfg.colorEngineMode > 0,
    arri_logc3: cfg.lutSlot === 14 || cfg.lutSlot === 15,
    fmtfac: cfg.fmtfacHspHeic > 0 || cfg.fmtfacRw2S5m2 > 0,
    ttl_flash: cfg.ttlMode > 0 || cfg.flash120Mode === 1 || cfg.mburstMode > 0,
    always_on_120hz: cfg.flash120Mode >= 2,
    pro_monitor: cfg.wfmMode > 0 || cfg.cinhudMode > 0 || cfg.hwmonMode > 0,
    cinema_assist: cfg.synchroScanEn > 0 || cfg.gyroflowEn > 0 || cfg.falseColorEn > 0 || cfg.dofhudMode > 0,
    shutoff: cfg.shutoffMode > 0,
    sd_speed_pb: cfg.sdPlaybackFix > 0 || cfg.sdPowerMode > 0 || cfg.sdSafefmtEn > 0,
    lang_theme_sfx: cfg.langUnlock > 0 || cfg.menuBgEn > 0 || cfg.customSfxEn > 0 || cfg.beepMuted > 0,
    usb_flow_gps: cfg.usbFlowMonitor > 0 || cfg.gpsInjectEn > 0,
  };
}

export function evaluateSelectionConflicts(sel: ModuleSelection): string[] {
  const warnings: string[] = [];
  if (sel.video_hevc_boost && sel.video_mp4_lite) {
    warnings.push("「HEVC 高码率」与「MP4 Lite 省卡模式」互斥，写卡时将优先采用 MP4 Lite。");
  }
  if (sel.ttl_flash) {
    warnings.push("提示：开启 TTL 预闪降延迟后，使用高速同步 (HSS) 前请先关闭该选项。");
  }
  return warnings;
}
