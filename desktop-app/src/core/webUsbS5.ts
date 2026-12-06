function readU16Le(buf: Uint8Array, off: number): number {
  return (buf[off] & 0xff) | ((buf[off + 1] & 0xff) << 8);
}

function writeU16Le(buf: Uint8Array, off: number, val: number): void {
  buf[off] = val & 0xff;
  buf[off + 1] = (val >> 8) & 0xff;
}

export const LUMIX_VID = 0x04da;
export const LUMIX_SVC_PID = 0x2370;

const REQ_KIND = 0x08;
const EP_OUT = 1;
const EP_IN = 2;

export const VER_FIELDS = [0x863b0000, 0x863b0002, 0x863181e2, 0x863181e4] as const;
export const ADDR_SIG_BYPASS = 0x8631801a;
export const ADDR_VER_SKIP = 0x8631801c;
export const ADDR_MENU_STATE = 0x88a749be;
export const ADDR_MENU_INSN = 0x866924f4;

export const V29_ANCHORS: readonly { addr: number; expected: number; desc: string }[] = [
  { addr: 0x868c704a, expected: 0x8b40, desc: "ldrh r0, [r0, #0x1A]" },
  { addr: 0x866924f2, expected: 0x4a4d, desc: "menu update insn prologue" },
];

export const USB_LOCK_GATES: readonly {
  name: string;
  addr: number;
  mask: number;
  target: number;
  desc: string;
}[] = [
  { name: "gate1_usb_service", addr: 0x88aa0de4, mask: 0x00ff, target: 0x0000, desc: "USB/服务模式更新拦截标志 (0x88AA0DE4)" },
  { name: "gate2_flag_2c", addr: 0x88cc0dcc, mask: 0x00ff, target: 0x0000, desc: "USB/外设状态标志 2C (0x88CC0DCC)" },
  { name: "gate3_flag_2b", addr: 0x88cc0dca, mask: 0xff00, target: 0x0000, desc: "USB/外设状态标志 2B (0x88CC0DCB)" },
  { name: "gate6_status_bits", addr: 0x88ca96ac, mask: 0x0300, target: 0x0000, desc: "系统状态门控位 (0x88CA96AC & 0x0300)" },
  { name: "gate7_flag_da0", addr: 0x88cc1da0, mask: 0x00ff, target: 0x0000, desc: "全局更新锁定标志 (0x88CC1DA0)" },
];

export const SAFETY_WIRELESS_GATES: readonly { addr: number; desc: string }[] = [
  { addr: 0x88cc1c80, desc: "Wi-Fi 活动状态 (0x88CC1C80)" },
  { addr: 0x88cc1c82, desc: "Wi-Fi 活动高位 (0x88CC1C82)" },
  { addr: 0x88cc1c7c, desc: "蓝牙 活动状态 (0x88CC1C7C)" },
  { addr: 0x88cc1c7e, desc: "蓝牙 活动高位 (0x88CC1C7E)" },
];

export interface WebUsbTransferResult {
  readonly status: string;
  readonly data?: DataView;
}

export interface WebUsbDeviceLike {
  readonly vendorId: number;
  readonly productId: number;
  readonly opened: boolean;
  open(): Promise<void>;
  close(): Promise<void>;
  selectConfiguration(configurationValue: number): Promise<void>;
  claimInterface(interfaceNumber: number): Promise<void>;
  releaseInterface?(interfaceNumber: number): Promise<void>;
  controlTransferOut(
    setup: {
      requestType: "standard" | "class" | "vendor";
      recipient: "device" | "interface" | "endpoint" | "other";
      request: number;
      value: number;
      index: number;
    },
    data?: BufferSource,
  ): Promise<WebUsbTransferResult>;
  transferOut(endpointNumber: number, data: BufferSource): Promise<WebUsbTransferResult>;
  transferIn(endpointNumber: number, length: number): Promise<WebUsbTransferResult>;
}

