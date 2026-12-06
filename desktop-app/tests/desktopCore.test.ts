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
  createDefaultSelection,
  evaluateSelection,
  toggleFeatureWithMutex,
} from "../src/core/moduleCatalog";
import { prepareChannel4RescueSd } from "../src/core/rescueKit";
import { deployToSdCard } from "../src/core/sdDeployer";
import { MockCameraBridge } from "../src/core/usbBridge";

test("CcDiskCfg v5 binary layout & checksum roundtrip (128B)", () => {
  const cfg = createDefaultCcConfigV5();
  cfg.sdLutActive = 12;
  cfg.sdFname = "Kodak_2383_Print.cube";
  cfg.lutStrengthIdx = 1;
  cfg.styleLutMap = [1, 2, 0, 4, 0, 0, 0, 9];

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
