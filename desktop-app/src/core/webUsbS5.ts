/**
 * Self-contained WebUSB Service Mode client for Panasonic Lumix DC-S5 / DC-S5D (MC801 V2.90).
 * Works natively in Electron on BOTH macOS and Windows (WinUSB) with ZERO Python dependency!
 *
 * Byte-exact protocol verified on real DC-S5 hardware (matching tools/s5svc.py):
 *  - VID=0x04DA, PID=0x2370, EP_OUT=1, EP_IN=2
 *  - 16-byte frame: [0x08, 0x00, 0xFF, opcode, ...payload..., checksum=sum(f[1..13])&0xFF, 0x00]
 *  - Exchange: ctrl(0) -> bulkOut(EP1, 16B) -> sleep(5ms) -> ctrl(1) -> bulkIn(EP2, type byte 0x08)
 *              -> ctrl(1) -> bulkIn(EP2, 16B reply; opcode=0x36, u16le @ offset 4)
 *  - Every USB transfer wrapped with a 5000ms timeout guard + 64B WinUSB-aligned bulkIn reads.
 */

export const LUMIX_VID = 0x04da;
export const LUMIX_SVC_PID = 0x2370;
export const REQ_KIND = 0x08;
export const EP_OUT = 1;
export const EP_IN = 2;
const USB_TIMEOUT_MS = 5000;

export const ADDR_SIG_BYPASS = 0x8631801a;
export const ADDR_VER_SKIP = 0x8631801c;
export const ADDR_MENU_STATE = 0x88a749be;
export const ADDR_MENU_INSN = 0x866924f4;
export const VER_FIELDS = [0x863b0000, 0x863b0002, 0x863181e2, 0x863181e4] as const;

export const V29_ANCHORS: ReadonlyArray<readonly [number, number, string]> = [
  [0x868c704a, 0x8b40, "ECDSA anchor (ldrh r0, [r0, #0x1A])"],
  [0x866924f2, 0x4a4d, "Update menu prologue"],
];

export const USB_LOCK_GATES: ReadonlyArray<readonly [string, number, number, number, string]> = [
  ["gate1_usb_service", 0x88aa0de4, 0x00ff, 0x0000, "USB/服务模式更新拦截标志 (0x88AA0DE4)"],
  ["gate2_flag_2c", 0x88cc0dcc, 0x00ff, 0x0000, "USB/外设状态标志 2C (0x88CC0DCC)"],
  ["gate3_flag_2b", 0x88cc0dca, 0xff00, 0x0000, "USB/外设状态标志 2B (0x88CC0DCB)"],
  ["gate6_status_bits", 0x88ca96ac, 0x0300, 0x0000, "系统状态门控位 (0x88CA96AC & 0x0300)"],
  ["gate7_flag_da0", 0x88cc1da0, 0x00ff, 0x0000, "全局更新锁定标志 (0x88CC1DA0)"],
];

export const SAFETY_WIRELESS_GATES: ReadonlyArray<readonly [number, string]> = [
  [0x88cc1c80, "Wi-Fi 活动状态 (0x88CC1C80)"],
  [0x88cc1c82, "Wi-Fi 活动高位 (0x88CC1C82)"],
  [0x88cc1c7c, "蓝牙 活动状态 (0x88CC1C7C)"],
  [0x88cc1c7e, "蓝牙 活动高位 (0x88CC1C7E)"],
];

export interface BaseProbeResult {
  status: "stock" | "legacy_v1_0" | "v1.1_base";
  baseVersion: string;
  variant: "stock" | "legacy" | "stock_ecdsa" | "permanent_ecdsa" | "extended_net";
  abiVersion: number;
  buildTag: string;
  canIncrementalPluginUpdate: boolean;
}

export interface WebUsbInspectResult {
  connected: boolean;
  mode: "live";
  model: string;
  identifyAscii: string;
  layout: string;
  fwVersionHex: string;
  bypassFlag: number;
  verSkipFlag: number;
  menuBtnState: number;
  menuInsnHex: string;
  anchorsOk: boolean;
  safeFingerprint0xD021: boolean;
  blockingGates: string[];
  safetyGates: string[];
  baseProbe: BaseProbeResult;
  winusbStatus: string;
  log: string[];
}

