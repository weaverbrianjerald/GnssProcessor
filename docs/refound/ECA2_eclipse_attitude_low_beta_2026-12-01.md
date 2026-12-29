# ECA2: the eclipse attitude model at a low sun angle (card ECA step 22, 2026 days 153 to 155)

**STATUS**

- **id:** ECA2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card ECA ([ECA_eclipse_attitude_2026-12-01.md](../record/refound/ECA_eclipse_attitude_2026-12-01.md), at the 60 KB bar), for its step 22. Step 22 was registered there in section 8, with bars k1 to k5, before any download or run. The author approved the download of 2026 days 153 to 155 in this session's chat. On these days the Block IIF satellites G08 and G27 cross the Earth shadow at sun angles from -1.8 to +1.5 deg, where the model's yaw departs from the nominal by up to 76 deg (206 mm station-dependent). Three arms per day: control (exclusion on), model, nominal yaw. Read: k1, k4 and k5 pass; k2 fails for the IIF crossings at |beta| 0.13 and 0.19 deg and k3 on the two days holding them; at 0.65 deg and above the model cuts the turn's residual well below nominal yaw. An IIF exclusion below 0.65 deg (the smallest sun angle observed inside the percentile) is built behind the table, off by default; with it, k3 passes on both days and the starts return to the control or better. Section 6: the published +0.7 deg IIF beta bias did nothing, because the engine's sun angle is 0.32 deg off (the Sun's double precession). Section 7: with `estimation.enable_sun_frame_correction` on, the engine's beta matches the independent one within 0.007 deg; with bias 0 and the cut off, k3 passes on both days and every crossing sits inside the percentile by the median; bias 0.7 fails both. The simulator truth carries the uncorrected Sun. Armed with the cut in the GPS-only field files on 2026-12-01 at the author's word; the sum row (with the release and the handover keys) meets the network bars and the starts' bars (settled 3.27 cm, 41.5 min), one start worse than both parents. Item C (2026-12-01, later): `estimation.enable_sun_frame_correction` armed in the GPS-only field files with the IIF cut taken off; no IIF crossing below 0.65 deg on days 143 to 147; the row near neutral against the detector repair row (85 starts 3.29 against 3.27 cm, 41.5 min equal, hold share 43.1 against 42.8 %), no harm.
- **dates in the text:** 2026-12-01
- **knobs / posture:** `processing.enable_eclipse_attitude` (card ECA); new `processing.eclipse_iif_exclude_below_deg` (default 0, ledger PARAM); new `processing.eclipse_iif_beta_bias_deg` (default 0, ledger PARAM); `estimation.enable_sun_frame_correction` (existing, off); since 2026-12-01 the eclipse key and the cut at 0.65 deg armed in the GPS-only field files (ledger RECOMMEND_SCOPED; simulator file and GPS + Galileo reference files by documented exception), section "armed in the GPS-only field files". Since item C (2026-12-01, later): `estimation.enable_sun_frame_correction` armed in the GPS-only field files (ledger RECOMMEND_SCOPED) and the cut back to 0 there.
- **code:** branch `ref/eclipse-attitude-2026-12-01`, engines `gnss_processor_eca1201d.exe` (sha256[:16] 964ae821e855a466; the three arms) and `gnss_processor_eca1201e.exe` (7db978cf05227c62; the IIF cut).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/` (`_rap_ec{c,m,n}_n<doy>`, `_rap_agu3_rec{c,m,n}l{x,f}_<doy>_<site>`, the cut `_rap_ecx_n15{3,5}`, `_rap_agu3_recxl{x,f}_15{3,5}_<site>`); tools in `runs_gps/_tools/yaw/` (`dl/`, `s22/`, `s22_make.py`, `s22_geom.py`, `driver_s22.py`).
- **source:** the managing session's round-6 order (step 22). The author's word relayed there: "Yes, download". His answer in this session's chat to the question naming the files, the source and the size: "Yes, download".

**Outcome.** On three days where two Block IIF satellites cross the Earth's shadow with the Sun almost in their orbit plane, the eclipse model at first failed below 0.2 degree of sun angle. The cause was the engine's own sun angle, 0.32 degree off from an inherited double precession of the Sun. With the existing Sun frame correction switched on, the published IIF turn law holds at every crossing without the 0.65 degree cut, and the published +0.7 degree turn bias is contradicted. The correction moves every lineage's models slightly and needs the simulator's truth regenerated, so it is a migration, not a switch.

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

## 5. The Block IIF turn at a small sun angle: the published sources and a proposed correction (2026-12-01; reading only, nothing built)

**Order.** The managing session, after deciding the arming (the model in the GPS-only field files with the IIF cut at 0.65 deg; the simulator file unarmed by a documented exception). Public pages only. The fetch tool kept the three PDFs read here in this session's tool-results folder; nothing was placed on D: or in the repository.

### 5.1 What the sources say

- **Kuang, Desai, Sibois, IGS Workshop 2016, poster PS13** ("Observed features of GPS Block IIF satellites yaw attitude and corresponding modeling", `files.igs.org/pub/resource/pubs/workshop/2016/W2016 - PS0204 - Kuang.pdf`; the workshop form of their GPS Solutions 21(2) 739-745 paper):
  - **The measurement:** JPL's routine reverse precise point positioning monitors the actual yaw. Over one year and 8 IIF satellites, the modelled and the estimated yaw differ in the turn's direction near zero beta.
  - **Midnight turn model:** the yaw runs linearly in time between its values at shadow entry and exit, spread over the entire crossing (the law of card ECA section 2.2).
  - **Noon turn model:** the maximum-rate ramp, with the sign taken from beta (Bar-Sever 1996) or from the nominal yaw rate (Kouba 2009).
  - **Observed feature 1:** the IIF noon turns reverse direction when beta is between -0.7 and 0 deg.
  - **Observed feature 2:** midnight turns "always take the direction as if completing less than 180 degree" of total yaw.
  - **Corrections:** a beta bias of 0.7 deg in the noon-turn direction decision, and a short-route constraint (less than 180 deg) in the midnight-turn direction decision. Without a yaw bias, the two noon-turn sign rules are equivalent.
  - **Yaw bias:** a -0.5 deg yaw bias for Block IIF "only explains 0.5 deg of beta shift" against the 0.7 deg observed.
  - **Their suggestion:** small errors in the orbit angle or in the shadow boundary can flip the binary direction decision, and post-processed attitude helps.
- **Sibois and Sibthorpe, IGS Workshop 2018, poster PS03-07** (`files.igs.org/pub/resource/pubs/workshop/2018/IGSWS-2018-PS03-07.pdf`):
  - **Reanalysis:** 15.5 years of yaw by reverse kinematic positioning, 12 IIF satellites. Block IIR cannot be measured this way: its offset is negligible.
  - **The IIF manoeuvre:** IIF satellites yaw at a constant rate from shadow entry, fast enough to reach the nominal yaw at shadow exit, not necessarily at the maximum rate.
  - **Wrong turns of the JPL model** (with Kuang's corrections), out of 4,094 IIF satellite-days: noon 27 (0.7 %), midnight 7 (0.2 %).
  - **Where they fall:** the midnight wrong turns form "a clear and very localized line at beta = 0" deg.
  - **Open points named:** an S-shaped pattern around orbit midnight for negative yaw angles, and the matching of the beta measured on board with the beta computed on the ground.
- **Montenbruck et al. (2026)**, Advances in Space Research 77(4) 4901-4908 (open access, `elib.dlr.de/222110/1/ASR_264901_Montenbruck_GPS3Att.pdf`), sections 1 and 2:
  - Constant-rate GPS IIF midnight turns use a slew rate adjusted to the shadow transit (citing Kuang et al. 2017).
  - The wind-up difference of two yaw models enters the estimated satellite clock as lambda_IF Delta psi / (2 pi), lambda_IF about 0.107 m. The mean line-of-sight projection of the horizontal offset vanishes for a homogeneous network (their equations 8 to 10).
- **Not read:**
  - Kuang et al. (2017) itself (the Springer page is not open access; the 2016 poster carries its findings);
  - Dilssner (2010), Inside GNSS (not found as a public page);
  - Kouba's later eclipse-model notes (the `eclips` routine updates; no public description of an IIF yaw bias found).

  The managing session's "-0.5 deg on-board beta bias" for IIF appears in a citing paper found by search (Reitu et al.), not read.

### 5.2 Against days 153 to 155

Card ECA2 section 3: the model's IIF crossings leave the 95th percentile at beta -0.19 deg (G08, day 153) and -0.13 deg (G27, day 155). They stay inside at +0.65 and +1.49 deg (G08) and, by the median, at -0.97 and -1.81 deg (G27), where about 20 % of the turn's epochs lie above the percentile.

The published behaviour predicts both the band and the sign:
- **The band.** If the satellite takes its turn direction from beta + 0.7 deg, as Kuang et al. measured at noon, then for beta in (-0.7, 0) it flies the turn of a positive beta. That is the other side of the yaw circle: through -90 deg at midnight instead of +90 deg. Both failing crossings lie in that band; every crossing outside it, on either side, stays inside the percentile by the median.
- **The asymmetry.** The band is one-sided, which matches "the negative-angle crossings worse than the positive ones". No crossing with beta in (0, 0.65) deg occurred on these days, so the positive side of zero is untested below 0.65 deg.
- **The midnight short route.** It does not decide inside the band. In the law of card ECA, the entry and exit values at a given beta always span less than 180 deg. With the satellite's entry yaw on the other side of the circle (the biased sign) and its exit on the true side, the two routes are equally long (exactly 180 deg for symmetric entry and exit). So the direction comes from the biased sign of beta, not from the short route.
- **The 20 % at -0.97 and -1.81 deg.** The bias does not explain these (outside the band). Candidates are the shadow edges (the cylinder against the real umbra and penumbra) and the S-shaped pattern Sibois and Sibthorpe name. Open.
- **The cut.** The data-taken cut at |beta| < 0.65 deg covers the band on the negative side (where the failures are) and removes good IIF crossings on the positive side (0 to 0.65 deg), where the published behaviour expects none. A corrected law removes the need for the cut inside (-0.7, 0) and keeps the positive side.

### 5.3 The proposed correction (not built; for the managing session's word)

**The IIF shadow crossing with the turn direction from beta + b, b = +0.7 deg** (Kuang et al. 2016/2017).
- With s = sign(beta + b) and tb = max(|tan beta|, 1e-9), for |mu| < mu_e:

  psi(mu) = psi_s(-mu_e) + [psi_s(mu_e) - psi_s(-mu_e)] (mu + mu_e) / (2 mu_e),  psi_s(m) = atan2(-s tb, sin m).
- **Where it differs.** For beta outside (-b, 0), s = sign(beta) and the law is the present one, bit for bit. Inside the band, the crossing runs on the positive-beta side.
- **The edges.** The yaw then steps by at most 2 atan(tb / sin mu_e) at entry and at exit against the true nominal: 1.6 deg at beta -0.19 deg, 5.8 deg at -0.7 deg. A satellite reacquiring the Sun closes that within seconds at 0.11 deg/s, and the accumulated wind-up follows a step of that size within one epoch.
- **The IIF noon turn, same bias.** The direction of the maximum-rate ramp of `SatAttitude::noonTurnYaw` for a Block IIF law takes s = sign(beta + b) in place of sign(beta) (Kuang et al.'s noon correction). The Block IIR laws are unchanged.
- **Key.** `processing.eclipse_iif_beta_bias_deg` (default 0 = the present law; 0.7 to arm), a parameter of the eclipse key, so it is identical off. The cut of section 4 stays separate and off for this test.

**Unit cases.**
1. For beta in (-0.7, 0) deg (-0.13, -0.19, -0.5): the crossing passes -90 deg at midnight, as for beta > 0; its rate equals the present law's at |beta|.
2. For beta <= -0.7 and beta >= 0 (-0.97, -1.81, 0, +0.65, +1.49): bit-identical to the present law.
3. The steps at entry and exit against the true nominal are at most 2 atan(tb / sin mu_e).
4. The IIF noon turn for beta in (-0.7, 0) turns in the direction of beta > 0; outside the band it is unchanged; the IIR noon and midnight turns are unchanged for every beta.
5. With b = 0 every case equals the present law.

**Test** (the cut off), with the bars of card ECA2 section 8.4 of card ECA:
- (m') = (m) with the bias at 0.7 deg, on days 153 and 155: k2 for G08 (-0.19 deg) and G27 (-0.13 deg), by the turn's median and read literally; k3 within 5 % of the control on both days; k1, k4, k5 against the control.
- **Identity:** day 154 (no IIF crossing in the band) byte-identical in products to `_rap_ecm_n154`; one E26 day (no IIF crossing below 5 deg) byte-identical to `_rap_eca2_n<doy>`; the model-truth simulator fixture (G25 at -0.97, G26 at +2.21 deg, outside the band) unchanged.
- **If k2 passes in the band:** the cut can stay off or narrow to what remains (the 20 % at -0.97 and -1.81 deg is the next question).
- **If k2 still fails:** the cut stays, made one-sided (-0.7, 0) if the positive side keeps passing.

### 5.4 The orbit and clock files of days 152 and 156

The network window of step 22 runs 00:00 to 06:00. Without day 152's orbit and clock files, only its first epochs interpolate the orbit off-centre (the network's ignition hour). Day 156 is never reached. The users' hours (03:00 to 06:00) and every IIF crossing (03:54 to 05:51) lie hours from a day edge, so no graded reading of step 22 would change, except through network state carried from its first half hour. A rerun with the two files would show that in one network run per day.

## 6. The IIF turn direction from beta + 0.7 deg: build and test (registered 2026-12-01, before the build and the runs)

**Order.** The managing session's go for the correction of section 5.3, at low priority in the run queue. It replaces a cut taken from three days by a published rule.

**Build.**
- **Key:** `processing.eclipse_iif_beta_bias_deg` (degrees, default 0), a parameter of `processing.enable_eclipse_attitude`, read for Block IIF only.
- **Effect:** in the IIF shadow crossing and in the IIF noon turn, the turn direction is taken from sign(beta + bias) in place of sign(beta).
- **Identity:** at 0 the law is bit-identical to today's. For any value it is bit-identical outside the band (-bias, 0).
- **Source, stated in the card and in the code's comment:** the published JPL correction. The +0.7 deg beta bias in the noon-turn direction decision, and the observation that IIF noon turns reverse for beta in (-0.7, 0), rest on the IGS Workshop 2016 poster by Kuang, Desai and Sibois. The localized midnight wrong turns at beta 0 rest on the IGS Workshop 2018 poster by Sibois and Sibthorpe. Their GPS Solutions 21(2) paper of 2017 was not read.
- **Noon turn in the band:** the ramp starts on the true nominal yaw and runs at the IIF maximum rate in the biased direction until it meets the true nominal yaw again (modulo 360 deg), as the JPL model's formula with the biased sign does.
- **Shadow crossing in the band:** the end values are those of the biased sign (section 5.3).
- **Unit cases:** the five of section 5.3. **Full Debug suite.** Same worktree and build tree.

**Runs** (Release, `gnss_processor_eca1201f.exe`, the run gate at priority 9):
- `_rap_ecb_n153`, `_rap_ecb_n155`: the model arms `_rap_ecm_n15{3,5}` (exclusion off, key on, so the cut is off) with the bias at 0.7 deg; network 6 h in the step-22 windows.
- The 17 fixing starts each, `_rap_agu3_recblx_15{3,5}_<site>`, made as those of the model arm.
- **Identity, bias at 0.7 deg:**
  - day 154 (`_rap_ecb_n154` against `_rap_ecm_n154`, no IIF crossing in the band);
  - one E26 day (`_rap_ecb_n145` against `_rap_eca2_n145`);
  - the model-truth simulator fixture (`_rap_eca_t_modb` against `_rap_eca_t_mod`; G25 at -0.97 and G26 at +2.21 deg, outside the band).

**Bars, by the letter, with the cut off.** k2 and k3 against the control:
- **k2:** the IIF turn's per-epoch post-fit RMS over its held links never above the hour's 95th percentile of the other satellites, for G08 (day 153, beta -0.19 deg) and G27 (day 155, -0.13 deg). The turn's median is reported beside it.
- **k3:** contradicted held minutes per 1,000 held link-epochs on non-shadow links within 5 % of the control on days 153 and 155.
- **The 34 fixing starts against the armed posture** (the model with the cut at 0.65 deg, `_rap_agu3_recxlx_15{3,5}_<site>`), by the measures of k5:
  - pooled settled not worse by more than 0.2 cm;
  - time to 10 cm not later by more than 2 min;
  - epochs with a hold not lower by more than 2 points;
  - each start worse by more than 0.3 cm listed.
- **Beside the bars:** the share of turn epochs above the percentile at -0.97 and -1.81 deg (G27, days 154 and 153), open.

**What follows:**
- If k2 and k3 pass: "ready to arm: the bias at 0.7, the cut off", with the ledger text.
- If k2 misses inside the band: the one-sided cut over (-0.7, 0) is proposed with its measurement, and nothing more is built.

### 6.1 Result (2026-12-01): the bias does not act, because the engine's sun angle is not the true one

**Runs:**
- `_rap_ecb_n153` and `_rap_ecb_n155` (engine `gnss_processor_eca1201f.exe`, sha256[:16] f830e426b7c3bc30; priority 3, the managing session's turn 2): exit 0, 720 of 720 epochs. The log confirms "Block IIF turn direction from sign(beta + 0.70 deg)".
- Under the author's rule of 2026-12-01 14:25, the starts and the identity runs were not run, and the full Debug suite is left to the integration session.

**k2 and k3, by the letter, cut off: FAIL**, with every figure equal to the model arm without the bias:
- **k2:** G08 on day 153 has 66.4 % of its turn epochs above the percentile (median 2.22 mm); G27 on day 155 has 77.5 % (median 2.83 mm).
- **k3:** ratios 1.222 and 1.290.
- **Why equal:** the products of both days are byte-identical to `_rap_ecm_n15{3,5}`. G08's code residuals in its shadow differ by 0.0 mm between the two runs, against up to 261 mm between the model and nominal yaw.

**The cause, measured.** A 6 h single-station PPP run (SCRZ00BOL, day 153, `_rap_ecb_ppp_scrz153`, the same `Antenna` path, the antenna logger at trace) records the engine's own sun angle in G08's crossing: **beta = +0.13 to +0.14 deg** at 05:40 to 05:52.
- The checker that card NTA validated against the engine's beta function (`scripts/attitude_beta_check.py`, SP3 in the true-of-date inertial frame, the Astronomical Almanac Sun, and a velocity-free check from the broadcast elements) gives **-0.19 to -0.20 deg** at the same time, as does this card's own copy (`yaw_geom.py`).
- The engine's value lies outside (-0.7, 0), so the bias never changes a turn.
- The 0.32 deg offset is the documented double precession of the Sun: with `processing.enable_sun_frame_correction` off, as in every lineage, the engine's Sun direction is rotated about the ecliptic pole by 50.3 arcsec per year since J2000 (0.34 deg at 2024-05-08, about 0.37 deg in 2026; `GnssConfig::enableSunFrameCorrection`). It is inherited from RTKLIB and kept off because switching it is a migration.
- Card NTA validated the beta function on given inputs; the run-time Sun it is given carries this rotation.

**What it changes in the reading of sections 3 and 5:**
- The two failing crossings (true beta -0.19 and -0.13 deg) are the two where the engine's sign is wrong: +0.13 deg for G08, and by the same offset about +0.2 deg for G27. There the model takes the positive-beta side of the yaw circle against the true negative sign.
- Every other crossing keeps its sign under the offset (true +0.65, +1.49, -0.97, -1.81 deg) and stays inside the percentile by the median.
- The asymmetry read in section 5.2 as Kuang et al.'s noon-turn bias is explained as well, or better, by the engine's sign error. These three days do not show the IIF satellites following beta + 0.7 at midnight: the model already turned on the positive side at G08 and G27 and failed.
- The cut at 0.65 deg covers the band of wrong engine signs (true |beta| below about 0.3 to 0.4 deg) with a margin, which is why it restored k3. It is applied to the engine's beta.

**Verdict:** not ready to arm. The bias stays at 0 (the code is inert at 0 and changes nothing in this engine even at 0.7).

**Proposed next check (not run, for the managing session's turn):** days 153 and 155, the model arm with the cut off and `processing.enable_sun_frame_correction` true; bars k2 and k3 as registered.
- This key enters the snapshot and station-memory fingerprints (wind-up frame) and moves every satellite's yaw frame by up to 0.37 deg. It is a lineage migration: an adoption would re-run the baseline once, together with other baseline-moving changes.
- If k2 and k3 pass with the true sun angle, the IIF law needs neither the bias nor the cut at these angles.

---

## 7. The Sun frame correction alone (2026-12-01)

**Order.** The managing session, after section 6.1: test the correction alone.
- Four networks: days 153 and 155; the model on, the cut off, `estimation.enable_sun_frame_correction` true; bias 0 and 0.7. Bars k2 and k3 as registered.
- The SCRZ day-153 trace repeat; bar: within 0.02 deg of the independent beta.
- One 2 h day-145 pair: GPS-only field file, the correction off against on.
- Which Sun the simulator's truth used.
- Priority 3; no adoption row and no suite.

**Key name.** The key is `estimation.enable_sun_frame_correction` (`GnssConfigLoad.cpp`).
- Section 6.1 names it under `processing.` in error. The runs use the right section, and the run-start toggle line confirms `sun_frame_fix=on`.
- The fast-lane refusal list (`_tools/fastlane/fl.py`) had the same error for this key and for two wind-up keys; it was corrected.

**Runs.** Engine `gnss_processor_eca1201f.exe` (sha256[:16] f830e426b7c3bc30), one ticket at priority 3, all exit 0:
- `_rap_ecs_n15{3,5}` (correction on, bias 0) and `_rap_ecsb_n15{3,5}` (correction on, bias 0.7): copies of `_rap_ecm_n15{3,5}` with only those keys changed; 720 of 720 epochs.
  - The products of `ecs` and `ecsb` differ, where `ecm` and `ecb` were byte-identical: with the true sun angle, the bias acts.
- `_rap_ecs_ppp_scrz153`: the section 6.1 trace with the correction on.
- `_rap_sfc_{off,on}_n145_2`: `config/golden/golden_field_gps_n145_refound.json`, 2 h, the correction off and on, nothing else changed.

**Tools:**
- `_tools/yaw/s22_k2.py`, with `K2_ARMS=ecs,ecsb,ecm`.
- `_tools/step19.py`, with `S19_OFF=ecs|ecsb` and `S19_CTL=_rap_ecc_n15x`; k3 is its m4 line.
- `_tools/yaw/s23_beta.py`, `s23_pair.py`, `s23_pair_detail.py`; output in `s22/s23_pair.txt`.

### 7.1 The trace repeat

G08's crossing on day 153, 110 epochs from 04:57 to 05:51:
- Engine beta with the correction: -0.21 to -0.17 deg.
- Independent beta at the same epochs (`yaw_geom.py`: CODE SP3, Astronomical Almanac Sun): -0.207 to -0.176 deg.
- Engine minus independent: median +0.002 deg, largest 0.007 deg (the log prints two decimals). **PASS** (bar 0.02 deg).
- The same tool on the section 6.1 trace (correction off) gives +0.316 deg, the offset reported there.

### 7.2 The four networks

Each cell is the turn's median post-fit RMS (mm) / the share of turn epochs above the hour's p95.

| Day | Sat | True beta (deg) | Correction off, bias 0 or 0.7 (`ecm` = `ecb`) | Correction on, bias 0 (`ecs`) | Correction on, bias 0.7 (`ecsb`) |
|---|---|---|---|---|---|
| 153 | G08 | -0.19 | 2.22 / 66.4 % | **0.81 / 1.8 %** | 2.27 / 69.1 % |
| 153 | G27 | -1.81 | 1.09 / 20.9 % | 1.12 / 21.8 % | 1.12 / 21.8 % |
| 155 | G08 | +1.49 | 1.02 / 0.9 % | 0.76 / 2.7 % | 0.74 / 1.8 % |
| 155 | G27 | -0.13 | 2.83 / 77.5 % | **1.11 / 7.2 %** | 2.86 / 78.4 % |
| 153 | k3 ratio | | 1.222 FAIL | **0.996 PASS** | 1.224 FAIL |
| 155 | k3 ratio | | 1.290 FAIL | **1.000 PASS** | 1.289 FAIL |

The hour's 95th percentile is 1.73 to 2.04 mm in every arm.

**k2:**
- **By the letter:** FAIL in all four arms. Every crossing has at least one turn epoch above the percentile; a satellite drawn from the population itself would show about 5 % of its epochs there.
- **By the turn's median, correction on, bias 0:** all four crossings sit inside the percentile. That includes the two low-sun-angle crossings that failed in section 3: 2.22 to 0.81 mm and 2.83 to 1.11 mm.
- **By the turn's median, bias 0.7:** the two low-sun-angle crossings return to the failure of section 3, to within 0.05 mm.

**k3:**
- **Correction on, bias 0: PASS**, with the cut off. Within 5 % of the control on both days: contradicted minutes per 1,000 held link-epochs on non-shadow links, 1.227 against 1.232 and 3.413 against 3.412.
- **Correction on, bias 0.7: FAIL** (1.224, 1.289).

**Reading:**
- The two failures of section 3 came from the engine's wrong sun angle. With the true angle, the IIF law as published (turn direction from sign(beta)) holds at beta -0.19 and -0.13 deg.
- The +0.7 deg bias in the turn direction is contradicted at these two midnight crossings: it turns them on the positive side, and the residual returns to its failing level.
- G27 at -1.81 deg keeps about 21 % of its epochs above the percentile in every arm.
  - The correction does not change its sign, so that residual is not the Sun's.
  - It remains the open point of section 3: "the negative crossings keep about 20 %".
- Untested: a crossing with true beta in (0, 0.65) deg; none occurred on these days.

### 7.3 The day-145 pair (2 h, correction off against on)

| Quantity | On minus off |
|---|---|
| Satellite clocks, each epoch's median removed | median 0.17 mm, p95 0.74 mm, largest 18.4 mm (G29, 01:44 to 01:59) |
| Phase biases L1C / L2W, median removed, whole cycles removed | median 0.40 / 0.53 mm, p95 3.4 / 5.4 mm, largest 73 / 120 mm; the large values at 00:28 to 00:55 on most satellites, and G29 at the end |
| Held integers, frame-free (change minus the satellite's median change at the epoch) | 0 of 44,520 common held link-epochs differ |
| Held share G L1C/L2W | 52.18 % against 52.12 %; 166 held link-epochs only with the correction off, 137 only with it on |
| Wind-up carried (`network_windup_arcs.csv`) | median 0.90 mcyc, largest 4.6 mcyc (0.88 mm on L1; G03, G29, G05); part differing between stations at most 0.001 mcyc |
| ZWD | median 0.13 mm, p95 0.59 mm, largest 16.4 mm; station medians -0.41 to +0.47 mm |
| Median-station post-fit phase RMS | 0.697 against 0.701 mm |
| Built-in user, 3D median by hour | hour 1: 1.098 against 1.098 m (-0.1 mm); hour 2: 0.193 against 0.252 m (+48.9 mm); no fix in either run |

**What moves, by mechanism:**
- **Solar solid tide.**
  - Independent estimate at the 56 stations (IERS 2010 step 1, degree 2): a 0.369 deg rotation of the Sun changes the displacement by up to 0.93 mm, nearly all radial.
  - For scale, the solar displacement itself reaches 95 mm.
- **Attitude.** The nominal yaw of the GPS satellites changes by a median of 0.32 deg (p95 0.68 deg, largest 1.66 deg). The sun angle changes by up to 0.35 deg.
- **Wind-up.** The network's carried wind-up moves by the yaw change / 360 cycle, the same at every station. The part differing between stations is 0.001 mcyc, so the change goes entirely into the satellite phase bias.
- **Satellite antenna offset.**
  - The Block IIF horizontal offset is 394 mm (igs20). A yaw change rotates it, moving the range along a line of sight by at most 0.394 m × yaw change × sin 13.9 deg.
  - That is about 0.5 mm at the median change and 2.8 mm at the largest, and it differs between stations.
  - The Block IIR offsets (about 12 mm) give under 0.1 mm.
- **Eclipse gate.**
  - The shadow boundary moves with the Sun by about 40 s.
  - With the correction, G29 (Block IIR-M) is published at 4 more epochs at its shadow entry.
  - Its datum-free clock moves by up to 18.4 mm over its last 32 epochs, the largest clock change of the pair.

**The ignition path:**
- **The first difference** between the two runs is one borderline ring-fix decision. At 00:28, STJO00CAN G24 is decided with the correction off and refused for persistence with it on. SVTL00RUS G15 and WARK00NZL G27 follow at 00:32 to 00:33.
- **The network.** From there the first-hour holds differ, and so do the products of 00:28 to 00:55 (the phase-bias maxima).
- **The built-in user** (still converging, unfixed) follows:
  - equal to within 0.2 mm until 00:35;
  - then up to 1.1 m apart at 00:40 to 00:45;
  - then +0.17 m at 01:00, +0.05 m at 01:30 and +7 mm at 01:55.
- **Reading:**
  - The hour-2 median (+48.9 mm) is this ignition divergence decaying, not a settled effect of the correction. It is the known pattern of one decision moving a convergence.
  - A user measure needs hours 2 to 6 of the E26 row (users starting after the network has converged).

### 7.4 The simulator

**The simulator never sets the key:**
- `EphemerisProvider` owns a default-constructed `GnssConfig` (`enable_sun_frame_correction_{false}`). Its `Planetary`, `Antenna` and wind-up paths take the flag from that config.
- `GnssConfig` has no setter for the key.
- `SimConfig` has no key for it; it has only `corrections.eclipse_attitude`, applied through `setAttitudeLaws`.
- So the truth of the fixture `runs/simnet60_quiet_col_24h`, and of `fixtures/simnet60_eca_6h40`, carries the double-precessed Sun in its solid tide, attitude, antenna offset, wind-up and shadow boundary.

**Consequence:**
- The simulator reference file keeps the correction off, by exception.
  - Producer, consumers and simulator truth share one Sun convention, as for the wind-up convention.
  - A mismatch would be absorbed by the clocks and phase biases, and would be invisible to the residuals.
- Arming it there needs code (a setter and a `corrections.` key, as for the attitude laws) and a regenerated fixture: a card of its own.

### 7.5 Verdict

- **The bias: 0 goes with the correction.**
  - At 0.7 it fails k2 by the median at both low-sun-angle crossings, and fails k3 on both days.
  - It stays at 0, a parameter with no measured use.
- **The cut at 0.65 deg comes off together with the correction.**
  - With the correction on and the cut off: k3 passes on both days, and k2 sits inside the percentile by the median at all four crossings.
  - The cut stays as long as the correction is off: it covers the band where the engine's sign is wrong near zero.
  - k2 by the letter fails in every arm.
- **The correction is a lineage migration.**
  - It enters the snapshot and station-memory fingerprints.
  - It moves the solid tide (up to 0.9 mm), every satellite's yaw frame (median 0.3 deg), the IIF antenna offset along the line of sight (up to 2.8 mm) and the shadow boundary (about one epoch).
  - On day 145 it leaves the frame-free integers equal, and the products within 0.7 mm (clocks) and 5.4 mm (L2W phase biases) at p95, apart from one ignition path.
  - The user's measure and the baseline belong to the E26 row, run once by the integration session together with other baseline-moving changes.
  - The simulator file keeps it off by exception (section 7.4).
- Nothing armed.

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

## 2026-12-01: the Sun frame correction armed in the GPS-only field files, the Block IIF cut off (item C)

**Order.** The managing session's item C (2026-12-01), on the physical evidence of section 7, under the author's standing arm rule. On `int/2026-12-01`: merge of `ref/eclipse-attitude-2026-12-01` through df42cf3 (`aa0bada`; the bias parameter `processing.eclipse_iif_beta_bias_deg`, default 0, and sections 5 to 7). Mechanical conflicts only: the ledger JSON (the bias row added), the ledger view, the generated configuration dump, and this card's header and appended blocks (both kept). Arming in a commit of its own (`fd07222`):
- **Ledger:** a new row `estimation.enable_sun_frame_correction` (the key had none), RECOMMEND_SCOPED, regime the GPS-only lineage, fingerprinted, with the date, verified by and to do.
- **The IIF cut:** `processing.eclipse_iif_exclude_below_deg` back to 0 (its manifest pin removed).
- **Posture table:** one SCOPED row.
- **Exceptions:** the simulator file (its truth carries the uncorrected Sun) and the GPS + Galileo reference files; the frozen and BeiDou lineages unchanged.
- **Regenerated:** the six GPS-only field files change in exactly these two keys, every other generated file in its header only (`runs_gps/_tools_gsr/out/sfc_lineage_check.txt`).

Merge of card EPC's three identical-output changes through 28dd5ca (`6297999`; 6f20d8c, 901f612, 28dd5ca, with EPC's registration and stage 1 docs). Release engine (`-Target gnss_processor`) `gnss_processor_int1201h.exe`, sha256 31d5c8836755460fb411c040f9ecc92ea74f70618a429cf7ff15f8e156a2ddc1.

**EPC identity** (engine h against engine g, the detector repair row's files, 2 h, the simulator and day 145; `out/epcid_s.txt`, `out/epcid_n145.txt`): products, every trace, the run manifest, the main log and the real-time log identical on both beds. Stdout differs in two ways only: the new posture row listed OFF (the Sun frame key is off in those files) and, on day 145, the GPT3 grid's load line printed once instead of 56 times (change 6f20d8c reads the grid once).

**Block IIF crossings below 0.65 deg on 2026 days 143 to 147:** none. The 15 IIF shadow crossings of G08, G10 and G27 lie at |beta| 5.25 to 12.71 deg (card ECA's step-4 table, `runs_gps/_tools/out/eca_step4.csv`), so taking the cut off changes nothing on these days and the row reads the Sun frame correction alone.

**The row** (days 143 to 147 and the 85 fixing starts on engine h; no simulator network, its file is unchanged; every run exit 0): networks `runs_gps/_rap_sfc_n<doy>_6`, starts `_rap_agu3_rsfcx_<doy>_<site>`. Read against the detector repair row (`_rap_usd_n<doy>_6`, `agu3_rusdx`). Graders `_tools_gsr/sfc_grade.py`, `fix_grade.py`; records `out/sfc_grade.txt`, `out/fix_grade_sfc.json`.

| Day | Held share h3-6, new / repair row | Contradicted minutes, new / repair row | Built-in user hours 3 to 6 (cm), new / repair row |
|---|---|---|---|
| 143 | 87.13 / 87.04 | 0 / 0 | 3.3 2.9 1.6 1.6 / 3.2 3.0 1.6 1.5 |
| 144 | 87.89 / 87.90 | 34 / 34 | 1.5 1.2 1.1 4.2 / 1.3 1.2 1.1 4.3 |
| 145 | 86.74 / 86.76 | 0 / 0 | 3.6 4.1 4.9 3.1 / 3.3 4.2 5.0 3.2 |
| 146 | 87.61 / 87.58 | 0 / 0 | 3.6 2.7 1.9 1.3 / 3.5 2.8 2.0 1.1 |
| 147 | 86.59 / 86.58 | 208 / 208 | 4.9 4.0 2.2 3.8 / 4.7 4.1 2.1 3.7 |

Day 145's built-in user is slower in its first two hours (133.4 and 25.3 cm against 109.8 and 19.4 cm).

**The 85 fixing starts:** settled 3.290 cm against 3.270, minutes to 10 cm 41.5 against 41.5 (84 reach it in both), to 5 cm 63.25 against 62.0 (68 against 67 reach it), epochs with a hold 43.1 % against 42.8 % (after the first hour 64.6 % against 64.2 %); settled by day 2.42, 2.37, 3.02, 4.12, 3.43 cm (repair row 2.44, 2.36, 2.96, 4.21, 3.38). Per start: settled smaller at 52, larger at 31, equal at 2 (median -0.020 cm); minutes to 10 cm earlier at 10, later at 6. Largest changes: ASCG day 143 -2.08 cm, day 147 -0.41, day 145 +0.34 (the one start worse by more than 0.3 cm: float through minute 150 in both runs, its error a few millimetres higher through the float stretch, no different decision).

| SCRZ day | Settled (cm), new / repair row | Minutes to 10 cm | Minutes to 5 cm | Hold share (%) |
|---|---|---|---|---|
| 143 | 5.03 / 5.07 | 71.0 / 71.0 | 147.5 / 147.5 | 17.2 / 16.9 |
| 144 | 8.46 / 8.49 | 123.5 / 123.5 | 141.0 / 141.0 | 15.6 / 15.6 |
| 145 | 8.88 / 8.99 | 119.0 / 119.0 | 147.0 / 147.0 | 16.4 / 16.4 |
| 146 | 5.08 / 5.18 | 41.5 / 41.5 | 149.0 / 149.0 | 39.7 / 39.7 |
| 147 | 3.65 / 3.66 | 75.0 / 74.5 | 128.0 / 128.0 | 22.5 / 22.5 |

**Harm, as defined** (the starts worse on all three of settled, minutes to 10 cm and hold share): none (settled 0.02 cm higher, minutes to 10 cm equal, hold share 0.3 point higher). The row is near neutral, as expected from products that move by under a millimetre at the 95 % point; the reason to adopt is section 7's physical evidence. The key stays armed.

**Suite** (the day's one full Debug suite, after item C's merges, tree `a37480d`; six shards at priority 5): 5,285 cases in 725 suites, 5,191 passed, 94 skipped, 0 failed (`runs_gps/_tools_gsr/out/suite_c/summary.txt`); `gnss_simulator_selftest` 99 of 99. **The reference of the GPS-only field days from 2026-12-01 (later):** `_rap_sfc_n143..n147_6` and the starts `agu3_rsfcx`; the simulator's stays `_rap_usd_s_6` and `_rap_usd_lad_s_6`.
