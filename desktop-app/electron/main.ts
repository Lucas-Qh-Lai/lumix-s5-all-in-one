import { app, BrowserWindow, dialog, ipcMain, Menu, nativeTheme, shell } from "electron";
import path from "node:path";
import { existsSync, promises as fs } from "node:fs";
import { execFile } from "node:child_process";
import { promisify } from "node:util";
import { verifyOfficialV29Firmware } from "../src/core/firmwareVerifier.js";
import {
  deployToSdCard,
  DeployRequest,
  ejectSdCard,
  listBundledBases,
  probeSdCardState,
  readConfigFromSd,
} from "../src/core/sdDeployer.js";
import { prepareChannel4RescueSd } from "../src/core/rescueKit.js";
import { checkLatestRelease } from "../src/core/releaseChecker.js";
import {
  CcDiskCfgV6,
  decodeCcDiskCfgV6,
  encodeCcDiskCfgV6,
  parseProfileJson,
  serializeProfileJson,
} from "../src/core/ccConfigV5.js";
import { APP_VERSION } from "../src/core/constants.js";
import { inspectCubeFiles } from "../src/core/cubeValidator.js";
import { buildFilmRecipe, parseFilmRecipeJson, serializeFilmRecipeJson } from "../src/core/filmRecipe.js";

const execFileAsync = promisify(execFile);

app.setName("LumiPrism");

let mainWindow: BrowserWindow | null = null;
let currentThemePref: "system" | "dark" | "light" = "system";
/** Security allowlist: ONLY .cube paths explicitly picked by the user via s5:pick-files may be read by IPC! */
const authorizedCubePaths = new Set<string>();

async function readAuthorizedCubeText(filePath: unknown): Promise<{ ok: boolean; text?: string; bytes?: number; error?: string }> {
  if (typeof filePath !== "string" || !filePath.trim()) {
    return { ok: false, error: "无效的文件路径" };
  }
  const resolved = path.resolve(filePath);
  if (!authorizedCubePaths.has(resolved) || !resolved.toLowerCase().endsWith(".cube")) {
    return { ok: false, error: "拒绝读取未授权文件（请通过「选择 .cube 文件」重新选取）" };
  }
  let fh;
  try {
    fh = await fs.open(resolved, "r");
    const st = await fh.stat();
    if (!st.isFile()) return { ok: false, error: "目标不是普通文件" };
    if (st.size > 12 * 1024 * 1024) return { ok: false, error: "文件超过 12 MB 上限" };
    const text = await fh.readFile({ encoding: "utf8" });
    return { ok: true, text, bytes: st.size };
  } catch (err) {
    return { ok: false, error: err instanceof Error ? err.message : String(err) };
  } finally {
    await fh?.close();
  }
}

function getDistDir(): string {
  if (app.isPackaged) {
    return path.join(process.resourcesPath, "dist");
  }
  const parentDist = path.resolve(__dirname, "..", "..", "..", "dist");
  if (existsSync(path.join(parentDist, "S5_MOD.BIN")) || existsSync(path.join(parentDist, "SHA256SUMS.txt"))) {
    return parentDist;
  }
  const localDist = path.resolve(__dirname, "..", "..", "resources", "dist");
  return existsSync(localDist) ? localDist : parentDist;
}

function getS5SvcPath(): string {
  if (app.isPackaged) {
    return path.join(process.resourcesPath, "tools", "s5svc.py");
  }
  const parentScript = path.resolve(__dirname, "..", "..", "..", "tools", "s5svc.py");
  if (existsSync(parentScript)) return parentScript;
  const localScript = path.resolve(__dirname, "..", "..", "resources", "tools", "s5svc.py");
  return existsSync(localScript) ? localScript : parentScript;
}

function getWindowIconPath(): string {
  const base = app.isPackaged ? path.join(process.resourcesPath, "..") : path.resolve(__dirname, "..", "..");
  return path.join(base, "build", process.platform === "win32" ? "icon.ico" : "icon.png");
}

function isEffectiveDark(): boolean {
  if (currentThemePref === "dark") return true;
  if (currentThemePref === "light") return false;
  return nativeTheme.shouldUseDarkColors;
}

