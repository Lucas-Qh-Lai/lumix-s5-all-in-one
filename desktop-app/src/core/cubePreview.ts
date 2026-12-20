/**
 * Pure TypeScript 3D .cube LUT parser, trilinear RGBA renderer, and camera-safe
 * deterministic ASCII filename mapper (resolves Chinese .cube filename compatibility
 * with FAT32 & the in-camera subset font while preserving LUT_NOTES.json).
 */

export interface ParsedCube3D {
  title: string;
  size: number;
  domainMin: [number, number, number];
  domainMax: [number, number, number];
  /** Flattened RGB float32 table of length size^3 * 3 (r varies fastest per Adobe .cube spec) */
  table: Float32Array;
}

export interface SanitizedLutName {
  originalName: string;
  sdFilename: string;
  renamed: boolean;
}

const WIN_RESERVED_STEM = /^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\.|$)/i;

/** Deterministic FNV-1a 32-bit hash (zero Node crypto dependency; works in Browser & Node). */
function fnv1a32(str: string): string {
  let h = 0x811c9dc5;
  for (let i = 0; i < str.length; i++) {
    h ^= str.charCodeAt(i);
    h = Math.imul(h, 0x01000193);
  }
  return (h >>> 0).toString(16).toUpperCase().padStart(8, "0");
}

/**
 * Convert arbitrary (including Chinese / spaces / Windows reserved / long) .cube filenames
 * into a deterministic camera-safe ASCII filename (<= 24 chars, [A-Za-z0-9_-].cube)
 * independent of batch order (zero slotIndex drift!).
 */
export function sanitizeLutSdFilename(originalFilename: string): SanitizedLutName {
  const base = String(originalFilename || "lut.cube").replace(/^.*[\\/]/, "").trim() || "lut.cube";
  const cleanMatch = /^[A-Za-z0-9][A-Za-z0-9_.-]{0,19}\.cube$/i.test(base);
  if (cleanMatch && !base.includes("..") && !WIN_RESERVED_STEM.test(base)) {
    return { originalName: base, sdFilename: base, renamed: false };
  }
  const stemRaw = base.replace(/\.cube$/i, "");
  let asciiPart = stemRaw
    .replace(/[^A-Za-z0-9]+/g, "_")
    .replace(/^_+|_+$/g, "")
    .slice(0, 10);
  if (WIN_RESERVED_STEM.test(asciiPart)) {
    asciiPart = "";
  }
  const tag = fnv1a32(base);
  const sdFilename = asciiPart ? `${asciiPart}_${tag.slice(0, 6)}.cube` : `LUT_${tag}.cube`;
  return { originalName: base, sdFilename, renamed: true };
}

/** Ensure uniqueness within a single case-insensitive FAT32 batch. */
export function deduplicateSdLutFilename(sdFilename: string, usedLower: Set<string>): string {
  let cand = sdFilename;
  let n = 2;
  while (usedLower.has(cand.toLowerCase())) {
    const stem = sdFilename.replace(/\.cube$/i, "").slice(0, 17);
    cand = `${stem}_${n}.cube`;
    n++;
  }
  usedLower.add(cand.toLowerCase());
  return cand;
}

