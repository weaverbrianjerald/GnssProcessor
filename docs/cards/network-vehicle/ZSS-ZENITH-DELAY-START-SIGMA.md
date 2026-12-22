# ZSS: the zenith delay's error against its stated sigma after a start from code

**STATUS**

- **id:** ZSS
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-21 at the managing session's order, on a finding of the integration session: on
  the simulator runs with a one-hour stop of the whole network, the wrong integer decisions after the stop are one
  error of one cycle each, below one station whose zenith delay stands 5 to 14 times its stated sigma wrong after the
  restart from code. The card asks whether a start from code states an honest sigma, separately for an ordinary cold
  start and for the restart with the satellites' states carried, and whether the zenith delay's error at S05 is the
  cause of the wrong decisions. Measurement first: no key of its own, nothing built.
- **dates:** 2026-12-21 (pre-registration: the four cases, the desk tables, the forecast of one causal run; the run,
  the climatology's measured error and the proposal, the same day; the two cold starts at 03:00:00 and what each root
  station carried, the same day).
- **run dirs (read only):** `D:/GnssProcessorSupport/runs_r50p` (`_rap_S2_BA9_simcut_6`, `_rap_S1_GE9_simcut_6`, the
  network-stop key on; `_rap_F1_ESon_GE9_n153_0612`, `_rap_S5_ESoff_GE9_n153_0612`), `runs_es`
  (`_rap_ESoff_BA9_simcut_6`), `runs_r50eq` (`_rap_ESoff_GE9_simcut_6`), `runs_rr17` (`_rap_BA9_sim_6`,
  `_rap_GE9_sim_6`, the rows of record), `runs_uszs` (`_rap_Z1_BA9_simcut_6`, the causal run; `_rap_C2_BA9_sim_0300`,
  `_rap_C1_GE9_sim_0300`, the cold starts at 03:00:00). Tools and tables: `D:/GnssProcessorSupport/gates/userside_1221/zs_*`.
- **source:** the managing session's order of 2026-12-21; the integration session's page
  `D:/GnssProcessorSupport/gates/merge_r50/READ_network_stop.md` with its tables in `ns/`; standing invariants 1 (a
  re-seed from one epoch of code) and 7 (both edges of a mechanism are events).

**Outcome.** Open. The wrong integers after the network's stop come from zenith delays several stated sigmas off, by
several routes. S05 (GPS): kept satellite phase biases and a carry folded at once; its value is held near its first epoch
while its variance falls. The same day started cold at 03:00:00 is clean on GPS, so that defect is the stop's. With two
systems the four root stations are clean from a cold start, but S18 goes wrong there without any stop (at most 3 distinct
wrong integers at one epoch, against 14). The birth prior at 0.05 removed all of S05's wrong integers (one run) and left the over-counting. The
network's settled zenith delays are honest; the slow overconfidence seen at users is the user's own. Nothing built.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The finding and its four cases

The stop runs from 01:59:30 to 03:00:00 (3,630 s) on the simulator fixture. The key is `network.ring_fix.network_stop_s`
300 (round 50, default off, in no reference file): it releases every held integer at the first epoch after the stop.

| case | run | wrong held link-epochs | wrong decisions | station behind them | its zenith delay |
|---|---|---|---|---|---|
| S2, GPS, key on | `runs_r50p/_rap_S2_BA9_simcut_6` | 1,534 | 24 | S05 | 0.79 m at a stated 0.095 m (5 min), 0.22 m at 0.039 m (24 min, first wrong decision) |
| S2, GPS, key off | `runs_es/_rap_ESoff_BA9_simcut_6` | 13 | 0 | none (wind-up over the stop) | |
| S1, GPS and Galileo, key on | `runs_r50p/_rap_S1_GE9_simcut_6` | 17,457 | 85 | S30 (42), S31 (40), S43 (3) | 5.3 and 5.5 sigmas at the first wrong decision |
| S1, GPS and Galileo, key off | `runs_r50eq/_rap_ESoff_GE9_simcut_6` | 2,791 | 50 | S14 | 6.9 sigmas |

