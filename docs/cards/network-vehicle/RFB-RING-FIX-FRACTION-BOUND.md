# RFB: the ring fix gate's fixed fraction bound of 0.20 cycle against the odds test alone (GPS-only lineage, E26)

**STATUS**

- **id:** RFB
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-01. The ring fix refuses a chord whose ionosphere-free N1 lies more than 0.20 Short set on the present base (2026-12-01 night, engine int1201j, 2 h): identity met; with the bound off the simulator stays at 0 wrong, but on day 146 the odds alone decide G04 at nine stations at a fraction of 0.27 to 0.35 cycle (4 to 5 of their stated sigma) and GUAM00GUM G09; proposed for a row: a fit test in the quantity's own scale (|frac| / sigma at a stated rate) in place of the fixed bound, not the bound off alone. Offline table (same night): the field's decided chords have a heavier tail than a normal (0.38 % above 3.29; Student's t df 6, scale 0.70, 1e-3 level 4.17; df 4.5 gives 5.31), so a fit test at an honest level does not stop the G04 event; the satellite-common cross-section check is planned as the guard (not built), the fit test as a second key, the bound kept until both are measured. After the rehost-frame session's diagnosis: the G04 case is not an event but a satellite level off by up to half a cycle (00:45 to 03:05, one uncertified anchor edge); the check's response becomes moving the satellite's level to the coherent lattice, one mechanism with detection; nothing built before the scan. After the scan: the satellite-common check is the guard (refuse and mark); the response is the existing re-attachment (network.ring_fix.reattach, KEEP_OFF, its re-arming the author's decision) and not part of this card.
  cycle from its integer, under both gate rules and before the odds test, a frozen constant. A reading of the five E26
  days (`gates/fixed_thresholds_gps_2026-12-01/BINDING.md`, row 7) counts 61,567 chord link-epochs refused by it, of
  which 16,005 pass the odds gate alone. The bound becomes the key `network.ring_fix.max_frac_cyc` (default 0.20,
  identical), and the bound off (0.5) is measured on the armed GPS-only lineage against bars registered here. Nothing
  armed.
- **dates in the text:** 2026-12-01 (registration)
- **knobs / posture:** `network.ring_fix.max_frac_cyc` (new, PARAM, default 0.20; 0.5 is no bound). Base: the GPS-only
  lineage of `int/2026-12-01` at `7b65268` (no decision cap, the two pivot-change keys, the sign release with no
  limit).
- **code:** branch `int/2026-12-01` (worktree `D:/GnssProcessorSupport/worktrees/int1201`); the key and unit suite
  `RingFixFracBound` in the commit after `7b65268`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_rfb_*` (registered below); tools in `runs_gps/_tools_gsr/`.
- **source:** the managing session (`local_b007c645`), task A5 of 2026-12-01, on the author's word of that day: "I
  prefer if we can move away from the fixed threshold approach where reasonable."

**Outcome.** Pre-registered. The 0.20 bound is put behind one key whose default reproduces the frozen rule; the bound
off is run on the simulator, the planted simulators, the five 2026 days and the 85 E26 starts, against the armed
lineage as control, with bars B1 to B7 and reading R1 fixed before any run.

---

## 2026-12-01: registration, before any run (task A5)

### Why

The gate's fraction bound `kRingFixMaxFracCyc` 0.20 (`include/network/ar/RingFix.hpp`) is a fixed number with no
source in the data's scale. Under the odds gate (`network.ring_fix.gate` "odds", the reference's) the link is refused
on the fraction first (`RingFix.cpp`, refusal `fraction`), and `pass_odds` repeats the bound; the odds themselves
(log-odds of N1 and of the wide lane's own float at least ln 1e6, from the formal sigma times
`network.ring_fix.sigma_scale` 1.0) already weigh the fraction against its sigma. The reading of row 7 (counts to be
checked as they are used): 61,567 refused link-epochs on the five days, 16,005 (26 %) passing the odds alone; the
inventory of 2026-11-19 measured 33 % more right decisions at the same wrong rate on the simulator without the bound;
on the simulator every decision behind the gate is right (916, 0 wrong), so the bound costs waiting there.

### The key (step 1)

`network.ring_fix.max_frac_cyc`, default 0.20, in (0, 0.5]; 0.5 is no bound. It replaces the constant in the gate's
`pass` and `pass_odds` and in both rules' fraction refusal; the chain memory names it only when it is not 0.20.
Identity proof: the armed lineage file with the key absent, on the new engine, against the same file on engine
`int1201d` (simulator 6 h `_rap_gps2_s_6`, day 146 `_rap_gps2_n146`): products and every trace identical, the logs
apart from engine-only lines named.

### Arms (step 2)

On the armed GPS-only lineage files of `7b65268`, plus only `network.ring_fix.max_frac_cyc` 0.5, 6 h, 4 threads,
through the run gate:
- `_rap_rfb_s_6` (simulator), the eight planted simulators of card HLA2 `_rap_rfb_p<code>_s_6`, the five days
  `_rap_rfb_n143..n147_6`, and the 85 E26 fixing starts with their never-fixing twins `_rap_agu3_rrfb{x,f}_<doy>_<site>`
  and the simulator start `_rap_rfbul_s_{x,f}`.
- Control: the armed lineage as it stands, the networks `_rap_gsr_l00_{s,n143..n147}_6` (or their re-runs on the new
  engine where an identity check names a difference), the plants at limit 0.00 `_rap_gsr_lp<code>_l00_s_6`, the starts
  `agu3_rgsrl00{x,f}`.

### Bars (the managing session's, registered as written)

- **B1 simulator:** 0 wrong decisions and 0 wrong held link-epochs (truth audit).
- **B2 planted errors:** each released no later than in the control.
- **B3 five days, reversals:** no more decisions that the release or the residual monitor later reverses than in the
  control (counted over the five days; reading R1 gives them by decision fraction).
- **B4 five days, contradicted holds:** contradicted held minutes per 1,000 held link-epochs (`contra.py` against the
  day's third run `_rap_gsr_e_s15_n<doy>_6`) not above the control.
- **B5 frame-free integers** on links both runs hold (`manager_integer_frames2.py`, self-test each): every difference
  listed, with which run the post-fit phase supports (the link's narrow-lane post-fit mean over the span, the run with
  the smaller absolute mean supported).
- **B6 held share** of hours 3 to 6: reported (no bar).
- **B7 the 85 fixing starts** against `agu3_rgsrl00x`: settled 3D median not above 3.14 cm; hold-check flags not above
  the control's; time to 10 cm and the share of epochs with a hold reported.

### Reading R1 and the question of step 4

- R1: decisions made and decisions reversed (released by the sign or the residual monitor while still held), by
  decision fraction in bins of 0.025, for the arm and the control; the decisions the arm adds (fraction above 0.20)
  shown apart, with their stated sigma.
- Step 4: what the odds gate rests on once the bound is gone (the stated sigma and its scale 1.0, row 8 of the
  ranking), and whether the decisions it adds sit where the formal sigma is known to be optimistic (card HLA's report 0:
  2.6 to 3.4 times too small over 30 minutes where post-fit rows are time-correlated and the tie is weak).

## 2026-12-01 (night): the short set on the present base (item H), and the form proposed for a row

**Base and engine.** The 6 h runs of 2026-12-01 afternoon (`_rap_rfb_*`, engine `int1201f`) are on the old base and are not read. The short set was re-run on the GPS-only files as they run tonight (the detector repair, the Sun frame correction, the parsed-product cache), engine `gnss_processor_int1201j.exe`, 2 h, through the run gate at priority 2. Arms: `runs_gps/_rap_rfbid_j_{s,n146}_2h` (the bound written as 0.20), `_rap_rfbc_j_n146_2h` (day 146's control), `_rap_rfb2_{s,n146}_2h` (the bound off, 0.5), with `_rap_rdid_j_s_2h` as the simulator's control. Reader `runs_gps/_tools_gsr/rfbj_read.py`, output `out/rfbj_read.txt`.

**Identity.** The bound written as 0.20 equals the files without it on both beds: RESULT IDENTICAL (products, every trace, the manifest and the logs).

**The bound off, simulator (2 h).** 0 wrong held link-epochs and 0 wrong decisions in both runs (44,465 right against 43,270). Decisions 462 against 457, of which 20 at a fraction of 0.20 to 0.30; held share in hour 2 80.4 against 78.5 %. Two decisions exist only with the bound off and lie above 0.20: S56000SIM G13 (fraction 0.211, sigma 0.136) and S22000SIM G15 (0.220, 0.128), at 1.55 and 1.72 of their stated sigma, both right.

**The bound off, day 146 (2 h).**
- Decisions 437 against 409: 20 at a fraction of 0.20 to 0.30 and 7 above 0.30.
- Releases by the sign or the monitor: 6 against 4. Held share in hour 2: 80.2 against 77.5 %.
- Twelve decisions exist only with the bound off and lie above 0.20. Two sit at 1.6 of their stated sigma (HKSL00HKG G01, BOR100POL G06). One sits at 2.3 (SEYG00SYC G22).
- The other nine form one event. **G04 at nine stations in nine minutes** (01:41 to 01:50: DARW00AUS, KOKV00USA, MAJU00MHL, GAMB00PYF, PARK00AUS, SOLO00SLB, WARK00NZL, MAC100AUS, with GUAM00GUM G09 at 01:49) is decided at a fraction of 0.27 to 0.35 cycle, all of one sign, with a stated sigma of 0.059 to 0.081. That is 4.1 to 4.9 of its own sigma.
- **Why the odds pass them.** The log odds are 23 to 63, because the odds compare the nearest integer with the next one (0.65 to 0.73 cycle away). They do not test whether the nearest integer fits.
- **What this event is.** A common fraction of 0.3 cycle on one satellite at every station is a satellite-level offset (a frame or bias step of G04 at that time), not nine independent near-integers.
- GUAM00GUM G09 is the link that cards HLA2 and HLA3 found contradicted.

**What the odds gate rests on once the bound is gone (step 4).** Only on the stated sigma and its scale 1.0. Where the sigma is large (0.12 to 0.14 cycle, the simulator's and day 146's ordinary decisions) the added decisions sit at 1.5 to 2.3 sigma and look sound. Where the sigma is small (0.06 to 0.08) a decision 4 to 5 sigma from its integer passes the odds. The added day-146 decisions above 0.30 all sit where the formal sigma is small and the fit is poor; card HLA found the formal sigma optimistic in exactly the time-correlated, weakly tied rows.

**The form proposed for a row.**
- **Proposal.** Replace the fixed bound by a fit test in the quantity's own scale, next to the odds: refuse a chord whose distance to its nearest integer, |frac_if| / (sigma_scale x sigma_if), exceeds the two-sided normal quantile at a stated false-refusal rate. At 1e-3 that is 3.29; it is a stated rate, not a value learned from past days.
- **What it removes and keeps on these runs.** It removes the G04 event and GUAM00GUM G09 (4.1 to 4.9). It keeps the simulator's two added decisions (1.55, 1.72) and the three ordinary day-146 additions (1.6 to 2.3).
- **The risk it does not remove.** The optimistic sigma of time-correlated rows makes the test too permissive, not too strict. The same-epoch satellite-common test (one satellite decided at many stations with one common fraction) is the stronger guard for the G04 kind of event. It would be a second key.
- **Not proposed: the bound off alone.** On day 146 it adds the G04 event.
- **What the row would need.** It waits for the managing session's word. It would be the five days and the 85 starts on the present reference, with bars B1 to B7 re-based to `_rap_sfc_*` and `agu3_rsfcx`.

## 2026-12-01 (night, later): the fit test's distribution, from the decision logs on disk (no run)

**Order.** The managing session asked for an offline table before any row: the proposed fit test's critical value rests on a distribution that the night's other replays found not to be normal.

**Method.** Every candidate chord row of the ring fix (`network_ring_fix.csv`, decided or refused, one row per chord per epoch; rows of one link in consecutive epochs are correlated) gives z = |frac_if| / (sigma_scale x sigma_if), with sigma_scale 1.0 in every file read. The sets are the simulator `_rap_usd_s_6` and the five days `_rap_sfc_n143..n147_6`, all with the fixed bound 0.20 in force, so the decided sets are censored at a fraction of 0.20. On the simulator a decided chord is right by the truth audit (0 wrong decisions). A refused row's truth is not in the trace; it is classed by whether its integers equal the link's next decision. For each set: the share above 3.29 (a normal gives 0.1 %), the 50 / 90 / 99 / 99.9 % quantiles against a normal's (0.67 / 1.65 / 2.58 / 3.29), and a Student's t fitted by maximum likelihood (location 0) with its 1e-3 level. Tool `runs_gps/_tools_gsr/rfb_fit_table.py`, output `out/rfb_fit_table.txt` (NumPy only; SciPy is not installed and nothing is downloaded).

| Set | Rows | Above 3.29 | Quantiles 50 / 90 / 99 / 99.9 % | Student's t (df, scale) | Its 1e-3 level |
|---|---|---|---|---|---|
| Simulator, decided (all right) | 916 | 0 | 0.52 / 1.16 / 1.75 / 2.25 | 200, 0.70 (normal, narrower) | 2.34 |
| Simulator, refused as later held | 43,585 | 6 (0.01 %) | 0.57 / 1.46 / 2.32 / 2.89 | 107, 0.87 | 2.95 |
| Five days, decided | 4,790 | 18 (0.38 %) | 0.51 / 1.32 / 2.56 / 4.76 | 6.0, 0.70 | 4.17 |
| Five days, decided, by day | 897 to 989 | 0.10 to 0.67 % | 99.9 %: 4.54, 4.20, 2.90, 4.86, 5.20 | 5.0 to 12.4, 0.66 to 0.74 | 3.17 to 4.53 |
| Five days, refused by the odds | 56,590 | 0 | 0.32 / 0.80 / 1.23 / 1.44 | normal, 0.48 | 1.60 |
| Five days, refused by the window | 145,392 | 288 (0.20 %) | 0.38 / 1.25 / 2.45 / 3.88 | 3.5, 0.53 | 5.42 |

**Reading.**
- On the simulator the stated sigma is conservative: right decisions are narrower than a normal (scale 0.70), and none exceeds 3.29.
- On the field the decided chords have a heavier tail than a normal (df about 5 to 6, scale 0.70). This holds even though the fixed bound censors the set: the tail comes from chords with a small stated sigma. It agrees with the night's post-fit tests, which needed Student's t with about 4.5 degrees of freedom on the field.
- At the stated rate of 1e-3 the level that holds is therefore about 4.2 (df 6, scale 0.70) to 5.3 (df 4.5, scale 0.70), not 3.29. A normal 3.29 would refuse about 0.4 % of the field's decisions, four times its stated rate.

**What the fit test then does with the cases of the short set:**

| Case | z | Normal 3.29 | t, df 6, scale 0.70 (4.17) | t, df 4.5, scale 0.70 (5.31) |
|---|---|---|---|---|
| Simulator S56000SIM G13, S22000SIM G15 | 1.55, 1.72 | pass | pass | pass |
| Day 146 HKSL00HKG G01, BOR100POL G06, SEYG00SYC G22 | 1.60 to 2.30 | pass | pass | pass |
| Day 146 G04 event (nine links) | 4.09 to 4.86 | refused | 7 of 8 refused | pass |
| Day 146 GUAM00GUM G09 | 4.46 | refused | refused | pass |

A fit test at a level the field's tail actually holds does not stop the G04 event: the event sits just at or below that level. The fit test is a sound second guard against a single chord far from its integer. It is not the guard for this event.

**The satellite-common check: a second key's plan (not built).**
- **Case.** G04 on 2026 day 146, 01:41 to 01:50 (table in the shared notes, `int1201_g04_event_day146_2026-12-01.md`). Eight stations, plus GUAM00GUM G09, are decided at ionosphere-free fractions of one sign, +0.27 to +0.35 cycle, each 4.1 to 4.9 of its stated sigma.
- **Statistic.** It uses the same epoch's cross-section, as the author asked. For one satellite, take the signed z of its chords that are candidate or decided at the epoch and in a trailing window of the ring fix's own event window. Their mean, times the square root of their number, is the satellite's common-fraction statistic.
- **Reference.** Independent links have no common sign. The level comes from the same epoch's cross-section of the other satellites' statistics (a robust scale), at a stated false-trip rate with the Student's t of that cross-section. No value is learned from past days.
- **Size on the case.** Nine links at a z of about 4.5 of one sign give a statistic of about 13, far beyond any level a cross-section of independent satellites gives.
- **Response.** The satellite's new decisions in the window are refused and its fresh holds released. The event is marked (counters, identities, a run-end line), because a common fraction of a third of a cycle on one satellite points to the product (the rehost-frame session diagnoses it from these runs).
- **Bars of a later row.** The simulator 0 wrong; the planted errors released no later than now; the five days and the 85 starts against the reference. Day 146's G04 event is caught at its first decisions.

**The form for a row (the managing session's word decides):**
- The satellite-common check is the guard for the event; it is built first, behind its own key.
- The fit test stands beside the odds as a second key, at the Student's t level of the same epoch's held chords (about 4.2 to 5.3 at 1e-3), not at the normal 3.29.
- The fixed bound of 0.20 stays until both are measured. Only then is the bound taken off.

## 2026-12-01 (night, later): the G04 case read again after the rehost-frame session's diagnosis; the plan's response changes

**What the diagnosis says** (`D:/GnssProcessorSupport/gates/gf_burst/e12/g04_day146_diagnosis.md`, read-only, from the runs on disk):
- **No event at 01:40.** G04's only phase-datum anchor is the chain edge GUAM00GUM to G04. It was born at 00:00 at 15.5 deg elevation, never certified, and kept until its re-host to NYA200NOR at 04:18:30.
- **The satellite's level was off.** From about 00:45, G04's float N1 sits 0.45 to 0.5 cycle from an integer at every station, with a coherence of 0.94 to 0.97 across 8 to 11 stations, and drifts through the half cycle near 01:30. The emitted G04 level moves about -0.6 cycle against the other satellites from 01:35 to 03:10. So the product's G04 level was off by up to half a cycle from about 00:45 to 03:05.
- **The bound-off integers were right, but early.** At KOKV00USA, MAJU00MHL and SOLO00SLB they equal the reference's later holds: the right integers, 70 to 80 minutes early, decided while the satellite's level was still about 0.3 cycle from its frame.
- **The fit test at 3.29 would refuse the reference's own G04 holds**, which sit at 4.5 to 5.6 of their stated sigma and were never contradicted.
- **The stated per-link sigma does not contain the variance of the satellite's level**, so a common offset sits at 4 to 6 stated sigma at every station.

**What changes in the plan.**
- **Detection.** The satellite-common statistic still detects the case, now read as a coherent common fraction over the satellite's float links: circular mean and coherence across stations at the epoch.
- **Response.** A coherent common fraction says where the satellite's integer lattice is. Refusing, releasing and marking is not the consistent response. The consistent response moves the satellite's level (its anchor edge, with the eq34 re-attach) to that lattice; after that the links decide normally.
- **One owner.** Detection and response are one mechanism and get one owner.
- **The fit test.** It keeps its place as a second key only at a level that holds on the field's tail. The level must also allow for the satellite-level variance missing from the stated sigma.
- **Before any code.** The rehost-frame session is scanning the five days and the simulator for how often a coherent common fraction occurs and for the smallest consistent response with the eq34 re-attach. Its table goes to the managing session, and nothing is built before it.
- **The bound.** The fixed bound of 0.20 stays in the reference meanwhile; it is what refuses this case today.

## 2026-12-01 (night, later): the guard and the response separated (the rehost-frame session's scan)

**The scan** (`D:/GnssProcessorSupport/gates/gf_burst/e12/shared_fraction_scan.md`, read-only, the five days and the simulator).
- **How often.** After the first hour, G04 on day 146 is the only long episode (131 minutes). The others are start-up cases cleared in 10 to 40 minutes, or satellites hanging from one fresh edge for a short time. The cost in held share is 0.07 to 0.39 point a day.
- **The simulator.** The floats' offset from the later right holds equals the satellites' common mean. Integers taken from the fraction minus that mean match the later holds while the mean is under 0.4 cycle, but miss by one whole cycle near a half. A per-link correction is therefore consistent only if the satellite's level moves too.
- **The re-attachment on G04.** An offline replay of the existing re-attachment (`network.ring_fix.reattach`, ledger KEEP_OFF) moves G04's edge to WARK00NZL at 01:11:00, a level step of +0.564 cycle. That puts all eight links on the reference's later holds, holdable from 01:11 instead of 02:34.

**What this card does and does not take.**
- **The guard (this card).** The satellite-common check is the guard: it refuses, and marks the event, when a satellite's chords share a common fraction. It is written on the shared cross-section routine (`network/qc/CrossSectionTest`, `math/StudentT`, merged with the held-link monitor).
- **The response (not this card).** Moving the satellite's edge to the coherent lattice is the existing re-attachment. Its re-arming, the ledger's own to-do for it (the pin at the candidates' median, the dwell counted from when the stations agree) and its fixed constants go to the author with this evidence.
- `network.ring_fix.reattach` is neither armed nor changed here.

## 2026-12-22: a correction, what a long episode costs

The scan's section above gives the cost of the episodes as "0.07 to 0.39 point a day". The numbers are something else: the share of a satellite's links that were held during its episodes (last column of the scan's table 2). The cost of a long episode is larger. In the Oregon network with GPS and Galileo on 2026 day 317, E33 stood about 0.3 cycle off from 07:16 to 14:30. The links it left unheld are 3.9 points of the day's Galileo link-epochs (25,666 of 664,717; `D:/GnssProcessorSupport/runs_rl/_rap_LCK_n317_24`, `gates/regional_loss_1221/share/e33_cost.py`).
