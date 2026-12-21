# PCE: a change of a priori product, exact where the two products overlap, an event where they do not

**STATUS**

- **id:** PCE
- **topic:** network-vehicle
- **status:** open
- **summary:** At a change of product, whatever differences across it evaluates both epochs on one product where
  the two overlap, and treats the change as an event where they do not. Two sites. (1) The guarded clock anchor at
  CODE's daily clock file (00:00:00, read at two midnights of 2026): every satellite's a priori clock steps (per
  satellite, GPS median 1.0 and 1.2 cm; Galileo median 1.9 and 3.3 cm, largest 6.7 and 9.7 cm), the anchor lets the emitted correction take 6 % (GPS) and
  19 % (Galileo) of it in that epoch, no instrument marks it, and the users receive it as a lasting jump. (2) The IF
  time-difference detector at a predicted orbit file's handover, where satellites without a predicted orbit fly the
  broadcast one: a station whose reference satellite is one of them has its reference reset; the same detector reads
  a large step of the daily clock file as a cycle slip. Pre-registered
  2026-12-18 on the managing session's orders after the desk page
  `D:/GnssProcessorSupport/gates/week_roll_2026-12-18/MIDNIGHT_STEP.md`. Not built.
- **dates:** 2026-12-18 (pre-registration: the two sites, the bars, the design, the proofs, the triage, the open
  rows; the null, 2026 day 144 into 145, which shows the same burst without a week roll).
- **code:** not built. The fold and its two edges would sit in `network/solve/ClockAnchor` (the guarded temporal
  anchor of the satellite clocks); the product each clock sample comes from in the clock index of
  `corrections/GnssCorrections` (`interpolateClock`); the broadcast record switch is already mended in
  `BrdcClockApriori::stampWire` (the offset table). Site 2: the IF time-difference detector
  (`slip/IfPhaseSlipDetector`, its reference gate in `network/slip/SlipQc`) and the geometry's broadcast fallback
  (`Geometry::getSatellitePV`, `model/ModelGeometry.cpp`).
- **run dirs (read only):** `D:/GnssProcessorSupport/runs_wroll2` (engine m1218r44c): the control across the 2026
  day 143 to 144 midnight `_rap_WR_C_n143r_4` and its users `_rap_WRu_C44c_*`; the null across day 144 to 145
  `_rap_WN_C_n144r_4` and `_rap_WNu_C44c_*`. `D:/GnssProcessorSupport/runs_lap` (day 316, broadcast clocks):
  `_rap_LAc_n316_24` (the tie), `_rap_LAa_n316_24` (no tie), `_rap_LN6_n316_24` (the live posture) and their users;
  `_rap_LP6_n316_24` (the live posture on GFZ's predicted orbit, spliced by the file a live network holds).
  Tools and tables: `D:/GnssProcessorSupport/gates/week_roll_2026-12-18/` (`clk_boundary.py`, `orbit_boundary.py`,
  `midnight_reads.py`, `midnight_take.py`, `midnight_resid.py`, `midnight_user.py`, `upload_edges.py`,
  `g10_birth.py`, `ult_edges.py`, `ult_phase.py`, `ult_refgate.py`, `out/`).
- **source:** the managing session's rulings of 2026-12-18 after the desk page ("Response (a) is the right class",
  "Then a card, pre-registered on a docs branch from int"); standing invariant 1 (a stiff time-linked quantity needs a
  wired response to a jump) and invariant 7 (a change of which information reaches which states is an event at both
  edges).

**Outcome.** Open, not built. The guarded clock anchor (0.09 cm per 30 s) treats a change of a priori product as no
change: at CODE's midnight per-satellite clock steps of 1 to 10 cm stay on the wire unmarked and differenced users
take them in one epoch (up to 6 cm vertical); two midnights agree. The design frees each anchored clock for that
epoch. The IF time-difference detector is the second site: it reads a satellite's clock step as a slip. The desk read
(section 9) proposes taking out the satellite's pooled median at every epoch.

## 0. The rule

