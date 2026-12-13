import React, { useEffect, useMemo, useState } from "react";
import {
  AlertTriangle,
  ArrowUpCircle,
  BookOpen,
  CheckCircle2,
  ChevronDown,
  ChevronUp,
  Download,
  ExternalLink,
  FolderOpen,
  HardDrive,
  Heart,
  Moon,
  Palette,
  RefreshCw,
  RotateCcw,
  ShieldAlert,
  ShieldCheck,
  Sliders,
  Sparkles,
  Sun,
  Upload,
  Usb,
} from "lucide-react";
import { LumiPrismLogo } from "./components/LumiDeckLogo";
import { LumixButtonGuide } from "./components/CameraDiagrams";
import {
  APP_AUTHOR,
  APP_CN_NAME,
  APP_NAME,
  APP_VERSION,
  PANASONIC_V29_URL,
  REPO_URL,
  UPSTREAM_CREDITS,
  ZADIG_URL,
} from "../core/constants";
import {
  CcDiskCfgV6,
  createDefaultCcConfigV6,
  createRecommendedDefaultCcConfigV6,
} from "../core/ccConfigV5";
import {
  buildOfficialVideoMask,
  countStarredVideoFormats,
  isVideoFormatStarred,
  toggleVideoFormatStar,
  VIDEO_FORMAT_CATALOG,
  VIDEO_GROUPS,
} from "../core/videoCatalog";
import {
  CAMERA_MENU_PAGES,
  countActiveOnPage,
  evaluateConfigWarnings,
} from "../core/cameraMenuSchema";
import { PLUGIN_FILES } from "../core/moduleCatalog";
import {
  webUsbApplyBypass,
  webUsbInspect,
  webUsbRestoreBypass,
  WebUsbInspectResult,
} from "../core/webUsbS5";
import type { BaseVariantId, BundledBaseInfo, SdProbeResult } from "../core/sdDeployer";

declare global {
  interface Window {
    s5Desktop?: any;
  }
}

type MainTab = "wizard" | "control_center" | "assets_usb" | "guide_about";
type WizardFlow = "first_install" | "upgrade";

