import * as crypto from "node:crypto";
import * as fs from "node:fs/promises";
import * as path from "node:path";
import { encodeCcDiskCfgV5, verifyCcDiskCfgV5 } from "./ccConfigV5";
import {
  buildTrimmedManifestText,
  evaluateSelection,
  type SelectionMap,
} from "./moduleCatalog";

export interface DeployOptions {
  readonly sdRootDir: string;
  readonly selection: SelectionMap;
  readonly baseVariant: "stock_ecdsa" | "permanent_ecdsa" | "mod_only";
  readonly distDir: string;
  readonly includeSampleLut?: boolean;
  readonly cleanAppleDouble?: boolean;
}

export interface DeployedFileAudit {
  readonly relativePath: string;
  readonly bytes: number;
  readonly sha256: string;
  readonly readbackOk: boolean;
}

export interface DeployResult {
  readonly ok: boolean;
  readonly sdRootDir: string;
  readonly files: DeployedFileAudit[];
  readonly removedAppleDoubleFiles: string[];
  readonly skippedOptionalModules: string[];
  readonly totalBytesWritten: number;
  readonly cfgValidReadback: boolean;
  readonly error?: string;
}

async function writeAndVerify(
  targetRoot: string,
  relPath: string,
  data: Uint8Array,
): Promise<DeployedFileAudit> {
  const fullPath = path.join(targetRoot, relPath);
  await fs.mkdir(path.dirname(fullPath), { recursive: true });
  await fs.writeFile(fullPath, data);

  const expectedHash = crypto.createHash("sha256").update(data).digest("hex");
  const readback = await fs.readFile(fullPath);
  const actualHash = crypto.createHash("sha256").update(readback).digest("hex");

  return {
    relativePath: relPath,
    bytes: readback.byteLength,
    sha256: actualHash,
    readbackOk: readback.byteLength === data.byteLength && actualHash === expectedHash,
  };
}

export async function purgeAppleDoubleFiles(rootDir: string): Promise<string[]> {
  const removed: string[] = [];
  async function walk(dir: string): Promise<void> {
    let entries;
    try {
      entries = await fs.readdir(dir, { withFileTypes: true });
    } catch {
      return;
    }
    for (const ent of entries) {
      const full = path.join(dir, ent.name);
      if (ent.isDirectory()) {
        await walk(full);
      } else if (ent.isFile() && (ent.name.startsWith("._") || ent.name === ".DS_Store")) {
        await fs.unlink(full);
        removed.push(path.relative(rootDir, full));
      }
    }
  }
  await walk(rootDir);
  return removed;
}

export async function deployToSdCard(opts: DeployOptions): Promise<DeployResult> {
  const summary = evaluateSelection(opts.selection);
  const files: DeployedFileAudit[] = [];
  const skippedOptionalModules: string[] = [];

  try {
    await fs.mkdir(opts.sdRootDir, { recursive: true });

    // 1. Always deploy runtime S5_MOD.BIN
    const modSrc = path.join(opts.distDir, "S5_MOD.BIN");
    const modData = await fs.readFile(modSrc);
    files.push(await writeAndVerify(opts.sdRootDir, "S5_MOD.BIN", modData));

    // 2. Optional firmware base binary
    if (opts.baseVariant === "stock_ecdsa") {
      const bin = await fs.readFile(path.join(opts.distDir, "S5___V30_stock_ecdsa.bin"));
      files.push(await writeAndVerify(opts.sdRootDir, "S5___V30_stock_ecdsa.bin", bin));
    } else if (opts.baseVariant === "permanent_ecdsa") {
      const bin = await fs.readFile(path.join(opts.distDir, "S5___V30.bin"));
      files.push(await writeAndVerify(opts.sdRootDir, "S5___V30.bin", bin));
    }

    // 3. Generate and verify exact 128-byte S5_CC.CFG v5 matching selected features
    const cfgBytes = encodeCcDiskCfgV5(summary.configV5);
    const cfgAudit = await writeAndVerify(opts.sdRootDir, "S5_CC.CFG", cfgBytes);
    files.push(cfgAudit);
    const cfgReadback = await fs.readFile(path.join(opts.sdRootDir, "S5_CC.CFG"));
    const cfgValidReadback = verifyCcDiskCfgV5(new Uint8Array(cfgReadback));

    // 4. Write trimmed module manifest
    const manifestBytes = new TextEncoder().encode(buildTrimmedManifestText(opts.selection));
    files.push(await writeAndVerify(opts.sdRootDir, "S5_MODS.LST", manifestBytes));

    // 5. Conditional asset deployment (physical pruning!)
    if (summary.deployMenuBg) {
      const bgPath = path.join(opts.distDir, "MENU_BG.BIN");
      try {
        const bgData = await fs.readFile(bgPath);
        files.push(await writeAndVerify(opts.sdRootDir, "MENU_BG.BIN", bgData));
      } catch {
        skippedOptionalModules.push("MENU_BG.BIN (source not found in dist/)");
      }
    } else {
      skippedOptionalModules.push("MENU_BG.BIN");
      // Remove previously deployed file if user unchecked it
      await fs.unlink(path.join(opts.sdRootDir, "MENU_BG.BIN")).catch(() => {});
    }

    if (summary.deployLutDir) {
      const listTxt = new TextEncoder().encode(
        "# Put up to 100 .cube or .vlt LUT files in A:\\LUT\\ (8.3 or <43 chars)\n",
      );
      files.push(await writeAndVerify(opts.sdRootDir, path.join("LUT", "LIST.TXT"), listTxt));
    } else {
      skippedOptionalModules.push("LUT/LIST.TXT");
    }

    if (summary.deploySoundsDir) {
      const note = new TextEncoder().encode(
        "# Place custom 00.wav .. 27.wav PCM sounds here (slot 01 = focus beep)\n",
      );
      files.push(await writeAndVerify(opts.sdRootDir, path.join("SOUNDS", "README.txt"), note));
    } else {
      skippedOptionalModules.push("SOUNDS/");
    }

    const removedAppleDoubleFiles =
      opts.cleanAppleDouble !== false ? await purgeAppleDoubleFiles(opts.sdRootDir) : [];

    const allOk = cfgValidReadback && files.every((f) => f.readbackOk);
    const totalBytesWritten = files.reduce((acc, f) => acc + f.bytes, 0);

    return {
      ok: allOk,
      sdRootDir: opts.sdRootDir,
      files,
      removedAppleDoubleFiles,
      skippedOptionalModules,
      totalBytesWritten,
      cfgValidReadback,
    };
  } catch (err) {
    return {
      ok: false,
      sdRootDir: opts.sdRootDir,
      files,
      removedAppleDoubleFiles: [],
      skippedOptionalModules,
      totalBytesWritten: 0,
      cfgValidReadback: false,
      error: err instanceof Error ? err.message : String(err),
    };
  }
}
