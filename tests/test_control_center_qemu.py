#!/usr/bin/env python3
"""QEMU ARMv7-A regression test for Mode-A loader + 2-page Control Center + Cinema + Sounds + pb3_stub:
1. No S5_MOD.BIN -> 100% stock fallback (Setup Menu, Fn LUT, UI events, physical keys, JPEG hook)
2. Drive not ready -> no FS probe; drive readiness transition triggers physical-key load
3. 2-page 14-item navigation (cursor 0..13, page 0..1)
4. Cinema Mode 12-halfword toggle ON & rollback OFF
5. Sound mode: stock / mute beep (0x06E35134=0) / SD WAV (A:\\SOUNDS\\01.wav -> 0x0F000000) & restore
6. Readonly SD card -> save fails gracefully, keeps menu open, does not fabricate SD_STAT_SAVED
7. Save S5_CC.CFG (80B v4) & cold-boot fresh QEMU machine -> auto-restores all settings
8. pb3_stub (0x879F7900) Direct-YCbCr JPEG baker & VG_SCISSORING (0x1131) check in eglSwapBuffers
"""

from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tests"))
from qemu_harness import S5QemuHarness, STATE_ADDR, TABLE_ADDR, BUFFER  # noqa: E402

CINEMA_ADDRS = [
    (0x06514FBC, 0xD006, 0xE006),
    (0x0652DA84, 0x201D, 0x200B),
    (0x067CD284, 0x201E, 0x200B),
    (0x065256B4, 0x4879, 0x2301),
    (0x065256B6, 0xF24D, 0xE7F9),
    (0x065256B8, 0x433C, 0xBF00),
    (0x067C936A, 0x488B, 0x2001),
    (0x067C936C, 0xF64D, 0xE0B5),
    (0x067C936E, 0x734E, 0xBF00),
    (0x06524AA8, 0x4891, 0x2001),
    (0x06524AAA, 0xF64E, 0xE006),
    (0x06524AAC, 0x61F4, 0xBF00),
]


def make_test_wav(pcm_samples: int = 128) -> bytes:
    data = b"\x11\x22" * pcm_samples
    fmt_chunk = struct.pack("<4sIHHIIHH", b"fmt ", 16, 1, 1, 44100, 88200, 2, 16)
    data_chunk = struct.pack("<4sI", b"data", len(data)) + data
    riff = struct.pack("<4sI4s", b"RIFF", 4 + len(fmt_chunk) + len(data_chunk), b"WAVE")
    return riff + fmt_chunk + data_chunk


def read_u16(h: S5QemuHarness, va: int) -> int:
    return struct.unpack("<H", h.e.read_mem(va, 2))[0]


def read_u32(h: S5QemuHarness, va: int) -> int:
    return struct.unpack("<I", h.e.read_mem(va, 4))[0]


def goto_item(h: S5QemuHarness, target: int) -> None:
    for _ in range(56):
        if h.state_byte(5) == target:
            return
        h.gui_key(6, 0)
    raise AssertionError(f"Failed to reach item {target} (stuck at {h.state_byte(5)})")


