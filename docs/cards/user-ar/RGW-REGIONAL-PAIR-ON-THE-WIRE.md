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
  with the events of the wire counted. Both keys default off. Build round 33 (engine m1216r33, 2026-12-16): the wire
  equals the log folder to the byte on Oregon (GPS: 14 and 98 starts; GPS + Galileo: 14 starts); the re-anchor
  condition is replaced by the managing session's ruling of the same day. Version 2, the live tail (the `Z` record,
  the user's handover of network epochs; keys `network.emit_epoch_end`, `network.closed_loop.epoch_wait_s` and
  `replay_latency_s`, default off), coded the same day and built in round 34a (engine m1216r34a): keys off it equals
  round 33; a user waiting 30 or 60 s equals the user at latency 0 on 112 starts. Mends of 2026-12-17 on the branch
  (round 34b): out-of-order records dropped, an epoch off the network's grid never run, the pair ended by a changed
  `K` block or `S` posture. The live user (2026-12-17, `network.closed_loop.live`, default off; int f6f24e3, engine
  m1217r34c): the replay's user on the live path, entered from the same file through one module; with the rehearsal's
  shared clock (`network.pace.*`, default off).
- **source:** the managing session's order and rulings of 2026-12-16 on the desk study
  `D:/GnssProcessorSupport/gates/oregon_ge_2026-12-16/REGIONAL_WIRE_SPEC.md` ("accepted, with a smaller version 1").

