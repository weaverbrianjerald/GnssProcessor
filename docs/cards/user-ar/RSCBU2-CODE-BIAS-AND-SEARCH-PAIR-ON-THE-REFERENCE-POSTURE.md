# RSCBU2: the built-in user's code bias and the search-pair key on the reference posture (continuation of card RSCBU)

**STATUS**

- **id:** RSCBU2
- **topic:** user-ar
- **status:** open
- **summary:** Continuation of card [RSCBU](RSCBU-BUILTIN-USER-RECEIVER-SATELLITE-CODE-BIAS.md) at the 60 KB bar. The
  three rows pre-registered there (section "2026-12-05: the wide-lane admission as a test with a level", commit
  `16e7c8e`) run on merge round 10's unity engine against the reference row `agu3_r9`, which the engine reproduces
  as text on five starts: `r10s` (the search-pair key), `r10b` (the code-bias key at a 0.05 m prior), `r10sb` (both),
  85 field starts each, and the bed's 61 receivers for `r10sb`. `r10sb` meets every part of the managing session's
  arming bar. Armed 2026-12-05 in the GPS-only lineage (the author's "Yes, arm both"; merge round 11).
- **dates in the text:** 2026-12-05 (identity of the engine on `agu3_r9`; rows run and read).
- **knobs / posture:** `estimation.ambiguity_resolution.search_includes_pivot` true; `network.closed_loop.rx_sat_code_bias`
  true with `filter.initial_std.rx_sat_code_bias` 0.05; each row a copy of `agu3_r9` (GPS-only lineage, E26 starts)
  with only these keys changed. The bed row is the dose rows' bed arm with the detached hold off, the gross-row test
  armed as in `agu3_r9` and the code-bias key at 0.05 m. The three keys armed together 2026-12-05 in the GPS-only
  reference files (ledger ARMED; loader defaults unchanged); section "2026-12-05: armed in the GPS-only lineage".
- **code:** merge round 10 at `int` `994cba4` (the key `dcead34`, the resolver fix `3756d1d`, the flip test
  `a13a433`); engine `gnss_processor_m1205r10_unity.exe` (sha256[:16] da13bf1eda5bfed5), run from the copy
  `D:\GnssProcessorSupport\gates\exe\x64-Release-m1205r10u\` (same bytes).
- **run dirs:** `D:\GnssProcessorSupport\runs_gps\_rap_r10s_<doy>_<site>`, `_rap_r10b_<doy>_<site>`,
  `_rap_r10sb_<doy>_<site>` (85 each), `_rap_r10sbb_<rx>` (61); identity runs
  `D:\GnssProcessorSupport\gates\user_float_cal\rscb_user\runs\_rap_r10id_<start>`; reader `rscbu_r10_read.py`,
  outputs `r10_read.txt`, `r10_grades.csv`, `r10_arcs.csv`, records `proof_r10id.jsonl`, in the same folder.
- **source:** the managing session (`local_b007c645`), orders of 2026-12-05 00:16 and 00:21.

**Outcome.** The round 10 engine reproduces `agu3_r9` as text on five starts. The code-bias key alone (0.05 m) is
neutral in the median and pooled (held share after minute 60 pooled 80.4 against 80.5 %, settled +0.00 cm) and cuts
the code arcs over 3.29 from 11.0 to 3.8 %; it moves held share between starts (19 lower by more than a point, 8
higher, the UTQI starts by 33 to 72 points). With the search-pair key it removes that key's wrong first fix at
146_wuh2 and keeps its gain (pooled 89.3 against 89.1 %; settled 2.22 against 2.32 cm). Bed: 0 of 35,124 held epochs
wrong. The arming bar is met; the decision is the author's. Armed by the author 2026-12-05 ("Yes, arm both") in the
GPS-only lineage; the new user reference row is `agu3_r11`.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-05: identity of the engine, and the three rows read

**Identity.** Merge round 10's unity engine on five `agu3_r9` starts (146_wuh2, 144_wuh2, 145_arht, 143_wtzz,
147_dav1), each the start's `arm.json` with only `network.product_output_path` changed, compared file by file with
merge round 8's rule (`r8_proof.compare`): every file equal but `arm.json` (the output path), the wall-clock lines of
`main_log.log` and `rt_engine.log`, and `stdout.txt`. Verdict PASS on all five; `agu3_r9` is the same-engine
control. The 316 runs of the rows: exit 0, every trace written.

**Cost against `agu3_r9`** (85 starts; medians of the per-start differences, then the row's own medians; held share
after minute 60 from the trace's `n_held > 0`, which in this engine is the reference-free count):

| row | first lasting hold | t10 | t5 | settled | held share after 60, median of starts | pooled over epochs | wrong-looking holds | spikes after 60 |
|---|---|---|---|---|---|---|---|---|
| `agu3_r9` (control) | 63.0 min | 41.5 min | 57.2 min | 2.48 cm | 97.5 % | 80.5 % | 1 (144_wuh2) | 0 |
| `r10s` | 46.0 (-10.0) | 38.0 (+0.0) | 50.5 (-3.8) | 2.32 (-0.04) | 100.0 (+0.0) | 89.1 % | 2 (144_wuh2, 146_wuh2) | 0 |
| `r10b` | 67.5 (+0.5) | 41.5 (+0.0) | 59.5 (+0.0) | 2.50 (+0.00) | 92.9 (+0.0) | 80.4 % | 1 (144_wuh2) | 0 |
| `r10sb` | 49.5 (-9.5) | 38.0 (+0.0) | 47.8 (-3.8) | 2.22 (-0.04) | 100.0 (+0.0) | 89.3 % | 1 (144_wuh2) | 0 |

`r10sb` against `r10s`: first lasting hold +0.5 min, t10 and t5 +0.0 min, settled +0.00 cm in the median (mean
-0.25 cm; 5 starts better and 2 worse by more than 0.5 cm), held share after 60 +0.0 points in the median and +0.2
pooled. Mean of the per-start differences against `agu3_r9`: `r10sb` t5 -11.8 min, t10 -2.3 min, settled -0.26 cm
(17 starts better and 1 worse by more than 0.5 cm); `r10s` -11.2, -2.9, -0.02 cm (12 better, 3 worse).

**Wrong-looking holds by identity** (over 20 cm for more than 5 minutes while held; a span of the row is new when it
overlaps no span of the control in the same start). `r10s`: one new, 146_wuh2 from minute 44 for 113 minutes, worst
59 cm (the search-pair key's wrong first fix, as in the row `agu3_r5js`). `r10b`: none new, none gone. `r10sb`: none
new against `agu3_r9`; against `r10s`, the 146_wuh2 span is gone and none is new. The one span of every row is
144_wuh2 from minute 72 for 7 to 8 minutes, worst 23 to 25 cm (the site's standing height error, present with nothing
held). The managing session's `wrong_holds.py` and `spikes.py` on `agu3_r9` and `r10sb` give the same counts (1 and
1; 0 and 0).

**Held share between starts.** The pooled and median shares hide a redistribution. `r10b` against `agu3_r9`: 19
starts lower by more than a point (by more than 10 points: 144_wtzz -28.8, 145_bake -18.7, 145_cibg -10.4, 145_quin
-45.0, 146_scrz -34.2, 147_arht -13.3, 147_scrz -30.0), 8 higher (143_utqi +63.8, 144_utqi +64.6, 145_utqi +33.3,
146_utqi +71.7, four by 1 to 3 points), 58 within a point. `r10sb` against `r10s`: 14 lower (146_wuh2 -35.8, the wrong
fix gone; 145_utqi -42.1, 145_badg -17.5, 146_scrz -16.7, 145_wtzz -13.8, 147_bake -11.7, 146_badg -11.2, seven by 1.7
to 8.8), 8 higher (143_utqi +60.0, 145_scrz +43.3, 147_utqi +37.9, 145_ascg +34.2, 143_scrz +9.6, three by 1.7 to 3.3),
63 within a point. At 146_wuh2 the state removes the wrong first fix by holding nothing from minute 44: the start's
settled error is 9.1 cm in `r10sb`, 29.0 cm in `r10s` and 10.2 cm in `agu3_r9`.

**The key's telemetry.** Run-end counters: `r10b` and `r10sb` each 85 of 85 runs with the summary, 2,619 states born,
48 returns to the prior, all stream discontinuities (wide-lane 0, freshness flip 0); `r10sbb` 61 of 61, 2,426 born, 0
returns. `agu3_r9` and `r10s` print no summary (key off). Wide-lane code-bias resets requested by the resolver: 0 in
every row, so the resolver fix has nothing to carry here. Arc t of the post-fit SD code rows (arcs of one pivot, 20
epochs or more, from minute 20), share over 3.29 and RMS t: `agu3_r9` 11.0 %, 2.24 (4,578 arcs); `r10s` 12.1 %, 2.39;
`r10b` 3.8 %, 1.40; `r10sb` 3.6 %, 1.42; bed `r10sbb` 0.0 %, 0.99 (5,476 arcs).

**Bed.** `r10sbb`, epochs the trace marks held (`n_held > 0`): 35,124 held, 0 wrong against truth, receivers 0 (189
without the restriction, the equal-variance floats of the 2026-11-24 trap). The dose row at 0.05 m (`rsub5_on`:
detached hold on, gross-row test absent) gives the same counts and the same cost (every median difference 0; settled
-0.02 cm; pooled held share 94.1 % on both).

**The arming bar** (pre-registered in card RSCBU, `16e7c8e`):

| part | measured | met |
|---|---|---|
| no new wrong-looking hold in any start against `agu3_r9` | 0 new | yes |
| 0 held epochs wrong on the bed | 0 of 35,124 | yes |
| held share after 60 not lower than `r10s` by more than 2 points | median +0.0, pooled +0.2 | yes |
| 146_wuh2's wrong first fix gone | gone (no span) | yes |

**Against the expectations written before the rows.** `r10s`: as expected (the gain, and the one wrong first fix at
146_wuh2). `r10b`: cost within 0.5 point and 1 minute in the median and pooled, as expected; arcs over 3.29 from
11.0 to 3.8 % (expected about half, from 9.6 to 3.4 % in the dose rows); counters 2,619 born and 48 discontinuity
returns against 2,620 and 48 expected. Not expected: the redistribution of held share between starts, which the dose
rows' pooled reading did not show. `r10sb`: as expected on every count; the held share is within 0.2 point of `r10s`,
and the one span left is 144_wuh2.

Reading. `r10sb` passes the bar as registered. Two things for the arming question: the per-start held share moves in
both directions under the code-bias key (UTQI gains, the BADG, SCRZ, QUIN and WTZZ starts lose on some days) with the
pooled share unchanged; and the bed row equals the dose row at 0.05 m in every count, so on the bed the detached
hold and the gross-row test change nothing measured. Arming is the author's decision.

## 2026-12-05: armed in the GPS-only lineage

**Decision.** The author's words, typed in the managing session on the morning of 2026-12-05: "Yes, arm both" (the
search pair together with the built-in user's code-bias state at 0.05 m, GPS-only reference user). Merge round 11 on
`int/2026-12-01`, at the managing session's order of 07:44: the armed set is exactly the configuration difference of
`_rap_r10sb_*` against `_rap_agu3_r9_*` (read from the arm files, the same three keys at all 85 starts):
`estimation.ambiguity_resolution.search_includes_pivot` true, `network.closed_loop.rx_sat_code_bias` true,
`filter.initial_std.rx_sat_code_bias` 0.05. Pinned in the manifest entries `golden_field_gps_refound` and
`golden_sim_gps_refound`; the 2026 day files `golden_field_gps_n143..n147_refound` inherit them from the field file.
Ledger: the three rows ARMED, golden "true (GPS-only lineage)" for the two switches and "0.05 (GPS-only lineage)" for
the prior. The GPS + Galileo reference files, the frozen lineages and the BeiDou lineage are not regenerated; loader
defaults unchanged (false, false, 0.15 m). The seven regenerated files differ from their versions before the arming
in the three keys and in the generator's own text lines only. No source, test or CMake file changes in the round;
the engine of record stays m1205r10 (sha256[:16] b825ff6b4028621e).

**The grades of record:** the rows of this card (section of the three rows read): `r10s`, `r10b`, `r10sb` against
`agu3_r9` and the bed row `r10sbb` (0 of 35,124 held epochs wrong against truth), re-computed by the managing session.

**Open, in the ledger note.** The prior 0.05 m is below the measured spread of the bias (about 0.12 m on C1C, card
RSCBU) and is the value the wide-lane admission rule lets through: the admission is to be written as a probability
test with a level. The wrong-fix evidence rests on one start (146_wuh2).

**Proof.** The new reference row `agu3_r11` (85 starts) and the bed `agu3_r11b` (61 receivers) from the regenerated
files on the plain engine m1205r10; results appended below under a dated heading.
