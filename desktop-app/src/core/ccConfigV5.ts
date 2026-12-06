/**
 * Exact TypeScript port of Panasonic DC-S5 Control Center v5 persistence format (`CcDiskCfg`, 128 bytes)
 * matching `src/control_center.c` lines 207-257 & 1050-1059 verbatim.
 */

export const CC_CFG_MAGIC = 0x46433553; // "S5CF" little-endian
export const CC_CFG_VERSION = 5;
export const CC_CFG_SIZE = 128;

export interface CcConfigV5 {
  lutSlot: number; // +8: 0..4 builtin
  sdLutActive: number; // +9: 0..100 SD LUT
  lutAllStyles: number; // +10
  beepMuted: number; // +11
  theme: number; // +12: 0=青蓝, 1=琥珀, 2=翠绿
  lutHotkey: number; // +13: 0=原厂, 1=Fn快捷条, 2=Fn打开面板
  videoUnlock: number; // +14
  playbackLutFix: number; // +15
  sdFname: string; // +16..+59 (44 bytes NUL-padded ASCII)
  cinemaMode: number; // +60
  soundMode: number; // +61
  ttlMode: number; // +62
  flash120Mode: number; // +63
  ttlCompat: number; // +64
  fn2Preview: number; // +65
  menuBg: number; // +66
  videoUnlockV2: number; // +67: 0=原厂, 1=保守4档6K, 2=全量电影True24p
  cinemascopeMode: number; // +68: 0=关, 1=24/25p, 2=+48/50/60p
  alliEnable: number; // +69
  sq10bitEnable: number; // +70
  hevcBitrate: number; // +71: 0=200M, 1=250M, 2=265M
  hhrsEnable: number; // +72: 0x501 8-frame handheld 96MP
  lvcndStops: number; // +73: 0=off, 1..4=ND2/4/8/16
  timelapsAe: number; // +74
  dualisoMode: number; // +75: 0=auto, 1=LCG, 2=HCG
  cnLangMode: number; // +76: 0=stock, 1=简体, 2=繁體, 3=日本語, 4=EN
  afBoostEnable: number; // +77 [experimental]
  lidareyeEnable: number; // +78 [experimental]
  lutStrengthIdx: number; // +79: 0=100%, 1=75%, 2=50%, 3=25%, 4=0%
  qmenuLutHijack: number; // +80
  fmtfacMode: number; // +81: 0=off, 1=HSP->HIF, 2=S5->S5M2, 3=Live3s
  filmDecoMode: number; // +82: 0=off, 1=Spektr[Beta], 2=PhotoFrame
  mburstEnable: number; // +83: MBURST v1.4
  wfmMode: number; // +84: 0=off, 1=WFM, 2=VSC
  wfmPosSz: number; // +85: 0..4
  cinhudMode: number; // +86: 0..3
  cinhudAspect: number; // +87: 0..5
  shutoffEnable: number; // +88
  sdFixMode: number; // +89: 0=off, 1=400mA, 2=600mA, 3=800mA
  wifiUhs2Keep: number; // +90 [experimental]
  hiresCh1Lock: number; // +91
  lutStyleBind: number; // +92
  styleLutMap: [number, number, number, number, number, number, number, number]; // +93..+100
  wfmOpacityIdx?: number; // +101: 0=75%, 1=100%, 2=50%
}

