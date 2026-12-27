# LLN: the network reads the loss-of-lock digit by the slip mask

**STATUS**

- **id:** LLN
- **topic:** slip
- **status:** open
- **summary:** Pre-registered 2026-12-22. The network's slip scan read bit 0 of a loss-of-lock digit, but any digit at a return after a tracking gap. Digit 4 is no loss of lock: some receivers write it at every Galileo E1 epoch (BOC tracking), and RINEX 2.11 files carry it on GPS L2 (anti-spoofing), so every such return was judged slipped. One function reads the digit at every place now, by the bits 0 and 1 of `estimation.cycle_slip.lli_slip_mask`. A mend without a key (the author, 2026-12-22: "Yes, no switch"): no product of the eighteen networks of the record moves. Kept networks of Oregon stations do (section "the review before the merge").
- **dates:** 2026-12-22
- **knobs / posture:** no key of its own. Read: `estimation.cycle_slip.lli_slip_mask` (3 in the reference files; 7 in the frozen and BeiDou lineages, whose bit 2 the network leaves out) and `network.cycle_slip.gap_reentry_relevel_lli`.
- **code:** branch `net/loss-of-lock-one-reading-2026-12-22` from `int/2026-12-01` (`515f052`): `include/network/slip/LossOfLock.hpp` and its callers; unit cases `tests/network/test_loss_of_lock_digit.cpp`, `tests/test_gap_reentry_relevel.cpp`, `tests/test_gap_reentry_coresumed.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_alr`; counts `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/comments_against_code/` (`lli_digits.py`, `slip_cases.py`).
- **source:** the reading of the network folders' comments against the code (card [MNR2](../tooling/MNR2-BATCHES-C-ON.md)); the managing session's order of 2026-12-22.

**Outcome.** The planted outage shows the case (section "the planted outage"): three links keep their integers, which they lost for 870 s before the mend. The natural case shows it too: on Oregon day 315 fourteen bands were freed at one epoch before the mend and none after it (section of 2026-12-26). The mend is in the integration branch since round 50h. By counts on kept runs no product of the record moves: in its eighteen networks no return was freed by such a digit alone; nine rows of `network_events.csv` lose the word `lli` from their cause. In kept networks of Oregon stations 25 ambiguities were freed by it alone, on 2026 days 311, 315 and 316, all on GPS L2; on 2024 day 129 one was (HKSL00HKG E04, a level step of 0.038 m against a bar of 0.117 m).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

A phase observation in RINEX carries a digit of three bits: lock lost since the last epoch (1), half cycle not resolved
(2), and, in RINEX 3, BOC tracking of a Galileo signal (4). Card [LLI-DEFAULT](LLI-DEFAULT.md) settled the user's side:
bit 2 is no loss of lock, and the slip mask is 3.

The network's scan never read that mask. Its loss-of-lock drain, the common-band evidence, the three-carrier test and the
ring fix's break record tested bit 0. The response at a return after a gap tested whether the digit is 0, in the
row-level and in the per-signal tier, and so did the geometry-free jump's second witness.

REYK00ISL, WROC00POL, WTZR00DEU and HKSL00HKG write digit 4 at every Galileo E1 epoch (15,629 to 22,322 rows a 6 h
run). When such a satellite comes back after a gap, its carried ambiguity is freed whatever the level test says.

## 2. The rule

One function, `lossOfLock` (`network/slip/LossOfLock.hpp`), says whether a digit means a loss of lock, and every place of
the network calls it. The bits that count are those of `estimation.cycle_slip.lli_slip_mask` without bit 2.

- A digit 4 frees nothing at a return. A digit 2 counts at the places that read bit 0 before: an open half cycle.
- A lineage whose mask is 7 keeps bit 2 for the Melbourne-Wubbena detector alone. At the four receivers above the network
  would otherwise lose every Galileo E1 ambiguity at every epoch.
- The digits in the traces stay as the file has them. A unit case keeps other sources of the network from testing a digit
  by themselves.

## 3. What the kept runs say

Ambiguities freed at a return after a gap (events `reentry_relevel`):

| runs | by loss of lock alone | of these, with digit 4 alone | with digit 4 and a moved level |
|---|---|---|---|
| 2026 days 143 to 147 and 153 to 155, GPS only (`runs_rA`, 8 runs) | 288 | 0 | 0 |
| the same days, GPS with Galileo (8 runs) | 295 | 0 | 9 |
| 2024 day 129 (`runs_irm/_rap_arm_h_f129_6`) | 27 | 1 | 2 |

The nine are all at HKSL00HKG. Digits in the raw rows of five of the two-system runs: 1, 4 and 5; none has bit 1 alone.

## 4. Proof, written before any run

1. **Unit cases.** Every digit under every mask; the mask's way to the scan; the return of a clean arc with digit 4 in
   both tiers; the scan of the sources.
2. **The record.** The engine with the mend against the engine of `515f052`: the runs of card ALR, section 4, equal; 2026
   day 143, 6 h, GPS with Galileo, equal but for the word `lli` in the cause of the four returns at HKSL00HKG.
3. **The case.** 2024 day 129, 1 h: the return of HKSL00HKG E04 at second 262530 is bridged, and nothing differs before
   it.

## 2026-12-22 (afternoon): the review before the merge

A reviewer tried to break the mend. In the code it does what it says: every decision on a digit in the two network folders goes through the one function, with the configured bits, on the
station's data of the epoch, in the batch, the streamed and the live network. What it brought, and what was done:

