#!/usr/bin/env python3
"""Build minimal Mode-A resident loader bases (stock-ECDSA & optional --permanent-ecdsa),
hot-pluggable SD module S5_MOD.BIN, and AES-5 encrypted firmware containers."""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import subprocess
import sys
import zlib
from pathlib import Path
from capstone import Cs, CS_ARCH_ARM, CS_MODE_THUMB

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools"))

DEFAULT_DEC_DIR = REPO_ROOT / "work" / "s5_v29_decrypted"
DEFAULT_OFFICIAL_BIN = REPO_ROOT / "work" / "official" / "S5___V29.bin"
DEFAULT_BUILD_DIR = REPO_ROOT / "build"
DEFAULT_DIST_DIR = REPO_ROOT / "dist"

PROG_BASE_LOW = 0x06280000
PB3_MODULE_BASE = 0x87707000
PB3_CALL = 0x877537A2
PB3_ORIGINAL_GETTER = 0x87864ACC
PB3_STUB_CAVE = 0x879F7900

LOADER_CAVE_LOW = 0x070F8000
BASE_ID_STATIC_LOW = 0x070FBFC0
LOADER_TABLE_LOW = 0x070FC000
LOADER_TABLE_CLEAR_SIZE = 0x1000
MOD_LOAD_ADDR = 0x07100000
MOD_CORE_MAX_SIZE = 0x00050000
MOD_STATE_ADDR = 0x07200000
MOD_STATE_CLEAR_SIZE = 0x4000

S5_MOD_HDR_MAGIC = 0x444D3553  # "S5MD"
S5_BASE_ID_MAGIC = 0x56423553  # "S5BV"
S5_PLUGIN_HDR_MAGIC = 0x31503553  # "S5P1"
S5_MOD_ABI_VERSION = 4
S5_VERSION_PACKED = 0x00010200  # v1.2.0
S5_BASE_CAPS_V110 = 0x0000000F  # FN_CLEAN_EXIT | REAR_TOUCH | RAW_CALLBACK | MULTI_PLUGIN

# 8 Independent .S5P plugins linked into non-overlapping slots [0x07150000, 0x071F8000)
PLUGIN_SPECS = [
    (0, "p_vid.c",   "S5_VID.S5P",   0x07150000, 0x00018000),
    (1, "p_af.c",    "S5_AF.S5P",    0x07168000, 0x00010000),
    (2, "p_photo.c", "S5_PHOTO.S5P", 0x07178000, 0x00014000),
    (3, "p_color.c", "S5_COLOR.S5P", 0x0718C000, 0x0001C000),
    (4, "p_live.c",  "S5_LIVE.S5P",  0x071A8000, 0x00014000),
    (5, "p_flash.c", "S5_FLASH.S5P", 0x071BC000, 0x00010000),
    (6, "p_mon.c",   "S5_MON.S5P",   0x071CC000, 0x00014000),
    (7, "p_sys.c",   "S5_SYS.S5P",   0x071E0000, 0x00018000),
]

# Minimal resident hooks in 03_program.bin (ALL >= 0x064759BE, outside protected [0x06280000, 0x064759BE)!)
RAW_INPUT_CALLSITE_LOW = 0x064759BE
RAW_INPUT_ORIG_LOW = 0x06642D22
KEY_DISPATCH_LOW = 0x064759C6
KEY_DISPATCH_ORIG_LOW = 0x06643680
PHYS_KEY_GATE_LOW = 0x06642F5C
PHYS_KEY_GATE_ORIG_LOW = 0x066BFD22
UI_EVENT_ENTRY_LOW = 0x066BEEA6
UI_EVENT_ORIG_PROLOGUE = bytes.fromhex("2de9f041")
SETUP_ONLINE_MANUAL_LOW = 0x0685942A
SETUP_ONLINE_MANUAL_ORIG_BL = 0x068A35A6
FN_LUT_SELECT_LOW = 0x0686A074
FN_LUT_SELECT_ORIG_BL = 0x06465A02
LV_STYLE_GATE_LOW = 0x066AE7C4
LV_STYLE_GATE_ORIG_BL = 0x066A07F4
EGL_SWAP_ENTRY_LOW = 0x064C3CDA
EGL_SWAP_ORIG_PROLOGUE = bytes.fromhex("2de9f041")
REAR_TOUCH_MSG_LOW = 0x06475BCC
REAR_TOUCH_ORIG_BL = 0x0686697C

