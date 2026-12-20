import { CcDiskCfgV6 } from "./ccConfigV5.js";

/**
 * Exact 1:1 mirror of the in-camera LumiPrism Control Center (src/control_center.c + src/cc_help_zh.h).
 * Every page, option title, selectable choice, and small-print explanation matches the camera identically
 * so desktop configuration IS the in-camera Control Center on a big screen.
 */

export interface CameraMenuOption {
  value: number;
  label: string;
}

export interface CameraMenuItem {
  id: string;
  title: string;
  desc: string;      /* 功能 + 选项 + 提示 (rendered in crisp small print directly under title) */
  tip?: string;      /* Optional short tip / caution line */
  kind: "toggle" | "select" | "plugin_bit" | "range";
  options?: CameraMenuOption[];
  min?: number;
  max?: number;
  step?: number;
  unit?: string;
  pluginBit?: number;
  get: (cfg: CcDiskCfgV6) => number;
  set: (cfg: CcDiskCfgV6, val: number) => CcDiskCfgV6;
}

export interface CameraMenuPage {
  index: number;
  id: string;
  title: string;
  subtitle: string;
  pluginFile: string;
  items: CameraMenuItem[];
}

const LUT_SLOT_OPTIONS: CameraMenuOption[] = [
  { value: 0, label: "关" },
  { value: 1, label: "01 富士 Classic Chrome" },
  { value: 2, label: "02 富士 Classic Neg" },
  { value: 3, label: "03 富士 Velvia 鲜艳风光" },
  { value: 4, label: "04 富士 Eterna 柔光电影" },
  { value: 5, label: "05 柯达 Portra 400 人像" },
  { value: 6, label: "06 柯达 Gold 200 暖调复古" },
  { value: 7, label: "07 柯达 2383 电影印片" },
  { value: 8, label: "08 电影暖调" },
  { value: 9, label: "09 理光正片" },
  { value: 10, label: "10 徕卡单色黑白" },
  { value: 11, label: "11 青橙电影" },
  { value: 12, label: "12 森系胶片" },
  { value: 13, label: "13 日系清透" },
  { value: 14, label: "14 ARRI LogC3" },
  { value: 15, label: "15 ARRI K1S1 监看" },
  { value: 16, label: "16 SD卡自定义 .cube" },
];

const HZOOM_OPTIONS: CameraMenuOption[] = Array.from({ length: 21 }, (_, i) => ({
  value: i,
  label: i === 0 ? "关" : `${((10 + i) / 10).toFixed(2)}x`,
}));

