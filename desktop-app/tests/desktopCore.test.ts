import test from "node:test";
import assert from "node:assert/strict";
import os from "node:os";
import path from "node:path";
import { promises as fs } from "node:fs";
import {
  applyScenePreset,
  CC_CFG_MAGIC,
  CC_CFG_SIZE,
  CC_CFG_VERSION,
  createDefaultCcConfigV6,
  createRecommendedDefaultCcConfigV6,
  decodeCcDiskCfgV6,
  encodeCcDiskCfgV6,
  parseProfileJson,
  SCENE_PRESETS,
  serializeProfileJson,
} from "../src/core/ccConfigV5.js";
import { inspectCubeHeaderText } from "../src/core/cubeValidator.js";
import { applyLut3DToRgba, deduplicateSdLutFilename, parseCube3D, sanitizeLutSdFilename } from "../src/core/cubePreview.js";
import { applyFilmRecipeToConfig, buildFilmRecipe, parseFilmRecipeJson, serializeFilmRecipeJson } from "../src/core/filmRecipe.js";
import { CAMERA_MENU_PAGES } from "../src/core/cameraMenuSchema.js";
import { ITEM_EN, PAGE_EN } from "../src/core/i18nEn.js";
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
import { UPSTREAM_CREDITS, APP_VERSION, OFFICIAL_V29_SHA256 } from "../src/core/constants.js";
import {
  deployToSdCard,
  ensureDir,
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
  assert.equal(rec.lutHotkey, 3);
  assert.equal(rec.videoUnlock, 1);
  assert.equal(rec.videoUnlimitRec, 1);
  assert.equal(rec.video3kOg, 3);
  assert.equal(isVideoFormatStarred(rec.vidFavMask, 42), true); // 1080p 119.88p unlocked & starred by default
  assert.equal(rec.afTouchTrackEn, 1);
  assert.equal(rec.burstHplusDial2, 1);
  assert.equal(rec.burstEshutSound, 1);
  assert.deepEqual(decodeCcDiskCfgV6(encodeCcDiskCfgV6(rec)), rec);
  assert.equal(CAMERA_MENU_PAGES.length, 8);
  assert.ok(CAMERA_MENU_PAGES[0].items.some((i) => i.id === "video_unlimit_rec"));
  assert.ok(!CAMERA_MENU_PAGES[2].items.some((i) => i.id === "beauty_mode"));
  assert.ok(CAMERA_MENU_PAGES[3].items.some((i) => i.id === "beauty_mode"));
  const burstItem = CAMERA_MENU_PAGES[2].items.find((i) => i.id === "burst_es_mode");
  assert.ok(burstItem && burstItem.options && burstItem.options.length === 5);
  for (const modeVal of [3, 4]) {
    const tCfg = { ...def, burstEsMode: modeVal };
    assert.equal(decodeCcDiskCfgV6(encodeCcDiskCfgV6(tCfg)).burstEsMode, modeVal);
  }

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
    assert.equal(v, false, `Expected ${k} to be OFF by default in v1.2.0`);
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

  // Verify v1.2.0: S5_AF/ + MODS/ + MODS/LIST.TXT deployment + atomic write leaves no .lumiprism.tmp
  const fakeModel = path.join(tmpDir, "ALL_SUBJECTS.BIN");
  const fakeP3 = path.join(tmpDir, "HELLO.S5P");
  await fs.writeFile(fakeModel, Buffer.alloc(64, 0x42));
  await fs.writeFile(fakeP3, Buffer.alloc(64, 0x55));
  const extDeploy = await deployToSdCard({
    sdRoot: fakeSd,
    distDir: fakeDist,
    deployMode: "plugins_only",
    baseVariant: "permanent_ecdsa",
    cfg: zeroCfg,
    selectedPluginFilenames: PLUGIN_FILES.map((p) => p.filename),
    afModelPaths: [fakeModel],
    s5p3ModPaths: [fakeP3],
    modsListTxtContent: "#HELLO.S5P\n",
    preserveExistingConfig: true,
    autoEject: false,
  });
  assert.equal(extDeploy.ok, true);
  assert.equal((await fs.readFile(path.join(fakeSd, "MODS", "LIST.TXT"), "ascii")).trim(), "#HELLO.S5P");
  assert.equal((await fs.stat(path.join(fakeSd, "S5_AF", "ALL_SUBJECTS.BIN"))).size, 64);
  const rootEntries = await fs.readdir(fakeSd);
  assert.ok(!rootEntries.some((n) => n.endsWith(".lumiprism.tmp")), "Leftover .lumiprism.tmp found!");

  await fs.rm(tmpDir, { recursive: true, force: true });
});

