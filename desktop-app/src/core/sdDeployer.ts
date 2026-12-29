import { promises as fs } from "node:fs";
import path from "node:path";
import crypto from "node:crypto";
import { execFile } from "node:child_process";
import { promisify } from "node:util";
import { CcDiskCfgV6, decodeCcDiskCfgV6, encodeCcDiskCfgV6 } from "./ccConfigV5.js";
import { deduplicateSdLutFilename, sanitizeLutSdFilename } from "./cubePreview.js";
import { PLUGIN_FILES } from "./moduleCatalog.js";

const execFileAsync = promisify(execFile);

export type BaseVariantId = "stock_ecdsa" | "permanent_ecdsa";
export type DeployMode = "plugins_only" | "full_with_base";

export interface BundledBaseInfo {
  variant: BaseVariantId;
  filename: string;
  available: boolean;
  bytes: number;
  sha256: string;
}

export interface SdDiagnosticItem {
  level: "ok" | "warn" | "error";
  code: string;
  zh: string;
  en: string;
}

export interface SdProbeResult {
  sdRoot: string;
  isRootDirectory: boolean;
  hasCoreMod: boolean;
  coreAbiVersion: number;
  coreVersionLabel: string;
  installedPlugins: Array<{ filename: string; bytes: number; versionLabel: string; valid: boolean }>;
  hasConfigFile: boolean;
  configVersion: number;
  configValid?: boolean;
  hasLegacyBaseFile: boolean;
  hasRecoveryUpdFile?: boolean;
  lutCount?: number;
  afModelCount?: number;
  s5p3Count?: number;
  appleDoubleCount?: number;
  diagnostics?: SdDiagnosticItem[];
  summaryZh: string;
  summaryEn?: string;
}

export interface DeployRequest {
  sdRoot: string;
  distDir: string;
  deployMode: DeployMode;
  baseVariant: BaseVariantId;
  cfg: CcDiskCfgV6;
  selectedPluginFilenames: string[];
  lutPaths?: string[];
  embeddedCubes?: Array<{ sdFilename: string; originalName?: string; content: string }>;
  menuBgPath?: string;
  soundPaths?: string[];
  afModelPaths?: string[];
  includeBundledAfModels?: boolean;
  s5p3ModPaths?: string[];
  modsListTxtContent?: string;
  preserveExistingConfig?: boolean;
  autoEject?: boolean;
}

export interface DeployResult {
  ok: boolean;
  writtenFiles: Array<{ relPath: string; bytes: number; sha256: string }>;
  removedHiddenCount: number;
  ejected: boolean;
  ejectMessage: string;
  log: string[];
}

export function isLikelySdRoot(dirPath: string): boolean {
  const norm = path.resolve(dirPath);
  // Allow explicit automated test temp directories across all platforms (incl. Windows CI)
  if (norm.includes("lumiprism-test") || norm.includes("lumideck-test")) return true;
  if (process.platform === "win32") {
    if (!/^[A-Za-z]:\\?$/.test(norm)) return false;
    const sysDrive = (process.env.SystemDrive || "C:").slice(0, 2).toUpperCase();
    return norm.slice(0, 2).toUpperCase() !== sysDrive;
  }
  // On macOS /Volumes/<Name>, on Linux /media/<user>/<Name>, /run/media/<user>/<Name>, or /mnt/<Name>
  const parts = norm.split(path.sep).filter(Boolean);
  if (parts[0] === "Volumes" && parts.length === 2) return true;
  if (parts[0] === "mnt" && parts.length === 2) return true;
  if ((parts[0] === "media" || parts[0] === "run") && parts.length <= 4) return true;
  return false;
}

async function sha256FileStream(filePath: string): Promise<{ bytes: number; sha256: string }> {
  const fh = await fs.open(filePath, "r");
  try {
    const hash = crypto.createHash("sha256");
    const chunk = Buffer.allocUnsafe(256 * 1024);
    let total = 0;
    while (true) {
      const { bytesRead } = await fh.read(chunk, 0, chunk.length, null);
      if (bytesRead <= 0) break;
      hash.update(chunk.subarray(0, bytesRead));
      total += bytesRead;
    }
    return { bytes: total, sha256: hash.digest("hex") };
  } finally {
    await fh.close();
  }
}

/** Safely create non-root directories; avoids Windows `EPERM: mkdir 'D:\'` on drive roots! */
export async function ensureDir(dirPath: string): Promise<void> {
  const trimmed = dirPath.trim();
  if (!trimmed || /^[A-Za-z]:[\\/]?$/.test(trimmed)) {
    return;
  }
  const resolved = path.resolve(trimmed);
  const root = path.parse(resolved).root;
  if (resolved === root || /^[A-Za-z]:[\\/]?$/.test(resolved)) {
    return;
  }
  try {
    const st = await fs.stat(resolved);
    if (st.isDirectory()) return;
  } catch {
    /* need mkdir */
  }
  await fs.mkdir(resolved, { recursive: true });
}

