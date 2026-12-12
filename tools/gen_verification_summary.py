#!/usr/bin/env python3
"""Aggregate all v1.1.0 offline verification reports and dist artifact hashes into
reports/verification_summary.json. Also sanitizes any absolute repo prefix inside
boot_integrity_*.json reports."""

from __future__ import annotations

import hashlib
import json
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
REPORTS_DIR = REPO_ROOT / "reports"
DIST_DIR = REPO_ROOT / "dist"


def sanitize_report_paths() -> None:
    root_prefix = str(REPO_ROOT) + "/"
    for name in ("boot_integrity_stock_ecdsa.json", "boot_integrity_permanent_ecdsa.json"):
        p = REPORTS_DIR / name
        if p.exists():
            txt = p.read_text(encoding="utf-8").replace(root_prefix, "")
            p.write_text(txt, encoding="utf-8")


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def load_json(name: str) -> dict:
    return json.loads((REPORTS_DIR / name).read_text(encoding="utf-8"))


def main() -> None:
    sanitize_report_paths()

    static = load_json("static_audit.json")
    bi_stock = load_json("boot_integrity_stock_ecdsa.json")
    bi_perm = load_json("boot_integrity_permanent_ecdsa.json")
    v110_qemu = load_json("v110_full_qemu_report.json")

    artifact_paths = [
        "S5___V30.bin",
        "S5___V30_stock_ecdsa.bin",
        "S5_MOD.BIN",
        "S5_MODS/S5_VID.S5P",
        "S5_MODS/S5_AF.S5P",
        "S5_MODS/S5_PHOTO.S5P",
        "S5_MODS/S5_COLOR.S5P",
        "S5_MODS/S5_LIVE.S5P",
        "S5_MODS/S5_FLASH.S5P",
        "S5_MODS/S5_MON.S5P",
        "S5_MODS/S5_SYS.S5P",
    ]
    artifacts = {}
    for rel in artifact_paths:
        fp = DIST_DIR / rel
        if fp.exists():
            artifacts[rel] = {
                "size_bytes": fp.stat().st_size,
                "sha256": sha256_file(fp),
            }

    summary = {
        "version": "1.1.0",
        "target_hardware": "Panasonic Lumix DC-S5 (MC801 / FW V2.90)",
        "architecture": "Mode-A Thin Resident Base (ABI v4 + S5BV Probe) + Core S5_MOD.BIN + 8 Independent S5_MODS/*.S5P Plugins (Default ALL-OFF)",
        "hardware_tested": False,
        "artifacts": artifacts,
        "suites": {
            "static_guards": {
                "passed": bool(static["guards_all_passed"] and static["caves_all_passed"]),
                "guards": f"{static['guards_passed']}/{static['guards_count']}",
                "caves": f"{static['caves_passed']}/{static['caves_count']}",
            },
            "boot_integrity_stock_ecdsa": {
                "status": bi_stock["status"],
                "loaders_passed": sum(1 for x in bi_stock["loaders"] if x["passed"]),
                "loaders_total": len(bi_stock["loaders"]),
                "program_regions_passed": sum(1 for x in bi_stock["program_regions"] if x["passed"]),
                "program_regions_official": sum(1 for x in bi_stock["program_regions"] if x["matches_official"]),
                "program_regions_total": len(bi_stock["program_regions"]),
            },
            "boot_integrity_permanent_ecdsa": {
                "status": bi_perm["status"],
                "loaders_passed": sum(1 for x in bi_perm["loaders"] if x["passed"]),
                "loaders_total": len(bi_perm["loaders"]),
                "program_regions_passed": sum(1 for x in bi_perm["program_regions"] if x["passed"]),
                "program_regions_official": sum(1 for x in bi_perm["program_regions"] if x["matches_official"]),
                "program_regions_total": len(bi_perm["program_regions"]),
            },
            "v110_full_qemu": {
                "passed": bool(v110_qemu["all_passed"]),
                "passed_count": v110_qemu["passed"],
                "total": v110_qemu["total"],
                "hardware_tested": False,
            },
        },
        "all_passed": False,
    }
    summary["all_passed"] = all(
        (s.get("passed", False) if "passed" in s else s.get("status") == "PASS")
        for s in summary["suites"].values()
    )

    out = REPORTS_DIR / "verification_summary.json"
    out.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(f"Wrote {out.relative_to(REPO_ROOT)}: all_passed={summary['all_passed']}")


if __name__ == "__main__":
    main()