The first wrong decision of S2 (03:24:00, S13-G04) had a float 0.99 cycle wrong at a stated 0.154 cycle and a fraction
of 0.006. No bound on the fraction could have refused it.

## 2. What the existing keys do at a restart after a gap

Read from the ledger, the headers and the code of round 50 (`b465d60`).

| key | in the reference files | at a restart after 3,630 s |
|---|---|---|
| `network.carry_zwd`, `network.carry_zwd_in_block`, `network.zwd_carry_q` 5e-8 | armed | nothing: past `network.phase_leveling_max_gap_s` (900 s) the carried zenith delay is not folded; the state is born with no a priori |
| `network.zwd_event_inflate_m` 0.02 | armed | nothing: it widens a carried value, and the value is too old to fold |
| `network.zwd_birth_prior_sigma_m` | default 0, no reference file (card LAP) | one row for each of the 60 stations at the first epoch: mean the GPT3 climatology, sigma the value times the root of the number of stations. It acts at this edge and it tightens |
| `network.zwd_climatology_alarm_m` | default 0 | measures only |
| `network.zwd_seam_reseed`, `network.zwd_seam_reseed_q` | off | nothing: warm resume only |
| `network.coupling_absent_update` (card SRA) | off | nothing: a station absent while the network runs, not a stop of the network |
| `network.ring_fix.network_stop_s` | default 0 | releases the held integers; the released entry keeps its old value at 1 m on each band (`kRingFixReleaseFloorM2`) |
| `network.closed_loop.zwd_prior*`, cards UWD and UWD2 | user side | nothing in the network |

No existing key widens a station's zenith-delay sigma at this edge.

Carried through the stop on S2: the phase biases of 7 of 31 satellites (G01 G04 G16 G18 G26 G28 G31, sigma 0.07 to
0.10 m, right to about 1 cm), all code biases, the satellite clocks at a loose 1.9 m. The other 24 satellites' phase
biases are re-referenced and born fresh.

**The earlier cards.** Card LAP (the Oregon network, day 316): the region's common wet delay 0.6 to 0.7 m wrong in the
first half hour, locked by the first integers. That is a common mode of a small network at a cold start; the birth
prior was built to hold it and leaves a single station nearly free. Cards UWD and UWD2: the built-in user's own wet
delay, 50 to 250 mm off in its first 45 minutes. Both are starts from code; neither is the single station inside a
converged global network that this card starts from.

## 3. Desk: cold start against restart (simulator, truth from the fixture)

`zs_dist.txt`, first hour, 121 epochs of 60 stations. z is the zenith delay's error over its stated sigma.

| start | rms z, 0 to 30 min | rms z at 60 min | station-epochs over 4 sigmas | stations |
|---|---|---|---|---|
| cold, GPS | 0.78 to 1.03 | 0.83 | 0 of 7,260 | none |
| cold, GPS and Galileo | 0.83 to 1.20 | 1.03 | 1 of 7,260 | S42 (4.0 at 5 min) |
| stop, GPS, key off | 1.19 to 1.38 | 0.95 | 11 | S55 |
| stop, GPS, key on | 0.99 to 1.84 | 2.03 | 122 | S05 119, S35 3 |
| stop, GPS and Galileo, key off | 1.55 to 1.97 | 1.2 | 251 | S14 77, S49 70, S11 58, S24 25, S54 15, S22 3, S44 3 |
| stop, GPS and Galileo, key on | 0.97 to 1.82 | 3.94 | 310 | S26 107, S31 76, S30 72, S05 31, S44 21, S06 3 |

The ordinary cold start states an honest sigma on both systems. The restart does not.

**Time-correlated code errors are not the reason.** The fixture's code error is white: lag-1 correlation 0.006 at 30 s,
0.30 m at zenith on each band (`zs_exact2.txt`); its multipath with a memory is 2 to 3 cm.

**The stated sigma is attainable; the estimate is what is wrong.** An exact batch filter on the fixture's own
observation errors, with the same kept satellite phase biases and tree pins, states 0.091 m for S05 at 5 minutes
(engine 0.095 m) and is 0.05 m wrong (engine 0.79 m). Between 0 and 2 minutes S05's stated sigma falls from 0.722 to
0.136 m while its error moves from 1.22 to 1.00 m (`zs_seven.txt`). The word overconfidence names the symptom.

