/**
 * Exact 1:1 mirror of mod/s5_vid_catalog.h (44 canonical MOV video formats for Lumix DC-S5 MC801 V2.90).
 * Bit index 0..43 maps directly to CcDiskCfgV6.vidFavMask[6] (+0x74..+0x79).
 * Existing bits 0..39 keep identical indices; bits 40..41 append 3K OG 48p & 4K APS-C 48p;
 * bits 42..43 append native Full-Frame FHD 119.88p (0x00C6) & 100.00p PAL (0x00C7) with 48kHz LPCM audio.
 */

export type VideoGroupId = "6K" | "5.9K" | "3K" | "4K-A" | "C4K" | "4K" | "FHD";
export type SensorAreaTag = "OG 3:2" | "Full" | "APS-C" | "APS-C 4:3";

export interface VideoFormatEntry {
  bit: number;
  qidHex: string;
  group: VideoGroupId;
  sensorArea: SensorAreaTag;
  official: boolean;
  pal: boolean;
  allI?: boolean;
  labelZh: string;
  labelEn: string;
  detailZh: string;
}

export const VIDEO_GROUPS: { id: VideoGroupId; titleZh: string; titleEn: string }[] = [
  { id: "6K", titleZh: "6K OG 3:2 (全传感器片门全开)", titleEn: "6K OG 3:2 (Open Gate)" },
  { id: "5.9K", titleZh: "5.9K Full (全画幅 16:9)", titleEn: "5.9K Full (16:9)" },
  { id: "3K", titleZh: "3K OG 3:2 (全传感 48/50/60p)", titleEn: "3K OG 3:2 (48/50/60p)" },
  { id: "4K-A", titleZh: "4K-A APS-C 4:3 (变形宽银幕)", titleEn: "4K-A APS-C 4:3 (Anamorphic)" },
  { id: "C4K", titleZh: "Cinema 4K (17:9 Full / APS-C)", titleEn: "Cinema 4K (17:9 Full / APS-C)" },
  { id: "4K", titleZh: "4K UHD (16:9 Full / APS-C)", titleEn: "4K UHD (16:9 Full / APS-C)" },
  { id: "FHD", titleZh: "FHD 1080p Full (含 120/100p 录音)", titleEn: "FHD 1080p Full (incl. 120/100p Audio)" },
];

