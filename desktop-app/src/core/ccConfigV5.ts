/**
 * Exact TypeScript mirror of CcDiskCfg v6 (128 bytes) in mod/s5_shared_state.h.
 *
 * v1.2.0 Default ALL-OFF Policy:
 *  - Every feature toggle defaults to 0 (OFF) so users can enable and test features
 *    one-by-one on real hardware, then export S5_CC.CFG / JSON back to LumiPrism.
 *  - live_photo_mode is NEVER stored in CcDiskCfg (non-persistent by design).
 */

export const CC_CFG_MAGIC = 0x46433553; // "S5CF"
export const CC_CFG_VERSION = 6;
export const CC_CFG_SIZE = 128;

export interface CcDiskCfgV6 {
  theme: number;              // +0x08: 0=amber, 1=cyan, 2=emerald
  pluginEnableMask: number;   // +0x09: bit0..7 for 8 .S5P plugins (default 0xFF)
  videoUnlock: number;        // +0x0A bit0: 6K/5.9K/C4K60/FHD120
  videoUnlimitRec?: number;   // +0x0A bit4: standalone unlimited recording time
  video3kOg: number;          // +0x0B
  videoTrue24p: number;       // +0x0C
  videoS3548p: number;        // +0x0D
  videoAlli: number;          // +0x0E
  videoSq10bit: number;       // +0x0F
  videoHevcMode: number;      // +0x10: 0=stock, 1=265M, 2=MP4 Lite
  videoDesqueeze: number;     // +0x11: 0=off, 1=1.25x, 2=1.65x
  videoHdmiMode: number;      // +0x12: 0=off, 1=Live HDMI, 2=1080p HDMI
  videoLpcm24: number;        // +0x13
  cinemaMode: number;         // +0x14
  video3dnrOff: number;       // +0x15
  afEnhanceMode: number;      // +0x16: 0=stock, 1=anti-pulse, 2=snap, 3=balanced
  afDampingLvl: number;       // +0x17: 0=gentle, 1=standard, 2=strong
  afCdnnSdEn: number;         // +0x18
  hhrsMode: number;           // +0x19
  hhrsExtExp: number;         // +0x1A
  burstEsMode: number;        // +0x1B bits[1:0]: 0=off, 1=balanced(1VD), 2=max(0VD)
  burstHplusDial2?: number;   // +0x1B bit4: Dial-II dedicated H+ high-speed E-Shutter (keeps Dial-I stock H)
  burstBracketFast?: number;  // +0x1B bit5: Exposure/Focus bracketing speedup (5VD -> 1VD)
  livendMode: number;         // +0x1C: 0..4 (ND2..16)
  timelapseAe: number;        // +0x1D
  dualisoMode: number;        // +0x1E: 0=auto, 1=low, 2=high
  hzoomStep: number;          // +0x1F: 0=off, 1..20=1.1x..3.0x
  beautyMode: number;         // +0x20: 0..3
  lutSlot: number;            // +0x21: 0..16
  sdLutActive: number;        // +0x22
  lutAllStyles: number;       // +0x23
  lutHotkey: number;          // +0x24
  playbackLutFix: number;     // +0x25
  lutStrengthIdx: number;     // +0x26: 0=100%, 1=75%, 2=50%, 3=25%
  lutDitherOn: number;        // +0x27
  lutDualSlot: number;        // +0x28: 0..15
  lutStyleBind: number;       // +0x29
  colorEngineMode: number;    // +0x2A: 0=LUT, 1=SpektraFilm, 2=Polaroid
  filmStockIdx: number;       // +0x2B: 0..7
  polaroidFrame: number;      // +0x2C: 0..2
  fmtfacHspHeic: number;      // +0x2D
  fmtfacRw2S5m2: number;      // +0x2E
  livePhotoFormat: number;    // +0x2F: 0=Both, 1=XHS/Android, 2=Apple
  ttlMode: number;            // +0x30: 0..3
  ttlCompat: number;          // +0x31
  flash120Mode: number;       // +0x32
  mburstMode: number;         // +0x33: 0..2
  wfmMode: number;            // +0x34: 0..2
  wfmPosSz: number;           // +0x35: 0..4
  wfmOpacityIdx: number;      // +0x36: 0=75%, 1=50%, 2=100%
  cinhudMode: number;         // +0x37: 0..2
  cinhudAspect: number;       // +0x38: 0..5
  synchroScanEn: number;      // +0x39
  synchroHzOff: number;       // +0x3A: signed int8 (-50..+50)
  gyroflowEn: number;         // +0x3B
  falseColorEn: number;       // +0x3C
  dofhudMode: number;         // +0x3D: 0..2
  hwmonMode: number;          // +0x3E
  shutoffMode: number;        // +0x3F: 0=off, 1=next-only, 2=every-shutdown
  sdPowerMode: number;        // +0x40: 0..3
  sdPlaybackFix: number;      // +0x41
  sdSlot1Fast: number;        // +0x42
  sdSafefmtEn: number;        // +0x43
  langUnlock: number;         // +0x44
  menuBgEn: number;           // +0x45
  customSfxEn: number;        // +0x46
  beepMuted: number;          // +0x47
  usbFlowMonitor: number;     // +0x48
  gpsInjectEn: number;        // +0x49
  styleLutMap: number[];      // +0x4A..+0x51 (8 bytes)
  sdFname: string;            // +0x52..+0x71 (32 bytes NUL-padded ASCII)
  videoMenuPreset: number;    // +0x72: 0=official only(default), 1=favorites only, 2=smart sort all, 3=cinema curated
  afAfsMode: number;          // +0x73 bits[1:0]: 0=stock, 1=AF-S Fast, 2=AF-S Precision, 3=Fast+Precision
  afTouchTrackEn?: number;    // +0x73 bits[5:4]: 0=stock touch AF(0 conflict), 1=multi-subject tap, 2=Tap-to-Track
  afBoxOsdHide?: number;      // +0x73 bit6: 0=auto draw AI boxes in clean LiveView, 1=hide AI box overlay
  vidFavMask: number[];       // +0x74..+0x79: 6 bytes (48-bit favorite/visibility mask)
  burstAfcMode: number;       // +0x7A bits[1:0]: 0=stock, 1=AF-C balanced, 2=AF-C max (matches AF-S!)
  burstEshutSound?: number;   // +0x7A bit4: 0=silent, 1=audible electronic shutter click sound
  burst6kBoost: number;       // +0x7B: 0=stock, 1=6K Photo 260M Short-GOP Boost
}