def main() -> None:
    build_dir = REPO_ROOT / "build" / "permanent_ecdsa"
    out_root = REPO_ROOT / "work" / "qemu_cc_test"
    report = {"hardware_tested": False, "checks": []}

    # 1. No S5_MOD.BIN -> 100% stock fallback
    with S5QemuHarness(build_dir, out_root / "no_mod", mod_bytes=b"") as h:
        del h.files["A:\\S5_MOD.BIN"]
        h.ready_drive(0, True)
        h.physical_key(mask=8)
        assert h.e.read_mem(TABLE_ADDR + 8, 1)[0] == 0
        assert h.open_control_center() == 0
        assert h.e.read_mem(TABLE_ADDR + 8, 1)[0] == 0
        # pb3_stub with unloaded mod table returns cleanly
        h.e.write_mem(BUFFER, b"\x00" * 0x40)
        assert h.call(0x879F7900, 1, BUFFER) == 0
        report["checks"].append("Missing S5_MOD.BIN cleanly falls back to 100% stock behavior")

    # 2. Drive not ready -> ready transition + full 2-page CC + Cinema + Sounds + Save + Cold boot
    with S5QemuHarness(build_dir, out_root / "full_flow") as h:
        h.files["A:\\SOUNDS\\01.wav"] = make_test_wav(64)

        # Drive not ready yet -> physical key must not probe FS
        h.ready_drive(0, False)
        h.physical_key(mask=8)
        assert h.fs_calls == 0 and h.e.read_mem(TABLE_ADDR + 8, 1)[0] == 0

        # Drive becomes ready -> physical key loads S5_MOD.BIN
        h.ready_drive(0, True)
        h.physical_key(mask=8)
        assert h.e.read_mem(TABLE_ADDR + 8, 1)[0] == 1 and h.fs_calls > 0
        report["checks"].append("Drive-not-ready guard & readiness-transition physical key load verified")

        # Open Control Center & verify 6-page navigation (cursor 0..41)
        assert h.open_control_center() == 1
        assert h.state_byte(4) == 1 and h.state_byte(5) == 0 and h.state_byte(50) == 0

        # Move to item 6 (Cinema Mode) on page 0 -> toggle ON
        for _ in range(6):
            h.gui_key(6, 0)  # Down
        assert h.state_byte(5) == 6 and h.state_byte(50) == 0
        h.gui_key(4, 0)  # Right -> Cinema Mode ON
        assert h.state_byte(53) == 1
        for va, _, patch in CINEMA_ADDRS:
            assert read_u16(h, va) == patch, f"Cinema patch missing @ 0x{va:08x}"
        report["checks"].append("Cinema Mode 12-halfword live injection verified")

        # Navigate across pages to Page 3 (Flash & Preview) -> item 26 (Sound Mode): 0 -> 1 (Mute) -> 2 (SD WAV)
        goto_item(h, 26)
        assert h.state_byte(5) == 26 and h.state_byte(50) == 3
        h.gui_key(4, 0)
        assert h.state_byte(54) == 1 and h.state_byte(7) == 1 and read_u32(h, 0x06E35134) == 0
        h.gui_key(4, 0)
        assert h.state_byte(54) == 2 and h.state_byte(7) == 0 and h.state_byte(62) == 1
        snd1_ptr = read_u32(h, 0x06E35100 + 32 + 0x04)
        snd1_len = read_u32(h, 0x06E35100 + 32 + 0x14)
        assert 0x0F000000 <= snd1_ptr < 0x0F2F0000 and snd1_len == 128
        report["checks"].append("Sound mode mute & A:\\SOUNDS\\01.wav loading (<0x0F2F0000) verified")

        # Navigate to Page 5 (System) -> item 39 (Save & Exit)
        goto_item(h, 39)
        assert h.state_byte(5) == 39 and h.state_byte(50) == 5
        h.readonly = True
        h.gui_key(7, 0)  # Center/SET -> save fails
        assert h.state_byte(4) == 1 and h.state_byte(10) == 4  # stays open, SD_STAT_SAVE_FAILED
        report["checks"].append("Readonly SD save failure keeps Control Center open & sets SD_STAT_SAVE_FAILED")

        # Enable write & save A:\S5_CC.CFG (128B v5)
        h.readonly = False
        h.gui_key(7, 0)
        assert h.state_byte(4) == 0 and h.state_byte(10) == 2
        saved_cfg = h.files["A:\\S5_CC.CFG"]
        assert len(saved_cfg) == 128
        magic, ver = struct.unpack_from("<II", saved_cfg, 0)
        assert magic == 0x46433553 and ver == 5
        report["checks"].append("Saved 128B S5_CC.CFG v5 cleanly and closed Control Center")

        # Test SD CUBE LUT load + pb3_stub Direct-YCbCr JPEG hook path
        cube = ["TITLE \"Inverse\"\n", "LUT_3D_SIZE 9\n"]
        cube += [
            f"{1.0 - r / 8.0:.4f} {1.0 - g / 8.0:.4f} {1.0 - b / 8.0:.4f}\n"
            for b in range(9) for g in range(9) for r in range(9)
        ]
        h.files["A:\\LUT\\LIST.TXT"] = b"Inverse.cube\n"
        h.files["A:\\LUT\\Inverse.cube"] = "".join(cube).encode("ascii")
        assert h.open_control_center() == 1
        goto_item(h, 14)
        assert h.state_byte(5) == 14 and h.state_byte(50) == 2
        h.gui_key(4, 0)  # Select SD1: Inverse
        assert h.state_byte(12) == 1 and h.isp[-1] == [1, 1, 1]
        h.gui_key(8, 0)  # PLAY closes menu

        width, height, stride = 1600, 720, 1600
        plane_size = stride * height
        y_addr, c_addr, desc_addr = 0x90000000, 0x90200000, 0x8E000000
        desc = bytearray(0x38)
        struct.pack_into("<IIHHIIHHHHI", desc, 0, y_addr, plane_size, stride, height,
                         c_addr, plane_size, stride, height, 0, 0, 0)
        struct.pack_into("<HHI", desc, 0x1C, width, height, 2)
        h.e.write_mem(desc_addr, desc)
        h.e.write_mem(y_addr, bytes([100]) * plane_size)
        h.e.write_mem(c_addr, bytes([128]) * plane_size)
        assert h.call(0x879F7900, 1, desc_addr, timeout=30) == 0
        baked_y = h.e.read_mem(y_addr, 16)
        assert baked_y != bytes([100]) * 16, "Direct-YCbCr LUT baker did not modify Y plane!"
        report["checks"].append("SD .cube LUT parse + pb3_stub Direct-YCbCr JPEG baker verified")

        # Verify cc_egl_swap_overlay passes VG_SCISSORING = 0x1131 (NOT 0x1102) & draws 2-page UI cleanly
        h.e.write_mem(STATE_ADDR + 4, b"\x01")  # CC_VIS_PANEL
        vg_geti, vg_seti, vg_setfv, vg_clear, egl_query = (
            0x065D9450, 0x065D93D6, 0x065D93F2, 0x065D9B0C, 0x064C2180
        )
        for addr in (vg_geti, vg_seti, vg_setfv, vg_clear, egl_query):
            h.e.breakpoint_add(addr)
        seen_vg_geti, seen_vg_seti, clear_count = [], [], 0
        # Read tbl->on_egl_swap @ TABLE_ADDR + 0x18
        egl_cb = read_u32(h, TABLE_ADDR + 0x18)
        h.e.write_reg(0, 1)
        h.e.write_reg(1, 1)
        h.e.write_reg("sp", 0x0A002FF0)
        h.e.write_reg("lr", 0x0A003F00 | 1)
        h.e.write_reg("cpsr", 0x600001D3)
        h.jump(egl_cb)
        while True:
            h.e.resume(timeout=15)
            pc = h.e.read_reg("pc")
            if pc == 0x0A003F00:
                break
            if pc == egl_query:
                attr, out_p = h.e.read_reg(2), h.e.read_reg(3)
                h.e.write_mem(out_p, struct.pack("<i", 960 if attr == 0x3057 else 640))
                h.ret(1)
            elif pc == vg_geti:
                seen_vg_geti.append(h.e.read_reg(0))
                h.ret(1)
            elif pc == vg_seti:
                seen_vg_seti.append((h.e.read_reg(0), h.e.read_reg(1)))
                h.ret()
            elif pc == vg_setfv:
                h.ret()
            elif pc == vg_clear:
                clear_count += 1
                h.ret()
            else:
                h.handle(pc)
        assert seen_vg_geti == [0x1131, 0x1130, 0x1170], f"Expected VG state queries, got {[hex(x) for x in seen_vg_geti]}"
        assert seen_vg_seti == [
            (0x1131, 0), (0x1130, 0), (0x1170, 0),
            (0x1170, 1), (0x1130, 1), (0x1131, 1),
        ], f"Unexpected vgSeti calls: {seen_vg_seti}"
        assert clear_count > 50, f"Expected full OpenVG UI draws, got {clear_count}"

        # Rear touchscreen test while panel is open (cc_touch_regions populated above):
        # First verify EVF eye sensor (0x0B14BFC0 = 1) suppresses touch & releases packet cleanly
        rel_before = len(h.released_touch_msgs)
        stk_before = len(h.stock_rear_touch)
        h.e.write_mem(0x0B14BFC0, struct.pack("<I", 1))
        h.rear_touch(160, 120, 1)
        h.rear_touch(160, 120, 2)
        assert len(h.stock_rear_touch) == stk_before and len(h.released_touch_msgs) == rel_before + 2
        h.e.write_mem(0x0B14BFC0, struct.pack("<I", 0))

        # Tap Left Category Rail Tab 1 (Photo page: x=0..176, y=130..198 -> 640x480: x~60, y~122)
        h.rear_touch(60, 122, 1)
        h.rear_touch(60, 122, 2)
        assert h.state_byte(50) == 1 and h.state_byte(5) == 7, f"Rear touch tab 1 failed: page={h.state_byte(50)} cursor={h.state_byte(5)}"

        # Close panel -> rear touch passes through to stock handler
        h.e.write_mem(STATE_ADDR + 4, b"\x00")
        h.rear_touch(100, 100, 1)
        h.rear_touch(100, 100, 2)
        assert len(h.stock_rear_touch) == stk_before + 2, "Stock rear touch passthrough failed when CC closed"
        report["checks"].append(f"QEMU executed cc_egl_swap_overlay ({clear_count} vgClear draws) + rear touchscreen EVF guard, tab tap & stock passthrough")

    # 3. Cold-boot fresh QEMU instance with saved S5_CC.CFG & A:\SOUNDS\01.wav -> auto-restore!
    with S5QemuHarness(build_dir, out_root / "coldboot_restore") as h2:
        h2.files["A:\\S5_CC.CFG"] = saved_cfg
        h2.files["A:\\SOUNDS\\01.wav"] = make_test_wav(64)
        h2.ready_drive(0, True)
        h2.physical_key(mask=8)
        assert h2.state_byte(53) == 1, "Cinema mode not auto-restored from S5_CC.CFG"
        assert h2.state_byte(54) == 2 and h2.state_byte(62) == 1, "Custom sound not auto-restored"
        for va, _, patch in CINEMA_ADDRS:
            assert read_u16(h2, va) == patch
        # Test Reset All (item 40) -> restores Cinema Mode & Sound Table to stock
        h2.open_control_center()
        goto_item(h2, 40)
        assert h2.state_byte(5) == 40
        h2.gui_key(7, 0)  # SET -> Reset All
        assert h2.state_byte(51) == 0 and h2.state_byte(53) == 0 and h2.state_byte(54) == 0
        for va, stock, _ in CINEMA_ADDRS:
            assert read_u16(h2, va) == stock, f"Cinema stock not restored @ 0x{va:08x}"
        report["checks"].append("Cold-boot auto-restore from S5_CC.CFG & Reset-All stock restoration verified")

    out_report = REPO_ROOT / "reports" / "control_center_qemu_report.json"
    out_report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"CONTROL CENTER QEMU PASS: {len(report['checks'])} checks")


if __name__ == "__main__":
    main()
