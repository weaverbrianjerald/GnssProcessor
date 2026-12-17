# RGW: the regional pair on the wire (version 1: the replay path)

**STATUS**

- **id:** RGW
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-16 at the managing session's order. Card ORG3's regional pair (the ionosphere plane
  and the wet-delay seed) reads the network's log folder, so it cannot be armed for a user that has only the wire. The
  plane has a wire form (card NIW: `K` and `L`, served on the replay path); the seed has none. Version 1 adds the
  stations' wet delays to the product file (`network.emit_zwd`: a `W` record per station and epoch, the `zwd=1` and
  `tropo=` tokens) and the seed's wire source (`network.closed_loop.zwd_prior_source` "wire"), on the replay path only,
  with the events of the wire counted. Both keys default off; code and unit cases, no run yet.
- **source:** the managing session's order and rulings of 2026-12-16 on the desk study
  `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/REGIONAL_WIRE_SPEC.md` ("accepted, with a smaller version 1").

**Outcome.** Coded on 2026-12-16 (the replay path only; the gradient posture mended the same day), the Debug suite
clean; no Release build and no run yet (build round 33). The test is the byte: a user fed by the wire must equal the same
user fed by the log folder on 14 named Oregon starts (row RQc99, days 316 and 318), and the build with both keys off
must equal engine m1216r32 on round 31's part A. The new event counter that matters before any arming is the
re-anchor counter: a satellite's correction active at the user when the product marks the satellite (`R`, a code
discontinuity step on `B`, or `E` datum_changed); it must read 0 on the runs of record.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What version 1 builds

**Producer** (`network.emit_zwd`, default false):

- `W,station,zwd_m,std_m` after an emitted epoch's `L` records, one per station with a row of `network_zwd.csv` at that
  epoch, formatted from the same doubles as the trace's row (`{:.6f}` and `{:.6e}`), so the text equals the trace's
  fields. Written by the seam that writes `L` today (`networkEmitLinkIono`, after the ionosphere trace stage); the
  values are gathered by the trace stage's own row function (`zwdRows`). No spine call is added.
- `K` (the stations, once, in the first emitted epoch's block) when either `network.emit_link_iono` or this key is on.
- S-line tokens `zwd=1` and `tropo=<a priori>/<mapping>/<gradients>` (orgG: `tropo=gpt3/nmf/off`), and legend lines for
  `K` and `W`, only when armed. The posture token uses `/` and not the spec's `:`: a reader of a build before the
  token sends any S field holding `:` to the clock-pivot map (`NetworkProductIO.cpp`, the S line's last branch).
- A run-end line: stations, epochs, `W` records, epochs dropped with no product.

**User** (`network.closed_loop.zwd_prior_source`, default "file"):

- "wire" reads the `K` and `W` records and the `tropo=` token of the product file the replay reads, into the same table
  as the file source (`NetworkZwdFile`), through insertion functions that the file reader itself now calls. One filler
  turns one product record into rows of both regional tables (`regionalAddEpoch`, `realtime/NetworkRegionalWire`), so
  the live tail of version 2 is one more call site.
- Refused at engine start: on the built-in user and the live tail (no product records reach them in version 1), on a
  product without `zwd=1`, and when the posture of `tropo=` differs from the user's (the file path's text).
- The seed line prints each neighbour's network sigma (`std_m`), on both sources; nothing more is counted for it.

**Event counters** (standing invariant 7; printed at run end when a regional piece reads the wire, the station counts
on both sources):

| event | counter |
|---|---|
| no network epoch at the user's epoch | split into withheld (the producer's `H` heartbeat says so) and not in the product |
| a station absent at an epoch after its first row; its return | per station, from the table over the user's span |
| a station entering after the user's start, or leaving before its end | per station, from the table |
| the posture changes in a re-broadcast `tropo=` | `posture_changes`; rows after the change are not used |
| a re-anchor of a satellite at the producer (`R`, a `B` code discontinuity step, `E` datum_changed) | by cause: events at a satellite with an active plane correction at the user, and of them those that left the correction active (measure only) |

## 2. Known difference between the paths (by design)

