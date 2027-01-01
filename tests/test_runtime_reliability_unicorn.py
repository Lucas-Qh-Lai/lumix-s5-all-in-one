"""Isolated ARM instruction-level regressions for the runtime reliability patch.

Requires unicorn and capstone, plus Core and VIDEO objects built with tools/build_all.py.
Run: python tests/test_runtime_reliability_unicorn.py --build-dir build --dist-dir dist
No camera or proprietary firmware image is read or written. All Panasonic calls in
these cases are mocked; this is supplementary to the full QEMU/real-camera gates.
"""
from __future__ import annotations

import argparse
import struct
import sys
import zlib
from pathlib import Path

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_HOOK_CODE, UC_HOOK_MEM_WRITE
from unicorn.arm_const import (
    UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3,
    UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_CPSR,
)

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from build_all import link_obj_split_bss

CORE, VIDSLOT, STATE = 0x07100000, 0x07150000, 0x07200000
STATUS, STACK, API, STUB, RET = 0x071F8000, 0x0A00F000, 0x0A001000, 0x0A002000, 0x0A003000
REC = 0x0B3939D8
MEM = 0x0A004000
R = [UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3]


def word(n):
    return struct.pack("<I", n)


def get32(uc, addr):
    return struct.unpack("<I", uc.mem_read(addr, 4))[0]


def machine():
    u = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
    for addr, size in (
        (0x06400000, 0x00500000),
        (0x07100000, 0x00200000),
        (0x08A00000, 0x00100000),
        (0x0A000000, 0x00010000),
        (0x0B390000, 0x00010000),
        (0x86400000, 0x00500000),
    ):
        u.mem_map(addr, size)
    u.mem_write(RET, b"\x00\xbe")
    return u


def load_obj(u, path, base):
    payload, bss, syms = link_obj_split_bss(path.read_bytes(), base)
    u.mem_write(base, bytes(payload) + bytes(bss))
    return syms


def call(u, entry, *args):
    u.reg_write(UC_ARM_REG_CPSR, 0x33)  # Thumb, Supervisor mode
    u.reg_write(UC_ARM_REG_SP, STACK)
    u.reg_write(UC_ARM_REG_LR, RET | 1)
    for i, v in enumerate(args):
        u.reg_write(R[i], v)
    u.emu_start(entry | 1, RET, timeout=5_000_000, count=2_000_000)
    assert u.reg_read(UC_ARM_REG_PC) == RET, "did not return"
    return u.reg_read(UC_ARM_REG_R0)


def mock(u, addr, fn):
    addr &= ~1
    u.mem_write(addr, b"\x70\x47")  # BX LR, callback supplies return value
    def handler(uc, _address, _size, _data):
        result = fn(uc)
        if result is not None:
            uc.reg_write(UC_ARM_REG_R0, result)
    u.hook_add(UC_HOOK_CODE, handler, begin=addr, end=addr)


