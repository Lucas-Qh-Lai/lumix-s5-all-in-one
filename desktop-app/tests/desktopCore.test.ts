import assert from "node:assert/strict";
import * as fs from "node:fs/promises";
import * as os from "node:os";
import * as path from "node:path";
import { test } from "node:test";
import {
  CC_CFG_MAGIC,
  CC_CFG_SIZE,
  CC_CFG_VERSION,
  createDefaultCcConfigV5,
  decodeCcDiskCfgV5,
  encodeCcDiskCfgV5,
  verifyCcDiskCfgV5,
} from "../src/core/ccConfigV5";
import { OFFICIAL_S5_V29_SHA256, verifyOfficialV29Firmware } from "../src/core/firmwareVerifier";
import {
  FEATURE_CATALOG,
  createDefaultSelection,
  disableAllExperimental,
  evaluateSelection,
  toggleFeatureWithMutex,
} from "../src/core/moduleCatalog";
import { prepareChannel4RescueSd } from "../src/core/rescueKit";
import { checkGithubReleaseUpdate, compareSemver, parseGithubRelease } from "../src/core/releaseChecker";
import { deployToSdCard } from "../src/core/sdDeployer";
import { MockCameraBridge } from "../src/core/usbBridge";

test("CcDiskCfg v5 binary layout & checksum roundtrip (128B)", () => {
  const cfg = createDefaultCcConfigV5();
  cfg.sdLutActive = 12;
  cfg.sdFname = "Kodak_2383_Print.cube";
  cfg.lutStrengthIdx = 1;
  cfg.styleLutMap = [1, 2, 0, 4, 0, 0, 0, 9];
  cfg.wfmOpacityIdx = 2;

  const encoded = encodeCcDiskCfgV5(cfg);
  assert.equal(encoded.length, CC_CFG_SIZE);
  const view = new DataView(encoded.buffer);
  assert.equal(view.getUint32(0, true), CC_CFG_MAGIC);
  assert.equal(view.getUint32(4, true), CC_CFG_VERSION);
  assert.equal(verifyCcDiskCfgV5(encoded), true);

  const decoded = decodeCcDiskCfgV5(encoded);
  assert.equal(decoded.sdLutActive, 12);
  assert.equal(decoded.sdFname, "Kodak_2383_Print.cube");
  assert.deepEqual(decoded.styleLutMap, [1, 2, 0, 4, 0, 0, 0, 9]);
  assert.equal(decoded.wfmOpacityIdx, 2);

  // Corrupt 1 bit and verify rejection
  const tampered = new Uint8Array(encoded);
  tampered[70] ^= 0x01;
  assert.equal(verifyCcDiskCfgV5(tampered), false);
});

test("Module pruning & SpektraFilm vs Live LUT mutual exclusion", () => {
  const def = createDefaultSelection();
  assert.equal(def.video_unlock_v2, true);
  assert.equal(def.blocked_54k, false);

  const blockedTry = toggleFeatureWithMutex(def, "blocked_54k", true);
  assert.equal(blockedTry.next.blocked_54k, false);

  const spk = toggleFeatureWithMutex(def, "spektrafilm", true, "en");
  assert.equal(spk.next.spektrafilm, true);
  assert.equal(spk.next.live_lut_100, false);
  assert.ok(spk.notices.some((n) => n.includes("Mutex rule")));

  const evalRes = evaluateSelection(spk.next, "en");
  assert.ok(evalRes.savedBytes > 10000);
  assert.equal(evalRes.configV5.filmDecoMode, 1);
  assert.equal(evalRes.deployLutDir, false);

  const expItems = FEATURE_CATALOG.filter((f) => f.category === "experimental");
  assert.equal(expItems.length, 3);
  assert.ok(expItems.every((f) => f.page === 7 && !f.defaultEnabled));
  const withExp = { ...def, af_boost: true, lidareye: true, wifi_uhs2: true };
  assert.ok(evaluateSelection(withExp, "en").warnings.some((w) => w.includes("Experimental")));
  const clearedExp = disableAllExperimental(withExp);
  assert.equal(clearedExp.af_boost, false);
  assert.equal(clearedExp.lidareye, false);
  assert.equal(clearedExp.wifi_uhs2, false);
  assert.equal(clearedExp.video_unlock_v2, true);
});

test("Mock USB 04DA:2370 identify + bypass flow", async () => {
  const usb = new MockCameraBridge();
  const id = await usb.identify();
  assert.equal(id.connected, true);
  assert.equal(id.safeFingerprint0xD021, true);
  assert.equal(id.bypassFlag, 0);

  const bp = await usb.applyBypassAndDisconnect();
  assert.equal(bp.ok, true);
  assert.equal(bp.ramVersionAfterHex, "0x0200");
  assert.equal(bp.bypassFlagAfter, 1);
  assert.equal(bp.disconnectedCleanly, true);
});