# Optional UI version gates (outside protected 0x06867D12 validation)
UI_VER_BUTTON_GATE_LOW = 0x0681E9A2
UI_SUBVER_GATE_LOW = 0x0681E9DE
PERMANENT_ECDSA_LOW = 0x068C704E

# 20_osdover.bin exact-length UTF-16LE labels (proven v1.1.1-beta in-place replacement ONLY; zero pointer table edits!)
OSDOVER_ZH_OFF = 0x880208
OSDOVER_ZH_TW_OFF = 0x938072
OSDOVER_EN_OFF = 0x56CEB0


def sha256(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def make_bl(source: int, target: int) -> bytes:
    disp = target - (source + 4)
    assert disp % 2 == 0 and -(1 << 24) <= disp < (1 << 24), f"BL out of range: {source:#x} -> {target:#x}"
    val = disp & 0x1FFFFFF
    s, i1, i2 = (val >> 24) & 1, (val >> 23) & 1, (val >> 22) & 1
    hw1 = 0xF000 | (s << 10) | ((val >> 12) & 0x3FF)
    hw2 = 0xD000 | ((1 ^ s ^ i1) << 13) | ((1 ^ s ^ i2) << 11) | ((val >> 1) & 0x7FF)
    code = struct.pack("<HH", hw1, hw2)
    insn = next(Cs(CS_ARCH_ARM, CS_MODE_THUMB).disasm(code, source))
    assert insn.mnemonic == "bl" and int(insn.op_str[1:], 16) == target
    return code


def make_bw(source: int, target: int) -> bytes:
    disp = target - (source + 4)
    assert disp % 2 == 0 and -(1 << 24) <= disp < (1 << 24), f"B.W out of range: {source:#x} -> {target:#x}"
    val = disp & 0x1FFFFFF
    s, i1, i2 = (val >> 24) & 1, (val >> 23) & 1, (val >> 22) & 1
    hw1 = 0xF000 | (s << 10) | ((val >> 12) & 0x3FF)
    hw2 = 0x9000 | ((1 ^ s ^ i1) << 13) | ((1 ^ s ^ i2) << 11) | ((val >> 1) & 0x7FF)
    return struct.pack("<HH", hw1, hw2)


def clang_compile(src: Path, out_obj: Path, opt: str, includes: list[Path]) -> None:
    cmd = [
        "clang", "--target=armv7-none-eabi", "-mcpu=cortex-a7", "-mthumb",
        "-mno-movt", "-mfpu=none", "-mfloat-abi=soft",
        "-fno-vectorize", "-fno-slp-vectorize",
        opt, "-ffreestanding", "-fno-builtin", "-fno-stack-protector",
        "-fno-exceptions", "-fdata-sections", "-ffunction-sections",
        "-Wall", "-Wextra", "-c", str(src), "-o", str(out_obj),
    ]
    for inc in includes:
        cmd.extend(["-I", str(inc)])
    res = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"clang compile failed for {src.name}:\n{res.stderr}")
    if res.stderr.strip():
        print(f"[clang {src.name}] {res.stderr.strip()}")


def parse_elf32(raw: bytes) -> tuple[list[dict], list[dict]]:
    assert raw[:4] == b"\x7fELF" and raw[4] == 1 and raw[5] == 1
    e_shoff = struct.unpack_from("<I", raw, 32)[0]
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", raw, 46)
    sections = []
    for i in range(e_shnum):
        o = e_shoff + i * e_shentsize
        (sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size,
         sh_link, sh_info, sh_addralign, sh_entsize) = struct.unpack_from("<10I", raw, o)
        data = b"" if sh_type == 8 else raw[sh_offset:sh_offset + sh_size]
        sections.append({
            "idx": i, "name_off": sh_name, "type": sh_type, "flags": sh_flags,
            "offset": sh_offset, "size": sh_size, "link": sh_link, "info": sh_info,
            "align": max(1, sh_addralign), "entsize": sh_entsize, "data": data, "name": "",
        })
    shstr = sections[e_shstrndx]["data"]
    for s in sections:
        end = shstr.index(b"\x00", s["name_off"])
        s["name"] = shstr[s["name_off"]:end].decode("ascii", errors="replace")
    symtab = next(s for s in sections if s["name"] == ".symtab")
    strtab = sections[symtab["link"]]["data"]
    symbols = []
    for off in range(0, symtab["size"], 16):
        st_name, st_value, st_size, st_info, st_other, st_shndx = struct.unpack_from("<IIIBBH", symtab["data"], off)
        end = strtab.index(b"\x00", st_name)
        symbols.append({"name": strtab[st_name:end].decode("ascii", errors="replace"),
                        "st_value": st_value, "st_shndx": st_shndx})
    return sections, symbols