export type CcDiskCfgV5 = CcDiskCfgV6;

export function createDefaultCcConfigV6(): CcDiskCfgV6 {
  return {
    theme: 0,
    pluginEnableMask: 0xff, // Load plugins ready in standby, ALL features OFF!
    videoUnlock: 0,
    videoUnlimitRec: 0,
    video3kOg: 0,
    videoTrue24p: 0,
    videoS3548p: 0,
    videoAlli: 0,
    videoSq10bit: 0,
    videoHevcMode: 0,
    videoDesqueeze: 0,
    videoHdmiMode: 0,
    videoLpcm24: 0,
    cinemaMode: 0,
    video3dnrOff: 0,
    afEnhanceMode: 0,
    afDampingLvl: 1,
    afCdnnSdEn: 0,
    hhrsMode: 0,
    hhrsExtExp: 0,
    burstEsMode: 0,
    burstHplusDial2: 0,
    burstBracketFast: 0,
    livendMode: 0,
    timelapseAe: 0,
    dualisoMode: 0,
    hzoomStep: 0,
    beautyMode: 0,
    lutSlot: 0,
    sdLutActive: 0,
    lutAllStyles: 0,
    lutHotkey: 0,
    playbackLutFix: 0,
    lutStrengthIdx: 0,
    lutDitherOn: 0,
    lutDualSlot: 0,
    lutStyleBind: 0,
    colorEngineMode: 0,
    filmStockIdx: 0,
    polaroidFrame: 0,
    fmtfacHspHeic: 0,
    fmtfacRw2S5m2: 0,
    livePhotoFormat: 0,
    ttlMode: 0,
    ttlCompat: 0,
    flash120Mode: 0,
    mburstMode: 0,
    wfmMode: 0,
    wfmPosSz: 0,
    wfmOpacityIdx: 0,
    cinhudMode: 0,
    cinhudAspect: 0,
    synchroScanEn: 0,
    synchroHzOff: 0,
    gyroflowEn: 0,
    falseColorEn: 0,
    dofhudMode: 0,
    hwmonMode: 0,
    shutoffMode: 0,
    sdPowerMode: 0,
    sdPlaybackFix: 0,
    sdSlot1Fast: 0,
    sdSafefmtEn: 0,
    langUnlock: 0,
    menuBgEn: 0,
    customSfxEn: 0,
    beepMuted: 0,
    usbFlowMonitor: 0,
    gpsInjectEn: 0,
    styleLutMap: [0, 0, 0, 0, 0, 0, 0, 0],
    sdFname: "",
    videoMenuPreset: 0,
    afAfsMode: 0,
    afTouchTrackEn: 0,
    afBoxOsdHide: 0,
    vidFavMask: [0, 0, 0, 0, 0, 0],
    burstAfcMode: 0,
    burstEshutSound: 0,
    burst6kBoost: 0,
  };
}

