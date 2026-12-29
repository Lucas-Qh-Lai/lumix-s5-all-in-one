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
import { LutPreviewPanel } from "./components/LutPreviewPanel";
import { applyFilmRecipeToConfig, FilmRecipeV1 } from "../core/filmRecipe";
import {
  APP_AUTHOR,
  APP_CN_NAME,
  APP_NAME,
  APP_VERSION,
  OFFICIAL_V29_SHA256,
  PANASONIC_V29_URL,
  REPO_URL,
  UPSTREAM_CREDITS,
  ZADIG_URL,
} from "../core/constants";
import {
  applyScenePreset,
  CcDiskCfgV6,
  createDefaultCcConfigV6,
  createRecommendedDefaultCcConfigV6,
  SCENE_PRESETS,
  ScenePresetId,
} from "../core/ccConfigV5";
import type { CubeInspectionResult } from "../core/cubeValidator";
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
import { ITEM_EN, PAGE_EN } from "../core/i18nEn";
import { OPTIONAL_S5P3_PLUGINS, PLUGIN_FILES } from "../core/moduleCatalog";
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
  const [lang, setLang] = useState<"zh" | "en">(() => {
    try {
      return localStorage.getItem("lumiprism_lang") === "en" ? "en" : "zh";
    } catch {
      return "zh";
    }
  });
  const isEn = lang === "en";
  const [platform, setPlatform] = useState<string>("darwin");

  // SD Card & Base Bundles state
  const [sdRoot, setSdRoot] = useState<string>("");
  const [sdProbe, setSdProbe] = useState<SdProbeResult | null>(null);
  const [bundledBases, setBundledBases] = useState<BundledBaseInfo[]>([]);
  const baseVariant: BaseVariantId = "permanent_ecdsa";
  const [upgradeAlsoBase, setUpgradeAlsoBase] = useState<boolean>(true);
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
  const [lutChecks, setLutChecks] = useState<CubeInspectionResult[]>([]);
  const [activeRecipe, setActiveRecipe] = useState<FilmRecipeV1 | null>(null);
  const [recipeName, setRecipeName] = useState<string>("My_Film_Recipe");
  const [bundledAfModels, setBundledAfModels] = useState<Array<{ filename: string; fullPath: string; bytes: number }>>([]);
  const [bundledS5p3Mods, setBundledS5p3Mods] = useState<Array<{ filename: string; fullPath: string; bytes: number }>>([]);
  const [useBundledAfModels, setUseBundledAfModels] = useState<boolean>(true);
  const [afModelPaths, setAfModelPaths] = useState<string[]>([]);
  const [s5p3ModPaths, setS5p3ModPaths] = useState<string[]>([]);
  const [menuBgPath, setMenuBgPath] = useState<string>("");
  const [soundPaths, setSoundPaths] = useState<string[]>([]);
  const [winDriver, setWinDriver] = useState<any>(null);
  const [usbState, setUsbState] = useState<WebUsbInspectResult | null>(null);
  const [usbBusy, setUsbBusy] = useState<boolean>(false);
  const [usbLog, setUsbLog] = useState<string[]>([]);
  const [v29Path, setV29Path] = useState<string>("");
  const [rescueBusy, setRescueBusy] = useState<boolean>(false);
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
    api.listBundledAssets?.().then((assets: any) => {
      if (Array.isArray(assets?.afModels)) setBundledAfModels(assets.afModels);
      if (Array.isArray(assets?.s5p3Mods)) setBundledS5p3Mods(assets.s5p3Mods);
    });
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

  // Always sync all 8 latest S5_MODS/*.S5P files so upgrading never mixes old v1.1 .S5P with v1.2 Core;
  // pluginEnableMask inside S5_CC.CFG controls which plugins are enabled at boot.
  const allPluginFilenames = useMemo(() => PLUGIN_FILES.map((p) => p.filename), []);

  const warnings = useMemo(() => evaluateConfigWarnings(cfg, isEn), [cfg, isEn]);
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

  const handleToggleLang = () => {
    const next: "zh" | "en" = lang === "zh" ? "en" : "zh";
    setLang(next);
    try {
      localStorage.setItem("lumiprism_lang", next);
    } catch {
      /* ignore */
    }
  };

  const handleApplyScenePreset = (presetId: ScenePresetId) => {
    const def = SCENE_PRESETS.find((p) => p.id === presetId);
    setActiveRecipe(null);
    setCfg((prev) => applyScenePreset(prev, presetId));
    if (def) {
      setCfgNotice(
        isEn
          ? `Applied "${def.labelEn}" preset: ${def.summaryEn}`
          : `已切换「${def.labelZh}」预设：${def.summaryZh}`
      );
    }
  };

  const handlePickSdCard = async () => {
    const dir = await window.s5Desktop?.pickDir(
      isEn ? "Select SD card root (e.g. /Volumes/LUMIX or E:\\)" : "请选择相机 SD 卡根目录（例如 /Volumes/LUMIX 或 E:\\）"
    );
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
      dir = await window.s5Desktop?.pickDir(
        isEn ? "Select SD card root containing S5_CC.CFG" : "请选择包含 S5_CC.CFG 的 SD 卡根目录"
      );
      if (!dir) return;
      setSdRoot(dir);
      const probe = (await window.s5Desktop?.probeSdCard(dir)) as SdProbeResult;
      setSdProbe(probe);
    }
    const res = await window.s5Desktop?.readSdConfig(dir);
    if (!res?.ok || !res.cfg) {
      setCfgNotice(
        isEn
          ? `Read failed: ${res?.error || "S5_CC.CFG not found on SD card root."}`
          : `读取失败：${res?.error || "SD 卡根目录未找到 S5_CC.CFG"}`
      );
      return;
    }
    setActiveRecipe(null);
    setCfg(res.cfg);
    setCfgNotice(
      isEn
        ? "Loaded your current S5_CC.CFG from the SD card."
        : "已从 SD 卡读取当前相机配置，可继续微调或重新导出。"
    );
  };

  const handleImportConfig = async () => {
    const res = await window.s5Desktop?.importConfig();
    if (!res || res.canceled) return;
    if (!res.ok || !res.cfg) {
      setCfgNotice(
        isEn
          ? `Import failed: ${res.error || "Invalid config file or checksum mismatch."}`
          : `导入失败：${res.error || "文件格式无效或校验不通过"}`
      );
      return;
    }
    setActiveRecipe(null);
    setCfg(res.cfg);
    setCfgNotice(isEn ? `Imported config: ${res.filePath}` : `已导入配置：${res.filePath}`);
  };

  const handleExportConfig = async (format: "cfg" | "json") => {
    try {
      const res = await window.s5Desktop?.exportConfig(cfg, format);
      if (res?.ok) {
        setCfgNotice(
          format === "cfg"
            ? (isEn
                ? `Exported S5_CC.CFG -> ${res.filePath}`
                : `已导出相机配置文件 S5_CC.CFG -> ${res.filePath}（可直接复制到 SD 卡根目录）`)
            : (isEn
                ? `Exported JSON profile -> ${res.filePath}`
                : `已导出配置备份 JSON -> ${res.filePath}`)
        );
      } else if (res && !res.canceled) {
        setCfgNotice(isEn ? `Export failed: ${res.error || "Unknown error"}` : `导出失败：${res.error || "未知错误"}`);
      }
    } catch (err) {
      setCfgNotice(isEn ? `Export failed: ${String(err)}` : `导出失败：${String(err)}`);
    }
  };

  const handleExportRecipe = async () => {
    try {
      const useCustomCube = cfg.lutSlot === 16 || cfg.sdLutActive === 1 || (cfg.lutSlot === 0 && lutPaths.length > 0);
      const res = await window.s5Desktop?.exportFilmRecipe({
        cfg,
        name: recipeName || "LumiPrism_Recipe",
        cubePath: useCustomCube && lutPaths.length > 0 ? lutPaths[0] : undefined,
        embeddedCube:
          useCustomCube && lutPaths.length === 0 && activeRecipe?.embeddedCube
            ? { originalFilename: activeRecipe.embeddedCube.originalFilename, content: activeRecipe.embeddedCube.content }
            : undefined,
      });
      if (res?.ok) {
        const hasCube = Boolean(res.recipe?.embeddedCube);
        setCfgNotice(
          isEn
            ? `Exported Film Recipe${hasCube ? " (with embedded .cube LUT)" : ""} -> ${res.filePath}`
            : `已打包导出直出胶片配方${hasCube ? "（已内嵌 .cube LUT）" : ""} -> ${res.filePath}`
        );
      } else if (res && !res.canceled) {
        setCfgNotice(isEn ? `Export recipe failed: ${res.error || "Unknown"}` : `导出胶片配方失败：${res.error || "未知错误"}`);
      }
    } catch (err) {
      setCfgNotice(isEn ? `Export recipe failed: ${String(err)}` : `导出胶片配方失败：${String(err)}`);
    }
  };

  const handleImportRecipe = async () => {
    try {
      const res = await window.s5Desktop?.importFilmRecipe();
      if (!res || res.canceled) return;
      if (!res.ok || !res.recipe) {
        setCfgNotice(isEn ? `Import recipe failed: ${res?.error || "Invalid format"}` : `导入胶片配方失败：${res?.error || "格式无效"}`);
        return;
      }
      const rec = res.recipe as FilmRecipeV1;
      if (rec.embeddedCube) {
        setLutPaths([]);
        setLutChecks([]);
      }
      setActiveRecipe(rec);
      setRecipeName(rec.name);
      setCfg((prev) => applyFilmRecipeToConfig(prev, rec));
      setCfgNotice(
        isEn
          ? `Applied Film Recipe "${rec.name}"${rec.embeddedCube ? ` (embedded ${rec.embeddedCube.sdFilename} ready for preview & SD sync)` : ""}. Click Sync to SD to write S5_CC.CFG & LUT.`
          : `已一键套用直出胶片配方「${rec.name}」${rec.embeddedCube ? `（已载入内嵌 LUT：${rec.embeddedCube.sdFilename}）` : ""}，点击「同步素材到 SD 卡」将一并写入 S5_CC.CFG 与 LUT！`
      );
    } catch (err) {
      setCfgNotice(isEn ? `Import recipe failed: ${String(err)}` : `导入胶片配方失败：${String(err)}`);
    }
  };

  const handleDeploy = async (
    modeOverride?: "full_with_base" | "plugins_only",
    writeDesktopCfg?: boolean,
    preserveCfgOverride?: boolean
  ) => {
    if (!sdRoot) {
      const msg = isEn ? "Select SD card root in Install & Upgrade Wizard first." : "请先在第 1 步选择 SD 卡根目录。";
      setDeployLog([msg]);
      setCfgNotice(msg);
      return;
    }
    const finalMode =
      modeOverride ?? (wizardFlow === "first_install" || upgradeAlsoBase ? "full_with_base" : "plugins_only");
    const keepOldCfg =
      preserveCfgOverride !== undefined
        ? preserveCfgOverride
        : writeDesktopCfg
        ? false
        : wizardFlow === "upgrade" && preserveSdCfg;

    setDeployBusy(true);
    setDeployLog([isEn ? "Writing to SD card & verifying SHA-256 readback..." : "正在写入 SD 卡并进行 SHA-256 回读校验，请勿拔出读卡器..."]);
    const effectiveAfPaths =
      afModelPaths.length > 0
        ? afModelPaths
        : useBundledAfModels
        ? bundledAfModels.map((m) => m.fullPath)
        : [];
    try {
      const res = await window.s5Desktop?.deployToSd({
        sdRoot,
        deployMode: finalMode,
        baseVariant,
        cfg,
        selectedPluginFilenames: allPluginFilenames,
        lutPaths,
        embeddedCubes: activeRecipe?.embeddedCube
          ? [
              {
                sdFilename: activeRecipe.embeddedCube.sdFilename,
                originalName: activeRecipe.embeddedCube.originalFilename,
                content: activeRecipe.embeddedCube.content,
              },
            ]
          : undefined,
        afModelPaths: effectiveAfPaths,
        includeBundledAfModels: useBundledAfModels && afModelPaths.length === 0,
        s5p3ModPaths,
        menuBgPath: menuBgPath || undefined,
        soundPaths,
        preserveExistingConfig: keepOldCfg,
        autoEject,
      });
      const outLog = res?.log?.length ? res.log : [res?.ok ? (isEn ? "Write completed." : "写入完成") : (isEn ? "Write failed." : "写入失败")];
      setDeployLog(outLog);
      if (res?.ok) {
        setCfgNotice(isEn ? "SD card written and verified." : "已成功写入 SD 卡并完成校验！");
        if (res.ejected) {
          setSdProbe(null);
          setSdRoot("");
        } else {
          const probe = await window.s5Desktop?.probeSdCard(sdRoot);
          setSdProbe(probe);
        }
      } else {
        setCfgNotice(outLog[outLog.length - 1] || (isEn ? "SD write failed." : "写入 SD 卡失败。"));
      }
    } catch (err) {
      const msg = isEn ? `SD write failed: ${String(err)}` : `写入 SD 卡异常：${String(err)}`;
      setDeployLog([msg]);
      setCfgNotice(msg);
    } finally {
      setDeployBusy(false);
    }
  };

  const handleUsbConnect = async () => {
    setUsbBusy(true);
    setUsbLog([isEn ? "Connecting to camera USB Service Mode (04DA:2370)..." : "正在直连相机 USB 服务模式 (04DA:2370)..."]);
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
          setUsbLog([
            `[WebUSB] ${webMsg}`,
            isEn ? "--- Switched to local USB fallback ---" : "--- 已自动切换本地 USB 备用通道 ---",
            ...(fb.log || []),
          ]);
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
    setUsbLog([isEn ? "Writing temporary unlock flag to camera in Service Mode..." : "正在向服务模式相机写入临时解锁标志..."]);
    try {
      const res = await webUsbApplyBypass(0x0200);
      setUsbLog(res.log);
    } catch (webErr) {
      const webMsg = webErr instanceof Error ? webErr.message : String(webErr);
      try {
        const fb = await window.s5Desktop?.usbBypassFallback(0x0200);
        if (fb?.ok) {
          setUsbLog([
            `[WebUSB] ${webMsg}`,
            isEn ? "--- Switched to local USB fallback ---" : "--- 已自动切换本地 USB 备用通道 ---",
            ...(fb.log || []),
          ]);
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
    setUsbLog([isEn ? "Restoring stock verification flag..." : "正在撤销临时解锁标志..."]);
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

  const handleInstallLinuxUdev = async () => {
    setUsbBusy(true);
    setUsbLog([
      isEn
        ? "Requesting system authorization (pkexec) to install udev rule for 04da:2370..."
        : "正在请求系统授权（pkexec），写入 04da:2370 的 udev 权限规则...",
    ]);
    try {
      const res = await window.s5Desktop?.installLinuxUdev();
      if (res?.ok) {
        setUsbLog([
          isEn
            ? "[OK] Installed /etc/udev/rules.d/99-lumix-s5.rules and reloaded udev. Unplug & replug the USB cable (keep camera ON), then click Detect & Connect."
            : `[OK] ${res.message}`,
        ]);
      } else {
        setUsbLog([`[ERROR] ${res?.message || (isEn ? "Failed to install udev rule." : "写入 udev 规则失败。")}`]);
      }
    } catch (err) {
      setUsbLog([`[ERROR] ${String(err)}`]);
    } finally {
      setUsbBusy(false);
    }
  };

  const handlePickV29 = async () => {
    const files = await window.s5Desktop?.pickFiles({
      title: isEn ? "Select official Panasonic S5___V29.bin" : "请选择松下官方原厂 S5___V29.bin 文件",
      extensions: ["bin", "BIN"],
      multi: false,
    });
    if (!files?.[0]) return;
    const chk = await window.s5Desktop?.verifyOfficialV29(files[0]);
    if (chk?.ok) {
      setV29Path(files[0]);
      const mb = (Number(chk.fileSize ?? 0) / 1048576).toFixed(1);
      setRescueLog([
        isEn
          ? `Official V2.90 verified (${mb} MB). Ready to build the official recovery SD card.`
          : `官方原厂 V2.90 校验通过（${mb} MB），可用于制作官方还原 SD 卡。`,
      ]);
    } else {
      setV29Path("");
      setRescueLog([
        isEn
          ? `Verification failed: ${chk?.reason || "Please select the official Panasonic Lumix DC-S5 V2.90 firmware."}`
          : `校验未通过：${chk?.reason || "请确认选择的是松下官方初代 S5 V2.90 固件"}`,
      ]);
    }
  };

  const handleMakeRescueSd = async () => {
    if (rescueBusy) return;
    if (!v29Path || !sdRoot) {
      setRescueLog([
        isEn
          ? "Please select both official S5___V29.bin and target SD card root first."
          : "请先选择官方原厂 S5___V29.bin 文件和目标 SD 卡根目录。",
      ]);
      return;
    }
    setRescueBusy(true);
    setRescueLog([isEn ? "Writing MC801.upd & verifying SHA-256 readback..." : "正在写入官方 MC801.upd 并进行 SHA-256 回读校验..."]);
    try {
      const res = await window.s5Desktop?.makeRescueSd(v29Path, sdRoot);
      setRescueLog(res?.log || [res?.ok ? (isEn ? "Recovery SD ready." : "还原卡制作完成。") : (isEn ? "Recovery SD failed." : "还原卡制作失败。")]);
      if (res?.ok && res?.ejected) {
        setSdProbe(null);
        setSdRoot("");
      }
    } catch (err) {
      setRescueLog([isEn ? `Recovery SD failed: ${String(err)}` : `还原卡制作异常：${String(err)}`]);
    } finally {
      setRescueBusy(false);
    }
  };

  const handleCheckUpdate = async () => {
    const info = await window.s5Desktop?.checkLatestRelease();
    setReleaseInfo(info);
  };

  return (
    <div className="app-shell">
      <div className={`app-topbar ${platform !== "darwin" ? "is-win" : ""}`}>
        <div className="topbar-title">
          <LumiPrismLogo size={18} />
          <span>
            {APP_NAME} {isEn ? "" : `${APP_CN_NAME} `}v{APP_VERSION} · {isEn ? "Panasonic Lumix DC-S5 / S5D (V2.90)" : "松下 Lumix DC-S5 / S5D (V2.90)"}
          </span>
        </div>
        <div className="topbar-actions" style={{ display: "flex", gap: 8, alignItems: "center" }}>
          <button className="chip-btn" onClick={handleToggleLang} title="Switch Language / 切换语言">
            {isEn ? "中文" : "EN"}
          </button>
          <span className="badge badge-ok">
            {isEn
              ? `${totalActiveFeatures} ON · ${starredCount}/44 video favs`
              : `${totalActiveFeatures} 项开启 · ${starredCount}/44 视频收藏`}
          </span>
        </div>
      </div>

      <div className="app-body">
        <aside className="sidebar">
          <div className="brand-box">
            <LumiPrismLogo size={38} />
            <div>
              <div className="brand-name">
                {isEn ? APP_NAME : `${APP_NAME} ${APP_CN_NAME}`}
              </div>
              <div className="brand-sub">{isEn ? "S5 Firmware & Config Hub" : "S5 固件安装与配置中心"}</div>
            </div>
          </div>

          <nav className="nav-list">
            <button
              className={`nav-btn ${tab === "wizard" ? "active" : ""}`}
              onClick={() => setTab("wizard")}
            >
              <ArrowUpCircle size={17} />
              {isEn ? "Install & Upgrade" : "安装与升级向导"}
            </button>
            <button
              className={`nav-btn ${tab === "control_center" ? "active" : ""}`}
              onClick={() => setTab("control_center")}
            >
              <Sliders size={17} />
              {isEn ? "Control Center" : "控制中心同步配置"}
            </button>
            <button
              className={`nav-btn ${tab === "assets_usb" ? "active" : ""}`}
              onClick={() => setTab("assets_usb")}
            >
              <Palette size={17} />
              {isEn ? "Assets & Rescue" : "素材与官方还原工具"}
            </button>
            <button
              className={`nav-btn ${tab === "guide_about" ? "active" : ""}`}
              onClick={() => setTab("guide_about")}
            >
              <BookOpen size={17} />
              {isEn ? "Guide & Credits" : "操作速查与免责声明"}
            </button>
          </nav>

          <div className="sidebar-footer">
            <div style={{ fontSize: 11.5, color: "var(--text-muted)" }}>
              {isEn ? "SD: " : "SD 卡："}{sdRoot ? sdRoot.split(/[\\/]/).filter(Boolean).pop() : isEn ? "None" : "尚未选择"}
            </div>
            <div className="pill-row">
              <button className="chip-btn" onClick={handleToggleTheme}>
                {effectiveTheme === "dark" ? <Sun size={13} /> : <Moon size={13} />}
                {isEn ? (effectiveTheme === "dark" ? "Light" : "Dark") : effectiveTheme === "dark" ? "浅色模式" : "深色模式"}
              </button>
              <button
                className="chip-btn"
                onClick={() => window.s5Desktop?.openDistFolder()}
                title={isEn ? "Open firmware folder" : "打开固件文件目录，便于手动复制"}
              >
                <FolderOpen size={13} />
                {isEn ? "Dist" : "固件目录"}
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
                  <h1 className="page-title">{isEn ? "Install & Upgrade Wizard" : "安装与升级向导"}</h1>
                  <p className="page-desc">
                    {isEn
                      ? "First-time install requires one USB-C unlock; afterward, upgrades only copy files to your SD card."
                      : "首次安装需先用 USB-C 连电脑解锁一次；刷入底座后，今后升级只需拷贝文件到 SD 卡。"}
                  </p>
                  <p className="page-desc-note">
                    {isEn
                      ? "Never cross-flash over another custom firmware; restore official V2.90 first if migrating."
                      : "严禁与其他魔改固件混刷，迁移前请先刷回官方 V2.90 固件。"}
                  </p>
                </div>
                <button className="btn" onClick={() => setTab("control_center")}>
                  <Sliders size={15} /> {isEn ? "Configure" : "调整相机配置"}
                </button>
              </div>
              <div className="banner-warn" style={{ marginBottom: 14 }}>
                <div style={{ display: "flex", alignItems: "center", gap: 6 }}>
                  <AlertTriangle size={14} color="var(--accent)" />
                  <span>
                    {isEn
                      ? "Do NOT cross-flash over Luminol or another custom firmware! Restore official S5___V29.bin and clean old S5_MOD.BIN / S5_CC.CFG / MODS/ first."
                      : "切勿从 Luminol 或其他第三方魔改固件直接混刷！请先刷回官方 S5___V29.bin 并清理旧 SD 卡上的 S5_MOD.BIN / S5_CC.CFG / MODS/。"}
                  </span>
                </div>
              </div>

              <div className="wizard-mode-grid">
                <button
                  className={`wizard-mode-card ${wizardFlow === "first_install" ? "active" : ""}`}
                  onClick={() => setWizardFlow("first_install")}
                >
                  <div style={{ display: "flex", alignItems: "center", justifyContent: "space-between" }}>
                    <strong style={{ fontSize: 15.5 }}>{isEn ? "First-Time Install" : "首次安装"}</strong>
                    <span className="badge badge-warn">{isEn ? "4 steps · USB-C required" : "共 4 步 · 需 USB-C"}</span>
                  </div>
                  <span style={{ fontSize: 12.5, color: "var(--text-muted)" }}>
                    {isEn
                      ? "Stock V2.90 body: write SD card to Slot 1 → enter USB Service Mode for one-time unlock → keep powered ON and run in-camera Version Update."
                      : "原厂 V2.90 机身：先写好 SD 卡插回卡槽 1 → 相机进服务模式连 USB-C 解锁一次 → 保持开机在机内「版本显示」点击更新。"}
                  </span>
                </button>

                <button
                  className={`wizard-mode-card ${wizardFlow === "upgrade" ? "active" : ""}`}
                  onClick={() => setWizardFlow("upgrade")}
                >
                  <div style={{ display: "flex", alignItems: "center", justifyContent: "space-between" }}>
                    <strong style={{ fontSize: 15.5 }}>{isEn ? "Upgrade Existing" : "旧版本升级"}</strong>
                    <span className="badge badge-ok">{isEn ? "No USB · 10 sec" : "免连电脑 · 10 秒完成"}</span>
                  </div>
                  <span style={{ fontSize: 12.5, color: "var(--text-muted)" }}>
                    {isEn
                      ? "Already on our base: overwrite Core + 8 plugins on SD while keeping your S5_CC.CFG and LUTs; optional base update runs in-camera."
                      : "已装过本固件底座：直接覆写 SD 卡上的核心与 8 个插件，默认保留你原有的配置和 LUT；如需更新底座也可直接机内刷入。"}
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
                        <strong>{isEn ? "Insert camera SD card and select its root folder" : "把相机 SD 卡插入电脑，选择 SD 卡根目录"}</strong>
                        <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 2 }}>
                          {isEn ? (
                            <>Select the top-level card root (e.g. <code>/Volumes/LUMIX</code> on macOS, <code>E:\</code> on Windows), not DCIM.</>
                          ) : (
                            <>选中存储卡最顶层目录（macOS 如 <code>/Volumes/LUMIX</code>，Windows 如 <code>E:\</code>），不要选进 DCIM 文件夹。</>
                          )}
                        </div>
                      </div>
                      <button className="btn btn-primary" onClick={handlePickSdCard}>
                        <FolderOpen size={15} /> {isEn ? "Select SD Card" : "选择 SD 卡"}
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
                          {isEn ? "Selected: " : "已选目录："}<strong>{sdRoot}</strong>
                        </div>
                        {sdProbe && (
                          <div style={{ marginTop: 6, display: "flex", flexDirection: "column", gap: 6 }}>
                            <div style={{ display: "flex", flexWrap: "wrap", gap: 8, alignItems: "center" }}>
                              <span className={`badge ${sdProbe.hasCoreMod ? "badge-ok" : "badge-warn"}`}>
                                {sdProbe.hasCoreMod
                                  ? isEn
                                    ? `Core Detected (${sdProbe.installedPlugins.length}/8 plugins)`
                                    : `检测到已有核心 (${sdProbe.installedPlugins.length}/8 插件)`
                                  : isEn
                                  ? "Fresh SD Card"
                                  : "全新 SD 卡"}
                              </span>
                              {sdProbe.hasConfigFile && (
                                <span className={`badge ${sdProbe.configValid === false ? "badge-warn" : "badge-ok"}`}>
                                  {sdProbe.configValid === false
                                    ? isEn ? "S5_CC.CFG Checksum Invalid" : "S5_CC.CFG 校验异常"
                                    : isEn ? "S5_CC.CFG Present" : "检测到已有配置 S5_CC.CFG"}
                                </span>
                              )}
                              {(sdProbe.lutCount ?? 0) > 0 && (
                                <span className="badge">{sdProbe.lutCount} LUT</span>
                              )}
                              {(sdProbe.afModelCount ?? 0) > 0 && (
                                <span className="badge">{sdProbe.afModelCount} {isEn ? "AI AF" : "AI 模型"}</span>
                              )}
                              {(sdProbe.s5p3Count ?? 0) > 0 && (
                                <span className="badge">{sdProbe.s5p3Count} S5P3</span>
                              )}
                              {sdProbe.hasConfigFile && sdProbe.configValid !== false && (
                                <button className="link-btn" onClick={handleReadCfgFromSd}>
                                  {isEn ? "Load SD Config into App" : "读取卡内配置到桌面端"}
                                </button>
                              )}
                            </div>
                            {sdProbe.diagnostics && sdProbe.diagnostics.length > 0 && (
                              <div style={{ display: "flex", flexDirection: "column", gap: 4, marginTop: 2 }}>
                                {sdProbe.diagnostics.map((d) => (
                                  <div
                                    key={d.code}
                                    style={{
                                      fontSize: 11.5,
                                      display: "flex",
                                      alignItems: "center",
                                      gap: 6,
                                      color:
                                        d.level === "error"
                                          ? "var(--red, #ef4444)"
                                          : d.level === "warn"
                                          ? "var(--accent)"
                                          : "var(--green, #22c55e)",
                                    }}
                                  >
                                    {d.level === "ok" ? <CheckCircle2 size={13} /> : <AlertTriangle size={13} />}
                                    <span>{isEn ? d.en : d.zh}</span>
                                  </div>
                                ))}
                              </div>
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
                        ? isEn ? "Write Base, Core, 8 Plugins & Config to SD Card" : "一键写入底座、核心、插件与默认配置到 SD 卡"
                        : isEn ? "Choose upgrade options and update Core & Plugins" : "选择升级选项，一键更新核心与插件"}
                    </strong>

                    {wizardFlow === "first_install" ? (
                      <div style={{ marginTop: 8, fontSize: 12.5, color: "var(--text-muted)", lineHeight: 1.65 }}>
                        {isEn ? (
                          <>
                            Bundled base <code>S5___V30.bin</code>: {bundledBases.some((b) => b.available) ? "Ready" : "Missing"} · Writes <code>S5___V30.bin</code>, Core <code>S5_MOD.BIN</code>, 8 <code>S5_MODS/*.S5P</code> plugins, <code>S5_CC.CFG</code> ({totalActiveFeatures} ON){useBundledAfModels ? `, and ${afModelPaths.length || bundledAfModels.length} AI AF models` : ""}. Insert SD into <strong>Slot 1</strong> afterward.
                          </>
                        ) : (
                          <>
                            内置底座 <code>S5___V30.bin</code>：{bundledBases.some((b) => b.available) ? "已就绪" : "未找到"} · 将写入底座 <code>S5___V30.bin</code>、核心 <code>S5_MOD.BIN</code>、8 个 <code>S5_MODS/*.S5P</code> 插件、<code>S5_CC.CFG</code>（{totalActiveFeatures} 项开启）{useBundledAfModels ? `及 ${afModelPaths.length || bundledAfModels.length} 个 AI 对焦模型` : ""}。写完后请插回相机 <strong>卡槽 1</strong>。
                          </>
                        )}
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
                            {isEn ? (
                              <><strong>Preserve existing S5_CC.CFG & LUTs on SD</strong> (update Core & plugins only)</>
                            ) : (
                              <><strong>保留 SD 卡原有的 S5_CC.CFG 配置和 LUT</strong>（只更新核心与插件，不覆盖机内设置）</>
                            )}
                          </span>
                        </label>
                        <label style={{ display: "flex", alignItems: "center", gap: 8, fontSize: 13, cursor: "pointer" }}>
                          <input
                            type="checkbox"
                            checked={upgradeAlsoBase}
                            onChange={(e) => setUpgradeAlsoBase(e.target.checked)}
                          />
                          <span>
                            {isEn ? (
                              <><strong>Also write base <code>S5___V30.bin</code></strong> (needed if updating base via Setup → Version Disp. → Update; no USB needed)</>
                            ) : (
                              <><strong>同时写入底座文件 <code>S5___V30.bin</code></strong>（如需在机内「设置 → 版本显示 → 版本更新」升级底座必须勾选；仅升级插件可取消）</>
                            )}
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
                          ? isEn ? "Writing & Verifying..." : "正在写入并校验..."
                          : wizardFlow === "first_install"
                          ? isEn ? "Write Install SD Card" : "一键写入安装 SD 卡"
                          : upgradeAlsoBase
                          ? isEn ? "Upgrade SD Card (incl. S5___V30.bin)" : "一键升级 SD 卡（含底座 S5___V30.bin）"
                          : isEn ? "Hot-Upgrade Plugins Only (No Base)" : "一键热升级插件（不含底座）"}
                      </button>
                      <label style={{ display: "inline-flex", alignItems: "center", gap: 6, fontSize: 12.5, color: "var(--text-muted)", cursor: "pointer" }}>
                        <input
                          type="checkbox"
                          checked={autoEject}
                          onChange={(e) => setAutoEject(e.target.checked)}
                        />
                        {isEn ? "Safely eject SD card after verification" : "写入完成后自动安全弹出 SD 卡"}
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
                      <strong>{isEn ? "Enter USB Service Mode & Run One-Time Unlock" : "按图示进入「USB 服务模式」并执行首次安装解锁"}</strong>
                      <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 3 }}>
                        {isEn ? (
                          <>Insert the prepared SD card into <strong>Slot 1</strong>, follow the animated guide below to enter Service Mode, and connect USB-C. Only needed once on first install.</>
                        ) : (
                          <>先把刚写好的 SD 卡插回相机 <strong>卡槽 1</strong>，按下方实拍动画进入服务模式并连接 USB-C。此步骤仅首次安装需要，刷入底座后以后升级不再需要连电脑。</>
                        )}
                        {winDriver?.status === "needs_zadig" && (
                          <span style={{ color: "var(--accent)", marginLeft: 6 }}>
                            {isEn ? `Windows note: ${winDriver.detailEn}` : `Windows 提示：${winDriver.detailZh}`}
                          </span>
                        )}
                      </div>

                      <LumixButtonGuide lang={lang} active={tab === "wizard" && wizardFlow === "first_install"}>
                        <div style={{ display: "flex", gap: 8, flexWrap: "wrap", alignItems: "center" }}>
                          <button className="btn" disabled={usbBusy} onClick={handleUsbConnect}>
                            <Usb size={14} /> {isEn ? "1. Detect & Connect" : "1. 检测并连接相机"}
                          </button>
                          <button className="btn btn-primary" disabled={usbBusy} onClick={handleUsbBypass}>
                            {isEn ? "2. Run First-Install Unlock" : "2. 执行首次安装解锁"}
                          </button>
                          {platform === "win32" && (
                            <button className="btn" onClick={() => window.s5Desktop?.openExternal(ZADIG_URL)}>
                              <ExternalLink size={14} /> {isEn ? "Download Zadig" : "下载 Zadig 驱动"}
                            </button>
                          )}
                          {platform === "linux" && (
                            <button className="btn" disabled={usbBusy} onClick={handleInstallLinuxUdev}>
                              <ShieldCheck size={14} /> {isEn ? "Grant USB Permission (udev)" : "授权 USB 权限 (udev)"}
                            </button>
                          )}
                          {usbState && (
                            <span className={`badge ${usbState.connected ? "badge-ok" : "badge-warn"}`}>
                              {usbState.connected
                                ? isEn ? "Service Mode Connected" : "已连接服务模式"
                                : isEn ? "Camera Not Found" : "未检测到相机"}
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
                        ? isEn ? "Unplug USB while powered ON, then run Version Update in camera menu" : "保持开机拔掉 USB 线，在相机菜单「版本显示」中完成更新"
                        : upgradeAlsoBase
                        ? isEn ? "Insert into Slot 1 and run Version Update in camera menu" : "插回「卡槽 1」，在相机菜单「版本显示」中更新底座"
                        : isEn ? "Insert SD into Slot 1 and power on to use immediately" : "把 SD 卡插回相机「卡槽 1」，开机即可直接使用新版"}
                    </strong>
                    {wizardFlow === "first_install" ? (
                      <ol style={{ marginTop: 6, paddingLeft: 18, fontSize: 13, color: "var(--text-muted)", lineHeight: 1.75 }}>
                        {isEn ? (
                          <>
                            <li>Unplug USB-C right after unlock succeeds — <strong>do NOT power off or pull the battery</strong>.</li>
                            <li>Verify battery <strong>≥ 50%</strong> and SD in <strong>Slot 1</strong>, then open <strong>Setup (Wrench) → Version Disp. → Firmware Update → Yes</strong>.</li>
                            <li>Wait ~<strong>3 minutes</strong> (black screen blinks are normal — <strong>never cut power or eject SD</strong>) until automatic reboot.</li>
                            <li>Open <strong>Setup → Others → ControlCenter</strong>. You may delete <code>S5___V30.bin</code> afterward.</li>
                          </>
                        ) : (
                          <>
                            <li>解锁成功后直接拔掉 USB-C 线，<strong>切勿关机或拔电池</strong>（否则内存解锁会失效）。</li>
                            <li>确认电量 <strong>≥ 50%</strong> 且 SD 卡已在 <strong>卡槽 1</strong>，按 MENU 进 <strong>「设置（扳手图标）→ 版本显示 → 版本更新」</strong>，选 <strong>「是」</strong>。</li>
                            <li>等待约 <strong>3 分钟</strong>（黑屏闪烁属正常，<strong>切勿断电或拔卡</strong>），直至相机自动重启。</li>
                            <li>重启后进 <strong>「设置 → 其他 → 控制中心」</strong> 即可使用，之后可删掉卡上的 <code>S5___V30.bin</code>。</li>
                          </>
                        )}
                      </ol>
                    ) : upgradeAlsoBase ? (
                      <ol style={{ marginTop: 6, paddingLeft: 18, fontSize: 13, color: "var(--text-muted)", lineHeight: 1.75 }}>
                        {isEn ? (
                          <>
                            <li>Ensure battery <strong>≥ 50%</strong>, insert SD into <strong>Slot 1</strong>, and power on (no USB needed).</li>
                            <li>Open <strong>Setup → Version Disp. → Firmware Update → Yes</strong>.</li>
                            <li>Wait ~<strong>3 minutes</strong> for reboot; you may delete <code>S5___V30.bin</code> afterward.</li>
                          </>
                        ) : (
                          <>
                            <li>确认电池电量 <strong>≥ 50%</strong>，将 SD 卡插入 <strong>卡槽 1</strong> 并正常开机（无需连电脑）。</li>
                            <li>按 MENU 进入 <strong>「设置（扳手图标）→ 版本显示 → 版本更新」</strong>，选择 <strong>「是」</strong>。</li>
                            <li>等待约 <strong>3 分钟</strong>自动重启即可生效，之后可删掉卡上的 <code>S5___V30.bin</code>。</li>
                          </>
                        )}
                      </ol>
                    ) : (
                      <div style={{ marginTop: 6, fontSize: 13, color: "var(--text-muted)", lineHeight: 1.75 }}>
                        {isEn
                          ? "Insert SD into Slot 1 and power on (~1s load). Open Setup → Others → ControlCenter; exiting auto-saves S5_CC.CFG."
                          : "将 SD 卡插回卡槽 1 开机自动生效；在「设置 → 其他 → 控制中心」打开菜单，退出自动保存配置。"}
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
                    {isEn ? "Manual Copy Fallback (if SD auto-write is unavailable)" : "备用方案：如果桌面软件无法识别或写入 SD 卡，如何手动复制文件？"}
                  </div>
                  <div style={{ display: "flex", alignItems: "center", gap: 8 }}>
                    <button
                      className="btn"
                      onClick={(e) => {
                        e.stopPropagation();
                        window.s5Desktop?.openDistFolder();
                      }}
                    >
                      <FolderOpen size={14} /> {isEn ? "Open Dist Folder" : "打开本机固件目录"}
                    </button>
                    {showManualFallback ? <ChevronUp size={16} /> : <ChevronDown size={16} />}
                  </div>
                </div>

                {showManualFallback && (
                  <div style={{ marginTop: 12 }}>
                    <p style={{ fontSize: 12.5, color: "var(--text-muted)" }}>
                      {isEn
                        ? "Open the firmware folder and copy the files below to your SD card root (identical to one-click deploy):"
                        : "点击右上角「打开本机固件目录」，直接按下面对应位置手动把文件拖进 SD 卡根目录即可（效果与软件一键写卡完全一致）："}
                    </p>
                    <table className="manual-table">
                      <thead>
                        <tr>
                          <th>{isEn ? "File / Folder" : "文件 / 文件夹"}</th>
                          <th>{isEn ? "SD Destination" : "放到 SD 卡的位置"}</th>
                          <th>{isEn ? "When Needed" : "什么时候需要复制？"}</th>
                        </tr>
                      </thead>
                      <tbody>
                        <tr>
                          <td><code>S5___V30.bin</code></td>
                          <td><code>/S5___V30.bin</code></td>
                          <td>{isEn ? "First install or base upgrade only; delete after flashing" : "仅「首次安装」或「升级底座」时需要；刷完重启后可删除"}</td>
                        </tr>
                        <tr>
                          <td><code>S5_MOD.BIN</code></td>
                          <td><code>/S5_MOD.BIN</code></td>
                          <td>{isEn ? "Required on first install and every upgrade" : "首次安装 + 每次旧版升级都必须覆盖"}</td>
                        </tr>
                        <tr>
                          <td><code>S5_MODS/</code> (8 <code>.S5P</code>)</td>
                          <td><code>/S5_MODS/</code></td>
                          <td>{isEn ? "Required on first install and every upgrade" : "首次安装 + 每次旧版升级都必须覆盖"}</td>
                        </tr>
                        <tr>
                          <td><code>S5_CC.CFG</code></td>
                          <td><code>/S5_CC.CFG</code></td>
                          <td>{isEn ? "Optional: export from Control Center tab; keep existing on upgrade" : "可选：首次想套用桌面端预设时复制；旧版升级留着原文件即可保留配置"}</td>
                        </tr>
                        <tr>
                          <td><code>S5_AF/</code></td>
                          <td><code>/S5_AF/</code></td>
                          <td>{isEn ? "Optional: copy up to 5 AI AF models (ALL_SUBJECTS.BIN, HUMAN_EYE.BIN, etc.)" : "可选：使用自定义 AI 识别模型时复制 ALL_SUBJECTS.BIN、HUMAN_EYE.BIN 等 5 个模型文件"}</td>
                        </tr>
                      </tbody>
                    </table>
                  </div>
                )}
              </div>

              {/* Concise Disclaimer */}
              <div className="disclaimer-box">
                <div>
                  <strong>{isEn ? "Disclaimer: " : "免责声明："}</strong>
                  {isEn
                    ? "Targets Panasonic Lumix DC-S5 / DC-S5D (V2.90) and is unaffiliated with Panasonic."
                    : "本项目适用于松下 Lumix DC-S5 / DC-S5D (V2.90)，与松下官方无任何关联。"}
                </div>
                <div style={{ marginTop: 2 }}>
                  {isEn
                    ? "Keep battery ≥ 50% and never cut power or remove SD while flashing; official V2.90 recovery is always supported."
                    : "刷入底座前请确保电池电量 ≥ 50%，更新全程切勿断电或拔卡；随时可刷回官方 V2.90 还原。"}
                </div>
                <div style={{ marginTop: 2 }}>
                  {isEn
                    ? "Not all features are guaranteed on every lens or card; by using this software, you assume all associated risks."
                    : "不保证所有功能在所有环境下均正常可用，使用本软件即表示您理解并自行承担相应风险。"}
                </div>
              </div>
            </div>
          )}

          {/* ===================== TAB 2: 1:1 IN-CAMERA CONTROL CENTER MIRROR ===================== */}
          {tab === "control_center" && (
            <div>
              <div className="page-header" style={{ marginBottom: 14 }}>
                <div>
                  <h1 className="page-title">{isEn ? "In-Camera Control Center Mirror" : "相机控制中心同步配置"}</h1>
                  <p className="page-desc">
                    {isEn
                      ? "Categories, switches, and options match the in-camera Control Center and sync via S5_CC.CFG."
                      : "分类、开关与选项与相机内控制中心完全一致，调整后可直接写入 SD 卡或导出 S5_CC.CFG。"}
                  </p>
                  <p className="page-desc-note">
                    {isEn
                      ? "Note: Configure v1.2 KV3 extensions (LiDAR, watermark frames, menu language, S5P3 plugins) directly in-camera."
                      : "注：v1.2 扩展项（LiDAR、水印框、菜单语言、S5P3 插件管理等）请在机内控制中心设置。"}
                  </p>
                </div>
              </div>

              {/* Action Toolbar */}
              <div className="toolbar-bar">
                <button className="btn btn-primary" onClick={() => handleExportConfig("cfg")}>
                  <Download size={14} /> {isEn ? "Export S5_CC.CFG" : "导出 S5_CC.CFG"}
                </button>
                <button
                  className="btn"
                  disabled={!sdRoot || deployBusy}
                  onClick={() => handleDeploy("plugins_only", true)}
                  title={!sdRoot ? (isEn ? "Pick SD card in Wizard tab first" : "请先在「安装与升级向导」选择 SD 卡") : (isEn ? "Write config directly to SD card" : "将当前配置直接写入 SD 卡")}
                >
                  <HardDrive size={14} /> {isEn ? "Write to SD" : "写入到 SD 卡"}
                </button>
                <button className="btn" onClick={handleReadCfgFromSd}>
                  <RefreshCw size={14} /> {isEn ? "Read from SD" : "从 SD 卡读取"}
                </button>
                <button className="btn" onClick={handleImportConfig}>
                  <Upload size={14} /> {isEn ? "Import CFG" : "导入 S5_CC.CFG"}
                </button>
                <button className="btn" onClick={handleExportRecipe} title={isEn ? "Bundle color/LUT/frame settings (+ optional .cube) into one shareable recipe file" : "将当前直出色彩/LUT/胶片/边框（含可选 .cube）一键打包为单文件配方"}>
                  <Palette size={14} /> {isEn ? "Pack Recipe" : "打包胶片配方"}
                </button>
                <button className="btn" onClick={handleImportRecipe} title={isEn ? "Import & apply a .lumirecipe.json film recipe" : "一键导入并套用 .lumirecipe.json 胶片配方"}>
                  <Sparkles size={14} /> {isEn ? "Load Recipe" : "导入配方"}
                </button>
                <div style={{ flex: 1 }} />
                <button
                  className="btn"
                  onClick={() => {
                    setActiveRecipe(null);
                    setCfg(createRecommendedDefaultCcConfigV6());
                    setCfgNotice(isEn ? "Default preset restored." : "已恢复默认预设。");
                  }}
                >
                  <Sparkles size={14} /> {isEn ? "Default Preset" : "默认预设"}
                </button>
                <button
                  className="btn btn-danger"
                  onClick={() => {
                    setActiveRecipe(null);
                    setCfg(createDefaultCcConfigV6());
                    setCfgNotice(isEn ? "All switches reset to OFF." : "已重置为全部关闭。");
                  }}
                >
                  <RotateCcw size={14} /> {isEn ? "All OFF" : "全部关闭"}
                </button>
              </div>

              {/* Quick Scene Presets Bar (1:1 synced with in-camera Page 8 Row 15) */}
              <div
                style={{
                  display: "flex",
                  alignItems: "center",
                  flexWrap: "wrap",
                  gap: 8,
                  marginBottom: 12,
                  padding: "8px 12px",
                  borderRadius: 10,
                  background: "var(--bg-elev)",
                  border: "1px solid var(--border)",
                }}
              >
                <span style={{ fontSize: 12, fontWeight: 600, color: "var(--text-muted)", marginRight: 2 }}>
                  {isEn ? "Quick Scene Presets:" : "快捷场景预设："}
                </span>
                {SCENE_PRESETS.map((preset) => (
                  <button
                    key={preset.id}
                    className="chip-btn"
                    title={isEn ? preset.summaryEn : preset.summaryZh}
                    onClick={() => handleApplyScenePreset(preset.id)}
                  >
                    {isEn ? preset.labelEn : preset.labelZh}
                  </button>
                ))}
              </div>

              {cfgNotice && (
                <div className="banner-warn" style={{ display: "flex", alignItems: "center", justifyContent: "space-between" }}>
                  <span>{cfgNotice}</span>
                  <button className="link-btn" onClick={() => setCfgNotice("")}>
                    {isEn ? "Dismiss" : "关闭"}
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
                          {p.index + 1}. {isEn ? (PAGE_EN[p.id]?.title ?? p.title) : p.title}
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
                          {activePage.index + 1}. {isEn ? (PAGE_EN[activePage.id]?.title ?? activePage.title) : activePage.title}
                        </strong>
                        <div style={{ fontSize: 12.5, color: "var(--text-muted)", marginTop: 2 }}>
                          {isEn ? (PAGE_EN[activePage.id]?.subtitle ?? activePage.subtitle) : activePage.subtitle}
                        </div>
                      </div>
                      <span className="badge">{activePage.pluginFile}</span>
                    </div>

                    {activePage.items.map((item) => {
                      const val = item.get(cfg);
                      const isOn = item.kind === "range" ? val !== 0 : val > 0;
                      const enEntry = ITEM_EN[item.id];
                      const tipText = isEn ? (enEntry?.tip ?? "") : (item.tip ?? "");
                      return (
                        <div key={item.id} className={`cc-row ${isOn ? "active" : ""}`}>
                          <div className="cc-row-main">
                            <div className="cc-row-title">
                              <span className={`cc-dot ${isOn ? "on" : ""}`} />
                              <span>{isEn ? (enEntry?.title ?? item.title) : item.title}</span>
                            </div>
                            <div className="cc-row-desc">{isEn ? (enEntry?.desc ?? item.desc) : item.desc}</div>
                            {tipText && <div className="cc-row-tip">{tipText}</div>}
                          </div>

                          <div className="cc-control">
                            {item.kind === "toggle" || item.kind === "plugin_bit" ? (
                              <button
                                type="button"
                                className={`switch ${isOn ? "on" : ""}`}
                                style={{ border: "none", cursor: "pointer" }}
                                aria-label={isEn ? (enEntry?.title ?? item.title) : item.title}
                                onClick={() => setCfg((prev) => item.set(prev, isOn ? 0 : 1))}
                              />
                            ) : item.kind === "range" ? (
                              <div style={{ display: "flex", alignItems: "center", gap: 8 }}>
                                <input
                                  type="range"
                                  min={item.min ?? -50}
                                  max={item.max ?? 50}
                                  step={item.step ?? 1}
                                  value={val}
                                  onChange={(e) => setCfg((prev) => item.set(prev, Number(e.target.value)))}
                                  style={{ width: 120 }}
                                />
                                <span style={{ fontSize: 12, minWidth: 56, textAlign: "right", color: "var(--text-muted)" }}>
                                  {item.id === "synchro_hz_off"
                                    ? `${(60 + val * 0.1).toFixed(1)}Hz`
                                    : `${val}${item.unit ?? ""}`}
                                </span>
                              </div>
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
                                    {isEn ? (enEntry?.options?.[opt.value] ?? opt.label) : opt.label}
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
                            {isEn ? "44 Video Format Favorites" : "44 项视频规格收藏夹"}
                          </strong>
                          <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 2 }}>
                            {isEn ? (
                              <>Starred <strong>{starredCount} / {VIDEO_FORMAT_CATALOG.length}</strong> · Tagged by sensor crop (OG 3:2 / Full / APS-C). When Video Menu Filter is set to Favorites Only, camera shows only checked formats.</>
                            ) : (
                              <>已收藏 <strong>{starredCount} / {VIDEO_FORMAT_CATALOG.length}</strong> 项 · 每档均标明传感器画幅（OG 3:2 / Full / APS-C / APS-C 4:3）。当上方「原机视频菜单显示筛选」设为「仅显收藏规格」时，相机原生菜单只显示打勾规格。</>
                            )}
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
                            {isEn ? "Stock Formats Only" : "仅官方规格"}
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
                                  <span>{isEn ? grp.titleEn : grp.titleZh}</span>
                                  {grp.id === "3K" && (
                                    <span className="badge badge-warn">{isEn ? "2880×1920 3:2 Low Rolling Shutter" : "2880×1920 3:2 低果冻"}</span>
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
                                            <span>{isEn ? ent.labelEn : ent.labelZh}</span>
                                            <span
                                              className={`badge ${ent.sensorArea === "OG 3:2" ? "badge-ok" : ent.sensorArea.startsWith("APS-C") ? "badge-warn" : ""}`}
                                            >
                                              {ent.sensorArea}
                                            </span>
                                            {ent.official && <span className="badge">{isEn ? "Stock" : "官方"}</span>}
                                            {ent.allI && <span className="badge badge-warn">ALL-I</span>}
                                          </div>
                                          <div style={{ fontSize: 11.5, color: "var(--text-muted)", marginTop: 2 }}>
                                            {isEn ? `${ent.sensorArea} · ${ent.labelEn}` : ent.detailZh}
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
                  <h1 className="page-title">{isEn ? "Assets & Official Recovery" : "个人素材与官方还原工具"}</h1>
                  <p className="page-desc">
                    {isEn
                      ? "Manage custom 3D LUTs, menu wallpapers, WAV SFX, AI AF models, and optional plugins."
                      : "管理自定义 LUT、菜单壁纸、提示音、AI 对焦模型与可选插件。"}
                  </p>
                  <p className="page-desc-note">
                    {isEn
                      ? "Need to revert to stock? Build an official Panasonic V2.90 recovery SD card below."
                      : "如需回退松下官方原厂固件，可在下方一键制作官方还原 SD 卡。"}
                  </p>
                </div>
                <div style={{ display: "flex", gap: 8 }}>
                  {(lutPaths.length > 0 || activeRecipe || menuBgPath || soundPaths.length > 0 || afModelPaths.length > 0 || s5p3ModPaths.length > 0) && (
                    <button
                      className="btn"
                      onClick={() => {
                        setLutPaths([]);
                        setLutChecks([]);
                        setActiveRecipe(null);
                        setMenuBgPath("");
                        setSoundPaths([]);
                        setAfModelPaths([]);
                        setS5p3ModPaths([]);
                      }}
                    >
                      <RotateCcw size={14} /> {isEn ? "Clear Selection" : "清空已选素材"}
                    </button>
                  )}
                  <button
                    className="btn btn-primary"
                    disabled={!sdRoot || deployBusy}
                    onClick={() => handleDeploy("plugins_only", Boolean(activeRecipe), !activeRecipe)}
                    title={!sdRoot ? (isEn ? "Pick SD card in Wizard tab first" : "请先在「安装与升级向导」选择 SD 卡") : ""}
                  >
                    <HardDrive size={14} />{" "}
                    {deployBusy
                      ? isEn ? "Syncing..." : "正在同步..."
                      : activeRecipe
                      ? isEn ? "Sync Recipe & Assets to SD" : "同步配方配置与素材到 SD 卡"
                      : isEn ? "Sync Assets to SD" : "同步素材到 SD 卡"}
                  </button>
                </div>
              </div>

              {cfgNotice && (
                <div className="banner-warn" style={{ display: "flex", alignItems: "center", justifyContent: "space-between", marginBottom: 14 }}>
                  <span>{cfgNotice}</span>
                  <button className="link-btn" onClick={() => setCfgNotice("")}>
                    {isEn ? "Dismiss" : "关闭"}
                  </button>
                </div>
              )}

              {deployLog.length > 0 && (
                <div className="log-box" style={{ marginBottom: 14 }}>
                  {deployLog.join("\n")}
                </div>
              )}

              <div className="card">
                <div className="card-title">
                  <Palette size={17} color="var(--accent)" /> {isEn ? "Personal Assets Sync" : "个人素材同步"}
                </div>
                <div className="assets-sync-grid">
                  {/* Left Column (P10): AI AF Models (auto-sync ON by default) & Optional/Experimental S5P3 Plugins */}
                  <div style={{ padding: 14, borderRadius: 10, border: "1px solid var(--border)", background: "var(--bg-elev)", display: "flex", flexDirection: "column", justifyContent: "space-between", gap: 12 }}>
                    <div>
                      <div style={{ display: "flex", alignItems: "center", justifyContent: "space-between", gap: 8 }}>
                        <strong>{isEn ? "AI AF Models & Optional Plugins" : "AI 对焦模型与实验性插件"}</strong>
                        <span className="badge badge-ok">
                          {isEn
                            ? `${afModelPaths.length > 0 ? afModelPaths.length : useBundledAfModels ? bundledAfModels.length : 0} AI · ${s5p3ModPaths.length} S5P3`
                            : `AI ${afModelPaths.length > 0 ? afModelPaths.length : useBundledAfModels ? bundledAfModels.length : 0} 个 · 插件 ${s5p3ModPaths.length} 个`}
                        </span>
                      </div>
                      <label style={{ display: "flex", alignItems: "center", gap: 8, fontSize: 12.5, marginTop: 10, cursor: "pointer" }}>
                        <input
                          type="checkbox"
                          checked={useBundledAfModels}
                          onChange={(e) => {
                            setUseBundledAfModels(e.target.checked);
                            if (!e.target.checked) setAfModelPaths([]);
                          }}
                        />
                        <span>
                          {isEn
                            ? `Auto-copy ${bundledAfModels.length || 5} bundled AI AF models to SD S5_AF/`
                            : `写卡时默认复制内置 ${bundledAfModels.length || 5} 个 AI 对焦模型到 SD 卡 S5_AF/`}
                        </span>
                      </label>
                      <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 6, lineHeight: 1.55 }}>
                        {isEn
                          ? "Click any optional/experimental plugin chip below to include it in SD MODS/, or open the built-in folder to pick custom files."
                          : "可选或实验性插件默认不复制；点按下方标签即可勾选同步到 SD 卡 MODS/，或点击按钮从内置目录手动挑选。"}
                      </div>
                      <div style={{ display: "flex", gap: 6, flexWrap: "wrap", marginTop: 10 }}>
                        {OPTIONAL_S5P3_PLUGINS.map((op) => {
                          const bundled = bundledS5p3Mods.find((b) => b.filename.toUpperCase() === op.filename.toUpperCase());
                          const isSelected = s5p3ModPaths.some(
                            (p) => p.split(/[\\/]/).pop()?.toUpperCase() === op.filename.toUpperCase()
                          );
                          return (
                            <button
                              key={op.filename}
                              type="button"
                              title={isEn ? `${op.nameEn}: ${op.summaryEn}` : `${op.nameZh}：${op.summaryZh}`}
                              className={`s5p3-chip ${op.experimental ? "experimental" : ""} ${isSelected ? "selected" : ""}`}
                              onClick={() => {
                                if (isSelected) {
                                  setS5p3ModPaths((prev) =>
                                    prev.filter((p) => p.split(/[\\/]/).pop()?.toUpperCase() !== op.filename.toUpperCase())
                                  );
                                } else if (bundled) {
                                  setS5p3ModPaths((prev) => [...prev, bundled.fullPath]);
                                }
                              }}
                            >
                              {isSelected ? "✓ " : ""}
                              {op.filename}
                              {op.experimental ? (isEn ? " [EXP]" : " [实验]") : ""}
                            </button>
                          );
                        })}
                      </div>
                    </div>
                    <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
                      <button
                        className="btn"
                        onClick={async () => {
                          const res = await window.s5Desktop?.pickFiles({
                            title: isEn ? "Select AI AF Model .BIN Files" : "选择 AI 对焦模型 .BIN 文件",
                            extensions: ["bin", "BIN"],
                            multi: true,
                            defaultFolder: "af",
                          });
                          if (res?.length) {
                            setAfModelPaths(res);
                            setUseBundledAfModels(true);
                          }
                        }}
                      >
                        {isEn ? "Select AI Models" : "选择 AI 模型"}
                      </button>
                      <button
                        className="btn"
                        onClick={async () => {
                          const res = await window.s5Desktop?.pickFiles({
                            title: isEn ? "Select Experimental S5P3 Plugins" : "选择实验性 S5P3 插件",
                            extensions: ["s5p", "S5P"],
                            multi: true,
                            defaultFolder: "mods",
                          });
                          if (res?.length) {
                            setS5p3ModPaths((prev) => {
                              const seen = new Set(prev.map((p) => p.split(/[\\/]/).pop()?.toUpperCase()));
                              const merged = [...prev];
                              for (const fp of res) {
                                const key = fp.split(/[\\/]/).pop()?.toUpperCase();
                                if (key && !seen.has(key)) {
                                  seen.add(key);
                                  merged.push(fp);
                                }
                              }
                              return merged;
                            });
                          }
                        }}
                      >
                        {isEn ? "Select Plugins" : "选择实验性插件"}
                      </button>
                    </div>
                  </div>

                  {/* Right Column (P10): Top = Custom 3D LUT, Bottom = Menu Wallpaper & WAV SFX */}
                  <div className="assets-sync-right">
                    <div style={{ flex: 1, padding: 14, borderRadius: 10, border: "1px solid var(--border)", background: "var(--bg-elev)" }}>
                      <strong>{isEn ? "Custom 3D LUTs (.cube)" : "自定义 3D LUT"}</strong>
                      <div style={{ fontSize: 12, color: "var(--text-muted)", margin: "4px 0 10px" }}>
                        {isEn
                          ? `Syncs to SD LUT/ folder with automatic 9³/17³/33³/65³ validation. Selected: ${lutPaths.length}.`
                          : `同步至 SD 卡 LUT/ 目录，写卡前自动检验 9³/17³/33³/65³ 网格。已选 ${lutPaths.length} 个。`}
                      </div>
                      <button
                        className="btn"
                        onClick={async () => {
                          const res = await window.s5Desktop?.pickFiles({
                            title: isEn ? "Select .cube 3D LUT Files" : "选择 .cube LUT 文件",
                            extensions: ["cube", "CUBE"],
                            multi: true,
                          });
                          if (res?.length) {
                            setActiveRecipe(null);
                            setLutPaths(res);
                            const checks = await window.s5Desktop?.inspectCubeFiles?.(res);
                            if (Array.isArray(checks)) setLutChecks(checks);
                          }
                        }}
                      >
                        {isEn ? "Select .cube Files" : "选择 .cube 文件"}
                      </button>
                      {lutChecks.length > 0 && (
                        <div style={{ marginTop: 10, display: "flex", flexDirection: "column", gap: 4, maxHeight: 110, overflowY: "auto" }}>
                          {lutChecks.map((c) => (
                            <div
                              key={c.filePath}
                              style={{
                                fontSize: 11.5,
                                display: "flex",
                                alignItems: "center",
                                gap: 6,
                                color:
                                  c.level === "error"
                                    ? "var(--red, #ef4444)"
                                    : c.level === "warn"
                                    ? "var(--accent)"
                                    : "var(--green, #22c55e)",
                              }}
                            >
                              {c.level === "ok" ? <CheckCircle2 size={12} /> : <AlertTriangle size={12} />}
                              <span>
                                <strong>{c.filename}</strong>: {isEn ? c.messageEn : c.messageZh}
                              </span>
                            </div>
                          ))}
                        </div>
                      )}
                    </div>

                    <div style={{ flex: 1, padding: 14, borderRadius: 10, border: "1px solid var(--border)", background: "var(--bg-elev)" }}>
                      <strong>{isEn ? "Menu Wallpaper & Custom SFX" : "菜单壁纸与自定义提示音"}</strong>
                      <div style={{ fontSize: 12, color: "var(--text-muted)", margin: "4px 0 10px" }}>
                        {isEn
                          ? `Wallpaper: ${menuBgPath ? menuBgPath.split(/[\\/]/).pop() : "None"} · SFX: ${soundPaths.length} WAV`
                          : `壁纸：${menuBgPath ? menuBgPath.split(/[\\/]/).pop() : "未选择"} ｜ 提示音：${soundPaths.length} 个 WAV`}
                      </div>
                      <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
                        <button
                          className="btn"
                          onClick={async () => {
                            const res = await window.s5Desktop?.pickFiles({
                              title: isEn ? "Select MENU_BG.BIN" : "选择 MENU_BG.BIN",
                              extensions: ["bin", "BIN"],
                              multi: false,
                              defaultFolder: "dist",
                            });
                            if (res?.[0]) setMenuBgPath(res[0]);
                          }}
                        >
                          {isEn ? "Select Wallpaper" : "选择壁纸"}
                        </button>
                        <button
                          className="btn"
                          onClick={async () => {
                            const res = await window.s5Desktop?.pickFiles({
                              title: isEn ? "Select WAV Sound Effects" : "选择 WAV 提示音",
                              extensions: ["wav", "WAV"],
                              multi: true,
                            });
                            if (res?.length) setSoundPaths(res);
                          }}
                        >
                          {isEn ? "Select WAV SFX" : "选择 WAV 音效"}
                        </button>
                      </div>
                    </div>
                  </div>
                </div>
              </div>

              <LutPreviewPanel
                isEn={isEn}
                lutPaths={lutPaths}
                activeCubeText={
                  activeRecipe?.embeddedCube
                    ? {
                        filename: activeRecipe.embeddedCube.originalFilename,
                        content: activeRecipe.embeddedCube.content,
                      }
                    : null
                }
              />

              <div className="card">
                <div className="card-title">
                  <Sparkles size={17} color="var(--accent)" /> {isEn ? "One-Click Film Recipe Packager" : "直出胶片配方打包与分享"}
                </div>
                <p style={{ fontSize: 12.5, color: "var(--text-muted)", marginBottom: 10 }}>
                  {isEn
                    ? "Bundles your active color engine, LUT slot/strength/dither, dual LUT, 81-wavelength film stock, Polaroid frame, beauty, and the first selected .cube LUT into one portable shareable file."
                    : "一键打包当前色彩引擎、内置/自定义 LUT 槽位、强度、4×4 抖动、双 LUT、81 波长胶片、相框、美颜及首枚已选 .cube 文件为单文件配方，发给朋友即可一键导入同步写卡。"}
                </p>
                <div style={{ display: "flex", gap: 10, flexWrap: "wrap", alignItems: "center" }}>
                  <input
                    type="text"
                    value={recipeName}
                    onChange={(e) => setRecipeName(e.target.value)}
                    placeholder={isEn ? "Recipe name..." : "输入配方名称（如 富士负片扫街）"}
                    style={{
                      padding: "7px 10px",
                      borderRadius: 8,
                      border: "1px solid var(--border)",
                      background: "var(--bg-elev)",
                      color: "var(--text)",
                      minWidth: 220,
                      fontSize: 13,
                    }}
                  />
                  <button className="btn btn-primary" onClick={handleExportRecipe}>
                    <Download size={14} /> {isEn ? "Pack & Export Recipe" : "一键打包导出配方"}
                  </button>
                  <button className="btn" onClick={handleImportRecipe}>
                    <Upload size={14} /> {isEn ? "Import & Apply Recipe" : "导入并套用配方"}
                  </button>
                  {activeRecipe && (
                    <span className="badge badge-ok">
                      {isEn
                        ? `Active: ${activeRecipe.name}${activeRecipe.embeddedCube ? ` (+${activeRecipe.embeddedCube.sdFilename})` : ""}`
                        : `当前已载入：${activeRecipe.name}${activeRecipe.embeddedCube ? `（含 ${activeRecipe.embeddedCube.sdFilename}）` : ""}`}
                    </span>
                  )}
                </div>
              </div>

              <div className="card">
                <div className="card-title">
                  <ShieldCheck size={17} color="var(--green)" /> {isEn ? "Restore Official Panasonic V2.90 Firmware" : "一键无损回退松下官方 V2.90 固件"}
                </div>
                <p style={{ fontSize: 13, color: "var(--text-muted)", marginBottom: 12 }}>
                  {isEn
                    ? "Verified official DC-S5 (MC801) V2.90 SHA-256: "
                    : "官方原版 DC-S5 (MC801) V2.90 校验 SHA-256："}
                  <code style={{ fontSize: 11.5 }}>{OFFICIAL_V29_SHA256}</code>
                </p>
                <div style={{ display: "flex", gap: 10, flexWrap: "wrap", alignItems: "center" }}>
                  <button className="btn" onClick={() => window.s5Desktop?.openExternal(PANASONIC_V29_URL)}>
                    <ExternalLink size={14} /> {isEn ? "Download Official V2.90" : "前往松下官网下载 V2.90"}
                  </button>
                  <button className="btn" onClick={handlePickV29}>
                    <FolderOpen size={14} /> {isEn ? "Pick Official S5___V29.bin" : "选择官方 S5___V29.bin"}
                  </button>
                  <button className="btn btn-primary" disabled={!v29Path || !sdRoot || rescueBusy} onClick={handleMakeRescueSd}>
                    {rescueBusy ? (isEn ? "Building..." : "正在制作...") : (isEn ? "Build Official Recovery SD" : "制作官方还原 SD 卡")}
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
                  <Usb size={17} color="var(--cyan)" /> {isEn ? "USB Service Mode Unlock & Diagnostics" : "USB 相机解锁与诊断工具"}
                </div>
                <p style={{ fontSize: 12.5, color: "var(--text-muted)", marginBottom: 10 }}>
                  {isEn
                    ? "Unlock firmware verification over USB-C before first install, or inspect camera connection."
                    : "用于首次安装前通过 USB-C 解锁固件校验，或查看相机连接状态。"}
                  {winDriver?.status === "needs_zadig" && (
                    <span style={{ color: "var(--accent)", marginLeft: 6 }}>
                      {isEn ? `Windows note: ${winDriver.detailEn}` : `Windows 提示：${winDriver.detailZh}`}
                    </span>
                  )}
                </p>
                <div style={{ display: "flex", gap: 8, flexWrap: "wrap" }}>
                  <button className="btn" disabled={usbBusy} onClick={handleUsbConnect}>
                    <Usb size={14} /> {isEn ? "Detect & Connect" : "检测并连接相机"}
                  </button>
                  <button className="btn" disabled={usbBusy} onClick={handleUsbBypass}>
                    {isEn ? "Run First-Install Unlock" : "执行首次安装解锁"}
                  </button>
                  <button className="btn" disabled={usbBusy} onClick={handleUsbRestore}>
                    {isEn ? "Restore Stock Flag" : "恢复原始状态"}
                  </button>
                  {platform === "win32" && (
                    <button className="btn" onClick={() => window.s5Desktop?.openExternal(ZADIG_URL)}>
                      <ExternalLink size={14} /> {isEn ? "Download Zadig Driver" : "下载 Zadig 驱动工具"}
                    </button>
                  )}
                  {platform === "linux" && (
                    <button className="btn" disabled={usbBusy} onClick={handleInstallLinuxUdev}>
                      <ShieldCheck size={14} /> {isEn ? "Grant USB Permission (udev)" : "授权 USB 权限 (udev)"}
                    </button>
                  )}
                </div>
                {usbState && (
                  <div style={{ marginTop: 8, fontSize: 12.5 }}>
                    {isEn
                      ? `Status: ${usbState.connected ? "DC-S5 Connected" : "Camera Not Detected"}`
                      : `连接状态：${usbState.connected ? "已连接 DC-S5" : "未检测到相机"}`}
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
                  <h1 className="page-title">{isEn ? "Quick Guide, Disclaimer & Credits" : "操作速查与免责声明"}</h1>
                  <p className="page-desc">
                    {isEn
                      ? "In-camera button cheatsheet, disclaimer, and open-source credits."
                      : "机内按键速查、免责声明与开源致谢。"}
                  </p>
                  <p className="page-desc-note">
                    {isEn
                      ? "For architecture details, see docs/DEVELOPER_ARCHITECTURE.en.md in the repository."
                      : "底层技术文档见项目仓库 docs/DEVELOPER_ARCHITECTURE.md。"}
                  </p>
                </div>
                <button className="btn" onClick={handleCheckUpdate}>
                  <RefreshCw size={14} /> {isEn ? "Check Updates" : "检查新版"}
                </button>
              </div>

              {releaseInfo && (
                <div className="banner-warn" style={{ display: "flex", alignItems: "center", justifyContent: "space-between", gap: 10 }}>
                  <span>
                    {!releaseInfo.ok
                      ? (isEn ? `Update check failed: ${releaseInfo.error || "Network error or GitHub API rate limit"}` : `检查更新失败：${releaseInfo.error || "网络异常或 GitHub API 限流"}`)
                      : releaseInfo.hasUpdate
                      ? (isEn ? `New version v${releaseInfo.latestVersion} available!` : `发现新版本 v${releaseInfo.latestVersion}！`)
                      : (isEn ? `You are on the latest version v${APP_VERSION}.` : `当前已是最新版本 v${APP_VERSION}。`)}
                  </span>
                  {releaseInfo.ok && releaseInfo.hasUpdate && (releaseInfo.matchedAssetUrl || releaseInfo.releaseUrl) && (
                    <button
                      className="btn btn-primary"
                      onClick={() => window.s5Desktop?.openExternal(releaseInfo.matchedAssetUrl || releaseInfo.releaseUrl)}
                    >
                      <ExternalLink size={14} /> {isEn ? "Download" : "前往下载"}
                    </button>
                  )}
                </div>
              )}

              <div className="card">
                <div className="card-title">
                  <CheckCircle2 size={17} color="var(--green)" /> {isEn ? "In-Camera Control Center Button Cheatsheet" : "相机内控制中心按键速查"}
                </div>
                <div className="grid-2" style={{ fontSize: 13 }}>
                  {isEn ? (
                    <>
                      <div>
                        <div>• <strong>Open Control Center</strong>: Setup → Others → <code>ControlCenter</code></div>
                        <div>• <strong>Switch Category Page</strong>: Front Dial or Rear Upper Dial</div>
                        <div>• <strong>Move Cursor Up / Down</strong>: Rear Control Wheel or D-Pad Up/Down</div>
                        <div>• <strong>Toggle / Open Picker</strong>: SET button or D-Pad Left/Right</div>
                      </div>
                      <div>
                        <div>• <strong>Item Help Overlay</strong>: Press <code>DISP</code></div>
                        <div>• <strong>Touch Screen</strong>: Tap any row or swipe up/down smoothly</div>
                        <div>• <strong>Auto-Save & Auto-Load</strong>: Saves to SD on exit; loads automatically on boot</div>
                        <div>• <strong>Instant Shoot Exit</strong>: Half-press shutter to exit and focus immediately</div>
                      </div>
                    </>
                  ) : (
                    <>
                      <div>
                        <div>• <strong>打开控制中心</strong>：相机「设置 → 其他 → <code>控制中心</code>」</div>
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
                    </>
                  )}
                </div>
              </div>

              <div className="card">
                <div className="card-title">
                  <ShieldAlert size={17} color="var(--accent)" /> {isEn ? "Disclaimer" : "免责声明"}
                </div>
                <div style={{ fontSize: 13, color: "var(--text-muted)", lineHeight: 1.8, display: "flex", flexDirection: "column", gap: 4 }}>
                  {isEn ? (
                    <>
                      <div>1. This project targets Panasonic Lumix DC-S5 / DC-S5D (V2.90), free and open-source under MIT, unaffiliated with Panasonic.</div>
                      <div>2. Ensure battery ≥ 50% and never power off or eject the SD card while flashing base firmware.</div>
                      <div>3. Tested on physical DC-S5 hardware — will not freeze or brick the camera and includes complete recovery &amp; rollback, though not every feature is guaranteed to work reliably or run completely smoothly.</div>
                      <div>4. Disable all features anytime via Page 8 → Restore Stock, or revert permanently with official V2.90 in the Recovery tab.</div>
                      <div style={{ marginTop: 4, color: "var(--text)" }}>By using this software, you acknowledge and assume all associated risks.</div>
                    </>
                  ) : (
                    <>
                      <div>1. 本项目适用于松下 Lumix DC-S5 / DC-S5D (V2.90)，完全免费开源，与松下官方无任何关联。</div>
                      <div>2. 刷写底座前请确保电池电量 ≥ 50%，更新期间严禁断电、关机或拔出 SD 卡。</div>
                      <div>3. 已经过初代 DC-S5 实机测试，不会导致相机死机变砖且具备完备的救砖与回退机制，但不保证所有功能都正常可用或完全流畅。</div>
                      <div>4. 所有功能均可在机内「插件底座 → 一键恢复原厂」瞬间关闭，也可在「素材与官方还原工具」页刷回官方 V2.90 固件。</div>
                      <div style={{ marginTop: 4, color: "var(--text)" }}>使用本软件即表示您理解并自行承担相应风险。</div>
                    </>
                  )}
                </div>
              </div>

              <div className="card">
                <div className="card-title">
                  <Heart size={17} color="var(--red)" /> {isEn ? "Open-Source Credits" : "开源致谢"}
                </div>
                {UPSTREAM_CREDITS.map((c) => (
                  <div key={c.project} className="credit-row">
                    <div>
                      <strong>{isEn ? (c.projectEn ?? c.project) : c.project}</strong>
                      <div style={{ fontSize: 12, color: "var(--text-muted)", marginTop: 2 }}>{isEn ? c.contributionEn : c.contributionZh}</div>
                    </div>
                    <button className="link-btn" onClick={() => window.s5Desktop?.openExternal(c.url)}>
                      GitHub <ExternalLink size={12} />
                    </button>
                  </div>
                ))}
                <div style={{ marginTop: 12, fontSize: 12, color: "var(--text-muted)", display: "flex", justifyContent: "space-between" }}>
                  <span>{isEn ? `Author: ${APP_AUTHOR} · MIT License` : `作者：${APP_AUTHOR} · MIT 开源协议`}</span>
                  <button className="link-btn" onClick={() => window.s5Desktop?.openExternal(REPO_URL)}>
                    {isEn ? "Project Homepage" : "访问项目主页"} <ExternalLink size={12} />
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
