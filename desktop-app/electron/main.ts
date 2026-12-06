import { app, BrowserWindow, dialog, ipcMain, nativeTheme } from "electron";
import * as path from "node:path";
import { verifyOfficialV29Firmware } from "../src/core/firmwareVerifier";
import type { SelectionMap } from "../src/core/moduleCatalog";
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

function createWindow(): BrowserWindow {
  const win = new BrowserWindow({
    width: 1360,
    height: 880,
    minWidth: 1120,
    minHeight: 740,
    titleBarStyle: process.platform === "darwin" ? "hiddenInset" : "default",
    backgroundColor: nativeTheme.shouldUseDarkColors ? "#090C12" : "#F5F7FA",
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

  ipcMain.handle("s5:set-theme", (_ev, mode: "system" | "dark" | "light") => {
    nativeTheme.themeSource = mode;
    return nativeTheme.shouldUseDarkColors;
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