`network_stations.csv` carries a `held_out` row when the network ran a built-in user, and the file source keeps it (as a
station of the frame, without rows, and as a candidate nearest station of the run-start line); `K` lists the network's
stations only. On such a network a file-fed and a wire-fed seed of another user differ in the frame's origin. The file
path is not changed. The Oregon networks of the test (orgG days 316 and 318) have no `held_out` row.

## 3. Version 2 (not built)

1. The live tail: the per-epoch call of the filler from `pollInto`, `K` re-broadcast with the contract, a source for the
   error state's priming hour, the loader rule that a live wire source needs the obs-SSR hold buffer.
2. The built-in user, after the live tail: the design of the spec's section 3.2 (a value seam before the emit stage
   that forms the record text once; the built-in user parses the same text before `processEpoch`).
3. The seed's sigma with the neighbour's own: the seed's variance as the rule's variance plus the part of the
   neighbours' network variance above its settled level, against a fixed cut on the neighbour's sigma; both read
   offline on orgG from the network's first hour on, before either is built.

## 4. Tests (the managing session's selection of the spec's section 4)

1. Both keys off: the round 33 engine equals m1216r32 on round 31's part A (46 runs), products and every CSV to the byte
   apart from timing columns, every log line.
2. orgG days 316 and 318, 24 h, both producer keys on: (a) the product less `K`, `L`, `W` and the two tokens equals the
   same build's product with both keys off, every trace identical; (b) only if the `L` writer is touched; (c) every
   `W` line equals the `network_zwd.csv` row of its epoch and station as text, and each emitted epoch carries exactly
   the trace's stations; (d) `K` equals `network_stations.csv` without role `held_out`.
3. Row RQc99 twice on the networks of 2, all sources "file" and all "wire", 14 named starts: `closed_loop_trace.csv`,
   `closed_loop_sat_trace.csv`, `iono_file_trace.csv`, `state_trace.csv` to the byte, the seed line, the rule line and
   every counter of the run-end lines equal apart from the source lines; the re-anchor counter read. Then the 98 starts.
4. Readers: m1216r32 replays a product with `W` (completes with the malformed-line warning, outputs equal to the same
   file without `W`); "wire" on a product without `zwd=1` refused; a differing posture refused.
5. Unit cases (Debug): the `W` round trip; the legend; the table from records equal to the file read; the station
   events at both edges; the re-anchor counter at both edges; the loader.
6. Two systems: 2 and 3 on the Oregon GPS + Galileo network when it exists.

## 2026-12-16: version 1 coded (branch `user/regional-wire-2026-12-16`, from int b68534f)

Commits: 29ba5b1 (the two keys, ledger rows, this card), c3b5788 (the `W` record, its tokens, the filler, unit
cases), 2f39d5b (the producer writes `W`; the replay user reads the seed from the wire; the counters). No Release
build: the package goes into build round 33.

Differences from section 1, as built:

- The loader also refuses `zwd_prior_source` "wire" in a network file (no `replay_products_path`) whose
  `network.emit_zwd` is off (the spec's test 5(b)); with the key on, the built-in user is refused at engine start.
- The producer's count "epochs dropped with no product" counts the armed epochs that reached no product (the trace
  stage notes wet delays only on an emitted epoch).
- The `L` seam (`networkEmitLinkIono`) is edited: it is armed on either key and writes `W` after `L`. The `L` text
  and its order are unchanged, so test 4.2 (b) applies.
- Output with both new keys off and the file sources: unchanged except in the logs of users with the plane or the
  seed armed, which gain the seed line's three network sigmas (` (network sigma a b c m)` at the line's end) and the
  run-end lines "Regional stations (plane table ...)" and "(seed table ...)". Test 4.1 is to read every other log
  line equal.
- `tests/network/test_ncq_code_bias_response.cpp` crossed the Debug section limit (C1128) and compiles with `/bigobj`.

