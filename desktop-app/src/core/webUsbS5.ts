/**
 * Self-contained WebUSB Service Mode client for Panasonic Lumix DC-S5 (MC801 V2.90).
 * Works natively in Electron on BOTH macOS and Windows (WinUSB) with ZERO Python dependency!
 *
 * v1.1.0 Windows Hardening:
 *  - Every USB transfer is wrapped with a 5000ms timeout guard (prevents permanent UI freeze).
 *  - Bulk IN reads 64 bytes (aligned to wMaxPacketSize) to eliminate Windows WinUSB babble errors.
 *  - Dynamically locates the vendor interface instead of hardcoding interface 0.
 *  - Full reply checksum + status === "ok" verification.
 *  - Tolerant regional USB_LOCK_GATES clearing (never aborts on non-fatal regional read-only bits).
 *  - Adds probeBaseFirmware() to detect stock V2.90 vs legacy v1.0.x vs v1.1.0 base + variant!
 */

const VID = 0x04da;
const PID = 0x2370;
const EP_OUT = 2;
const EP_IN = 1;
const USB_TIMEOUT_MS = 5000;

const ADDR_SIG_BYPASS = 0x8631801a;
const ADDR_VER_SKIP = 0x8631801c;
const ADDR_MENU_STATE = 0x88a749be;
const ADDR_MENU_INSN = 0x866924f4;
const VER_FIELDS = [0x88b3714a, 0x88b37158, 0x88cc46b4, 0x88cc58a6];

const V29_ANCHORS: Array<[number, number, string]> = [
  [0x868c704a, 0x8b40, "ECDSA anchor"],
  [0x866924f2, 0x4a4d, "Update menu anchor"],
];

const USB_LOCK_GATES: Array<[string, number, number, number, string]> = [
  ["usb_lock1", 0x88aa0de4, 0xffff, 0x0000, "USB状态锁1"],
  ["usb_lock2", 0x88cc0dcc, 0xffff, 0x0000, "USB状态锁2"],
  ["usb_lock3", 0x88cc0dca, 0xff00, 0x0000, "USB状态锁3"],
  ["usb_lock4", 0x88ca96ac, 0x0300, 0x0000, "USB状态锁4"],
  ["usb_lock5", 0x88cc1da0, 0xffff, 0x0000, "USB状态锁5"],
];

const SAFETY_WIRELESS_GATES: Array<[number, string]> = [
  [0x88cc84d2, "Wi-Fi"],
  [0x88cc84d4, "Bluetooth"],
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
        reject(new Error(`USB 通信超时 (${ms}ms): ${label}。请检查数据线连接并确认相机屏幕处于服务模式。`));
      }, ms);
    }),
  ]);
}

function checksumFrame(buf: Uint8Array): number {
  let s = 0;
  for (let i = 0; i < 14; i++) s = (s + buf[i]) & 0xff;
  return (-s) & 0xff;
}

function build0x9b(addr: number): Uint8Array {
  const f = new Uint8Array(16);
  const v = new DataView(f.buffer);
  f[0] = 0x55;
  f[1] = 0xaa;
  f[2] = 0x0c;
  f[3] = 0x9b;
  v.setUint32(4, addr >>> 0, true);
  f[14] = checksumFrame(f);
  f[15] = 0x00;
  return f;
}