export const VIDEO_FORMAT_CATALOG: VideoFormatEntry[] = [
  { bit: 0,  qidHex: "0x00ED", group: "6K",   sensorArea: "OG 3:2",    official: false, pal: false, labelZh: "6K OG 3:2 · 23.98p 10b 200M",   labelEn: "6K OG 3:2 23.98p 10b 200M",   detailZh: "5952×3968 全传感器 3:2 HEVC 10bit 200M" },
  { bit: 1,  qidHex: "0x00EE", group: "6K",   sensorArea: "OG 3:2",    official: false, pal: false, labelZh: "6K OG 3:2 · 24.00p 真24p",      labelEn: "6K OG 3:2 True 24.00p 10b",   detailZh: "5952×3968 全传感器 3:2 电影真24p 果冻更低" },
  { bit: 2,  qidHex: "0x00F4", group: "5.9K", sensorArea: "Full",      official: false, pal: false, labelZh: "5.9K Full · 29.97p 10b 200M",   labelEn: "5.9K Full 29.97p 10b 200M",   detailZh: "5888×3312 Full 16:9 HEVC 可提265M" },
  { bit: 3,  qidHex: "0x00F3", group: "5.9K", sensorArea: "Full",      official: false, pal: true,  labelZh: "5.9K Full · 25.00p 10b PAL",    labelEn: "5.9K Full 25.00p 10b PAL",    detailZh: "5888×3312 Full 16:9 PAL 200M/210M" },
  { bit: 4,  qidHex: "0x00F2", group: "5.9K", sensorArea: "Full",      official: false, pal: false, labelZh: "5.9K Full · 24.00p 真24p",      labelEn: "5.9K Full True 24.00p 10b",   detailZh: "5888×3312 Full 16:9 电影真24.00p" },
  { bit: 5,  qidHex: "0x00F1", group: "5.9K", sensorArea: "Full",      official: false, pal: false, labelZh: "5.9K Full · 23.98p 10b 200M",   labelEn: "5.9K Full 23.98p 10b 200M",   detailZh: "5888×3312 Full 16:9 HEVC 200M" },
  { bit: 40, qidHex: "0x009D", group: "3K",   sensorArea: "OG 3:2",    official: false, pal: false, labelZh: "3K OG 3:2 · 48.00p 10b",        labelEn: "3K OG 3:2 48.00p 10b",        detailZh: "2880×1920 OG 3:2 2×2全传感 果冻14.8ms（需开3K片门）" },
  { bit: 12, qidHex: "0x008B", group: "3K",   sensorArea: "OG 3:2",    official: false, pal: false, labelZh: "3K OG 3:2 · 59.94p 10b",        labelEn: "3K OG 3:2 59.94p 10b",        detailZh: "开3K片门=2880×1920 OG 3:2 60p(12.4ms)，关=C4K APS-C 10b" },
  { bit: 13, qidHex: "0x008C", group: "3K",   sensorArea: "OG 3:2",    official: false, pal: true,  labelZh: "3K OG 3:2 · 50.00p PAL",        labelEn: "3K OG 3:2 50.00p PAL",        detailZh: "开3K片门=2880×1920 OG 3:2 50p(12.8ms)，关=C4K APS-C PAL" },
  { bit: 6,  qidHex: "0x00AE", group: "4K-A", sensorArea: "APS-C 4:3", official: false, pal: false, labelZh: "4K-A APS-C 4:3 · 59.94p 10b",   labelEn: "4K-A APS-C 4:3 59.94p 10b",   detailZh: "3328×2496 APS-C 4:3 变形高帧 200M" },
  { bit: 7,  qidHex: "0x00AF", group: "4K-A", sensorArea: "APS-C 4:3", official: false, pal: true,  labelZh: "4K-A APS-C 4:3 · 50.00p PAL",   labelEn: "4K-A APS-C 4:3 50.00p PAL",   detailZh: "3328×2496 APS-C 4:3 变形高帧 PAL" },
  { bit: 8,  qidHex: "0x00B4", group: "4K-A", sensorArea: "APS-C 4:3", official: false, pal: false, labelZh: "4K-A APS-C 4:3 · 29.97p 150M",  labelEn: "4K-A APS-C 4:3 29.97p 150M",  detailZh: "3328×2496 APS-C 4:3 10bit 4:2:2" },
  { bit: 9,  qidHex: "0x00B5", group: "4K-A", sensorArea: "APS-C 4:3", official: false, pal: false, allI: true, labelZh: "4K-A APS-C 4:3 · 29.97p ALL-I", labelEn: "4K-A APS-C 4:3 29.97p ALL-I", detailZh: "3328×2496 APS-C 4:3 全帧内 400M (V60+)" },
  { bit: 10, qidHex: "0x00B8", group: "4K-A", sensorArea: "APS-C 4:3", official: false, pal: false, allI: true, labelZh: "4K-A APS-C 4:3 · 23.98p ALL-I", labelEn: "4K-A APS-C 4:3 23.98p ALL-I", detailZh: "3328×2496 APS-C 4:3 全帧内 400M (V60+)" },
  { bit: 11, qidHex: "0x00BB", group: "4K-A", sensorArea: "APS-C 4:3", official: false, pal: false, allI: true, labelZh: "4K-A APS-C 4:3 · 24.00p ALL-I", labelEn: "4K-A APS-C 4:3 True 24p ALL-I", detailZh: "3328×2496 APS-C 4:3 真24p全帧内 400M" },
  { bit: 14, qidHex: "0x0092", group: "C4K",  sensorArea: "APS-C",     official: true,  pal: false, labelZh: "C4K APS-C · 59.94p 8b 原厂",    labelEn: "C4K APS-C 59.94p 8b Stock",   detailZh: "4096×2160 APS-C 8bit 150M 原厂默认" },
  { bit: 15, qidHex: "0x0093", group: "C4K",  sensorArea: "APS-C",     official: true,  pal: true,  labelZh: "C4K APS-C · 50.00p 8b PAL原厂", labelEn: "C4K APS-C 50.00p 8b PAL",     detailZh: "4096×2160 APS-C 8bit 150M PAL原厂" },
  { bit: 16, qidHex: "0x0090", group: "C4K",  sensorArea: "Full",      official: false, pal: false, allI: true, labelZh: "C4K Full · 29.97p 400M ALL-I", labelEn: "C4K Full 29.97p 400M ALL-I",  detailZh: "4096×2160 Full 10bit 4:2:2 400M全帧内" },
  { bit: 17, qidHex: "0x0094", group: "C4K",  sensorArea: "Full",      official: true,  pal: false, labelZh: "C4K Full · 29.97p 10b 原厂",    labelEn: "C4K Full 29.97p 10b Stock",   detailZh: "4096×2160 Full 10bit 4:2:2 150M 原厂" },
  { bit: 18, qidHex: "0x00FE", group: "C4K",  sensorArea: "Full",      official: true,  pal: true,  labelZh: "C4K Full · 25.00p 10b PAL原厂", labelEn: "C4K Full 25.00p 10b PAL",     detailZh: "4096×2160 Full 10bit 4:2:2 PAL原厂" },
  { bit: 19, qidHex: "0x0098", group: "C4K",  sensorArea: "Full",      official: false, pal: false, allI: true, labelZh: "C4K Full · 23.98p 400M ALL-I", labelEn: "C4K Full 23.98p 400M ALL-I",  detailZh: "4096×2160 Full 10bit 4:2:2 400M全帧内" },
  { bit: 20, qidHex: "0x0096", group: "C4K",  sensorArea: "Full",      official: true,  pal: false, labelZh: "C4K Full · 23.98p 10b 原厂",    labelEn: "C4K Full 23.98p 10b Stock",   detailZh: "4096×2160 Full 10bit 4:2:2 150M 原厂" },
  { bit: 21, qidHex: "0x009A", group: "C4K",  sensorArea: "Full",      official: false, pal: false, allI: true, labelZh: "C4K Full · 24.00p 400M ALL-I", labelEn: "C4K Full True 24p 400M ALL-I", detailZh: "4096×2160 Full 真24p 400M全帧内" },
  { bit: 22, qidHex: "0x009B", group: "4K",   sensorArea: "APS-C",     official: true,  pal: false, labelZh: "4K APS-C · 59.94p 10b 原厂",    labelEn: "4K APS-C 59.94p 10b Stock",   detailZh: "3840×2160 APS-C 10bit HEVC 200M 原厂" },
  { bit: 23, qidHex: "0x009C", group: "4K",   sensorArea: "APS-C",     official: true,  pal: true,  labelZh: "4K APS-C · 50.00p 10b PAL原厂", labelEn: "4K APS-C 50.00p 10b PAL",     detailZh: "3840×2160 APS-C 10bit HEVC PAL原厂" },
  { bit: 41, qidHex: "0x009E", group: "4K",   sensorArea: "APS-C",     official: false, pal: false, labelZh: "4K APS-C · 48.00p 10b",         labelEn: "4K APS-C 48.00p 10b",         detailZh: "3840×2160 APS-C 48.00p 10bit 200M" },
  { bit: 24, qidHex: "0x009F", group: "4K",   sensorArea: "APS-C",     official: true,  pal: false, labelZh: "4K APS-C · 59.94p 8b 原厂",     labelEn: "4K APS-C 59.94p 8b Stock",    detailZh: "3840×2160 APS-C 8bit 150M 原厂" },
  { bit: 25, qidHex: "0x00A0", group: "4K",   sensorArea: "APS-C",     official: true,  pal: true,  labelZh: "4K APS-C · 50.00p 8b PAL原厂",  labelEn: "4K APS-C 50.00p 8b PAL",      detailZh: "3840×2160 APS-C 8bit 150M PAL原厂" },
  { bit: 26, qidHex: "0x00A3", group: "4K",   sensorArea: "Full",      official: false, pal: false, allI: true, labelZh: "4K Full · 29.97p 400M ALL-I",  labelEn: "4K Full 29.97p 400M ALL-I",   detailZh: "3840×2160 Full 10bit 4:2:2 400M全帧内" },
  { bit: 27, qidHex: "0x00A1", group: "4K",   sensorArea: "Full",      official: true,  pal: false, labelZh: "4K Full · 29.97p 10b 原厂",     labelEn: "4K Full 29.97p 10b Stock",    detailZh: "3840×2160 Full 10bit 4:2:2 150M 原厂" },
  { bit: 28, qidHex: "0x00A2", group: "4K",   sensorArea: "Full",      official: true,  pal: true,  labelZh: "4K Full · 25.00p 10b PAL原厂",  labelEn: "4K Full 25.00p 10b PAL",      detailZh: "3840×2160 Full 10bit 4:2:2 PAL原厂" },
  { bit: 29, qidHex: "0x00A9", group: "4K",   sensorArea: "Full",      official: false, pal: false, allI: true, labelZh: "4K Full · 23.98p 400M ALL-I",  labelEn: "4K Full 23.98p 400M ALL-I",   detailZh: "3840×2160 Full 10bit 4:2:2 400M全帧内" },
  { bit: 30, qidHex: "0x00A8", group: "4K",   sensorArea: "Full",      official: true,  pal: false, labelZh: "4K Full · 23.98p 10b 原厂",     labelEn: "4K Full 23.98p 10b Stock",    detailZh: "3840×2160 Full 10bit 4:2:2 150M 原厂" },
  { bit: 31, qidHex: "0x00AC", group: "4K",   sensorArea: "Full",      official: false, pal: false, allI: true, labelZh: "4K Full · 24.00p 400M ALL-I",  labelEn: "4K Full True 24p 400M ALL-I", detailZh: "3840×2160 Full 真24p 400M全帧内" },
  { bit: 42, qidHex: "0x00C6", group: "FHD",  sensorArea: "Full",      official: false, pal: false, labelZh: "FHD Full · 119.88p 10b 含录音", labelEn: "FHD Full 119.88p 10b Audio",  detailZh: "1920×1080 Full 10bit HEVC 150M 支持 48kHz LPCM 录音" },
  { bit: 43, qidHex: "0x00C7", group: "FHD",  sensorArea: "Full",      official: false, pal: true,  labelZh: "FHD Full · 100.00p PAL 含录音", labelEn: "FHD Full 100.00p PAL Audio",  detailZh: "1920×1080 Full PAL 10bit HEVC 150M 支持 48kHz LPCM 录音" },
  { bit: 32, qidHex: "0x00BC", group: "FHD",  sensorArea: "Full",      official: false, pal: false, allI: true, labelZh: "FHD Full · 59.94p 200M ALL-I", labelEn: "FHD Full 59.94p 200M ALL-I",  detailZh: "1920×1080 Full 10bit 4:2:2 200M全帧内" },
  { bit: 33, qidHex: "0x00BE", group: "FHD",  sensorArea: "Full",      official: true,  pal: false, labelZh: "FHD Full · 59.94p 10b 原厂",    labelEn: "FHD Full 59.94p 10b Stock",   detailZh: "1920×1080 Full 10bit 4:2:2 100M 原厂" },
  { bit: 34, qidHex: "0x00BF", group: "FHD",  sensorArea: "Full",      official: true,  pal: true,  labelZh: "FHD Full · 50.00p 10b PAL原厂", labelEn: "FHD Full 50.00p 10b PAL",     detailZh: "1920×1080 Full 10bit 4:2:2 PAL原厂" },
  { bit: 35, qidHex: "0x00CA", group: "FHD",  sensorArea: "Full",      official: false, pal: false, allI: true, labelZh: "FHD Full · 29.97p 200M ALL-I", labelEn: "FHD Full 29.97p 200M ALL-I",  detailZh: "1920×1080 Full 10bit 4:2:2 200M全帧内" },
  { bit: 36, qidHex: "0x00CC", group: "FHD",  sensorArea: "Full",      official: true,  pal: false, labelZh: "FHD Full · 29.97p 10b 原厂",    labelEn: "FHD Full 29.97p 10b Stock",   detailZh: "1920×1080 Full 10bit 4:2:2 100M 原厂" },
  { bit: 37, qidHex: "0x00CD", group: "FHD",  sensorArea: "Full",      official: true,  pal: true,  labelZh: "FHD Full · 25.00p 10b PAL原厂", labelEn: "FHD Full 25.00p 10b PAL",     detailZh: "1920×1080 Full 10bit 4:2:2 PAL原厂" },
  { bit: 38, qidHex: "0x00D0", group: "FHD",  sensorArea: "Full",      official: false, pal: false, allI: true, labelZh: "FHD Full · 23.98p 200M ALL-I", labelEn: "FHD Full 23.98p 200M ALL-I",  detailZh: "1920×1080 Full 10bit 4:2:2 200M全帧内" },
  { bit: 39, qidHex: "0x00D4", group: "FHD",  sensorArea: "Full",      official: false, pal: false, labelZh: "FHD Full · 24.00p 真24p",       labelEn: "FHD Full True 24.00p 10b",    detailZh: "1920×1080 Full 真24p 10bit" },
];

export function isVideoFormatStarred(mask: number[], bit: number): boolean {
  if (bit < 0 || bit >= 48) return false;
  return (((mask[bit >> 3] ?? 0) >> (bit & 7)) & 1) === 1;
}

export function toggleVideoFormatStar(mask: number[], bit: number): number[] {
  const next = [0, 0, 0, 0, 0, 0].map((_, i) => (mask[i] ?? 0) & 0xff);
  if (bit >= 0 && bit < 48) {
    next[bit >> 3] ^= 1 << (bit & 7);
  }
  return next;
}

export function countStarredVideoFormats(mask: number[]): number {
  let c = 0;
  for (const e of VIDEO_FORMAT_CATALOG) {
    if (isVideoFormatStarred(mask, e.bit)) c++;
  }
  return c;
}

export function buildOfficialVideoMask(): number[] {
  const mask = [0, 0, 0, 0, 0, 0];
  for (const e of VIDEO_FORMAT_CATALOG) {
    if (e.official) mask[e.bit >> 3] |= 1 << (e.bit & 7);
  }
  return mask;
}