/**
 * Default preset (byte-exact match to user's exported S5_CC.CFG, CRC32 0x8C3777AC):
 *  - Video: 6K/5.9K/C4K60/FHD120(Audio), Unlimited REC, 3K OG 48/50/60p, ALL-I, 10b S&Q, 24bit LPCM,
 *           Cinema Mode, 3D NR OFF, Favorites-only menu (11 starred formats incl. FHD Full 119.88p).
 *  - AF: Balanced AF-C (std damping) + Fast+Precision AF-S + All-Subjects AI + Multi-Target Tap Switch.
 *  - Photo: 96MP Handheld + 60s/High-ISO + Dial-II H+ + E-Shutter Max + AF-C Burst Max + Bracket Fast + E-Shutter SFX + 30s Timelapse AE.
 *  - Color: Realtime LUT engine ready (Native Fn LUT hotkey + All Styles + 4x4 Dither + Style Bind + Playback Fix), lutSlot=0.
 *  - Live/Format: HLG -> 10-bit HEIC.
 *  - Flash/Monitor: TTL v4.5 + Compat + 120Hz Flash LV + M+TTL Burst + Every-Shutdown Curtain; Synchro/Gyroflow/False Color OFF.
 *  - System: SD 800mA + 3.77x Playback Fix + Slot 1 Fast Probe + Safe Format; USB Monitor OFF.
 */
export function createRecommendedDefaultCcConfigV6(): CcDiskCfgV6 {
  return {
    ...createDefaultCcConfigV6(),
    videoUnlock: 1,
    videoUnlimitRec: 1,
    video3kOg: 3,
    videoTrue24p: 0,
    videoS3548p: 0,
    videoAlli: 1,
    videoSq10bit: 1,
    videoLpcm24: 1,
    cinemaMode: 1,
    video3dnrOff: 1,
    videoMenuPreset: 1,
    vidFavMask: [5, 16, 64, 12, 27, 4],
    afEnhanceMode: 3,
    afDampingLvl: 1,
    afAfsMode: 3,
    afCdnnSdEn: 1,
    afBoxOsdHide: 0,
    afTouchTrackEn: 1,
    hhrsMode: 1,
    hhrsExtExp: 1,
    burstHplusDial2: 1,
    burstEsMode: 2,
    burstAfcMode: 2,
    burstBracketFast: 1,
    burstEshutSound: 1,
    burst6kBoost: 0,
    timelapseAe: 1,
    colorEngineMode: 0,
    lutSlot: 0,
    lutAllStyles: 1,
    lutHotkey: 3,
    playbackLutFix: 1,
    lutDitherOn: 1,
    lutStyleBind: 1,
    fmtfacHspHeic: 1,
    ttlMode: 1,
    ttlCompat: 1,
    flash120Mode: 1,
    mburstMode: 2,
    synchroScanEn: 0,
    gyroflowEn: 0,
    falseColorEn: 0,
    dofhudMode: 0,
    shutoffMode: 2,
    sdPowerMode: 3,
    sdPlaybackFix: 1,
    sdSlot1Fast: 1,
    sdSafefmtEn: 1,
    usbFlowMonitor: 0,
  };
}

