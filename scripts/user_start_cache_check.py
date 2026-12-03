#!/usr/bin/env python3
"""The user-start arms (replay arms) of a runs root that lack files.enable_product_parse_cache, by owner.

A user start reads its precise orbit, clock and antenna files through the parsed-product cache when its arm carries
files.enable_product_parse_cache true (armed in the GPS-only reference files since 2026-12-01; identical output, a start
about 6 s shorter).  An arm copied from a run made before that arming lacks the key, and so does every arm copied from
it in turn.  This lists them, grouped by owner (the run-name prefix after `_rap_`, the census or card tag):

    arms      replay arms without the key (true or false)
    unrun     of them, folders with no stdout.txt (arms still to run: adding the key changes no output)
    templates of them, folders another folder's rapid.json names as its base (the start of a copy chain)

    python scripts/user_start_cache_check.py [runs root]   (default: RAPID_RUNS_ROOT, else D:/GnssProcessorSupport/runs_gps)
    python scripts/user_start_cache_check.py --names <prefix> [runs root]   the folders of one owner

rapid_arm.py make sets the key on a replay arm whose base lacks it, so new copies carry it; a folder already made takes
it by editing its arm.json ("files": {"enable_product_parse_cache": true}) before it runs.  Read-only.
"""
import collections
import json
import os
import sys


def main(argv):
    names = None
    if argv[:1] == ["--names"]:
        names, argv = argv[1], argv[2:]
    root = argv[0] if argv else os.environ.get("RAPID_RUNS_ROOT", "D:/GnssProcessorSupport/runs_gps")
    folders, bases = [], set()
    for e in os.scandir(root):
        if not e.is_dir() or not e.name.startswith("_rap_"):
            continue
        prov = os.path.join(e.path, "rapid.json")
        if os.path.exists(prov):
            try:
                b = json.load(open(prov, encoding="utf-8")).get("base") or ""
                bases.add(os.path.normcase(os.path.normpath(os.path.dirname(b))))
            except (OSError, ValueError):
                pass
        folders.append(e)
    rows = collections.defaultdict(lambda: {"arms": 0, "unrun": 0, "templates": 0, "with_key": 0, "folders": []})
    for e in folders:
        try:
            arm = json.load(open(os.path.join(e.path, "arm.json"), encoding="utf-8"))
        except (OSError, ValueError):
            continue
        if not ((arm.get("network") or {}).get("closed_loop") or {}).get("replay_products_path"):
            continue
        owner = e.name[len("_rap_"):].split("_")[0]
        r = rows[owner]
        if "enable_product_parse_cache" in (arm.get("files") or {}):
            r["with_key"] += 1
            continue
        r["arms"] += 1
        r["folders"].append(e.name)
        if not os.path.exists(os.path.join(e.path, "stdout.txt")):
            r["unrun"] += 1
        if os.path.normcase(os.path.normpath(e.path)) in bases:
            r["templates"] += 1
    if names:
        for f in sorted(rows.get(names, {"folders": []})["folders"]):
            print(f)
        return 0
    lacking = {k: v for k, v in rows.items() if v["arms"]}
    print(f"{root}: user-start arms without {'files.enable_product_parse_cache'}, by owner "
          f"({sum(v['arms'] for v in lacking.values())} arms, {sum(v['unrun'] for v in lacking.values())} unrun, "
          f"{sum(v['with_key'] for v in rows.values())} other user-start arms carry the key)")
    print(f"{'owner':14s} {'arms':>6s} {'unrun':>6s} {'templates':>10s} {'with key':>9s}")
    for k, v in sorted(lacking.items(), key=lambda kv: (-kv[1]["unrun"], -kv[1]["arms"])):
        print(f"{k:14s} {v['arms']:6d} {v['unrun']:6d} {v['templates']:10d} {v['with_key']:9d}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