**Outcome.** Since 2026-12-28 the wait of version 2 (`network.closed_loop.epoch_wait_s`) stands at 90 s in the 14 reference files (last section); the regional pair itself stays off. Version 1 coded and merged into int on 2026-12-16 (fa9d826); engine m1216r33. With both keys off it equals
m1216r32 on 46 runs; with them on, the wire-fed user equals the log-fed user to the byte on Oregon (GPS: 14 and 98
starts; two systems: 14); the pair costs 23.8 KB per 30 s epoch on two systems. Two counts replace the re-anchor
condition before arming (the managing session's ruling). Version 2, the live tail (int 6126858, engine m1216r34a): with
its keys off it equals round 33, and a user waiting 30 or 60 s for each network epoch equals the user at latency 0 to
the byte on 112 starts. Round 34a found an out-of-order product read wrong and a changed station list unnoticed;
the branch mends both (the pair ends at a changed `K` or posture) and never runs an epoch off the network's grid.
The live user (int f6f24e3, engine m1217r34c) equals the replay on round 33's 46 runs but for its settings line, and on
COVL's SBF file holds the same integers at the same epochs as the RINEX replay, within 3.0 mm after the first hold.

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

## 2026-12-16: round 33, engine m1216r33, the tests of version 1 (4.1 to 4.3, 4.5, 4.7)

Engine `gnss_processor_m1216r33.exe`, sha256[:16] 2b1777d92b3f5f59, Release of int `fa9d826` (this branch merged onto
790a0b3, which holds the RINEX 2 intake fix). Records: `D:/GnssProcessorSupport/gates/merge_1216r33/` (`ROUND33.md`,
the comparers' logs and JSON, the run and check scripts `r33_run.py`, `r33_compare.py`, `r33b_run.py`,
`r33b_check.py`, `r33b_marks*.py`); runs in `D:/GnssProcessorSupport/runs_r33`.

**4.1, the keys off.** Round 32's 46 runs (3 networks, 43 users) on m1216r33 against m1216r32: 46 of 46 equal, every
exit 0; 4,575,997 log lines and 317 other files compared (9 differ in timing columns only). The only moves are two
run-start lines of the 3 networks, each allowed once a file: the stations' gradient line of the mend
(`Network stations: tropo_grad=off (...)`, in `gnss_config.log` and `stdout.txt`) and the RINEX 2 intake's line
(`... 28 station(s) had a code renamed: 0 from RINEX 2 files [], 28 from RINEX 3 files`, 0 stations on the sim). No
user moved a line. The plain Debug suite at fa9d826: 6,464 cases in 918 suites, 6,358 passed, 106 skipped, 0 failed;
`gnss_simulator_selftest` 99 of 99.

**4.2, the producer** (orgG, GPS only, 24 h, days 316 and 318; bases `runs_oge/_rap_OGP_n<day>_24`). X (m1216r33,
`emit_link_iono` and `emit_zwd` on), Y (m1216r33, both off), Z (m1216r32, `emit_link_iono` on); every exit 0.

- (a) X's product less its K, L and W lines and the S line's `liono=1`, `zwd=1` and `tropo=` tokens equals Y's: 0 data
  lines differ on either day; every other file of X equals Y's. The network does not move with the records on.
- (b) X's K and L lines equal Z's (1,033,952 lines on day 316, 1,032,838 on day 318); X less W and its two new tokens
  equals Z's product.
- (c) Every W line equals its `network_zwd.csv` row as text (129,324 and 129,181 rows, 2,880 epochs a day, 0
  unequal), and each emitted epoch carries exactly the trace's stations.
- (d) K equals `network_stations.csv` without role held_out (45 stations, none held out).
- The token reads `tropo=gpt3/nmf/off`.

**4.3, the user, file against wire** (case (c-a), row RQc99, on X of each day). F: every source "file" (X's logs);
W: `iono_source` and `zwd_prior_source` "wire" (X's product). On the 14 named starts every file of W equals F's to
the byte and every log line is equal apart from the source lines (the run-start lines that name the source, the
wire's run-end line, and the posture line's source). The seed line, the rule line and every run-end counter are
equal; the refusals are equal on both paths (316_09_p381 at 91.7 km and 316_03_cabl at 107.5 km: "OUTSIDE: no seed
for the run"). 14 of 14. The row does not write `state_trace.csv` (`logging.enable_state_trace` off); the 14 pairs
again with only that key added on both sides: `state_trace.csv` equal to the byte, 14 of 14, and the key moves no
other file. Then the 98 starts: 98 of 98 equal. The file-fed row on m1216r33 also equals the case (c-a) row of record
on m1216r32 to the byte (five trace files on each of the 98 starts), so every grade of case (c-a) holds for the wire.

**4.5, the readers.** (a) m1216r32 replays X316's product: it completes with "had malformed line(s); parsing
continued past them (2880 epochs recovered)", and every output equals its run on the same product without the W lines.
(b) `zwd_prior_source` "wire" on Y's product is refused at init: "the product carries no wet delays (no zwd=1 on its S
line: network.emit_zwd off at the producer)". (c) The token changed to `gpt3/vmf3/off` or
`standard_atmosphere/nmf/off`: refused, the file path's text with the source named; `gpt3/nmf/on`: accepted, the
posture line stating "gradients: network on, user off: accepted, the seed is the zenith value".

**4.7, two systems** (the Oregon GPS + Galileo network of day 316, 45 stations, 24 h; the managing session's order
after the 98). X2: the file of `runs_oge/_rap_OGE_n316_24` (m1216r32b, records off) with both producer keys on, on
m1216r33. (a) X2's product less K, L, W and the three tokens equals the base's: 0 data lines differ in 2880 epochs;
every trace equal apart from the run summary's thread columns (X2 ran with one OpenMP thread under the round's
launcher, as every network of rounds 32 and 33 did, the base with 4; the per-station stages are thread-count-invariant
by design and the products agree to the line). (c) W equals `network_zwd.csv`: 129,324 rows, 0 unequal. (d) K = the
45 stations. Links: GPS 1,033,907 (908,024 with the integer flag), Galileo 825,412 (723,513). The users: case (c-b)
(the full pair) on 14 starts of day 316 (the 7 named starts of that day and the 7 of day 318 at the same site and
hour on day 316, a duplicate moved to the next hour of its site), file against wire with the state trace on: **14 of
14 equal to the byte**, every file and every log line apart from the source lines; the file form also equals case
(c-b)'s user on the base network in its five traces on all 14. Sizes per 30 s epoch, measured (median, largest):
`L` GPS 12,426 B (15,919; 359 links), Galileo 9,693 B (14,930; 283 links), both 22,214 B (29,095); `W` 1,575 B; the
pair 23,765 B (30,670), within 10 % of the desk study's 26,160 B (fewer Galileo links: 283 against 358); `K` 2,430 B
once; today's two-system wire 4,686 B. The pair adds about 790 B/s (6.3 kbit/s) to about 156 B/s; the day's product
82.0 MB against 13.5 MB. Re-anchor reading, two systems: 3,262 marks, 1,108 at an active correction, 1,102 left
active. Records: `ROUND33.md` section 4.7, `check_b47n.log`, `check_b47.log`.

**The re-anchor reading.** The wire's run-end line counts the satellite-epochs at which a producer re-anchor mark (an
`R` record, a code-bias counter step in a `B` record, `E` datum_changed) meets a plane correction active at the
previous epoch. The condition of this card read 0. It reads: over the 14 named starts 2,022 marks, 596 at an active
correction, 594 of them left active (0 to 61 a start); over the 98, 3,794 at an active correction, 3,781 left active,
at 84 starts. Every one carries a code-bias counter step; 80 also an R record and 80 an E datum change (420 and 420 over the
98). Recomputed from X's product and the users' `iono_file_trace.csv` (`r33b_marks.py`,
`r33b_marks_all.py`): equal to the counter on all 14 starts.

What the plane does at them (`marks_named.txt`, `marks7.txt`):

- At 589 of the 596 no link of the satellite loses its integer flag at the mark.
- The correction's 30 s step at a mark is of the size of its step without one: by start, a median of 1.8 to 17.1 mm
  at a mark against 2.6 to 15.3 mm without; maxima 10 to 48 mm against 14 to 66 mm.
- The step's departure from the pass's trend (the backward second difference of the correction, one pass being the
  satellite active with one plane reference) against the plane's error state (its 30 s step sigma, the square root of
  `err_q_m2`): at the 511 marks with a measurable pass, median 0.13, largest 2.91, none above 3; at the 14,495 epochs
  of the same passes without a mark, median 0.14, 27 above 3 (0.2 %), 1 above 5. Against the pass's own scatter of the
  same quantity (robust sigma): 17 of 511 marks above 5 (3.3 %) against 318 of 14,495 unmarked epochs (2.2 %). The
  marks are indistinguishable from ordinary epochs.
