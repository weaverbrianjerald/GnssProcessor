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
  `D:/GnssProcessorSupport/gates/week_roll_2026-12-18/MIDNIGHT_STEP.md`. Built default off as section 11 rules it (round 50) and
  run (section 13): the midnights and the six-hour days as forecast but for the fraction over all satellites and one flag; day 316 on broadcast
  clocks misses on the held share of Galileo, and its seven users that start at 03:00:00 fix later, through one locked satellite.
- **dates:** 2026-12-18 (pre-registration: the two sites, the bars, the design, the proofs, the triage, the open
  rows; the null, 2026 day 144 into 145, which shows the same burst without a week roll); 2026-12-21 (sections 9 to
  11: the reads that chose the form, and the design as ruled; section 12: a limit; section 13: the build and the proofs, engine m1221r50); 2026-12-22 (section 14: the mark's harm to receivers, the release in the noise's own test,
  and the earthquake response at a midnight); 2026-12-26 (section 15: the repeated nights and the third one).
- **knobs / posture:** default off, armed in no reference file: `network.cycle_slip.if_phase_td_sat_centre` "satellite",
  `network.clock_anchor_step_release` with `_floor_m` 0.02 and `_k` 4.0 (since section 14 these two act only in a run that does not apply steps to its clocks).
- **code:** built as section 11 rules, branch `clock/satellite-step-2026-12-21` (bad5bd7), in the integration round
  `round/r50-2026-12-21`: `network/slip/SatelliteStep`, read by the slip test and the anchor's release. As first planned: the
  fold and its two edges would sit in `network/solve/ClockAnchor` (the guarded temporal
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

**Outcome.** Open, built, default off, not to be armed as it is. At CODE's midnight 1 to 10 cm satellite clock steps stayed on the wire unmarked and users
took them in one epoch. The release's mark did harm of its own: 34 held satellites let go at eleven receivers, 5 without (section 14). Now the clock's value moves by the
measured step, no mark is written, and the users' jump falls by a third to a half. The files armed since 2026-12-22 let the earthquake response open 25 or 26 of 52 stations
wrongly at each of three such midnights; the release prevents it at two of them and not at the third (section 15). On broadcast clocks one satellite stays 0.25 cycle off its
integer (section 13).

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

> **Superseded 2026-12-21 by section 11.** The declared change of product below was considered and is not built: the
> network's own phase names the satellites that step, at the midnights and at no broadcast record switch (section 10).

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

**The finding: a cost of the live posture nobody had measured.** On 2026 day 316 on broadcast clocks (Oregon, 45
stations, 24 h), 798 of the 2,039 slip flags are the satellite's own common step, not a slip of any station. 615 of them
are kept by the clock event rule; 183 are real refloats today, at 42 epochs of which none is a change of product.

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

**Ruling (the managing session, 2026-12-21):** always, in the satellite-median form, as a second value of
`network.cycle_slip.if_phase_td_sat_centre`; the key's present form, which also takes a station part, stays as it is and
off (REYK00ISL's -220 cm on six satellites is why; the key's ledger note says so with the build). Least pool 5; below
it today's test stands and is counted. The reference gate is re-tested with the same step, the regional case included.
Default off. The cost is stated: the (1,1) slip is seen in 42 % of the trials against 50 % today.

**Not shown here:** the gate's own step is not in the trace (the detector takes it out of the station's values), so
"kept" is not proven for the resets; and nothing is said about held links or users. Both need the built key: this
midnight (0 flags of E12, its six links held), the eight days, and day 316 on broadcast clocks, where card LAP lists
the slip test on a real clock jump as open. Scripts: `gates/week_roll_2026-12-18/e12_centre_read.py`,
`e12_pool_size.py`; numbers in `out/e12_*.txt` and `.csv`.

## 10. The satellite's pooled step as the clock anchor's release (desk count, 2026-12-21 08:47)

**The question** (the managing session, 2026-12-21): the pooled step of a satellite is its clock step as the network's
phase sees it. Can it release the clock anchor by itself, so that no declared change of product is needed? Counted on
the kept traces of section 9: eight days (`_rap_GE9_*`, `_rap_BA9_*`), the simulator, the two midnights, day 316.

**1. How the step is read decides the answer.** At a midnight the stations' reference satellites step too, and a
satellite's plain median carries a mix of those steps. Four readings against the clock file's own step at the second
midnight (28 Galileo satellites; "ordinary" is the largest reading at the other epochs of the two midnight runs and of
days 145 and 153, every fourth epoch of the latter two except for the last row, which has them all):