def link_obj_split_bss(obj_bytes: bytes, base_addr: int) -> tuple[bytearray, int, dict[str, int]]:
    sections, symbols = parse_elf32(obj_bytes)
    payload = bytearray()
    sec_bases: dict[int, int] = {}

    prog_secs = [
        s for s in sections
        if (s["flags"] & 0x2) and s["size"] > 0 and s["type"] != 8
        and s["name"].startswith((".text", ".rodata", ".data"))
    ]
    bss_secs = [
        s for s in sections
        if (s["flags"] & 0x2) and s["size"] > 0 and s["type"] == 8
        and s["name"].startswith(".bss")
    ]
    order_key = lambda s: (
        0 if s["name"] == ".text.entry" else
        1 if s["name"].startswith(".text") else
        2 if s["name"].startswith(".rodata") else 3,
        s["idx"],
    )
    for s in sorted(prog_secs, key=order_key):
        align = max(4, s["align"])
        pad = (align - (base_addr + len(payload)) % align) % align
        if pad:
            payload.extend(b"\x00" * pad)
        sec_bases[s["idx"]] = base_addr + len(payload)
        payload.extend(s["data"])

    if len(payload) % 4:
        payload.extend(b"\x00" * (4 - len(payload) % 4))
    bss_start = base_addr + len(payload)
    cur = bss_start
    for s in sorted(bss_secs, key=lambda x: x["idx"]):
        align = max(4, s["align"])
        cur = (cur + align - 1) & ~(align - 1)
        sec_bases[s["idx"]] = cur
        cur += s["size"]
    bss_size = cur - bss_start

    for s in sections:
        if s["type"] not in (4, 9):
            continue
        target_sec_idx = s["info"]
        if target_sec_idx not in sec_bases:
            continue
        sec_off_in_payload = sec_bases[target_sec_idx] - base_addr
        is_rela = s["type"] == 4
        step = 12 if is_rela else 8
        for pos in range(0, s["size"], step):
            if is_rela:
                off, r_info, _add = struct.unpack_from("<IIi", s["data"], pos)
            else:
                off, r_info = struct.unpack_from("<II", s["data"], pos)
            sym = symbols[r_info >> 8]
            rtype = r_info & 0xFF
            sym_sec = sym["st_shndx"]
            if sym_sec not in sec_bases:
                raise RuntimeError(f"Unresolved symbol: {sym['name']} (sec {sym_sec})")
            target_addr = sec_bases[sym_sec] + sym["st_value"]
            p_off = sec_off_in_payload + off
            if rtype in (2, 38):
                addend = struct.unpack_from("<I", payload, p_off)[0]
                struct.pack_into("<I", payload, p_off, (target_addr + addend) & 0xFFFFFFFF)
            elif rtype == 10:
                payload[p_off:p_off + 4] = make_bl(base_addr + p_off, target_addr & ~1)
            elif rtype in (30, 47):
                payload[p_off:p_off + 4] = make_bw(base_addr + p_off, target_addr & ~1)
            else:
                raise RuntimeError(f"Unsupported relocation type {rtype} for {sym['name']}")

    sym_addrs = {
        sym["name"]: sec_bases[sym["st_shndx"]] + sym["st_value"]
        for sym in symbols if sym["name"] and sym["st_shndx"] in sec_bases
    }
    return payload, bss_size, sym_addrs


def assert_elf_no_vfp(obj_raw: bytes, label: str) -> None:
    sections, symbols = parse_elf32(obj_raw)
    md = Cs(CS_ARCH_ARM, CS_MODE_THUMB)
    vfp_mnemonics = {
        "vldr", "vstr", "vpush", "vpop", "vmov", "vadd", "vsub", "vmul",
        "vdiv", "vcmp", "vcmpe", "vcvt", "vcvtr", "vmla", "vmls", "vabs",
        "vneg", "vsqrt", "vmrs", "vmsr",
    }
    # Respect ARM ELF mapping symbols ($t/$a = executable code, $d = inline literal pools)
    maps_by_sec = {}
    for sym in symbols:
        nm = sym["name"]
        if nm in ("$t", "$a", "$d") or nm.startswith(("$t.", "$a.", "$d.")):
            maps_by_sec.setdefault(sym["st_shndx"], []).append((sym["st_value"], nm[:2]))
    for idx, s in enumerate(sections):
        if not ((s["flags"] & 0x4) and s["data"]):
            continue
        data = s["data"]
        markers = sorted(maps_by_sec.get(idx, []))
        if not markers:
            ranges = [(0, len(data))]
        else:
            ranges = []
            for mi, (off, kind) in enumerate(markers):
                if kind in ("$t", "$a"):
                    end = markers[mi + 1][0] if mi + 1 < len(markers) else len(data)
                    if end > off:
                        ranges.append((off, min(end, len(data))))
        for start, end in ranges:
            for insn in md.disasm(data[start:end], start):
                mn = insn.mnemonic.split(".")[0]
                if mn in vfp_mnemonics:
                    raise RuntimeError(
                        f"Forbidden VFP/NEON insn '{insn.mnemonic} {insn.op_str}' in {label} ({s['name']}+0x{insn.address:x})"
                    )


