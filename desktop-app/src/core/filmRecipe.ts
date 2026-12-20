import { CcDiskCfgV6 } from "./ccConfigV5.js";
import { parseCube3D, sanitizeLutSdFilename } from "./cubePreview.js";

const MAX_EMBEDDED_CUBE_CHARS = 12 * 1024 * 1024;

function clampInt(v: unknown, min: number, max: number, fallback = min): number {
  const n = typeof v === "number" ? Math.trunc(v) : Number.parseInt(String(v ?? ""), 10);
  if (!Number.isFinite(n)) return fallback;
  return n < min ? min : n > max ? max : n;
}

function sanitizeSafeSdFname(raw: unknown): string {
  const s = typeof raw === "string" ? raw.trim() : "";
  if (!s) return "";
  if (s.includes("/") || s.includes("\\") || s.includes("..")) return "";
  if (!/^[A-Za-z0-9][A-Za-z0-9_.-]{0,30}$/.test(s)) return "";
  return s;
}

/**
 * Portable single-file Straight-Out-of-Camera Film Recipe (.lumirecipe.json):
 * Bundles all color/LUT/film-stock/frame/beauty parameters plus an optional
 * embedded 3D .cube LUT payload (validated via parseCube3D).
 */
export interface FilmRecipeV1 {
  schema: "lumiprism-film-recipe-v1";
  name: string;
  author: string;
  notes: string;
  createdAt: string;
  color: {
    colorEngineMode: number;
    lutSlot: number;
    sdLutActive: number;
    lutAllStyles: number;
    lutHotkey: number;
    playbackLutFix: number;
    lutStrengthIdx: number;
    lutDitherOn: number;
    lutDualSlot: number;
    lutStyleBind: number;
    filmStockIdx: number;
    polaroidFrame: number;
    beautyMode: number;
    styleLutMap: number[];
    sdFname: string;
  };
  embeddedCube?: {
    originalFilename: string;
    sdFilename: string;
    content: string;
  };
}

export function buildFilmRecipe(
  cfg: CcDiskCfgV6,
  meta: { name: string; author?: string; notes?: string },
  embeddedCube?: { originalFilename: string; content: string }
): FilmRecipeV1 {
  let cubeBlock: FilmRecipeV1["embeddedCube"];
  let sdFname = sanitizeSafeSdFname(cfg.sdFname);
  if (embeddedCube && embeddedCube.content.trim().length > 0) {
    if (embeddedCube.content.length > MAX_EMBEDDED_CUBE_CHARS) {
      throw new Error("内嵌 .cube 文件超过 12 MB 上限");
    }
    parseCube3D(embeddedCube.content); // Strict validation before bundling
    const san = sanitizeLutSdFilename(embeddedCube.originalFilename);
    cubeBlock = {
      originalFilename: san.originalName,
      sdFilename: san.sdFilename,
      content: embeddedCube.content,
    };
    sdFname = san.sdFilename;
  }

  return {
    schema: "lumiprism-film-recipe-v1",
    name: String(meta.name || "").trim().slice(0, 64) || "Untitled Film Recipe",
    author: String(meta.author || "").trim().slice(0, 48) || "LumiPrism User",
    notes: String(meta.notes || "").trim().slice(0, 256),
    createdAt: new Date().toISOString(),
    color: {
      colorEngineMode: clampInt(cfg.colorEngineMode, 0, 2),
      lutSlot: cubeBlock ? 16 : clampInt(cfg.lutSlot, 0, 16),
      sdLutActive: cubeBlock ? 1 : cfg.sdLutActive ? 1 : 0,
      lutAllStyles: cfg.lutAllStyles ? 1 : 0,
      lutHotkey: cfg.lutHotkey ? 1 : 0,
      playbackLutFix: cfg.playbackLutFix ? 1 : 0,
      lutStrengthIdx: clampInt(cfg.lutStrengthIdx, 0, 3),
      lutDitherOn: cfg.lutDitherOn ? 1 : 0,
      lutDualSlot: clampInt(cfg.lutDualSlot, 0, 15),
      lutStyleBind: cfg.lutStyleBind ? 1 : 0,
      filmStockIdx: clampInt(cfg.filmStockIdx, 0, 7),
      polaroidFrame: clampInt(cfg.polaroidFrame, 0, 2),
      beautyMode: clampInt(cfg.beautyMode, 0, 3),
      styleLutMap: Array.from({ length: 8 }, (_, i) => clampInt(cfg.styleLutMap[i], 0, 16)),
      sdFname,
    },
    ...(cubeBlock ? { embeddedCube: cubeBlock } : {}),
  };
}

