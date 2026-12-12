#!/usr/bin/env python3
"""Build optional CPU3 Linux NET base firmware (S5___V30_NET.bin & S5___V30_NET_stock_ecdsa.bin).

Compiles linux/s5netd.c + linux/s5_sae.c, injects them with linux/S99-s5netd (and optional
hostapd_sae) into an exact-audited LZO SquashFS 4.0 repack of official [30] rootfs1,
cross-audits s5_sae.ko against official 29_zimage.bin and wlan_gen3.ko, and packs via
pack_firmware.py --include-rootfs1 with full Boot Integrity verification.

Note: Default safe bases (S5___V30.bin / S5___V30_stock_ecdsa.bin) NEVER modify 30_rootfs1.
"""

from __future__ import annotations

import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "tools"))

from pack_firmware import DEFAULT_OFFICIAL_BIN, DEFAULT_TOOL, OFFICIAL_SHA256, parse_entry, run_aes5, sha256  # noqa: E402
from verify_s5_sae import check_hostapd_sae, check_s5_sae_ko, resolve_arm_tool  # noqa: E402

ROOTFS1_EXACT_SIZE = 3 * 1024 * 1024  # 3,145,728 B


def compile_s5netd(arm_bin: Path | None, out_elf: Path) -> bytes:
    gcc = resolve_arm_tool(arm_bin, "arm-none-eabi-gcc")
    strip = resolve_arm_tool(arm_bin, "arm-none-eabi-strip")
    src = REPO_ROOT / "linux" / "s5netd.c"
    cmd = [
        gcc,
        "-mcpu=cortex-a7+nofp", "-marm", "-mfloat-abi=soft",
        "-ffreestanding", "-fno-builtin", "-fno-stack-protector",
        "-Os", "-Wall", "-Wextra", "-Werror",
        "-I", str(REPO_ROOT / "mod"),
        "-nostdlib", "-static",
        "-Wl,-e,_start",
        "-Wl,-Ttext=0x00010000",
        "-Wl,--gc-sections",
        "-Wl,--build-id=none",
        "-Wl,-z,max-page-size=0x1000",
        "-Wl,--no-warn-rwx-segments",
        str(src), "-o", str(out_elf),
    ]
    subprocess.run(cmd, check=True)
    subprocess.run([strip, str(out_elf)], check=True)
    raw = out_elf.read_bytes()
    assert raw[:4] == b"\x7fELF"
    e_flags = struct.unpack_from("<I", raw, 36)[0]
    assert e_flags == 0x05000200, f"Unexpected ARM ELF e_flags=0x{e_flags:08X}"
    print(f"[PASS] Compiled s5netd: {len(raw):,} B (e_flags=0x{e_flags:08X})")
    return raw


def compile_s5_sae_ko(arm_bin: Path | None, out_ko: Path) -> bytes:
    gcc = resolve_arm_tool(arm_bin, "arm-none-eabi-gcc")
    nm = resolve_arm_tool(arm_bin, "arm-none-eabi-nm")
    src = REPO_ROOT / "linux" / "s5_sae.c"
    cmd = [
        gcc,
        "-march=armv7-a", "-marm", "-mfloat-abi=soft",
        "-fno-pic", "-fno-stack-protector", "-fno-common",
        "-ffreestanding", "-mword-relocations",
        "-Os", "-Wall", "-Wextra", "-Werror",
        "-c", str(src), "-o", str(out_ko),
    ]
    subprocess.run(cmd, check=True)
    raw = out_ko.read_bytes()
    assert raw[:4] == b"\x7fELF"
    assert b"vermagic=3.18.18 SMP mod_unload ARMv7 \x00" in raw
    assert b"license=GPL\x00" in raw
    undef = sorted(
        line.split()[-1]
        for line in subprocess.check_output([nm, "-u", str(out_ko)], text=True).splitlines()
        if line.strip()
    )
    assert undef == ["kallsyms_lookup_name", "printk"], f"Unexpected s5_sae.ko imports: {undef}"
    print(f"[PASS] Compiled s5_sae.ko: {len(raw):,} B (imports={undef})")
    return raw