test("4. Upstream credits completeness, real V2.90 SHA-256 & Windows root ensureDir guard", async () => {
  assert.equal(APP_VERSION, "1.2.1");
  // Regression for Blur_ZEAN Bilibili report: exact official Panasonic DC-S5 (MC801) V2.90 SHA-256!
  assert.equal(
    OFFICIAL_V29_SHA256,
    "b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1"
  );
  // Regression for lumiprism#1 / YanTaGosling: ensureDir MUST safely skip drive/FS roots without throwing EPERM!
  await ensureDir("/");
  await ensureDir("D:\\");
  await ensureDir("J:\\");

  const allProjects = UPSTREAM_CREDITS.map((c) => c.project).join(" ");
  assert.ok(allProjects.includes("LumiMod/Luminol"));
  assert.ok(allProjects.includes("rileydeacon/s5-unlocker"));
  assert.ok(allProjects.includes("GialliDev/s5-unlocker"));
  assert.ok(allProjects.includes("CeciliaSong/Luminol-S5D"));
  assert.ok(allProjects.includes("shejicat"));
  assert.ok(allProjects.includes("lifewxy/Luminol"));
  assert.ok(allProjects.includes("mide233/lumix_s5_research"));

  assert.equal(compareSemver("1.2.0", "1.1.0") > 0, true);
  const assets = [
    { name: "LumiPrism-1.2.0-mac-arm64.dmg", browser_download_url: "https://ex/arm64.dmg" },
    { name: "LumiPrism-1.2.0-mac-x64.dmg", browser_download_url: "https://ex/x64.dmg" },
    { name: "LumiPrism-1.2.0-win-x64-Setup.exe", browser_download_url: "https://ex/win.exe" },
    { name: "LumiPrism-1.2.0-linux-x86_64.AppImage", browser_download_url: "https://ex/linux-x86_64.AppImage" },
  ];
  assert.equal(pickPlatformAsset(assets, "darwin", "x64")?.name, "LumiPrism-1.2.0-mac-x64.dmg");
  assert.equal(pickPlatformAsset(assets, "darwin", "arm64")?.name, "LumiPrism-1.2.0-mac-arm64.dmg");
  assert.equal(pickPlatformAsset(assets, "win32", "x64")?.name, "LumiPrism-1.2.0-win-x64-Setup.exe");
  assert.equal(pickPlatformAsset(assets, "linux", "x64")?.name, "LumiPrism-1.2.0-linux-x86_64.AppImage");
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

test("6. .cube LUT pre-validator, 5 in-camera scene presets, and SD health diagnostics", async () => {
  // Valid 33^3, 9^3, 65^3
  const c33 = inspectCubeHeaderText('TITLE "Kodak 2383"\nLUT_3D_SIZE 33\n0.0 0.0 0.0\n', "/tmp/k.cube");
  assert.equal(c33.ok, true);
  assert.equal(c33.level, "ok");
  assert.equal(c33.lut3dSize, 33);
  assert.equal(c33.title, "Kodak 2383");

  const c65 = inspectCubeHeaderText("LUT_3D_SIZE 65\n0.0 0.0 0.0\n", "/tmp/big.cube");
  assert.equal(c65.ok, true);
  assert.equal(c65.level, "warn");

  const c9 = inspectCubeHeaderText("LUT_3D_SIZE 9\n0.0 0.0 0.0\n", "/tmp/small.cube");
  assert.equal(c9.ok, true);
  assert.equal(c9.level, "ok");

  // Reject unsupported 32^3 & 1D-only LUTs (exact match to firmware src/s5_cube_loader.h)
  const c32 = inspectCubeHeaderText("LUT_3D_SIZE 32\n0.0 0.0 0.0\n", "/tmp/bad32.cube");
  assert.equal(c32.ok, false);
  assert.equal(c32.level, "error");

  const c1d = inspectCubeHeaderText("LUT_1D_SIZE 1024\n0.0 0.0 0.0\n", "/tmp/bad1d.cube");
  assert.equal(c1d.ok, false);
  assert.equal(c1d.level, "error");

  // Verify 5 Scene Presets match in-camera Page 8 Row 15 exactly and roundtrip 128B cleanly
  assert.equal(SCENE_PRESETS.length, 5);
  const seed = createRecommendedDefaultCcConfigV6();
  seed.sdFname = "MyCustom.cube";
  const lutOnly = applyScenePreset(seed, "lut_only");
  assert.equal(lutOnly.pluginEnableMask, (1 << 3) | (1 << 7));
  assert.equal(lutOnly.lutDitherOn, 1);
  assert.equal(lutOnly.lutHotkey, 1);
  assert.equal(lutOnly.videoUnlock, 0);
  assert.equal(lutOnly.sdFname, "MyCustom.cube");
  assert.deepEqual(decodeCcDiskCfgV6(encodeCcDiskCfgV6(lutOnly)), lutOnly);

  const cinema = applyScenePreset(seed, "cinema_video");
  assert.equal(cinema.videoUnlock, 1);
  assert.equal(cinema.videoUnlimitRec, 1);
  assert.equal(cinema.video3kOg, 3);
  assert.equal(cinema.gyroflowEn, 1);
  assert.equal(cinema.wfmMode, 1);

  const wildlife = applyScenePreset(seed, "wildlife_birds");
  assert.equal(wildlife.afCdnnSdEn, 4);
  assert.equal(wildlife.burstHplusDial2, 1);
  assert.equal(wildlife.burstEsMode, 2);
  assert.equal(wildlife.burstAfcMode, 2);
  assert.equal(wildlife.flash120Mode, 2);

  // Verify SD health diagnostics detect corrupt config + stale update bundle + AppleDouble junk
  const tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), "lumiprism-test-diag-"));
  try {
    await fs.writeFile(path.join(tmpDir, "S5_CC.CFG"), Buffer.from("BAD_CONFIG_BYTES"));
    await fs.writeFile(path.join(tmpDir, "S5___V30.bin"), Buffer.alloc(16));
    await fs.writeFile(path.join(tmpDir, "._junk"), Buffer.alloc(4));
    await fs.mkdir(path.join(tmpDir, "LUT"), { recursive: true });
    await fs.writeFile(path.join(tmpDir, "LUT", "test.cube"), "LUT_3D_SIZE 33\n0 0 0\n");

    const probe = await probeSdCardState(tmpDir);
    assert.equal(probe.configValid, false);
    assert.equal(probe.lutCount, 1);
    assert.equal(probe.appleDoubleCount, 1);
    const codes = (probe.diagnostics || []).map((d) => d.code);
    assert.ok(codes.includes("cfg_corrupt"));
    assert.ok(codes.includes("stale_update_bin"));
    assert.ok(codes.includes("apple_double_junk"));
  } finally {
    await fs.rm(tmpDir, { recursive: true, force: true });
  }
});

