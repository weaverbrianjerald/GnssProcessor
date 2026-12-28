#!/usr/bin/env python3
"""The census site lists of card GCB: the 16 sites of site_list.json split by whether a site's RINEX header declares
BeiDou B1I and B3I code and phase (C2I, L2I, C6I, L6I) on a given day.

    py -3.14 scripts/clock_level/gcb_site_lists.py write [--year 2024 --doy 129]   writes the two lists below
    py -3.14 scripts/clock_level/gcb_site_lists.py names --year 2026 --doy 145      prints both name lists (for the
                                                                                    --sites a,b of grading/users.py)

The written lists keep the structure of site_list.json (gcensus.py reads them with --sites FILE):
  site_list_gcb_bds.json    the sites with the four types: the GPS + BeiDou census
  site_list_gcb_nobds.json  the others: users of the stream without BeiDou (the ARHT00ATA trap of card BDSB)
A site whose file is absent on the day is left out of both and named on the output.  The header rule matches the
inventory of card GCB section 2.1 (gates/gps_beidou/tools/bds_inventory.py), which also counts the body.
"""
import glob
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOTS = ("C:/GnssProcessor/data", "D:/GnssProcessorSupport/data_mday")
FOUR = ("C2I", "L2I", "C6I", "L6I")


def bds_types(path):
    """The BeiDou observation types of a RINEX 3 header."""
    types, cur = [], None
    with open(path, encoding="latin-1", errors="replace") as fh:
        for line in fh:
            lab = line[60:].strip()
            if lab == "SYS / # / OBS TYPES":
                if line[0] != " ":
                    cur = line[0]
                if cur == "C":
                    types += line[7:60].split()
            elif lab == "END OF HEADER":
                break
    return types


def site_file(name, year, doy):
    for root in ROOTS:
        g = glob.glob(f"{root}/{year}-{doy:03d}/obs/{name.lower()}/*.rnx")
        if g:
            return g[0].replace("\\", "/")
    return None


def split(year, doy):
    spec = json.load(open(os.path.join(HERE, "site_list.json"), encoding="utf-8"))
    bds, nobds, absent = [], [], []
    for s in spec["sites"]:
        p = site_file(s["name"], year, doy)
        if p is None:
            absent.append(s["name"])
            continue
        t = bds_types(p)
        (bds if all(x in t for x in FOUR) else nobds).append(s)
    return spec, bds, nobds, absent


def main():
    a = sys.argv[1:]
    year = int(a[a.index("--year") + 1]) if "--year" in a else 2024
    doy = int(a[a.index("--doy") + 1]) if "--doy" in a else 129
    spec, bds, nobds, absent = split(year, doy)
    if not a or a[0] not in ("write", "names"):
        print(__doc__)
        return 2
    if a[0] == "names":
        print("bds   " + ",".join(s["name"] for s in bds))
        print("nobds " + ",".join(s["name"] for s in nobds))
        print("absent " + (",".join(absent) or "none"))
        return 0
    for fname, part, what in (("site_list_gcb_bds.json", bds, "with"), ("site_list_gcb_nobds.json", nobds, "without")):
        out = {k: v for k, v in spec.items() if k not in ("sites", "candidates", "selection_order", "rejected")}
        out["card"] = "GCB"
        out["derived_from"] = "site_list.json (card MSC)"
        out["rule_gcb"] = (f"the sites whose RINEX header of {year}-{doy:03d} declares {what} all of C2I, L2I, C6I, L6I "
                           f"(scripts/clock_level/gcb_site_lists.py)")
        out["absent"] = absent
        out["sites"] = part
        with open(os.path.join(HERE, fname), "w", encoding="utf-8", newline="\n") as fh:
            json.dump(out, fh, indent=1)
            fh.write("\n")
        print(f"{fname}: {len(part)} sites: {', '.join(s['name'] for s in part)}")
    print("absent: " + (", ".join(absent) or "none"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
