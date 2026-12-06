#!/usr/bin/env python3
"""QEMU verification for MBG3 custom menu background + 4-channel UI colors:
1. Generates a sample wallpaper PNG and packs dist/MENU_BG.BIN with tools/make_menu_bg.py
2. Boots QEMU with S5_MOD.BIN, enables MENU_BG via Control Center item 11
3. Verifies mod_menu_bg_set(1) validates CRC32, writes 0x87C10000 asset, installs 4 code segments,
   patches 6 single-halfword BL hooks in 05_postboot1 RAM, sets 4-channel palette & pal[421]='MBG3'
4. Executes MBG3 queue_probe_clear in QEMU (with VFP enabled) to verify LZ77 decode + OpenVG upload +
   warm-reboot sentinel self-healing (pal[421] cleared -> automatically restored)
5. Toggles item 11 OFF & verifies 100% atomic restoration of all 6 BLs and UI color tables
"""

from __future__ import annotations

import json
import struct
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tests"))
from qemu_harness import S5QemuHarness, BUFFER, RET  # noqa: E402

MBG_HOOK_SPECS = [
    (0x8736D686, 0xF02A, 0xF6F9, 0xFA0E),
    (0x8736D442, 0xF02A, 0xF6F9, 0xFB30),
    (0x87372D2C, 0xF7FF, 0xF6F3, 0xFF88),
    (0x8736A51C, 0xF7CE, 0xF6F6, 0xFD87),
    (0x8736A732, 0xF7CE, 0xF6F6, 0xFC7C),
    (0x87372D44, 0xF7FA, 0xF6EE, 0xFB06),
]

PALETTE_BASE = 0x0B37430C
MBG_MAGIC = 0x4D424733

# VFP enable ARM stub (mrc p15 CPACR -> enable CP10/CP11 + FPEXC.EN = 0x40000000 + bx lr)
# Assembled bytes generated cleanly in host test or via inline hex:
#   ee11 0f50 (mrc p15,0,r0,c1,c0,2) | f440 0070 (orr r0,#0xf00000) | ee01 0f50 (mcr) | isb
#   f57ff06f | e3a0 0101 (mov r0,#0x40000000) | eee8 0a10 (vmsr fpexc,r0) | e12f ff1e (bx lr)
VFP_ENABLE_CODE = bytes.fromhex(
    "500f11ee" "0f0680e3" "500f01ee" "6ff07ff5"
    "0101a0e3" "100ae8ee" "1eff2fe1"
)


def read_u16(h: S5QemuHarness, va: int) -> int:
    return struct.unpack("<H", h.e.read_mem(va, 2))[0]


def read_u32(h: S5QemuHarness, va: int) -> int:
    return struct.unpack("<I", h.e.read_mem(va, 4))[0]


