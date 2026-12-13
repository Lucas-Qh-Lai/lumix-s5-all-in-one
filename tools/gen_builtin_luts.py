#!/usr/bin/env python3
"""Generate src/builtin_luts_9.h — 13 community & film-grade 9x9x9 RGB LUTs
(paired with src/arri_logc3_lut.h slots 14-15 for 15 complete built-in LUTs).

Directly samples real open-source community .cube files when present in
work/community_luts/ (from ybh8341/SongxiaImage-lut & LumiMod/LumixTool),
and computes rich non-linear film-curve + split-tone + HSL 3D LUTs for the rest.
"""
from __future__ import annotations

import math
from pathlib import Path
from typing import Callable

ROOT = Path(__file__).resolve().parent.parent
CUBE_DIR = ROOT / "work" / "community_luts"
OUT_H = ROOT / "src" / "builtin_luts_9.h"


def clamp01(x: float) -> float:
    return 0.0 if x < 0.0 else (1.0 if x > 1.0 else x)


def parse_cube(path: Path) -> tuple[int, list[tuple[float, float, float]]]:
    size = 0
    vals: list[tuple[float, float, float]] = []
    for raw in path.read_text(encoding="utf-8", errors="ignore").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("LUT_3D_SIZE"):
            size = int(line.split()[1])
            continue
        if line[0].isalpha():
            continue
        parts = line.split()
        if len(parts) >= 3:
            vals.append((float(parts[0]), float(parts[1]), float(parts[2])))
    assert size > 1 and len(vals) == size ** 3, f"Invalid .cube {path}: size={size}, n={len(vals)}"
    return size, vals


def sample_cube_trilinear(size: int, vals: list[tuple[float, float, float]], r: float, g: float, b: float) -> tuple[float, float, float]:
    def idx(ri: int, gi: int, bi: int) -> tuple[float, float, float]:
        return vals[(bi * size + gi) * size + ri]

    rx = clamp01(r) * (size - 1)
    gx = clamp01(g) * (size - 1)
    bx = clamp01(b) * (size - 1)
    r0 = min(int(rx), size - 2)
    g0 = min(int(gx), size - 2)
    b0 = min(int(bx), size - 2)
    rf, gf, bf = rx - r0, gx - g0, bx - b0

    c000 = idx(r0, g0, b0)
    c100 = idx(r0 + 1, g0, b0)
    c010 = idx(r0, g0 + 1, b0)
    c110 = idx(r0 + 1, g0 + 1, b0)
    c001 = idx(r0, g0, b0 + 1)
    c101 = idx(r0 + 1, g0, b0 + 1)
    c011 = idx(r0, g0 + 1, b0 + 1)
    c111 = idx(r0 + 1, g0 + 1, b0 + 1)

    out = []
    for c in range(3):
        c00 = c000[c] * (1 - rf) + c100[c] * rf
        c10 = c010[c] * (1 - rf) + c110[c] * rf
        c01 = c001[c] * (1 - rf) + c101[c] * rf
        c11 = c011[c] * (1 - rf) + c111[c] * rf
        c0 = c00 * (1 - gf) + c10 * gf
        c1 = c01 * (1 - gf) + c11 * gf
        out.append(clamp01(c0 * (1 - bf) + c1 * bf))
    return (out[0], out[1], out[2])


def scurve(x: float, contrast: float = 1.0, toe: float = 0.0, shoulder: float = 1.0, gamma: float = 1.0) -> float:
    x = clamp01(x)
    x = x ** gamma
    # Smooth S-curve around 0.5
    if contrast != 1.0:
        if x < 0.5:
            x = 0.5 * ((2.0 * x) ** contrast)
        else:
            x = 1.0 - 0.5 * ((2.0 * (1.0 - x)) ** contrast)
    # Toe lift & soft highlight shoulder
    x = toe + x * (shoulder - toe)
    return clamp01(x)