/** Write atomically (.tmp -> fsync -> readback SHA-256 -> rename) to prevent truncated SD files. */
async function writeBytesAndVerify(destPath: string, data: Uint8Array): Promise<{ bytes: number; sha256: string }> {
  await ensureDir(path.dirname(destPath));
  const expected = crypto.createHash("sha256").update(data).digest("hex");
  const tmpPath = `${destPath}.lumiprism.tmp`;
  try {
    const fh = await fs.open(tmpPath, "w");
    try {
      await fh.writeFile(data);
      await fh.sync();
    } finally {
      await fh.close();
    }
    const verify = await sha256FileStream(tmpPath);
    if (verify.sha256 !== expected || verify.bytes !== data.byteLength) {
      throw new Error(`写卡回读校验失败: ${path.basename(destPath)}`);
    }
    await fs.rename(tmpPath, destPath);
    return verify;
  } catch (err) {
    await fs.unlink(tmpPath).catch(() => undefined);
    throw err;
  }
}

/** Stream-copy large firmware containers (90MB) atomically via .tmp + fsync + SHA-256 + rename. */
async function copyFileAndVerify(srcPath: string, destPath: string): Promise<{ bytes: number; sha256: string }> {
  await ensureDir(path.dirname(destPath));
  const srcHash = await sha256FileStream(srcPath);
  const tmpPath = `${destPath}.lumiprism.tmp`;
  try {
    const inFh = await fs.open(srcPath, "r");
    try {
      const outFh = await fs.open(tmpPath, "w");
      try {
        const chunk = Buffer.allocUnsafe(512 * 1024);
        while (true) {
          const { bytesRead } = await inFh.read(chunk, 0, chunk.length, null);
          if (bytesRead <= 0) break;
          await outFh.write(chunk, 0, bytesRead);
        }
        await outFh.sync();
      } finally {
        await outFh.close();
      }
    } finally {
      await inFh.close();
    }
    const dstHash = await sha256FileStream(tmpPath);
    if (dstHash.sha256 !== srcHash.sha256 || dstHash.bytes !== srcHash.bytes) {
      throw new Error(`大文件写卡校验失败: ${path.basename(destPath)}`);
    }
    await fs.rename(tmpPath, destPath);
    return dstHash;
  } catch (err) {
    await fs.unlink(tmpPath).catch(() => undefined);
    throw err;
  }
}

/** Clean macOS AppleDouble (._*) ONLY inside managed root & plugin folders — NEVER scans DCIM! */
export async function purgeManagedAppleDoubleFiles(sdRoot: string): Promise<number> {
  const dirsToCheck = [
    sdRoot,
    path.join(sdRoot, "S5_MODS"),
    path.join(sdRoot, "MODS"),
    path.join(sdRoot, "S5_AF"),
    path.join(sdRoot, "LUT"),
    path.join(sdRoot, "SOUNDS"),
  ];
  let removed = 0;
  for (const dir of dirsToCheck) {
    let entries;
    try {
      entries = await fs.readdir(dir, { withFileTypes: true });
    } catch {
      continue;
    }
    for (const ent of entries) {
      if (!ent.isFile()) continue;
      if (ent.name.startsWith("._") || ent.name === ".DS_Store") {
        try {
          await fs.unlink(path.join(dir, ent.name));
          removed++;
        } catch {
          /* Ignore read-only or locked hidden files instead of aborting deploy */
        }
      }
    }
  }
  return removed;
}

/** Fast metadata enumeration (reads SHA256SUMS.txt instead of hashing 180MB on startup). */
export async function listBundledBases(distDir: string): Promise<BundledBaseInfo[]> {
  const sumsMap = new Map<string, string>();
  try {
    const text = await fs.readFile(path.join(distDir, "SHA256SUMS.txt"), "utf8");
    for (const line of text.split(/\r?\n/)) {
      const m = line.trim().match(/^([0-9a-f]{64})\s+(.+)$/i);
      if (m) sumsMap.set(m[2].trim(), m[1].toLowerCase());
    }
  } catch {
    /* optional */
  }
  const defs: Array<{ variant: BaseVariantId; filename: string }> = [
    { variant: "permanent_ecdsa", filename: "S5___V30.bin" },
  ];
  const out: BundledBaseInfo[] = [];
  for (const d of defs) {
    const full = path.join(distDir, d.filename);
    try {
      const st = await fs.stat(full);
      out.push({
        variant: d.variant,
        filename: d.filename,
        available: st.isFile() && st.size > 10_000_000,
        bytes: st.size,
        sha256: sumsMap.get(d.filename) ?? "",
      });
    } catch {
      out.push({ variant: d.variant, filename: d.filename, available: false, bytes: 0, sha256: "" });
    }
  }
  return out;
}