| reading | error, median and largest | ordinary, largest |
|---|---|---|
| the satellite's median | 1.87 and 5.01 cm | 1.50 cm |
| the same, the references' steps put back in 3 passes | 1.06 and 3.00 cm | 2.15 cm |
| least squares with the known references | 0.21 and 1.32 cm | 1.25 cm |
| **the satellite part of the engine's own station and satellite fit** | **0.24 and 0.80 cm** | **1.67 cm** |

At the first midnight the plain median is off by 0.70 cm (median) and 4.04 cm (largest), the fit by 0.60 and 1.76 cm.
The fit is already computed under the key, five sweeps an epoch, and already published (`slip.sat_centre_col`).
Section 9's objection was to the fit's station part, which swallowed REYK00ISL's step. **The form that follows: take the
satellite's own part and its reference's out of a value, never the station's.** Replayed as the slip test:

| runs | flags today | satellite median: gone, new | satellite part of the fit: gone, new |
|---|---|---|---|
| eight days, GPS + Galileo | 694 | 5, 7 | 4, 4 |
| eight days, GPS only | 538 | 5, 6 | 4, 4 |
| simulator, both networks | 0 | 0, 0 | 0, 0 |
| midnight 143/144; 144/145 | 92; 65 | 2, 0; 5, 0 | 1, 0; 5, 0 |
| day 316, LP6; LAa | 2,039; 2,000 | 798, 12; 756, 11 | 798, 18; 756, 16 |

REYK00ISL's six flags and HKSL00HKG's stay. Every synthetic slip of 21 cm and more is seen as today, on one station and on
two at once, from 3 stations up; the (1,1) slip in 42 % against 43 % at 12 stations or more, 22 % against 34 % at 5 (41
trials).