**At a change of product, whatever differences across it evaluates both epochs on one product where the two overlap,
and treats the change as an event where they do not.** Two sites are known: the guarded clock anchor (sections 1 to
6) and the IF time-difference detector (section 7).

- **Where the two products overlap, the step is taken out exactly.** Two broadcast records are valid at the same
  instant, so the product's offset steps by the old record's clock less the new one's at the cut-over
  (`BrdcClockApriori::stampWire`), the a priori is continuous and the anchor meets no step (section 3, last item: at
  most 0.013 cm over the 796 switches of 2026 day 316). This holds with the tie and without it.
- **Where they do not overlap, the change is an event of the anchor** (section 3): CODE's daily files hold no instant
  valid in both (section 4, last item), so the step cannot be computed, only taken by the data in a free epoch.

## 1. The finding (2026-12-18, desk reads of the control, engine m1218r44c)

Network `_rap_WR_C_n143r_4` (the GPS + Galileo field posture, 52 stations with a clock, a splice of day 143 into
day 144 from 21:30 to 01:30) and its users. "About the common part": each system's median over its satellites taken
out.

- **The a priori step.** CODE's CLK files at the midnight: common part GPS -7.77 cm, Galileo +11.67 cm; per satellite
  about it, median and largest, GPS 1.03 and 4.36 cm, Galileo 1.90 and 6.65 cm. At ordinary epochs within 2 h the
  same second difference has a median of 0.31 cm (GPS) and 0.16 cm (Galileo). The orbits step radially by 0.18 cm
  (GPS) and 0.43 cm (Galileo) per satellite (median; largest 0.69 and 1.54 cm), uncorrelated with the clock step
  (-0.13 and +0.35): the step is a change of each satellite's clock level between two daily solutions.
