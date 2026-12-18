#!/usr/bin/env python3
"""The live producer's supervisor: a restart that needs no person.

It starts the network producer. When the producer exits, or its product has been silent for --silence-s seconds (of
data on the clock, see below), the supervisor starts it again: from the last good state snapshot, from the one before
when the last is refused, then from one at least --step-back-s older (a network that has just gone wrong would
resume into the same fault), and only then cold. One line per decision in <folder>/supervisor.log.

usage:
  python scripts/live_supervisor.py --exe <gnss_processor.exe> --folder <dir> --cold <arm.json> --warm <arm.json>
         [--silence-s 90] [--grace-s 180] [--step-back-s 300] [--max-starts 20] [--first-keys <json>]
         [--clock <speed>,<anchor_wall_unix_s>,<anchor_data_gps_s> --end-data-s <gps s>]

The arms.  --cold is the producer with the live posture's write half (it writes a snapshot at every epoch, and
network.state_snapshot_require is false: `scripts/live_posture.py apply --net <base> --out <cold.json>`); --warm adds
the resume half (the restore keys, require true: the same with --resume).  Both name
the same network.state_snapshot_path and network.product_output_path.  A cold start sets aside whatever file is at
the snapshot path first (renamed, never deleted): a producer whose require is false would otherwise resume from it.

The snapshots.  The producer replaces its one snapshot file by a rename at every epoch.  The supervisor copies each
new one into two slots of its own (<folder>/slots/snap_A.txt, snap_B.txt, the newer and the one before; a slot is
overwritten by the next copy, so the disk holds two copies), and a mark whenever a snapshot is --step-back-s newer
than the last mark (<folder>/slots/mark_A.txt, mark_B.txt, the two newest marks).  The step back is the newest mark
at least --step-back-s older than the newest snapshot: between one and two step-backs old, so 300 to 600 s by
default, inside the producer's 900 s horizon of a resume.  A copy counts when it is whole: the snapshot header,
an M line, and an END line last.  The supervisor never opens the producer's file: on Windows a rename cannot replace a
file that is open, even for reading with delete sharing (measured), and the producer would lose that epoch's
snapshot.  Once per new epoch on the product it makes a hard link to the file at the snapshot path and reads the
link; the producer's next rename replaces the path and leaves the link whole (measured on D:).

A start of the producer has failed when it ends before the product shows its first epoch (an E line), or shows none
within --grace-s.  A failed warm start whose log says "REFUSED BEFORE ITS FIRST EPOCH" is a refused snapshot; then the
slot before is tried, then the step back, then a cold start.

The clock.  With --clock (a paced rehearsal of stored data), every start gets the pace keys and its duration runs to
--end-data-s.  A warm start begins at its snapshot: its first epoch is the snapshot's next one, whatever the clock
says.  Behind the clock it runs unpaced (the pace holds only an epoch the clock has not reached) and writes the
epochs the dead producer had written, from the same state and the same data, until it reaches the clock; ahead of
the clock (a snapshot written before the paced window) it waits for the clock, and its grace counts from when the
clock reaches its first epoch.  A cold start after the first begins at the clock: its first epoch is the one after
the last the clock has passed (network.start_offset_hours with the half-epoch back-off).

The silence is read on the data clock, never on the wall time since the last line: a producer is silent when the
clock has run more than --silence-s seconds of data past the later of its last epoch and the clock's time when that
epoch came.  Caught up, that is the clock less the last epoch over --silence-s plus the producer's delay (two network
intervals plus the delay with the default 90 s); waiting ahead of the clock it is never silent; catching up, each new
epoch moves the reference to the clock's time, so a running catch-up is never silent and a catch-up that stops is
silent --silence-s of data later.  Without --clock (the field), the arm is started as it is, the stream gives the
time (data time is wall time) and a warm start begins at the stream's time: without a recorder of the stations' data
the epochs between the snapshot and the restart are not written again.

The product.  When a start ends after writing epochs, its product file is copied into its folder (product.txt)
before the next start replaces it (the producer removes a stale product at its start), so the epochs a warm start
writes a second time can be set beside what stood there the first time.

The catch-up.  While a warm start catches up, the supervisor keeps no copy of its snapshots: its renames come faster
than an epoch apart, and the link could meet one (a failed snapshot write: a fake producer writing an epoch every
20 ms met it in one of two test runs).  The slot it started from stays.  Copies resume once its last epoch is less
than one epoch behind the clock (logged: "caught up"): the producer then waits for the pace, and its next rename is
the rest of an epoch away.  A producer that needs more than an epoch of data per epoch never catches up, and the
log shows no "caught up" line.

Files of the folder: supervisor.log, producer.pid (the running producer), start_NN_<kind>/ (each start's arm,
stdout, stderr and logs), slots/, set_aside/.  An operator file <folder>/hold makes the supervisor wait before a
restart while it exists; <folder>/stop ends the producer and the supervisor.

Exit: 0 when the producer ended by itself with exit 0 (the end of the data), 2 when --max-starts is reached,
3 when stopped by <folder>/stop.
"""
import argparse
import json
import math
import os
import shutil
import subprocess
import sys
import time