export interface WebUsbIdentifyOutput {
  readonly connected: boolean;
  readonly mode: "live";
  readonly model: string;
  readonly layout: string;
  readonly fwVersionHex: string;
  readonly bypassFlag: number;
  readonly verSkipFlag: number;
  readonly menuBtnState: number;
  readonly anchorsOk: boolean;
  readonly safeFingerprint0xD021: boolean;
  readonly blockingGates: string[];
  readonly safetyGates: string[];
  readonly winusbStatus: "ready" | "needs_zadig" | "macos_native";
  readonly log: string[];
}

export interface WebUsbBypassOutput {
  readonly ok: boolean;
  readonly mode: "live";
  readonly ramVersionAfterHex: string;
  readonly bypassFlagAfter: number;
  readonly verSkipAfter: number;
  readonly menuBtnStateAfter: number;
  readonly disconnectedCleanly: boolean;
  readonly log: string[];
  readonly error?: string;
}

export function frameChecksum(frame: Uint8Array): number {
  let s = 0;
  for (let i = 1; i < frame.length - 2; i += 1) {
    s = (s + frame[i]) & 0xff;
  }
  return s;
}

export function build0x38Frame(index: number, area = 0x20): Uint8Array {
  const f = new Uint8Array(16);
  f[0] = REQ_KIND;
  f[1] = 0x00;
  f[2] = 0xff;
  f[3] = 0x38;
  writeU16Le(f, 4, index & 0xffff);
  f[6] = area & 0xff;
  f[14] = frameChecksum(f);
  f[15] = 0;
  return f;
}

export function build0x9bFrame(addr: number): Uint8Array {
  const f = new Uint8Array(16);
  f[0] = REQ_KIND;
  f[1] = 0x00;
  f[2] = 0xff;
  f[3] = 0x9b;
  const view = new DataView(f.buffer);
  view.setUint32(4, addr >>> 0, true);
  f[14] = frameChecksum(f);
  f[15] = 0;
  return f;
}

export function build0x9cFrame(addr: number, value: number): Uint8Array {
  if ((addr & 1) !== 0) {
    throw new Error(`0x9C requires 2-byte aligned address, got 0x${(addr >>> 0).toString(16).toUpperCase()}`);
  }
  const f = new Uint8Array(16);
  f[0] = REQ_KIND;
  f[1] = 0x00;
  f[2] = 0xff;
  f[3] = 0x9c;
  const view = new DataView(f.buffer);
  view.setUint32(4, addr >>> 0, true);
  writeU16Le(f, 8, value & 0xffff);
  f[14] = frameChecksum(f);
  f[15] = 0;
  return f;
}

function sleep(ms: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, ms));
}

export class WebUsbS5Session {
  constructor(
    private readonly dev: WebUsbDeviceLike,
    private readonly settleMs = 5,
  ) {}

  async open(): Promise<void> {
    if (!this.dev.opened) {
      await this.dev.open();
    }
    try {
      await this.dev.selectConfiguration(1);
    } catch {
      // Some platforms already have configuration 1 active
    }
    await this.dev.claimInterface(0);
  }

  async close(): Promise<void> {
    try {
      if (this.dev.releaseInterface) {
        await this.dev.releaseInterface(0);
      }
    } catch {
      // Ignore interface release errors on disconnect
    }
    try {
      if (this.dev.opened) {
        await this.dev.close();
      }
    } catch {
      // Ignore close errors
    }
  }

  private async ctrl(index: number): Promise<void> {
    await this.dev.controlTransferOut({
      requestType: "vendor",
      recipient: "device",
      request: 0x00,
      value: 0,
      index,
    });
  }

