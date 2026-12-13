import test from "node:test";
import assert from "node:assert/strict";
import os from "node:os";
import path from "node:path";
import { promises as fs } from "node:fs";
import {
  CC_CFG_MAGIC,
  CC_CFG_SIZE,
  CC_CFG_VERSION,
  createDefaultCcConfigV6,
  createRecommendedDefaultCcConfigV6,
  decodeCcDiskCfgV6,
  encodeCcDiskCfgV6,
  parseProfileJson,
  serializeProfileJson,
} from "../src/core/ccConfigV5.js";
import { CAMERA_MENU_PAGES } from "../src/core/cameraMenuSchema.js";
import {
  applySelectionToConfigV6,
  configV6ToSelection,
  createDefaultSelection,
  evaluateSelectionConflicts,
  MODULE_CATALOG,
  PLUGIN_FILES,
} from "../src/core/moduleCatalog.js";
import {
  buildOfficialVideoMask,
  countStarredVideoFormats,
  isVideoFormatStarred,
  toggleVideoFormatStar,
  VIDEO_FORMAT_CATALOG,
} from "../src/core/videoCatalog.js";
import { UPSTREAM_CREDITS, APP_VERSION } from "../src/core/constants.js";
import {
  deployToSdCard,
  probeSdCardState,
  readConfigFromSd,
} from "../src/core/sdDeployer.js";
import { compareSemver, pickPlatformAsset } from "../src/core/releaseChecker.js";
import {
  build0x38,
  build0x9b,
  build0x9c,
  EP_IN,
  EP_OUT,
  SAFETY_WIRELESS_GATES,
  USB_LOCK_GATES,
  VER_FIELDS,
} from "../src/core/webUsbS5.js";

test("1. CcDiskCfg v6 default-all-off policy & 128B roundtrip + JSON export/import", () => {
  const def = createDefaultCcConfigV6();
  assert.equal(def.pluginEnableMask, 0xff);
  assert.equal(def.videoUnlock, 0);
  assert.equal(def.afEnhanceMode, 0);
  assert.equal(def.sdPlaybackFix, 0);
  assert.equal(def.shutoffMode, 0);
  assert.equal(def.ttlMode, 0);
  assert.equal(def.lutHotkey, 0);
  assert.equal(def.videoMenuPreset, 0); // Dev default: official formats only
  assert.equal(def.afAfsMode, 0);
  assert.equal(def.burstAfcMode, 0);
  assert.equal(def.burst6kBoost, 0);
  assert.deepEqual(def.vidFavMask, [0, 0, 0, 0, 0, 0]);

  const encoded = encodeCcDiskCfgV6(def);
  assert.equal(encoded.byteLength, CC_CFG_SIZE);
  const view = new DataView(encoded.buffer);
  assert.equal(view.getUint32(0, true), CC_CFG_MAGIC);
  assert.equal(view.getUint32(4, true), CC_CFG_VERSION);

  let favMask = buildOfficialVideoMask();
  assert.equal(VIDEO_FORMAT_CATALOG.length, 44);
  assert.equal(isVideoFormatStarred(favMask, 0), false); // 6K OG is unlocked, not official
  assert.equal(isVideoFormatStarred(favMask, 40), false); // 3K OG 48.00p (0x009D)
  favMask = toggleVideoFormatStar(favMask, 0);
  favMask = toggleVideoFormatStar(favMask, 40);
  assert.equal(isVideoFormatStarred(favMask, 0), true);
  assert.equal(isVideoFormatStarred(favMask, 40), true);
  assert.ok(countStarredVideoFormats(favMask) >= 17);

  // Verify user-approved recommended preset: falseColor OFF, lutSlot=0, standalone videoUnlimitRec=1, FHD 120p starred (bit 42)
  const rec = createRecommendedDefaultCcConfigV6();
  assert.equal(rec.falseColorEn, 0);
  assert.equal(rec.colorEngineMode, 0);
  assert.equal(rec.lutSlot, 0);
  assert.equal(rec.lutHotkey, 1);
  assert.equal(rec.videoUnlock, 1);
  assert.equal(rec.videoUnlimitRec, 1);
  assert.equal(rec.video3kOg, 3);
  assert.equal(isVideoFormatStarred(rec.vidFavMask, 42), true); // 1080p 119.88p unlocked & starred by default
  assert.equal(rec.afTouchTrackEn, 2);
  assert.equal(rec.burstHplusDial2, 1);
  assert.equal(rec.burstEshutSound, 1);
  assert.deepEqual(decodeCcDiskCfgV6(encodeCcDiskCfgV6(rec)), rec);
  assert.equal(CAMERA_MENU_PAGES.length, 8);
  assert.ok(CAMERA_MENU_PAGES[0].items.some((i) => i.id === "video_unlimit_rec"));
  assert.ok(!CAMERA_MENU_PAGES[2].items.some((i) => i.id === "beauty_mode"));
  assert.ok(CAMERA_MENU_PAGES[3].items.some((i) => i.id === "beauty_mode"));

  const custom = {
    ...def,
    videoUnlock: 1,
    video3kOg: 1,
    videoMenuPreset: 1,
    afEnhanceMode: 1,
    afDampingLvl: 2,
    afAfsMode: 3,
    afBoxOsdHide: 1,
    afTouchTrackEn: 1,
    burstHplusDial2: 1,
    burstEsMode: 2,
    burstAfcMode: 2,
    burstBracketFast: 1,
    burstEshutSound: 1,
    burst6kBoost: 1,
    vidFavMask: favMask,
    sdPlaybackFix: 1,
    shutoffMode: 2,
    synchroHzOff: -15,
    styleLutMap: [1, 2, 0, 5, 0, 0, 0, 16],
    sdFname: "Kodak2383.cube",
  };
  const round = decodeCcDiskCfgV6(encodeCcDiskCfgV6(custom));
  assert.deepEqual(round, custom);

  const jsonStr = serializeProfileJson(custom, APP_VERSION);
  const imported = parseProfileJson(jsonStr);
  assert.deepEqual(imported, custom);

  // Tampering checksum must fail
  const bad = encodeCcDiskCfgV6(custom);
  bad[0x10] ^= 0xff;
  assert.throws(() => decodeCcDiskCfgV6(bad), /checksum mismatch/);
});

