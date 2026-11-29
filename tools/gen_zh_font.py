#!/usr/bin/env python3
"""Generate compact 1-bit CJK (22x22) + ASCII (12x22) bitmap font header src/cc_font_zh.h
by scanning all CJK characters present in src/control_center.c."""

from __future__ import annotations

import re
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

REPO_ROOT = Path(__file__).resolve().parent.parent
SRC_C = REPO_ROOT / "src" / "control_center.c"
OUT_H = REPO_ROOT / "src" / "cc_font_zh.h"

FONT_CANDIDATES = [
    "/System/Library/Fonts/STHeiti Medium.ttc",
    "/System/Library/Fonts/PingFang.ttc",
    "/System/Library/Fonts/Hiragino Sans GB.ttc",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
]
FONT_SIZE = 20
CELL_H = 22
CJK_W = 22
ASCII_W = 12
THRESHOLD = 112


def find_font() -> str:
    for p in FONT_CANDIDATES:
        if Path(p).is_file():
            return p
    raise FileNotFoundError(f"No suitable CJK font found in {FONT_CANDIDATES}")


def extract_cjk_chars(source_path: Path) -> list[str]:
    text = source_path.read_text(encoding="utf-8")
    # Remove C comments first, then scan all double-quoted string literals
    no_comments = re.sub(r"/\*.*?\*/", "", text, flags=re.DOTALL)
    no_comments = re.sub(r"//[^\n]*", "", no_comments)
    chars: set[str] = set()
    for lit in re.findall(r'"([^"\n]*)"', no_comments):
        for ch in lit:
            if 0x80 <= ord(ch) <= 0xFFFF:
                chars.add(ch)
    return sorted(chars)


def rasterize_glyph(font: ImageFont.FreeTypeFont, ch: str, w: int, h: int) -> list[int]:
    img = Image.new("L", (w, h), 0)
    draw = ImageDraw.Draw(img)
    bbox = draw.textbbox((0, 0), ch, font=font)
    gw = bbox[2] - bbox[0]
    gh = bbox[3] - bbox[1]
    x = (w - gw) // 2 - bbox[0]
    y = (h - gh) // 2 - bbox[1] if ord(ch) >= 0x80 else (h - FONT_SIZE) // 2 + 1
    draw.text((x, y), ch, fill=255, font=font)
    rows = []
    px = img.load()
    for r in range(h):
        bits = 0
        for c in range(w):
            if px[c, r] >= THRESHOLD:
                bits |= 1 << (w - 1 - c)
        rows.append(bits)
    return rows


def main() -> None:
    font_path = find_font()
    font = ImageFont.truetype(font_path, FONT_SIZE)
    ascii_font = ImageFont.truetype(font_path, FONT_SIZE - 1)

    zh_chars = extract_cjk_chars(SRC_C)
    if not zh_chars:
        print("Error: zero CJK characters extracted from control_center.c", file=sys.stderr)
        raise SystemExit(1)

    lines = [
        "#ifndef CC_FONT_ZH_H",
        "#define CC_FONT_ZH_H",
        "",
        "#include <stdint.h>",
        "",
        f"#define CC_FONT_H       {CELL_H}",
        f"#define CC_FONT_CJK_W   {CJK_W}",
        f"#define CC_FONT_ASCII_W {ASCII_W}",
        f"#define CC_ZH_COUNT     {len(zh_chars)}u",
        "",
        "typedef struct {",
        "    uint16_t cp;",
        "    uint16_t pad;",
        f"    uint32_t rows[{CELL_H}];",
        "} CcZhGlyph;",
        "",
        f"static const uint16_t CC_ASCII_GLYPHS[95][{CELL_H}] = {{",
    ]
    for code in range(0x20, 0x7F):
        ch = chr(code)
        rows = rasterize_glyph(ascii_font, ch, ASCII_W, CELL_H)
        vals = ",".join(f"0x{v:03X}u" for v in rows)
        safe = ch if ch not in ("\\", "'") else ("\\\\" if ch == "\\" else "\\'")
        lines.append(f"    {{{vals}}}, /* '{safe}' */")
    lines.append("};")
    lines.append("")

    lines.append(f"static const CcZhGlyph CC_ZH_GLYPHS[{len(zh_chars)}] = {{")
    for ch in zh_chars:
        rows = rasterize_glyph(font, ch, CJK_W, CELL_H)
        vals = ",".join(f"0x{v:06X}u" for v in rows)
        lines.append(f"    {{ 0x{ord(ch):04X}u, 0u, {{{vals}}} }}, /* {ch} */")
    lines.append("};")
    lines.append("")
    lines.append("#endif /* CC_FONT_ZH_H */")
    lines.append("")

    OUT_H.write_text("\n".join(lines), encoding="utf-8")
    print(f"Generated {OUT_H} ({len(zh_chars)} CJK glyphs + 95 ASCII glyphs, {OUT_H.stat().st_size} B)")


if __name__ == "__main__":
    main()