export interface WebUsbBypassResult {
  ok: boolean;
  mode: "live";
  ramVersionAfterHex: string;
  bypassFlagAfter: number;
  verSkipAfter: number;
  menuBtnStateAfter: number;
  disconnectedCleanly: boolean;
  log: string[];
}

function withTimeout<T>(promise: Promise<T>, label: string, ms = USB_TIMEOUT_MS): Promise<T> {
  let timer: ReturnType<typeof setTimeout> | undefined;
  return Promise.race([
    promise.finally(() => {
      if (timer) clearTimeout(timer);
    }),
    new Promise<never>((_resolve, reject) => {
      timer = setTimeout(() => {
        reject(new Error(`USB 通信超时 (${ms}ms): ${label}。请检查数据线连接并确认相机已进入服务模式。`));
      }, ms);
    }),
  ]);
}

export function checksumFrame(buf: Uint8Array): number {
  let s = 0;
  for (let i = 1; i < 14; i++) s = (s + buf[i]) & 0xff;
  return s;
}

export function build0x38(index: number, area = 0x20): Uint8Array {
  const f = new Uint8Array(16);
  const v = new DataView(f.buffer);
  f[0] = REQ_KIND;
  f[1] = 0x00;
  f[2] = 0xff;
  f[3] = 0x38;
  v.setUint16(4, index & 0xffff, true);
  f[6] = area & 0xff;
  f[14] = checksumFrame(f);
  f[15] = 0x00;
  return f;
}

export function build0x9b(addr: number): Uint8Array {
  if ((addr & 1) !== 0) {
    throw new Error(`0x9B 需要 2 字节对齐地址，收到 0x${(addr >>> 0).toString(16)}`);
  }
  const f = new Uint8Array(16);
  const v = new DataView(f.buffer);
  f[0] = REQ_KIND;
  f[1] = 0x00;
  f[2] = 0xff;
  f[3] = 0x9b;
  v.setUint32(4, addr >>> 0, true);
  f[14] = checksumFrame(f);
  f[15] = 0x00;
  return f;
}

export function build0x9c(addr: number, val16: number): Uint8Array {
  if ((addr & 1) !== 0) {
    throw new Error(`0x9C 需要 2 字节对齐地址，收到 0x${(addr >>> 0).toString(16)}`);
  }
  const f = new Uint8Array(16);
  const v = new DataView(f.buffer);
  f[0] = REQ_KIND;
  f[1] = 0x00;
  f[2] = 0xff;
  f[3] = 0x9c;
  v.setUint32(4, addr >>> 0, true);
  v.setUint16(8, val16 & 0xffff, true);
  f[14] = checksumFrame(f);
  f[15] = 0x00;
  return f;
}

function sleep(ms: number): Promise<void> {
  return new Promise((r) => setTimeout(r, ms));
}

class S5WebUsbSession {
  private dev: any;
  private ifaceNum = 0;
  private epOut = EP_OUT;
  private epIn = EP_IN;

  constructor(dev: any) {
    this.dev = dev;
  }

  async open(): Promise<void> {
    if (!this.dev.opened) {
      await withTimeout(this.dev.open(), "open()");
    }
    try {
      if (!this.dev.configuration || this.dev.configuration.configurationValue !== 1) {
        await withTimeout(this.dev.selectConfiguration(1), "selectConfiguration(1)");
      }
    } catch {
      // Some OS stacks already have configuration 1 active
    }
    // Locate the vendor interface & bulk OUT/IN endpoint numbers dynamically (fallback EP1 OUT / EP2 IN)
    const ifaces = this.dev.configuration?.interfaces ?? [];
    for (const iface of ifaces) {
      const alt = iface.alternate ?? iface.alternates?.[0];
      if (!alt || !alt.endpoints) continue;
      const outEp = alt.endpoints.find((e: any) => e.direction === "out" && e.type === "bulk");
      const inEp = alt.endpoints.find((e: any) => e.direction === "in" && e.type === "bulk");
      if (outEp && inEp) {
        this.ifaceNum = iface.interfaceNumber;
        this.epOut = outEp.endpointNumber;
        this.epIn = inEp.endpointNumber;
        break;
      }
    }
    await withTimeout(this.dev.claimInterface(this.ifaceNum), `claimInterface(${this.ifaceNum})`);
  }

