# ORG2: Oregon bed, the 24 h network and the first hold

**STATUS**

- **id:** ORG2
- **topic:** network-vehicle
- **status:** open
- **summary:** The Oregon bed after card ORG's steps 0 and 1. The bed is declared before the 24 h run: a station leaves only for harm shown in a run or for a flag-only file artifact. Seven held-out users, five clean and two labelled hard. The 24 h GPS-only network of day 316 on 45 stations, read for health by 6 h block, with every pivot handover and its epoch and, per pass, the time from rise to the first hold. Then a reading from disk of a satellite's first hold: the fraction common to the network before it, what the gate tests and in which frame, whether the level before the first hold is a free datum, and a remedy as statistic, null and level with its oracle. Day 318's 24 h run follows the managing session's reading of day 316.
- **dates in the text:** 2026-12-05
- **knobs / posture:** none changed; no key added; nothing armed; no build. The 24 h network is arm A's file with the station list, the window and the product path changed (section 3).
- **code:** none. Engine `D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_m1205r10.exe`, sha256[:16] b825ff6b4028621e (as card ORG).
- **run dirs:** `D:/GnssProcessorSupport/runs_orgn/_rap_orgN_n316_24`, `_rap_orgF_n316_24`, `_rap_orgF_n318_24` (the bed of record), `_rap_orgAtf_n316_6`, `_rap_orgAtc_n316_6` (card TET's flag and cut on arm A); read only: `runs_orgn/_rap_orgA2_n316_6`, `runs_gps/_rap_sfc_n146_6`. Code set-change skip (section of 11:40), engine m1205r12: `runs_orgn/_rap_orgFc_n316_24`, `_rap_orgG_n316_24`, `_rap_orgG_n318_24`, `runs_gps/_rap_sfcG_n146_6`. Scripts and tables: `D:/GnssProcessorSupport/gates/orgn_step1/` (`make_arm24.py`, `user_dist.py` and this card's readers).
- **source:** [ORG](ORG_oregon_regional_network_2026-12-05.md) and [ORG part 2](ORG_oregon_regional_network_2026-12-05_part2.md); the managing session's ruling received after card ORG part 2 (A1 to A3 and the cause tables accepted; items 1 to 5: the bed, the users, the 24 h network, the first hold, this card).

**Outcome.** The bed of record is 45 stations with UKIA00USA as the fourth clean user (hull rule, 74.5 km). Its 24 h networks of days 316 and 318 are healthy: every epoch emitted, no withhold, every pass held, 95 to 99 % held past a satellite's first hour, nine pivot handovers a day (75 of about 127 marks). Day 318's files remove no station. A first hold waits for the 600 s window, then the formal sigma under the odds gate, then 300 s of persistence: 23 to 25 minutes. A common fraction was read as the model error of the satellite's tree link; for G12 of day 316 the raw observations refute it (correction of 2026-12-22, at the end). Card TET's flag is measure only; its cut follows LFLO00USA from edge to edge and reaches G12 after 230 min.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The bed (declared before the 24 h run)

The managing session's rule: a station leaves the network for harm shown in a run, or for a flag-only file artifact,
and for nothing else. "Written from RTCM 3.0" is not a cause (card ORG: 15 of 58 files are, most of them clean).

| station | cause | evidence (card ORG) |
|---|---|---|
| LFLO00USA | harm shown | arm A against A1: 15 marks; G12 never held with it in the bed |
| LPSB00USA | harm shown | A1 against A2: its 2 marks; confounded, since A2 also left out NWBG00USA and PDTN00USA |
| NWBG00USA, PDTN00USA | flag-only artifact | the loss-of-lock flag on every GPS III L1 epoch with continuous phase (Trimble Alloy, RINEX 2.11 by teqc): 99.8 and 99.7 % of flagged epochs flag-only |
| CHZZ00USA | harm shown | A2 against A3: its 8 marks, each an interruption for every user |

KFRC00USA and P02300USA stay: real slips (KFRC00USA 0 % flag-only, P02300USA 69.8 % flag-only at 15 to 30 degrees), no
harm shown in a run. CHZZ00USA's 8 marks are attributed in A2 by their logged cause (gross line of sight, the declare
event naming CHZZ00USA); A3 also left out KFRC00USA and P02300USA, which carry none of them.

## 2. The users

Seven held-out users: MCSO00USA, TDLS00USA, COND00USA, P15400USA (new, a clean station at about 70 km) and CABL00USA
are the clean set; OAKR00USA (L1 re-initialisations 6.75 an hour) and P38100USA (11.4 flags an hour) stay as users,
labelled HARD. Every ionosphere row is a paired difference against the same start without it. OAKR00USA does not enter
the network. P15400USA leaves the network to become a user.

Three nearest network stations on the 45-station set, straight-line km (computed, GipsyX positions of day 316,
`user_dist.py`, `user_dist__rap_orgN_n316_24.csv`):

| user | label | nearest | second | third | mean of three |
|---|---|---|---|---|---|
| MCSO00USA | clean | STAY 19.1 | WDBN 22.9 | P375 48.9 | 30.3 |
| TDLS00USA | clean | PKDL 35.3 | GOBS 35.5 | GRAS 38.0 | 36.3 |
| COND00USA | clean | GRAS 49.6 | ARLN 52.3 | SPRA 55.8 | 52.5 |
| P15400USA | clean | GTPS 69.9 | ASHL 70.6 | PTSG 74.5 | 71.7 |
| CABL00USA | clean | RSBG 107.7 | GTPS 113.0 | PTSG 119.7 | 113.5 |
| OAKR00USA | HARD | YONC 69.8 | LAPN 76.1 | LCS2 76.7 | 74.2 |
| P38100USA | HARD | P392 91.7 | LKVW 97.7 | MDMT 122.6 | 104.0 |

## 3. The 24 h network of day 316

`make_arm24.py` from A2's file with `--drop chzz p154`: `runs_orgn/_rap_orgN_n316_24/arm.json`, 45 stations. Keys
against arm A's file (`_rap_orgA_n316_6`), computed (`arm_orgN_n316_24_keydiff.txt`):
- `network.stations`: 51 to 45; left out CHZZ00USA, LFLO00USA, LPSB00USA, NWBG00USA, P15400USA, PDTN00USA;
- `processing.max_duration_s` and `network.max_duration_s`: 21600 to 86400 (00:00 to 24:00, no start offset);
- `network.product_output_path`: the run directory's `products.txt`.