- The seven marks where a link lost its flag: two are at the plane's reference satellite (`plane_ref`; 316_03_ukia
  G12, 318_06_oakr G25), whose correction is 0 by construction and stays so. The other five (318_21_tdls G07 and G22 at
  595290, G22 at 596880; 318_21_ukia G22 at 595290 and 596880) lose one station's link (P02300USA at 595290,
  ONAB00USA at 596880): the plane drops that site (45 to 44, or 44 to 43 sites), stays active, and the correction
  continues its trend (for example 318_21_tdls G22: steps of -21, -18, -20, -14, -21 mm across the mark, its sigma
  falling smoothly from 0.041 to 0.035 m).
- How the five bear on the condition below: at each, one link of the satellite's 44 or 45 lost its flag, and the
  plane already treats that as a site leaving (the satellite keeps a plane on the remaining sites). In card NIW's case
  the re-anchor takes the flags from the satellite's links at every station, and the plane cannot be formed. The count
  of the ruling has to say which it counts; read here as "the satellite's links lose their flags" at the plane's sites
  as a whole (the plane losing the satellite, or its site count falling below the plane's minimum of 6), the five are
  site changes and meet the condition. Read as "any link", they are five active corrections across such a mark, and
  the count would need a site-change class beside it.

**Ruling of the managing session (2026-12-16).** The condition "0" was set on card NIW's case, a re-anchor that takes
the integer flags from a satellite's links. The marks on orgG are another kind: code-bias counter steps that leave the
slant ionosphere and its flags in place, with corrections that move at a mark as they move without one. A release
keyed on them would remove sound corrections, so there is none. What replaces the condition, measure only, in the
same run-end line at the next build that touches this file: the marks at an active correction counted by whether the
satellite's links lost their flag, and by whether the correction stepped beyond its own scatter (against the
correction's own steps in that pass, at the level of the plane's error state), with the plain code-bias count beside
them. The condition before arming then reads: no correction active across a mark at which the links lose their flags
or the correction steps beyond its own scatter. First evidence that it holds: the seven above, and none of the 511
marks departs from its pass's trend by more than 3 of the error state's step sigma.