test("SD card virtual deploy: physical asset pruning, ._* AppleDouble purge, and readback verify", async () => {
  const tmpRoot = await fs.mkdtemp(path.join(os.tmpdir(), "s5-sd-test-"));
  const distMock = path.join(tmpRoot, "dist");
  const sdRoot = path.join(tmpRoot, "sd_card");
  await fs.mkdir(distMock, { recursive: true });
  await fs.mkdir(sdRoot, { recursive: true });

  await fs.writeFile(path.join(distMock, "S5_MOD.BIN"), Buffer.from("S5MOD_TEST_PAYLOAD"));
  await fs.writeFile(path.join(distMock, "MENU_BG.BIN"), Buffer.from("MBG3_TEST"));
  await fs.writeFile(path.join(sdRoot, "._S5_MOD.BIN"), Buffer.from("APPLEDOUBLE_JUNK"));

  const sel = createDefaultSelection();
  sel.menu_bg_sfx = false; // should physically omit MENU_BG.BIN & SOUNDS/
  const res = await deployToSdCard({
    sdRootDir: sdRoot,
    selection: sel,
    baseVariant: "mod_only",
    distDir: distMock,
    cleanAppleDouble: true,
  });

  assert.equal(res.ok, true);
  assert.equal(res.cfgValidReadback, true);
  assert.deepEqual(res.removedAppleDoubleFiles, ["._S5_MOD.BIN"]);
  assert.ok(res.skippedOptionalModules.includes("MENU_BG.BIN"));
  assert.ok(res.files.every((f) => f.readbackOk));
  await assert.rejects(() => fs.stat(path.join(sdRoot, "MENU_BG.BIN")));

  await fs.rm(tmpRoot, { recursive: true, force: true });
});

test("Firmware verifier & MC801.upd Channel-4 rescue builder", async () => {
  const tmpRoot = await fs.mkdtemp(path.join(os.tmpdir(), "s5-rescue-test-"));
  const fakeFw = path.join(tmpRoot, "S5___V29.bin");
  const payload = Buffer.from("OFFICIAL_S5_MOCK");
  await fs.writeFile(fakeFw, payload);

  // Confirm real official hash fails against mock bytes
  const badOfficial = await verifyOfficialV29Firmware(fakeFw, OFFICIAL_S5_V29_SHA256, 90_238_464);
  assert.equal(badOfficial.ok, false);

  // Build rescue card using expected mock size/hash override
  const expectedHash = (await import("node:crypto")).createHash("sha256").update(payload).digest("hex");
  const sdOut = path.join(tmpRoot, "rescue_sd");
  const rescue = await prepareChannel4RescueSd(fakeFw, sdOut, {
    expectedSha256: expectedHash,
    expectedSize: payload.byteLength,
  });
  assert.equal(rescue.ok, true);
  assert.equal(rescue.sha256, expectedHash);
  assert.equal(rescue.bytes, payload.byteLength);

  await fs.rm(tmpRoot, { recursive: true, force: true });
});

test("GitHub Release semver compare, asset picking (.dmg/.exe), and 404 handling", async () => {
  assert.equal(compareSemver("1.0.0", "v1.0.1"), -1);
  assert.equal(compareSemver("1.0.0", "1.0.0"), 0);
  assert.equal(compareSemver("1.1.0", "v1.0.9"), 1);

  const mockRelease = {
    tag_name: "v1.1.0",
    name: "LumiDeck v1.1.0",
    html_url: "https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one/releases/tag/v1.1.0",
    published_at: "2026-12-06T00:00:00Z",
    body: "- Fixed playback stutter & updated Control Center",
    assets: [
      {
        name: "LumiDeck-1.1.0-mac-arm64.dmg",
        browser_download_url: "https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one/releases/download/v1.1.0/LumiDeck-1.1.0-mac-arm64.dmg",
        size: 98_000_000,
      },
      {
        name: "LumiDeck-1.1.0-win-x64-Setup.exe",
        browser_download_url: "https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one/releases/download/v1.1.0/LumiDeck-1.1.0-win-x64-Setup.exe",
        size: 86_000_000,
      },
    ],
  };

  const macUpdate = parseGithubRelease(
    mockRelease,
    "1.0.0",
    "darwin",
    "https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one/releases",
  );
  assert.equal(macUpdate.status, "update_available");
  assert.equal(macUpdate.hasUpdate, true);
  assert.equal(macUpdate.latestVersion, "1.1.0");
  assert.equal(macUpdate.downloadAssetName, "LumiDeck-1.1.0-mac-arm64.dmg");

  const winSame = parseGithubRelease(
    mockRelease,
    "1.1.0",
    "win32",
    "https://github.com/Lucas-Qh-Lai/lumix-s5-all-in-one/releases",
  );
  assert.equal(winSame.status, "up_to_date");
  assert.equal(winSame.hasUpdate, false);
  assert.equal(winSame.downloadAssetName, "LumiDeck-1.1.0-win-x64-Setup.exe");

  const fakeFetch404 = (async () =>
    ({
      status: 404,
      ok: false,
    }) as Response) as typeof fetch;

  const noRel = await checkGithubReleaseUpdate("Lucas-Qh-Lai/lumix-s5-all-in-one", "1.0.0", "darwin", fakeFetch404);
  assert.equal(noRel.status, "no_release");
  assert.equal(noRel.hasUpdate, false);
});