Gate: priority 05, `--n 1`, 4 threads (the arm's own keys). The 6 h arms of day 318 and the arm B network files of
card ORG are dropped (a user fed from the trace files needs no network key).

**Health reading, by 6 h block** (as card ORG section 7): exit and emitted epochs; held share; marks by logged cause
(pivot handover, gross line of sight with its station, other); RAIM withholds; the clock runaway count; post-fit code
and phase RMS. Every pivot handover with its epoch. Per pass (satellite, rise to set in the network): the time from
rise to the satellite's first hold.

## 4. The first hold of a satellite (a reading from disk, no build)

In this order, on the 24 h run, A2 and E26 day 146 (`runs_gps/_rap_sfc_n146_6`):
- (a) per pass: the fraction common to the network before the first hold (median over the stations' undecided links,
  its spread, its standard error) against time since rise; the epoch at which that standard error first falls under
  the sigma the gate asks of a single link; the epoch and fraction of the actual first hold; whether every link reads
  zero after it. One line a pass.
- (b) from the code (file, line): what the gate tests at a satellite's first hold and in which frame; what the
  re-level does at that hold (which value moves, by how much, whether it is an event on the wire); and whether, before
  any link of a satellite is held, its integer level is a free datum.
- (c) if (b) says it is: the remedy as statistic, null and level (the satellite levelled by the network-common fraction
  once its standard error is under a stated level, as a datum event with its mark; the first holds then by the existing
  gate at fraction zero), with its protections: a levelled station required, a minimum count of stations, and the
  bimodal case (two groups half a cycle apart: an integer conflict, not a level).
- (d) the oracle from (a): minutes earlier per pass, and the held share in the first hour after rise, on Oregon and on
  day 146.

Nothing is built; integer work goes to the simulator first when it is.

---

## 2026-12-05 09:35: the 24 h network of day 316, health by 6 h block (computed)

Run `runs_orgn/_rap_orgN_n316_24`: exit 0 in 553 s, 45 stations, 2,880 of 2,880 epochs emitted. Reader `health24.py`
(outputs `health24__rap_orgN_n316_24.txt`, `_passes.csv`, `_pivot.csv`). Blocks b1 to b4 = 00 to 06, 06 to 12, 12 to
18, 18 to 24 h.

| item | b1 | b2 | b3 | b4 |
|---|---|---|---|---|
| emitted epochs | 710 | 720 | 720 | 720 |
| skipped, gate and sigma0 withheld, clock runaway | 0 | 0 | 0 | 0 |
| held share (%) | 74.8 | 88.7 | 88.6 | 85.1 |
| held share, satellites past 60 min of their pass (%) | 98.3 | 98.4 | 98.3 | 97.4 |
| marks (satellites in R lines) | 21 | 17 | 26 | 62 |
| of them pivot handover | 18 | 9 | 15 | 33 |
| of them returning satellite | 0 | 6 | 10 | 26 |
| of them gross line of sight | 2 | 2 | 1 | 3 |
| RAIM rows (refloated) | 0 | 0 | 0 | 2 (0) |
| post-fit RMS, median over stations: code (m) | 0.286 | 0.296 | 0.283 | 0.328 |
| post-fit RMS, median over stations: phase (mm) | 0.8 | 0.8 | 0.9 | 0.8 |

b1's 710 emitted epochs are the three synced epochs at the start, as in every arm. The remaining mark is one CLK_STEP
mark (G13, b1). Gross line of sight by station: LCS200USA 4, PSPT00USA 3, RSBG00USA 1.

- **Returning satellites** (a case no 6 h run shows): a satellite back on a later pass, after a gap of 680 to 1,350
  epochs, takes a chain `returning` cut release with `declared_keys` at its first epoch and a clock-anchor decouple
  (`cta_decouple`, "carried clock older than the staleness bound") at the next, each a mark. Returning passes by block
  0, 3, 6, 14; about two marks per returning pass.
- **Pivot handovers**, 9 (clock_only epochs; pivot from network_service_health 5 min later): 348960 (00:56) G01 to G06,
  364380 (05:13) G06 to G05, 377250 (08:47) G05 to G10, 397650 (14:27) G10 to G01, 405780 (16:43) G01 to G03, 413400
  (18:50) G03 to G04, 420120 (20:42) G04 to G05, 424560 (21:56) G05 to G07, 430590 (23:36) G07 to G01; 6 to 9
  satellites marked at each, 75 of the 126 marks.
- **Rise to the first hold**, per pass (`health24__rap_orgN_n316_24_passes.csv`). Over the passes rising after the first
  10 min and lasting 30 min or more, by block of rise: 12, 10, 11 and 14 passes; median 23.5, 23.5, 23.0 and 23.2 min
  (p90 40.6, 26.3, 24.0, 31.0); none never held; held share in the first hour after rise 41.0, 54.6, 58.0 and 46.4 %.

Health: no withhold, no runaway, every pass held. Two mark sources grow with the day, the pivot handovers (4 in b4) and
the returning satellites; both are marks for every user. Reported to the managing session and to the user session
(path, trace files, user distances, handover epochs) at 09:35.

## 2026-12-05 09:35: the first hold of a satellite (computed and read from the code)

Readers `firsthold.py` (outputs `firsthold_<run>.csv`, one line a pass, and `firsthold_<run>_series.csv`) and
`refusal_pre.py` (`refusal_pre__rap_orgN_n316_24.csv`). Signed fraction f = wrap(n_if - n1) (the trace's `frac_if` is
|f|). Passes read: rising after the first 10 min and lasting 30 min or more.

### (a) The common fraction before the first hold, per pass

| run | passes read | first hold, median (min) | \|m\| before the first hold, median (p90) | \|f\| of the held link at its decision, median | other links' \|f\| 5 to 15 min after, median (share < 0.1) |
|---|---|---|---|---|---|
| 24 h `orgN_n316_24` | 47 | 23.5 (15.0 to 50.5) | 0.054 (0.12) | 0.041 | 0.080 (59 %) |
| A2 `orgA2_n316_6` | 11 | 22.5 | 0.079 (0.24) | 0.051 | 0.102 (49 %) |
| E26 day 146 `sfc_n146_6` | 0 | | | | |

- Day 146 is a global network: no satellite leaves it for more than 10 minutes, so every pass starts at ignition and
  none is read (its 32 ignition passes: first hold median 34.3 min, |m| before it 0.102, p90 0.303).
- In the 24 h run, 42 of 47 passes have |m| at most 0.12 just before their first hold. Three carry a common fraction
  above 0.2: G12 (rise 00:29, 0.298, first hold at 50.5 min), G13 (00:54, 0.26, 29.0 min) and G22 (20:28, -0.295,
  32.0 min). 76.6 % of first holds come 20 to 26 min after rise.
- The standard error of m falls under 0.190 cycle (the odds gate's sigma at fraction 0) a median 2.0 min after rise, and
  under 0.05 at a median 12.5 min (oracle B below). It is not what the first hold waits for.
- What the links are refused for before the first hold (24 h run, share of not-held rows by 5 min after rise):
  `window` 100 % at 0 to 10 min, 83 % at 10 to 15, 51 % at 15 to 20; `odds` 13, 39 and 45 % at 10 to 25 min (median
  formal sigma_if 0.215, 0.193, 0.179); `persist` up to 14 % at 20 to 25 min; `fraction` 3 to 16 % before 25 min and
  above half only after 25 min, on the few late passes with a common fraction.
- "Every link reads zero after it": not at once. 5 to 15 minutes after a first hold the other links' |f| median is
  0.080 and 59 % are under 0.1; G12's are at 0.179 (its m before the hold 0.298).

### (b) From the code

Code at e7ccb60.

1. **What the gate tests at a first hold, and in which frame.** The same test as at any hold; nothing in
   `src/core/network/ar/RingFixDecide.cpp` or `RingFix.cpp` treats a satellite's first hold apart.
   - `ringFixGate` (`RingFix.cpp`, line 290) takes the chord's two band floats in the chain frame (the frame the tree's
     integer pins realize; `RingFix.hpp` header: in that frame every chord's absolute ambiguity is its wavelength times
     an integer) and rounds the wide lane first.
   - Under `network.ring_fix.gate` "odds" (the arms) it passes when |frac_if| <= 0.20, the log-odds of N1 and of the
     wide lane are at least ln 1e6, and the wide-lane fraction is at most 0.25 (`wl_frac_max`).
   - Before it, the damage gate (`RingFixRefusal::Window`, `RingFix.hpp` line 192): the link has been a chord with a
     float for at least `network.ring_fix.event_window_s` (default 600 s, `TimeWindows.hpp` line 191), with no re-level,
     latch, gap, tree link or release inside it.
   - After it, the persistence count (`network.ring_fix.persist_epochs`, 300 s): the same integers at every epoch.
   - So the floor from a link's first float to its hold is 900 s by rule.
2. **What happens at the hold.** One diagonal prior row per band at lambda x n, sigma 1e-4 m, from the next epoch
   (`kRingFixHoldSigmaM`, `networkRingFixPriors`). No value is stepped by rule. The solve moves its free states
   (among them the satellite's phase bias) to fit the row, which is why the satellite's other links move with it.
   - On the wire it is not an R mark: A2 and the 24 h run have no mark at a first hold (every mark is a handover, a
     gross line of sight, a returning satellite or the one CLK_STEP).
   - It is declared through the settled flags and the unsettled steps (`network.ring_fix.settled_flags`,
     `unsettled_steps`, `unsettled_steps_unheld`, all armed). A satellite is settled once it is reached from its tree's
     datum receiver through held links (`ringFixSettledSats`, `RingFix.hpp` line 337). While a satellite is unsettled
     its phase discontinuity counters step at every emission, so a user restarts its ambiguity every epoch. At settling
     the counters step once more and the settled flag rises after the 10-emission wait.
3. **Is the satellite's integer level a free datum before its first hold?** Not in this code.
   - The chain's tree edge consumes the satellite's integer datum before any chord is held: its pin target is an
     integer (`draftPinTarget`, `ChainDatum.cpp` line 1330, card ORG part 2 item (c)), and any integer is admissible
     there.
   - A chord's fraction is then its double-difference residue against the tree's pins, not a free number. Its part
     common to every chord of the satellite is the error of the satellite's path to the datum receiver through the
     tree; with the root station levelled, that is the error of the one tree-edge link.
   - The gate therefore tests a number with a meaning. The wait for the first hold is not the wait for an arbitrary
     fraction to drift under the gate: on 42 of 47 passes that fraction is already at most 0.12 when the hold comes.
     The wait is the window (600 s), the odds gate on the links' own formal sigma (about 0.18 to 0.19 at 15 to 25 min)
     and the persistence (300 s).

### (c) The remedy

Item (c) was asked for if (b) found the level free; (b) finds it is not, so no remedy is proposed on this premise. On the
3 of 47 passes with a common fraction above 0.2 (G12, G13, G22), a statistic of the common fraction applies. Its closest
existing relative is `network.ring_fix.reattach` (card NRF part 12, sections 102 to 102.3; ledger KEEP_OFF). It moves an
untied satellite's tree edge after 1,800 s when at least 3 candidate links agree on a common offset of at least 0.10
cycle. It failed its simulator bars S2 and S4: it moved satellites that were already settling, delaying each by 10 to
15 minutes. The author parked it on 2026-11-17 ("no further runs or tuning"). Its ledger row lists a "pin-at-re-host
form" (the median of a satellite's converged candidates in place of one new host link's rounded float when three agree)
as the future form: the same idea as the managing session's re-level.

### (d) The oracle

Per pass, the minutes the first hold could have come earlier, and the held share in the first hour after rise if every
link's held span had started that much earlier (never before the oracle epoch or the link's own first row: an upper
bound, with no integer checked, since there is no truth on field data).
- Oracle A: m removed, every other part of the gate kept (n >= 5, spread <= 0.15, one not-held link passing the odds
  gate with sigma^2 = sigma_if^2 + SE^2, standing 10 epochs).
- Oracle B: the common fraction's own standard error in place of the links' formal sigma (n >= 5, spread <= 0.15,
  SE <= 0.05, standing 10 epochs); it skips the window and the odds gate.

| run | first hold, median (min) | oracle A: median gain (max) | first-hour held, actual -> A | oracle B: median gain (max) | first-hour held -> B |
|---|---|---|---|---|---|
| 24 h `orgN_n316_24` | 23.5 | 3.5 (22.0) | 49.5 -> 59.5 % | 12.0 (32.0) | 72.9 % |
| A2 `orgA2_n316_6` | 22.5 | 5.0 (19.5) | 36.9 -> 48.7 % | 11.0 (31.0) | 58.6 % |
| E26 day 146 | (no rising pass) | | | | |

Oracle A, the removal of the common fraction alone, gains a median 3.5 minutes. Most of oracle B's 12 minutes is the
600 s window and the odds gate, which B skips. A rule that decided an integer from the common fraction's standard error
inside the window would be a change of the damage gate, and its integers would need the simulator's truth before any
field claim.

Nothing is built. The reading goes to the author through the managing session.

## 2026-12-05 09:55: the swap, the bed of record, day 318's cause table and two tree-edge-test runs (pre-registered)

The managing session's change of the bed: P15400USA returns to the network (it is outside the hull of the others,
section 2's table) and one network station becomes the fourth clean user, by a rule declared before the reading.

**The rule.** Among the 46 stations (arm A's 51 less LFLO00USA, LPSB00USA, NWBG00USA, PDTN00USA and CHZZ00USA), a
candidate leaves and the other 45 are the network. It needs: no named pattern (KFRC00USA and P02300USA carry real
slips; the datum station MTCL00USA stays), a complete file (2,880 epochs), a GPS L1 plus L2 loss-of-lock flag share at
or below the bed's median (0.774 %, `flags_316_stations.csv`), and a position inside the hull of the remaining 45
with at least six of them around it (gps-user's test, `plane_loo.py`: the smallest k of 6 or more nearest remaining
stations whose convex hull in local east and north holds it). Among those, the largest distance to the nearest
remaining station, a PolaRx5 on a tie; CHEM00USA if none reaches 60 km.

**The choice: UKIA00USA** (C, `gates/orgn_step1/pick_user.py`, `pick_user_316.csv`, `pick_user_316.txt`). 16
candidates pass; the first three by nearest distance:

| candidate | receiver | flag share (%) | hull k | nearest | second | third |
|---|---|---|---|---|---|---|
| UKIA00USA | SEPT POLARX5 | 0.494 | 6 | SPRA 74.5 | P386 81.2 | ELG2 92.5 |
| P38600USA | SEPT POLARX5 | 0.681 | 6 | BRNT 62.0 | SPRA 79.6 | UKIA 81.2 |
| CHEM00USA | SEPT POLARX5 | 0.314 | 6 | LAPN 53.9 | PSPT 77.6 | MDMT 100.8 |

UKIA00USA is inside the hull of its six nearest remaining stations. The stations with a nearest distance at or above
UKIA00USA's fail a condition: P39200USA and LKVW00USA the flag share, SEAS00USA the flag share and the hull, P02300USA
its named pattern and the hull, PTSG00USA the hull.

**The bed of record, both days:** 45 network stations (arm A's 51 less CHZZ00USA, LFLO00USA, LPSB00USA, NWBG00USA,
PDTN00USA and UKIA00USA; P15400USA in). Users: MCSO00USA, TDLS00USA, COND00USA, UKIA00USA (clean, inside), CABL00USA
(clean, outside: the control), OAKR00USA and P38100USA (HARD). Distances on that set (C, `user_dist.py`,
`user_dist__rap_orgF_n316_24.csv`; GipsyX positions of day 316, day 318 within 0.1 km):

| user | label | nearest | second | third | mean of three |
|---|---|---|---|---|---|
| MCSO00USA | clean | STAY 19.1 | WDBN 22.9 | P375 48.9 | 30.3 |
| TDLS00USA | clean | PKDL 35.3 | GOBS 35.5 | GRAS 38.0 | 36.3 |
| COND00USA | clean | GRAS 49.6 | ARLN 52.3 | SPRA 55.8 | 52.5 |
| UKIA00USA | clean | SPRA 74.5 | P386 81.2 | ELG2 92.5 | 82.7 |
| CABL00USA | clean, outside | RSBG 107.7 | GTPS 113.0 | PTSG 119.7 | 113.5 |
| OAKR00USA | HARD | YONC 69.8 | LAPN 76.1 | LCS2 76.7 | 74.2 |
| P38100USA | HARD | P392 91.7 | LKVW 97.7 | MDMT 122.6 | 104.0 |

**The runs.** `_rap_orgF_n316_24` and `_rap_orgF_n318_24` (`make_arm24.py` from arm A's file of the day with
`--drop lflo lpsb nwbg pdtn chzz ukia`; keys against it: the station list, the two durations and the product path,
`arm_orgF_n31{6,8}_24_keydiff.txt`; the two files differ only in the day, the RINEX paths, the positions and the
product path). Gate priority 05, `--n 1`. Read by `health24.py`, both days in one table.

**Day 318's cause table of the final set** (C, `cause_days.py`, `cause_days.csv`, `cause_days.txt`; RINEX files only,
users_check's reader; flag-only here is a file test: |d(L1 - L2)| under 0.05 m and |d(L1 - C1)| under 5 m at a
flagged epoch, no MW). Declared before the reading: a station leaves on both days for a flag-only artifact (Block
IIIA L1 flag share 90 % or more, or 5 or more flagged epochs an hour of which 90 % or more are flag-only); an L1
re-initialisation pattern (5 or more flagged an hour, 50 % or more with |d(L1 - C1)| over 10 m) is read and is not a
cause.
- No station of the 45 and no user meets the flag-only bar on either day. Nothing leaves; day 316 is not re-run.
- No station changes between the days (no station's flagged rate on day 318 reaches three times day 316's). Median
  flagged epochs an hour 2.46 (day 316) and 2.33 (day 318).
- The L1 re-initialisation pattern on both days: GTPS00USA, HALF00USA, HRPR00USA, LCS200USA, ONAB00USA, PSPT00USA,
  RSBG00USA, SEAS00USA (network) and OAKR00USA (user), 5.5 to 13.1 an hour, 82 to 93 % with an L1 step. HALF00USA is
  short on both days (2,647 and 2,489 epochs). The 8 gross line-of-sight marks of `_rap_orgN_n316_24` sit on three of
  them: LCS200USA 4, PSPT00USA 3, RSBG00USA 1.
- Five stations flag 38 to 80 epochs an hour, 72 to 83 % flag-only by the file test, the same on both days, below the
  bar: BURN00USA, P02300USA, P39200USA, P39400USA, REDM00USA. They were in every arm; no mark of `_rap_orgN_n316_24`
  is theirs.

**Two runs of the tree-edge test on arm A of day 316** (51 stations; card TET's key
`network.ring_fix.tree_edge_test`, ledger UNVALIDATED, off by default, present in the m1205r10 engine; nothing armed,
the bed unchanged). `make_tet.py`: `_rap_orgAtf_n316_6` ("flag") and `_rap_orgAtc_n316_6` ("cut"), each arm A's file
with only that key and the product path changed (`arm_orgAt_keydiff.txt`); one batch, priority 05, same engine as arm
A. Expected, written before they run:
- **flag:** `products.txt` and every trace other than `network_events.csv` byte-identical to arm A's; the events file
  equal to arm A's plus `TREE_EDGE` flag and clear rows; the flagged episodes those of the offline reading (part 2,
  `tet/flags_orgA.txt`) within one sampled epoch at each edge: LFLO00USA G12 62 to 358 min, LFLO00USA G14 62 to 88,
  LFLO00USA G06 90 to 298, BASQ00USA G21 226 to 240, ARLN00USA G29 and LFLO00USA G29 300 to 358. A difference in
  products falsifies "measure only".