def rgb_to_hsl(r: float, g: float, b: float) -> tuple[float, float, float]:
    mx, mn = max(r, g, b), min(r, g, b)
    l = 0.5 * (mx + mn)
    d = mx - mn
    if d < 1e-6:
        return 0.0, 0.0, l
    s = d / (1.0 - abs(2.0 * l - 1.0) + 1e-9)
    if mx == r:
        h = ((g - b) / d) % 6.0
    elif mx == g:
        h = (b - r) / d + 2.0
    else:
        h = (r - g) / d + 4.0
    return (h * 60.0) % 360.0, clamp01(s), l


def hsl_to_rgb(h: float, s: float, l: float) -> tuple[float, float, float]:
    h = h % 360.0
    c = (1.0 - abs(2.0 * l - 1.0)) * clamp01(s)
    x = c * (1.0 - abs((h / 60.0) % 2.0 - 1.0))
    m = l - 0.5 * c
    if h < 60:
        r, g, b = c, x, 0.0
    elif h < 120:
        r, g, b = x, c, 0.0
    elif h < 180:
        r, g, b = 0.0, c, x
    elif h < 240:
        r, g, b = 0.0, x, c
    elif h < 300:
        r, g, b = x, 0.0, c
    else:
        r, g, b = c, 0.0, x
    return clamp01(r + m), clamp01(g + m), clamp01(b + m)


def split_tone(r: float, g: float, b: float,
               sh_rgb: tuple[float, float, float],
               hi_rgb: tuple[float, float, float],
               mid_rgb: tuple[float, float, float] = (0.0, 0.0, 0.0)) -> tuple[float, float, float]:
    y = 0.299 * r + 0.587 * g + 0.114 * b
    w_sh = (1.0 - y) ** 2.0
    w_hi = y ** 1.8
    w_mid = 4.0 * y * (1.0 - y)
    return (
        clamp01(r + sh_rgb[0] * w_sh + hi_rgb[0] * w_hi + mid_rgb[0] * w_mid),
        clamp01(g + sh_rgb[1] * w_sh + hi_rgb[1] * w_hi + mid_rgb[1] * w_mid),
        clamp01(b + sh_rgb[2] * w_sh + hi_rgb[2] * w_hi + mid_rgb[2] * w_mid),
    )


def lut_velvia(r: float, g: float, b: float) -> tuple[float, float, float]:
    """Fuji Velvia 50 vivid landscape slide film."""
    r = scurve(r, contrast=1.22, toe=0.0, shoulder=1.0, gamma=0.97)
    g = scurve(g, contrast=1.20, toe=0.0, shoulder=1.0, gamma=0.96)
    b = scurve(b, contrast=1.24, toe=0.0, shoulder=1.0, gamma=0.98)
    h, s, l = rgb_to_hsl(r, g, b)
    # Boost greens, blues, and sunset reds/oranges selectively
    sat_boost = 1.28
    if 75 <= h <= 165:  # greens -> richer emerald
        h = (h + 6.0) % 360.0
        sat_boost = 1.32
    elif 185 <= h <= 255:  # sky blues -> deeper cobalt
        sat_boost = 1.35
        l *= 0.96
    elif h <= 35 or h >= 335:  # reds -> punchy magenta-red
        sat_boost = 1.24
    r, g, b = hsl_to_rgb(h, clamp01(s * sat_boost), clamp01(l))
    return split_tone(r, g, b, (-0.01, 0.0, 0.025), (0.015, 0.005, -0.01))


def lut_eterna(r: float, g: float, b: float) -> tuple[float, float, float]:
    """Fuji Eterna Cinema — soft roll-off, lifted shadows, calm desaturated cinema look."""
    r = scurve(r, contrast=0.86, toe=0.032, shoulder=0.955, gamma=1.03)
    g = scurve(g, contrast=0.88, toe=0.036, shoulder=0.960, gamma=1.02)
    b = scurve(b, contrast=0.88, toe=0.044, shoulder=0.955, gamma=1.00)
    h, s, l = rgb_to_hsl(r, g, b)
    s *= 0.78
    if 15 <= h <= 55:  # keep natural warm skin
        s *= 1.08
    r, g, b = hsl_to_rgb(h, s, l)
    return split_tone(r, g, b, (-0.015, 0.012, 0.025), (0.012, 0.008, -0.008))


