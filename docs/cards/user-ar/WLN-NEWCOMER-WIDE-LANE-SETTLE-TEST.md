# WLN: a newcomer's wide lane must have settled before it joins a held set

**STATUS**

- **id:** WLN
- **topic:** user-ar
- **status:** open
- **summary:** The settle test of card [RSCBU4](RSCBU4-WIDE-LANE-SETTLE-TEST.md) for a newcomer to a held set, on the
  signal pairs whose narrow lane cannot tell a wrong wide lane (today Galileo E1/E5a). Key
  `estimation.ambiguity_resolution.wl_newcomer_settle_test`, default off.
- **source:** the managing session's order of 2026-12-07 08:12, from the study
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/WRONG_WIDE_LANE.md`.

**Outcome.** Code and unit cases 2026-12-07, no run yet. A replay of logged floats refuses the one wrong wide lane the
GPS + Galileo user held on the held-out days; 88 of 1,991 right Galileo wide lanes come later in the field, nearly all at
SCRZ and UTQI, and the first hold does not move. Armed nowhere. The rows of the study's section 5 decide, by its rule.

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
