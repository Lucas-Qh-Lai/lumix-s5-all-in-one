/**
 * Exact 1:1 mirror of mod/s5_vid_catalog.h (40 canonical MOV video formats for Lumix DC-S5 MC801 V2.90).
 * Bit index 0..39 maps directly to CcDiskCfgV6.vidFavMask[6] (+0x74..+0x79).
 */

export type VideoGroupId = "6K" | "5.9K" | "4K-A" | "C4K" | "4K" | "FHD";

export interface VideoFormatEntry {
  bit: number;
  qidHex: string;
  group: VideoGroupId;
  official: boolean;
  pal: boolean;
  allI?: boolean;
  labelZh: string;
  labelEn: string;
  detailZh: string;
}

export const VIDEO_GROUPS: { id: VideoGroupId; titleZh: string; titleEn: string }[] = [
  { id: "6K", titleZh: "6K 片门 (3:2)", titleEn: "6K Open Gate (3:2)" },
  { id: "5.9K", titleZh: "5.9K 全画幅 (16:9)", titleEn: "5.9K Full-Frame (16:9)" },
  { id: "4K-A", titleZh: "4K-A 变形 / 3K 片门", titleEn: "4K-A 4:3 / 3K OG" },
  { id: "C4K", titleZh: "Cinema 4K (17:9)", titleEn: "Cinema 4K (17:9)" },
  { id: "4K", titleZh: "4K UHD (16:9)", titleEn: "4K UHD (16:9)" },
  { id: "FHD", titleZh: "FHD 1080p", titleEn: "FHD 1080p" },
];

