#!/usr/bin/env python3
"""Aggregate all offline verification reports and dist artifact hashes into reports/verification_summary.json.
Also sanitizes any absolute repo prefix inside boot_integrity_*.json reports."""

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
    video = load_json("video_qemu_report.json")
    cc = load_json("control_center_qemu_report.json")
    mbg = load_json("menu_bg_qemu_report.json")
    coex = load_json("coexistence_qemu_report.json")
    v2m = load_json("v2_modules_qemu_report.json")
    ttl = load_json("ttl_unicorn_report.json")
    fn2 = load_json("fn2_unicorn_report.json")

    artifacts = {}
    for fname in ("S5___V30.bin", "S5___V30_stock_ecdsa.bin", "S5_MOD.BIN", "MENU_BG.BIN"):
        fp = DIST_DIR / fname
        if fp.exists():
            artifacts[fname] = {
                "size_bytes": fp.stat().st_size,
                "sha256": sha256_file(fp),
            }

    summary = {
        "target_hardware": "Panasonic Lumix DC-S5 (MC801 / FW V2.9)",
        "architecture": "Mode-A Thin Resident Base + Full Runtime Hot-Loading (S5_MOD.BIN)",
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
            "video_qemu": {
                "passed": len(video["checks"]) == 5 and all(r.get("valid") == 1 for r in video["native_qid_results"]),
                "checks": len(video["checks"]),
                "native_qid_evaluations": len(video["native_qid_results"]),
                "hardware_tested": bool(video.get("hardware_tested", False)),
            },
            "control_center_qemu": {
                "passed": len(cc["checks"]) == 9,
                "checks": len(cc["checks"]),
                "hardware_tested": bool(cc.get("hardware_tested", False)),
            },
            "menu_bg_qemu": {
                "passed": len(mbg["checks"]) == 4,
                "checks": len(mbg["checks"]),
                "menu_bg_bytes": mbg["menu_bg_bytes"],
                "hardware_tested": bool(mbg.get("hardware_tested", False)),
            },
            "coexistence_qemu": {
                "passed": len(coex["checks"]) == 10,
                "checks": len(coex["checks"]),
                "hardware_tested": bool(coex.get("hardware_tested", False)),
            },
            "v2_modules_qemu": {
                "passed": len(v2m["checks"]) >= 8,
                "checks": len(v2m["checks"]),
                "hardware_tested": bool(v2m.get("hardware_tested", False)),
            },
            "ttl_flash120_unicorn": {
                "passed": ttl["summary"]["failed"] == 0,
                "passed_count": ttl["summary"]["passed"],
                "total": ttl["summary"]["total"],
            },
            "fn2_preview_unicorn": {
                "passed": fn2["summary"]["failed"] == 0,
                "passed_count": fn2["summary"]["passed"],
                "total": fn2["summary"]["total"],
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