test("7. 3D .cube trilinear preview, Chinese filename sanitization, and portable Film Recipe packaging", async () => {
  // Build a tiny valid 9^3 tinting LUT that turns everything warm red-orange (1.0, 0.4, 0.2)
  const lines = ['TITLE "WarmTest"', "LUT_3D_SIZE 9"];
  for (let i = 0; i < 9 * 9 * 9; i++) lines.push("1.000000 0.400000 0.200000");
  const cubeText = lines.join("\n") + "\n";

  const parsed = parseCube3D(cubeText);
  assert.equal(parsed.size, 9);
  assert.equal(parsed.title, "WarmTest");
  assert.equal(parsed.table.length, 9 * 9 * 9 * 3);

  const gray = new Uint8ClampedArray([128, 128, 128, 255]);
  const full = applyLut3DToRgba(gray, parsed, 1.0);
  assert.equal(full[0], 255);
  assert.ok(full[1] >= 100 && full[1] <= 104);
  assert.ok(full[2] >= 49 && full[2] <= 53);
  assert.equal(full[3], 255);
  const half = applyLut3DToRgba(gray, parsed, 0.5);
  assert.ok(half[0] > 180 && half[0] < 200);

  // Sanitize Chinese filename, Windows reserved device name, and clean ASCII filename
  const zh = sanitizeLutSdFilename("samples/富士经典负片.cube");
  assert.equal(zh.renamed, true);
  assert.match(zh.sdFilename, /^LUT_[0-9A-F]{8}\.cube$/);
  assert.equal(sanitizeLutSdFilename("other/富士经典负片.cube").sdFilename, zh.sdFilename);
  const winRes = sanitizeLutSdFilename("CON.cube");
  assert.equal(winRes.renamed, true);
  assert.match(winRes.sdFilename, /^LUT_[0-9A-F]{8}\.cube$/);
  const ascii = sanitizeLutSdFilename("/tmp/Kodak2383.cube");
  assert.equal(ascii.renamed, false);
  assert.equal(ascii.sdFilename, "Kodak2383.cube");
  const used = new Set<string>(["kodak2383.cube"]);
  assert.notEqual(deduplicateSdLutFilename("Kodak2383.cube", used).toLowerCase(), "kodak2383.cube");

  // Reject NaN/invalid DOMAIN in .cube & invalid recipe JSON
  assert.throws(() => parseCube3D("LUT_3D_SIZE 9\nDOMAIN_MIN NaN 0 0\n" + "0 0 0\n".repeat(729)));
  assert.throws(() => parseFilmRecipeJson("null"));
  assert.throws(() => parseFilmRecipeJson(JSON.stringify({ schema: "lumiprism-film-recipe-v1", name: "Bad", color: {}, embeddedCube: { originalFilename: "x.cube", sdFilename: "x.cube", content: "LUT_1D_SIZE 32\n" } })));

  // Film Recipe roundtrip with embedded .cube & config application (beautyMode > 0 enables S5_PHOTO bit 2)
  const baseCfg = createDefaultCcConfigV6();
  baseCfg.videoUnlock = 1; // Must NOT be clobbered when applying a film recipe!
  baseCfg.lutDitherOn = 1;
  baseCfg.polaroidFrame = 2;
  baseCfg.beautyMode = 1;
  const recipe = buildFilmRecipe(
    baseCfg,
    { name: "富士扫街负片", author: "Tester", notes: "晴天直出" },
    { originalFilename: "富士经典负片.cube", content: cubeText }
  );
  const parsedRecipe = parseFilmRecipeJson(serializeFilmRecipeJson(recipe));
  assert.equal(parsedRecipe.name, "富士扫街负片");
  assert.equal(parsedRecipe.color.lutSlot, 16);
  assert.equal(parsedRecipe.color.sdLutActive, 1);
  assert.ok(parsedRecipe.embeddedCube?.sdFilename.endsWith(".cube"));

  const target = createDefaultCcConfigV6();
  target.videoUnlock = 1;
  target.pluginEnableMask = 0x80; // Only S5_SYS enabled initially
  const applied = applyFilmRecipeToConfig(target, parsedRecipe);
  assert.equal(applied.videoUnlock, 1);
  assert.equal(applied.lutDitherOn, 1);
  assert.equal(applied.polaroidFrame, 2);
  assert.equal(applied.beautyMode, 1);
  assert.ok((applied.pluginEnableMask & (1 << 3)) !== 0, "S5_COLOR must be enabled");
  assert.ok((applied.pluginEnableMask & (1 << 2)) !== 0, "S5_PHOTO must be enabled when beautyMode > 0");
  assert.equal(applied.sdFname, parsedRecipe.embeddedCube!.sdFilename);
  assert.deepEqual(decodeCcDiskCfgV6(encodeCcDiskCfgV6(applied)), applied);
});

