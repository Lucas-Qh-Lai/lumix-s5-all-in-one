import { execFile } from "node:child_process";
import { app, BrowserWindow, dialog, ipcMain, nativeTheme, session, shell } from "electron";
import * as fs from "node:fs";
import * as path from "node:path";
import { promisify } from "node:util";
import { APP_VERSION, PROJECT_REPO_SLUG } from "../src/core/constants";
import { verifyOfficialV29Firmware } from "../src/core/firmwareVerifier";
import type { SelectionMap } from "../src/core/moduleCatalog";
import { checkGithubReleaseUpdate } from "../src/core/releaseChecker";
import { prepareChannel4RescueSd } from "../src/core/rescueKit";
import {
  deployToSdCard,
  ejectSdCard,
  listBundledBases,
  writeBaseToSdCard,
  type BaseFirmwareId,
} from "../src/core/sdDeployer";
import {
  getPlatformUsbGuidance,
  type BypassApplyResult,
  type UsbIdentifyResult,
} from "../src/core/usbBridge";

const execFileAsync = promisify(execFile);

function resolveResourceRoot(): string {
  // Packaged apps look inside resources/; local dev looks at repo root
  if (app.isPackaged) {
    return process.resourcesPath;
  }
  return path.resolve(__dirname, "..", "..", "..");
}

function resolveS5SvcScript(): string {
  return path.join(resolveResourceRoot(), "tools", "s5svc.py");
}

async function runPythonS5Svc(subcmd: "identify-json" | "bypass-json" | "restore-json"): Promise<Record<string, unknown>> {
  const scriptPath = resolveS5SvcScript();
  if (!fs.existsSync(scriptPath)) {
    return {
      ok: false,
      connected: false,
      mode: "live",
      error: `未找到 USB 服务脚本: ${scriptPath}`,
      log: [`[USB ERROR] 缺少 ${scriptPath}`],
    };
  }

  const root = resolveResourceRoot();
  const candidates =
    process.platform === "win32"
      ? ["py", "python", "python3"]
      : [path.join(root, ".venv", "bin", "python"), "python3", "python"];

  let lastSpawnErr = "";
  for (const py of candidates) {
    if (py.includes(path.sep) && !fs.existsSync(py)) {
      continue;
    }
    try {
      const { stdout } = await execFileAsync(py, [scriptPath, subcmd], { timeout: 15000 });
      return JSON.parse(stdout.trim()) as Record<string, unknown>;
    } catch (err: unknown) {
      const e = err as { stdout?: string; stderr?: string; message?: string; code?: string };
      if (e.stdout && e.stdout.trim().startsWith("{")) {
        try {
          return JSON.parse(e.stdout.trim()) as Record<string, unknown>;
        } catch {
          // ignore malformed stdout
        }
      }
      if (e.code === "ENOENT") {
        lastSpawnErr = `未找到 ${py}`;
        continue;
      }
      lastSpawnErr = e.stderr?.trim() || e.message || String(err);
    }
  }

  return {
    ok: false,
    connected: false,
    mode: "live",
    error: lastSpawnErr || "USB 通信失败：请确认相机已进入服务模式或安装 Python/WinUSB。",
    log: [`[USB ERROR] ${lastSpawnErr || "未能连接到 04DA:2370"}`],
  };
}

function getTitleBarOverlayColors(isDark: boolean): { color: string; symbolColor: string } {
  return isDark
    ? { color: "#0B0D12", symbolColor: "#E2E8F0" }
    : { color: "#F5F5F7", symbolColor: "#1D1D1F" };
}

function createWindow(): BrowserWindow {
  const isMac = process.platform === "darwin";
  const isWin = process.platform === "win32";
  const isDark = nativeTheme.shouldUseDarkColors;

  const win = new BrowserWindow({
    width: 1400,
    height: 900,
    minWidth: 1120,
    minHeight: 740,
    title: "LumiDeck · 光匣",
    titleBarStyle: isMac ? "hiddenInset" : isWin ? "hidden" : "default",
    ...(isMac
      ? {
          trafficLightPosition: { x: 16, y: 16 },
          vibrancy: "under-window" as const,
          visualEffectState: "followWindow" as const,
        }
      : {}),
    ...(isWin
      ? {
          titleBarOverlay: {
            ...getTitleBarOverlayColors(isDark),
            height: 38,
          },
        }
      : {}),
    backgroundColor: isDark ? "#0B0D12" : "#F5F5F7",
    webPreferences: {
      preload: path.join(__dirname, "preload.js"),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: false,
    },
  });

  if (process.env.VITE_DEV_SERVER_URL) {
    void win.loadURL(process.env.VITE_DEV_SERVER_URL);
  } else {
    void win.loadFile(path.join(__dirname, "..", "..", "dist", "index.html"));
  }
  return win;
}

app.setName("LumiDeck");
app.setAboutPanelOptions({
  applicationName: "LumiDeck",
  applicationVersion: app.getVersion() || APP_VERSION,
  copyright: "Copyright © 2026 Lucas-Qh-Lai (github.com/Lucas-Qh-Lai) · MIT License",
  credits: "GitHub: https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one",
  website: "https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one",
});

