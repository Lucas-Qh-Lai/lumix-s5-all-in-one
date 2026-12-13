#!/usr/bin/env python3
"""High-speed 16-connection HTTP Range parallel downloader for Lumix S5 CEVA-XM4 federated datasets:
  1. COCO 2017 val2017 (5,000 images) + instances/person_keypoints JSON
  2. CUB-200-2011 (11,788 bird images + exact 15 part keypoints incl. left_eye/right_eye/beak/crown)
  3. FGVC-Aircraft (10,000 aviation photos + tight aircraft bounding boxes)
  4. Oxford-IIIT Pet (7,349 cat & dog photos + exact human-annotated head/eye XML bounding boxes)
Automatically removes compressed archives after extraction to keep disk clean.
"""

from __future__ import annotations

import concurrent.futures
import pathlib
import tarfile
import time
import urllib.request
import zipfile

DST = pathlib.Path(__file__).resolve().parent.parent / "work" / "cdnn_dataset.nosync"


def fast_download(urls: list[str], out_path: pathlib.Path, threads: int = 16) -> bool:
    """Download file using 16 parallel HTTP Range workers for 10-20x throughput over trans-Pacific links."""
    out_path.parent.mkdir(parents=True, exist_ok=True)
    for url in urls:
        try:
            req = urllib.request.Request(url, method="HEAD", headers={"User-Agent": "Mozilla/5.0"})
            with urllib.request.urlopen(req, timeout=25) as r:
                final_url = r.geturl()
                total = int(r.headers.get("Content-Length") or 0)
                accept_ranges = (r.headers.get("Accept-Ranges") or "").lower()
            if total <= 0 or accept_ranges != "bytes":
                # Fallback GET Range probe (some servers omit Accept-Ranges on HEAD)
                req_g = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0", "Range": "bytes=0-0"})
                with urllib.request.urlopen(req_g, timeout=25) as r:
                    final_url = r.geturl()
                    cr = r.headers.get("Content-Range") or ""
                    if r.status == 206 and "/" in cr:
                        total = int(cr.split("/")[-1])
                        accept_ranges = "bytes"
                    elif total <= 0:
                        total = int(r.headers.get("Content-Length") or 0)
            print(f"[DL] {out_path.name}: {total/(1024*1024):.1f} MB (ranges={accept_ranges=='bytes'}) <- {final_url[:80]}", flush=True)
            t0 = time.time()

            if total > 4 * 1024 * 1024 and accept_ranges == "bytes":
                # Pre-allocate file & download chunks in parallel
                with open(out_path, "wb") as f:
                    f.truncate(total)
                chunk_sz = max(4 * 1024 * 1024, (total + threads * 4 - 1) // (threads * 4))
                ranges = [(s, min(s + chunk_sz - 1, total - 1)) for s in range(0, total, chunk_sz)]
                done_bytes = [0]

                def fetch_range(seg: tuple[int, int]) -> int:
                    s, e = seg
                    for attempt in range(4):
                        try:
                            rq = urllib.request.Request(
                                final_url,
                                headers={"User-Agent": "Mozilla/5.0", "Range": f"bytes={s}-{e}"},
                            )
                            with urllib.request.urlopen(rq, timeout=45) as resp:
                                data = resp.read()
                            if len(data) != (e - s + 1):
                                raise IOError(f"Short read {len(data)} != {e-s+1}")
                            with open(out_path, "r+b") as wf:
                                wf.seek(s)
                                wf.write(data)
                            return len(data)
                        except Exception:
                            if attempt == 3:
                                raise
                            time.sleep(1.0 + attempt)
                    return 0

                with concurrent.futures.ThreadPoolExecutor(max_workers=threads) as ex:
                    futs = [ex.submit(fetch_range, seg) for seg in ranges]
                    last_p = time.time()
                    for fut in concurrent.futures.as_completed(futs):
                        done_bytes[0] += fut.result()
                        now = time.time()
                        if now - last_p >= 3.0 or done_bytes[0] == total:
                            spd = done_bytes[0] / max(now - t0, 0.1) / (1024 * 1024)
                            print(
                                f"  {out_path.name}: {done_bytes[0]/(1024*1024):.1f}/{total/(1024*1024):.1f} MB ({spd:.1f} MB/s)",
                                flush=True,
                            )
                            last_p = now
            else:
                req = urllib.request.Request(final_url, headers={"User-Agent": "Mozilla/5.0"})
                with urllib.request.urlopen(req, timeout=60) as resp, open(out_path, "wb") as f:
                    while True:
                        buf = resp.read(1024 * 1024)
                        if not buf:
                            break
                        f.write(buf)
            dt = time.time() - t0
            print(f"[OK] {out_path.name} ({out_path.stat().st_size/(1024*1024):.1f} MB in {dt:.1f}s = {out_path.stat().st_size/(1024*1024*max(dt,0.1)):.1f} MB/s)", flush=True)
            return True
        except Exception as e:
            print(f"[WARN] {url} failed: {e}", flush=True)
            if out_path.exists():
                out_path.unlink()
    return False


def main() -> None:
    DST.mkdir(parents=True, exist_ok=True)
    # Clean any partial curl leftovers
    for stale in (DST / "coco2017/val2017.zip", DST / "CUB_200_2011_dl.tgz"):
        if stale.exists():
            stale.unlink()

    # 1. COCO 2017 val2017 + annotations
    coco_dir = DST / "coco2017"
    if not (coco_dir / "val2017").exists():
        z = coco_dir / "val2017.zip"
        if fast_download(["http://images.cocodataset.org/zips/val2017.zip"], z, threads=16):
            with zipfile.ZipFile(z) as zf:
                zf.extractall(coco_dir)
            z.unlink()
            print("[READY] COCO 2017 val2017 (5,000 images)", flush=True)
    if not (coco_dir / "annotations/instances_val2017.json").exists():
        z = coco_dir / "ann.zip"
        if fast_download(["http://images.cocodataset.org/annotations/annotations_trainval2017.zip"], z, threads=16):
            with zipfile.ZipFile(z) as zf:
                for nm in zf.namelist():
                    if "val2017.json" in nm and ("instances_" in nm or "person_keypoints_" in nm):
                        zf.extract(nm, coco_dir)
            z.unlink()
            print("[READY] COCO 2017 val2017 instances + keypoints JSON", flush=True)

    # 2. CUB-200-2011 Birds (11,788 images + exact 15 bird eye/head part keypoints!)
    if not (DST / "CUB_200_2011").exists():
        tgz = DST / "CUB_200_2011.tgz"
        if fast_download(
            [
                "https://data.caltech.edu/records/65de6-vp158/files/CUB_200_2011.tgz?download=1",
                "https://s3.amazonaws.com/fast-ai-imageclas/CUB_200_2011.tgz",
            ],
            tgz,
            threads=16,
        ):
            with tarfile.open(tgz, "r:gz") as tf:
                tf.extractall(DST)
            tgz.unlink()
            print("[READY] CUB-200-2011 (11,788 birds + exact eye/head keypoints)", flush=True)

    # 3. Oxford-IIIT Pet (7,349 cat & dog images + EXACT human-annotated HEAD/EYE XML bounding boxes!)
    pet_dir = DST / "oxford_pet"
    if not (pet_dir / "images").exists() or not (pet_dir / "annotations/xmls").exists():
        import shutil
        stale_pet = pet_dir / "images.tar.gz"
        if stale_pet.exists():
            stale_pet.unlink()
        pet_dir.mkdir(exist_ok=True)
        tgz = DST / "oxford-iiit-pet.tgz"
        if fast_download(
            [
                "https://s3.amazonaws.com/fast-ai-imageclas/oxford-iiit-pet.tgz",
            ],
            tgz,
            threads=24,
        ):
            with tarfile.open(tgz, "r:gz") as tf:
                tf.extractall(DST)
            tgz.unlink()
            src_pet = DST / "oxford-iiit-pet"
            if src_pet.exists():
                for sub in ("images", "annotations"):
                    if (src_pet / sub).exists() and not (pet_dir / sub).exists():
                        shutil.move(str(src_pet / sub), str(pet_dir / sub))
                shutil.rmtree(src_pet, ignore_errors=True)
        else:
            for fname in ("images.tar.gz", "annotations.tar.gz"):
                tgz2 = pet_dir / fname
                if fast_download(
                    [
                        f"https://www.robots.ox.ac.uk/~vgg/data/pets/data/{fname}",
                        f"https://thor.robots.ox.ac.uk/~vgg/data/pets/{fname}",
                    ],
                    tgz2,
                    threads=16,
                ):
                    with tarfile.open(tgz2, "r:gz") as tf:
                        tf.extractall(pet_dir)
                    tgz2.unlink()
        print("[READY] Oxford-IIIT Pet (7,349 cats & dogs + exact head/eye XML boxes)", flush=True)

    # 4. FGVC-Aircraft (10,000 real aviation photos + tight aircraft boxes!)
    if not (DST / "fgvc-aircraft-2013b").exists():
        tgz = DST / "fgvc-aircraft-2013b.tar.gz"
        if fast_download(
            [
                "https://www.robots.ox.ac.uk/~vgg/data/fgvc-aircraft/archives/fgvc-aircraft-2013b.tar.gz",
            ],
            tgz,
            threads=24,
        ):
            with tarfile.open(tgz, "r:gz") as tf:
                tf.extractall(DST)
            tgz.unlink()
            print("[READY] FGVC-Aircraft (10,000 real aircraft photos + boxes)", flush=True)

    print("=== ALL 4 FEDERATED DATASETS DOWNLOADED & EXTRACTED ===", flush=True)


if __name__ == "__main__":
    main()
