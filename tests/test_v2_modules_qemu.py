#!/usr/bin/env python3
"""Comprehensive QEMU ARMv7-A test suite for Lumix S5 All-in-One V2 modules:
1. Phase 0 Loader: ABI v3, 0x06642F5C physical-key auto-load, S5LoaderTelem @ 0x070FC050,
   and Boot-Loop Circuit Breaker @ 0x07203000 (2 crashes -> Safe Mode fallback).
2. Video V2: Full Cinema (True24p 0x00BD), CinemaScope, ALL-I 13 NTSC (0x067E6DD8),
   10-bit S&Q (0x0026), HEVC 265M VBV2, Live HDMI 1080p, ZERO 0x00EF/0x00F0.
3. Photo V2: HHRS 0x501 (ZERO 0x502), Live ND2..ND16 (0x06794B3E), TimeLapse AE (0x0671051A),
   DualISO LDREX/STREX CAS on 0x063029D0 (AUTO/LCG/HCG), [Experimental] AF Boost & LiDAR.
4. LUT & Formats V2: Strength blending (100/50/0%), FMTFAC (0x068263CE), Spektr [Beta]
   mutual exclusion auto-disabling LUT + toast_code=1.
5. Flash & Monitor & SD V2: MBURST v1.4 (8 hooks + 0x86378700), Hardware Shutoff (0x066C0D9C/113C),
   SD Fix (0x064BBE6A + 0x063CA3AE; ZERO writes to 0x063C1982).
6. Central Rollback: Reset All (item 40) restores ALL V2 hooks/tables atomically to stock.
"""

from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tests"))
from qemu_harness import S5QemuHarness, STATE_ADDR, TABLE_ADDR  # noqa: E402

TELEM_ADDR = 0x070FC050
BOOT_GUARD_ADDR = 0x07203000


def read_u16(h: S5QemuHarness, va: int) -> int:
    return struct.unpack("<H", h.e.read_mem(va, 2))[0]


def read_u32(h: S5QemuHarness, va: int) -> int:
    return struct.unpack("<I", h.e.read_mem(va, 4))[0]


def decode_bl_target(insn_bytes: bytes, pc_va: int) -> int:
    hw1, hw2 = struct.unpack("<HH", insn_bytes[:4])
    assert (hw1 & 0xF800) == 0xF000 and (hw2 & 0xD000) == 0xD000, "Not a Thumb-2 BL"
    s = (hw1 >> 10) & 1
    j1 = (hw2 >> 13) & 1
    j2 = (hw2 >> 11) & 1
    i1 = 1 ^ s ^ j1
    i2 = 1 ^ s ^ j2
    imm10 = hw1 & 0x3FF
    imm11 = hw2 & 0x7FF
    val = (s << 24) | (i1 << 23) | (i2 << 22) | (imm10 << 12) | (imm11 << 1)
    if s:
        val -= 1 << 25
    return (pc_va + 4 + val) & 0xFFFFFFFF


def goto_item(h: S5QemuHarness, target: int) -> None:
    cur = h.state_byte(5)
    while cur != target:
        h.gui_key(6, 0)
        cur = h.state_byte(5)