app.whenReady().then(() => {
  // Grant built-in WebUSB permission for Panasonic Lumix 04DA:2370 service interface
  session.defaultSession.setPermissionCheckHandler((_wc, permission) => permission === "usb" || true);
  session.defaultSession.setDevicePermissionHandler((details) => {
    if (details.deviceType === "usb") {
      return details.device?.vendorId === 0x04da;
    }
    return false;
  });
  session.defaultSession.setUSBProtectedClassesHandler(() => []);
  session.defaultSession.on("select-usb-device", (event, details, callback) => {
    event.preventDefault();
    const match = details.deviceList.find(
      (d) => d.vendorId === 0x04da && d.productId === 0x2370,
    );
    callback(match ? match.deviceId : "");
  });

  ipcMain.handle("s5:pick-file", async (_ev, filters?: { name: string; extensions: string[] }[]) => {
    const res = await dialog.showOpenDialog({
      properties: ["openFile"],
      filters: filters ?? [{ name: "Firmware Binary", extensions: ["bin", "upd"] }],
    });
    return res.canceled ? null : res.filePaths[0] ?? null;
  });

  ipcMain.handle("s5:pick-dir", async () => {
    const res = await dialog.showOpenDialog({
      properties: ["openDirectory", "createDirectory"],
    });
    return res.canceled ? null : res.filePaths[0] ?? null;
  });

  ipcMain.handle("s5:verify-v29", async (_ev, filePath: string) => {
    return verifyOfficialV29Firmware(filePath);
  });

  ipcMain.handle("s5:bundled-bases", async () => {
    const distDir = path.join(resolveResourceRoot(), "dist");
    return listBundledBases(distDir);
  });

  ipcMain.handle("s5:usb-guidance", () => {
    return {
      platform: process.platform,
      arch: process.arch,
      ...getPlatformUsbGuidance(),
    };
  });

  ipcMain.handle("s5:usb-identify", async (): Promise<UsbIdentifyResult> => {
    const res = await runPythonS5Svc("identify-json");
    if (res.connected === true) {
      return res as unknown as UsbIdentifyResult;
    }
    return {
      connected: false,
      mode: "live",
      model: "未知 / 未连接",
      layout: "-",
      fwVersionHex: "0x0000",
      bypassFlag: 0,
      safeFingerprint0xD021: false,
      winusbStatus: process.platform === "win32" ? "needs_zadig" : "macos_native",
      error: typeof res.error === "string" ? res.error : "未检测到 04DA:2370 设备",
      log: Array.isArray(res.log) ? (res.log as string[]) : ["[USB] 未检测到 04DA:2370"],
    };
  });

  ipcMain.handle("s5:usb-bypass", async (): Promise<BypassApplyResult> => {
    const res = await runPythonS5Svc("bypass-json");
    if (res.ok === true) {
      return res as unknown as BypassApplyResult;
    }
    return {
      ok: false,
      mode: "live",
      ramVersionAfterHex: "0x0000",
      bypassFlagAfter: 0,
      disconnectedCleanly: false,
      error: typeof res.error === "string" ? res.error : "USB 绕过执行失败",
      log: Array.isArray(res.log) ? (res.log as string[]) : ["[USB ERROR] 绕过失败"],
    };
  });

  ipcMain.handle(
    "s5:write-base-sd",
    async (_ev, args: { sdRootDir: string; baseId: BaseFirmwareId }) => {
      const distDir = path.join(resolveResourceRoot(), "dist");
      return writeBaseToSdCard({
        sdRootDir: args.sdRootDir,
        baseId: args.baseId,
        distDir,
        cleanAppleDouble: true,
        autoEject: true,
      });
    },
  );

  ipcMain.handle(
    "s5:deploy-sd",
    async (
      _ev,
      args: {
        sdRootDir: string;
        selection: SelectionMap;
        baseVariant: "stock_ecdsa" | "permanent_ecdsa" | "mod_only";
      },
    ) => {
      const distDir = path.join(resolveResourceRoot(), "dist");
      return deployToSdCard({
        sdRootDir: args.sdRootDir,
        selection: args.selection,
        baseVariant: args.baseVariant,
        distDir,
        cleanAppleDouble: true,
        autoEject: true,
      });
    },
  );

  ipcMain.handle("s5:eject-sd", async (_ev, sdRootDir: string) => {
    return ejectSdCard(sdRootDir);
  });

  ipcMain.handle(
    "s5:prepare-rescue",
    async (_ev, args: { officialV29Path: string; sdRootDir: string }) => {
      return prepareChannel4RescueSd(args.officialV29Path, args.sdRootDir);
    },
  );

  ipcMain.handle("s5:check-update", async () => {
    const ver = app.getVersion() || APP_VERSION;
    return checkGithubReleaseUpdate(PROJECT_REPO_SLUG, ver, process.platform);
  });

  ipcMain.handle("s5:open-external", async (_ev, url: string) => {
    const allowedPrefixes = [
      "https://av.jpn.support.panasonic.com/",
      "https://github.com/",
      "https://objects.githubusercontent.com/",
      "https://release-assets.githubusercontent.com/",
    ];
    if (typeof url === "string" && allowedPrefixes.some((prefix) => url.startsWith(prefix))) {
      await shell.openExternal(url);
      return true;
    }
    return false;
  });

  ipcMain.handle("s5:set-theme", (_ev, mode: "system" | "dark" | "light") => {
    nativeTheme.themeSource = mode;
    const isDark = nativeTheme.shouldUseDarkColors;
    for (const win of BrowserWindow.getAllWindows()) {
      win.setBackgroundColor(isDark ? "#0B0D12" : "#F5F5F7");
      if (process.platform === "win32" && typeof win.setTitleBarOverlay === "function") {
        win.setTitleBarOverlay(getTitleBarOverlayColors(isDark));
      }
    }
    return isDark;
  });

  createWindow();

  app.on("activate", () => {
    if (BrowserWindow.getAllWindows().length === 0) {
      createWindow();
    }
  });
});

app.on("window-all-closed", () => {
  if (process.platform !== "darwin") {
    app.quit();
  }
});
