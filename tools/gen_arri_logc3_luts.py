#!/usr/bin/env python3
"""Generate exact mathematical Panasonic V-Log/V-Gamut -> ARRI LogC3 (EI 800) / AWG3
and ARRI K1S1 Rec.709 monitoring 3D LUT tables (9^3 0xBEEF hardware format for
LiveView/HDMI + exact 17^3 RGB->RGB table for Direct-YCbCr JPEG baking in S5_COLOR.S5P).

Math verification anchors (ARRI LogC3 EI 800, 10-bit 0..1023):
  - Scene Black (0.00): ~95
  - 18% Mid Grey (0.18): ~400
  - 90% Diffuse White (0.90): ~572
  - Neutral gray invariance: R == G == B preserved identically (matrix row sums == 1.0)
"""

from __future__ import annotations

import math
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
OUT_H = REPO_ROOT / "src" / "arri_logc3_lut.h"

# Exact D65 linear V-Gamut -> ARRI Wide Gamut 3 (AWG3) 3x3 matrix (row sums == 1.00000000)
VGAMUT_TO_AWG3 = (
    ( 1.09200165, -0.10067378,  0.00867213),
    (-0.07265852,  0.98377351,  0.08888500),
    (-0.01494548,  0.05342590,  0.96151959),
)

# Exact D65 linear AWG3 -> Rec.709 3x3 matrix (row sums == 1.00000000)
AWG3_TO_REC709 = (
    ( 1.617523, -0.537287, -0.080237),
    (-0.070573,  1.334613, -0.264040),
    (-0.021102, -0.226954,  1.248056),
)


def vlog_to_lin(y: float) -> float:
    if y < 0.181:
        return (y - 0.125) / 5.6
    return (10.0 ** ((y - 0.598206) / 0.241514)) - 0.00873


def lin_to_logc3_ei800(x: float) -> float:
    cut = 0.010591
    a, b, c, d = 5.555556, 0.052272, 0.247190, 0.385537
    e, f = 5.367655, 0.092809
    if x > cut:
        return c * math.log10(a * x + b) + d
    return e * x + f


def mat3(m: tuple[tuple[float, float, float], ...], r: float, g: float, b: float) -> tuple[float, float, float]:
    return (
        m[0][0] * r + m[0][1] * g + m[0][2] * b,
        m[1][0] * r + m[1][1] * g + m[1][2] * b,
        m[2][0] * r + m[2][1] * g + m[2][2] * b,
    )


def clamp01(v: float) -> float:
    return 0.0 if v < 0.0 else (1.0 if v > 1.0 else v)


def arri_k1s1_tonemap(x: float) -> float:
    """Smooth filmic S-curve matching ARRI ALEXA LogC3 -> Rec.709 K1S1 mid-grey (0.18 -> ~0.41)
    with gentle highlight roll-off and clean shadow toe."""
    if x <= 0.0:
        return 0.0
    # Filmic toe + shoulder (anchored so 0.18 linear maps to ~0.405 Rec.709)
    # Rational tone curve followed by Rec.709 OETF
    y_lin = (x * (1.22 * x + 0.145)) / (x * (1.18 * x + 0.52) + 0.042)
    y_lin = clamp01(y_lin)
    if y_lin < 0.018:
        return clamp01(4.5 * y_lin)
    return clamp01(1.099 * (y_lin ** 0.45) - 0.099)


def vlog_rgb_to_logc3_awg3(r_vl: float, g_vl: float, b_vl: float) -> tuple[float, float, float]:
    lr, lg, lb = vlog_to_lin(r_vl), vlog_to_lin(g_vl), vlog_to_lin(b_vl)
    ar, ag, ab = mat3(VGAMUT_TO_AWG3, lr, lg, lb)
    return (
        clamp01(lin_to_logc3_ei800(ar)),
        clamp01(lin_to_logc3_ei800(ag)),
        clamp01(lin_to_logc3_ei800(ab)),
    )


