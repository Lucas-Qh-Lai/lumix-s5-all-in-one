import React, { useEffect, useMemo, useRef, useState } from "react";
import { Eye, Image as ImageIcon, SlidersHorizontal } from "lucide-react";
import { applyLut3DToRgba, parseCube3D, ParsedCube3D, sanitizeLutSdFilename } from "../../core/cubePreview";

interface Props {
  isEn: boolean;
  lutPaths: string[];
  activeCubeText?: { filename: string; content: string } | null;
}

const PREVIEW_W = 480;
const PREVIEW_H = 270;

/** Draw a rich built-in reference chart (sky, foliage, warm skin-tone gradient, sunset & 16-step grayscale). */
function drawReferenceChart(ctx: CanvasRenderingContext2D, w: number, h: number): void {
  const sky = ctx.createLinearGradient(0, 0, 0, h * 0.58);
  sky.addColorStop(0, "#1d4ed8");
  sky.addColorStop(0.55, "#60a5fa");
  sky.addColorStop(0.85, "#fde68a");
  sky.addColorStop(1, "#fb923c");
  ctx.fillStyle = sky;
  ctx.fillRect(0, 0, w, h * 0.58);

  const sun = ctx.createRadialGradient(w * 0.72, h * 0.34, 6, w * 0.72, h * 0.34, 88);
  sun.addColorStop(0, "rgba(255,253,240,0.95)");
  sun.addColorStop(0.45, "rgba(254,215,170,0.45)");
  sun.addColorStop(1, "rgba(254,215,170,0)");
  ctx.fillStyle = sun;
  ctx.fillRect(0, 0, w, h * 0.65);

  const grass = ctx.createLinearGradient(0, h * 0.56, w, h * 0.82);
  grass.addColorStop(0, "#14532d");
  grass.addColorStop(0.5, "#22c55e");
  grass.addColorStop(1, "#4d7c0f");
  ctx.fillStyle = grass;
  ctx.fillRect(0, h * 0.56, w, h * 0.26);

  const swatches = [
    "#f5d0b5", "#e2ad8c", "#c6865c", "#8d5524",
    "#dc2626", "#f59e0b", "#10b981", "#0284c7", "#7c3aed",
  ];
  const sw = 34;
  swatches.forEach((col, i) => {
    ctx.fillStyle = col;
    ctx.fillRect(16 + i * (sw + 6), h * 0.59, sw, 42);
    ctx.strokeStyle = "rgba(0,0,0,0.28)";
    ctx.strokeRect(16 + i * (sw + 6), h * 0.59, sw, 42);
  });

  const barY = Math.round(h * 0.82);
  const barH = h - barY;
  const stepW = w / 16;
  for (let i = 0; i < 16; i++) {
    const v = Math.round((i / 15) * 255);
    ctx.fillStyle = `rgb(${v},${v},${v})`;
    ctx.fillRect(Math.floor(i * stepW), barY, Math.ceil(stepW), barH);
  }
}

