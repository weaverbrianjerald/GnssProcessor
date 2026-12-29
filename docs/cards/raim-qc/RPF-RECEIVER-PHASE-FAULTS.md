# RPF: receivers whose phase is steadily off (BOR1's quarter cycle, the JAVAD pattern)

**STATUS**

- **id:** RPF
- **topic:** raim-qc
- **status:** open
- **summary:** Opened 2026-12-08 from three desk readings on the 2026 days 143 to 147 and 153 to 155. (1) BOR100POL's GPS
  phase is a quarter of a cycle off (2.7 cm ionosphere-free) on about a third of its passes; nothing in its file marks
  such a pass. (2) Three JAVAD TRE_3 DELTA receivers with old firmware (WTZZ00DEU, BADG00RUS, SVTL00RUS) share a pattern of
  steady offsets, about 1 cm on G25 and G29; holding G25 costs WTZZ about 3 cm of height in one hour of day 145.
  (3) Other steady offsets are rare: 7 of 709 GPS links over 1 cm. The GPS-only network without BOR1 was then run: no
  integer differs, and by its lines it does not settle sooner on the whole. The two-system networks without BOR1 hold no
  different integer either, and the users' 272 starts on them show neither harm nor gain. No code. BOR100POL leaves
  the networks of the 12 field reference files since 2026-12-17, by the author's words "Yes, all four" (last heading).
- **dates:** 2026-12-08; 2026-12-17 (BOR100POL out of the reference files)
- **knobs / posture:** since 2026-12-17 `network.stations` of the 12 field reference files of the integer-fixing
  posture without BOR100POL (57 stations on 2024 day 129, 54 on 2026 days 143 to 147); the frozen and BeiDou
  lineages keep it.