export const createDefaultCcConfigV5 = createDefaultCcConfigV6;

export function ccCfgChecksumWords(buf: Uint8Array, wordCount = 31): number {
  const view = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
  let sum = 0x5a5a1234 >>> 0;
  for (let i = 0; i < wordCount; i++) {
    const w = view.getUint32(i * 4, true);
    sum = ((((sum << 5) | (sum >>> 27)) >>> 0) ^ w) >>> 0;
  }
  return sum >>> 0;
}

export function encodeCcDiskCfgV6(cfg: CcDiskCfgV6): Uint8Array {
  const buf = new Uint8Array(CC_CFG_SIZE);
  const view = new DataView(buf.buffer);
  view.setUint32(0x00, CC_CFG_MAGIC, true);
  view.setUint32(0x04, CC_CFG_VERSION, true);

  buf[0x08] = cfg.theme & 0xff;
  buf[0x09] = cfg.pluginEnableMask & 0xff;
  buf[0x0a] =
    (cfg.videoUnlock ? 1 : 0) |
    (((cfg.videoUnlimitRec ?? 0) ? 1 : 0) << 4);
  buf[0x0b] = cfg.video3kOg & 0xff;
  buf[0x0c] = cfg.videoTrue24p & 0xff;
  buf[0x0d] = cfg.videoS3548p & 0xff;
  buf[0x0e] = cfg.videoAlli & 0xff;
  buf[0x0f] = cfg.videoSq10bit & 0xff;
  buf[0x10] = cfg.videoHevcMode & 0xff;
  buf[0x11] = cfg.videoDesqueeze & 0xff;
  buf[0x12] = cfg.videoHdmiMode & 0xff;
  buf[0x13] = cfg.videoLpcm24 & 0xff;
  buf[0x14] = cfg.cinemaMode & 0xff;
  buf[0x15] = cfg.video3dnrOff & 0xff;
  buf[0x16] = cfg.afEnhanceMode & 0xff;
  buf[0x17] = cfg.afDampingLvl & 0xff;
  buf[0x18] = cfg.afCdnnSdEn & 0xff;
  buf[0x19] = cfg.hhrsMode & 0xff;
  buf[0x1a] = cfg.hhrsExtExp & 0xff;
  buf[0x1b] =
    (cfg.burstEsMode & 0x03) |
    (((cfg.burstHplusDial2 ?? 0) ? 1 : 0) << 4) |
    (((cfg.burstBracketFast ?? 0) ? 1 : 0) << 5);
  buf[0x1c] = cfg.livendMode & 0xff;
  buf[0x1d] = cfg.timelapseAe & 0xff;
  buf[0x1e] = cfg.dualisoMode & 0xff;
  buf[0x1f] = cfg.hzoomStep & 0xff;
  buf[0x20] = cfg.beautyMode & 0xff;
  buf[0x21] = cfg.lutSlot & 0xff;
  buf[0x22] = cfg.sdLutActive & 0xff;
  buf[0x23] = cfg.lutAllStyles & 0xff;
  buf[0x24] = cfg.lutHotkey & 0xff;
  buf[0x25] = cfg.playbackLutFix & 0xff;
  buf[0x26] = cfg.lutStrengthIdx & 0xff;
  buf[0x27] = cfg.lutDitherOn & 0xff;
  buf[0x28] = cfg.lutDualSlot & 0xff;
  buf[0x29] = cfg.lutStyleBind & 0xff;
  buf[0x2a] = cfg.colorEngineMode & 0xff;
  buf[0x2b] = cfg.filmStockIdx & 0xff;
  buf[0x2c] = cfg.polaroidFrame & 0xff;
  buf[0x2d] = cfg.fmtfacHspHeic & 0xff;
  buf[0x2e] = cfg.fmtfacRw2S5m2 & 0xff;
  buf[0x2f] = cfg.livePhotoFormat & 0xff;
  buf[0x30] = cfg.ttlMode & 0xff;
  buf[0x31] = cfg.ttlCompat & 0xff;
  buf[0x32] = cfg.flash120Mode & 0xff;
  buf[0x33] = cfg.mburstMode & 0xff;
  buf[0x34] = cfg.wfmMode & 0xff;
  buf[0x35] = cfg.wfmPosSz & 0xff;
  buf[0x36] = cfg.wfmOpacityIdx & 0xff;
  buf[0x37] = cfg.cinhudMode & 0xff;
  buf[0x38] = cfg.cinhudAspect & 0xff;
  buf[0x39] = cfg.synchroScanEn & 0xff;
  view.setInt8(0x3a, Math.max(-50, Math.min(50, cfg.synchroHzOff)));
  buf[0x3b] = cfg.gyroflowEn & 0xff;
  buf[0x3c] = cfg.falseColorEn & 0xff;
  buf[0x3d] = cfg.dofhudMode & 0xff;
  buf[0x3e] = cfg.hwmonMode & 0xff;
  buf[0x3f] = cfg.shutoffMode & 0xff;
  buf[0x40] = cfg.sdPowerMode & 0xff;
  buf[0x41] = cfg.sdPlaybackFix & 0xff;
  buf[0x42] = cfg.sdSlot1Fast & 0xff;
  buf[0x43] = cfg.sdSafefmtEn & 0xff;
  buf[0x44] = cfg.langUnlock & 0xff;
  buf[0x45] = cfg.menuBgEn & 0xff;
  buf[0x46] = cfg.customSfxEn & 0xff;
  buf[0x47] = cfg.beepMuted & 0xff;
  buf[0x48] = cfg.usbFlowMonitor & 0xff;
  buf[0x49] = cfg.gpsInjectEn & 0xff;

  for (let i = 0; i < 8; i++) {
    buf[0x4a + i] = (cfg.styleLutMap[i] ?? 0) & 0xff;
  }
  const fname = (cfg.sdFname || "").slice(0, 31);
  for (let i = 0; i < fname.length; i++) {
    buf[0x52 + i] = fname.charCodeAt(i) & 0x7f;
  }
  buf[0x72] = (cfg.videoMenuPreset ?? 0) & 0xff;
  buf[0x73] =
    ((cfg.afAfsMode ?? 0) & 0x03) |
    (((cfg.afTouchTrackEn ?? 0) & 0x03) << 4) |
    (((cfg.afBoxOsdHide ?? 0) ? 1 : 0) << 6);
  for (let i = 0; i < 6; i++) {
    buf[0x74 + i] = (cfg.vidFavMask?.[i] ?? 0) & 0xff;
  }
  buf[0x7a] =
    ((cfg.burstAfcMode ?? 0) & 0x03) |
    (((cfg.burstEshutSound ?? 0) ? 1 : 0) << 4);
  buf[0x7b] = (cfg.burst6kBoost ?? 0) ? 1 : 0;

  const csum = ccCfgChecksumWords(buf, 31);
  view.setUint32(0x7c, csum, true);
  return buf;
}

