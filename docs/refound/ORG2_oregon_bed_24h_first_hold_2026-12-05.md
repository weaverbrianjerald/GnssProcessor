# ORG2: Oregon bed, the 24 h network and the first hold

**STATUS**

- **id:** ORG2
- **topic:** network-vehicle
- **status:** open
- **summary:** The Oregon bed after card ORG's steps 0 and 1. The bed is declared before the 24 h run: a station leaves only for harm shown in a run or for a flag-only file artifact. Seven held-out users, five clean and two labelled hard. The 24 h GPS-only network of day 316 on 45 stations, read for health by 6 h block, with every pivot handover and its epoch and, per pass, the time from rise to the first hold. Then a reading from disk of a satellite's first hold: the fraction common to the network before it, what the gate tests and in which frame, whether the level before the first hold is a free datum, and a remedy as statistic, null and level with its oracle. Day 318's 24 h run follows the managing session's reading of day 316.
- **dates in the text:** 2026-12-05
- **knobs / posture:** none changed; no key added; nothing armed; no build. The 24 h network is arm A's file with the station list, the window and the product path changed (section 3).
- **code:** none. Engine `D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_m1205r10.exe`, sha256[:16] b825ff6b4028621e (as card ORG).
- **run dirs:** `D:/GnssProcessorSupport/runs_orgn/_rap_orgN_n316_24`; read only: `runs_orgn/_rap_orgA2_n316_6`, `runs_gps/_rap_sfc_n146_6`. Scripts and tables: `D:/GnssProcessorSupport/gates/orgn_step1/` (`make_arm24.py`, `user_dist.py` and this card's readers).
- **source:** [ORG](ORG_oregon_regional_network_2026-12-05.md) and [ORG part 2](ORG_oregon_regional_network_2026-12-05_part2.md); the managing session's ruling received after card ORG part 2 (A1 to A3 and the cause tables accepted; items 1 to 5: the bed, the users, the 24 h network, the first hold, this card).

**Outcome.** The 24 h network of day 316 on 45 stations is healthy: every epoch emitted, no withhold, every pass held, 98 % held past a satellite's first hour. Marks grow with the day: 9 pivot handovers (75 of 126 marks) and about two marks per returning satellite. A satellite's first hold comes 23 minutes after rise. Its common fraction is then at most 0.12 on 42 of 47 passes, and the integer level is not a free datum: the tree edge consumes it. The wait is the 600 s window, the odds gate and the persistence. No remedy proposed.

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
