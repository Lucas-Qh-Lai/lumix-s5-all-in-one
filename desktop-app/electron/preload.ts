import { contextBridge, ipcRenderer } from "electron";

contextBridge.exposeInMainWorld("s5Desktop", {
  getPlatformInfo: () => ipcRenderer.invoke("s5:platform-info"),
  setTheme: (pref: "system" | "dark" | "light") => ipcRenderer.invoke("s5:set-theme", pref),
  onNativeThemeUpdated: (cb: (theme: "dark" | "light") => void) => {
    const listener = (_ev: any, theme: "dark" | "light") => cb(theme);
    ipcRenderer.on("s5:native-theme-updated", listener);
    return () => ipcRenderer.removeListener("s5:native-theme-updated", listener);
  },
  probeWindowsDriver: () => ipcRenderer.invoke("s5:win-driver-status"),
  listBundledBases: () => ipcRenderer.invoke("s5:list-bundled-bases"),
  listBundledAssets: () => ipcRenderer.invoke("s5:list-bundled-assets"),
  pickDir: (title: string) => ipcRenderer.invoke("s5:pick-dir", title),
  pickFiles: (opts: { title: string; extensions: string[]; multi?: boolean; defaultFolder?: "af" | "mods" | "dist" }) =>
    ipcRenderer.invoke("s5:pick-files", opts),
  verifyOfficialV29: (filePath: string) => ipcRenderer.invoke("s5:verify-v29", filePath),
  inspectCubeFiles: (filePaths: string[]) => ipcRenderer.invoke("s5:inspect-cubes", filePaths),
  readTextFile: (filePath: string) => ipcRenderer.invoke("s5:read-text-file", filePath),
  exportFilmRecipe: (payload: any) => ipcRenderer.invoke("s5:export-recipe", payload),
  importFilmRecipe: () => ipcRenderer.invoke("s5:import-recipe"),
  probeSdCard: (sdRoot: string) => ipcRenderer.invoke("s5:probe-sd", sdRoot),
  readSdConfig: (sdRoot: string) => ipcRenderer.invoke("s5:read-sd-cfg", sdRoot),
  exportConfig: (cfg: any, format: "json" | "cfg") => ipcRenderer.invoke("s5:export-cfg", cfg, format),
  importConfig: () => ipcRenderer.invoke("s5:import-cfg"),
  deployToSd: (req: any) => ipcRenderer.invoke("s5:deploy-sd", req),
  ejectSdCard: (sdRoot: string) => ipcRenderer.invoke("s5:eject-sd", sdRoot),
  makeRescueSd: (v29Path: string, sdRoot: string) => ipcRenderer.invoke("s5:make-rescue-sd", v29Path, sdRoot),
  usbInspectFallback: () => ipcRenderer.invoke("s5:usb-inspect"),
  usbBypassFallback: (targetVer?: number) => ipcRenderer.invoke("s5:usb-bypass", targetVer),
  usbRestoreFallback: () => ipcRenderer.invoke("s5:usb-restore"),
  installLinuxUdev: () => ipcRenderer.invoke("s5:install-linux-udev"),
  checkLatestRelease: () => ipcRenderer.invoke("s5:check-release"),
  openDistFolder: () => ipcRenderer.invoke("s5:open-dist-folder"),
  openExternal: (url: string) => ipcRenderer.invoke("s5:open-external", url),
});