- **cut:** read per cut: the edge, the epoch, the moved satellites and their marks; G12's first hold after the first
  cut of its edge (part 2's bar: within about an hour) or never; per satellite, held share and marks against arm A
  (every satellite that loses held share or gains a mark is listed); new flagged episodes after a cut (a new common
  fraction elsewhere); total marks against arm A's and A2's 29. The cut acting on LFLO00USA's other edges (G14, G06,
  G29) is expected from the offline flags.

## 2026-12-05 09:50: what sets the 23 minutes to a first hold, by pass class (computed and read from the code)

The managing session's question (c): the wait from rise to a satellite's first hold (median 23 min in every block of
`_rap_orgN_n316_24`) set by the float sigma falling under the gate, by the fraction drifting, or by a rule.

**The gate, in the order the code applies it** (R, `src/core/network/ar/RingFix.cpp`, the decide loop and
`ringFixWindowOk`): (1) window: 600 s as a chord, 600 s since the link was last a tree edge, since a release and since
a re-level; (2) fraction: |f_if| at most 0.20; (3) odds: the log-odds of N1 and of the wide lane at least ln 1e6,
log-odds = (1 - 2 d) / (2 sigma^2), so the sigma the gate asks of a link at its own fraction d is
sigma_gate = sqrt((1 - 2 d) / (2 ln 1e6)), 0.190 cycle at d = 0 and 0.170 at d = 0.1; (4) persistence: 10 decision
epochs (300 s). The window is a minimum age as a chord, per link (each station's link of a satellite starts its own).

**Reader** (C, `gates/orgn_step1/firsthold_class.py`; outputs `fhc__rap_orgN_n316_24.txt`, `_passes.csv`,
`_bins.csv`): the 47 passes rising after the first 10 min and lasting 30 min or more; class by the pass's maximum
elevation (median over its stations of each station's maximum, `network_slip_raw.csv`): low under 30 degrees, mid 30
to 60, high over 60; the three passes with a common fraction of 0.2 or more before the first hold (G12, G13, G22;
section 4 (a)) form their own class. Per pass: t_window, the first epoch a link is past the window; t_gate, the first
epoch a link past the window passes fraction and odds (refused by persistence, or decided); the first hold. The step
that sets the wait is "window" when t_gate - t_window is under 1 min, "odds" otherwise. The trace carries sigma_if
and not the wide-lane sigma: the ionosphere-free half of the odds is recomputed; of all "odds" refusals of the run,
76.4 % fail the ionosphere-free odds and 23.6 % pass it (so the wide-lane odds refused them).

| class | passes | window open (min) | first gate pass (min) | first hold (min, median) | p90 | persistence (min) | step that sets the wait |
|---|---|---|---|---|---|---|---|
| high (> 60 deg) | 19 | 10.0 | 17.5 | 22.5 | 25.4 | 5.0 | odds 19 |
| mid (30 to 60) | 15 | 10.0 | 18.0 | 23.5 | 25.6 | 5.0 | odds 14, window 1 |
| low (< 30) | 10 | 10.0 | 20.5 | 25.5 | 36.9 | 5.0 | odds 10 |
| common fraction >= 0.2 | 3 | 10.0 | 24.0 | 32.0 | 46.8 | 12.0 | odds 3 |

Per class, the not-held links before the pass's first hold, by 2.5 min after rise: medians of sigma_if and of the gate
sigma at each link's own fraction, the share passing the ionosphere-free odds, and the refusal shares (window,
fraction, odds, persistence; the rest decided).

**high (> 60 deg)**

| min after rise | links | sigma_if | sigma gate | IF odds pass % | window % | fraction % | odds % | persist % |
|---|---|---|---|---|---|---|---|---|
| 0 | 368 | 0.363 | 0.148 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 2.5 | 1033 | 0.271 | 0.157 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 5 | 1843 | 0.242 | 0.164 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 7.5 | 2758 | 0.228 | 0.168 | 0.2 | 100.0 | 0.0 | 0.0 | 0.0 |
| 10 | 3460 | 0.215 | 0.170 | 1.6 | 89.9 | 1.8 | 8.4 | 0.0 |
| 12.5 | 3847 | 0.203 | 0.170 | 4.2 | 75.4 | 4.3 | 20.3 | 0.0 |
| 15 | 4092 | 0.192 | 0.172 | 12.6 | 57.3 | 6.4 | 35.8 | 0.5 |
| 17.5 | 4121 | 0.182 | 0.173 | 29.1 | 35.2 | 9.6 | 49.2 | 6.0 |
| 20 | 3654 | 0.173 | 0.173 | 43.9 | 20.0 | 13.8 | 48.9 | 17.1 |
| 22.5 | 1004 | 0.164 | 0.167 | 49.3 | 13.3 | 31.1 | 38.0 | 16.7 |
| 25 | 440 | 0.156 | 0.134 | 27.7 | 3.4 | 56.1 | 38.9 | 1.6 |
| 27.5 | 440 | 0.142 | 0.155 | 51.1 | 1.8 | 44.1 | 48.2 | 5.9 |
| 30 | 308 | 0.132 | 0.138 | 45.8 | 1.6 | 51.9 | 39.6 | 6.5 |

**mid (30 to 60)**

| min after rise | links | sigma_if | sigma gate | IF odds pass % | window % | fraction % | odds % | persist % |
|---|---|---|---|---|---|---|---|---|
| 0 | 162 | 2.163 | 0.166 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 2.5 | 584 | 0.327 | 0.165 | 0.5 | 100.0 | 0.0 | 0.0 | 0.0 |
| 5 | 1136 | 0.267 | 0.169 | 0.4 | 100.0 | 0.0 | 0.0 | 0.0 |
| 7.5 | 1775 | 0.244 | 0.172 | 0.4 | 100.0 | 0.0 | 0.0 | 0.0 |
| 10 | 2331 | 0.228 | 0.172 | 0.5 | 93.1 | 1.5 | 5.2 | 0.2 |
| 12.5 | 2737 | 0.214 | 0.172 | 1.5 | 79.1 | 4.3 | 16.4 | 0.1 |
| 15 | 2938 | 0.202 | 0.174 | 5.6 | 62.4 | 4.6 | 32.9 | 0.2 |
| 17.5 | 3005 | 0.191 | 0.175 | 16.0 | 42.1 | 5.1 | 49.2 | 3.7 |
| 20 | 2931 | 0.182 | 0.176 | 34.8 | 24.1 | 5.4 | 55.1 | 15.3 |
| 22.5 | 1554 | 0.174 | 0.176 | 53.3 | 12.9 | 6.3 | 53.9 | 26.2 |
| 25 | 301 | 0.170 | 0.170 | 46.8 | 4.3 | 15.9 | 48.5 | 30.6 |

**low (< 30)**

| min after rise | links | sigma_if | sigma gate | IF odds pass % | window % | fraction % | odds % | persist % |
|---|---|---|---|---|---|---|---|---|
| 0 | 111 | 2.220 | 0.159 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 2.5 | 337 | 0.373 | 0.166 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 5 | 569 | 0.278 | 0.172 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 7.5 | 770 | 0.243 | 0.175 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 10 | 973 | 0.223 | 0.173 | 3.5 | 89.1 | 0.6 | 10.3 | 0.0 |
| 12.5 | 1223 | 0.214 | 0.174 | 8.0 | 74.0 | 2.6 | 23.4 | 0.0 |
| 15 | 1399 | 0.205 | 0.175 | 9.6 | 61.5 | 4.3 | 34.0 | 0.1 |
| 17.5 | 1541 | 0.199 | 0.175 | 15.2 | 52.0 | 5.5 | 38.9 | 3.6 |
| 20 | 1701 | 0.194 | 0.175 | 21.5 | 44.6 | 6.3 | 41.1 | 7.7 |
| 22.5 | 1090 | 0.193 | 0.174 | 13.8 | 39.3 | 10.8 | 43.7 | 6.1 |
| 25 | 683 | 0.191 | 0.172 | 10.0 | 34.7 | 16.8 | 43.3 | 4.8 |
| 27.5 | 588 | 0.186 | 0.174 | 18.7 | 31.1 | 19.2 | 37.2 | 12.2 |
| 30 | 317 | 0.181 | 0.164 | 20.8 | 20.8 | 30.0 | 42.0 | 6.9 |

**common fraction >= 0.2**

| min after rise | links | sigma_if | sigma gate | IF odds pass % | window % | fraction % | odds % | persist % |
|---|---|---|---|---|---|---|---|---|
| 0 | 49 | 0.428 | 0.134 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 2.5 | 160 | 0.302 | 0.129 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 5 | 269 | 0.285 | 0.134 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 7.5 | 387 | 0.295 | 0.138 | 0.0 | 100.0 | 0.0 | 0.0 | 0.0 |
| 10 | 468 | 0.330 | 0.127 | 0.0 | 93.8 | 3.8 | 2.4 | 0.0 |
| 12.5 | 546 | 0.237 | 0.112 | 0.2 | 81.7 | 13.7 | 4.6 | 0.0 |
| 15 | 628 | 0.225 | 0.117 | 0.5 | 68.0 | 26.9 | 5.1 | 0.0 |
| 17.5 | 643 | 0.207 | 0.118 | 2.8 | 45.7 | 45.7 | 8.1 | 0.5 |
| 20 | 651 | 0.196 | 0.115 | 3.1 | 33.5 | 59.1 | 6.1 | 1.2 |
| 22.5 | 655 | 0.186 | 0.120 | 2.0 | 19.2 | 69.5 | 10.8 | 0.5 |
| 25 | 654 | 0.170 | 0.119 | 2.9 | 8.9 | 80.0 | 9.8 | 1.4 |
| 27.5 | 569 | 0.151 | 0.116 | 3.2 | 7.0 | 85.6 | 5.3 | 1.9 |
| 30 | 393 | 0.129 | 0.111 | 3.1 | 7.6 | 89.1 | 2.0 | 1.0 |


**Reading.**
- The wait is the rule plus the formal sigma, not the fraction. The window opens at 10.0 min on every pass (the
  minimum age as a chord). The first link past the window to pass the odds comes 7.5 to 10.5 min later by class: the
  formal sigma_if of the best links reaches the gate's sigma then (at 20 min the class medians are 0.173 against 0.173,
  high; 0.182 against 0.176, mid; 0.194 against 0.175, low). The odds sets the wait on 46 of 47 passes, the window on
  one. Persistence adds 5.0 min. 10 + 7.5 to 10.5 + 5 = 22.5 to 25.5 min, the observed medians.