- **Kept runs of 2026 move, through GPS L2 and not Galileo E1.** Seventeen of the 45 Oregon stations have RINEX 2.11 files, in which bit 2 says that the receiver works under anti-spoofing; digit 4 stands on
  L2 there at 3,544 to 32,079 satellite epochs a station on day 316. At returns after a gap it was the only cause of 14 freed ambiguities on day 315, 9 on day 316 and 2 on day 311 (none on days
  313, 314 and 317 to 319). Example: `runs_wl1/_rap_WL_n315_24`, second 317520: RSBG00USA misses one epoch, and seven satellites come back with a level change of 0.008 to 0.039 m and are freed on both bands.
  **A new Oregon run is not compared with a kept one across this commit.** The case is natural there, so the planted outage is not the only proof.
- **An open half cycle is a state, not an event.** Bit 1 stands at every epoch until the half cycle is resolved. As evidence of the common-band scope it would have held back another detector's free of the
  satellite's other bands for that long. The scope takes bit 0 alone, as before the mend (`lockLostNowBits`). At the drain bit 1 frees its own signal, which is new with this mend; no file read so far holds a digit with bit 1.
- **The source search missed one of the sixteen places** (`lli_of_sig != 0`). It finds it now.
- New unit cases: the drain and the row verdict with digits 1 to 6; the ring fix's record has no default for the bits any more; a mask without bits 0 and 1 is named in a warning at the start, because no digit
  counts then.
- Left as it is, named in the header of `LossOfLock.hpp`: the integer slip repair (`network.cycle_slip.turbo_edit`, off in every reference file) takes any digit for a loss of lock.

The second reader of the review confirmed all of it, and brought four things more:

- **The common-band verdict could hold back a band with an open half cycle.** The drain asked that verdict before it freed a flagged band. The verdict takes a lost lock (bit 0) as its evidence,
  so at an epoch with bit 0 on one band and bit 1 on another it named the first alone, and the second kept its old ambiguity. The drain asks no more: the verdict never exonerates a band with
  a lost lock, and an open half cycle frees its own band. Unit case.
- **Section 3 counts the digits of the primary pair only** (`network_slip_raw.csv`). The scan reads every phase of the file. Counted in the observation files themselves, all phases: no digit with bit 1
  in 270 files of 2026 days 143 to 147, 57 of 2024 day 129 and 45 Oregon files of day 315, nor in the 55 files of day 153 (29.2 million phases; `lli_digits_of_files.py`). So bit 1, which the drain
  answers since this mend, occurs in no file read. It can come from a live RTCM stream, whose decoder sets it while the half cycle is open.
- Unit cases for the geometry-free jump (a digit 4 is no second witness) and for a digit tested against 0 under another name.
- **On the user's side** the jump test and the three-carrier test read bit 0 alone, whatever the mask (`RealTimeEngineGfJump.cpp`, `RealTimeEngineThreeCarrier.cpp`), while the wide-lane detector there reads
  bits 0 and 1. Older than this card and without harm in any file read; for the user's side to settle.

## 2026-12-22 (afternoon): the planted outage

2026 day 143, 2 h: an outage of four epochs of one Galileo satellite at each of the receivers that write digit 4 on E1, on the engine of `515f052` and on the one with the mend
(`runs_alr/_rap_gap_old`, `_rap_gap_new`; forecast and result `arc_life/FORECAST.md`, section 3).

| link | change of the level | before the mend | with it |
|---|---|---|---|
| WROC00POL E31 | -0.003 m | freed on both bands (`cause=lli`); the integers held for 3,990 s let go | bridged on both bands, the integers stay held |
| REYK00ISL E05 | +0.001 m | freed on both bands (`cause=lli`); the integers held for 3,450 s let go | bridged on both bands, the integers stay held |
| WTZR00DEU E05 | +0.004 m | freed on both bands (`cause=lli`); the integers held for 4,380 s let go | bridged on both bands, the integers stay held |
| HKSL00HKG E23 | -0.012 m | nothing to free | the same |

Before the mend each of the three links gets the same two integers back 870 s after its return: nothing had slipped, and 14 minutes of three integers were lost for a digit that says how the
satellite is tracked.

HKSL00HKG E23 was forecast as a fourth case and is none: it was the station's tree edge, and an edge held at its pin has no carried value at its return. Still owed: the same network without the outage
(which arm is nearer to it), and the natural case of the Oregon network on day 315.

## 2026-12-26: the natural case, the control of the planted outage, and one arm that moves

Runs of 2026-12-22 and 2026-12-23, `runs_alr` and `runs_userEF_tip1223`; forecasts `arc_life/FORECAST.md` and `offer_1223/FORECAST_29_ARMS.md`, written before them.

- **Oregon network, 2026 day 315.** At second 317520 the old engine freed 14 bands for a digit 4 alone, the new one none. The other 1,159 rows of the gap census are equal, and so is every product up to
  317490. Held link-epochs after the return: 45,077 against 44,947; RSBG00USA's own 479 against 356.
- **Two small misses of that forecast.** One arc's run start differs in `network_chain_edges.csv` before the return (HALF00USA E03, 77 for 79, 208 of 39,970 rows): card ALR's mend in a natural case, no
  product moves by it. G03 is no held link in the new run: it returns as a tree edge with its integers kept.
- **The planted outage against the network without it.** Held link-epochs missing: 60 with the mend, 150 before it. No other integer differs.
- **One of 58 set-up arms moves, and the forecast had not named it.** `_rap_net_witness` (2026 day 146, 30 minutes) is the only arm with `network.cycle_slip.gf_arc_jump_witness_k`. Of its 685 answered
  geometry-free jumps 36 are kept out now, all at REYK00ISL, all with digit 4 on the first band and 0 on the second: the digit was their only second witness. The key is in no reference file. A run with
  this key is not compared across the mend.

Proven: mends its case, no harm measured. In the integration branch without a key.