export const encodeCcDiskCfgV5 = encodeCcDiskCfgV6;

export function decodeCcDiskCfgV6(buf: Uint8Array): CcDiskCfgV6 {
  if (buf.byteLength !== CC_CFG_SIZE) {
    throw new Error(`Invalid S5_CC.CFG size: ${buf.byteLength} (expected ${CC_CFG_SIZE})`);
  }
  const view = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
  const magic = view.getUint32(0x00, true);
  const version = view.getUint32(0x04, true);
  if (magic !== CC_CFG_MAGIC) {
    throw new Error(`Invalid S5_CC.CFG magic: 0x${magic.toString(16)}`);
  }
  if (version !== CC_CFG_VERSION) {
    throw new Error(`Unsupported S5_CC.CFG version: v${version} (expected v${CC_CFG_VERSION})`);
  }
  const expected = ccCfgChecksumWords(buf, 31);
  const got = view.getUint32(0x7c, true);
  if (expected !== got) {
    throw new Error(`S5_CC.CFG checksum mismatch: 0x${got.toString(16)} != 0x${expected.toString(16)}`);
  }

  const styleLutMap: number[] = [];
  for (let i = 0; i < 8; i++) styleLutMap.push(buf[0x4a + i]);

  let sdFname = "";
  for (let i = 0; i < 32; i++) {
    const ch = buf[0x52 + i];
    if (ch === 0) break;
    sdFname += String.fromCharCode(ch);
  }

  return {
    theme: buf[0x08],
    pluginEnableMask: buf[0x09],
    videoUnlock: (buf[0x0a] & 1) ? 1 : 0,
    videoUnlimitRec: (buf[0x0a] & (1 << 4)) ? 1 : 0,
    video3kOg: buf[0x0b],
    videoTrue24p: buf[0x0c],
    videoS3548p: buf[0x0d],
    videoAlli: buf[0x0e],
    videoSq10bit: buf[0x0f],
    videoHevcMode: buf[0x10],
    videoDesqueeze: buf[0x11],
    videoHdmiMode: buf[0x12],
    videoLpcm24: buf[0x13],
    cinemaMode: buf[0x14],
    video3dnrOff: buf[0x15],
    afEnhanceMode: buf[0x16],
    afDampingLvl: buf[0x17],
    afCdnnSdEn: buf[0x18],
    hhrsMode: buf[0x19],
    hhrsExtExp: buf[0x1a],
    burstEsMode: buf[0x1b] & 0x03,
    burstHplusDial2: (buf[0x1b] & (1 << 4)) ? 1 : 0,
    burstBracketFast: (buf[0x1b] & (1 << 5)) ? 1 : 0,
    livendMode: buf[0x1c],
    timelapseAe: buf[0x1d],
    dualisoMode: buf[0x1e],
    hzoomStep: buf[0x1f],
    beautyMode: buf[0x20],
    lutSlot: buf[0x21],
    sdLutActive: buf[0x22],
    lutAllStyles: buf[0x23],
    lutHotkey: buf[0x24],
    playbackLutFix: buf[0x25],
    lutStrengthIdx: buf[0x26],
    lutDitherOn: buf[0x27],
    lutDualSlot: buf[0x28],
    lutStyleBind: buf[0x29],
    colorEngineMode: buf[0x2a],
    filmStockIdx: buf[0x2b],
    polaroidFrame: buf[0x2c],
    fmtfacHspHeic: buf[0x2d],
    fmtfacRw2S5m2: buf[0x2e],
    livePhotoFormat: buf[0x2f],
    ttlMode: buf[0x30],
    ttlCompat: buf[0x31],
    flash120Mode: buf[0x32],
    mburstMode: buf[0x33],
    wfmMode: buf[0x34],
    wfmPosSz: buf[0x35],
    wfmOpacityIdx: buf[0x36],
    cinhudMode: buf[0x37],
    cinhudAspect: buf[0x38],
    synchroScanEn: buf[0x39],
    synchroHzOff: view.getInt8(0x3a),
    gyroflowEn: buf[0x3b],
    falseColorEn: buf[0x3c],
    dofhudMode: buf[0x3d],
    hwmonMode: buf[0x3e],
    shutoffMode: buf[0x3f],
    sdPowerMode: buf[0x40],
    sdPlaybackFix: buf[0x41],
    sdSlot1Fast: buf[0x42],
    sdSafefmtEn: buf[0x43],
    langUnlock: buf[0x44],
    menuBgEn: buf[0x45],
    customSfxEn: buf[0x46],
    beepMuted: buf[0x47],
    usbFlowMonitor: buf[0x48],
    gpsInjectEn: buf[0x49],
    styleLutMap,
    sdFname,
    videoMenuPreset: buf[0x72],
    afAfsMode: buf[0x73] & 0x03,
    afTouchTrackEn: (buf[0x73] >> 4) & 0x03,
    afBoxOsdHide: (buf[0x73] & (1 << 6)) ? 1 : 0,
    vidFavMask: [buf[0x74], buf[0x75], buf[0x76], buf[0x77], buf[0x78], buf[0x79]],
    burstAfcMode: buf[0x7a] & 0x03,
    burstEshutSound: (buf[0x7a] & (1 << 4)) ? 1 : 0,
    burst6kBoost: buf[0x7b] ? 1 : 0,
  };
}