test("2. Module catalog enforces pruned removals (no CinemaScope/Fn2/LiDAR) and default ALL-OFF", () => {
  const ids = MODULE_CATALOG.map((m) => m.id);
  assert.ok(!ids.includes("cinemascope"));
  assert.ok(!ids.includes("fn2_preview"));
  assert.ok(!ids.includes("lidareye"));
  assert.equal(PLUGIN_FILES.length, 8);

  const defSel = createDefaultSelection();
  for (const [k, v] of Object.entries(defSel)) {
    assert.equal(v, false, `Expected ${k} to be OFF by default in v1.1.0`);
  }

  const sel = {
    ...defSel,
    video_unlock: true,
    af_enhance: true,
    af_box_osd_hide: true,
    burst_hplus_dial2: true,
    burst_es: true,
    burst_afc_12bit: true,
    burst_bracket_fast: true,
    burst_eshut_sound: true,
    sd_speed_pb: true,
    shutoff: true,
    dual_iso: true,
  };
  const cfg = applySelectionToConfigV6(sel, 0xff);
  assert.equal(cfg.videoUnlock, 1);
  assert.equal(cfg.afEnhanceMode, 3);
  assert.equal(cfg.afBoxOsdHide, 1);
  assert.equal(cfg.burstHplusDial2, 1);
  assert.equal(cfg.burstEsMode, 2);
  assert.equal(cfg.burstAfcMode, 2);
  assert.equal(cfg.burstBracketFast, 1);
  assert.equal(cfg.burstEshutSound, 1);
  assert.equal(cfg.sdPlaybackFix, 1);
  assert.equal(cfg.shutoffMode, 2);
  assert.equal(cfg.dualisoMode, 1); // Previously a bug (always 0)!

  const back = configV6ToSelection(cfg);
  assert.equal(back.video_unlock, true);
  assert.equal(back.af_enhance, true);
  assert.equal(back.af_box_osd_hide, true);
  assert.equal(back.burst_hplus_dial2, true);
  assert.equal(back.burst_es, true);
  assert.equal(back.burst_afc_12bit, true);
  assert.equal(back.burst_bracket_fast, true);
  assert.equal(back.burst_eshut_sound, true);
  assert.equal(back.sd_speed_pb, true);
  assert.equal(back.shutoff, true);
  assert.equal(back.dual_iso, true);
  assert.equal(back.ttl_flash, false);

  const warnings = evaluateSelectionConflicts({ ...defSel, video_hevc_boost: true, video_mp4_lite: true, ttl_flash: true });
  assert.equal(warnings.length, 2);
});

