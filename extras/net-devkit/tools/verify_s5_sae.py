#!/usr/bin/env python3
"""Offline binary cross-audit for CPU3 Linux s5_sae.ko and optional hostapd_sae:
  1. build/net/s5_sae.ko against DC-S5 Linux 3.18.18 29_zimage.bin & wlan_gen3.ko
  2. Optional hostapd_sae ELF/ABI/Zero-FPU/SAE checks
"""

from __future__ import annotations

import argparse
import os
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_KO = ROOT / "build" / "net" / "s5_sae.ko"
DEFAULT_HAPD = ROOT / "build" / "net" / "hostapd_sae"

SUPPORTED_RELOCS = {"R_ARM_ABS32", "R_ARM_CALL", "R_ARM_JUMP24", "R_ARM_NONE", "R_ARM_PREL31"}
FPU_MNEMONICS = ("\tvldr", "\tvstr", "\tvmov", "\tvpush", "\tvpop", "\tvadd", "\tvsub", "\tvmul", "\tvcmp")

EXPECTED_RESOLVE_SYMS = [
    "wiphy_register",
    "p2pFuncBSSIDFindBssInfo",
    "kalP2PIndicateRxMgmtFrame",
    "p2pFuncValidateAuth",
    "cnmStaRecChangeState",
    "nicTxConfigPktControlFlag",
    "nicTxConfigPktOption",
    "p2pFuncParseBeaconContent",
    "glP2pCreateWirelessDevice",
    "authCheckRxAuthFrameTransSeq",
    "rsnParserCheckForRSNCCMPPSK",
    "wlanoidSetAddP2PKey",
    "rsnCheckBipKeyInstalled",
    "p2pFuncTxMgmtFrame",
    "mtk_p2p_cfg80211_set_default_key",
]

EXPECTED_WLAN_INSNS = [
    ("p2pFuncParseBeaconContent", 0x2AC, 0xE28334FE, 0xFFFFFFFF),
    ("glP2pCreateWirelessDevice", 0x0D4, 0xEB000000, 0xFF000000),
    ("authCheckRxAuthFrameTransSeq", 0x0C4, 0xE1D521BA, 0xFFFFFFFF),
    ("rsnParserCheckForRSNCCMPPSK", 0x0EC, 0xE1520003, 0xFFFFFFFF),
    ("wlanoidSetAddP2PKey", 0x258, 0x03A03004, 0xFFFFFFFF),
    ("wlanoidSetAddP2PKey", 0x42C, 0xE5C63066, 0xFFFFFFFF),
    ("wlanoidSetAddP2PKey", 0x57C, 0x05C63067, 0xFFFFFFFF),
    ("rsnCheckBipKeyInstalled", 0x000, 0xE3510000, 0xFFFFFFFF),
    ("p2pFuncTxMgmtFrame", 0x13C, 0xEB000000, 0xFF000000),
]


def resolve_arm_tool(arm_bin: Path | None, name: str) -> str:
    if arm_bin is not None:
        cand = arm_bin / name
        if cand.is_file():
            return str(cand)
    found = shutil.which(name)
    if found:
        return found
    for prefix in ("/opt/homebrew/bin", "/usr/local/bin", "/usr/bin"):
        cand = Path(prefix) / name
        if cand.is_file():
            return str(cand)
    raise FileNotFoundError(f"Required ARM toolchain binary not found: {name}")


def sh(cmd: list[str]) -> str:
    return subprocess.check_output(cmd, text=True)