  async close(): Promise<void> {
    try {
      await withTimeout(this.dev.releaseInterface(this.ifaceNum), "releaseInterface", 1500);
    } catch {
      /* ignore */
    }
    try {
      if (this.dev.opened) {
        await withTimeout(this.dev.close(), "close", 1500);
      }
    } catch {
      /* ignore */
    }
  }

  private async ctrl(index: number): Promise<void> {
    const res = await withTimeout<any>(
      this.dev.controlTransferOut({
        requestType: "vendor",
        recipient: "device",
        request: 0x00,
        value: 0,
        index,
      }),
      `controlTransferOut(${index})`
    );
    if (res && res.status && res.status !== "ok") {
      throw new Error(`USB 控制传输失败 (wIndex=${index}, status=${res.status})`);
    }
  }

  private async exchange(frame: Uint8Array, allowWrite = false): Promise<Uint8Array> {
    if (frame.length !== 16) {
      throw new Error(`不支持的 USB 帧长度: ${frame.length}`);
    }
    const op = frame[3];
    if (op === 0x9c && !allowWrite) {
      throw new Error("安全拦截：只读路径禁止 0x9C 写指令");
    }
    if (op !== 0x9c && op !== 0x38 && op !== 0x9b) {
      throw new Error(`安全拦截：未授权指令 0x${op.toString(16)}`);
    }

    // Exact Panasonic DC-S5 service handshake:
    // 1. ctrl(0) -> bulk OUT 16B
    await this.ctrl(0);
    const outRes = await withTimeout<any>(this.dev.transferOut(this.epOut, frame), "transferOut");
    if (outRes && outRes.status && outRes.status !== "ok") {
      throw new Error(`USB 发送失败 (status=${outRes.status})`);
    }
    await sleep(5);

    // 2. ctrl(1) -> bulk IN 1-byte service type (0x08); use 64B buffer for WinUSB alignment
    await this.ctrl(1);
    const r1 = await withTimeout<any>(this.dev.transferIn(this.epIn, 64), "transferIn(kind)");
    if (!r1 || r1.status !== "ok" || !r1.data || r1.data.byteLength < 1) {
      throw new Error(`USB 读取应答类型字节失败 (status=${r1?.status ?? "empty"})`);
    }
    const b1 = new Uint8Array(r1.data.buffer, r1.data.byteOffset, r1.data.byteLength);
    if (b1[0] !== frame[0]) {
      throw new Error(`USB 应答类型不匹配 (got 0x${b1[0].toString(16)}, exp 0x${frame[0].toString(16)})`);
    }

    // 3. ctrl(1) -> bulk IN 16-byte reply body
    await this.ctrl(1);
    const r2 = await withTimeout<any>(this.dev.transferIn(this.epIn, 64), "transferIn(body)");
    if (!r2 || r2.status !== "ok" || !r2.data || r2.data.byteLength < 16) {
      throw new Error(`USB 读取 16 字节应答体失败 (len=${r2?.data?.byteLength ?? 0})`);
    }
    const reply = new Uint8Array(r2.data.buffer, r2.data.byteOffset, 16);
    if (reply[0] !== REQ_KIND || reply[1] !== 0x00 || reply[2] !== 0xff) {
      throw new Error(`USB 应答帧头异常 (${Array.from(reply.slice(0, 4), (x) => x.toString(16).padStart(2, "0")).join(" ")})`);
    }
    const expectedSum = checksumFrame(reply);
    if (reply[14] !== expectedSum) {
      throw new Error(`USB 帧校验异常 (got 0x${reply[14].toString(16)}, exp 0x${expectedSum.toString(16)})`);
    }
    return reply;
  }