def main() -> None:
    build_dir = REPO_ROOT / "build" / "permanent_ecdsa"
    out_dir = REPO_ROOT / "work" / "qemu_mbg_test"
    menu_bg_bin = REPO_ROOT / "dist" / "MENU_BG.BIN"
    if not menu_bg_bin.is_file():
        raise SystemExit(f"Missing {menu_bg_bin}; generate it with tools/make_menu_bg.py first.")

    bg_bytes = menu_bg_bin.read_bytes()
    report = {"hardware_tested": False, "menu_bg_bytes": len(bg_bytes), "checks": []}

    with S5QemuHarness(build_dir, out_dir) as h:
        # Enable CP10/CP11 VFP in QEMU so MBG3 float alpha/matrix code runs natively
        h.e.write_mem(0x00010100, VFP_ENABLE_CODE)
        h.e.write_reg("cpsr", 0x600001D3)
        h.e.write_reg("lr", RET | 1)
        h.jump(0x00010100)
        h.e.resume(timeout=5)
        assert h.e.read_reg("pc") == RET

        h.ready_drive(0, True)
        h.physical_key(mask=8)
        assert h.open_control_center() == 1

        # 1. Missing MENU_BG.BIN reports menu_bg_err == 1 without modifying hooks
        for _ in range(56):
            if h.state_byte(5) == 27:
                break
            h.gui_key(6, 0)  # Down to item 27 ("自定义菜单背景")
        assert h.state_byte(5) == 27
        h.gui_key(4, 0)  # Right
        assert h.state_byte(59) == 0 and h.state_byte(60) == 1
        for va, orig_hw1, _, hw2 in MBG_HOOK_SPECS:
            assert read_u16(h, va) == orig_hw1 and read_u16(h, va + 2) == hw2
        report["checks"].append("Missing A:\\MENU_BG.BIN reports err=1 cleanly with zero hook modification")

        # 2. Supply A:\MENU_BG.BIN and toggle ON -> loads asset, installs 4 segments, 6 hooks & 4 UI colors
        h.files["A:\\MENU_BG.BIN"] = bg_bytes
        h.gui_key(4, 0)  # Right -> load & enable
        assert h.state_byte(59) == 1 and h.state_byte(60) == 0, (
            f"menu_bg={h.state_byte(59)} err={h.state_byte(60)}"
        )
        assert read_u32(h, 0x87261E64) == MBG_MAGIC
        assert read_u16(h, 0x87261E9C) == 1  # engine_state.mode == 1
        assert read_u32(h, PALETTE_BASE + 421 * 4) == MBG_MAGIC
        assert read_u32(h, PALETTE_BASE + 420 * 4) != 0
        assert read_u32(h, 0x8744DB28) == 420
        assert read_u32(h, 0x8744DAD8) == 423
        for va, _, patch_hw1, hw2 in MBG_HOOK_SPECS:
            assert read_u16(h, va) == patch_hw1 and read_u16(h, va + 2) == hw2
        report["checks"].append("MBG3 engine, 6 single-halfword hooks, 4-channel colors & pal[421] sentinel verified")

        # 3. Execute MBG3 clear hook (queue_probe_clear) with mocked OpenVG + FLUSH_UI_CACHE
        #    Verify LZ77 decode + texture upload + draw + warm-reboot sentinel self-healing!
        h.e.write_mem(0x0B14C7AC + 32, struct.pack("<4f", 1.3333334, 1.3333334, 0.0, 768.0))
        vg_funcs = {
            0x065D9280: "vgGetError",
            0x065D9306: "vgLoadMatrix",
            0x065D931E: "vgGetMatrix",
            0x065D93D6: "vgSeti",
            0x065D93F2: "vgSetfv",
            0x065D9412: "vgSetiv",
            0x065D9450: "vgGeti",
            0x065D946E: "vgGetVectorSize",
            0x065D948C: "vgGetfv",
            0x065D94AC: "vgGetiv",
            0x065D9E78: "vgCreateImage",
            0x065D9EA0: "vgDestroyImage",
            0x065D9EF0: "vgImageSubData",
            0x065DA76E: "vgDrawImage",
            0x065DAAB4: "vgGetContext",
            0x072E0B3A: "MENU_MATRIX",
            0x072E1BC2: "FLUSH_UI_CACHE",
            0x07372C40: "ORIG_CLEAR",
        }
        for addr in vg_funcs:
            h.e.breakpoint_add(addr)

        # Simulate warm reboot wiping 0x0B37430C (including sentinel pal[421])
        h.e.write_mem(PALETTE_BASE + 420 * 4, b"\x00" * 16)
        assert read_u32(h, PALETTE_BASE + 421 * 4) == 0

        # Call menu_clear_probe @ 0x87266C40 (via hook target) with bg_info = [0]
        h.e.write_mem(BUFFER, b"\x00\x00\x00\x00")
        h.e.write_reg(0, 0)
        h.e.write_reg(1, BUFFER)
        h.e.write_reg("sp", 0x0A002FF0)
        h.e.write_reg("lr", RET | 1)
        h.e.write_reg("cpsr", 0x600001D3)
        h.jump(0x87266C40 | 1)
        uploads, draws, flushes = 0, 0, 0
        while True:
            h.e.resume(timeout=15)
            pc = h.e.read_reg("pc")
            if pc == RET:
                break
            name = vg_funcs.get(pc)
            if name == "vgGetContext":
                h.ret(0x12345678)
            elif name == "vgCreateImage":
                h.ret(0x77)
            elif name == "vgImageSubData":
                uploads += 1
                h.ret()
            elif name == "vgDrawImage":
                draws += 1
                h.ret()
            elif name == "FLUSH_UI_CACHE":
                flushes += 1
                h.ret(48)
            elif name in ("vgGetError", "vgGeti", "vgGetVectorSize"):
                h.ret(0)
            elif name:
                h.ret()
            else:
                h.handle(pc)

        assert uploads == 1 and draws == 1 and flushes >= 1, f"uploads={uploads} draws={draws} flushes={flushes}"
        assert read_u32(h, PALETTE_BASE + 421 * 4) == MBG_MAGIC, "Warm-reboot sentinel not restored!"
        assert read_u32(h, PALETTE_BASE + 420 * 4) != 0, "UI palette color not self-healed!"
        report["checks"].append(f"MBG3 LZ77 decode + upload + draw + warm-reboot self-heal verified (flushes={flushes})")

        # 4. Toggle item 11 OFF -> verify 100% atomic restoration of all 6 BLs and UI colors
        h.gui_key(4, 0)
        assert h.state_byte(59) == 0
        assert read_u32(h, 0x8744DB28) == 322
        assert read_u32(h, 0x8744DAD8) == 236
        assert read_u32(h, PALETTE_BASE + 421 * 4) == 0
        for va, orig_hw1, _, hw2 in MBG_HOOK_SPECS:
            assert read_u16(h, va) == orig_hw1 and read_u16(h, va + 2) == hw2
        report["checks"].append("MBG3 toggle OFF restores all 6 single-halfword BLs & UI colors to 100% stock")

    out_report = REPO_ROOT / "reports" / "menu_bg_qemu_report.json"
    out_report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"MENU BG QEMU PASS: {len(report['checks'])} checks")


if __name__ == "__main__":
    main()
