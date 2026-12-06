import { app, BrowserWindow, dialog, ipcMain, nativeTheme, shell } from "electron";
import * as path from "node:path";
import { APP_VERSION, PROJECT_REPO_SLUG } from "../src/core/constants";
import { verifyOfficialV29Firmware } from "../src/core/firmwareVerifier";
import type { SelectionMap } from "../src/core/moduleCatalog";
import { checkGithubReleaseUpdate } from "../src/core/releaseChecker";
import { prepareChannel4RescueSd } from "../src/core/rescueKit";
import { deployToSdCard } from "../src/core/sdDeployer";
import { getPlatformUsbGuidance, MockCameraBridge } from "../src/core/usbBridge";

const mockUsb = new MockCameraBridge();

function resolveRepoRoot(): string {
  // Packaged apps look inside resources/dist; local dev looks at ../dist
  if (app.isPackaged) {
    return process.resourcesPath;
  }
  return path.resolve(__dirname, "..", "..", "..");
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

  ipcMain.handle("s5:usb-guidance", () => {
    return {
      platform: process.platform,
      arch: process.arch,
      ...getPlatformUsbGuidance(),
    };
  });

  ipcMain.handle("s5:usb-identify", async () => {
    return mockUsb.identify();
  });

  ipcMain.handle("s5:usb-bypass", async () => {
    return mockUsb.applyBypassAndDisconnect();
  });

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
      const distDir = path.join(resolveRepoRoot(), "dist");
      return deployToSdCard({
        sdRootDir: args.sdRootDir,
        selection: args.selection,
        baseVariant: args.baseVariant,
        distDir,
        cleanAppleDouble: true,
      });
    },
  );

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
