# LLP: a loss-of-lock digit counts at a network station only on the phases it models

**STATUS**

- **id:** LLP
- **topic:** slip
- **status:** closed
- **summary:** Pre-registered 2026-12-22. A receiver writes a loss-of-lock digit for every signal of its file. The network's scan asked every phase, so a digit on a signal the network does not model (Galileo E6 beside E1 and E5a) left the satellite's wide lanes untested at that epoch. The key `network.cycle_slip.lli_modelled_signals_only` (default off) makes every place ask only the phases the station's model takes. Built with unit cases; the pair of runs is as forecast and moves no product. Armed 2026-12-27.
- **dates:** 2026-12-22
- **knobs / posture:** `network.cycle_slip.lli_modelled_signals_only`, default false; armed 2026-12-27 in the 14 GPS + Galileo and GPS-only reference files. The user's own key for the same rule is `estimation.cycle_slip.lli_taken_signals_only` (card [LLT](../../../cards/slip/LLT-LOCK-LOSS-ON-TAKEN-SIGNALS.md)), armed.
- **code:** branch `net/lock-loss-modelled-signals-2026-12-22`: `include/network/slip/LossOfLock.hpp` (which phases are asked), `include/slip/MwSlipDetector.hpp` (`applyStationLockLossScope`), its callers in `src/core/network/slip/`; unit cases `tests/network/test_loss_of_lock_digit.cpp`, `tests/network/test_network_slip_qc.cpp`, `tests/test_mw_taken_lock_loss.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_alr`; forecast `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/arc_life/FORECAST.md`.
- **source:** the documentation session's second list, point slip_ar-3 (`D:/GnssProcessorSupport/gates/latex_docs_1222/CODE_FINDINGS_2.md`); the managing session's order of 2026-12-22.

**Outcome.** The pair of runs is as forecast: 133 satellite-epochs of 6 h are tested again, and no product, flag, held integer or user error moves (section of 2026-12-26). On 2026 day 147 the case is mended: a second freeing of an answered slip is gone (E36 at WARK00NZL), receivers equal. Armed 2026-12-27 in the 14 reference files; closed 2026-12-28. The key gives the wide-lane test back 127 to 214 satellite-epochs of 6 h in the two-system files of the 2026 days (0.03 % of all samples), so little can move: a slip on such an epoch is seen one epoch earlier. At a station whose receiver flags such a signal most of the time the test is gone most of the time (MAC100AUS on 2024 day 129: 62 % of its Galileo samples).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

`MwSlipDetector::hasAnyPhaseLockLoss` asks the digit of every phase in the observation file. On the network's uncombined path
one digit withholds the satellite's wide-lane sample at that epoch (the arc and its statistics stay). The other readers of
the network walk the same list: the evidence for the common-band verdict, the share of satellites that decides whether a
station's reports are credible, and, on the legacy pivot datum, the datum station's re-reference.

Each tracking loop loses lock on its own. A digit on a signal the network does not model says nothing about the ambiguities
it carries, and the response already frees modelled signals only. Card LLT read this side on 2026-12-06 and found no harm: in
five 6 h runs 885 of 2,520 reports stood only on such signals, and none freed or dropped a modelled ambiguity. What is lost
is the wide-lane test at those epochs.

## 2. The key

`network.cycle_slip.lli_modelled_signals_only` (bool, default false). With it one function says for every place which phases are
asked: those the station's model has observed on the satellite at some epoch so far, this one included, and those of the
epoch's wide-lane pairs. The list is never shortened: a phase left out for some epochs keeps its ambiguity, and a break during
that time must still free it. The station's wide-lane detector keeps the list, so a station without one asks every phase, and
the loader says that the key is inert without `network.cycle_slip.mw_detect`.

At the run end one line gives the satellite-epochs with a digit on a modelled phase and those passed over, by signal.

## 3. Pre-registered reading

One pair, same engine, key off and on: 2026 day 143, 6 h, GPS with Galileo, the reference file.

1. Satellite-epochs passed over: 127 to 214 (the documentation session counted the eight two-system runs of the record).
2. Before the first such epoch nothing differs.
3. New wide-lane flags at those epochs: few, and each one is read against the raw phases.
4. Held integers in the cycle form, held share, the built-in user and the sigma0 census: no change beyond the neutral spread.

## 2026-12-26: the pair of runs

2026 day 143, 6 h, GPS with Galileo, `runs_alr/_rap_llp_on` against `_rap_n143_new` (run 2026-12-22; forecast `arc_life/FORECAST.md`, section 5).

| | forecast | key off | key on |
|---|---|---|---|
| satellite-epochs passed over | 100 to 250 | 0 | 133 |
| products | equal | | equal to the byte |
| slip flags | few new ones | | the same |
| held share | equal | 79.899 % | 79.899 % |
| built-in user, by hour | neutral | | equal |
| common-band rows opened by a digit | fewer | 518 | 382 |

