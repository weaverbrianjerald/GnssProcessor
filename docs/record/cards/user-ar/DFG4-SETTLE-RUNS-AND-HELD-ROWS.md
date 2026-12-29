# DFG4: the receiver's settle test after an outage, and held rows at a forced change of the reference

**STATUS**

- **id:** DFG4
- **topic:** user-ar
- **status:** closed
- **summary:** Continuation of card [DFG2](../../../cards/user-ar/DFG2-USER-IDENTIFICATION-STEP.md) (its file is at the size limit). Two defects of the documentation list of 2026-12-22, mended without a key: slip_ar-7, the settle test compared a new arc with the one before an outage; wire_rt-3, a forced change of the reference satellite let rows back in that were held out of the update.
- **dates:** 2026-12-26 and 27.
- **code:** `AmbiguityResolver::countPairCall_`, `stepPairRuns_`; `exclusionsAtPivotChange`, `satellitesWithHeldRows` (`src/core/app/EpochUpdateSupport.cpp`), `avoid_sats` of `PivotManager::requestForcedHandover`; unit cases `tests/test_ar_wl_fallback.cpp`, `tests/test_epoch_update_support.cpp`, `tests/test_pivot_avoided_satellites.cpp`; branch `fix/list-mends-2026-12-26`.
- **run dirs:** `D:/GnssProcessorSupport/runs_uszs` (`_rap_LM_*`, `_rap_S7V_*`, `_rap_HE_*`; copies of the record's starts are listed with their hashes in `D:/GnssProcessorSupport/gates/userside_1221/list/KEPT_LIST_receiver_starts.tsv` and deleted), engines `gnss_processor_list1227b_eq.exe` (b7f7b82873e6cd18, the settle test) and `gnss_processor_list1227c_eq.exe` (4c3a6a04722bc755, both).
- **source:** `D:/GnssProcessorSupport/gates/latex_docs_1222/CODE_FINDINGS_2.md`; forecasts and readings `D:/GnssProcessorSupport/gates/userside_1221/list/FORECAST_list.md`; second reader newuser-fixes, `READER_newuser.md` in that folder.

**Outcome.** Both mended, no key. The settle test: on 442 of the record's 868 receiver starts 436 are the same bytes as rerun E's and six differ in the resolver's log and, at two, in the settle test's own count of refusals (last section), with no fix, hold or position moved; in planted outages 2 of 8 met cases fix 1.5 minutes sooner. The held rows: a planted case at BAKE shows the fault (a reference without its code bias puts ten differences 2 m off for the epoch) and its end; the record's four starts with a forced change are the same bytes. Small faults, seldom met. Closed 2026-12-28.

> Results are appended TO THIS FILE, below the text.

---

## 1. The settle test after an outage (slip_ar-7)

**The fault.** A new pair may enter a fix only when its float has settled against an earlier call of its own run. The runs were counted only at calls with a candidate. After an epoch without any, a pair that came back as a new arc was compared with the arc before the outage; that one's variance was smaller, so no progress was read, and the whole set was refused until the new arc had grown better than the old one.

**The mend.** Every call of the resolver counts. A call without a candidate ends every run.

**Its case.** Six receivers on the simulator, started 8 to 34 minutes before an outage of all candidates (84 starts): 8 have an open run at the outage and compare with it afterwards. With the mend 2 of the 8 have their first fix 1.5 minutes sooner, 6 are unchanged, none is later. Missed: sooner in more than half. The mend is right and its use is small.

**The record's receiver starts.** The mend alone (engine list1227b) against rerun E, file by file: 442 of 868 read, the six GPS-only rows whole (394) and 48 with two systems. 436 are the same bytes in every data file. Six have the resolver's log alone different (BL14hr4 155 DAV1, BL14r4 145 BAKE and UTQI, 146 ARHT, BS14hr4 153 ARHT and 155 DAV1): the settle test reads a run where it compared across an outage before, or the other way round. Read one by one on the first four with round 51's engine beside them, every difference is the mend's; no refusal changes. The other 426 starts come with the last check before the round's record.

**Not covered** (second reader): an epoch at which the resolver is not called at all, a hole in the receiver's own data above all. A run knows its call number and no time, so the first call after such a hole still continues it. It was so before.

## 2. Held rows at a forced change of the reference (wire_rt-3)

**The fault.** A row can be held out of the update before its first pass: a code without its stream bias, a bridged phase, a three-carrier hold. When the post-fit test asked for another reference satellite, every excluded row of the constellation came back in, those too.

**The mend.** After the change exactly the held rows are out, the former reference's own included, which had stood in the update only because every difference needs the reference's row. A satellite with a held row is avoided as the new reference while another one above the elevation threshold will do: its row, kept out, takes every difference of its signal with it. The first form barred such satellites; the second reader found that a stream without one signal's code bias then leaves no candidate, and the slipped reference stays.

**Reach.** 4 of the record's 868 receiver starts have a forced change; none has a held row in the same epoch.

**Its case.** BAKE, day 145, two systems, 04:36:00: the GPS reference goes by force from G31 to G04 (`_rap_HE_*`, engine list1227c against round 51's; one satellite's C2W bias taken out of the product at that epoch).

| bias missing for | round 51's engine | mended |
|---|---|---|
| none | rerun F's bytes | the same |
| G26 | its row comes back in | out |
| G04, next in line | elected; the C2W differences of all ten other GPS satellites 1.9 to 2.5 m off for the epoch, at a hundredfold variance | G26 elected, G04's row out, the others normal |
| G31, the former reference | its row in | out |

The position moves by 0.7 mm at most in any arm, the held pairs stay 13. The record's four starts with a forced change (BAKE day 145 twice, WUH2 day 154 twice): rerun F's bytes. As forecast.

**Not covered** (second reader): an ordinary change of the reference, by elevation, can still take a satellite with a held row; that costs one signal's differences for one epoch.

## 2026-12-27: correction to section 1, the settle test's own count of refusals

Section 1 says "no refusal changes". That holds for the fixing as a whole and not for the count of the settle test itself, as the round's integration found when it compared every line of the logs. At two of the six starts the count moves by one: BL14r4 145 BAKE 44 refusals in place of 45, BL14r4 145 UTQI 18 in place of 17. The number stands in the run-end line of `rt_engine.log` and in `stdout.txt`. Each is one call, read in the resolver's log: BAKE at second 99870 of the week, refused with and without the mend by the odds of a small call (ln odds 8.74, 13.8 asked); UTQI at 104880, refused both times by the common fraction. So no fix, no hold and no position moves; `closed_loop_trace.csv` is the same to the byte.