export const decodeCcDiskCfgV5 = decodeCcDiskCfgV6;

export interface ExportedProfileJson {
  schema: "lumiprism-config-v6" | "lumideck-config-v6";
  appVersion: string;
  exportedAt: string;
  note: string;
  config: CcDiskCfgV6;
  rawHex: string;
}

export function serializeProfileJson(cfg: CcDiskCfgV6, appVersion = "1.2.0"): string {
  const bytes = encodeCcDiskCfgV6(cfg);
  const rawHex = Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
  const obj: ExportedProfileJson = {
    schema: "lumiprism-config-v6",
    appVersion,
    exportedAt: new Date().toISOString(),
    note: "Exported from LumiPrism v1.2.0 (live_photo_mode is intentionally non-persistent).",
    config: cfg,
    rawHex,
  };
  return JSON.stringify(obj, null, 2) + "\n";
}

export function parseProfileJson(text: string): CcDiskCfgV6 {
  const parsed = JSON.parse(text) as Partial<ExportedProfileJson>;
  if (parsed.rawHex && parsed.rawHex.length === CC_CFG_SIZE * 2) {
    const bytes = new Uint8Array(CC_CFG_SIZE);
    for (let i = 0; i < CC_CFG_SIZE; i++) {
      bytes[i] = parseInt(parsed.rawHex.slice(i * 2, i * 2 + 2), 16);
    }
    return decodeCcDiskCfgV6(bytes);
  }
  if (parsed.config && typeof parsed.config === "object") {
    return { ...createDefaultCcConfigV6(), ...parsed.config };
  }
  throw new Error("无法识别的配置文件格式（请导入 LumiPrism v1.2.0 导出的 .json 或相机 S5_CC.CFG）");
}