  async exchange(frame: Uint8Array, allowWrite = false): Promise<Uint8Array> {
    if (frame.length !== 16) {
      throw new Error(`Unsupported WebUSB frame length: ${frame.length}`);
    }
    const op = frame[3];
    if (op === 0x9c && !allowWrite) {
      throw new Error("REFUSED: 0x9C write blocked on read-only path");
    }
    if (op !== 0x9c && op !== 0x38 && op !== 0x9b) {
      throw new Error(`REFUSED: opcode 0x${op.toString(16)} not allow-listed`);
    }
    await this.ctrl(0);
    await this.dev.transferOut(EP_OUT, frame as unknown as BufferSource);
    if (this.settleMs > 0) {
      await sleep(this.settleMs);
    }
    await this.ctrl(1);
    const kindRes = await this.dev.transferIn(EP_IN, 1);
    const kindBytes = kindRes.data ? new Uint8Array(kindRes.data.buffer, kindRes.data.byteOffset, kindRes.data.byteLength) : new Uint8Array();
    if (kindBytes.length !== 1 || kindBytes[0] !== frame[0]) {
      throw new Error(`Invalid USB service type byte: ${kindBytes[0] ?? "empty"}`);
    }
    await this.ctrl(1);
    const res = await this.dev.transferIn(EP_IN, 16);
    if (!res.data) {
      throw new Error("Empty bulk IN reply from 04DA:2370");
    }
    return new Uint8Array(res.data.buffer, res.data.byteOffset, res.data.byteLength);
  }

  async readU16(addr: number): Promise<number> {
    if ((addr & 1) !== 0) {
      throw new Error(`readU16 requires 2-byte aligned address: 0x${(addr >>> 0).toString(16)}`);
    }
    const reply = await this.exchange(build0x9bFrame(addr));
    if (reply.length < 6 || reply[3] !== 0x36) {
      throw new Error(`readU16 failed @ 0x${(addr >>> 0).toString(16).toUpperCase()}`);
    }
    return readU16Le(reply, 4);
  }

  async writeU16Rmw(
    addr: number,
    mask: number,
    targetBits: number,
  ): Promise<{ oldVal: number; newVal: number }> {
    const oldVal = await this.readU16(addr);
    const nextVal = (oldVal & (~mask & 0xffff)) | (targetBits & mask);
    if (oldVal !== nextVal) {
      await this.exchange(build0x9cFrame(addr, nextVal), true);
    }
    const rb = await this.readU16(addr);
    if ((rb & mask) !== (targetBits & mask)) {
      throw new Error(
        `Readback mismatch @ 0x${(addr >>> 0).toString(16).toUpperCase()}: got 0x${rb.toString(16)}`,
      );
    }
    return { oldVal, newVal: rb };
  }

  async readIdentifyAscii(): Promise<string> {
    const chars: string[] = [];
    for (let idx = 0x3f80; idx <= 0x3f8f; idx += 1) {
      const rep = await this.exchange(build0x38Frame(idx, 0x20));
      if (rep.length === 16 && rep[0] === 0x08 && rep[3] === 0x36 && rep[14] === frameChecksum(rep)) {
        for (const b of [rep[4], rep[5]]) {
          chars.push(b >= 32 && b < 127 ? String.fromCharCode(b) : ".");
        }
      }
    }
    return chars.join("");
  }

