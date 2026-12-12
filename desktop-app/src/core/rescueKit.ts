import { promises as fs } from "node:fs";
import path from "node:path";
import crypto from "node:crypto";
import { verifyOfficialV29Firmware } from "./firmwareVerifier.js";
import { ejectSdCard, purgeManagedAppleDoubleFiles } from "./sdDeployer.js";

export interface RescueKitResult {
  ok: boolean;
  outputPath: string;
  sha256: string;
  bytes: number;
  ejected: boolean;
  ejectMessage: string;
  log: string[];
}

export async function prepareChannel4RescueSd(
  officialV29Path: string,
  sdRoot: string,
  autoEject = true
): Promise<RescueKitResult> {
  const log: string[] = [];
  const outPath = path.join(sdRoot, "MC801.upd");
  try {
    const check = await verifyOfficialV29Firmware(officialV29Path);
    if (!check.ok) {
      return {
        ok: false,
        outputPath: outPath,
        sha256: check.sha256,
        bytes: check.fileSize,
        ejected: false,
        ejectMessage: "校验未通过",
        log: [check.reason],
      };
    }
    log.push(`[校验通过] 官方 V2.90 SHA-256 精确匹配 (${check.fileSize} B)`);

    // Stream copy with fsync to avoid 180MB RAM spike
    const inFh = await fs.open(officialV29Path, "r");
    const outFh = await fs.open(outPath, "w");
    const hash = crypto.createHash("sha256");
    let total = 0;
    try {
      const chunk = Buffer.allocUnsafe(512 * 1024);
      while (true) {
        const { bytesRead } = await inFh.read(chunk, 0, chunk.length, null);
        if (bytesRead <= 0) break;
        await outFh.write(chunk, 0, bytesRead);
        hash.update(chunk.subarray(0, bytesRead));
        total += bytesRead;
      }
      await outFh.sync();
    } finally {
      await inFh.close();
      await outFh.close();
    }

    const digest = hash.digest("hex");
    if (digest !== check.sha256 || total !== check.fileSize) {
      throw new Error("写入 MC801.upd 后校验不一致，请更换读卡器或 SD 卡重试！");
    }
    log.push(`[写卡完成] 已写入 ${outPath} 并完成落盘同步`);

    const cleaned = await purgeManagedAppleDoubleFiles(sdRoot);
    if (cleaned > 0) log.push(`[清理] 已移除 ${cleaned} 个隐藏残留文件`);

    let ejected = false;
    let ejectMessage = "请手动安全弹出 SD 卡。";
    if (autoEject) {
      const ej = await ejectSdCard(sdRoot);
      ejected = ej.ejected;
      ejectMessage = ej.message;
      log.push(`[弹出] ${ejectMessage}`);
    }

    log.push("[救砖步骤] 插入 SD 卡槽 1 → 按住「回放 + AF/AE Lock」拨动电源开机 → 静待进度条走完自动重启。");
    return { ok: true, outputPath: outPath, sha256: digest, bytes: total, ejected, ejectMessage, log };
  } catch (err) {
    return {
      ok: false,
      outputPath: outPath,
      sha256: "",
      bytes: 0,
      ejected: false,
      ejectMessage: "制作失败",
      log: [...log, `[ERROR] ${err instanceof Error ? err.message : String(err)}`],
    };
  }
}