export const LutPreviewPanel: React.FC<Props> = ({ isEn, lutPaths, activeCubeText }) => {
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const [selectedIdx, setSelectedIdx] = useState<number>(0);
  const [parsedLut, setParsedLut] = useState<ParsedCube3D | null>(null);
  const [parseError, setParseError] = useState<string>("");
  const [photoError, setPhotoError] = useState<string>("");
  const [strength, setStrength] = useState<number>(100);
  const [splitPct, setSplitPct] = useState<number>(50);
  const [customImgUrl, setCustomImgUrl] = useState<string>("");
  const [basePixels, setBasePixels] = useState<Uint8ClampedArray | null>(null);

  const sanitizedList = useMemo(
    () => lutPaths.map((p) => sanitizeLutSdFilename(p)),
    [lutPaths]
  );

  // Reset selected index whenever lutPaths changes
  useEffect(() => {
    setSelectedIdx(0);
  }, [lutPaths]);

  // Guaranteed cleanup of object URLs on switch, reset, AND unmount (zero Blob memory leak!)
  useEffect(() => {
    return () => {
      if (customImgUrl) URL.revokeObjectURL(customImgUrl);
    };
  }, [customImgUrl]);

  // Build base RGBA buffer with cancellation & error protection
  useEffect(() => {
    let cancelled = false;
    setPhotoError("");
    const off = document.createElement("canvas");
    off.width = PREVIEW_W;
    off.height = PREVIEW_H;
    const ctx = off.getContext("2d");
    if (!ctx) return;

    if (!customImgUrl) {
      drawReferenceChart(ctx, PREVIEW_W, PREVIEW_H);
      setBasePixels(ctx.getImageData(0, 0, PREVIEW_W, PREVIEW_H).data);
      return;
    }

    const img = new Image();
    img.onload = () => {
      if (cancelled) return;
      const scale = Math.max(PREVIEW_W / img.width, PREVIEW_H / img.height);
      const dw = img.width * scale;
      const dh = img.height * scale;
      ctx.clearRect(0, 0, PREVIEW_W, PREVIEW_H);
      ctx.drawImage(img, (PREVIEW_W - dw) / 2, (PREVIEW_H - dh) / 2, dw, dh);
      setBasePixels(ctx.getImageData(0, 0, PREVIEW_W, PREVIEW_H).data);
    };
    img.onerror = () => {
      if (cancelled) return;
      setPhotoError(isEn ? "Failed to decode sample image; reverted to reference chart." : "样片解码失败，已回退标准色卡。");
      drawReferenceChart(ctx, PREVIEW_W, PREVIEW_H);
      setBasePixels(ctx.getImageData(0, 0, PREVIEW_W, PREVIEW_H).data);
    };
    img.src = customImgUrl;
    return () => {
      cancelled = true;
    };
  }, [customImgUrl, isEn]);

  // Load & parse selected .cube text via authorized IPC (or active recipe embedded cube)
  useEffect(() => {
    let cancelled = false;
    const load = async () => {
      setParseError("");
      if (lutPaths.length > 0) {
        const idx = Math.min(selectedIdx, lutPaths.length - 1);
        const fp = lutPaths[idx];
        try {
          const res = await (window as any).s5Desktop?.readTextFile?.(fp);
          if (cancelled) return;
          if (!res?.ok || !res.text) {
            setParsedLut(null);
            setParseError(res?.error || (isEn ? "Failed to read .cube" : "读取 .cube 失败"));
            return;
          }
          setParsedLut(parseCube3D(res.text));
        } catch (err) {
          if (!cancelled) {
            setParsedLut(null);
            setParseError(err instanceof Error ? err.message : String(err));
          }
        }
      } else if (activeCubeText?.content) {
        try {
          setParsedLut(parseCube3D(activeCubeText.content));
        } catch (err) {
          setParsedLut(null);
          setParseError(err instanceof Error ? err.message : String(err));
        }
      } else {
        setParsedLut(null);
      }
    };
    load();
    return () => {
      cancelled = true;
    };
  }, [lutPaths, selectedIdx, activeCubeText, isEn]);

  // Memoize trilinear 3D LUT computation so dragging splitPct / toggling language is 0ms!
  const gradedPixels = useMemo(() => {
    if (!basePixels) return null;
    if (!parsedLut) return basePixels;
    return applyLut3DToRgba(basePixels, parsedLut, strength / 100);
  }, [basePixels, parsedLut, strength]);

  // Fast split composite onto visible canvas
  useEffect(() => {
    const cvs = canvasRef.current;
    if (!cvs || !basePixels || !gradedPixels) return;
    const ctx = cvs.getContext("2d");
    if (!ctx) return;

    const splitX = Math.round((splitPct / 100) * PREVIEW_W);
    const out = new Uint8ClampedArray(basePixels.length);
    for (let y = 0; y < PREVIEW_H; y++) {
      const rowOff = y * PREVIEW_W * 4;
      const splitByte = rowOff + splitX * 4;
      if (splitX > 0) out.set(basePixels.subarray(rowOff, splitByte), rowOff);
      if (splitX < PREVIEW_W) out.set(gradedPixels.subarray(splitByte, rowOff + PREVIEW_W * 4), splitByte);
    }
    ctx.putImageData(new ImageData(out, PREVIEW_W, PREVIEW_H), 0, 0);

    ctx.fillStyle = "rgba(255,255,255,0.9)";
    ctx.fillRect(Math.max(0, splitX - 1), 0, 2, PREVIEW_H);
    ctx.font = "600 11px system-ui, sans-serif";
    ctx.fillStyle = "rgba(0,0,0,0.6)";
    ctx.fillRect(8, 8, 56, 20);
    ctx.fillRect(PREVIEW_W - 76, 8, 68, 20);
    ctx.fillStyle = "#ffffff";
    ctx.fillText(isEn ? "Original" : "原图", 16, 22);
    ctx.fillText(parsedLut ? `LUT ${strength}%` : isEn ? "No LUT" : "未选 LUT", PREVIEW_W - 68, 22);
  }, [basePixels, gradedPixels, parsedLut, strength, splitPct, isEn]);

  const handlePickPhoto = (e: React.ChangeEvent<HTMLInputElement>) => {
    const f = e.target.files?.[0];
    e.target.value = "";
    if (!f) return;
    setCustomImgUrl(URL.createObjectURL(f));
  };

  const hasRenamedChinese = sanitizedList.some((x) => x.renamed);

  return (
    <div className="card">
      <div className="card-title" style={{ justifyContent: "space-between", display: "flex", alignItems: "center" }}>
        <span style={{ display: "inline-flex", alignItems: "center", gap: 8 }}>
          <Eye size={17} color="var(--cyan)" />
          {isEn ? "3D LUT Live Visual Preview & Safe Filename Mapping" : "3D LUT 实时视觉前后对比预览 & 中文名安全映射"}
        </span>
        <div style={{ display: "flex", gap: 8, alignItems: "center" }}>
          <label className="chip-btn" style={{ cursor: "pointer", display: "inline-flex", alignItems: "center", gap: 5 }}>
            <ImageIcon size={13} />
            {isEn ? "Load Sample Photo" : "加载自己的样片"}
            <input type="file" accept="image/*" style={{ display: "none" }} onChange={handlePickPhoto} />
          </label>
          {customImgUrl && (
            <button className="chip-btn" onClick={() => setCustomImgUrl("")}>
              {isEn ? "Reset Chart" : "恢复标准色卡"}
            </button>
          )}
        </div>
      </div>

      <div style={{ display: "grid", gridTemplateColumns: "minmax(320px, 480px) 1fr", gap: 16, alignItems: "start" }}>
        <div>
          <canvas
            ref={canvasRef}
            width={PREVIEW_W}
            height={PREVIEW_H}
            style={{
              width: "100%",
              borderRadius: 10,
              border: "1px solid var(--border)",
              display: "block",
              background: "#000",
            }}
          />
          <div style={{ display: "flex", gap: 12, marginTop: 10, flexWrap: "wrap", fontSize: 12 }}>
            <label style={{ display: "flex", alignItems: "center", gap: 6, flex: 1 }}>
              <SlidersHorizontal size={13} />
              <span>{isEn ? `Split ${splitPct}%` : `对比线 ${splitPct}%`}</span>
              <input
                type="range"
                min={0}
                max={100}
                value={splitPct}
                onChange={(e) => setSplitPct(Number(e.target.value))}
                style={{ flex: 1 }}
              />
            </label>
            <label style={{ display: "flex", alignItems: "center", gap: 6, flex: 1 }}>
              <span>{isEn ? `Strength ${strength}%` : `强度 ${strength}%`}</span>
              <input
                type="range"
                min={0}
                max={100}
                value={strength}
                onChange={(e) => setStrength(Number(e.target.value))}
                style={{ flex: 1 }}
              />
            </label>
          </div>
          {photoError && <div style={{ marginTop: 6, fontSize: 11.5, color: "var(--accent)" }}>{photoError}</div>}
        </div>

        <div style={{ fontSize: 12.5, display: "flex", flexDirection: "column", gap: 10 }}>
          {lutPaths.length > 0 ? (
            <div>
              <div style={{ fontWeight: 600, marginBottom: 4 }}>
                {isEn ? "Previewing Selected .cube:" : "当前预览的 .cube 文件："}
              </div>
              <select
                className="cc-select"
                style={{ width: "100%" }}
                value={Math.min(selectedIdx, lutPaths.length - 1)}
                onChange={(e) => setSelectedIdx(Number(e.target.value))}
              >
                {sanitizedList.map((item, i) => (
                  <option key={lutPaths[i]} value={i}>
                    {item.originalName}{item.renamed ? ` -> SD: ${item.sdFilename}` : ""}
                  </option>
                ))}
              </select>
            </div>
          ) : activeCubeText ? (
            <div className="badge badge-ok">
              {isEn ? `Previewing Recipe LUT: ${activeCubeText.filename}` : `正在预览配方内嵌 LUT：${activeCubeText.filename}`}
            </div>
          ) : (
            <div style={{ color: "var(--text-muted)", lineHeight: 1.6 }}>
              {isEn
                ? "Select one or more .cube files above (or import a Film Recipe) to preview real-time trilinear color grading before writing to your SD card."
                : "在上方选择 .cube 文件（或导入直出胶片配方包）即可在此实时查看三线性插值调色前后对比；也可加载自己的 JPG/PNG 照片试色。"}
            </div>
          )}

          {parsedLut && (
            <div style={{ padding: "8px 10px", borderRadius: 8, background: "var(--bg-elev)", border: "1px solid var(--border)" }}>
              <strong>{parsedLut.title || (isEn ? "3D LUT Loaded" : "3D LUT 已解析")}</strong>
              <span className="badge badge-ok" style={{ marginLeft: 8 }}>{parsedLut.size}³</span>
            </div>
          )}
          {parseError && <div style={{ color: "var(--red, #ef4444)" }}>{parseError}</div>}

          {hasRenamedChinese && (
            <div style={{ padding: "8px 10px", borderRadius: 8, background: "var(--bg-elev)", border: "1px solid var(--border)" }}>
              <div style={{ fontWeight: 600, marginBottom: 4, color: "var(--accent)" }}>
                {isEn ? "Auto ASCII Short-Name Mapping:" : "中文名自动安全映射："}
              </div>
              <div style={{ maxHeight: 100, overflowY: "auto", fontSize: 11.5, color: "var(--text-muted)" }}>
                {sanitizedList
                  .filter((x) => x.renamed)
                  .map((x) => (
                    <div key={x.sdFilename}>
                      <code>{x.originalName}</code> → <code>LUT/{x.sdFilename}</code>
                    </div>
                  ))}
              </div>
              <div style={{ fontSize: 11, color: "var(--text-muted)", marginTop: 4 }}>
                {isEn
                  ? "Original names are preserved in SD:/LUT/LUT_NOTES.json."
                  : "原中文备注将自动保存在 SD:/LUT/LUT_NOTES.json。"}
              </div>
            </div>
          )}
        </div>
      </div>
    </div>
  );
};