export const CAMERA_MENU_PAGES: CameraMenuPage[] = [
  {
    index: 0,
    id: "video",
    title: "视频音频",
    subtitle: "6K / 5.9K / 3K 片门全开、真 24p、ALL-I、码率、音频与原机规格筛选",
    pluginFile: "S5_VID.S5P",
    items: [
      {
        id: "video_unlock",
        title: "6K / 5.9K / C4K 60p / 1080p 120p 含录音",
        desc: "在原厂 MOV 菜单解锁 6K OG 3:2、5.9K Full、C4K 60p 10bit 与 FHD Full 119.88p / 100p（10bit HEVC 150M，支持 48kHz LPCM 录音）。",
        kind: "toggle",
        get: (c) => c.videoUnlock,
        set: (c, v) => ({ ...c, videoUnlock: v }),
      },
      {
        id: "video_unlimit_rec",
        title: "解除视频录制限时",
        desc: "移除单段 30 分钟录制时间限制，持续录制直至存储卡满或电量耗尽。",
        kind: "toggle",
        get: (c) => c.videoUnlimitRec ?? 0,
        set: (c, v) => ({ ...c, videoUnlimitRec: v }),
      },
      {
        id: "video_3k_og",
        title: "3K 片门全开",
        desc: "IMX410 全传感器 2×2 合并高帧率 2880×1920 3:2 片门全开，果冻仅 12.4–14.8ms，横竖屏剪辑自由裁切。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "仅 48p" },
          { value: 2, label: "仅 60p / 50p" },
          { value: 3, label: "48 / 50 / 60p 全开" },
        ],
        get: (c) => c.video3kOg,
        set: (c, v) => ({ ...c, video3kOg: v }),
      },
      {
        id: "video_true24p",
        title: "电影真 24.00p 全套规格",
        desc: "在 NTSC 频率下开放 6K / 5.9K / C4K / 4K / FHD 全系列 24.00p 整数电影帧率。",
        kind: "toggle",
        get: (c) => c.videoTrue24p,
        set: (c, v) => ({ ...c, videoTrue24p: v }),
      },
      {
        id: "video_s35_48p",
        title: "Super35 4K 48.00p",
        desc: "解锁 APS-C 裁切下的 4K 48.00p 高帧率规格，适合 24p 时间线 2 倍电影慢动作。",
        kind: "toggle",
        get: (c) => c.videoS3548p,
        set: (c, v) => ({ ...c, videoS3548p: v }),
      },
      {
        id: "video_alli",
        title: "400M / 200M ALL-I 帧内高码率",
        desc: "解锁 13 档 10bit 4:2:2 ALL-I 全帧内编码，剪辑拖动流畅、细节更扎实。",
        tip: "400M 需将 V60 / V90 UHS-II 高速存储卡插入卡槽 1。",
        kind: "toggle",
        get: (c) => c.videoAlli,
        set: (c, v) => ({ ...c, videoAlli: v }),
      },
      {
        id: "video_sq10bit",
        title: "慢快动作 (S&Q) 10bit 4:2:2",
        desc: "将 1080p S&Q 升格慢动作由 8bit 升级为 10bit 4:2:2，后期调色不易断层。",
        kind: "toggle",
        get: (c) => c.videoSq10bit,
        set: (c, v) => ({ ...c, videoSq10bit: v }),
      },
      {
        id: "video_hevc_mode",
        title: "HEVC 码率与省卡模式",
        desc: "「高码265M」提升 5.9K 编码码率；「MP4省卡」大幅降低码率省卡省空间。",
        kind: "select",
        options: [
          { value: 0, label: "原厂 200M" },
          { value: 1, label: "高码 265M" },
          { value: 2, label: "MP4 Lite 省卡" },
        ],
        get: (c) => c.videoHevcMode,
        set: (c, v) => ({ ...c, videoHevcMode: v }),
      },
      {
        id: "video_desqueeze",
        title: "变形镜头监看反挤压",
        desc: "为变形宽银幕镜头提供机内实时拉伸监看，支持 1.25× / 1.65× 倍率。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "1.25x" },
          { value: 2, label: "1.65x" },
        ],
        get: (c) => c.videoDesqueeze,
        set: (c, v) => ({ ...c, videoDesqueeze: v }),
      },
      {
        id: "video_hdmi_mode",
        title: "HDMI 不断流与 1080p 兼容输出",
        desc: "录制 6K / 5.9K 时保持外接监视器不断流，可选同时开启 1080p 图传兼容。",
        kind: "select",
        options: [
          { value: 0, label: "原厂" },
          { value: 1, label: "不断流" },
          { value: 2, label: "不断流 + 1080p" },
        ],
        get: (c) => c.videoHdmiMode,
        set: (c, v) => ({ ...c, videoHdmiMode: v }),
      },
      {
        id: "video_lpcm24",
        title: "MOV 24-bit 48 kHz 无损录音",
        desc: "在 MOV 录制中为机身内置麦及 3.5mm 外接麦启用 24-bit 宽动态无损音频。",
        kind: "toggle",
        get: (c) => c.videoLpcm24,
        set: (c, v) => ({ ...c, videoLpcm24: v }),
      },
      {
        id: "cinema_mode",
        title: "V-Log 零锐化零降噪 (Cinema Mode)",
        desc: "彻底去除 V-Log 机内数码锐化与涂抹降噪，保留纯粹胶片颗粒与自然层次。",
        kind: "toggle",
        get: (c) => c.cinemaMode,
        set: (c, v) => ({ ...c, cinemaMode: v }),
      },
      {
        id: "video_3dnr_off",
        title: "全局关闭 3D 时域降噪",
        desc: "关闭硬件 3D 时域降噪，消除暗部运动拖影与蜡像感，保留清晰纹理。",
        kind: "toggle",
        get: (c) => c.video3dnrOff,
        set: (c, v) => ({ ...c, video3dnrOff: v }),
      },
      {
        id: "video_menu_preset",
        title: "原机视频菜单显示筛选",
        desc: "整理相机自带的「拍摄画质」列表：可选仅显示下方收藏的规格、全部智能排序或电影精选。",
        tip: "当前正在使用的规格永远不会被隐藏；推荐选「仅显收藏」并勾选常用规格。",
        kind: "select",
        options: [
          { value: 0, label: "仅原厂排序" },
          { value: 1, label: "仅显收藏规格" },
          { value: 2, label: "全部智能排序" },
          { value: 3, label: "电影精选" },
        ],
        get: (c) => c.videoMenuPreset,
        set: (c, v) => ({ ...c, videoMenuPreset: v }),
      },
    ],
  },
  {
    index: 1,
    id: "af",
    title: "对焦提升",
    subtitle: "AF-C 视频抗抽搐、AF-S 提速精准、11 档自定义 AI 主体识别与触控模式",
    pluginFile: "S5_AF.S5P",
    items: [
      {
        id: "af_enhance_mode",
        title: "AF-C 连续跟焦增强",
        desc: "抑制视频与照片连续追焦时的背景呼吸抽搐，主体真实移动时果断释放追焦。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "视频防抽搐" },
          { value: 2, label: "疾速抓拍" },
          { value: 3, label: "全能均衡" },
        ],
        get: (c) => c.afEnhanceMode,
        set: (c, v) => ({ ...c, afEnhanceMode: v }),
      },
      {
        id: "af_damping_lvl",
        title: "视频防抽搐阻尼力度",
        desc: "调节静止主体时的焦平面防抖阻尼强度：温和更跟手，强力更稳重。",
        kind: "select",
        options: [
          { value: 0, label: "温和" },
          { value: 1, label: "标准" },
          { value: 2, label: "强力" },
        ],
        get: (c) => c.afDampingLvl,
        set: (c, v) => ({ ...c, afDampingLvl: v }),
      },
      {
        id: "af_afs_mode",
        title: "AF-S 单次对焦提速与精准微步",
        desc: "「极速」加快大离焦粗跳，「精准」细化峰值微步并抑制暗光假绿框。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "极速" },
          { value: 2, label: "精准" },
          { value: 3, label: "快速 + 精准" },
        ],
        get: (c) => c.afAfsMode,
        set: (c, v) => ({ ...c, afAfsMode: v }),
      },
      {
        id: "af_cdnn_sd_en",
        title: "AI 主体识别模式",
        desc: "机内按 SET 弹出纵向快捷子菜单直选主体，自动加载 SD 卡 S5_AF/ 内对应的定制 AI 识别模型。",
        kind: "select",
        options: [
          { value: 0, label: "原厂默认" },
          { value: 1, label: "综合全主体" },
          { value: 2, label: "仅人眼人脸" },
          { value: 3, label: "仅动物猫狗" },
          { value: 4, label: "仅鸟类鸟眼" },
          { value: 5, label: "综合交通" },
          { value: 6, label: "仅汽车 / 巴士" },
          { value: 7, label: "仅摩托 / 骑行" },
          { value: 8, label: "仅飞机 / 航空" },
          { value: 9, label: "仅火车 / 列车" },
          { value: 10, label: "远距小目标" },
        ],
        get: (c) => c.afCdnnSdEn,
        set: (c, v) => ({ ...c, afCdnnSdEn: v }),
      },
      {
        id: "af_box_osd_hide",
        title: "取景画面 AI 识别框显示",
        desc: "控制是否在取景画面叠加识别框，进入原生菜单与回放时自动隐藏。",
        kind: "select",
        options: [
          { value: 0, label: "随 AI 自动显示" },
          { value: 1, label: "隐藏框线" },
        ],
        get: (c) => c.afBoxOsdHide ?? 0,
        set: (c, v) => ({ ...c, afBoxOsdHide: v }),
      },
      {
        id: "af_touch_track_en",
        title: "触屏目标点选模式",
        desc: "「原厂」完全不拦截触屏；「仅多目标」仅在点中副识别框时切换；「点触追焦」支持点击任意目标持续追踪。",
        kind: "select",
        options: [
          { value: 0, label: "原厂" },
          { value: 1, label: "仅多目标 AI 框切换" },
          { value: 2, label: "多目标 + 任意点触跟踪" },
        ],
        get: (c) => c.afTouchTrackEn ?? 0,
        set: (c, v) => ({ ...c, afTouchTrackEn: v }),
      },
    ],
  },
  {
    index: 2,
    id: "photo",
    title: "摄影连拍",
    subtitle: "96MP 手持高像素、高速连拍与提示音、Live ND、延时、双原生与混合变焦",
    pluginFile: "S5_PHOTO.S5P",
    items: [
      {
        id: "hhrs_mode",
        title: "手持 9600 万高像素",
        desc: "采用 8 帧防抖合成解锁手持 96MP 高分辨率模式，按下快门稳持约 1 秒即可出片。",
        kind: "toggle",
        get: (c) => c.hhrsMode,
        set: (c, v) => ({ ...c, hhrsMode: v }),
      },
      {
        id: "hhrs_ext_exp",
        title: "高像素 60 秒长曝与高 ISO 扩展",
        desc: "将高分辨率模式最长快门扩展至 60 秒，同时放宽自动与手动 ISO 上限。",
        kind: "toggle",
        get: (c) => c.hhrsExtExp,
        set: (c, v) => ({ ...c, hhrsExtExp: v }),
      },
      {
        id: "burst_hplus_dial2",
        title: "驱动拨盘 II 专属 H+ 高速电快",
        desc: "拨盘 I 保留原厂 H 连拍，转到驱动拨盘 II 自动启用 H+ 高速电子快门。",
        kind: "toggle",
        get: (c) => c.burstHplusDial2 ?? 0,
        set: (c, v) => ({ ...c, burstHplusDial2: v }),
      },
      {
        id: "burst_es_mode",
        title: "电子快门连拍提速",
        desc: "缩短电子快门帧间等待周期，显著提升电子快门 H 档连拍速度。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "平衡提速" },
          { value: 2, label: "极速模式" },
        ],
        get: (c) => c.burstEsMode,
        set: (c, v) => ({ ...c, burstEsMode: v }),
      },
      {
        id: "burst_afc_mode",
        title: "AF-C 连续对焦连拍提速",
        desc: "缩短 AF-C 连拍时的帧间同步等待，机械快门与电子快门均有效。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "平衡提速" },
          { value: 2, label: "极速追 AF-S" },
        ],
        get: (c) => c.burstAfcMode,
        set: (c, v) => ({ ...c, burstAfcMode: v }),
      },
      {
        id: "burst_bracket_fast",
        title: "包围曝光 / 景深合成连拍提速",
        desc: "缩短 AEB 包围曝光与对焦包围的拍摄间隔，手持 HDR 更易对齐。",
        kind: "toggle",
        get: (c) => c.burstBracketFast ?? 0,
        set: (c, v) => ({ ...c, burstBracketFast: v }),
      },
      {
        id: "burst_eshut_sound",
        title: "电子快门连拍提示音",
        desc: "高速电子快门连拍时通过机内音效通道播放快门声，便于判断连拍节奏。",
        kind: "toggle",
        get: (c) => c.burstEshutSound ?? 0,
        set: (c, v) => ({ ...c, burstEshutSound: v }),
      },
      {
        id: "burst_6k_boost",
        title: "6K 照片 260M 短 GOP 预连拍强化",
        desc: "将 6K 照片与 6K 预连拍码率由 200M 提至 260M 并缩短 GOP，单帧画质更锐利。",
        kind: "toggle",
        get: (c) => c.burst6kBoost,
        set: (c, v) => ({ ...c, burst6kBoost: v }),
      },
      {
        id: "livend_mode",
        title: "机内实时 Live ND 电子减光镜",
        desc: "免外挂滤镜，通过 14-bit RAW 多帧合成直接拍出丝滑水流与拉丝云彩。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "ND2" },
          { value: 2, label: "ND4" },
          { value: 3, label: "ND8" },
          { value: 4, label: "ND16" },
        ],
        get: (c) => c.livendMode,
        set: (c, v) => ({ ...c, livendMode: v }),
      },
      {
        id: "timelapse_ae",
        title: "延时摄影 AE 优先扩展至 30 秒",
        desc: "日转夜大光比延时拍摄时允许自动曝光平滑延长至 30 秒快门。",
        kind: "toggle",
        get: (c) => c.timelapseAe,
        set: (c, v) => ({ ...c, timelapseAe: v }),
      },
      {
        id: "dualiso_mode",
        title: "双原生 ISO 手动电路锁定",
        desc: "按需纯内存锁定低增益或高增益模拟电路，切回自动即恢复原厂逻辑。",
        kind: "select",
        options: [
          { value: 0, label: "自动" },
          { value: 1, label: "锁定低增益" },
          { value: 2, label: "锁定高增益" },
        ],
        get: (c) => c.dualisoMode,
        set: (c, v) => ({ ...c, dualisoMode: v }),
      },
      {
        id: "hzoom_step",
        title: "无级混合裁切变焦",
        desc: "定焦镜头支持 1.00×–3.00× 平滑数字变焦，并自动将等效焦距写入照片 EXIF。",
        kind: "select",
        options: HZOOM_OPTIONS,
        get: (c) => c.hzoomStep,
        set: (c, v) => ({ ...c, hzoomStep: v }),
      },
    ],
  },
  {
    index: 3,
    id: "color",
    title: "色彩胶片",
    subtitle: "实时 LUT、ARRI LogC3 / K1S1、4×4 防断层抖动、SpektraFilm 胶片与人像美颜",
    pluginFile: "S5_COLOR.S5P",
    items: [
      {
        id: "color_engine_mode",
        title: "色彩引擎模式",
        desc: "「实时LUT」走 16 槽位（含 ARRI 与 SD 卡 .cube）；「胶片模拟」走 81 波长物理胶片；「拍立得」附加相纸边框。",
        kind: "select",
        options: [
          { value: 0, label: "实时 LUT 引擎" },
          { value: 1, label: "SpektraFilm 物理胶片" },
          { value: 2, label: "拍立得边框模式" },
        ],
        get: (c) => c.colorEngineMode,
        set: (c, v) => ({ ...c, colorEngineMode: v }),
      },
      {
        id: "lut_slot",
        title: "开机默认 LUT 槽位",
        desc: "设为「关」时开机保持上次关机色彩；可随时按 Fn 键呼出快捷栏切换 ARRI LogC3 / K1S1 或 SD 卡 LUT。",
        kind: "select",
        options: LUT_SLOT_OPTIONS,
        get: (c) => c.lutSlot,
        set: (c, v) => ({ ...c, lutSlot: v, sdLutActive: v === 16 ? 1 : 0 }),
      },
      {
        id: "lut_strength_idx",
        title: "LUT 混合不透明度",
        desc: "调节实时 LUT 叠加到照片与视频画面的强度比例。",
        kind: "select",
        options: [
          { value: 0, label: "100%" },
          { value: 1, label: "75%" },
          { value: 2, label: "50%" },
          { value: 3, label: "25%" },
        ],
        get: (c) => c.lutStrengthIdx,
        set: (c, v) => ({ ...c, lutStrengthIdx: v }),
      },
      {
        id: "lut_dither_on",
        title: "4×4 拜耳防断层抖动",
        desc: "在实时 LUT 与 JPEG 直出中启用 4×4 抖动，消除天空与肤色渐变断层。",
        kind: "toggle",
        get: (c) => c.lutDitherOn,
        set: (c, v) => ({ ...c, lutDitherOn: v }),
      },
      {
        id: "lut_dual_slot",
        title: "双 LUT 串联预烘焙",
        desc: "在主 LUT 后再串联一个内置风格 LUT，单次预合成输出不增加保存耗时。",
        kind: "select",
        options: LUT_SLOT_OPTIONS.slice(0, 16),
        get: (c) => c.lutDualSlot,
        set: (c, v) => ({ ...c, lutDualSlot: v }),
      },
      {
        id: "lut_style_bind",
        title: "按照片格调自动绑定 LUT",
        desc: "为标准、自然、V-Log、人像等不同照片格调各自记住专属 LUT。",
        kind: "toggle",
        get: (c) => c.lutStyleBind,
        set: (c, v) => ({ ...c, lutStyleBind: v }),
      },
      {
        id: "lut_all_styles",
        title: "全照片格调允许叠加实时 LUT",
        desc: "解除仅 V-Log 可用监看 LUT 的限制，在所有照片格调下均可实时叠加 LUT。",
        kind: "toggle",
        get: (c) => c.lutAllStyles,
        set: (c, v) => ({ ...c, lutAllStyles: v }),
      },
      {
        id: "playback_lut_fix",
        title: "相册回放防双叠偏色保护",
        desc: "回放已烘焙 LUT 的 JPEG 照片时自动旁路监看 LUT，避免二次叠加偏色。",
        kind: "toggle",
        get: (c) => c.playbackLutFix,
        set: (c, v) => ({ ...c, playbackLutFix: v }),
      },
      {
        id: "lut_hotkey",
        title: "Fn 键实时 LUT 快捷栏",
        desc: "在取景画面按 Fn2、Fn1 或原厂 Fn 键快速切换 LUT，全照片格调均可即时预览。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "Fn2 前键 + 原厂选 LUT" },
          { value: 2, label: "Fn1 删除键 + 原厂选 LUT" },
          { value: 3, label: "仅原厂 Fn 选 LUT" },
        ],
        get: (c) => c.lutHotkey,
        set: (c, v) => ({ ...c, lutHotkey: v }),
      },
      {
        id: "film_stock_idx",
        title: "81 波长物理胶片配方",
        desc: "将上方色彩引擎设为 SpektraFilm 时生效，模拟 8 款经典胶卷光谱。",
        kind: "select",
        options: [
          { value: 0, label: "Kodak Portra 400" },
          { value: 1, label: "Kodak Gold 200" },
          { value: 2, label: "Fuji Pro 400H" },
          { value: 3, label: "Fuji Superia" },
          { value: 4, label: "CineStill 800T" },
          { value: 5, label: "Kodak Ektar 100" },
          { value: 6, label: "Kodak Vision3 250D" },
          { value: 7, label: "Ilford HP5 黑白" },
        ],
        get: (c) => c.filmStockIdx,
        set: (c, v) => ({ ...c, filmStockIdx: v }),
      },
      {
        id: "polaroid_frame",
        title: "拍立得相纸边框样式",
        desc: "拍立得模式下选择经典白边、4:5 竖框或纯石英日期水印。",
        kind: "select",
        options: [
          { value: 0, label: "经典白边 + 日期" },
          { value: 1, label: "4:5 竖框阴影" },
          { value: 2, label: "仅石英日期" },
        ],
        get: (c) => c.polaroidFrame,
        set: (c, v) => ({ ...c, polaroidFrame: v }),
      },
      {
        id: "beauty_mode",
        title: "人像面部美颜",
        desc: "仅对肤色区域进行边缘保留自然润饰，不模糊眼睛与发丝；仅作用于 JPEG 直出，RAW 原片不变。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "自然" },
          { value: 2, label: "柔肤" },
          { value: 3, label: "亮白" },
        ],
        get: (c) => c.beautyMode,
        set: (c, v) => ({ ...c, beautyMode: v }),
      },
    ],
  },
  {
    index: 4,
    id: "live",
    title: "实况工坊",
    subtitle: "真·实况照片导出格式、HLG 转 10-bit HEIC 与 RW2 兼容标识",
    pluginFile: "S5_LIVE.S5P",
    items: [
      {
        id: "live_photo_format",
        title: "实况照片封装格式",
        desc: "实况开关仅驻内存、重启自动关闭；在相机内临时开启后按此处所选格式输出动态照片。",
        kind: "select",
        options: [
          { value: 0, label: "iOS + 小红书/安卓双兼容" },
          { value: 1, label: "仅小红书/安卓 MotionPhoto" },
          { value: 2, label: "仅 iOS 配对" },
        ],
        get: (c) => c.livePhotoFormat,
        set: (c, v) => ({ ...c, livePhotoFormat: v }),
      },
      {
        id: "fmtfac_hsp_heic",
        title: "HLG (.HSP) 自动转 10-bit HEIC",
        desc: "将松下专有 HLG 照片自动转为苹果/安卓相册可直接预览 HDR 高光的 10-bit HEIC 格式。",
        kind: "toggle",
        get: (c) => c.fmtfacHspHeic,
        set: (c, v) => ({ ...c, fmtfacHspHeic: v }),
      },
      {
        id: "fmtfac_rw2_s5m2",
        title: "RW2 写入 S5M2 兼容标识",
        desc: "让部分仅适配 S5M2 的后期软件与 LUT 工具也能直接打开初代 S5 的 RAW 文件。",
        kind: "toggle",
        get: (c) => c.fmtfacRw2S5m2,
        set: (c, v) => ({ ...c, fmtfacRw2S5m2: v }),
      },
    ],
  },
  {
    index: 5,
    id: "flash_mon",
    title: "闪光监看",
    subtitle: "TTL 降延迟、120Hz 高刷取景、闪光连拍、波形图、伪色与关机合幕",
    pluginFile: "S5_FLASH.S5P + S5_MON.S5P",
    items: [
      {
        id: "ttl_mode",
        title: "TTL 预闪降延迟优化",
        desc: "缩短 TTL 外接闪光灯触发延迟；使用高速同步 (HSS) 前请关闭。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "智能自适应" },
          { value: 2, label: "安全单次" },
          { value: 3, label: "温和优化" },
        ],
        get: (c) => c.ttlMode,
        set: (c, v) => ({ ...c, ttlMode: v }),
      },
      {
        id: "ttl_compat",
        title: "副厂老式闪光灯兼容模式",
        desc: "改善副厂热靴引闪器与老式闪光灯的握手兼容性。",
        kind: "toggle",
        get: (c) => c.ttlCompat,
        set: (c, v) => ({ ...c, ttlCompat: v }),
      },
      {
        id: "flash120_mode",
        title: "120Hz 高刷取景",
        desc: "解锁挂灯 120Hz 或全局 LCD + EVF 120fps，将取景与快门时滞减半。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "仅插闪光灯 120Hz" },
          { value: 2, label: "全时常驻 120Hz" },
        ],
        get: (c) => c.flash120Mode,
        set: (c, v) => ({ ...c, flash120Mode: v }),
      },
      {
        id: "mburst_mode",
        title: "外接闪光灯高速连拍 (M / TTL)",
        desc: "解锁热靴外闪时的连续高速连拍，支持 M 档手动及 M + TTL 锁光连拍。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "仅 M 档连拍" },
          { value: 2, label: "M + TTL 全速连拍" },
        ],
        get: (c) => c.mburstMode,
        set: (c, v) => ({ ...c, mburstMode: v }),
      },
      {
        id: "wfm_mode",
        title: "硬件示波器",
        desc: "在取景画面实时显示曝光亮度波形图或色彩矢量示波器。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "亮度波形图" },
          { value: 2, label: "色彩矢量图" },
        ],
        get: (c) => c.wfmMode,
        set: (c, v) => ({ ...c, wfmMode: v }),
      },
      {
        id: "wfm_pos_sz",
        title: "示波器停靠位置与尺寸",
        desc: "选择示波器在屏幕四角的停靠位置及大尺寸模式。",
        kind: "select",
        options: [
          { value: 0, label: "右下 · 标准" },
          { value: 1, label: "左下 · 标准" },
          { value: 2, label: "右上 · 标准" },
          { value: 3, label: "左上 · 标准" },
          { value: 4, label: "右下 · 大尺寸" },
        ],
        get: (c) => c.wfmPosSz,
        set: (c, v) => ({ ...c, wfmPosSz: v }),
      },
      {
        id: "wfm_opacity_idx",
        title: "示波器背景不透明度",
        desc: "调节硬件示波器背景半透明程度。",
        kind: "select",
        options: [
          { value: 0, label: "75%" },
          { value: 1, label: "50%" },
          { value: 2, label: "100% 不透明" },
        ],
        get: (c) => c.wfmOpacityIdx,
        set: (c, v) => ({ ...c, wfmOpacityIdx: v }),
      },
      {
        id: "cinhud_mode",
        title: "电影录影红框与状态 HUD",
        desc: "录制视频时显示醒目红框、录影计时器及状态信息。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "录影红框 + 计时" },
          { value: 2, label: "完整电影 HUD" },
        ],
        get: (c) => c.cinhudMode,
        set: (c, v) => ({ ...c, cinhudMode: v }),
      },
      {
        id: "cinhud_aspect",
        title: "构图安全框参考线",
        desc: "在取景画面叠加 2.39:1 宽银幕、9:16 竖屏、双框、16:9 或 4:5 参考线。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "2.39:1 电影宽幕" },
          { value: 2, label: "9:16 竖屏" },
          { value: 3, label: "2.39 + 9:16 双框" },
          { value: 4, label: "16:9" },
          { value: 5, label: "4:5 小红书/IG" },
        ],
        get: (c) => c.cinhudAspect,
        set: (c, v) => ({ ...c, cinhudAspect: v }),
      },
      {
        id: "synchro_scan_en",
        title: "同步扫描频闪微调",
        desc: "以 ±0.1 Hz 步进微调快门同步频率，消除 LED 屏幕与室内灯光横纹。",
        kind: "toggle",
        get: (c) => c.synchroScanEn,
        set: (c, v) => ({ ...c, synchroScanEn: v }),
      },
      {
        id: "synchro_hz_off",
        title: "Synchro Scan 防频闪频率微调",
        desc: "以 0.1 Hz 步进微调 55.0–65.0 Hz 快门同步基准，消除 LED 屏与舞台灯条纹。",
        kind: "range",
        min: -50,
        max: 50,
        step: 1,
        unit: " ×0.1Hz",
        get: (c) => c.synchroHzOff,
        set: (c, v) => ({ ...c, synchroHzOff: v }),
      },
      {
        id: "gyroflow_en",
        title: "Gyroflow 500 Hz 陀螺仪轨迹记录",
        desc: "录像同步保存 500 Hz IMU 轨迹 .gcsv，供 Gyroflow 后期增稳。",
        kind: "toggle",
        get: (c) => c.gyroflowEn,
        set: (c, v) => ({ ...c, gyroflowEn: v }),
      },
      {
        id: "false_color_en",
        title: "LCD 伪色曝光图",
        desc: "在机身 LCD 叠加 IRE 曝光伪色热力图，不影响 HDMI 输出与相册回放。",
        kind: "toggle",
        get: (c) => c.falseColorEn,
        set: (c, v) => ({ ...c, falseColorEn: v }),
      },
      {
        id: "dofhud_mode",
        title: "实时景深焦点分布图",
        desc: "以色带直观显示近焦、合焦与远焦平面分布。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "三色焦点图" },
          { value: 2, label: "五色景深图" },
        ],
        get: (c) => c.dofhudMode,
        set: (c, v) => ({ ...c, dofhudMode: v }),
      },
      {
        id: "hwmon_mode",
        title: "精准电量百分比 + 三路机身温度",
        desc: "按锂电真实放电曲线显示剩余电量 % 及 CMOS / 机身温度。",
        kind: "toggle",
        get: (c) => (c.hwmonMode ? 1 : 0),
        set: (c, v) => ({ ...c, hwmonMode: v ? 1 : 0 }),
      },
      {
        id: "shutoff_mode",
        title: "关机自动闭合机械快门帘",
        desc: "关机时自动闭合快门帘保护 CMOS 防进灰，低电量自动跳过。",
        kind: "select",
        options: [
          { value: 0, label: "关" },
          { value: 1, label: "仅下次关机" },
          { value: 2, label: "每次关机自动合幕" },
        ],
        get: (c) => c.shutoffMode,
        set: (c, v) => ({ ...c, shutoffMode: v }),
      },
    ],
  },
  {
    index: 6,
    id: "system",
    title: "系统互联",
    subtitle: "3.77× 极速回放、SD 供电加速、安全格式化、27 国语言、音效与 USB 监看",
    pluginFile: "S5_SYS.S5P",
    items: [
      {
        id: "sd_power_mode",
        title: "SD 存储卡供电档位",
        desc: "提高卡槽供电上限以稳定高速 UHS-II 卡写入，不强开高风险 SDR104。",
        kind: "select",
        options: [
          { value: 0, label: "200 mA" },
          { value: 1, label: "400 mA" },
          { value: 2, label: "600 mA" },
          { value: 3, label: "800 mA" },
        ],
        get: (c) => c.sdPowerMode,
        set: (c, v) => ({ ...c, sdPowerMode: v }),
      },
      {
        id: "sd_playback_fix",
        title: "相册回放 3.77× 提速",
        desc: "消除按回放键进入相册和快速翻图时的卡顿延迟。",
        kind: "toggle",
        get: (c) => c.sdPlaybackFix,
        set: (c, v) => ({ ...c, sdPlaybackFix: v }),
      },
      {
        id: "sd_slot1_fast",
        title: "卡槽 1 开机快速探测",
        desc: "缩短开机与唤醒时对卡槽 1 的识别等待时间。",
        kind: "toggle",
        get: (c) => c.sdSlot1Fast,
        set: (c, v) => ({ ...c, sdSlot1Fast: v }),
      },
      {
        id: "sd_safefmt_en",
        title: "机内安全格式化保护",
        desc: "在相机内格式化 SD 卡时保留固件核心、插件、配置与 LUT 不被清空。",
        kind: "toggle",
        get: (c) => c.sdSafefmtEn,
        set: (c, v) => ({ ...c, sdSafefmtEn: v }),
      },
      {
        id: "lang_unlock",
        title: "27 国系统语言解锁",
        desc: "解除区域语言限制，在机身菜单中可选简体中文等全部 27 种语言。",
        kind: "toggle",
        get: (c) => c.langUnlock,
        set: (c, v) => ({ ...c, langUnlock: v }),
      },
      {
        id: "menu_bg_en",
        title: "自定义菜单背景壁纸",
        desc: "加载 SD 卡根目录 MENU_BG.BIN 作为相机菜单背景。",
        kind: "toggle",
        get: (c) => c.menuBgEn,
        set: (c, v) => ({ ...c, menuBgEn: v }),
      },
      {
        id: "custom_sfx_en",
        title: "自定义相机提示音",
        desc: "加载 SD 卡 SOUNDS/ 下的自定义 WAV 音效替换对焦与快门提示音。",
        kind: "toggle",
        get: (c) => c.customSfxEn,
        set: (c, v) => ({ ...c, customSfxEn: v }),
      },
      {
        id: "beep_muted",
        title: "一键全局静音",
        desc: "静默机身蜂鸣器提示音，适合安静会议、演出与人文街拍场合。",
        kind: "toggle",
        get: (c) => c.beepMuted,
        set: (c, v) => ({ ...c, beepMuted: v }),
      },
      {
        id: "usb_flow_monitor",
        title: "USB-C 有线手机监视器 (LUMIX Flow)",
        desc: "免采集卡直接用 USB-C 线连接手机作为外接高清监看屏。",
        kind: "toggle",
        get: (c) => c.usbFlowMonitor,
        set: (c, v) => ({ ...c, usbFlowMonitor: v }),
      },
      {
        id: "gps_inject_en",
        title: "外设 GPS 经纬度与时钟同步",
        desc: "支持将外设或手机端 GPS 位置信息写入照片 EXIF 元数据。",
        kind: "toggle",
        get: (c) => c.gpsInjectEn,
        set: (c, v) => ({ ...c, gpsInjectEn: v }),
      },
    ],
  },
  {
    index: 7,
    id: "plugins",
    title: "插件底座",
    subtitle: "8 个独立 .S5P 功能插件的加载总开关与机内界面主题色",
    pluginFile: "S5_MOD.BIN",
    items: [
      {
        id: "theme",
        title: "机内控制中心界面主题色",
        desc: "自定义相机内 LumiPrism 控制中心的高亮强调色。",
        kind: "select",
        options: [
          { value: 0, label: "琥珀橙" },
          { value: 1, label: "光学青蓝" },
          { value: 2, label: "翡翠绿" },
        ],
        get: (c) => c.theme,
        set: (c, v) => ({ ...c, theme: v }),
      },
      {
        id: "plug_0",
        title: "插件 0：S5_VID.S5P（视频音频引擎）",
        desc: "关闭后完全不加载视频音频插件，零内存占用。",
        kind: "plugin_bit",
        pluginBit: 0,
        get: (c) => (c.pluginEnableMask & 1) ? 1 : 0,
        set: (c, v) => ({ ...c, pluginEnableMask: v ? (c.pluginEnableMask | 1) : (c.pluginEnableMask & ~1) }),
      },
      {
        id: "plug_1",
        title: "插件 1：S5_AF.S5P（对焦与 AI 引擎）",
        desc: "关闭后完全不加载对焦增强与 AI 识别插件。",
        kind: "plugin_bit",
        pluginBit: 1,
        get: (c) => (c.pluginEnableMask & 2) ? 1 : 0,
        set: (c, v) => ({ ...c, pluginEnableMask: v ? (c.pluginEnableMask | 2) : (c.pluginEnableMask & ~2) }),
      },
      {
        id: "plug_2",
        title: "插件 2：S5_PHOTO.S5P（摄影与连拍引擎）",
        desc: "关闭后完全不加载 96MP / 连拍提速 / Live ND / 延时等摄影插件。",
        kind: "plugin_bit",
        pluginBit: 2,
        get: (c) => (c.pluginEnableMask & 4) ? 1 : 0,
        set: (c, v) => ({ ...c, pluginEnableMask: v ? (c.pluginEnableMask | 4) : (c.pluginEnableMask & ~4) }),
      },
      {
        id: "plug_3",
        title: "插件 3：S5_COLOR.S5P（色彩 LUT 与胶片引擎）",
        desc: "关闭后完全不加载实时 LUT / ARRI 色彩 / 胶片模拟插件。",
        kind: "plugin_bit",
        pluginBit: 3,
        get: (c) => (c.pluginEnableMask & 8) ? 1 : 0,
        set: (c, v) => ({ ...c, pluginEnableMask: v ? (c.pluginEnableMask | 8) : (c.pluginEnableMask & ~8) }),
      },
      {
        id: "plug_4",
        title: "插件 4：S5_LIVE.S5P（实况工坊与格式转换）",
        desc: "关闭后完全不加载实况照片 / HLG→HEIC / RW2 兼容插件。",
        kind: "plugin_bit",
        pluginBit: 4,
        get: (c) => (c.pluginEnableMask & 16) ? 1 : 0,
        set: (c, v) => ({ ...c, pluginEnableMask: v ? (c.pluginEnableMask | 16) : (c.pluginEnableMask & ~16) }),
      },
      {
        id: "plug_5",
        title: "插件 5：S5_FLASH.S5P（闪光灯与 120Hz 引擎）",
        desc: "关闭后完全不加载 TTL 降延迟 / 120Hz 高刷 / 外闪连拍插件。",
        kind: "plugin_bit",
        pluginBit: 5,
        get: (c) => (c.pluginEnableMask & 32) ? 1 : 0,
        set: (c, v) => ({ ...c, pluginEnableMask: v ? (c.pluginEnableMask | 32) : (c.pluginEnableMask & ~32) }),
      },
      {
        id: "plug_6",
        title: "插件 6：S5_MON.S5P（监看工具与关机合幕）",
        desc: "关闭后完全不加载波形图 / 伪色 / 陀螺仪 / 关机合幕插件。",
        kind: "plugin_bit",
        pluginBit: 6,
        get: (c) => (c.pluginEnableMask & 64) ? 1 : 0,
        set: (c, v) => ({ ...c, pluginEnableMask: v ? (c.pluginEnableMask | 64) : (c.pluginEnableMask & ~64) }),
      },
      {
        id: "plug_7",
        title: "插件 7：S5_SYS.S5P（存储提速、回放与互联）",
        desc: "关闭后完全不加载 3.77× 回放 / SD 加速 / 安全格式化 / 27 语言插件。",
        kind: "plugin_bit",
        pluginBit: 7,
        get: (c) => (c.pluginEnableMask & 128) ? 1 : 0,
        set: (c, v) => ({ ...c, pluginEnableMask: v ? (c.pluginEnableMask | 128) : (c.pluginEnableMask & ~128) }),
      },
    ],
  },
];