def test_video(build):
    u = machine()
    syms = load_obj(u, build / "plugins_obj/p_vid.o", VIDSLOT)
    status, patched, rollbacks = [], [], []
    table = [4] + [STUB | 1] * 32
    # S5CoreApi offsets: hook_patch_u16 #3, rollback #7, report_status #15.
    table[3] = (STUB + 4) | 1
    table[7] = (STUB + 8) | 1
    table[15] = (STUB + 12) | 1
    u.mem_write(API, struct.pack("<33I", *table))
    mock(u, STUB, lambda _: 1)
    mock(u, STUB + 4, lambda uc: patched.append(
        tuple(uc.reg_read(r) for r in R[:3])) or 1)
    mock(u, STUB + 8, lambda uc: rollbacks.append(uc.reg_read(R[0])) or 1)
    mock(u, STUB + 12, lambda uc: status.append(
        tuple(uc.reg_read(r) for r in R[:3])) or 0)

    entry = syms["s5_plugin_entry"]
    u.mem_write(0x06514FBC, b"\x06\xd0")  # synthetic stock NR halfword
    call(u, entry, API, 1, STATE)  # INIT
    u.mem_write(REC, b"\x01")
    u.mem_write(STATE + 0x17, b"\x01")  # video_3dnr_off request
    assert call(u, entry, API, 2, STATE) == 0
    assert status[-1] == (0, 3, 1), status
    assert not patched and not rollbacks
    for _ in range(3):
        call(u, entry, API, 4, STATE)
    assert not patched and not rollbacks
    # Change the request while waiting: latest state OFF must win.
    u.mem_write(STATE + 0x17, b"\x00")
    u.mem_write(REC, b"\x00")
    call(u, entry, API, 4, STATE)
    assert status[-1] == (0, 1, 0) and not patched
    n = len(rollbacks)
    assert n > 0
    call(u, entry, API, 4, STATE)
    assert len(rollbacks) == n, "settled APPLY repeated"

    # A second deferred APPLY should actually apply the latest ON request.
    u.mem_write(REC, b"\x01")
    u.mem_write(STATE + 0x17, b"\x01")
    assert call(u, entry, API, 2, STATE) == 0
    u.mem_write(REC, b"\x00")
    call(u, entry, API, 4, STATE)
    assert status[-1][1] == 2 and any(x[1] == 0x06514FBC for x in patched)
    n = len(patched)
    call(u, entry, API, 4, STATE)
    assert len(patched) == n

    # Unload cancels an unrealized change.
    u.mem_write(REC, b"\x01")
    assert call(u, entry, API, 2, STATE) == 0
    u.mem_write(REC, b"\x00")
    call(u, entry, API, 3, STATE)
    n = len(rollbacks)
    call(u, entry, API, 4, STATE)
    assert len(rollbacks) == n
    print("PASS video: wait, no mid-record write, latest request, one retry, unload cancellation")


def test_load(build, dist=None):
    u = machine()
    syms = load_obj(u, build / "s5_mod_main.o", CORE)
    sync = syms["pmgr_sync_one_plugin"]
    dist = dist if dist is not None else build / "dist"
    file = bytearray((dist / "S5_MODS/S5_VID.S5P").read_bytes())
    load = struct.unpack_from("<I", file, 16)[0]
    entry = struct.unpack_from("<I", file, 24)[0]
    size = struct.unpack_from("<I", file, 28)[0]
    off = 64 + (entry & ~1) - load
    file[off:off+4] = b"\x00\x20\x70\x47"  # synthetic plugin: MOVS r0, #0; BX LR
    struct.pack_into("<I", file, 36, zlib.crc32(file[64:64+size]))
    pos = 0
    calls = {"open": 0, "entry": []}
    def parse(uc):
        uc.mem_write(uc.reg_read(R[1]), word(0))
        uc.mem_write(uc.reg_read(R[2]), word(uc.reg_read(R[0])))
        uc.mem_write(uc.reg_read(R[3]), b"\x00\x00")
        return 0
    def open_(uc):
        nonlocal pos
        calls["open"] += 1
        pos = 0
        uc.mem_write(uc.reg_read(R[1]), word(3))
        return 0
    def read(uc):
        nonlocal pos
        n = uc.reg_read(R[3])
        data = bytes(file[pos:pos+n])
        if data:
            uc.mem_write(uc.reg_read(R[1]), data)
        pos += len(data)
        stat = get32(uc, uc.reg_read(UC_ARM_REG_SP)+4)
        uc.mem_write(stat+4, word(len(data)))
        return 0
    mock(u, 0x06426DA7, parse)
    mock(u, 0x067DC0D5, open_)
    mock(u, 0x06432F01, read)
    mock(u, 0x067DA161, lambda _: 0)
    u.mem_write(STATE + 0x0A, b"\x01")
    def entry_hit(uc, _address, _size, _data):
        calls["entry"].append(uc.reg_read(R[1]))
    u.hook_add(UC_HOOK_CODE, entry_hit, begin=entry & ~1, end=entry & ~1)
    call(u, sync, 0, STATE)
    assert list(u.mem_read(STATUS, 4)) == [0, 1, 5, 8], list(u.mem_read(STATUS, 4))
    assert get32(u, syms["g_plugin_entries"]) == 0
    assert u.mem_read(STATE + 0x55, 1) == b"\x00"
    assert calls["entry"] == [1], calls
    # No repeated open/APPLY after an INIT failure; a user toggle allows new attempt.
    call(u, sync, 0, STATE)
    assert calls == {"open": 1, "entry": [1]}, calls
    u.mem_write(STATE + 0x0A, b"\x00")
    call(u, sync, 0, STATE)
    u.mem_write(STATE + 0x0A, b"\x01")
    file[off:off+4] = b"\x01\x20\x70\x47"
    u.ctl_remove_cache(load, load + size)  # Unicorn translation cache, not camera I-cache
    struct.pack_into("<I", file, 36, zlib.crc32(file[64:64+size]))
    call(u, sync, 0, STATE)
    assert list(u.mem_read(STATUS, 2)) == [1, 1], (list(u.mem_read(STATUS, 4)), calls)
    assert u.mem_read(STATE + 0x55, 1) == b"\x01"
    assert calls["entry"] == [1, 1, 2], calls
    u.mem_write(STATE + 0x0A, b"\x00")
    call(u, sync, 0, STATE)
    assert list(u.mem_read(STATUS, 4)) == [0, 0, 0, 0]
    assert u.mem_read(STATUS + 4, 20) == bytes(20)
    print("PASS INIT: failed entry never schedules, no reopen storm, toggle retries, unload clears metadata")