export function serializeFilmRecipeJson(recipe: FilmRecipeV1): string {
  return JSON.stringify(recipe, null, 2) + "\n";
}

export function parseFilmRecipeJson(text: string): FilmRecipeV1 {
  const raw = JSON.parse(text) as unknown;
  if (!raw || typeof raw !== "object" || Array.isArray(raw)) {
    throw new Error("无效的胶片配方文件（JSON 根节点必须是对象）");
  }
  const obj = raw as Partial<FilmRecipeV1>;
  if (obj.schema !== "lumiprism-film-recipe-v1" || !obj.color || typeof obj.color !== "object" || Array.isArray(obj.color)) {
    throw new Error("无效的胶片配方文件（需要 .lumirecipe.json / lumiprism-film-recipe-v1）");
  }
  const c = obj.color;
  const map = Array.isArray(c.styleLutMap)
    ? Array.from({ length: 8 }, (_, i) => clampInt(c.styleLutMap[i], 0, 16))
    : [0, 0, 0, 0, 0, 0, 0, 0];

  let embeddedCube: FilmRecipeV1["embeddedCube"];
  if (obj.embeddedCube !== undefined && obj.embeddedCube !== null) {
    if (typeof obj.embeddedCube !== "object" || Array.isArray(obj.embeddedCube)) {
      throw new Error("配方内嵌 embeddedCube 结构无效");
    }
    const content = typeof obj.embeddedCube.content === "string" ? obj.embeddedCube.content : "";
    if (content.length > 0) {
      if (content.length > MAX_EMBEDDED_CUBE_CHARS) {
        throw new Error("配方内嵌 .cube 文件超过 12 MB 上限");
      }
      parseCube3D(content); // Reject 1D LUT, unsupported 32^3, malformed/truncated data
      const origName =
        typeof obj.embeddedCube.originalFilename === "string" && obj.embeddedCube.originalFilename.trim()
          ? obj.embeddedCube.originalFilename
          : typeof obj.embeddedCube.sdFilename === "string" && obj.embeddedCube.sdFilename.trim()
          ? obj.embeddedCube.sdFilename
          : "recipe.cube";
      const san = sanitizeLutSdFilename(origName);
      embeddedCube = {
        originalFilename: san.originalName,
        sdFilename: san.sdFilename,
        content,
      };
    }
  }

  return {
    schema: "lumiprism-film-recipe-v1",
    name: String(obj.name || "Imported Recipe").trim().slice(0, 64) || "Imported Recipe",
    author: String(obj.author || "Community").trim().slice(0, 48) || "Community",
    notes: String(obj.notes || "").trim().slice(0, 256),
    createdAt: typeof obj.createdAt === "string" ? obj.createdAt.slice(0, 40) : "",
    color: {
      colorEngineMode: clampInt(c.colorEngineMode, 0, 2),
      lutSlot: embeddedCube ? 16 : clampInt(c.lutSlot, 0, 16),
      sdLutActive: embeddedCube ? 1 : c.sdLutActive ? 1 : 0,
      lutAllStyles: c.lutAllStyles ? 1 : 0,
      lutHotkey: c.lutHotkey ? 1 : 0,
      playbackLutFix: c.playbackLutFix ? 1 : 0,
      lutStrengthIdx: clampInt(c.lutStrengthIdx, 0, 3),
      lutDitherOn: c.lutDitherOn ? 1 : 0,
      lutDualSlot: clampInt(c.lutDualSlot, 0, 15),
      lutStyleBind: c.lutStyleBind ? 1 : 0,
      filmStockIdx: clampInt(c.filmStockIdx, 0, 7),
      polaroidFrame: clampInt(c.polaroidFrame, 0, 2),
      beautyMode: clampInt(c.beautyMode, 0, 3),
      styleLutMap: map,
      sdFname: embeddedCube ? embeddedCube.sdFilename : sanitizeSafeSdFname(c.sdFname),
    },
    ...(embeddedCube ? { embeddedCube } : {}),
  };
}

/** Apply a FilmRecipeV1 cleanly onto an existing CcDiskCfgV6 without disturbing video/AF/system settings. */
export function applyFilmRecipeToConfig(current: CcDiskCfgV6, recipe: FilmRecipeV1): CcDiskCfgV6 {
  const requiredPlugins = (1 << 3) | (recipe.color.beautyMode > 0 ? 1 << 2 : 0); // S5_COLOR + S5_PHOTO if beauty > 0
  return {
    ...current,
    pluginEnableMask: current.pluginEnableMask | requiredPlugins,
    ...recipe.color,
    styleLutMap: [...recipe.color.styleLutMap],
  };
}