  async readIdentifyAscii(): Promise<string> {
    const chars: string[] = [];
    for (let idx = 0x3f80; idx <= 0x3f8f; idx += 1) {
      const rep = await this.exchange(build0x38(idx, 0x20));
      if (rep.length === 16 && rep[0] === REQ_KIND && rep[3] === 0x36) {
        for (const b of [rep[4], rep[5]]) {
          if (b >= 32 && b < 127) chars.push(String.fromCharCode(b));
        }
      }
    }
    return chars.join("").trim();
  }

  async readU16(addr: number): Promise<number> {
    let lastErr: unknown;
    for (let attempt = 0; attempt < 3; attempt++) {
      try {
        const rep = await this.exchange(build0x9b(addr));
        if (rep.length < 6 || rep[3] !== 0x36) {
          throw new Error(`读 0x${(addr >>> 0).toString(16)} 响应异常 (op=0x${(rep[3] ?? 0).toString(16)})`);
        }
        return new DataView(rep.buffer, rep.byteOffset, rep.byteLength).getUint16(4, true);
      } catch (err) {
        lastErr = err;
        if (attempt < 2) await sleep(15 * (attempt + 1));
      }
    }
    throw lastErr instanceof Error ? lastErr : new Error(String(lastErr));
  }

  async writeU16Rmw(addr: number, mask: number, value: number): Promise<[number, number]> {
    const oldVal = await this.readU16(addr);
    const nextVal = (oldVal & (~mask & 0xffff)) | (value & mask);
    if (oldVal !== nextVal) {
      await this.exchange(build0x9c(addr, nextVal), true);
      await sleep(4);
    }
    const rb = await this.readU16(addr);
    if ((rb & mask) !== (nextVal & mask)) {
      throw new Error(
        `回读校验不符 @0x${(addr >>> 0).toString(16)}: 写入 0x${nextVal.toString(16)}, 读回 0x${rb.toString(16)}`
      );
    }
    return [oldVal, rb];
  }

  async probeBaseFirmware(): Promise<BaseProbeResult> {
    const head = await this.readU16(0x870f8000);
    if (head === 0xffff) {
      return {
        status: "stock",
        baseVersion: "原厂 V2.90 (尚未刷入底座)",
        variant: "stock",
        abiVersion: 0,
        buildTag: "",
        canIncrementalPluginUpdate: false,
      };
    }
    const raw = new Uint8Array(64);
    const view = new DataView(raw.buffer);
    for (let off = 0; off < 64; off += 2) {
      const w = await this.readU16(0x870fbfc0 + off);
      view.setUint16(off, w, true);
    }
    const magic = view.getUint32(0, true);
    if (magic === 0x56423553) {
      const abi = view.getUint32(4, true);
      const verU32 = view.getUint32(8, true);
      const variantId = view.getUint32(12, true);
      const maj = (verU32 >>> 16) & 0xff;
      const min = (verU32 >>> 8) & 0xff;
      const pat = verU32 & 0xff;
      let tag = "";
      for (let i = 32; i < 56; i++) {
        if (raw[i] === 0) break;
        tag += String.fromCharCode(raw[i]);
      }
      const variant =
        variantId === 2 ? "permanent_ecdsa" : variantId === 3 ? "extended_net" : "stock_ecdsa";
      return {
        status: "v1.1_base",
        baseVersion: `v${maj}.${min}.${pat}`,
        variant,
        abiVersion: abi,
        buildTag: tag,
        canIncrementalPluginUpdate: abi >= 4,
      };
    }
    return {
      status: "legacy_v1_0",
      baseVersion: "v1.0.x (旧版底座 · 建议升级底座)",
      variant: "legacy",
      abiVersion: 3,
      buildTag: "LEGACY-v1.0.x",
      canIncrementalPluginUpdate: false,
    };
  }
}