EPOCH_S = 30.0
HALF_EPOCH_S = 15.0
DAY_S = 86400.0
WEEK_S = 604800.0
REFUSAL = "REFUSED BEFORE ITS FIRST EPOCH"
HEADER = "# gnss_network_state_snapshot"
POLL_S = 0.05          # the snapshot's directory entry: a link follows the producer's rename within about 50 ms
PRODUCT_POLL_S = 0.5   # the product's new lines
CAUGHT_UP_S = EPOCH_S   # a warm start this far behind the clock or more catches up (no snapshot copies)


# ---- small helpers ---------------------------------------------------------------------------------------------

def load(p):
    with open(p, encoding="utf-8") as f:
        return json.load(f)


def dump(p, d):
    with open(p, "w", encoding="utf-8") as f:
        json.dump(d, f, indent=2)


def get(d, key, default=None):
    for k in key.split("."):
        if not isinstance(d, dict) or k not in d:
            return default
        d = d[k]
    return d


def put(d, key, value):
    ks = key.split(".")
    for k in ks[:-1]:
        d = d.setdefault(k, {})
    d[ks[-1]] = value


def read_shared(path, offset=0):
    """The bytes of a file from an offset, read through a handle that shares reading, writing and deleting
    (FILE_SHARE_DELETE on Windows).  None when it does not exist."""
    if os.name != "nt":
        try:
            with open(path, "rb") as f:
                f.seek(offset)
                return f.read()
        except FileNotFoundError:
            return None
    import ctypes
    import msvcrt
    from ctypes import wintypes
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.CreateFileW.restype = wintypes.HANDLE
    k32.CreateFileW.argtypes = (wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID, wintypes.DWORD,
                                wintypes.DWORD, wintypes.HANDLE)
    h = k32.CreateFileW(os.path.abspath(path), 0x80000000, 0x1 | 0x2 | 0x4, None, 3, 0x80, None)
    if h is None or h == wintypes.HANDLE(-1).value:
        return None
    fd = msvcrt.open_osfhandle(h, os.O_RDONLY)
    with os.fdopen(fd, "rb") as f:
        f.seek(offset)
        return f.read()


def snapshot_epoch(data):
    """The epoch (continuous GPS seconds) of a whole snapshot, or None when the bytes are not one: the header first,
    an M line (M,week,tow,...), an END line last."""
    if not data:
        return None
    text = data.decode("utf-8", errors="replace")
    lines = text.splitlines()
    if not lines or not lines[0].startswith(HEADER):
        return None
    tail = [ln for ln in lines[-3:] if ln.strip()]
    if not tail or not tail[-1].startswith("END,"):
        return None
    for ln in lines[1:5]:
        if ln.startswith("M,"):
            p = ln.split(",")
            try:
                return int(p[1]) * WEEK_S + float(p[2])
            except (IndexError, ValueError):
                return None
    return None


