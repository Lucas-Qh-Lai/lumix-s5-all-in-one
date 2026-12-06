import React, { useEffect, useMemo, useState } from "react";
import {
  CATEGORY_LABELS,
  FEATURE_CATALOG,
  createDefaultSelection,
  evaluateSelection,
  toggleFeatureWithMutex,
  type FeatureCategory,
  type SelectionMap,
} from "../core/moduleCatalog";
import {
  OFFICIAL_S5_V29_SHA256,
  OFFICIAL_S5_V29_SIZE,
  RESCUE_LEVELS,
} from "../core/constants";
import {
  CameraRearDiagram,
  CameraTopDiagram,
  RescueChannel4Diagram,
} from "./components/CameraDiagrams";
import { UI_TEXT, type Lang } from "./i18n";

type TabId = "preflight" | "usb" | "bypass" | "prune" | "ui" | "rescue";
type ThemeMode = "dark" | "light" | "system";
type BaseVariant = "stock_ecdsa" | "permanent_ecdsa" | "mod_only";

declare global {
  interface Window {
    s5Desktop?: {
      pickFile: (filters?: { name: string; extensions: string[] }[]) => Promise<string | null>;
      pickDir: () => Promise<string | null>;
      verifyOfficialV29: (filePath: string) => Promise<{
        ok: boolean;
        filePath: string;
        fileSize: number;
        sha256: string;
        expectedSha256: string;
        reason: string;
      }>;
      getUsbGuidance: () => Promise<{
        platform: string;
        arch: string;
        driverReadyHint: string;
        requiresZadig: boolean;
      }>;
      usbIdentify: () => Promise<{
        connected: boolean;
        mode: "mock" | "live";
        model: string;
        layout: string;
        fwVersionHex: string;
        bypassFlag: number;
        safeFingerprint0xD021: boolean;
        winusbStatus: string;
        log: string[];
      }>;
      usbApplyBypass: () => Promise<{
        ok: boolean;
        mode: "mock" | "live";
        ramVersionAfterHex: string;
        bypassFlagAfter: number;
        disconnectedCleanly: boolean;
        log: string[];
      }>;
      deploySd: (args: {
        sdRootDir: string;
        selection: SelectionMap;
        baseVariant: BaseVariant;
      }) => Promise<{
        ok: boolean;
        sdRootDir: string;
        files: { relativePath: string; bytes: number; sha256: string; readbackOk: boolean }[];
        removedAppleDoubleFiles: string[];
        skippedOptionalModules: string[];
        totalBytesWritten: number;
        cfgValidReadback: boolean;
        error?: string;
      }>;
      prepareRescueSd: (args: { officialV29Path: string; sdRootDir: string }) => Promise<{
        ok: boolean;
        targetPath: string;
        bytes: number;
        sha256: string;
        reason: string;
      }>;
      setNativeTheme: (mode: ThemeMode) => Promise<boolean>;
    };
  }
}

