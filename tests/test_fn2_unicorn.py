#!/usr/bin/env python3
"""Unicorn CPU verification for LUMIX S5 Fn2 Ambient Exposure Live Preview.

Directly executes compiled `mod_fn2_preview_set` inside `dist/S5_MOD.BIN` against the
real decrypted `build/permanent_ecdsa/03_program.bin` with dual-alias RAM (`0x06..0x09`
<-> `0x86..0x89` and `0x0F30xxxx` <-> `0x8F30xxxx`), then verifies all Fn2 preview
state-machine transitions, shutter publish preservation, ISO refresh rearming,
all 11 settings-packet cases (`0x86805A4C -> 0x86373D00`), and byte-exact rollback.
"""

from __future__ import annotations

import ctypes
import json
import struct
import sys
from pathlib import Path

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_HOOK_CODE, UC_PROT_ALL
from unicorn.arm_const import (
    UC_ARM_REG_CPSR,
    UC_ARM_REG_LR,
    UC_ARM_REG_R0,
    UC_ARM_REG_R1,
    UC_ARM_REG_R2,
    UC_ARM_REG_R3,
    UC_ARM_REG_R4,
    UC_ARM_REG_R5,
    UC_ARM_REG_R6,
    UC_ARM_REG_R7,
    UC_ARM_REG_R8,
    UC_ARM_REG_R10,
    UC_ARM_REG_R12,
    UC_ARM_REG_SP,
)

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tests"))

from qemu_harness import parse_elf32_syms

MOD_LOAD_ADDR = 0x07100000
PROG_BASE_LOW = 0x06280000
MAP_BASE_LO = 0x06000000
MAP_BASE_HI = 0x86000000
MAP_SIZE = 0x03200000  # 0x06000000..0x09200000

F30_BASE_LO = 0x0F300000
F30_BASE_HI = 0x8F300000
F30_SIZE = 0x00010000

STACK_BASE = 0x20000000
CALL_RET = 0x20009000

TARGET = 0x866B1244
RESUME = 0x866B1248
CAVE = 0x86370000
SETTINGS_HOOK = 0x86805A4C
SETTINGS_RESUME = 0x86805A50
SETTINGS_CAVE = 0x86373D00
TRACE_CAVE = 0x86373900
PUBLISH = 0x866B16B8

FN2 = 0x08AA82C2
SHUT = 0x08AA819C
PREV = 0x8F301014
ACTIVE = 0x8F301018
SLOT = 0x8F301008
TICK = 0x8F301020
CMD_A = 0x08CC1824
CMD_B = 0x08CB1B5C
EN_A = 0x08CA8182
EN_B = 0x08CB8936
SOURCE_EN = 0x08B44356
SOURCE_ISO = 0x08B4436C
PACKET_MODE = 0x08AC7FAC
SY_A = 0x08CA818C
SY_B = 0x08CB8940

FN_RET = 0x8F380100
FN_STACK = 0x8F380800
OFF = 0x0105


def r16(mu: Uc, addr: int) -> int:
    return struct.unpack("<H", mu.mem_read(addr, 2))[0]


def w16(mu: Uc, addr: int, val: int) -> None:
    mu.mem_write(addr, struct.pack("<H", val & 0xFFFF))


def new_dual_uc(prog_bytes: bytes, mod_bytes: bytes) -> tuple[Uc, ctypes.Array, ctypes.Array]:
    main_buf = (ctypes.c_uint8 * MAP_SIZE)()
    f30_buf = (ctypes.c_uint8 * F30_SIZE)()
    ctypes.memmove(ctypes.addressof(main_buf) + (PROG_BASE_LOW - MAP_BASE_LO), prog_bytes, len(prog_bytes))
    ctypes.memmove(ctypes.addressof(main_buf) + (MOD_LOAD_ADDR - MAP_BASE_LO), mod_bytes, len(mod_bytes))

    mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
    mu.mem_map_ptr(MAP_BASE_LO, MAP_SIZE, UC_PROT_ALL, ctypes.addressof(main_buf))
    mu.mem_map_ptr(MAP_BASE_HI, MAP_SIZE, UC_PROT_ALL, ctypes.addressof(main_buf))
    mu.mem_map_ptr(F30_BASE_LO, F30_SIZE, UC_PROT_ALL, ctypes.addressof(f30_buf))
    mu.mem_map_ptr(F30_BASE_HI, F30_SIZE, UC_PROT_ALL, ctypes.addressof(f30_buf))
    mu.mem_map(0x8F380000, 0x4000)
    mu.mem_map(STACK_BASE, 0x10000)
    return mu, main_buf, f30_buf