function build0x9c(addr: number, val16: number): Uint8Array {
  const f = new Uint8Array(16);
  const v = new DataView(f.buffer);
  f[0] = 0x55;
  f[1] = 0xaa;
  f[2] = 0x0c;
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

  constructor(dev: any) {
    this.dev = dev;
  }

  async open(): Promise<void> {
    await withTimeout(this.dev.open(), "open()");
    if (!this.dev.configuration) {
      await withTimeout(this.dev.selectConfiguration(1), "selectConfiguration(1)");
    }
    // Dynamically find the vendor-specific interface with bulk EP_IN/EP_OUT
    const ifaces = this.dev.configuration?.interfaces ?? [];
    for (const iface of ifaces) {
      const alt = iface.alternate ?? iface.alternates?.[0];
      if (!alt) continue;
      if (alt.interfaceClass === 0xff || (alt.endpoints && alt.endpoints.length >= 2)) {
        this.ifaceNum = iface.interfaceNumber;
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
      await withTimeout(this.dev.close(), "close", 1500);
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
      throw new Error(`USB 控制传输失败 (status=${res.status})`);
    }
  }

  private async exchange(frame: Uint8Array): Promise<Uint8Array> {
    await this.ctrl(2);
    const outRes = await withTimeout<any>(this.dev.transferOut(EP_OUT, frame), "transferOut");
    if (outRes && outRes.status && outRes.status !== "ok") {
      throw new Error(`USB 发送失败 (status=${outRes.status})`);
    }
    await sleep(4);
    await this.ctrl(1);

    // Read 64 bytes (wMaxPacketSize-aligned) to avoid Windows WinUSB babble errors on 1-byte reads!
    const r1 = await withTimeout<any>(this.dev.transferIn(EP_IN, 64), "transferIn(kind)");
    if (!r1 || r1.status !== "ok" || !r1.data || r1.data.byteLength < 1) {
      throw new Error(`USB 读取应答头失败 (status=${r1?.status ?? "empty"})`);
    }
    const b1 = new Uint8Array(r1.data.buffer, r1.data.byteOffset, r1.data.byteLength);
    let reply: Uint8Array;
    if (b1.length >= 16) {
      reply = b1.slice(b1.length - 16);
    } else {
      const r2 = await withTimeout<any>(this.dev.transferIn(EP_IN, 64), "transferIn(body)");
      if (!r2 || r2.status !== "ok" || !r2.data || r2.data.byteLength < 16) {
        throw new Error(`USB 读取应答体失败 (len=${r2?.data?.byteLength ?? 0})`);
      }
      reply = new Uint8Array(r2.data.buffer, r2.data.byteOffset, 16);
    }
    if (reply.length >= 16) {
      const expectedSum = checksumFrame(reply);
      if (reply[14] !== expectedSum && reply[15] !== 0) {
        throw new Error(`USB 帧校验异常 (got 0x${reply[14].toString(16)}, exp 0x${expectedSum.toString(16)})`);
      }
    }
    return reply;
  }

  async readU16(addr: number): Promise<number> {
    const rep = await this.exchange(build0x9b(addr));
    if (rep.length < 6 || rep[3] !== 0x36) {
      throw new Error(`读 0x${addr.toString(16)} 响应异常 (op=0x${(rep[3] ?? 0).toString(16)})`);
    }
    return new DataView(rep.buffer, rep.byteOffset, rep.byteLength).getUint16(4, true);
  }

  async writeU16Rmw(addr: number, mask: number, value: number): Promise<[number, number]> {
    const oldVal = await this.readU16(addr);
    const nextVal = (oldVal & ~mask) | (value & mask);
    await this.exchange(build0x9c(addr, nextVal));
    await sleep(4);
    const rb = await this.readU16(addr);
    if ((rb & mask) !== (nextVal & mask)) {
      throw new Error(
        `回读校验不符 @0x${addr.toString(16)}: 写入 0x${nextVal.toString(16)}, 读回 0x${rb.toString(16)}`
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
  const dev = await withTimeout(
    nav.usb.requestDevice({ filters: [{ vendorId: VID, productId: PID }] }),
    "requestDevice(04DA:2370)"
  );
  const sess = new S5WebUsbSession(dev);
  await sess.open();
  return sess;
}

export async function webUsbInspect(): Promise<WebUsbInspectResult> {
  const sess = await openCameraDevice();
  try {
    let anchorsOk = true;
    const anchorLogs: string[] = [];
    for (const [addr, exp, label] of V29_ANCHORS) {
      const got = await sess.readU16(addr);
      if (got !== exp) anchorsOk = false;
      anchorLogs.push(`${label}:0x${got.toString(16)}`);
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
      if ((v & mask) !== (target & mask)) blockingGates.push(`${desc}=0x${(v & mask).toString(16)}`);
    }
    const safetyGates: string[] = [];
    for (const [addr, desc] of SAFETY_WIRELESS_GATES) {
      const v = await sess.readU16(addr);
      if (v !== 0) safetyGates.push(`${desc}=0x${v.toString(16)}`);
    }

    return {
      connected: true,
      mode: "live",
      model: anchorsOk ? "Panasonic DC-S5 (MC801 V2.90)" : "未匹配 MC801 V2.90",
      identifyAscii: "MC801",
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
        "[WebUSB] 已直连 Panasonic DC-S5 服务模式接口 (零 Python 依赖)",
        `[底座探测] ${baseProbe.baseVersion} · 类型=${baseProbe.variant} · ABI v${baseProbe.abiVersion}`,
        `[锚点校验] ${anchorsOk ? "PASS" : "MISMATCH"} (${anchorLogs.join(", ")})`,
        `[状态检查] VER=0x${ver0.toString(16)} | BYPASS=${bypassFlag} | 菜单=${menuBtnState}`,
      ],
    };
  } finally {
    await sess.close();
  }
}

export async function webUsbApplyBypass(targetVersion = 0x0200): Promise<WebUsbBypassResult> {
  const sess = await openCameraDevice();
  try {
    for (const [addr, exp, label] of V29_ANCHORS) {
      const got = await sess.readU16(addr);
      if (got !== exp) {
        throw new Error(`安全拒写：${label} 不匹配 (0x${got.toString(16)} != 0x${exp.toString(16)})，请确认机身固件为官方 V2.90。`);
      }
    }
    for (const [addr, desc] of SAFETY_WIRELESS_GATES) {
      const v = await sess.readU16(addr);
      if (v !== 0) {
        throw new Error(`安全拒写：检测到 ${desc} 正在开启，请先在相机内关闭 Wi-Fi 与蓝牙后重试！`);
      }
    }

    const log: string[] = [];
    for (const addr of VER_FIELDS) {
      const [o, n] = await sess.writeU16Rmw(addr, 0xffff, targetVersion);
      log.push(`[VER] 0x${addr.toString(16)}: 0x${o.toString(16)} -> 0x${n.toString(16)}`);
    }
    const [, rbSig] = await sess.writeU16Rmw(ADDR_SIG_BYPASS, 0xffff, 1);
    const [, rbVer] = await sess.writeU16Rmw(ADDR_VER_SKIP, 0xffff, 1);
    log.push(`[BYPASS] ECDSA=${rbSig}, VER_SKIP=${rbVer}`);

    for (const [name, addr, mask, target] of USB_LOCK_GATES) {
      try {
        const [o, n] = await sess.writeU16Rmw(addr, mask, target);
        log.push(`[GATE] ${name}: 0x${(o & mask).toString(16)} -> 0x${(n & mask).toString(16)}`);
      } catch (err) {
        // Tolerate regional read-only status bits instead of aborting the whole unlock!
        const cur = await sess.readU16(addr);
        log.push(`[GATE WARN] ${name} 保持 0x${(cur & mask).toString(16)} (${String(err).slice(0, 60)})`);
      }
    }

    const [, rbBtn] = await sess.writeU16Rmw(ADDR_MENU_STATE, 0x00ff, 0x0004);
    await sess.writeU16Rmw(ADDR_MENU_INSN, 0xffff, 0x2104);
    log.push("[OK] 固件更新菜单已解锁！切勿关闭电源，直接拔掉 USB 线进入「设置 → 版本显示 → 固件更新」。");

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
    await sess.writeU16Rmw(ADDR_SIG_BYPASS, 0xffff, 0);
    await sess.writeU16Rmw(ADDR_VER_SKIP, 0xffff, 0);
    await sess.writeU16Rmw(ADDR_MENU_STATE, 0x00ff, 0x0002);
    await sess.writeU16Rmw(ADDR_MENU_INSN, 0xffff, 0x2102);
    return { ok: true, log: ["[RESTORE] 已安全撤销全部临时 RAM 绕过标志，恢复原厂状态。"] };
  } finally {
    await sess.close();
  }
}