/** Inspect an SD card to detect installed Core ABI, .S5P plugins, and S5_CC.CFG version. */
export async function probeSdCardState(sdRoot: string): Promise<SdProbeResult> {
  const rootOk = isLikelySdRoot(sdRoot);
  let hasCoreMod = false;
  let coreAbiVersion = 0;
  let coreVersionLabel = "未安装";

  try {
    const fh = await fs.open(path.join(sdRoot, "S5_MOD.BIN"), "r");
    try {
      const hdr = Buffer.alloc(32);
      const { bytesRead } = await fh.read(hdr, 0, 32, 0);
      if (bytesRead === 32 && hdr.readUInt32LE(0) === 0x444d3553) {
        hasCoreMod = true;
        coreAbiVersion = hdr.readUInt32LE(4);
        const flags = hdr.readUInt32LE(28);
        const maj = (flags >> 8) & 0xff;
        const min = (flags >> 4) & 0xf;
        const pat = flags & 0xf;
        const verStr = maj > 0 ? `v${maj}.${min}.${pat}` : "v1.1+";
        coreVersionLabel = coreAbiVersion >= 4
          ? `${verStr} / ABI v${coreAbiVersion} (0x${flags.toString(16)})`
          : `v1.0.x (旧版 ABI v${coreAbiVersion})`;
      }
    } finally {
      await fh.close();
    }
  } catch {
    /* absent */
  }

  const installedPlugins: SdProbeResult["installedPlugins"] = [];
  for (const p of PLUGIN_FILES) {
    const full = path.join(sdRoot, "S5_MODS", p.filename);
    try {
      const st = await fs.stat(full);
      const fh = await fs.open(full, "r");
      let versionLabel = "未知";
      let valid = false;
      try {
        const hdr = Buffer.alloc(64);
        const { bytesRead } = await fh.read(hdr, 0, 64, 0);
        if (bytesRead === 64 && hdr.readUInt32LE(0) === 0x31503553) {
          const ver = hdr.readUInt32LE(12);
          versionLabel = `v${(ver >>> 16) & 0xff}.${(ver >>> 8) & 0xff}.${ver & 0xff}`;
          valid = hdr.readUInt32LE(4) === 4;
        }
      } finally {
        await fh.close();
      }
      installedPlugins.push({ filename: p.filename, bytes: st.size, versionLabel, valid });
    } catch {
      /* not installed */
    }
  }

  let hasConfigFile = false;
  let configVersion = 0;
  let configValid = true;
  try {
    const cfgBuf = await fs.readFile(path.join(sdRoot, "S5_CC.CFG"));
    if (cfgBuf.length >= 8 && cfgBuf.readUInt32LE(0) === 0x46433553) {
      hasConfigFile = true;
      configVersion = cfgBuf.readUInt32LE(4);
      try {
        decodeCcDiskCfgV6(new Uint8Array(cfgBuf.buffer, cfgBuf.byteOffset, cfgBuf.byteLength));
      } catch {
        configValid = false;
      }
    } else if (cfgBuf.length > 0) {
      hasConfigFile = true;
      configValid = false;
    }
  } catch {
    /* absent */
  }

  let hasLegacyBaseFile = false;
  try {
    await fs.access(path.join(sdRoot, "S5___V30.bin"));
    hasLegacyBaseFile = true;
  } catch {
    /* none */
  }

  let hasRecoveryUpdFile = false;
  try {
    await fs.access(path.join(sdRoot, "MC801.upd"));
    hasRecoveryUpdFile = true;
  } catch {
    /* none */
  }

  const countMatching = async (dir: string, extRe: RegExp): Promise<number> => {
    try {
      const ents = await fs.readdir(dir, { withFileTypes: true });
      return ents.filter((e) => e.isFile() && !e.name.startsWith("._") && extRe.test(e.name)).length;
    } catch {
      return 0;
    }
  };
  const [lutCount, afModelCount, s5p3Count] = await Promise.all([
    countMatching(path.join(sdRoot, "LUT"), /\.cube$/i),
    countMatching(path.join(sdRoot, "S5_AF"), /\.bin$/i),
    countMatching(path.join(sdRoot, "MODS"), /\.s5p$/i),
  ]);

  let appleDoubleCount = 0;
  for (const d of [sdRoot, path.join(sdRoot, "S5_MODS"), path.join(sdRoot, "MODS"), path.join(sdRoot, "LUT"), path.join(sdRoot, "S5_AF")]) {
    try {
      const ents = await fs.readdir(d, { withFileTypes: true });
      appleDoubleCount += ents.filter((e) => e.isFile() && (e.name.startsWith("._") || e.name === ".DS_Store")).length;
    } catch {
      /* absent */
    }
  }

  const diagnostics: SdDiagnosticItem[] = [];
  if (!rootOk) {
    diagnostics.push({
      level: "error",
      code: "not_sd_root",
      zh: "所选目录不是 SD 卡根目录（请选 /Volumes/<卡名> 或 E:\\ 等顶层目录）",
      en: "Selected folder is not an SD card root (pick /Volumes/<CARD> or E:\\).",
    });
  }
  if (hasCoreMod && coreAbiVersion < 4) {
    diagnostics.push({
      level: "warn",
      code: "legacy_core_abi",
      zh: `检测到旧版核心 (ABI v${coreAbiVersion})，建议执行升级并同步覆盖全部 8 个 .S5P 插件`,
      en: `Legacy Core (ABI v${coreAbiVersion}) detected; upgrade Core & all 8 .S5P plugins together.`,
    });
  }
  const badPlugins = installedPlugins.filter((p) => !p.valid);
  if (badPlugins.length > 0) {
    diagnostics.push({
      level: "error",
      code: "plugin_abi_mismatch",
      zh: `${badPlugins.length} 个插件版本不匹配或损坏 (${badPlugins.map((p) => p.filename).join(", ")})，建议重新覆盖升级`,
      en: `${badPlugins.length} plugin(s) invalid or ABI-mismatched (${badPlugins.map((p) => p.filename).join(", ")}); re-deploy recommended.`,
    });
  } else if (hasCoreMod && installedPlugins.length < 8) {
    diagnostics.push({
      level: "warn",
      code: "plugin_incomplete",
      zh: `当前仅安装 ${installedPlugins.length}/8 个核心插件，缺失模块的功能开关将处于待机状态`,
      en: `Only ${installedPlugins.length}/8 core plugins installed; missing modules stay inactive.`,
    });
  }
  if (hasConfigFile && !configValid) {
    diagnostics.push({
      level: "error",
      code: "cfg_corrupt",
      zh: "S5_CC.CFG 校验和不通过或格式异常，建议在「控制中心同步配置」重新写入",
      en: "S5_CC.CFG checksum or header invalid; re-write config from Control Center tab.",
    });
  }
  if (hasLegacyBaseFile || hasRecoveryUpdFile) {
    const names = [hasLegacyBaseFile ? "S5___V30.bin" : "", hasRecoveryUpdFile ? "MC801.upd" : ""].filter(Boolean).join(" / ");
    diagnostics.push({
      level: "warn",
      code: "stale_update_bin",
      zh: `根目录保留着固件包 ${names}（约 90 MB），若已完成机内刷写可删除以释放空间`,
      en: `Firmware bundle ${names} (~90 MB) is still on SD root; safe to delete after flashing.`,
    });
  }
  if (appleDoubleCount > 0) {
    diagnostics.push({
      level: "warn",
      code: "apple_double_junk",
      zh: `发现 ${appleDoubleCount} 个 macOS 隐藏残留文件 (._* / .DS_Store)，下次写卡将自动清理`,
      en: `Found ${appleDoubleCount} macOS hidden file(s) (._* / .DS_Store); auto-cleaned on next write.`,
    });
  }
  if (diagnostics.length === 0 && hasCoreMod) {
    diagnostics.push({
      level: "ok",
      code: "healthy",
      zh: `SD 卡健康体检通过（核心 + 8 插件完整${lutCount ? ` · ${lutCount} LUT` : ""}${afModelCount ? ` · ${afModelCount} AI 模型` : ""}${s5p3Count ? ` · ${s5p3Count} S5P3` : ""}）`,
      en: `SD card healthy (Core + 8 plugins valid${lutCount ? ` · ${lutCount} LUT` : ""}${afModelCount ? ` · ${afModelCount} AF` : ""}${s5p3Count ? ` · ${s5p3Count} S5P3` : ""})`,
    });
  }

  const summaryZh = hasCoreMod
    ? `检测到核心 ${coreVersionLabel} · 已装 ${installedPlugins.length}/8 个独立插件 · 配置文件 ${hasConfigFile ? (configValid ? `v${configVersion}` : "校验异常") : "无"}`
    : "未检测到 S5_MOD.BIN（全新 SD 卡，请先确认已刷官方 V2.90 避免混刷，再执行完整安装）";
  const summaryEn = hasCoreMod
    ? `Core ${coreVersionLabel} · ${installedPlugins.length}/8 plugins · Config ${hasConfigFile ? (configValid ? `v${configVersion}` : "CORRUPT") : "None"}`
    : "No S5_MOD.BIN detected (fresh SD card — confirm official V2.90 first to avoid cross-flashing)";

  return {
    sdRoot,
    isRootDirectory: rootOk,
    hasCoreMod,
    coreAbiVersion,
    coreVersionLabel,
    installedPlugins,
    hasConfigFile,
    configVersion,
    configValid,
    hasLegacyBaseFile,
    hasRecoveryUpdFile,
    lutCount,
    afModelCount,
    s5p3Count,
    appleDoubleCount,
    diagnostics,
    summaryZh,
    summaryEn,
  };
}