export function createDefaultCcConfigV5(): CcConfigV5 {
  return {
    lutSlot: 0,
    sdLutActive: 0,
    lutAllStyles: 0,
    beepMuted: 0,
    theme: 0,
    lutHotkey: 1,
    videoUnlock: 1,
    playbackLutFix: 1,
    sdFname: "",
    cinemaMode: 1,
    soundMode: 0,
    ttlMode: 1,
    flash120Mode: 1,
    ttlCompat: 1,
    fn2Preview: 1,
    menuBg: 1,
    videoUnlockV2: 2,
    cinemascopeMode: 1,
    alliEnable: 1,
    sq10bitEnable: 1,
    hevcBitrate: 2,
    hhrsEnable: 1,
    lvcndStops: 2,
    timelapsAe: 1,
    dualisoMode: 0,
    cnLangMode: 1,
    afBoostEnable: 0,
    lidareyeEnable: 0,
    lutStrengthIdx: 0,
    qmenuLutHijack: 0,
    fmtfacMode: 3,
    filmDecoMode: 0,
    mburstEnable: 1,
    wfmMode: 1,
    wfmPosSz: 0,
    cinhudMode: 2,
    cinhudAspect: 1,
    shutoffEnable: 1,
    sdFixMode: 2,
    wifiUhs2Keep: 0,
    hiresCh1Lock: 1,
    lutStyleBind: 0,
    styleLutMap: [0, 0, 0, 0, 0, 0, 0, 0],
    wfmOpacityIdx: 0,
  };
}

/**
 * Matches `cc_cfg_checksum_words` in `src/control_center.c`:
 * sum = 0x5A5A1234; for i=0..30: sum = ((sum << 5) | (sum >>> 27)) ^ w[i]
 */
export function computeCcCfgChecksum(buf: Uint8Array): number {
  if (buf.length < CC_CFG_SIZE) {
    throw new Error(`Expected >= ${CC_CFG_SIZE} bytes, got ${buf.length}`);
  }
  const view = new DataView(buf.buffer, buf.byteOffset, CC_CFG_SIZE);
  let sum = 0x5a5a1234 >>> 0;
  for (let i = 0; i < 31; i++) {
    const word = view.getUint32(i * 4, true);
    const rot = ((sum << 5) | (sum >>> 27)) >>> 0;
    sum = (rot ^ word) >>> 0;
  }
  return sum >>> 0;
}

export function encodeCcDiskCfgV5(cfg: CcConfigV5): Uint8Array {
  const buf = new Uint8Array(CC_CFG_SIZE);
  const view = new DataView(buf.buffer);

  view.setUint32(0, CC_CFG_MAGIC, true);
  view.setUint32(4, CC_CFG_VERSION, true);
  buf[8] = cfg.lutSlot & 0xff;
  buf[9] = cfg.sdLutActive & 0xff;
  buf[10] = cfg.lutAllStyles & 0xff;
  buf[11] = cfg.beepMuted & 0xff;
  buf[12] = cfg.theme & 0xff;
  buf[13] = cfg.lutHotkey & 0xff;
  buf[14] = cfg.videoUnlock & 0xff;
  buf[15] = cfg.playbackLutFix & 0xff;

  const enc = new TextEncoder();
  const fnameBytes = enc.encode(cfg.sdFname);
  const maxFname = Math.min(43, fnameBytes.length);
  buf.set(fnameBytes.subarray(0, maxFname), 16);

  buf[60] = cfg.cinemaMode & 0xff;
  buf[61] = cfg.soundMode & 0xff;
  buf[62] = cfg.ttlMode & 0xff;
  buf[63] = cfg.flash120Mode & 0xff;
  buf[64] = cfg.ttlCompat & 0xff;
  buf[65] = cfg.fn2Preview & 0xff;
  buf[66] = cfg.menuBg & 0xff;
  buf[67] = cfg.videoUnlockV2 & 0xff;
  buf[68] = cfg.cinemascopeMode & 0xff;
  buf[69] = cfg.alliEnable & 0xff;
  buf[70] = cfg.sq10bitEnable & 0xff;
  buf[71] = cfg.hevcBitrate & 0xff;
  buf[72] = cfg.hhrsEnable & 0xff;
  buf[73] = cfg.lvcndStops & 0xff;
  buf[74] = cfg.timelapsAe & 0xff;
  buf[75] = cfg.dualisoMode & 0xff;
  buf[76] = cfg.cnLangMode & 0xff;
  buf[77] = cfg.afBoostEnable & 0xff;
  buf[78] = cfg.lidareyeEnable & 0xff;
  buf[79] = cfg.lutStrengthIdx & 0xff;
  buf[80] = cfg.qmenuLutHijack & 0xff;
  buf[81] = cfg.fmtfacMode & 0xff;
  buf[82] = cfg.filmDecoMode & 0xff;
  buf[83] = cfg.mburstEnable & 0xff;
  buf[84] = cfg.wfmMode & 0xff;
  buf[85] = cfg.wfmPosSz & 0xff;
  buf[86] = cfg.cinhudMode & 0xff;
  buf[87] = cfg.cinhudAspect & 0xff;
  buf[88] = cfg.shutoffEnable & 0xff;
  buf[89] = cfg.sdFixMode & 0xff;
  buf[90] = cfg.wifiUhs2Keep & 0xff;
  buf[91] = cfg.hiresCh1Lock & 0xff;
  buf[92] = cfg.lutStyleBind & 0xff;
  for (let k = 0; k < 8; k++) {
    buf[93 + k] = (cfg.styleLutMap[k] ?? 0) & 0xff;
  }
  buf[101] = (cfg.wfmOpacityIdx ?? 0) & 0xff;
  // +102..+123 remain zero (`v5_pad[21]`, aligned checksum at +124)
  const checksum = computeCcCfgChecksum(buf);
  view.setUint32(124, checksum, true);
  return buf;
}