def _mode_str_to_oct(mode_s: str) -> str:
    val = 0
    for idx, ch in enumerate(mode_s[1:10]):
        bit = 1 << (8 - idx)
        if ch in ("r", "w", "x", "s", "t"):
            val |= bit
    if mode_s[3] in ("s", "S"):
        val |= 0o4000
    if mode_s[6] in ("s", "S"):
        val |= 0o2000
    if mode_s[9] in ("t", "T"):
        val |= 0o1000
    return oct(val)[2:].zfill(4)


def parse_unsquashfs_lln(txt: str) -> dict[str, str]:
    out: dict[str, str] = {}
    for line in txt.splitlines():
        if not line or line.startswith("Parallel"):
            continue
        parts = line.split()
        if len(parts) < 6:
            continue
        mode, owner = parts[0], parts[1]
        if mode[0] in ("c", "b"):
            out[parts[6]] = f"{mode} {owner} {parts[2]}{parts[3]}"
        else:
            extra = " ".join(parts[6:]) if len(parts) > 6 else ""
            out[parts[5]] = f"{mode} {owner} {extra}".strip()
    return out


def repack_rootfs1_audited(
    stock_rfs1: Path,
    s5netd_bin: Path,
    init_script: Path,
    s5_sae_ko: Path,
    hostapd_sae_bin: Path | None,
    out_rfs1: Path,
) -> Path:
    """Repack official 30_rootfs1.bin without requiring root mknod (uses mksquashfs -pf)."""
    unsquashfs = shutil.which("unsquashfs")
    mksquashfs = shutil.which("mksquashfs")
    if not unsquashfs or not mksquashfs:
        raise RuntimeError("Missing unsquashfs/mksquashfs (install squashfs-tools via brew/apt)")

    ll_num = subprocess.check_output([unsquashfs, "-lln", str(stock_rfs1)], text=True)

    with tempfile.TemporaryDirectory(prefix="s5-rfs1-repack-") as td:
        tdp = Path(td)
        root = tdp / "root"
        # Non-root macOS/sandbox cannot mknod /dev/*; we recreate all /dev/* & symlinks via -pf
        subprocess.run([unsquashfs, "-ignore-errors", "-d", str(root), str(stock_rfs1)],
                       capture_output=True, text=True, check=False)

        pf_lines: list[str] = []
        for line in ll_num.splitlines():
            if not line or line.startswith("Parallel"):
                continue
            parts = line.split()
            if len(parts) < 6:
                continue
            mode_s, owner = parts[0], parts[1]
            uid, gid = owner.split("/")
            mo = _mode_str_to_oct(mode_s)
            t = mode_s[0]
            raw_p = parts[6] if t in ("c", "b") else parts[5]
            if raw_p == "squashfs-root":
                continue
            rel_p = raw_p.removeprefix("squashfs-root/")
            if t in ("c", "b"):
                maj = parts[2].rstrip(",")
                min_n = parts[3]
                pf_lines.append(f"{rel_p} {t} {mo} {uid} {gid} {maj} {min_n}")
            elif t == "l":
                tgt = line.split(" -> ", 1)[1]
                (root / rel_p).unlink(missing_ok=True)
                pf_lines.append(f"{rel_p} s {mo} {uid} {gid} {tgt}")
            elif t in ("d", "-"):
                pf_lines.append(f"{rel_p} m {mo} {uid} {gid}")

        # Install ONLY our new files (+3 or +4) with strict 0:0 ownership and permissions
        (root / "usr" / "pvc" / "bin" / "s5netd").write_bytes(s5netd_bin.read_bytes())
        pf_lines.append("usr/pvc/bin/s5netd m 0755 0 0")

        (root / "usr" / "pvc" / "bin" / "s5_sae.ko").write_bytes(s5_sae_ko.read_bytes())
        pf_lines.append("usr/pvc/bin/s5_sae.ko m 0644 0 0")

        init_bytes = init_script.read_bytes().replace(b"\r\n", b"\n")
        (root / "etc" / "init.d" / "S99-s5netd").write_bytes(init_bytes)
        pf_lines.append("etc/init.d/S99-s5netd m 0755 0 0")

        expected_added = [
            "squashfs-root/etc/init.d/S99-s5netd",
            "squashfs-root/usr/pvc/bin/s5_sae.ko",
            "squashfs-root/usr/pvc/bin/s5netd",
        ]
        if hostapd_sae_bin is not None:
            (root / "usr" / "pvc" / "bin" / "hostapd_sae").write_bytes(hostapd_sae_bin.read_bytes())
            pf_lines.append("usr/pvc/bin/hostapd_sae m 0755 0 0")
            expected_added.append("squashfs-root/usr/pvc/bin/hostapd_sae")
            expected_added.sort()

        pf = tdp / "rootfs1.pf"
        pf.write_text("\n".join(pf_lines) + "\n", encoding="utf-8")

        out_sqfs = tdp / "new.sqfs"
        subprocess.run([
            mksquashfs, str(root), str(out_sqfs),
            "-comp", "lzo", "-b", "131072", "-noI", "-no-xattrs", "-noappend",
            "-root-uid", "0", "-root-gid", "0", "-root-mode", "0755",
            "-pf", str(pf),
        ], check=True, stdout=subprocess.DEVNULL)

        raw_sqfs = out_sqfs.read_bytes()
        assert raw_sqfs[:4] == b"hsqs", "Repacked rootfs1 missing SquashFS 'hsqs' magic!"
        assert len(raw_sqfs) <= ROOTFS1_EXACT_SIZE - 4096, (
            f"Repacked rootfs1 too large: {len(raw_sqfs)} > {ROOTFS1_EXACT_SIZE - 4096}"
        )

        ll_after = subprocess.check_output([unsquashfs, "-lln", str(out_sqfs)], text=True)
        before_map = parse_unsquashfs_lln(ll_num)
        after_map = parse_unsquashfs_lln(ll_after)

        missing = sorted(set(before_map) - set(after_map))
        added = sorted(set(after_map) - set(before_map))
        changed = sorted(k for k in (set(before_map) & set(after_map)) if before_map[k] != after_map[k])

        assert not missing, f"Repacked rootfs1 lost entries: {missing[:10]}"
        assert not changed, f"Repacked rootfs1 altered existing entries: {changed[:10]}"
        assert added == expected_added, f"Unexpected added entries: {added} != {expected_added}"

        for dev in ("squashfs-root/dev/icc2", "squashfs-root/dev/icsm", "squashfs-root/dev/mem", "squashfs-root/dev/wmtWifi"):
            assert dev in after_map and after_map[dev].startswith("c"), f"Missing char device node {dev}!"

        wlan_ko = root / "lib" / "modules" / "wlan_gen3.ko"
        if not wlan_ko.is_file():
            cands = list(root.rglob("wlan_gen3.ko"))
            wlan_ko = cands[0] if cands else wlan_ko
        extracted_wlan = out_rfs1.parent / "stock_wlan_gen3.ko"
        if wlan_ko.is_file():
            extracted_wlan.write_bytes(wlan_ko.read_bytes())

        padded = raw_sqfs + b"\xff" * (ROOTFS1_EXACT_SIZE - len(raw_sqfs))
        out_rfs1.parent.mkdir(parents=True, exist_ok=True)
        out_rfs1.write_bytes(padded)
        print(
            f"[PASS] Audited 30_rootfs1.bin: {len(raw_sqfs):,}/{ROOTFS1_EXACT_SIZE:,} B "
            f"(free={ROOTFS1_EXACT_SIZE - len(raw_sqfs):,} B), +{len(expected_added)} files, 0 existing mutated"
        )
        return extracted_wlan