Unit cases, plain Debug build of 2f39d5b (no compiler warning): the 11 new cases of suite `NetworkRegionalWire` and
the 69 cases of the plane, seed, product and tail suites pass; the full suite in six shards, 6,435 cases in 916
suites: 6,329 passed, 106 skipped, 0 failed (219 s wall). `nom_epoch_lint.py` and `docs_record.py verify` pass.
Records: `D:/GnssProcessorSupport/gates/regional_wire_1216/` (`build_dbg_*.out`, `new_cases.out`, `suite.out`).

## 2026-12-16: rebased on int bf1f9ba

The branch was rebased from b68534f onto int bf1f9ba (two card files of other cards since b68534f). The commits of the
previous heading are now 1b76f47 (was 29ba5b1), 4b9c638 (c3b5788), 8e20d23 (2f39d5b) and 60682c9 (02f845d). The
sources are byte-identical to 2f39d5b, so its Debug build and suite stand for 8e20d23.

## 2026-12-16: the gradient posture mended (the managing session's reading of 1b76f47 to 60682c9)

Defect, on the file source since card UWD2 and on the wire: the posture compared the single receiver's gradient key.
The `Toggles: tropo_grad=` line of `gnss_config.log` and the `tropo=` token print `estimation.estimate_tropo_gradients`,
which in a network run sets only the consumer's layout; the stations read `network.estimate_tropo_gradients`. In the
two-system reference files the first is true and the second absent (false), so a network with a built-in user stated
"on" while its stations had no gradient columns, and one without (the Oregon form) stated "off": a two-system user
with gradients was refused the seed. The check passed or refused by accident.

Mend (no new key):

1. The network loader writes `Network stations: tropo_grad=on|off (network.estimate_tropo_gradients: ...)` to
   `gnss_config.log` in every producer run (none in a replay run). The file source reads that line and falls back to
   the `Toggles: tropo_grad=` line for a log of an older engine; the seed's run-start line names the line read. The
   `tropo=` token carries the stations' key.
2. A gradient difference alone is accepted and stated ("gradients: network off, user on: accepted, the seed is the
   zenith value"): the seed is a zenith wet delay, and its sigma comes from stations compared with each other under
   the network's own setting. A different a priori model or mapping function still refuses. One function
   (`zwdPostureCheck`) serves both sources; the seed line is unchanged.
3. Unit cases: equal, gradients differ (accepted, stated), a priori differs and mapping differs (refused), on both
   sources; the older log's fallback; the loader's line (on, off, none in a replay run).

Output with the new keys off, for round 33's check A: every network run's `gnss_config.log` gains the
`Network stations: tropo_grad=` line, and a user with the seed armed states its posture as "troposphere posture a
priori X, mapping Y, gradients Z (equal; the network's gradients from <the line read>)" in place of "... gradients Z
(equal)". No value moves: the posture decides only whether the seed runs, and every run of record started.

To do (status open; the Oregon stage, case (c-b), `gates/oregon_ge_2026-12-16`): the seed's innovation at the user,
(seed less the settled value) over the seed's sigma, read for users with and without gradients.

## 2026-12-16: round 33 assembled (the mend 8d803b1, int 3015610 merged by fbda35a)

The mend is commit 8d803b1. Int at 3015610 (the keep-test form, card KTF; the code-bias gap's antenna corrections,
card CBG) is merged into the branch by fbda35a: the ledger JSON, `NetworkConfigTypes.hpp`, `GnssConfigLoadNetwork.cpp`,
`CARDS.md` and the config dump merged without conflict; the ledger view was re-rendered from the merged JSON and the
config dump regenerated (equal to the merged file). The four verifies of `docs_record.py verify` and
`nom_epoch_lint.py` pass on fbda35a.

Plain Debug build of fbda35a: no error; 3 warnings, all C4828 (a character in a source comment), the three of rounds
31 and 32. The 2 new cases of the mend and the 80 of the plane, seed, product and tail suites pass; the full suite in
six shards, 6,458 cases in 917 suites: 6,352 passed, 106 skipped, 0 failed (223 s wall). Records:
`D:/GnssProcessorSupport/gates/regional_wire_1216/` (`build_dbg_*.out`, `new_cases.out`, `suite.out`). The plan of
build round 33: `D:/GnssProcessorSupport/gates/merge_1216r33/PLAN.md`.