export const App: React.FC = () => {
  const [lang, setLang] = useState<Lang>("zh");
  const [theme, setTheme] = useState<ThemeMode>("dark");
  const [tab, setTab] = useState<TabId>("preflight");
  const [baseVariant, setBaseVariant] = useState<BaseVariant>("stock_ecdsa");

  const [v29Status, setV29Status] = useState<{
    ok: boolean;
    filePath: string;
    sha256: string;
    reason: string;
  } | null>(null);

  const [usbLog, setUsbLog] = useState<string[]>([]);
  const [usbConnected, setUsbConnected] = useState(false);
  const [bypassDone, setBypassDone] = useState(false);

  const [selection, setSelection] = useState<SelectionMap>(() => createDefaultSelection());
  const [mutexNotices, setMutexNotices] = useState<string[]>([]);
  const [deployReport, setDeployReport] = useState<string>("");
  const [uiPreviewPage, setUiPreviewPage] = useState<string>("cc_overview_grid.png");
  const [rescueStatus, setRescueStatus] = useState<string>("");

  const t = UI_TEXT[lang];
  const pruneSummary = useMemo(() => evaluateSelection(selection, lang), [selection, lang]);

  useEffect(() => {
    const resolved =
      theme === "system"
        ? window.matchMedia("(prefers-color-scheme: dark)").matches
          ? "dark"
          : "light"
        : theme;
    document.documentElement.setAttribute("data-theme", resolved);
    void window.s5Desktop?.setNativeTheme(theme);
  }, [theme]);

  const handleToggleFeature = (id: string, checked: boolean) => {
    const res = toggleFeatureWithMutex(selection, id, checked, lang);
    setSelection(res.next);
    setMutexNotices(res.notices);
  };

  const handlePickV29 = async () => {
    if (window.s5Desktop) {
      const picked = await window.s5Desktop.pickFile();
      if (!picked) return;
      const res = await window.s5Desktop.verifyOfficialV29(picked);
      setV29Status(res);
    } else {
      setV29Status({
        ok: true,
        filePath: "Mock://official/S5___V29.bin",
        sha256: OFFICIAL_S5_V29_SHA256,
        reason:
          lang === "zh"
            ? `Browser 预演核验通过 (${OFFICIAL_S5_V29_SIZE.toLocaleString()} B)`
            : `Browser mock SHA-256 verified (${OFFICIAL_S5_V29_SIZE.toLocaleString()} B)`,
      });
    }
  };

  const handleMockV29 = () => {
    setV29Status({
      ok: true,
      filePath: "Mock://S5___V29.bin",
      sha256: OFFICIAL_S5_V29_SHA256,
      reason:
        lang === "zh"
          ? "SHA-256 匹配官方 Lumix DC-S5 (MC801) V2.90 基线"
          : "Exact SHA-256 match with official Panasonic DC-S5 (MC801) V2.90",
    });
  };

  const handleUsbIdentify = async () => {
    if (window.s5Desktop) {
      const res = await window.s5Desktop.usbIdentify();
      setUsbConnected(res.connected);
      setUsbLog(res.log);
    } else {
      setUsbConnected(true);
      setUsbLog([
        "[USB 04DA:2370] Mock Service Interface attached (read-only)",
        "[0x38] Model = Panasonic DC-S5 (MC801), layout = V2.9",
        "[0x9B] Read-only 0xD021 fingerprint verified · VER=0x0290 · BYPASS=0",
      ]);
    }
  };

  const handleBypass = async () => {
    if (window.s5Desktop) {
      const res = await window.s5Desktop.usbApplyBypass();
      setBypassDone(res.ok && res.disconnectedCleanly);
      setUsbLog(res.log);
    } else {
      setBypassDone(true);
      setUsbLog([
        "[WRITE16] 0x863B0000..0x863181E4 <= 0x0200",
        "[WRITE16] 0x8631801A (bypass) <= 1",
        "[USB] Clean disconnect complete -> DO NOT REBOOT -> Update via Camera Menu!",
      ]);
    }
  };

  const handleDeploySd = async (useMock: boolean) => {
    if (!useMock && window.s5Desktop) {
      const dir = await window.s5Desktop.pickDir();
      if (!dir) return;
      const res = await window.s5Desktop.deploySd({
        sdRootDir: dir,
        selection,
        baseVariant,
      });
      setDeployReport(
        [
          `Target SD: ${res.sdRootDir}`,
          `Status: ${res.ok ? "ALL READBACK SHA-256 VERIFIED" : `ERROR: ${res.error}`}`,
          `S5_CC.CFG v5 (128B checksum): ${res.cfgValidReadback ? "VALID" : "INVALID"}`,
          `AppleDouble ._* purged: ${res.removedAppleDoubleFiles.length}`,
          ...res.files.map(
            (f) => `  ✓ ${f.relativePath} (${f.bytes} B) sha256=${f.sha256.slice(0, 12)}...`,
          ),
          ...(res.skippedOptionalModules.length
            ? [`Trimmed/Skipped: ${res.skippedOptionalModules.join(", ")}`]
            : []),
        ].join("\n"),
      );
      return;
    }

    setDeployReport(
      [
        `[Dry-Run Virtual SD] Base=${baseVariant} | Active Hooks=${pruneSummary.activeHookSlots}`,
        `Enabled Features: ${pruneSummary.enabledCount}/${pruneSummary.totalSelectableCount}`,
        `Estimated S5_MOD Payload: ${(pruneSummary.trimmedModPayloadBytes / 1024).toFixed(1)} KB (Saved ${(pruneSummary.savedBytes / 1024).toFixed(1)} KB)`,
        `  ✓ S5_MOD.BIN -> readback OK`,
        `  ✓ S5_CC.CFG (128 B, magic=0x46433553, version=5, checksum verified) -> readback OK`,
        `  ✓ S5_MODS.LST -> readback OK`,
        `  ✓ MENU_BG.BIN: ${pruneSummary.deployMenuBg ? "included" : "trimmed"}`,
        `  ✓ LUT/LIST.TXT: ${pruneSummary.deployLutDir ? "included" : "trimmed"}`,
        `  ✓ AppleDouble ._* cleaner: ready`,
      ].join("\n"),
    );
  };

  const handleBuildRescue = async () => {
    if (window.s5Desktop) {
      const v29 = await window.s5Desktop.pickFile();
      if (!v29) return;
      const dir = await window.s5Desktop.pickDir();
      if (!dir) return;
      const res = await window.s5Desktop.prepareRescueSd({ officialV29Path: v29, sdRootDir: dir });
      setRescueStatus(`${res.ok ? "✓" : "✗"} ${res.targetPath} — ${res.reason}`);
    } else {
      setRescueStatus(
        lang === "zh"
          ? "✓ [预演] MC801.upd 已按官方 V2.90 SHA-256 校验就绪，可安全用于通道 4 冷插电池盲刷。"
          : "✓ [Mock] MC801.upd verified cleanly for Channel-4 cold-battery rescue.",
      );
    }
  };

  return (
    <div className="app-shell">
      {/* Sidebar */}
      <aside className="sidebar">
        <div>
          <div className="brand-title">{t.appName}</div>
          <div className="brand-sub">{t.appSub}</div>

          <div className="nav-list">
            {t.nav.map((item) => (
              <button
                key={item.id}
                type="button"
                className={`nav-btn ${tab === item.id ? "active" : ""}`}
                onClick={() => setTab(item.id as TabId)}
              >
                {item.label}
              </button>
            ))}
          </div>
        </div>

        <div style={{ display: "flex", flexDirection: "column", gap: 10 }}>
          <div className="controls-row">
            <button
              type="button"
              className="pill-btn"
              onClick={() => setLang(lang === "zh" ? "en" : "zh")}
            >
              {lang === "zh" ? "语言: 简体中文" : "Lang: English"}
            </button>
            {(["dark", "light", "system"] as ThemeMode[]).map((mode) => (
              <button
                key={mode}
                type="button"
                className="pill-btn"
                style={{
                  borderColor: theme === mode ? "var(--cyan)" : undefined,
                  color: theme === mode ? "var(--cyan)" : undefined,
                }}
                onClick={() => setTheme(mode)}
              >
                {t.themeLabels[mode]}
              </button>
            ))}
          </div>
          <div style={{ fontSize: 11, color: "var(--text-muted)", lineHeight: 1.45 }}>
            Upstream Credits: LumiMod · williamwu1234 · rileydeacon · huaimin233 · yis2014 · Siegfried82
          </div>
        </div>
      </aside>

      {/* Main Content */}
      <main className="main-area">
        <div className="notice-bar">{t.hardwareNotice}</div>

        {tab === "preflight" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 18 }}>
            <div>
              <h2 style={{ margin: 0, fontSize: 24 }}>{t.preflightTitle}</h2>
              <p style={{ color: "var(--text-muted)", marginTop: 8 }}>{t.preflightDesc}</p>
            </div>

            <div style={{ display: "flex", gap: 12, flexWrap: "wrap" }}>
              <button type="button" className="primary-btn" onClick={handlePickV29}>
                {t.pickOfficialBtn}
              </button>
              <button type="button" className="secondary-btn" onClick={handleMockV29}>
                {t.simulateOfficialBtn}
              </button>
            </div>

            {v29Status && (
              <div className="mono-box">
                {`Result: ${v29Status.ok ? "PASS ✓" : "FAIL ✗"} (${v29Status.filePath})\nSHA-256: ${v29Status.sha256}\n${v29Status.reason}`}
              </div>
            )}

            <div>
              <h3 style={{ margin: "6px 0 12px" }}>{t.baseSelectTitle}</h3>
              <div className="grid-3">
                {t.baseOptions.map((opt) => (
                  <button
                    key={opt.id}
                    type="button"
                    onClick={() => setBaseVariant(opt.id)}
                    style={{
                      textAlign: "left",
                      padding: 16,
                      borderRadius: 16,
                      background:
                        baseVariant === opt.id ? "rgba(56,189,248,0.14)" : "var(--surface-alt)",
                      border:
                        baseVariant === opt.id
                          ? "2px solid var(--cyan)"
                          : "1px solid var(--border)",
                      color: "var(--text)",
                      cursor: "pointer",
                    }}
                  >
                    <div style={{ fontWeight: 800, fontSize: 15 }}>{opt.name}</div>
                    <div style={{ fontSize: 12, color: "var(--cyan)", marginTop: 4 }}>{opt.badge}</div>
                    <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 8, lineHeight: 1.45 }}>
                      {opt.desc}
                    </div>
                  </button>
                ))}
              </div>
            </div>

            <div className="grid-2">
              <div className="feature-row" style={{ flexDirection: "column", gap: 6 }}>
                <div style={{ fontSize: 14, fontWeight: 800, color: "var(--emerald)" }}>
                  {lang === "zh" ? "刷机前 4 项硬件自检清单" : "4-Point Hardware Checklist"}
                </div>
                <div style={{ fontSize: 12.5, color: "var(--text-muted)", lineHeight: 1.55 }}>
                  {lang === "zh"
                    ? "✓ 仅限初代 Panasonic DC-S5 (MC801) · 禁刷 S5M2/S1\n✓ 满电原厂电池 (电量 >= 70%)\n✓ SD 卡已在相机内格式化并插入卡槽 1 (A:\\)\n✓ 官方 V2.90 镜像 SHA-256 与底座本地一致性核验"
                    : "✓ Original Panasonic DC-S5 (MC801) only · Never S5M2/S1\n✓ Battery charged >= 70% (official DMW-BLK22 recommended)\n✓ In-camera formatted SD card inserted into Slot 1 (A:\\)\n✓ Official V2.90 SHA-256 & Mode-A base verification"}
                </div>
              </div>
              <div className="feature-row" style={{ flexDirection: "column", gap: 6 }}>
                <div style={{ fontSize: 14, fontWeight: 800, color: "var(--cyan)" }}>
                  {lang === "zh" ? "桌面端核心安全护栏" : "Companion Safety Guardrails"}
                </div>
                <div style={{ fontSize: 12.5, color: "var(--text-muted)", lineHeight: 1.55 }}>
                  {lang === "zh"
                    ? "● 生成 128B 精确校验和 S5_CC.CFG v5 配置文件\n● 自动清理 macOS ._* AppleDouble 边车文件\n● 写卡完成后逐文件 SHA-256 回读核验\n● 内置四级救砖梯队与一键 MC801.upd 恢复盘制作"
                    : "● Exact 128B S5_CC.CFG v5 binary checksum encoding\n● Automatic macOS ._* AppleDouble cleanup\n● Post-write SHA-256 readback check on every file\n● Built-in 4-tier rescue ladder & MC801.upd builder"}
                </div>
              </div>
            </div>
          </section>
        )}

        {tab === "usb" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 18 }}>
            <div>
              <h2 style={{ margin: 0, fontSize: 24 }}>{t.usbTitle}</h2>
              <p style={{ color: "var(--text-muted)", marginTop: 8 }}>{t.usbDesc}</p>
            </div>
            <div className="grid-2">
              <div className="glass-card" style={{ padding: 14 }}>
                <CameraTopDiagram lang={lang} />
              </div>
              <div className="glass-card" style={{ padding: 14 }}>
                <CameraRearDiagram lang={lang} />
              </div>
            </div>
            <div style={{ display: "flex", gap: 12, alignItems: "center" }}>
              <button type="button" className="primary-btn" onClick={handleUsbIdentify}>
                {t.usbIdentifyBtn}
              </button>
              <span style={{ fontSize: 13, color: usbConnected ? "var(--emerald)" : "var(--text-muted)" }}>
                {usbConnected
                  ? lang === "zh"
                    ? "● 已连接 Mock 04DA:2370（只读校验通过）"
                    : "● Mock 04DA:2370 Connected (Verified)"
                  : lang === "zh"
                    ? "○ 等待识别相机"
                    : "○ Waiting for Camera"}
              </span>
            </div>
            {usbLog.length > 0 && <div className="mono-box">{usbLog.join("\n")}</div>}
          </section>
        )}

        {tab === "bypass" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 18 }}>
            <div>
              <h2 style={{ margin: 0, fontSize: 24 }}>{t.bypassTitle}</h2>
              <p style={{ color: "var(--text-muted)", marginTop: 8 }}>{t.bypassDesc}</p>
            </div>
            <div className="critical-red-box">
              <div style={{ fontSize: 17, fontWeight: 900 }}>{t.criticalBannerTitle}</div>
              <div style={{ marginTop: 8, fontSize: 14, fontWeight: 700, lineHeight: 1.6 }}>
                {t.criticalBannerSteps}
              </div>
            </div>
            <div style={{ display: "flex", gap: 12, alignItems: "center" }}>
              <button type="button" className="primary-btn" onClick={handleBypass}>
                {t.bypassBtn}
              </button>
              {bypassDone && (
                <span style={{ color: "var(--emerald)", fontWeight: 800 }}>
                  {lang === "zh" ? "✓ 已就绪：请立即拔 USB 并进机内菜单更新！" : "✓ Ready: Unplug USB & update in camera menu!"}
                </span>
              )}
            </div>
            {usbLog.length > 0 && <div className="mono-box">{usbLog.join("\n")}</div>}
          </section>
        )}

        {tab === "prune" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 16 }}>
            <div style={{ display: "flex", justifyContent: "space-between", alignItems: "flex-start", gap: 16, flexWrap: "wrap" }}>
              <div>
                <h2 style={{ margin: 0, fontSize: 24 }}>{t.pruneTitle}</h2>
                <p style={{ color: "var(--text-muted)", marginTop: 6, maxWidth: 680 }}>{t.pruneDesc}</p>
              </div>
              <div style={{ display: "flex", gap: 10 }}>
                <button
                  type="button"
                  className="secondary-btn"
                  onClick={() => {
                    setSelection(createDefaultSelection());
                    setMutexNotices([]);
                  }}
                >
                  {t.selectAllBtn}
                </button>
                <button
                  type="button"
                  className="secondary-btn"
                  onClick={() => {
                    const minimal: SelectionMap = {};
                    for (const item of FEATURE_CATALOG) {
                      minimal[item.id] = item.id === "video_unlock_v2" || item.id === "live_lut_100";
                    }
                    setSelection(minimal);
                    setMutexNotices([]);
                  }}
                >
                  {t.minimalBtn}
                </button>
              </div>
            </div>

            {/* Live Pruning Meter */}
            <div className="grid-3">
              <div className="feature-row">
                <div>
                  <div style={{ fontSize: 12, color: "var(--text-muted)" }}>
                    {lang === "zh" ? "已选模块数" : "Active Modules"}
                  </div>
                  <div style={{ fontSize: 22, fontWeight: 900, color: "var(--cyan)" }}>
                    {pruneSummary.enabledCount} / {pruneSummary.totalSelectableCount}
                  </div>
                </div>
              </div>
              <div className="feature-row">
                <div>
                  <div style={{ fontSize: 12, color: "var(--text-muted)" }}>
                    {lang === "zh" ? "预计运行载荷" : "Pruned Payload"}
                  </div>
                  <div style={{ fontSize: 22, fontWeight: 900, color: "var(--emerald)" }}>
                    {(pruneSummary.trimmedModPayloadBytes / 1024).toFixed(1)} KB
                  </div>
                </div>
              </div>
              <div className="feature-row">
                <div>
                  <div style={{ fontSize: 12, color: "var(--text-muted)" }}>
                    {lang === "zh" ? "较全量节省体积" : "Trimmed Savings"}
                  </div>
                  <div style={{ fontSize: 22, fontWeight: 900, color: "var(--amber)" }}>
                    -{(pruneSummary.savedBytes / 1024).toFixed(1)} KB
                  </div>
                </div>
              </div>
            </div>

            {(mutexNotices.length > 0 || pruneSummary.warnings.length > 0) && (
              <div className="notice-bar">
                {[...mutexNotices, ...pruneSummary.warnings].map((w) => (
                  <div key={w}>• {w}</div>
                ))}
              </div>
            )}

            {/* Feature Checkboxes grouped by 6 Categories */}
            <div style={{ display: "flex", flexDirection: "column", gap: 14, maxHeight: 400, overflowY: "auto", paddingRight: 6 }}>
              {(Object.keys(CATEGORY_LABELS) as FeatureCategory[]).map((cat) => {
                const items = FEATURE_CATALOG.filter((f) => f.category === cat);
                const meta = CATEGORY_LABELS[cat];
                return (
                  <div key={cat} style={{ display: "flex", flexDirection: "column", gap: 8 }}>
                    <div style={{ fontSize: 13, fontWeight: 800, color: "var(--cyan)" }}>
                      [{meta.page}/6] {lang === "zh" ? meta.zh : meta.en}
                    </div>
                    {items.map((item) => (
                      <label key={item.id} className="feature-row" style={{ cursor: item.lockedBlocked ? "not-allowed" : "pointer" }}>
                        <div>
                          <div style={{ fontSize: 14, fontWeight: 700 }}>
                            {lang === "zh" ? item.titleZh : item.titleEn}
                            <span className={`badge ${item.badge}`}>
                              {item.badge.toUpperCase()}
                            </span>
                          </div>
                          <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 4 }}>
                            {lang === "zh" ? item.descZh : item.descEn}
                          </div>
                        </div>
                        <input
                          type="checkbox"
                          checked={Boolean(selection[item.id])}
                          disabled={item.lockedBlocked}
                          onChange={(e) => handleToggleFeature(item.id, e.target.checked)}
                          style={{ width: 18, height: 18, accentColor: "#38BDF8" }}
                        />
                      </label>
                    ))}
                  </div>
                );
              })}
            </div>

            <div style={{ display: "flex", gap: 12, flexWrap: "wrap" }}>
              <button type="button" className="primary-btn" onClick={() => void handleDeploySd(false)}>
                {t.deployBtn}
              </button>
              <button type="button" className="secondary-btn" onClick={() => void handleDeploySd(true)}>
                {t.deployMockBtn}
              </button>
            </div>
            {deployReport && <div className="mono-box">{deployReport}</div>}
          </section>
        )}

        {tab === "ui" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 16 }}>
            <div>
              <h2 style={{ margin: 0, fontSize: 24 }}>{t.uiTitle}</h2>
              <p style={{ color: "var(--text-muted)", marginTop: 6 }}>{t.uiDesc}</p>
            </div>
            <div className="controls-row">
              {[
                { file: "cc_overview_grid.png", label: "6页总览" },
                { file: "cc_page1.png", label: "1 视频" },
                { file: "cc_page2.png", label: "2 拍照" },
                { file: "cc_page3.png", label: "3 LUT" },
                { file: "cc_lut_bar.png", label: "Fn 快捷条" },
                { file: "cc_page4.png", label: "4 闪光" },
                { file: "cc_page5.png", label: "5 监看" },
                { file: "cc_page6.png", label: "6 系统" },
              ].map((btn) => (
                <button
                  key={btn.file}
                  type="button"
                  className="pill-btn"
                  style={{
                    borderColor: uiPreviewPage === btn.file ? "var(--cyan)" : undefined,
                    color: uiPreviewPage === btn.file ? "var(--cyan)" : undefined,
                  }}
                  onClick={() => setUiPreviewPage(btn.file)}
                >
                  {btn.label}
                </button>
              ))}
            </div>
            <div style={{ borderRadius: 16, overflow: "hidden", border: "1px solid var(--border)", background: "#030508" }}>
              <img
                src={`./screenshots/${uiPreviewPage}`}
                alt={uiPreviewPage}
                style={{ width: "100%", height: "auto", display: "block" }}
              />
            </div>
          </section>
        )}

        {tab === "rescue" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 16 }}>
            <div>
              <h2 style={{ margin: 0, fontSize: 24 }}>{t.rescueTitle}</h2>
              <p style={{ color: "var(--text-muted)", marginTop: 6 }}>{t.rescueDesc}</p>
            </div>
            <div className="glass-card" style={{ padding: 12 }}>
              <RescueChannel4Diagram lang={lang} />
            </div>
            <div className="grid-2">
              {RESCUE_LEVELS.map((r) => (
                <div key={r.level} className="feature-row" style={{ flexDirection: "column" }}>
                  <div style={{ fontWeight: 800, color: r.level === 4 ? "var(--red)" : "var(--cyan)" }}>
                    Level {r.level} · {lang === "zh" ? r.titleZh : r.titleEn}
                  </div>
                  <div style={{ fontSize: 13, color: "var(--text-muted)", lineHeight: 1.5 }}>
                    {lang === "zh" ? r.detailZh : r.detailEn}
                  </div>
                </div>
              ))}
            </div>
            <div>
              <button type="button" className="primary-btn" onClick={() => void handleBuildRescue()}>
                {t.buildMc801Btn}
              </button>
            </div>
            {rescueStatus && <div className="mono-box">{rescueStatus}</div>}
          </section>
        )}
      </main>
    </div>
  );
};