function applyTitleBarTheme(): void {
  if (!mainWindow || process.platform === "darwin") return;
  const dark = isEffectiveDark();
  mainWindow.setTitleBarOverlay({
    color: dark ? "#0a0c12" : "#f3f5f8",
    symbolColor: dark ? "#e5e9f2" : "#141824",
    height: 38,
  });
}

/** Detect real Python executable while strictly rejecting Windows Store Microsoft\WindowsApps stubs. */
async function findRealPython(): Promise<{ exe: string; prefix: string[] } | null> {
  const candidates: Array<{ exe: string; prefix: string[] }> =
    process.platform === "win32"
      ? [
          { exe: "py", prefix: ["-3"] },
          { exe: "python", prefix: [] },
          { exe: "python3", prefix: [] },
        ]
      : [
          { exe: path.resolve(__dirname, "..", "..", "..", ".venv", "bin", "python"), prefix: [] },
          { exe: "python3", prefix: [] },
          { exe: "python", prefix: [] },
        ];

  for (const c of candidates) {
    try {
      const { stdout } = await execFileAsync(
        c.exe,
        [...c.prefix, "-c", "import sys; print(sys.executable)"],
        { timeout: 4000, windowsHide: true }
      );
      const exePath = stdout.trim();
      if (!exePath) continue;
      if (process.platform === "win32" && exePath.toLowerCase().includes("windowsapps")) {
        continue; // Skip fake Microsoft Store python alias!
      }
      return c;
    } catch {
      continue;
    }
  }
  return null;
}

async function runPythonS5Svc(args: string[]): Promise<any> {
  const py = await findRealPython();
  if (!py) {
    return {
      ok: false,
      connected: false,
      mode: "live",
      error: "本机未安装 Python，请优先使用内置 WebUSB 直连（无需 Python）。Windows 用户如未识别，请按页面指引使用 Zadig 绑定 WinUSB 驱动。",
      log: ["[INFO] 未检测到本机 Python 运行时，跳过 Python 备选通道。"],
    };
  }
  const script = getS5SvcPath();
  const env = {
    ...process.env,
    PYTHONUTF8: "1",
    PYTHONIOENCODING: "utf-8",
  };
  try {
    const { stdout } = await execFileAsync(py.exe, [...py.prefix, script, ...args], {
      timeout: 20000,
      windowsHide: true,
      env,
    });
    const lastLine = stdout
      .trim()
      .split(/\r?\n/)
      .reverse()
      .find((l) => l.trim().startsWith("{"));
    if (lastLine) return JSON.parse(lastLine);
    return { ok: false, connected: false, error: stdout.trim() || "空返回", log: [stdout.trim()] };
  } catch (err: any) {
    const out = String(err?.stdout || "");
    const lastLine = out
      .trim()
      .split(/\r?\n/)
      .reverse()
      .find((l) => l.trim().startsWith("{"));
    if (lastLine) {
      try {
        return JSON.parse(lastLine);
      } catch {
        /* fall through */
      }
    }
    return {
      ok: false,
      connected: false,
      error: String(err?.stderr || err?.message || err).trim(),
      log: [`[PY FALLBACK ERROR] ${String(err?.message || err)}`],
    };
  }
}