export function verifyCcDiskCfgV5(buf: Uint8Array): boolean {
  if (buf.length !== CC_CFG_SIZE) return false;
  const view = new DataView(buf.buffer, buf.byteOffset, CC_CFG_SIZE);
  const magic = view.getUint32(0, true);
  const version = view.getUint32(4, true);
  const expected = view.getUint32(124, true);
  return (
    magic === CC_CFG_MAGIC &&
    version === CC_CFG_VERSION &&
    computeCcCfgChecksum(buf) === expected
  );
}

export function decodeCcDiskCfgV5(buf: Uint8Array): CcConfigV5 {
  if (!verifyCcDiskCfgV5(buf)) {
    throw new Error("Invalid or corrupted S5_CC.CFG v5 payload");
  }
  const dec = new TextDecoder();
  let nul = buf.subarray(16, 60).indexOf(0);
  if (nul < 0) nul = 44;
  const sdFname = dec.decode(buf.subarray(16, 16 + nul));
  const styleLutMap: [number, number, number, number, number, number, number, number] = [
    buf[93],
    buf[94],
    buf[95],
    buf[96],
    buf[97],
    buf[98],
    buf[99],
    buf[100],
  ];
  return {
    lutSlot: buf[8],
    sdLutActive: buf[9],
    lutAllStyles: buf[10],
    beepMuted: buf[11],
    theme: buf[12],
    lutHotkey: buf[13],
    videoUnlock: buf[14],
    playbackLutFix: buf[15],
    sdFname,
    cinemaMode: buf[60],
    soundMode: buf[61],
    ttlMode: buf[62],
    flash120Mode: buf[63],
    ttlCompat: buf[64],
    fn2Preview: buf[65],
    menuBg: buf[66],
    videoUnlockV2: buf[67],
    cinemascopeMode: buf[68],
    alliEnable: buf[69],
    sq10bitEnable: buf[70],
    hevcBitrate: buf[71],
    hhrsEnable: buf[72],
    lvcndStops: buf[73],
    timelapsAe: buf[74],
    dualisoMode: buf[75],
    cnLangMode: buf[76],
    afBoostEnable: buf[77],
    lidareyeEnable: buf[78],
    lutStrengthIdx: buf[79],
    qmenuLutHijack: buf[80],
    fmtfacMode: buf[81],
    filmDecoMode: buf[82],
    mburstEnable: buf[83],
    wfmMode: buf[84],
    wfmPosSz: buf[85],
    cinhudMode: buf[86],
    cinhudAspect: buf[87],
    shutoffEnable: buf[88],
    sdFixMode: buf[89],
    wifiUhs2Keep: buf[90],
    hiresCh1Lock: buf[91],
    lutStyleBind: buf[92],
    styleLutMap,
    wfmOpacityIdx: buf[101],
  };
}
