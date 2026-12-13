#!/usr/bin/env python3
"""Capture real QEMU ARMv7-A OpenVG Control Center screenshots across all 8 v1.1.0 pages,
EVF 1024x768 zero-bleed view, LUT Quick Bar, and Live Photo + Cinema HUD overlay.

Two-phase workflow (no extra packages needed in s5-qemu:alpine):
  1. `--capture` (runs inside s5-qemu:alpine): executes real v1.1.0 S5_MOD.BIN + 8 .S5P plugins
     inside QEMU, intercepts eglQuerySurface / vgGeti / vgSeti / vgSetfv / vgClear, and
     writes draw-primitive streams to work/qemu_ui_capture/frames.json.
  2. `--render` (runs on host .venv with Pillow): composites captured OpenVG rectangles onto
     clean viewfinder canvases and writes docs/screenshots/cc_page1..8.png,
     cc_evf_1024x768.png, cc_lut_bar.png, cc_hud_overlay.png, and cc_overview_grid.png.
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

    captured: dict[str, object] = {"views": []}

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

        # Enable representative showcase toggles through real UI keys so plugins & hit counters look authentic
        # Page 0: Video Unlock, True 24p, ALL-I, Cinema
        for r in (0, 2, 4, 10):
            h.e.write_mem(STATE_ADDR + 0x05, bytes([0, r]))
            h.gui_key(7)
        # Page 1: AF Video Anti-Pulse + AF-S Fast+Precision
        h.e.write_mem(STATE_ADDR + 0x05, bytes([1, 0]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([2]))
        h.gui_key(7)
        h.gui_key(7)
        h.gui_key(7)
        # Page 2: HHRS 96MP (0), AF-C Burst (3), 6K Photo 260M (4), Live ND4 (5), HZOOM 1.20x (8)
        h.e.write_mem(STATE_ADDR + 0x05, bytes([2, 0]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([3]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([4]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([5]))
        h.gui_key(7)
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([8]))
        h.gui_key(7)
        # Page 3: LUT VLog->709 + Dither + Playback guard + LUT Hotkey
        h.e.write_mem(STATE_ADDR + 0x05, bytes([3, 1]))
        h.gui_key(7)
        for r in (4, 8, 9):
            h.e.write_mem(STATE_ADDR + 0x06, bytes([r]))
            h.gui_key(7)
        # Page 4: Live Photo ON (Still dial = 0) + HLG->HEIC
        h.e.write_mem(0x0B397588, struct.pack("<I", 0))
        h.e.write_mem(STATE_ADDR + 0x05, bytes([4, 0]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([2]))
        h.gui_key(7)
        # Page 5: WFM + Cinema HUD (Full) + 2.39:1 guide + Persistent Shutoff
        h.e.write_mem(STATE_ADDR + 0x05, bytes([5, 4]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([7]))
        h.gui_key(7)
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([8]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([14]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([15]))
        h.gui_key(7)
        h.gui_key(7)
        # Page 6: SD 600mA + PR #103 Playback + Safe Format + 27-Language
        h.e.write_mem(STATE_ADDR + 0x05, bytes([6, 0]))
        h.gui_key(7)
        h.gui_key(7)
        for r in (1, 3, 4):
            h.e.write_mem(STATE_ADDR + 0x06, bytes([r]))
            h.gui_key(7)

        vg_geti, vg_seti, vg_setfv, vg_clear, egl_query = (
            0x065D9450, 0x065D93D6, 0x065D93F2, 0x065D9B0C, 0x064C2180
        )
        for addr in (vg_geti, vg_seti, vg_setfv, vg_clear, egl_query):
            h.e.breakpoint_add(addr)

        egl_cb = struct.unpack("<I", h.e.read_mem(TABLE_ADDR + 0x18, 4))[0]

        def render_one(tag: str, vis: int, page: int, cursor: int, sw: int = 960, sh: int = 640, evf: int = 0) -> None:
            h.e.write_mem(0x08C98790, struct.pack("<I", evf))
            h.e.write_mem(STATE_ADDR + 0x04, bytes([vis, page, cursor, 0]))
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
                    h.e.write_mem(out_p, struct.pack("<i", sw if attr == 0x3057 else sh))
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
            captured["views"].append({"tag": tag, "width": sw, "height": sh, "rects": rects})
            print(f"Captured {tag} ({sw}x{sh}): {len(rects)} vgClear primitives")

        sel_rows = [0, 0, 0, 0, 0, 4, 1, 0]
        for p in range(8):
            # Show live plugin/hook footer on normal pages; keep Live Photo toast on Page 5 (p==4)
            h.e.write_mem(STATE_ADDR + 0x53, bytes([90 if p == 4 else 0]))
            render_one(f"cc_page{p + 1}", 1, p, sel_rows[p], 960, 640)
        h.e.write_mem(STATE_ADDR + 0x53, bytes([0]))
        # Pre-star representative favorites so Video Favorites Manager preview looks informative
        h.e.write_mem(STATE_ADDR + 0x94, bytes([0x3F, 0x10, 0x45, 0x48, 0x00, 0x00]))
        h.e.write_mem(STATE_ADDR + 0x9A, bytes([2, 0]))  # vid_fav_cursor=2 (5.9K 29.97p), scroll=0
        render_one("cc_disp_help", 5, 0, 0, 960, 640)
        render_one("cc_vid_favorites", 6, 0, 13, 960, 640)
        render_one("cc_evf_1024x768", 1, 0, 0, 1024, 768, evf=1)
        render_one("cc_lut_bar", 2, 3, 0, 960, 640)
        render_one("cc_hud_overlay", 0, 0, 0, 960, 640)

    FRAMES_JSON.parent.mkdir(parents=True, exist_ok=True)
    FRAMES_JSON.write_text(json.dumps(captured), encoding="utf-8")
    print(f"Saved QEMU OpenVG primitive trace -> {FRAMES_JSON}")


def make_backdrop(sw: int, sh: int):
    from PIL import Image, ImageDraw  # noqa: E402

    bg = Image.new("RGBA", (sw, sh), (10, 12, 16, 255))
    bdraw = ImageDraw.Draw(bg)
    for y in range(sh):
        t = y / max(1, sh - 1)
        r = int(16 + 18 * (1.0 - abs(t - 0.45)))
        g = int(20 + 22 * (1.0 - abs(t - 0.45)))
        b = int(28 + 26 * (1.0 - abs(t - 0.45)))
        bdraw.line([(0, y), (sw, y)], fill=(r, g, b, 255))
    for rx in (sw // 3, (sw * 2) // 3):
        bdraw.line([(rx, 24), (rx, sh - 24)], fill=(255, 255, 255, 22), width=1)
    for ry in (sh // 3, (sh * 2) // 3):
        bdraw.line([(24, ry), (sw - 24, ry)], fill=(255, 255, 255, 22), width=1)
    return bg


def render_pngs() -> None:
    from PIL import Image, ImageDraw  # noqa: E402

    data = json.loads(FRAMES_JSON.read_text(encoding="utf-8"))
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    page_imgs: list[Image.Image] = []
    for view in data["views"]:
        tag = view["tag"]
        sw = int(view.get("width", 960))
        sh = int(view.get("height", 640))
        bg = make_backdrop(sw, sh)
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

    if len(page_imgs) >= 8:
        tw, th, pad = 468, 312, 16
        gw = tw * 4 + pad * 5
        gh = th * 2 + pad * 3
        grid = Image.new("RGB", (gw, gh), (8, 10, 14))
        for idx, im in enumerate(page_imgs[:8]):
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