To do at that build: the two counts in `regionalCountReanchor` (`NetworkRegionalWire.cpp`), with the definition
measured here (the backward second difference against the square root of `err_q_m2`, the threshold set from the
unmarked epochs' distribution) and a unit case at each edge.

## 2026-12-16: version 2 (the live tail) coded, and build round 34a (engine m1216r34a)

**Version 2 coded** on branch `user/live-tail-2026-12-16` (commit dfb38ab, merged into int as 6126858), keys off:
the `Z` record that ends an emitted epoch (`network.emit_epoch_end`; the `zend=1` token; `K` again at a periodic
contract re-broadcast only under this key), the user's handover of network epochs
(`realtime/NetworkEpochHandover`: one queue, five states (Complete, Withheld, Between, Waiting, Missed), one
function that hands over the records and heartbeats at or before the epoch t_n, in file order; the keys
`network.closed_loop.epoch_wait_s` and `replay_latency_s`), the replay loop of `ApplicationConsumerReplay.cpp`
rebuilt on it, and the pair's tables filled at each handover. Design and as-built notes:
`D:/GnssProcessorSupport/gates/regional_wire_v2/LIVE_TAIL_SPEC.md` (section 12). Section 3 item 1 above is this.

**Build round 34a** (`D:/GnssProcessorSupport/gates/merge_1216r34/ROUND34A.md`): engine
`gnss_processor_m1216r34a.exe`, sha256[:16] b591961a942079a1, the int tip bfa9aef (code of dfb38ab).

- **Keys off:** round 33's 46 runs equal at the same thread count (44 to the byte at 4 threads with the thread
  condition allowed; the two GE8 networks differ at 4 threads by the threaded algebra in 2 rows of
  `network_congruence.csv` at the first epoch, and equal round 33 strictly at one thread).
- **Latency 0 equals version 1:** 112 of 112 wire users (98 GPS starts, 14 two-system starts), every file.
- **Latency 30 and 60 s equal latency 0** (wait 90 s): 112 of 112 at each, every file that is not a log and every
  trace to the byte; every epoch complete; waits 30 and 60 s. The logs differ only in the lines that say how the
  tables were filled.
- **The producer with `Z`** (X316, 24 h): the product less `Z` and the token equals X316's to the byte; with
  `contract_rebroadcast_s` 3600, 19 repeated `K` blocks equal to the first. The users on both products equal round
  33's (one log line counts 20 `K` blocks).
- **Events** (7 starts, wait 90 s): one epoch removed and an `H` withheld are skipped, counted, and give the same
  traces to the byte; four removed epochs are four skips (this engine has no outage fallback). The position after a
  removed epoch: median 0.0 to 0.4 mm over the epochs after, but 0.6 to 3.8 mm 3D at the first epoch after (over 1
  mm at 4 of 7 starts), where the user's own observations of the skipped epoch are lost and, at two starts, the
  fixed set moves (up to 8.2 mm). A changed `K` at a re-broadcast is not detected (the first block's stations are
  kept). **An out-of-order product is read wrong:** the epoch written after the next is counted missed and its
  record, handed over after the next epoch's records, replaces them in the store (no time test there): at that
  epoch every satellite's clock is the older one. A late epoch in file order cannot be expressed on the replay path.

**Fixes after round 34a** (branch `user/live-tail-2026-12-16`, after 354c828; not in any engine yet): the handover
drops a record or heartbeat older than one already handed over (counted `out_of_order`); the end of the
observations gives no wait figure (counted, in place of an infinite largest wait). Commit 354c828 on the same
branch adds the outage rule on the replay path: a network epoch missed or withheld is skipped while the last
complete epoch is within the bound; past it the user runs without the pair, one event "outage", counted at both
edges.