export function countActiveOnPage(page: CameraMenuPage, cfg: CcDiskCfgV6): number {
  let n = 0;
  for (const item of page.items) {
    if (item.kind === "plugin_bit") {
      if (item.get(cfg) > 0) n++;
    } else if (item.id === "theme" || item.id === "af_damping_lvl" || item.id === "lut_strength_idx" || item.id === "wfm_pos_sz" || item.id === "wfm_opacity_idx" || item.id === "film_stock_idx" || item.id === "polaroid_frame" || item.id === "live_photo_format" || item.id === "synchro_hz_off") {
      continue;
    } else if (item.get(cfg) > 0) {
      n++;
    }
  }
  return n;
}

export function evaluateConfigWarnings(cfg: CcDiskCfgV6, isEn = false): string[] {
  const w: string[] = [];
  if (cfg.ttlMode > 0) {
    w.push(
      isEn
        ? "Note: TTL Pre-Flash Delay Fix is ON. Disable it before using HSS flash to avoid overexposure."
        : "提示：已启用「TTL 预闪降延迟」，使用高速同步 (HSS) 前请先关闭此项以免过曝。"
    );
  }
  if (cfg.falseColorEn > 0) {
    w.push(
      isEn
        ? "Note: LCD False Color is ON. The rear LCD will show IRE exposure heatmap on boot."
        : "提示：已开启「LCD 伪色曝光图」，开机后机身屏幕将显示彩虹曝光伪色。"
    );
  }
  if (cfg.video3kOg >= 2 && cfg.videoUnlock > 0) {
    w.push(
      isEn
        ? "Note: With 3K Open Gate 60p/50p ON, the C4K 60p/50p 10-bit slot records 2880x1920 (3:2) 3K Open Gate."
        : "说明：开启 3K 片门 60p/50p 后，原 C4K 60p/50p 10bit 槽位将显示为 2880×1920 (3:2) 3K 片门全开。"
    );
  }
  return w;
}
