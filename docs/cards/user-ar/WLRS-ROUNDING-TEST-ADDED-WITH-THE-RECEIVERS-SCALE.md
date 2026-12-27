# WLRS: the wide-lane rounding test added to the rule in force, with the receiver's own scale

**STATUS**

- **id:** WLRS
- **topic:** user-ar
- **status:** open
- **summary:** A wide lane is admitted by the rule in force, or when the odds that rounding it is wrong have stayed at one in
  a million or less for two minutes, its sigma first enlarged by what the receiver's own residuals show. Keys
  `estimation.ambiguity_resolution.wl_rounding_adds` and `wl_rounding_receiver_scale`, on in the GPS + Galileo reference
  files, on the rounding test of card [RSCBU3](RSCBU3-WIDE-LANE-ADMISSION-BY-ROUNDING-PROBABILITY.md).
- **source:** the managing session's order of 2026-12-07; the specification
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/RULE3_SPEC.md` ("rule 3").

**Outcome.** Run and armed in the GPS + Galileo reference files, 2026-12-07. With the fallback the user's first hold comes 4.5
to 7.5 min sooner in the field and 4 min sooner at 20 receivers never used. No start fixes later and no integer is wrong.
Without the fallback nine field starts fixed later. The judge failed one hold of seven epochs; the reading over its whole arc
clears it. One start of 394 pays: 145_wuh2 (5 h), 2 to 3 cm of height for an hour and a half. Receivers with poor code gain
less and rest on the scale. Open: 1 s data, and the 2024 day.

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

## 2026-12-07: the runs with the fallback, and the arming

Three runs on worker engine w1207fb (b68d8fd), each read by rules written before it. Full result:
`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROUND28_RESULTS.md`, sections "Rule 3 with the fallback", "Set B" and
"Rule 3 with a and c".

**1. The 17 receivers and the simulator, 394 starts, against the files without the keys**

| row | first lasting hold, median, min | sooner, later |
|---|---|---|
| days 143 to 147, 3 h | 18.0 to 13.5 | 64, 0 |
| days 143 to 147, 5 h | 19.0 to 13.0 | 63, 0 |
| days 153 to 155, 3 h | 20.0 to 12.5 | 43, 0 |
| days 153 to 155, 5 h | 16.5 to 12.0 | 42, 0 |
| simulator, 3 h | 25.5 to 24.5 | 30, 0 |
| simulator, 5 h | 26.5 to 26.5 | 32, 0 |

No first set is wrong, the settled error is worse by at most 0.28 cm, and the simulator has no wrong hold in 622,338
satellite-epochs. The judge fails one line, wrong lanes held: G24 at 144_cibg, held for the last seven epochs of a 3 h run, at
-0.43 +- 0.20 narrow-lane cycle (limit 0.35). Over its whole arc it reads -0.03 +- 0.12, so the integer is right.

**2. Set B, 20 receivers never used, one day, read once:** 4.1 min sooner, 19 receivers sooner, none later, no wrong integer in
1,036 arcs. At four receivers, all Leicas, the code is worse than stated. At two of them the scale kept out wrong lanes that
the odds alone would have passed.

**3. With the newcomer settle test and the pair step on** (cards WLN and PST, armed before), 394 starts against those two keys
alone: the medians and counts of run 1, none later, no wrong first set, settled error worse by at most 0.29 cm, G24 as in run 1.
Eight newcomers in the field that the settle test refused now come in sooner, six of them with the first set, which it never
tests. All eight are right.

**The judge's blind spot.** The known position cannot see a wrong Galileo wide lane (0.05 cycle). The 74 Galileo holds of run 3
and the 12 of set B that the judge read there alone were read again by the float's wide lane: 0.30 cycle at most, none wrong.

**Not run:** 1 s data, 2024 day 129, and the ocean loading keys armed on the same day.

## 2026-12-07, after the arming: one start pays, 145_wuh2 (5 h)

**"Settled error worse by at most 0.28 and 0.29 cm", above and in the message of e5d6546, understates the cost.** It holds for
the judge's settled window: every epoch after the first hour at a 3 h start, but hours 3 to 5 at a 5 h start. Read over every
epoch after the first hour, 145_wuh2 (5 h) is worse by 0.92 cm and the next of the 394 starts by 0.27; the median change is 0.

| 145_wuh2, 5 h: median 3D error, cm | hour 1 | hour 2 | hour 3 | hour 4 | hour 5 | after hour 1 |
|---|---|---|---|---|---|---|
| without rule 3 (run 3's base) | 2.9 | 1.6 | 2.1 | 3.6 | 1.3 | 2.0 |
| with rule 3 | 5.0 | 3.9 | 3.2 | 3.1 | 1.6 | 2.9 |

- **The cause is E12, 22 degrees up,** in the first set from 01:32:30 to 01:39:00. The odds alone let in its wide lane. The
  height jumps by 2 cm at that epoch, and is off by 2 to 3 cm for an hour and a half.
- **The pair floor let its pair through** (`nl_pair_test_floor_cyc` 0.04): 3.21 with the floor against 3.74 without, limit 3.32.
  The larger set passed, so the fallback had nothing to do.
- **E12's integers are not shown wrong:** wide lane 0.26 cycle by the base's float, narrow lane 0.16 +- 0.15 at the known
  position. No other run holds it; every other integer of the start is the base's.
- **It is so in run 1 as well,** without the newcomer settle test and the pair step (2.0 to 2.9 cm).

The arming stands (the managing session's decision of the same day): no line fixed before the runs fails. **A candidate, not
built:** to keep out of the first set a newcomer under some elevation, or with a wide lane that far off.

Full reading: `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/ROUND28_RESULTS.md`, "The start that pays".