**Who builds the outage fallback** (proposed by round22-prep to ge-user-gates on 2026-12-16; not yet answered when
this entry was written): the replay path's decision (`NetworkEpochQueue::decide`: Run, Skip, RunWithoutPair) is
round22-prep's (354c828). The key `network.closed_loop.outage_after_s` (default 90 s, in ge-user-gates'
`UserCarryConfig`), the observation buffer (`realtime/ObsEpochBuffer`), what the buffer and the carry do on each
decision (run, skip, run without the pair, the carry's stop in an outage) and the live path's wiring
(`RealTimeEngine` with the queue and the buffer) are ge-user-gates'. Whichever of the two branches is merged into
int second wires the key into the replay loop: 354c828 holds an infinite bound there, marked for that merge.

**Not built, kept here:** the station events of a changed `K` (a station moved or left out at a re-broadcast); the
satellites' return after an outage (4 network epochs, the managing session's rule): not in 354c828, its owner to be
settled with the split above.

## 2026-12-17: the mends after round 34a, the outage split agreed, a rehearsal specified

On branch `user/live-tail-2026-12-16` (after 354c828; not in any Release engine yet; round 34b takes them with
ge-user-gates' carry, in one engine):

- **c4472bf:** the handover drops a record or heartbeat older than one already handed over (counted `out_of_order`);
  an epoch decided at the end of the observations gives no wait figure (counted `decided_at_end`).
- **9cca83a, the grid rule** (the managing session's mend of 354c828): an epoch off the network's grid never runs, at
  any time; a missed or withheld epoch before the first complete one is skipped (counted); past the outage bound only
  the epochs on the grid run without the pair. Before two records are known the grid is the interval the user is told
  (the carry's `network.closed_loop.network_interval_s`), and without one no epoch is on it. A 1 s user through a
  5 minute outage runs 10 epochs, not 300; a 1 s user that starts before the product runs none.
- **6826bac, the end of the pair** (the ruling on finding 3, with its correction): a `K` block that differs from the
  first (a station gone, new, or moved by more than 1 m), or an `S` line whose `liono`, `zwd` or `tropo` differs from
  the first, ends the pair for the run at that record: no `L` or `W` row is used from there on (counted), one log
  line names the event, and the user goes on without the pair. Every other `S` field is not compared; repeated equal
  `K` blocks (Z2 of round 34a) keep the pair. **Open:** the full response, station events (enter, leave) of a
  changed `K`; field-blocking only once a producer can change its station list without a restart.
- Plain Debug `gnss_tests` on the tree of 6826bac: 6,480 cases in 919 suites, 6,374 passed, 106 skipped, 0 failed
  (445 s).

**The outage split, agreed** (ge-user-gates' answer after the entry above): the decision (`NetworkEpochQueue::decide`)
and its counters are round22-prep's; the key `network.closed_loop.outage_after_s` (now 120 s by default, measured on
card U1S: the carry's error 4.7, 5.8, 6.8 and 7.7 mm rms at 30, 60, 90 and 120 s), the observation buffer, the
carry and the live path are ge-user-gates'; the second to merge (the carry) wires the key into the replay path.

**Threads:** a network at 4 threads equals itself (stage a2 of round 34a: `GE8_n153_6` run twice, every file and
log line equal, `gates/merge_1216r34/ROUND34A.md`). From now on networks run and are compared at 4 threads.

**A live rehearsal specified** (`D:/GnssProcessorSupport/gates/regional_wire_v2/LIVE_REHEARSAL_SPEC.md`, the
managing session's order): producer and user as two processes on one machine, both paced on one clock (speed 1 or
10) from stored files, the product file growing; measured: the position's age at output, missed epochs, the updates
equal to the live path's file replay; events only a live run carries: a producer stall, a truncated and restarted
file, a user started in the middle. Missing in code: the producer's pace, the paced SBF input, the age column, the
live path's handover (ge-user-gates').

## 2026-12-17: the live user is the replay's user (`network.closed_loop.live`), round 34c, proof 2 on COVL

The managing session's order: the live path is entered from the same network-mode file the replay uses and builds its
user with `deriveClosedLoopConsumerConfig()`; what the replay driver did after the derivation moves into one function
both drivers call. Branch `user/live-rehearsal-2026-12-17` (5b5cb8f to 1f29231, int 5e81c86 merged in), merged into
int as f6f24e3; both keys default off.

- **The key `network.closed_loop.live`** (bool, default off, read in network mode only; its ledger row in 0eec5c8):
  `runNetwork` enters `Application::runClosedLoopLive` in place of the replay. A user-mode file keeps the earlier live
  path unchanged (`ClosedLoopLiveUser.AUserModeFileNeverReadsTheKey`); the loader refuses the key without
  `network.closed_loop.replay_products_path`, the product file the live user tails.
- **One module for both drivers, `app/ClosedLoopUser`:** the user's configuration (the derivation), the contract
  check, the engine's opening, the window (start offset, duration), the handover queue and its drain (the decision,
  `carried_on_arrival`, the flags of a skipped epoch, `bufferOutsideWindow`), the run-end lines. The replay driver reads
  the RINEX file and the finished product; `runClosedLoopLive` reads an SBF stream (file, TCP or NTRIP) block by block,
  joins the blocks of one time into one epoch and tails the growing product every 200 ms. The 1 s user of card U1S
  (7137e29) was carried into the module by hand. The loss-of-lock flags of a skipped epoch have one owner under each
  cadence: the module's carry under `every_epoch`, the engine's 1 s buffer under `network_epochs`
  (`ASkippedEpochsFlagsHaveOneOwnerForEachCadence`).
- **What the live user refuses** rather than run on something it cannot do honestly: an RTCM stream (its epochs are
  assembled inside the engine, not split out yet); `replay_latency_s` (a test delay of the replay); the regional pair
  from the wire at a wait of 0 (its tables grow at each handover). The realtime section's corrections and ephemeris
  streams are not read (a warning says so).
- **The settings line**, printed at the start of both paths: the user's ten settings that matter (ionosphere, wet-delay
  seed, keep tests, ratio, station check, cadence, wait, outage), so that a field log shows them
  (`TheSettingsLineNamesTheTenSettings`).
- **The rehearsal's clock, `network.pace.*`** (speed, anchors, a test-only stall; read in every mode, default off): the
  producer's batch epoch source waits for the clock before each epoch and reports its lateness (run-end line "Pace");
  the live user passes each SBF block on when the clock reaches its time (blocks before its start are passed over and
  counted) and writes `logs/output_age.csv` (kind, anchor, age in data and wall seconds; run-end line "Output age").
- **Two mends found by the first live runs:** the product tail erased each line as it was read, quadratic in the
  file's size, so a live user joining a long product stalled (1f29231: one erase per poll;
  `NetworkProductTailTest.AWholeFinishedFileInOnePollGivesEveryRecordInOrder`); the replay's inert-ionosphere warning
  was lost in the move and is back, printed by both paths (2fa302c).