The key does what it says and nothing of the record moves by it on this day. Its use is a station whose receiver flags a signal outside the model most of the time (MAC100AUS on 2024 day 129); no 2026 day
read so far has one.

Proven: mends its case, no harm measured: ready to be armed.

## 2026-12-27: day 143 does not show the case mended; day 147 has one

**Corrected.** The section above closes with "mends its case". It shows that the key does no harm: on day 143 no flag and no freed ambiguity changes, so nothing there was mended either.

**A case is on 2026 day 147** (raw rows of the control `runs_r51rec/_rap_GE14_n147_6`). E36 at WARK00NZL slips at 277830: the wide lane moves by 64 m, the geometry-free by 22 m, and the receiver flags both
modelled phases. At 277860 its digits stand on L6X and L7X only, and the wide-lane sample is withheld for them. At 277890 the wide-lane test meets the slip of 277830 and frees both bands a second time, 60 s
after the slip. With the key the test should run at 277860.

The pair with the key on, two systems and GPS alone, is queued (`runs_alr/_rap_llp147_on`, `_rap_llp147g_on`; forecast `arc_life/FORECAST.md`, section 6).

**Missing for the arming:** that pair.

## 2026-12-27: the pair of day 147: the case is mended

2026 day 147, 6 h, key on against the runs of round 51, the same engine (`runs_alr/_rap_llp147_on`, `_rap_llp147g_on` against `runs_r51rec/_rap_GE14_n147_6`, `_rap_BA14_n147_6`; table
`arc_life/read_llp147.txt`; forecast `arc_life/FORECAST.md`, section 6).

| | forecast | GPS with Galileo | GPS alone |
|---|---|---|---|
| satellite-epochs passed over | 100 to 250; 5 to 25 | 222 | 22 |
| the freeing of E36 at WARK00NZL at 277890 | gone | gone | |
| other freeings | none new with a digit as the cause | one new, E07 at DARW00AUS at 261570 | the same |
| products | | largest difference 0.8 mm in a phase bias, 0.3 mm in a clock | equal to the byte |
| network integers (2,938 decisions, releases and moves) | none different | none different; two decided at another epoch | the same |
| built-in user, median by hour | within 1 mm | equal to 0.01 mm | equal |

- **The case.** With the key the wide-lane test runs at 277860 and meets the slip of 277830, which is answered already: it is counted as a repeated flag and frees nothing. Without the key the same slip was freed
  a second time at 277890.
- **The one new freeing is of the same kind.** E07 at DARW00AUS loses L1C and returns at 261360 with a real step (7 m in the wide lane), and is freed there. The wide-lane average flags that step late in both
  runs, at 261600 without the key and at 261570 with it. With the key one sample more is in the average (261060, a digit on L6X alone), and the late flag passes the bar for a freeing. The link is decided 210 s
  later, at the same integers.
- **Missed line of the forecast:** integers were to differ only for links whose freeing moved. G14 at MRO100AUS is decided 90 s sooner and had no freeing.

A repeated freeing of an answered slip goes at one station and comes at another. What the key mends is the test itself: it runs at 222 satellite-epochs of 6 h where it was skipped.

**Proven: mends its case, no harm measured: ready to be armed.** Two days (143, 147) with two systems and one with GPS alone.

**Second reader (cards-census, 2026-12-27), with a reader of its own on the raw files: agrees with "ready".** The two runs differ in this key alone, on one engine. Every event of the two-system
pair was compared: beside the common-band rows and small residual rows they differ at the three links named above only. Of 405,935 link-epochs held in both runs none is at another integer;
held 405,938 with the key and 405,942 without. Products differ by 0.84 mm at most (a phase bias), 0.30 mm in a code bias and 0.29 mm in a clock; the built-in receiver is equal in every hour (no other receiver was run). At DARW00AUS the raw wide lane of E07 steps
by 7 m at 261360 and by nothing after it, so the late freeing is a repeat of a slip already answered, as at WARK00NZL.

What the proof does not show: a gain at a receiver or fewer repeated freeings in sum (one goes, one comes). The reason to arm it is that the test runs at epochs where it was skipped for a signal the network does not use. The strong
case, a station that flags such a signal most of the time (MAC100AUS on 2024 day 129), has not been met on a 2026 day.

## 2026-12-27: armed in the 14 reference files

By the managing session on the author's word of the morning, "adopt everything that is helpful". Second reader: cards-census, agree. Its limits stand in the section above. Forecast for the record's rerun, by network: `gates/refactor_monoliths_2026-12-21/arc_life/ARM_READY_lli_modelled.md`.
