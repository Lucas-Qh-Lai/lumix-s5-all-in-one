#!/usr/bin/env python3
"""QEMU ARMv7-A execution test for Mode-A RAM-injected video expansion (4 verified modes):
- Verifies S5_MOD.BIN dynamically injects top-of-menu expanded tables & redirects pointers
- Verifies NTSC top [0x00ED, 0x00F4, 0x00F1] + all 17 stock MOV modes (40 entries)
- Verifies PAL top [0x00F3] + all 11 stock MOV modes (24 entries)
- Verifies excluded modes (0x00EF, 0x00F0, 0x00EE, 0x00F2, 0x0098) are NOT in menus
- Executes native firmware QID validator 0x064629B2 & mode converter 0x06825296
- Verifies LIVE_UI_BASE (0x08A6836C) live refresh and full atomic rollback to stock via Control Center
"""

from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tests"))
from qemu_harness import S5QemuHarness, STATE_ADDR, TABLE_ADDR, STACK  # noqa: E402

NTSC_UNLOCKED = [0x00ED, 0x00F4, 0x00F1]
PAL_UNLOCKED = [0x00F3]
EXCLUDED_QIDS = {0x00EF, 0x00F0, 0x00EE, 0x00F2, 0x0098}

NTSC_STOCK_17 = [
    0x0092, 0x0094, 0x0095, 0x0096, 0x0097, 0x009B, 0x009F, 0x00A1,
    0x00A5, 0x00A8, 0x00A7, 0x00BE, 0x00C0, 0x00CC, 0x00CE, 0x00D1, 0x00D2,
]
PAL_STOCK_11 = [
    0x0093, 0x00FE, 0x00FF, 0x009C, 0x00A0, 0x00A2, 0x00A6, 0x00BF,
    0x00C1, 0x00CD, 0x00CF,
]


def read_u16(h: S5QemuHarness, va: int) -> int:
    return struct.unpack("<H", h.e.read_mem(va, 2))[0]


def read_u32(h: S5QemuHarness, va: int) -> int:
    return struct.unpack("<I", h.e.read_mem(va, 4))[0]


def read_ui_qids(h: S5QemuHarness, base_va: int) -> list[tuple[int, int]]:
    out = []
    for k in range(64):
        qid, flag = struct.unpack("<HH", h.e.read_mem(base_va + k * 8, 4))
        if qid == 0xFFFF:
            break
        out.append((qid, flag))
    return out


def read_wl_qids(h: S5QemuHarness, base_va: int) -> list[int]:
    out = []
    for k in range(96):
        qid = read_u16(h, base_va + k * 2)
        if qid == 0xFFFF:
            break
        out.append(qid)
    return out