- The fraction does not drift on the clean classes: the median |f| of the not-held links stays 0.07 to 0.12 cycle
  from 7.5 to 22.5 min, and fraction refusals stay at 14 % or less through 20 min in every clean class (high: 31 % at
  22.5 min, when the links still waiting are the harder ones). On the common-fraction class the fraction is the refusal from 17.5 min (46 to 98 %), and the
  first hold waits for a link whose own fraction comes under 0.20 (median 32 min, persistence 12 min: the streak
  breaks).
- The elevation enters through sigma: low passes reach the gate later (first gate pass 20.5 min against 17.5 high)
  and their p90 is 36.9 min. No elevation rule exists in the gate.

**(b) answered precisely: what ties a not-yet-held satellite's frame.** With free satellite and receiver phase
biases, an undifferenced ambiguity has no integer meaning; the chain gives it one by an S-basis (R, card ORG part 2
section on the root reading; `ChainDatum.cpp`): per band, a spanning tree whose edges are pinned at integer targets
(lambda times round(carry / lambda); a cold host at 0). A new satellite enters through one tree edge to one station.
- The pinned integer is a datum choice: any integer on that edge moves the satellite's phase bias by an integer and
  every chord of the satellite by the same integer. No fraction comes from it.
- The satellite's phase bias is then estimated from the phase of the pinned link alone (and of held chords, none
  before the first hold): a float chord adds a free ambiguity and carries no information on the bias. So the
  fraction common to the satellite's chords is the time-averaged model error of the tree link (in narrow-lane
  cycles, 10.7 cm), seen with opposite sign through every chord. It is information about the tree link, not a free
  datum: no integer pin removes it, and a different host would give a different common fraction.