**2. The count** (steps about the constellation's median; fired satellite-epochs at a floor of 1 cm, then of 2 cm):

| runs | satellite-epochs | k 3, 4, 5 on the stations' scatter | k 3, 4, 5 on the step's own standard error |
|---|---|---|---|
| eight days, GPS + Galileo, sum | 348,864 | 15, 10, 8; 0, 0, 0 | 97, 97, 95; 0, 0, 0 |
| eight days, GPS only, sum | 182,485 | 5, 2, 2; 0, 0, 0 | 42, 42, 41; 0, 0, 0 |
| simulator, GPS + Galileo | 40,099 | 1, 0, 0; 0, 0, 0 | 1, 1, 1; 0, 0, 0 |
| midnight 143/144, at 00:00:00 (4 h) | 59 | 10, 9, 8 at 2 cm | 11, 11, 11 at 2 cm |
| midnight 144/145, at 00:00:00 (4 h) | 59 | 19, 19, 17 at 2 cm | 20, 20, 20 at 2 cm |
| the midnight runs' other epochs | 57,728 | 0 at 2 cm | 0 at 2 cm |
| day 316, LP6 | 46,596 | 3,219, 2,990, 2,751 at 2 cm | 3,377 at 2 cm, any k |

- **At 2 cm it is rare: it never fires on the eight days** (the largest step is 1.67 cm, G02 on day 145) nor on the
  simulator, and at both midnights it fires in the one epoch and in no other. The floor decides, not k: a step's own standard
  error is about 0.2 cm. The stations' scatter is the worse scale, because it grows at the midnight itself: it misses E23, E36
  and G03.
- **Which satellites.** 143/144: E04, E11, E12, E15, E16, E19, E23, E28, E34, E36, G11. 144/145: E03, E05 to E08, E10 to
  E12, E15, E19, E21, E23, E25 to E27, E29, E36, G03, G09, G25. E12 reads +9.9 cm against the file's +9.7, E28 +6.1
  against +6.7. What stays under the bar reads at most 1.8 and 1.9 cm (median 0.6 and 0.8).
- **The GPS clocks show why reading beats declaring.** The file's step is an extrapolation, and for a noisy clock it is
  the clock's own walk: G05 steps by -16.9 cm in the file's extrapolation and by -1.5 cm in the phase of its stations.
- **On broadcast clocks a fixed floor is not an event.** It fires in 2,037 of the 2,879 epochs, 3,179 of its 3,377 times
  on the 12 Block IIR satellites: their clocks walk 2 to 4 cm in 30 s against the broadcast line. It holds 41 of section
  9's 42 epochs, among everything else. **The bar therefore needs the satellite's own ordinary step as well:** 4 times the
  robust size of its last 60 steps. Then LP6 has 134 at 120 epochs (0.3 % of its satellite-epochs; 7 of the 42), LAa 105
  at 93, and every number of the eight days, the simulator and the midnights at 2 cm stays as it is.
- **It does not fire at a broadcast upload:** at LAa's 844 record switches 23 fires against 23.6 expected from each
  satellite's own rate (floor alone), 2 against 0.8 (with the own step).

**3. What the declared change would still cover.**

- **Steps under 2 cm** (48 and 39 satellites at the midnights): they stay on the wire and fade as today.
- **Satellites with fewer than 5 readings** (the station's reference gives none): 3 of 62 at each midnight (E31 +5.2,
  E13 +3.5 and E18 +2.3 cm by the file, G18 under 1 cm). They stay tied, and the users who see them take the step.
- **A step common to a whole constellation**: neither form should answer it. The fit cannot see it (it is the same for
  a satellite and its reference). At the midnights it was -7.8 and +11.3 cm (GPS) and +11.7 and +6.8 cm (Galileo);
  the correction did not follow (at most 0.17 cm at the first), so the stations' receiver clocks took it. It is a datum
  move of the product: a user differenced within a constellation does not see it; an undifferenced user of two systems sees its offset between them move by 19.4 and 4.5 cm. What the level does
  when every satellite of a constellation is freed at once is not known; the pooled form does not do it (at most 17 of 28).
  Nothing on the wire says the move today; the release's clock mark (paragraph 4) reopens that offset at the user.

So the declared form is not needed for the release. No case was found that it alone would mend, beyond steps under 2 cm
and satellites with fewer than 5 readings.

**4. The release exists already.** A satellite in `slip.sat_clock_step` folds loose in the same epoch, before the solve
(`clockAnchorFoldDecide`), and is anchored again after 4 epochs in band (`clock_anchor_recouple_epochs`). Two things differ
from section 3: the clock stays loose for 4 epochs instead of 1, and the edge writes the clock mark, on the clock channel
only. A user's one answer to that mark is to reopen its offset between systems (`clock_disc_isb_reinflate_std`); no ambiguity is touched.

**Proposed, for the ruling on the build's form:**

1. **One owner.** The satellite part of the fit, least 5 stations. A reference that is no station's other satellite (the
   regional case) is read as minus the median station part of the 5 or more stations that share it.
2. **The slip test** takes out the satellite's part and its reference's, at every epoch; the reference gate likewise. This
   replaces the plain median of the ruling in section 9: nearly the same flags, and it holds where the references step too.
3. **The release, under a key of its own,** default off: |step| over the larger of 2 cm and 4 times the satellite's own
   ordinary step puts it in `slip.sat_clock_step`; the rest is today's path, mark included.
4. **Proof 1 of section 5 changes:** the marks at a midnight equal the satellites released (it asked for 0), and the users
   at the midnight are graded with them.
5. **The declared change is not built.**

**Not shown here:** what the network and its users do with the release. That needs the build and the two midnight runs.
In the live posture the anchor is off (card LAP, day 316), so there the release has nothing to act on and only the slip
test's half matters. Scripts: `gates/week_roll_2026-12-18/e12_joint_step.py` (the readings), `e12_column_read.py` (the slip
test), `e12_release_col.py` (the count); numbers in `out/e12_joint_step.txt`, `out/e12_column_*.txt`, `out/rel_col_*.txt`.

## 11. The design as ruled (2026-12-21)

The managing session ruled on section 10's three questions: yes to each. This section replaces section 3's form and
section 9's design line as the text the build follows.

**1. One reading of a satellite's step.** Per epoch and signal pair, the engine's station and satellite fit (five sweeps of a
median polish over the satellites with 5 or more stations). A satellite's step is its own part of the fit. A satellite
that is only ever a station's reference is read as minus the median station part of the 5 or more stations that share it.
The fit is computed once per epoch; the slip test and the anchor's release read the same numbers.

