import * as crypto from "node:crypto";
import * as fs from "node:fs/promises";
import { OFFICIAL_S5_V29_SHA256, OFFICIAL_S5_V29_SIZE } from "./constants";

export { OFFICIAL_S5_V29_SHA256, OFFICIAL_S5_V29_SIZE };

export interface FirmwareVerifyResult {
  readonly ok: boolean;
  readonly filePath: string;
  readonly fileSize: number;
  readonly sha256: string;
  readonly expectedSha256: string;
  readonly reason: string;
}

export async function sha256File(filePath: string): Promise<{ size: number; sha256: string }> {
  const st = await fs.stat(filePath);
  const hash = crypto.createHash("sha256");
  const fh = await fs.open(filePath, "r");
  const chunk = Buffer.alloc(1024 * 1024);
  try {
    let offset = 0;
    while (offset < st.size) {
      const { bytesRead } = await fh.read(chunk, 0, chunk.length, offset);
      if (bytesRead <= 0) break;
      hash.update(chunk.subarray(0, bytesRead));
      offset += bytesRead;
    }
  } finally {
    await fh.close();
  }
  return { size: st.size, sha256: hash.digest("hex") };
}

export async function verifyOfficialV29Firmware(
  filePath: string,
  expectedSha256 = OFFICIAL_S5_V29_SHA256,
  expectedSize = OFFICIAL_S5_V29_SIZE,
): Promise<FirmwareVerifyResult> {
  try {
    const { size, sha256 } = await sha256File(filePath);
    if (size !== expectedSize) {
      return {
        ok: false,
        filePath,
        fileSize: size,
        sha256,
        expectedSha256,
        reason: `Size mismatch: expected ${expectedSize} B, got ${size} B`,
      };
    }
    if (sha256.toLowerCase() !== expectedSha256.toLowerCase()) {
      return {
        ok: false,
        filePath,
        fileSize: size,
        sha256,
        expectedSha256,
        reason: `SHA-256 mismatch: got ${sha256}, expected ${expectedSha256}`,
      };
    }
    return {
      ok: true,
      filePath,
      fileSize: size,
      sha256,
      expectedSha256,
      reason: "Verified exact official Panasonic DC-S5 (MC801) V2.90 image",
    };
  } catch (err) {
    return {
      ok: false,
      filePath,
      fileSize: 0,
      sha256: "",
      expectedSha256,
      reason: err instanceof Error ? err.message : String(err),
    };
  }
}

export function parseSha256Sums(content: string): Record<string, string> {
  const out: Record<string, string> = {};
  for (const raw of content.split(/\r?\n/)) {
    const line = raw.trim();
    if (!line) continue;
    const m = /^([0-9a-fA-F]{64})\s+\*?(.+)$/.exec(line);
    if (m) {
      out[m[2].trim()] = m[1].toLowerCase();
    }
  }
  return out;
}