test("3. Multi-file .S5P incremental SD deploy, probe, and read-back config verification", async () => {
  const tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), "lumiprism-test-"));
  const fakeDist = path.join(tmpDir, "dist");
  const fakeSd = path.join(tmpDir, "sd");
  await fs.mkdir(path.join(fakeDist, "S5_MODS"), { recursive: true });
  await fs.mkdir(fakeSd, { recursive: true });

  // Create valid S5_MOD.BIN ABI v4 header
  const modHdr = Buffer.alloc(64);
  modHdr.writeUInt32LE(0x444d3553, 0);
  modHdr.writeUInt32LE(4, 4);
  modHdr.writeUInt32LE(0x0110, 28);
  await fs.writeFile(path.join(fakeDist, "S5_MOD.BIN"), modHdr);

  for (const p of PLUGIN_FILES) {
    const ph = Buffer.alloc(80);
    ph.writeUInt32LE(0x31503553, 0);
    ph.writeUInt32LE(4, 4);
    ph.writeUInt32LE(p.id, 8);
    ph.writeUInt32LE(0x00010100, 12);
    await fs.writeFile(path.join(fakeDist, "S5_MODS", p.filename), ph);
  }
  await fs.writeFile(path.join(fakeSd, "._junk"), "macos");

  const cfg = applySelectionToConfigV6({ ...createDefaultSelection(), sd_speed_pb: true }, 0xff);
  const res = await deployToSdCard({
    sdRoot: fakeSd,
    distDir: fakeDist,
    deployMode: "plugins_only",
    baseVariant: "stock_ecdsa",
    cfg,
    selectedPluginFilenames: PLUGIN_FILES.map((p) => p.filename),
    autoEject: false,
  });

  assert.equal(res.ok, true);
  assert.equal(res.removedHiddenCount, 1);
  assert.equal(res.writtenFiles.length, 1 + 8 + 1); // S5_MOD.BIN + 8 .S5P + S5_CC.CFG

  const probe = await probeSdCardState(fakeSd);
  assert.equal(probe.hasCoreMod, true);
  assert.equal(probe.coreAbiVersion, 4);
  assert.equal(probe.installedPlugins.length, 8);
  assert.equal(probe.hasConfigFile, true);
  assert.equal(probe.configVersion, 6);

  const readBack = await readConfigFromSd(fakeSd);
  assert.equal(readBack.ok, true);
  assert.equal(readBack.cfg?.sdPlaybackFix, 1);

  // Upgrade with preserveExistingConfig=true MUST keep existing S5_CC.CFG intact!
  const zeroCfg = createDefaultCcConfigV6();
  const upg = await deployToSdCard({
    sdRoot: fakeSd,
    distDir: fakeDist,
    deployMode: "plugins_only",
    baseVariant: "permanent_ecdsa",
    cfg: zeroCfg,
    selectedPluginFilenames: PLUGIN_FILES.map((p) => p.filename),
    preserveExistingConfig: true,
    autoEject: false,
  });
  assert.equal(upg.ok, true);
  const readAfterUpg = await readConfigFromSd(fakeSd);
  assert.equal(readAfterUpg.cfg?.sdPlaybackFix, 1);

  await fs.rm(tmpDir, { recursive: true, force: true });
});

test("4. Upstream credits completeness & platform release asset matching", () => {
  assert.equal(APP_VERSION, "1.1.0");
  const allProjects = UPSTREAM_CREDITS.map((c) => c.project).join(" ");
  assert.ok(allProjects.includes("LumiMod/Luminol"));
  assert.ok(allProjects.includes("rileydeacon/s5-unlocker"));
  assert.ok(allProjects.includes("GialliDev/s5-unlocker"));
  assert.ok(allProjects.includes("CeciliaSong/Luminol-S5D"));
  assert.ok(allProjects.includes("shejicat"));
  assert.ok(allProjects.includes("lifewxy/Luminol"));
  assert.ok(allProjects.includes("mide233/lumix_s5_research"));

  assert.equal(compareSemver("1.1.0", "1.0.1") > 0, true);
  const assets = [
    { name: "LumiPrism-1.1.0-mac-arm64.dmg", browser_download_url: "https://ex/arm64.dmg" },
    { name: "LumiPrism-1.1.0-mac-x64.dmg", browser_download_url: "https://ex/x64.dmg" },
    { name: "LumiPrism-1.1.0-win-x64-Setup.exe", browser_download_url: "https://ex/win.exe" },
  ];
  assert.equal(pickPlatformAsset(assets, "darwin", "x64")?.name, "LumiPrism-1.1.0-mac-x64.dmg");
  assert.equal(pickPlatformAsset(assets, "darwin", "arm64")?.name, "LumiPrism-1.1.0-mac-arm64.dmg");
  assert.equal(pickPlatformAsset(assets, "win32", "x64")?.name, "LumiPrism-1.1.0-win-x64-Setup.exe");
});

test("5. WebUSB Service Mode protocol matches s5svc.py byte-for-byte", () => {
  assert.equal(EP_OUT, 1);
  assert.equal(EP_IN, 2);
  // Exact match to `s5svc.py selftest`: 0800ff38803f20000000000000001600
  assert.equal(Buffer.from(build0x38(0x3f80, 0x20)).toString("hex"), "0800ff38803f20000000000000001600");
  const f9b = build0x9b(0x868c704a);
  assert.equal(f9b[0], 0x08);
  assert.equal(f9b[2], 0xff);
  assert.equal(f9b[3], 0x9b);
  assert.equal(f9b[14], (0x00 + 0xff + 0x9b + 0x4a + 0x70 + 0x8c + 0x86) & 0xff);
  const f9c = build0x9c(0x8631801a, 1);
  assert.equal(f9c[0], 0x08);
  assert.equal(f9c[3], 0x9c);
  assert.deepEqual([...VER_FIELDS], [0x863b0000, 0x863b0002, 0x863181e2, 0x863181e4]);
  assert.deepEqual(
    USB_LOCK_GATES.map((g) => [g[1], g[2]]),
    [
      [0x88aa0de4, 0x00ff],
      [0x88cc0dcc, 0x00ff],
      [0x88cc0dca, 0xff00],
      [0x88ca96ac, 0x0300],
      [0x88cc1da0, 0x00ff],
    ]
  );
  assert.deepEqual(
    SAFETY_WIRELESS_GATES.map((g) => g[0]),
    [0x88cc1c80, 0x88cc1c82, 0x88cc1c7c, 0x88cc1c7e]
  );
});
