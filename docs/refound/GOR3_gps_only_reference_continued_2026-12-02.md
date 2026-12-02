# GOR3: the GPS-only reference lineage, continued from card GOR2 (the night of 2026-12-01 to 02)

**STATUS**

- **id:** GOR3
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card GOR2 ([GOR2_gps_only_reference_continued_2026-12-01.md](GOR2_gps_only_reference_continued_2026-12-01.md), at 57.7 KB near the 60 KB bar), for the records of the GPS-only lineage from the night of 2026-12-01 to 02 on. First record: the contradicted-minutes grader corrected (a missing W statistic is "not judged") and the night's rows re-counted; the reference rows are unchanged and item E1's day 147 becomes 240 contradicted plus 54 not judged minutes.
- **dates in the text:** 2026-12-02
- **knobs / posture:** none changed by this card's first record; the lineage's arming record stays in card GOR2 (the detector repair, the Sun frame correction, the product cache, the reader fixes, card SMK's key, card DFG gate 1; item E1 merged and not armed).
- **code:** branch `int/2026-12-01`, worktree `D:/GnssProcessorSupport/worktrees/int1201`; engines in `D:/GnssProcessorSupport/gates/exe/x64-Release/` (`gnss_processor_int1201m.exe` the latest).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/`; tools and outputs in `runs_gps/_tools_gsr/` and `_tools_gsr/out/`.
- **source:** the managing session's overnight order of 2026-12-01 (the author's word, "Proceed with fixes and adoption for any bugs found") and its note of 2026-12-02 on the grader's defect.

**Outcome.** This card continues the record of the GPS-only lineage from card GOR2, which reached the size bar. Its first entry corrects the grader of contradicted minutes: a hold whose comparison run has no statistic is no longer counted as contradicted but reported apart. The night's reference counts do not change; item E1's day 147 falls from 293 to 240 contradicted minutes, with 54 minutes not judged.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-02: the contradicted-minutes grader corrected; the night's rows re-counted

The defect, the fix and its self-test are recorded in card HLA3 ([HLA3-SIGN-RELEASE-LIMIT.md](../cards/network-vehicle/HLA3-SIGN-RELEASE-LIMIT.md), section of 2026-12-02), which owns the rule. Contradicted minutes per day (143 to 147) with the corrected rule, against the third run `_rap_gsr_e_s15_n<doy>_6`:
- **The night's reference** (`_rap_sfc_n<doy>_6`; `_rap_usd_n<doy>_6` the same): 0, 34, 0, 0, 208, unchanged; 0 minutes not judged.
- **Item E1** (`_rap_e1_n<doy>_6`, the monitor on): 0, 34, 0, 0, 240, with 54 minutes not judged on day 147 (MAJU00MHL G14). Card GOR2's figure of 293 for that day becomes 240 plus 54 not judged.