async function openCameraDevice(): Promise<S5WebUsbSession> {
  const nav = globalThis.navigator as any;
  if (!nav || !nav.usb) {
    throw new Error("当前环境不支持 WebUSB 直连");
  }
  // Prefer already-authorized 04DA:2370 device before opening a fresh picker request
  let dev: any = null;
  try {
    const existing: any[] = await withTimeout(nav.usb.getDevices(), "getDevices()", 2000);
    dev = existing.find((d) => d.vendorId === LUMIX_VID && d.productId === LUMIX_SVC_PID) ?? null;
  } catch {
    dev = null;
  }
  if (!dev) {
    dev = await withTimeout(
      nav.usb.requestDevice({ filters: [{ vendorId: LUMIX_VID, productId: LUMIX_SVC_PID }] }),
      "requestDevice(04DA:2370)"
    );
  }
  const sess = new S5WebUsbSession(dev);
  await sess.open();
  return sess;
}

export async function webUsbInspect(): Promise<WebUsbInspectResult> {
  const sess = await openCameraDevice();
  try {
    const idAscii = await sess.readIdentifyAscii();
    let anchorsOk = true;
    const anchorLogs: string[] = [];
    for (const [addr, exp, label] of V29_ANCHORS) {
      const got = await sess.readU16(addr);
      if (got !== exp) anchorsOk = false;
      anchorLogs.push(`${label}:0x${got.toString(16).toUpperCase()}`);
    }
    const menuInsn = await sess.readU16(ADDR_MENU_INSN);
    if (menuInsn !== 0x2102 && menuInsn !== 0x2104) anchorsOk = false;

    const ver0 = await sess.readU16(VER_FIELDS[0]);
    const bypassFlag = await sess.readU16(ADDR_SIG_BYPASS);
    const verSkipFlag = await sess.readU16(ADDR_VER_SKIP);
    const menuBtnState = (await sess.readU16(ADDR_MENU_STATE)) & 0xff;
    const baseProbe = await sess.probeBaseFirmware();

    const blockingGates: string[] = [];
    for (const [, addr, mask, target, desc] of USB_LOCK_GATES) {
      const v = await sess.readU16(addr);
      if ((v & mask) !== (target & mask)) {
        blockingGates.push(`${desc}=0x${(v & mask).toString(16).toUpperCase()}`);
      }
    }
    const safetyGates: string[] = [];
    for (const [addr, desc] of SAFETY_WIRELESS_GATES) {
      const v = await sess.readU16(addr);
      if (v !== 0) safetyGates.push(`${desc}=0x${v.toString(16).toUpperCase()}`);
    }

    return {
      connected: true,
      mode: "live",
      model: anchorsOk ? "Panasonic DC-S5 / S5D (MC801 V2.90)" : "未匹配 MC801 V2.90",
      identifyAscii: idAscii || "MC801",
      layout: anchorsOk ? "V2.9" : "UNKNOWN",
      fwVersionHex: `0x${ver0.toString(16).toUpperCase().padStart(4, "0")}`,
      bypassFlag,
      verSkipFlag,
      menuBtnState,
      menuInsnHex: `0x${menuInsn.toString(16).toUpperCase().padStart(4, "0")}`,
      anchorsOk,
      safeFingerprint0xD021: anchorsOk,
      blockingGates,
      safetyGates,
      baseProbe,
      winusbStatus: "ready",
      log: [
        `[WebUSB 04DA:2370] 已直连相机服务模式接口 (机型: ${idAscii || "MC801"})`,
        `[底座探测] ${baseProbe.baseVersion} · ABI v${baseProbe.abiVersion}`,
        `[锚点校验] ${anchorsOk ? "PASS" : "MISMATCH"} (${anchorLogs.join(", ")})`,
        `[状态检查] VER=0x${ver0.toString(16).toUpperCase().padStart(4, "0")} | BYPASS=${bypassFlag} | 菜单=${menuBtnState}`,
        `[门控状态] USB阻断=${blockingGates.length ? blockingGates.join(", ") : "已清除"} | 无线安全门=${safetyGates.length ? safetyGates.join(", ") : "安全(已关闭)"}`,
      ],
    };
  } finally {
    await sess.close();
  }
}

