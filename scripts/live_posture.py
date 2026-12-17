#!/usr/bin/env python3
"""The live posture (config/live/live_producer.json) applied to a network file or to its live user, or shown.

    python scripts/live_posture.py apply --net <network arm> --out <arm.json> [--resume] [--with-pending]
                                         [--snapshot <path>]
    python scripts/live_posture.py apply --user <user arm> --out <arm.json> [--with-pending]
    python scripts/live_posture.py show --net <network arm> [--user <user arm>] [--resume] [--with-pending]
    python scripts/live_posture.py selftest

apply --net writes the producer's arm: the base, then the `write` half, the `write_if` keys whose condition holds on
the base, and with --resume the `resume` half and the `resume_from_base` keys (each set to its rule's value on the
base); --with-pending adds the `pending` keys of those halves.  The snapshot path is --snapshot, else
`state_snapshot.txt` beside the base's network.product_output_path, else beside --out.  apply --user writes the live
user's arm: the base, then the `user` half (and its pending keys with --with-pending).  Everything else of the run
(paths of the input and of the product, the window, the pace or the stream) is the caller's.

show prints one row per key the posture sets: the key, the base's value, the live value and the reason.

A rule is {"any": [keys]}, {"all": [keys]} or {"not": key}; a key of the base holds when its value is true or a
positive number.  apply refuses a key the loader does not read (scripts/loader_keys.py), an output that exists, a
posture key without a reason, and a key set by two halves to two values (state_snapshot_require is the one key the
resume half overrides on purpose).
"""
import argparse
import copy
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
POSTURE = os.path.join(ROOT, "config", "live", "live_producer.json")
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import loader_keys  # noqa: E402

OVERRIDES = {"network.state_snapshot_require"}   # write sets it false (a cold start), resume sets it true