**What differs at the restart (GPS, key on).** At the first epoch the engine's sigma equals the exact filter's (ratio
0.98 to 1.31) at 53 stations and is smaller at 7: S18 (0.22), S08, S13, S29, S21, S05 and S16 (0.91). They are the
seven stations whose tree edge to a satellite with a kept phase bias is the same before and after the stop
(`zs_hyp4.txt`). All 23 released links from them to kept satellites start within 0.24 m rms (ionosphere-free) of their
old integers (`zs_mem.py`). Two facts explain it:

1. A release does not erase the carried ambiguity. It opens it to 1 m on each band (`networkRingFixReopenCarry`), and
   under the float vehicle an entry older than the horizon is still folded: the branch that skips it belongs to the
   leveling vehicle (`LevelingCarry.cpp`, the comment "The gap cliff").
2. With that 1 m prior the exact filter gives S05 +1.16 m at 0.734 m at the first epoch; the engine has +1.22 m at
   0.722 m (`zs_memrun.txt`).

That memory is true information on the simulator, where nothing slips over the stop. It does not explain the later
epochs: with it the exact filter has S05 at +0.33/0.535 m at the second epoch and +0.02/0.229 m at the fifth, the
engine +1.05/0.371 m and +1.00/0.136 m. From the second epoch on the engine credits S05 with information that is not
there, centred on its own first value. **The code path is not identified.** The suspicion to test first: a carried
relation between S05's zenith delay and the clock difference of G01 and G04 counted on both sides (the station's block
and the satellites' dense prior), since the entries a release opens also lose their coupling rows.

**The other 53 stations are honest through the whole hour** (rms z 0.88 to 1.20; the squares moved over the squares
claimed 0.85 to 1.11 in six windows, `zs_seven.txt`).

**The two-system case has a second pattern.** S30, S31, S26 and S44 have no or one kept edge and pass 4 sigmas later
(S31 at 20 minutes); two kept edges explain S05 there and not them (`zs_kept.txt`). Not read further.

## 4. Desk: an observed day (2026 day 153), without truth

The reference is another run of the same day that did not start or stop there, at the same epoch (`zs_field.txt`).

| start | rms z, 0 to 60 min | most stations over 4 sigmas at one epoch |
|---|---|---|
| cold, 06:00:00, GPS and Galileo | 0.50 to 1.25 | 1 (MBAR, +0.26 m at 0.038 m at 10 min) |
| stop of 990 s, key on | 0.45 to 1.43 (30 min) | 3 (REYK, ULAB, MRO1) |
| stop of 2,790 s, key on | 0.44 to 1.44 | 2 (CUSV, COCO) |
| stop of 2,790 s, key off | 1.24 to 2.33 | 6 (2 to 5 cm at 4 to 12 mm) |
| stop of 2,790 s, GPS, key off | 0.84 to 1.73 | 3 (CUSV -0.41 m at 0.066 m) |

What can be read: the start's error against a settled value once the reference's own sigma (4 to 5 mm) is small
against the difference. What cannot: an error both runs share (the common wet delay, a site's code multipath, the
satellite products), a decision's truth, and any case where the reference holds a wrong integer.

## 5. What would falsify "the zenith delay's overconfidence is the cause"

1. A run in which S05's zenith delay starts and stays near the truth still makes the 24 wrong decisions: the cause is
   elsewhere (the kept satellite phase biases, the clocks of G01 and G04).
2. A run in which the stated sigma is wider and the estimate as wrong makes them too, only later: the sigma gates the
   time, not the outcome.
3. The exact filter on the same observations is as wrong at the same stated sigma: the start is unlucky, not
   dishonest. **Already refuted at S05** (section 3).

## 6. Triage

- **The day's cold start: field-inert.** 0 and 1 of 7,260 station-epochs over 4 sigmas on the simulator, one station of
  53 on day 153. No card is held for it.
- **The restart of a running network: field-blocking for `network.ring_fix.network_stop_s`,** which is not to be armed
  on this evidence. The reference files do not carry the key.
