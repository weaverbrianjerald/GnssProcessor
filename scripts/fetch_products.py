#!/usr/bin/env python3
"""fetch_products.py: download the precise products of one day without a login.

The processor's internal mode reads, for an observation day D, the orbits (SP3) and clocks
(CLK) of D-1, D and D+1 and the biases (BIA), Earth orientation (ERP), ionosphere map (INX)
and broadcast navigation of D, from a date-first tree ``<root>/<YYYY-DOY>/products/``. This
script fills that tree for the days D-1, D and D+1 from two public servers that need no
account:

  * CODE multi-GNSS final products (``COD0MGXFIN``: SP3, CLK, BIA, ERP; GPS, Galileo, BeiDou,
    GLONASS, QZSS) and the CODE ionosphere map (``COD0OPSFIN ... GIM.INX``), from the
    Astronomical Institute of the University of Bern:
    https://www.aiub.unibe.ch/download/CODE_MGEX/CODE/<year>/ and .../download/CODE/<year>/
  * IGS broadcast navigation (``BRDC00IGS_R ... _MN.rnx``) from the BKG mirror:
    https://igs.bkg.bund.de/root_ftp/IGS/BRDC/<year>/<doy>/

The compressed files are kept in ``<root>/download_cache/`` and decompressed into the tree; a
file already in the cache is not fetched again. CODE final products appear about two weeks
after the day.

Usage (from any folder; standard-library Python 3.9 or later, no package needed)::

    python scripts/fetch_products.py 2024 94 --root D:\\gnss\\data
    python scripts/fetch_products.py 2024 94 --root data --no-gim --no-brdc
    python scripts/fetch_products.py 2024 94 --root data --dry-run

The static files (antenna file, tide-loading grid, troposphere grid) are not fetched here: see
docs/onboarding/data_files.md and scripts/bootstrap_internal_data.py.
"""

from __future__ import annotations

import argparse
import datetime as dt
import gzip
import shutil
import sys
import urllib.error
import urllib.request
from pathlib import Path

AIUB_MGEX = "https://www.aiub.unibe.ch/download/CODE_MGEX/CODE/{year}/"
AIUB_CODE = "https://www.aiub.unibe.ch/download/CODE/{year}/"
BKG_BRDC = "https://igs.bkg.bund.de/root_ftp/IGS/BRDC/{year}/{doy:03d}/"


def day_files(year: int, doy: int, center_day: bool, gim: bool, brdc: bool):
    """(url, file name) pairs for one day; the day-only files only when center_day is true."""
    t = f"{year}{doy:03d}0000"
    mgex = AIUB_MGEX.format(year=year)
    out = [(mgex + f"COD0MGXFIN_{t}_01D_05M_ORB.SP3.gz", f"COD0MGXFIN_{t}_01D_05M_ORB.SP3.gz"),
           (mgex + f"COD0MGXFIN_{t}_01D_30S_CLK.CLK.gz", f"COD0MGXFIN_{t}_01D_30S_CLK.CLK.gz")]
    if center_day:
        out += [(mgex + f"COD0MGXFIN_{t}_01D_01D_OSB.BIA.gz", f"COD0MGXFIN_{t}_01D_01D_OSB.BIA.gz"),
                (mgex + f"COD0MGXFIN_{t}_01D_12H_ERP.ERP.gz", f"COD0MGXFIN_{t}_01D_12H_ERP.ERP.gz")]
        if gim:
            name = f"COD0OPSFIN_{t}_01D_01H_GIM.INX.gz"
            out.append((AIUB_CODE.format(year=year) + name, name))
        if brdc:
            name = f"BRDC00IGS_R_{t}_01D_MN.rnx.gz"
            out.append((BKG_BRDC.format(year=year, doy=doy) + name, name))
    return out


def fetch(url: str, dest: Path) -> None:
    req = urllib.request.Request(url, headers={"User-Agent": "gnss-product-fetch"})
    tmp = dest.with_suffix(dest.suffix + ".part")
    with urllib.request.urlopen(req, timeout=300) as r, open(tmp, "wb") as out:
        shutil.copyfileobj(r, out)
    tmp.replace(dest)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("year", type=int)
    ap.add_argument("doy", type=int, help="day of year of the observation file")
    ap.add_argument("--root", required=True, help="data root (files.internal_data_root of the config)")
    ap.add_argument("--no-gim", action="store_true", help="skip the ionosphere map")
    ap.add_argument("--no-brdc", action="store_true", help="skip the broadcast navigation file")
    ap.add_argument("--dry-run", action="store_true", help="print the URLs only")
    a = ap.parse_args(argv)

    root = Path(a.root)
    cache = root / "download_cache"
    center = dt.date(a.year, 1, 1) + dt.timedelta(days=a.doy - 1)
    failed = []
    for offset in (-1, 0, 1):
        d = center + dt.timedelta(days=offset)
        year, doy = d.year, d.timetuple().tm_yday
        folder = root / f"{year}-{doy:03d}" / "products"
        for url, name in day_files(year, doy, offset == 0, not a.no_gim, not a.no_brdc):
            if a.dry_run:
                print(url)
                continue
            cache.mkdir(parents=True, exist_ok=True)
            folder.mkdir(parents=True, exist_ok=True)
            gz = cache / name
            try:
                if not gz.exists():
                    fetch(url, gz)
                dest = folder / name[:-3]
                with gzip.open(gz, "rb") as src, open(dest, "wb") as out:
                    shutil.copyfileobj(src, out)
                print(f"{dest.stat().st_size:>11,}  {dest}")
            except (urllib.error.URLError, OSError) as e:
                failed.append(url)
                print(f"FAILED  {url}  ({e})", file=sys.stderr)
    if failed:
        print(f"{len(failed)} file(s) not fetched; final products appear about two weeks after the day",
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