def load(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def get(d, key, default=None):
    for k in key.split("."):
        if not isinstance(d, dict) or k not in d:
            return default
        d = d[k]
    return d


def put(d, key, value):
    parts = key.split(".")
    for k in parts[:-1]:
        d = d.setdefault(k, {})
    d[parts[-1]] = value


def holds(base, key):
    v = get(base, key)
    if isinstance(v, bool):
        return v
    if isinstance(v, (int, float)):
        return v > 0
    return False


def rule_value(base, rule):
    if "any" in rule:
        return any(holds(base, k) for k in rule["any"])
    if "all" in rule:
        return all(holds(base, k) for k in rule["all"])
    if "not" in rule:
        return not holds(base, rule["not"])
    raise ValueError(f"unknown rule {rule}")


def net_keys(posture, base, resume, pending):
    """The producer's keys in the order they apply, each with the half it comes from."""
    out = [(k, v, "write") for k, v in posture["write"].items()]
    out += [(k, True, "write_if") for k, r in posture["write_if"].items() if rule_value(base, r)]
    if pending:
        out += [(k, v, "pending write") for k, v in posture["pending"].get("write", {}).items()]
    if resume:
        out += [(k, v, "resume") for k, v in posture["resume"].items()]
        out += [(k, rule_value(base, r), "resume_from_base") for k, r in posture["resume_from_base"].items()]
        if pending:
            out += [(k, v, "pending resume") for k, v in posture["pending"].get("resume", {}).items()]
    return out


def user_keys(posture, pending):
    out = [(k, v, "user") for k, v in posture["user"].items()]
    if pending:
        out += [(k, v, "pending user") for k, v in posture["pending"].get("user", {}).items()]
    return out


def check_posture(posture):
    """Every key has a reason, and the loader reads every key."""
    keys = set(posture["write"]) | set(posture["write_if"]) | set(posture["resume"]) | \
        set(posture["resume_from_base"]) | set(posture["user"])
    for half in posture["pending"].values():
        keys |= set(half)
    missing = sorted(k for k in keys if not posture["_why"].get(k))
    if missing:
        raise SystemExit(f"REFUSED: keys without a reason in _why: {missing}")
    extra = sorted(set(posture["_why"]) - keys)
    if extra:
        raise SystemExit(f"REFUSED: reasons for keys the posture does not set: {extra}")
    loader_keys.refuse_unread(sorted(keys), allow=[])


def apply_keys(base, keys):
    arm = copy.deepcopy(base)
    seen = {}
    for k, v, half in keys:
        if k in seen and seen[k][0] != v and k not in OVERRIDES:
            raise SystemExit(f"REFUSED: {k} set to {seen[k][0]!r} by {seen[k][1]} and to {v!r} by {half}")
        seen[k] = (v, half)
        put(arm, k, v)
    return arm


def write(out, arm):
    if os.path.exists(out):
        raise SystemExit(f"REFUSED: {out} exists")
    with open(out, "w", encoding="utf-8") as f:
        json.dump(arm, f, indent=1)
        f.write("\n")


def snapshot_path(a, base):
    if a.snapshot:
        return a.snapshot.replace("\\", "/")
    prod = get(base, "network.product_output_path")
    folder = os.path.dirname(prod) if prod else os.path.dirname(os.path.abspath(a.out))
    return (folder.replace("\\", "/").rstrip("/") + "/state_snapshot.txt")


def cmd_apply(a):
    posture = load(POSTURE)
    check_posture(posture)
    if bool(a.net) == bool(a.user):
        raise SystemExit("apply takes one of --net and --user")
    if a.net:
        base = load(a.net)
        keys = net_keys(posture, base, a.resume, a.with_pending)
        keys.append(("network.state_snapshot_path", snapshot_path(a, base), "run"))
    else:
        if a.resume:
            raise SystemExit("--resume is the producer's")
        base = load(a.user)
        keys = user_keys(posture, a.with_pending)
    write(a.out, apply_keys(base, keys))
    print(f"wrote {a.out}: {len(keys)} key(s) from {POSTURE}")


def cmd_show(a):
    posture = load(POSTURE)
    check_posture(posture)
    rows = []
    if a.net:
        base = load(a.net)
        rows += [(k, get(base, k), v, h) for k, v, h in net_keys(posture, base, a.resume, a.with_pending)]
    if a.user:
        base = load(a.user)
        rows += [(k, get(base, k), v, h) for k, v, h in user_keys(posture, a.with_pending)]
    w = max((len(r[0]) for r in rows), default=10)
    for k, b, v, h in rows:
        print(f"{k:<{w}}  base {json.dumps(b):<8}  live {json.dumps(v):<8}  [{h}]  {posture['_why'][k]}")


def selftest():
    posture = load(POSTURE)
    check_posture(posture)
    base = {"network": {"phase_datum_eq34": True, "readmit_seed_horizon_s": 0.0, "carry_zwd": True,
                        "carry_conditional_coupling": True, "carry_coupling_gauge_project": False,
                        "rx_code_bias_datum": True, "product_output_path": "D:/x/products.txt"},
            "estimation": {"accumulate_phase_windup": True}}
    cold = dict((k, v) for k, v, _ in net_keys(posture, base, False, False))
    assert cold["network.state_snapshot_chain_capture"] is True
    assert cold["network.state_snapshot_station_memory_capture"] is True
    assert "network.state_snapshot_park_capture" not in cold          # horizon 0: nothing parked
    assert cold["network.state_snapshot_require"] is False
    assert "network.resume_frame_restore" not in cold
    warm_keys = net_keys(posture, base, True, False)
    warm = apply_keys(base, warm_keys)
    assert get(warm, "network.state_snapshot_require") is True
    assert get(warm, "network.resume_coupling_restore") is False        # no gauge projection
    assert get(warm, "network.resume_rxcb_lin_restore") is False        # a receiver code bias datum
    assert get(warm, "network.zwd_seam_reseed") is True                 # carry_zwd
    assert get(warm, "network.resume_park_restore") is False
    assert get(warm, "network.emit_generation_id") is None              # pending
    pend = apply_keys(base, net_keys(posture, base, True, True))
    assert get(pend, "network.emit_generation_id") is True
    try:
        apply_keys(base, [("network.x", 1, "write"), ("network.x", 2, "resume")])
        raise AssertionError("a key set twice to two values was let through")
    except SystemExit:
        pass
    print("selftest: PASS")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("apply", "show"):
        p = sub.add_parser(name)
        p.add_argument("--net")
        p.add_argument("--user")
        p.add_argument("--resume", action="store_true")
        p.add_argument("--with-pending", action="store_true")
        if name == "apply":
            p.add_argument("--out", required=True)
            p.add_argument("--snapshot")
    sub.add_parser("selftest")
    a = ap.parse_args()
    if a.cmd == "apply":
        cmd_apply(a)
    elif a.cmd == "show":
        cmd_show(a)
    else:
        selftest()


if __name__ == "__main__":
    main()