export const VIDEO_FORMAT_CATALOG: VideoFormatEntry[] = [
  { bit: 0,  qidHex: "0x00ED", group: "6K",   official: false, pal: false, labelZh: "6K片门 23.98p 10b 200M",  labelEn: "6K OG 23.98p 10b 200M",   detailZh: "5952×3968 3:2全传感器 HEVC 10bit 200M" },
  { bit: 1,  qidHex: "0x00EE", group: "6K",   official: false, pal: false, labelZh: "6K片门 24.00p 真24p",     labelEn: "6K OG True 24.00p 10b",   detailZh: "5952×3968 电影真24p 果冻更低" },
  { bit: 2,  qidHex: "0x00F4", group: "5.9K", official: false, pal: false, labelZh: "5.9K 29.97p 10b 200M",    labelEn: "5.9K 29.97p 10b 200M",    detailZh: "5888×3312 16:9全幅 HEVC 可提265M" },
  { bit: 3,  qidHex: "0x00F3", group: "5.9K", official: false, pal: true,  labelZh: "5.9K 25.00p 10b PAL",     labelEn: "5.9K 25.00p 10b PAL",     detailZh: "5888×3312 16:9全幅 PAL 200M/210M" },
  { bit: 4,  qidHex: "0x00F2", group: "5.9K", official: false, pal: false, labelZh: "5.9K 24.00p 真24p",       labelEn: "5.9K True 24.00p 10b",    detailZh: "5888×3312 16:9全幅 电影真24.00p" },
  { bit: 5,  qidHex: "0x00F1", group: "5.9K", official: false, pal: false, labelZh: "5.9K 23.98p 10b 200M",    labelEn: "5.9K 23.98p 10b 200M",    detailZh: "5888×3312 16:9全幅 HEVC 200M" },
  { bit: 6,  qidHex: "0x00AE", group: "4K-A", official: false, pal: false, labelZh: "4K-A 59.94p 4:3 10b",     labelEn: "4K-A 59.94p 4:3 10b",     detailZh: "3328×2496 4:3变形/3K高帧 200M" },
  { bit: 7,  qidHex: "0x00AF", group: "4K-A", official: false, pal: true,  labelZh: "4K-A 50.00p 4:3 PAL",     labelEn: "4K-A 50.00p 4:3 PAL",     detailZh: "3328×2496 4:3变形/3K高帧 PAL" },
  { bit: 8,  qidHex: "0x00B4", group: "4K-A", official: false, pal: false, labelZh: "4K-A 29.97p 4:2:2 150M",  labelEn: "4K-A 29.97p 4:2:2 150M",  detailZh: "3328×2496 4:3变形 10bit 4:2:2" },
  { bit: 9,  qidHex: "0x00B5", group: "4K-A", official: false, pal: false, allI: true, labelZh: "4K-A 29.97p 400M ALL-I", labelEn: "4K-A 29.97p 400M ALL-I", detailZh: "3328×2496 4:3全帧内 400M (V60+)" },
  { bit: 10, qidHex: "0x00B8", group: "4K-A", official: false, pal: false, allI: true, labelZh: "4K-A 23.98p 400M ALL-I", labelEn: "4K-A 23.98p 400M ALL-I", detailZh: "3328×2496 4:3全帧内 400M (V60+)" },
  { bit: 11, qidHex: "0x00BB", group: "4K-A", official: false, pal: false, allI: true, labelZh: "4K-A 24.00p 400M ALL-I", labelEn: "4K-A True 24p 400M ALL-I", detailZh: "3328×2496 真24p全帧内 400M" },
  { bit: 12, qidHex: "0x008B", group: "C4K",  official: false, pal: false, labelZh: "C4K 59.94p 10b HEVC",     labelEn: "C4K 59.94p 10b HEVC",     detailZh: "4096×2160 10bit 200M 原厂隐藏释放" },
  { bit: 13, qidHex: "0x008C", group: "C4K",  official: false, pal: true,  labelZh: "C4K 50.00p 10b PAL",      labelEn: "C4K 50.00p 10b PAL",      detailZh: "4096×2160 10bit 200M PAL隐藏释放" },
  { bit: 14, qidHex: "0x0092", group: "C4K",  official: true,  pal: false, labelZh: "C4K 59.94p 8b 原厂",      labelEn: "C4K 59.94p 8b Stock",     detailZh: "4096×2160 8bit 150M 原厂默认" },
  { bit: 15, qidHex: "0x0093", group: "C4K",  official: true,  pal: true,  labelZh: "C4K 50.00p 8b PAL原厂",   labelEn: "C4K 50.00p 8b PAL Stock", detailZh: "4096×2160 8bit 150M PAL原厂" },
  { bit: 16, qidHex: "0x0090", group: "C4K",  official: false, pal: false, allI: true, labelZh: "C4K 29.97p 400M ALL-I",  labelEn: "C4K 29.97p 400M ALL-I",   detailZh: "4096×2160 10bit 4:2:2 400M全帧内" },
  { bit: 17, qidHex: "0x0094", group: "C4K",  official: true,  pal: false, labelZh: "C4K 29.97p 10b 原厂",     labelEn: "C4K 29.97p 10b Stock",    detailZh: "4096×2160 10bit 4:2:2 150M 原厂" },
  { bit: 18, qidHex: "0x00FE", group: "C4K",  official: true,  pal: true,  labelZh: "C4K 25.00p 10b PAL原厂",  labelEn: "C4K 25.00p 10b PAL",      detailZh: "4096×2160 10bit 4:2:2 PAL原厂" },
  { bit: 19, qidHex: "0x0098", group: "C4K",  official: false, pal: false, allI: true, labelZh: "C4K 23.98p 400M ALL-I",  labelEn: "C4K 23.98p 400M ALL-I",   detailZh: "4096×2160 10bit 4:2:2 400M全帧内" },
  { bit: 20, qidHex: "0x0096", group: "C4K",  official: true,  pal: false, labelZh: "C4K 23.98p 10b 原厂",     labelEn: "C4K 23.98p 10b Stock",    detailZh: "4096×2160 10bit 4:2:2 150M 原厂" },
  { bit: 21, qidHex: "0x009A", group: "C4K",  official: false, pal: false, allI: true, labelZh: "C4K 24.00p 400M ALL-I",  labelEn: "C4K True 24p 400M ALL-I", detailZh: "4096×2160 真24p 400M全帧内" },
  { bit: 22, qidHex: "0x009B", group: "4K",   official: true,  pal: false, labelZh: "4K 59.94p 10b 原厂",      labelEn: "4K 59.94p 10b Stock",     detailZh: "3840×2160 10bit HEVC 200M 原厂" },
  { bit: 23, qidHex: "0x009C", group: "4K",   official: true,  pal: true,  labelZh: "4K 50.00p 10b PAL原厂",   labelEn: "4K 50.00p 10b PAL",       detailZh: "3840×2160 10bit HEVC PAL原厂" },
  { bit: 24, qidHex: "0x009F", group: "4K",   official: true,  pal: false, labelZh: "4K 59.94p 8b 原厂",       labelEn: "4K 59.94p 8b Stock",      detailZh: "3840×2160 8bit 150M 原厂" },
  { bit: 25, qidHex: "0x00A0", group: "4K",   official: true,  pal: true,  labelZh: "4K 50.00p 8b PAL原厂",    labelEn: "4K 50.00p 8b PAL",        detailZh: "3840×2160 8bit 150M PAL原厂" },
  { bit: 26, qidHex: "0x00A3", group: "4K",   official: false, pal: false, allI: true, labelZh: "4K 29.97p 400M ALL-I",   labelEn: "4K 29.97p 400M ALL-I",    detailZh: "3840×2160 10bit 4:2:2 400M全帧内" },
  { bit: 27, qidHex: "0x00A1", group: "4K",   official: true,  pal: false, labelZh: "4K 29.97p 10b 原厂",      labelEn: "4K 29.97p 10b Stock",     detailZh: "3840×2160 10bit 4:2:2 150M 原厂" },
  { bit: 28, qidHex: "0x00A2", group: "4K",   official: true,  pal: true,  labelZh: "4K 25.00p 10b PAL原厂",   labelEn: "4K 25.00p 10b PAL",       detailZh: "3840×2160 10bit 4:2:2 PAL原厂" },
  { bit: 29, qidHex: "0x00A9", group: "4K",   official: false, pal: false, allI: true, labelZh: "4K 23.98p 400M ALL-I",   labelEn: "4K 23.98p 400M ALL-I",    detailZh: "3840×2160 10bit 4:2:2 400M全帧内" },
  { bit: 30, qidHex: "0x00A8", group: "4K",   official: true,  pal: false, labelZh: "4K 23.98p 10b 原厂",      labelEn: "4K 23.98p 10b Stock",     detailZh: "3840×2160 10bit 4:2:2 150M 原厂" },
  { bit: 31, qidHex: "0x00AC", group: "4K",   official: false, pal: false, allI: true, labelZh: "4K 24.00p 400M ALL-I",   labelEn: "4K True 24p 400M ALL-I",  detailZh: "3840×2160 真24p 400M全帧内" },
  { bit: 32, qidHex: "0x00BC", group: "FHD",  official: false, pal: false, allI: true, labelZh: "FHD 59.94p 200M ALL-I",  labelEn: "FHD 59.94p 200M ALL-I",   detailZh: "1920×1080 10bit 4:2:2 200M全帧内" },
  { bit: 33, qidHex: "0x00BE", group: "FHD",  official: true,  pal: false, labelZh: "FHD 59.94p 10b 原厂",     labelEn: "FHD 59.94p 10b Stock",    detailZh: "1920×1080 10bit 4:2:2 100M 原厂" },
  { bit: 34, qidHex: "0x00BF", group: "FHD",  official: true,  pal: true,  labelZh: "FHD 50.00p 10b PAL原厂",  labelEn: "FHD 50.00p 10b PAL",      detailZh: "1920×1080 10bit 4:2:2 PAL原厂" },
  { bit: 35, qidHex: "0x00CA", group: "FHD",  official: false, pal: false, allI: true, labelZh: "FHD 29.97p 200M ALL-I",  labelEn: "FHD 29.97p 200M ALL-I",   detailZh: "1920×1080 10bit 4:2:2 200M全帧内" },
  { bit: 36, qidHex: "0x00CC", group: "FHD",  official: true,  pal: false, labelZh: "FHD 29.97p 10b 原厂",     labelEn: "FHD 29.97p 10b Stock",    detailZh: "1920×1080 10bit 4:2:2 100M 原厂" },
  { bit: 37, qidHex: "0x00CD", group: "FHD",  official: true,  pal: true,  labelZh: "FHD 25.00p 10b PAL原厂",  labelEn: "FHD 25.00p 10b PAL",      detailZh: "1920×1080 10bit 4:2:2 PAL原厂" },
  { bit: 38, qidHex: "0x00D0", group: "FHD",  official: false, pal: false, allI: true, labelZh: "FHD 23.98p 200M ALL-I",  labelEn: "FHD 23.98p 200M ALL-I",   detailZh: "1920×1080 10bit 4:2:2 200M全帧内" },
  { bit: 39, qidHex: "0x00D4", group: "FHD",  official: false, pal: false, labelZh: "FHD 24.00p 10b 真24p",    labelEn: "FHD True 24.00p 10b",     detailZh: "1920×1080 真24p 10bit" },
];

export function isVideoFormatStarred(mask: number[], bit: number): boolean {
  if (bit < 0 || bit >= VIDEO_FORMAT_CATALOG.length) return false;
  return (((mask[bit >> 3] ?? 0) >> (bit & 7)) & 1) === 1;
}

export function toggleVideoFormatStar(mask: number[], bit: number): number[] {
  const next = [0, 0, 0, 0, 0, 0].map((_, i) => (mask[i] ?? 0) & 0xff);
  if (bit >= 0 && bit < VIDEO_FORMAT_CATALOG.length) {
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
