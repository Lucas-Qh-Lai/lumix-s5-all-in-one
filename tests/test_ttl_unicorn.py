#!/usr/bin/env python3
"""Unicorn CPU verification for LUMIX S5 TTL Flash Shutter-Lag Optimizer & FLASH120.

Directly executes compiled `mod_ttl_set` and `mod_flash120_set` inside `dist/S5_MOD.BIN`
against the real decrypted `build/permanent_ecdsa/03_program.bin` using dual-alias RAM
(`0x06000000..0x09200000` mirrored to `0x86000000..0x89200000`), then emulates the
ADAPTIVE v4.5 state machine, SAFE-SINGLE / STOCK-OPT modes, FLASH120 arbitrator hook,
and full byte-for-byte rollback.
"""

from __future__ import annotations

import ctypes
import json
import struct
import sys
from pathlib import Path

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_PROT_ALL
from unicorn.arm_const import (
    UC_ARM_REG_LR,
    UC_ARM_REG_PC,
    UC_ARM_REG_R0,
    UC_ARM_REG_R1,
    UC_ARM_REG_R4,
    UC_ARM_REG_R5,
    UC_ARM_REG_R6,
    UC_ARM_REG_R7,
    UC_ARM_REG_R9,
    UC_ARM_REG_R10,
    UC_ARM_REG_R11,
    UC_ARM_REG_SP,
)

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tests"))
sys.path.insert(0, str(REPO_ROOT / "third_party" / "ttl_flash"))

from qemu_harness import parse_elf32_syms
import ttl_builder as tb

MOD_LOAD_ADDR = 0x07100000
PROG_BASE_LOW = 0x06280000
MAP_BASE_LO = 0x06000000
MAP_BASE_HI = 0x86000000
MAP_SIZE = 0x03200000  # covers 0x06000000..0x09200000 (50 MiB)
STACK_BASE = 0x20000000
CALL_RET = 0x20009000

TTL_PATCH_SITES = [
    (0x864C9034, 2),
    (0x864C9080, 2),
    (0x864C90C8, 2),
    (0x864C90CA, 4),
    (0x864C90EE, 2),
    (0x864C923E, 4),
    (0x864C9254, 4),
    (0x864C9346, 4),
    (0x864C93B6, 4),
    (0x864C93C0, 2),
    (0x864C9604, 4),
    (0x864C98F6, 2),
]


def new_dual_uc(prog_bytes: bytes, mod_bytes: bytes, bss_size: int = 0) -> tuple[Uc, ctypes.Array]:
    buf = (ctypes.c_uint8 * MAP_SIZE)()
    ctypes.memmove(ctypes.addressof(buf) + (PROG_BASE_LOW - MAP_BASE_LO), prog_bytes, len(prog_bytes))
    ctypes.memmove(ctypes.addressof(buf) + (MOD_LOAD_ADDR - MAP_BASE_LO), mod_bytes, len(mod_bytes))
    if bss_size > 0:
        ctypes.memset(ctypes.addressof(buf) + (MOD_LOAD_ADDR - MAP_BASE_LO) + len(mod_bytes), 0, bss_size)

    mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
    mu.mem_map_ptr(MAP_BASE_LO, MAP_SIZE, UC_PROT_ALL, ctypes.addressof(buf))
    mu.mem_map_ptr(MAP_BASE_HI, MAP_SIZE, UC_PROT_ALL, ctypes.addressof(buf))
    mu.mem_map(STACK_BASE, 0x10000)
    return mu, buf