def build_base_program(dec_dir: Path, out_dir: Path, permanent_ecdsa: bool) -> dict:
    # Start directly from official untouched 03_program.bin (zero video/double-LUT static writes!)
    prog = bytearray((dec_dir / "03_program.bin").read_bytes())

    loader_o = out_dir / "s5_loader.o"
    clang_compile(REPO_ROOT / "loader" / "s5_loader.c", loader_o, "-Os", [REPO_ROOT / "loader", REPO_ROOT / "mod"])
    loader_obj_raw = loader_o.read_bytes()
    assert_elf_no_vfp(loader_obj_raw, "s5_loader.o")
    payload, bss_size, syms = link_obj_split_bss(loader_obj_raw, LOADER_CAVE_LOW)
    assert bss_size == 0
    assert len(payload) <= 0x3FC0, f"s5_loader exceeds 0x3FC0 window before S5BaseIdentity ({len(payload)} B)"
    (out_dir / "s5_loader_payload.bin").write_bytes(payload)

    loader_off = LOADER_CAVE_LOW - PROG_BASE_LOW
    assert prog[loader_off:loader_off + len(payload)] == b"\xff" * len(payload)
    prog[loader_off:loader_off + len(payload)] = payload

    # Write 64-byte static S5BaseIdentity block @ 0x070FBFC0 (readable over USB & runtime)
    import s5_version
    vinfo = s5_version.compute_versions()
    variant_id = 2 if permanent_ecdsa else 1
    build_tag = (b"AIO-v1.2.0-UNIF" if permanent_ecdsa else b"AIO-v1.2.0-SAFE").ljust(24, b"\x00")[:24]
    ldr_crc = zlib.crc32(payload) & 0xFFFFFFFF
    id_body = struct.pack(
        "<8I",
        S5_BASE_ID_MAGIC, S5_MOD_ABI_VERSION, S5_VERSION_PACKED,
        variant_id, S5_BASE_CAPS_V110, len(payload), ldr_crc, vinfo["base_version"],
    ) + build_tag
    id_crc = zlib.crc32(id_body) & 0xFFFFFFFF
    base_id_blob = id_body + struct.pack("<2I", id_crc, 0)
    assert len(base_id_blob) == 64
    id_off = BASE_ID_STATIC_LOW - PROG_BASE_LOW
    assert prog[id_off:id_off + 64] == b"\xff" * 64
    prog[id_off:id_off + 64] = base_id_blob

    tbl_off = LOADER_TABLE_LOW - PROG_BASE_LOW
    assert prog[tbl_off:tbl_off + LOADER_TABLE_CLEAR_SIZE] == b"\xff" * LOADER_TABLE_CLEAR_SIZE
    prog[tbl_off:tbl_off + LOADER_TABLE_CLEAR_SIZE] = b"\x00" * LOADER_TABLE_CLEAR_SIZE

    st_off = MOD_STATE_ADDR - PROG_BASE_LOW
    assert prog[st_off:st_off + MOD_STATE_CLEAR_SIZE] == b"\xff" * MOD_STATE_CLEAR_SIZE
    prog[st_off:st_off + MOD_STATE_CLEAR_SIZE] = b"\x00" * MOD_STATE_CLEAR_SIZE

    # Minimal 8 resident hooks (>= 0x064759BE, outside protected front & 48 regions)
    raw_off = RAW_INPUT_CALLSITE_LOW - PROG_BASE_LOW
    assert prog[raw_off:raw_off + 4] == make_bl(RAW_INPUT_CALLSITE_LOW, RAW_INPUT_ORIG_LOW)
    prog[raw_off:raw_off + 4] = make_bl(RAW_INPUT_CALLSITE_LOW, syms["ldr_raw_input_hook"] & ~1)

    pk_off = PHYS_KEY_GATE_LOW - PROG_BASE_LOW
    assert prog[pk_off:pk_off + 4] == make_bl(PHYS_KEY_GATE_LOW, PHYS_KEY_GATE_ORIG_LOW)
    prog[pk_off:pk_off + 4] = make_bl(PHYS_KEY_GATE_LOW, syms["ldr_phys_key_hook"] & ~1)

    kd_off = KEY_DISPATCH_LOW - PROG_BASE_LOW
    assert prog[kd_off:kd_off + 4] == make_bl(KEY_DISPATCH_LOW, KEY_DISPATCH_ORIG_LOW)
    prog[kd_off:kd_off + 4] = make_bl(KEY_DISPATCH_LOW, syms["ldr_key_hook"] & ~1)

    ui_off = UI_EVENT_ENTRY_LOW - PROG_BASE_LOW
    assert prog[ui_off:ui_off + 4] == UI_EVENT_ORIG_PROLOGUE
    prog[ui_off:ui_off + 4] = make_bw(UI_EVENT_ENTRY_LOW, syms["ldr_ui_event_trampoline"] & ~1)

    setup_off = SETUP_ONLINE_MANUAL_LOW - PROG_BASE_LOW
    assert prog[setup_off:setup_off + 4] == make_bl(SETUP_ONLINE_MANUAL_LOW, SETUP_ONLINE_MANUAL_ORIG_BL)
    prog[setup_off:setup_off + 4] = make_bw(SETUP_ONLINE_MANUAL_LOW, syms["ldr_setup_menu_trampoline"] & ~1)

    fn_off = FN_LUT_SELECT_LOW - PROG_BASE_LOW
    assert prog[fn_off:fn_off + 4] == make_bl(FN_LUT_SELECT_LOW, FN_LUT_SELECT_ORIG_BL)
    prog[fn_off:fn_off + 4] = make_bw(FN_LUT_SELECT_LOW, syms["ldr_fn_lut_trampoline"] & ~1)

    lv_off = LV_STYLE_GATE_LOW - PROG_BASE_LOW
    assert prog[lv_off:lv_off + 4] == make_bl(LV_STYLE_GATE_LOW, LV_STYLE_GATE_ORIG_BL)
    prog[lv_off:lv_off + 4] = make_bl(LV_STYLE_GATE_LOW, syms["ldr_lv_style_gate"] & ~1)

    egl_off = EGL_SWAP_ENTRY_LOW - PROG_BASE_LOW
    assert prog[egl_off:egl_off + 4] == EGL_SWAP_ORIG_PROLOGUE
    prog[egl_off:egl_off + 4] = make_bw(EGL_SWAP_ENTRY_LOW, syms["ldr_egl_swap_trampoline"] & ~1)

    rt_off = REAR_TOUCH_MSG_LOW - PROG_BASE_LOW
    assert prog[rt_off:rt_off + 4] == make_bl(REAR_TOUCH_MSG_LOW, REAR_TOUCH_ORIG_BL)
    prog[rt_off:rt_off + 4] = make_bl(REAR_TOUCH_MSG_LOW, syms["ldr_rear_touch_hook"] & ~1)

    # UI update menu visibility gates (stock validation @ 0x06867D12 untouched)
    uv1 = UI_VER_BUTTON_GATE_LOW - PROG_BASE_LOW
    uv2 = UI_SUBVER_GATE_LOW - PROG_BASE_LOW
    assert struct.unpack_from("<H", prog, uv1)[0] == 0xD100
    assert struct.unpack_from("<H", prog, uv2)[0] == 0xD009
    struct.pack_into("<H", prog, uv1, 0xBF00)
    struct.pack_into("<H", prog, uv2, 0xE00A)

    if permanent_ecdsa:
        ec_off = PERMANENT_ECDSA_LOW - PROG_BASE_LOW
        assert struct.unpack_from("<H", prog, ec_off)[0] == 0xD021
        struct.pack_into("<H", prog, ec_off, 0xE023)

    (out_dir / "03_program.bin").write_bytes(prog)
    return {
        "loader_address": f"0x{LOADER_CAVE_LOW:08x}",
        "loader_bytes": len(payload),
        "permanent_ecdsa": permanent_ecdsa,
        "program_sha256": sha256(prog),
    }