def main() -> None:
    build_dir = REPO_ROOT / "build" / "permanent_ecdsa"
    out_dir = REPO_ROOT / "work" / "qemu_video_test"
    report = {"hardware_tested": False, "checks": [], "native_qid_results": []}

    with S5QemuHarness(build_dir, out_dir) as h:
        # Pre-seed LIVE_UI_BASE with stock NTSC top QID 0x0092 before loading S5_MOD.BIN
        h.e.write_mem(0x08A6836C, struct.pack("<HHHH", 0x0092, 0x0104, 0, 0))
        h.e.write_mem(0x08CC4B76, b"\x06")  # MOV container
        h.e.write_mem(0x08CC59E6, b"\x00")  # normal recording
        h.e.write_mem(0x08CC59EC, b"\x00")  # NTSC whitelist

        # 1. Trigger boot load via first physical key press when drive A is ready
        h.ready_drive(0, True)
        h.physical_key(mask=8)
        assert h.e.read_mem(TABLE_ADDR + 8, 1)[0] == 1, "S5_MOD.BIN failed to load"
        assert h.state_byte(51) == 1, "video_unlock default should be enabled"
        assert h.state_byte(52) == 1, "playback_lut_fix default should be enabled"
        report["checks"].append("Boot physical key loads S5_MOD.BIN and activates default video_unlock + pblut_fix")

        # 2. Verify all dynamic RAM patches applied (pointers, time limit, Live HDMI, playback LUT)
        assert read_u32(h, 0x06462C34) == 0x870DD440
        assert read_u32(h, 0x06462C40) == 0x870DD4C0
        assert read_u32(h, 0x066931B8) == 0x870DD200
        assert read_u32(h, 0x066931D4) == 0x870DD360
        assert read_u16(h, 0x068261B6) == 0x2000
        assert read_u16(h, 0x066ACC9C) == 0xBF00
        assert read_u16(h, 0x0664425C) == 0xBF00
        assert read_u16(h, 0x066AE770) == 0xE013
        report["checks"].append("4 pointers + unlimited timer + Live HDMI + playback double-LUT fix verified in RAM")

        # 3. Verify NTSC/PAL UI & WL tables: top-of-menu ordering, zero stock removed, excluded modes absent
        ntsc_ui = read_ui_qids(h, 0x870DD200)
        pal_ui = read_ui_qids(h, 0x870DD360)
        ntsc_wl = read_wl_qids(h, 0x870DD440)
        pal_wl = read_wl_qids(h, 0x870DD4C0)

        assert len(ntsc_ui) == 40
        assert [q for q, _ in ntsc_ui[:6]] == [0x00ED, 0x80ED, 0x00F4, 0x80F4, 0x00F1, 0x80F1]
        expected_ntsc_tail = [x for q in NTSC_STOCK_17 for x in (q, 0x8000 | q)]
        assert [q for q, _ in ntsc_ui[6:]] == expected_ntsc_tail

        assert len(pal_ui) == 24
        assert [q for q, _ in pal_ui[:2]] == [0x00F3, 0x80F3]
        expected_pal_tail = [x for q in PAL_STOCK_11 for x in (q, 0x8000 | q)]
        assert [q for q, _ in pal_ui[2:]] == expected_pal_tail

        all_ui_qids = {q & 0x7FFF for q, _ in (ntsc_ui + pal_ui)}
        all_wl_qids = {q & 0x7FFF for q in (ntsc_wl + pal_wl)}
        assert not (all_ui_qids & EXCLUDED_QIDS), f"Excluded QIDs leaked to UI: {all_ui_qids & EXCLUDED_QIDS}"
        assert not (all_wl_qids & EXCLUDED_QIDS), f"Excluded QIDs leaked to WL: {all_wl_qids & EXCLUDED_QIDS}"
        assert set(NTSC_STOCK_17).issubset(all_wl_qids) and set(PAL_STOCK_11).issubset(all_wl_qids)

        # Verify LIVE_UI_BASE was live-refreshed with NTSC_UI_NEW (flags=0x0104)
        live_ui = read_ui_qids(h, 0x08A6836C)
        assert len(live_ui) == 40 and live_ui[0] == (0x00ED, 0x0104)
        report["checks"].append("NTSC (40) & PAL (24) top-of-menu tables, 17+11 stock preservation, and LIVE_UI_BASE refresh verified")

        # 4. Run native firmware QID validation (0x064629B2) & mode conversion (0x06825296)
        #    Copy ROM quality entries into 0x08AA45E0 so 0x066B2848 returns valid records.
        prog_bytes = (build_dir / "03_program.bin").read_bytes()
        # Scan ROM table starting at 0x070C5000..0x070C8000 for 40-byte entries matching target QIDs
        rom_entries = []
        target_qids = NTSC_UNLOCKED + PAL_UNLOCKED
        for qid in target_qids:
            found = None
            for off in range(0x070C5E00 - 0x06280000, 0x070C7500 - 0x06280000, 4):
                w0, w1 = struct.unpack_from("<II", prog_bytes, off)
                if w0 == qid and w1 in (5, 6):
                    found = prog_bytes[off:off + 40]
                    break
            assert found is not None, f"ROM table entry for QID 0x{qid:04x} not found"
            rom_entries.append(found)
        h.e.write_mem(0x08AA45E0, b"".join(rom_entries) + struct.pack("<10I", 0x8100, *([0] * 9)))

        for qid in target_qids:
            is_pal = qid in PAL_UNLOCKED
            h.e.write_mem(0x08CC59EC, b"\x01" if is_pal else b"\x00")
            for alias in (qid, qid | 0x8000):
                ok = h.call(0x064629B2, alias)
                assert ok == 1, f"Native validator 0x064629B2 rejected QID 0x{alias:04x}"
                h.e.write_mem(STACK, struct.pack("<I", 0))
                rec_mode = h.call(0x06825296, alias, 0, 0, 0)
                assert rec_mode != 0, f"Native converter 0x06825296 returned 0 for 0x{alias:04x}"
                report["native_qid_results"].append({
                    "qid": hex(alias),
                    "region": "PAL" if is_pal else "NTSC",
                    "valid": ok,
                    "recording_mode": hex(rec_mode),
                })
        report["checks"].append("Native firmware QID validator (0x064629B2) & mode converter (0x06825296) passed for all 4 modes")

        # 5. Toggle Video Mode (item 0: 1 -> 2 -> 0) and cycle HDMI/Limit (item 5: 0 -> 1 -> 2 -> 0) -> stock rollback
        h.open_control_center()
        assert h.state_byte(4) == 1
        assert h.state_byte(5) == 0
        h.gui_key(4, 0)  # item 0: 1 -> 2 (full_cinema)
        assert h.state_byte(64) == 2
        h.gui_key(4, 0)  # item 0: 2 -> 0 (stock table)
        assert h.state_byte(64) == 0 and h.state_byte(51) == 0
        for _ in range(5):
            h.gui_key(6, 0)  # Down to item 5 (HDMI & rec limit)
        assert h.state_byte(5) == 5
        h.gui_key(4, 0)  # 0 -> 1
        assert h.state_byte(51) == 1
        h.gui_key(4, 0)  # 1 -> 2
        assert h.state_byte(51) == 2
        h.gui_key(4, 0)  # 2 -> 0 (stock)
        assert h.state_byte(51) == 0
        assert read_u32(h, 0x06462C34) == 0x06F15E30
        assert read_u32(h, 0x06462C40) == 0x06F15E9A
        assert read_u32(h, 0x066931B8) == 0x08A68B6C
        assert read_u32(h, 0x066931D4) == 0x08A68C84
        assert read_u16(h, 0x068261B6) == 0x4628
        assert read_u16(h, 0x066ACC9C) == 0xD1E7
        assert read_u16(h, 0x0664425C) == 0xD17B
        live_after_off = read_ui_qids(h, 0x08A6836C)
        assert len(live_after_off) == 34 and live_after_off[0] == (0x0092, 0x0104)
        report["checks"].append("Control Center toggle OFF restores all 4 pointers, timer, Live HDMI, and LIVE_UI_BASE to 100% stock")

    out_report = REPO_ROOT / "reports" / "video_qemu_report.json"
    out_report.parent.mkdir(parents=True, exist_ok=True)
    out_report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"VIDEO QEMU PASS: {len(report['checks'])} checks, {len(report['native_qid_results'])} native QID evaluations")


if __name__ == "__main__":
    main()