/** Real-time Windows PnP driver diagnostic for Panasonic DC-S5 Service Mode (VID_04DA&PID_2370). */
async function probeWindowsDriverStatus(): Promise<{
  platform: string;
  status: "macos_native" | "winusb_ready" | "needs_zadig" | "not_connected" | "unknown";
  driverService: string;
  detailZh: string;
  detailEn: string;
}> {
  if (process.platform !== "win32") {
    return {
      platform: process.platform,
      status: "macos_native",
      driverService: "IOUSBHost",
      detailZh: "macOS 免驱原生支持 WebUSB，直接进入相机 USB 服务模式即可连接。",
      detailEn: "macOS supports WebUSB natively without extra drivers.",
    };
  }
  const psExe = path.join(
    process.env.SystemRoot || "C:\\Windows",
    "System32",
    "WindowsPowerShell",
    "v1.0",
    "powershell.exe"
  );
  const cmd = `
$ErrorActionPreference='SilentlyContinue'
$devs = Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -match 'VID_04DA&PID_2370' }
if (-not $devs) { Write-Output 'NONE'; exit 0 }
$d = $devs | Select-Object -First 1
$svc = (Get-PnpDeviceProperty -InstanceId $d.InstanceId -KeyName 'DEVPKEY_Device_Service').Data
Write-Output ('FOUND:' + ($svc -as [string]) + ':' + $d.Status)
`;
  try {
    const { stdout } = await execFileAsync(
      psExe,
      ["-NoProfile", "-NonInteractive", "-WindowStyle", "Hidden", "-Command", cmd],
      { timeout: 6000, windowsHide: true }
    );
    const line = stdout.trim();
    if (line === "NONE" || !line) {
      return {
        platform: "win32",
        status: "not_connected",
        driverService: "",
        detailZh: "未检测到处于 USB 服务模式的 DC-S5 (04DA:2370)。请确认已插好数据线并按组合键进入服务模式。",
        detailEn: "DC-S5 Service Mode (04DA:2370) not detected. Connect USB cable and enter Service Mode.",
      };
    }
    const parts = line.split(":");
    const svc = (parts[1] || "").trim();
    if (svc.toLowerCase() === "winusb") {
      return {
        platform: "win32",
        status: "winusb_ready",
        driverService: svc,
        detailZh: "WinUSB 驱动已正确就绪！直接点击下方按钮即可零依赖直连相机。",
        detailEn: "WinUSB driver is ready! You can connect directly with zero dependencies.",
      };
    }
    return {
      platform: "win32",
      status: "needs_zadig",
      driverService: svc || "Unknown",
      detailZh: `已检测到相机，但当前驱动为 "${svc || "默认驱动"}" 而非 WinUSB。请打开 Zadig 将 LUMIX (04DA:2370) 替换为 WinUSB 后立即重连。`,
      detailEn: `Camera detected with driver "${svc || "default"}". Use Zadig to bind WinUSB to 04DA:2370.`,
    };
  } catch {
    return {
      platform: "win32",
      status: "unknown",
      driverService: "",
      detailZh: "无法自动读取 Windows 驱动列表，请直接尝试连接或用 Zadig 确认 04DA:2370 为 WinUSB。",
      detailEn: "Could not query Windows PnP drivers automatically. Try connecting or verify WinUSB via Zadig.",
    };
  }
}

function createWindow(): void {
  const isMac = process.platform === "darwin";

  mainWindow = new BrowserWindow({
    width: 1200,
    height: 820,
    minWidth: 1000,
    minHeight: 700,
    title: "LumiPrism 光棱 v1.2.0",
    icon: getWindowIconPath(),
    backgroundColor: isEffectiveDark() ? "#0a0c12" : "#f3f5f8",
    titleBarStyle: isMac ? "hiddenInset" : "hidden",
    ...(!isMac
      ? {
          titleBarOverlay: {
            color: isEffectiveDark() ? "#0a0c12" : "#f3f5f8",
            symbolColor: isEffectiveDark() ? "#e5e9f2" : "#141824",
            height: 38,
          },
        }
      : {}),
    webPreferences: {
      preload: path.join(__dirname, "preload.js"),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: false,
    },
  });

  // Strict WebUSB permission scoping: ONLY Panasonic 04DA:2370
  mainWindow.webContents.session.setPermissionCheckHandler((_wc, permission) => permission === "usb");
  mainWindow.webContents.session.setDevicePermissionHandler(
    (details) => details.deviceType === "usb" && details.device?.vendorId === 0x04da && details.device?.productId === 0x2370
  );
  mainWindow.webContents.session.on("select-usb-device", (event, details, callback) => {
    event.preventDefault();
    const match = details.deviceList.find((d) => d.vendorId === 0x04da && d.productId === 0x2370);
    callback(match ? match.deviceId : "");
  });

  if (process.env.VITE_DEV_SERVER_URL) {
    mainWindow.loadURL(process.env.VITE_DEV_SERVER_URL);
  } else {
    mainWindow.loadFile(path.join(__dirname, "..", "..", "dist", "index.html"));
  }

  mainWindow.on("closed", () => {
    mainWindow = null;
  });
}