def flush_tb(mu: Uc) -> None:
    if hasattr(mu, "ctl_remove_cache"):
        mu.ctl_remove_cache(0x86370000, 0x86820000)
        mu.ctl_remove_cache(0x06370000, 0x06820000)
    if hasattr(mu, "ctl_flush_tb"):
        mu.ctl_flush_tb()


def call_mod(mu: Uc, addr: int, r0: int) -> int:
    mu.reg_write(UC_ARM_REG_SP, STACK_BASE + 0x4000)
    mu.reg_write(UC_ARM_REG_LR, CALL_RET | 1)
    mu.reg_write(UC_ARM_REG_R0, r0)
    mu.emu_start(addr | 1, CALL_RET, count=500000)
    flush_tb(mu)
    return mu.reg_read(UC_ARM_REG_R0)


def apply_hw_packet(mu: Uc) -> None:
    phase = mu.mem_read(ACTIVE, 1)[0]
    mode = 5 if phase == 1 and not r16(mu, SHUT) else r16(mu, CMD_A) & 255
    off = mode == 5
    w16(mu, PACKET_MODE, mode)
    w16(mu, SOURCE_EN, int(not off))
    w16(mu, EN_A, 0 if off else 1)
    w16(mu, EN_B, 0 if off else 1)
    w16(mu, SY_A, 0x0D00 if off else 0x0800)
    w16(mu, SY_B, 0x0D00 if off else 0x0800)


def call_dispatcher(mu: Uc, fn2: int = 0, shut: int = 0) -> None:
    w16(mu, FN2, fn2)
    w16(mu, SHUT, shut)
    sent = (0x11111111, 0x22222222, 0x33333333, 0x44444444)
    high = (0x55555555, 0x66666666, 0x77778888, 0x88888888, 0x99999999)
    for reg, val in zip((UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3), sent):
        mu.reg_write(reg, val)
    for reg, val in zip((UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8), high):
        mu.reg_write(reg, val)
    mu.reg_write(UC_ARM_REG_LR, FN_RET | 1)
    mu.reg_write(UC_ARM_REG_SP, FN_STACK)
    mu.emu_start(TARGET | 1, RESUME, count=2000)

    assert [mu.reg_read(r) for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3)] == list(sent)
    assert [mu.reg_read(r) for r in (UC_ARM_REG_R4, UC_ARM_REG_R5, UC_ARM_REG_R6, UC_ARM_REG_R7, UC_ARM_REG_R8)] == list(high)
    sp = mu.reg_read(UC_ARM_REG_SP)
    assert sp == FN_STACK - 32
    want = struct.pack("<8I", 0x33333333, 0x44444444, *high, FN_RET | 1)
    assert bytes(mu.mem_read(sp, 32)) == want


def reset_sim_ram(mu: Uc, cmd: int = 0x0106) -> None:
    mu.mem_write(F30_BASE_HI, b"\x00" * F30_SIZE)
    mu.mem_write(0x8F380000, b"\x00" * 0x4000)
    w16(mu, CMD_A, cmd)
    w16(mu, CMD_B, cmd)
    w16(mu, EN_A, 1)
    w16(mu, EN_B, 1)
    w16(mu, SOURCE_EN, 1)
    w16(mu, SOURCE_ISO, 1000)
    w16(mu, PACKET_MODE, cmd & 255)
    w16(mu, SLOT, cmd)


def dump_state(mu: Uc) -> tuple[int, int, int, int]:
    return (r16(mu, CMD_A), r16(mu, SLOT), mu.mem_read(ACTIVE, 1)[0], r16(mu, EN_A))


def run_steps(mu: Uc, steps: list) -> None:
    for s in steps:
        if s == "apply":
            apply_hw_packet(mu)
        elif s == "stray":
            w16(mu, CMD_A, OFF)
            w16(mu, CMD_B, OFF)
        else:
            call_dispatcher(mu, s[0], s[1])