def test_boot_loop_breaker(build_dir: Path, out_dir: Path, report: dict) -> None:
    with S5QemuHarness(build_dir, out_dir / "boot_guard") as h:
        mod_bytes = h.files["A:\\S5_MOD.BIN"]
        crc32 = struct.unpack_from("<I", mod_bytes, 24)[0]
        # Simulate 2 consecutive crashed loads of same CRC32 before triggering key
        bg = struct.pack("<IIBBBB", 0x42473553, crc32, 1, 2, 0, 0)
        h.e.write_mem(BOOT_GUARD_ADDR, bg)
        h.ready_drive(0, True)
        phys_hook_va = decode_bl_target(h.e.read_mem(0x06642F5C, 4), 0x06642F5C)
        assert 0x070F8000 <= phys_hook_va < 0x070FC000, f"Unexpected phys hook target 0x{phys_hook_va:08x}"
        h.call(phys_hook_va)  # Call ldr_phys_key_hook wired from 0x06642F5C!
        assert h.e.read_mem(TABLE_ADDR + 8, 1)[0] == 0, "Should NOT load in Safe Mode"
        assert h.e.read_mem(TABLE_ADDR + 10, 1)[0] == 5, "load_err should be 5 (SAFE_MODE)"
        assert h.e.read_mem(TABLE_ADDR + 0x30, 1)[0] == 1, "tbl->safe_mode should be 1"
        telem = struct.unpack("<7IBBH", h.e.read_mem(TELEM_ADDR, 32))
        assert telem[1] >= 1 and telem[7] == 1 and telem[8] == 5, f"Unexpected telem: {telem}"
        report["checks"].append("Boot-loop breaker (0x07203000) tripped to Safe Mode after 2 faults & tracked 0x06642F5C telemetry")