- A wrong wide-lane integer on the tree link would move the narrow-lane value by f2 / (f1 - f2) = 3.53 cycles, a
  common fraction of 0.47 wrapped, not 0.3. The signed wide-lane fraction common to the chords (C, `fhc_wl_common.csv`,
  10 min before the first hold) is 0.152, 0.038 and -0.011 for G12, G13 and G22 against 0.334, 0.287 and -0.308 in
  the narrow lane: the wide lane agrees and the offset is ionosphere-free, about 3.2 cm on the tree link.
- The tree link's station (C, `network_chain_edges.csv`, band L1C, from rise to the first hold; `fhc_root_station.csv`):
  G12 at ONAB00USA, G13 at SEAS00USA, G22 at P78400USA. ONAB00USA and SEAS00USA are two of the eight network
  stations with the L1 re-initialisation signature of day 316 and 318's cause table (P78400USA flags 10.4 times an
  hour, 5.6 % with an L1 step). Over the 46 passes with a root station, the 12 rooted on those eight stations have a
  median |m| of 0.080 against 0.038 on the other 34. A reading, not a test: three passes, no truth on field data.
- So "the fraction drifting (the datum question)" does not apply: the level before the first hold is fixed by the
  tree link's data. What the first hold does is replace a one-link tie by a held chord whose integer the gate
  accepted at its own fraction; the other chords then stand at |f| median 0.080, 59 % under 0.1 (`firsthold.txt`).

Nothing is built. A rule that shortens the wait acts on the window or on the formal sigma (oracle A of section 4 (d):
3.5 min); a remedy for the common-fraction class acts on the choice of tree host.

## 2026-12-05 09:52: the bed of record, 24 h health of days 316 and 318 (computed)

Runs `_rap_orgF_n316_24` and `_rap_orgF_n318_24` (45 stations, pre-registered above; exit 0, 412 s and 465 s), with
`_rap_orgN_n316_24` (the 45 stations with P15400USA out and UKIA00USA in) for reference. Readers: `health24.py`
(`health24_<run>.txt`, `_passes.csv`, `_pivot.csv`) and the managing session's `manager_tools/product_marks.py`
(`--tow0` 345600 and 518400). Blocks of 6 h; values block 1 to 4.

| item | orgN, day 316 | orgF, day 316 | orgF, day 318 |
|---|---|---|---|
| emitted / skipped / withheld / runaway | 2880 / 0 / 0 / 0 | 2880 / 0 / 0 / 0 | 2880 / 0 / 0 / 0 |
| held share (%) | 74.8 88.7 88.6 85.1 | 75.2 89.1 88.5 85.8 | 72.7 85.8 87.6 86.5 |
| held, satellites past 60 min of their pass (%) | 98.3 98.4 98.3 97.4 | 98.3 98.6 98.2 97.4 | 95.1 97.2 98.5 98.7 |
| RAIM rows (refloats) | 0 0 0 2 (0) | 0 0 0 2 (0) | 0 1 3 0 (0) |
| post-fit code, median over stations (m) | 0.286 0.296 0.283 0.328 | 0.289 0.293 0.286 0.320 | 0.278 0.300 0.285 0.301 |
| post-fit phase (m) | 0.0008 to 0.0009 | 0.0009 | 0.0009 |
| pivot handovers | 9 (2 1 2 4) | 9 (2 1 2 4) | 9 (2 1 2 4) |
| rise to first hold, median (p90), min | 23 to 24 (24 to 41) | 23.0 23.5 23.2 23.8 (40.2 26.8 25.1 30.0) | 25.0 24.2 25.8 24.0 (34.4 35.8 32.7 28.9) |
| passes never held | 0 | 0 | 0 |
| marks, all | 126 (21 17 26 62) | 125 (21 17 25 62) | 129 (23 20 25 61) |
| in the nine handover lines (stretch age median, epochs) | 75 (217) | 75 (217) | 75 (218) |
| single, young (stretch of 10 epochs or less) | 43 (1 6 10 26) | 43 (1 6 10 26) | 43 (1 9 7 26) |
| single, old stretch | 8 | 7 | 11 |
| gross line-of-sight marks by station | LCS200USA 4, PSPT00USA 3, RSBG00USA 1 | LCS200USA 4, PSPT00USA 2, RSBG00USA 1 | P02300USA 5, LCS200USA 2, PSPT00USA 2, PKDL00USA 1 |

