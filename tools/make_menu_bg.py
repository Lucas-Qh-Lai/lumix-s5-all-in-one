#!/usr/bin/env python3
"""Convert a wallpaper image (+ optional 4-channel UI colors) into A:\\MENU_BG.BIN
for the Lumix DC-S5 All-in-One Control Center (MBG3 OpenVG engine)."""

from __future__ import annotations

import argparse
import struct
import zlib
from pathlib import Path
from PIL import Image

MBG_MAGIC = 0x4D424733  # "MBG3"
MBG_FILE_VERSION = 1
MAX_ENCODED = 63488
MAX_PIXELS = 131072
MAX_ASSET_BYTES = 65536


def parse_hex_abgr(value: str | None) -> int:
    if not value:
        return 0
    s = value.strip().lstrip("#")
    if len(s) != 6:
        raise ValueError(f"Invalid #RRGGBB color: {value!r}")
    r, g, b = int(s[0:2], 16), int(s[2:4], 16), int(s[4:6], 16)
    return struct.unpack("<I", struct.pack("<4B", 0xFF, b, g, r))[0]


def lz77_encode(data: bytes) -> bytes:
    """Compact LZ77 compatible with menu_bg_engine.c decode_lz()."""
    n = len(data)
    pos = 0
    out = bytearray()
    lit_start = 0

    def flush_lit(end: int) -> None:
        nonlocal lit_start
        while lit_start < end:
            chunk = min(128, end - lit_start)
            out.append(chunk - 1)
            out.extend(data[lit_start:lit_start + chunk])
            lit_start += chunk

    # Fast hash-chain LZ77
    head: dict[bytes, int] = {}
    while pos < n:
        best_len = 0
        best_dist = 0
        if pos + 3 <= n:
            key = data[pos:pos + 3]
            cand = head.get(key)
            if cand is not None:
                dist = pos - cand
                if 1 <= dist <= 65535:
                    max_l = min(130, n - pos)
                    l = 3
                    while l < max_l and data[cand + l] == data[pos + l]:
                        l += 1
                    best_len = l
                    best_dist = dist
            head[key] = pos
        if best_len >= 3:
            flush_lit(pos)
            out.append(0x80 | (best_len - 3))
            out.extend(struct.pack("<H", best_dist))
            for k in range(1, best_len):
                if pos + k + 3 <= n:
                    head[data[pos + k:pos + k + 3]] = pos + k
            pos += best_len
            lit_start = pos
        else:
            pos += 1
    flush_lit(n)
    return bytes(out)


def encode_image(img_path: Path, tex_w: int, tex_h: int, colors: int = 160) -> tuple[bytes, bytes, int]:
    if tex_w * tex_h > MAX_PIXELS:
        raise ValueError(f"{tex_w}x{tex_h} exceeds {MAX_PIXELS} pixel limit")
    im = Image.open(img_path).convert("RGBA").resize((tex_w, tex_h), Image.Resampling.LANCZOS)
    raw = bytearray(im.tobytes())
    for i in range(0, len(raw), 4):
        if raw[i + 3] < 6:
            raw[i:i + 4] = b"\x00\x00\x00\x00"
    cleaned = Image.frombytes("RGBA", (tex_w, tex_h), bytes(raw))
    cur_colors = max(16, min(256, int(colors)))
    while True:
        pal_im = cleaned.quantize(colors=cur_colors, method=Image.Quantize.FASTOCTREE)
        indices = pal_im.tobytes()
        encoded = lz77_encode(indices)
        raw_pal = bytes(pal_im.getpalette("RGBA"))
        pal_count = len(raw_pal) // 4
        if len(encoded) + pal_count * 4 + 4 <= MAX_ASSET_BYTES and len(encoded) <= MAX_ENCODED:
            break
        if cur_colors > 64:
            cur_colors = max(64, cur_colors // 2)
        else:
            raise ValueError(f"Encoded size {len(encoded)} exceeds limit")
    pal_words = bytearray()
    for r, g, b, a in struct.iter_unpack("4B", raw_pal):
        pal_words.extend((a, round(b * a / 255), round(g * a / 255), round(r * a / 255)))
    return encoded, bytes(pal_words), pal_count


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--input", type=Path, required=True, help="Input PNG/JPG wallpaper")
    ap.add_argument("--out", type=Path, default=Path("MENU_BG.BIN"), help="Output MENU_BG.BIN path")
    ap.add_argument("--tex-w", type=int, default=440, help="Texture width (tex_w * tex_h <= 131072, default 440)")
    ap.add_argument("--tex-h", type=int, default=294, help="Texture height (default 294)")
    ap.add_argument("--disp-w", type=int, default=720)
    ap.add_argument("--disp-h", type=int, default=480)
    ap.add_argument("--normal-alpha", type=float, default=0.38)
    ap.add_argument("--selected-alpha", type=float, default=0.14)
    ap.add_argument("--quality", type=int, default=1, choices=(0, 1, 2))
    ap.add_argument("--cat-icon", default=None, help="Hex #RRGGBB for left category icons")
    ap.add_argument("--sub-icon", default=None, help="Hex #RRGGBB for sub-category icons")
    ap.add_argument("--title-text", default=None, help="Hex #RRGGBB for top title text")
    ap.add_argument("--list-text", default=None, help="Hex #RRGGBB for list item text")
    args = ap.parse_args()

    encoded, pal_bytes, pal_count = encode_image(args.input, args.tex_w, args.tex_h)
    pad_len = ((len(encoded) + 3) & ~3) - len(encoded)
    payload = encoded + (b"\x00" * pad_len) + pal_bytes
    assert len(payload) <= MAX_ASSET_BYTES, f"Asset {len(payload)} > {MAX_ASSET_BYTES}"

    crc = zlib.crc32(payload) & 0xFFFFFFFF
    ui_colors = [
        parse_hex_abgr(args.cat_icon),
        parse_hex_abgr(args.sub_icon),
        parse_hex_abgr(args.title_text),
        parse_hex_abgr(args.list_text),
    ]
    flags = 0x03  # FLAG_FILL_TAIL | FLAG_FULL_PAGE
    hdr = struct.pack(
        "<5I4H2h2H2f5I",
        MBG_MAGIC, MBG_FILE_VERSION, crc, len(encoded), len(pal_bytes),
        args.tex_w, args.tex_h, pal_count, args.quality,
        0, 0, args.disp_w, args.disp_h,
        float(args.normal_alpha), float(args.selected_alpha),
        flags, *ui_colors,
    )
    assert len(hdr) == 64
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(hdr + payload)
    print(f"Created {args.out} ({len(hdr) + len(payload)} B, {args.tex_w}x{args.tex_h}, pal={pal_count}, crc32=0x{crc:08x})")


if __name__ == "__main__":
    main()