def build_base_postboot3(dec_dir: Path, out_dir: Path) -> dict:
    stub_o = out_dir / "pb3_stub.o"
    clang_compile(REPO_ROOT / "loader" / "pb3_stub.c", stub_o, "-Os", [REPO_ROOT / "loader", REPO_ROOT / "mod"])
    stub_raw = stub_o.read_bytes()
    assert_elf_no_vfp(stub_raw, "pb3_stub.o")
    payload, bss_size, syms = link_obj_split_bss(stub_raw, PB3_STUB_CAVE)
    assert bss_size == 0
    (out_dir / "pb3_stub_payload.bin").write_bytes(payload)

    pb3 = bytearray((dec_dir / "07_postboot3.bin").read_bytes())
    call_off = PB3_CALL - PB3_MODULE_BASE
    assert pb3[call_off:call_off + 4] == make_bl(PB3_CALL, PB3_ORIGINAL_GETTER)
    cave_off = PB3_STUB_CAVE - PB3_MODULE_BASE
    assert pb3[cave_off:cave_off + len(payload)] == b"\xff" * len(payload)

    pb3[call_off:call_off + 4] = make_bl(PB3_CALL, syms["pb3_image_bridge"] & ~1)
    pb3[cave_off:cave_off + len(payload)] = payload
    (out_dir / "07_postboot3.bin").write_bytes(pb3)
    return {"stub_address": f"0x{PB3_STUB_CAVE:08x}", "stub_bytes": len(payload), "postboot3_sha256": sha256(pb3)}