def test_fn2_preview() -> dict:
    prog_bytes = (REPO_ROOT / "build" / "permanent_ecdsa" / "03_program.bin").read_bytes()
    mod_payload = (REPO_ROOT / "dist" / "S5_MOD.BIN").read_bytes()[32:]
    syms = parse_elf32_syms((REPO_ROOT / "build" / "s5_mod_main.o").read_bytes(), MOD_LOAD_ADDR)

    mu, _, _ = new_dual_uc(prog_bytes, mod_payload)
    orig_disp = bytes(mu.mem_read(TARGET, 4))
    orig_sett = bytes(mu.mem_read(SETTINGS_HOOK, 4))
    assert orig_disp == bytes.fromhex("2de9fc41")
    assert orig_sett == bytes.fromhex("95f8840a")

    checks: list[dict] = []

    # 1. Enable via compiled mod_fn2_preview_set(1)
    assert call_mod(mu, syms["mod_fn2_preview_set"], 1) == 1
    assert bytes(mu.mem_read(TARGET, 4)) != orig_disp
    assert bytes(mu.mem_read(SETTINGS_HOOK, 4)) != orig_sett

    # Mock PUBLISH stub inside ROM image for shutter-publish verification
    mu.mem_write(RESUME, struct.pack("<H", 0x4770))
    mu.mem_write(PUBLISH, struct.pack("<H", 0x4770))
    published: list[tuple[int, int]] = []

    def on_publish(uc: Uc, addr: int, size: int, user_data: object) -> None:
        assert r16(uc, CMD_A) == r16(uc, CMD_B) == r16(uc, SLOT)
        published.append((uc.mem_read(ACTIVE, 1)[0], r16(uc, CMD_A)))
        apply_hw_packet(uc)
        for r in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3):
            uc.reg_write(r, 0xDEADBEEF)

    hook_id = mu.hook_add(UC_HOOK_CODE, on_publish, begin=PUBLISH, end=PUBLISH)

    # 2. Shutter publish checks across flash modes & shutter bits
    for cmd in (0x0106, 0x010F):
        for first_press in (1, 0x100, 0x101):
            reset_sim_ram(mu, cmd)
            published.clear()
            run_steps(mu, [(1, 0)] * 20 + [(0, 0)] * 14)
            assert dump_state(mu) == (cmd, cmd, 1, 0)
            call_dispatcher(mu)
            assert dump_state(mu) == (cmd, cmd, 2, 0)
            run_steps(mu, [(0, first_press), (0, 0), (0, 0x100)])
            assert published == [(1, cmd), (0, cmd)]
    checks.append({"name": "shutter_publish_intact", "cases": 6, "pass": True})

    # 3. ISO refresh rearms preview; idle timeout drops without rearm
    reset_sim_ram(mu)
    run_steps(mu, [(1, 0)] + [(0, 0)] * 15 + ["apply", (0, 0)])
    assert dump_state(mu) == (0x0106, 0x0106, 2, 1)
    w16(mu, SOURCE_ISO, 1250)
    run_steps(mu, [(0, 0), (0, 0)])
    assert dump_state(mu) == (0x0106, 0x0106, 2, 0)
    assert r16(mu, PACKET_MODE) == 5
    run_steps(mu, ["apply"] + [(0, 0)] * 12)
    assert dump_state(mu) == (0x0106, 0x0106, 0, 1)
    checks.append({"name": "iso_refresh_and_timeout", "pass": True})

    # 4. Dispatcher state machine cases (with PUBLISH callback active, mirroring firmware 0x866B16B8)
    sm_cases = [
        ("idle_keeps_mode", 0x0106, [(0, 0), (0, 0)], (0x0106, 0x0106, 0, 1)),
        ("press_applies_preview", 0x0106, [(1, 0)] + [(0, 0)] * 15, (0x0106, 0x0106, 2, 0)),
        ("press_again_closes", 0x0106, [(1, 0), "apply", (0, 0), (1, 0), "apply", (0, 0)], (0x0106, 0x0106, 0, 1)),
        ("half_press_arms_flash", 0x0106, [(1, 0), "apply", (0, 1), "apply", (0, 0)], (0x0106, 0x0106, 0, 1)),
        ("full_press_arms_flash", 0x0106, [(1, 0), "apply", (0, 0x100), "apply", (0, 0)], (0x0106, 0x0106, 0, 1)),
        ("redeye_preserved", 0x010F, [(1, 0), "apply", (0, 0x100), "apply", (0, 0)], (0x010F, 0x010F, 0, 1)),
        ("firmware_turns_flash_off", 0x0106, ["stray", "apply", (0, 0)], (0x0105, 0x0106, 0, 0)),
    ]
    for name, cmd, steps, exp in sm_cases:
        reset_sim_ram(mu, cmd)
        run_steps(mu, steps)
        got = dump_state(mu)
        assert got == exp, f"{name}: got={got} != exp={exp}"
        checks.append({"name": f"dispatcher:{name}", "pass": True})

    # 5. All 11 settings packet cases entered from patched 0x86805A4C -> 0x86373D00 -> 0x86805A50
    packet, settings, context = 0x08AC7FA8, 0x08CC84F0, 0x08CA8078
    settings_cases = [
        (0, 6, 32, 33, 21, 1, None, 0, 6),
        (1, 6, 32, 32, 21, 1, None, 0, 5),
        (2, 6, 32, 32, 21, 1, None, 0, 6),
        (2, 6, 32, 33, 21, 1, None, 0, 5),
        (2, 6, 32, 32, 20, 1, None, 0, 5),
        (2, 6, 32, 32, 21, 2, None, 0, 5),
        (2, 6, 33, 33, 21, 1, 11, 0, 5),
        (2, 6, 33, 33, 21, 1, 12, 0, 6),
        (2, 6, 33, 33, 20, 2, 11, 1, 6),
        (2, 15, 32, 33, 21, 1, None, 0, 5),
        (2, 15, 32, 33, 21, 1, None, 0x100, 15),
    ]
    for idx, (phase, mode, before, after, aperture, speed, elapsed, shutter, expected) in enumerate(settings_cases):
        for addr, val in (
            (CMD_A, mode), (ACTIVE, phase), (packet + 0x19, before),
            (settings + 0x18A, after), (SHUT, shutter),
            (0x08AA81A2, aperture), (0x08AA81A4, speed),
        ):
            w16(mu, addr, val)
        mu.mem_write(context + 0x484, struct.pack("<I", settings))
        mu.mem_write(TICK, struct.pack("<I", 100))
        mu.mem_write(TRACE_CAVE + 0x08, struct.pack("<I", 0 if elapsed is None else 100 - elapsed))
        mu.mem_write(TRACE_CAVE + 0x0C, struct.pack("<HH", 21, 1))
        regs = {
            UC_ARM_REG_R2: 21, UC_ARM_REG_R3: 31, UC_ARM_REG_R4: packet,
            UC_ARM_REG_R5: 0x08CC0DA0, UC_ARM_REG_R10: context,
            UC_ARM_REG_R12: 121, UC_ARM_REG_LR: FN_RET | 1, UC_ARM_REG_SP: FN_STACK,
        }
        for reg, val in regs.items():
            mu.reg_write(reg, val)
        flags = mu.reg_read(UC_ARM_REG_CPSR) & 0xF8000000
        mu.emu_start(SETTINGS_HOOK | 1, SETTINGS_RESUME, count=200)
        assert mu.reg_read(UC_ARM_REG_R0) == expected, f"settings_{idx}: r0={mu.reg_read(UC_ARM_REG_R0)} != {expected}"
        assert all(mu.reg_read(r) == v for r, v in regs.items())
        assert (mu.reg_read(UC_ARM_REG_CPSR) & 0xF8000000) == flags
        checks.append({"name": f"settings_packet_{idx}", "expected_mode": expected, "pass": True})

    # 6. Rollback via compiled mod_fn2_preview_set(0)
    assert call_mod(mu, syms["mod_fn2_preview_set"], 0) == 1
    assert bytes(mu.mem_read(TARGET, 4)) == orig_disp
    assert bytes(mu.mem_read(SETTINGS_HOOK, 4)) == orig_sett
    assert bytes(mu.mem_read(CAVE, 516)) == b"\x00" * 516
    assert bytes(mu.mem_read(SETTINGS_CAVE, 212)) == b"\x00" * 212
    assert bytes(mu.mem_read(TRACE_CAVE, 16)) == b"\x00" * 16
    assert bytes(mu.mem_read(PREV, 0x24)) == b"\x00" * 0x24
    checks.append({"name": "mod_fn2_preview_set(0)_rollback", "pass": True})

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
    out = REPO_ROOT / "reports" / "fn2_unicorn_report.json"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"FN2 UNICORN PASS: {len(checks)} checks")


if __name__ == "__main__":
    test_fn2_preview()