- **code:** none.
- **run dirs:** read: `C:/GnssProcessorSupport/runs_b8` (networks BA8N, GPS only, and GE8, two systems) and
  `D:/GnssProcessorSupport/runs_hft` (the networks without BOR1: `_rap_nob_*` GPS only, `_rap_geb_*` two systems); run:
  `D:/GnssProcessorSupport/runs_nobor1` (the users' starts on `_rap_geb_*`), engine m1207r30. Pages and scripts:
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/` (`RX_SAT_PHASE_OFFSETS.md`, `BOR1_QUARTER_CYCLE.md`,
  `WTZZ_145_FULL_HOLD.md`, `NO_BOR1_ROWS.md`; scripts `rso_*`, `bq_*` and `wz_*` in `gjw_build/`, and `nbr_*`) and
  `D:/GnssProcessorSupport/gates/treehigh_2026-12-08/` (`NO_BOR1.md`, `NO_BOR1_GE.md`).
- **source:** the managing session's orders of 2026-12-08 (decisions S101, S105, S106 and S108).

**Outcome.** Open; no code. BOR1's GPS phase is a quarter of a cycle off on about a third of its passes in 2026.
The fault is BOR1's own, and nothing in its file marks a pass. Three JAVAD TRE_3 DELTA receivers with old firmware share offsets
of about 1 cm on G25 and G29, which costs WTZZ height. Other steady offsets are rare. Without BOR1 no network holds a different
integer, and the two-system users show neither harm nor gain. BOR1 leaves the networks of the reference files since 2026-12-17
(the author's words); any correction or noise floor by receiver is the author's.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

Offsets are ionosphere-free, in cm, unless another unit is given; plus means that the phase reads too far. Days are of 2026 unless
the year is given.

## 1. BOR1's quarter cycle

### 1.1 Shown

BOR1 was differenced against POTS (273 km) and WROC (129 km) from the RINEX phases and the orbits alone, with no network in the
reading. Passes of two hours and over (a pass over 08 or 16 h counts twice):

| pair | days | passes | whole | a quarter off | neither |
|---|---|---|---|---|---|
| BOR1 less POTS | 2024, 128 to 132 | 202 | 197 | 0 | 5 |
| BOR1 less POTS | 2026, eight days | 334 | 204 | 122 | 8 |
| BOR1 less WROC | 2026, eight days | 317 | 181 | 112 | 24 |
| POTS less WROC | 2024, 128 to 132 | 196 | 192 | 1 | 3 |
| POTS less WROC | 2026, eight days | 309 | 298 | 2 | 9 |

- **It is BOR1's own.** LEIJ and PTBB in place of POTS give the same, and the neighbours do not
  show it among themselves (last two rows of the table).
- **It is a quarter of a cycle on L1, L2 and L5 alike,** so no other choice of signal avoids it. The narrow-lane fraction of
  L1C with L2W, L2X and L5X is +0.251, +0.251 and +0.254 on such passes and within 0.004 of zero on the others; the wide lanes
  are whole. It is not 2.7 cm of range: L1 less L2 differs by -1.59 +- 0.31 cm (WROC) and -1.51 +- 0.29 (POTS), where a quarter
  cycle on both bands gives -1.35 and a range error gives 0.
- **A pass keeps its state** from low in the sky to setting, and over midnight from one file into the next (21 of 21 passes read
  surely).
- **The same satellite may have the other state on the next day.** At the same hour of the next day, 48 of 113 quarter passes
  are whole and 52 of 196 whole ones are a quarter off. Six satellites are never off (G01, G02, G04, G07, G18, G25); G11 is off
  in 15 of 16 passes. A fixed list of satellites would not do.
- **It began between May 2024 and May 2026.** Receiver (Trimble NETR9, firmware 5.45), antenna and converter program are the
  same in both years, and so are the reader and the signals.
- **Galileo at BOR1 is clean** on all eight days (00 to 08 h read).
- **JOZ2 is clean,** a NETR9 with firmware 5.50, in both years.

Which of BOR1's two groups is the true one cannot be read from differences. The larger is called whole here.

### 1.2 Nothing in the file marks a pass

The signals, their strength and the loss-of-lock flags are alike on both kinds of pass. The network uses L1C and L2W at BOR1 from
the first epoch to the last, so no change of signal is behind it. The header's one GPS phase shift line (L2X by -0.25) is the same
in every file and is not applied. L2W less L2X is whole on every pass, to 0.006 cycle, as card
[L2Q](../../record/refound/L2Q_l2c_l2w_quarter_cycle_2026-11-06.md) found at every station in 2024.

### 1.3 Only likely, or not known

- **Likely: the state is set when the receiver takes up the satellite.** The start of a pass, below 12 degrees, was not read.
- **Not known: the cause.** Nothing in the files shows a changed set-up between 2024 and 2026. SBAS L5 and BeiDou B2I, missing in
  some or all of the 2026 files, are no sign of one: SBAS L5 is back on days 153 to 155 with the quarter still there, and JOZ2
  lost B2I as well. Two groups of tracking channels a quarter cycle apart would look like this, but that is a guess.
- **Not known: the date,** closer than the two years. No BOR1 file between the two sets is on the machine.

### 1.4 What it does in the network

- **Links refused for hours.** The ring fix allows a fraction of 0.20 cycle. In the GPS-only networks, 64 links with a sure float
  are refused for half an hour or more on the eight days; 17 are BOR1's, at 0.21 to 0.32, and no other station has more than 6.
- **Tree links a quarter off.** BOR1 is the root of the GPS tree on days 143 to 147, in both networks. At the start, two or three
  of the eleven satellites that hang from it are on a quarter pass. A tree link's integer is taken as it stands, so the error goes
  to every link that crosses it. BOR1 to G15 on days 143 to 147, noted in card [HFT](../network-vehicle/HFT-HIGHEST-LINK-TREE.md)
  section 8, is one of these.
- **BOR1 to G10 on day 146 is likely another matter** (card [TET](../network-vehicle/TET-TREE-EDGE-TEST.md)). It is in BOR1's own
  phases (-3.1 cm), but with the opposite sign to every quarter pass. A slope of the air remains possible.

### 1.5 A rule from the network's floats, described only

A link is marked when it is not held, its stated sigma is under 0.07 cycle and its fraction stays between 0.20 and 0.30 with one
sign for 60 minutes. A station is named when two of its links are marked on one day. Read on the eight days, first six hours:

| networks | links marked, of 8,016 link-days | of them BOR1's | days BOR1 is named | other stations named |
|---|---|---|---|---|
| GPS only | 16 | 14 | 143, 145, 153, 154, 155 | none |
| two systems | 21 | 20 | 143, 145, 146, 153, 154, 155 | none |

Its limits:

- **It names the station, not the passes.** In a 30-minute form it marks 12 of BOR1's 55 quarter passes in the GPS-only networks
  and 20 in the two-system ones. On day 155 it marks whole passes, because the network had taken the quarter group as zero.
- **It sees neither tree links nor held links.** The tree's are the ones whose error spreads.
- **It comes late:** about two hours into the run at the earliest.
- **It is not tested.** It was read on the days BOR1 was found on, with one such station among 55. The simulator, which has none,
  gives no mark in the 30-minute form.

## 2. The JAVAD TRE_3 DELTA with old firmware

**Shown: three receivers share one pattern of offsets by satellite, and eleven of the same model with firmware 4.6 do not.** That
the firmware makes it is only likely.

| station | firmware | pattern |
|---|---|---|
| WTZZ | 4.1.03 | G25 +1.08, G29 -1.10 (against WTZR and WTZS, at 1.6 and 67 m) |
| SVTL | 3.7.2 | G25 +1.41, G29 -0.98; 14 satellites, correlation with WTZZ's 0.89 |
| BADG | 3.7.10 | 12 satellites, correlation 0.89 |
| LEIJ, ARHT, QUIN and eight more | 4.6 | none (LEIJ: -0.01 and -0.02) |

- **At WTZZ it is on L2:** G25 reads -4.9 mm on L2 and +1.2 on L1, the same on eight days. The civil L2 signal gives the same.
- **It is neither the antenna nor the surroundings:** G25, G12 and G29 all pass within 7 degrees of the zenith and read +1.1, -0.4
  and -1.1 cm. Galileo is free of it.
- **WUH2 less WUHN shows the pattern too** (31 satellites, correlation 0.90), though neither is this model. Which of the two
  carries it cannot be told.

**What it costs WTZZ.** G25's integer is right, but whenever G25 is held its 1.08 cm goes into the position. The user's start at
03:00 on day 145, height in cm by half hour, from the held integers:

| from | as held | G25 left out | G25 corrected by 1.08 cm |
|---|---|---|---|
| 03:30 | -3.4 | -1.6 | -0.1 |
| 04:00 | -2.9 | -1.7 | -0.2 |
| 04:30 | -1.6 | -1.1 | -0.6 |

Over the eight days the half hours' heights have an rms of 2.03 cm as held, 1.27 with G25 corrected and 1.79 with every GPS
satellite corrected. The rest of WTZZ's height course through the night is not explained. The user's ratio threshold does not
decide it: the 05:00 start of the same day, at a threshold of 5 with G25 held, stands as far off.

## 3. Other steady offsets are rare

Post-fit phase of links with a known integer, after the first hour. A link counts if it was read on five days or more (users four),
and as steady if its sign is the same on every day.

| GPS links | read | steady over 0.5 cm | over 1 cm | over 2 cm |
|---|---|---|---|---|
| GPS-only networks | 709 | 40 | 7 | 0 |
| of these, at a mean elevation of 35 degrees and over | 455 | 13 | 2 | 0 |
| two-system networks | 705 | 38 | 5 | 0 |
| users (the 17 receivers and WTZZ) | 202 | 3 | 0 | 0 |

- **The seven over 1 cm:** CPVG G24 +1.91, G15 -1.40 and G27 +1.20; SVTL G25 +1.41; URUM G25 +1.40 and G24 -1.15; KOKV G28 -1.15.
- **The ordinary steady part goes with the place in the sky,** not with the receiver. Galileo's offsets agree between days ten
  apart, when it is back at the same sky (correlation 0.49), and not otherwise (-0.01).
- **Galileo:** none of 257 network links and none of 139 user pairs is steadily over 0.5 cm.
- **They explain almost none of the doubted holds:** URUM's in part, and nothing at MAJU, SGOC, WUH2 or POHN.
- **Not seen by this reading:** links never held, the first hour, and an offset that all stations share on a satellite.

**COCO's low links on days 153 and 155 are the air, not the receiver.** These are the wrong holds of the elevation mask at 10
degrees (card [HFT](../network-vehicle/HFT-HIGHEST-LINK-TREE.md) section 9). On those two days the satellites of both systems low
in the south-west read long, mean +4.5 cm on G15's path (8 passes); on the other six days the mean there is +0.4 (20 passes).
Shown: the offset goes with the day and the direction, across satellites. That it is the air is inferred from that.

## 4. The GPS-only network without BOR1, 2026-12-08

Run by the session of card HFT on all eight days, 6 h, against the GPS-only networks with BOR1; the figures are from its page
`NO_BOR1.md`.

- **No integer differs:** every integer that both runs hold is the same on all eight days, tree links included.
- **The quarter cycle does delay satellites.** The 12 that hang from BOR1 on a quarter pass settle at minute 27.75 (median)
  without it and at 42.75 with it. The 26 that hang from BOR1 rightly go from 33 to 31.5.
- **On the whole it is not sooner, by the lines.** Fewer unsettled satellite-minutes on six days of eight were asked; it has five.
  They fall by 6.7 % in all, and by 1.4 % without day 146. That day is mended by luck with the new root's link to G10.
- **The root matters, not BOR1's data.** With BOR1 kept and another root the network settles alike, to 0.1 %. That form would be
  stopped on day 147, by a wrong hold of MAJU to G14 for 54 minutes.
- **Read beside:** the held share falls by up to 0.42 point on days 144, 146 and 147, about half of it a matter of counting, and
  the built-in user (WTZZ) is 48 mm worse in hours 3 to 6 of day 146.

## 5. What is open, and whose it is

| question | whose |
|---|---|
| Does BOR1 stay in the reference files? | the author's |
| A correction of the phase by receiver identity (BOR1, the JAVAD pattern)? | the author's |
| A noise floor by receiver identity? | the author's |
| The two-system networks without BOR1, and the users' starts on them | being run, 2026-12-08 |

## 6. The two-system network without BOR1, 2026-12-08

The networks of section 5's last row are in: eight days, 6 h, against the two-system networks with BOR1 (card
[HFT](../network-vehicle/HFT-HIGHEST-LINK-TREE.md) section 11). The users' starts on them follow. No integer differs in either system.
By the letter of its lines the form is stopped, by one epoch: on day 154 URUM to G11, held wrong in both runs on the same integers, is
released 30 seconds later without BOR1. Galileo, clean at BOR1, loses nothing by its line. The 12 satellites on a quarter pass settle
at minute 27.5 (median), 37.25 with BOR1, and GPS has 5.7 % fewer unsettled satellite-minutes, 1.8 % without day 146. Nothing is armed.

## 2026-12-08, 13:03: a fourth kind, by direction

- **E29 at WUH2** reads up to 9 cm long on its path from 21 to 36 degrees on days 143 and 153, and not elsewhere in the sky: an error of the
  receiver's side that goes with the direction and is not steady by satellite. The cause is not found (card
  [DFG3](../../record/cards/user-ar/DFG3-USER-RATIO-THRESHOLD.md)).
- **Correction to section 2:** "the 05:00 start" is the five-hour start, which begins at 01:00.

## 2026-12-08, 13:23: the users' starts on the two-system networks without BOR1

The last row of section 5: the 17 receivers on the eight days, 3 h and 5 h (272 starts), on the networks of section 6 and against the
same starts with BOR1, at a ratio of 4 (`NO_BOR1_ROWS.md`; the lines, written before the runs, in `NO_BOR1_ROWS_SPEC.md`). WTZZ is
apart, so the lines are read on 256 starts.

**No harm, and no gain by the lines.** The users' starts give no reason to keep BOR1 in the network. Nothing is armed.

| line | with BOR1 | without | |
|---|---|---|---|
| S1: held sets that read wrong (272 starts) | 0 | 0 | met |
| S2: settled over 2 cm worse | | none (worst +0.29) | met |
| S3: first lasting hold sooner, later (the same epoch at 214) | | 22, 20 | met, as chance gives (0.88) |
| G1: late (over 30 min) or never | 26 | 27 | not met |
| first lasting hold at 50, 75, 90 %, min | 12.5, 16.0, 31.0 | 12.5, 17.0, 31.5 | |
| G2: settled error at 50, 75, 90 %, cm | 1.47, 2.01, 3.10 | 1.48, 2.00, 3.10 | met |
| G3: minutes over three stated sigmas | 702.0 | 673.5 | met, by one start (147_utqi 5 h), likely by chance |

- **One effect is BOR1's own: day 146 at 01:00.** G15 hangs from BOR1 on a quarter pass and has not settled, so the users' phase on it
  restarts at every epoch. Without BOR1 it has settled: ASCG holds at 16.5 minutes for 41.5, HARB at 9.0 for 14.5.
- **Galileo pays a little there.** Over the network's first three hours it is level, as section 6 has it (1,268.5 unsettled
  satellite-minutes to 1,270.0 on day 146). But the 5 h users start at minute 60, and E27, E29 and E30 settle at 69.5 minutes for 62.5.
  After minute 60 Galileo rises from 36.5 to 57.5 satellite-minutes, and GPS falls from 149.0 to 101.0.
- **WTZZ,** 457 km from BOR1, does not change: 14 of its 16 starts hold at the same epoch, two an epoch later.

### How the held sets were judged

None of the 8,199 arcs is wrong: 913,494.5 satellite-minutes are right, 685.0 not judged (low, or under 10 minutes).

- **Against the baseline's integers,** with the shift between the two networks taken out, all are right but 19 arcs. These are the
  check's own fault: it takes one shift for each half hour, but a network may count a satellite's cycles anew within one (G01 and G03 on
  day 143, G21 on 146). Read epoch by epoch, the shift is the same at every receiver, at all 15,931 pairs and epochs with two or more.
- **Where the baseline does not hold the arc,** the reading against the other held satellites is at most 0.20 cycle.
- **The 3 h against the 5 h start:** of 14,176 pairs of satellites that both hold, 13,060 have the same integers and 1,116 differ by
  a turn of the wind-up that the phase shows. None disagrees.

### The candidate, if the author takes BOR1 out

Whether BOR1 leaves the reference files is the author's. The runs without it, all on days 143 to 147 and 153 to 155:

| | in |
|---|---|
| the GPS-only networks | `D:/GnssProcessorSupport/runs_hft/_rap_nob_n<day>_6` |
| the two-system networks | `D:/GnssProcessorSupport/runs_hft/_rap_geb_n<day>_6` |
| the two-system users' starts | `D:/GnssProcessorSupport/runs_nobor1` |

Not run: the GPS-only users' starts.

## 2026-12-17, about 14:00: BOR100POL out of the reference files

**Armed.** BOR100POL leaves `network.stations` of the 12 field reference files of the integer-fixing posture,
through the manifest and the generator (branch `arm/four-2026-12-17`):
- golden_field_refound pins its base's 2024 list (day 129) without it, 57 of 58 stations; golden_field_gps_refound
  takes that list;
- the 2026 day files golden_field_n143..n147_refound pin their lists without it, 54 of 55; the GPS-only day files take
  them.

It is the last entry of every list, so no other station moves. The frozen lineages `golden_{field,sim}_rf0hv18`, the
BeiDou lineage and the retired files keep it. One rule for every station list: it leaves the 2024 list too, where it
was clean (section 1: no quarter pass in 202 passes of days 128 to 132 of 2024); that day is not run without it.

By the author's words, "Yes, all four" (2026-12-17, 12:51, relayed by the managing session), in answer to
`D:/GnssProcessorSupport/gates/FOR_THE_AUTHOR_1217.md`, decision 2. The same answer armed, on the same branch, `network.closed_loop.keep_test_form` = `applied_iono_free` (card
[KTF](../../record/cards/user-ar/KTF-KEEP-TEST-FORM.md)), and `processing.ssr_max_age_s` 20 and
`estimation.cycle_slip.windup_restart_refloat` for the built-in user (card [U1S2](../user-ar/U1S2-OUTAGE-IS-A-LONG-SKIP.md)).

**Named nowhere else, but elected.** No file names BOR100POL as the clock datum (MBAR00UGA), the built-in user
(WTZZ00DEU) or the chain's datum receiver (`network.phase_datum_eq34_receiver` is unset). The code elects that receiver
(`electDatumReceiver`: the configured one, else the sticky vote, else the remembered one, else the highest coverage),
and on 2026 days 143 to 147 it elected BOR100POL for GPS in every network of record (the `r1` column of
`network_chain_edges.csv` in `runs_b8/_rap_GE8_n14x_6` and `_rap_BA8N_n14x_6`); on days 153 to 155 it elected MBAR00UGA,
and on 2024 day 129 CAS100ATA (`runs_ge/_rap_BIF_f129_6`, `runs_gps/_rap_gps0_f129_6`). Without BOR100POL the networks
elect FFMJ00DEU on days 143 to 146 and GOP600CZE on day 147 (`runs_hft/_rap_geb_*`, `_rap_nob_*`). Those runs carry the
change of root: no network integer different on any day (sections 4 and 6), the two-system networks' GPS satellites
sooner settled (9,810 to 9,252.5 unsettled satellite-minutes, Galileo level).

**Left to do.** The GPS-only users on networks without it were never run. The rows of record move at the rerun of
2026-12-17 (`gates/ge_port_2026-12-06/RERUN_PLAN_1216.md`), whose core is without BOR100POL and whose second set keeps it
at the day's keys, so that its effect and the keys' stay apart.

The proof that nothing else moved: every file of `config/golden` compared before and after
(`D:/GnssProcessorSupport/gates/arm_four_2026-12-17/diff20.txt`): the 14 files differ by the three keys and, in
the 12 field files, by BOR100POL alone (every other station equal); the frozen lineages, the BeiDou lineage and the
retired files are byte-equal. Verifies: `scripts/docs_record.py verify`, `scripts/make_golden_config.py --verify`,
`scripts/config_posture_check.py --verify-loader` and `tests/support/gen_config_dump.py --check`.
