export interface UsbIdentifyResult {
  readonly connected: boolean;
  readonly mode: "mock" | "live";
  readonly model: string;
  readonly layout: string;
  readonly fwVersionHex: string;
  readonly bypassFlag: number;
  readonly safeFingerprint0xD021: boolean;
  readonly winusbStatus: "ready" | "needs_zadig" | "macos_native";
  readonly log: string[];
}

export interface BypassApplyResult {
  readonly ok: boolean;
  readonly mode: "mock" | "live";
  readonly ramVersionAfterHex: string;
  readonly bypassFlagAfter: number;
  readonly disconnectedCleanly: boolean;
  readonly log: string[];
}

export interface CameraUsbBridge {
  identify(): Promise<UsbIdentifyResult>;
  applyBypassAndDisconnect(): Promise<BypassApplyResult>;
}

export class MockCameraBridge implements CameraUsbBridge {
  private bypassApplied = false;

  async identify(): Promise<UsbIdentifyResult> {
    return {
      connected: true,
      mode: "mock",
      model: "Panasonic DC-S5 (MC801)",
      layout: "V2.9",
      fwVersionHex: this.bypassApplied ? "0x0200" : "0x0290",
      bypassFlag: this.bypassApplied ? 1 : 0,
      safeFingerprint0xD021: true,
      winusbStatus: process.platform === "win32" ? "ready" : "macos_native",
      log: [
        "[USB 04DA:2370] Mock Service Interface attached (read-only identify)",
        "[0x38] Area 0x20/0x3F80..0x3F8F -> Model=DC-S5 (MC801), layout=V2.9",
        "[0x9B] Fingerprint check 0xD021 OK, RAM VER=0x0290, BYPASS=0",
      ],
    };
  }

  async applyBypassAndDisconnect(): Promise<BypassApplyResult> {
    this.bypassApplied = true;
    return {
      ok: true,
      mode: "mock",
      ramVersionAfterHex: "0x0200",
      bypassFlagAfter: 1,
      disconnectedCleanly: true,
      log: [
        "[WRITE16] 0x863B0000 / 0x863B0002 / 0x863181E2 / 0x863181E4 <= 0x0200",
        "[WRITE16] 0x8631801A (bypass) <= 1",
        "[USB] Cleanly closed WinUSB service handle (camera stays powered ON!)",
        "[NEXT] Unplug USB cable WITHOUT rebooting -> Enter Menu -> Firmware Update",
      ],
    };
  }
}

export function getPlatformUsbGuidance(platform = process.platform): {
  driverReadyHint: string;
  requiresZadig: boolean;
} {
  if (platform === "win32") {
    return {
      requiresZadig: true,
      driverReadyHint:
        "Windows: Bind WinUSB exclusively to USB ID 04DA:2370 via Zadig before connecting.",
    };
  }
  return {
    requiresZadig: false,
    driverReadyHint:
      "macOS / Linux: No Zadig driver needed; grant USB permission if prompted and run bypass before unplugging.",
  };
}
