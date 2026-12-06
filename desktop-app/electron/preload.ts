import { contextBridge, ipcRenderer } from "electron";
import type { FirmwareVerifyResult } from "../src/core/firmwareVerifier";
import type { SelectionMap } from "../src/core/moduleCatalog";
import type { ReleaseCheckResult } from "../src/core/releaseChecker";
import type { RescueBuildResult } from "../src/core/rescueKit";
import type {
  BaseFirmwareId,
  BundledBaseInfo,
  DeployResult,
  EjectResult,
} from "../src/core/sdDeployer";
import type { BypassApplyResult, UsbIdentifyResult } from "../src/core/usbBridge";

export interface S5DesktopBridge {
  pickFile: (filters?: { name: string; extensions: string[] }[]) => Promise<string | null>;
  pickDir: () => Promise<string | null>;
  verifyOfficialV29: (filePath: string) => Promise<FirmwareVerifyResult>;
  listBundledBases: () => Promise<BundledBaseInfo[]>;
  getUsbGuidance: () => Promise<{
    platform: string;
    arch: string;
    driverReadyHint: string;
    requiresZadig: boolean;
  }>;
  usbIdentify: () => Promise<UsbIdentifyResult>;
  usbApplyBypass: () => Promise<BypassApplyResult>;
  writeBaseSd: (args: { sdRootDir: string; baseId: BaseFirmwareId }) => Promise<DeployResult>;
  deploySd: (args: {
    sdRootDir: string;
    selection: SelectionMap;
    baseVariant: "stock_ecdsa" | "permanent_ecdsa" | "mod_only";
  }) => Promise<DeployResult>;
  ejectSd: (sdRootDir: string) => Promise<EjectResult>;
  prepareRescueSd: (args: {
    officialV29Path: string;
    sdRootDir: string;
  }) => Promise<RescueBuildResult>;
  setNativeTheme: (mode: "system" | "dark" | "light") => Promise<boolean>;
  openExternalUrl: (url: string) => Promise<boolean>;
  checkGithubUpdate: () => Promise<ReleaseCheckResult>;
}

const bridge: S5DesktopBridge = {
  pickFile: (filters) => ipcRenderer.invoke("s5:pick-file", filters),
  pickDir: () => ipcRenderer.invoke("s5:pick-dir"),
  verifyOfficialV29: (filePath) => ipcRenderer.invoke("s5:verify-v29", filePath),
  listBundledBases: () => ipcRenderer.invoke("s5:bundled-bases"),
  getUsbGuidance: () => ipcRenderer.invoke("s5:usb-guidance"),
  usbIdentify: () => ipcRenderer.invoke("s5:usb-identify"),
  usbApplyBypass: () => ipcRenderer.invoke("s5:usb-bypass"),
  writeBaseSd: (args) => ipcRenderer.invoke("s5:write-base-sd", args),
  deploySd: (args) => ipcRenderer.invoke("s5:deploy-sd", args),
  ejectSd: (sdRootDir) => ipcRenderer.invoke("s5:eject-sd", sdRootDir),
  prepareRescueSd: (args) => ipcRenderer.invoke("s5:prepare-rescue", args),
  setNativeTheme: (mode) => ipcRenderer.invoke("s5:set-theme", mode),
  openExternalUrl: (url) => ipcRenderer.invoke("s5:open-external", url),
  checkGithubUpdate: () => ipcRenderer.invoke("s5:check-update"),
};

contextBridge.exposeInMainWorld("s5Desktop", bridge);
