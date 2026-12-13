#!/usr/bin/env python3
"""Capture real QEMU ARMv7-A OpenVG Control Center screenshots across all 8 v1.1.0 pages,
EVF 1024x768 full-bleed view, DISP Help Popup, Video Favorites Manager, LUT Quick Bar,
and Live Photo + Cinema HUD overlay.

Two-phase workflow (zero extra packages needed in s5-qemu:alpine):
  1. `--capture` (runs inside s5-qemu:alpine): executes real v1.1.0 S5_MOD.BIN + 8 .S5P plugins
     inside QEMU, intercepts eglQuerySurface / vgGeti / vgSeti / vgSetfv / vgClear /
     vgCreateImage / vgDestroyImage / vgImageSubData / vgSetPixels / vgWritePixels,
     composites exact RGB565 GPU blits + RGBA vgClear draws onto the 1024x768 EGL surface,
     crops the visible viewport (960x640 top-left on Rear LCD mode=1; 1024x768 on EVF mode=2),
     and writes raw RGBA frames to work/qemu_ui_capture/*.rgba + frames.json manifest.
  2. `--render` (runs on host .venv with Pillow): composites captured hardware RGBA frames
     onto clean viewfinder canvases and writes docs/screenshots/cc_page1..8.png,
     cc_disp_help.png, cc_vid_favorites.png, cc_evf_1024x768.png, cc_lut_bar.png,
     cc_hud_overlay.png, and cc_overview_grid.png.
"""

from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tests"))

CAP_DIR = REPO_ROOT / "work" / "qemu_ui_capture"
FRAMES_JSON = CAP_DIR / "frames.json"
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


def rgb565_row_to_rgba(raw: bytes) -> bytes:
    out = bytearray(len(raw) * 2)
    o = 0
    for i in range(0, len(raw), 2):
        px = raw[i] | (raw[i + 1] << 8)
        r5 = (px >> 11) & 0x1F
        g6 = (px >> 5) & 0x3F
        b5 = px & 0x1F
        out[o]     = (r5 << 3) | (r5 >> 2)
        out[o + 1] = (g6 << 2) | (g6 >> 4)
        out[o + 2] = (b5 << 3) | (b5 >> 2)
        out[o + 3] = 255
        o += 4
    return bytes(out)