- **The return of one station:** not measured here; card SRA found the wet delay too wide there, not too narrow.
- **A regional network's common wet delay:** another mechanism, card LAP.

## 7. The causal run (forecast before the run)

S2's arm (GPS, stop, network-stop key on) with one change: `network.zwd_birth_prior_sigma_m` 0.05, the value of card
LAP, on the engine of S2 (`gnss_processor_m1221r50_eq.exe`, sha256[:16] 7c01a0ff97a5e6d1, the same file as S2's own).
With 60 stations the row is 0.387 m wide. It does not make the sigma honest by widening it: it brings the first value
nearer the truth (GPT3 less the fixture's truth: median -0.022 m, sd 0.068 m, `zs_gpt3.py`). It also acts in the first
seven epochs of the run's own start, where nothing is carried, so the run differs from S2 before the stop as well.

| quantity | S2 | forecast |
|---|---|---|
| S05 at 03:00:00 | +1.22 m at 0.722 m | +0.21 m at 0.34 m |
| S05 at 5 min | +0.79 m at 0.095 m (8.3) | +0.14 m at 0.09 m (1.5) |
| S05 at 15 min | +0.42 m at 0.056 m (7.5) | +0.07 m at 0.055 m (1.3) |
| S05 at 24 min | +0.22 m at 0.039 m (5.5) | +0.04 m at 0.039 m (1.0) |
| S05 at 60 min | +0.091 m at 0.007 m (13) | +0.016 m at 0.007 m (2.3) |
| the 24 wrong decisions | 24 | 0 (stated probability 0.75) |

Readings, fixed before the run. The decisions gone with S05 near the truth: the zenith delay's error at S05 is the
cause, and the prior treats it by its first value; it is no proof that the sigma became honest. The error at S05 still
held near its first value while the sigma falls (squares moved over squares claimed below 0.3 between 0 and 2 minutes):
the second-epoch mechanism of section 3 is untouched. The decisions still there with S05 within 2 sigmas: falsifier 1.

---

## 2026-12-21: the causal run

`runs_uszs/_rap_Z1_BA9_simcut_6`: S2's arm with `network.zwd_birth_prior_sigma_m` 0.05, the same engine file, exit 0,
76.5 s. The arm differs from S2's in that key and the product path (`zs_arm.py`). 480 birth rows: 60 stations at 8
epochs, 7 of the run's own start and the first after the stop; none on the fallback mean.

| quantity | S2 | forecast | Z1 |
|---|---|---|---|
| S05 at 03:00:00 | +1.219/0.722 m | +0.21/0.34 | +0.260/0.339 (0.8 sigmas) |
| S05 at 5 min | +0.791/0.095 m | +0.14/0.09 | +0.164/0.066 (2.5) |
| S05 at 15 min | +0.423/0.056 m | +0.07/0.055 | +0.058/0.040 (1.5) |
| S05 at 24 min | +0.218/0.039 m | +0.04/0.039 | -0.018/0.016 (1.1) |
| S05 at 60 min | +0.091/0.007 m | +0.016/0.007 | +0.000/0.005 (0.1) |
| wrong decisions | 24 | 0 | 0 |
| wrong held link-epochs | 1,534 | | 0 |
| held share from 03:00:00 | 63.86 % | | 67.32 % (key off: 78.52 %) |
| station-epochs over 4 sigmas in the hour after the stop | 122 | | 0 of 7,260 |

Files: `zs_Z1_seven.txt`, `zs_Z1_dist.txt`, `z1/grade_Z1.txt`, `zs_mc.txt`, all in `gates/userside_1221/`.

**Read as fixed in section 7.** The wrong decisions go with S05 near the truth: the zenith delay's error at S05 is
their cause on S2, and falsifier 1 did not happen. The stated sigma did not become honest: over the first two minutes
S05's squares moved over squares claimed are 0.028 (S2: 0.097), below the bar of 0.3. The value is still held near its first
epoch while its variance falls, and S05 reaches 2.7 sigmas at 90 s. The prior made the first value good; a larger first
error would be frozen as before. One run, one realization of the noise, GPS only; S1's S30 and S31 are not covered.

## 2026-12-21: what an honest a priori would state

A zenith delay born without a prior claims to know nothing; the climatology does know something, and its error can be
measured. The settled wet delay (mean of 03:00 to 06:00) less the GPT3 climatology, on the GPS and Galileo networks of
record of eight 2026 days (143 to 147, 153 to 155, 53 or 54 stations a day; `zs_clim.txt`): common part 0.011 m rms
over the days, single stations 0.040 m, the largest 0.148 m (MRC100USA). The birth prior at 0.05 allows 0.387 m at a
single station and 0.05 m in common: about ten times and five times wider than the data. Limits: one season, six hours
a day, and the settled values carry the networks' own errors.

## 2026-12-21: what is proposed (nothing built)

1. **Find the invented information first, by an identity and not by a threshold.** At a fold, the information the engine
   takes into epoch k+1 about a station's zenith delay together with the clock differences of its tree satellites must
   equal the joint posterior of epoch k plus the stated process noise. A measure-only trace of that joint sigma, before
   and after the fold, needs no truth and holds on observed data; a ratio below one names the epoch, the station and
   the rows. One run on S2 decides. The repair follows from what it names.
2. **State the climatology's own covariance at a birth.** In place of one number times the root of the stations, two
   measured ones: a common part and a single-station part, folded as one joint row set over the stations born in that
   epoch. It says how well a wet delay is known before any data, at a cold start, a return and a restart alike.
3. **Order.** 1 before 2: with 2 alone the runs look right while the covariance stays wrong, as this run shows.

Open question for the code's owner: a released entry is folded at 1 m on each band about its old integer after any gap.
That is true information when the receiver kept tracking and false when it did not; whether the slip latch covers
every such arc at a stop was not checked.

## 2026-12-21: the same day started cold at 03:00:00

Asked by the integration session's corrected page (`gates/merge_r50/READ_network_stop.md`, sections 5 and 6). S2's and S1's
arms with the first epoch at 03:00:00 (`network.start_offset_hours` 2.9875), same observations, same engine file
(m1221r50, 7c01a0ff97a5e6d1): `runs_uszs/_rap_C2_BA9_sim_0300` (GPS, 160 s) and `_rap_C1_GE9_sim_0300` (GPS + Galileo,
409 s), both exit 0. Forecast written first (`FORECAST_zs_cold0300.md`). Both ran to 09:00, not to 06:30:30 as the
forecast says: the duration that counts is `processing.max_duration_s`. All files are in `gates/userside_1221/`.

| first hour after 03:00:00 | GPS, stop (S2) | GPS, cold | forecast | two systems, stop (S1) | two systems, cold | forecast |
|---|---|---|---|---|---|---|
| rms error over sigma, 0 to 30 min | 0.99 to 1.84 | 0.65 to 1.07 | 0.7 to 1.2 | 0.97 to 1.82 | 0.82 to 1.35 | 0.8 to 1.3 |
| station-epochs above 4 sigmas, of 7,260 | 122 | 0 | under 10 | 310 | 48 (S18 43, S06 5) | under 30 |
| distinct wrong integers, most at one epoch | 3 | 0 | 0 | 14 (6 Galileo, 8 GPS) | 3 (2 Galileo, 1 GPS) | 0 |
| the same, link-epochs of the smallest set | 236 | 0 | | 2,924 | 673 (606 + 67) | |

Distinct wrong integers are the smallest set of links that lets every other cycle close (`ns_cycles.py`; an upper
bound). The chain's own count of the two-system cold start is 10,014 wrong held link-epochs and 45 decisions. Files:
`zs_cold0300_dist.txt`, `zs_cyc_C1E.txt`, `zs_cyc_C1G.txt`. The cold rows of the smallest sets run to 09:00, the stop rows to
06:30:30.

**GPS: the defect belongs to the stop.** S05 stands at 0.1 sigmas after 5 minutes and at most 2.3 at the minutes read,
against 8.3 and 13.8 after the stop.

**Two systems: both.** None of S05, S26, S30 and S31 goes wrong from the cold start. But S18 does: its zenith delay stands
at 3.7 and 4.0 sigmas (-0.069/0.019 m at 03:30, -0.054/0.013 at 03:39) before the first wrong decision, S18-E21 at 03:39:30, stated
sigma 0.155 cycle; the wrong integer then holds it at -0.067/0.006 m, 11 sigmas, at 04:00 (`zs_s18.txt`, `zs_s14.txt`). The start at 00:31:00 of
the same fixture has no wrong integer. So a start from code can do this without a stop; one start of two on this bed did.
None of the three readings fixed before the runs fits: "GPS clean, two systems not" was to mean that S30 and S31 come from the start
itself, and they do not.

## 2026-12-21: what each root station carried at 03:00:00 that a cold start does not have

`zs_root4.py`, `zs_root4.txt`: the stop run beside the cold start on the same observations.

| station (run) | own tree edges to satellites with a kept phase bias | first epoch, stop against cold (error/sigma, m) | what it had that the cold start lacks |
|---|---|---|---|
| S05 (S2; also high in S1) | G01, G04 | +1.22/0.722 against +2.41/1.424 | two kept phase biases: half the sigma at the first epoch |
| S30 (S1) | none | +0.59/0.541 against +0.59/0.542 | nothing at the first epoch; from the second, the carry |
| S31 (S1) | none | -0.36/0.946 against -0.31/0.949 | nothing at the first epoch; from the second, the carry |
| S14 (key off) | E10, G05 | -0.05/0.017 against +0.05/0.662 | four held integers, all four wrong |

- **The carry starts at once after a stop, and late after a cold start.** A cold start folds no carry in its first seven
  epochs (`network.phase_leveling_warmup_epochs` 6, counted in emitted epochs of the run); a stop does not start that count again.
  After the stop all 60 zenith delays are carried from the second epoch (`zs_carried.txt`). This is why their median sigma falls to 0.25 m
  within 2 minutes in S1, against 0.66 m from the cold start. S30 and S31 are equal to the cold start at the first epoch and part from it after.
  That the early carry causes their error is not shown: no run was made with the warm-up repeated, and no key repeats it.
- **S14 is a different case.** With the key off, 54 of the 338 links held at 03:00:00 are wrong in the audit's frame, among them all four of S14
  (E11, E18, E36, G29), by whole cycles of wind-up over the stop. That one solve puts S14's zenith delay 5 cm off at a stated
  1.7 cm (0.000/0.005 m before the stop); the links are released at the next epoch, and the zenith delay is carried on.
- The first epoch confirms the earlier desk reading: on GPS the same seven stations stand below the cold start's sigma
  (S13 0.21, S18 0.22, S29 0.26, S08 0.34, S05 0.51, S21 0.53, S16 0.81 of it), the other 53 at 1.00.

## 2026-12-21: a second, slow overconfidence is the user's, not the network's

The verdict session read 25 still users started from code on the simulator (`gates/week_1221/reports/verdict-up_04.md`,
`gates/station_verdict_r44/out_zwd_read.txt`): none above 4 sigmas in its first 55 minutes, but later the stated sigma of the user's
zenith delay is about two times too small. The network's own station blocks do not show it (`zs_slow.txt`, 60 stations):

| minutes after the start | 60 | 120 | 180 | 240 |
|---|---|---|---|---|
| users at 15 degrees: median error over sigma (0.67 is right) | 1.2 | 1.5 | 1.8 | 2.5 |
| network, GPS, start 00:31 | 0.60 | 0.63 | 0.69 | 0.63 |
| network, GPS + Galileo, start 00:31 | 0.71 | 0.59 | 0.60 | 0.69 |
| network, GPS, start 03:00 | 0.56 | 0.63 | 0.66 | 0.66 |
| network, GPS + Galileo, start 03:00 | 0.66 | 0.71 | 0.62 | 0.74 |

At 240 minutes the users state a median 0.36 cm for an rms error of 1.15 cm, the network's stations 0.42 to 0.53 cm for 0.43 to 0.53. These
are two things: a slow one in the user's filter, and the large one after a start of the network. The first has no run here
and is not explained.