export type ScenePresetId = "lut_only" | "cinema_video" | "portrait_film" | "wildlife_birds" | "street_night";

export interface ScenePresetDef {
  id: ScenePresetId;
  labelZh: string;
  labelEn: string;
  summaryZh: string;
  summaryEn: string;
}

/** 1:1 mirror of in-camera Control Center Page 8 Row 15 `cc_apply_scene_preset()` */
export const SCENE_PRESETS: ScenePresetDef[] = [
  {
    id: "lut_only",
    labelZh: "极简直出 LUT",
    labelEn: "LUT-Only",
    summaryZh: "仅启用色彩与系统安全插件（4×4 抗断层、全格调预览、回放防双叠、Fn2 快捷栏），零多余负担。",
    summaryEn: "Ultra-lightweight: only S5_COLOR + S5_SYS (4x4 dither, all-style preview, playback fix, Fn2 bar).",
  },
  {
    id: "cinema_video",
    labelZh: "电影视频",
    labelEn: "Cinema Video",
    summaryZh: "6K/3K 片门全开、无限录像、真 24p、LPCM 24bit、影院去降噪、AF-C 阻尼、波形图与陀螺仪防抖。",
    summaryEn: "6K/3K Open Gate, unlimited rec, True 24p, LPCM 24-bit, Cinema NR off, AF-C damping, WFM & Gyroflow.",
  },
  {
    id: "portrait_film",
    labelZh: "人像胶片",
    labelEn: "Portrait Film",
    summaryZh: "人眼专精 AI 模型、富士经典负片 LUT、4×4 抗断层、轻度自然人像美颜、Fn2 快捷切换与电量 HUD。",
    summaryEn: "Human-Eye AI v1.2, Fuji Classic Chrome LUT, 4x4 dither, subtle portrait beauty, Fn2 bar & HUD.",
  },
  {
    id: "wildlife_birds",
    labelZh: "生态打鸟",
    labelEn: "Wildlife & Birds",
    summaryZh: "鸟眼/动物 AI v1.2 模型、拨盘 II 档 H+ 电子连拍 + AF-C 满速连拍 + 电子快门模拟声 + 120Hz 高刷。",
    summaryEn: "Wildlife/Bird AI v1.2, Dial-II H+ E-Shutter + AF-C Max burst + shutter click SFX + 120Hz LV.",
  },
  {
    id: "street_night",
    labelZh: "暗光扫街",
    labelEn: "Street & Night",
    summaryZh: "全主体 AI v1.2 + 点触追焦、双拨盘防误触 H+、理光正片直出 LUT、4×4 抗断层与 Fn2 快捷栏。",
    summaryEn: "All-Subjects AI v1.2 + Tap-to-Track, Dial-II H+, Ricoh Positive LUT, 4x4 dither & Fn2 bar.",
  },
];