Handover epochs (clock_only, second of week): day 316 orgF 348960 (00:56), 364380 (05:13), 377250 (08:47), 397650
(14:27), 405810 (16:43; orgN 405780), 413400 (18:50), 420120 (20:42), 424560 (21:56), 430590 (23:36); day 318 521280
(00:48), 536700 (05:05), 549540 (08:39), 569970 (14:19), 578130 (16:35), 585720 (18:42), 592440 (20:34), 596880
(21:48), 602910 (23:28): the same pivot sequence (G01, G06, G05, G10, G01, G03, G04, G05, G07, G01) 8 minutes earlier
on day 318, the sidereal shift of two days.

Single marks on an old stretch: day 316 orgF 04:04 G28 (20 epochs), 05:30 G18 (45), 09:23 G20 (338), 10:05 G16 (330),
21:35 G21 (363), 21:35 G17 (13), 23:07 G02 (141); orgN's 15:55 G02 (584) is absent from orgF. Day 318: 00:35 and 00:36
G15 (72, 73), 00:53 twice G15 (107, 108), 07:22 G16 (21), 09:18 G20 (344), 14:25 G04 (23), 15:46 G02 (582), 16:01 G16
(27), 21:12 G05 (181), 21:27 G17 (12).

Reading: the swap leaves the 316 network as it was (every count within one of orgN). Day 318 is as healthy: every epoch
emitted, no withhold or runaway, every pass held, the same nine handovers, 43 young marks and 75 handover marks, and
gross line-of-sight marks on P02300USA (5) besides the stations of day 316. Its first hold comes 0.2
to 2.6 minutes later by block and its block-1 held share past 60 min is 95.1 % against 98.3 %.

Open observation, no work: the managing session's returning-pass form, two marks of one satellite one epoch apart at
a pass start, by design or a late drop of a stale value. Pairs of that shape in these products: G15 at 00:35:30 and
00:36:00 and at 00:53:00 and 00:53:30 on day 318, G30 at 00:44:00 and 00:44:30 in arm A. Neither the pass start nor
the cause is read.

## 2026-12-05 09:52: the two tree-edge-test runs on arm A of day 316, read against the pre-registration (computed)

Timing note: the pre-registration above carries the heading 09:55; it was committed at 09:45:12 (71d2cf9) and the
batch started at 09:45:17 (`cmds_orgAt_PREPARED.txt.done.jsonl`). Both runs exit 0 (138 s and 140 s), engine m1205r10
as arm A.

**"flag" (`_rap_orgAtf_n316_6`): measure only, confirmed.** `products.txt` is byte-identical to arm A's. Of the 64
files in `logs/` (38 traces, 26 spdlog files), 57 are byte-identical; the other seven differ only in wall-clock fields (`network_datum_graph.csv` its
last column ms, `network_service_health.csv` ms_per_epoch_window, `network_run_summary.csv` loop_ms and ms_per_epoch,
`network_run_manifest.json` the start time, config path and hash and loop_ms), in `main_log.log` by paths, timings, the order of lines written by parallel stations and the
tree-edge banner, in `network_live.jsonl` by the TREE_EDGE entries only, and in `network_events.csv` by 9 TREE_EDGE rows
(every other row identical). The episodes are the
offline reading's, each flag rising 8 min after the offline episode's first sample (the standing count: 5 sampled
epochs, every fourth epoch) and each clearing 2 min after its last sample (the first failing sample):

| edge | flag | clear | offline episode | m at the flag |
|---|---|---|---|---|
| LFLO00USA G14 | 70 min | 90 (gone) | 62 to 88 | -0.387 |
| LFLO00USA G12 | 70 | none (run end) | 62 to 358 | -0.391 |
| LFLO00USA G06 | 98 | 300 (gone) | 90 to 298 | -0.305 |
| BASQ00USA G21 | 234 | 242 (score) | 226 to 240 | -0.316 |
| ARLN00USA G29, LFLO00USA G29 | 308 | none (run end) | 300 to 358 | -0.367, -0.374 |

The pre-registration's "within one sampled epoch at each edge" holds for the clearings; the rises sit 4 sampled epochs
after the offline starts by the standing rule, which the pre-registration did not state.

**"cut" (`_rap_orgAtc_n316_6`).** 17 cuts, one every 600 s from 349830 to 359430 (the family's standing count restarts
at every cut, so a cut needs a flag standing 5 sampled epochs again). Each cut takes the flagged edge with the largest
n x s; G12's edge (n 50) loses that comparison to an edge with more chords until the 17th cut:

| cut (tow) | edge | | cut (tow) | edge |
|---|---|---|---|---|
| 349830 | LFLO00USA G14 | | 355230 | ARLN00USA G17 |
| 350430 | ARLN00USA G17 | | 355830 | ARLN00USA G19 |
| 351030 | LFLO00USA G19 | | 356430 | BASQ00USA G19 |
| 351630 | ARLN00USA G22 | | 357030 | LFLO00USA G06 |
| 352230 | LFLO00USA G06 | | 357630 | LFLO00USA G11 |
| 352830 | LFLO00USA G11 | | 358230 | LFLO00USA G13 |
| 353430 | LFLO00USA G13 | | 358830 | ARLN00USA G24 |
| 354030 | ARLN00USA G24 | | 359430 | LFLO00USA G12 |
| 354630 | BASQ00USA G17 | | | |

- **G12:** cut at 359430 (230.5 min into the run); first hold at 360330, 15 min after its cut, on 50 stations; G12's
  held share 0 % in arm A, 35.1 % here. Part 2's bar (held within about an hour of the cut) is met for G12's own cut;
  the first 16 cuts acted elsewhere.
- **The flags move with LFLO00USA.** Every flagged edge of this run but one is LFLO00USA's own edge or an edge above
  it on the tree path with 1 to 3 stations behind (ARLN00USA and BASQ00USA edges flagged at the same sampled epoch as
  LFLO00USA's edge to the same satellite; BASQ00USA G06 with 2 behind), with m between -0.28 and -0.39; the one other
  is ARLN00USA G06 with 46 behind and m +0.28 to +0.35, the complement. After each cut the walk re-hosts LFLO00USA on another satellite and the
  next flag stands on that edge 10 min later. New flagged edges appear on G11, G13, G17, G19, G22 and G24, none in arm
  A's list: the same common fraction on a new edge, not a new one elsewhere.
- **The cut links re-decide the integers they had.** 13 TREE_EDGE decide rows (3870 s after a cut, past the window
  and the persistence), every one refused as `barred_integers` with n1/n2 equal to the bar (for example LFLO00USA G19
  -1109/-891, G13 1140/890; the ARLN00USA links 0/0, their cold pin). The floats of the cut links return to the same
  integer pair: the tree edges' integers were not wrong. The offset is a fraction at LFLO00USA's side, not an integer
  error on an edge (the reading of section (b) of 09:50: a common fraction is the model error of a tie, and no integer
  move removes it).
- **Held share per satellite against arm A** (C, L1C/L2W rows): overall 61.91 % to 65.52 % (the gain is G12's). Losses:
  G29 -4.6, G18 -3.0, G06 -1.7, G17 -1.4, G19 -1.2, G05 and G22 -0.8, G24 -0.7, G11 -0.5, G13 and G14 -0.2 points;
  gains G28 +2.2, G21 and G25 +0.5, G31 +0.3.
- **Marks:** 47 against arm A's 46 (`product_marks.py`). Arm A's single mark of G24 at 359010 is replaced by marks of
  G29 at 358530 and of G24 at 359550; every other mark line is identical. The 17 cuts add one mark in all.

**Reading.** The online flag is the offline flag and measure only. The cut does not reach G12 for 230 minutes, because
the score ranks edges by n x s and the common fraction belongs to LFLO00USA's receiver side, so it follows LFLO00USA
from edge to edge; G12 is held 15 min after its own edge is cut. With LFLO00USA left out (A1 to A3) G12's first hold came
at 37 to 81 min (part 2) without any cut. Nothing armed; the bed stays as is.

## 2026-12-05 09:58: the managing session's ruling on the first hold, and the code-bias counters at a handover

**Ruling (the managing session, after 0de59e9).** Section 4 accepted, re-computed by the managing session
(`manager_tools/ringfix_firsthold.py`: 47 passes, median 23.5 min, 15.0 to 50.5, none never held). No build and no
proposal to reopen `network.ring_fix.reattach` (parked by the author on 2026-11-17); the recommendation to the author
is that it stays parked. **The first-hold item is closed for the Oregon step.**

On this bed a satellite's first network hold comes 23.5 min after rise by rule (window 600 s, odds, persistence
300 s); the user's ionosphere correction asks for six integer sites at 30 degrees or more, which comes later (R,
gps-user through the managing session: 34 to 48 min after a satellite is first offered), so the network's first hold
is not the bound today. It becomes the bound if the elevation cut of the correction is ever lowered.

