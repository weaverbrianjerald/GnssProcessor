# PSF2: card PSF continued: the held-link monitor's second round and the settle test before a decision

**STATUS**

- **id:** PSF2
- **topic:** slip
- **status:** open
- **summary:** The continuation of card PSF (its file reached the 60 KB bar). E1's second round (`network.ring_fix.postfit_monitor`, off): the degrees of freedom pooled over the last 10 epochs, and a level shared by a station named a station event. Built `4372e6d`; its six checks read on 2026-12-02: identical when off, ladder and clean simulator clean, GUAM G09 unchanged, day 145's false level-tier release gone. Day 147's MAJU00MHL G30 is still released by the level tier and re-decided one cycle off, so round 2 alone does not fix day 147. Item (a), the settle test before a decision (`network.ring_fix.settle_test`, off), is built and replayed: it holds that wrong re-decision.
- **dates in the text:** 2026-12-02
- **knobs / posture:** `network.ring_fix.postfit_monitor`, `network.ring_fix.settle_test`; both default off, nothing armed.
- **code:** branch `qc/gf-burst-2026-12-01`: `4372e6d` (E1 round 2); the settle test after it.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_e1b_*` (E1 round 2's checks); scripts and outputs `D:/GnssProcessorSupport/gates/gf_burst/e12/` (`cs_replay11.py`, `cs_replay12.py`, `grade_e1b.py`).
- **source:** the managing session's rulings of 2026-12-02 (`local_b007c645`) after card PSF's day-147 diagnosis; the author's words of 2026-12-01 (a test for new stations and real time; a robust statistical method).

**Outcome.** E1's second round steadies the critical value by pooling the degrees of freedom over 10 epochs. The count is derived: it is the smallest pool for which the per-epoch tail probability moves by at most a factor 2 on 95 % of epochs. Round 2 also names a level shared by a station's links as a station event. Its six checks are clean on the simulator and the ladder, and day 145's false release is gone. On day 147, MAJU00MHL G30 is still released by the level tier and re-decided one cycle off. MAJU was never named a station event: its disturbance is not a level common to its links. The settle test before a decision holds that re-decision in replay. Its build and checks follow.

> Results are appended TO THIS FILE, below the text, under dated headings. Card PSF (`PSF-POSTFIT-SLIP-FLAG.md`)
> holds the item's design, the replays of 2026-12-01 and E1's and E2's first rounds.

---

## 2026-12-02: E1's second round: built and its six checks read

**The rulings.** (c): one epoch's estimate of the degrees of freedom made the held tiers' critical value jump between
12 and 104 MAD. The same run's recent epochs are pooled to estimate that one parameter. The number pooled is derived,
and the single-epoch estimate stands until the pool fills. (d): a level shared by a station's other held links is the
station's; it is tested in the same form and named a station event, and the link test runs on the level less the
station's common part.

**Replay before the build** (`cs_replay11.py`, the reference row's traces).
- *The derived pool.* N is the smallest number of epochs for which |log c_t - log c_(t-1)| stays at or under
  log(2) / nu on 95 % of epochs; the per-epoch tail probability, proportional to c^-nu, then moves by at most a factor
  2 from one epoch to the next. Result: N = 10 on all five field days, for both tiers (95th percentile 0.14 to 0.17
  against targets of 0.17 to 0.19).
- The critical value's 5 to 95 % range narrows from about 9 to 37 MAD at N = 1 to about 13 to 37 MAD.
- On the simulator's light tail (nu about 20, target about 0.04) the target is not reached by 30 epochs; N = 10 cuts its
  jumps from 0.83 to 0.15.
- E2's float estimator shows the same jumpiness; N = 10 meets its target on the field (0.12 to 0.13 against 0.15 to
  0.16) and lowers its rate to 1.0e-4 (simulator) and 0.3 to 0.5e-4 (days 146, 147). That is for E2's second round.
- *The station event.* Removing the station's common part only when the station is named gives 0 level trips on every
  bed; removing it always gives 1 on day 147. The "only when named" form is built.
- With the pooled tail, the replay showed both false level-tier releases of the first round gone (GUAM00GUM G06 on day
  145, MAJU00MHL G30 on day 147).

**Built** (`4372e6d`).
- `network/qc/CrossSectionTest`: `crossSectionTailPooled`, with `kCrossSectionPoolEpochs` = 10.
- The held monitor: four pools (single epoch, level, level less the station's part, station medians), the station test
  (stations with at least 4 held links with a full level), and a counter and the named stations at run end.
- With pooling, the cold regime (t(3) with the fixed rule beside it) lasts until 100 values are pooled: the first epoch
  on a full network, about 10 epochs on a network of 10 held links.
- Unit suites pass (197 cases), among them the station event's case and the pooled tail's case.

**Checks.** Engine `gnss_processor_psf1201h.exe`, sha256 f2e60ccb1c71650618a84d4af3a0e5969e7091d2c69f1bcac1909dd8b011ef15.
Six runs at priority 3, one per ticket, every run exit 0 with every epoch emitted. Grader `grade_e1b.py`, output
`grade_e1b.txt`; the ladder uses the slip-aware grader.

| check | result |
|---|---|
| identity, key off (2 h simulator, `int1201h` against `psf1201h`) | RESULT IDENTICAL |
| ladder 6 h, key on, against `_rap_usd_lad_s_6` | 0 wrong held link-epochs in both; every slip flagged at its epoch; 0 monitor trips |
| clean simulator 2 h | 43,270 right, 0 WRONG; 0 trips; 6 epochs on the cold tail |
| day 146 00:00 to 03:30 | identical to the control in GUAM00GUM G09 and in the monitor's releases (4, all by the sign); 0 E1 trips |
| day 145 6 h | 0 E1 trips (the first round's false GUAM00GUM G06 level release is gone) and 0 fallback trips; the sign's 9 releases as in the control; the fixed rule's 4 not made; held share 86.55 / 86.72 (control 86.53 / 86.72) |
| day 147 6 h | E1's trips: single epoch MAJU00MHL G01 at 03:22 (the control's fixed rule releases it at 03:24), level MAJU00MHL G30 at 03:56 (the control's fixed rule at 03:59). G30 is decided again at 04:10:30 on -38/-78, released by the sign at 04:44:30, and decided again on -39/-79 at 04:59. Station events: 10 epochs, all at GUAM00GUM; MAJU00MHL is never named. Held share 86.65 / 86.64 (control 86.58 / 86.56; first round 86.62 / 86.60) |

**Reading.**
- Round 2 does what (c) was for: day 145's false release is gone, and the critical value is steady.
- Day 147's MAJU00MHL G30 is not a station event. MAJU's disturbance (a fast wet-delay change, by the diagnosis) does
  not leave a level common to its links: its links' residuals depend on elevation, and its other links meet it through
  the sign release instead (G17, G07, G19 and G04 released by the sign between 03:36 and 03:53, all back on the same
  integers or not re-held; the control shows the same).
- The level tier releases G30 within 4 minutes of the fixed rule. The harm is the wrong re-decision 15 minutes later,
  which the reference escaped only by its timing (card PSF's diagnosis). That is what item (a) targets.
- The replay's prediction of no G30 trip did not hold in the engine. The replay approximates the station's common part
  by a median that includes the link, and reads held links from the trace's states; the engine's level crossed its
  critical value for 7 epochs.
