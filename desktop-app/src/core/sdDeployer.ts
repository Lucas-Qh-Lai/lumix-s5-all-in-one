import { execFile } from "node:child_process";
import * as crypto from "node:crypto";
import * as fs from "node:fs/promises";
import * as path from "node:path";
import { promisify } from "node:util";
import { encodeCcDiskCfgV5, verifyCcDiskCfgV5 } from "./ccConfigV5";
import {
  buildTrimmedManifestText,
  evaluateSelection,
  type SelectionMap,
} from "./moduleCatalog";

const execFileAsync = promisify(execFile);

export type BaseFirmwareId = "stock_ecdsa" | "permanent_ecdsa";

export interface BundledBaseInfo {
  readonly id: BaseFirmwareId;
  readonly filename: string;
  readonly available: boolean;
  readonly bytes: number;
  readonly sha256: string;
}

export interface EjectResult {
  readonly attempted: boolean;
  readonly ejected: boolean;
  readonly target?: string;
  readonly message: string;
}

export type ExecCommandFn = (
  cmd: string,
  args: string[],
) => Promise<{ stdout: string; stderr: string }>;

export interface DeployOptions {
  readonly sdRootDir: string;
  readonly selection: SelectionMap;
  readonly baseVariant: "stock_ecdsa" | "permanent_ecdsa" | "mod_only";
  readonly distDir: string;
  readonly includeSampleLut?: boolean;
  readonly cleanAppleDouble?: boolean;
  readonly autoEject?: boolean;
  readonly execRunner?: ExecCommandFn;
}

export interface BaseWriteOptions {
  readonly sdRootDir: string;
  readonly baseId: BaseFirmwareId;
  readonly distDir: string;
  readonly cleanAppleDouble?: boolean;
  readonly autoEject?: boolean;
  readonly execRunner?: ExecCommandFn;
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
  readonly eject: EjectResult;
  readonly error?: string;
}

export const BUNDLED_BASE_FILES: Record<BaseFirmwareId, string> = {
  stock_ecdsa: "S5___V30_stock_ecdsa.bin",
  permanent_ecdsa: "S5___V30.bin",
};

const CAMERA_BASE_FILENAME = "S5___V30.bin";

