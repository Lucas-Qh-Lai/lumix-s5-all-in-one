import * as crypto from "node:crypto";
import * as fs from "node:fs/promises";
import * as path from "node:path";
import { RESCUE_LEVELS } from "./constants";
import { verifyOfficialV29Firmware } from "./firmwareVerifier";

export { RESCUE_LEVELS };

export interface RescueBuildResult {
  readonly ok: boolean;
  readonly targetPath: string;
  readonly bytes: number;
  readonly sha256: string;
  readonly reason: string;
}

export async function prepareChannel4RescueSd(
  officialV29Path: string,
  sdRootDir: string,
  opts?: { expectedSha256?: string; expectedSize?: number },
): Promise<RescueBuildResult> {
  const verify = await verifyOfficialV29Firmware(
    officialV29Path,
    opts?.expectedSha256,
    opts?.expectedSize,
  );
  if (!verify.ok) {
    return {
      ok: false,
      targetPath: path.join(sdRootDir, "MC801.upd"),
      bytes: 0,
      sha256: "",
      reason: `Official V2.90 verification failed: ${verify.reason}`,
    };
  }

  await fs.mkdir(sdRootDir, { recursive: true });
  const targetPath = path.join(sdRootDir, "MC801.upd");
  const data = await fs.readFile(officialV29Path);
  await fs.writeFile(targetPath, data);

  const readback = await fs.readFile(targetPath);
  const sha = crypto.createHash("sha256").update(readback).digest("hex");
  const ok = sha === verify.sha256 && readback.byteLength === data.byteLength;

  return {
    ok,
    targetPath,
    bytes: readback.byteLength,
    sha256: sha,
    reason: ok
      ? "MC801.upd written & readback SHA-256 verified cleanly."
      : "Readback verification failed after writing MC801.upd.",
  };
}
