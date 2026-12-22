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

**Outcome.** Pre-registered; no run yet. By counts on kept runs no product of the record moves: in its eighteen networks no return was freed by such a digit alone; nine rows of `network_events.csv` lose the word `lli` from their cause. In kept networks of Oregon stations 25 ambiguities were freed by it alone, on 2026 days 311, 315 and 316, all on GPS L2; on 2024 day 129 one was (HKSL00HKG E04, a level step of 0.038 m against a bar of 0.117 m).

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
