import React, { useEffect, useMemo, useState } from "react";
import {
  AlertTriangle,
  Aperture,
  CheckCircle2,
  Cpu,
  Download,
  ExternalLink,
  FlaskConical,
  Github,
  HardDrive,
  HeartHandshake,
  Info,
  Laptop,
  LifeBuoy,
  Lock,
  Monitor,
  Moon,
  RefreshCw,
  ShieldAlert,
  ShieldCheck,
  SlidersHorizontal,
  Sun,
  Unlock,
  Usb,
} from "lucide-react";
import {
  CATEGORY_LABELS,
  FEATURE_CATALOG,
  createDefaultSelection,
  disableAllExperimental,
  evaluateSelection,
  toggleFeatureWithMutex,
  type FeatureCategory,
  type SelectionMap,
} from "../core/moduleCatalog";
import {
  APP_VERSION,
  AUTHOR_GITHUB_NAME,
  AUTHOR_GITHUB_URL,
  COMMUNITY_CONTRIBUTORS,
  OFFICIAL_S5_V29_DOWNLOAD_URL,
  OFFICIAL_S5_V29_INFO_URL,
  OFFICIAL_S5_V29_SHA256,
  PROJECT_RELEASES_URL,
  PROJECT_REPO_SLUG,
  PROJECT_REPO_URL,
  RESCUE_LEVELS,
  TECH_EXCLUSIONS,
  UPSTREAM_CREDITS,
} from "../core/constants";
import { checkGithubReleaseUpdate, type ReleaseCheckResult } from "../core/releaseChecker";
import type { BaseFirmwareId, BundledBaseInfo, DeployResult, EjectResult } from "../core/sdDeployer";
import {
  LUMIX_SVC_PID,
  LUMIX_VID,
  WebUsbS5Session,
  type WebUsbDeviceLike,
} from "../core/webUsbS5";
import { MockCameraBridge } from "../core/usbBridge";
import {
  CameraFrontStudioCard,
  LumixButtonGuide,
  RescueStepsStrip,
} from "./components/CameraDiagrams";
import { UI_TEXT, type Lang } from "./i18n";

type TabId = "step1_base" | "step2_mod" | "experimental" | "ui" | "rescue" | "tech" | "about";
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
      listBundledBases: () => Promise<BundledBaseInfo[]>;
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
        error?: string;
      }>;
      usbApplyBypass: () => Promise<{
        ok: boolean;
        mode: "mock" | "live";
        ramVersionAfterHex: string;
        bypassFlagAfter: number;
        disconnectedCleanly: boolean;
        log: string[];
        error?: string;
      }>;
      writeBaseSd: (args: { sdRootDir: string; baseId: BaseFirmwareId }) => Promise<DeployResult>;
      deploySd: (args: {
        sdRootDir: string;
        selection: SelectionMap;
        baseVariant: BaseVariant;
      }) => Promise<DeployResult>;
      ejectSd: (sdRootDir: string) => Promise<EjectResult>;
      prepareRescueSd: (args: { officialV29Path: string; sdRootDir: string }) => Promise<{
        ok: boolean;
        targetPath: string;
        bytes: number;
        sha256: string;
        reason: string;
      }>;
      setNativeTheme: (mode: ThemeMode) => Promise<boolean>;
      openExternalUrl: (url: string) => Promise<boolean>;
      checkGithubUpdate: () => Promise<ReleaseCheckResult>;
    };
  }
}

const VALID_TABS: readonly TabId[] = [
  "step1_base",
  "step2_mod",
  "experimental",
  "ui",
  "rescue",
  "tech",
  "about",
];

type NavigatorWithUsb = Navigator & {
  usb?: {
    getDevices(): Promise<WebUsbDeviceLike[]>;
    requestDevice(opts: { filters: { vendorId: number; productId: number }[] }): Promise<WebUsbDeviceLike>;
  };
};

async function acquireWebUsbDevice(): Promise<WebUsbDeviceLike | null> {
  const nav = typeof navigator !== "undefined" ? (navigator as NavigatorWithUsb) : undefined;
  if (!nav?.usb) return null;
  const existing = await nav.usb.getDevices();
  const match = existing.find((d) => d.vendorId === LUMIX_VID && d.productId === LUMIX_SVC_PID);
  if (match) return match;
  return nav.usb.requestDevice({
    filters: [{ vendorId: LUMIX_VID, productId: LUMIX_SVC_PID }],
  });
}

function formatDeploySummary(res: DeployResult, lang: Lang): string {
  const lines = [
    `${lang === "zh" ? "目标存储卡" : "Target SD"}: ${res.sdRootDir}`,
    `${lang === "zh" ? "SHA-256 写入校验" : "SHA-256 Verify"}: ${res.ok ? "PASS ✓" : `ERROR: ${res.error ?? "verify failed"}`}`,
    `${lang === "zh" ? "已清理隐藏垃圾文件" : "Purged ._* sidecars"}: ${res.removedAppleDoubleFiles.length}`,
    ...res.files.map((f) => `  ✓ ${f.relativePath} (${(f.bytes / 1024).toFixed(1)} KB)`),
    `${lang === "zh" ? "SD 卡弹出状态" : "SD Auto-Eject"}: ${res.eject.ejected ? "✓ " : "ℹ "}${res.eject.message}`,
  ];
  return lines.join("\n");
}

const AppleSwitch: React.FC<{
  readonly checked: boolean;
  readonly disabled?: boolean;
  readonly experimental?: boolean;
  readonly label: string;
  readonly onChange: (next: boolean) => void;
}> = ({ checked, disabled, experimental, label, onChange }) => (
  <button
    type="button"
    role="switch"
    aria-label={label}
    aria-checked={checked}
    disabled={disabled}
    className={`apple-switch ${experimental ? "exp-switch" : ""}`}
    onClick={() => {
      if (!disabled) onChange(!checked);
    }}
  >
    <span className="apple-switch-thumb" />
  </button>
);