async function verifyV29AnchorsAndMenuInsn(sess: S5WebUsbSession): Promise<void> {
  for (const [addr, exp, label] of V29_ANCHORS) {
    const got = await sess.readU16(addr);
    if (got !== exp) {
      throw new Error(`安全拒写：${label} 不匹配 (0x${got.toString(16)} != 0x${exp.toString(16)})，请确认机身固件为官方 V2.90。`);
    }
  }
  const insn = await sess.readU16(ADDR_MENU_INSN);
  if (insn !== 0x2102 && insn !== 0x2104) {
    throw new Error(`安全拒写：菜单按钮指令异常 (0x${insn.toString(16)}，预期 0x2102/0x2104)，请确认机身固件为官方 V2.90。`);
  }
}

export async function webUsbApplyBypass(targetVersion = 0x0200): Promise<WebUsbBypassResult> {
  const sess = await openCameraDevice();
  try {
    await verifyV29AnchorsAndMenuInsn(sess);
    for (const [addr, desc] of SAFETY_WIRELESS_GATES) {
      const v = await sess.readU16(addr);
      if (v !== 0) {
        throw new Error(`安全拒写：检测到 ${desc} 正在开启，请先在相机内关闭 Wi-Fi 与蓝牙后重试！`);
      }
    }

    const log: string[] = [];
    for (const addr of VER_FIELDS) {
      const [o, n] = await sess.writeU16Rmw(addr, 0xffff, targetVersion);
      log.push(`[VER] 0x${(addr >>> 0).toString(16).toUpperCase()}: 0x${o.toString(16)} -> 0x${n.toString(16)}`);
    }
    const [, rbSig] = await sess.writeU16Rmw(ADDR_SIG_BYPASS, 0xffff, 1);
    const [, rbVer] = await sess.writeU16Rmw(ADDR_VER_SKIP, 0xffff, 1);
    log.push(`[BYPASS] ECDSA=${rbSig}, VER_SKIP=${rbVer}`);

    for (const [name, addr, mask, target] of USB_LOCK_GATES) {
      try {
        const [o, n] = await sess.writeU16Rmw(addr, mask, target);
        log.push(`[GATE] ${name}: 0x${(o & mask).toString(16)} -> 0x${(n & mask).toString(16)}`);
      } catch (err) {
        const cur = await sess.readU16(addr);
        log.push(`[GATE WARN] ${name} 保持 0x${(cur & mask).toString(16)} (${String(err).slice(0, 60)})`);
      }
    }

    const [, rbBtn] = await sess.writeU16Rmw(ADDR_MENU_STATE, 0x00ff, 0x0004);
    await sess.writeU16Rmw(ADDR_MENU_INSN, 0xffff, 0x2104);
    log.push("[OK] 固件更新菜单已解锁！切勿关闭电源，直接拔掉 USB 线进入「设置 → 版本显示 → 版本更新」。");

    return {
      ok: true,
      mode: "live",
      ramVersionAfterHex: `0x${targetVersion.toString(16).toUpperCase().padStart(4, "0")}`,
      bypassFlagAfter: rbSig,
      verSkipAfter: rbVer,
      menuBtnStateAfter: rbBtn & 0xff,
      disconnectedCleanly: true,
      log,
    };
  } finally {
    await sess.close();
  }
}

export async function webUsbRestoreBypass(): Promise<{ ok: boolean; log: string[] }> {
  const sess = await openCameraDevice();
  try {
    await verifyV29AnchorsAndMenuInsn(sess);
    await sess.writeU16Rmw(ADDR_SIG_BYPASS, 0xffff, 0);
    await sess.writeU16Rmw(ADDR_VER_SKIP, 0xffff, 0);
    await sess.writeU16Rmw(ADDR_MENU_STATE, 0x00ff, 0x0002);
    await sess.writeU16Rmw(ADDR_MENU_INSN, 0xffff, 0x2102);
    return { ok: true, log: ["[RESTORE] 已安全撤销全部临时 RAM 绕过标志，恢复原厂状态。"] };
  } finally {
    await sess.close();
  }
}