**Proof 1, the configuration:** `ClosedLoopLiveUser.TheUserConfigurationOfBothPathsIsOneButTheInput` dumps the resolved
user configuration of both paths from the field reference file and finds it equal key by key except the input.

**Round 34c** (engine m1217r34c, sha256[:16] b6326c77ebdcae9e, Release of 1f29231, the code of f6f24e3;
`D:/GnssProcessorSupport/gates/merge_1217r34c/RESULTS_r34c.md`): plain Debug suite on 1f29231, 6,521 cases in 928
suites, 6,415 passed, 106 skipped, 0 failed; the four checks pass. The 46 runs of round 33: 43 users equal to m1216r33
but for one new line in `main_log.log` and `stdout.txt` (the settings line), no line gone; the networks equal (GE8 to
round 34a's 4-thread runs except timing columns, `products.txt` equal). The 1 s user's 18 starts and 2 controls: 20 of
20 equal to the byte. The events (U, R1, R4, WH, KC, OO, R8 at 7 starts): 49 of 49 traces equal to round 34b's engine.
Moving the replay into the module changes no output.

**Proof 2, COVL day 316** (`D:/GnssProcessorSupport/gates/live_rehearsal/PROOF2_COVL316.md`): the live user reading
COVL's SBF file unpaced with the finished two-system product, against the replay of the RINEX file, 03:00 to 06:00,
360 epochs.

| | 30 s, regional pair, wait 30 s | 1 s, no pair, wait 0 |
|---|---|---|
| num_fixed, n_held, gate | equal at every epoch | n_held equal at every epoch; one other fixing decision (357090) |
| first hold | 356850 in both | 357090 in both |
| integers, the pivot taken out | equal at 346 of 346 epochs | equal at 337 of 337 common epochs |
| positions after the first hold | median 0.22 mm, largest 3.0 mm, 3 epochs above 1 mm | median 0.36 to 0.45 mm by hour, largest 1.4 mm, 8 epochs above 1 mm |

Two causes, both shown: the SBF's phase carries more digits than the RINEX (0.001 cycle); and the live user's Galileo
pivot moves at 357090 because its ephemerides are those the receiver had (E31's newest 2,490 s old, barred by the
1,200 s toe spread of `PivotManager.cpp`), while the replay's BRDC file holds ephemerides before they were broadcast.
The managing session accepted the proof: "The live user is the replay's user".

**Open, found on the way:** R8 of the events (an outage run without the pair drops every satellite through the armed
out-of-date rule; the ruling: an outage becomes a long skip, ge-user-gates' branch `user/queue-long-skip-2026-12-17`);
a replay that reads the day's BRDC file knows ephemerides before they were sent; RTCM on the live path; an unpaced
live run against a growing file marks epochs missed; the live user closes an SBF epoch only when the next second's
block arrives, so every 1 s output is at least one second old (mend ordered 2026-12-17).

**The plain rehearsal** (two systems, speed 10, six hours): forecast pre-registered and accepted,
`D:/GnssProcessorSupport/gates/live_rehearsal/FORECAST_plain10.md`; launcher `rehearse.py` in the same folder; run
`D:/GnssProcessorSupport/runs_reh/reh_plain10`, started 05:53. Results follow in a later entry.

## 2026-12-17: the live user continues in card LVU

The plain rehearsal's results against its forecast, the epoch close (67e0f3c) and the RTCM input (b22e977, d0ba252,
0d4e32c; int 957b193) are in card [LVU](../realtime/LVU-LIVE-USER.md), with the live user's later results.

## 2026-12-26: a missing network epoch without and with `network.closed_loop.epoch_wait_s` (simulator, six receivers)

Network GE12 of the simulator without its epochs 03:20:30, 04:42:30 (the two changes of the pivots) and 05:30:00; engine m1222r50g; six receivers from 01:00 for five hours; forecast `D:/GnssProcessorSupport/gates/userside_1221/FORECAST_refill_night2.md`, reader `stub7/read_s7.py`.

| 18 cases (six receivers, three holes) | wait 0, as in the reference files | wait 90 |
|---|---|---|
| held integers at the first epoch back | none in 18 | as many as before in 17; one receiver 10 of 11, back after 2.5 minutes as in the run without a hole |
| held again as many as before | after 13.5 to 50 minutes | at once |
| first epoch back against the run without a hole | 0.5 to 2.9 m | at most 1 mm, 5 mm in the ten minutes after |

With the wait and nothing cut the positions are those of the control to 0.1 mm. As forecast, but for one receiver without the wait that took 50 minutes (30 forecast). Not covered: a slip inside the hole, a moving receiver, the live path, which refuses the wait. The key is the author's: page `D:/GnssProcessorSupport/gates/userside_1221/missing/DESIGN_MISSING_CORRECTIONS.md`.

## 2026-12-27: the wait of 90 s where nothing is missing (twelve receivers)

Twelve receiver starts of rerun F with `network.closed_loop.epoch_wait_s` 90, two systems and GPS alone, the simulator and 2026 days (list and forecast: `D:/GnssProcessorSupport/gates/userside_1221/adopt/`, `FORECAST_adopt.md`, WT): `closed_loop_trace.csv` is the same to the byte in
all twelve, every epoch complete, none skipped. So where no network epoch is missing the wait changes nothing, and where one is missing the section above holds. Until 2026-12-27 a network run with its own built-in
user refused the key at its start; branch `fix/user-rulings-2026-12-27` mends that. Missing before an arming: that code in the integration line, the full set once, a second reader.

## 2026-12-27: what stands before the wait of 90 s is armed

- **Met:** a network run with its own built-in user starts with the key (round 52, int 80f3eb2). Second reader newuser-fixes: agree (`D:/GnssProcessorSupport/gates/userside_1221/READER_newuser_arming.md`).
- **Missing:** the full set of 868 receiver starts once, by the managing session's word with the arming group after round 53. Page `D:/GnssProcessorSupport/gates/userside_1221/ARM_READY_wait.md`.
- **A receiver faster than the network** (read in the code, not run): with the wait its filter runs at the network's epochs only. Today a receiver at 1 s runs at every second and loses its integers once the last network record is more than 20 s old. Of a skipped second only the loss-of-lock flags are kept, so a slip without a flag is looked for over the network's interval. A position at the seconds between needs `network.closed_loop.cadence` "network_epochs" (card [U1S](U1S-USER-AT-ONE-SECOND-CADENCE-AND-CARRY.md)). The receivers of the record all lie on the network's 30 s grid.

## 2026-12-28: the wait of 90 s armed in the 14 reference files

`network.closed_loop.epoch_wait_s` 90, by the managing session on the author's word of 2026-12-27 ("adopt everything that is helpful"). It mends the case of the section of 2026-12-26 and changes nothing where no epoch is missing: the full set of 868 receiver starts, read on 2026-12-28 on the OSU cluster (Linux engine of round 53, its reference files): every table the same bytes at all 868 up to the network's last epoch. Second reader newuser-fixes: agree. Page `D:/GnssProcessorSupport/gates/userside_1221/ARM_READY_wait.md`.

What it changes for whom: the network's own user does not read it. A replay or live user skips a network epoch that is missing, keeps its states and integers, and runs over the gap at the next one. A receiver faster than the network computes at the network's epochs only; the seconds between come from `network.closed_loop.cadence` "network_epochs". Of a skipped second only the loss-of-lock flags are kept, so a slip without a flag is looked for over the network's interval. A receiver that follows a live product (`realtime.network_products_path`) refuses the key: it needs 0 there until its observation buffer exists.

**What it changes in two armings of the author,** at a single missing network epoch:

- **`network.closed_loop.drop_unrecorded` and `drop_unrecorded_phase_bias` (armed 2026-11-23)** leave out a satellite for which the network has sent no valid clock or phase bias. Until now one missing network epoch made every satellite such a one: the receiver left all of them out, deleted their ambiguities and lost every integer. With the wait the receiver does not compute that epoch, so the rule is not asked; it goes on acting on a satellite that is missing from an epoch the network did send.
- **`processing.ssr_max_age_s` 20 (armed 2026-12-17)** allows no correction older than 20 seconds. Until now that limit was what made every satellite count as missing, because at a single missing epoch the newest correction is 30 seconds old. With the wait the limit stays and no old correction is used; the receiver skips the epoch and goes on at the next one with its integers.

**When the network stops, the receiver stops.** 122 of the 868 starts (the simulator's of five hours) had been made to run 30 minutes past the end of their network's products. With the wait they end at the network's last epoch, 539 epochs for 600, and that much is the same bytes. Without it they go on for 61 epochs on old corrections and lose every held integer.
Rerun H begins these starts half an hour earlier, so the record has no such tail. Result files: `D:/GnssProcessorSupport/gates/hpc_1227/results/wait.txt` and `wait.tsv`; forecast LW in `adopt/FORECAST_adopt.md`, missed as written ("868 of 868 the same bytes") by these tails alone.