export const App: React.FC = () => {
  const [tab, setTab] = useState<MainTab>("wizard");
  const [wizardFlow, setWizardFlow] = useState<WizardFlow>("first_install");
  const [effectiveTheme, setEffectiveTheme] = useState<"dark" | "light">("dark");
  const [platform, setPlatform] = useState<string>("darwin");

  // SD Card & Base Bundles state
  const [sdRoot, setSdRoot] = useState<string>("");
  const [sdProbe, setSdProbe] = useState<SdProbeResult | null>(null);
  const [bundledBases, setBundledBases] = useState<BundledBaseInfo[]>([]);
  const baseVariant: BaseVariantId = "permanent_ecdsa";
  const [upgradeAlsoBase, setUpgradeAlsoBase] = useState<boolean>(false);
  const [preserveSdCfg, setPreserveSdCfg] = useState<boolean>(true);
  const [autoEject, setAutoEject] = useState<boolean>(true);
  const [showManualFallback, setShowManualFallback] = useState<boolean>(false);
  const [deployBusy, setDeployBusy] = useState<boolean>(false);
  const [deployLog, setDeployLog] = useState<string[]>([]);

  // 1:1 Camera Control Center Config state (starts from user-approved recommended preset)
  const [ccPageIdx, setCcPageIdx] = useState<number>(0);
  const [cfg, setCfg] = useState<CcDiskCfgV6>(() => createRecommendedDefaultCcConfigV6());
  const [cfgNotice, setCfgNotice] = useState<string>("");
  const [showFavEditor, setShowFavEditor] = useState<boolean>(true);

  // Assets & USB / Rescue state
  const [lutPaths, setLutPaths] = useState<string[]>([]);
  const [menuBgPath, setMenuBgPath] = useState<string>("");
  const [soundPaths, setSoundPaths] = useState<string[]>([]);
  const [winDriver, setWinDriver] = useState<any>(null);
  const [usbState, setUsbState] = useState<WebUsbInspectResult | null>(null);
  const [usbBusy, setUsbBusy] = useState<boolean>(false);
  const [usbLog, setUsbLog] = useState<string[]>([]);
  const [v29Path, setV29Path] = useState<string>("");
  const [rescueLog, setRescueLog] = useState<string[]>([]);
  const [releaseInfo, setReleaseInfo] = useState<any>(null);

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

  const selectedPluginFilenames = useMemo(
    () => PLUGIN_FILES.filter((p) => (cfg.pluginEnableMask & (1 << p.id)) !== 0).map((p) => p.filename),
    [cfg.pluginEnableMask]
  );

  const warnings = useMemo(() => evaluateConfigWarnings(cfg), [cfg]);
  const starredCount = useMemo(() => countStarredVideoFormats(cfg.vidFavMask), [cfg.vidFavMask]);
  const totalActiveFeatures = useMemo(
    () => CAMERA_MENU_PAGES.slice(0, 7).reduce((acc, p) => acc + countActiveOnPage(p, cfg), 0),
    [cfg]
  );

  const activePage = CAMERA_MENU_PAGES[ccPageIdx] ?? CAMERA_MENU_PAGES[0];

  const handleToggleTheme = async () => {
    const next = effectiveTheme === "dark" ? "light" : "dark";
    setEffectiveTheme(next);
    await window.s5Desktop?.setTheme(next);
  };

  const handlePickSdCard = async () => {
    const dir = await window.s5Desktop?.pickDir("请选择相机 SD 卡根目录（例如 /Volumes/LUMIX 或 E:\\）");
    if (!dir) return;
    setSdRoot(dir);
    const probe = (await window.s5Desktop?.probeSdCard(dir)) as SdProbeResult;
    setSdProbe(probe);
    // Smart auto-switch to Upgrade mode if existing S5_MOD.BIN is found!
    if (probe?.hasCoreMod) {
      setWizardFlow("upgrade");
    }
  };

  const handleReadCfgFromSd = async () => {
    let dir = sdRoot;
    if (!dir) {
      dir = await window.s5Desktop?.pickDir("请选择包含 S5_CC.CFG 的 SD 卡根目录");
      if (!dir) return;
      setSdRoot(dir);
    }
    const res = await window.s5Desktop?.readSdConfig(dir);
    if (!res?.ok || !res.cfg) {
      setCfgNotice(`读取失败：${res?.error || "SD 卡根目录未找到 S5_CC.CFG"}`);
      return;
    }
    setCfg(res.cfg);
    setCfgNotice("已成功从 SD 卡读取您当前的相机配置，下面可继续微调或重新导出。");
  };

  const handleImportConfig = async () => {
    const res = await window.s5Desktop?.importConfig();
    if (!res || res.canceled) return;
    if (!res.ok || !res.cfg) {
      setCfgNotice(`导入失败：${res.error || "文件格式无效或校验不通过"}`);
      return;
    }
    setCfg(res.cfg);
    setCfgNotice(`已导入配置：${res.filePath}`);
  };

  const handleExportConfig = async (format: "cfg" | "json") => {
    const res = await window.s5Desktop?.exportConfig(cfg, format);
    if (res?.ok) {
      setCfgNotice(
        format === "cfg"
          ? `已导出相机配置文件 S5_CC.CFG -> ${res.filePath}（可直接复制到 SD 卡根目录）`
          : `已导出配置备份 JSON -> ${res.filePath}`
      );
    }
  };

  const handleDeploy = async (modeOverride?: "full_with_base" | "plugins_only", writeDesktopCfg?: boolean) => {
    if (!sdRoot) {
      setDeployLog(["请先在第 1 步选择 SD 卡根目录。"]);
      return;
    }
    const finalMode =
      modeOverride ?? (wizardFlow === "first_install" || upgradeAlsoBase ? "full_with_base" : "plugins_only");
    const keepOldCfg = writeDesktopCfg ? false : wizardFlow === "upgrade" && preserveSdCfg;

    setDeployBusy(true);
    setDeployLog(["正在写入 SD 卡并进行 SHA-256 回读校验，请勿拔出读卡器..."]);
    try {
      const res = await window.s5Desktop?.deployToSd({
        sdRoot,
        deployMode: finalMode,
        baseVariant,
        cfg,
        selectedPluginFilenames,
        lutPaths,
        menuBgPath: menuBgPath || undefined,
        soundPaths,
        preserveExistingConfig: keepOldCfg,
        autoEject,
      });
      setDeployLog(res?.log || [res?.ok ? "写入完成" : "写入失败"]);
      if (res?.ok) {
        setCfgNotice("已成功写入 SD 卡并完成校验！");
        if (!res.ejected) {
          const probe = await window.s5Desktop?.probeSdCard(sdRoot);
          setSdProbe(probe);
        }
      }
    } finally {
      setDeployBusy(false);
    }
  };

  const handleUsbConnect = async () => {
    setUsbBusy(true);
    setUsbLog(["正在直连相机 USB 服务模式 (04DA:2370)..."]);
    try {
      const res = await webUsbInspect();
      setUsbState(res);
      setUsbLog(res.log);
    } catch (webErr) {
      const webMsg = webErr instanceof Error ? webErr.message : String(webErr);
      try {
        const fb = await window.s5Desktop?.usbInspectFallback();
        if (fb?.connected) {
          setUsbState(fb);
          setUsbLog([`[WebUSB] ${webMsg}`, "--- 已自动切换本地 USB 备用通道 ---", ...(fb.log || [])]);
        } else {
          setUsbState(null);
          setUsbLog([
            `[WebUSB ERROR] ${webMsg}`,
            ...(fb?.log || []),
            ...(fb?.error ? [`[FALLBACK] ${fb.error}`] : []),
          ]);
        }
      } catch (fbErr) {
        setUsbState(null);
        setUsbLog([`[WebUSB ERROR] ${webMsg}`, `[FALLBACK ERROR] ${String(fbErr)}`]);
      }
    } finally {
      setUsbBusy(false);
    }
  };

  const handleUsbBypass = async () => {
    setUsbBusy(true);
    setUsbLog(["正在向服务模式相机写入临时解锁标志..."]);
    try {
      const res = await webUsbApplyBypass(0x0200);
      setUsbLog(res.log);
    } catch (webErr) {
      const webMsg = webErr instanceof Error ? webErr.message : String(webErr);
      try {
        const fb = await window.s5Desktop?.usbBypassFallback(0x0200);
        if (fb?.ok) {
          setUsbLog([`[WebUSB] ${webMsg}`, "--- 已自动切换本地 USB 备用通道 ---", ...(fb.log || [])]);
        } else {
          setUsbLog([
            `[WebUSB ERROR] ${webMsg}`,
            ...(fb?.log || []),
            ...(fb?.error ? [`[FALLBACK] ${fb.error}`] : []),
          ]);
        }
      } catch (fbErr) {
        setUsbLog([`[WebUSB ERROR] ${webMsg}`, `[FALLBACK ERROR] ${String(fbErr)}`]);
      }
    } finally {
      setUsbBusy(false);
    }
  };

  const handleUsbRestore = async () => {
    setUsbBusy(true);
    setUsbLog(["正在撤销临时解锁标志..."]);
    try {
      const res = await webUsbRestoreBypass();
      setUsbLog(res.log);
    } catch (webErr) {
      const webMsg = webErr instanceof Error ? webErr.message : String(webErr);
      try {
        const fb = await window.s5Desktop?.usbRestoreFallback();
        setUsbLog([`[WebUSB] ${webMsg}`, ...(fb?.log || []), ...(fb?.error ? [`[FALLBACK] ${fb.error}`] : [])]);
      } catch (fbErr) {
        setUsbLog([`[WebUSB ERROR] ${webMsg}`, `[FALLBACK ERROR] ${String(fbErr)}`]);
      }
    } finally {
      setUsbBusy(false);
    }
  };

  const handlePickV29 = async () => {
    const files = await window.s5Desktop?.pickFiles({
      title: "请选择松下官方原厂 S5___V29.bin 文件",
      extensions: ["bin", "BIN"],
      multi: false,
    });
    if (!files?.[0]) return;
    setV29Path(files[0]);
    const chk = await window.s5Desktop?.verifyOfficialV29(files[0]);
    setRescueLog([
      chk?.ok
        ? `官方原厂 V2.90 校验通过（${(chk.bytes / 1048576).toFixed(1)} MB），可用于制作官方还原 SD 卡。`
        : `校验未通过：${chk?.reason || "请确认选择的是松下官方初代 S5 V2.90 固件"}`,
    ]);
  };

  const handleMakeRescueSd = async () => {
    if (!v29Path || !sdRoot) {
      setRescueLog(["请先选择官方原厂 S5___V29.bin 文件和目标 SD 卡根目录。"]);
      return;
    }
    const res = await window.s5Desktop?.makeRescueSd(v29Path, sdRoot);
    setRescueLog(res?.log || []);
  };

  const handleCheckUpdate = async () => {
    const info = await window.s5Desktop?.checkLatestRelease();
    setReleaseInfo(info);
  };

  return (
    <div className="app-shell">
      <div className={`app-topbar ${platform === "win32" ? "is-win" : ""}`}>
        <div className="topbar-title">
          <LumiPrismLogo size={18} />
          <span>
            {APP_NAME} {APP_CN_NAME} v{APP_VERSION} · 松下 Lumix DC-S5 / S5D (V2.90)
          </span>
        </div>
        <div className="topbar-actions">
          <span className="badge badge-ok">
            {totalActiveFeatures} 项开启 · {starredCount}/42 视频收藏
          </span>
        </div>
      </div>

      <div className="app-body">
        <aside className="sidebar">
          <div className="brand-box">
            <LumiPrismLogo size={38} />
            <div>
              <div className="brand-name">
                {APP_NAME} {APP_CN_NAME}
              </div>
              <div className="brand-sub">S5 固件安装与配置中心</div>
            </div>
          </div>

          <nav className="nav-list">
            <button
              className={`nav-btn ${tab === "wizard" ? "active" : ""}`}
              onClick={() => setTab("wizard")}
            >
              <ArrowUpCircle size={17} />
              安装与升级向导
            </button>
            <button
              className={`nav-btn ${tab === "control_center" ? "active" : ""}`}
              onClick={() => setTab("control_center")}
            >
              <Sliders size={17} />
              控制中心同步配置
            </button>
            <button
              className={`nav-btn ${tab === "assets_usb" ? "active" : ""}`}
              onClick={() => setTab("assets_usb")}
            >
              <Palette size={17} />
              素材与官方还原工具
            </button>
            <button
              className={`nav-btn ${tab === "guide_about" ? "active" : ""}`}
              onClick={() => setTab("guide_about")}
            >
              <BookOpen size={17} />
              操作速查与免责声明
            </button>
          </nav>

          <div className="sidebar-footer">
            <div style={{ fontSize: 11.5, color: "var(--text-muted)" }}>
              SD 卡：{sdRoot ? sdRoot.split(/[\\/]/).filter(Boolean).pop() : "尚未选择"}
            </div>
            <div className="pill-row">
              <button className="chip-btn" onClick={handleToggleTheme}>
                {effectiveTheme === "dark" ? <Sun size={13} /> : <Moon size={13} />}
                {effectiveTheme === "dark" ? "浅色模式" : "深色模式"}
              </button>
              <button
                className="chip-btn"
                onClick={() => window.s5Desktop?.openDistFolder()}
                title="打开固件文件目录，便于手动复制"
              >
                <FolderOpen size={13} />
                固件目录
              </button>
            </div>
          </div>
        </aside>

        <main className="main-content">
          {/* ===================== TAB 1: GUIDED INSTALL & UPGRADE WIZARD ===================== */}
          {tab === "wizard" && (
            <div>
              <div className="page-header">
                <div>
                  <h1 className="page-title">安装与升级向导</h1>
                  <p className="page-desc">
                    首次安装需先用 USB-C 连电脑完成一次解锁；刷入底座后，今后所有版本升级均只需拷贝到 SD 卡。
                  </p>
                </div>
                <button className="btn" onClick={() => setTab("control_center")}>
                  <Sliders size={15} /> 调整相机配置
                </button>
              </div>

              <div className="wizard-mode-grid">
                <button
                  className={`wizard-mode-card ${wizardFlow === "first_install" ? "active" : ""}`}
                  onClick={() => setWizardFlow("first_install")}
                >
                  <div style={{ display: "flex", alignItems: "center", justifyContent: "space-between" }}>
                    <strong style={{ fontSize: 15.5 }}>首次安装</strong>
                    <span className="badge badge-warn">共 4 步 · 需 USB-C</span>
                  </div>
                  <span style={{ fontSize: 12.5, color: "var(--text-muted)" }}>
                    原厂 V2.90 机身：先写好 SD 卡插回卡槽 1 → 相机进服务模式连 USB-C 解锁一次 → 保持开机在机内「版本显示」点击更新。
                  </span>
                </button>

                <button
                  className={`wizard-mode-card ${wizardFlow === "upgrade" ? "active" : ""}`}
                  onClick={() => setWizardFlow("upgrade")}
                >
                  <div style={{ display: "flex", alignItems: "center", justifyContent: "space-between" }}>
                    <strong style={{ fontSize: 15.5 }}>旧版本升级</strong>
                    <span className="badge badge-ok">免连电脑 · 10 秒完成</span>
                  </div>
                  <span style={{ fontSize: 12.5, color: "var(--text-muted)" }}>
                    已装过本固件底座：直接覆写 SD 卡上的核心与 8 个插件，默认保留你原有的配置和 LUT；如需更新底座也可直接机内刷入。
                  </span>
                </button>
              </div>

              <div className="step-list">
                {/* Step 1: Select SD card */}
                <div className="step-card">
                  <div className="step-num">1</div>
                  <div className="step-body">
                    <div style={{ display: "flex", alignItems: "center", justifyContent: "space-between", gap: 12 }}>
                      <div>
                        <strong>把相机 SD 卡插入电脑，选择 SD 卡根目录</strong>
                        <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 2 }}>
                          选中存储卡最顶层目录（macOS 如 <code>/Volumes/LUMIX</code>，Windows 如 <code>E:\</code>），不要选进 DCIM 文件夹。
                        </div>
                      </div>
                      <button className="btn btn-primary" onClick={handlePickSdCard}>
                        <FolderOpen size={15} /> 选择 SD 卡
                      </button>
                    </div>

                    {sdRoot && (
                      <div
                        style={{
                          marginTop: 10,
                          padding: "10px 12px",
                          borderRadius: 10,
                          background: "var(--bg-elev)",
                          border: "1px solid var(--border)",
                          fontSize: 12.5,
                        }}
                      >
                        <div>
                          已选目录：<strong>{sdRoot}</strong>
                        </div>
                        {sdProbe && (
                          <div style={{ marginTop: 4, display: "flex", flexWrap: "wrap", gap: 8, alignItems: "center" }}>
                            <span className={`badge ${sdProbe.hasCoreMod ? "badge-ok" : "badge-warn"}`}>
                              {sdProbe.hasCoreMod
                                ? `检测到已有核心 (${sdProbe.installedPlugins.length}/8 插件)`
                                : "全新 SD 卡"}
                            </span>
                            {sdProbe.hasConfigFile && (
                              <span className="badge badge-ok">检测到已有配置 S5_CC.CFG</span>
                            )}
                            {sdProbe.hasConfigFile && (
                              <button className="link-btn" onClick={handleReadCfgFromSd}>
                                读取卡内配置到桌面端
                              </button>
                            )}
                          </div>
                        )}
                      </div>
                    )}
                  </div>
                </div>

                {/* Step 2: Write SD */}
                <div className="step-card">
                  <div className="step-num">2</div>
                  <div className="step-body">
                    <strong>
                      {wizardFlow === "first_install"
                        ? "一键写入底座、核心、插件与默认配置到 SD 卡"
                        : "选择升级选项，一键更新核心与插件"}
                    </strong>

                    {wizardFlow === "first_install" ? (
                      <div style={{ marginTop: 8, fontSize: 12.5, color: "var(--text-muted)", lineHeight: 1.65 }}>
                        内置底座 <code>S5___V30.bin</code>：{bundledBases.some((b) => b.available) ? "已就绪" : "未找到"} · 本次将自动写入底座 <code>S5___V30.bin</code> + 核心 <code>S5_MOD.BIN</code> + 8 个 <code>S5_MODS/*.S5P</code> 插件 + 当前配置的 <code>S5_CC.CFG</code>（{totalActiveFeatures} 项已开启）。写完后请先将 SD 卡插回相机 <strong>卡槽 1</strong>。
                      </div>
                    ) : (
                      <div style={{ marginTop: 10, display: "flex", flexDirection: "column", gap: 8 }}>
                        <label style={{ display: "flex", alignItems: "center", gap: 8, fontSize: 13, cursor: "pointer" }}>
                          <input
                            type="checkbox"
                            checked={preserveSdCfg}
                            onChange={(e) => setPreserveSdCfg(e.target.checked)}
                          />
                          <span>
                            <strong>保留 SD 卡原有的 S5_CC.CFG 配置和 LUT</strong>（只更新核心与插件，不覆盖机内设置）
                          </span>
                        </label>
                        <label style={{ display: "flex", alignItems: "center", gap: 8, fontSize: 13, cursor: "pointer" }}>
                          <input
                            type="checkbox"
                            checked={upgradeAlsoBase}
                            onChange={(e) => setUpgradeAlsoBase(e.target.checked)}
                          />
                          <span>
                            同时更新底座文件 <code>S5___V30.bin</code>（可在机内「设置 → 版本显示 → 版本更新」直接升级，无需连电脑）
                          </span>
                        </label>
                      </div>
                    )}

                    <div style={{ marginTop: 12, display: "flex", flexWrap: "wrap", alignItems: "center", gap: 12 }}>
                      <button
                        className="btn btn-primary"
                        disabled={deployBusy || !sdRoot}
                        onClick={() => handleDeploy()}
                      >
                        <HardDrive size={15} />
                        {deployBusy
                          ? "正在写入并校验..."
                          : wizardFlow === "first_install"
                          ? "一键写入安装 SD 卡"
                          : "一键升级 SD 卡文件"}
                      </button>
                      <label style={{ display: "inline-flex", alignItems: "center", gap: 6, fontSize: 12.5, color: "var(--text-muted)", cursor: "pointer" }}>
                        <input
                          type="checkbox"
                          checked={autoEject}
                          onChange={(e) => setAutoEject(e.target.checked)}
                        />
                        写入完成后自动安全弹出 SD 卡
                      </label>
                    </div>

                    {deployLog.length > 0 && (
                      <div className="log-box" style={{ marginTop: 12 }}>
                        {deployLog.join("\n")}
                      </div>
                    )}
                  </div>
                </div>

                {/* Step 3 (first_install only): Enter Service Mode with animated camera photo + USB Unlock */}
                {wizardFlow === "first_install" && (
                  <div className="step-card">
                    <div className="step-num">3</div>
                    <div className="step-body">
                      <strong>按图示进入「USB 服务模式」并执行首次安装解锁</strong>
                      <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 3 }}>
                        先把刚写好的 SD 卡插回相机 <strong>卡槽 1</strong>，按下方实拍动画进入服务模式并连接 USB-C。此步骤仅首次安装需要，刷入底座后以后升级不再需要连电脑。
                        {winDriver?.status === "needs_zadig" && (
                          <span style={{ color: "var(--accent)", marginLeft: 6 }}>
                            Windows 提示：{winDriver.detailZh}
                          </span>
                        )}
                      </div>

                      <LumixButtonGuide lang="zh" active={tab === "wizard" && wizardFlow === "first_install"}>
                        <div style={{ display: "flex", gap: 8, flexWrap: "wrap", alignItems: "center" }}>
                          <button className="btn" disabled={usbBusy} onClick={handleUsbConnect}>
                            <Usb size={14} /> 1. 检测并连接相机
                          </button>
                          <button className="btn btn-primary" disabled={usbBusy} onClick={handleUsbBypass}>
                            2. 执行首次安装解锁
                          </button>
                          {platform === "win32" && (
                            <button className="btn" onClick={() => window.s5Desktop?.openExternal(ZADIG_URL)}>
                              <ExternalLink size={14} /> 下载 Zadig 驱动
                            </button>
                          )}
                          {usbState && (
                            <span className={`badge ${usbState.connected ? "badge-ok" : "badge-warn"}`}>
                              {usbState.connected ? "已连接服务模式" : "未检测到相机"}
                            </span>
                          )}
                        </div>
                      </LumixButtonGuide>

                      {usbLog.length > 0 && (
                        <div className="log-box" style={{ marginTop: 10 }}>
                          {usbLog.join("\n")}
                        </div>
                      )}
                    </div>
                  </div>
                )}

                {/* Step 4 (or 3 for upgrade): On-camera Version Update via Menu */}
                <div className="step-card">
                  <div className="step-num">{wizardFlow === "first_install" ? 4 : 3}</div>
                  <div className="step-body">
                    <strong>
                      {wizardFlow === "first_install"
                        ? "保持开机拔掉 USB 线，在相机菜单「版本显示」中完成更新"
                        : upgradeAlsoBase
                        ? "插回「卡槽 1」，在相机菜单「版本显示」中更新底座"
                        : "把 SD 卡插回相机「卡槽 1」，开机即可直接使用新版"}
                    </strong>
                    {wizardFlow === "first_install" ? (
                      <ol style={{ marginTop: 6, paddingLeft: 18, fontSize: 13, color: "var(--text-muted)", lineHeight: 1.75 }}>
                        <li>解锁成功后直接拔掉 USB-C 线，<strong>切勿关机或拔电池</strong>（否则内存解锁会失效）。</li>
                        <li>确认电量 <strong>≥ 50%</strong> 且 SD 卡已在 <strong>卡槽 1</strong>，按 MENU 进 <strong>「设置（扳手图标）→ 版本显示 → 版本更新」</strong>，选 <strong>「是」</strong>。</li>
                        <li>等待约 <strong>3 分钟</strong>（黑屏闪烁属正常，<strong>切勿断电或拔卡</strong>），直至相机自动重启。</li>
                        <li>重启后进 <strong>「设置 → 在线手册（控制中心）」</strong> 即可打开 LumiPrism，之后可删掉卡上的 <code>S5___V30.bin</code>。</li>
                      </ol>
                    ) : upgradeAlsoBase ? (
                      <ol style={{ marginTop: 6, paddingLeft: 18, fontSize: 13, color: "var(--text-muted)", lineHeight: 1.75 }}>
                        <li>确认电池电量 <strong>≥ 50%</strong>，将 SD 卡插入 <strong>卡槽 1</strong> 并正常开机（无需连电脑）。</li>
                        <li>按 MENU 进入 <strong>「设置（扳手图标）→ 版本显示 → 版本更新」</strong>，选择 <strong>「是」</strong>。</li>
                        <li>等待约 <strong>3 分钟</strong>自动重启即可生效，之后可删掉卡上的 <code>S5___V30.bin</code>。</li>
                      </ol>
                    ) : (
                      <div style={{ marginTop: 6, fontSize: 13, color: "var(--text-muted)", lineHeight: 1.75 }}>
                        将 SD 卡插回卡槽 1 开机约 1 秒自动生效；在 <strong>「设置 → 在线手册（控制中心）」</strong> 打开控制中心，退出时自动保存配置。
                      </div>
                    )}
                  </div>
                </div>
              </div>

              {/* Manual Copy Fallback Card */}
              <div className="card" style={{ marginTop: 16 }}>
                <div
                  style={{ display: "flex", alignItems: "center", justifyContent: "space-between", cursor: "pointer" }}
                  onClick={() => setShowManualFallback((v) => !v)}
                >
                  <div className="card-title" style={{ marginBottom: 0 }}>
                    <FolderOpen size={16} color="var(--cyan)" />
                    备用方案：如果桌面软件无法识别或写入 SD 卡，如何手动复制文件？
                  </div>
                  <div style={{ display: "flex", alignItems: "center", gap: 8 }}>
                    <button
                      className="btn"
                      onClick={(e) => {
                        e.stopPropagation();
                        window.s5Desktop?.openDistFolder();
                      }}
                    >
                      <FolderOpen size={14} /> 打开本机固件目录
                    </button>
                    {showManualFallback ? <ChevronUp size={16} /> : <ChevronDown size={16} />}
                  </div>
                </div>

                {showManualFallback && (
                  <div style={{ marginTop: 12 }}>
                    <p style={{ fontSize: 12.5, color: "var(--text-muted)" }}>
                      点击右上角「打开本机固件目录」，直接按下面对应位置手动把文件拖进 SD 卡根目录即可（效果与软件一键写卡完全一致）：
                    </p>
                    <table className="manual-table">
                      <thead>
                        <tr>
                          <th>文件 / 文件夹</th>
                          <th>放到 SD 卡的位置</th>
                          <th>什么时候需要复制？</th>
                        </tr>
                      </thead>
                      <tbody>
                        <tr>
                          <td><code>S5___V30.bin</code></td>
                          <td>SD 卡根目录 <code>/S5___V30.bin</code></td>
                          <td>仅「首次安装」或「升级底座」时需要；刷完重启后可删除</td>
                        </tr>
                        <tr>
                          <td><code>S5_MOD.BIN</code></td>
                          <td>SD 卡根目录 <code>/S5_MOD.BIN</code></td>
                          <td>首次安装 + 每次旧版升级都必须覆盖</td>
                        </tr>
                        <tr>
                          <td><code>S5_MODS/</code>（内含 8 个 <code>.S5P</code>）</td>
                          <td>SD 卡根目录 <code>/S5_MODS/</code></td>
                          <td>首次安装 + 每次旧版升级都必须覆盖</td>
                        </tr>
                        <tr>
                          <td><code>S5_CC.CFG</code>（在配置页点导出）</td>
                          <td>SD 卡根目录 <code>/S5_CC.CFG</code></td>
                          <td>可选：首次想套用桌面端预设时复制；旧版升级留着原文件即可保留配置</td>
                        </tr>
                        <tr>
                          <td><code>S5_AF/</code>（AI 对焦模型包）</td>
                          <td>SD 卡根目录 <code>/S5_AF/</code></td>
                          <td>可选：使用自定义 AI 识别模型时复制 <code>ALL_SUBJECTS.BIN</code> 等 4 个模型文件</td>
                        </tr>
                      </tbody>
                    </table>
                  </div>
                )}
              </div>

              {/* Concise Disclaimer */}
              <div className="disclaimer-box">
                <strong>免责声明：</strong>
                本项目适用于松下 Lumix DC-S5 / DC-S5D (V2.90)，与松下官方无任何关联。已通过实机安装与启动测试：按正确步骤操作不会导致相机变砖（刷入前请确保电池电量 ≥ 50% 且全程不断电不拔卡），但不保证所有功能在所有环境下均正常可用；随时可刷回官方 V2.90 固件还原。使用本软件即表示您理解并自愿承担相应风险。
              </div>
            </div>
          )}

          {/* ===================== TAB 2: 1:1 IN-CAMERA CONTROL CENTER MIRROR ===================== */}
          {tab === "control_center" && (
            <div>
              <div className="page-header" style={{ marginBottom: 14 }}>
                <div>
                  <h1 className="page-title">相机控制中心同步配置</h1>
                  <p className="page-desc">
                    分类、开关与选项与相机内控制中心完全一致；调整后可直接写入 SD 卡或导出 <code>S5_CC.CFG</code>。
                  </p>
                </div>
              </div>

              {/* Action Toolbar */}
              <div className="toolbar-bar">
                <button className="btn btn-primary" onClick={() => handleExportConfig("cfg")}>
                  <Download size={14} /> 导出 S5_CC.CFG
                </button>
                <button
                  className="btn"
                  disabled={!sdRoot || deployBusy}
                  onClick={() => handleDeploy("plugins_only", true)}
                  title={!sdRoot ? "请先在「安装与升级向导」选择 SD 卡" : "将当前配置直接写入 SD 卡"}
                >
                  <HardDrive size={14} /> 写入到 SD 卡
                </button>
                <button className="btn" onClick={handleReadCfgFromSd}>
                  <RefreshCw size={14} /> 从 SD 卡读取
                </button>
                <button className="btn" onClick={handleImportConfig}>
                  <Upload size={14} /> 导入 S5_CC.CFG
                </button>
                <div style={{ flex: 1 }} />
                <button
                  className="btn"
                  onClick={() => {
                    setCfg(createRecommendedDefaultCcConfigV6());
                    setCfgNotice("已恢复推荐默认预设（伪色关、实时 LUT 就绪不强切色彩、3K 片门全开、连拍独立开关）。");
                  }}
                >
                  <Sparkles size={14} /> 推荐默认预设
                </button>
                <button
                  className="btn btn-danger"
                  onClick={() => {
                    setCfg(createDefaultCcConfigV6());
                    setCfgNotice("已重置为全部关闭（纯净原厂状态）。");
                  }}
                >
                  <RotateCcw size={14} /> 全部关闭
                </button>
              </div>

              {cfgNotice && (
                <div className="banner-warn" style={{ display: "flex", alignItems: "center", justifyContent: "space-between" }}>
                  <span>{cfgNotice}</span>
                  <button className="link-btn" onClick={() => setCfgNotice("")}>
                    关闭
                  </button>
                </div>
              )}

              {warnings.length > 0 && (
                <div className="banner-warn">
                  {warnings.map((w, i) => (
                    <div key={i} style={{ display: "flex", alignItems: "center", gap: 6 }}>
                      <AlertTriangle size={14} color="var(--accent)" />
                      <span>{w}</span>
                    </div>
                  ))}
                </div>
              )}

              <div className="cc-shell">
                {/* Left 8-Category Mirror Sidebar */}
                <div className="cc-cat-nav">
                  {CAMERA_MENU_PAGES.map((p) => {
                    const cnt = countActiveOnPage(p, cfg);
                    const isActive = p.index === ccPageIdx;
                    return (
                      <button
                        key={p.id}
                        className={`cc-cat-btn ${isActive ? "active" : ""}`}
                        onClick={() => setCcPageIdx(p.index)}
                      >
                        <span>
                          {p.index + 1}. {p.title}
                        </span>
                        <span className="cc-cat-count">{cnt}</span>
                      </button>
                    );
                  })}
                </div>

                {/* Right Exact Menu Rows */}
                <div>
                  <div className="card" style={{ padding: "16px 18px" }}>
                    <div style={{ display: "flex", alignItems: "center", justifyContent: "space-between", marginBottom: 12 }}>
                      <div>
                        <strong style={{ fontSize: 16 }}>
                          {activePage.index + 1}. {activePage.title}
                        </strong>
                        <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 2 }}>
                          {activePage.subtitle}
                        </div>
                      </div>
                      <span className="badge">{activePage.pluginFile}</span>
                    </div>

                    {activePage.items.map((item) => {
                      const val = item.get(cfg);
                      const isOn = val > 0;
                      return (
                        <div key={item.id} className={`cc-row ${isOn ? "active" : ""}`}>
                          <div className="cc-row-main">
                            <div className="cc-row-title">
                              <span className={`cc-dot ${isOn ? "on" : ""}`} />
                              <span>{item.title}</span>
                            </div>
                            <div className="cc-row-desc">{item.desc}</div>
                            {item.tip && <div className="cc-row-tip">{item.tip}</div>}
                          </div>

                          <div className="cc-control">
                            {item.kind === "toggle" || item.kind === "plugin_bit" ? (
                              <button
                                type="button"
                                className={`switch ${isOn ? "on" : ""}`}
                                style={{ border: "none", cursor: "pointer" }}
                                aria-label={item.title}
                                onClick={() => setCfg((prev) => item.set(prev, isOn ? 0 : 1))}
                              />
                            ) : (
                              <select
                                className={`cc-select ${isOn ? "on" : ""}`}
                                value={val}
                                onChange={(e) => {
                                  const nextVal = Number(e.target.value);
                                  setCfg((prev) => item.set(prev, nextVal));
                                }}
                              >
                                {(item.options || []).map((opt) => (
                                  <option key={opt.value} value={opt.value}>
                                    {opt.label}
                                  </option>
                                ))}
                              </select>
                            )}
                          </div>
                        </div>
                      );
                    })}
                  </div>

                  {/* Embedded 44-Format Video Favorites Selector right inside Page 0 (视频音频) */}
                  {activePage.id === "video" && (
                    <div className="card">
                      <div
                        style={{ display: "flex", alignItems: "center", justifyContent: "space-between", cursor: "pointer" }}
                        onClick={() => setShowFavEditor((v) => !v)}
                      >
                        <div>
                          <strong style={{ fontSize: 15 }}>
                            44 项视频规格收藏夹（含 3K OG 3:2 与 FHD 120/100p 录音）
                          </strong>
                          <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 2 }}>
                            已收藏 <strong>{starredCount} / {VIDEO_FORMAT_CATALOG.length}</strong> 项 · 每档均标明传感器画幅（OG 3:2 / Full / APS-C / APS-C 4:3）。当上方「原机视频菜单显示筛选」设为「仅显收藏规格」时，相机原生菜单只显示打勾规格。
                          </div>
                        </div>
                        <div style={{ display: "flex", alignItems: "center", gap: 8 }}>
                          <button
                            className="btn"
                            onClick={(e) => {
                              e.stopPropagation();
                              setCfg((prev) => ({ ...prev, vidFavMask: buildOfficialVideoMask() }));
                            }}
                          >
                            仅官方规格
                          </button>
                          {showFavEditor ? <ChevronUp size={16} /> : <ChevronDown size={16} />}
                        </div>
                      </div>

                      {showFavEditor && (
                        <div style={{ marginTop: 14, display: "flex", flexDirection: "column", gap: 14 }}>
                          {VIDEO_GROUPS.map((grp) => {
                            const entries = VIDEO_FORMAT_CATALOG.filter((e) => e.group === grp.id);
                            return (
                              <div key={grp.id}>
                                <div
                                  style={{
                                    fontSize: 12.5,
                                    fontWeight: 700,
                                    color: grp.id === "3K" || grp.id === "6K" ? "var(--accent)" : "var(--text)",
                                    marginBottom: 8,
                                    display: "flex",
                                    alignItems: "center",
                                    gap: 6,
                                  }}
                                >
                                  <span>{grp.titleZh}</span>
                                  {grp.id === "3K" && (
                                    <span className="badge badge-warn">2880×1920 3:2 低果冻</span>
                                  )}
                                </div>
                                <div className="grid-2" style={{ gap: 8 }}>
                                  {entries.map((ent) => {
                                    const checked = isVideoFormatStarred(cfg.vidFavMask, ent.bit);
                                    return (
                                      <div
                                        key={ent.bit}
                                        className={`mod-item ${checked ? "checked" : ""}`}
                                        style={{ marginBottom: 0, padding: "9px 12px" }}
                                        onClick={() =>
                                          setCfg((prev) => ({
                                            ...prev,
                                            vidFavMask: toggleVideoFormatStar(prev.vidFavMask, ent.bit),
                                          }))
                                        }
                                      >
                                        <div style={{ minWidth: 0 }}>
                                          <div style={{ fontSize: 13, fontWeight: 600, display: "flex", flexWrap: "wrap", alignItems: "center", gap: 6 }}>
                                            <span>{ent.labelZh}</span>
                                            <span
                                              className={`badge ${ent.sensorArea === "OG 3:2" ? "badge-ok" : ent.sensorArea.startsWith("APS-C") ? "badge-warn" : ""}`}
                                            >
                                              {ent.sensorArea}
                                            </span>
                                            {ent.official && <span className="badge">官方</span>}
                                            {ent.allI && <span className="badge badge-warn">ALL-I</span>}
                                          </div>
                                          <div style={{ fontSize: 11.5, color: "var(--text-muted)", marginTop: 2 }}>
                                            {ent.detailZh}
                                          </div>
                                        </div>
                                        <div className={`switch ${checked ? "on" : ""}`} />
                                      </div>
                                    );
                                  })}
                                </div>
                              </div>
                            );
                          })}
                        </div>
                      )}
                    </div>
                  )}
                </div>
              </div>
            </div>
          )}

          {/* ===================== TAB 3: ASSETS & OFFICIAL RECOVERY ===================== */}
          {tab === "assets_usb" && (
            <div>
              <div className="page-header">
                <div>
                  <h1 className="page-title">个人素材与官方还原工具</h1>
                  <p className="page-desc">
                    管理自定义 LUT、菜单壁纸、提示音；如需回退松下官方原厂固件，可在下方一键制作官方还原 SD 卡。
                  </p>
                </div>
              </div>

              <div className="card">
                <div className="card-title">
                  <Palette size={17} color="var(--accent)" /> 个人素材同步（随写卡一并复制到 SD 卡）
                </div>
                <div className="grid-2">
                  <div style={{ padding: 12, borderRadius: 10, border: "1px solid var(--border)", background: "var(--bg-elev)" }}>
                    <strong>自定义 3D LUT（.cube，最多 100 枚）</strong>
                    <div style={{ fontSize: 12, color: "var(--text-muted)", margin: "4px 0 10px" }}>
                      将同步到 SD 卡 <code>LUT/</code> 目录，机内按 Fn 键实时调用。已选 {lutPaths.length} 个。
                    </div>
                    <button
                      className="btn"
                      onClick={async () => {
                        const res = await window.s5Desktop?.pickFiles({
                          title: "选择 .cube LUT 文件",
                          extensions: ["cube", "CUBE"],
                          multi: true,
                        });
                        if (res?.length) setLutPaths(res);
                      }}
                    >
                      选择 .cube 文件
                    </button>
                  </div>

                  <div style={{ padding: 12, borderRadius: 10, border: "1px solid var(--border)", background: "var(--bg-elev)" }}>
                    <strong>菜单壁纸 & 自定义提示音</strong>
                    <div style={{ fontSize: 12, color: "var(--text-muted)", margin: "4px 0 10px" }}>
                      壁纸：{menuBgPath ? menuBgPath.split(/[\\/]/).pop() : "未选择"} ｜ 提示音：{soundPaths.length} 个 WAV
                    </div>
                    <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
                      <button
                        className="btn"
                        onClick={async () => {
                          const res = await window.s5Desktop?.pickFiles({
                            title: "选择 MENU_BG.BIN",
                            extensions: ["bin", "BIN"],
                            multi: false,
                          });
                          if (res?.[0]) setMenuBgPath(res[0]);
                        }}
                      >
                        选壁纸
                      </button>
                      <button
                        className="btn"
                        onClick={async () => {
                          const res = await window.s5Desktop?.pickFiles({
                            title: "选择 WAV 提示音",
                            extensions: ["wav", "WAV"],
                            multi: true,
                          });
                          if (res?.length) setSoundPaths(res);
                        }}
                      >
                        选 WAV 音效
                      </button>
                    </div>
                  </div>
                </div>
              </div>

              <div className="card">
                <div className="card-title">
                  <ShieldCheck size={17} color="var(--green)" /> 一键无损回退松下官方 V2.90 固件
                </div>
                <p style={{ fontSize: 13, color: "var(--text-muted)", marginBottom: 12 }}>
                  任何时候想彻底恢复出厂原厂状态，只需下载松下官方 V2.90 固件（<code>S5___V29.bin</code>），用下方工具制作官方还原卡，插回卡槽 1 在机内「设置 → 版本显示 → 版本更新」刷回即可。
                </p>
                <div style={{ display: "flex", gap: 10, flexWrap: "wrap", alignItems: "center" }}>
                  <button className="btn" onClick={() => window.s5Desktop?.openExternal(PANASONIC_V29_URL)}>
                    <ExternalLink size={14} /> 前往松下官网下载 V2.90
                  </button>
                  <button className="btn" onClick={handlePickV29}>
                    <FolderOpen size={14} /> 选择官方 S5___V29.bin
                  </button>
                  <button className="btn btn-primary" disabled={!v29Path || !sdRoot} onClick={handleMakeRescueSd}>
                    制作官方还原 SD 卡
                  </button>
                </div>
                {rescueLog.length > 0 && (
                  <div className="log-box" style={{ marginTop: 10 }}>
                    {rescueLog.join("\n")}
                  </div>
                )}
              </div>

              <div className="card">
                <div className="card-title">
                  <Usb size={17} color="var(--cyan)" /> USB 相机解锁与诊断工具
                </div>
                <p style={{ fontSize: 12.5, color: "var(--text-muted)", marginBottom: 10 }}>
                  用于首次安装前通过 USB-C 解锁固件校验，或查看相机连接状态。
                  {winDriver?.status === "needs_zadig" && (
                    <span style={{ color: "var(--accent)", marginLeft: 6 }}>
                      Windows 提示：{winDriver.detailZh}
                    </span>
                  )}
                </p>
                <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
                  <button className="btn" disabled={usbBusy} onClick={handleUsbConnect}>
                    <Usb size={14} /> 检测并连接相机
                  </button>
                  <button className="btn" disabled={usbBusy} onClick={handleUsbBypass}>
                    执行首次安装解锁
                  </button>
                  <button className="btn" disabled={usbBusy} onClick={handleUsbRestore}>
                    恢复原始状态
                  </button>
                  {platform === "win32" && (
                    <button className="btn" onClick={() => window.s5Desktop?.openExternal(ZADIG_URL)}>
                      <ExternalLink size={14} /> 下载 Zadig 驱动工具
                    </button>
                  )}
                </div>
                {usbState && (
                  <div style={{ marginTop: 8, fontSize: 12.5 }}>
                    连接状态：{usbState.connected ? "已连接 DC-S5" : "未检测到相机"}
                  </div>
                )}
                {usbLog.length > 0 && (
                  <div className="log-box" style={{ marginTop: 10 }}>
                    {usbLog.join("\n")}
                  </div>
                )}
              </div>
            </div>
          )}

          {/* ===================== TAB 4: BEGINNER GUIDE, DISCLAIMER & CREDITS ===================== */}
          {tab === "guide_about" && (
            <div>
              <div className="page-header">
                <div>
                  <h1 className="page-title">操作速查与免责声明</h1>
                  <p className="page-desc">
                    机内按键速查、免责声明与开源致谢；底层技术文档见项目仓库 <code>docs/DEVELOPER_ARCHITECTURE.md</code>。
                  </p>
                </div>
                <button className="btn" onClick={handleCheckUpdate}>
                  <RefreshCw size={14} /> 检查新版
                </button>
              </div>

              {releaseInfo && (
                <div className="banner-warn">
                  {releaseInfo.hasUpdate
                    ? `发现新版本 v${releaseInfo.latestVersion}！`
                    : `当前已是最新版本 v${APP_VERSION}。`}
                </div>
              )}

              <div className="card">
                <div className="card-title">
                  <CheckCircle2 size={17} color="var(--green)" /> 相机内控制中心按键速查
                </div>
                <div className="grid-2" style={{ fontSize: 13 }}>
                  <div>
                    <div>• <strong>打开控制中心</strong>：相机「设置（扳手）→ 在线手册」</div>
                    <div>• <strong>切换大分类页</strong>：前拨盘 或 后上拨盘</div>
                    <div>• <strong>上下选择菜单行</strong>：后转轮 或 方向键 上/下</div>
                    <div>• <strong>开关 / 切换档位</strong>：SET 键 或 方向键 左/右</div>
                  </div>
                  <div>
                    <div>• <strong>查看当前项详细说明</strong>：按 <code>DISP</code> 键</div>
                    <div>• <strong>触屏操作</strong>：后背屏直接点选或手指按住上下滑动</div>
                    <div>• <strong>自动保存 & 自动加载</strong>：退出菜单即自动保存到 SD 卡，每次开机自动生效</div>
                    <div>• <strong>随时秒退拍摄</strong>：半按快门立即关闭菜单并直接对焦拍摄</div>
                  </div>
                </div>
              </div>

              <div className="card">
                <div className="card-title">
                  <ShieldAlert size={17} color="var(--accent)" /> 免责声明
                </div>
                <p style={{ fontSize: 13, color: "var(--text-muted)", lineHeight: 1.75 }}>
                  1. 本项目（lumix-s5-all-in-one 与 LumiPrism 光棱）适用于松下 Lumix DC-S5 / DC-S5D (V2.90)，完全免费开源，与松下官方无任何关联。<br />
                  2. 已通过实机安装与启动测试：按正确步骤操作不会导致相机变砖；刷写底座前请确保电池电量 ≥ 50%，更新期间严禁断电、关机或拔出 SD 卡。<br />
                  3. 因模块众多且受镜头、卡速与拍摄场景影响，不保证所有功能均正常可用，请在重要拍摄前先实测确认。<br />
                  4. 所有功能均可在机内「插件底座 → 一键恢复原厂」瞬间关闭；如需彻底还原，可在「素材与官方还原工具」页刷回官方 V2.90 固件。使用本软件即表示您理解并自行承担相应风险。
                </p>
              </div>

              <div className="card">
                <div className="card-title">
                  <Heart size={17} color="var(--red)" /> 开源致谢（按社区贡献致敬）
                </div>
                {UPSTREAM_CREDITS.map((c) => (
                  <div key={c.project} className="credit-row">
                    <div>
                      <strong>{c.project}</strong>
                      <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 2 }}>{c.contributionZh}</div>
                    </div>
                    <button className="link-btn" onClick={() => window.s5Desktop?.openExternal(c.url)}>
                      GitHub <ExternalLink size={12} />
                    </button>
                  </div>
                ))}
                <div style={{ marginTop: 12, fontSize: 12, color: "var(--text-muted)", display: "flex", justifyContent: "space-between" }}>
                  <span>作者：{APP_AUTHOR} · MIT 开源协议</span>
                  <button className="link-btn" onClick={() => window.s5Desktop?.openExternal(REPO_URL)}>
                    访问项目主页 <ExternalLink size={12} />
                  </button>
                </div>
              </div>
            </div>
          )}
        </main>
      </div>
    </div>
  );
};
