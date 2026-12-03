#!/usr/bin/env python3
"""rinex_trim.py: summarize a RINEX observation file, cut a time window, edit header fields.

The processor has no start or end time for a post-processing run, and its receiver antenna
type comes from the file's header (``model_corrections.receiver_antenna_type_override`` acts
on the real-time path only). These edits therefore happen on a copy of the file:

  * a time window (``--start``, ``--end``), RINEX 3 only;
  * header fields: the antenna type and radome (``--antenna``), the marker name (``--marker``)
    and the antenna height and offsets (``--delta``), RINEX 2 or 3.

Decimating and merging are done by ``scripts/rinex_edit.py`` (which also reads ``.gz``, ``.Z``
and Hatanaka files), or inside a run by ``processing.gnss_rate_s``.

The input file is never changed; the output must be a different path, and an existing output
is refused. ``TIME OF FIRST OBS`` and ``TIME OF LAST OBS`` are rewritten to match a cut copy,
and ``COMMENT`` lines record the edit. Bytes outside the edited lines are copied unchanged.

Usage (standard-library Python 3.9 or later, no package needed)::

    python scripts/rinex_trim.py NOME0940.24O                     # summary only
    python scripts/rinex_trim.py NOME0940.24O -o NOME0940.24O.06-12 --start 2024-04-03T06:00 --end 2024-04-03T12:00
    python scripts/rinex_trim.py ADEL3080.26O -o ADEL3080.26O.ant --antenna "TRM59800.00 SCIS"

``--antenna`` takes the IGS form of 20 characters: model in columns 1 to 16, radome in 17 to 20.
A value of two blank-separated words (``"TRM59800.00 SCIS"``) is padded to that form; a longer
or differently spaced value is written as given. ``--start`` is inclusive and ``--end``
exclusive, both in the file's time system. The processor takes the day from the file name
(``NOME0940.24O`` gives 2024 day 094) when the name follows the RINEX pattern; a copy whose
name breaks the pattern needs ``data_download.year`` and ``doy`` in the config.
"""

from __future__ import annotations

import argparse
import sys
from datetime import datetime, timedelta
from pathlib import Path

ENC = "latin-1"  # byte-preserving


def label(line: str) -> str:
    return line[60:80].strip()


def header_end(lines: list[str]) -> int:
    for i, line in enumerate(lines):
        if label(line) == "END OF HEADER":
            return i + 1
    sys.exit("no END OF HEADER line: not a RINEX observation file")


def epoch_time_v3(line: str) -> datetime:
    sec = float(line[18:29])
    return datetime(int(line[2:6]), int(line[7:9]), int(line[10:12]),
                    int(line[13:15]), int(line[16:18])) + timedelta(seconds=sec)


def records_v3(body: list[str]):
    """Yield (time, or None for an event record, block of lines) for each record."""
    i = 0
    while i < len(body):
        line = body[i]
        if not line.startswith(">"):
            i += 1
            continue
        flag = int(line[31:32] or 0)
        n = int(line[32:35] or 0)
        yield (epoch_time_v3(line) if flag <= 1 else None), body[i:i + 1 + n]
        i += 1 + n


def eol_of(line: str) -> str:
    return "\r\n" if line.endswith("\r\n") else "\n"


def time_line(t: datetime, system: str, lab: str, eol: str) -> str:
    sec = t.second + t.microsecond / 1e6
    s = f"{t.year:6d}{t.month:6d}{t.day:6d}{t.hour:6d}{t.minute:6d}{sec:13.7f}     {system:<3s}"
    return f"{s:<60s}{lab:<20s}{eol}"


def antenna_field(value: str) -> str:
    words = value.split()
    if len(words) == 2 and len(words[0]) <= 16 and len(words[1]) <= 4 and value.strip() == " ".join(words):
        return f"{words[0]:<16s}{words[1]:<4s}"
    if len(value) > 20:
        sys.exit(f"--antenna '{value}' is longer than 20 characters")
    return f"{value:<20s}"


