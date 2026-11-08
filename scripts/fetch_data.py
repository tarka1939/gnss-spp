#!/usr/bin/env python3
"""Download one station-day of RINEX 3 data (obs + GPS nav) from the BKG IGS archive.

Usage:
    python scripts/fetch_data.py                       # defaults: BOR100POL, 2026 DOY 288
    python scripts/fetch_data.py --station BOR100POL --year 2026 --doy 288

Output (not committed to git):
    data/<STATION>_<YYYY><DOY>/<STATION>_R_<YYYY><DOY>0000_01D_30S_MO.rnx   (Hatanaka-decompressed)
    data/<STATION>_<YYYY><DOY>/<STATION>_R_<YYYY><DOY>0000_01D_GN.rnx
    data/<STATION>_<YYYY><DOY>/SHA256SUMS
"""
import argparse
import gzip
import hashlib
import shutil
import sys
import urllib.request
from pathlib import Path

BKG = "https://igs.bkg.bund.de/root_ftp/IGS/obs"
DEFAULT_STATION = "BOR100POL"
DEFAULT_YEAR = 2026
DEFAULT_DOY = 288  # 2026-10-15


def download(url: str, dest: Path) -> None:
    if dest.exists():
        print(f"  cached: {dest.name}")
        return
    print(f"  GET {url}")
    with urllib.request.urlopen(url, timeout=120) as resp, open(dest, "wb") as out:
        shutil.copyfileobj(resp, out)


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    ap.add_argument("--station", default=DEFAULT_STATION, help="9-char RINEX 3 station id")
    ap.add_argument("--year", type=int, default=DEFAULT_YEAR)
    ap.add_argument("--doy", type=int, default=DEFAULT_DOY)
    ap.add_argument("--out", type=Path, default=Path("data"))
    args = ap.parse_args()

    try:
        import hatanaka
    except ImportError:
        print("Missing dependency: pip install -r requirements.txt", file=sys.stderr)
        return 1

    tag = f"{args.year}{args.doy:03d}"
    base = f"{args.station}_R_{tag}0000_01D"
    url_dir = f"{BKG}/{args.year}/{args.doy:03d}"
    outdir = args.out / f"{args.station}_{tag}"
    outdir.mkdir(parents=True, exist_ok=True)

    obs_rnx = outdir / f"{base}_30S_MO.rnx"
    nav_rnx = outdir / f"{base}_GN.rnx"

    if not obs_rnx.exists():
        crx_gz = outdir / f"{base}_30S_MO.crx.gz"
        download(f"{url_dir}/{crx_gz.name}", crx_gz)
        print("  Hatanaka decompression ->", obs_rnx.name)
        obs_rnx.write_bytes(hatanaka.decompress(crx_gz.read_bytes()))
        crx_gz.unlink()
    if not nav_rnx.exists():
        nav_gz = outdir / f"{base}_GN.rnx.gz"
        download(f"{url_dir}/{nav_gz.name}", nav_gz)
        with gzip.open(nav_gz, "rb") as src, open(nav_rnx, "wb") as dst:
            shutil.copyfileobj(src, dst)
        nav_gz.unlink()

    with open(outdir / "SHA256SUMS", "w") as f:
        for p in (obs_rnx, nav_rnx):
            digest = sha256(p)
            f.write(f"{digest}  {p.name}\n")
            print(f"  {digest}  {p.name}  ({p.stat().st_size / 1e6:.1f} MB)")
    print("done:", outdir)
    return 0


if __name__ == "__main__":
    sys.exit(main())