async function removeLegacyStockBase(sdRootDir: string): Promise<void> {
  try {
    await fs.unlink(path.join(sdRootDir, BUNDLED_BASE_FILES.stock_ecdsa));
  } catch (err) {
    if ((err as NodeJS.ErrnoException).code !== "ENOENT") {
      throw err;
    }
  }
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

export async function listBundledBases(distDir: string): Promise<BundledBaseInfo[]> {
  const entries = (Object.keys(BUNDLED_BASE_FILES) as BaseFirmwareId[]).map(async (id) => {
    const filename = BUNDLED_BASE_FILES[id];
    const full = path.join(distDir, filename);
    try {
      const st = await fs.stat(full);
      const buf = await fs.readFile(full);
      const sha256 = crypto.createHash("sha256").update(buf).digest("hex");
      return {
        id,
        filename,
        available: st.isFile() && st.size > 1_000_000,
        bytes: st.size,
        sha256,
      };
    } catch {
      return {
        id,
        filename,
        available: false,
        bytes: 0,
        sha256: "",
      };
    }
  });
  return Promise.all(entries);
}

export async function ejectSdCard(
  sdRootDir: string,
  platform: NodeJS.Platform = process.platform,
  execRunner?: ExecCommandFn,
): Promise<EjectResult> {
  const run: ExecCommandFn =
    execRunner ??
    (async (cmd, args) => {
      const res = await execFileAsync(cmd, args, { timeout: 12000 });
      return { stdout: String(res.stdout ?? ""), stderr: String(res.stderr ?? "") };
    });

  const resolved = platform === "win32" ? path.win32.resolve(sdRootDir) : path.posix.resolve(sdRootDir);

  if (platform === "darwin") {
    const m = /^(\/Volumes\/[^/]+)/.exec(resolved);
    if (!m) {
      return {
        attempted: false,
        ejected: false,
        message: "目标路径不在 /Volumes/ 下（可能为本地测试目录），已跳过系统弹出。",
      };
    }
    const volPath = m[1];
    try {
      await run("diskutil", ["eject", volPath]);
      return {
        attempted: true,
        ejected: true,
        target: volPath,
        message: `已自动安全弹出 SD 卡 (${volPath})，现在可以安全拔卡。`,
      };
    } catch (err) {
      return {
        attempted: true,
        ejected: false,
        target: volPath,
        message: `文件已校验写入完毕，但自动弹出失败 (${err instanceof Error ? err.message : String(err)})，请在 Finder 中手动推出后再拔卡。`,
      };
    }
  }

  if (platform === "win32") {
    const m = /^([A-Za-z]:)/.exec(resolved);
    if (!m || m[1].toUpperCase() === "C:") {
      return {
        attempted: false,
        ejected: false,
        message: "目标路径非可移动驱动器盘符（或为系统盘 C:），已跳过自动弹出。",
      };
    }
    const drive = m[1].toUpperCase();
    const ps = `$d=(New-Object -ComObject Shell.Application).NameSpace(17).ParseName('${drive}\\');if($d){$d.InvokeVerb('Eject')}`;
    try {
      await run("powershell", ["-NoProfile", "-Command", ps]);
      return {
        attempted: true,
        ejected: true,
        target: drive,
        message: `已触发系统安全弹出驱动器 (${drive})，等待指示灯熄灭后即可拔卡。`,
      };
    } catch (err) {
      return {
        attempted: true,
        ejected: false,
        target: drive,
        message: `文件已校验写入完毕，但自动弹出失败 (${err instanceof Error ? err.message : String(err)})，请在文件资源管理器右键手动弹出。`,
      };
    }
  }

  if (
    resolved.startsWith("/media/") ||
    resolved.startsWith("/run/media/") ||
    resolved.startsWith("/mnt/")
  ) {
    try {
      const devOut = await run("findmnt", ["-n", "-o", "SOURCE", resolved]);
      const dev = devOut.stdout.trim();
      if (dev) {
        await run("udisksctl", ["unmount", "-b", dev]);
        return {
          attempted: true,
          ejected: true,
          target: dev,
          message: `已安全卸载 SD 卡 (${dev})，可安全拔卡。`,
        };
      }
    } catch {
      // Fallback below
    }
  }

  return {
    attempted: false,
    ejected: false,
    message: "当前目录非可移动挂载卷，未执行系统弹出（写入已完整校验）。",
  };
}

export async function writeBaseToSdCard(opts: BaseWriteOptions): Promise<DeployResult> {
  const files: DeployedFileAudit[] = [];
  const filename = BUNDLED_BASE_FILES[opts.baseId];
  try {
    await fs.mkdir(opts.sdRootDir, { recursive: true });
    const srcPath = path.join(opts.distDir, filename);
    const binData = await fs.readFile(srcPath);
    const baseAudit = await writeAndVerify(opts.sdRootDir, CAMERA_BASE_FILENAME, binData);
    files.push(baseAudit);

    // Older versions copied the stock base's descriptive package name to the SD root.
    if (baseAudit.readbackOk) {
      await removeLegacyStockBase(opts.sdRootDir);
    }

    const removedAppleDoubleFiles =
      opts.cleanAppleDouble !== false ? await purgeAppleDoubleFiles(opts.sdRootDir) : [];

    const allOk = files.every((f) => f.readbackOk);
    const totalBytesWritten = files.reduce((acc, f) => acc + f.bytes, 0);
    const eject =
      allOk && opts.autoEject !== false
        ? await ejectSdCard(opts.sdRootDir, process.platform, opts.execRunner)
        : {
            attempted: false,
            ejected: false,
            message: "自动弹出已跳过。",
          };

    return {
      ok: allOk,
      sdRootDir: opts.sdRootDir,
      files,
      removedAppleDoubleFiles,
      skippedOptionalModules: [],
      totalBytesWritten,
      cfgValidReadback: true,
      eject,
    };
  } catch (err) {
    return {
      ok: false,
      sdRootDir: opts.sdRootDir,
      files,
      removedAppleDoubleFiles: [],
      skippedOptionalModules: [],
      totalBytesWritten: 0,
      cfgValidReadback: false,
      eject: { attempted: false, ejected: false, message: "写入未完成，已取消弹出。" },
      error: err instanceof Error ? err.message : String(err),
    };
  }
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

    // 2. Optional firmware base binary (Step 1 usually writes base separately)
    if (opts.baseVariant !== "mod_only") {
      const filename = BUNDLED_BASE_FILES[opts.baseVariant];
      const bin = await fs.readFile(path.join(opts.distDir, filename));
      const baseAudit = await writeAndVerify(opts.sdRootDir, CAMERA_BASE_FILENAME, bin);
      files.push(baseAudit);
      if (baseAudit.readbackOk) {
        await removeLegacyStockBase(opts.sdRootDir);
      }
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
    const eject =
      allOk && opts.autoEject !== false
        ? await ejectSdCard(opts.sdRootDir, process.platform, opts.execRunner)
        : {
            attempted: false,
            ejected: false,
            message: "自动弹出已跳过。",
          };

    return {
      ok: allOk,
      sdRootDir: opts.sdRootDir,
      files,
      removedAppleDoubleFiles,
      skippedOptionalModules,
      totalBytesWritten,
      cfgValidReadback,
      eject,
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
      eject: { attempted: false, ejected: false, message: "写入未完成，已取消弹出。" },
      error: err instanceof Error ? err.message : String(err),
    };
  }
}