def summarize(path: Path, lines: list[str], h_end: int) -> None:
    hdr = lines[:h_end]
    version = hdr[0][:9].strip()
    print(f"{path}: RINEX {version}")
    obs: dict[str, list[str]] = {}
    cur = None
    for line in hdr:
        lab = label(line)
        if lab in ("MARKER NAME", "ANT # / TYPE", "REC # / TYPE / VERS", "APPROX POSITION XYZ",
                   "ANTENNA: DELTA H/E/N", "INTERVAL", "TIME OF FIRST OBS", "TIME OF LAST OBS"):
            print(f"  {lab:<22s} {' '.join(line[:60].split())}")
        elif lab == "SYS / # / OBS TYPES":
            if line[0] != " ":
                cur = line[0]
                obs[cur] = []
            obs[cur] += line[7:58].split()
        elif lab == "# / TYPES OF OBSERV":
            obs.setdefault("all", []).extend(t for t in line[6:60].split() if not t.isdigit())
    for s, codes in obs.items():
        print(f"  observables {s}: {' '.join(codes)}")
    if version.startswith("3"):
        times = [t for t, _ in records_v3(lines[h_end:]) if t is not None]
        if times:
            print(f"  epochs                 {len(times)}, {times[0]} to {times[-1]}")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("rinex", help="RINEX observation file (read only)")
    ap.add_argument("-o", "--output", help="edited copy to write (omit for a summary only)")
    ap.add_argument("--start", help="first time kept, e.g. 2024-04-03T06:00 (RINEX 3)")
    ap.add_argument("--end", help="first time dropped, e.g. 2024-04-03T12:00 (RINEX 3)")
    ap.add_argument("--antenna", help='antenna type and radome, e.g. "TRM59800.00 SCIS"')
    ap.add_argument("--marker", help="marker name")
    ap.add_argument("--delta", nargs=3, type=float, metavar=("H", "E", "N"),
                    help="antenna height and east and north offsets of the antenna reference point (m)")
    a = ap.parse_args(argv)

    src = Path(a.rinex)
    lines = src.read_text(encoding=ENC).splitlines(keepends=True)
    h_end = header_end(lines)
    if not a.output:
        summarize(src, lines, h_end)
        return 0
    out = Path(a.output)
    if out.exists():
        sys.exit(f"{out} exists; choose another output name")
    cutting = bool(a.start or a.end)
    if cutting and not lines[0][:9].strip().startswith("3"):
        sys.exit("--start and --end need a RINEX 3 file")
    if not (cutting or a.antenna or a.marker or a.delta):
        sys.exit("nothing to edit: give --start/--end, --antenna, --marker or --delta")

    header, body, notes = lines[:h_end], lines[h_end:], []
    times: list[datetime] = []
    if cutting:
        t0 = datetime.fromisoformat(a.start) if a.start else None
        t1 = datetime.fromisoformat(a.end) if a.end else None
        kept, inside = [], False
        for t, block in records_v3(body):
            if t is not None:
                inside = (t0 is None or t >= t0) and (t1 is None or t < t1)
                if inside:
                    times.append(t)
            if inside:
                kept += block
        if not times:
            sys.exit("no epoch inside the window")
        body = kept
        notes.append(f"kept {len(times)} epochs, {times[0]} to {times[-1]}")

    new_header = []
    for line in header:
        lab, eol = label(line), eol_of(line)
        if cutting and lab in ("TIME OF FIRST OBS", "TIME OF LAST OBS"):
            t = times[0] if lab == "TIME OF FIRST OBS" else times[-1]
            line = time_line(t, line[48:51].strip() or "GPS", lab, eol)
        elif a.antenna and lab == "ANT # / TYPE":
            notes.append(f"antenna type was '{line[20:40].rstrip()}'")
            line = f"{line[:20]:<20s}{antenna_field(a.antenna)}{line[40:60]:<20s}{lab:<20s}{eol}"
        elif a.marker and lab == "MARKER NAME":
            notes.append(f"marker name was '{line[:60].strip()}'")
            line = f"{a.marker:<60s}{lab:<20s}{eol}"
        elif a.delta and lab == "ANTENNA: DELTA H/E/N":
            notes.append(f"delta H/E/N was {' '.join(line[:42].split())}")
            h, e, n = a.delta
            line = f"{h:14.4f}{e:14.4f}{n:14.4f}{'':18s}{lab:<20s}{eol}"
        if lab == "END OF HEADER":
            stamp = datetime.now().strftime("%Y-%m-%d")
            for note in [f"rinex_trim.py {stamp}: edited copy of {src.name}"] + notes:
                new_header.append(f"{note[:60]:<60s}{'COMMENT':<20s}{eol}")
        new_header.append(line)
    with open(out, "w", encoding=ENC, newline="") as f:
        f.write("".join(new_header + body))
    print(f"wrote {out}")
    for note in notes:
        print(f"  {note}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