- **What the network emitted.** The fraction of the per-satellite step the emitted correction took (slope of its
  departure from its own line on minus the a priori step), at 0, 30, 60, 120 and 300 s: GPS 0.06, 0.10, 0.12, 0.13,
  0.14; Galileo 0.19, 0.31, 0.38, 0.45, 0.53. The same regression at four ordinary epochs: -0.10 to 0.07 (to 0.38 at
  300 s). The common part was not followed (the correction's common move stays within -0.02 and +0.17 cm); it cancels
  for a differenced user and the datum flag stayed 0. On the wire, 13 of 30 Galileo satellites step by more than 3
  times their own 30 s scatter at ordinary epochs, 7 by more than 5; 2 of 32 GPS satellites by more than 3.
- **Where the rest went.** The per-LOS slant ionosphere and the post-fit phase: E28's post-fit at JPLM, GCGO and STJO
  is +7 to +9 mm on L1C and -4 to -5 mm on L5Q (below 0.1 mm the epoch before), the pattern of a step common to both
  phases of which a free ionosphere took two thirds. The epoch has 254 block-Baarda rows, sigma0 0.33 against at most
  0.20 before, and 8 released links.
- **The users.** QUIN (differenced, pivots E10 and G10): the change of each satellite's SD phase innovation at
  00:00:00 against the network's per-satellite step less the pivot's: rank correlation +0.96, slope 1.03, 14
  satellites. HARB: Galileo the same, three noisy GPS clocks not (+0.54 over 19). The innovations are back at their
  level at +30 s with a post-fit phase of 0.1 cm: with the integers held, the filter puts the step into its states.
  Up error at -30 s, 0, +30 s, +120 s, 10 min and 60 min: QUIN -0.5, -6.0, -4.2, -2.1, -2.0, -2.8 cm; HARB +1.2,
  +3.5, +2.8, +2.5, +1.0, -0.3 cm.

**The null: 2026 day 144 into 145, no week roll** (`_rap_WN_C_n144r_4` and five users, the same engine and posture,
read 2026-12-18 22:04; the page's section 4). The same burst, so the cause is the product's day boundary:

- The a priori step: common part GPS +11.3 cm, Galileo +6.8 cm; per satellite about it, median and largest, GPS 1.22
  and 16.9 cm (G05, a clock with a scatter of several cm per 30 s; the next 4.3 cm), Galileo 3.32 and 9.7 cm (E12).
- The fraction taken at 0, 30, 60, 120 and 300 s: Galileo 0.20, 0.31, 0.37, 0.45, 0.56 (0.19, 0.31, 0.38, 0.45, 0.53
  above); GPS 0.01 to 0.05. The fraction belongs to the anchor, not to the step.
- At the epoch: 535 events against 388 (a median epoch has 31), 359 block-Baarda rows against 254, sigma0 0.37
  against 0.33 (0.18 and 0.19 before), 11 links released against 8, no mark on the wire, no station or epoch lost.
- The users' Galileo innovations follow the network's step less the pivot's (slope 0.84 to 1.24, correlation 0.85 to
  0.99, five users). Up moves in that epoch: 0.4 to 3.0 cm, against a median of 0.3 to 0.9 cm between epochs. QUIN's
  lasting 2 cm of the first midnight does not repeat: +3.0 cm at the epoch, back within 10 minutes.
- **The step read as a cycle slip.** E12's IF time difference (median +10.1 cm over 15 stations, up to +17.7) straddles
  the pool's floor of 10.9 cm: five stations flag a slip, a sixth resets its reference, all six refloat E12 and lose
  its held links (6 of the epoch's 11 releases). No phase slipped: the step is in the file and the stations share it (section 7).

## 2. The two instruments' bars, in the step's own scale

- **The guarded anchor's statistic** (phase space, deciding; `network.clock_anchor_k` 6) reads the posterior's move
  against the anchor's prior, and the anchor holds that move to about 19 % (Galileo) and 6 % (GPS) of the step. Its
  denominator sits on the 0.020 m floor (27,841 of the run's 28,442 anchored rows). k 6 is a 12 cm bar on the move:
  **about 0.6 m on a Galileo step and 2 m on a GPS step.** E28 at 00:00:00: move -1.95 cm, w -0.97. The clock-space
  statistic's bar is 0.207 m on the move (the run-end line), about 1.1 m and 3.5 m on the step; the absolute
  backstop is 2 m on the move.
- **The IF time-differenced slip pool** sees the step at every station (E28: median +6.9 cm over 22 stations, 2 to
  10 cm) against its floor of 10.9 cm, so about 11 cm on the step, 1.6 times the midnight's largest per-satellite
  step.
  No flag, no satellite clock event.
- The wire's mark (`emit_clock_disc`) is fed only by those two: 0 marks at 00:00:00 and +30 s.

## 3. The design: a change of product is an event at both edges

- **Decoupling edge.** At the epoch where a satellite's a priori clock is read from a different product than at the
  epoch before (section 4), that satellite's anchored clock prior is not folded: the clock is free in that epoch, as
  at a satellite clock event, and the phase with held integers sets its change. Each such satellite is an event row
  (satellite, product before and after, the move the free clock took) and counted at run end (changes, satellites
  freed, largest move).
- **Re-coupling edge.** At the next epoch the tie resumes from the free epoch's value, with that estimate's posterior
  variance; the guard's statistic at that epoch reads against the new value. Counted.
- The free epoch also takes the orbit's radial step at the same boundary, which each station sees nearly alike.
- No wire mark is needed: a user's a priori + correction stays continuous when the network takes the step. The proof
  grades the marks (expected 0).
- **It must not fire at a mended change.** The broadcast record switch (an IODC or IODE change) is continuous in the
  a priori already: the product's offset steps by the old record's clock less the new one's at the same instant.
  Day 316 (`runs_lap`, section 5): 796 switches, record steps of 6.5 cm (GPS median, largest 52.8 cm) and 1.95 cm
  (Galileo median, largest 102 cm), record step plus offset step at most 0.013 cm; the correction at a switch moves
  like the satellites that do not switch, with the tie (GPS median 0.28 against 0.23 cm) and without it (0.54 against
  0.42 cm). Freeing the clocks there would loosen the tie about 800 times a day for nothing. **(a) must not fire at a
  broadcast record switch.**

## 4. What a change of product is, per source

- **Precise clock files** (CLK, several days merged into one clock index; the SP3 clock where it is the clock
  source): the epoch whose interpolated clock reads a sample of another file than the previous epoch's. In the
  reference posture (`processing.satellite_clock_interpolation_mode` linear, 30 s samples) that is one epoch, the
  first record of the new file (00:00:00; its transmission time lies 0.07 s before, nearly all on the new sample).
  Other modes and sample spacings (Lagrange, 5 min SP3 clocks) spread the change over the interpolation window, and
  every epoch whose window holds both files is then a change.
- **An IODC or IODE change of a broadcast clock:** mended by the offset table, not an event; counted apart as a
  check (the offset's residual against the record step).
- **A new predicted (ultra-rapid) orbit file:** the orbit changes at the file boundary (2026 day 316, handovers at
  03:00, 09:00, 15:00 and 21:00 in `_rap_LP6_n316_24`: 3D median 4 to 7 cm; the range part along the line of sight
  from the network's centroid, about each system's median, median 0.3 to 1.1 cm, largest 3.4 cm; between stations at
  most 0.10 cm). With the tie off the clocks take it whole in the handover epoch: LP6 less its CODE-orbit twin LN6,
  on the wire, the clock's step on the range step has a slope of 0.98 to 1.13 and the phase-visible clock's 0.97 to
  1.10 (correlation 0.99 to 1.00, every handover, both systems; residual median 0.03 to 0.34 cm, largest 0.48 cm).
  With the tie on it would meet the anchor as the midnight does. Two predicted files overlap (each runs 21 h past
  its use), so this change has the exact form: both files' positions at the same instant, the handover re-levelled
  as a record switch is.
- **Why not an offset like the broadcast one:** CODE's daily files hold no instant valid in both. The day-143 CLK
  ends at 23:59:30; the day-143 SP3 carries day 144's 00:00 position, but its clock field there is 999999.999999. An
  offset would rest on an extrapolation, which for the noisy GPS clocks is wrong by up to 10 cm (G05).

## 5. Proofs (after the build; site 2's in section 7)

1. The 143/144 midnight (the week roll) and the 144/145 midnight (no week roll), the key off against on: the
   fraction taken at the epoch near 1 (it was 0.06 and 0.19); the users' SD innovation change at 00:00:00 within the
   satellites' own 30 s scatter; the users' 3D error at the midnight and over the next hour; the network's
   block-Baarda, congruence and MDB rows and sigma0 at the epoch; held share; wrong holds 0; wire marks 0; the
   event rows and counters as the design states.
2. Every six-hour bed identical with the key on, since none holds a product boundary; the all-keys-off equality.
3. Unit cases: a two-file clock index raises the event once, at the first sample of the second file; a one-file
   index raises none; a broadcast record switch raises none; the re-coupling epoch reads the guard against the new
   value.

## 6. Triage (standing invariant 3)

- **Field-inert** for the six-hour reference runs: none crosses a product boundary. The 1,446 arms of the rows of
  record (`D:/GnssProcessorSupport/runs_rr17`) all end by 06:30 of their day; proof 2 checks it by equality.
- **Field-blocking** for any run or service that crosses a product boundary with the anchor on: multi-day replays,
  a day-long run that reaches the next day's file, the live service on precise or rapid products. Until the design is
  built, such a run carries steps of 1 to 10 cm per satellite on the wire at each boundary, unmarked.
- Not reached by the live posture at its upload edge (broadcast clocks, the tie off): the offset table removes the
  record step exactly (section 3).

## 7. The second site: the IF time-difference detector at a predicted orbit's handover (2026-12-18, desk read)

- **Mixed sources.** GFZ's predicted files carry no orbit for G01, G12, E28 and E32 (every file of week 2444); the
  geometry then takes the broadcast ephemeris (`Geometry::getSatellitePV`'s fallback), silently. At a handover only
  the satellites on the predicted orbit step.
- **What fires.** The detector differences each satellite's time difference against a reference satellite per
  station. A station whose reference flies the broadcast orbit sees every other satellite step at once, and its
  reference gate reads that as the reference's slip. `_rap_LP6_n316_24`, one epoch after the handover: 03:00:30, 3 of
  the 40 stations whose GPS reference was G12; 15:00:30, all 5 stations whose GPS reference was G01. At 09:00 and
  21:00 every GPS reference was on the predicted orbit (G18, G07): none. The twin on CODE's orbit (LN6): none at
  those epochs. No false slip of a satellite on the predicted orbit.
- **What it costs.** Each reset refloats the reference's L1C and L2W arcs at the station, de-seats its chain edges
  (4 and 16 chain events) and widens the station's wet delay by 2 cm. The ring fix's held share, LP6 less LN6, by
  half hour from 15:00: -2.69 points before, -4.21, -1.11, +0.28 after (from 03:00: -3.43 before, -0.56 after, where
  the fresher file closes the gap): about 1.5 points for 30 minutes, not cleanly separable from the orbit's age,
  which moves the gap by as much. One more phase mark of G01 on the wire in that half hour (LN6 none).
- **Design** (the rule of section 0): at a handover the detector's time difference evaluates both epochs on one
  file, the new one where the two overlap (each predicted file runs 21 h past its use). **Guard for mixed sources**
  (they exist away from a handover too): while other satellites fly the predicted file, a satellite on the fallback
  orbit is never the detector's reference. Not taken: refusing the fallback (6 to 8 % of the satellite-epochs given
  up).
- **The same detector at the daily clock file** (2026 day 144 into 145, section 1): a per-satellite clock step near
  the pool's floor (E12, 9.7 cm against 10.9) is flagged as a slip at the stations whose noise carries it over the
  bar, and their right integers are released. Section 3's free epoch does not mend this: the detector differences the
  a priori itself, before the solve. CODE's two files do not overlap, so by the rule the change is an event there
  too. Proposed: in the epoch where a satellite's clock is read from another file, the satellite's common step (the
  median of its time difference over the stations) is taken out before the flag, which keeps the test for a slip at a
  single station; with fewer stations than the pool's own minimum the row is not tested and is counted.
  To be built with section 3 and proven on this midnight: 0 flags of E12 at 00:00:00, its six links held.
- **Triage:** field-inert for every reference run (precise orbits, one source, no midnight). For the live posture on predicted
  orbits, a station's reference reset four times a day when its reference satellite is one the predicted file lacks:
  on the real-time waiting list with design A and the others, built when the real-time work resumes.
- **Proofs (after the build):** LP6's four handovers again, the key off against on: no reference reset, held share
  as the twin's within the orbit's own difference; a unit case of a two-file orbit where the reference flies the
  broadcast orbit.

## 8. Open rows of the desk page

- E08's birth on 2026 day 316 at 16:52:30 (`_rap_LAa_n316_24`): its correction moves 3.88 m between its first and
  second epochs against a published URA of 1.07 m (3.6 times), the one birth of the day whose URA understates its
  move (the day's births: GPS median 0.33 m, Galileo 0.28 m, at a median of 0.39 and 0.38 times their URA). Not read
  further.

## 9. Site 2's design line and the read that chooses its scope (2026-12-21 08:24)

**The design line** (the managing session, 2026-12-21; it replaces section 7's "Proposed"): the per-station flag is
taken on the time difference less the satellite's pooled median over the stations that track it. A slip belongs to
one station and one satellite; a step common to the pool is the satellite's or the product's. Built with section 3's
response, default off. Open until this read: applied always, or only at a declared change of product.

**The read.** The pooled test is replayed from the kept traces (`network_if_slip.csv`) with each station's own scale
memory. The replay of today's test gives the trace's flags value for value on all 22 runs (0 differ). Two forms are
then put in its place: the satellite's median alone (the design line), and the station and satellite fit the engine
already has (`network.cycle_slip.if_phase_td_sat_centre`, card BRD, default off). "Evidence" is the satellite's own:
its geometry-free phase moves by more than 4 cm in the epoch, or its lost-lock bit is set.

| runs | flags today | satellite median: gone, new | engine's fit: gone (with evidence), new |
|---|---|---|---|
| eight days, GPS + Galileo (`runs_rr17/_rap_GE9_*`) | 694 | 5, 7 | 39 (18), 27 |
| eight days, GPS only (`_rap_BA9_*`) | 538 | 5, 6 | 34 (18), 25 |
| simulator, both networks (no slip in the truth) | 0 | 0, 0 | 0, 0 |
| midnight 143/144 (`_rap_WR_C_n143r_4`) | 92 | 2, 0 | 1 (1), 0 |
| midnight 144/145 (`_rap_WN_C_n144r_4`) | 65 | 5, 0 | 5 (0), 2 |
| day 316, broadcast clocks, 24 h, Oregon (`runs_lap/_rap_LP6_n316_24`) | 2,039 | 798, 12 | 812 (12), 15 |

- **At the midnight** E12's five false flags go (what is left of them: 0.0 to 4.7 cm against 10.9) and nothing else does.
- **On precise clocks the satellite median changes nothing that matters.** The satellites' medians stay within
  0.4 cm at ordinary epochs; every flag that comes or goes lies between 0.90 and 1.17 times its own bar, before and after.
- **On broadcast clocks the step is not a matter of product changes.** The flags that go lie at 42 epochs of the
  day, up to all 45 stations at once (635 of them G05, 75 G12, 45 G01; 9 to 18 cm in 30 s). 1 of the 798 has a slip's
  evidence. The clock event rule keeps 615 of them already (it asks for three quarters of the stations to flag); 183
  are refloats of today's network. LAa, the same day on the final orbit: 756, of which 598 kept, 158 refloats.
- **The engine's own fit loses real steps.** It also takes out a station's common part, and the reference gate does
  not always answer in its place: REYK00ISL, day 155 at 01:34:30, six satellites move by -220 cm together, all six are
  flagged today, no reference reset stands at that epoch, and under the fit none is flagged. With few satellites its
  station part lands on the wrong one (HKSL00HKG, day 154 at 02:39:30: G06 and G19 go, G21 is flagged instead).

**Is a true slip lost.** The simulator holds no slip, so slips of integer size were put on the kept values, on one, two
and three stations at once, by the number of stations that track the satellite (`out/e12_pool_size.txt`). Slips of
21 cm and more on one station: all seen from 3 stations up. On two stations at once: from 5 up (4 stations: half are
lost). On three at once: from 7 up. The (1,1) slip (10.7 cm) equals the bar itself: today 50 % are seen, with the median
42 % (12 stations: 45 %).

**The reference gate needs the same step.** A reference satellite's own clock step resets it at every station that
holds it. At the two midnights the clocks alone put -11.7 cm (GUAM00GUM, E12), +6.0 cm (BOGT00COL, E12) and +4.8 cm
(MRC100USA, E19) on gates with a floor of 5.4 cm; the 24 resets of the eight days have a clock part of at most 0.3 cm and
stand (17 of them with a slip's evidence). On day 316 there are 1,503 resets (1,499 refloats), 1,405 of them in groups of 5 or more
stations with the same reference in the same epoch. In a regional network the reference is nobody's other satellite,
so it has no pooled median: there its clock part is the median of the gate's step over the stations that share it.

**Proposed, for the ruling:**

1. **Always, not only at a declared change.** On precise clocks the two are alike outside the midnight; on broadcast
   clocks only "always" reaches the steps, and it needs no list of product changes.
2. **The satellite median alone, not the engine's fit**, as a second form of the existing key (its thresholds, trace
   column and counters serve as they are).
3. **At least 5 stations for a median.** Fewer (0.4 % of the values on the global network) stay on today's test and are
   counted; they are not left untested (this corrects section 7's last sentence on the point).
4. **The reference gate** re-tested with its step less the clocks' part: the median of the station's satellites less the
   reference's own, or, where the reference has none, the median step of the 5 or more stations that share it.

**Not shown here:** the gate's own step is not in the trace (the detector takes it out of the station's values), so
"kept" is not proven for the resets; and nothing is said about held links or users. Both need the built key: this
midnight (0 flags of E12, its six links held), the eight days, and day 316 on broadcast clocks, where card LAP lists
the slip test on a real clock jump as open. Scripts: `gates/week_roll_2026-12-18/e12_centre_read.py`,
`e12_pool_size.py`; numbers in `out/e12_*.txt` and `.csv`.