def lut_portra400(r: float, g: float, b: float) -> tuple[float, float, float]:
    """Kodak Portra 400 — warm luminous skin, gentle airy highlights, soft pastel greens."""
    r = scurve(r, contrast=0.94, toe=0.024, shoulder=0.975, gamma=0.95)
    g = scurve(g, contrast=0.95, toe=0.022, shoulder=0.970, gamma=0.96)
    b = scurve(b, contrast=0.96, toe=0.028, shoulder=0.950, gamma=0.99)
    h, s, l = rgb_to_hsl(r, g, b)
    if 12 <= h <= 48:  # golden skin tones
        h = h * 0.94 + 2.0
        l = clamp01(l * 1.025)
        s = clamp01(s * 0.94)
    elif 65 <= h <= 165:  # pastel muted foliage greens
        h = (h - 8.0) % 360.0
        s = clamp01(s * 0.80)
    else:
        s = clamp01(s * 0.92)
    r, g, b = hsl_to_rgb(h, s, l)
    return split_tone(r, g, b, (0.005, 0.008, 0.022), (0.028, 0.016, -0.018), (0.012, 0.004, -0.006))


def lut_gold200(r: float, g: float, b: float) -> tuple[float, float, float]:
    """Kodak Gold 200 — nostalgic sunlit golden warmth, amber highlights, teal-cool shadows."""
    r = scurve(r, contrast=1.08, toe=0.018, shoulder=0.985, gamma=0.95)
    g = scurve(g, contrast=1.07, toe=0.016, shoulder=0.975, gamma=0.97)
    b = scurve(b, contrast=1.10, toe=0.026, shoulder=0.935, gamma=1.04)
    h, s, l = rgb_to_hsl(r, g, b)
    if 25 <= h <= 75:  # rich golden yellows
        s = clamp01(s * 1.18)
    elif 185 <= h <= 245:  # nostalgic cyan-blue skies
        h = (h - 10.0) % 360.0
        s = clamp01(s * 0.92)
    else:
        s = clamp01(s * 1.06)
    r, g, b = hsl_to_rgb(h, s, l)
    return split_tone(r, g, b, (-0.012, 0.006, 0.032), (0.042, 0.024, -0.035))


def lut_kodak2383(r: float, g: float, b: float) -> tuple[float, float, float]:
    """Kodak 2383 Print Film — iconic deep blacks, cyan-teal shadows, warm cinema skin/highlights."""
    r = scurve(r, contrast=1.24, toe=0.012, shoulder=0.965, gamma=1.02)
    g = scurve(g, contrast=1.22, toe=0.016, shoulder=0.960, gamma=1.02)
    b = scurve(b, contrast=1.26, toe=0.022, shoulder=0.935, gamma=1.05)
    h, s, l = rgb_to_hsl(r, g, b)
    if 15 <= h <= 50:  # warm orange-amber midtones/skin
        h = h * 0.92 + 1.5
        s = clamp01(s * 1.10)
    elif 160 <= h <= 240:  # classic 2383 deep teal-cyan
        h = h * 0.85 + 28.0
        s = clamp01(s * 1.08)
    elif 70 <= h <= 150:  # olive-muted cinema greens
        h = (h - 12.0) % 360.0
        s = clamp01(s * 0.82)
    r, g, b = hsl_to_rgb(h, s, l)
    return split_tone(r, g, b, (-0.030, 0.016, 0.038), (0.035, 0.014, -0.032))


def lut_ricoh_pos(r: float, g: float, b: float) -> tuple[float, float, float]:
    """Ricoh GR Positive Film — crisp street contrast, deep shadows, rich blues and reds."""
    r = scurve(r, contrast=1.26, toe=0.005, shoulder=0.985, gamma=1.01)
    g = scurve(g, contrast=1.25, toe=0.005, shoulder=0.980, gamma=1.02)
    b = scurve(b, contrast=1.28, toe=0.008, shoulder=0.975, gamma=1.00)
    h, s, l = rgb_to_hsl(r, g, b)
    if 195 <= h <= 255:  # deep GR cobalt blue
        l = clamp01(l * 0.92)
        s = clamp01(s * 1.18)
    elif h <= 25 or h >= 335:  # punchy crimson red
        s = clamp01(s * 1.16)
    else:
        s = clamp01(s * 1.04)
    r, g, b = hsl_to_rgb(h, s, l)
    return split_tone(r, g, b, (-0.012, -0.004, 0.022), (0.018, 0.012, -0.006))