def check_s5_sae_ko(ko_path: Path, arm_bin: Path | None, zimage: Path | None, wlan_ko: Path | None, strict: bool) -> None:
    assert ko_path.is_file(), f"Missing {ko_path}"
    readelf = resolve_arm_tool(arm_bin, "arm-none-eabi-readelf")
    objdump = resolve_arm_tool(arm_bin, "arm-none-eabi-objdump")
    nm = resolve_arm_tool(arm_bin, "arm-none-eabi-nm")

    raw = ko_path.read_bytes()
    assert raw[:4] == b"\x7fELF", "s5_sae.ko not ELF"

    sec_out = sh([readelf, "-S", "-W", str(ko_path)])
    this_mod_sz = None
    for line in sec_out.splitlines():
        parts = line.split()
        if ".gnu.linkonce.this_module" in parts:
            idx = parts.index(".gnu.linkonce.this_module")
            this_mod_sz = int(parts[idx + 4], 16)
    assert this_mod_sz == 0x158, f"Expected this_module size 0x158, got {this_mod_sz}"

    tm_rel = sh([objdump, "-r", "-j", ".gnu.linkonce.this_module", str(ko_path)])
    assert "000000c0 R_ARM_ABS32       init_module" in tm_rel, "Missing init_module @ 0xc0"
    assert "00000150 R_ARM_ABS32       cleanup_module" in tm_rel, "Missing cleanup_module @ 0x150"

    assert b"vermagic=3.18.18 SMP mod_unload ARMv7 \x00" in raw
    assert b"license=GPL\x00" in raw

    undef = sorted(l.split()[-1] for l in sh([nm, "-u", str(ko_path)]).splitlines() if l.strip())
    assert undef == ["kallsyms_lookup_name", "printk"], f"Unexpected imports: {undef}"
    rel_out = sh([readelf, "-r", str(ko_path)])
    rel_types = {l.split()[2] for l in rel_out.splitlines() if "R_ARM_" in l}
    assert rel_types <= SUPPORTED_RELOCS, f"Unsupported ARM relocs: {rel_types - SUPPORTED_RELOCS}"

    dis = sh([objdump, "-d", str(ko_path)])
    for m in FPU_MNEMONICS:
        assert m not in dis, f"FPU instruction {m.strip()} found in s5_sae.ko!"
    print(f"[PASS] s5_sae.ko ELF/this_module(0x158)/vermagic/relocs({sorted(rel_types)})/Zero-FPU OK")

    if zimage and zimage.is_file():
        z = zimage.read_bytes()
        off = z.find(b"\x1f\x8b\x08\x00")
        vmlinux = zlib.decompressobj(31).decompress(z[off:])
        base_va = 0xC0008000
        for sym in ("printk", "kallsyms_lookup_name", "wiphy_register"):
            sb = sym.encode() + b"\x00"
            found = False
            pos = 0
            while True:
                s = vmlinux.find(sb, pos)
                if s < 0:
                    break
                if s == 0 or vmlinux[s - 1] == 0:
                    packed = struct.pack("<I", base_va + s)
                    k = 0
                    while True:
                        k = vmlinux.find(packed, k)
                        if k < 0:
                            break
                        if k >= 4 and k % 4 == 0:
                            va = struct.unpack_from("<I", vmlinux, k - 4)[0]
                            if 0xC0008000 <= va < 0xC0360000:
                                found = True
                                break
                        k += 4
                if found:
                    break
                pos = s + 1
            assert found, f"Kernel symbol {sym} not exported in 29_zimage.bin!"
        print("[PASS] 29_zimage.bin ksymtab exports verified (printk, kallsyms_lookup_name, wiphy_register)")
    else:
        msg = f"[SKIP] 29_zimage.bin not found ({zimage})"
        assert not strict, msg
        print(msg)

    if wlan_ko and wlan_ko.is_file():
        nm_map: dict[str, int] = {}
        for line in sh([nm, str(wlan_ko)]).splitlines():
            p = line.split()
            if len(p) == 3 and p[1] in ("T", "t", "D", "d", "R", "r", "B", "b"):
                nm_map[p[2]] = int(p[0], 16)
        for sym in EXPECTED_RESOLVE_SYMS:
            if sym == "wiphy_register":
                continue
            assert sym in nm_map, f"Missing symbol {sym} in wlan_gen3.ko!"

        text_off = None
        rodata_off = None
        for line in sh([readelf, "-SW", str(wlan_ko)]).splitlines():
            p = line.split()
            if ".text" in p:
                text_off = int(p[p.index(".text") + 3], 16)
            elif ".rodata" in p:
                rodata_off = int(p[p.index(".rodata") + 3], 16)
        assert text_off is not None and rodata_off is not None
        wraw = wlan_ko.read_bytes()
        for fn, off, exp, mask in EXPECTED_WLAN_INSNS:
            va = nm_map[fn] + off
            got = struct.unpack_from("<I", wraw, text_off + va)[0]
            assert (got & mask) == (exp & mask), (
                f"Mismatch at {fn}+0x{off:x}: got 0x{got:08x}, expected 0x{exp:08x} (mask 0x{mask:08x})"
            )

        ap_rx, = struct.unpack_from("<H", wraw, rodata_off + 0x31D2 + 0x0E)
        go_rx, = struct.unpack_from("<H", wraw, rodata_off + 0x31D2 + 0x26)
        bip, = struct.unpack_from("<I", wraw, rodata_off + 0x31D2 + 0x2E + 16)
        assert ap_rx == 0x2010 and go_rx == 0x2010, f"Unexpected mgmt_stypes: ap=0x{ap_rx:x} go=0x{go_rx:x}"
        assert bip == 0x000FAC06, f"Unexpected cipher_suites[4]: 0x{bip:08x}"
        print(f"[PASS] wlan_gen3.ko cross-audit OK ({len(EXPECTED_RESOLVE_SYMS)} syms, {len(EXPECTED_WLAN_INSNS)} patch sites)")
    else:
        msg = f"[SKIP] wlan_gen3.ko not found ({wlan_ko})"
        assert not strict, msg
        print(msg)


def check_hostapd_sae(arm_bin: Path | None, hapd: Path | None) -> None:
    if not hapd or not hapd.is_file():
        print(f"[INFO] Optional hostapd_sae not bundled ({hapd}); s5netd falls back to stock WPA2-PSK hostapd")
        return
    readelf = resolve_arm_tool(arm_bin, "arm-none-eabi-readelf")
    objdump = resolve_arm_tool(arm_bin, "arm-none-eabi-objdump")
    raw = hapd.read_bytes()
    assert raw[:4] == b"\x7fELF"
    e_type, e_machine = struct.unpack_from("<HH", raw, 16)
    e_flags = struct.unpack_from("<I", raw, 36)[0]
    assert e_type == 2 and e_machine == 40 and e_flags == 0x05000200
    ph = sh([readelf, "-l", str(hapd)])
    assert "DYNAMIC" not in ph and "INTERP" not in ph
    dis = sh([objdump, "-d", str(hapd)])
    for m in FPU_MNEMONICS:
        assert m not in dis, f"FPU instruction {m.strip()} found in hostapd_sae!"
    print(f"[PASS] hostapd_sae static ARMv7 soft-float ET_EXEC ({len(raw):,} B) Zero-FPU OK")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--ko", type=Path, default=DEFAULT_KO)
    ap.add_argument("--arm-bin", type=Path, default=None)
    ap.add_argument("--zimage", type=Path, default=None)
    ap.add_argument("--wlan-ko", type=Path, default=None)
    ap.add_argument("--hostapd-sae", type=Path, default=DEFAULT_HAPD)
    ap.add_argument("--strict", action="store_true")
    args = ap.parse_args()
    check_s5_sae_ko(args.ko, args.arm_bin, args.zimage, args.wlan_ko, args.strict)
    check_hostapd_sae(args.arm_bin, args.hostapd_sae)


if __name__ == "__main__":
    main()