def week_tow(s):
    w = int(s // WEEK_S)
    return f"{w}:{s - w * WEEK_S:.0f}"


# ---- the product's watcher --------------------------------------------------------------------------------------

class ProductWatch:
    """Follows the product file: its E lines (the epochs the producer has written) and when the last one came, in
    wall time and, with a clock, in the clock's data time.  A file that shrank was replaced by a new producer:
    reading starts again at its head."""

    def __init__(self, path, clock=None):
        self.path = path
        self.clock = clock
        self.offset = 0
        self.partial = b""
        self.n_e = 0
        self.first_e_since_mark = None
        self.last_e = None
        self.last_e_wall = None
        self.last_e_data = None
        self.reopens = 0

    def poll(self):
        try:
            size = os.path.getsize(self.path)
        except OSError:
            return
        if size < self.offset:
            self.offset, self.partial = 0, b""
            self.reopens += 1
        if size == self.offset:
            return
        data = read_shared(self.path, self.offset)
        if data is None:
            return
        chunk = self.partial + data
        self.offset += len(data)
        lines = chunk.split(b"\n")
        self.partial = lines.pop()
        for ln in lines:
            if ln.startswith(b"E,"):
                p = ln.split(b",")
                try:
                    self.last_e = int(p[1]) * WEEK_S + float(p[2])
                except (IndexError, ValueError):
                    continue
                self.n_e += 1
                self.last_e_wall = time.time()
                self.last_e_data = self.clock() if self.clock else None
                if self.first_e_since_mark is None:
                    self.first_e_since_mark = self.last_e

    def mark(self):
        self.first_e_since_mark = None


# ---- the supervisor ---------------------------------------------------------------------------------------------

class Supervisor:
    def __init__(self, a):
        self.a = a
        self.folder = a.folder.replace("\\", "/").rstrip("/")
        os.makedirs(self.folder + "/slots", exist_ok=True)
        os.makedirs(self.folder + "/set_aside", exist_ok=True)
        self.cold, self.warm = load(a.cold), load(a.warm)
        self.snap_path = get(self.cold, "network.state_snapshot_path")
        self.product_path = get(self.cold, "network.product_output_path")
        assert self.snap_path and self.product_path, "the cold arm names no snapshot path or product path"
        assert get(self.warm, "network.state_snapshot_path") == self.snap_path, "the arms' snapshot paths differ"
        assert get(self.warm, "network.product_output_path") == self.product_path, "the arms' product paths differ"
        assert get(self.warm, "network.state_snapshot_require") is True, "the warm arm does not require its snapshot"
        assert not get(self.cold, "network.state_snapshot_require"), "the cold arm requires a snapshot"
        self.first_keys = load(a.first_keys) if a.first_keys else {}
        self.clock = None
        if a.clock:
            speed, anchor_wall, anchor_data = (float(x) for x in a.clock.split(","))
            assert a.end_data_s, "--clock needs --end-data-s"
            self.clock = {"speed": speed, "anchor_wall": anchor_wall, "anchor_data": anchor_data}
        self.slots = []            # newest first: {"path", "epoch"}
        self.slot_names = ["snap_A.txt", "snap_B.txt"]
        self.marks = []            # newest first: {"path", "epoch"}
        self.mark_names = ["mark_A.txt", "mark_B.txt"]
        self.seen_entry = None
        self.refused_epochs = set()       # epochs of snapshots a start refused or failed on: not offered again in a run
        self.copies = 0
        self.starts = []
        self.set_aside = 0
        self.watch = ProductWatch(self.product_path, self.data_now if self.clock else None)
        self.log_f = open(self.folder + "/supervisor.log", "a", encoding="utf-8")

    # -- the log
    def data_now(self):
        if not self.clock:
            return None
        c = self.clock
        return c["anchor_data"] + (time.time() - c["anchor_wall"]) * c["speed"]

    def log(self, msg):
        t = time.time()
        stamp = time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(t)) + f".{int((t % 1) * 10)}"
        d = self.data_now()
        clock = f" [data {week_tow(d)}]" if d is not None else ""
        line = f"{stamp}{clock} {msg}"
        self.log_f.write(line + "\n")
        self.log_f.flush()
        print(line, flush=True)

    # -- the slots
    def snapshot_entry(self):
        """The snapshot's (modification time, size) from its folder's listing, which opens no file (os.scandir on
        Windows takes both from the directory entry); None when it does not exist."""
        folder, base = os.path.split(self.snap_path)
        try:
            with os.scandir(folder) as it:
                for e in it:
                    if e.name == base:
                        st = e.stat()
                        return st.st_mtime_ns, st.st_size
        except OSError:
            return None
        return None

    def free_name(self, names, held):
        """The one of two names not held by the newest entry (so the entry before is never overwritten)."""
        used = held[0]["path"] if held else None
        return next(f"{self.folder}/slots/{n}" for n in names if f"{self.folder}/slots/{n}" != used)

    def keep_snapshot(self, force=False):
        """Right after the producer has replaced its snapshot (its directory entry changed), or when forced (the
        producer has ended): a hard link to the file at the snapshot path becomes a slot when it is whole and newer
        than the newest slot, and a mark when it is --step-back-s newer than the newest mark.  The link is made a
        whole epoch before the producer's next rename; the supervisor never opens the producer's name."""
        entry = self.snapshot_entry()
        if entry is None or (not force and entry == self.seen_entry):
            return
        self.seen_entry = entry
        new = f"{self.folder}/slots/new.txt"
        if os.path.exists(new):
            os.remove(new)               # the supervisor's own link of an earlier look that kept nothing
        try:
            os.link(self.snap_path, new)
        except OSError:
            return
        ep = snapshot_epoch(read_shared(new))
        if ep is None or (self.slots and ep <= self.slots[0]["epoch"]):
            return                       # new.txt stays until the next look, which removes it
        path = self.free_name(self.slot_names, self.slots)
        os.replace(new, path)
        self.slots = [{"path": path, "epoch": ep}] + [x for x in self.slots if x["path"] != path][:1]
        if os.environ.get("SUP_DEBUG"):
            print("DEBUG slots", [(os.path.basename(x["path"]), x["epoch"]) for x in self.slots], flush=True)
        if not self.marks or ep >= self.marks[0]["epoch"] + self.a.step_back_s:
            mark = self.free_name(self.mark_names, self.marks)
            tmp = f"{self.folder}/slots/mark_new.txt"
            if os.path.exists(tmp):
                os.remove(tmp)
            os.link(path, tmp)          # a second name of the supervisor's own whole copy
            os.replace(tmp, mark)
            self.marks = [{"path": mark, "epoch": ep}] + [x for x in self.marks if x["path"] != mark][:1]
        self.copies += 1

    def keep_until(self, epoch):
        """After a start from the snapshot of this epoch (None: a cold start), the copies newer than it belong to the
        abandoned run: they leave the slots and the marks, so the new run's snapshots are kept from its first.  The
        refusals of those epochs go too: the new run writes the same epochs again as new files, which are not the
        refused ones (a refusal is remembered by its epoch, so it holds only within the run that wrote it)."""
        self.slots = [x for x in self.slots if epoch is not None and x["epoch"] <= epoch]
        self.refused_epochs = {e for e in self.refused_epochs if epoch is not None and e <= epoch}
        if os.environ.get("SUP_DEBUG"):
            print("DEBUG keep_until", epoch, [(os.path.basename(x["path"]), x["epoch"]) for x in self.slots],
                  flush=True)
        self.marks = [x for x in self.marks if epoch is not None and x["epoch"] <= epoch]

    def set_aside_path(self, why):
        if not os.path.exists(self.snap_path):
            return
        self.set_aside += 1
        dst = f"{self.folder}/set_aside/{self.set_aside:02d}_{why}.txt"
        os.replace(self.snap_path, dst)
        self.log(f"set aside the file at the snapshot path as {os.path.basename(dst)}")

    # -- a start
    def start_epoch(self, slot):
        """With the clock, the epoch a start after the first follows: a warm start its snapshot's, a cold start the
        last the clock has passed.  The producer's first epoch is the next one."""
        if slot is not None:
            return slot["epoch"]
        return math.floor(self.data_now() / EPOCH_S) * EPOCH_S

    def arm_for(self, kind, first, slot=None):
        a = json.loads(json.dumps(self.warm if kind == "warm" else self.cold))
        if self.clock:
            c = self.clock
            put(a, "network.pace.speed", c["speed"])
            put(a, "network.pace.anchor_wall_unix_s", c["anchor_wall"])
            put(a, "network.pace.anchor_data_gps_s", c["anchor_data"])
            if not first:
                e = self.start_epoch(slot)
                put(a, "network.start_offset_hours", (e - (e // DAY_S) * DAY_S + HALF_EPOCH_S) / 3600.0)
                put(a, "processing.max_duration_s", self.a.end_data_s - e)
        if first:
            for k, v in self.first_keys.items():
                put(a, k, v)
        return a

    def launch(self, kind, slot=None):
        n = len(self.starts) + 1
        first = n == 1
        sf = f"{self.folder}/start_{n:02d}_{kind}"
        os.makedirs(sf + "/logs")
        arm = self.arm_for(kind, first, slot)
        dump(sf + "/arm.json", arm)
        self.watch.poll()                # the last epochs of the producer before are counted before this launch
        self.watch.mark()
        so, se = open(sf + "/stdout.txt", "wb"), open(sf + "/stderr.txt", "wb")
        exe = self.a.exe
        cmd = [sys.executable, "-B", exe, sf + "/arm.json"] if exe.endswith(".py") else [exe, sf + "/arm.json"]
        p = subprocess.Popen(cmd, cwd=sf, stdout=so, stderr=se, stdin=subprocess.DEVNULL)
        with open(self.folder + "/producer.pid", "w") as f:
            f.write(f"{p.pid}\n")
        rec = {"n": n, "kind": kind, "folder": sf, "proc": p, "files": (so, se), "start_wall": time.time(),
               "n_e_at_start": self.watch.n_e, "reopens_at_start": self.watch.reopens, "slot": slot}
        rec["grace_until"] = rec["start_wall"] + self.a.grace_s
        rec["catching_up"] = False
        self.starts.append(rec)
        what = "cold" if kind == "cold" else f"warm from the snapshot of {week_tow(slot['epoch'])}"
        start = ""
        if self.clock and not first:
            first_epoch = self.start_epoch(slot) + EPOCH_S
            lead_s = first_epoch - self.data_now()
            rec["grace_until"] += max(0.0, lead_s) / self.clock["speed"]
            start = f", the producer's start {week_tow(first_epoch)}"
            if lead_s > EPOCH_S:
                start += f", {lead_s:.0f} s of data ahead of the clock"
            elif lead_s < -EPOCH_S:
                start += f", {-lead_s:.0f} s of data behind the clock: it catches up unpaced"
            rec["catching_up"] = lead_s < -CAUGHT_UP_S
        self.log(f"start {n}: {what} (pid {p.pid}{start})")
        return rec

    def emitted(self, rec):
        """True once the product shows an E line written by this start."""
        return self.watch.n_e > rec["n_e_at_start"] and (self.watch.last_e_wall or 0.0) >= rec["start_wall"]

    def close(self, rec):
        for f in rec["files"]:
            f.close()

    def refused(self, rec):
        try:
            with open(rec["folder"] + "/stdout.txt", encoding="utf-8", errors="replace") as f:
                text = f.read()
        except OSError:
            return False
        return REFUSAL in text

    # -- one start, followed to its end
    def follow(self, rec):
        """Waits on the start.  Returns (outcome, detail): 'ended' (exit 0 by itself), 'exited' (another exit after
        its first epoch), 'silent' (killed after --silence-s without a new epoch), 'failed' (ended or killed before
        its first epoch; detail says refused or not), 'stop'."""
        p = rec["proc"]
        seen_first = False
        last_product_poll = 0.0
        while True:
            if time.time() - last_product_poll >= PRODUCT_POLL_S:
                self.watch.poll()
                last_product_poll = time.time()
            if rec["catching_up"]:
                self.check_caught_up(rec)
            if not rec["catching_up"]:
                self.keep_snapshot()
            if os.path.exists(self.folder + "/stop"):
                p.kill()
                p.wait()
                self.close(rec)
                return "stop", "the stop file"
            now = time.time()
            if not seen_first and self.emitted(rec):
                seen_first = True
                self.log(f"start {rec['n']}: first epoch {week_tow(self.watch.first_e_since_mark)} on the product, "
                         f"{now - rec['start_wall']:.1f} s after the launch")
            code = p.poll()
            if code is not None:
                self.watch.poll()
                self.keep_snapshot(force=True)
                self.close(rec)
                if not seen_first and not self.emitted(rec):
                    return "failed", f"exit {code} before its first epoch" + \
                        (", the snapshot refused" if self.refused(rec) else "")
                return ("ended" if code == 0 else "exited"), f"exit {code}"
            if seen_first:
                quiet, detail = self.quiet_s(rec, now)
                if quiet > self.a.silence_s:
                    p.kill()
                    p.wait()
                    self.keep_snapshot(force=True)
                    self.close(rec)
                    return "silent", detail + ", killed"
            elif now > rec["grace_until"]:
                p.kill()
                p.wait()
                self.close(rec)
                return "failed", f"no epoch {now - rec['start_wall']:.0f} s after its launch, killed"
            time.sleep(POLL_S)

    def check_caught_up(self, rec):
        """A start behind the clock is caught up once an epoch it wrote is less than CAUGHT_UP_S behind the clock."""
        if self.watch.first_e_since_mark is None or self.watch.last_e_wall is None:
            return
        if self.watch.last_e_wall < rec["start_wall"] or self.data_now() - self.watch.last_e >= CAUGHT_UP_S:
            return
        rec["catching_up"] = False
        self.log(f"start {rec['n']}: caught up at {week_tow(self.watch.last_e)}, "
                 f"{time.time() - rec['start_wall']:.1f} s after the launch")

    def quiet_s(self, rec, now):
        """How long the producer has been quiet, in the --silence-s scale, and the words for the log.  With the clock:
        the data time the clock has run past the later of the last epoch and the clock's time when it came (a
        producer ahead of the clock is never quiet).  Without: the wall time since the last epoch."""
        last = self.watch.last_e
        if self.clock and last is not None:
            ref = max(last, self.watch.last_e_data if self.watch.last_e_data is not None else last)
            d = self.data_now()
            return d - ref, (f"the clock {d - ref:.0f} s of data past the reference (last epoch {week_tow(last)}, "
                             f"{d - last:.0f} s of data behind the clock)")
        quiet = now - max(self.watch.last_e_wall or rec["start_wall"], rec["start_wall"])
        return quiet, f"no new epoch for {quiet:.0f} s of wall (last {week_tow(last) if last else 'none'})"

    def keep_product(self, rec):
        """A start that wrote epochs: its product file, copied into its folder before the next start replaces it."""
        data = read_shared(self.product_path)
        if data is None:
            return
        with open(rec["folder"] + "/product.txt", "wb") as f:
            f.write(data)
        n_e = sum(1 for ln in data.split(b"\n") if ln.startswith(b"E,"))
        self.log(f"start {rec['n']}: its product kept ({n_e} epochs) as {os.path.basename(rec['folder'])}/product.txt")

    def hold(self):
        if not os.path.exists(self.folder + "/hold"):
            return
        self.log("held: the hold file is there; the restart waits")
        while os.path.exists(self.folder + "/hold"):
            time.sleep(0.2)
        self.log("hold released")

    def candidates(self):
        """The restart's order: the newest slot, the one before, the step back (the newest mark at least --step-back-s
        older than the newest slot), then cold."""
        order = [("warm", x) for x in self.slots if x["epoch"] not in self.refused_epochs]
        if self.slots:
            back = [m for m in self.marks if m["epoch"] <= self.slots[0]["epoch"] - self.a.step_back_s
                    and m["epoch"] not in self.refused_epochs]
            if back:
                order.append(("warm", back[0]))
        return order + [("cold", None)]

    def run(self):
        self.log(f"supervisor started: exe {self.a.exe}, silence {self.a.silence_s:g} s, grace {self.a.grace_s:g} s, "
                 f"snapshot path {self.snap_path}, product {self.product_path}")
        self.keep_snapshot(force=True)
        order = self.candidates() if self.slots else [("cold", None)]
        if order[0][0] == "cold":
            self.set_aside_path("before_first_start")
        while True:
            outcome = None
            for kind, slot in order:
                if len(self.starts) >= self.a.max_starts:
                    self.log(f"stopped: {self.a.max_starts} starts reached")
                    return 2
                if kind == "warm":
                    self.set_aside_path("replaced")
                    shutil.copyfile(slot["path"], self.snap_path)
                    self.seen_entry = self.snapshot_entry()   # its own copy, already a slot: never linked again
                    self.keep_until(slot["epoch"])
                else:
                    self.set_aside_path("cold_start")
                    self.keep_until(None)
                rec = self.launch(kind, slot)
                outcome, detail = self.follow(rec)
                self.log(f"start {rec['n']}: {outcome}: {detail}")
                if self.emitted(rec):
                    self.keep_product(rec)
                if outcome == "stop":
                    return 3
                if outcome != "failed":
                    break
                if kind == "warm":
                    self.refused_epochs.add(slot["epoch"])
                if kind == "cold":
                    self.log("a cold start failed; the next cold start follows")
            if outcome == "ended":
                self.log(f"done: the producer ended by itself; {len(self.starts)} start(s), "
                         f"{self.copies} snapshot(s) kept, {self.set_aside} file(s) set aside")
                return 0
            if self.clock and self.data_now() > self.a.end_data_s - EPOCH_S:
                self.log("done: the clock is past the end of the data")
                return 0
            self.hold()
            self.keep_snapshot(force=True)
            order = self.candidates()
            self.log("restart: " + ", ".join(
                (f"warm from {week_tow(s['epoch'])}" if k == "warm" else "cold") for k, s in order))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", required=True)
    ap.add_argument("--folder", required=True)
    ap.add_argument("--cold", required=True)
    ap.add_argument("--warm", required=True)
    ap.add_argument("--silence-s", type=float, default=90.0,
                    help="seconds of data (of wall without --clock) the producer may be quiet")
    ap.add_argument("--grace-s", type=float, default=180.0)
    ap.add_argument("--step-back-s", type=float, default=300.0)
    ap.add_argument("--max-starts", type=int, default=20)
    ap.add_argument("--first-keys", default=None)
    ap.add_argument("--clock", default=None)
    ap.add_argument("--end-data-s", type=float, default=None)
    a = ap.parse_args()
    sys.exit(Supervisor(a).run())


if __name__ == "__main__":
    main()
