#!/usr/bin/env python3
"""Capture real QEMU ARMv7-A OpenVG Control Center screenshots across all 7 pages + S5II LUT Bar.

Two-phase workflow (no extra packages needed in s5-qemu:alpine):
  1. `--capture` (runs inside s5-qemu:alpine): executes real S5_MOD.BIN cc_egl_swap_overlay
     inside QEMU, intercepts eglQuerySurface / vgGeti / vgSeti / vgSetfv / vgClear, and
     writes draw-primitive streams to work/qemu_ui_capture/frames.json.
  2. `--render` (runs on host .venv with Pillow): composites captured OpenVG rectangles onto
     a clean 960x640 S5 viewfinder canvas and writes docs/screenshots/cc_page1..7.png,
     cc_lut_bar.png, and cc_overview_grid.png.
"""

from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tests"))

FRAMES_JSON = REPO_ROOT / "work" / "qemu_ui_capture" / "frames.json"
OUT_DIR = REPO_ROOT / "docs" / "screenshots"


def build_dummy_cube(title: str, tint: tuple[float, float, float]) -> bytes:
    lines = [f'TITLE "{title}"\n', "LUT_3D_SIZE 9\n"]
    tr, tg, tb = tint
    for b in range(9):
        for g in range(9):
            for r in range(9):
                rr = min(1.0, max(0.0, r / 8.0 * tr))
                gg = min(1.0, max(0.0, g / 8.0 * tg))
                bb = min(1.0, max(0.0, b / 8.0 * tb))
                lines.append(f"{rr:.4f} {gg:.4f} {bb:.4f}\n")
    return "".join(lines).encode("ascii")


