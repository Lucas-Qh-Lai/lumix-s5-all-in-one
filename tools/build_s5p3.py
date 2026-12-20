#!/usr/bin/env python3
"""Zero-base relocatable Luminol ABI v3 ("S5P3") .s5p plugin builder (Zero-VFP!).

Produces standard 32-byte "S5P3" binaries (or optional 48-byte PR#141 "S5VR" header)
containing:
  [S5P3Header (32B)] [payload (4B-aligned progbits)] [relocs (reloc_count * u32)]
with IEEE CRC32 computed over payload || relocs.

Fully compatible with BOTH:
  - lumix-s5-all-in-one v1.2.0 (mod/mod_s5p3.c)
  - vanilla LumiMod/Luminol (MODS/LIST.TXT)
"""
from __future__ import annotations

import argparse
import pathlib
import struct
import subprocess
import sys
import zlib

from capstone import Cs, CS_ARCH_ARM, CS_MODE_THUMB

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import s5_version  # noqa: E402

S5P3_MAGIC = 0x33503553
S5P3_ABI_MAJOR = 3
S5VR_MAGIC = 0x52563553

VFP_PREFIXES = ("vldr", "vstr", "vmov", "vadd", "vsub", "vmul", "vdiv", "vfma", "vcvt", "vpush", "vpop", "vcmp", "vmrs")


def decode_thumb_branch(word: int, pc: int, is_bl: bool) -> int:
    hw1 = word & 0xFFFF
    hw2 = (word >> 16) & 0xFFFF
    s = (hw1 >> 10) & 1
    imm10 = hw1 & 0x3FF
    j1 = (hw2 >> 13) & 1
    j2 = (hw2 >> 11) & 1
    imm11 = hw2 & 0x7FF
    i1 = (~(j1 ^ s)) & 1
    i2 = (~(j2 ^ s)) & 1
    off = (s << 24) | (i1 << 23) | (i2 << 22) | (imm10 << 12) | (imm11 << 1)
    if s:
        off -= 1 << 25
    return (pc + 4 + off) & 0xFFFFFFFF


def encode_thumb_branch(src: int, dst: int, is_bl: bool) -> int:
    delta = (dst & ~1) - ((src & ~1) + 4)
    if not (-(1 << 24) <= delta < (1 << 24)):
        raise ValueError(f"Branch out of +/-16MiB range: {src:#x} -> {dst:#x} ({delta:#x})")
    u = delta & 0xFFFFFFFF
    sign = (u >> 24) & 1
    i1 = (u >> 23) & 1
    i2 = (u >> 22) & 1
    imm10 = (u >> 12) & 0x3FF
    imm11 = (u >> 1) & 0x7FF
    j1 = ((i1 ^ 1) & 1) ^ sign
    j2 = ((i2 ^ 1) & 1) ^ sign
    hw1 = 0xF000 | (sign << 10) | imm10
    hw2 = (0xD000 if is_bl else 0x9000) | (j1 << 13) | (j2 << 11) | imm11
    return hw1 | (hw2 << 16)