function setupAppMenu(): void {
  if (process.platform !== "darwin") return;
  app.setAboutPanelOptions({
    applicationName: "LumiPrism",
    applicationVersion: APP_VERSION,
    copyright: "Copyright © 2026 Lucas-Qh-Lai · MIT License",
  });
  const template: Electron.MenuItemConstructorOptions[] = [
    {
      label: "LumiPrism",
      submenu: [
        { role: "about", label: "About LumiPrism" },
        { type: "separator" },
        { role: "services" },
        { type: "separator" },
        { role: "hide", label: "Hide LumiPrism" },
        { role: "hideOthers" },
        { role: "unhide" },
        { type: "separator" },
        { role: "quit", label: "Quit LumiPrism" },
      ],
    },
    { role: "editMenu" },
    { role: "viewMenu" },
    { role: "windowMenu" },
  ];
  Menu.setApplicationMenu(Menu.buildFromTemplate(template));
}

async function listBundledAssets(): Promise<{
  afDir: string;
  modsDir: string;
  afModels: Array<{ filename: string; fullPath: string; bytes: number }>;
  s5p3Mods: Array<{ filename: string; fullPath: string; bytes: number }>;
}> {
  const distDir = getDistDir();
  const afDir = path.join(distDir, "S5_AF");
  const modsDir = path.join(distDir, "MODS");
  const scan = async (dir: string, extRe: RegExp) => {
    const out: Array<{ filename: string; fullPath: string; bytes: number }> = [];
    try {
      const ents = await fs.readdir(dir, { withFileTypes: true });
      for (const ent of ents) {
        if (!ent.isFile() || ent.name.startsWith("._") || !extRe.test(ent.name)) continue;
        const fullPath = path.join(dir, ent.name);
        const st = await fs.stat(fullPath).catch(() => null);
        if (st && st.isFile()) out.push({ filename: ent.name, fullPath, bytes: st.size });
      }
      out.sort((a, b) => a.filename.localeCompare(b.filename));
    } catch {
      /* directory absent */
    }
    return out;
  };
  const [afModels, s5p3Mods] = await Promise.all([scan(afDir, /\.bin$/i), scan(modsDir, /\.s5p$/i)]);
  return { afDir, modsDir, afModels, s5p3Mods };
}

