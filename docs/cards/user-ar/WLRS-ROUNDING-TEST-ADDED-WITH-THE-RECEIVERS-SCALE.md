# WLRS: the wide-lane rounding test added to the rule in force, with the receiver's own scale

**STATUS**

- **id:** WLRS
- **topic:** user-ar
- **status:** open
- **summary:** A wide lane is admitted by the rule in force, or when the odds that rounding it is wrong have stayed at one in
  a million or less for two minutes, its sigma first enlarged by what the receiver's own residuals show. Keys
  `estimation.ambiguity_resolution.wl_rounding_adds` and `wl_rounding_receiver_scale`, default off, on the rounding test of
  card [RSCBU3](RSCBU3-WIDE-LANE-ADMISSION-BY-ROUNDING-PROBABILITY.md).
- **source:** the managing session's order of 2026-12-07; the specification
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/RULE3_SPEC.md` ("rule 3").

**Outcome.** Run on 394 starts on 2026-12-07: in the field the first hold comes 4.5 to 7.5 min sooner with no wrong integer,
but nine field starts fix later, one of them (WUH2, day 143) never, because the search refuses the larger set where the
rule's own would pass. So it is not armed as it stood. The fallback is coded since: a refused search is repeated over the
rule's own lanes. By the logs of those runs no first hold then comes later than without the keys, and no first set is wrong.
Armed nowhere. Next: the same starts with the fallback, then receivers never used.

## 2026-12-07: the two keys, the code and the unit cases

**Why.** The GPS + Galileo user waits for its wide lanes: the fixed rule (distance plus three sigma at most 0.40 cycle)
refuses many whose odds of being wrong are far under one in a million. The odds alone are not safe: they take the code
errors for independent and as large as modelled, and at SCRZ and UTQI, where they are neither, they let in wrong lanes.

**`wl_rounding_adds`.** The code admits when the rule in force does, or when the odds have passed for
`wl_branch_persist_s` with one integer. An unripe lane is one the code does not admit, no more; today, with the rounding
test in the rule's place, it "waits", which also stops a decision by the phase. A ripe lane that the phase contradicts stays
a contradiction. The settle test refuses the odds' admissions only. Where the scope leaves a signal pair out, the rule
decides alone. The newcomer test (card [WLN](WLN-NEWCOMER-WIDE-LANE-SETTLE-TEST.md)) comes after and reads both alike.

**`wl_rounding_receiver_scale`.** The odds are read at the stated sigma times max(1, scale). Each satellite pair gives one
value an epoch, its wide-lane residual (phase minus code, from the rows of the epoch's update) over the stated sigma of the
code part. Over the last 20 minutes,

    scale = rms x sqrt((1 + rho) / (1 - rho)),   rho from a pair's values at two epochs in a row, cut to 0 ... 0.98

and 1 with fewer than 21 pairs of values. One number per epoch, formed before the first wide lane is decided. Only time
clears the window. Its four constants and the formula are in `include/filter/WlReceiverScale.hpp`.

**The rows.** The engine hands its committed update to the resolver ahead of the search (`readPostFitRows`), in real time
and in post-processing, for the detached hold too. Without the key the call returns at once.

**A case the specification did not see.** The filter's pivot is the wide-lane reference in all field rows. On the simulator
(GS5ws_s32, 24 epochs from tow 274620) the Galileo pivot is E02 and the wide-lane reference E25; those five pairs are left
out, as the specification's text says. The scale there differs by 8 % at most from that with the pairs kept.

**Read in the log.** `WLSCALE` (one line an epoch), `scale=` on `WLROUND`, and the run-end line of the rounding test.

**Unit cases.** `tests/test_ar_wl_receiver_scale.cpp` (suites `ArWlScale*`; the specification's example, SCRZ day 145 at
03:06:00, from its 144 residual rows) and `tests/test_ar_wl_rounding_adds.cpp` (suites `ArWlAdds*`).

**Reading rule.** Sections 6 and 7 of the specification, written before any run. Section 4 has three starts to check the
engine against, epoch by epoch, before anything is read.

## 2026-12-07: the scale at 1 s

Unvalidated at 1 s: the scale's constants (20 minutes, 45 s, 21 pairs of values, 0.98) were read at 30 s only. At 1 s the 21
pairs are there within seconds, and rho is expected to sit at its cut of 0.98, where the scale is 9.9 times the rms.

## 2026-12-07: the fallback, a second search over the rule's own lanes

**Why.** The search tests its candidates together, so one lane more can cost the whole set. On the 394 starts of the
confirming run (`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROUND28_RESULTS.md`, piece b) nine field starts fixed
later for it: the larger set was refused where the rule's own would have passed. Seven of the nine are WUH2 and POHN, whose
phase is rough; no wide lane was wrong.

**The form** (the specification's section 8). A search that is refused, by any of its tests, is repeated at the same epoch
over the lanes that the rule in force lets in without the odds, by the code or by the phase; not when there is none, nor when
they are all. If that set passes, its pairs alone are held. The next epoch tries the larger set first again. No key: it acts
where `wl_rounding_adds` is on.

**In the code.** The wide lanes are decided once an epoch, and each is marked when only the odds let it in. The search, from
its problem to the write-back, is now a function of a set of candidates (`buildSearchProblem_`, `searchAndAccept_`), called
once or twice. The settle condition of the pair form numbers its calls, and a pair's history ends when a call leaves it out;
so each set has a history of its own, stepped once at every epoch at which the set is not empty.

**Read in the log.** `WLFALLBACK`, one line a second search: the two sets' sizes and ratios, the test that refused the larger
(`ratio_low`, `success_rate`, `pair_test`, `pair_conditions`, `pair_odds`) and how the second ended. The run-end line of the
rounding test counts them: by the test that refused, how many passed, how many of those with nothing held before, and how
many others with a satellite not yet held. It also counts the lanes let in by the odds alone on which the phase later
settles, for two minutes, on another integer. Every search line of such an epoch comes twice.

**Unit cases.** `tests/test_ar_wl_fallback.cpp` (suite `ArWlFallback`). Over 240 epochs of made-up floats every second search
gives, to the bit, what a resolver without the rounding test gives.

**Reading rule.** The specification's sections 8.4 (every start to the epoch, before anything is read) and 8.5.