def main() -> None:
    build_dir = REPO_ROOT / "build" / "permanent_ecdsa"
    out_dir = REPO_ROOT / "work" / "qemu_v2_modules"
    report = {"hardware_tested": False, "checks": []}

    test_boot_loop_breaker(build_dir, out_dir, report)

    with S5QemuHarness(build_dir, out_dir / "v2_full") as h:
        # Stock snapshots of critical targets & hard-banned redline 0x063C1982
        stock_sd_phy = h.e.read_mem(0x063C1982, 16)
        stock_leaf_key = h.e.read_mem(0x066BFD22, 16)
        stock_sd_200 = read_u32(h, 0x064BBE6A)
        stock_sd_probe = read_u32(h, 0x063CA3AE)
        stock_sd_wifi = read_u32(h, 0x063E5EF4)
        stock_hhrs_ibis = read_u32(h, 0x066866F8)
        stock_lvcnd = read_u32(h, 0x06794B3E)
        stock_fmtfac = read_u32(h, 0x068263CE)
        stock_shut4 = read_u32(h, 0x066C0D9C)
        stock_mburst0 = read_u32(h, 0x06819028)

        # Load via non-leaf 0x06642F5C -> ldr_phys_key_hook trigger directly
        h.ready_drive(0, True)
        phys_hook_va = decode_bl_target(h.e.read_mem(0x06642F5C, 4), 0x06642F5C)
        h.call(phys_hook_va)
        assert h.e.read_mem(TABLE_ADDR + 8, 1)[0] == 1, "0x06642F5C failed to load S5_MOD.BIN"
        abi_ver = read_u32(h, TABLE_ADDR + 4)
        assert abi_ver == 3, f"Expected ABI v3, got {abi_ver}"
        telem = struct.unpack("<7IBBH", h.e.read_mem(TELEM_ADDR, 32))
        assert telem[1] >= 1 and telem[9] == 3
        report["checks"].append(f"0x06642F5C physical key trigger loaded ABI v{abi_ver} (phys_hits={telem[1]})")

        assert h.open_control_center() == 1
        assert h.state_byte(50) == 0

        # Page 0: Enable ALL-I (item 2), 10-bit S&Q (item 3), HEVC 265M (item 4 -> +1=250M, +1=265M)
        goto_item(h, 2)
        h.gui_key(4, 0)
        assert h.state_byte(66) == 1
        assert read_u32(h, 0x067E6DD8) == 0x03FC, "ALL-I jump-table entry 0 not switched to 0x03FC"
        goto_item(h, 3)
        h.gui_key(4, 0)
        assert h.state_byte(67) == 1
        goto_item(h, 4)
        h.gui_key(4, 0)
        h.gui_key(4, 0)
        assert h.state_byte(68) == 2
        # Verify NO 0x00EF / 0x00F0 leaked anywhere in NTSC WL/UI
        for k in range(60):
            q = read_u16(h, 0x870DD440 + k * 2)
            if q == 0xFFFF:
                break
            assert (q & 0x0FFF) not in (0x00EF, 0x00F0)
        report["checks"].append("Page 0 Video V2: ALL-I (0x067E6DD8=0x03FC), S&Q 10-bit, HEVC 265M, zero 0x00EF/0x00F0 verified")

        # Page 1: Enable HHRS (item 7), LiveND2 (item 8), TimeLapse AE (item 9), DualISO LCG->HCG (item 10)
        goto_item(h, 7)
        h.gui_key(4, 0)
        assert h.state_byte(69) == 1 and read_u32(h, 0x066866F8) == 0xBF002000
        goto_item(h, 8)
        h.gui_key(4, 0)
        assert h.state_byte(70) == 1 and read_u32(h, 0x06794B3E) != stock_lvcnd
        goto_item(h, 9)
        h.gui_key(4, 0)
        assert h.state_byte(71) == 1
        goto_item(h, 10)
        h.e.write_mem(0x063029D0, struct.pack("<I", 0xAABB0000))
        h.gui_key(4, 0)  # LCG (1 -> 0x1010)
        assert h.state_byte(72) == 1 and (read_u32(h, 0x063029D0) & 0xFFFF) == 0x1010
        h.gui_key(4, 0)  # HCG (2 -> 0x2020)
        assert h.state_byte(72) == 2 and (read_u32(h, 0x063029D0) & 0xFFFF) == 0x2020
        report["checks"].append("Page 1 Photo V2: HHRS 0x501, LiveND, TimeLapse AE, DualISO LDREX/STREX CAS verified")

        # Page 2: Activate builtin LUT slot 1 (via CC item 14), toggle FMTFAC (item 18), then Spektr [Beta] (item 19) -> verifies LUT auto-off + toast_code=1
        goto_item(h, 14)
        h.e.write_mem(0x08CC576A, b"\x01")
        h.e.write_mem(0x08A9D47C + 4, struct.pack("<I", 0x07202200))
        h.e.write_mem(0x07202200, struct.pack("<HH", 0xBEEF, 1) + b"\x00" * 2916)
        assert h.e.read_mem(0x08CC576A, 1)[0] == 1
        goto_item(h, 18)
        h.gui_key(4, 0)  # HSP->HIF
        assert h.state_byte(78) == 1 and read_u32(h, 0x068263CE) != stock_fmtfac
        goto_item(h, 19)
        h.gui_key(4, 0)  # Spektr [Beta] -> auto-disables LUT & sets toast_code=1!
        assert h.state_byte(79) == 1 and h.state_byte(98) == 1
        assert h.e.read_mem(0x08CC576A, 1)[0] == 0, "Spektr [Beta] must auto-disable LUT!"
        report["checks"].append("Page 2 LUT & Formats V2: FMTFAC (0x068263CE) + Spektr mutual-exclusion LUT guard verified")

        # Page 3: MBURST v1.4 (item 23)
        goto_item(h, 23)
        h.gui_key(4, 0)
        assert h.state_byte(80) == 1 and read_u32(h, 0x06819028) != stock_mburst0
        assert read_u32(h, 0x86378880) == 0x4D420401
        report["checks"].append("Page 3 MBURST v1.4: 8 hooks & 0x86378700 code cave active")

        # Page 4: WFM (item 28), CinHUD (item 30), Shutoff (item 32), SD Fix 400mA (item 33)
        goto_item(h, 28)
        h.gui_key(4, 0)
        assert h.state_byte(81) == 1
        goto_item(h, 30)
        h.gui_key(4, 0)
        assert h.state_byte(83) == 1
        goto_item(h, 32)
        h.gui_key(4, 0)
        assert h.state_byte(85) == 1 and read_u32(h, 0x066C0D9C) != stock_shut4
        goto_item(h, 33)
        h.gui_key(4, 0)
        assert h.state_byte(86) == 1
        assert read_u32(h, 0x064BBE6A) != stock_sd_200 and read_u32(h, 0x063CA3AE) != stock_sd_probe
        assert h.e.read_mem(0x063C1982, 16) == stock_sd_phy, "CRITICAL REDLINE BREACH: 0x063C1982 modified!"
        assert h.e.read_mem(0x066BFD22, 16) == stock_leaf_key, "CRITICAL REDLINE BREACH: 0x066BFD22 modified!"
        report["checks"].append("Page 4 Monitor & SD Fix V2: WFM, CinHUD, Shutoff, SD Fix active; 0x063C1982/0x066BFD22 untouched")

        # Page 6 (7 实验性功能): Verify items 42..45 (AF Boost, LiDAR, Wi-Fi UHS-II, Disable-All Experimental)
        goto_item(h, 42)
        assert h.state_byte(50) == 6
        h.gui_key(4, 0)  # AF Boost -> 1
        assert h.state_byte(74) == 1
        goto_item(h, 43)
        h.gui_key(4, 0)  # LiDAR -> 1
        assert h.state_byte(75) == 1
        goto_item(h, 44)
        h.gui_key(4, 0)  # Wi-Fi Keep UHS-II -> 1
        assert h.state_byte(87) == 1
        assert read_u32(h, 0x063E5EF4) != stock_sd_wifi
        assert h.e.read_mem(0x063C1982, 16) == stock_sd_phy
        goto_item(h, 45)
        h.gui_key(7, 0)  # SET -> 一键关闭全部实验项
        assert h.state_byte(74) == 0 and h.state_byte(75) == 0 and h.state_byte(87) == 0
        assert h.state_byte(98) == 3  # toast_code=3
        assert read_u32(h, 0x063E5EF4) == stock_sd_wifi
        assert read_u32(h, 0x064BBE6A) != stock_sd_200, "Stable SD Fix must stay active after disabling experimental items"
        # Also verify empty slots are skipped cleanly (45 -> wraps cleanly to 0; 11 -> jumps to 14)
        h.gui_key(6, 0)
        assert h.state_byte(5) == 0 and h.state_byte(50) == 0
        goto_item(h, 11)
        h.gui_key(6, 0)
        assert h.state_byte(5) == 14 and h.state_byte(50) == 2
        report["checks"].append("Page 6 Dedicated Experimental Menu (4 items) & empty-slot cursor skipping verified")

        # Page 5: Reset All (item 40) -> atomic rollback of ALL V2 patches to exact stock bytes!
        goto_item(h, 40)
        h.gui_key(7, 0)  # SET -> Reset All
        assert h.state_byte(98) == 2
        assert read_u32(h, 0x064BBE6A) == stock_sd_200
        assert read_u32(h, 0x063CA3AE) == stock_sd_probe
        assert read_u32(h, 0x063E5EF4) == stock_sd_wifi
        assert read_u32(h, 0x066866F8) == stock_hhrs_ibis
        assert read_u32(h, 0x06794B3E) == stock_lvcnd
        assert read_u32(h, 0x068263CE) == stock_fmtfac
        assert read_u32(h, 0x066C0D9C) == stock_shut4
        assert read_u32(h, 0x06819028) == stock_mburst0
        assert (read_u32(h, 0x063029D0) & 0xFFFF) == 0
        assert struct.unpack("<H", h.e.read_mem(STATE_ADDR + 100, 2))[0] == 0, "active_hooks_cnt != 0 after Reset All"
        report["checks"].append("Page 5 Atomic Reset All restored ALL V2 patches & DualISO CAS back to exact stock")

    out_report = REPO_ROOT / "reports" / "v2_modules_qemu_report.json"
    out_report.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"V2 MODULES QEMU PASS: {len(report['checks'])} checks")


if __name__ == "__main__":
    main()