export async function readConfigFromSd(sdRoot: string): Promise<{ ok: boolean; cfg?: CcDiskCfgV6; error?: string }> {
  const cfgPath = path.join(sdRoot, "S5_CC.CFG");
  try {
    const raw = await fs.readFile(cfgPath);
    const cfg = decodeCcDiskCfgV6(new Uint8Array(raw.buffer, raw.byteOffset, raw.byteLength));
    return { ok: true, cfg };
  } catch (err) {
    return { ok: false, error: err instanceof Error ? err.message : String(err) };
  }
}

/**
 * Reliable Cross-Platform Safe Eject:
 * - macOS: `diskutil eject <mountPoint>`
 * - Windows: Win32 FSCTL_LOCK_VOLUME + FSCTL_DISMOUNT_VOLUME + IOCTL_STORAGE_EJECT_MEDIA
 *   via hidden PowerShell P/Invoke + DriveType===2 removable check + post-eject verification!
 *   (Completely replaces broken silent-fail Shell.Application InvokeVerb('Eject')!)
 * - Linux: `sync` + `findmnt` + `udisksctl unmount -b <dev>` (fallback `umount <mountPoint>`)
 */
export async function ejectSdCard(sdRoot: string): Promise<{ ejected: boolean; message: string }> {
  const resolved = path.resolve(sdRoot);

  if (process.platform === "darwin") {
    if (!resolved.startsWith("/Volumes/")) {
      return { ejected: false, message: "当前目录不是 /Volumes 下的移动存储卡，已跳过弹出。" };
    }
    try {
      const { stdout } = await execFileAsync("diskutil", ["eject", resolved], { timeout: 15000 });
      return { ejected: true, message: stdout.trim() || "已安全弹出存储卡。" };
    } catch (err) {
      return { ejected: false, message: `macOS 弹出失败（请关闭占用窗口后手动弹出）: ${String(err)}` };
    }
  }

  if (process.platform === "win32") {
    const match = resolved.match(/^([A-Za-z]):/);
    if (!match) {
      return { ejected: false, message: "无法解析 Windows 盘符，已跳过安全弹出。" };
    }
    const letter = match[1].toUpperCase();
    if (letter === "C") {
      return { ejected: false, message: "拒绝弹出系统盘 C:！" };
    }

    const psScript = `
$ErrorActionPreference = 'Stop'
$drive = '${letter}:'
$vol = Get-CimInstance Win32_LogicalDisk -Filter "DeviceID='$drive'"
if (-not $vol) { Write-Output 'ERR:NOT_FOUND'; exit 2 }
if ($vol.DriveType -ne 2) { Write-Output ('ERR:NOT_REMOVABLE:' + $vol.DriveType); exit 3 }
$code = @"
using System;
using System.Runtime.InteropServices;
public class SafeEject {
  [DllImport("kernel32.dll", SetLastError=true, CharSet=CharSet.Unicode)]
  public static extern IntPtr CreateFile(string name, uint access, uint share, IntPtr sec, uint disp, uint flags, IntPtr tmpl);
  [DllImport("kernel32.dll", SetLastError=true)]
  public static extern bool DeviceIoControl(IntPtr h, uint code, IntPtr inB, uint inS, IntPtr outB, uint outS, out uint ret, IntPtr ov);
  [DllImport("kernel32.dll", SetLastError=true)]
  public static extern bool CloseHandle(IntPtr h);
  public static int Eject(string letter) {
    IntPtr h = CreateFile("\\\\\\\\.\\\\" + letter + ":", 0xC0000000u, 3u, IntPtr.Zero, 3u, 0u, IntPtr.Zero);
    if (h == new IntPtr(-1)) return 10;
    uint ret = 0;
    bool locked = DeviceIoControl(h, 0x00090018u, IntPtr.Zero, 0, IntPtr.Zero, 0, out ret, IntPtr.Zero);
    if (!locked) { CloseHandle(h); return 11; }
    DeviceIoControl(h, 0x00090020u, IntPtr.Zero, 0, IntPtr.Zero, 0, out ret, IntPtr.Zero);
    IntPtr prevent = Marshal.AllocHGlobal(1);
    Marshal.WriteByte(prevent, 0);
    DeviceIoControl(h, 0x002D4804u, prevent, 1, IntPtr.Zero, 0, out ret, IntPtr.Zero);
    Marshal.FreeHGlobal(prevent);
    bool ej = DeviceIoControl(h, 0x002D4808u, IntPtr.Zero, 0, IntPtr.Zero, 0, out ret, IntPtr.Zero);
    CloseHandle(h);
    return ej ? 0 : 12;
  }
}
"@
Add-Type -TypeDefinition $code -Language CSharp
$rc = [SafeEject]::Eject('${letter}')
if ($rc -ne 0) { Write-Output ('ERR:IOCTL_' + $rc); exit 4 }
Start-Sleep -Milliseconds 600
if (Test-Path ($drive + '\\')) { Write-Output 'WARN:STILL_MOUNTED'; exit 5 }
Write-Output 'OK:EJECTED'
`;
    const psExe = path.join(
      process.env.SystemRoot || "C:\\Windows",
      "System32",
      "WindowsPowerShell",
      "v1.0",
      "powershell.exe"
    );
    try {
      const { stdout } = await execFileAsync(
        psExe,
        ["-NoProfile", "-NonInteractive", "-WindowStyle", "Hidden", "-Command", psScript],
        { timeout: 15000, windowsHide: true }
      );
      if (stdout.includes("OK:EJECTED")) {
        return { ejected: true, message: `已通过 Win32 底层锁卷并安全弹出 ${letter}:，现在可以放心拔卡。` };
      }
      return { ejected: false, message: `安全弹出未确认离线 (${stdout.trim()})，请在任务栏手动点击安全删除硬件后再拔卡。` };
    } catch (err: any) {
      const detail = String(err?.stdout || err?.message || err).trim();
      return { ejected: false, message: `Windows 弹出被占用或失败 (${detail})，请先关闭资源管理器窗口后手动安全弹出。` };
    }
  }

  if (process.platform === "linux") {
    const allowedPrefix =
      resolved.startsWith("/media/") ||
      resolved.startsWith("/run/media/") ||
      resolved.startsWith("/mnt/");
    if (!allowedPrefix) {
      return { ejected: false, message: "当前目录不在 /media、/run/media 或 /mnt 挂载路径下，已跳过自动弹出。" };
    }
    try {
      await execFileAsync("sync", [], { timeout: 15000 });
    } catch {
      // Best effort sync before unmount
    }
    let devPath = "";
    try {
      const { stdout } = await execFileAsync("findmnt", ["-n", "-o", "SOURCE", "--target", resolved], { timeout: 5000 });
      devPath = stdout.trim();
    } catch {
      devPath = "";
    }
    if (devPath.startsWith("/dev/")) {
      try {
        const { stdout } = await execFileAsync("udisksctl", ["unmount", "-b", devPath], { timeout: 15000 });
        return { ejected: true, message: stdout.trim() || `已安全卸载 ${devPath}，现在可以拔卡。` };
      } catch {
        // Fallback to umount below
      }
    }
    try {
      await execFileAsync("umount", [resolved], { timeout: 15000 });
      return { ejected: true, message: `已安全卸载 ${resolved}，现在可以拔卡。` };
    } catch (err) {
      const detail = String((err as { stderr?: string; message?: string })?.stderr || err).trim();
      return { ejected: false, message: `Linux 卸载失败（请关闭占用窗口或终端后手动弹出）: ${detail}` };
    }
  }

  return { ejected: false, message: "请在系统文件管理器中手动安全弹出存储卡。" };
}