test("8. User default S5_CC.CFG byte-exact match, 100% EN coverage (incl. tips & options), and auto bundled AI AF deploy", async () => {
  // Exact 128-byte match to user-provided default S5_CC.CFG (CRC32 0x8C3777AC)
  const rec = createRecommendedDefaultCcConfigV6();
  assert.equal(rec.lutHotkey, 3);
  assert.equal(rec.afTouchTrackEn, 1);
  assert.equal(rec.synchroScanEn, 0);
  assert.equal(rec.gyroflowEn, 0);
  assert.equal(rec.usbFlowMonitor, 0);
  const enc = encodeCcDiskCfgV6(rec);
  const crc = new DataView(enc.buffer, enc.byteOffset, enc.byteLength).getUint32(124, true);
  assert.equal(crc >>> 0, 0x8c3777ac);

  // Zero-leak English translation guard across EVERY page, item, tip & select option
  for (const page of CAMERA_MENU_PAGES) {
    assert.ok(PAGE_EN[page.id]?.title, `Missing PAGE_EN title for ${page.id}`);
    assert.ok(PAGE_EN[page.id]?.subtitle, `Missing PAGE_EN subtitle for ${page.id}`);
    for (const item of page.items) {
      const en = ITEM_EN[item.id];
      assert.ok(en?.title, `Missing ITEM_EN title for ${item.id}`);
      assert.ok(en?.desc, `Missing ITEM_EN desc for ${item.id}`);
      if (item.tip) {
        assert.ok(en?.tip, `Missing ITEM_EN tip for ${item.id}`);
      }
      if (item.options) {
        for (const opt of item.options) {
          assert.ok(en?.options?.[opt.value], `Missing ITEM_EN option ${opt.value} for ${item.id}`);
        }
      }
    }
  }
  for (const credit of UPSTREAM_CREDITS) {
    const enName = credit.projectEn ?? credit.project;
    assert.ok(!/[\u4e00-\u9fff]/.test(enName), `Chinese leak in EN credit name: ${enName}`);
    assert.ok(!/[\u4e00-\u9fff]/.test(credit.contributionEn), `Chinese leak in EN credit desc: ${credit.contributionEn}`);
  }

  // Verify includeBundledAfModels copies bundled S5_AF/*.BIN automatically during deploy
  const tmpDir = await fs.mkdtemp(path.join(os.tmpdir(), "lumiprism-test-af-"));
  try {
    const fakeDist = path.join(tmpDir, "dist");
    const fakeSd = path.join(tmpDir, "sd");
    await fs.mkdir(path.join(fakeDist, "S5_MODS"), { recursive: true });
    await fs.mkdir(path.join(fakeDist, "S5_AF"), { recursive: true });
    await fs.mkdir(fakeSd, { recursive: true });
    await fs.writeFile(path.join(fakeDist, "S5_MOD.BIN"), Buffer.alloc(64, 0x11));
    for (const p of PLUGIN_FILES) {
      await fs.writeFile(path.join(fakeDist, "S5_MODS", p.filename), Buffer.alloc(64, 0x22));
    }
    await fs.writeFile(path.join(fakeDist, "S5_AF", "ALL_SUBJECTS.BIN"), Buffer.alloc(64, 0x33));
    await fs.writeFile(path.join(fakeDist, "S5_AF", "HUMAN_EYE.BIN"), Buffer.alloc(64, 0x44));
    const dep = await deployToSdCard({
      sdRoot: fakeSd,
      distDir: fakeDist,
      deployMode: "plugins_only",
      baseVariant: "permanent_ecdsa",
      cfg: rec,
      selectedPluginFilenames: PLUGIN_FILES.map((p) => p.filename),
      includeBundledAfModels: true,
      autoEject: false,
    });
    assert.equal(dep.ok, true);
    assert.ok(dep.writtenFiles.some((f) => f.relPath === "S5_AF/ALL_SUBJECTS.BIN"));
    assert.ok(dep.writtenFiles.some((f) => f.relPath === "S5_AF/HUMAN_EYE.BIN"));
  } finally {
    await fs.rm(tmpDir, { recursive: true, force: true });
  }
});

test("CcDiskCfg v6 encodes burstEsMode modes 3 (E12b) and 4 (Mech/EFC Max + E12b) cleanly in bits[3:0]", () => {
  for (const mode of [0, 1, 2, 3, 4]) {
    const cfg = createDefaultCcConfigV6();
    cfg.burstEsMode = mode;
    cfg.burstHplusDial2 = 1;
    cfg.burstBracketFast = 1;
    const raw = encodeCcDiskCfgV6(cfg);
    assert.equal(raw.length, 128);
    assert.equal(raw[0x1b], (mode & 0x0f) | (1 << 4) | (1 << 5));
    const dec = decodeCcDiskCfgV6(raw);
    assert.equal(dec.burstEsMode, mode);
    assert.equal(dec.burstHplusDial2, 1);
    assert.equal(dec.burstBracketFast, 1);
  }
});
