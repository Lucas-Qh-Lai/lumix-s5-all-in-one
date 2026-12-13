import React, { useEffect, useMemo, useState } from "react";
import {
  Cpu,
  Download,
  ExternalLink,
  FolderOpen,
  HardDrive,
  Heart,
  Palette,
  RefreshCw,
  RotateCcw,
  ShieldAlert,
  ShieldCheck,
  Sliders,
  Sun,
  Moon,
  Upload,
  Usb,
  CheckCircle2,
  AlertTriangle,
} from "lucide-react";
import { LumiPrismLogo } from "./components/LumiDeckLogo";
import {
  APP_AUTHOR,
  APP_CN_NAME,
  APP_NAME,
  APP_VERSION,
  PANASONIC_V29_URL,
  REPO_URL,
  RESCUE_LEVELS,
  UPSTREAM_CREDITS,
  ZADIG_URL,
} from "../core/constants";
import { CcDiskCfgV6, createDefaultCcConfigV6 } from "../core/ccConfigV5";
import {
  buildOfficialVideoMask,
  countStarredVideoFormats,
  isVideoFormatStarred,
  toggleVideoFormatStar,
  VIDEO_FORMAT_CATALOG,
  VIDEO_GROUPS,
} from "../core/videoCatalog";
import {
  applySelectionToConfigV6,
  configV6ToSelection,
  createDefaultSelection,
  evaluateSelectionConflicts,
  MODULE_CATALOG,
  ModuleCategory,
  ModuleSelection,
  PLUGIN_FILES,
} from "../core/moduleCatalog";
import {
  webUsbApplyBypass,
  webUsbInspect,
  webUsbRestoreBypass,
  WebUsbInspectResult,
} from "../core/webUsbS5";
import type { BaseVariantId, BundledBaseInfo, DeployMode, SdProbeResult } from "../core/sdDeployer";

declare global {
  interface Window {
    s5Desktop?: any;
  }
}

type MainTab = "probe" | "plugins" | "assets" | "deploy" | "rescue_about";

const CATEGORY_LABELS: Array<{ id: ModuleCategory; zh: string; en: string }> = [
  { id: "video", zh: "视频音频", en: "Video & Audio" },
  { id: "af", zh: "对焦增强", en: "AF Enhance" },
  { id: "photo", zh: "摄影计算", en: "Photography" },
  { id: "color", zh: "色彩胶片", en: "Color & Film" },
  { id: "live", zh: "实况工坊", en: "Live Photo" },
  { id: "flash", zh: "闪光优化", en: "Flash" },
  { id: "monitor", zh: "专业监看", en: "Monitoring" },
  { id: "system", zh: "存储互联", en: "System" },
];