def capture_in_qemu() -> None:
    from qemu_harness import S5QemuHarness, STATE_ADDR, TABLE_ADDR  # noqa: E402

    build_dir = REPO_ROOT / "build" / "permanent_ecdsa"
    out_dir = REPO_ROOT / "work" / "qemu_ui_capture" / "emu"
    out_dir.mkdir(parents=True, exist_ok=True)

    captured: dict[str, dict] = {"width": 960, "height": 640, "views": []}

    with S5QemuHarness(build_dir, out_dir) as h:
        h.files["A:\\LUT\\LIST.TXT"] = (
            b"Kodak_2383_Print.cube\n"
            b"Phantom_Neutral.cube\n"
            b"Fuji_Eterna_250D.cube\n"
            b"Amber_Cine_VLog.cube\n"
        )
        h.files["A:\\LUT\\Kodak_2383_Print.cube"] = build_dummy_cube("Kodak 2383", (1.02, 0.98, 0.94))
        h.files["A:\\LUT\\Phantom_Neutral.cube"] = build_dummy_cube("Phantom LUT", (1.0, 1.0, 1.0))
        h.files["A:\\LUT\\Fuji_Eterna_250D.cube"] = build_dummy_cube("Fuji Eterna", (0.96, 1.0, 1.02))
        h.files["A:\\LUT\\Amber_Cine_VLog.cube"] = build_dummy_cube("Amber Cine", (1.05, 0.95, 0.90))

        h.ready_drive(0, True)
        h.physical_key(mask=8)
        assert h.open_control_center() == 1

        # Select SD1 LUT cleanly via Page 2 item 14, then enable showcase V2 states so UI pills look rich
        h.e.write_mem(STATE_ADDR + 5, b"\x0e")  # cursor 14 (LUT Slot)
        h.gui_key(4, 0)  # Select SD1: Kodak 2383
        # Enable representative V2 states in CcState for realistic showcase capture
        # +51 video_unlock=1, +52 pblut=1, +53 cinema=1, +54 sound=1, +55 ttl=1, +56 flash120=1, +58 fn2=1
        h.e.write_mem(STATE_ADDR + 53, bytes([1, 1, 1, 1, 0, 1, 0]))
        # +64: vid_v2=2(full), scope=1(24/25p), alli=1, sq=0, hevc=2(265M), hhrs=1, lvcnd=2(ND4), timelaps=1
        h.e.write_mem(STATE_ADDR + 64, bytes([2, 1, 1, 0, 2, 1, 2, 1]))
        # +72: dualiso=2(HCG), cn_lang=1(简体), af=0, lidar=0, strength=0(100%), qmenu=0, fmtfac=3(Live3s), deco=2(PDeco), mburst=1, wfm=1, wpos=0, chud=2, asp=1, shut=1, sdfix=2, wifi=0
        h.e.write_mem(STATE_ADDR + 72, bytes([2, 1, 0, 0, 0, 0, 3, 2, 1, 1, 0, 2, 1, 1, 2, 0]))
        h.e.write_mem(STATE_ADDR + 100, struct.pack("<H", 34))  # realistic active hook count

        vg_geti, vg_seti, vg_setfv, vg_clear, egl_query = (
            0x065D9450, 0x065D93D6, 0x065D93F2, 0x065D9B0C, 0x064C2180
        )
        for addr in (vg_geti, vg_seti, vg_setfv, vg_clear, egl_query):
            h.e.breakpoint_add(addr)

        egl_cb = struct.unpack("<I", h.e.read_mem(TABLE_ADDR + 0x18, 4))[0]

        def render_one(tag: str, vis: int, cursor: int) -> None:
            h.e.write_mem(STATE_ADDR + 4, bytes([vis, cursor]))
            rects: list[list] = []
            cur_rgba = [0.0, 0.0, 0.0, 1.0]
            h.e.write_reg(0, 1)
            h.e.write_reg(1, 1)
            h.e.write_reg("sp", 0x0A002FF0)
            h.e.write_reg("lr", 0x0A003F00 | 1)
            h.e.write_reg("cpsr", 0x600001D3)
            h.jump(egl_cb)
            while True:
                h.e.resume(timeout=20)
                pc = h.e.read_reg("pc")
                if pc == 0x0A003F00:
                    break
                if pc == egl_query:
                    attr, out_p = h.e.read_reg(2), h.e.read_reg(3)
                    h.e.write_mem(out_p, struct.pack("<i", 960 if attr == 0x3057 else 640))
                    h.ret(1)
                elif pc == vg_geti:
                    h.ret(1)
                elif pc == vg_seti:
                    h.ret()
                elif pc == vg_setfv:
                    param = h.e.read_reg(0)
                    cnt = h.e.read_reg(1)
                    ptr = h.e.read_reg(2)
                    if param == 0x1121 and cnt == 4:
                        cur_rgba = list(struct.unpack("<4f", h.e.read_mem(ptr, 16)))
                    h.ret()
                elif pc == vg_clear:
                    x, y, w, hh = (
                        struct.unpack("<i", struct.pack("<I", h.e.read_reg(0)))[0],
                        struct.unpack("<i", struct.pack("<I", h.e.read_reg(1)))[0],
                        struct.unpack("<i", struct.pack("<I", h.e.read_reg(2)))[0],
                        struct.unpack("<i", struct.pack("<I", h.e.read_reg(3)))[0],
                    )
                    r_b = max(0, min(255, int(round(cur_rgba[0] * 255))))
                    g_b = max(0, min(255, int(round(cur_rgba[1] * 255))))
                    b_b = max(0, min(255, int(round(cur_rgba[2] * 255))))
                    a_b = max(0, min(255, int(round(cur_rgba[3] * 255))))
                    rects.append([x, y, w, hh, r_b, g_b, b_b, a_b])
                    h.ret()
                else:
                    h.handle(pc)
            captured["views"].append({"tag": tag, "rects": rects})
            print(f"Captured {tag}: {len(rects)} vgClear primitives")

        for p in range(7):
            # Pick a representative row on each page so selection highlight shines clearly
            sel_row = [0, 1, 0, 2, 0, 4, 0][p]
            render_one(f"cc_page{p + 1}", 1, p * 7 + sel_row)
        render_one("cc_lut_bar", 2, 0)
        render_one("cc_hud_overlay", 0, 0)

    FRAMES_JSON.parent.mkdir(parents=True, exist_ok=True)
    FRAMES_JSON.write_text(json.dumps(captured), encoding="utf-8")
    print(f"Saved QEMU OpenVG primitive trace -> {FRAMES_JSON}")


