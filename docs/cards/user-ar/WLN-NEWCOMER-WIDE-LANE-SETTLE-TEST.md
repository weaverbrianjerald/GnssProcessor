# WLN: a newcomer's wide lane must have settled before it joins a held set

**STATUS**

- **id:** WLN
- **topic:** user-ar
- **status:** open
- **summary:** The settle test of card [RSCBU4](../../record/cards/user-ar/RSCBU4-WIDE-LANE-SETTLE-TEST.md) for a newcomer to a held set, on the
  signal pairs whose narrow lane cannot tell a wrong wide lane (today Galileo E1/E5a). Key
  `estimation.ambiguity_resolution.wl_newcomer_settle_test`, on in the GPS + Galileo reference files.
- **source:** the managing session's order of 2026-12-07 08:12, from the study
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/WRONG_WIDE_LANE.md`.

**Outcome.** Run on 394 starts and armed in the GPS + Galileo reference files, 2026-12-07. The one wrong wide lane it was built
for (E23 at 155_scrz) is refused and later held right; no integer is wrong, no first hold moves and the settled error stays.
It costs 115 satellites some minutes of waiting in the field, 111 of them at SCRZ and UTQI. The simulator's count, 28 against
18 allowed, was accepted: it counts pairs, not satellites. Open: that count, and 1 s data.

## 2026-12-07: the key, the code and the unit cases

**Why.** At SCRZ on 2026 day 155 the GPS + Galileo user took E23 at 12 against E21, where 11 is right, one epoch after its
first set. Errors of the code had moved the float by 0.65 cycle in ten minutes, at a stated sigma of 0.12. A Galileo wide
lane wrong by one moves the narrow lane by 0.05 cycle, so no test of the narrow lane sees it.

**Form.** While the user holds a set, a wide lane that its rule admits must also have settled. The test, its window, its
level and what starts its history anew are RSCBU4's, from the same functions. The pairs are those for which
`wlPhaseDecidable` is false at `nl_sigma_floor_cyc`, whatever the constellation. A refused satellite is asked again at
every epoch; refusals and later admissions are counted and printed at the run end.

**Why only once a set is held.** Before the first set every right satellite refused weakens the search, and a smaller
search can pass on wrong integers: at 147_utqi the test applied always would have brought five wrong ones (study, section
6, likely and not certain). Once a set is held a refused newcomer costs only itself.

**Inert.** The loader warns and leaves the key off without `wl_from_float`, without `nl_sigma_floor_cyc` (every pair is
then decidable), and where `wl_rounding_settle_test` reads every signal pair already.

**Limits.** One wrong lane, at one receiver, and its cost to the position is not visible. The history is one of the pair:
a new reference satellite starts it anew, and the pair passes until there is an epoch to compare with. "Admitted" in the
counters is the wide lane's admission, not the satellite's place in the held set.

**Unit cases.** `tests/test_ar_wl_newcomer_settle.cpp`, suites `ArWlNewcomer*`; E23's series is among them.

**Reading rule.** Section 5 of the study, written before any run.

## 2026-12-07: the runs

394 starts with the key alone against the reference files as armed (worker engine at d11226f), read by section 5 of the study.
Full result: `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROUND28_RESULTS.md`, sections "a" and "a and c together".

| reading | found | |
|---|---|---|
| 1. nothing else moves | 50 starts differ, each from its first refusal on | passes |
| 2. E23 at 155_scrz | refused first at 01:39:00, held from 02:21:00 at 11, the right one | passes |
| 3. wrong integers | field: none in 989 arcs at the 34 starts it changes; simulator: none in 603,748 satellite-epochs | passes |
| 4. first hold | the same at every start | passes |
| 5. settled error | median change 0.000 cm in each of the six rows; no more starts under 4 held | passes |
| 6. the price, satellites refused | field 115 (176 allowed); **simulator 28 (18 allowed)** | **missed**, accepted |

Reading 6 counts a satellite once for every pair, so a newcomer that is the reference counts once per pair: 12 of the 28 are
one refusal of 30 s at s32.

**Together with the other key of round 28** (the newcomer settle test of card WLN and the pair step of card PST; engine m1207r28,
394 starts): no wrong integer, no first hold later than the base's, settled error worse by at most 0.18 cm. At the 17 starts
where both act, all 560 arcs are on the integers each key holds alone. No satellite the pair step resets is refused by the
newcomer test: the one reads GPS, the other Galileo.