def build_osdover(dec_dir: Path, out_dir: Path) -> dict:
    osd = bytearray((dec_dir / "20_osdover.bin").read_bytes())
    # Exact-length in-place UTF-16LE replacement (proven v1.1.1-beta; zero pointer table edits, 0x01F3 stays stock!)
    zh_old = "在线使用手册".encode("utf-16le")
    zh_new = "控制中心".encode("utf-16le") + b"\x00\x00\x00\x00"
    zh_tw_old = "線上手冊".encode("utf-16le")
    zh_tw_new = "控制中心".encode("utf-16le")
    en_old = "Online Manual".encode("utf-16le")
    en_new = "ControlCenter".encode("utf-16le")
    assert len(zh_new) == len(zh_old)
    assert len(zh_tw_new) == len(zh_tw_old)
    assert len(en_new) == len(en_old)
    assert osd[OSDOVER_ZH_OFF:OSDOVER_ZH_OFF + len(zh_old)] == zh_old
    assert osd[OSDOVER_ZH_TW_OFF:OSDOVER_ZH_TW_OFF + len(zh_tw_old)] == zh_tw_old
    assert osd[OSDOVER_EN_OFF:OSDOVER_EN_OFF + len(en_old)] == en_old
    osd[OSDOVER_ZH_OFF:OSDOVER_ZH_OFF + len(zh_new)] = zh_new
    osd[OSDOVER_ZH_TW_OFF:OSDOVER_ZH_TW_OFF + len(zh_tw_new)] = zh_tw_new
    osd[OSDOVER_EN_OFF:OSDOVER_EN_OFF + len(en_new)] = en_new
    (out_dir / "20_osdover.bin").write_bytes(osd)
    return {
        "sha256": sha256(osd),
        "labels": {"0x01CA": "控制中心 / ControlCenter"},
    }


def build_sd_mod(out_dir: Path, mod_out: Path) -> dict:
    mod_o = out_dir / "s5_mod_main.o"
    clang_compile(
        REPO_ROOT / "mod" / "s5_mod_main.c", mod_o, "-O2",
        [REPO_ROOT / "loader", REPO_ROOT / "mod", REPO_ROOT / "src"],
    )
    mod_obj_raw = mod_o.read_bytes()
    assert_elf_no_vfp(mod_obj_raw, "s5_mod_main.o")
    payload, bss_size, syms = link_obj_split_bss(mod_obj_raw, MOD_LOAD_ADDR)
    entry_addr = syms["s5_mod_main"] | 1
    assert len(payload) + bss_size <= MOD_CORE_MAX_SIZE, (
        f"Core S5_MOD.BIN ({len(payload)}+{bss_size} B) exceeds {MOD_CORE_MAX_SIZE} B core budget!"
    )

    crc = zlib.crc32(payload) & 0xFFFFFFFF
    hdr = struct.pack(
        "<8I",
        S5_MOD_HDR_MAGIC, S5_MOD_ABI_VERSION, MOD_LOAD_ADDR,
        entry_addr, len(payload), bss_size, crc, 0x00000120,
    )
    mod_blob = hdr + payload
    mod_out.parent.mkdir(parents=True, exist_ok=True)
    mod_out.write_bytes(mod_blob)
    return {
        "file": mod_out.name,
        "abi_version": S5_MOD_ABI_VERSION,
        "version": "1.2.0",
        "total_bytes": len(mod_blob),
        "load_addr": f"0x{MOD_LOAD_ADDR:08x}",
        "entry_addr": f"0x{entry_addr:08x}",
        "payload_bytes": len(payload),
        "bss_bytes": bss_size,
        "crc32": f"0x{crc:08x}",
        "sha256": sha256(mod_blob),
    }