export const App: React.FC = () => {
  const initialParams = typeof window !== "undefined" ? new URLSearchParams(window.location.search) : null;
  const initTabRaw = initialParams?.get("tab");
  const initThemeRaw = initialParams?.get("theme");
  const [lang, setLang] = useState<Lang>("zh");
  const [theme, setTheme] = useState<ThemeMode>(
    initThemeRaw === "light" || initThemeRaw === "dark" || initThemeRaw === "system" ? initThemeRaw : "dark",
  );
  const [tab, setTab] = useState<TabId>(
    initTabRaw && (VALID_TABS as readonly string[]).includes(initTabRaw) ? (initTabRaw as TabId) : "step1_base",
  );

  // Step 1: Base selection, base SD write, USB Service Mode & Confirmation gate for Step 2
  const [selectedBase, setSelectedBase] = useState<BaseFirmwareId>("stock_ecdsa");
  const [bundledBases, setBundledBases] = useState<BundledBaseInfo[]>([]);
  const [baseWriteBusy, setBaseWriteBusy] = useState(false);
  const [baseWriteReport, setBaseWriteReport] = useState<string>("");
  const [baseStepConfirmed, setBaseStepConfirmed] = useState<boolean>(false);

  const [usbLog, setUsbLog] = useState<string[]>([]);
  const [usbConnected, setUsbConnected] = useState(false);
  const [usbDemoMode, setUsbDemoMode] = useState(false);
  const [bypassDone, setBypassDone] = useState(false);
  const [usbBusy, setUsbBusy] = useState(false);
  const [usbHint, setUsbHint] = useState<string>("");

  // Step 2: Mod customization & SD write
  const [selection, setSelection] = useState<SelectionMap>(() => createDefaultSelection());
  const [expAcknowledged, setExpAcknowledged] = useState<boolean>(false);
  const [showDisclaimerModal, setShowDisclaimerModal] = useState<boolean>(false);
  const [mutexNotices, setMutexNotices] = useState<string[]>([]);
  const [modWriteBusy, setModWriteBusy] = useState(false);
  const [deployReport, setDeployReport] = useState<string>("");
  const [uiPreviewPage, setUiPreviewPage] = useState<string>("cc_overview_grid.png");
  const [rescueStatus, setRescueStatus] = useState<string>("");
  const [checkingUpdate, setCheckingUpdate] = useState<boolean>(false);
  const [updateResult, setUpdateResult] = useState<ReleaseCheckResult | null>(null);

  const t = UI_TEXT[lang];
  const pruneSummary = useMemo(() => evaluateSelection(selection, lang), [selection, lang]);
  const expItems = useMemo(() => FEATURE_CATALOG.filter((f) => f.category === "experimental"), []);
  const activeExpCount = useMemo(
    () => expItems.filter((item) => Boolean(selection[item.id])).length,
    [expItems, selection],
  );
  const stableCategories = useMemo(
    () => (Object.keys(CATEGORY_LABELS) as FeatureCategory[]).filter((cat) => cat !== "experimental"),
    [],
  );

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

  useEffect(() => {
    void window.s5Desktop?.listBundledBases().then((list) => setBundledBases(list)).catch(() => {});
    void window.s5Desktop?.getUsbGuidance().then((g) => setUsbHint(g.driverReadyHint)).catch(() => {});
  }, []);

  const openOfficialUrl = (url: string) => {
    if (window.s5Desktop?.openExternalUrl) {
      void window.s5Desktop.openExternalUrl(url);
    } else if (typeof window !== "undefined") {
      window.open(url, "_blank", "noopener,noreferrer");
    }
  };

  const handleToggleFeature = (id: string, checked: boolean) => {
    const res = toggleFeatureWithMutex(selection, id, checked, lang);
    setSelection(res.next);
    setMutexNotices(res.notices);
  };

  const handleDisableAllExp = () => {
    setSelection((prev) => disableAllExperimental(prev));
    setMutexNotices([
      lang === "zh"
        ? "已安全关闭全部第 7 页实验性功能，稳健功能保持不变。"
        : "Safely disabled all Page 7 experimental toggles; stable features remain active.",
    ]);
  };

  const handleWriteBaseSd = async () => {
    if (!window.s5Desktop) {
      setBaseWriteReport(
        lang === "zh"
          ? `[预览] 已模拟写入内置底座 (${selectedBase === "stock_ecdsa" ? "S5___V30_stock_ecdsa.bin" : "S5___V30.bin"}) 并自动弹出 SD 卡。`
          : `[Preview] Simulated writing built-in base (${selectedBase}) and auto-ejecting SD card.`,
      );
      return;
    }
    const dir = await window.s5Desktop.pickDir();
    if (!dir) return;
    setBaseWriteBusy(true);
    try {
      const res = await window.s5Desktop.writeBaseSd({ sdRootDir: dir, baseId: selectedBase });
      setBaseWriteReport(formatDeploySummary(res, lang));
    } finally {
      setBaseWriteBusy(false);
    }
  };

  const handleUsbIdentify = async (forceDemo = false) => {
    if (forceDemo) {
      setUsbDemoMode(true);
      const mock = new MockCameraBridge();
      const res = await mock.identify();
      setUsbConnected(true);
      setUsbLog(res.log);
      return;
    }

    setUsbDemoMode(false);
    setUsbBusy(true);
    try {
      // Primary: built-in Electron/Chromium WebUSB (zero Python/pyusb deps)
      try {
        const dev = await acquireWebUsbDevice();
        if (dev) {
          const sess = new WebUsbS5Session(dev);
          await sess.open();
          try {
            const info = await sess.inspect();
            setUsbConnected(info.connected);
            setUsbLog(info.log);
            return;
          } finally {
            await sess.close();
          }
        }
      } catch (webErr) {
        // Ignore if user dismissed WebUSB or WebUSB isn't bound on Windows; fallback to IPC s5svc.py
        const msg = webErr instanceof Error ? webErr.message : String(webErr);
        if (window.s5Desktop) {
          const ipcRes = await window.s5Desktop.usbIdentify();
          setUsbConnected(ipcRes.connected);
          setUsbLog([`[WebUSB 回退] ${msg}`, ...ipcRes.log]);
          return;
        }
        setUsbConnected(false);
        setUsbLog([`[WebUSB ERROR] ${msg}`]);
        return;
      }

      if (window.s5Desktop) {
        const res = await window.s5Desktop.usbIdentify();
        setUsbConnected(res.connected);
        setUsbLog(res.log);
      } else {
        setUsbConnected(false);
        setUsbLog([
          lang === "zh"
            ? "[USB] 当前浏览器无 WebUSB 权限或未连接相机。可点右侧「无真机：模拟演示模式」预览流程。"
            : "[USB] WebUSB unavailable or no camera detected. Use Demo Mode button to preview.",
        ]);
      }
    } finally {
      setUsbBusy(false);
    }
  };

  const handleBypass = async () => {
    if (usbDemoMode) {
      const mock = new MockCameraBridge();
      const res = await mock.applyBypassAndDisconnect();
      setBypassDone(res.ok);
      setUsbLog(res.log);
      return;
    }

    setUsbBusy(true);
    try {
      try {
        const dev = await acquireWebUsbDevice();
        if (dev) {
          const sess = new WebUsbS5Session(dev);
          await sess.open();
          try {
            const out = await sess.applyBypass(0x0200);
            setUsbConnected(true);
            setBypassDone(out.ok && out.disconnectedCleanly);
            setUsbLog(out.log);
            return;
          } finally {
            await sess.close();
          }
        }
      } catch (webErr) {
        const msg = webErr instanceof Error ? webErr.message : String(webErr);
        if (window.s5Desktop) {
          const ipcRes = await window.s5Desktop.usbApplyBypass();
          setBypassDone(ipcRes.ok && ipcRes.disconnectedCleanly);
          setUsbLog([`[WebUSB 回退] ${msg}`, ...ipcRes.log]);
          return;
        }
        setBypassDone(false);
        setUsbLog([`[USB ERROR] ${msg}`]);
        return;
      }

      if (window.s5Desktop) {
        const res = await window.s5Desktop.usbApplyBypass();
        setBypassDone(res.ok && res.disconnectedCleanly);
        setUsbLog(res.log);
      } else {
        setBypassDone(false);
        setUsbLog([
          lang === "zh"
            ? "[USB ERROR] 未检测到真实 04DA:2370 相机，拒绝假装写入。"
            : "[USB ERROR] No real 04DA:2370 camera connected.",
        ]);
      }
    } finally {
      setUsbBusy(false);
    }
  };

  const handleDeploySd = async (useMock: boolean) => {
    if (!useMock && window.s5Desktop) {
      const dir = await window.s5Desktop.pickDir();
      if (!dir) return;
      setModWriteBusy(true);
      try {
        // Step 2 strictly deploys S5_MOD.BIN + config (base is flashed in Step 1!)
        const res = await window.s5Desktop.deploySd({
          sdRootDir: dir,
          selection,
          baseVariant: "mod_only",
        });
        setDeployReport(formatDeploySummary(res, lang));
      } finally {
        setModWriteBusy(false);
      }
      return;
    }

    setDeployReport(
      [
        `[${lang === "zh" ? "虚拟写卡预演" : "Mock SD Write"}] ${lang === "zh" ? "已选功能" : "Active"}: ${pruneSummary.enabledCount}/${pruneSummary.totalSelectableCount} | ${lang === "zh" ? "实验功能" : "Experimental"}: ${activeExpCount}/3`,
        `  ✓ S5_MOD.BIN (${(pruneSummary.trimmedModPayloadBytes / 1024).toFixed(1)} KB) -> verified`,
        `  ✓ S5_CC.CFG (128 B v5) -> verified`,
        `  ✓ ${lang === "zh" ? "已清理 macOS ._* 文件并触发 SD 卡自动安全弹出" : "Cleaned ._* files & triggered SD auto-eject"}`,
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
          ? "✓ [预演] 官方 V2.90 急救文件 MC801.upd 已就绪，可安全用于冷插电池恢复。"
          : "✓ [Mock] Official MC801.upd recovery card verified.",
      );
    }
  };

  const handleCheckUpdate = async () => {
    setCheckingUpdate(true);
    try {
      const res = window.s5Desktop?.checkGithubUpdate
        ? await window.s5Desktop.checkGithubUpdate()
        : await checkGithubReleaseUpdate(
            PROJECT_REPO_SLUG,
            APP_VERSION,
            typeof navigator !== "undefined" && /Win/i.test(navigator.userAgent) ? "win32" : "darwin",
          );
      setUpdateResult(res);
    } finally {
      setCheckingUpdate(false);
    }
  };

  const renderNavIcon = (id: string) => {
    switch (id) {
      case "step1_base":
        return <HardDrive size={16} />;
      case "step2_mod":
        return <SlidersHorizontal size={16} />;
      case "experimental":
        return <FlaskConical size={16} />;
      case "ui":
        return <Monitor size={16} />;
      case "rescue":
        return <LifeBuoy size={16} />;
      case "tech":
        return <Cpu size={16} />;
      default:
        return <Info size={16} />;
    }
  };

  return (
    <div className="app-shell">
      <div className="drag-strip" />

      <aside className="sidebar">
        <div>
          <div className="brand-lockup">
            <div className="brand-mark">
              <Aperture size={21} strokeWidth={2.2} />
            </div>
            <div>
              <div className="brand-title">
                <span>{t.appName}</span>
                <span className="brand-cn">{t.appCnName}</span>
              </div>
            </div>
          </div>
          <div className="brand-sub">{t.appSub}</div>

          <nav className="nav-list" aria-label="Navigation">
            {t.nav.map((item) => (
              <button
                key={item.id}
                type="button"
                className={`nav-btn ${tab === item.id ? "active" : ""} ${
                  item.id === "experimental" ? "exp-item" : item.id === "tech" ? "tech-item" : ""
                }`}
                onClick={() => setTab(item.id as TabId)}
              >
                <span className="nav-btn-left">
                  {renderNavIcon(item.id)}
                  <span>{item.label}</span>
                </span>
                {item.id === "step1_base" && baseStepConfirmed && (
                  <span className="nav-pill-count" style={{ color: "var(--emerald)" }}>✓</span>
                )}
                {item.id === "step2_mod" && !baseStepConfirmed && (
                  <Lock size={13} color="var(--amber)" />
                )}
                {item.id === "experimental" && (
                  <span className={`nav-pill-count ${activeExpCount > 0 ? "hot" : ""}`}>
                    {activeExpCount}/3
                  </span>
                )}
              </button>
            ))}
          </nav>
        </div>

        <div style={{ display: "flex", flexDirection: "column", gap: 9 }}>
          <div className="controls-row" style={{ justifyContent: "space-between" }}>
            <div className="segmented" role="group" aria-label="Language">
              {(["zh", "en"] as Lang[]).map((l) => (
                <button
                  key={l}
                  type="button"
                  className={`seg-btn ${lang === l ? "active" : ""}`}
                  onClick={() => setLang(l)}
                >
                  {l === "zh" ? "中文" : "EN"}
                </button>
              ))}
            </div>
            <div className="segmented" role="group" aria-label="Theme">
              {(["dark", "light", "system"] as ThemeMode[]).map((mode) => (
                <button
                  key={mode}
                  type="button"
                  className={`seg-btn ${theme === mode ? "active" : ""}`}
                  onClick={() => setTheme(mode)}
                >
                  {mode === "dark" ? <Moon size={11} /> : mode === "light" ? <Sun size={11} /> : <Laptop size={11} />}
                  {t.themeLabels[mode]}
                </button>
              ))}
            </div>
          </div>
          <button
            type="button"
            className="secondary-btn"
            style={{ width: "100%", justifyContent: "center", padding: "7px 10px", fontSize: 11.5 }}
            onClick={() => setShowDisclaimerModal(true)}
          >
            <AlertTriangle size={13} color="var(--amber)" />
            {t.readDisclaimerBtn}
          </button>
        </div>
      </aside>

      <main className="main-area">
        <div className="disclaimer-strip">
          <div className="disclaimer-left">
            <AlertTriangle size={16} color="var(--amber)" style={{ flexShrink: 0 }} />
            <span>{t.hardwareNotice}</span>
          </div>
          <button
            type="button"
            className="pill-btn"
            style={{ flexShrink: 0 }}
            onClick={() => setShowDisclaimerModal(true)}
          >
            {t.readDisclaimerBtn}
          </button>
        </div>

        {tab === "step1_base" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 18 }}>
            <div>
              <h2 style={{ margin: 0, fontSize: 23 }}>{t.step1Title}</h2>
              <p style={{ color: "var(--text-muted)", marginTop: 6, marginBottom: 0 }}>{t.step1Desc}</p>
            </div>

            <CameraFrontStudioCard lang={lang} onGoUsb={() => setTab("step1_base")} />

            <div>
              <h3 style={{ margin: "2px 0 10px", fontSize: 15.5 }}>{t.baseSelectTitle}</h3>
              <div className="grid-2">
                {t.baseOptions.map((opt) => {
                  const info = bundledBases.find((b) => b.id === opt.id);
                  const sizeMb = info && info.bytes > 0 ? `${(info.bytes / (1024 * 1024)).toFixed(1)} MB` : "~86.1 MB";
                  return (
                    <button
                      key={opt.id}
                      type="button"
                      className={`option-card ${selectedBase === opt.id ? "selected" : ""}`}
                      onClick={() => setSelectedBase(opt.id)}
                    >
                      <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", gap: 8 }}>
                        <span style={{ fontWeight: 800, fontSize: 14.5 }}>{opt.name}</span>
                        <span className={`badge ${info?.available !== false ? "stable" : "warning"}`}>
                          {info?.available !== false ? `已内置 · ${sizeMb}` : opt.filename}
                        </span>
                      </div>
                      <div style={{ fontSize: 11.5, color: "var(--amber)", fontWeight: 700, marginTop: 5 }}>
                        {opt.badge} ({opt.filename})
                      </div>
                      <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 7, lineHeight: 1.45 }}>
                        {opt.desc}
                      </div>
                      {info?.sha256 && (
                        <div style={{ fontSize: 11, color: "var(--text-muted)", marginTop: 6, fontFamily: "monospace" }}>
                          SHA-256: {info.sha256.slice(0, 16)}...
                        </div>
                      )}
                    </button>
                  );
                })}
              </div>
              <div style={{ display: "flex", gap: 10, marginTop: 12, flexWrap: "wrap", alignItems: "center" }}>
                <button
                  type="button"
                  className="primary-btn"
                  disabled={baseWriteBusy}
                  onClick={() => void handleWriteBaseSd()}
                >
                  <HardDrive size={15} />
                  {baseWriteBusy ? (lang === "zh" ? "正在写入底座并校验..." : "Writing base...") : t.writeBaseBtn}
                </button>
                <span style={{ fontSize: 12, color: "var(--text-muted)" }}>
                  {lang === "zh"
                    ? "提示：本步仅向 SD 卡写入底座 .bin（不放 Mod），写完后自动安全弹出。"
                    : "Tip: Writes only the base .bin to SD card (without Mod yet), then auto-ejects."}
                </span>
              </div>
              {baseWriteReport && <div className="mono-box" style={{ marginTop: 10 }}>{baseWriteReport}</div>}
            </div>

            <div style={{ borderTop: "1px solid var(--border)", paddingTop: 14, display: "flex", flexDirection: "column", gap: 12 }}>
              <div>
                <h3 style={{ margin: 0, fontSize: 16 }}>{t.step1UsbTitle}</h3>
                <p style={{ color: "var(--text-muted)", marginTop: 5, marginBottom: 0, fontSize: 13 }}>{t.step1UsbDesc}</p>
                {usbHint && (
                  <div style={{ fontSize: 12, color: "var(--cyan)", marginTop: 5 }}>
                    {usbHint}
                  </div>
                )}
              </div>

              <LumixButtonGuide lang={lang} active={tab === "step1_base"}>
                <div style={{ display: "flex", gap: 10, alignItems: "center", flexWrap: "wrap" }}>
                  <button
                    type="button"
                    className="primary-btn"
                    disabled={usbBusy}
                    onClick={() => void handleUsbIdentify(false)}
                  >
                    <Usb size={15} />
                    {t.usbIdentifyBtn}
                  </button>
                  <button
                    type="button"
                    className="primary-btn"
                    disabled={usbBusy}
                    onClick={() => void handleBypass()}
                  >
                    <Unlock size={15} />
                    {t.bypassBtn}
                  </button>
                  <button
                    type="button"
                    className="secondary-btn"
                    disabled={usbBusy}
                    onClick={() => void handleUsbIdentify(true)}
                  >
                    {t.usbDemoBtn}
                  </button>
                  <span
                    style={{
                      fontSize: 12.5,
                      color: bypassDone ? "var(--emerald)" : usbConnected ? "var(--cyan)" : "var(--text-muted)",
                      fontWeight: 700,
                    }}
                  >
                    {usbDemoMode
                      ? lang === "zh" ? "● 离线演示模式" : "● Demo Mode"
                      : bypassDone
                        ? lang === "zh" ? "● 已解锁更新菜单（勿关机）" : "● Bypass Applied"
                        : usbConnected
                          ? lang === "zh" ? "● 实机已识别" : "● Live Camera Detected"
                          : lang === "zh" ? "○ 等待连接实机" : "○ Waiting for Camera"}
                  </span>
                </div>
              </LumixButtonGuide>

              {usbLog.length > 0 && <div className="mono-box">{usbLog.join("\n")}</div>}
            </div>

            <div className="critical-red-box">
              <div style={{ fontSize: 16, fontWeight: 900, color: "var(--red)" }}>{t.criticalBannerTitle}</div>
              <div style={{ marginTop: 8, fontSize: 13, fontWeight: 700, lineHeight: 1.65 }}>
                {t.criticalBannerSteps}
              </div>
              <div style={{ marginTop: 12, display: "flex", gap: 12, alignItems: "center", flexWrap: "wrap" }}>
                <button
                  type="button"
                  className="primary-btn"
                  onClick={() => {
                    setBaseStepConfirmed(true);
                    setTab("step2_mod");
                  }}
                >
                  <CheckCircle2 size={15} />
                  {t.confirmBaseBtn}
                </button>
              </div>
            </div>

            <div className="grid-2">
              <div className="feature-row" style={{ flexDirection: "column", gap: 6 }}>
                <div style={{ fontSize: 13.5, fontWeight: 800, color: "var(--emerald)" }}>
                  {t.checklistTitle}
                </div>
                <div style={{ fontSize: 12, color: "var(--text-muted)", lineHeight: 1.55, whiteSpace: "pre-line" }}>
                  {t.checklistBody}
                </div>
              </div>
              <div className="feature-row" style={{ flexDirection: "column", gap: 6 }}>
                <div style={{ fontSize: 13.5, fontWeight: 800, color: "var(--cyan)" }}>
                  {t.guardrailsTitle}
                </div>
                <div style={{ fontSize: 12, color: "var(--text-muted)", lineHeight: 1.55, whiteSpace: "pre-line" }}>
                  {t.guardrailsBody}
                </div>
              </div>
            </div>
          </section>
        )}

        {tab === "step2_mod" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 16 }}>
            {!baseStepConfirmed && (
              <div className="critical-red-box">
                <div style={{ display: "flex", alignItems: "center", gap: 8, fontSize: 16, fontWeight: 900, color: "var(--amber)" }}>
                  <Lock size={17} />
                  {t.step2GuardTitle}
                </div>
                <div style={{ fontSize: 13, marginTop: 6, lineHeight: 1.55 }}>{t.step2GuardDesc}</div>
                <div style={{ display: "flex", gap: 10, marginTop: 12, flexWrap: "wrap" }}>
                  <button type="button" className="primary-btn" onClick={() => setTab("step1_base")}>
                    {t.step2BackTo1Btn}
                  </button>
                  <button
                    type="button"
                    className="secondary-btn"
                    onClick={() => setBaseStepConfirmed(true)}
                  >
                    {t.step2SkipConfirmBtn}
                  </button>
                </div>
              </div>
            )}

            <div style={{ display: "flex", justifyContent: "space-between", alignItems: "flex-start", gap: 16, flexWrap: "wrap" }}>
              <div>
                <h2 style={{ margin: 0, fontSize: 23 }}>{t.step2Title}</h2>
                <p style={{ color: "var(--text-muted)", marginTop: 6, marginBottom: 0, maxWidth: 660 }}>{t.step2Desc}</p>
              </div>
              <div style={{ display: "flex", gap: 10 }}>
                <button
                  type="button"
                  className="secondary-btn"
                  onClick={() => {
                    setSelection((prev) => {
                      const next = createDefaultSelection();
                      for (const item of expItems) next[item.id] = Boolean(prev[item.id]);
                      return next;
                    });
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

            <div className="grid-3">
              <div className="feature-row">
                <div>
                  <div style={{ fontSize: 12, color: "var(--text-muted)" }}>
                    {lang === "zh" ? "已启用功能项" : "Enabled Features"}
                  </div>
                  <div style={{ fontSize: 22, fontWeight: 900, color: "var(--cyan)" }}>
                    {pruneSummary.enabledCount} / {pruneSummary.totalSelectableCount}
                  </div>
                </div>
              </div>
              <div className="feature-row">
                <div>
                  <div style={{ fontSize: 12, color: "var(--text-muted)" }}>
                    {lang === "zh" ? "SD 插件体积" : "SD Plugin Size"}
                  </div>
                  <div style={{ fontSize: 22, fontWeight: 900, color: "var(--emerald)" }}>
                    {(pruneSummary.trimmedModPayloadBytes / 1024).toFixed(1)} KB
                  </div>
                </div>
              </div>
              <div className="feature-row">
                <div>
                  <div style={{ fontSize: 12, color: "var(--text-muted)" }}>
                    {lang === "zh" ? "第 7 页实验开关" : "Experimental Page 7"}
                  </div>
                  <div style={{ fontSize: 22, fontWeight: 900, color: activeExpCount > 0 ? "var(--red)" : "var(--amber)" }}>
                    {activeExpCount} / {expItems.length}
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

            <div style={{ display: "flex", flexDirection: "column", gap: 14, maxHeight: 410, overflowY: "auto", paddingRight: 6 }}>
              {stableCategories.map((cat) => {
                const items = FEATURE_CATALOG.filter((f) => f.category === cat && !f.lockedBlocked);
                const meta = CATEGORY_LABELS[cat];
                return (
                  <div key={cat} style={{ display: "flex", flexDirection: "column", gap: 7 }}>
                    <div style={{ fontSize: 12.5, fontWeight: 800, color: "var(--cyan)" }}>
                      [{meta.page}/7] {lang === "zh" ? meta.zh : meta.en}
                    </div>
                    <div className="inset-group">
                      {items.map((item) => (
                        <div key={item.id} className="inset-row">
                          <div style={{ minWidth: 0 }}>
                            <div style={{ fontSize: 13.5, fontWeight: 700 }}>
                              {lang === "zh" ? item.titleZh : item.titleEn}
                              <span className={`badge ${item.badge}`}>
                                {item.badge === "warning" ? (lang === "zh" ? "注意互斥" : "NOTE") : (lang === "zh" ? "稳健" : "STABLE")}
                              </span>
                            </div>
                            <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 3 }}>
                              {lang === "zh" ? item.descZh : item.descEn}
                            </div>
                          </div>
                          <AppleSwitch
                            label={lang === "zh" ? item.titleZh : item.titleEn}
                            checked={Boolean(selection[item.id])}
                            onChange={(next) => handleToggleFeature(item.id, next)}
                          />
                        </div>
                      ))}
                    </div>
                  </div>
                );
              })}
            </div>

            <div style={{ display: "flex", gap: 12, flexWrap: "wrap", alignItems: "center" }}>
              <button
                type="button"
                className="primary-btn"
                disabled={!baseStepConfirmed || modWriteBusy}
                onClick={() => void handleDeploySd(false)}
              >
                <ShieldCheck size={15} />
                {modWriteBusy ? (lang === "zh" ? "写入并校验中..." : "Deploying...") : t.deployBtn}
              </button>
              <button type="button" className="secondary-btn" onClick={() => void handleDeploySd(true)}>
                {t.deployMockBtn}
              </button>
            </div>
            {deployReport && <div className="mono-box">{deployReport}</div>}
          </section>
        )}

        {tab === "experimental" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 18 }}>
            <div style={{ display: "flex", justifyContent: "space-between", alignItems: "flex-start", gap: 14, flexWrap: "wrap" }}>
              <div>
                <h2 style={{ margin: 0, fontSize: 23, display: "flex", alignItems: "center", gap: 9 }}>
                  <FlaskConical size={21} color="var(--amber)" />
                  {t.expTitle}
                </h2>
                <p style={{ color: "var(--text-muted)", marginTop: 6, marginBottom: 0, maxWidth: 680 }}>{t.expDesc}</p>
              </div>
              <button type="button" className="danger-btn" onClick={handleDisableAllExp}>
                <ShieldAlert size={15} />
                {t.expDisableAllBtn}
              </button>
            </div>

            <div className="critical-red-box">
              <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", gap: 14, flexWrap: "wrap" }}>
                <div>
                  <div style={{ fontSize: 15.5, fontWeight: 900, color: "var(--red)" }}>
                    {lang === "zh"
                      ? "实验性功能免责声明：未完成全量实机标定，请谨慎启用！"
                      : "Experimental Disclaimer: Uncalibrated on Full Hardware — Use with Caution!"}
                  </div>
                  <div style={{ fontSize: 12.5, marginTop: 4, lineHeight: 1.55 }}>
                    {lang === "zh"
                      ? "若出现对焦拉风箱或无线不稳定，请在相机「控制中心 第 7 页 → 一键关闭全部实验项」或在此处重置。"
                      : "Disable immediately via Page 7 -> Disable All Experimental if instability occurs."}
                  </div>
                </div>
                <div
                  style={{
                    display: "flex",
                    alignItems: "center",
                    gap: 10,
                    padding: "8px 12px",
                    borderRadius: 12,
                    background: "var(--surface-elevated)",
                    border: "1px solid var(--border)",
                  }}
                >
                  {expAcknowledged ? <Unlock size={15} color="var(--amber)" /> : <Lock size={15} color="var(--red)" />}
                  <span style={{ fontSize: 12, fontWeight: 700 }}>{t.expAckLabel}</span>
                  <AppleSwitch
                    label={t.expAckLabel}
                    checked={expAcknowledged}
                    experimental
                    onChange={(next) => setExpAcknowledged(next)}
                  />
                </div>
              </div>
            </div>

            <div className="inset-group">
              {expItems.map((item) => (
                <div key={item.id} className="inset-row">
                  <div>
                    <div style={{ fontSize: 14, fontWeight: 750 }}>
                      {lang === "zh" ? item.titleZh : item.titleEn}
                      <span className="badge experimental">{lang === "zh" ? "实验功能" : "EXPERIMENTAL"}</span>
                    </div>
                    <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 4 }}>
                      {lang === "zh" ? item.descZh : item.descEn}
                    </div>
                  </div>
                  <AppleSwitch
                    label={lang === "zh" ? item.titleZh : item.titleEn}
                    checked={Boolean(selection[item.id])}
                    disabled={!expAcknowledged}
                    experimental
                    onChange={(next) => handleToggleFeature(item.id, next)}
                  />
                </div>
              ))}
            </div>
          </section>
        )}

        {tab === "ui" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 16 }}>
            <div>
              <h2 style={{ margin: 0, fontSize: 23 }}>{t.uiTitle}</h2>
              <p style={{ color: "var(--text-muted)", marginTop: 6, marginBottom: 0 }}>{t.uiDesc}</p>
            </div>
            <div className="controls-row">
              {[
                { file: "cc_overview_grid.png", label: lang === "zh" ? "7页总览" : "Overview" },
                { file: "cc_page1.png", label: lang === "zh" ? "1 视频" : "1 Video" },
                { file: "cc_page2.png", label: lang === "zh" ? "2 拍照" : "2 Photo" },
                { file: "cc_page3.png", label: lang === "zh" ? "3 LUT" : "3 LUT" },
                { file: "cc_lut_bar.png", label: lang === "zh" ? "黑底 LUT 栏" : "LUT Bar" },
                { file: "cc_hud_overlay.png", label: lang === "zh" ? "WFM / HUD" : "WFM HUD" },
                { file: "cc_page4.png", label: lang === "zh" ? "4 闪光" : "4 Flash" },
                { file: "cc_page5.png", label: lang === "zh" ? "5 监看/SD修复" : "5 Monitor/SD" },
                { file: "cc_page6.png", label: lang === "zh" ? "6 系统" : "6 System" },
                { file: "cc_page7.png", label: lang === "zh" ? "7 实验菜单" : "7 Experimental" },
              ].map((btn) => (
                <button
                  key={btn.file}
                  type="button"
                  className="pill-btn"
                  style={{
                    borderColor: uiPreviewPage === btn.file ? "var(--amber)" : undefined,
                    color: uiPreviewPage === btn.file ? "var(--amber)" : undefined,
                    background: uiPreviewPage === btn.file ? "var(--amber-soft)" : undefined,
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
              <h2 style={{ margin: 0, fontSize: 23 }}>{t.rescueTitle}</h2>
              <p style={{ color: "var(--text-muted)", marginTop: 6, marginBottom: 0 }}>{t.rescueDesc}</p>
            </div>
            <RescueStepsStrip lang={lang} />
            <div className="grid-2">
              {RESCUE_LEVELS.map((r) => (
                <div key={r.level} className="feature-row" style={{ flexDirection: "column" }}>
                  <div style={{ fontWeight: 800, color: r.level === 4 ? "var(--red)" : "var(--cyan)" }}>
                    Level {r.level} · {lang === "zh" ? r.titleZh : r.titleEn}
                  </div>
                  <div style={{ fontSize: 12.5, color: "var(--text-muted)", lineHeight: 1.5 }}>
                    {lang === "zh" ? r.detailZh : r.detailEn}
                  </div>
                </div>
              ))}
            </div>
            <div style={{ display: "flex", gap: 10, flexWrap: "wrap" }}>
              <button type="button" className="primary-btn" onClick={() => void handleBuildRescue()}>
                <LifeBuoy size={15} />
                {t.buildMc801Btn}
              </button>
              <button
                type="button"
                className="secondary-btn"
                onClick={() => openOfficialUrl(OFFICIAL_S5_V29_DOWNLOAD_URL)}
              >
                <Download size={15} color="var(--cyan)" />
                {t.downloadOfficialBtn}
                <ExternalLink size={12} color="var(--text-muted)" />
              </button>
            </div>
            {rescueStatus && <div className="mono-box">{rescueStatus}</div>}
          </section>
        )}

        {tab === "tech" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 18 }}>
            <div>
              <h2 style={{ margin: 0, fontSize: 23 }}>{t.techTitle}</h2>
              <p style={{ color: "var(--text-muted)", marginTop: 6, marginBottom: 0 }}>{t.techDesc}</p>
            </div>

            <div className="inset-group">
              {TECH_EXCLUSIONS.map((ex) => (
                <div key={ex.nameEn} className="inset-row" style={{ alignItems: "flex-start" }}>
                  <div>
                    <div style={{ fontSize: 14, fontWeight: 800 }}>
                      {lang === "zh" ? ex.nameZh : ex.nameEn}
                      <span className="badge blocked">{lang === "zh" ? ex.reasonTypeZh : ex.reasonTypeEn}</span>
                    </div>
                    <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 4, lineHeight: 1.55 }}>
                      {lang === "zh" ? ex.detailZh : ex.detailEn}
                    </div>
                  </div>
                </div>
              ))}
            </div>

            <div className="mono-box">
              {[
                `Target Hardware     : Panasonic Lumix DC-S5 (MC801 / FW V2.90)`,
                `Official SHA-256    : ${OFFICIAL_S5_V29_SHA256}`,
                `Official Page       : ${OFFICIAL_S5_V29_DOWNLOAD_URL}`,
                `Release Notes       : ${OFFICIAL_S5_V29_INFO_URL}`,
                `Architecture        : Mode-A thin loader + Zero-VFP S5_MOD.BIN (hardware_tested: false)`,
              ].join("\n")}
            </div>
          </section>
        )}

        {tab === "about" && (
          <section className="glass-card" style={{ display: "flex", flexDirection: "column", gap: 18 }}>
            <div>
              <h2 style={{ margin: 0, fontSize: 23 }}>{t.aboutTitle}</h2>
              <p style={{ color: "var(--text-muted)", marginTop: 6, marginBottom: 0 }}>{t.aboutDesc}</p>
            </div>

            <div className="about-hero-card">
              <div style={{ display: "flex", alignItems: "center", gap: 14 }}>
                <div className="brand-mark" style={{ width: 44, height: 44 }}>
                  <Aperture size={24} strokeWidth={2.2} />
                </div>
                <div>
                  <div style={{ fontSize: 17, fontWeight: 850 }}>
                    LumiDeck · 光匣 <span className="badge stable">v{APP_VERSION}</span>
                  </div>
                  <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 3 }}>
                    {lang === "zh" ? `监控仓库：${PROJECT_REPO_SLUG}` : `Repository: ${PROJECT_REPO_SLUG}`}
                  </div>
                </div>
              </div>
              <div style={{ display: "flex", gap: 10, flexWrap: "wrap" }}>
                <button
                  type="button"
                  className="primary-btn"
                  disabled={checkingUpdate}
                  onClick={() => void handleCheckUpdate()}
                >
                  <RefreshCw size={15} className={checkingUpdate ? "spin-icon" : ""} />
                  {checkingUpdate ? t.aboutCheckingBtn : t.aboutCheckBtn}
                </button>
                <button
                  type="button"
                  className="secondary-btn"
                  onClick={() => openOfficialUrl(PROJECT_RELEASES_URL)}
                >
                  <ExternalLink size={14} />
                  {t.aboutOpenReleasesBtn}
                </button>
              </div>
            </div>

            {updateResult && (
              <div
                className="feature-row"
                style={{
                  flexDirection: "column",
                  gap: 10,
                  borderColor:
                    updateResult.status === "update_available"
                      ? "var(--emerald)"
                      : updateResult.status === "error"
                        ? "var(--amber)"
                        : "var(--border)",
                }}
              >
                <div style={{ display: "flex", justifyContent: "space-between", alignItems: "center", width: "100%", flexWrap: "wrap", gap: 10 }}>
                  <div style={{ fontWeight: 800, fontSize: 14.5, color: updateResult.status === "update_available" ? "var(--emerald)" : "var(--text)" }}>
                    {updateResult.status === "update_available" &&
                      (lang === "zh"
                        ? `发现新版本：v${updateResult.latestVersion}（当前 v${updateResult.currentVersion}）`
                        : `New Release Available: v${updateResult.latestVersion} (Current v${updateResult.currentVersion})`)}
                    {updateResult.status === "up_to_date" &&
                      `${t.aboutUpToDateTitle} (v${updateResult.latestVersion ?? updateResult.currentVersion})`}
                    {updateResult.status === "no_release" && t.aboutNoReleaseTitle}
                    {updateResult.status === "error" &&
                      (lang === "zh"
                        ? `检查更新失败：${updateResult.error ?? "网络异常"}`
                        : `Update check failed: ${updateResult.error ?? "Network error"}`)}
                  </div>
                  {updateResult.status === "update_available" && updateResult.downloadUrl && (
                    <button
                      type="button"
                      className="primary-btn"
                      onClick={() => openOfficialUrl(updateResult.downloadUrl!)}
                    >
                      <Download size={15} />
                      {t.aboutDownloadUpdateBtn}
                      {updateResult.downloadAssetName ? ` (${updateResult.downloadAssetName})` : ""}
                    </button>
                  )}
                </div>
                {updateResult.notes && (
                  <div className="mono-box" style={{ width: "100%", maxHeight: 160, overflowY: "auto" }}>
                    {updateResult.notes}
                  </div>
                )}
              </div>
            )}

            <div>
              <h3 style={{ margin: "2px 0 10px", fontSize: 15.5, display: "flex", alignItems: "center", gap: 8 }}>
                <Github size={16} color="var(--cyan)" />
                {t.aboutAuthorTitle}
              </h3>
              <div className="grid-2">
                <button
                  type="button"
                  className="credit-card"
                  onClick={() => openOfficialUrl(AUTHOR_GITHUB_URL)}
                >
                  <div className="credit-card-head">
                    <span style={{ fontWeight: 800, fontSize: 14.5 }}>@{AUTHOR_GITHUB_NAME}</span>
                    <ExternalLink size={14} color="var(--cyan)" />
                  </div>
                  <div style={{ fontSize: 12, color: "var(--text-muted)" }}>
                    {lang === "zh" ? "项目维护者 GitHub 主页" : "Author GitHub Profile"} · {AUTHOR_GITHUB_URL}
                  </div>
                </button>
                <button
                  type="button"
                  className="credit-card"
                  onClick={() => openOfficialUrl(PROJECT_REPO_URL)}
                >
                  <div className="credit-card-head">
                    <span style={{ fontWeight: 800, fontSize: 14.5 }}>{PROJECT_REPO_SLUG}</span>
                    <ExternalLink size={14} color="var(--cyan)" />
                  </div>
                  <div style={{ fontSize: 12, color: "var(--text-muted)" }}>
                    {lang === "zh" ? "完整源码、验证报告与 Release 仓库" : "Source, verification reports & releases"}
                  </div>
                </button>
              </div>
            </div>

            <div style={{ display: "flex", flexDirection: "column", gap: 10 }}>
              <h3 style={{ margin: 0, fontSize: 15.5, display: "flex", alignItems: "center", gap: 8 }}>
                <HeartHandshake size={16} color="var(--amber)" />
                {t.aboutCreditsTitle}
              </h3>
              <p style={{ margin: 0, fontSize: 12.5, color: "var(--text-muted)", lineHeight: 1.55 }}>
                {t.aboutCreditsIntro}
              </p>
              <div className="grid-3">
                {UPSTREAM_CREDITS.map((credit) => (
                  <button
                    key={credit.name}
                    type="button"
                    className="credit-card"
                    onClick={() => openOfficialUrl(credit.url)}
                  >
                    <div className="credit-card-head">
                      <span style={{ fontWeight: 800, fontSize: 13.5, color: "var(--text)" }}>
                        {credit.name}
                      </span>
                      <ExternalLink size={13} color="var(--text-muted)" />
                    </div>
                    <div style={{ fontSize: 12, color: "var(--text-muted)", lineHeight: 1.45 }}>
                      {lang === "zh" ? credit.roleZh : credit.roleEn}
                    </div>
                  </button>
                ))}
              </div>
              <div style={{ display: "flex", alignItems: "center", gap: 8, flexWrap: "wrap", paddingTop: 4 }}>
                <span style={{ fontSize: 12, fontWeight: 700, color: "var(--text-muted)" }}>
                  {t.aboutContributorsLabel}
                </span>
                {COMMUNITY_CONTRIBUTORS.map((person) => (
                  <span key={person} className="pill-btn" style={{ cursor: "default", padding: "3px 10px" }}>
                    @{person}
                  </span>
                ))}
              </div>
            </div>
          </section>
        )}
      </main>

      {showDisclaimerModal && (
        <div className="modal-scrim" role="dialog" aria-modal="true" onClick={() => setShowDisclaimerModal(false)}>
          <div className="modal-sheet" onClick={(e) => e.stopPropagation()}>
            <div style={{ display: "flex", alignItems: "center", gap: 10 }}>
              <AlertTriangle size={22} color="var(--amber)" />
              <h3 style={{ margin: 0, fontSize: 19 }}>{t.disclaimerModalTitle}</h3>
            </div>
            <div style={{ display: "flex", flexDirection: "column", gap: 10, marginTop: 14, fontSize: 13.5, lineHeight: 1.6, color: "var(--text-secondary)" }}>
              {t.disclaimerModalBody.map((line) => (
                <div key={line}>{line}</div>
              ))}
            </div>
            <div style={{ display: "flex", justifyContent: "flex-end", marginTop: 18 }}>
              <button type="button" className="primary-btn" onClick={() => setShowDisclaimerModal(false)}>
                {lang === "zh" ? "我已了解并关闭" : "Close"}
              </button>
            </div>
          </div>
        </div>
      )}
    </div>
  );
};
