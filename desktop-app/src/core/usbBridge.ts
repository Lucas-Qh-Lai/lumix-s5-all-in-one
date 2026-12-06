export interface UsbIdentifyResult {
  readonly connected: boolean;
  readonly mode: "mock" | "live";
  readonly model: string;
  readonly layout: string;
  readonly fwVersionHex: string;
  readonly bypassFlag: number;
  readonly verSkipFlag?: number;
  readonly menuBtnState?: number;
  readonly anchorsOk?: boolean;
  readonly safeFingerprint0xD021: boolean;
  readonly blockingGates?: string[];
  readonly safetyGates?: string[];
  readonly winusbStatus: "ready" | "needs_zadig" | "macos_native";
  readonly log: string[];
  readonly error?: string;
}

export interface BypassApplyResult {
  readonly ok: boolean;
  readonly mode: "mock" | "live";
  readonly ramVersionAfterHex: string;
  readonly bypassFlagAfter: number;
  readonly verSkipAfter?: number;
  readonly menuBtnStateAfter?: number;
  readonly disconnectedCleanly: boolean;
  readonly log: string[];
  readonly error?: string;
}

export interface CameraUsbBridge {
  identify(): Promise<UsbIdentifyResult>;
  applyBypassAndDisconnect(): Promise<BypassApplyResult>;
}

/** Strict explicit demo/test-only mock (never wired as default hardware transport). */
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
      verSkipFlag: this.bypassApplied ? 1 : 0,
      menuBtnState: this.bypassApplied ? 4 : 2,
      anchorsOk: true,
      safeFingerprint0xD021: true,
      blockingGates: this.bypassApplied ? [] : ["USB/服务模式更新拦截标志 (0x88AA0DE4=1)"],
      safetyGates: [],
      winusbStatus: process.platform === "win32" ? "ready" : "macos_native",
      log: [
        "[MOCK 演示模式] 未连接真实 USB 硬件，仅演示协议输出",
        "[0x38] Area 0x20/0x3F80..0x3F8F -> Model=DC-S5 (MC801), layout=V2.9",
        "[0x9B] Anchor=OK, RAM VER=0x0290, BYPASS=0, VER_SKIP=0, MENU=2",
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
      verSkipAfter: 1,
      menuBtnStateAfter: 4,
      disconnectedCleanly: true,
      log: [
        "[MOCK 演示模式] 已模拟完整 USB 绕过流程（非真实硬件）",
        "[WRITE16] 0x863B0000 / 0x863B0002 / 0x863181E2 / 0x863181E4 <= 0x0200",
        "[WRITE16] 0x8631801A (ECDSA绕过) <= 1, 0x8631801C (版本门控绕过) <= 1",
        "[UNLOCK] 已清除 5 项 USB/服务模式阻断门 & 解锁菜单按钮 (0x88A749BE=4, 0x866924F4=0x2104)",
        "[NEXT] 切勿开关机！保持开机拔掉 USB 线 → 设置 → 版本显示 → 固件更新",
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
        "Windows: 首次连接 04DA:2370 时，请用 Zadig（Options → List All Devices → LUMIX / 04DA:2370 → Replace Driver 为 WinUSB）。",
    };
  }
  return {
    requiresZadig: false,
    driverReadyHint:
      "macOS / Linux: 无需 Zadig 驱动；LumiDeck 内置 WebUSB 直连协议，若系统弹出 USB 访问授权请点击允许。",
  };
}
