# ECA2: the eclipse attitude model at a low sun angle (card ECA step 22, 2026 days 153 to 155)

**STATUS**

- **id:** ECA2
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card ECA ([ECA_eclipse_attitude_2026-12-01.md](ECA_eclipse_attitude_2026-12-01.md), at the 60 KB bar), for its step 22. Step 22 was registered there in section 8, with bars k1 to k5, before any download or run. The author approved the download of 2026 days 153 to 155 in this session's chat. On these days the Block IIF satellites G08 and G27 cross the Earth shadow at sun angles from -1.8 to +1.5 deg, where the model's yaw departs from the nominal by up to 76 deg (206 mm station-dependent). Three arms per day: control (exclusion on), model, nominal yaw.
- **dates in the text:** 2026-12-01
- **knobs / posture:** `processing.enable_eclipse_attitude` (card ECA); nothing armed here.
- **code:** branch `ref/eclipse-attitude-2026-12-01`, engine `gnss_processor_eca1201d.exe` (sha256[:16] 964ae821e855a466).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/` (`_rap_ec{c,m,n}_n<doy>`, `_rap_agu3_rec{c,m,n}l{x,f}_<doy>_<site>`); tools in `runs_gps/_tools/yaw/` (`dl/`, `s22/`, `s22_make.py`, `s22_geom.py`, `driver_s22.py`).
- **source:** the managing session's round-6 order (step 22). The author's word relayed there: "Yes, download". His answer in this session's chat to the question naming the files, the source and the size: "Yes, download".

**Outcome.** Registered; data fetched; runs pending.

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