def test_hook(build):
    u = machine()
    syms = load_obj(u, build / "s5_mod_main.o", CORE)
    entry = syms["mod_hook_patch_bytes"]
    # Synthetic RAM site, not a camera patch location.
    lo, hi = 0x06700000, 0x86700000
    original, first, second = b"\x11\x22\x33\x44", b"\xaa\xbb\xcc\xdd", b"\x99\x88\x77\x66"
    u.mem_write(lo, original)
    u.mem_write(hi, original)
    u.mem_write(MEM, first)
    assert call(u, entry, 21, lo, MEM, 4) == 1
    assert bytes(u.mem_read(lo, 4)) == first and bytes(u.mem_read(hi, 4)) == first
    # Inject loss of the first uncached write. A memory-write hook fires
    # before the store; corrupt the destination on the next instruction.
    # Separate translation/CPU test only, not a model of physical RAM.
    def inject_failed_write(addr):
        state = {"armed": True, "pending": False}
        def on_write(uc, access, address, size, value, data):
            if state["armed"]:
                state["armed"] = False
                state["pending"] = True
        def on_code(uc, address, size, data):
            if state["pending"]:
                state["pending"] = False
                uc.mem_write(addr, b"\x00")
        handles = (u.hook_add(UC_HOOK_MEM_WRITE, on_write, begin=addr, end=addr+3),
                   u.hook_add(UC_HOOK_CODE, on_code))
        u.ctl_remove_cache(CORE, CORE + 0x50000)
        return state, handles
    fault, handles = inject_failed_write(hi)
    u.mem_write(MEM, second)
    assert call(u, entry, 21, lo, MEM, 4) == 0, fault
    for h in handles:
        u.hook_del(h)
    assert not fault["armed"] and not fault["pending"]
    assert bytes(u.mem_read(lo, 4)) == first and bytes(u.mem_read(hi, 4)) == first
    rec = bytes(u.mem_read(syms["g_mod_hooks"], 16))
    assert rec[0] == 1 and rec[8:12] == original
    # Fresh record failure must restore its prior bytes and release the slot.
    lo2, hi2 = lo + 0x10, hi + 0x10
    u.mem_write(lo2, original)
    u.mem_write(hi2, original)
    fault, handles = inject_failed_write(hi2)
    assert call(u, entry, 22, lo2, MEM, 4) == 0, fault
    for h in handles:
        u.hook_del(h)
    assert bytes(u.mem_read(lo2, 4)) == original and bytes(u.mem_read(hi2, 4)) == original
    count = get32(u, syms["g_mod_hook_count"])
    assert count == 2 and u.mem_read(syms["g_mod_hooks"] + 16, 1) == b"\x00"
    print("PASS hook: readback, same-owner previous bytes retained, fresh failure rollback")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--build-dir", type=Path, default=ROOT / "build")
    ap.add_argument("--dist-dir", type=Path)
    args = ap.parse_args()
    dist = args.dist_dir
    if dist is None:
        dist = args.build_dir / "dist"
        if not dist.is_dir():
            dist = ROOT / "dist"
    test_load(args.build_dir, dist)
    test_video(args.build_dir)
    test_hook(args.build_dir)
    print("Runtime reliability: 3/3 isolated ARM regression groups passed.")