def build_plugins(build_dir: Path, plugins_out_dir: Path) -> list[dict]:
    plugins_out_dir.mkdir(parents=True, exist_ok=True)
    obj_dir = build_dir / "plugins_obj"
    obj_dir.mkdir(parents=True, exist_ok=True)
    results = []
    for pid, src_name, out_name, slot_addr, slot_max in PLUGIN_SPECS:
        src_path = REPO_ROOT / "plugins" / src_name
        obj_path = obj_dir / f"{src_path.stem}.o"
        clang_compile(
            src_path, obj_path, "-Os",
            [REPO_ROOT / "loader", REPO_ROOT / "mod", REPO_ROOT / "src", REPO_ROOT / "plugins"],
        )
        obj_raw = obj_path.read_bytes()
        assert_elf_no_vfp(obj_raw, obj_path.name)
        payload, bss_size, syms = link_obj_split_bss(obj_raw, slot_addr)
        entry_addr = syms["s5_plugin_entry"] | 1
        assert len(payload) + bss_size <= slot_max, (
            f"Plugin {out_name} ({len(payload)}+{bss_size} B) exceeds slot {slot_max} B!"
        )
        crc = zlib.crc32(payload) & 0xFFFFFFFF
        name_bytes = out_name.encode("ascii").ljust(16, b"\x00")[:16]
        hdr = struct.pack(
            "<10I16s2I",
            S5_PLUGIN_HDR_MAGIC, S5_MOD_ABI_VERSION, pid, S5_VERSION_PACKED,
            slot_addr, slot_max, entry_addr, len(payload), bss_size, crc,
            name_bytes, 0, 0,
        )
        assert len(hdr) == 64
        blob = hdr + payload
        (plugins_out_dir / out_name).write_bytes(blob)
        results.append({
            "plugin_id": pid,
            "file": out_name,
            "source": f"plugins/{src_name}",
            "version": "1.2.0",
            "slot_addr": f"0x{slot_addr:08x}",
            "slot_max_bytes": slot_max,
            "total_bytes": len(blob),
            "payload_bytes": len(payload),
            "bss_bytes": bss_size,
            "entry_addr": f"0x{entry_addr:08x}",
            "crc32": f"0x{crc:08x}",
            "sha256": sha256(blob),
        })
    return results


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dec-dir", type=Path, default=DEFAULT_DEC_DIR)
    ap.add_argument("--official-bin", type=Path, default=DEFAULT_OFFICIAL_BIN)
    ap.add_argument("--build-dir", type=Path, default=DEFAULT_BUILD_DIR)
    ap.add_argument("--dist-dir", type=Path, default=DEFAULT_DIST_DIR)
    ap.add_argument("--skip-pack", action="store_true")
    args = ap.parse_args()

    # 1. Always refresh version fingerprints, payloads_embed.h and cc_font_zh.h
    subprocess.run([sys.executable, str(REPO_ROOT / "tools" / "s5_version.py")], check=True)
    subprocess.run([sys.executable, str(REPO_ROOT / "tools" / "gen_payloads_header.py")], check=True)
    subprocess.run([sys.executable, str(REPO_ROOT / "tools" / "gen_zh_font.py")], check=True)

    args.build_dir.mkdir(parents=True, exist_ok=True)
    args.dist_dir.mkdir(parents=True, exist_ok=True)

    # 2. Build Core S5_MOD.BIN -> dist/S5_MOD.BIN and 8 independent .S5P plugins -> dist/S5_MODS/
    mod_info = build_sd_mod(args.build_dir, args.dist_dir / "S5_MOD.BIN")
    plugins_dir = args.dist_dir / "S5_MODS"
    plugins_info = build_plugins(args.build_dir, plugins_dir)

    # 2b. Build optional S5P3 dynamic plugins -> dist/MODS/*.S5P
    s5p3_builder = REPO_ROOT / "tools" / "build_s5p3.py"
    s5p3_src_dir = REPO_ROOT / "s5p3_pkgs"
    if s5p3_builder.exists() and s5p3_src_dir.is_dir():
        mods_out = args.dist_dir / "MODS"
        mods_out.mkdir(parents=True, exist_ok=True)
        for src_c in sorted(s5p3_src_dir.glob("*.c")):
            out_s5p = mods_out / f"{src_c.stem.upper()}.S5P"
            cmd = [sys.executable, str(s5p3_builder), str(src_c), "-o", str(out_s5p)]
            if src_c.stem.lower() == "lidareye":
                cmd.append("--ext48")
            subprocess.run(cmd, check=True)

    # 3. Build unified firmware base (S5___V30.bin)
    stale_stock = args.dist_dir / "S5___V30_stock_ecdsa.bin"
    if stale_stock.exists():
        stale_stock.unlink()
    variants = [
        ("permanent_ecdsa", True, "S5___V30.bin"),
    ]
    summary = {"version": "1.2.0", "abi_version": S5_MOD_ABI_VERSION, "s5_mod": mod_info, "plugins": plugins_info, "bases": {}}
    for label, perm_ecdsa, bin_name in variants:
        v_dir = args.build_dir / label
        v_dir.mkdir(parents=True, exist_ok=True)
        prog_info = build_base_program(args.dec_dir, v_dir, perm_ecdsa)
        pb3_info = build_base_postboot3(args.dec_dir, v_dir)
        osd_info = build_osdover(args.dec_dir, v_dir)
        # Copy S5_MOD.BIN and S5_MODS/*.S5P into variant build dir for QEMU harness convenience
        (v_dir / "S5_MOD.BIN").write_bytes((args.dist_dir / "S5_MOD.BIN").read_bytes())
        v_pdir = v_dir / "S5_MODS"
        v_pdir.mkdir(parents=True, exist_ok=True)
        for p in plugins_info:
            (v_pdir / p["file"]).write_bytes((plugins_dir / p["file"]).read_bytes())

        if not args.skip_pack:
            out_bin = args.dist_dir / bin_name
            cmd = [
                sys.executable, str(REPO_ROOT / "tools" / "pack_firmware.py"),
                "--official-bin", str(args.official_bin),
                "--patch-dir", str(v_dir),
                "--out-bin", str(out_bin),
            ]
            if perm_ecdsa:
                cmd.append("--permanent-ecdsa")
            subprocess.run(cmd, check=True)
            bin_sha = sha256(out_bin.read_bytes())
        else:
            bin_sha = None

        summary["bases"][label] = {
            "bin": bin_name,
            "sha256": bin_sha,
            "03_program": prog_info,
            "07_postboot3": pb3_info,
            "20_osdover": osd_info,
        }

    (args.build_dir / "build_manifest.json").write_text(
        json.dumps(summary, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    # Write dist/SHA256SUMS.txt covering Core, 8 plugins, optional S5P3 MODS, and base firmware container
    sum_lines = [f"{mod_info['sha256']}  S5_MOD.BIN"]
    for p in plugins_info:
        sum_lines.append(f"{p['sha256']}  S5_MODS/{p['file']}")
    mods_dir = args.dist_dir / "MODS"
    if mods_dir.is_dir():
        for mf in sorted(mods_dir.iterdir()):
            if mf.is_file() and (mf.suffix.upper() == ".S5P" or mf.name.upper() == "LIST.TXT"):
                sum_lines.append(f"{sha256(mf.read_bytes())}  MODS/{mf.name}")
    menu_bg = args.dist_dir / "MENU_BG.BIN"
    if menu_bg.is_file():
        sum_lines.append(f"{sha256(menu_bg.read_bytes())}  MENU_BG.BIN")
    for label, info in summary["bases"].items():
        if info["sha256"]:
            sum_lines.append(f"{info['sha256']}  {info['bin']}")
    (args.dist_dir / "SHA256SUMS.txt").write_text("\n".join(sum_lines) + "\n", encoding="utf-8")

    print(f"Built Core S5_MOD.BIN ({mod_info['total_bytes']} B, bss={mod_info['bss_bytes']} B, sha256={mod_info['sha256'][:16]}...)")
    for p in plugins_info:
        print(f"  Plugin [{p['plugin_id']}] {p['file']:14s} @ {p['slot_addr']} payload={p['payload_bytes']:6d} B bss={p['bss_bytes']:6d} B crc={p['crc32']}")


if __name__ == "__main__":
    main()
