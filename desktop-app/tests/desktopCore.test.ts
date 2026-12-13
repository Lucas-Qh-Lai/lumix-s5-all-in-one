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
  decodeCcDiskCfgV6,
  encodeCcDiskCfgV6,
  parseProfileJson,
  serializeProfileJson,
} from "../src/core/ccConfigV5.js";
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
  assert.equal(VIDEO_FORMAT_CATALOG.length, 40);
  assert.equal(isVideoFormatStarred(favMask, 0), false); // 6K OG is unlocked, not official
  favMask = toggleVideoFormatStar(favMask, 0);
  assert.equal(isVideoFormatStarred(favMask, 0), true);
  assert.ok(countStarredVideoFormats(favMask) >= 16);

  const custom = {
    ...def,
    videoUnlock: 1,
    video3kOg: 1,
    videoMenuPreset: 1,
    afEnhanceMode: 1,
    afDampingLvl: 2,
    afAfsMode: 3,
    burstAfcMode: 3,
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

  const sel = { ...defSel, video_unlock: true, af_enhance: true, sd_speed_pb: true, shutoff: true, dual_iso: true };
  const cfg = applySelectionToConfigV6(sel, 0xff);
  assert.equal(cfg.videoUnlock, 1);
  assert.equal(cfg.afEnhanceMode, 3);
  assert.equal(cfg.sdPlaybackFix, 1);
  assert.equal(cfg.shutoffMode, 2);
  assert.equal(cfg.dualisoMode, 1); // Previously a bug (always 0)!

  const back = configV6ToSelection(cfg);
  assert.equal(back.video_unlock, true);
  assert.equal(back.af_enhance, true);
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