**The code-bias counters at a pivot handover** (the managing session's question from the user side: at 05:13 the
wire steps 27 code-bias counters and the user returns its receiver-satellite code biases to their prior).

Read from the code (R, `src/core/products/NetworkProductEmitter.cpp`, the code-bias loop): a code counter steps when
the satellite is forced (`datumForcedBias`: under `network.datum_change_mark_scope` "clock", armed, only a satellite
the purity check refused; or `satForced` on the code channel), or, with a fresh baseline, when its (constellation,
signal) satellite set changed since the previous emission (`changed_channels`, the sum-to-zero re-reference trigger),
when its band set changed, or when |d| exceeds the bar of `network.code_bias_disc_jump_test` (armed; 0.25 of the
signal's wavelength, 0.048 m on L1, 0.061 m on L2). The phase counters use the same forced test.

Computed (`gates/orgn_step1/cb_handover.py`, `cb_handover__rap_orgF_n316_24.txt`; `cb_setchange.py`):
- At the nine handovers of `_rap_orgF_n316_24`, 225 (satellite, signal) code records, every one stepped; their values
  moved at most 0.3 mm (p99 0.2 mm), none over the bar. The phase counters of the same satellites do not step (for
  example G05 L1C and L2W at 49 before and after 05:13), and every handover satellite is kept clock-only by the purity
  check (DATUM_SCOPE clock_only, 9 of 9 at 05:13). So neither the forced mask nor the jump test steps them.
- At 05:13 the code channels lose G06 (the old pivot, setting): G05 G11 G12 G13 G21 G25 G28 G29 G18 G06 at 05:12:30,
  the same less G06 at 05:13. A handover follows the pivot leaving, so the channel set changes at every handover.
- Over the whole run: of the 2,220 (satellite, signal) pairs whose channel set changed, 2,220 stepped; of the 71,526
  whose channel did not change, 142 stepped (70 of them over the bar). Day 318: 2,199 of 2,199 and 154 of 71,553. The
  set changes on 92 (day 316) and 91 (day 318) of 2,880 epochs: every rise or set of a satellite steps every code
  counter of the constellation.
- The values do not move when the set changes: |d| p99 0.42 mm with a set change against 0.48 mm without (day 318:
  0.39 and 0.47 mm).

Why (R, `include/network/solve/Sbasis.hpp`, `codeS2zTimeLink`): the arms run `network.code_datum_time_linked`
true. The sum-to-zero row then spans the veterans with the previous epoch's sum as its target, "so membership changes
do not move the target"; the one path on which the level re-references is a channel with no veteran (a re-seed),
which the solve already marks (`this_epoch_cb_reseed`, the code and clock channels at the emit site). The emitter's
set-change trigger was written for the legacy datum, where a rise or set shifts the target by the departed bias over
m. Under the time-linked datum it declares a re-reference that did not happen, at every rise or set (about 92 epochs
a day), the nine handovers included.

A default-off change, not built: a loader key (for example `network.code_disc_set_trigger_time_linked`, default
true = today's rule) that, set false with `network.code_datum_time_linked` on, drops the `changed_channels` term from
the code-counter rule. The band-set trigger, the forced marks, the re-seed marks and the jump test stay. Same-build
golden comparison: products differ only in B-record counters; the replay reads the serialized counters
(`network.serialize_disc_counters`, armed). The consumer's response (its code biases back to the prior at each step)
then fires only at a re-seed, a forced mark or a jump over the bar.

## 2026-12-05 10:05: card TET closed for the Oregon step; the phase-counter steps outside the opening runs

**Card TET (the managing session's ruling on section (d)).** `network.ring_fix.tree_edge_test` stays off and
unvalidated, and nothing about it goes to the author: **the tree-edge-test item is closed for the Oregon step.**

**Phase-counter steps outside a pass's opening run** (the managing session's count with
`manager_tools/product_unsettled.py`: day 318 42 stepping epochs, day 316 5 on orgF and 6 on orgN). Computed with
`gates/orgn_step1/midpass_steps.py` (passes and opening runs as `product_unsettled.py`; one line per run of
consecutive stepping epochs, with the integer flag, P field 5, of L1C/L2W, the R mark and the satellite's events of
the run's first epoch and the 60 s before it): `midpass__rap_orgF_n318_24.csv`, `midpass__rap_orgF_n316_24.csv`,
`midpass__rap_orgN_n316_24.csv`. The counts agree: 7 runs and 42 epochs on day 318, 5 runs (5 epochs) on orgF 316,
6 runs (6 epochs) on orgN 316.

| day, run | satellite | epochs (time of day) | flag before / in / after | R mark | cause |
|---|---|---|---|---|---|
| 318 orgF | G06 | 34 (00:50:30 to 01:07:00) | 1/1, 0/0, 1/1 | no | integer flag lost mid-pass (a) |
| 318 orgF | G15 | 1 (00:47:30) | 1/1 throughout | no | chain re-reference (c) |
| 318 orgF | G15 | 2 (00:53:00 to 00:53:30) | 1/1 throughout | yes | gross-LOS emit (b), P023 cold expire, LCS2 re-entry |
| 318 orgF | G31 | 2 (05:53:30 to 05:54:00) | 1/1, 0/0, 0/0 | no | flag dropped at departure (d) |
| 318 orgF | G20 | 1 (09:18:00) | 1/1 throughout | yes | gross-LOS declare at PSPT (b) |
| 318 orgF | G02 | 1 (15:46:00) | 1/1 throughout | yes | gross-LOS declare at PSPT (b) |
| 318 orgF | G05 | 1 (21:12:30) | 1/1 throughout | yes | gross-LOS declare at P023 (b) |
| 316 both | G30 | 1 (00:53:30) | 1/1 throughout | no | chain re-reference (c) |
| 316 both | G20 | 1 (09:23:30) | 1/1 throughout | yes | gross-LOS declare at PSPT (b) |
| 316 both | G16 | 1 (10:05:00) | 1/1 throughout | yes | gross-LOS declare at LCS2 (b) |
| 316 both | G21 | 1 (21:35:00) | 1/1 throughout | yes | gross-LOS declare at LCS2 (b) |
| 316 both | G02 | 1 (23:07:30) | 1/1 throughout | yes | gross-LOS declare at RSBG (b) |
| 316 orgN | G02 | 1 (15:55:00) | 1/1 throughout | yes | gross-LOS declare at PSPT (b) |

Causes (C, `logs/network_events.csv` and `products.txt` of each run):
- **(a) G06, day 318, 34 epochs: the one long run, 34 of the 42 epochs.** G15 sets from 00:47:30
  (SCC companion_close at ARLN and SPRA). Its chain edges move onto G06 as `RehostUncertified` rows, each with a
  `cut_release` of G06 at that station (`rpb=1`): MTCL and GOBS at 00:49:00, GRAS at 00:49:30, PKDL at 00:51:00,
  P446 at 00:53:00. G06's flag falls to 0 at 00:50:30 (the epoch G15 leaves P063, its eq34 anchor since 00:47:30) and
  its counters step every epoch (61 to 94) while the pair is unsettled. The ring fix holds G06 again from 01:02:00
  (14 stations at 01:02:00, 20 by 01:03:30), 11.5 min after the flag fell; the flag returns at 01:07:00, the persistence
  of the fresh holds.
  The emitter code that lowers the flag at 00:50:30 rather than at the first release was not traced. A pair losing its
  flag mid-pass after an uncertified re-host, so the managing session's first named cause.
- **(b) gross-LOS emit marks, 1 or 2 epochs, an R mark at the same epoch.** The line of sight is declared gross at one
  station (PSPT, LCS2, RSBG, P023), the emit disc steps the satellite's counters once; the flag stays 1/1. A station
  event, not a loss of the integers.
- **(c) chain re-reference, 1 epoch, no R mark, flag 1/1.** `CHAIN declared_keys` (cause rehost, root G06) with
  `PHASE_DATUM eq34_reref` (re_realize L1C and L2W) at the epoch: G15 on day 318 (with `eq34_reattach` ARLN to P063),
  G30 on day 316 (one epoch after its READMIT park at departure, LKVW companion_close). The satellite's phase level is
  re-realized, which the counter declares.
- **(d) G31, day 318, the last 2 epochs of its first pass.** SCC companion_close at P446 at 05:53:30, flag 0/0 from that
  epoch to the end of the pass, READMIT park at departure at 05:54:30. The flag falls as the satellite leaves.

**The old single marks** (section of 09:50: 11 on day 318, 7 on day 316 orgF). Day 318: 5 of the 11 sit in these runs
(G15 00:53:00 and 00:53:30, G20 09:18:00, G02 15:46:00, G05 21:12:30, all class (b)); the other 6 (G15 00:35:30 and
00:36:00, G16 07:22:30, G04 14:25:30, G16 16:01:30, G17 21:27:00) fall inside opening runs (12 to 73 epochs into
opening runs of 56 to 87 epochs), so `product_unsettled.py` counts them there. Day 316 orgF: 4 of the 7 sit in class (b)
runs (G02 23:07:30, G16 10:05:00, G20 09:23:30, G21 21:35:00). Neither G06's run, nor G31's, nor the two chain
re-references carries an R mark.

**Reading.** Of day 318's 42 epochs, 34 are one event: a setting satellite's tree edges re-hosted onto G06 without a
certificate release G06 and its flag for 16.5 min, the window and the persistence of a fresh hold. The rest are single
station events (gross LOS, 5 epochs with marks), two re-realizations of a satellite's phase level and the departure of
G31. Day 316 has no class (a) event. Nothing run; nothing armed.

## 2026-12-05 11:40: the code set-change skip on the bed (computed)

The managing session's order on the code-bias counters (section of 09:58): the default-off key
`network.code_disc_skip_set_change` (branch `net/code-disc-skip-set-change`, c2971d9, merged in round 12 at 86776ff;
refused without `network.code_datum_time_linked`). Engine `gates/exe/x64-Release/gnss_processor_m1205r12.exe`,
sha256[:16] 3f3ccc13401a666d. Four runs, each exit 0 (`make_orgG.py`, `arm_orgG_keydiff.txt`: only the key and the
product path changed). Read with `cdss_compare.py` (`cdss_identity__rap_orgFc_n316_24.txt`, `cdss_key__rap_orgG_*.txt`).

- **Round 12, keys off (`_rap_orgFc_n316_24` against `_rap_orgF_n316_24`):** `products.txt` byte-identical; 58 of the
  64 files in `logs/` byte-identical; the other six differ only in wall-clock fields, the build stamp and paths
  (`network_datum_graph.csv` last column, `network_service_health.csv` ms_per_epoch_window, `network_run_summary.csv`
  loop_ms and ms_per_epoch, `network_live.jsonl` wall_ms, the manifest's start record and loop_ms, `main_log.log` no
  line left once timing lines and the run name are set aside).
- **The key (`_rap_orgG` against the same-engine run without it; day 318 against `_rap_orgF_n318_24`, round 12 being
  identical when off):** every product line is identical except B records that differ in the counter alone (69,885 and
  70,007 lines), the S line (the token `cbsetskip=1`) and its legend line.

| | day 316 without / with | day 318 without / with |
|---|---|---|
| code-counter steps (key-epochs, consecutive emissions) | 2,362 / 157 | 2,353 / 174 |
| set change alone | 2,205 / 0 | 2,179 / 0 |
| forced mark (satellite in the R record) | 87 / 87 | 105 / 105 |
| value jump over 0.25 wavelength | 70 / 70 | 69 / 69 |
| run-end: channel set changes seen, steps not declared | 276, 2,205 | 273, 2,179 |

Forced marks with the key, by the satellite's events: day 316 the second epoch of a re-seed landing 57, gross line of
sight with its retro bump 21, a datum change on every channel (the purity check's refusal at a handover) 6, the clock
step test 3; day 318 57, 30 (gross line of sight in its several forms), 12 and 6. No step is left without a cause.

- **E26 day 146 (`_rap_sfcG_n146_6`, 6 h, the wire behind agu3_r11 plus the key):** run-end "code channel set changes
  seen 0; counter steps not declared 0". The managing session's bar (stated before the run) is met: on a global network
  the trigger never fires, and the key changes nothing there.

Next, by the managing session's order: gps-user's row R0 on `_rap_orgG_n316_24` and `_rap_orgG_n318_24` against the
same users on orgF, with the managing session's declared bars (returns to the prior fall to the real re-seeds, no added wrong-looking hold,
settled value and times not worse). Nothing armed.

## 2026-12-05 night: the colour dose per receiver, continued in card PCD

The colour-dose results (the dose rule, the own-dose check and row cmbD) are in card [PCD](../cards/user-ar/PCD-USER-PHASE-COLOUR-DOSE.md).

## 2026-12-05 night: the regional pair at the bar 0.99, continued in card ORG3

The regional-pair results (rows RLn, RLn20, RQ99, RQc99, the gate census and the float table) are in card [ORG3](ORG3_oregon_regional_pair_2026-12-05.md).

## 2026-12-22: a correction, G12's common fraction is not the tree link's error

Section (b) of 2026-12-05 09:50 reads the fraction that all links of a satellite share as "the time-averaged model error of the tree link". The reading of the cut test puts it on "LFLO00USA's receiver side". For G12 on day 316 both are wrong.

- **The observation files alone** (double differences of LFLO00USA against MTCL, ONAB, LAPN, ARLN, BRNT and FWBD, 00:30 to 06:00, precise orbits) put the link to G12 within 0.02 cycle of an integer against each of the six. The network held it 0.31 to 0.39 cycle off.
- **The station is sound.** Its other satellites with two hours of data or more lie within 0.08 cycle against the first four partners and within 0.13 against the last two. None carries the 0.28 to 0.39 cycle that the flags showed.
- **What was off is the network's own level of the satellite.** It was wrong when G12 rose and froze there. LFLO00USA left the bed for this harm (section 1); its data gave no cause.

Script and lists: `D:/GnssProcessorSupport/gates/regional_loss_1221/edge/rawdd_316.py` and `edge/x316/`. Why a level freezes: `FROZEN_LEVEL.md` in the same gate folder. The test in the engine on this bed: `D:/GnssProcessorSupport/runs_rl/_rap_GC_n316_6` and its three sisters, results on card [SCL2B](../record/refound/SCL2B_shared_history_with_the_hold_2026-10-07.md).

## 2026-12-22: the code set-change skip, 98 receiver starts and the simulator (computed)

`network.code_disc_skip_set_change` on today's GPS-only receiver settings (engine m1222r50f), 49 pairs on day 316, products `runs_orgn/_rap_org{F,G}_n316_24`; runs `runs_cds/_rap_CD{0,1}_316_*`; forecast, bars and
reader `gates/code_set_change_1222`. The five bars are those of 2026-12-05.

| Bar | Read | |
|---|---|---|
| B1 returns to the prior fall to the real steps | 9,311 to 380, each at a step of its satellite | met |
| B2 wrong-looking holds added | 0 | met |
| B3 settled 3D worse by over 0.5 cm | 0 of 49, paired median 0.000 cm | met |
| B4 time to 10 cm, paired median | 0.0 min (21 later, 18 sooner) | met |
| B5 pooled held share | 94.49 to 94.21 %, -0.28 points; 15 starts lower, 1 higher | **missed** |

The first hold comes 1.0 min later in the median (44 later, 2 sooner): without the false steps a receiver's averaged code no longer looks better than it is, and it waits longer.

The simulator's two networks (`runs_cds/_rap_CDS_{GE11,BA11}_sim_6` against `runs_rB`): counter steps 684 to 10 (GPS) and 684 to 12 (Galileo). The built-in user of hours 2 to 6 is within 1 mm with two systems. With GPS alone it
moves by +50 mm in hour 2 and -10 mm in hour 3. On the five observed two-system mornings the key changes nothing in a receiver (`NOTE_two_system_receivers.md`).

**Verdict:** the key does what it was written for and gains a receiver nothing that was measured. It stays off (the managing session's order of 2026-12-26).
