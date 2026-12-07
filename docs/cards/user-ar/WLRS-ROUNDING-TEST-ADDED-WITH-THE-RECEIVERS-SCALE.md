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

**Outcome.** Code and unit cases 2026-12-07, no run yet. From logged floats, the GPS + Galileo user's first hold on days 143
to 147 comes about five minutes sooner (13.5 and 13.0 min against 18.0 and 19.0), with no wrong first set and no wrong wide
lane among the 86,532 field satellite-epochs that the odds alone admit. Armed nowhere. The confirming run on the 17 receivers,
then receivers never used, decide, by the specification's sections 6 and 7.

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