**2. The slip test** (the second value of `network.cycle_slip.if_phase_td_sat_centre`, `satellite`). At every epoch each
value loses its satellite's part and gets its reference satellite's part back; the station's part is never taken out,
because it may be that station's own slip. At a station whose reference gate has fired and moved the chain, the
reference's step is out of the values already, and what comes back instead is the median part of the station's
satellites. A value of a satellite without a part, and a reference's own value, stay as they are today. The gate's reset is
re-tested with the reference's own part.

The present value, `true`, keeps its meaning (it takes the station's part out as well) and stays off: it swallows a
slip of a station's reference satellite that the gate does not catch. At REYK00ISL on 2026 day 155, 01:34:30, it
removes six flags that are real (section 9).

**3. The release of the clock anchor** (`network.clock_anchor_step_release`, default off). A satellite whose step about its
constellation's median is beyond the larger of 2 cm (`_floor_m`) and 4 times (`_k`) its own ordinary step is released. The
ordinary step is 1.4826 times the median size of its last 60 steps, read once there are 10. The release is today's path
and no second one: the satellite goes into `slip.sat_clock_step`, its anchor folds loose in the same epoch and for 4 epochs in
band, and the edge writes the clock mark.

**Considered and not built: the declared change of product** (section 3). The data name the event by themselves: at both
midnights the pooled step fires in that one epoch and in no other, on the satellites that stepped, and at 844 broadcast record
switches it fires no more often than elsewhere. A declaration would also free the noisy GPS clocks for a step they do not
have in the phase (G05: -16.9 cm in the file's extrapolation, -1.5 cm in the stations' phase).

**Stated limits.**

- A step under 2 cm stays on the wire and fades as today.
- A satellite with fewer than 5 readings is not covered.
- A step common to a constellation is invisible to the fit. The differenced user of the reference posture does not see it
  either. An undifferenced user of two systems sees its offset between them move: 19.4 and 4.5 cm at the two midnights.

**Triage:** as section 6 for the release (field-inert for the six-hour reference runs, field-blocking for a run across a
product boundary with the anchor on). For the slip test, field-blocking for the live posture on broadcast clocks (183 false
refloats a day in one regional network, section 9).

**Proofs, written before the build** (they replace proofs 1 and 2 of section 5):

1. **The two midnights, both keys off against on.** Released satellites: 11 and 20, at 00:00:00 only (section 10's list).
   Clock marks equal to the satellites released. The fraction of the step taken at the epoch near 1 (0.06 and 0.19 off).
   Block-Baarda rows at the second midnight below 359 and at the first below 254. E12: 0 flags at the second midnight, its six
   links held, so at most 5 of the epoch's 11 link releases left. Six users: their error at the epoch and over the next hour, with what the
   mark costs them (their offset between systems reopened) read apart. Wrong holds 0.
2. **Day 316 on broadcast clocks, the slip test alone** (the anchor is off there): the 183 refloats of section 9 gone; new
   flags as in section 10's table (18 for LP6); held share and users against the twin.
3. **Eight days and the simulator, both keys on:** no release; the flags that differ are the 4 gone and 4 new ones per
   system set, named; a day without one is identical in products and traces but for the new counters.
4. **Both keys off:** equal to the engine before the build in every file.
5. **Unit cases:** a common step becomes the satellite's part and flags nowhere; a slip at one station flags as today; an
   uncaught step of a station's reference stays in that station's values; a reference that no station tracks otherwise is read
   from the stations sharing it; a chain the gate has moved is not corrected twice; the release bar from the floor and from
   the satellite's own history; fewer than 5 readings do nothing.

## 12. A limit found before arming: a move that neighbouring stations share is taken for satellite steps (2026-12-21, desk)

**Finding.** The satellites' parts of section 11 are read from every station. A displacement that all stations of a region share
has the same form in the fit as a step of each satellite's clock. It is therefore read as satellite steps and taken out of
the slip test. An earthquake in a regional network would be hidden from the test by this correction, and integers held at the
moved stations would stand wrong with nothing flagged.

Planted on recorded epochs of the Oregon network (45 stations, 2026 day 316, 12 epochs, 539 station-epochs). A station-epoch
counts as fired when at least one of its arcs is over its bar in the slip test:

| displacement planted | fired, the test as it is | fired, the satellites' parts taken out |
|---|---|---|
| every station 50 cm west, 15 cm down | 539 of 539 | 17 of 539 |
| every station 10 cm west, 3 cm down | 472 of 539 | 5 of 539 |
| half the stations 50 cm west, 15 cm down: the moved ones | 264 of 264 | 264 of 264 |
| the same: the ones that did not move | 3 of 275 | 248 of 275 |
| none (the epochs as recorded) | 5 of 539 | 5 of 539 |

**Files.** `D:/GnssProcessorSupport/gates/earthquake_r46/desk_move/`: `DESK_EVERY_EPOCH.md` (section "The order against card PCE's
correction"), the raw tables `every/out_pce_region.txt` and `every/out_pce_ma.txt`, the script `every_pce.py`.

**What this rests on.** A desk calculation on a transcription of `SatelliteStep.cpp` whose arithmetic was checked equal. No engine
has run it. The proofs of section 11 cannot show it: on the precise clocks of the worldwide networks the satellites' parts are at most
0.4 cm at ordinary epochs, and no station moves in any of those runs, day 316 included. The clock anchor's release uses the same reading, so a shared
displacement can release satellites whose clocks did not step. That count was not made.

**Consequence (ruled 2026-12-21 by the managing session).** The two keys, `network.cycle_slip.if_phase_td_sat_centre` with the value
"satellite" and `network.clock_anchor_step_release`, are not put to the author for arming before this order is in the engine and
proven: a station's move is read first, and the satellites' parts then come from the other stations. That work is round 50b.

**Triage (standing invariant 3).** Field-inert for the worldwide reference runs, where both keys are off. Field-blocking for a
regional network with the key on.

## 13. The proofs of section 11 (2026-12-21, round 50, engine m1221r50)

Both keys on: `network.cycle_slip.if_phase_td_sat_centre` "satellite"; `network.clock_anchor_step_release` with 0.02 m and 4.0. Forecast written before any run:
`D:/GnssProcessorSupport/gates/merge_r50/FORECAST_r50.md`, section 3. Grades `grade_PCE_*.txt`, `mid_rel_*.txt`, `mid_users.txt`, `d316_*.txt` in the same folder; runs in
`D:/GnssProcessorSupport/runs_pce`.

**1. The two midnights** (networks of 4 hours, two systems, against `_rap_WR_C_n143r_4` and `_rap_WN_C_n144r_4`; products equal before 00:00:00).

| quantity | 2026 day 143/144, off to on | day 144/145, off to on | forecast |
|---|---|---|---|
| satellites released, all at 00:00:00 | 11 | 20 | met: the listed ones, no other epoch |
| flags of the slip test over the run | 92 to 91 | 65 to 60 (E12's five gone) | met |
| held links lost at the midnight | 8 to 6 | 11 to 5 (E12's six kept) | met |
| largest block-Baarda census rows at the midnight | 254 to 134 | 359 to 154 | met |
| fraction of the step taken at once, all satellites: Galileo | 0.19 to 0.63 | 0.20 to 0.94 | near 1: **missed** |
| the same, GPS | 0.06 to 0.12 | 0.01 to 0.05 | near 1: **missed** |

- **The fraction's forecast was posed over all satellites, and the key acts only on those whose step passes 2 cm in the stations' phase.** The split below was
  made after the miss was seen, so it explains the miss and does not turn it into a pass. Over the released satellites alone the median fraction
  is 0.85 and 1.00 for Galileo (10 and 17 satellites), 0.71 and 0.89 for GPS (1 and 3).
- Satellites that step in CODE's file and are not released stay on the wire as before, up to 5.2 and 16.9 cm. G05's -16.9 cm is the case named in
  section 11: a step of the file's extrapolation, -1.5 cm in the phase.
- **Eleven users** (six and five; every row before 00:00:00 equal; no user number was forecast). The position jump from 23:59:30 to 00:00:00 falls from 21.1 to 13.0 mm (median over the
  users; 3 to 8 mm at an ordinary epoch) and the largest from 55.6 to 26.7 mm. It is smaller at 9 of 11, one of them by 0.2 mm only; CEDU and STPM of the first midnight are 0.9 mm worse.
- **What it costs them:** over the hour after, the 3D median changes by +0.6 mm (median over the users; better at 4 of 11, worst CEDU of the first midnight, 12.2 to 19.6 mm with the same count of held
  integers every five minutes). Why CEDU stays higher was not read. Files `mid_users.txt`, `mid_jump.txt`.
- The built-in user (WTZZ00DEU) goes from 14.3 to 15.3 and from 8.9 to 11.1 mm in the hour after.

**2. Nine six-hour networks** (GE9; the eight days against `runs_rr17`). 0 releases on all nine and the simulator 0 wrong, as forecast. The flag counts are
as forecast on eight; day 154 has one flag more.

| 2026 day | flags, off to on (gone, new) | forecast | products | held share, change (points) | built-in user, median of hours 2 to 6, change |
|---|---|---|---|---|---|
| 143 | 119 to 119 (1, 1) | (1, 1) | equal before 00:32:00 | 0.00 | within 0.1 mm |
| 144 | 79 to 79 (0, 0) | (0, 0) | identical | 0 | 0 |
| 145 | 75 to 76 (0, 1) | (0, 1) | identical | 0 | 0 |
| 146 | 90 to 89 (1, 0) | (1, 0) | identical | 0 | 0 |
| 147 | 70 to 70 (0, 0) | (0, 0) | identical | 0 | 0 |
| 153 | 87 to 86 (2, 1) | (2, 1) | 59 of 720 epochs differ, from 05:30:30 | 0.00 | within 0.1 mm |
| 154 | 44 to **45** (0, 1) | (0, 0): one flag more | identical | 0 | 0 |
| 155 | 130 to 131 (0, 1) | (0, 1) | 242 of 720 epochs differ, from 03:59:00 | -0.01 | within 0.1 mm |
| simulator | 0 to 0 | 0 | identical | 0 | 0 |

Day 154's flag is URUM00CHN G13 at 02:47:00: 10.35 cm without the key, 10.71 cm once the satellite's part (3.6 mm) is out, against a bar of 10.70 cm. It changes no product.

**3. Day 316 on broadcast clocks** (24 h, 45 stations; the anchor is off there, so this is the slip test alone). The key-off twin on this engine has the products and the
ring-fix trace of `runs_lap/_rap_LP6_n316_24` byte for byte.

| quantity | key off | key on | forecast |
|---|---|---|---|
| flags in the pool | 2,039 | 1,260 (798 gone, 19 new) | 1,259 (798, 18): met |
| satellite clock events; reference resets carried out | 16; 1,503 | 0; 15 | the 183 refloats gone: met |
| held share, Galileo | 84.64 % | 82.68 % | not lower: **missed** |
| held share, GPS | 80.86 % | 80.68 % | not lower: missed by 0.18, inside the 0.5 bar |
| epochs with a locked satellite (the lock alarm) | 371 | 1,133 | not forecast |
| 49 users: first lasting hold, median | 10.00 min | 10.00 min | not later: met |
| 49 users: settled 3D, median; wrong-looking holds | 1.00 cm; 0 | 1.02 cm; 0 | not above 1.00 cm: missed by 0.02; 0: met |
| **the seven users that start at 03:00:00**: first lasting hold, median | 15.0 min | **49.0 min**, later at 7 of 7 | not forecast by hour |

**The medians over 49 starts hide the cost.** At 03:00:00 all seven stations fix later: five of them by 18.5 to 32 min, P381 by 131 min (15 to 146), and TDLS, held after 18.5 min with
the key off, does not hold in its three hours. At the six other start hours nothing moves by more than 2.5 min in the median (06:00:00: 13.0 to 10.5 min). File `users_316_never.txt`.

**Two satellites are locked with the key on and held with it off: E26 and G29.** Locked means: the float links agree with each other 0.2 cycle or more away from an integer, so the gate's
fraction limit (0.20) refuses nearly all of them.

| read | E26 | G29 |
|---|---|---|
| lane (key on) | narrow lane +0.25 cycle from 02:00:00 (mean vector length of the links 0.99); wide lane +0.02 to +0.03 | narrow lane +0.33 to +0.31 from 04:10:00; wide lane -0.06 to +0.02 |
| when it starts | with the first settled links after its rise (00:11:30): +0.38 off, +0.37 on at 00:40:00, 35 links each | with the first settled links after its rise (03:35:00): +0.12 off, +0.32 on at 04:00:00 |
| tree edge | BURN00USA from the rise to 05:19:00, both runs | PTSG00USA off, ONAB00USA on, neither changed for an hour or more. In the off run ONAB's own link stands with the others (+0.13), so the edge alone does not explain the 0.2 |
| phase bias on the wire at the lock's start | no step: at most 0.11 cycle an epoch within 5 minutes; slip events at single stations only | no step: at most 0.10 cycle an epoch |
| key off: how it is held | 01:55 to 02:29, links pass the limit one after another at fractions of 0.18 to 0.20 with stated sigmas of 0.03; 36 of 39 held at 03:00:00 | held within ten minutes from 04:00:00; 43 links at 04:20:00 |
| key-off holds, post-fit phase (held-link check) | 5 of 57 contradicted, all made by 01:24:00 and gone by 01:57:30; 0 of the later ones | 0 of 174 contradicted |
| key-off holds against the network on precise clocks (`runs_oge/_rap_OGE_n316_24`), integers free of frames, every 30 min | equal at every station, up to 40 of 40, the edge's station included | equal at every station, up to 45 of 45 |

- **So the 2 points are a loss of right holds, not of wrong ones.** The key-off holds of E26 were made five and more stated sigmas from their floats, and they are the integers the
  precise-clock network fixes. A part common to all links of a satellite is not seen by that comparison; the satellite's phase bias and clock take it.
- Without E26 the Galileo share is 85.55 % off and 85.62 % on; without both satellites the GPS share is 81.05 % off and 83.61 % on.
- **How the lock reaches the users.** A satellite that is not settled is flagged non-integer in the product, and its phase-bias counter moves at every epoch (99 % of such satellite-epochs in
  both runs). At 02:59:30 E09 and E13 leave the network's view and four Galileo satellites are left. The settled set needs four that are tied through held links (`kRingFixSettledMinSats`). With E26 locked there are three, so
  the **whole Galileo system is flagged non-integer from 02:59:30 to 03:45:30**, until E16 joins at 03:46:00. With the key off the four stay flagged integer throughout
  (`d316_intflag.txt`, `d316_shared.txt`). Why P381 and TDLS wait longer than these 46 minutes was not read.
- **Not shown: that the key causes the lock.** E26 stands at the same fraction in both runs at first, and the off run escapes by 0.01 to 0.05 cycle. The set of locked satellites moved with small changes on the live rows
  before (`gates/live_apriori_2026-12-17/LIVE_APRIORI_SPEC_2.md`), and one pair of runs cannot tell a chance from a tendency.

Files `lock_E26.txt`, `lock_G29.txt`, `lock_integers.txt`, `lock_birth.txt`, `lock_contra.txt`, `lock_disc.txt`, `d316_*.txt`.

**4. Both keys off:** the round's equality over 47 runs is clean (`gates/merge_r50/check.log`).

**Status.** The keys stay off. Section 12's limit stands before any arming. The locks of proof 3 are the second open point, in two parts: whether the value makes a lock more likely, and the settled set's floor of
four satellites, by which one locked satellite takes the integer flag from a whole system when few are up.

## 14. Correction and new form of the release (2026-12-22, engines m1222r50f, clockstep1222)

**Correction to section 13: the release did harm to receivers.** Its edge writes a clock mark, and in the reference files (`network.disc_mark_scope` "sat") such a mark steps the code and phase counters of the
satellite as well. At the two midnights 34 held satellites of the eleven receivers were let go at 00:00:00, 5 without the release (`D:/GnssProcessorSupport/gates/userside_1221/pivot_event/mid_receivers_pce.txt`). Section 13 graded the jump alone. "Satellites let go at each receiver" is a bar from now on.

**The new form** (*the test of the noise in it was taken back on 2026-12-26, section 15*; branch `net/clock-step-move-2026-12-22`, card [ZSS2](ZSS2-CLOCKS-HELD-THROUGH-A-PIVOT-CHANGE.md)): the value of a released clock moves by the measured step first, the emitter reads across it, and no mark is written. The release names a step by the noise of its own reading, where a floor of 2 cm and four
ordinary steps stood. The keys `_floor_m` and `_k` act only in a run that does not apply steps to its clocks.

**The two midnights on the files armed on 2026-12-22**, the earthquake response among them. T: as armed. K: the answer to a clock step and the release (first build of that day, still with the 2 cm). C: T with a clock product that runs on, day 145's clocks shifted by their own steps.

| | T, 144 to 145 | K | C | T, 143 to 144 | K |
|---|---|---|---|---|---|
| stations the earthquake response opens at 00:00:00, of 52 (none moved) | **26** | 0 | 0 | **26** | 0 |
| opened stations in the half hour after, across and up, median (most) | 9.9 (18), 13.4 (68) mm | | | 9.9 (20), 12.8 (67) mm | |
| opened for, minutes | 35 to 80 | | | 35 to 115 | |
| wet delays off their own line, median and 95 % | 2.9, 17.5 mm | 1.6, 7.6 | 1.6, 7.1 | 2.7, 13.0 | 2.0, 7.1 |
| satellite clocks as a phase user applies them, against C, 95 %, first 5 minutes and up to 30 | 35.5, 17.3 mm | 7.1, 2.0 | | | |
| receivers' jump at midnight, median | 21.1 mm | 10.6 | | 23.3 | 13.4 |
| satellites let go by the receivers | 3 | 5 | | 2 | 3 |
| held integers unlike | | 0 | 0 | | 0 |

- **The response's route C takes the clocks' steps for an earthquake:** the screen has 47 and 33 stations at its bar, 24 and 9 of them past 2 cm across; three make a group, and the frame floor stops at 26. T without the two clock keys gives the same counts. So the files armed today are not to be run across a midnight at which the clock file changes. With a product that runs on nothing is opened. (*Corrected on 2026-12-26: this sentence went on "until the release is armed with the answer"; the third midnight, section 15, shows that the release does not prevent it.*)
- One healthy station (LCK400IND) was taken out 100 minutes after the first midnight in T, none in K.
- **The bar on satellites let go is missed by K (8 against 5).** Three satellites a night were named by the 2 cm and were within their own noise: let go unmoved, with a mark. The test of the noise mends it; both nights are repeated with it.

## 15. The repeated nights, the third midnight, and the state (2026-12-22 to 26)

The release was run in two forms: with its floor of 2 cm and four ordinary steps ("floor"), and in the test of the reading's own noise that the answer to a clock step uses ("noise"; commit 11f8823, engine clockstep1222c). Forecast for every cell with the release: no station opened.

| stations the earthquake response opens at 00:00:00, of 52 | 143 to 144 | 144 to 145 | 145 to 146 |
|---|---|---|---|
| as armed (engine m1222r50f; the same on the reference of 2026-12-22 evening, m1222r50g) | 26 | 26 | 25 |
| answer and release, floor | 0 | 0 | **25** |
| answer and release, noise | **14** | 0 | **25** |
| the answer alone | 26 | 26 | not run |

| receivers at 00:00:00 | as armed | release, floor | release, noise |
|---|---|---|---|
| jump, median, three nights | 23.3, 21.1, 26.9 mm | 13.4, 10.6 mm, not run | 15.2, 11.1, 17.2 mm |
| satellites let go, three nights | 2, 3, 1 | 3, 5, not run | 2, 3, 1 |

- **Missed on both forms.** On the first night the test of the noise leaves E11, E16 and E23 (25 to 35 mm, seven to nine stations, within their noise), and that is enough for three stations past 2 cm.
- **The third night, read on 2026-12-27** (`night/tn_*.txt`): the steps are larger, 20 of 61 satellites over 20 mm, Galileo's pivot E02 by +55 mm. Without the release the screen has 46 stations at its bar and 35 of them past 2 cm across; with the floor 27 and **3** (PALM00ATA, MAJU00MHL, REYK00ISL, 20 to 24 mm); with the noise 29 and 7. Three make a group, and a group opens every station at the bar. So the release removes nearly all of what the clocks do, and what is left lies in the
  response's own rule: a fixed 2 cm and a group of three, while half of the network reads the same event. That is the case of route C's own scale (`gates/netstop_next_1221/FORM_route_C_scale.md`).
- The test of the noise left steps that do harm where few stations see the satellite: E32 +65 mm and E02 +55 mm, seven stations each. The answer to a pivot's step uses that test, so E02 was not answered there; it stands as without the answer.
- With GPS alone (144 to 145) the release changes little: jump 24.0 against 25.6 mm, 3 satellites let go in both; the earthquake response is not armed there.
- A planted earthquake of 20 stations (2 to 52 cm): 19 opened with and without the release; it names no satellite, because the stations that moved are left out of the reading.
- **The test of the noise was taken back** (branch `net/clock-step-move-2026-12-22`): the release names what it named before, and where steps are applied its clocks move by the step first.

**State, 2026-12-26:** `network.clock_anchor_step_release`: leave off. Next step: route C's own scale at these three midnights, without the release and with its floor. Until then the rule stands: no run of the reference files across a midnight with a daily clock file. Runs `runs_uszs/_rap_E12_*`, readings `D:/GnssProcessorSupport/gates/userside_1221/pivot_event/night/`.