app.whenReady().then(() => {
  setupAppMenu();
  createWindow();

  nativeTheme.on("updated", () => {
    applyTitleBarTheme();
    mainWindow?.webContents.send("s5:native-theme-updated", nativeTheme.shouldUseDarkColors ? "dark" : "light");
  });

  ipcMain.handle("s5:platform-info", () => ({
    platform: process.platform,
    arch: process.arch,
    appVersion: APP_VERSION,
    effectiveTheme: isEffectiveDark() ? "dark" : "light",
  }));

  ipcMain.handle("s5:set-theme", (_ev, pref: "system" | "dark" | "light") => {
    currentThemePref = pref;
    nativeTheme.themeSource = pref;
    applyTitleBarTheme();
    return { ok: true, effectiveTheme: isEffectiveDark() ? "dark" : "light" };
  });

  ipcMain.handle("s5:win-driver-status", () => probeWindowsDriverStatus());
  ipcMain.handle("s5:list-bundled-bases", () => listBundledBases(getDistDir()));
  ipcMain.handle("s5:list-bundled-assets", () => listBundledAssets());

  ipcMain.handle("s5:pick-dir", async (_ev, title: string) => {
    const res = await dialog.showOpenDialog(mainWindow!, { title, properties: ["openDirectory"] });
    return res.canceled ? null : res.filePaths[0];
  });

  ipcMain.handle(
    "s5:pick-files",
    async (_ev, opts: { title: string; extensions: string[]; multi?: boolean; defaultFolder?: "af" | "mods" | "dist" }) => {
      let defaultPath: string | undefined;
      if (opts.defaultFolder === "af") {
        const p = path.join(getDistDir(), "S5_AF");
        if (existsSync(p)) defaultPath = p;
      } else if (opts.defaultFolder === "mods") {
        const p = path.join(getDistDir(), "MODS");
        if (existsSync(p)) defaultPath = p;
      } else if (opts.defaultFolder === "dist") {
        const p = getDistDir();
        if (existsSync(p)) defaultPath = p;
      }
      const res = await dialog.showOpenDialog(mainWindow!, {
        title: opts.title,
        defaultPath,
        filters: [{ name: "Supported Files", extensions: opts.extensions }],
        properties: opts.multi ? ["openFile", "multiSelections"] : ["openFile"],
      });
    if (res.canceled) return [];
    for (const fp of res.filePaths) {
      if (fp.toLowerCase().endsWith(".cube")) {
        authorizedCubePaths.add(path.resolve(fp));
      }
    }
    return res.filePaths;
  });

  ipcMain.handle("s5:verify-v29", (_ev, filePath: string) => verifyOfficialV29Firmware(filePath));
  ipcMain.handle("s5:inspect-cubes", (_ev, filePaths: string[]) => inspectCubeFiles(Array.isArray(filePaths) ? filePaths : []));
  ipcMain.handle("s5:read-text-file", (_ev, filePath: string) => readAuthorizedCubeText(filePath));
  ipcMain.handle(
    "s5:export-recipe",
    async (
      _ev,
      payload: {
        cfg: CcDiskCfgV6;
        name: string;
        author?: string;
        notes?: string;
        cubePath?: string;
        embeddedCube?: { originalFilename: string; content: string };
      }
    ) => {
      const safeName = (payload.name || "my_film_recipe").replace(/[^A-Za-z0-9_\u4e00-\u9fff-]+/g, "_");
      const res = await dialog.showSaveDialog(mainWindow!, {
        title: "导出直出胶片配方包 (.lumirecipe.json)",
        defaultPath: `${safeName}.lumirecipe.json`,
        filters: [{ name: "LumiPrism Film Recipe (*.json)", extensions: ["json"] }],
      });
      if (res.canceled || !res.filePath) return { ok: false, canceled: true };
      try {
        let cubeBlock = payload.embeddedCube;
        if (!cubeBlock && payload.cubePath) {
          const rd = await readAuthorizedCubeText(payload.cubePath);
          if (!rd.ok || !rd.text) {
            return { ok: false, error: rd.error || "无法读取所选 .cube 文件" };
          }
          cubeBlock = {
            originalFilename: path.basename(payload.cubePath),
            content: rd.text,
          };
        }
        const recipe = buildFilmRecipe(payload.cfg, { name: payload.name, author: payload.author, notes: payload.notes }, cubeBlock);
        await fs.writeFile(res.filePath, serializeFilmRecipeJson(recipe), "utf8");
        return { ok: true, filePath: res.filePath, recipe };
      } catch (err) {
        return { ok: false, error: err instanceof Error ? err.message : String(err) };
      }
    }
  );
  ipcMain.handle("s5:import-recipe", async () => {
    const res = await dialog.showOpenDialog(mainWindow!, {
      title: "导入直出胶片配方包 (.lumirecipe.json)",
      filters: [{ name: "LumiPrism Film Recipe", extensions: ["json"] }],
      properties: ["openFile"],
    });
    if (res.canceled || !res.filePaths[0]) return { ok: false, canceled: true };
    const fp = res.filePaths[0];
    let fh;
    try {
      fh = await fs.open(fp, "r");
      const st = await fh.stat();
      if (!st.isFile()) return { ok: false, error: "所选路径不是普通文件" };
      if (st.size > 16 * 1024 * 1024) return { ok: false, error: "配方文件超过 16 MB 上限" };
      const text = await fh.readFile({ encoding: "utf8" });
      const recipe = parseFilmRecipeJson(text);
      return { ok: true, filePath: fp, recipe };
    } catch (err) {
      return { ok: false, error: err instanceof Error ? err.message : String(err) };
    } finally {
      await fh?.close();
    }
  });
  ipcMain.handle("s5:probe-sd", (_ev, sdRoot: string) => probeSdCardState(sdRoot));
  ipcMain.handle("s5:read-sd-cfg", (_ev, sdRoot: string) => readConfigFromSd(sdRoot));

  ipcMain.handle("s5:export-cfg", async (_ev, cfg: CcDiskCfgV6, format: "json" | "cfg") => {
    const defaultName = format === "cfg" ? "S5_CC.CFG" : "lumiprism_v1.2.0_profile.json";
    const res = await dialog.showSaveDialog(mainWindow!, {
      title: format === "cfg" ? "导出相机二进制配置文件 (S5_CC.CFG)" : "导出 LumiPrism 配置文件 (.json)",
      defaultPath: defaultName,
      filters:
        format === "cfg"
          ? [{ name: "S5 Binary Config", extensions: ["CFG", "cfg"] }]
          : [{ name: "LumiPrism JSON Profile", extensions: ["json"] }],
    });
    if (res.canceled || !res.filePath) return { ok: false, canceled: true };
    try {
      if (format === "cfg") {
        await fs.writeFile(res.filePath, encodeCcDiskCfgV6(cfg));
      } else {
        await fs.writeFile(res.filePath, serializeProfileJson(cfg, APP_VERSION), "utf8");
      }
      return { ok: true, filePath: res.filePath };
    } catch (err) {
      return { ok: false, error: err instanceof Error ? err.message : String(err) };
    }
  });

  ipcMain.handle("s5:import-cfg", async () => {
    const res = await dialog.showOpenDialog(mainWindow!, {
      title: "导入配置文件 (.json 或相机 S5_CC.CFG)",
      filters: [{ name: "Config Files", extensions: ["json", "CFG", "cfg"] }],
      properties: ["openFile"],
    });
    if (res.canceled || !res.filePaths[0]) return { ok: false, canceled: true };
    const fp = res.filePaths[0];
    try {
      if (fp.toLowerCase().endsWith(".json")) {
        const text = await fs.readFile(fp, "utf8");
        return { ok: true, filePath: fp, cfg: parseProfileJson(text) };
      }
      const raw = await fs.readFile(fp);
      const cfg = decodeCcDiskCfgV6(new Uint8Array(raw.buffer, raw.byteOffset, raw.byteLength));
      return { ok: true, filePath: fp, cfg };
    } catch (err) {
      return { ok: false, error: err instanceof Error ? err.message : String(err) };
    }
  });

  ipcMain.handle("s5:deploy-sd", (_ev, req: Omit<DeployRequest, "distDir">) =>
    deployToSdCard({ ...req, distDir: getDistDir() })
  );

  ipcMain.handle("s5:eject-sd", (_ev, sdRoot: string) => ejectSdCard(sdRoot));

  ipcMain.handle("s5:make-rescue-sd", (_ev, officialV29Path: string, sdRoot: string) =>
    prepareChannel4RescueSd(officialV29Path, sdRoot, true)
  );

  ipcMain.handle("s5:usb-inspect", () => runPythonS5Svc(["identify-json"]));
  ipcMain.handle("s5:usb-bypass", (_ev, targetVer?: number) =>
    runPythonS5Svc(["bypass-json", `0x${(targetVer ?? 0x0200).toString(16)}`])
  );
  ipcMain.handle("s5:usb-restore", () => runPythonS5Svc(["restore-json"]));

  ipcMain.handle("s5:install-linux-udev", async () => {
    if (process.platform !== "linux") {
      return { ok: false, message: "仅支持 Linux 系统。" };
    }
    const rule = 'SUBSYSTEM=="usb", ATTR{idVendor}=="04da", ATTR{idProduct}=="2370", MODE="0666"';
    const cmd = `printf '%s\\n' '${rule}' > /etc/udev/rules.d/99-lumix-s5.rules && udevadm control --reload-rules && udevadm trigger`;
    try {
      await execFileAsync("pkexec", ["sh", "-c", cmd], { timeout: 60000 });
      return { ok: true, message: "已写入 /etc/udev/rules.d/99-lumix-s5.rules 并重载规则。请拔掉并重新插回 USB 线（无需关机）后再点「检测并连接相机」。" };
    } catch (err) {
      const msg = String((err as { stderr?: string; message?: string })?.stderr || err).trim();
      return { ok: false, message: `授权未完成或已取消: ${msg}` };
    }
  });

  ipcMain.handle("s5:check-release", () => checkLatestRelease(APP_VERSION, process.platform, process.arch));

  ipcMain.handle("s5:open-dist-folder", () => shell.openPath(getDistDir()));

  ipcMain.handle("s5:open-external", (_ev, url: string) => {
    const allowed = [
      "https://github.com/",
      "https://av.jpn.support.panasonic.com/",
      "https://zadig.akeo.ie/",
    ];
    if (allowed.some((prefix) => url.startsWith(prefix))) {
      return shell.openExternal(url);
    }
    return Promise.resolve();
  });

  app.on("activate", () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

app.on("window-all-closed", () => {
  if (process.platform !== "darwin") app.quit();
});
