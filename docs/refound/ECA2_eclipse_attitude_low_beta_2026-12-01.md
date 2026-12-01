# ECA2: the eclipse attitude model at a low sun angle (card ECA step 22, 2026 days 153 to 155)

**STATUS**

- **id:** ECA2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card ECA ([ECA_eclipse_attitude_2026-12-01.md](ECA_eclipse_attitude_2026-12-01.md), at the 60 KB bar), for its step 22. Step 22 was registered there in section 8, with bars k1 to k5, before any download or run. The author approved the download of 2026 days 153 to 155 in this session's chat. On these days the Block IIF satellites G08 and G27 cross the Earth shadow at sun angles from -1.8 to +1.5 deg, where the model's yaw departs from the nominal by up to 76 deg (206 mm station-dependent). Three arms per day: control (exclusion on), model, nominal yaw. Read: k1, k4 and k5 pass; k2 fails for the IIF crossings at |beta| 0.13 and 0.19 deg and k3 on the two days holding them; at 0.65 deg and above the model cuts the turn's residual well below nominal yaw. An IIF exclusion below 0.65 deg (the smallest sun angle observed inside the percentile) is built behind the table, off by default; with it, k3 passes on both days and the starts return to the control or better. Armed with the cut in the GPS-only field files on 2026-12-01 at the author's word; the sum row (with the release and the handover keys) meets the network bars and the starts' bars (settled 3.27 cm, 41.5 min), one start worse than both parents.
- **dates in the text:** 2026-12-01
- **knobs / posture:** `processing.enable_eclipse_attitude` (card ECA); new `processing.eclipse_iif_exclude_below_deg` (default 0, ledger PARAM); since 2026-12-01 both armed in the GPS-only field files (the eclipse key at 0.65 deg; ledger RECOMMEND_SCOPED; simulator file and GPS + Galileo reference files by documented exception), section "armed in the GPS-only field files".
- **code:** branch `ref/eclipse-attitude-2026-12-01`, engines `gnss_processor_eca1201d.exe` (sha256[:16] 964ae821e855a466; the three arms) and `gnss_processor_eca1201e.exe` (7db978cf05227c62; the IIF cut).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/` (`_rap_ec{c,m,n}_n<doy>`, `_rap_agu3_rec{c,m,n}l{x,f}_<doy>_<site>`, the cut `_rap_ecx_n15{3,5}`, `_rap_agu3_recxl{x,f}_15{3,5}_<site>`); tools in `runs_gps/_tools/yaw/` (`dl/`, `s22/`, `s22_make.py`, `s22_geom.py`, `driver_s22.py`).
- **source:** the managing session's round-6 order (step 22). The author's word relayed there: "Yes, download". His answer in this session's chat to the question naming the files, the source and the size: "Yes, download".

**Outcome.** On three new days where two Block IIF satellites cross the Earth's shadow with the Sun almost in their orbit plane, the eclipse model keeps integers and user accuracy at the control's level and beats nominal yaw down to a sun angle of 0.65 degree. Below 0.2 degree neither the model nor nominal yaw describes the turn: the satellite's residual leaves the normal range and disturbs neighbouring links. Excluding an IIF satellite in shadow below 0.65 degree, a threshold read from these days, removes that and is built behind the table, off by default.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The download (2026-12-01)

- **Approval.** The author's answer in this session's chat, "Yes, download", to a question naming the source (CDDIS), the tool, the files (CODE MGX final orbit, clock, bias and Earth-rotation files, the broadcast file, the 72 E26 stations), the size (about 6 GB) and the place.
- **Tool.** The repo's own: `scripts/bootstrap_internal_data.py` helpers for the products, called for these three days only (its `fetch_products_for_date` would also take the neighbouring days' orbit and clock files, which the approval does not cover); `scripts/fetch_global_obs.py` for the observations. Driver: `runs_gps/_tools/yaw/dl/fetch_153_155.py`, log `dl/fetch.log`. Placement: the date-first layout under `C:/GnssProcessor/data/2026-15{3,4,5}/`. Nothing fetched was executed (the Hatanaka decompression is the Python package the script imports).
- **Fetched:**

  | Day | Products | Station files | Files | Size |
  |---|---|---|---|---|
  | 153 | 5 (MGX final SP3, CLK, OSB BIA, ERP; BRDC) | 72 of 72 | 77 | 2.63 GB |
  | 154 | 5 | 71 of 72 | 76 | 2.62 GB |
  | 155 | 5 | 71 of 72 | 76 | 2.62 GB |

  In all, 229 files and 7.87 GB. C: keeps 306 GB free.
- **Missing:** VOIM00MDG (a network station) on days 154 and 155; the archive returned no file. It is dropped from those days' network lists (54 stations) and not replaced. Every one of the 17 held-out receivers and the built-in user WTZZ00DEU is present on all three days.
- **Edge note.** Without the orbit and clock files of days 152 and 156, the first epochs of each day interpolate the orbit from one day's nodes; that lies in the network's ignition hour, outside the graded hours 3 to 6.

## 2. Before the runs: the geometry from the fetched orbits, and the window

From the fetched CODE SP3, the shadow cylinder of the engine (radius 6371230 m), the ATX blocks on each day and the station positions of each day's network (`s22_geom.py`, `s22/geometry.txt`):

| Day | Satellite | Block | Sun angle (deg) | Shadow (UT) | Largest model minus nominal yaw (deg) | Station-dependent range (mm) |
|---|---|---|---|---|---|---|
| 153 | G08 | IIF | -0.19 | 04:57 to 05:51 (55.0 min) | 73.4 | 201.4 |
| 153 | G27 | IIF | -1.81 | 04:01 to 04:55 (54.5 min) | 41.8 | 127.4 |
| 153 | G29 | IIR-M | -5.83 | 00:41 to 01:31 | 0 (no IIR turn above 2.39 deg) | 0 |
| 154 | G08 | IIF | +0.65 | 04:54 to 05:48 (55.0 min) | 59.8 | 159.0 |
| 154 | G27 | IIF | -0.97 | 03:57 to 04:52 (55.5 min) | 53.5 | 154.1 |
| 154 | G29 | IIR-M | -5.01 | 00:38 to 01:29 | 0 | 0 |
| 155 | G08 | IIF | +1.49 | 04:51 to 05:45 (55.0 min) | 45.8 | 115.2 |
| 155 | G27 | IIF | -0.13 | 03:54 to 04:49 (55.5 min) | 76.0 | 206.1 |
| 155 | G29 | IIR-M | -4.18 | 00:34 to 01:27 | 0 | 0 |

- **Confirmed against the plane model** of card ECA section 8.2: G08 crosses beta = 0 between days 153 and 154; G27 nears it on day 155.
- **GPS III.** No GPS III satellite enters its turn region in hours 0 to 6. G23's sun angle at 03:00 is -17.19, -17.74 and -18.29 deg, so it crosses no shadow.
- **Turn direction near beta 0.** G08's sign of beta changes between days 153 and 154. The IIF law takes its turn direction from that sign, the behaviour section 6.1 of card ECA keeps "to check before arming" (Kuang et al. 2017 not read).
- **Window.** Every IIF crossing lies inside the users' three hours (03:00 to 06:00), so the standard E26 window is kept: network 00:00 to 06:00, users from 03:00:00. No start is moved.
- **Arms** (`s22_make.py`; each day's base is `runs_gps/_tools/e26/base_gps_n145.json` with only the day keys changed and the missing station dropped; threads 4):
  - `_rap_ecc_n<doy>` (c): the exclusion on, as armed;
  - `_rap_ecm_n<doy>` (m): the exclusion off, the key on;
  - `_rap_ecn_n<doy>` (n): the exclusion off, nominal yaw.

  Each with its 34 starts (17 receivers, fixing and never fixing; the E26 form and addendum 1), 306 starts in all.
- **Bars:** k1 to k5 as registered in card ECA section 8.4, unchanged.

## 3. Results (2026-12-01)

Readings:
- `runs_gps/_tools/step19.py` with `S19_OFF` = `ecm` or `ecn` and `S19_CTL` = the day's control (`out/step19_ec{m,n}_n<doy>.txt`);
- `s19_e1b.py` (`S19_CTLTAG=ecc`);
- `yaw/s22_k2.py` (`yaw/s22/k2.txt`, per-epoch files `s22/k2_*.csv`);
- `yaw/s22_slips.py` (`s22/slips.txt`);
- `yaw/s22_grade.py` (the poster's grader on days 153 to 155, `out/s22_{eccl,ecml,ecnl}`; the arm's never-fixing starts fill the absent PPP slot, and its final summary percentile stops on that slot after the start, hold and hold-check files are written);
- `yaw/s22_table.py` (`s22/owner_table.txt`).

**Runs.** All nine networks exited 0 with 720 of 720 epochs; all 306 starts exited 0 (engine `gnss_processor_eca1201d.exe`).

**Disturbance on the new days** (slip flags gf_jump, lli_slip and slip_latch per 1,000 GPS link-epochs, control arms; no bar):

| Day | 153 | 154 | 155 |
|---|---|---|---|
| Rate per 1,000 | 5.40 | 4.61 | 6.08 |

Days 143 to 147 read 2.75, 2.39, 3.43, 4.33 and 4.42. The new days are 5 to 40 % above the most disturbed E26 day.

**k1: (m) against (c), integers free of the frames on links outside the shadow.**

| Day | Full rows | Beside the bar | Verdict |
|---|---|---|---|
| 153 | 0 DIFFERENT, but the self-test FAILS (the planted link at YKRO00CIV G25 is reported in 135 of 208 epochs) | raw held integers on non-shadow links equal; without the shadow satellites, 0 DIFFERENT and 0 not attributable, self-test PASS | PASS |
| 154 | 5 DIFFERENT links, 42 epochs: STHL00GBR G24 and G10; CAS100ATA, KRGG00ATF and SCTB00ATA G18. The same five appear in (n), so they come with the exclusion off, not with the law | raw differences only at POVE00BRA, on every satellite it holds (one station frame); without the shadow satellites, 0 DIFFERENT, self-test PASS | PASS beyond the frame artifact (listed) |
| 155 | 0 DIFFERENT, self-test PASS | | PASS |

The full-row self-test failure on day 153 is the control's restarted shadow arcs entering the frame solve, as in card GOR2 step 19.

**k2: the IIF satellite's post-fit phase during its turn** (RMS over the stations holding it, per epoch, against the hour's 95th percentile over the satellites outside the shadow):

| Day | Sat | beta (deg) | Hour p95 (mm) | (m) median / max (mm) | (m) epochs above p95 | (n) median / max (mm) | (n) epochs above p95 |
|---|---|---|---|---|---|---|---|
| 155 | G27 | -0.13 | 1.89 to 2.04 | 2.83 / 5.67 | 77.5 % | 2.15 / 14.12 | 55.9 % |
| 153 | G08 | -0.19 | 1.76 to 1.87 | 2.22 / 5.90 | 66.4 % | 2.62 / 17.39 | 72.2 % |
| 154 | G08 | +0.65 | 1.72 to 1.88 | 0.62 / 1.46 | 0.0 % | 1.43 / 5.65 | 40.0 % |
| 154 | G27 | -0.97 | 1.72 to 1.85 | 1.22 / 3.55 | 19.8 % | 1.99 / 4.99 | 63.1 % |
| 155 | G08 | +1.49 | 1.89 to 1.90 | 1.02 / 2.45 | 0.9 % | 1.47 / 4.36 | 24.5 % |
| 153 | G27 | -1.81 | 1.76 | 1.09 / 3.64 | 20.9 % | 1.77 / 4.81 | 50.0 % |

- **Read literally** (every turn epoch at or below the percentile), k2 passes only for G08 at +0.65 deg; G08 at +1.49 deg misses by one epoch.
- **By the turn's median**, the model stays inside the percentile at |beta| 0.65 deg and above, and leaves it at 0.13 and 0.19 deg.
- **What the law is worth.** At |beta| 0.65 deg and above, the model cuts the share of epochs above the percentile from 24 to 63 % (nominal) to 0 to 21 %, and the largest RMS from 4.4 to 5.7 mm to 1.5 to 3.6 mm.
- **Near zero.** At |beta| 0.13 and 0.19 deg the model is no better than nominal yaw: worse at -0.13 deg by the median, better by the maximum.
- **The sign.** The positive-beta crossings (G08 on days 154 and 155) are clean under the model; the negative ones keep about 20 % above the percentile at -0.97 and -1.81 deg. That asymmetry is what a yaw bias of the IIF manoeuvre would leave (Kuang et al. 2017, not read here).

**k3: contradicted held minutes per 1,000 held link-epochs, non-shadow links.**

| Day | (m) / (c) | Ratio | Verdict | (n) ratio |
|---|---|---|---|---|
| 153 | 1.506 / 1.232 | 1.222 | **FAIL** | 1.106 |
| 154 | 3.089 / 3.096 | 0.998 | PASS | 0.998 |
| 155 | 4.401 / 3.412 | 1.290 | **FAIL** | 1.182 |

The extra flagged holds are on other satellites at the stations holding the beta-zero IIF satellite:
- **Day 155:** BOGT00COL G16 (91.0 min) and G32 (56.5 min); MRC100USA G03 and G26; with G27's own links at POVE00BRA, BOGT00COL, LMMF00MTQ, STHL00GBR and MRC100USA.
- **Day 153:** WARK00NZL G22 (50.0 min); with G08's and G27's own links at BOGT00COL and LMMF00MTQ.

Nominal yaw shows the same pattern, smaller. The shadow satellite's mismodelled turn reaches the other satellites through the station parameters. Hold-check flags of the starts: (c) 176, (n) 167, (m) 177.

**k4: held share of hours 3 to 6, (m) / (c):** 86.10 / 85.86, 87.57 / 87.37, 85.74 / 85.62. **PASS** on every day.

**k5: the 51 fixing starts, (m) against (c):**

| Quantity | Bar | Result |
|---|---|---|
| Pooled settled | not worse by more than 0.2 cm | 3.72 → 3.69 cm, **PASS** |
| Time to 10 cm | not later by more than 2 min | 40.0 → 40.0 min, **PASS** |
| Epochs with a hold | not lower by more than 2 points | 43.9 → 46.4 %, **PASS** |
| Hold-check flags | reported | 176 → 177 (one new on day 154, UTQI G26 - G21, 40 epochs, inside UTQI's 115 → 116) |

Starts worse by more than 0.3 cm:
- **ASCG, day 155:** 2.00 → 7.37 cm, epochs with a hold 20.8 → 0.0 %. Cause: G27 (beta -0.13 deg) in view at 21 to 29 deg during its turn. Nominal yaw gives 5.50 cm.
- **DAV1, day 155:** +0.48 cm; no shadow satellite in view.
- **KOKB, day 155:** +0.36 cm; no shadow satellite in view.

(n) against (m): the same pooled settled (3.69 cm), the same time to 10 cm; epochs with a hold 46.1 against 46.4 %.

**Readings per IIF crossing (r1, r3, r4; (m) against (n)):**

| Day | Sat | beta (deg) | In-shadow post-fit L1C RMS, (m) / (n) | Contradicted minutes on its links, (m) / (n) |
|---|---|---|---|---|
| 153 | G08 | -0.19 | 2.8 / 2.8 mm | 69.0 / 15.0 |
| 155 | G27 | -0.13 | 3.0 / 3.3 mm | 399.5 / 236.5 |
| 154 | G08 | +0.65 | 1.1 / 2.5 mm | 0.0 / 40.5 |
| 154 | G27 | -0.97 | 1.3 / 2.4 mm | 0.0 / 39.0 |
| 155 | G08 | +1.49 | 1.2 / 2.0 mm | 0.0 / 52.0 |
| 153 | G27 | -1.81 | 1.3 / 2.1 mm | 30.0 / 0.0 |

Outside the shadow: 1.1 to 1.4 mm. Holds through the turns:
- (m) keeps every hold except links leaving the station's view (GAMB00PYF);
- (n) releases three G08 holds on day 153 (BOGT00COL, GAMB00PYF, LMMF00MTQ at 05:24 to 05:25).

**G23** stays at -17.19 to -18.29 deg (no shadow, no turn).

**The owner's table** (51 fixing starts, median / mean; `s22/owner_table.txt`):

| | (c) exclusion on | (n) nominal yaw, no exclusion | (m) model, no exclusion |
|---|---|---|---|
| Pooled | 3.72 / 6.58 cm | 3.69 / 6.56 cm | 3.69 / 6.48 cm |
| Day 153 | 4.43 / 6.50 | 4.09 / 6.24 | 4.09 / 6.01 |
| Day 154 | 3.35 / 6.55 | 3.35 / 6.71 | 3.36 / 6.57 |
| Day 155 | 4.01 / 6.70 | 4.57 / 6.74 | 4.44 / 6.84 |
| Never fixing, pooled | 4.14 / 6.87 | 3.96 / 6.85 | 4.17 / 6.79 |
| Time to 10 cm (reached) | 40.0 (48) | 40.0 (48) | 40.0 (48) |
| Epochs with a hold | 43.9 % | 46.1 % | 46.4 % |
| SCRZ, days 153 / 154 / 155 | 9.43 / 5.08 / 5.96 cm | 7.71 / 8.17 / 5.59 cm | 6.08 / 5.33 / 4.44 cm |

**Bars in sum:**
- k1, k4 and k5 pass.
- k2 fails for the IIF crossings at |beta| 0.13 and 0.19 deg (and, read literally, wherever one epoch exceeds).
- k3 fails on the two days holding those crossings (153 and 155).

**The sun angle taken from the data.** By the turn's median, the IIF residual leaves the 95th percentile at |beta| 0.13 deg (G27, day 155) and 0.19 deg (G08, day 153), and stays inside at 0.65, 0.97, 1.49 and 1.81 deg. The smallest sun angle observed inside is 0.65 deg, resting on days 153 to 155. Per the managing session's order, the IIF row then excludes the block below that angle, built behind the table and off unless the managing session confirms.

## 4. The IIF exclusion below the data's sun angle, built behind the table (2026-12-01; off unless the managing session confirms)

**Build.**
- **Key:** `processing.eclipse_iif_exclude_below_deg` (double, default 0 = off, ledger row PARAM under `processing.enable_eclipse_attitude`). It is read only with the eclipse key and the exclusion on.
- **Decision:** one function, `SatAttitude::excludedInShadowAt`. A block without a shadow law is excluded. A Block IIF satellite is also excluded when |beta| is below the key. The geometry stage computes beta from the satellite's emission state only when the key is positive.
- **Run-start table:** the IIF row reads "no, but yes below |beta| X deg (card ECA2 data)".
- **Engine:** `gnss_processor_eca1201e.exe` (sha256[:16] 7db978cf05227c62).
- **Unit case:** `EclipseAttitude.IifLowSunAngleExclusionBehindTheTable`, with 82 of 82 attitude cases passing.
- **Full Debug suite:** 5,211 cases, 5,117 passed, 94 skipped, 0 failed.
- **Identity off:** key absent, the 2 h day-145 arm against gps1201: products (53,639 lines) and traces identical, the toggle line excepted.

**Check, days 153 and 155** (`_rap_ecx_n<doy>`: the control's file with the eclipse key on and the key at 0.65 deg, the armed form; 34 starts each; every run exit 0, 720 of 720 epochs):
- **Day 153:** G08 (beta -0.19 deg) is published at 0 of its 110 shadow epochs; G27 (-1.81 deg) at 110 of 110; G29 at 102 of 102.
- **Day 155:** G27 (-0.13 deg) is dropped in its shadow; G08 (+1.49 deg) and G29 are kept.
- **k3:** contradicted rate against the control 1.210 / 1.214 (ratio 0.996) on day 153 and 3.360 / 3.363 (0.999) on day 155, **PASS** on both, where the model alone failed (1.222, 1.290).
- **k4:** held share 86.05 / 85.86 and 85.76 / 85.62, PASS.
- **k1:** day 155 PASS; day 153 as for the model (0 DIFFERENT, the full-row self-test artifact).
- **Fixing starts, settled median / mean:**

  | Day | (c) control | (m) model | cut |
  |---|---|---|---|
  | 153 | 4.43 / 6.50 cm | 4.09 / 6.01 cm | 4.12 / 5.92 cm |
  | 155 | 4.01 / 6.70 cm | 4.44 / 6.84 cm | 4.06 / 6.68 cm |

  ASCG on day 155: 2.00 (c), 7.37 (m), 2.04 cm (cut). SCRZ on day 153: 9.43, 6.08, 4.20 cm. DAV1 and KOKB on day 155 return to the control's values (5.43, 3.70 cm).

With the cut at 0.65 deg, the low-sun-angle failures of k2 and k3 leave the network: the satellite at |beta| below 0.65 deg is not used in its shadow. What the law gains at 0.65 deg and above stays. Arming the cut is the managing session's decision.

## 2026-12-01: armed in the GPS-only field files, the sum row (task A3)

**The author's word**, relayed by the managing session: "Very good decision on the satellite yaw/eclipse model. Default on!"

**Arming.** On `int/2026-12-01`: merge of `ref/eclipse-attitude-2026-12-01` at 301ce9a (`5ce19b6`), arming `1fd9dd8`. Ledger: `processing.enable_eclipse_attitude` RECOMMEND_SCOPED, regime the GPS-only lineage, with the words, verified by and to do; `processing.eclipse_iif_exclude_below_deg` PARAM, armed 0.65; `processing.exclude_eclipsing_satellites` note. Manifest pins in `golden_field_gps_refound` (the five day files follow). Documented exceptions: `golden_sim_gps_refound` (the reference fixture's truth flies the nominal yaw, card ECA section 7.3) and the GPS + Galileo reference files (at their resumption, with the Galileo laws). One SCOPED row in the posture table. Regenerated: the six GPS-only field files change in the two keys, every other generated file in its header only (`runs_gps/_tools_gsr/out/a3_lineage_check.txt`). Loader defaults unchanged. Checks: `make_golden_config.py --verify` and `docs_record.py verify` PASS; full Debug suite in six shards, 5,268 cases in 723 suites, 5,174 passed, 94 skipped, 0 failed (`out/suite_a3/summary.txt`); `gnss_simulator_selftest` 99 of 99. Release engine `gnss_processor_int1201f.exe`, sha256 c3a15fe8efe9b2d39d90b7271a258276af3f4180c98e4ca34b54bd0d3e6adf7f.

**The sum row** (the lineage with the handover keys of card DHH, the sign release of card HLA3 with no limit and this card's model with the IIF cut; the regenerated files with nothing set; 6 h, 4 threads, through the run gate): networks `runs_gps/_rap_gpsall_{s,n143..n147}_6`, fixing starts `_rap_agu3_rgpsallx_<doy>_<site>` (85) with `_rap_gpsallul_s_x`; every run exit 0. The never-fixing starts were not run (the rule of evidence of 2026-12-01: no bar reads them). Records: `out/gpsall_nets.txt`, `out/gpsall_s_vs_l00.txt`, `out/fix_grade_gpsall.json`.

| Bar | Reading | Verdict |
|---|---|---|
| Simulator 0 wrong held | 216,000 held link-epochs right, 0 wrong, 0 wrong decisions; products, every trace and the run manifest identical to `_rap_gsr_l00_s_6` (the simulator file keeps the model off) | met |
| Held share hours 3 to 6 not below `_rap_gsr_l00` on any day | days 143 to 147: 87.04 / 86.63, 87.90 / 87.26, 86.76 / 86.33, 87.58 / 87.17, 86.58 / 86.43 (+0.42, +0.64, +0.43, +0.40, +0.15 point) | met |
| 85 fixing starts settled not above 3.32 cm | 3.270 cm (parents: `gsrl00` 3.135, `eca2l` 3.315) | met |
| Minutes to 10 cm not above 41.5 | 41.5 (84 of 85 reach it; parents 40.5 and 41.75) | met, at the bar |

Further readings: minutes to 5 cm 62.0 (67 reach it); epochs with a hold 42.8 %, after the first hour 64.2 % (`gsrl00` 42.8 / 64.2 %, `eca2l` 39.7 / 59.6 %); settled by day 2.44, 2.36, 2.96, 4.21, 3.38 cm (`gsrl00` 2.65, 2.38, 2.94, 4.19, 3.30; `eca2l` 2.61, 2.38, 2.96, 4.79, 3.31). Built-in user, 3D median by hour 1 to 6: simulator 88.2 14.5 12.7 4.2 3.0 2.5 cm; day 143 137.1 10.2 3.2 3.0 1.6 1.5; day 144 110.3 5.0 1.3 1.2 1.1 4.3; day 145 109.8 19.4 3.3 4.2 5.0 3.2; day 146 217.4 83.2 3.5 2.8 2.0 1.1; day 147 123.7 44.9 4.7 4.1 2.1 3.7 cm.

**Per start against both parents.** Against `gsrl00`: settled smaller at 40, larger at 43, equal at 2 (median +0.005 cm); minutes to 10 cm earlier at 12, later at 8. Against `eca2l`: smaller at 49, larger at 30, equal at 6 (median -0.015 cm); earlier at 11, later at 7. One start is worse than both by more than 0.3 cm: **HARB day 144**, 3.46 cm against 2.35 (`gsrl00`) and 2.05 (`eca2l`). Cause: the user's own fixing gate refuses every decision of the start (pair fraction, then ratio low), so the start never holds; `eca2l` first fixes at minute 90 (4 links) and `gsrl00` at minute 150 (7 links), on the same satellites in view. Its error over the last half hour is 1.4 cm, against 1.0 and 2.1 cm for the parents. Which layer of the sum moves the products the gate reads was not separated (it would need one-layer replays).

The sum row is the GPS-only lineage's row on the base before the detector repair of the clock-datum station; the managing session's next order makes a new baseline after that repair.
