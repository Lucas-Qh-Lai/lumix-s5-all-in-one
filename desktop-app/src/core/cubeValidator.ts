import { promises as fs } from "node:fs";
import path from "node:path";

export const SUPPORTED_CUBE_3D_SIZES = [9, 17, 33, 65] as const;

export interface CubeInspectionResult {
  filePath: string;
  filename: string;
  bytes: number;
  ok: boolean;
  title: string;
  lut3dSize: number | null;
  lut1dSize: number | null;
  level: "ok" | "warn" | "error";
  messageZh: string;
  messageEn: string;
}

/**
 * Pure parser for .cube header text (matches firmware src/s5_cube_loader.h exact rules:
 * strictly accepts 3D LUT sizes {9, 17, 33, 65}, rejects 1D-only LUTs and unsupported grid sizes).
 */
export function inspectCubeHeaderText(
  text: string,
  filePath = "sample.cube",
  bytes = text.length
): CubeInspectionResult {
  const filename = path.basename(filePath);
  let title = "";
  let lut3dSize: number | null = null;
  let lut1dSize: number | null = null;
  let hasDataRow = false;

  for (const rawLine of text.split(/\r?\n/)) {
    const line = rawLine.trim();
    if (!line || line.startsWith("#")) continue;

    if (/^TITLE\s+/i.test(line)) {
      title = line
        .replace(/^TITLE\s+/i, "")
        .trim()
        .replace(/^["']|["']$/g, "");
      continue;
    }
    const m3 = line.match(/^LUT_3D_SIZE\s+(\d+)/i);
    if (m3) {
      lut3dSize = Number.parseInt(m3[1], 10);
      continue;
    }
    const m1 = line.match(/^LUT_1D_SIZE\s+(\d+)/i);
    if (m1) {
      lut1dSize = Number.parseInt(m1[1], 10);
      continue;
    }
    if (/^[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?\s+[+-]?(?:\d+\.?\d*|\.\d+)(?:[eE][+-]?\d+)?\s+[+-]?(?:\d+\.?\d*|\.\d+)/.test(line)) {
      hasDataRow = true;
      if (lut3dSize !== null || lut1dSize !== null) break;
    }
  }

  if (lut3dSize === null && lut1dSize !== null) {
    return {
      filePath,
      filename,
      bytes,
      ok: false,
      title,
      lut3dSize,
      lut1dSize,
      level: "error",
      messageZh: `检测到 1D LUT (${lut1dSize})，相机仅支持 3D .cube（9³/17³/33³/65³）`,
      messageEn: `1D LUT (${lut1dSize}) is unsupported; camera requires 3D .cube (9/17/33/65)`,
    };
  }

  if (lut3dSize === null) {
    return {
      filePath,
      filename,
      bytes,
      ok: false,
      title,
      lut3dSize,
      lut1dSize,
      level: "error",
      messageZh: "未检测到 LUT_3D_SIZE 文件头，可能不是标准 .cube 文件",
      messageEn: "Missing LUT_3D_SIZE header; not a valid 3D .cube file",
    };
  }

  if (!(SUPPORTED_CUBE_3D_SIZES as readonly number[]).includes(lut3dSize)) {
    return {
      filePath,
      filename,
      bytes,
      ok: false,
      title,
      lut3dSize,
      lut1dSize,
      level: "error",
      messageZh: `不支持 ${lut3dSize}³ 网格（易出现黑点），请在达芬奇/PS 重导出为 33³ 或 17³`,
      messageEn: `Unsupported ${lut3dSize}³ grid; re-export as 33³ or 17³ to avoid black artifacts`,
    };
  }

  if (!hasDataRow) {
    return {
      filePath,
      filename,
      bytes,
      ok: false,
      title,
      lut3dSize,
      lut1dSize,
      level: "error",
      messageZh: `已声明 ${lut3dSize}³ 但未找到 RGB 数值行，文件可能已截断`,
      messageEn: `Declared ${lut3dSize}³ but no RGB triplets found (file may be truncated)`,
    };
  }

  if (lut3dSize === 65) {
    return {
      filePath,
      filename,
      bytes,
      ok: true,
      title,
      lut3dSize,
      lut1dSize,
      level: "warn",
      messageZh: "65³ 有效（机内流式降采样至 33³，推荐导出 33³ 加载更快）",
      messageEn: "65³ valid (stream-downsampled to 33³ in-camera; 33³ loads faster)",
    };
  }

  if (lut3dSize === 9) {
    return {
      filePath,
      filename,
      bytes,
      ok: true,
      title,
      lut3dSize,
      lut1dSize,
      level: "ok",
      messageZh: "9³ 有效（机内自动三线性插值升采样至 33³）",
      messageEn: "9³ valid (auto-upsampled cleanly to 33³ in-camera)",
    };
  }

  return {
    filePath,
    filename,
    bytes,
    ok: true,
    title,
    lut3dSize,
    lut1dSize,
    level: "ok",
    messageZh: `${lut3dSize}³ 原生高精度就绪${title ? ` · ${title}` : ""}`,
    messageEn: `${lut3dSize}³ native precision ready${title ? ` · ${title}` : ""}`,
  };
}

export async function inspectCubeFile(filePath: string): Promise<CubeInspectionResult> {
  const filename = path.basename(filePath);
  try {
    const st = await fs.stat(filePath);
    const fh = await fs.open(filePath, "r");
    try {
      const readLen = Math.min(st.size, 65536);
      const buf = Buffer.alloc(readLen);
      const { bytesRead } = await fh.read(buf, 0, readLen, 0);
      const text = buf.subarray(0, bytesRead).toString("utf8");
      return inspectCubeHeaderText(text, filePath, st.size);
    } finally {
      await fh.close();
    }
  } catch (err) {
    return {
      filePath,
      filename,
      bytes: 0,
      ok: false,
      title: "",
      lut3dSize: null,
      lut1dSize: null,
      level: "error",
      messageZh: `无法读取文件：${err instanceof Error ? err.message : String(err)}`,
      messageEn: `Failed to read file: ${err instanceof Error ? err.message : String(err)}`,
    };
  }
}

export async function inspectCubeFiles(filePaths: string[]): Promise<CubeInspectionResult[]> {
  return Promise.all(filePaths.map((fp) => inspectCubeFile(fp)));
}