def lut_forest_matte(r: float, g: float, b: float) -> tuple[float, float, float]:
    """Forest Matte Film — moody olive/pine greens, soft lifted shadow floor, calm earthy highlights."""
    r = scurve(r, contrast=0.98, toe=0.042, shoulder=0.945, gamma=1.03)
    g = scurve(g, contrast=0.96, toe=0.048, shoulder=0.950, gamma=1.01)
    b = scurve(b, contrast=1.00, toe=0.042, shoulder=0.925, gamma=1.05)
    h, s, l = rgb_to_hsl(r, g, b)
    if 65 <= h <= 165:  # deep moody emerald-pine greens
        h = (h + 12.0) % 360.0
        s = clamp01(s * 0.86)
        l = clamp01(l * 0.94)
    else:
        s = clamp01(s * 0.84)
    r, g, b = hsl_to_rgb(h, s, l)
    return split_tone(r, g, b, (-0.018, 0.022, 0.008), (0.022, 0.016, -0.015))


def lut_airy_jp(r: float, g: float, b: float) -> tuple[float, float, float]:
    """Airy Japanese Film (日系清透) — luminous highlights, cool cyan-blue airiness, clean soft skin."""
    r = scurve(r, contrast=0.88, toe=0.028, shoulder=0.995, gamma=0.89)
    g = scurve(g, contrast=0.89, toe=0.032, shoulder=0.998, gamma=0.88)
    b = scurve(b, contrast=0.88, toe=0.044, shoulder=1.000, gamma=0.86)
    h, s, l = rgb_to_hsl(r, g, b)
    if 180 <= h <= 245:  # airy pastel sky cyan-blue
        h = (h - 12.0) % 360.0
        s = clamp01(s * 1.06)
        l = clamp01(l * 1.03)
    elif 65 <= h <= 160:  # crisp fresh mint-green foliage
        h = (h + 10.0) % 360.0
        s = clamp01(s * 0.88)
    else:
        s = clamp01(s * 0.86)
    r, g, b = hsl_to_rgb(h, s, l)
    return split_tone(r, g, b, (-0.012, 0.014, 0.036), (-0.006, 0.012, 0.024))


def bake_9x9x9(fn: Callable[[float, float, float], tuple[float, float, float]]) -> list[int]:
    out: list[int] = []
    for bi in range(9):
        b = bi / 8.0
        for gi in range(9):
            g = gi / 8.0
            for ri in range(9):
                r = ri / 8.0
                rr, gg, bb = fn(r, g, b)
                out.append(int(round(clamp01(rr) * 255.0)))
                out.append(int(round(clamp01(gg) * 255.0)))
                out.append(int(round(clamp01(bb) * 255.0)))
    assert len(out) == 9 * 9 * 9 * 3
    return out


