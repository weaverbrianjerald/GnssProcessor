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

**Outcome.** Pre-registered. The bed is declared (45 network stations, seven users with their nearest distances) and the 24 h network of day 316 is submitted to the gate. No result yet.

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