export const App: React.FC = () => {
  const [tab, setTab] = useState<MainTab>("probe");
  const [lang, setLang] = useState<"zh" | "en">("zh");
  const [effectiveTheme, setEffectiveTheme] = useState<"dark" | "light">("dark");
  const [platform, setPlatform] = useState<string>("darwin");

  // USB & Base Detection state
  const [winDriver, setWinDriver] = useState<any>(null);
  const [usbState, setUsbState] = useState<WebUsbInspectResult | null>(null);
  const [usbBusy, setUsbBusy] = useState(false);
  const [usbLog, setUsbLog] = useState<string[]>([]);

  // SD Card & Base Bundles state
  const [sdRoot, setSdRoot] = useState<string>("");
  const [sdProbe, setSdProbe] = useState<SdProbeResult | null>(null);
  const [bundledBases, setBundledBases] = useState<BundledBaseInfo[]>([]);

  // Plugin & Feature Config (v1.1.0 STRICT DEFAULT ALL-OFF!)
  const [catTab, setCatTab] = useState<ModuleCategory>("video");
  const [pluginMask, setPluginMask] = useState<number>(0xff);
  const [selection, setSelection] = useState<ModuleSelection>(() => createDefaultSelection());
  const [rawCfg, setRawCfg] = useState<CcDiskCfgV6>(() => createDefaultCcConfigV6());
  const [cfgNotice, setCfgNotice] = useState<string>("");

  // Assets (LUTs, Wallpaper, SFX)
  const [lutPaths, setLutPaths] = useState<string[]>([]);
  const [menuBgPath, setMenuBgPath] = useState<string>("");
  const [soundPaths, setSoundPaths] = useState<string[]>([]);

  // Deploy state
  const [deployMode, setDeployMode] = useState<DeployMode>("full_with_base");
  const [baseVariant, setBaseVariant] = useState<BaseVariantId>("stock_ecdsa");
  const [autoEject, setAutoEject] = useState<boolean>(true);
  const [deployBusy, setDeployBusy] = useState(false);
  const [deployLog, setDeployLog] = useState<string[]>([]);

  // Rescue & Release state
  const [v29Path, setV29Path] = useState<string>("");
  const [rescueLog, setRescueLog] = useState<string[]>([]);
  const [releaseInfo, setReleaseInfo] = useState<any>(null);

  const isZh = lang === "zh";

  useEffect(() => {
    const api = window.s5Desktop;
    if (!api) return;
    api.getPlatformInfo().then((info: any) => {
      setPlatform(info.platform || "darwin");
      setEffectiveTheme(info.effectiveTheme === "light" ? "light" : "dark");
    });
    api.probeWindowsDriver().then((d: any) => setWinDriver(d));
    api.listBundledBases().then((list: BundledBaseInfo[]) => setBundledBases(list));
    const unsub = api.onNativeThemeUpdated?.((th: "dark" | "light") => {
      setEffectiveTheme(th);
    });
    return () => {
      if (typeof unsub === "function") unsub();
    };
  }, []);

  useEffect(() => {
    document.documentElement.setAttribute("data-theme", effectiveTheme);
  }, [effectiveTheme]);

  // Synchronize live CcDiskCfgV6 whenever toggles or pluginMask change
  const activeCfg = useMemo(
    () => applySelectionToConfigV6(selection, pluginMask, rawCfg),
    [selection, pluginMask, rawCfg]
  );

  const enabledFeatureCount = useMemo(
    () => Object.values(selection).filter(Boolean).length,
    [selection]
  );

  const selectedPluginFilenames = useMemo(
    () => PLUGIN_FILES.filter((p) => (pluginMask & (1 << p.id)) !== 0).map((p) => p.filename),
    [pluginMask]
  );

  const conflicts = useMemo(() => evaluateSelectionConflicts(selection), [selection]);

  const toggleTheme = async () => {
    const next = effectiveTheme === "dark" ? "light" : "dark";
    setEffectiveTheme(next);
    await window.s5Desktop?.setTheme(next);
  };

  const handleUsbInspect = async () => {
    setUsbBusy(true);
    setUsbLog(["正在通过内置 WebUSB 直连相机服务模式接口 (04DA:2370)..."]);
    try {
      const res = await webUsbInspect();
      setUsbState(res);
      setUsbLog(res.log);
      if (res.baseProbe.canIncrementalPluginUpdate) {
        setDeployMode("plugins_only");
      } else {
        setDeployMode("full_with_base");
      }
    } catch (webErr) {
      const msg = webErr instanceof Error ? webErr.message : String(webErr);
      setUsbLog([`[WebUSB] ${msg}`, "正在尝试备选探测通道..."]);
      const fb = await window.s5Desktop?.usbInspectFallback();
      if (fb && fb.connected) {
        setUsbState(fb);
        setUsbLog(fb.log || []);
        if (fb.baseProbe?.canIncrementalPluginUpdate) setDeployMode("plugins_only");
      } else {
        setUsbLog([
          `[WebUSB] ${msg}`,
          ...(fb?.log || []),
          platform === "win32"
            ? "提示：Windows 请确认已用 Zadig 将 LUMIX (04DA:2370) 驱动替换为 WinUSB。"
            : "提示：请确认相机已用组合键进入 USB 服务模式并插稳数据线。",
        ]);
      }
    } finally {
      setUsbBusy(false);
      window.s5Desktop?.probeWindowsDriver().then((d: any) => setWinDriver(d));
    }
  };

  const handleUsbBypass = async () => {
    setUsbBusy(true);
    setUsbLog(["正在执行安全锚点核验与临时解锁更新菜单..."]);
    try {
      const res = await webUsbApplyBypass(0x0200);
      setUsbLog(res.log);
    } catch (webErr) {
      const msg = webErr instanceof Error ? webErr.message : String(webErr);
      const fb = await window.s5Desktop?.usbBypassFallback(0x0200);
      if (fb && fb.ok) {
        setUsbLog(fb.log || ["解锁成功！"]);
      } else {
        setUsbLog([`[解锁中止] ${msg}`, ...(fb?.log || [])]);
      }
    } finally {
      setUsbBusy(false);
    }
  };

  const handleUsbRestore = async () => {
    setUsbBusy(true);
    try {
      const res = await webUsbRestoreBypass();
      setUsbLog(res.log);
    } catch {
      const fb = await window.s5Desktop?.usbRestoreFallback();
      setUsbLog(fb?.log || ["无法连接到相机以撤销临时解锁。"]);
    } finally {
      setUsbBusy(false);
    }
  };

  const handlePickSd = async () => {
    const dir = await window.s5Desktop?.pickDir("请选择相机 SD 卡根目录");
    if (!dir) return;
    setSdRoot(dir);
    const probe = await window.s5Desktop?.probeSdCard(dir);
    setSdProbe(probe);
    if (probe && probe.coreAbiVersion >= 4) {
      setDeployMode("plugins_only");
    }
  };

  const handleReadCfgFromSd = async () => {
    let target = sdRoot;
    if (!target) {
      target = await window.s5Desktop?.pickDir("请选择包含 S5_CC.CFG 的相机 SD 卡根目录");
      if (!target) return;
      setSdRoot(target);
    }
    const res = await window.s5Desktop?.readSdConfig(target);
    if (res?.ok && res.cfg) {
      setRawCfg(res.cfg);
      setPluginMask(res.cfg.pluginEnableMask ?? 0xff);
      setSelection(configV6ToSelection(res.cfg));
      setCfgNotice(`已从 ${target} 成功读取实机配置 S5_CC.CFG，所有开关已同步回显！`);
    } else {
      setCfgNotice(`读取 SD 卡配置失败：${res?.error || "未找到 v6 配置文件"}`);
    }
  };

  const handleExportCfg = async (fmt: "json" | "cfg") => {
    const res = await window.s5Desktop?.exportConfig(activeCfg, fmt);
    if (res?.ok) {
      setCfgNotice(`已导出配置文件至：${res.filePath}`);
    }
  };

  const handleImportCfg = async () => {
    const res = await window.s5Desktop?.importConfig();
    if (res?.ok && res.cfg) {
      setRawCfg(res.cfg);
      setPluginMask(res.cfg.pluginEnableMask ?? 0xff);
      setSelection(configV6ToSelection(res.cfg));
      setCfgNotice(`已导入配置方案：${res.filePath}`);
    } else if (res && !res.canceled) {
      setCfgNotice(`导入失败：${res.error}`);
    }
  };

  const handleResetAllOff = () => {
    setSelection(createDefaultSelection());
    setRawCfg(createDefaultCcConfigV6());
    setPluginMask(0xff);
    setCfgNotice("已重置为 v1.1.0 纯净全关状态（保留全部 8 个插件待命，所有功能默认关闭）。");
  };

  const handleDeploy = async () => {
    if (!sdRoot) {
      setDeployLog(["请先选择相机 SD 卡根目录！"]);
      return;
    }
    setDeployBusy(true);
    setDeployLog(["正在写入文件并执行落盘校验，请勿拔出存储卡..."]);
    try {
      const res = await window.s5Desktop?.deployToSd({
        sdRoot,
        deployMode,
        baseVariant,
        cfg: activeCfg,
        selectedPluginFilenames,
        lutPaths,
        menuBgPath: menuBgPath || undefined,
        soundPaths,
        autoEject,
      });
      setDeployLog(res?.log || ["写卡结束"]);
    } finally {
      setDeployBusy(false);
    }
  };

  const handleMakeRescue = async () => {
    if (!v29Path || !sdRoot) {
      setRescueLog(["请先选择官方原版 S5___V29.bin 文件和目标 SD 卡根目录！"]);
      return;
    }
    setRescueLog(["正在校验官方固件 SHA-256 并制作通道 4 救砖卡 (MC801.upd)..."]);
    const res = await window.s5Desktop?.makeRescueSd(v29Path, sdRoot);
    setRescueLog(res?.log || ["制作结束"]);
  };

  const openUrl = (url: string) => window.s5Desktop?.openExternal(url);

  const visibleModules = MODULE_CATALOG.filter((m) => m.category === catTab);
  const currentPluginSpec = PLUGIN_FILES.find((p) => p.category === catTab);

  return (
    <div className="app-shell">
      {/* Fixed 38px non-overlapping Topbar */}
      <header className={`app-topbar ${platform === "win32" ? "is-win" : ""}`}>
        <div className="topbar-title">
          <LumiPrismLogo size={18} />
          <span>
            {APP_NAME} {APP_CN_NAME} v{APP_VERSION} · Lumix DC-S5 All-in-One
          </span>
        </div>
        <div className="topbar-actions">
          <span className="badge badge-ok">
            {isZh ? "初始全关实测版" : "Clean All-Off Test Build"}
          </span>
          <span className="badge">
            {isZh ? `已开启 ${enabledFeatureCount} 项功能` : `${enabledFeatureCount} Enabled`}
          </span>
        </div>
      </header>

      <div className="app-body">
        {/* Sidebar */}
        <aside className="sidebar">
          <div className="brand-box">
            <LumiPrismLogo size={40} />
            <div>
              <div className="brand-name">
                {APP_NAME} · {APP_CN_NAME}
              </div>
              <div className="brand-sub">DC-S5 Companion v{APP_VERSION}</div>
            </div>
          </div>

          <nav className="nav-list">
            <button className={`nav-btn ${tab === "probe" ? "active" : ""}`} onClick={() => setTab("probe")}>
              <Usb size={17} />
              <span>{isZh ? "1. 探测版本与连机" : "1. Probe & Connect"}</span>
            </button>
            <button className={`nav-btn ${tab === "plugins" ? "active" : ""}`} onClick={() => setTab("plugins")}>
              <Sliders size={17} />
              <span>{isZh ? "2. 插件与配置管理" : "2. Plugins & Config"}</span>
            </button>
            <button className={`nav-btn ${tab === "assets" ? "active" : ""}`} onClick={() => setTab("assets")}>
              <Palette size={17} />
              <span>{isZh ? "3. LUT / 壁纸 / 音效" : "3. LUT & Media"}</span>
            </button>
            <button className={`nav-btn ${tab === "deploy" ? "active" : ""}`} onClick={() => setTab("deploy")}>
              <HardDrive size={17} />
              <span>{isZh ? "4. 一键写卡与弹出" : "4. Deploy & Eject"}</span>
            </button>
            <button
              className={`nav-btn ${tab === "rescue_about" ? "active" : ""}`}
              onClick={() => setTab("rescue_about")}
            >
              <Heart size={17} />
              <span>{isZh ? "5. 救砖与上游致谢" : "5. Rescue & Credits"}</span>
            </button>
          </nav>

          <div className="sidebar-footer">
            <div className="pill-row">
              <button className="chip-btn" onClick={() => setLang(isZh ? "en" : "zh")}>
                {isZh ? "EN" : "中文"}
              </button>
              <button className="chip-btn" onClick={toggleTheme}>
                {effectiveTheme === "dark" ? <Sun size={13} /> : <Moon size={13} />}
                <span>{effectiveTheme === "dark" ? (isZh ? "浅色" : "Light") : isZh ? "深色" : "Dark"}</span>
              </button>
            </div>
          </div>
        </aside>

        {/* Main Scrollable Content */}
        <main className="main-content">
          {tab === "probe" && (
            <>
              <div className="page-header">
                <div>
                  <h1 className="page-title">{isZh ? "底座版本探测与 USB 连机" : "Base Probe & USB Connection"}</h1>
                  <p className="page-desc">
                    {isZh
                      ? "零 Python 依赖内置直连。自动识别相机是原厂固件、旧版 v1.0.x 底座还是 v1.1.0 新底座，智能推荐增量升级或先升底座。"
                      : "Zero-Python native WebUSB probe to detect stock firmware, legacy v1.0.x base, or v1.1.0 modular base."}
                  </p>
                </div>
              </div>

              {winDriver && (
                <div className="card">
                  <div className="card-title">
                    <Cpu size={17} />
                    <span>{isZh ? "系统驱动与连接环境体检" : "Host Driver Diagnostics"}</span>
                    <span
                      className={`badge ${
                        winDriver.status === "winusb_ready" || winDriver.status === "macos_native"
                          ? "badge-ok"
                          : winDriver.status === "needs_zadig"
                          ? "badge-warn"
                          : ""
                      }`}
                    >
                      {winDriver.status}
                    </span>
                  </div>
                  <p style={{ color: "var(--text-muted)", marginBottom: 10 }}>
                    {isZh ? winDriver.detailZh : winDriver.detailEn}
                  </p>
                  {platform === "win32" && (
                    <div style={{ display: "flex", gap: 10 }}>
                      <button className="btn" onClick={() => openUrl(ZADIG_URL)}>
                        <ExternalLink size={14} />
                        <span>{isZh ? "下载 Zadig (一键绑定 WinUSB)" : "Download Zadig"}</span>
                      </button>
                      <button
                        className="btn"
                        onClick={() => window.s5Desktop?.probeWindowsDriver().then((d: any) => setWinDriver(d))}
                      >
                        <RefreshCw size={14} />
                        <span>{isZh ? "重新检测驱动" : "Re-check Driver"}</span>
                      </button>
                    </div>
                  )}
                </div>
              )}

              <div className="grid-2">
                <div className="card">
                  <div className="card-title">
                    <Usb size={17} />
                    <span>{isZh ? "USB 服务模式直连探测" : "USB Service Mode Probe"}</span>
                  </div>
                  <p style={{ color: "var(--text-muted)", marginBottom: 12, fontSize: 13 }}>
                    {isZh
                      ? "仅首次刷写底座时需解锁更新菜单；若已升级至 v1.1.0 底座，后续只需直接替换 SD 卡插件文件即可！"
                      : "Only needed once when flashing a base firmware. On v1.1.0 base, future updates only replace SD plugin files."}
                  </p>
                  <div style={{ display: "flex", flexWrap: "wrap", gap: 8, marginBottom: 12 }}>
                    <button className="btn btn-primary" disabled={usbBusy} onClick={handleUsbInspect}>
                      <ShieldCheck size={15} />
                      <span>{isZh ? "只读探测相机与底座版本" : "Read-Only Probe"}</span>
                    </button>
                    <button className="btn" disabled={usbBusy} onClick={handleUsbBypass}>
                      <span>{isZh ? "解锁固件更新菜单" : "Unlock Update Menu"}</span>
                    </button>
                    <button className="btn" disabled={usbBusy} onClick={handleUsbRestore}>
                      <RotateCcw size={14} />
                      <span>{isZh ? "撤销临时解锁" : "Restore RAM"}</span>
                    </button>
                  </div>
                  {usbState && (
                    <div className="banner-warn" style={{ marginBottom: 8 }}>
                      <strong>{usbState.baseProbe.baseVersion}</strong> · 类型：{usbState.baseProbe.variant} ·{" "}
                      {usbState.baseProbe.canIncrementalPluginUpdate
                        ? "已就绪！可直接前往「一键写卡」仅增量更新插件，无需重刷底座。"
                        : "建议先刷入 v1.1.0 底座以解锁多文件插件与全量体验升级。"}
                    </div>
                  )}
                  <div className="log-box">{usbLog.length ? usbLog.join("\n") : "等待连接相机探测..."}</div>
                </div>

                <div className="card">
                  <div className="card-title">
                    <FolderOpen size={17} />
                    <span>{isZh ? "SD 卡现状与配置探测" : "SD Card State Probe"}</span>
                  </div>
                  <p style={{ color: "var(--text-muted)", marginBottom: 12, fontSize: 13 }}>
                    {isZh
                      ? "插入相机存储卡后，可快速检查卡内已装的核心、8 个独立插件以及您的实机配置文件。"
                      : "Insert your camera SD card to inspect installed Core, 8 plugins, and your saved config."}
                  </p>
                  <div style={{ display: "flex", gap: 8, marginBottom: 12 }}>
                    <button className="btn btn-primary" onClick={handlePickSd}>
                      <FolderOpen size={15} />
                      <span>{sdRoot ? sdRoot : isZh ? "选择 SD 卡根目录" : "Select SD Root"}</span>
                    </button>
                    <button className="btn" onClick={handleReadCfgFromSd}>
                      <Upload size={14} />
                      <span>{isZh ? "读取卡内配置" : "Load SD Config"}</span>
                    </button>
                  </div>
                  {sdProbe && (
                    <div style={{ fontSize: 13 }}>
                      <div style={{ marginBottom: 8 }}>
                        <span className={`badge ${sdProbe.isRootDirectory ? "badge-ok" : "badge-err"}`}>
                          {sdProbe.isRootDirectory ? "根目录校验通过" : "警告：不是根目录"}
                        </span>{" "}
                        <span className="badge">{sdProbe.coreVersionLabel}</span>
                      </div>
                      <p style={{ color: "var(--text-muted)", marginBottom: 8 }}>{sdProbe.summaryZh}</p>
                      <div className="grid-4">
                        {PLUGIN_FILES.map((pf) => {
                          const found = sdProbe.installedPlugins.find((x) => x.filename === pf.filename);
                          return (
                            <span key={pf.id} className={`badge ${found?.valid ? "badge-ok" : ""}`}>
                              {pf.filename.replace(".S5P", "")} {found ? found.versionLabel : "缺失"}
                            </span>
                          );
                        })}
                      </div>
                    </div>
                  )}
                </div>
              </div>
            </>
          )}

          {tab === "plugins" && (
            <>
              <div className="page-header">
                <div>
                  <h1 className="page-title">{isZh ? "独立插件管理与功能配置" : "Modular Plugins & Config"}</h1>
                  <p className="page-desc">
                    {isZh
                      ? "v1.1.0 默认所有功能全关，方便您在真机逐个开启验证；测完后可直接从 SD 卡读取并导出配置文件发回固化推荐预设。"
                      : "All features start OFF by default in v1.1.0 for clean testing. Import/export configs directly to/from SD."}
                  </p>
                </div>
                <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
                  <button className="btn" onClick={handleReadCfgFromSd}>
                    <FolderOpen size={14} />
                    <span>{isZh ? "从 SD 卡读取配置" : "Read from SD"}</span>
                  </button>
                  <button className="btn" onClick={() => handleExportCfg("json")}>
                    <Download size={14} />
                    <span>{isZh ? "导出 JSON 配置" : "Export JSON"}</span>
                  </button>
                  <button className="btn" onClick={() => handleExportCfg("cfg")}>
                    <Download size={14} />
                    <span>{isZh ? "导出 S5_CC.CFG" : "Export CFG"}</span>
                  </button>
                  <button className="btn" onClick={handleImportCfg}>
                    <Upload size={14} />
                    <span>{isZh ? "导入配置" : "Import"}</span>
                  </button>
                  <button className="btn btn-danger" onClick={handleResetAllOff}>
                    <RotateCcw size={14} />
                    <span>{isZh ? "重置全关" : "Reset All Off"}</span>
                  </button>
                </div>
              </div>

              {cfgNotice && <div className="banner-warn">{cfgNotice}</div>}
              {conflicts.map((w, idx) => (
                <div key={idx} className="banner-warn">
                  <AlertTriangle size={14} style={{ display: "inline", marginRight: 6 }} />
                  {w}
                </div>
              ))}

              <div className="cat-tabs">
                {CATEGORY_LABELS.map((c) => {
                  const pSpec = PLUGIN_FILES.find((p) => p.category === c.id);
                  const activeInCat = MODULE_CATALOG.filter((m) => m.category === c.id && selection[m.id]).length;
                  return (
                    <button
                      key={c.id}
                      className={`cat-tab ${catTab === c.id ? "active" : ""}`}
                      onClick={() => setCatTab(c.id)}
                    >
                      {isZh ? c.zh : c.en} {activeInCat > 0 ? `(${activeInCat})` : ""}
                      {pSpec && (pluginMask & (1 << pSpec.id)) === 0 ? " [停用]" : ""}
                    </button>
                  );
                })}
              </div>

              {currentPluginSpec && (
                <div className="card" style={{ display: "flex", alignItems: "center", justifyContent: "space-between" }}>
                  <div>
                    <strong>
                      {currentPluginSpec.filename} · {isZh ? currentPluginSpec.nameZh : currentPluginSpec.nameEn}
                    </strong>
                    <div style={{ fontSize: 12.5, color: "var(--text-muted)" }}>
                      {isZh
                        ? "独立文件存放于 SD 卡 S5_MODS/ 目录，后续升级只需单独替换此文件。"
                        : "Stored as an independent file under S5_MODS/ for single-file upgrades."}
                    </div>
                  </div>
                  <button
                    className="btn"
                    onClick={() => setPluginMask((m) => m ^ (1 << currentPluginSpec.id))}
                  >
                    {(pluginMask & (1 << currentPluginSpec.id)) !== 0
                      ? isZh
                        ? "插件文件：部署到卡（点击取消）"
                        : "Plugin Included"
                      : isZh
                      ? "插件文件：已跳过（点击启用）"
                      : "Plugin Skipped"}
                  </button>
                </div>
              )}

              <div>
                {visibleModules.map((m) => {
                  const checked = !!selection[m.id];
                  return (
                    <div
                      key={m.id}
                      className={`mod-item ${checked ? "checked" : ""}`}
                      onClick={() => setSelection((prev) => ({ ...prev, [m.id]: !prev[m.id] }))}
                    >
                      <div>
                        <div style={{ fontWeight: 600 }}>{isZh ? m.nameZh : m.nameEn}</div>
                        <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 3 }}>
                          {isZh ? m.summaryZh : m.summaryEn}
                        </div>
                        {m.warningZh && (
                          <div style={{ fontSize: 12, color: "var(--accent)", marginTop: 4 }}>
                            ⚠ {isZh ? m.warningZh : m.warningEn}
                          </div>
                        )}
                      </div>
                      <div className={`switch ${checked ? "on" : ""}`} />
                    </div>
                  );
                })}
              </div>

              {catTab === "video" && (
                <div className="card" style={{ marginTop: 14 }}>
                  <div style={{ display: "flex", alignItems: "center", justifyContent: "space-between", flexWrap: "wrap", gap: 8, marginBottom: 10 }}>
                    <div>
                      <strong>
                        {isZh
                          ? `原机视频规格收藏与显示/隐藏管理器 (${countStarredVideoFormats(rawCfg.vidFavMask)}/40 已收藏)`
                          : `Native Video Format Favorites & Visibility (${countStarredVideoFormats(rawCfg.vidFavMask)}/40)`}
                      </strong>
                      <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 2 }}>
                        {isZh
                          ? "开发阶段默认只显示官方原厂规格；勾选你常用的规格并把菜单模式设为「仅显示收藏」即可在原机菜单只显示收藏项，并随 S5_CC.CFG 导出同步。"
                          : "Defaults to official-only. Star your preferred formats and switch menu mode to Favorites-Only."}
                      </div>
                    </div>
                    <div style={{ display: "flex", gap: 6, flexWrap: "wrap" }}>
                      <button
                        className="btn"
                        onClick={() =>
                          setRawCfg((prev) => ({ ...prev, vidFavMask: buildOfficialVideoMask() }))
                        }
                      >
                        {isZh ? "仅勾选官方规格" : "Official Only"}
                      </button>
                      <button
                        className="btn"
                        onClick={() =>
                          setRawCfg((prev) => ({ ...prev, vidFavMask: [0xff, 0xff, 0xff, 0xff, 0xff, 0x00] }))
                        }
                      >
                        {isZh ? "全部收藏" : "Star All"}
                      </button>
                      <button
                        className="btn"
                        onClick={() =>
                          setRawCfg((prev) => ({ ...prev, vidFavMask: [0, 0, 0, 0, 0, 0] }))
                        }
                      >
                        {isZh ? "清空收藏" : "Clear"}
                      </button>
                    </div>
                  </div>

                  <div style={{ display: "grid", gap: 10 }}>
                    {VIDEO_GROUPS.map((grp) => {
                      const items = VIDEO_FORMAT_CATALOG.filter((e) => e.group === grp.id);
                      return (
                        <div key={grp.id} style={{ borderTop: "1px solid var(--border)", paddingTop: 8 }}>
                          <div style={{ fontSize: 12.5, fontWeight: 600, color: "var(--accent)", marginBottom: 6 }}>
                            {isZh ? grp.titleZh : grp.titleEn}
                          </div>
                          <div style={{ display: "grid", gridTemplateColumns: "repeat(auto-fill, minmax(220px, 1fr))", gap: 6 }}>
                            {items.map((item) => {
                              const starred = isVideoFormatStarred(rawCfg.vidFavMask, item.bit);
                              return (
                                <button
                                  key={item.bit}
                                  type="button"
                                  className="btn"
                                  style={{
                                    justifyContent: "space-between",
                                    padding: "7px 10px",
                                    fontSize: 12,
                                    borderColor: starred ? "var(--accent)" : undefined,
                                    background: starred ? "rgba(245, 158, 11, 0.14)" : undefined,
                                  }}
                                  title={`${item.qidHex} · ${item.detailZh}`}
                                  onClick={() => {
                                    setRawCfg((prev) => ({
                                      ...prev,
                                      vidFavMask: toggleVideoFormatStar(prev.vidFavMask, item.bit),
                                    }));
                                  }}
                                >
                                  <span>{starred ? "★ " : "☆ "}{isZh ? item.labelZh : item.labelEn}</span>
                                  <span style={{ opacity: 0.65, fontSize: 11 }}>{item.official ? "官方" : "解锁"}</span>
                                </button>
                              );
                            })}
                          </div>
                        </div>
                      );
                    })}
                  </div>
                </div>
              )}
            </>
          )}

          {tab === "assets" && (
            <>
              <div className="page-header">
                <div>
                  <h1 className="page-title">{isZh ? "预置 LUT、菜单壁纸与自定义音效" : "LUT, Wallpaper & SFX"}</h1>
                  <p className="page-desc">
                    {isZh
                      ? "按需选择本地 LUT 文件、菜单壁纸和 WAV 提示音（支持常用采样率自动适配），写卡时将一键同步至正确目录。"
                      : "Select LUTs, menu wallpaper, and WAV sounds to sync automatically during SD deployment."}
                  </p>
                </div>
              </div>

              <div className="card">
                <div className="card-title">
                  <Palette size={17} />
                  <span>{isZh ? "自定义 3D LUT (.cube / .vlt / .s5l，最多 100 枚)" : "Custom 3D LUTs"}</span>
                </div>
                <div style={{ display: "flex", gap: 10, alignItems: "center" }}>
                  <button
                    className="btn"
                    onClick={async () => {
                      const files = await window.s5Desktop?.pickFiles({
                        title: "选择 LUT 文件",
                        extensions: ["cube", "vlt", "s5l"],
                        multi: true,
                      });
                      if (files?.length) setLutPaths(files.slice(0, 100));
                    }}
                  >
                    <FolderOpen size={14} />
                    <span>{isZh ? "选择 LUT 文件" : "Pick LUTs"}</span>
                  </button>
                  <span style={{ color: "var(--text-muted)" }}>
                    {isZh ? `已选 ${lutPaths.length} 个文件` : `${lutPaths.length} selected`}
                  </span>
                </div>
              </div>

              <div className="grid-2">
                <div className="card">
                  <div className="card-title">{isZh ? "自定义菜单背景壁纸 (MENU_BG.BIN)" : "Menu Wallpaper"}</div>
                  <button
                    className="btn"
                    onClick={async () => {
                      const files = await window.s5Desktop?.pickFiles({
                        title: "选择 MENU_BG.BIN",
                        extensions: ["bin", "BIN"],
                      });
                      if (files?.[0]) setMenuBgPath(files[0]);
                    }}
                  >
                    <FolderOpen size={14} />
                    <span>{menuBgPath ? menuBgPath.split(/[/\\]/).pop() : isZh ? "选择壁纸文件" : "Pick Wallpaper"}</span>
                  </button>
                </div>

                <div className="card">
                  <div className="card-title">{isZh ? "自定义提示音 (最多 28 组 WAV)" : "Custom WAV Sounds"}</div>
                  <button
                    className="btn"
                    onClick={async () => {
                      const files = await window.s5Desktop?.pickFiles({
                        title: "选择 WAV 提示音",
                        extensions: ["wav", "WAV"],
                        multi: true,
                      });
                      if (files?.length) setSoundPaths(files.slice(0, 28));
                    }}
                  >
                    <FolderOpen size={14} />
                    <span>{isZh ? `已选 ${soundPaths.length} 个 WAV` : `${soundPaths.length} WAVs`}</span>
                  </button>
                </div>
              </div>
            </>
          )}

          {tab === "deploy" && (
            <>
              <div className="page-header">
                <div>
                  <h1 className="page-title">{isZh ? "一键写卡与安全弹出" : "One-Click SD Deploy & Safe Eject"}</h1>
                  <p className="page-desc">
                    {isZh
                      ? "全程流式写入并强制刷盘校验，自动清理隐藏残留文件；支持「仅增量更新插件」免重刷底座。"
                      : "Fsync-verified streaming writes, hidden file cleanup, incremental plugin updates & verified safe eject."}
                  </p>
                </div>
              </div>

              <div className="card">
                <div className="card-title">{isZh ? "第一步：选择写入模式" : "Step 1: Deploy Mode"}</div>
                <div className="grid-2">
                  <div
                    className={`mod-item ${deployMode === "plugins_only" ? "checked" : ""}`}
                    onClick={() => setDeployMode("plugins_only")}
                  >
                    <div>
                      <div style={{ fontWeight: 600 }}>
                        {isZh ? "仅增量更新核心与独立插件（推荐已装 v1.1.0 底座）" : "Incremental Plugin Update Only"}
                      </div>
                      <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 4 }}>
                        {isZh
                          ? "只更新 S5_MOD.BIN、选中的 S5_MODS/*.S5P 和 S5_CC.CFG，插卡开机即生效，无需重刷底座。"
                          : "Updates S5_MOD.BIN, selected .S5P plugins & S5_CC.CFG without reflashing base."}
                      </div>
                    </div>
                    <CheckCircle2 size={18} color={deployMode === "plugins_only" ? "var(--accent)" : "var(--border)"} />
                  </div>

                  <div
                    className={`mod-item ${deployMode === "full_with_base" ? "checked" : ""}`}
                    onClick={() => setDeployMode("full_with_base")}
                  >
                    <div>
                      <div style={{ fontWeight: 600 }}>
                        {isZh ? "完整部署（v1.1.0 底座固件 + 核心 + 独立插件）" : "Full Deploy (Base + Core + Plugins)"}
                      </div>
                      <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 4 }}>
                        {isZh
                          ? "首次安装或从旧版 v1.0.x 升级必选，写入底座镜像后需在相机内运行一次固件更新。"
                          : "Required for first-time install or upgrading from v1.0.x base."}
                      </div>
                    </div>
                    <CheckCircle2 size={18} color={deployMode === "full_with_base" ? "var(--accent)" : "var(--border)"} />
                  </div>
                </div>

                {deployMode === "full_with_base" && (
                  <div style={{ marginTop: 10, display: "flex", gap: 10, flexWrap: "wrap" }}>
                    {(["stock_ecdsa", "permanent_ecdsa"] as BaseVariantId[]).map((v) => {
                      const info = bundledBases.find((b) => b.variant === v);
                      const avail = info ? info.available : false;
                      return (
                        <button
                          key={v}
                          className={`btn ${baseVariant === v ? "btn-primary" : ""}`}
                          onClick={() => setBaseVariant(v)}
                        >
                          <span>
                            {v === "stock_ecdsa" ? "标准安全版底座 (推荐)" : "免绕过便捷版底座"} ·{" "}
                            {avail ? `就绪 (${(info!.bytes / 1048576).toFixed(1)} MB)` : "未内置镜像"}
                          </span>
                        </button>
                      );
                    })}
                  </div>
                )}
              </div>

              <div className="card">
                <div className="card-title">{isZh ? "第二步：目标 SD 卡与执行写入" : "Step 2: Target SD & Write"}</div>
                <div style={{ display: "flex", gap: 10, alignItems: "center", flexWrap: "wrap", marginBottom: 14 }}>
                  <button className="btn" onClick={handlePickSd}>
                    <FolderOpen size={15} />
                    <span>{sdRoot || (isZh ? "选择 SD 卡根目录" : "Choose SD Root")}</span>
                  </button>
                  <label style={{ display: "inline-flex", alignItems: "center", gap: 6, fontSize: 13 }}>
                    <input type="checkbox" checked={autoEject} onChange={(e) => setAutoEject(e.target.checked)} />
                    <span>{isZh ? "写完并校验通过后自动安全弹出" : "Verified Safe Eject after write"}</span>
                  </label>
                  <button className="btn btn-primary" disabled={deployBusy || !sdRoot} onClick={handleDeploy}>
                    <HardDrive size={15} />
                    <span>
                      {deployBusy
                        ? isZh
                          ? "正在写入与校验..."
                          : "Writing..."
                        : isZh
                        ? `开始写入 (${selectedPluginFilenames.length} 个插件)`
                        : `Deploy (${selectedPluginFilenames.length} plugins)`}
                    </span>
                  </button>
                </div>
                <div className="log-box">{deployLog.length ? deployLog.join("\n") : "准备就绪，选择 SD 卡根目录后即可开始写入。"}</div>
              </div>
            </>
          )}

          {tab === "rescue_about" && (
            <>
              <div className="page-header">
                <div>
                  <h1 className="page-title">{isZh ? "安全救砖工具箱与上游开源致谢" : "Rescue Kit & Upstream Credits"}</h1>
                  <p className="page-desc">
                    {isZh
                      ? `LumiPrism 光棱 v${APP_VERSION} · 作者 @${APP_AUTHOR} · 诚挚致谢每一位为初代 Lumix DC-S5 生态贡献心血的开源作者`
                      : `LumiPrism v${APP_VERSION} by @${APP_AUTHOR} · Sincere gratitude to every open-source contributor`}
                  </p>
                </div>
                <div style={{ display: "flex", gap: 8 }}>
                  <button
                    className="btn"
                    onClick={async () => {
                      const r = await window.s5Desktop?.checkLatestRelease();
                      setReleaseInfo(r);
                    }}
                  >
                    <RefreshCw size={14} />
                    <span>{isZh ? "检查更新" : "Check Update"}</span>
                  </button>
                  <button className="btn" onClick={() => openUrl(REPO_URL)}>
                    <ExternalLink size={14} />
                    <span>GitHub</span>
                  </button>
                </div>
              </div>

              {releaseInfo && (
                <div className="banner-warn">
                  {releaseInfo.ok
                    ? releaseInfo.hasUpdate
                      ? `发现新版本 v${releaseInfo.latestVersion}！`
                      : `当前 v${releaseInfo.currentVersion} 已是最新稳定版本。`
                    : `检查更新失败：${releaseInfo.error}`}
                </div>
              )}

              <div className="card">
                <div className="card-title">
                  <ShieldAlert size={17} />
                  <span>{isZh ? "四级无忧恢复与通道 4 救砖卡制作" : "4-Level Recovery & Channel-4 Rescue Kit"}</span>
                </div>
                <div className="grid-2" style={{ marginBottom: 14 }}>
                  {RESCUE_LEVELS.map((r) => (
                    <div key={r.level} style={{ padding: 12, borderRadius: 10, border: "1px solid var(--border)" }}>
                      <span className="badge badge-ok">{r.level}</span>{" "}
                      <strong>{isZh ? r.titleZh : r.titleEn}</strong>
                      <p style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 6 }}>
                        {isZh ? r.stepsZh : r.stepsEn}
                      </p>
                    </div>
                  ))}
                </div>
                <div style={{ display: "flex", gap: 8, flexWrap: "wrap", marginBottom: 10 }}>
                  <button className="btn" onClick={() => openUrl(PANASONIC_V29_URL)}>
                    <ExternalLink size={14} />
                    <span>{isZh ? "松下官网下载原版 V2.90" : "Official V2.90"}</span>
                  </button>
                  <button
                    className="btn"
                    onClick={async () => {
                      const files = await window.s5Desktop?.pickFiles({
                        title: "选择官方原版 S5___V29.bin",
                        extensions: ["bin", "BIN"],
                      });
                      if (files?.[0]) setV29Path(files[0]);
                    }}
                  >
                    <FolderOpen size={14} />
                    <span>{v29Path ? v29Path.split(/[/\\]/).pop() : isZh ? "选择 S5___V29.bin" : "Select V2.90"}</span>
                  </button>
                  <button className="btn" onClick={handlePickSd}>
                    <span>{sdRoot || (isZh ? "选择 SD 卡" : "Select SD")}</span>
                  </button>
                  <button className="btn btn-primary" onClick={handleMakeRescue}>
                    <span>{isZh ? "一键制作 MC801.upd 救砖卡" : "Create MC801.upd"}</span>
                  </button>
                </div>
                {rescueLog.length > 0 && <div className="log-box">{rescueLog.join("\n")}</div>}
              </div>

              <div className="card">
                <div className="card-title">
                  <Heart size={17} color="var(--red)" />
                  <span>{isZh ? "参考上游与社区开源致谢（完整署名）" : "Upstream Projects & Community Credits"}</span>
                </div>
                <p style={{ fontSize: 13, color: "var(--text-muted)", marginBottom: 12 }}>
                  {isZh
                    ? "本项目的实现与演进深深受益于以下开源仓库、插件作者与底层研究先驱，特此逐一完整署名并致以最诚挚的感谢："
                    : "This project stands on the shoulders of the following open-source repositories, plugin authors, and researchers:"}
                </p>
                {UPSTREAM_CREDITS.map((c, idx) => (
                  <div key={idx} className="credit-row">
                    <div>
                      <div style={{ fontWeight: 600 }}>
                        {c.project}{" "}
                        <span className="badge" style={{ marginLeft: 6 }}>
                          {c.author}
                        </span>
                      </div>
                      <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 3 }}>
                        {isZh ? c.contributionZh : c.contributionEn}
                      </div>
                    </div>
                    <button className="link-btn" onClick={() => openUrl(c.url)}>
                      <span>GitHub</span>
                      <ExternalLink size={12} />
                    </button>
                  </div>
                ))}
              </div>
            </>
          )}
        </main>
      </div>
    </div>
  );
};
