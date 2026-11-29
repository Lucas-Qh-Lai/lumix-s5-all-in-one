#!/usr/bin/env python3
"""Decrypt components from official Panasonic DC-S5 V2.9 (MC801) S5___V29.bin."""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import subprocess
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
OFFICIAL_SHA256 = "b2ec4aeec209693b874df8dfdf11fc85b38fa4675b44ec554b7a167f430827e1"
OFFICIAL_SIZE = 90_238_464
KEY_HEX = "194364775255595d04e48de2b15e5c2c"
TABLE_BASE = 0x2EC
ENTRY_SIZE = 0x5C
DATA_BASE = 0x200

DEFAULT_OFFICIAL_BIN = REPO_ROOT / "work" / "official" / "S5___V29.bin"
DEFAULT_OUT_DIR = REPO_ROOT / "work" / "s5_v29_decrypted"
DEFAULT_TOOL = REPO_ROOT / "tools" / "panasonic-aes5"


def sha256(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def parse_entries(pkg: bytes) -> list[dict]:
    entries = []
    idx = 0
    while TABLE_BASE + (idx + 1) * ENTRY_SIZE <= len(pkg):
        o = TABLE_BASE + idx * ENTRY_SIZE
        raw_name = pkg[o:o + 12]
        if raw_name == b"\x00" * 12 or raw_name[0] == 0:
            break
        name = raw_name.split(b"\x00", 1)[0].decode("ascii", errors="replace")
        rel_off, size, unk, enc = struct.unpack_from("<IIII", pkg, o + 0x0C)
        entries.append({
            "index": idx,
            "name": name,
            "table_off": o,
            "offset": rel_off + DATA_BASE,
            "size": size,
            "unk": unk,
            "encoding": enc,
            "sha256": pkg[o + 0x1C:o + 0x3C].hex(),
            "iv": pkg[o + 0x3C:o + 0x4C].hex(),
        })
        idx += 1
        if idx >= 48:
            break
    return entries


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--official-bin", type=Path, default=DEFAULT_OFFICIAL_BIN)
    ap.add_argument("--out-dir", type=Path, default=DEFAULT_OUT_DIR)
    ap.add_argument("--aes-tool", type=Path, default=DEFAULT_TOOL)
    ap.add_argument("--all", action="store_true", help="Unpack all non-empty components")
    args = ap.parse_args()

    pkg = args.official_bin.read_bytes()
    if len(pkg) != OFFICIAL_SIZE or sha256(pkg) != OFFICIAL_SHA256:
        raise SystemExit(
            f"Official S5___V29.bin mismatch: size={len(pkg)} sha256={sha256(pkg)}"
        )

    args.out_dir.mkdir(parents=True, exist_ok=True)
    entries = parse_entries(pkg)
    target_indices = (
        {e["index"] for e in entries if e["size"] > 0}
        if args.all
        else {0, 1, 2, 3, 5, 7, 19, 20}
    )

    manifest = []
    for e in entries:
        idx = e["index"]
        if idx not in target_indices or e["size"] == 0:
            continue
        dst = args.out_dir / f"{idx:02d}_{e['name']}.bin"
        if e["encoding"] == 3:
            res = subprocess.run(
                [
                    str(args.aes_tool),
                    str(args.official_bin),
                    str(dst),
                    KEY_HEX,
                    e["iv"],
                    str(e["offset"]),
                    str(e["size"]),
                ],
                capture_output=True,
                text=True,
                check=False,
            )
            if res.returncode != 0:
                raise RuntimeError(f"AES5 decrypt failed for {dst.name}: {res.stderr}")
        else:
            dst.write_bytes(pkg[e["offset"]:e["offset"] + e["size"]])
        actual_sha = sha256(dst.read_bytes())
        if actual_sha != e["sha256"]:
            raise RuntimeError(f"SHA256 mismatch for {dst.name}: {actual_sha} != {e['sha256']}")
        manifest.append({
            "index": idx,
            "name": e["name"],
            "file": dst.name,
            "size": e["size"],
            "encoding": e["encoding"],
            "sha256": actual_sha,
        })
        print(f"OK [{idx:02d}] {dst.name:20s} {e['size']:10d} B  {actual_sha}")

    (args.out_dir / "manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )


if __name__ == "__main__":
    main()