def extract_wlan_ko_from_rootfs2(stock_rfs2: Path, out_ko: Path) -> Path:
    if out_ko.is_file():
        return out_ko
    unsquashfs = shutil.which("unsquashfs")
    if not unsquashfs:
        return out_ko
    with tempfile.TemporaryDirectory(prefix="s5-rfs2-wlan-") as td:
        root2 = Path(td) / "rfs2"
        subprocess.run(
            [
                unsquashfs,
                "-ignore-errors",
                "-d",
                str(root2),
                str(stock_rfs2),
                "lib/modules/3.18.18/extra/wlan/gen3/wlan_gen3.ko",
            ],
            capture_output=True,
            text=True,
            check=False,
        )
        cands = list(root2.rglob("wlan_gen3.ko"))
        if cands:
            out_ko.parent.mkdir(parents=True, exist_ok=True)
            out_ko.write_bytes(cands[0].read_bytes())
    return out_ko


def unpack_official_part(official_bin: Path, idx: int, out_path: Path) -> Path:
    official = official_bin.read_bytes()
    assert sha256(official) == OFFICIAL_SHA256, "Official S5___V29.bin SHA-256 mismatch!"
    rec = parse_entry(official, idx)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    if out_path.is_file() and sha256(out_path.read_bytes()) == rec["sha256"]:
        return out_path
    out_path.unlink(missing_ok=True)
    if rec["encoding"] == 3:
        run_aes5(DEFAULT_TOOL, official_bin, out_path, rec["iv"], rec["offset"], rec["size"], encrypt=False)
    else:
        out_path.write_bytes(official[rec["offset"]:rec["offset"] + rec["size"]])
    assert sha256(out_path.read_bytes()) == rec["sha256"], f"Decrypted component {idx} SHA-256 mismatch!"
    return out_path


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--official-bin", type=Path, default=DEFAULT_OFFICIAL_BIN)
    ap.add_argument("--build-dir", type=Path, default=REPO_ROOT / "build")
    ap.add_argument("--dist-dir", type=Path, default=REPO_ROOT / "dist")
    ap.add_argument("--arm-bin", type=Path, default=None)
    ap.add_argument("--hostapd-sae", type=Path, default=None)
    ap.add_argument("--skip-pack", action="store_true")
    args = ap.parse_args()

    net_dir = args.build_dir / "net"
    net_dir.mkdir(parents=True, exist_ok=True)

    s5netd_elf = net_dir / "s5netd"
    s5_sae_ko = net_dir / "s5_sae.ko"
    compile_s5netd(args.arm_bin, s5netd_elf)
    compile_s5_sae_ko(args.arm_bin, s5_sae_ko)

    hapd = args.hostapd_sae
    if hapd is None:
        env_h = os.environ.get("S5_HOSTAPD_SAE", "").strip()
        if env_h:
            hapd = Path(env_h)
        elif (net_dir / "hostapd_sae").is_file():
            hapd = net_dir / "hostapd_sae"

    stock_zimage = unpack_official_part(args.official_bin, 29, net_dir / "stock_29_zimage.bin")
    stock_rfs1 = unpack_official_part(args.official_bin, 30, net_dir / "stock_30_rootfs1.bin")
    stock_rfs2 = unpack_official_part(args.official_bin, 31, net_dir / "stock_31_rootfs2.bin")

    new_rfs1 = net_dir / "30_rootfs1.bin"
    stock_wlan_ko = repack_rootfs1_audited(
        stock_rfs1, s5netd_elf, REPO_ROOT / "linux" / "S99-s5netd",
        s5_sae_ko, hapd, new_rfs1,
    )
    if not stock_wlan_ko.is_file():
        stock_wlan_ko = extract_wlan_ko_from_rootfs2(stock_rfs2, net_dir / "stock_wlan_gen3.ko")

    check_s5_sae_ko(
        s5_sae_ko, args.arm_bin, stock_zimage,
        stock_wlan_ko if stock_wlan_ko.is_file() else None,
        strict=True,
    )
    check_hostapd_sae(args.arm_bin, hapd)

    if args.skip_pack:
        return

    variants = [
        ("stock_ecdsa", False, "S5___V30_NET_stock_ecdsa.bin"),
        ("permanent_ecdsa", True, "S5___V30_NET.bin"),
    ]
    for label, perm_ecdsa, bin_name in variants:
        v_dir = args.build_dir / label
        if not (v_dir / "03_program.bin").is_file():
            raise FileNotFoundError(f"Missing {v_dir / '03_program.bin'}; run tools/build_all.py first")
        net_v_dir = net_dir / label
        net_v_dir.mkdir(parents=True, exist_ok=True)
        for fname in ("03_program.bin", "07_postboot3.bin", "20_osdover.bin"):
            shutil.copy2(v_dir / fname, net_v_dir / fname)
        if (v_dir / "19_music.bin").is_file():
            shutil.copy2(v_dir / "19_music.bin", net_v_dir / "19_music.bin")
        shutil.copy2(new_rfs1, net_v_dir / "30_rootfs1.bin")

        out_bin = args.dist_dir / bin_name
        cmd = [
            sys.executable, str(REPO_ROOT / "tools" / "pack_firmware.py"),
            "--official-bin", str(args.official_bin),
            "--patch-dir", str(net_v_dir),
            "--out-bin", str(out_bin),
            "--include-rootfs1",
        ]
        if perm_ecdsa:
            cmd.append("--permanent-ecdsa")
        subprocess.run(cmd, check=True)


if __name__ == "__main__":
    main()