def capture_in_qemu() -> None:
    from qemu_harness import S5QemuHarness, STATE_ADDR, TABLE_ADDR  # noqa: E402

    build_dir = REPO_ROOT / "build" / "permanent_ecdsa"
    out_dir = CAP_DIR / "emu"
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

        # Enable representative showcase toggles through real UI keys
        # Page 0: Video Unlock, True 24p, ALL-I, Cinema
        for r in (0, 2, 4, 10):
            h.e.write_mem(STATE_ADDR + 0x05, bytes([0, r]))
            h.gui_key(7)
        # Page 1: AF Video Anti-Pulse + AF-S Fast+Precision + AI All Subjects
        h.e.write_mem(STATE_ADDR + 0x05, bytes([1, 0]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([2]))
        h.gui_key(7)
        h.gui_key(7)
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([3]))
        h.gui_key(7)
        # Page 2: HHRS (0), Dial-II H+ (2), 12-bit E-Shut (3->2), AF-C Speedup (4->2), E-Shut Sound (6), Live ND4 (8->2), HZOOM (11)
        h.e.write_mem(STATE_ADDR + 0x05, bytes([2, 0]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([2]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([3]))
        h.gui_key(7)
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([4]))
        h.gui_key(7)
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([6]))
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([8]))
        h.gui_key(7)
        h.gui_key(7)
        h.e.write_mem(STATE_ADDR + 0x06, bytes([11]))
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
        # Page 5: WFM + Cinema HUD (Full) + 2.39:1 guide + HW Monitor + Persistent Shutoff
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
        vg_create, vg_destroy, vg_subdata, vg_setpix, vg_wrpix = (
            0x065D9E78, 0x065D9EA0, 0x065D9EF0, 0x065DA020, 0x065DA06C
        )
        for addr in (vg_geti, vg_seti, vg_setfv, vg_clear, egl_query,
                     vg_create, vg_destroy, vg_subdata, vg_setpix, vg_wrpix):
            h.e.breakpoint_add(addr)

        egl_cb = struct.unpack("<I", h.e.read_mem(TABLE_ADDR + 0x18, 4))[0]

        vg_images: dict[int, dict] = {}
        next_img_id = 1

        def s32(u: int) -> int:
            return struct.unpack("<i", struct.pack("<I", u & 0xFFFFFFFF))[0]

        def render_one(tag: str, vis: int, page: int, cursor: int,
                       surf_w: int = 1024, surf_h: int = 768,
                       crop_w: int = 960, crop_h: int = 640,
                       disp_mode: int = 1) -> None:
            nonlocal next_img_id
            # Real S5 0x08C98790: 1 = Rear LCD (960x640 top-left of 1024x768), 2 = EVF (full 1024x768)
            h.e.write_mem(0x08C98790, struct.pack("<I", disp_mode))
            h.e.write_mem(0x0B392E98, struct.pack("<H", 0x1001))
            h.e.write_mem(0x08AA0CA7, b"\x00")
            h.e.write_mem(STATE_ADDR + 0x04, bytes([vis, page, cursor, 0]))

            # Hardware RGBA framebuffer (top-down, transparent initially so backdrop shows in HUD mode)
            fb = bytearray(surf_w * surf_h * 4)
            cur_rgba = [0.0, 0.0, 0.0, 1.0]
            stats = {"vgClear": 0, "vgImageSubData": 0, "vgSetPixels": 0, "vgWritePixels": 0}

            h.e.write_reg(0, 1)
            h.e.write_reg(1, 1)
            h.e.write_reg("sp", 0x0A002FF0)
            h.e.write_reg("lr", 0x0A003F00 | 1)
            h.e.write_reg("cpsr", 0x600001D3)
            h.jump(egl_cb)
            while True:
                h.e.resume(timeout=30)
                pc = h.e.read_reg("pc")
                if pc == 0x0A003F00:
                    break
                if pc == egl_query:
                    attr, out_p = h.e.read_reg(2), h.e.read_reg(3)
                    h.e.write_mem(out_p, struct.pack("<i", surf_w if attr == 0x3057 else surf_h))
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
                    stats["vgClear"] += 1
                    x, y_bot, w, hh = (s32(h.e.read_reg(i)) for i in range(4))
                    r_b = max(0, min(255, int(round(cur_rgba[0] * 255))))
                    g_b = max(0, min(255, int(round(cur_rgba[1] * 255))))
                    b_b = max(0, min(255, int(round(cur_rgba[2] * 255))))
                    a_b = max(0, min(255, int(round(cur_rgba[3] * 255))))
                    y_top = surf_h - y_bot - hh
                    x0 = max(0, x)
                    x1 = min(surf_w, x + w)
                    y0 = max(0, y_top)
                    y1 = min(surf_h, y_top + hh)
                    if x0 < x1 and y0 < y1:
                        row_px = bytes((r_b, g_b, b_b, a_b)) * (x1 - x0)
                        for yy in range(y0, y1):
                            off = (yy * surf_w + x0) * 4
                            fb[off:off + len(row_px)] = row_px
                    h.ret()
                elif pc == vg_create:
                    fmt, w, hh, _qual = h.e.read_reg(0), s32(h.e.read_reg(1)), s32(h.e.read_reg(2)), h.e.read_reg(3)
                    img_id = next_img_id
                    next_img_id += 1
                    vg_images[img_id] = {"fmt": fmt, "w": w, "h": hh, "buf": bytearray(w * hh * 4)}
                    h.ret(img_id)
                elif pc == vg_destroy:
                    vg_images.pop(h.e.read_reg(0), None)
                    h.ret()
                elif pc == vg_subdata:
                    stats["vgImageSubData"] += 1
                    img_id = h.e.read_reg(0)
                    data_ptr = h.e.read_reg(1)
                    stride = s32(h.e.read_reg(2))
                    _fmt = h.e.read_reg(3)
                    sp = h.e.read_reg("sp")
                    x, y_bot, w, hh = struct.unpack("<4i", h.e.read_mem(sp, 16))
                    img = vg_images.get(img_id)
                    if img is not None and w > 0 and hh > 0:
                        iw, ih, ibuf = img["w"], img["h"], img["buf"]
                        raw = h.e.read_mem(data_ptr, stride * hh)
                        for r in range(hh):
                            row_rgba = rgb565_row_to_rgba(raw[r * stride:r * stride + w * 2])
                            dst_y_top = ih - 1 - (y_bot + r)
                            if 0 <= dst_y_top < ih:
                                off = (dst_y_top * iw + x) * 4
                                ibuf[off:off + w * 4] = row_rgba
                    h.ret()
                elif pc == vg_setpix:
                    stats["vgSetPixels"] += 1
                    dx, dy_bot, src_id, sx = s32(h.e.read_reg(0)), s32(h.e.read_reg(1)), h.e.read_reg(2), s32(h.e.read_reg(3))
                    sp = h.e.read_reg("sp")
                    sy_bot, w, hh = struct.unpack("<3i", h.e.read_mem(sp, 12))
                    img = vg_images.get(src_id)
                    if img is not None and w > 0 and hh > 0:
                        iw, ih, ibuf = img["w"], img["h"], img["buf"]
                        for r in range(hh):
                            src_y_top = ih - 1 - (sy_bot + r)
                            dst_y_top = surf_h - 1 - (dy_bot + r)
                            if 0 <= src_y_top < ih and 0 <= dst_y_top < surf_h:
                                soff = (src_y_top * iw + sx) * 4
                                doff = (dst_y_top * surf_w + dx) * 4
                                fb[doff:doff + w * 4] = ibuf[soff:soff + w * 4]
                    h.ret()
                elif pc == vg_wrpix:
                    stats["vgWritePixels"] += 1
                    data_ptr = h.e.read_reg(0)
                    stride = s32(h.e.read_reg(1))
                    _fmt = h.e.read_reg(2)
                    dx = s32(h.e.read_reg(3))
                    sp = h.e.read_reg("sp")
                    dy_bot, w, hh = struct.unpack("<3i", h.e.read_mem(sp, 12))
                    if w > 0 and hh > 0:
                        raw = h.e.read_mem(data_ptr, stride * hh)
                        for r in range(hh):
                            row_rgba = rgb565_row_to_rgba(raw[r * stride:r * stride + w * 2])
                            dst_y_top = surf_h - 1 - (dy_bot + r)
                            if 0 <= dst_y_top < surf_h:
                                x0 = max(0, dx)
                                x1 = min(surf_w, dx + w)
                                if x0 < x1:
                                    src_off = (x0 - dx) * 4
                                    dst_off = (dst_y_top * surf_w + x0) * 4
                                    fb[dst_off:dst_off + (x1 - x0) * 4] = row_rgba[src_off:src_off + (x1 - x0) * 4]
                    h.ret()
                else:
                    h.handle(pc)

            # Crop visible display area (LCD = top-left 960x640 of 1024x768; EVF = full 1024x768)
            cropped = bytearray(crop_w * crop_h * 4)
            for yy in range(crop_h):
                soff = (yy * surf_w) * 4
                doff = (yy * crop_w) * 4
                cropped[doff:doff + crop_w * 4] = fb[soff:soff + crop_w * 4]

            raw_path = CAP_DIR / f"{tag}.rgba"
            raw_path.write_bytes(cropped)
            captured["views"].append({
                "tag": tag,
                "width": crop_w,
                "height": crop_h,
                "raw": raw_path.name,
                "stats": stats,
            })
            print(f"Captured {tag} ({crop_w}x{crop_h} from {surf_w}x{surf_h} disp={disp_mode}): {stats}")

        sel_rows = [0, 0, 2, 0, 0, 4, 1, 0]
        for p in range(8):
            h.e.write_mem(STATE_ADDR + 0x53, bytes([90 if p == 4 else 0]))
            render_one(f"cc_page{p + 1}", 1, p, sel_rows[p], 1024, 768, 960, 640, disp_mode=1)
        h.e.write_mem(STATE_ADDR + 0x53, bytes([0]))
        h.e.write_mem(STATE_ADDR + 0x94, bytes([0x3F, 0x10, 0x45, 0x48, 0x00, 0x00]))
        h.e.write_mem(STATE_ADDR + 0x9A, bytes([2, 0]))
        render_one("cc_disp_help", 5, 2, 2, 1024, 768, 960, 640, disp_mode=1)
        render_one("cc_vid_favorites", 6, 0, 14, 1024, 768, 960, 640, disp_mode=1)
        render_one("cc_evf_1024x768", 1, 2, 2, 1024, 768, 1024, 768, disp_mode=2)
        render_one("cc_lut_bar", 2, 3, 0, 1024, 768, 960, 640, disp_mode=1)
        render_one("cc_hud_overlay", 0, 0, 0, 1024, 768, 960, 640, disp_mode=1)

    CAP_DIR.mkdir(parents=True, exist_ok=True)
    FRAMES_JSON.write_text(json.dumps(captured, indent=2), encoding="utf-8")
    print(f"Saved QEMU OpenVG hardware framebuffer manifest -> {FRAMES_JSON}")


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
    from PIL import Image  # noqa: E402

    data = json.loads(FRAMES_JSON.read_text(encoding="utf-8"))
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    page_imgs: list[Image.Image] = []
    for view in data["views"]:
        tag = view["tag"]
        sw = int(view["width"])
        sh = int(view["height"])
        raw = (CAP_DIR / view["raw"]).read_bytes()
        overlay = Image.frombytes("RGBA", (sw, sh), raw)
        bg = make_backdrop(sw, sh)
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