/** Parse Adobe .cube 3D LUT text into a pre-allocated Float32Array (strict size & domain validation). */
export function parseCube3D(text: string): ParsedCube3D {
  let title = "";
  let size = 0;
  let domainMin: [number, number, number] = [0, 0, 0];
  let domainMax: [number, number, number] = [1, 1, 1];
  let table: Float32Array | null = null;
  let expectedEntries = 0;
  let entryCount = 0;

  for (const rawLine of text.split(/\r?\n/)) {
    const line = rawLine.trim();
    if (!line || line.startsWith("#")) continue;

    if (/^TITLE\s+/i.test(line)) {
      title = line.replace(/^TITLE\s+/i, "").trim().replace(/^["']|["']$/g, "");
      continue;
    }
    if (/^LUT_1D_SIZE\s+/i.test(line)) {
      throw new Error("1D LUT is not supported for 3D preview");
    }
    const m3 = line.match(/^LUT_3D_SIZE\s+(\d+)/i);
    if (m3) {
      size = Number.parseInt(m3[1], 10);
      if (![9, 17, 33, 65].includes(size)) {
        throw new Error(`Unsupported LUT_3D_SIZE: ${size} (expected 9, 17, 33, or 65)`);
      }
      expectedEntries = size * size * size;
      table = new Float32Array(expectedEntries * 3);
      continue;
    }
    const mMin = line.match(/^DOMAIN_MIN\s+([^\s]+)\s+([^\s]+)\s+([^\s]+)/i);
    if (mMin) {
      const vals: [number, number, number] = [Number(mMin[1]), Number(mMin[2]), Number(mMin[3])];
      if (!vals.every(Number.isFinite)) throw new Error("Invalid non-finite DOMAIN_MIN");
      domainMin = vals;
      continue;
    }
    const mMax = line.match(/^DOMAIN_MAX\s+([^\s]+)\s+([^\s]+)\s+([^\s]+)/i);
    if (mMax) {
      const vals: [number, number, number] = [Number(mMax[1]), Number(mMax[2]), Number(mMax[3])];
      if (!vals.every(Number.isFinite)) throw new Error("Invalid non-finite DOMAIN_MAX");
      domainMax = vals;
      continue;
    }
    if (/^(?:LUT_3D_INPUT_RANGE|LUT_1D_INPUT_RANGE)\s+/i.test(line)) {
      continue;
    }

    const parts = line.split(/\s+/);
    if (parts.length === 3) {
      const r = Number(parts[0]);
      const g = Number(parts[1]);
      const b = Number(parts[2]);
      if (Number.isFinite(r) && Number.isFinite(g) && Number.isFinite(b)) {
        if (!table) throw new Error("RGB triplet appeared before LUT_3D_SIZE header");
        if (entryCount >= expectedEntries) {
          throw new Error(`Extra RGB entries beyond declared ${size}³ (${expectedEntries}) table`);
        }
        const off = entryCount * 3;
        table[off] = r;
        table[off + 1] = g;
        table[off + 2] = b;
        entryCount++;
        continue;
      }
    }
    throw new Error(`Malformed .cube line: "${line.slice(0, 48)}"`);
  }

  if (!table || size === 0) {
    throw new Error("Missing LUT_3D_SIZE header");
  }
  for (let c = 0; c < 3; c++) {
    if (!(domainMax[c] > domainMin[c])) {
      throw new Error("Invalid .cube domain: DOMAIN_MAX must be strictly greater than DOMAIN_MIN");
    }
  }
  if (entryCount !== expectedEntries) {
    throw new Error(`Truncated .cube table: got ${entryCount} entries, expected ${expectedEntries}`);
  }
  return { title, size, domainMin, domainMax, table };
}

function clamp01(v: number): number {
  return !(v > 0) ? 0 : v >= 1 ? 1 : v;
}

/**
 * Apply a parsed 3D LUT to an RGBA byte buffer using full trilinear interpolation
 * with configurable strength [0..1].
 */
export function applyLut3DToRgba(
  srcRgba: Uint8ClampedArray,
  lut: ParsedCube3D,
  strength = 1.0
): Uint8ClampedArray {
  const out = new Uint8ClampedArray(srcRgba.length);
  const s = lut.size;
  const maxIdx = s - 1;
  const tbl = lut.table;
  const [minR, minG, minB] = lut.domainMin;
  const spanR = lut.domainMax[0] - minR;
  const spanG = lut.domainMax[1] - minG;
  const spanB = lut.domainMax[2] - minB;
  const mix = clamp01(strength);
  const invMix = 1 - mix;
  const s2 = s * s;

  for (let i = 0; i < srcRgba.length; i += 4) {
    const rIn = srcRgba[i] / 255;
    const gIn = srcRgba[i + 1] / 255;
    const bIn = srcRgba[i + 2] / 255;

    const rf = clamp01((rIn - minR) / spanR) * maxIdx;
    const gf = clamp01((gIn - minG) / spanG) * maxIdx;
    const bf = clamp01((bIn - minB) / spanB) * maxIdx;

    const r0 = Math.floor(rf);
    const g0 = Math.floor(gf);
    const b0 = Math.floor(bf);
    const r1 = r0 < maxIdx ? r0 + 1 : maxIdx;
    const g1 = g0 < maxIdx ? g0 + 1 : maxIdx;
    const b1 = b0 < maxIdx ? b0 + 1 : maxIdx;

    const dr = rf - r0;
    const dg = gf - g0;
    const db = bf - b0;

    // Adobe .cube order: index = (b * s * s + g * s + r) * 3
    const i000 = (b0 * s2 + g0 * s + r0) * 3;
    const i100 = (b0 * s2 + g0 * s + r1) * 3;
    const i010 = (b0 * s2 + g1 * s + r0) * 3;
    const i110 = (b0 * s2 + g1 * s + r1) * 3;
    const i001 = (b1 * s2 + g0 * s + r0) * 3;
    const i101 = (b1 * s2 + g0 * s + r1) * 3;
    const i011 = (b1 * s2 + g1 * s + r0) * 3;
    const i111 = (b1 * s2 + g1 * s + r1) * 3;

    for (let c = 0; c < 3; c++) {
      const c00 = tbl[i000 + c] * (1 - dr) + tbl[i100 + c] * dr;
      const c10 = tbl[i010 + c] * (1 - dr) + tbl[i110 + c] * dr;
      const c01 = tbl[i001 + c] * (1 - dr) + tbl[i101 + c] * dr;
      const c11 = tbl[i011 + c] * (1 - dr) + tbl[i111 + c] * dr;
      const c0 = c00 * (1 - dg) + c10 * dg;
      const c1 = c01 * (1 - dg) + c11 * dg;
      const val = c0 * (1 - db) + c1 * db;
      const orig = c === 0 ? rIn : c === 1 ? gIn : bIn;
      out[i + c] = Math.round(clamp01(orig * invMix + val * mix) * 255);
    }
    out[i + 3] = srcRgba[i + 3];
  }
  return out;
}