export function applyScenePreset(current: CcDiskCfgV6, presetId: ScenePresetId): CcDiskCfgV6 {
  const next: CcDiskCfgV6 = {
    ...createDefaultCcConfigV6(),
    theme: current.theme,
    vidFavMask: [...current.vidFavMask],
    sdFname: current.sdFname,
    styleLutMap: [...current.styleLutMap],
    sdPlaybackFix: 1,
    sdSafefmtEn: 1,
    shutoffMode: 2,
  };

  if (presetId === "lut_only") {
    next.pluginEnableMask = (1 << 3) | (1 << 7); // S5_COLOR + S5_SYS
    next.lutDitherOn = 1;
    next.lutAllStyles = 1;
    next.playbackLutFix = 1;
    next.lutHotkey = 1;
  } else if (presetId === "cinema_video") {
    next.pluginEnableMask = 0xff;
    next.videoUnlock = 1;
    next.videoUnlimitRec = 1;
    next.video3kOg = 3;
    next.videoTrue24p = 1;
    next.videoLpcm24 = 1;
    next.cinemaMode = 1;
    next.video3dnrOff = 1;
    next.videoMenuPreset = 1;
    next.afEnhanceMode = 1;
    next.afDampingLvl = 1;
    next.afCdnnSdEn = 1;
    next.wfmMode = 1;
    next.cinhudMode = 1;
    next.gyroflowEn = 1;
    next.hwmonMode = 1;
    next.sdPowerMode = 2;
  } else if (presetId === "portrait_film") {
    next.pluginEnableMask = 0xff;
    next.afAfsMode = 3;
    next.afCdnnSdEn = 2;
    next.afTouchTrackEn = 1;
    next.lutSlot = 1;
    next.lutDitherOn = 1;
    next.lutAllStyles = 1;
    next.playbackLutFix = 1;
    next.lutHotkey = 1;
    next.beautyMode = 1;
    next.hwmonMode = 1;
  } else if (presetId === "wildlife_birds") {
    next.pluginEnableMask = 0xff;
    next.afEnhanceMode = 2;
    next.afAfsMode = 1;
    next.afCdnnSdEn = 4;
    next.afTouchTrackEn = 1;
    next.burstHplusDial2 = 1;
    next.burstEsMode = 2;
    next.burstAfcMode = 2;
    next.burstEshutSound = 1;
    next.flash120Mode = 2;
    next.sdPowerMode = 3;
    next.hwmonMode = 1;
  } else if (presetId === "street_night") {
    next.pluginEnableMask = 0xff;
    next.afEnhanceMode = 3;
    next.afAfsMode = 3;
    next.afCdnnSdEn = 1;
    next.afTouchTrackEn = 2;
    next.burstHplusDial2 = 1;
    next.lutSlot = 9;
    next.lutDitherOn = 1;
    next.lutAllStyles = 1;
    next.playbackLutFix = 1;
    next.lutHotkey = 1;
    next.hwmonMode = 1;
  }
  return next;
}