  async inspect(): Promise<WebUsbIdentifyOutput> {
    const idAscii = await this.readIdentifyAscii();
    let anchorsOk = true;
    const anchorSummary: string[] = [];
    for (const a of V29_ANCHORS) {
      const got = await this.readU16(a.addr);
      if (got !== a.expected) anchorsOk = false;
      anchorSummary.push(`0x${a.addr.toString(16).toUpperCase()}=0x${got.toString(16).toUpperCase()}`);
    }
    const menuInsn = await this.readU16(ADDR_MENU_INSN);
    if (menuInsn !== 0x2102 && menuInsn !== 0x2104) anchorsOk = false;

    const ver0 = await this.readU16(VER_FIELDS[0]);
    const bypassFlag = await this.readU16(ADDR_SIG_BYPASS);
    const verSkipFlag = await this.readU16(ADDR_VER_SKIP);
    const menuBtnState = (await this.readU16(ADDR_MENU_STATE)) & 0xff;

    const blockingGates: string[] = [];
    for (const g of USB_LOCK_GATES) {
      const val = await this.readU16(g.addr);
      if ((val & g.mask) !== (g.target & g.mask)) {
        blockingGates.push(`${g.desc}=0x${(val & g.mask).toString(16).toUpperCase()}`);
      }
    }
    const safetyGates: string[] = [];
    for (const sg of SAFETY_WIRELESS_GATES) {
      const val = await this.readU16(sg.addr);
      if (val !== 0) {
        safetyGates.push(`${sg.desc}=0x${val.toString(16).toUpperCase()}`);
      }
    }

    const platformWin = typeof navigator !== "undefined" && /Win/i.test(navigator.userAgent);
    return {
      connected: true,
      mode: "live",
      model: "Panasonic DC-S5 (MC801)",
      layout: "V2.9",
      fwVersionHex: `0x${ver0.toString(16).toUpperCase().padStart(4, "0")}`,
      bypassFlag,
      verSkipFlag,
      menuBtnState,
      anchorsOk,
      safeFingerprint0xD021: anchorsOk,
      blockingGates,
      safetyGates,
      winusbStatus: platformWin ? "ready" : "macos_native",
      log: [
        `[WebUSB 04DA:2370] 已直连相机服务模式接口 (机型: ${idAscii || "MC801"})`,
        `[0x9B] RAM VER=0x${ver0.toString(16).toUpperCase().padStart(4, "0")}, BYPASS=${bypassFlag}, VER_SKIP=${verSkipFlag}, 菜单按钮=${menuBtnState}`,
        `[ANCHOR] ${anchorsOk ? "OK" : "MISMATCH"} (${anchorSummary.join(", ")})`,
        `[GATES] USB阻断=${blockingGates.length ? blockingGates.join(", ") : "已全部清除"} | 无线安全门=${safetyGates.length ? safetyGates.join(", ") : "安全(已关闭)"}`,
      ],
    };
  }

  async applyBypass(targetVersion = 0x0200): Promise<WebUsbBypassOutput> {
    const st = await this.inspect();
    if (!st.anchorsOk) {
      throw new Error("安全拒写：固件版本锚点不匹配，仅支持初代松下 DC-S5 (MC801 V2.90)！");
    }
    if (st.safetyGates.length > 0) {
      throw new Error(`安全拒写：检测到无线功能未关闭 (${st.safetyGates.join(", ")})，请先在机身关闭 Wi-Fi 与蓝牙！`);
    }

    const logs = [...st.log];
    for (const addr of VER_FIELDS) {
      const { oldVal, newVal } = await this.writeU16Rmw(addr, 0xffff, targetVersion);
      logs.push(
        `[WRITE16] 0x${addr.toString(16).toUpperCase()}: 0x${oldVal.toString(16).toUpperCase().padStart(4, "0")} -> 0x${newVal.toString(16).toUpperCase().padStart(4, "0")}`,
      );
    }

    const sig = await this.writeU16Rmw(ADDR_SIG_BYPASS, 0xffff, 1);
    const ver = await this.writeU16Rmw(ADDR_VER_SKIP, 0xffff, 1);
    logs.push(`[WRITE16] ECDSA绕过(0x8631801A)=${sig.newVal}, 版本门控绕过(0x8631801C)=${ver.newVal}`);

    for (const g of USB_LOCK_GATES) {
      await this.writeU16Rmw(g.addr, g.mask, g.target);
    }
    logs.push("[UNLOCK] 已清除全部 5 项 USB/服务模式菜单阻断标志");

    const btn = await this.writeU16Rmw(ADDR_MENU_STATE, 0x00ff, 0x0004);
    await this.writeU16Rmw(ADDR_MENU_INSN, 0xffff, 0x2104);
    logs.push(`[MENU] 已解锁更新按钮 (0x88A749BE=${btn.newVal & 0xff}, 0x866924F4=0x2104)`);
    logs.push("[NEXT] 切勿开关机！直接拔掉 USB 线 → 进相机菜单「设置 → 版本显示 → 固件更新」");

    return {
      ok: true,
      mode: "live",
      ramVersionAfterHex: `0x${targetVersion.toString(16).toUpperCase().padStart(4, "0")}`,
      bypassFlagAfter: sig.newVal,
      verSkipAfter: ver.newVal,
      menuBtnStateAfter: btn.newVal & 0xff,
      disconnectedCleanly: true,
      log: logs,
    };
  }
}
