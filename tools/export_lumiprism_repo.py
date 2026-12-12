#!/usr/bin/env python3
"""Export `desktop-app/` into a clean, self-contained, ready-to-push standalone Git repository
under `work/lumiprism-standalone-repo/` (strictly decoupled from official firmware binaries).

The exported repository pairs cleanly with `lumix-s5-all-in-one` per `RELEASE_CONTRACT.md`
and adjusts `electron-builder.yml` extraResources to point to local `resources/dist/`
(populated at release time or via bundled offline snapshots) + `resources/tools/s5svc.py`.
"""

from __future__ import annotations

import shutil
import subprocess
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
SRC_APP = REPO_ROOT / "desktop-app"
OUT_REPO = REPO_ROOT / "work" / "lumiprism-standalone-repo"

EXCLUDE_DIRS = {"node_modules", "dist", "dist-electron", "release", "release.nosync", ".git"}


def copy_tree(src: Path, dst: Path) -> None:
    dst.mkdir(parents=True, exist_ok=True)
    for item in src.iterdir():
        if item.name in EXCLUDE_DIRS or item.name == ".DS_Store":
            continue
        target = dst / item.name
        if item.is_dir():
            copy_tree(item, target)
        else:
            shutil.copy2(item, target)


def main() -> None:
    if OUT_REPO.exists():
        shutil.rmtree(OUT_REPO)

    copy_tree(SRC_APP, OUT_REPO)

    # Copy helper s5svc.py into standalone resources/tools/ so standalone builds never reach ../tools
    tools_dst = OUT_REPO / "resources" / "tools"
    tools_dst.mkdir(parents=True, exist_ok=True)
    shutil.copy2(REPO_ROOT / "tools" / "s5svc.py", tools_dst / "s5svc.py")

    # Copy SHA256SUMS.txt manifest (NOT official firmware blobs) into resources/dist/
    dist_dst = OUT_REPO / "resources" / "dist"
    dist_dst.mkdir(parents=True, exist_ok=True)
    sums = REPO_ROOT / "dist" / "SHA256SUMS.txt"
    if sums.exists():
        shutil.copy2(sums, dist_dst / "SHA256SUMS.txt")
    (dist_dst / ".gitkeep").write_text(
        "# Populate this directory with release artifacts from lumix-s5-all-in-one before packaging.\n",
        encoding="utf-8",
    )

    # Rewrite electron-builder.yml extraResources to self-contained paths
    eb_path = OUT_REPO / "electron-builder.yml"
    eb_txt = eb_path.read_text(encoding="utf-8")
    eb_txt = eb_txt.replace("from: ../dist", "from: resources/dist")
    eb_txt = eb_txt.replace("from: ../tools/s5svc.py", "from: resources/tools/s5svc.py")
    eb_path.write_text(eb_txt, encoding="utf-8")

    # Initialize clean standalone Git repo on branch `main` (local only, never pushed)
    subprocess.run(["git", "init", "-b", "main"], cwd=OUT_REPO, check=True, stdout=subprocess.DEVNULL)
    subprocess.run(["git", "add", "."], cwd=OUT_REPO, check=True)
    subprocess.run(
        ["git", "commit", "-m", "feat: initial standalone LumiPrism v1.1.0 companion repository"],
        cwd=OUT_REPO,
        check=True,
        stdout=subprocess.DEVNULL,
    )
    print(f"Exported clean standalone repo -> {OUT_REPO}")


if __name__ == "__main__":
    main()