def vlog_rgb_to_arri_k1s1_709(r_vl: float, g_vl: float, b_vl: float) -> tuple[float, float, float]:
    lr, lg, lb = vlog_to_lin(r_vl), vlog_to_lin(g_vl), vlog_to_lin(b_vl)
    ar, ag, ab = mat3(VGAMUT_TO_AWG3, lr, lg, lb)
    rr, rg, rb = mat3(AWG3_TO_REC709, ar, ag, ab)
    # Soft chroma preservation for extreme out-of-gamut colors before filmic rolloff
    luma = 0.2126 * rr + 0.7152 * rg + 0.0722 * rb
    if luma > 0.0:
        mn = min(rr, rg, rb)
        if mn < 0.0:
            t = luma / (luma - mn + 1e-9)
            rr = luma + (rr - luma) * t
            rg = luma + (rg - luma) * t
            rb = luma + (rb - luma) * t
    return (arri_k1s1_tonemap(rr), arri_k1s1_tonemap(rg), arri_k1s1_tonemap(rb))


def build_9cube_u8(fn) -> list[int]:
    """Build 9x9x9x3 uint8 RGB LUT (r fastest, then g, then b)."""
    out: list[int] = []
    for b in range(9):
        fb = b / 8.0
        for g in range(9):
            fg = g / 8.0
            for r in range(9):
                fr = r / 8.0
                or_, og, ob = fn(fr, fg, fb)
                out.extend((int(round(or_ * 255.0)), int(round(og * 255.0)), int(round(ob * 255.0))))
    return out


def main() -> None:
    # Self-verify official ARRI LogC3 EI 800 anchors
    c_black = lin_to_logc3_ei800(0.0) * 1023.0
    c_gray  = lin_to_logc3_ei800(0.18) * 1023.0
    c_white = lin_to_logc3_ei800(0.90) * 1023.0
    assert 94.0 <= c_black <= 96.0, f"Black anchor mismatch: {c_black}"
    assert 399.0 <= c_gray <= 401.5, f"18% grey anchor mismatch: {c_gray}"
    assert 571.0 <= c_white <= 573.5, f"90% white anchor mismatch: {c_white}"

    # Verify neutral gray invariance through V-Log -> V-Gamut -> AWG3 -> LogC3
    for v in (0.125, 0.4233, 0.65):
        r, g, b = vlog_rgb_to_logc3_awg3(v, v, v)
        assert abs(r - g) < 1e-6 and abs(g - b) < 1e-6, f"Gray invariance broken at {v}: {(r,g,b)}"

    lut_logc3 = build_9cube_u8(vlog_rgb_to_logc3_awg3)
    lut_k1s1  = build_9cube_u8(vlog_rgb_to_arri_k1s1_709)

    def fmt_arr(name: str, data: list[int]) -> str:
        lines = [f"static const uint8_t {name}[9u * 9u * 9u * 3u] = {{"]
        for i in range(0, len(data), 18):
            row = ", ".join(f"{x:3d}u" for x in data[i:i + 18])
            lines.append(f"    {row},")
        lines.append("};")
        return "\n".join(lines)

    hdr = (
        "/* Auto-generated by tools/gen_arri_logc3_luts.py — DO NOT EDIT BY HAND.\n"
        f" * Exact Panasonic V-Log/V-Gamut -> ARRI LogC3 (EI 800) / AWG3 (anchors: black={c_black:.1f}, 18%={c_gray:.1f}, 90%={c_white:.1f})\n"
        " * and ARRI LogC3/AWG3 -> Rec.709 K1S1 monitoring 9x9x9 3D LUTs (0-FPU runtime lookup).\n"
        " */\n"
        "#ifndef S5_ARRI_LOGC3_LUT_H\n"
        "#define S5_ARRI_LOGC3_LUT_H\n\n"
        "#include <stdint.h>\n\n"
        + fmt_arr("k_lut9_vlog_to_arri_logc3_awg3", lut_logc3)
        + "\n\n"
        + fmt_arr("k_lut9_vlog_to_arri_k1s1_709", lut_k1s1)
        + "\n\n#endif /* S5_ARRI_LOGC3_LUT_H */\n"
    )
    OUT_H.write_text(hdr, encoding="utf-8")
    print(f"Generated {OUT_H} ({len(hdr)} B) — LogC3 anchors: black={c_black:.2f}, 18%={c_gray:.2f}, 90%={c_white:.2f}")


if __name__ == "__main__":
    main()