export async function deployToSdCard(req: DeployRequest): Promise<DeployResult> {
  const log: string[] = [];
  const writtenFiles: DeployResult["writtenFiles"] = [];

  if (!isLikelySdRoot(req.sdRoot)) {
    return {
      ok: false,
      writtenFiles,
      removedHiddenCount: 0,
      ejected: false,
      ejectMessage: "未执行写入",
      log: [`[校验拦截] 所选目录 "${req.sdRoot}" 不是 SD 卡根目录！请直接选择 SD 卡盘符/卷根目录，相机才能识别固件与插件。`],
    };
  }

  try {
    // 1. Write Core S5_MOD.BIN
    const coreSrc = path.join(req.distDir, "S5_MOD.BIN");
    const coreDst = path.join(req.sdRoot, "S5_MOD.BIN");
    const coreRes = await copyFileAndVerify(coreSrc, coreDst);
    writtenFiles.push({ relPath: "S5_MOD.BIN", ...coreRes });
    log.push(`[Core] S5_MOD.BIN (${coreRes.bytes} B) 写入并回读校验通过`);

    // 2. Write selected independent .S5P plugins into S5_MODS/
    const modsDir = path.join(req.sdRoot, "S5_MODS");
    await ensureDir(modsDir);
    for (const fn of req.selectedPluginFilenames) {
      const pSrc = path.join(req.distDir, "S5_MODS", fn);
      const pDst = path.join(modsDir, fn);
      const pRes = await copyFileAndVerify(pSrc, pDst);
      writtenFiles.push({ relPath: `S5_MODS/${fn}`, ...pRes });
      log.push(`[Plugin] S5_MODS/${fn} (${pRes.bytes} B) 校验通过`);
    }

    // 3. Write 128-byte CcDiskCfg v6 (S5_CC.CFG) unless preserving existing card config during upgrade
    const cfgDst = path.join(req.sdRoot, "S5_CC.CFG");
    let skipCfg = false;
    if (req.preserveExistingConfig) {
      try {
        await fs.access(cfgDst);
        skipCfg = true;
      } catch {
        skipCfg = false;
      }
    }
    if (skipCfg) {
      log.push("[Config] 已保留 SD 卡上现有的 S5_CC.CFG 配置，未覆盖您的个人设置。");
    } else {
      const cfgBytes = encodeCcDiskCfgV6(req.cfg);
      const cfgRes = await writeBytesAndVerify(cfgDst, cfgBytes);
      writtenFiles.push({ relPath: "S5_CC.CFG", ...cfgRes });
      log.push(`[Config] S5_CC.CFG v6 (128 B) 落盘校验通过`);
    }

    // 4. Optional full base container (only when user chooses full_with_base!)
    if (req.deployMode === "full_with_base") {
      const baseFile = "S5___V30.bin";
      const baseSrc = path.join(req.distDir, baseFile);
      const baseDst = path.join(req.sdRoot, "S5___V30.bin");
      const baseRes = await copyFileAndVerify(baseSrc, baseDst);
      writtenFiles.push({ relPath: "S5___V30.bin", ...baseRes });
      log.push(`[Base] 已写入 ${baseFile} -> S5___V30.bin (${(baseRes.bytes / 1048576).toFixed(1)} MB) 并流式校验通过`);
    } else {
      log.push("[Mode] 仅增量更新核心与选中插件，未重写固件底座（免重刷机）。");
    }

    // 5. Optional LUTs / Wallpaper / Custom WAV SFX / AI AF Models / Luminol S5P3 MODS
    const lutNotes: Record<string, string> = {};
    const usedLutNamesLower = new Set<string>();
    const hasLutWork = (req.lutPaths && req.lutPaths.length > 0) || (req.embeddedCubes && req.embeddedCubes.length > 0);
    if (hasLutWork) {
      // Preserve existing LUT_NOTES.json entries on incremental deploys!
      try {
        const oldNotesRaw = await fs.readFile(path.join(req.sdRoot, "LUT", "LUT_NOTES.json"), "utf8");
        const oldNotes = JSON.parse(oldNotesRaw);
        if (oldNotes && typeof oldNotes === "object" && !Array.isArray(oldNotes)) {
          for (const [k, v] of Object.entries(oldNotes)) {
            if (typeof k === "string" && typeof v === "string") lutNotes[k] = v;
          }
        }
      } catch {
        /* absent or unreadable */
      }
    }
    if (req.lutPaths && req.lutPaths.length > 0) {
      const lutDir = path.join(req.sdRoot, "LUT");
      await ensureDir(lutDir);
      let renamedCnt = 0;
      for (const lp of req.lutPaths) {
        const san = sanitizeLutSdFilename(lp);
        const finalName = deduplicateSdLutFilename(san.sdFilename, usedLutNamesLower);
        const r = await copyFileAndVerify(lp, path.join(lutDir, finalName));
        writtenFiles.push({ relPath: `LUT/${finalName}`, ...r });
        if (san.renamed || finalName !== san.originalName) {
          lutNotes[finalName] = san.originalName;
          renamedCnt++;
        }
      }
      log.push(
        renamedCnt > 0
          ? `[LUT] 已同步 ${req.lutPaths.length} 个 LUT 至 LUT/（其中 ${renamedCnt} 个中文/重名文件已自动安全映射并合并至 LUT_NOTES.json）`
          : `[LUT] 已同步 ${req.lutPaths.length} 个 LUT 文件至 LUT/`
      );
    }
    if (req.embeddedCubes && req.embeddedCubes.length > 0) {
      const lutDir = path.join(req.sdRoot, "LUT");
      await ensureDir(lutDir);
      for (const ec of req.embeddedCubes) {
        const san = sanitizeLutSdFilename(ec.sdFilename || ec.originalName || "recipe.cube");
        const finalName = deduplicateSdLutFilename(san.sdFilename, usedLutNamesLower);
        const r = await writeBytesAndVerify(path.join(lutDir, finalName), Buffer.from(ec.content, "utf8"));
        writtenFiles.push({ relPath: `LUT/${finalName}`, ...r });
        if (ec.originalName && ec.originalName !== finalName) {
          lutNotes[finalName] = ec.originalName;
        }
      }
      log.push(`[FilmRecipe] 已写入 ${req.embeddedCubes.length} 个配方内嵌 .cube 至 LUT/`);
    }
    if (hasLutWork && Object.keys(lutNotes).length > 0) {
      const notesBytes = Buffer.from(JSON.stringify(lutNotes, null, 2) + "\n", "utf8");
      const r = await writeBytesAndVerify(path.join(req.sdRoot, "LUT", "LUT_NOTES.json"), notesBytes);
      writtenFiles.push({ relPath: "LUT/LUT_NOTES.json", ...r });
    }
    let effectiveAfPaths = req.afModelPaths && req.afModelPaths.length > 0 ? [...req.afModelPaths] : [];
    if (effectiveAfPaths.length === 0 && req.includeBundledAfModels) {
      const bundledAfDir = path.join(req.distDir, "S5_AF");
      try {
        const ents = await fs.readdir(bundledAfDir, { withFileTypes: true });
        effectiveAfPaths = ents
          .filter((e) => e.isFile() && !e.name.startsWith("._") && /\.bin$/i.test(e.name))
          .map((e) => path.join(bundledAfDir, e.name))
          .sort();
      } catch {
        /* bundled S5_AF absent */
      }
    }
    if (effectiveAfPaths.length > 0) {
      const afDir = path.join(req.sdRoot, "S5_AF");
      await ensureDir(afDir);
      for (const mp of effectiveAfPaths) {
        const name = path.basename(mp).toUpperCase();
        const r = await copyFileAndVerify(mp, path.join(afDir, name));
        writtenFiles.push({ relPath: `S5_AF/${name}`, ...r });
      }
      log.push(`[AI AF] 已写入 ${effectiveAfPaths.length} 个模型包至 S5_AF/`);
    }
    if (req.s5p3ModPaths && req.s5p3ModPaths.length > 0) {
      const p3Dir = path.join(req.sdRoot, "MODS");
      await ensureDir(p3Dir);
      const copiedNames: string[] = [];
      for (const mp of req.s5p3ModPaths) {
        const name = path.basename(mp).toUpperCase();
        const r = await copyFileAndVerify(mp, path.join(p3Dir, name));
        writtenFiles.push({ relPath: `MODS/${name}`, ...r });
        copiedNames.push(name);
      }
      log.push(`[S5P3] 已同步 ${req.s5p3ModPaths.length} 个扩展插件至 MODS/`);
      if (req.modsListTxtContent === undefined) {
        const listPath = path.join(p3Dir, "LIST.TXT");
        let existing = "";
        try {
          existing = await fs.readFile(listPath, "ascii");
        } catch {
          existing = "# LumiPrism S5P3 Plugin Load List\n";
        }
        const present = new Set(
          existing
            .split(/\r?\n/)
            .map((l) => l.replace(/^#/, "").trim().toUpperCase())
            .filter(Boolean)
        );
        const toAdd = copiedNames.filter((n) => !present.has(n)).map((n) => `#${n}`);
        if (toAdd.length > 0) {
          const nextTxt = (existing.endsWith("\n") || !existing ? existing : `${existing}\n`) + toAdd.join("\n") + "\n";
          const r = await writeBytesAndVerify(listPath, Buffer.from(nextTxt, "ascii"));
          writtenFiles.push({ relPath: "MODS/LIST.TXT", ...r });
        }
      }
    }
    if (req.modsListTxtContent !== undefined) {
      const listBytes = Buffer.from(req.modsListTxtContent, "ascii");
      const r = await writeBytesAndVerify(path.join(req.sdRoot, "MODS", "LIST.TXT"), listBytes);
      writtenFiles.push({ relPath: "MODS/LIST.TXT", ...r });
      log.push("[S5P3] 已更新 MODS/LIST.TXT（纯 ASCII）");
    }
    if (req.menuBgPath) {
      const r = await copyFileAndVerify(req.menuBgPath, path.join(req.sdRoot, "MENU_BG.BIN"));
      writtenFiles.push({ relPath: "MENU_BG.BIN", ...r });
      log.push("[Wallpaper] 已写入自定义壁纸 MENU_BG.BIN");
    }
    if (req.soundPaths && req.soundPaths.length > 0) {
      const sfxDir = path.join(req.sdRoot, "SOUNDS");
      await ensureDir(sfxDir);
      for (const sp of req.soundPaths) {
        const name = path.basename(sp);
        const r = await copyFileAndVerify(sp, path.join(sfxDir, name));
        writtenFiles.push({ relPath: `SOUNDS/${name}`, ...r });
      }
      log.push(`[SFX] 已写入 ${req.soundPaths.length} 组自定义提示音至 SOUNDS/`);
    }

    const removedHiddenCount = await purgeManagedAppleDoubleFiles(req.sdRoot);
    if (removedHiddenCount > 0) {
      log.push(`[Clean] 已安全清理 ${removedHiddenCount} 个 macOS 隐藏残留文件 (._*)`);
    }

    let ejected = false;
    let ejectMessage = "未启用自动弹出，请在系统安全删除硬件后拔卡。";
    if (req.autoEject) {
      const ej = await ejectSdCard(req.sdRoot);
      ejected = ej.ejected;
      ejectMessage = ej.message;
      log.push(`[Eject] ${ejectMessage}`);
    }

    return { ok: true, writtenFiles, removedHiddenCount, ejected, ejectMessage, log };
  } catch (err) {
    return {
      ok: false,
      writtenFiles,
      removedHiddenCount: 0,
      ejected: false,
      ejectMessage: "写卡出错，已中止弹出。",
      log: [...log, `[ERROR] ${err instanceof Error ? err.message : String(err)}`],
    };
  }
}
