# ZSS: the zenith delay's error against its stated sigma after a start from code

**STATUS**

- **id:** ZSS
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-21 at the managing session's order, on a finding of the integration session: after a
  one-hour stop of the simulated network one station's zenith delay stood 5 to 14 times its stated sigma wrong and wrong
  integers followed. The place is found (carried station rows folded while the satellite clocks are loose), a measure-only
  check names it (`network.trace_covariance_identity`, branch `qc/covariance-identity-2026-12-21`), and the remedies are
  compared on the simulator and on observed 2026 days. The candidate is made of existing keys and nothing is armed.
- **dates:** 2026-12-21 (pre-registration: the four cases, the desk tables, the forecast of one causal run; the run,
  the climatology's measured error and the proposal, the same day; the two cold starts at 03:00:00 and what each root
  station carried, the same day; the identity, the place, the sweep of cold starts and the pivot change, the same day);
  2026-12-22 (the check's first runs, the remedies side by side, observed days, the candidate).
- **run dirs (read only):** `D:/GnssProcessorSupport/runs_r50p` (`_rap_S2_BA9_simcut_6`, `_rap_S1_GE9_simcut_6`, the
  network-stop key on; `_rap_F1_ESon_GE9_n153_0612`, `_rap_S5_ESoff_GE9_n153_0612`), `runs_es`
  (`_rap_ESoff_BA9_simcut_6`), `runs_r50eq` (`_rap_ESoff_GE9_simcut_6`), `runs_rr17` (`_rap_BA9_sim_6`,
  `_rap_GE9_sim_6`, the rows of record), `runs_uszs` (`_rap_Z1_BA9_simcut_6`, the causal run; `_rap_C2_BA9_sim_0300`,
  `_rap_C1_GE9_sim_0300`, the cold starts at 03:00:00; `_rap_X1` to `_rap_X6`, the runs that name the place; `_rap_W_*`,
  the sweep and the four aimed starts; `_rap_V*`, the check; `_rap_R_*`, the remedies), `runs_zrem` (observed days). Tools and tables: `D:/GnssProcessorSupport/gates/userside_1221/zs_*`.
- **source:** the managing session's order of 2026-12-21; the integration session's page
  `D:/GnssProcessorSupport/gates/merge_r50/READ_network_stop.md` with its tables in `ns/`; standing invariants 1 (a
  re-seed from one epoch of code) and 7 (both edges of a mechanism are events).

**Outcome.** Open; the place is found and a remedy is named. Information is invented where carried station rows are folded while the satellite clocks are loose: each station then counts one common clock step as its own error. That happens after a stop of the
network and after a change of a clock pivot. The remedy is to keep the clocks held at both, with keys that exist: on the simulator 24, 85, 26 and 17 wrong decisions become 0 and no zenith delay stands above 4 sigmas; after stops cut into four observed days link-epochs unlike
the uncut day fall from 1,098 to 203. At a stop they need the network-stop key, or the wind-up carried through the stop (run on the simulator only). The clock clone, exact after a stop, is stopped by an observed day. Nothing is armed.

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

## 2026-12-21: the identity, stated before the code

Ordered by the managing session: a measure-only check, default off, that names the epoch, the station and the rows at which the
recursion invents information.

**What must hold.** Epoch k leaves a joint covariance of everything that is carried: the border (satellite clocks, phase
biases, code biases) and each station's zenith delay, ambiguities, receiver phase biases and phase colour. What epoch k+1 takes in as its prior must
be that joint covariance plus the noise the engine states for the step. Anything tighter is information nobody measured.

**The form as ordered cannot see this fault.** The order named the zenith delay with the clock differences of its satellites. The engine moves each
carried row to the new border by itself, and exactly: every single row keeps its right variance and its right covariance
with every clock. Only the covariance between two rows is lost (`carry/CouplingExact.hpp`, "the time-update covariance between rows is
dropped"). A zenith delay is one row, so that ratio is 1 whatever is lost. Checked on a replica of the recursion with the fixture's own
GPS observations: 1.0000 at every station and epoch, the faulty ones included (`covid/desk_stop_station_q4.txt`). Even all rows of one station
together are not enough: with the covariance kept inside each station the fault stays (replica, form "cross").

**The form that sees it: one honest step.** At the end of epoch k+1 the check asks what variance each station's zenith delay would have if the prior had been
exactly epoch k's joint covariance plus the stated noise, with the same data, pins and holds of epoch k+1.

> ratio = the engine's variance of the zenith delay after epoch k+1 / the variance after one honest step from epoch k

1 is honest. Below 1 the step invented information; above 1 it lost some. On the replica the lowest station reads 0.37, 0.45 and 0.70 at the three epochs
with loose clocks after the stop, and 1.000 at every epoch with held clocks.

**How the honest step is formed.** With P the border's covariance left by epoch k, Q the noise the fold applied, and F the inverse of P + Q over the carried columns, the part of the old border's
error that the new border does not know has the covariance B = P - P F P. Every carried row of every station contains that same error, times its own
coefficients. The engine gives each row its own copy. The honest step gives all rows of all stations one common copy: a few extra columns shared by the
stations, with covariance B, eliminated after the solve. Nothing else differs from the engine's own normals.

| | read from | when |
|---|---|---|
| the border's covariance left, and the noise the fold applied | the copy the row update itself uses (`cxu_epoch`) | epoch k+1, still epoch k's |
| each station's covariance and coefficients left | the estimator, copied by the check at the end of epoch k | epoch k |
| the rows as they entered | the station's carried block before whitening (`pl_blk`) | epoch k+1 |
| data, pins, holds, the border's prior | the normals of the accepted solve | epoch k+1 |

The check runs in the observer slot after the last solve (AfterClockQc). It writes its own trace, counters and events and nothing the solve reads.

**What it prints.** Per epoch and station: rows entered, rows matched with what epoch k left, rows dropped, rows of an older epoch, the engine's sigma, the honest
sigma, the ratio, and the three rows (station, satellite, kind) that state most of the excess. Per epoch: how many clocks were loose, the lowest ratio over the satellites' clocks, the
lowest over the stations. At the end of the run: station-epochs read, how many below 0.8 and 0.5, and the lowest with its epoch and station.

**What else it catches,** besides a stop: a change of a constellation's clock pivot (its clocks are folded loose for four epochs); a satellite that returns or is born again
(its clock is loose); a row folded twice; a row whose variance was scaled or lost its coefficients on the border, the first of the two double counts already in the
record (CTU2, the receiver code bias). For a station that returns after a gap the reference of the last epoch does not exist; there
the check reads the weaker statement that a station's covariance given the border cannot have shrunk while it was away.

**What it does not see.** A wrong value; a noise that is stated too small; a statement repeated as new data at every epoch (the integer holds, the
code-bias datum rows, a refolded birth prior: the second double count in the record). It is one step, not the sum of many: an error of 1 % an epoch reads 0.99.

**The two leads of the first reading, now read in the code.** (1) "The relation of S05's delay against the G01 and G04 clocks counted on both sides of the fold": it is
not. An ambiguity pinned as a tree edge gets no carried row and is not harvested (`carry/LevelingCarry.cpp:258`). (2) "A released link keeps its old integer at 1 m on each band and is folded past the
900 s horizon": it is, 624 entries at the stop on S2 (`ar/RingFixHold.cpp:829`, `ar/AmbFloat.cpp:292`). It is not this fault: the exact filter with the same memory stays honest (S05 +0.33/0.535 m at the second epoch, `zs_memrun.txt`).

## 2026-12-21: the place, found at the desk and by three runs

**Carried rows folded while the satellite clocks are loose.** A clock folded loose gets 0.03 m2 of noise an epoch instead of 8.7e-7. The old clock's error is then no longer
known to the new border, all of it goes into the rows, and each station counts it as an error of its own. Sixty stations then average down one
error as if it were sixty. The epochs in question, from `network_events.csv`:

| when the clocks are loose | carried rows folded in the same epochs |
|---|---|
| start of a run, epochs 2 to 5 | none: the first are folded at epoch 8 (`network.phase_leveling_warmup_epochs` 6) |
| after the stop, 03:00:30 to 03:01:30 | yes, at all 60 stations; the stop does not start the warm-up again |
| after a change of the clock pivot, four epochs | yes, at all stations |

**The replica** (`covid/perrow_replica.py`: 60 stations, GPS, the fixture's observations after the stop, an exact joint filter beside the engine's form; it draws its own spanning tree):

| S05, error/sigma (m) | engine, S2 | replica, engine's form | replica, exact |
|---|---|---|---|
| 03:00:00 | +1.22/0.722 | +1.08/0.725 | +1.08/0.725 |
| 03:00:30 | +1.05/0.371 | +0.80/0.397 | +0.30/0.583 |
| 03:01:00 | +1.10/0.213 | +0.62/0.274 | +0.16/0.482 |
| 03:01:30 | +1.07/0.150 | +0.73/0.226 | -0.05/0.401 |
| 03:02:00 | +1.00/0.136 | +0.64/0.204 | -0.05/0.336 |
| 03:05:00 | +0.79/0.095 | +0.75/0.134 | +0.04/0.140 |

Files `covid/replica_stop_q4.txt`, `covid/desk_stop_station_q4.txt`. With the clocks held from the second epoch the engine's form never states less than 1.00 of the exact variance (`replica_stop_l1.txt`).

**The runs,** forecasts first (`FORECAST_zs_loose_clocks.md`), engine m1221r50 (7c01a0ff97a5e6d1), keys that exist already:

| run | change | station-epochs above 4 sigmas in the first hour, of 7,260 | wrong decisions | forecast |
|---|---|---|---|---|
| C2, GPS, cold start | | 0 | 0 | |
| X1 | C2 with the warm-up at 0: the carry folds while the clocks are loose | 299 | 11 | over 50; 1 or more |
| S2, GPS, stop | | 122 | 24 | |
| X2 | S2 with the clock clone (`network.carry_coupling_clock_clone`), which keeps the old clocks as columns for one epoch; it needs `network.handover_stransform_dense` | 10 (S53, 4.3 at most) | 0 | under 10; 0 |
| X3 | S2 with `network.handover_stransform_dense` alone, the control of X2 | 122 | 24 | as S2 |

S05 in X2: +0.60/0.532, +0.48/0.393, +0.28/0.299, +0.24/0.236 m at the four epochs from 03:00:30, -0.01/0.014 at 15 minutes (S2: +0.42/0.056).
Held link-epochs right: 159,864 in X2, 126,764 in S2. In X1 the stations that fail are S28, S21, S06, S19 and S05: S21 ends the hour at +0.19/0.006 m, 34 sigmas.
So the same fault can be made in a clean cold start and removed from the stop. Files: `zs_X1_dist.txt`, `zs_X2_dist.txt`, `ci_read_1.txt`.

**In the record already.** The loss is known and was accepted for held clocks: card CTU section 4; card SCL sections 4 and 4.1 (variance ratio 0.163 at 16 stations on the unit network at 1.5e-4 m2 an
epoch); card WSX asks for a check like this one. The largest clock noise ever tried with the shipped form is 6e-4 m2 an epoch; a loose clock gets 50 times
that, and no one had read a covariance there (`covid/notes_record.md`, section 2).

## 2026-12-21: how often a cold start decides a wrong integer

Ordered by the managing session. The rows of record (two systems and GPS only) started cold at ten times of the fixture's day, three hours each, engine m1221r50; all 20 runs exit 0. Both 00:31:00
starts equal the row of record over their three hours (zenith delays and sigmas, 21,600 rows each, largest difference 0).

| start | two systems: station-epochs above 4 sigmas in the first hour, of 7,260 | wrong decisions | GPS: above 4 sigmas | wrong decisions | first change of a clock pivot, minutes after the start |
|---|---|---|---|---|---|
| 00:31 | 1 (S42) | 0 | 0 | 0 | Galileo 169.5 |
| 02:00 | 0 | 0 | 0 | 0 | Galileo 80.5, GPS 162.5 |
| 03:00 (C1, C2) | 48 (S18 43, S06 5) | 45: 3 distinct | 0 | 0 | **Galileo 20.5**, GPS 102.5 |
| 04:00 | 0 | 0 | 0 | 0 | GPS 42.5 |
| 06:00 | 0 | 0 | 0 | 0 | none in three hours |
| 08:00 | 0 | 0 | 4 (S32) | 0 | none |
| 10:00 | 0 | 0 | 0 | 0 | none |
| 12:00 | 0 | 0 | 0 | 0 | none |
| 14:00 | 0 | 0 | 0 | 0 | GPS 161.0 |
| 16:00 | 0 | 0 | 3 (S07) | 0 | GPS 41.0, Galileo 85.0 |
| 18:00 | 7 (S31) | 0 | 0 | 0 | none |

**One start hour of eleven with two systems, none of eleven with GPS.** The forecast (two of ten new two-system starts wrong, likely one to four) was too dark: none was. By the rule fixed before the runs, 0 of the new
starts means an unlucky hour. It is not chance alone, though: 03:00 is the only start whose clock pivot changed in the first 40 minutes. The first wrong decision there, S18-E21 at
03:39:30, follows that change: S18 stood at 1.9 sigmas at 03:20, 2.5 at 03:25 and 3.7 at 03:30. Runs that test this are named below. The smallest-set count is given only where the audit found a wrong integer.
Files: `sw_read_1.txt` to `sw_read_3.txt`, `zs_sweep_GE9_a.txt`, `zs_sweep_b.txt`, `zs_sweep_c.txt`, `sw_same.txt`, `ci_loose_times.txt`; runs `runs_uszs/_rap_W_*`.

## 2026-12-21: a change of the clock pivot does the same

When a constellation's clock pivot changes, all its clocks are folded loose for four epochs (`cta_decouple`, reason=datum) while every station's rows are carried: the conditions
of the stop. In C1 that happened at 03:20:30, 20 minutes after the start. Forecasts first (`FORECAST_zs_loose_clocks.md`), engine m1221r50, files `ci_when.txt`, `sw_read_4.txt`, `zs_aimed.txt`:

| run | pivot change, minutes after the start | station-epochs above 4 sigmas, before / after it | wrong decisions | forecast |
|---|---|---|---|---|
| C1, two systems, 03:00 | Galileo 20.5 | 4 / 104 (S18 103) | 45 | |
| X4: C1 with the clock clone | the same | 5 in the first hour, all S06 | 0 | 0 |
| X5: C1 with `network.clock_anchor_datum_keep`, which keeps the clocks held across the change | clocks not released | 5 in the first hour, all S06 | 0 | 0 |
| two systems, 03:05 | Galileo 15.5 | 0 / 0 | 0 | |
| two systems, 03:10 | Galileo 10.5 | 0 / 42 (S37) | 0 | |
| GPS, 04:20 | GPS 22.5 | 0 / 6 (S36) | 0 | |
| GPS, 04:30 | GPS 12.5 | 0 / 207 (S08 153) | 17 | |
| X6: the 04:30 start with the clocks kept held | clocks not released | 0 in the first hour | 0 | 0 |

The start at 04:30 shows it best. At the change S08 stood at -0.14 m with a stated 0.047 m (2.9 sigmas); 2.5 minutes later at -0.15 m with 0.021 m (7.0 sigmas): the
error unchanged, the variance down by five. Ten minutes later it stood at 8 sigmas, and at 04:58:00 the first wrong integer was decided, at S21.

The forecast for the four aimed starts was stations above 4 sigmas after the change in at least three and wrong integers in at least two. Found: three, one of them slightly (S36, six epochs), and one. **A pivot
change in the first 25 minutes put wrong integers into 2 of 5 cold starts; the other 21 cold starts read today have none.** Whether it does harm depends on how far off
a station happens to stand at that moment, which is why four starts of a kind differ.

**How often it happens.** On this fixture twice in 19 hours for each constellation. On observed global networks not once in the first six hours of 2026 days 143 to 147 and 153 to 155, two postures each
(16 networks, `ci_pivot_rate.txt`). In the regional network of day 316 (`runs_lap/_rap_LV6_n316_24`, Oregon) 14 times in 24 hours, GPS 9 and Galileo 5, with 4 to 9 clocks each time. A regional
network loses its pivot satellite every few hours, so the conditions occur there most often. In its settled state they leave no mark: with zenith delays stated at 4 to 8 mm, the variance over the five minutes after
each of the 14 changes moves by a median factor of 0.82 to 1.20, inside the ordinary five-minute steps of the same run (10 to 90 %: 0.84 to 1.09) but for three (`ci_regional.txt`), one of them downward (0.82, Galileo, minute 180). The harm belongs to a network that has not
settled, where the old clocks' error is large.

## 2026-12-21: candidates for the repair, none written

The order is that the check names the place first. What the runs above say about each candidate:

| candidate | exists | the stop | a pivot change | cost and doubt |
|---|---|---|---|---|
| keep the clocks held across a pivot change (`network.clock_anchor_datum_keep` with `network.handover_stransform_dense`) | yes, default off | no | yes (X5, X6) | both keys unproven on observed days since the chain is armed |
| fold no carried row while the clocks are loose, as a cold start does | no; small | yes, by analogy: 26 cold starts | no: it would throw away the phase of a settled network | after a stop it drops what three epochs gave |
| the old clocks as one-epoch columns, only at epochs with loose clocks (the clone, restricted) | the clone yes, default off; the restriction no | yes (X2) | yes (X4) | at held clocks the record finds the clone slightly worse (SCL, 0.033 against 0.025 m); time not measured here |

The third covers every case, a satellite's return included; the first two are cheaper and partial.

## 2026-12-21: the check as reviewed, and what its statement above gets wrong

Four readers and two sceptics read the check before its build and compared it with independent solutions (`covid/scratch/review/`). The section "the identity, stated before the
code" is corrected as follows.

1. **"The first of the two double counts already in the record (CTU2)" is not seen.** Both double counts of the record were folded beside the station's block, as diagonal priors. Such a
   statement stays in both systems and reads 1. The run-end table of contributions counts that channel; the reference files fold no carried state on it.
2. **"A row folded twice"** is seen only when the second copy enters the row's covariance inside the block.
3. **At a change of the clock pivot** the four loose epochs after it are compared, the epoch of the change is counted and not compared: the engine re-expresses the border's prior after the rows are built,
   and in the reference's form not exactly. At that epoch the zenith delays' variances of S2 are 1.04 to 1.22 times those of X3, the exact form, at all 60 stations (median 1.12); the
   difference is gone after half an hour (`ci_pivot_epoch.txt`). There information is lost, not invented.
4. **A row an event has cut loose from the border** is compared through its whole variance. The engine clears such a row's coefficients and does not always raise its variance; the
   row then states more than was known. The first version of the check passed over these rows.
5. **Added:** states a station left that have no row now are counted, not read. The weaker statement for a returning station is in the code.

In the review's ports the honest step equals a batch over the raw observations of both epochs to 1e-6 of the sigma.

## 2026-12-21: three numbers above corrected

1. **The two-system cold start at 03:00:00 (C1) has at most 2 distinct wrong integers at one epoch and 498 link-epochs in the smallest sets, not 3 and 673.** The link S36-E26 (175 link-epochs) is not wrong. The
   counting tool took the whole cycles of wind-up at the first epoch the trace shows the link (03:03:00, -0.501 cycle), the engine at the first epoch it sees the satellite (03:00:00, -0.494 cycle); the
   rounding turns over in between. The engine's own audit calls the link right. What is left hangs on S18 alone (`remedy/SIM_README.md`, section 5).
2. **Its first wrong decision is at 03:39:00.** 03:39:30 is the first epoch the link is held.
3. **The regional network of day 316 keeps its clocks loose far longer than the reference:** its `network.clock_anchor_recouple_epochs` is 60, not 4, so a whole constellation is loose beside carried rows at 841 of its
   2,880 epochs. The reading that its settled variances show no mark holds for the five minutes after each change, and it was read under that key.

## 2026-12-21: which remedy is exact, which loses and which invents

Ordered by the managing session. The replica was run in the engine's form up to the event, with the start as the engine makes it (clocks loose at epochs 2 to 5, first carried rows at epoch 8). From that ONE state each form was continued for 40
epochs and compared with the honest continuation: the whole joint covariance moved with the same clock noise as the form. Below 1 is information invented, above 1 information lost
(`remedy/exactness.py`, `exactness_stop.txt`, `exactness_stop_e.txt`, `exactness_pivot.txt`; GPS, 60 stations). A second reader's own code gives the same numbers to two digits (`remedy/challenge/exact/`).

| form | after the stop: lowest, median at epoch 10, highest | stations below 0.95 at the worst epoch | after a change of pivot 12.5 minutes into a start: the same | stations below 0.95 |
|---|---|---|---|---|
| none: every row its own copy of the clock step | **0.19**, 2.07, 20.5 | 22 | **0.32**, 1.82, 7.4 | 20 |
| (a) the warm-up again: no carried row for seven folds | 1.43, 10.1, 55 | 0 | 2.10, 55, 648 | 0 |
| (b) the clone: the old clocks stay as columns for one epoch | 1.00, 1.06, 1.12 | 0 | **0.74**, 1.10, 1.41 | 10 |
| (c) the clocks stay held through the change of pivot | does not act | | 1.00, 1.22, 9.6 | 0 |
| (e) the clocks held again at once (`network.clock_anchor_recouple_epochs` 1) | 1.00, 1.25, 22 | 0 | **0.35**, 1.71, 8.3 | 20 |
| (b) with (c) | as (b) | 0 | 0.92, 1.00, 1.09; 1.00 for the first five epochs | 1, at epoch 40 |

- **(a) forgets.** Nothing can be counted twice when nothing is carried. It is honest and the most wasteful: the median sigma goes from 96 mm back to 900 mm at a change of pivot and stands at 217 mm 14 epochs later, where the honest value is 46.
- **(b) keeps the step common while it enters**, whatever loosened the clocks. The fold is exact. The harvest after it is not: it stores each station's rows given the new border alone, and what two stations still share about the old clocks is dropped
  there. After a stop that share is small and dropping it errs on the safe side. With mature rows and four loose folds in a row it does not, and some stations state too little.
- **(c) removes the reason.** The satellites' clocks have not moved, only the reference; with the exact change of frame the loose noise has nothing to express. It does nothing at a stop.
- **(e) is the same thought after a stop:** the rows are first folded at the second epoch back, and from there the clocks are held. At a change of pivot one loose fold stays.
- **What none of the events shows:** at held clocks every row's private copy of the small step loosens it a little at every epoch: without any loose fold (form (e) at the stop) the median variance is 1.2 times the honest one after eight epochs, 2.0 after 20 and 4.8 after 40. That is lost in every run today. Only (b)
  stops it, which is why the clone settles about twice as fast; and card HFT, section 7, stopped a weaker form of the same (`network.carry_coupling_exact_cross`) on observed days, because the loosening lets a float move when its first value was poor.

## 2026-12-21: the check on its first run

Built (branch `qc/covariance-identity-2026-12-21`, 710741c, engine `gnss_processor_covid1221.exe`, 548a7ef7e356c345), 81 of 81 named tests. **It changes nothing:** S2 run again with the key on (`runs_uszs/_rap_V1_S2_check`) gives S2's
products and all 24 other common traces to the byte, and S2's events but for the check's own 13 rows (`covid/v1_whole.txt`). 592 of 600 epochs compared, 35,520 station-epochs, 49 s of the run's time.

| epoch | clocks | lowest ratio | stations below 0.8 | forecast |
|---|---|---|---|---|
| 03:00:30 | 30 loose | S05 0.486 (0.371 m stated, 0.532 honest) | 4 | S05 0.35 to 0.6 |
| 03:01:00 | 30 loose | S05 0.445 | 5 | below 0.8 |
| 03:01:30 | 30 loose | S05 0.627 | 2 | below 0.8 |
| 04:43:00 to 04:44:30, after the GPS change of pivot | 30 loose | S43 0.973 | 0 | below 0.8: **wrong** |
| all others, 34,500 station-epochs | held | S42 0.451 at 00:35:30 | 2 | nothing below 0.95: **wrong, 10 are** |

- The stop is named as it was said, epoch, station and links (S05's G27, G31, G09).
- The change of pivot at 04:42:30 falls into a settled network whose delays are stated at 4 to 7 mm. There it leaves no mark, which agrees with the reading above that the harm belongs to a network that has not settled.
- **The ten station-epochs with held clocks are a third form of the fault, and nobody had it on the list.** In all ten a satellite leaves the station whose link defined the satellite's phase bias in the chain's tree: nine times it is re-hosted with an unknown
  integer step, once it leaves the whole network. The bias goes out of the border, every row of that station had a coefficient on it, and each row takes the bias's error as its own. Of 141 re-hosts with held clocks, 101 had a known step (lowest ratio 0.999); of the 40 with an
  unknown step the station hung from the satellite in 21 (lowest 1.000) and the satellite from the station in 19 (9 below 0.95) (`covid/rehost_why.py`). One station, one epoch each.

## 2026-12-21: open rows

| | what | evidence | not known |
|---|---|---|---|
| O1 | **The change of pivot in the engine's own form loses 4 to 22 % of the zenith delays' information**, half an hour long. With `network.handover_stransform_dense` it does not | S2 against X3 at 04:42:30: variances 1.040 to 1.215 times, median 1.115, at all 60 stations; median 1.037 after five minutes; gone after 30; the delays differ by up to 4.6 mm (`ci_pivot_epoch.txt`) | whether it costs an integer or a user anything |
| O2 | **An event response that cuts a carried row loose from the border clears its coefficients and leaves its variance.** The variance kept is the one GIVEN the border (`ar/AmbFloat.cpp:50-104`; the same in `qc/GrossLos.cpp:261-267`, key off), so the row then states less than was known | day 146 (`runs_es/_rap_ESk_GE9_n146_6`): 3,463 such rows folded, 168 at exactly the variance they were left with, 79 with less than the phase bias of their own satellite alone; day 153: 4,343, 118 and 49; most in the first ten minutes (`covid/scratch/review/lens_reads_drops2.py`) | its effect on a decision; the check counts such rows (`cut`) and reads them through their whole variance |
| O3 | **A satellite whose bias hung from a station leaves it by an unknown step** (above) | ten station-epochs in S2, lowest 0.45 | how often on observed days; `network.carry_coupling_departed_clone` was built for departed states and is parked (card BCL) |

## 2026-12-22: what the exactness table does not see

A reader rebuilt the table with separate code (agreement to two decimals), then put the engine's own tree, noises, holds and releases into the replica; that version gives the stated variances of the engine within about 2 % at nearly all
stations (`remedy/challenge/exact/`). Three corrections follow.

1. **At a change of pivot a second door opens.** The old pivot satellite leaves the solve with its tree edges, and the phase datum releases what hung on them: at 03:20:30 24 satellite phase biases and most of that system's carried ambiguities. Every row that stays takes the
   released biases' error as its own copy: open row O3, at every change of pivot. Neither the held clocks nor the clone covers it. Against the honest step the lowest station at the Galileo change reads 0.71 with the clocks held (X5), 0.79 with the clone (X4), 0.63 with
   both; at the GPS change of the 04:30 start 0.98 with the clocks held. The engine's output shows the fall: S45 from 25 to 21 mm in that one epoch, S54 from 17 to 13 (`remedy/door2.py`). No wrong decision is known from it. The check counts that epoch and does not compare it.
2. **Without a remedy it is worse than the table says:** 0.19 of the honest variance at the 04:30 start (S08), not 0.32.
3. **The clone's 0.74 after a change of pivot** comes from the replica's phase noise and tree. With the engine's it is 0.99 for ten epochs, then 0.79 at one station. After the stop the clone is exact in the engine too (X2, 0.98 to 1.02).

Over hours the clone is not exact: on the unit network of card SCL2 (gate U1) it states 0.28 of the exact variance of the clock level after 600 epochs at the held rate, the engine's form 0.42.

Found beside it, cause not looked for: after each cold start on the simulator all 60 zenith delays share an offset of 20 to 64 mm for about half an hour, in every run read and in no form's stated sigma (`remedy/challenge/exact/common_offset.txt`).

## 2026-12-22: the check on the two-system stop and on a cold start with an early change of pivot

S1 and C1 (two hours) with the key on (`_rap_V2_S1_check`, `_rap_V3_C1_check`); S1's products and 25 common traces equal its own run's to the byte. The last column ranks the stations by the product of their ratios over the loose epochs, lowest first.

| run, event | lowest ratio | stations below 0.8, epoch by epoch | the station the wrong integers hang on, its rank of 60 | first wrong decision |
|---|---|---|---|---|
| S2, stop | S05 0.445 | 4, 5, 2 | S05: 1 | 03:24:00 |
| S1, stop | S24 0.360 | 10, 11, 3 | S05: 2, S26: 3 (both above 4 sigmas in the first hour) | |
| S1, Galileo change of pivot at 03:20:30 | S34 0.367 | 7, 5, 0, 0 | S31: 2 | 03:33:00 |
| C1, the same change | S09 0.482 | 6, 5, 0, 0 | S18: 2 | 03:39:00 |

So the check names the station behind the wrong integers 11 to 22 minutes before the first of them. S30, the second root of S1, stands 17th and 12th: it is not named. With held clocks 19 of 33,720 station-epochs of S1 and 4 of 12,900 of C1 are below 0.95, again
where a satellite whose bias hung from the station leaves by an unknown step (S1: 12 of 26 such re-hosts, lowest 0.386, and 2 of 31 where the station hung from the satellite, lowest 0.832; all 186 with a known step at 0.999 or above). After its last review one counter was corrected (states lost at a station
without any row); 14 of 14 cases (f25673a).

## 2026-12-22: the remedies side by side

Engine m1221r50 (7c01a0ff97a5e6d1); arms, readers and forecasts in `remedy/` (`FORECAST_remedies.md`, `SIM_README.md`, `sim_table.py`). Remedies: (b) and (c) as above; **ce** is (c) with `network.clock_anchor_recouple_epochs` 1, the clocks held through a change of pivot and
held again at once after a stop; bc is the clone with (c). Each event from its epoch to the end of the run.

| event | remedy | wrong decisions | station-epochs above 4 sigmas, first hour / whole window | held share, hour 1 / 2, % | median sigma after 30 min, mm | rms of error over sigma then |
|---|---|---|---|---|---|---|
| stop, GPS (S2) | none | 24 | 122 / 229 | 11.7 / 77.1 | 25.3 | 1.84 |
| | cold start at the same second (C2) | 0 | 0 / 0 | 19.9 / 86.0 | 25.8 | 1.02 |
| | (b), the same as bc | 0 | 10 / 10 | 37.4 / 92.0 | 11.8 | 1.27 |
| | **ce** | 0 | **0 / 0** | 16.0 / 84.7 | 25.4 | 0.84 |
| stop, two systems (S1) | none | 85 | 310 / 928 | 13.5 / 81.9 | 19.2 | 1.82 |
| | bc | 0 | 14 / 14 | 39.9 / 91.0 | 7.4 | 1.28 |
| | **ce** | 0 | **0 / 0** | 20.2 / 87.1 | 19.0 | 1.01 |
| change of pivot at 03:20:30 (C1) | none | 26 | 85 / 151 | 52.4 / 90.7 | 5.9 | 1.35 |
| | (b) | 0 | 0 / 0 | 66.5 / 91.3 | 4.4 | 0.94 |
| | (c) | 0 | 1 / 1 | 54.1 / 91.3 | 5.4 | 0.98 |
| | **ce** | 0 | **0 / 0** | 55.2 / 91.3 | 5.3 | 0.99 |
| change of pivot at 04:42:30, start 04:30 | none | 17 | 173 / 207 | 20.9 / 78.9 | 17.9 | 2.46 |
| | (c) | 0 | 0 / 0 | 23.7 / 81.4 | 17.2 | 1.17 |
| | **ce** | 0 | **0 / 0** | 24.5 / 82.1 | 17.3 | 1.17 |

Every remedy ends the wrong integers. The clone settles about twice as fast and states its delays a little too surely; the held clocks leave no station above 4 sigmas anywhere. The ordinary six hours with ce (two systems, list A on) equal their twin: 0 wrong, held share within 0.8 point,
the user within 2 mm from the second hour on. **Remedy (a)** has no key: `carry_warm` must not simply go false in mid-run, because it also switches off the hold rows, the slip latch and both RAIM tiers. Written as a patch, not compiled: 213 lines of code, refused beside `network.station_position_prior`,
which list A arms (`remedy/warmup_restart.md`). A short pause of 270 or 630 s does no harm on the simulator, with or without a remedy.

## 2026-12-22: observed days

**The clone is stopped by day 154.** Twins are the rerun's networks with list A; integers free of frames, the measures of card HFT, section 7.

| GPS only, 6 h | integers that differ from the twin | link-epochs over 4 sigmas off every integer, hours 2 to 6 | decisions over 3 sigmas off | against the arm |
|---|---|---|---|---|
| day 154, twin | | 50 on 6 links | 4 of 934 | |
| day 154, bc | 35 on SGOC-G19, 17 more not attributable (SGOC-G24, G21) | **2,053** on 23 links | 16 of 978 | the phase contradicts SGOC-G24 from 00:59 to 01:33 |
| day 154, ce | 0 of 192,957 | 51 on 6 | 3 of 932 | nothing |
| days 146 and 147, ce | 0 and 0 | 2,184 and 670 (twins 2,180 and 672) | as the twins | nothing |

It is December's harm at December's station, for December's reason: the clone also takes away the loosening at ordinary epochs that lets a poorly started float move. The simulator cannot show it. Two armed pieces of list A stand aside while the clone is on: `network.coupling_absent_update` and
`network.parallel_carry_harvest`; it costs 14 to 18 % more processor time.

**ce changes nothing where nothing happens.** Two systems, day 146: 0 of 388,009 integers differ; day 153 with the union schedule: 0 of 475,585, rule K takes out one station in both; built-in user within 0.6 mm from the second hour on. **No observed network of these has a change of pivot**: day 153's pivot stays through the
holes, because the pivot is a satellite and the reference station is no part of the choice. So (c) has not been seen at a change of pivot on observed data.

**The stop on observed days.** The simulator's stop (01:59:30 to 03:00:00, `network.ring_fix.network_stop_s` 300) cut into four days, GPS only, each read against the same day uncut, the wind-up at the restart taken out (`remedy/make_cut.py`, `cut_sum.txt`):

| after 03:00:00 | none | ce |
|---|---|---|
| link-epochs held on another integer than the uncut day: 146, 147, 154, 155 | 1, 461, 581, 56 | 1, 147, 70, 56 |
| together | **1,099** of 443,449 on 25 links | **274** of 442,102 on 6 links |
| link-epochs over 4 sigmas off every integer | 1,582 | 595 |
| held share of the first hour, % | 29.3, 28.9, 13.9, 23.1 | 31.6, 28.2, 13.8, 19.1 |

Day 153 with its own three stops and the same key, two systems (round 50's S5): link-epochs off every integer 11,912 to 1,412; integers that differ from the network that did not stop 184 to 378 (Galileo, five links for three) and 58 to 49 (GPS), of 21 % and 4 % more held in both (*Galileo misread: 59 to 0, table below*).
**Read again on 2026-12-22 (07:45), with a mistake of the reader mended.** It took the start of a link's wind-up count from the first row of the ring fix, which may stand minutes or an hour after the first modelled epoch; when the angle passes half a cycle in between, the link reads one cycle off on both bands. Found by the stop's session on the
simulator, whose truth the mended reader now meets (ten links at 03:00:00, nothing else). With the starts and angles of the engine's own trace (day 153: from three runs with that trace on, the same product bytes, `remedy/make_tw.py`), link-epochs unlike the network that did not stop:

| | none | ce |
|---|---|---|
| days 146, 147, 154, 155, cut | 0, 461, 581, 56: **1,098** | 0, 147, 0, 56: **203** |
| day 153, its own stops, stop key on: Galileo, GPS | 59, 58 | **0**, 49 |
| day 153, stop key off: Galileo, GPS | 813, 89 | 1,570, 1,335 |

The counts are the fewest links found that explain every open cycle, an upper bound; a link that stands in no closed cycle cannot be judged (6.2, 6.4 and 7.3 % of the held link-epochs on days 146, 147 and 154, nearly all in the hour after the start and the hour after the stop: `remedy/reread/cut_*_blind.txt`). The 203 stand on the same links in both cut runs (MAJU, SGOC), so all that stood only without a remedy is gone; which network is right there is not known, these days have no truth (`remedy/reread/`).
The built-in user's first hour after the stop is mixed: 33 mm better on day 146; 17, 117 and 269 mm worse on 154, 147 and 155.

**Without the network-stop key ce does harm.** Day 153 on the reference station's schedule and without that key: 1,336 GPS link-epochs differ against 90, Galileo 1,991 against 1,016 (*read again: 1,335 against 89, 1,570 against 813*). The integers from before the stop then enter the first solve after it (142 GPS and 145 Galileo at 10:46:00 in the run without a remedy) and are dropped one epoch
later. Four loose epochs wash that solve out; clocks held at once keep it.
The simulator says the same with truth: S2 without that key has 13 wrong held link-epochs and no wrong decision without a remedy, 3,106 and 19 with ce (`runs_ns/_rap_NS0_BA9_simcut_6`, `_rap_NS0c_BA9_simcut_6`, engine 5d2307984133e08d; run by the session that
builds the stop's second form, the audit lines read again here).
**S1 (two systems) is mixed:** without that key ce leaves 1,755 wrong held link-epochs and 22 wrong decisions after the stop against 2,791 and 50 without a remedy, but 416 station-epochs above 4 sigmas against 251, and a held share of 77.3 against 78.1 % (`runs_ns/_rap_NS0c_GE9_simcut_6`, `runs_r50ceq/_rap_ESoff_GE9_simcut_6`; sent by the same session, read
again in `remedy/sim_table_nokey.txt`). **With the wind-up carried through the stop beside ce (`network.stop_windup_walk`) both are clean:** no wrong link-epoch, decision or station-epoch above 4 sigmas, held 83.0 % at S1 and 81.8 % at S2 (`runs_ns/_rap_NSwc_{GE9,BA9}_simcut_6`). The integers from before the stop are then right when the held clocks keep them.

## 2026-12-22: the candidate

**The satellite clocks stay held as long as nothing has happened to a satellite.** A change of reference and a stop of the network are not events of a clock.

| | keys | state |
|---|---|---|
| change of the clock pivot | `network.clock_anchor_datum_keep`, `network.handover_stransform_dense` | exist, act only there, cost nothing measured, leave all of list A in force; the second also ends the loss of open row O1. No harm on record; never run with a pivot satellite that fails, never seen on observed data |
| stop of the network | `network.clock_anchor_recouple_epochs` 1, only together with `network.ring_fix.network_stop_s` | exists; the key also shortens the wait of a single clock let go by the step test. A form for the stop alone (a clock released by the gap is held again after one quiet epoch) is a few lines at `solve/ClockAnchor.cpp:904` and belongs to the stop's second form |

Not cured by it: the released phase biases (O3), and the loss at ordinary epochs.

**The first part continues on card [ZSS2](ZSS2-CLOCKS-HELD-THROUGH-A-PIVOT-CHANGE.md),** which holds its proof on sixteen observed changes of pivot (day 316).