def main() -> None:
    cc_sz, cc_vals = parse_cube(CUBE_DIR / "classic_chrome_std.cube")
    nc_sz, nc_vals = parse_cube(CUBE_DIR / "classic_neg_std.cube")
    cw_sz, cw_vals = parse_cube(CUBE_DIR / "CINEWARM.cube")
    bw_sz, bw_vals = parse_cube(CUBE_DIR / "BW_HC.cube")
    tl_sz, tl_vals = parse_cube(CUBE_DIR / "teal.cube")

    slots: list[tuple[int, str, str, list[int]]] = [
        (1,  "富士 CC",     "Community classic_chrome_std.cube (SongxiaImage-lut)",
             bake_9x9x9(lambda r, g, b: sample_cube_trilinear(cc_sz, cc_vals, r, g, b))),
        (2,  "富士 NC",     "Community classic_neg_std.cube (SongxiaImage-lut)",
             bake_9x9x9(lambda r, g, b: sample_cube_trilinear(nc_sz, nc_vals, r, g, b))),
        (3,  "富士 Velvia", "Vivid landscape slide film", bake_9x9x9(lut_velvia)),
        (4,  "富士 Eterna", "Soft cinema film roll-off", bake_9x9x9(lut_eterna)),
        (5,  "柯达 Portra", "Kodak Portra 400 portrait film", bake_9x9x9(lut_portra400)),
        (6,  "柯达 Gold",   "Kodak Gold 200 warm nostalgic film", bake_9x9x9(lut_gold200)),
        (7,  "柯达 2383",   "Kodak 2383 cinema print film", bake_9x9x9(lut_kodak2383)),
        (8,  "电影暖调",    "Community CINEWARM.cube balanced for Standard & V-Log (LumiMod/LumixTool)",
             bake_9x9x9(lambda r, g, b: tuple(
                 clamp01(0.45 * orig + 0.55 * mapped)
                 for orig, mapped in zip((r, g, b), sample_cube_trilinear(cw_sz, cw_vals, r, g, b))
             ))),
        (9,  "理光正片",    "Ricoh GR Positive Film high-contrast street", bake_9x9x9(lut_ricoh_pos)),
        (10, "徕卡单色",    "Community BW_HC.cube (LumiMod/LumixTool)",
             bake_9x9x9(lambda r, g, b: sample_cube_trilinear(bw_sz, bw_vals, r, g, b))),
        (11, "青橙电影",    "Community teal.cube (SongxiaImage-lut)",
             bake_9x9x9(lambda r, g, b: sample_cube_trilinear(tl_sz, tl_vals, r, g, b))),
        (12, "森系胶片",    "Forest matte earthy green film", bake_9x9x9(lut_forest_matte)),
        (13, "日系清透",    "Airy bright Japanese film", bake_9x9x9(lut_airy_jp)),
    ]

    lines = [
        "// RULES-ACTIVE-GLOBAL",
        "/* Auto-generated by tools/gen_builtin_luts.py",
        " * 13 built-in 9x9x9 RGB style LUTs (slots 1..13) paired with src/arri_logc3_lut.h",
        " * (slots 14..15: ARRI LogC3 / ARRI K1S1) for 15 out-of-the-box real-hardware LUTs.",
        " * Includes real community-tested .cube LUTs from SongxiaImage-lut & LumixTool.",
        " */",
        "#ifndef S5_BUILTIN_LUTS_9_H",
        "#define S5_BUILTIN_LUTS_9_H",
        "",
        "#include <stdint.h>",
        "",
        "/* Indexed as k_builtin_lut9[slot - 1][((b*9 + g)*9 + r)*3 + c], 13 * 2187 = 28,431 B */",
        "static const uint8_t k_builtin_lut9[13][2187] = {",
    ]
    for slot_id, zh_name, desc, arr in slots:
        lines.append(f"    /* Slot {slot_id:2d}: {zh_name} — {desc} */")
        lines.append("    {")
        for i in range(0, len(arr), 18):
            chunk = ", ".join(f"{v:3d}u" for v in arr[i:i + 18])
            lines.append(f"        {chunk},")
        lines.append("    },")
    lines.append("};")
    lines.append("")
    lines.append("#endif /* S5_BUILTIN_LUTS_9_H */")
    lines.append("")

    OUT_H.write_text("\n".join(lines), encoding="utf-8")
    print(f"Generated {OUT_H} ({OUT_H.stat().st_size:,} bytes, {len(slots)} x 9x9x9 LUTs)")
    # Sanity check visual distinctiveness (mid-gray & vivid skin/sky/foliage response)
    for slot_id, zh_name, _, arr in slots:
        # mid-gray (4,4,4)
        mg = arr[((4 * 9 + 4) * 9 + 4) * 3: ((4 * 9 + 4) * 9 + 4) * 3 + 3]
        # warm skin ~(7,5,4)
        sk = arr[((4 * 9 + 5) * 9 + 7) * 3: ((4 * 9 + 5) * 9 + 7) * 3 + 3]
        # blue sky ~(2,5,8)
        bl = arr[((8 * 9 + 5) * 9 + 2) * 3: ((8 * 9 + 5) * 9 + 2) * 3 + 3]
        print(f"  Slot {slot_id:2d} {zh_name:<10s} | MidGray={mg} | Skin={sk} | Sky={bl}")


if __name__ == "__main__":
    main()