def render_pngs() -> None:
    from PIL import Image, ImageDraw  # noqa: E402

    data = json.loads(FRAMES_JSON.read_text(encoding="utf-8"))
    sw, sh = int(data["width"]), int(data["height"])
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    # Create clean dark S5 studio viewfinder backdrop so translucent UI looks crisp
    bg = Image.new("RGBA", (sw, sh), (10, 12, 16, 255))
    bdraw = ImageDraw.Draw(bg)
    for y in range(sh):
        t = y / max(1, sh - 1)
        r = int(14 + 12 * (1.0 - abs(t - 0.45)))
        g = int(17 + 15 * (1.0 - abs(t - 0.45)))
        b = int(24 + 18 * (1.0 - abs(t - 0.45)))
        bdraw.line([(0, y), (sw, y)], fill=(r, g, b, 255))
    # Subtle rule-of-thirds viewfinder hairlines behind panel
    for rx in (sw // 3, (sw * 2) // 3):
        bdraw.line([(rx, 24), (rx, sh - 24)], fill=(255, 255, 255, 18), width=1)
    for ry in (sh // 3, (sh * 2) // 3):
        bdraw.line([(24, ry), (sw - 24, ry)], fill=(255, 255, 255, 18), width=1)

    page_imgs: list[Image.Image] = []
    lut_bar_img: Image.Image | None = None
    for view in data["views"]:
        tag = view["tag"]
        overlay = Image.new("RGBA", (sw, sh), (0, 0, 0, 0))
        odraw = ImageDraw.Draw(overlay)
        for x, y_bot, w, h, r, g, b, a in view["rects"]:
            if w <= 0 or h <= 0:
                continue
            y_top = sh - y_bot - h
            odraw.rectangle([x, y_top, x + w - 1, y_top + h - 1], fill=(r, g, b, a))
        out = Image.alpha_composite(bg, overlay).convert("RGB")
        out_path = OUT_DIR / f"{tag}.png"
        out.save(out_path, format="PNG", optimize=True)
        print(f"Rendered {out_path} ({sw}x{sh})")
        if tag.startswith("cc_page"):
            page_imgs.append(out)
        elif tag == "cc_lut_bar":
            lut_bar_img = out

    if len(page_imgs) >= 7:
        # 4 cols x 2 rows overview grid (Pages 1..7 + Live LUT Bar -> 1960x688)
        grid_tiles = page_imgs[:7] + ([lut_bar_img] if lut_bar_img is not None else [])
        tw, th, pad = 468, 312, 16
        gw = tw * 4 + pad * 5
        gh = th * 2 + pad * 3
        grid = Image.new("RGB", (gw, gh), (8, 10, 14))
        for idx, im in enumerate(grid_tiles):
            col = idx % 4
            row = idx // 4
            resized = im.resize((tw, th), Image.Resampling.LANCZOS)
            grid.paste(resized, (pad + col * (tw + pad), pad + row * (th + pad)))
        grid_path = OUT_DIR / "cc_overview_grid.png"
        grid.save(grid_path, format="PNG", optimize=True)
        print(f"Rendered {grid_path} ({gw}x{gh})")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--capture", action="store_true")
    ap.add_argument("--render", action="store_true")
    args = ap.parse_args()
    if args.capture:
        capture_in_qemu()
    if args.render:
        render_pngs()
    if not args.capture and not args.render:
        capture_in_qemu()
        render_pngs()


if __name__ == "__main__":
    main()