def call_mod(mu: Uc, addr: int, r0: int, r1: int = 0) -> int:
    mu.reg_write(UC_ARM_REG_SP, STACK_BASE + 0x4000)
    mu.reg_write(UC_ARM_REG_LR, CALL_RET | 1)
    mu.reg_write(UC_ARM_REG_R0, r0)
    mu.reg_write(UC_ARM_REG_R1, r1)
    mu.emu_start(addr | 1, CALL_RET, count=500000)
    if hasattr(mu, "ctl_remove_cache"):
        mu.ctl_remove_cache(0x86370000, 0x86820000)
        mu.ctl_remove_cache(0x06370000, 0x06820000)
    if hasattr(mu, "ctl_flush_tb"):
        mu.ctl_flush_tb()
    return mu.reg_read(UC_ARM_REG_R0)


def snapshot_sites(mu: Uc, addrs_lens: list[tuple[int, int]]) -> dict[int, bytes]:
    return {a: bytes(mu.mem_read(a, n)) for a, n in addrs_lens}


def test_ttl_and_flash120() -> dict:
    prog_path = REPO_ROOT / "build" / "permanent_ecdsa" / "03_program.bin"
    mod_path = REPO_ROOT / "dist" / "S5_MOD.BIN"
    obj_path = REPO_ROOT / "build" / "s5_mod_main.o"

    prog_bytes = prog_path.read_bytes()
    mod_raw = mod_path.read_bytes()
    bss_size = struct.unpack_from("<I", mod_raw, 20)[0]
    mod_payload = mod_raw[32:]
    syms = parse_elf32_syms(obj_path.read_bytes(), MOD_LOAD_ADDR)

    mu, _ = new_dual_uc(prog_bytes, mod_payload, bss_size)
    orig_ttl_sites = snapshot_sites(mu, TTL_PATCH_SITES)
    orig_f120_hook = bytes(mu.mem_read(tb.FLASH120_HOOK_ADDR, 4))
    orig_tbl0 = bytes(mu.mem_read(tb.TBL0_ADDR, 20))
    orig_tbl18 = bytes(mu.mem_read(tb.TBL18_ADDR, 20))

    # Install mock firmware callees inside low RAM for branch execution (saved first for rollback isolation)
    mu.mem_write(0x866F6B0E, bytes.fromhex("42207047"))  # movs r0, #0x42; bx lr (ae_drop)
    mu.mem_write(0x866F6A4E, bytes.fromhex("77207047"))  # movs r0, #0x77; bx lr (wait_12ms)
    mu.mem_write(0x8671F7D6, bytes.fromhex("a52001490870704700bf") + struct.pack("<I", 0x20008000))
    mu.mem_write(0x20008000, b"\x00")
    mu.mem_write(0x06302A3C, struct.pack("<HH", 0x0096, 0x01B8))

    checks: list[dict] = []

    # 1. Enable SAFE-SINGLE via compiled mod_ttl_set(2, 0) and verify entry + stub jump
    ret = call_mod(mu, syms["mod_ttl_set"], 2, 0)
    assert ret == 1, f"mod_ttl_set(2, 0) failed: {ret}"
    assert bytes(mu.mem_read(tb.CAVE, 16)) == tb.STUB

    SP, R4, EXT, AE_OBJ = 0x20001000, 0x20002000, 0x20003000, 0x20005000
    mu.mem_write(R4 + 0x24, struct.pack("<H", 120))
    mu.mem_write(R4 + 0x40, struct.pack("<I", EXT))
    mu.mem_write(EXT + 0x15, bytes([0x01]))
    mu.mem_write(SP + 0x7C, struct.pack("<I", 0))
    mu.reg_write(UC_ARM_REG_SP, SP)
    mu.reg_write(UC_ARM_REG_R4, R4)
    mu.reg_write(UC_ARM_REG_R0, 120)
    mu.emu_start(0x864C907C | 1, 0x864C9088, count=5000)
    assert struct.unpack("<I", mu.mem_read(SP + 0x74, 4))[0] == 1
    mu.reg_write(UC_ARM_REG_SP, SP)
    mu.reg_write(UC_ARM_REG_R4, R4)
    mu.emu_start(0x864C90C6 | 1, 0x864C90FA, count=5000)
    assert struct.unpack("<I", mu.mem_read(SP + 0x84, 4))[0] == 280
    assert struct.unpack("<I", mu.mem_read(SP + 0x78, 4))[0] == 1
    mu.reg_write(UC_ARM_REG_SP, SP)
    mu.reg_write(UC_ARM_REG_R4, 0x12345678)
    mu.reg_write(UC_ARM_REG_R5, 0x08AB1078)
    mu.reg_write(UC_ARM_REG_R7, 0x090C2ADC)
    mu.reg_write(UC_ARM_REG_R9, 0)
    mu.reg_write(UC_ARM_REG_R10, 0xDEADBEEF)
    mu.reg_write(UC_ARM_REG_R11, 0x08B441EC)
    mu.emu_start(0x864C9600 | 1, 0x864C984E, count=5000)
    assert mu.reg_read(UC_ARM_REG_PC) == 0x864C984E
    assert mu.reg_read(UC_ARM_REG_R5) == 0x090C2F88
    assert mu.reg_read(UC_ARM_REG_R7) == 1
    assert mu.reg_read(UC_ARM_REG_R10) == 0x08AB1078
    checks.append({"name": "mod_ttl_set(SAFE_SINGLE)", "pass": True})

    # 2. Enable STOCK-OPT via compiled mod_ttl_set(3, 0) and verify 0x864C98F6 branch + stock pf_wait
    ret = call_mod(mu, syms["mod_ttl_set"], 3, 0)
    assert ret == 1, f"mod_ttl_set(3, 0) failed: {ret}"
    assert bytes(mu.mem_read(0x864C98F6, 2)) == bytes.fromhex("07e0")
    assert bytes(mu.mem_read(0x864C9604, 4)) == bytes.fromhex("0320cfe0")
    checks.append({"name": "mod_ttl_set(STOCK_OPT)", "pass": True})

    # 3. Enable ADAPTIVE v4.5 via compiled mod_ttl_set(1, 0) and run full APEX / out=6 / guard tests
    ret = call_mod(mu, syms["mod_ttl_set"], 1, 0)
    assert ret == 1, f"mod_ttl_set(1, 0) failed: {ret}"
    assert bytes(mu.mem_read(tb.ADAPTIVE_CAVE, 0x1E0)) == tb.build_adaptive_cave(amb_thresh=38000, bright_min=6)[:0x1E0]

    base_arr = [5000] * 144
    arr_dim = base_arr[:]
    arr_dim[50] = 18242
    arr_6zone = base_arr[:]
    for idx in range(6):
        arr_6zone[idx] = 38000
    arr_1hot = base_arr[:]
    arr_1hot[10] = 41000

    adaptive_cases = [
        ("indoor_high_sv_t3", arr_dim, 1000, 3, 135, 1, 0, 768, 1000, True, False, False, None, 0),
        ("indoor_mid_sv_t2", arr_dim, 512, 2, 192, 1, 0, 768, 1000, True, False, False, None, 0),
        ("indoor_low_sv_t1", arr_dim, 256, 1, 271, 1, 0, 768, 1000, True, False, False, None, 0),
        ("bright_6zone_fb_192", arr_6zone, 512, 0, 192, 0, 6, 768, 1000, True, False, False, None, 0),
        ("macro_0.15m_close_fb_135", arr_dim, 256, 5, 135, 0, 0, 768, 150, True, False, False, None, 0),
        ("bounce_90deg_0.2m_t1", arr_dim, 768, 1, 271, 1, 0, 768, 200, True, True, False, None, 0),
        ("shot4_amb41k_fb135", arr_1hot, 1352, 5, 135, 0, 1, 946, 1400, True, False, False, None, 0),
        ("out6_shot5_fb135", arr_dim, 1365, 4, 135, 0, 0, 946, 1400, True, False, True, 1000, 0),
        ("compat_no_bounce_0.2m", arr_dim, 512, 2, 192, 1, 0, 768, 200, True, False, False, None, 1),
        ("ae_valid0_unstable_fb192", arr_dim, 512, 4, 192, 0, 0, 768, 1000, False, False, False, None, 0),
    ]

    for (name, arr, sv, exp_tier, exp_pf, exp_skip, exp_br, act_av, dist_mm,
         ae_valid, bounce, via_out6, sl_sv_ovr, compat_no_bnc) in adaptive_cases:
        assert call_mod(mu, syms["mod_ttl_set"], 1, compat_no_bnc) == 1
        ae_ptr_ptr = 0x08B44718
        ae_arr = 0x08C37BBC
        mu.mem_write(0x20008000, b"\x00")
        mu.mem_write(R4 + 0x00, struct.pack("<I", AE_OBJ))
        mu.mem_write(R4 + 0x0C, struct.pack("<I", ae_ptr_ptr))
        mu.mem_write(ae_ptr_ptr, struct.pack("<I", ae_arr))
        mu.mem_write(ae_arr, struct.pack("<144I", *arr))
        mu.mem_write(R4 + 0x40, struct.pack("<I", tb.EXT_FLASH_STRUCT_ADDR))
        mu.mem_write(tb.EXT_FLASH_STRUCT_ADDR + 0x24, bytes([0x2E if bounce else 0x2F]))
        mu.mem_write(tb.FOCUS_DIST_ADDR, struct.pack("<I", dist_mm))
        mu.mem_write(tb.SENSOR_MODE_ADDR, struct.pack("<II", 2, 2))
        mu.mem_write(AE_OBJ + 0xB7C, struct.pack("<BBH", 1 if ae_valid else 0, 0xAB, 0))
        mu.mem_write(tb.LIVE_ACT_SV_ADDR, struct.pack("<h", sv))
        mu.mem_write(tb.SL_AE_BASE_ADDR + 0x00, struct.pack("<h", 1769))
        mu.mem_write(tb.SL_AE_BASE_ADDR + 0x08, struct.pack("<h", act_av))
        mu.mem_write(tb.SL_AE_BASE_ADDR + 0x36, struct.pack("<h", sv if sl_sv_ovr is None else sl_sv_ovr))
        mu.mem_write(tb.ACT_AE_BASE_ADDR + 0x00, struct.pack("<h", act_av))
        mu.mem_write(tb.ACT_AE_BASE_ADDR + 0x04, struct.pack("<h", 1764))
        mu.mem_write(tb.ACT_AE_BASE_ADDR + 0x06, struct.pack("<h", sv))
        mu.mem_write(SP + 0x84, struct.pack("<I", 999))

        if via_out6:
            mu.reg_write(UC_ARM_REG_SP, SP)
            mu.reg_write(UC_ARM_REG_R0, 3)
            mu.reg_write(UC_ARM_REG_R1, 1)
            mu.reg_write(UC_ARM_REG_R4, R4)
            mu.reg_write(UC_ARM_REG_R5, 0x55556666)
            mu.reg_write(UC_ARM_REG_R6, 0x77778888)
            mu.reg_write(UC_ARM_REG_R7, 0x9999AAAA)
            mu.emu_start(0x864C923E | 1, 0x864C9242, count=5000)
            assert mu.mem_read(0x20008000, 1) == b"\xa5"
            mu.reg_write(UC_ARM_REG_SP, SP)
            mu.reg_write(UC_ARM_REG_R0, AE_OBJ)
            mu.reg_write(UC_ARM_REG_R1, 0x33334444)
            mu.reg_write(UC_ARM_REG_R4, R4)
            mu.emu_start(0x864C9346 | 1, 0x864C934A, count=5000)
        else:
            mu.reg_write(UC_ARM_REG_SP, SP)
            mu.reg_write(UC_ARM_REG_R0, AE_OBJ)
            mu.reg_write(UC_ARM_REG_R1, 0x33334444)
            mu.reg_write(UC_ARM_REG_R4, R4)
            mu.reg_write(UC_ARM_REG_R5, 0x55556666)
            mu.reg_write(UC_ARM_REG_R6, 0x77778888)
            mu.reg_write(UC_ARM_REG_R7, 0x9999AAAA)
            mu.emu_start(0x864C9254 | 1, 0x864C9258, count=5000)

        assert mu.reg_read(UC_ARM_REG_R4) == R4
        assert mu.reg_read(UC_ARM_REG_R5) == 0x55556666 if not via_out6 else True
        called_drop = mu.reg_read(UC_ARM_REG_R0) == 0x42
        assert called_drop == (exp_skip == 0), f"{name}: called_drop={called_drop}"

        st = struct.unpack("<HBBHBBhHIhhIHhBB", mu.mem_read(tb.ADAPTIVE_STATE, 30))
        st_pf, st_skip, st_tier, _, st_br, _, _, _, _, _, _, st_o6, _, _, st_bnc, st_brpt = st
        assert (st_pf, st_skip, st_tier, st_br, st_o6, st_brpt) == (
            exp_pf, exp_skip, exp_tier, exp_br, int(via_out6), 0 if compat_no_bnc else 1
        ), f"{name}: bad ADAPTIVE_STATE={st}"
        if compat_no_bnc:
            assert st_bnc == 2

        mu.mem_write(SP + 0x7C, struct.pack("<I", 0))
        mu.reg_write(UC_ARM_REG_SP, SP)
        mu.emu_start(0x864C90C6 | 1, 0x864C90DA, count=5000)
        assert struct.unpack("<I", mu.mem_read(SP + 0x84, 4))[0] == exp_pf

        flash_st = 0x20004000
        mu.mem_write(flash_st, bytes(0x20))
        mu.reg_write(UC_ARM_REG_SP, SP)
        mu.reg_write(UC_ARM_REG_R0, AE_OBJ)
        mu.reg_write(UC_ARM_REG_R1, 0xBBBB0002)
        mu.reg_write(UC_ARM_REG_R5, flash_st)
        mu.emu_start(0x864C93B6 | 1, 0x864C93BA, count=5000)
        if exp_skip == 1:
            assert mu.reg_read(UC_ARM_REG_R0) == 1
        else:
            assert mu.reg_read(UC_ARM_REG_R0) == 0x77
            assert mu.reg_read(UC_ARM_REG_R1) == 0xBBBB0002
        checks.append({"name": f"adaptive:{name}", "tier": st_tier, "pf": st_pf, "skip_ae": st_skip, "pass": True})

    # 4. Rollback TTL via mod_ttl_set(0, 0) and verify bit-exact restoration
    assert call_mod(mu, syms["mod_ttl_set"], 0, 0) == 1
    assert snapshot_sites(mu, TTL_PATCH_SITES) == orig_ttl_sites
    assert bytes(mu.mem_read(tb.CAVE, 16)) == b"\x00" * 16
    assert bytes(mu.mem_read(tb.ADAPTIVE_CAVE, 512)) == b"\x00" * 512
    checks.append({"name": "mod_ttl_set(OFF)_rollback", "pass": True})

    # 5. FLASH120 via compiled mod_flash120_set(EVF120=1, DFD120=2, OFF=0)
    pkt = 0x20006000
    f120_cases = [
        (1, "EVF120", "STOCK", 60, 0x0106, 1, "EVF120", 2, 1, 0, 0),
        (1, "EVF120", "EVF120", 120, 0x0004, 1, "STOCK", 2, 1, 0, 0),
        (1, "EVF120", "STOCK", 60, 0x0106, 1, "EVF120", 1, 0, 2, 0),   # arb busy
        (1, "EVF120", "STOCK", 60, 0x0106, 1, "EVF120", 1, 0, 0, 18),  # AF slot18
        (1, "EVF120", "STOCK", 60, 0x0106, 0, "EVF120", 0, 0, 0, None),# playback req0=0
        (2, "DFD120", "STOCK", 60, 0x0106, 1, "DFD120", 2, 1, 0, 0),
    ]
    for fmode, _, init_tbl, fps, ui_cmd, req0_in, exp_tbl, exp_req0, exp_sw, arb_busy, other_slot in f120_cases:
        # Reset hook + tables before each scenario via OFF->enable
        mu.mem_write(tb.TBL0_ADDR, struct.pack("<5I", 0x00, *tb.TBL0_PROFILES[init_tbl]))
        mu.mem_write(tb.TBL18_ADDR, struct.pack("<5I", 0x12, *tb.TBL18_PROFILES[init_tbl]))
        assert call_mod(mu, syms["mod_flash120_set"], fmode) == 1
        mu.mem_write(tb.FLASH120_STATE, b"\x00" * 16)
        mu.mem_write(tb.REQ_SLOTS_ADDR - 0x14, struct.pack("<I", arb_busy))
        mu.mem_write(tb.REQ_SLOTS_ADDR, b"\x00" * (20 * 4))
        mu.mem_write(tb.REQ_SLOTS_ADDR, struct.pack("<I", req0_in))
        if other_slot:
            mu.mem_write(tb.REQ_SLOTS_ADDR + other_slot * 4, struct.pack("<I", 1))
        mu.mem_write(tb.LIVE_FPS_ADDR, struct.pack("<I", fps))
        mu.mem_write(tb.EXT_FLASH_DET_ADDR, struct.pack("<H", ui_cmd))
        mu.mem_write(pkt + 0x1A2, b"\x00")
        mu.reg_write(UC_ARM_REG_SP, SP)
        mu.reg_write(UC_ARM_REG_R0, 1)
        mu.reg_write(UC_ARM_REG_R4, pkt)
        mu.reg_write(UC_ARM_REG_R5, 0x55667788)
        mu.emu_start(tb.FLASH120_HOOK_ADDR | 1, tb.FLASH120_HOOK_ADDR + 4, count=5000)
        assert mu.mem_read(pkt + 0x1A2, 1) == b"\x01"
        assert struct.unpack("<5I", mu.mem_read(tb.TBL0_ADDR, 20)) == (0x00, *tb.TBL0_PROFILES[exp_tbl])
        assert struct.unpack("<5I", mu.mem_read(tb.TBL18_ADDR, 20)) == (0x12, *tb.TBL18_PROFILES[exp_tbl])
        assert struct.unpack("<I", mu.mem_read(tb.REQ_SLOTS_ADDR, 4))[0] == exp_req0
        checks.append({"name": f"flash120:m{fmode}_cmd{ui_cmd:#06x}_exp{exp_tbl}", "pass": True})

    # Rollback FLASH120 via mod_flash120_set(0)
    assert call_mod(mu, syms["mod_flash120_set"], 0) == 1
    assert bytes(mu.mem_read(tb.FLASH120_HOOK_ADDR, 4)) == orig_f120_hook
    assert bytes(mu.mem_read(tb.TBL0_ADDR, 20)) == orig_tbl0
    assert bytes(mu.mem_read(tb.TBL18_ADDR, 20)) == orig_tbl18
    assert bytes(mu.mem_read(tb.FLASH120_CAVE, 256)) == b"\x00" * 256
    checks.append({"name": "mod_flash120_set(OFF)_rollback", "pass": True})

    report = {
        "program": "build/permanent_ecdsa/03_program.bin",
        "s5_mod": "dist/S5_MOD.BIN",
        "checks": checks,
        "summary": {
            "total": len(checks),
            "passed": len(checks),
            "failed": 0,
        },
    }
    out = REPO_ROOT / "reports" / "ttl_unicorn_report.json"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"TTL UNICORN PASS: {len(checks)} checks")


if __name__ == "__main__":
    test_ttl_and_flash120()