def link_elf32_s5p3(obj_path: pathlib.Path, allow_vfp: bool = False) -> tuple[bytes, int, int, list[int]]:
    data = obj_path.read_bytes()
    assert data[:4] == b"\x7fELF" and data[4] == 1 and data[5] == 1, "Expected ELF32 LE"
    e_shoff, _, _, _, _, e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<IIHHHHHH", data, 32)
    shdrs = [struct.unpack_from("<10I", data, e_shoff + i * e_shentsize) for i in range(e_shnum)]
    shstr_off = shdrs[e_shstrndx][4]

    def sec_name(idx: int) -> str:
        o = shstr_off + shdrs[idx][0]
        return data[o : data.index(b"\x00", o)].decode("ascii", "replace")

    sym_idx = next(i for i, sh in enumerate(shdrs) if sh[1] == 2)
    sym_off, sym_sz, sym_link, _, _, sym_ent = shdrs[sym_idx][4:10]
    str_off = shdrs[sym_link][4]
    syms = []
    for i in range(sym_sz // sym_ent):
        st_name, st_val, st_size, st_info, st_other, st_shndx = struct.unpack_from("<IIIBBH", data, sym_off + i * sym_ent)
        no = str_off + st_name
        sname = data[no : data.index(b"\x00", no)].decode("ascii", "replace") if st_name else ""
        syms.append((sname, st_val, st_size, st_info, st_shndx))

    # Reject any undefined external references (except linker-provided __aeabi? fail loudly!)
    for sname, _, _, st_info, st_shndx in syms:
        if sname and st_shndx == 0 and (st_info >> 4) != 0:
            raise ValueError(f"Unresolved external symbol in {obj_path.name}: {sname}")

    prog_secs: list[int] = []
    bss_secs: list[int] = []
    for i, sh in enumerate(shdrs):
        nm = sec_name(i)
        sh_type, sh_flags, _, _, sh_size = sh[1], sh[2], sh[3], sh[4], sh[5]
        if not (sh_flags & 2) or sh_size == 0:
            continue
        if sh_type == 8:
            bss_secs.append(i)
        elif sh_type == 1:
            prog_secs.append(i)

    def sort_key(i: int) -> tuple[int, str]:
        nm = sec_name(i)
        if nm == ".text.s5_plugin_entry":
            return (0, nm)
        if nm.startswith(".text"):
            return (1, nm)
        if nm.startswith(".rodata"):
            return (2, nm)
        return (3, nm)

    prog_secs.sort(key=sort_key)
    sec_va: dict[int, int] = {}
    out = bytearray()
    for i in prog_secs:
        align = max(4, shdrs[i][8])
        while len(out) % align:
            out.append(0)
        sec_va[i] = len(out)
        off, sz = shdrs[i][4], shdrs[i][5]
        out.extend(data[off : off + sz])
    while len(out) % 4:
        out.append(0)
    payload_size = len(out)

    bss_off = payload_size
    for i in bss_secs:
        align = max(4, shdrs[i][8])
        while bss_off % align:
            bss_off += 1
        sec_va[i] = bss_off
        bss_off += shdrs[i][5]
    bss_size = bss_off - payload_size

    # Apply PC-relative relocations and collect R_ARM_ABS32 / R_ARM_TARGET1 offsets!
    reloc_offs: list[int] = []
    for i, sh in enumerate(shdrs):
        if sh[1] != 9:  # SHT_REL
            continue
        target_sec = sh[7]
        if target_sec not in sec_va:
            continue
        r_off, r_sz, _, _, _, r_ent = sh[4:10]
        for j in range(r_sz // r_ent):
            off, info = struct.unpack_from("<II", data, r_off + j * r_ent)
            rtype = info & 0xFF
            sym_i = info >> 8
            _, st_val, _, st_info, st_shndx = syms[sym_i]
            if st_shndx == 0xFFF1:  # SHN_ABS
                sym_addr = st_val
            elif st_shndx in sec_va:
                sym_addr = sec_va[st_shndx] + st_val
            else:
                raise ValueError(f"Reloc {rtype} targets unmapped sec {st_shndx} ({syms[sym_i][0]})")
            place = sec_va[target_sec] + off
            if rtype in (2, 38):  # R_ARM_ABS32 / R_ARM_TARGET1
                cur = struct.unpack_from("<I", out, place)[0]
                struct.pack_into("<I", out, place, (cur + sym_addr) & 0xFFFFFFFF)
                if st_shndx != 0xFFF1:
                    assert (place & 3) == 0 and place + 4 <= payload_size, f"Bad reloc offset {place:#x}"
                    reloc_offs.append(place)
            elif rtype in (10, 30):  # R_ARM_THM_CALL / R_ARM_THM_JUMP24
                is_bl = (rtype == 10)
                struct.pack_into("<I", out, place, encode_thumb_branch(place, sym_addr, is_bl))
            elif rtype == 3:  # R_ARM_REL32
                cur = struct.unpack_from("<i", out, place)[0]
                struct.pack_into("<i", out, place, cur + sym_addr - place)
            else:
                raise ValueError(f"Unsupported ELF reloc type {rtype} in {obj_path.name} @ {place:#x}")

    # Find entry offset
    entry_off = None
    for sname, st_val, _, st_info, st_shndx in syms:
        if sname == "s5_plugin_entry" and st_shndx in sec_va:
            entry_off = (sec_va[st_shndx] + st_val) | 1
            break
    if entry_off is None:
        raise ValueError(f"Missing s5_plugin_entry in {obj_path.name}")

    # Optional Zero-VFP guard
    if not allow_vfp:
        md = Cs(CS_ARCH_ARM, CS_MODE_THUMB)
        for i in prog_secs:
            if not sec_name(i).startswith(".text"):
                continue
            va0 = sec_va[i]
            sz = shdrs[i][5]
            for ins in md.disasm(bytes(out[va0 : va0 + sz]), va0):
                if ins.mnemonic.startswith(VFP_PREFIXES):
                    raise RuntimeError(f"VFP instruction forbidden in {obj_path.name}: {ins.mnemonic} {ins.op_str} @ {ins.address:#x}")

    return bytes(out), entry_off, bss_size, sorted(set(reloc_offs))


def build_s5p3(src_c: pathlib.Path, out_s5p: pathlib.Path, include_dirs: list[pathlib.Path],
               ext48: bool = False, allow_vfp: bool = False, extra_defines: list[str] | None = None) -> dict:
    obj = ROOT / "build" / "s5p3" / (out_s5p.stem + ".o")
    obj.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        "clang", "--target=armv7-none-eabi", "-mcpu=cortex-a7", "-mthumb",
        "-mno-movt", "-mfpu=none", "-mfloat-abi=soft", "-fno-vectorize", "-fno-slp-vectorize",
        "-Os", "-ffreestanding", "-fno-builtin", "-fno-stack-protector", "-fno-exceptions",
        "-fdata-sections", "-ffunction-sections", "-fno-optimize-sibling-calls",
        "-Wall", "-Wextra", "-Wno-unused-function",
    ]
    for d in include_dirs:
        cmd.extend(["-I", str(d)])
    for df in (extra_defines or []):
        cmd.extend(["-D", df])
    cmd.extend(["-c", str(src_c), "-o", str(obj)])
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"Compile failed for {src_c}:\n{r.stderr}")

    payload, entry_off, bss_size, relocs = link_elf32_s5p3(obj, allow_vfp=allow_vfp)
    reloc_bytes = struct.pack(f"<{len(relocs)}I", *relocs) if relocs else b""
    crc = zlib.crc32(payload + reloc_bytes) & 0xFFFFFFFF
    flags = 0  # PR#141 compatibility: S5VR magic at +0x20 identifies 48B header while flags stays 0
    hdr = struct.pack("<8I", S5P3_MAGIC, S5P3_ABI_MAJOR, entry_off, len(payload), bss_size, len(relocs), crc, flags)
    if ext48:
        ver = s5_version.compute_versions()
        hdr += struct.pack("<4I", S5VR_MAGIC, ver["base_version"], ver["core_version"], 0)
    out_s5p.parent.mkdir(parents=True, exist_ok=True)
    out_s5p.write_bytes(hdr + payload + reloc_bytes)
    return {
        "file": out_s5p.name,
        "bytes": len(hdr) + len(payload) + len(reloc_bytes),
        "payload": len(payload),
        "bss": bss_size,
        "relocs": len(relocs),
        "entry_off": hex(entry_off),
        "crc32": f"0x{crc:08X}",
    }


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("src", type=pathlib.Path)
    ap.add_argument("-o", "--out", type=pathlib.Path, required=True)
    ap.add_argument("-I", "--include", action="append", default=[])
    ap.add_argument("-D", "--define", action="append", default=[])
    ap.add_argument("--ext48", action="store_true")
    ap.add_argument("--allow-vfp", action="store_true")
    args = ap.parse_args()
    incs = [pathlib.Path(x) for x in args.include] + [ROOT / "mod", ROOT / "loader"]
    info = build_s5p3(args.src, args.out, incs, ext48=args.ext48, allow_vfp=args.allow_vfp, extra_defines=args.define)
    print(f"[build_s5p3] {info}")


if __name__ == "__main__":
    main()
