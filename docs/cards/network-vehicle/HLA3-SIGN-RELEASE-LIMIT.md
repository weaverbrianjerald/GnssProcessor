# HLA3: the sign release's decision-fraction limit on the no-cap GPS-only lineage (continuation of card HLA2)

**STATUS**

- **id:** HLA3
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card [HLA2](HLA2-SIGN-RELEASE-GPS-ONLY.md) at the 60 KB bar. The sign release 2026-12-02: the contradicted-minutes grader corrected (a missing W statistic is "not judged", reported apart); the night's reference rows unchanged, item E1's day 147 240 contradicted plus 54 not judged instead of 293. To do (2026-12-02): a second witness for a hold whose only evidence is the run's later decision (not built). Later the same morning: evidence (ii) needs the later decision to stand itself, 30 minutes as a chord; MAJU00MHL G01 day 147 no longer counts (reference 208 becomes 30). Afternoon: the release's scale diagnosed from runs on disk (0 releases on the simulator, 50 on the five field days at 6 h, 289 at 24 h; the scale rests on the number of other links and assumes a normal tail where the cross-section's nu is about 4); tc5B's lost share comes from a re-host at 00:58:30, not from the bars (to do); a same-epoch cross-section test proposed with numbers from the replay, not armed. Evening: the stall of tc5B is the held graph split into two satellite groups (13 against 17) whose relative narrow-lane frame rests on one to six stations; it needs three bands (absent from all twelve two-band reference runs); section 4's single step at 00:58:30 corrected. Night: GUAM00GUM on day 146 is a weak station whatever the bands (the two-band run holds G09 one cycle off for 34 minutes, released by sign and decided again); in the one window where the two-band run is clean (minutes 236 to 272) the control gl5wd holds a one-cycle split at GUAM where the cascade arm and two bands agree, carried by GUAM's free band-5 float ambiguities.
  reaches only holds decided at a fraction of `network.ring_fix.sign_release_min_frac` or more. On the GPS-only
  lineage without the decision cap the contradicted GUAM00GUM G09 of 2026 day 146 is decided at 0.098 and the release
  at 0.10 no longer reaches it. By the author's word of 2026-12-01 a fraction constant is no candidate: limit 0.00
  alone was graded. It meets b1, b2, b3 and b6 (the 85 starts 3.135 cm against 3.32) and misses b4 (KRGG00ATF G23,
  toward the supported integer) and b5 (-0.56 and -0.53 point on two days). No fraction limit separates needed from
  unneeded releases; a design in the approved receiver-class form is written. Armed with no limit in the GPS-only
  lineage by the author's "Yes, arm it" (`7b65268`); the armed lineage reproduces the limit-0.00 row identically.
- **dates in the text:** 2026-12-01 (registration; the order changed by the author's word; results; design; armed)
- **knobs / posture:** `network.ring_fix.sign_release` true with `network.ring_fix.sign_release_min_frac` 0.00 (0.05
  run before the author's word, not a candidate; 0.08 withdrawn unrun), on the GPS-only lineage files of
  `int/2026-12-01` at `cb83433` (`golden_sim_gps_refound`, `golden_field_gps_n143..n147_refound`: no cap,
  `network.datum_change_mark_scope` clock, `network.closed_loop.datum_change_keep_holds` true). Since `7b65268` the
  release with limit 0 is armed in the GPS-only lineage (ledger RECOMMEND_ON; documented exception in the GPS +
  Galileo reference files).
- **code:** branch `int/2026-12-01` (worktree `D:/GnssProcessorSupport/worktrees/int1201`), engine
  `gnss_processor_int1201b.exe` (sha256[:16] e92e4c17e43de89b).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gsr_l{05,00}_*`, plants `_rap_gsr_lp<code>_l{10,05,00}_s_6`,
  users `_rap_gsr_l00ul_s_*`, `_rap_agu3_rgsrl00{x,f}_*`; tools and outputs in `runs_gps/_tools_gsr/`.
- **source:** the managing session (`local_b007c645`), round-6 order of 2026-12-01, part B.

**Outcome.** The limit 0.10 was set on the contradicted holds of 2024 days 129, 130 and 132 and held on 2026 days 143
to 147 only with the decision cap. By the author's word of 2026-12-01 no fraction constant is a candidate, and limit
0.00 alone was graded on the no-cap lineage: 0 wrong on the simulator, every plant released no later than at 0.10, 266
contradicted minutes against 572 with GUAM00GUM G09 released, and the 85 user starts better than the baseline (3.135
against 3.32 cm); it misses the frame bar on one link and the held-share bar by 0.06 point. Reading 4: no decision
fraction separates needed from unneeded releases; the sign's own size does. Design for a receiver-class scale written.
The author armed the release with no limit in the GPS-only lineage ("Yes, arm it"); the armed lineage reproduces the
limit-0.00 row identically, which is its baseline.

---

## 2026-12-01: the limit on the no-cap lineage, registered before any run (round-6 order, part B)

### B1. Why the limit is 0.10 and not 0 (from the earlier arms of cards HLA and HLA2)

The limit was read off the contradicted holds themselves: card HLA's order A2 found that all seven holds the phase
contradicts on 2024 days 129, 130 and 132 were decided at a fraction of 0.10 or more (the lowest at 0.101), against
36.7 % of the 4,730 other decisions, an in-sample value its specification names as such. Emulated, a release at every
opening (form a) gave 40 to 50 releases per 6 h and lost 6,961 to 21,087 held link-epochs, against 25 to 30 releases
and 4,316 to 11,825 at the limit (form c), both reaching six of the seven. Measured on the GPS-only base (card HLA2),
limit 0 released 28, 24 and 23 holds by the sign on days 129, 130 and 132 against 13, 8 and 17 at 0.10, lost 1.93,
0.89 and 1.63 % of held link-epochs against 0.91, 0.97 and 0.99 %, moved the built-in user up to +6.9 mm and the held
share down to -2.52 points; it cut the contradicted minutes further (0.28 of the control against 0.64). On 2026 days
143 to 147 under E26, limit 0 made 49 sign releases against 21, 29 of them followed by a decision on the same
integers (11 at 0.10), lost up to 0.57 % of held link-epochs on a day against 0.27 %, and left 266 contradicted minutes
against 300: the same holds were caught (KRGG00ATF G23 is never held wrong at limit 0), and the built-in user's day-146
miss was larger (+7.0 against +5.9 mm). The planted simulators did not decide between the two: seven of eight plants are
released by the 30 mm residual monitor within 2 minutes at any limit, and the eighth (plant D, decided at 0.029, first
holds of a satellite) is released by the sign at limit 0 after 33.5 minutes, too late to stop its spread to 14 other
satellites (truth 8,229 wrong link-epochs against 7,712 with the keys off), and is out of reach at 0.10. So 0.10 halved
the releases that turned out not to be needed and the held link-epochs they cost, at no loss of a contradicted hold the
runs reached; the cap made it hold, as the sum run of card HLA2 shows (GUAM00GUM G09 at 0.102 with the cap of 12, 0.098
without it).

### B2. Arms

On the lineage files of `cb83433` (no cap, the two pivot-change keys), engine `int1201b`, 6 h, 4 threads, through the
run gate (`_tools_gsr/make_lim_arms.py`, each arm checked key by key against its base):
- networks at limits 0.05 and 0.00: `_rap_gsr_l{05,00}_s_6` and `_rap_gsr_l{05,00}_n{143..147}_6`, the lineage file plus
  only `network.ring_fix.sign_release` true and `sign_release_min_frac`. Limit 0.08 only if 0.05 fails a network bar;
- the limit 0.10 on this lineage is the sum run of card HLA2 (`_rap_gsr_sum_*`, the same keys on engine `int1201`, which
  differs from `int1201b` in the posture table's two rows only; checked by part A's identity runs, card DHH);
- the eight planted simulators of card HLA2 (item 9's `plw`, `ple`; item 5's plants A to F), each its one plant event
  copied from the earlier arm, at 0.10, 0.05 and 0.00: `_rap_gsr_lp<code>_l{10,05,00}_s_6`;
- then, for each limit that passes b1 to b5, the E26 starts: the simulator start (`_rap_gsr_l<lim>ul_s_{x,f}`) and the
  85 field starts with their never-fixing twins (`_rap_agu3_rgsrl<lim>{x,f}_<doy>_<site>`), as for the sum run.

Baseline: card GOR2's no-cap arms `_rap_e26c0_n<doy>` (whose field traces equal the lineage with the two keys: card
HLA2's attribution arms), the simulator `_rap_gps1_s_6` (part A), users `_rap_agu3_re26c0l{x,f}_*`.

### B3. Bars (the managing session's, registered as written)

- **b1 simulator:** 0 wrong held link-epochs, 0 wrong decisions, and no release of a hold that the truth says is right
  (the count of releases reported).
- **b2 the planted-error simulators:** each planted wrong hold released no later than at 0.10.
- **b3 field:** contradicted minutes pooled over the five days below 572 (`contra.py` against the day's third run
  `_rap_gsr_e_s15_n<doy>_6`, as for the sum), and GUAM00GUM G09 of day 146 released.
- **b4 field:** GPS integers free of frames against the baseline (`manager_integer_frames2.py`, self-test each), 0
  different outside the links the release touched and the links that follow from them. Both sets are listed: touched =
  the links released by the sign; following = links of the same station or the same satellite whose first different
  epoch is at or after a release of a touched link.
- **b5:** held share of hours 3 to 6, no day lower than the baseline by more than 0.5 point.
- **b6 the 85 fixing starts** against `agu3_re26c0lx`: pooled settled not above 3.32 cm, to 10 cm not above 41.5 min,
  epochs with a hold not below 39.2 %; day 146 settled median not above 4.47 cm and its hold share not below 22.2 %;
  hold-check flags not above 29.
- No bar on the built-in user (it fixes too rarely to be graded); its hourly medians are reported only.

### B4. Reading for the limit itself (no build)

For every release by the sign in the limit-0.00 arms on the five days: did the link come back on the same integers
free of frames (the release was not needed; the engine's `sign_physical` event, which follows the released integers
through the chain's re-expressions, and the frame tool where the link is decided again without it) or on different
ones (the hold was wrong), or not at all within the run? Table by decision fraction (bins of 0.025) and by the
fraction over its stated sigma at the decision. One closing line: does any fixed limit separate the two, and would a
quantity in the decision's own scale do better.

## 2026-12-01: the order changed by the author's word before the limit-0.00 users; arms withdrawn

The managing session relays the author's words of 2026-12-01 on this card: "The 0.10 cycle limit is exactly the
non-data-driven ad-hoc type of fix I don't like, so good choice to leave it off!" By them no arm with a fraction
constant is a candidate: the 0.05 and 0.08 arms are dropped, the limit 0.00 arm alone is graded on bars b1 to b6 as
registered, with reading 4; if it misses a bar no number is tuned, and a design section in the decision's own scale
follows, with no build. At the change the 0.05 networks and plants had run (they are reported below as run, not as a
candidate); the eight 0.08 tickets were withdrawn from the run gate before any started (the arm folders
`_rap_gsr_l08_*` hold an `arm.json` only). The users were run for limit 0.00 only.

## 2026-12-01: results (engine `int1201b`, 6 h, 4 threads; every run exit 0)

Readers: `runs_gps/_tools_gsr/lim_grade.py` (`out/lim_nets.txt`, `out/lim_plants.txt`, `out/lim_reading4.txt`,
`out/lim_reading4b.txt`), `l00_users.py` on the E26 grader's outputs (`out/l00_users.txt`, `out/e26u_l00/`), the
offline replay of the window monitor (`gates/day_program_2026-11-19/packages/held-resume-release/plant/window_replay.py`,
`out/wrep/`).

| Bar | Limit 0.00 | (0.05, run before the change, not a candidate) |
|---|---|---|
| b1 simulator: wrong held link-epochs, wrong decisions; releases of holds the truth calls right | 0, 0; 0 releases (216,000 right) | 0, 0; 0 |
| b2 plants released no later than at 0.10 | met: plw, ple, A, B, C, E, F by the residual monitor at 2.0 min at every limit; D by the sign at 02:09:30 (33.5 min), never at 0.10 (truth 8,232 wrong against 7,635 at 0.10: the spread is not undone, as in card HLA2) | met for seven; D not released, as at 0.10 |
| b3 contradicted minutes pooled (bar below 572); GUAM00GUM G09 day 146 released | 266, released 01:39: met | 266, released 01:39 |
| b4 integers free of frames against `_rap_e26c0_n14x`: 0 different outside touched and following | NOT MET: day 144 KRGG00ATF G23, 203 link-epochs from 04:18:30, outside both sets; day 146 GUAM00GUM G09 397 (touched), G19 20 and G06 1 not attributable (following); other days 0 | NOT MET (the same KRGG00ATF G23) |
| b5 held share hours 3 to 6, mean change per day (bar not below -0.5) | 143 -0.56, 144 -0.33, 145 -0.22, 146 +1.04, 147 -0.53: NOT MET (days 143 and 147) | -0.47, -0.25, -0.07, +1.11, -0.42 |
| b6 85 fixing starts against `agu3_re26c0lx` | met: settled 3.135 cm (bar 3.32), to 10 cm 40.5 min (41.5), epochs with a hold 42.8 % (39.2), day 146 settled 4.19 cm (4.47) and hold share 45.3 % (22.2), hold-check flags 2 (29) | not run |

The b4 miss: at limit 0.00 (and 0.05) the run never takes the contradicted decision of KRGG00ATF G23 (37, 3) at 03:40
that the baseline and the 0.10 arm take; it decides the link first at 04:18 on (36, 2), the integers the 0.10 arm
reaches after its release at 04:14 (`network_events.csv`). The earlier releases of the day (URUM00CHN G19 01:13,
CPVG00CPV G15 01:46) change the solution before 03:40; neither shares a station or a satellite with the link, so the
registered sets do not contain it. A difference toward the integer the phase supports, outside the sets as written.

Readings without a bar. The 85 starts per day (cm, 143 to 147): 2.65 2.38 2.94 4.19 3.31 (baseline 2.59 2.40 2.94
4.17 3.35); to 5 cm 59.0 min (63 reached; baseline 61.0, 64); paired against the baseline settled smaller in 45, larger
in 36, equal 4 (median -0.005 cm; largest KOKB00USA day 146 -4.86, BAKE00CAN day 146 -3.99, ASCG00SHN day 144 +4.59,
SCRZ00BOL day 143 +6.39). Hold check: 55,262 held, 2 flags (POHN00FSM day 146, G07-G19, the kind card HLA2 item 3
judged not wrong by the truth position). Built-in user hours 1 to 6 (cm): 143 134.3 10.2 3.3 3.0 1.6 1.5; 144 110.3
5.1 1.4 1.3 1.1 4.2; 145 109.8 19.4 3.2 4.2 5.0 3.2; 146 217.4 83.2 3.5 3.1 1.9 1.3; 147 123.7 44.9 4.7 4.1 2.1 3.8;
simulator 88.2 14.5 12.7 4.2 3.0 2.5. Sign releases per day at 0.00: 13, 7, 8, 10, 12 (at 0.10 on this lineage 4, 3, 3,
5, 6).

### Reading 4: every sign release of the limit-0.00 arms (`out/lim_reading4b.csv`)

The outcome is read from the engine's own records: the next decision on the link carries `after_sign=same` (the
released integers, followed through the chain's re-expressions) or `other`; a release whose 60-minute bar plus
persistence outlasts the run is marked censored.

| Decision fraction (bin start) | same | other | not decided again | of which censored |
|---|---|---|---|---|
| 0.000 | 5 | 0 | 1 | 0 |
| 0.025 | 4 | 0 | 5 | 2 |
| 0.050 | 9 | 0 | 4 | 2 |
| 0.075 | 0 | 1 (GUAM00GUM G09, 0.098) | 1 | 0 |
| 0.100 | 3 | 0 | 1 | 0 |
| 0.125 | 3 | 0 | 4 | 3 |
| 0.150 | 2 | 1 (MAJU00MHL G06, 0.163) | 2 | 0 |
| 0.175 | 3 | 0 | 1 | 1 |
| all | 29 | 2 | 19 | 8 |

| Fraction over its stated sigma | same | other | not decided again |
|---|---|---|---|
| below 0.25 | 4 | 0 | 3 |
| 0.25 to 0.5 | 7 | 0 | 5 |
| 0.5 to 0.75 | 2 | 1 (0.71) | 3 |
| 0.75 to 1.0 | 5 | 0 | 1 |
| 1.0 to 1.5 | 9 | 0 | 3 |
| 1.5 to 2.0 | 2 | 1 (1.73) | 1 |
| 2.0 and above | 0 | 0 | 3 |

A limit at 0.08 keeps both releases on other integers and 11 of the 29 on the same; at 0.10 it loses GUAM00GUM G09
and keeps the same 11. The sign's own size at the episode's opening sorts better: |z| (elevation-band scale) 8.6 and
14.1 for the two on other integers against a median of 6.0 for the 29 (4 of 29 at 8 or more); |mean| 2.27 and 4.51 mm
against a median of 0.76 mm (2 of 29 at 2.2 mm or more: COCO00AUS G17 3.36 and MAJU00MHL G07 3.39 mm, misfits that
come back on the same integers, the URUM00CHN G19 kind of card HLA2). Also read: KRGG00ATF G23 of day 144, the third
contradicted hold of the list, is never taken at limit 0.00 (above).

**The closing line asked for.** No fixed limit on the decision fraction separates the releases that were needed from
those that were not (the two needed sit at 0.098 and 0.163, among same-integer releases from 0.004 to 0.199), and the
fraction over its stated sigma does no better (0.71 and 1.73 among 0.03 to 1.78); the quantity that separates is the
sign's own departure in the data's scale, not the decision's tie, which is the design below.

## 2026-12-01: design, no build: the release in the form approved on 2026-11-19

Limit 0.00 misses b4 (one link, toward the supported integer) and b5 (by 0.06 and 0.03 point on two days); by the
changed order no number is tuned. The question: which recorded quantity separates the releases that were right from
those that were wrong, in the form the author approved on 2026-11-19 for the held-link test (card THI, the window
monitor of card NRF section 132): a statistic divided by a robust scale taken from OTHER links of the receiver class,
a stated false-trip rate, no fixed floor, the scale frozen during an episode.

What the recorded data show.
1. **The decision's tie does not separate** (reading 4): neither the fraction nor the fraction over its sigma.
2. **The ionosphere-free residual does not carry the narrow-lane error.** The approved receiver-class CUSUM, replayed
   offline on the five limit-0.00 arms' own `network_ring_fix.csv` (station class trip 95, network receiver class 105,
   the 2026-11-19 thresholds), opens its scaled forms on 3 links over days 143 to 146 (COCO00AUS G17, DARW00AUS G07,
   CEBR00ESP G15), none of them GUAM00GUM G09; on day 147 it opens them on MAJU00MHL G06, G01, G14, G07, G22, G30 and SEYG00SYC G19. It sees a station whose links all misfit
   (MAJU00MHL) and misses an isolated narrow-lane cycle at a station of few links.
3. **The narrow-lane projection b of the two post-fit phase rows carries it**, and its size sorts the outcomes better
   than any tie measure (reading 4: |z| and |mean| above). The present trigger already uses b, but scaled by the other
   links of the satellite's elevation band, at a fixed |z| above 5 for 20 epochs, with no stated false-trip rate: on
   these five days it made 48 releases that were not followed by other integers in 8,202 held link-hours (5.9 per
   1,000; 29 of them came back on the same integers, 3.5 per 1,000).
4. **The per-epoch b is not in the traces.** `network_ring_fix.csv` records the ionosphere-free residual only; b, its
   mean and its scale are written once, at an episode's opening (`sign_open`). A scale by receiver class therefore
   cannot be computed from the recorded data.

The design (for the managing session's word; nothing built):
- **Statistic:** the trailing 30-minute mean of b on the held link (48 of 60 rows), as now.
- **Scale:** 1.4826 times the median |mean of b| over the trailing hour of the OTHER held links of the same class, two
  choices as in the window monitor: the station class (the other links of the receiver) and the network receiver
  class (the receiver type when 3 or more stations share it); 3 other links at least, no floor; the scale held at its
  value from the episode's opening until the episode closes.
- **Threshold:** from a stated false-trip rate, not a fixed |z|: the trip level is the quantile of the statistic, as a
  CUSUM of the scaled mean in the window monitor's form, that gives the stated rate (for example 1 per 1,000 held
  link-hours) on holds known right: the simulator's clean holds (the present trigger opens nothing there) and the field
  holds the frame-free comparison shows unchanged across arms. No decision-fraction limit.
- **Event at both edges** (standing invariant 7): the opening and the release as events with the statistic, the scale
  and its class; the 60-minute bar and the physical mark as now.
- **First step, measure only:** b, its mean and both class scales per held link per epoch in the window monitor's
  trace (`network_ring_fix_window.csv`), default off and byte-identical when off; then the calibration of the rate on
  the clean simulator and the five days, and the 50 releases of reading 4 re-read under it (bar: both releases on
  other integers caught, and fewer same-integer releases than the present 29). A build of any of this waits for the
  managing session's word.

## 2026-12-01: armed with no limit in the GPS-only lineage (task A4, the author's word)

The managing session put the question to the author with both missed bars (b4, b5), the 29 of 50 releases that came
back on the same integers and the two starts that are worse; his answer (2026-12-01): "Yes, arm it". Earlier that
day, on the fraction limit: "The 0.10 cycle limit is exactly the non-data-driven ad-hoc type of fix I don't like, so
good choice to leave it off!"

On `int/2026-12-01`, commit `7b65268`. No merge was needed: the release's sources are on the branch (`3159283`, the
sign release, keys off by default). Ledger: `network.ring_fix.sign_release` RECOMMEND_ON, regime the ring fix, armed
when on with `network.ring_fix.sign_release_min_frac` 0 (no limit), with the author's words, verified by (this card's
row `_rap_gsr_l00_*`, the starts `agu3_rgsrl00{x,f}` and the managing session's re-computation: simulator 216,000
right and 0 wrong; the 85 fixing starts 3.14 cm, 40.5 min, hold share 42.8 % against 3.32 cm, 41.5 min, 39.2 %;
held share of hours 3 to 6 lower by 0.56 and 0.52 point on days 143 and 147; bars b4 and b5 missed by the letter and
accepted by him) and to do (card PSF's scaled test replaces the release's opening rule and the fraction parameter is
removed with it; the GPS + Galileo reference files at their resumption with their own E26 measurement). One ON row
in the posture table. Manifest: both keys pinned in the two GPS-only entries (the five day files follow); the
documented exception in `golden_field_refound` and `golden_sim_refound`; the frozen and BeiDou lineages run the ring
fix off and are outside the regime. Regenerated: the seven GPS-only files change in exactly the two keys, every other
generated file in its header only (`runs_gps/_tools_gsr/out/a4_lineage_check.txt`). Loader defaults unchanged.

Checks on the resulting tree (it carries the posture rows of the earlier arming and the measure-only trace of
`56fff3b`): `make_golden_config.py --verify` and `docs_record.py verify` PASS; the FULL Debug suite in six shards,
5,251 cases in 721 suites, 5,157 passed, 94 skipped, 0 failed (`out/suite_a4/summary.txt`). Release engine
`gnss_processor_int1201d.exe`, sha256 38fd02c6f8e0e0d4cc6c6396e21e8c7fbcfec34674f99db5f6122e87ed3b583a.

**Identity of the armed lineage** (the regenerated files with nothing set, engine `int1201d`, 6 h, 4 threads, through
the run gate; `out/a4id_gps2_s_6.txt`, `out/a4id_gps2_n146.txt`): `_rap_gps2_s_6` against `_rap_gsr_l00_s_6` and
`_rap_gps2_n146` against `_rap_gsr_l00_n146_6` (engine `int1201b`): products, every trace, the run manifest and the
main log identical; stdout differs in one line, the posture tally (ON tier 26/26 against 23/23: the three rows of the
pivot-change keys and the release, now ON). **The lineage's baseline from 2026-12-01:** the networks
`_rap_gsr_l00_{s,n143..n147}_6` and the starts `agu3_rgsrl00{x,f}` (with `_rap_gsr_l00ul_s_{x,f}`).

## 2026-12-02: the contradicted-minutes rule corrected (a missing W statistic is "not judged")

**Defect** (found by the rehost-frame session on item E1's day 147; its note `D:/GnssProcessorSupport/gates/gf_burst/e12/e1_day147_diagnosis.md`). The grader `runs_gps/_tools_gsr/contra.py` (the rule of card HLA2, evidence (i)) counted a hold as contradicted when R carries the sign (largest |z| above 5) and W is flat (largest |z| below 3). It also counted it when W's statistic was missing, because W held the link for under 24 minutes and had no 30-minute mean (`np.isnan(zw) or zw < 3`). A missing statistic judges nothing.

**Fix** (the tool only; no engine change, no run).
- **Rule.** One function, `contra.judge(zr, zw)`, returns "contradicted", "not judged" (W's statistic missing) or nothing. A hold whose only evidence is "not judged" is reported in a column of its own, neither contradicted nor clean; evidence (ii), the run's own later decision on other integers, is unchanged.
- **Self-test** (`py -3.14 -B contra.py --selftest`, PASS) on a small made-up case:

  | R's largest \|z\| | W's largest \|z\| | Result |
  |---|---|---|
  | 6 | 1 (present and flat) | contradicted |
  | 6 | 4 (present and strong) | nothing |
  | 6 | missing | not judged |
  | 4 | missing, or 1 | nothing |

- **Files.** The tool before the fix is kept as `out/contra_before_notjudged.py`.

**Re-count** (`runs_gps/_tools_gsr/recount_contra.py`, output `out/recount_contra.txt`; each run against the day's third run `_rap_gsr_e_s15_n<doy>_6`):

| Run | Day 143 | Day 144 | Day 145 | Day 146 | Day 147 |
|---|---|---|---|---|---|
| `_rap_usd_n<doy>_6` | 0 | 34 | 0 | 0 | 208 |
| `_rap_sfc_n<doy>_6` (the night's reference) | 0 | 34 | 0 | 0 | 208 |
| `_rap_e1_n<doy>_6` (item E1) | 0 | 34 | 0 | 0 | 240, plus 54 not judged |

Contradicted minutes; "not judged" minutes are 0 everywhere except E1's day 147.

- **The reference rows do not change** (0, 34, 0, 0, 208).
- **E1's day 147 changes from 293 to 240 contradicted minutes, plus 54 not judged.** The not-judged hold is MAJU00MHL G14, 05:06 to 05:59, on the integers the reference holds without contradiction. E1's real extra minutes against the reference are those of MAJU00MHL G30 (04:10 to 04:43, 34 min; MAJU00MHL G01 counts 176 against 178).
- **Day 146's frame tool self-test fails in every run, before tonight too** (`_rap_e26c0_n146`, `_rap_gpsall_n146_6`): the planted change is reported at 180 of 190 epochs and not at 10. The day's counts are 0 in all three rows.

## 2026-12-02 (morning): to do, a second witness for a hold whose only evidence is a later decision (not built)

The settle-test rows of card GOR3 (rows A and B, 2026 day 147) show a gap in the rule. MAJU00MHL G01 is held on -48 / -98 from 00:26 to 03:24 in the reference and in both rows. The reference decides the link again at 03:38 on -47 / -97, and that later decision is evidence (ii) of `contra.py`; with it the 176 minutes count as contradicted. The settle test refuses that re-decision, so the run has no later decision, and the same wrong hold is no longer counted (row A: 30 contradicted minutes against 208). A hold whose contradiction rests only on the run's own later decision can therefore leave the count when a change delays or refuses that decision. **To do:** the grader takes a second witness for such a hold that does not depend on the run's later decision. Candidates: the third run's integers over the hold's span, free of frames (evidence (i) without the flat-sign condition), or the hold's own post-fit sign with the release's statistic. Not built; the row tables report the case in words meanwhile.

## 2026-12-02 (morning, later): the contradiction rule corrected, a later decision must stand itself (built in the tool)

**Rule.** Evidence (ii) of `runs_gps/_tools_gsr/contra.py`, the run's own later decision on other integers, counts against an earlier hold only if that later decision stands itself: it is held at least 30 minutes as a chord. Within those 30 minutes it must not end (by a sign or monitor release, or a gap) and must not move into the tree. `contra.stands(t0, t1, tree_tows)` implements it, reading the link's `to_tree` events.

**Reason** (the rehost-frame session's diagnosis of 2026 day 147, `PSF2_rows_diagnosis_day145_marks_day147_maju_2026-12-02.md` in the shared notes). MAJU00MHL G01's 176 contradicted minutes in the reference rested on a re-decision, -47 / -97 at 03:38, that the traces do not support:
- the float left alone settles at -47.50;
- the stricter third run decided the same -48 / -98 at a fraction of 0.062;
- the re-decision is released by the sign test in row B, and in the reference it joins the tree at 03:50:30, out of every post-fit test's reach.

A later decision that does not stand is no witness. With the rule this case counts 0 in the reference and in rows A and B alike. Row A's and B's earlier fall from 208 to 30 was therefore not an artefact: the reference's 208 was itself too high. That revises this card's note of the same morning, whose second-witness to-do stays open for a hold that the post-fit phase cannot see.

**Unit check** (`runs_gps/_tools_gsr/check_graders.py`, PASS):

| Later hold | Result |
|---|---|
| Held 60 minutes as a chord | stands |
| Released after 20 minutes | does not stand |
| Joins the tree after 10 minutes | does not stand |
| Joins the tree after 40 minutes | stands |
| Exactly 30 minutes | stands |

The tool before the change is kept as `out/contra_before_stands.py`.

## 2026-12-02 (afternoon): diagnosis of the release's scale from runs on disk, and a proposal (no arm)

Order: the managing session's task 2 of 13:40, after card L5T's arm `_rap_tc5B_n146_2` lost 21 points of held share in
its second hour against `_rap_gl5w_n146_2` with two sign releases on correct holds (HOLB00CAN G32 at 175,860 s, URUM00CHN
G19 at 176,880 s). No new run. Tools in `D:/GnssProcessorSupport/gates/sign_release/` (`sr_replay.py`, `tdist.py`,
`bar_cost.py`, `pair_cost.py`); outputs in its `out/`.

**1. The replay.** `sr_replay.py` forms b = (r1 - g r2) / (1 + g^2) per held GPS L1C/L2W link-epoch from
`network_pf_rows.csv` and the held set of `network_ring_fix.csv`, then the armed statistic as `ringFixSignStep` forms
it. It reproduces every sign_open event of the eight runs with the key on, at the same epoch and on the same link (12,
8, 9, 9, 13 on days 143 to 147; 0 on the simulator; 6 and 5 on tc5B and gl5w), so the counts and the proposal below are
read on the statistic the engine computes.

**2. The count in the lineage's reference networks.**

| Bed | Sign releases | Simulator: released holds right against truth | Decided again on the released integers / on others / not yet | Held link-epochs lost to the release (of all held) | Barred refusals |
|---|---|---|---|---|---|
| Simulator 6 h `_rap_usd_s_6` | 0 | none (216,000 held link-epochs right, 0 wrong) | | 0 | 0 |
| Simulator 24 h `_rap_wd_s_24` | 0 | none (981,862 right, 0 wrong) | | 0 | 0 |
| Field 6 h `_rap_sfc_n143..n147_6` | 12, 8, 9, 9, 12 (and 1 physical on day 147) | | 28 / 2 / 20 | 4,762 (0.48 % of 997,390) | 2,773 |
| Field 24 h `_rap_wd_n143..n147_24` | 59, 51, 67, 52, 60 (and 11 physical) | | 147 / 65 / 74 | 33,070 | 15,216 |

The 51 field episodes of 6 h: |mean| 0.61 to 4.19 mm (median 0.94), scale 0.089 to 0.321 mm (median 0.148), |z| 5.06
to 15.07 (median 6.23), n_scale 16 to 265 (median 143), elevation 20 to 86 degrees. URUM00CHN carries 15 of the 51 and
MAJU00MHL 9. Seven trip at an age of 2,010 s, the first epoch at which the rule can trip (48 rows, then 20 epochs). A
released link is held again a median 64 minutes after its release (the 60-minute bar plus 4); 20 of the 50 are not held
again within the 6 h. The 28 decided again on the same integers are, by the release's own rule, releases of a right
hold.

**3. What the scale is, and why it is not one.** The armed scale is 1.4826 times the median |30-minute mean| over the
other held links of the same elevation band in the trailing hour; n_scale counts those links (HOLB00CAN's 5 are five
other links of the 50 to 90 degree band at that epoch, not five values of HOLB's own link). It is meant to be the
standard deviation of a right hold's 30-minute mean, so that |z| > 5 has a normal tail of 6e-7. It is not, for three
measured reasons:
- The entries are 30-minute means written every epoch: each link puts about 120 overlapping, nearly equal values into
  the hour, so the median rests on the number of links, not on the number of entries (5 for HOLB). The time
  correlation of b itself is measured: lag-1 autocorrelation 0.34 (field, day 146) and 0.65 (simulator), and a
  60-row mean holds about 16 (field) and 15 (simulator) independent values, not 60.
- The tail is not normal. Standardized against the same epoch's cross-section of held links, the 30-minute means
  follow Student's t with nu (the 95 % point of |v| over its median, pooled over 10 epochs, floored at 3) of median
  3.8 to 4.7 on the five field days and 8.9 on the simulator. The two-sided 1e-4 point is then 16.5 to 22.6 MAD on
  the field and 9.4 MAD on the simulator; |z| = 5 sits at about 7.4 MAD.
- The level is not centred: |mean| keeps a level shared by a station's links (URUM00CHN's high-elevation links, about
  +0.7 mm on every day) in both the statistic and its scale.

**4. The tc5B pair: the 21 points do not come from the two bars.** `pair_cost.py`: hour 2 holds 23,180 against 31,631
link-epochs (57.9 against 78.9 %), spread over 48 of the 55 stations (largest POVE00BRA -598, NYA200NOR -447); HOLB00CAN and
URUM00CHN are not among the largest. Link by link, the float n_if of the two runs agree to 0.1 cycle on all but 16 to 47
links until 00:58:00 (second 3480 of the run); at 00:58:30 about 110 links (28 to 30 satellites, every station, by
station +0.32 to +0.42 or -0.33 to -0.43 cycle) move apart and stay apart to the end, and the gate's "fraction"
refusals of tc5B stay at about 1,030 per 5 minutes while gl5w's fall to 80. Both runs re-host the root at that epoch
(RINGFIX to_tree G29 STHL00GBR, POVE00BRA to STHL00GBR, with the L5X family's rehost, cut release and declared keys),
with identical events, but in trees that differ (the kept edge G01 NYA200NOR at depth 4 in tc5B and 6 in gl5w at
00:57:30; HOLB00CAN G32 was released at 00:51:30). The share is lost at a re-host that leaves floats a non-integer
distance from the held frame, in a tree the first release had changed; URUM00CHN's release at 01:08:00 comes after it.
A re-host must move floats by integers only, so this is a defect of its own in the chain's re-host with the three-band
families, to be diagnosed apart (to do, below); the bars' own cost in this pair is the two links' epochs.

**5. Proposal (no arm before the managing session reads it).** The test in the author's form, as card PSF's held-link
monitor builds it (network/qc/CrossSectionTest, unarmed):
- **Statistic:** the same 30-minute mean of b within the hold (48 rows or more), standardized against the other held
  links' means at the same epoch: v = (m - median) / MAD over the links of its elevation band, every band together
  when the band holds fewer than 20.
- **Null distribution:** Student's t with nu from the same cross-section (the pooled |v| of the last 10 epochs, 95 %
  point over median), floored at 3.
- **Level:** two-sided 1e-4 per link-epoch; a trip at k consecutive epochs, k the smallest run with a per-hold false
  release 1 - exp(-H p (1 - q) q^(k-1)) of at most 1e-3 on the worst bed. Worst bed the simulator (p 4.3e-4, q 0.85,
  H 237 epochs): k = 20 gives 7.3e-4 (day 143, the worst field day: 7.9e-4).
- **Scale:** from the same epoch's other held links, by construction; no trailing-hour pool.

Replay (the variant with the station term only for a station named by its own test, card PSF's second round, gives the
same trips at k = 20 and is not needed; taking every station's median off removes every false trip and also the weak
plant, so it is not proposed):

| Bed | Armed release | Proposal, k = 20 | Proposal, k = 10 |
|---|---|---|---|
| Field 6 h, five days (4,769 holds) | 51 episodes | 1 (COCO00AUS G17 day 143, mean 2.34 mm) | 3 |
| Simulator 6 h (913 holds, all right) | 0 | 1 (S26000SIM G28, right, mean 2.03 mm) | 2 |
| tc5B / gl5w day 146, 2 h | 6 / 5 | 0 / 0 | 1 / 0 |
| Weak plant pwD (S48000SIM G15 one cycle up at 01:36, key off, `_rap_gsr_pwD_off_s_6`) | 02:09 (33 min) | 02:11 (35 min) | 02:06 (30 min) |
| GUAM00GUM G09 day 146, the control's wrong hold (`_rap_gsr_e_ctl_n146_6`) | 01:39 | 02:42 | 02:03:30 |

**What catches a truly wrong hold then.** Seven of the eight one-cycle plants of the plant series (plw, ple, pwA, pwB,
pwC, pwE, pwF) are released within 2.0 minutes by the residual monitor (fixed 30 mm for 4 epochs; card PSF's tiers when
armed), before any 30-minute mean exists. The weak kind, where the network absorbs most of the cycle (pwD; GUAM00GUM
G09), leaves 1.7 to 4.9 mm on the 30-minute mean; the proposal catches both, GUAM00GUM G09 an hour later than the armed
release. The simulator's right holds reach the same size (2.0 to 2.7 mm on S26000SIM G28 and S30000SIM G30), so on this
statistic a per-hold false-release rate under about 1e-3 and a fast catch of the weak kind exclude each other: the size
does not separate them. What separates them in the two known cases is persistence and spread (pwD's error moves on to
S45000SIM G18 and G23, both wrong against truth and both tripped by the proposal), and a second witness (the to-do of
this card's morning entry).

**To do:**
- the re-host of section 4 (floats moved about 0.35 cycle off the held frame at 00:58:30 in tc5B), its own diagnosis;
- the proposal, if the managing session takes it: a build in network/qc/CrossSectionTest with k from the replay, its
  unit cases, and the two-bed reading against the armed release.

## 2026-12-02 (14:41): the proposal of section 5 not built

The managing session read section 5 and does not build it now: by its own table it trades 0.48 % of the held link-epochs for catching the weak wrong hold an hour later (GUAM00GUM G09 02:42 against 01:39) and releases one right hold on the simulator where the armed release releases none. It is the held-link monitor's form of card PSF, one of the rows that wait for the author, and goes to him with that row and the table of section 5.

## 2026-12-02 (evening): the stall of section 4, diagnosed from disk (no run, no build)

Order: the managing session's task of 14:41. Tools added in `D:/GnssProcessorSupport/gates/sign_release/`:
`rehost_frac.py` (the gate's signed fraction by station and time) and `halfcycle_scan.py` (the stall's signature);
outputs in its `out/`. Question 4 (the cascade arm `_rap_gl5kn_n146_2` against `_rap_gl5wd_n146_2`) was offered to the
gps-reference session (card GL5C's side) so that one session reads it; not read here.

**Correction to section 4.** The managing session's reading is the right one: the floats of the two runs do not move
apart in one step at 00:58:30. Read in the gate's frame (the signed fraction d = n_if - round(n_if) of the links refused
for "fraction"), both runs hold the same near-half-cycle offsets at 00:50 (POVE00BRA about -0.35 to -0.41, NYA200NOR and
CEBR00ESP about +0.42, STHL00GBR about -0.45, MAJU00MHL about +0.3, signs wrapping at 0.5). In gl5w they shrink
smoothly from about 01:00 (for example NYA200NOR +0.42, +0.36, +0.31, +0.24, +0.21 over 00:50 to 01:12) and the links are
decided from 01:12 on; in tc5B they stay at 0.40 to 0.48 to the end. The raw n_if difference grows because gl5w's floats
move onto integers, not because tc5B's move away. The re-host at 00:58:00 is the same in both runs (same events, same
L5X births) and is not the cause; the title "re-host" of section 4 is kept as written.

**1. tc5B alone, the refused links against the held frame.** A constant offset, no drift: the signed fraction of the refused links
stays at 0.35 to 0.48 cycle (signs wrapping at 0.5) at POVE00BRA, NYA200NOR and CEBR00ESP from 00:50 to the end of the run (at
MAJU00MHL, STHL00GBR and POTS00DEU it changes as links are decided and released, with bins near 0), while the gate's stated sigma of the undecided links shrinks (median 0.122 cycle at 01:00, 0.087 at 01:30, 0.072 at
01:50; gl5w's stops near 0.14 because its undecided set changes). The median fraction of every undecided link rises from
0.25 (both runs to 00:50) to 0.40 in tc5B and falls to 0.09 to 0.14 in gl5w. No station goes first: the offsets are
there at 00:50 at all of them. At POVE00BRA the two bands carry the same offset in cycles (G10 f1 84.53, f2 67.52 against
85 and 68; G25 134.99, 111.84 against 136 and 113; wide lane right): the narrow-lane (1,1) direction, which only the
ionosphere-free combination informs.

**2. Which state carries it: the satellite phase biases of two groups of satellites, against each other.** The emitted
satellite phase biases (PB records of `network_solution.csv`), tc5B minus gl5w in cycles with each epoch's median over
satellites taken off, show a group of 13 satellites (G01, G02, G04, G08, G10, G18, G23, G25, G26, G27, G28, G31, G32)
moving against the rest by the same amount on L1C and L2W: +0.15 at 00:55, +0.20 at 01:00, +0.30 at 01:05, +0.37 at
01:15, +0.45 at 01:30. Per satellite the refused links share a sign (G25 positive on 86 % of its refused link-epochs,
G03 on 100 %, G04 on 0 %), so the station offsets of question 1 are this group split seen from each station.

The held links explain why the split stands. Taking the held L1C/L2W links as a graph of stations and satellites:
- tc5B is split into two components until 01:00:00, and the split is exactly the 13-satellite group against the other
  17 (00:55: components of 17 and 9 satellites; 01:00: 17 and 12). gl5w is one component at 00:55 already.
- The link that ties them in gl5w is PARK00AUS G27, decided at 00:53:30 (fraction 0.124, sigma 0.144, ring 11). In
  tc5B its float sits 0.07 cycle further out (fraction 0.20 at 00:53, then 0.22 to 0.28) and it is refused for fraction
  from then on. Also held in gl5w and not in tc5B at 00:55: HOLB00CAN G32 (the sign release's first link, released at
  00:51:30) and G04 at KOKV00USA, MAJU00MHL, SOLO00SLB and WARK00NZL.
- At 01:00:00 FFMJ00DEU G25 (ring 7) and SOLO00SLB G14 (ring 8) join the components; gl5w decides the same two links on
  the same integers (01:00:00 and 01:04:00). The common held integers agree free of frames (the managing session's
  count: 0 of 22,667 differ in hour 2).
- After the join the coupling stays thin: the stations that hold links of both groups number 1, 3, 2 and 6 at 01:05,
  01:15, 01:30 and 01:50 in tc5B, against 5, 21, 35 and 36 in gl5w.
So the relative narrow-lane frame of the two groups rests on one to six stations for the whole second hour; the floats
of every cross-group link sit about half a cycle off, are refused for fraction, and are never decided. The stall feeds
itself.

What it is not: the receiver phase bias in the block (the station offsets follow the satellite groups); the root's
re-host and the L5X family's declared keys (identical events and births in both runs); a float not refloated at the
re-host (no refloat difference there). The slip key is where the runs part, from the second epoch of the run: at 00:00:30
gl5w refloats every band of cold three-band arcs on MW flags of immature pairs (common band "all"), where tc5B's
three-carrier test calls the same flags code outliers and keeps the phase (77 code-outlier verdicts in the run, 64 L5
step refloats, 141 holds of the D statistic, mostly on low-elevation G25 and G32 at European stations). Those
differences change which floats pass the gate in the first hour, which is how PARK00AUS G27 misses its decision. Open:
why the relative frame of two weakly tied groups settles half a cycle off rather than on an integer; the traces on disk
do not show the step that sets it.

**3. Does it need three bands? Yes, by the reference.** `halfcycle_scan.py` signature: a 5-minute bin with 5 or more
stations each holding 3 or more links refused for fraction above 0.35 cycle at a stated sigma under 0.12 cycle; an
episode is 3 or more such bins (15 minutes) in a row.

| Runs | Episodes | Largest number of such stations in a bin |
|---|---|---|
| tc5B day 146, 2 h | 1 (minute 55 to the end, up to 13 stations) | 13 |
| gl5w day 146, 2 h (three bands, no slip key) | 0 | 5 |
| `_rap_sfc_n143..n147_6` (two bands) | 0 on each | 1 |
| `_rap_usd_s_6` (two bands, simulator) | 0 | 0 |
| `_rap_wd_n143..n147_24` (two bands) | 0 on each | 1 |
| `_rap_wd_s_24` (two bands, simulator) | 0 | 0 |

The signature is absent from all twelve two-band reference runs; it does not move the baseline.

**Owner of a fix (candidates, no build before the managing session reads this).** The held graph's coupling between
satellite groups is a graph quantity, so its census belongs in `network/ar/ArcGraph` (components and cycle bases are
owned there only). The response belongs to the ring fix's decision order in `network/ar/RingFixDecide.cpp`: under
"certain order, ring by ring" the links that would bridge the two groups sit on the outer rings (7 to 11) and are
decided last, after each group has settled its own frame. Before either is designed, the open step above (where the
half-cycle relative offset is set) is to be found, by the first trace that shows the two groups' relative frame before
00:55.

## 2026-12-02 (evening, later): the split is normal; the three-band arms lose the bridging at the join

The gps-reference session read the cascade arm (card GL5C; tools in `D:/GnssProcessorSupport/gates/gl5/`): `_rap_gl5kn_n146_2` has one half-cycle episode (minutes 60 to 75, up to 7 stations) and `_rap_gl5wd_n146_2` none; both are two satellite components until the join (minute 45 in the arm, 40 in the control), its group B (G01 G02 G04 G08 G10 G18 G23 G25 G27 G28 G31 G32) the evening entry's group less G26; stations holding links of both groups, arm against control, minutes 45 to 85: 1/2, 1/6, 1/15, 3/25, 6/34, 13/33, 23/32, 30/34, 32/36. The same signature, milder, with recovery by minutes 80 to 85.

The two-band reference reads the same way before the join (`held_bridge.py`, out `held_bridge_d146.txt`; satellite components / held links / stations holding both groups, minutes after 00:00 of day 146):

| Run | 55 | 60 | 65 | 70 | 75 | 85 | 115 |
|---|---|---|---|---|---|---|---|
| `_rap_sfc_n146_6` (two bands; `_rap_wd_n146_24` identical) | 2 / 118 / 0 | 2 / 130 / 0 | 1 / 199 / 17 | 1 / 246 / 23 | 1 / 265 / 27 | 1 / 281 / 32 | 1 / 306 / 37 |
| `_rap_gl5w_n146_2` (three bands, float) | 1 / 136 / 1 | 1 / 155 / 1 | 1 / 192 / 5 | 1 / 221 / 10 | 1 / 239 / 21 | 1 / 289 / 35 | 1 / 312 / 36 |
| `_rap_tc5B_n146_2` (three bands, slip key) | 2 / 129 / 0 | 2 / 151 / 0 | 1 / 178 / 1 | 1 / 198 / 1 | 1 / 203 / 3 | 1 / 203 / 3 | 1 / 215 / 7 |

So the split into two satellite groups in the first hour is the ordinary growth of the held network (the two-band reference stays split longer, to minute 60). The defect is after the join: on two bands 17 stations hold both groups in the first five minutes, the cross-group floats being near their integers already; on three bands the cross-group links bridge over 15 to 25 minutes (gl5w, gl5kn) or not at all (tc5B). The open step of the evening entry narrows to this: while the groups are apart, the three-band arms let the two groups' relative narrow-lane frame move off an integer, which the two-band reference does not; the slip key and the cascade only change how far it moves. The candidate owners stay as written; the reading that finds the step is the relative frame of the two groups, from the PB records and the cross-group floats, over minutes 30 to 60 on the three runs above.

## 2026-12-02 (night): the two groups' relative frame while apart, two-band reference against tc5B

Split with the gps-reference session: here `_rap_sfc_n146_6` and `_rap_tc5B_n146_2`; there gl5w and gl5kn (to follow its L5 wire-restart arm). Tool `cross_frame.py` (out `cross_frame_d146.txt`). A station belongs to a group at an epoch when every satellite it holds is in that group; a cross-group link is a link not held from such a station to a satellite of the other group. Median |d| (d = n_if - round(n_if)) of the links not held, cross-group against within-group, by minute of day 146:

| Minute | 30 | 35 | 40 | 45 | 50 | 55 | 60 | 70 | 85 |
|---|---|---|---|---|---|---|---|---|---|
| sfc_n146_6 cross / within | 0.32 / 0.24 | 0.31 / 0.19 | 0.32 / 0.14 | 0.20 / 0.13 | 0.07 / 0.15 | 0.06 / 0.18 | 0.09 / 0.15 | 0.11 / 0.12 | 0.15 / 0.11 |
| tc5B cross / within | 0.37 / 0.25 | 0.38 / 0.22 | 0.41 / 0.16 | 0.42 / 0.20 | 0.43 / 0.20 | 0.43 / 0.17 | 0.42 / 0.13 | 0.44 / 0.13 | 0.43 / 0.10 |

On two bands the floats bring the two groups' relative narrow-lane frame onto an integer while the groups are still apart (cross-group |d| 0.32 at minute 40, 0.07 at minute 50, the join at minute 65 then bridges at once). On tc5B the within-group floats converge as on two bands (0.25 to 0.10) but the cross-group floats never do (0.37 to 0.44 throughout). The step is therefore not at the join: it is the float solution's failure, on three bands, to resolve the narrow-lane offset between two groups of satellites that no held link ties, over minutes 40 to 50. The emitted phase biases, group B minus group A as the change from minute 30, move by a similar 0.17 to 0.25 cycle on two bands and 0.21 to 0.39 on tc5B: on their own they do not separate the runs (the frame moves the absolute value). What in the three-band float model holds the inter-group narrow lane off (the band-5 states tied to both groups, the slip key's code-row exclusions) is the next reading; gl5w's numbers from the other session tell whether the float third band alone does it or the slip key.

## 2026-12-02 (night, later): the third band's float alone holds the inter-group narrow lane off

The gps-reference session's readings with `cross_frame.py` (card GL5C), median |d| of the cross-group links not held, minutes 50 / 55 / 60 / 65 / 70 / 75 / 80 / 85:

| Run | 50 | 55 | 60 | 65 | 70 | 75 | 80 | 85 |
|---|---|---|---|---|---|---|---|---|
| `_rap_sfc_n146_6` (two bands) | 0.07 | 0.06 | 0.09 | 0.16 | 0.11 | 0.12 | 0.19 | 0.15 |
| `_rap_gl5w_n146_2` (float third band, window fix) | 0.40 | 0.38 | 0.34 | 0.30 | 0.23 | 0.19 | 0.16 | 0.13 |
| `_rap_gl5kn_n146_2` (the cascade) | 0.43 | 0.42 | 0.42 | 0.40 | 0.37 | 0.31 | 0.28 | 0.23 |
| `_rap_tc5B_n146_2` (the slip key) | 0.43 | 0.43 | 0.42 | | 0.44 | | | 0.43 |

Within-group |d| 0.11 to 0.20 in every run. The float third band alone delays the inter-group narrow-lane resolution by about 25 minutes against two bands; the cascade delays it longer and recovers by minutes 85 to 90; the slip key never recovers it. The root is the third band's float content while two satellite groups are untied; the keys change only how far it reaches. The fix belongs to the three-band float model of card GL5 / GL5C (what the band-5 states contribute to the narrow lane between untied groups), not to the ring fix's sign release; the ring-fix owners of the evening entry (`network/ar/ArcGraph`, `network/ar/RingFixDecide.cpp`) would only treat its consequence. No build here before the managing session reads this.

## 2026-12-02 (night): GUAM00GUM on day 146, which run holds the integer the phase contradicts (from disk, no run, no build)

Order: the managing session's item of 19:05. With `scripts/arm_reading.py` every open component of the day's field
pairs sits at GUAM00GUM. Tool: `D:/GnssProcessorSupport/gates/sign_release/guam_read.py` (output `out/guam_read.txt`,
`out/guam_read.json`). Per run and window it gives:
- GUAM's held G L1C/L2W links;
- their integers against the two-band run `_rap_sfc_n146_6`, free of frames: the satellite frame is fitted on the
  links held in both runs at the other 54 stations, and GUAM's own term is the mode over its satellites;
- card HLA's post-fit sign statistic on b = (r1 - g r2) / (1 + g^2), its 30-minute mean, S0 (the armed release's z,
  level 5 for 20 epochs) and S1 (the cross-section form of card PSF, level 1).

Runs: sfc_n146_6 (two bands), gl5wd_n146_6 (three bands, band 5 float), gl5ka_n146_6 and gl5kn_n146_2 (the cascade),
gl5b0_n146_2 (identical to gl5wd in every number here) and gl5bp_n146_2 (band-5 phase sigma times 100). Minutes count
from 00:00.

**E1, minutes 80 to 94 (gl5ka and gl5kn against gl5wd).**

| Run | GUAM link | Integer against two bands (epochs off) | Mean b mm | max S0 (epochs over 5) | max S1 |
|---|---|---|---|---|---|
| sfc (two bands) | G09 (-9, -15) | reference | -1.81 | 7.4 (10) | 0.52 |
| gl5wd / gl5b0 | G09 (-8, -14) | (1, 1) on 18 of 29 | -5.04 | 12.6 (15) | 0.59 |
| gl5ka / gl5kn | G03 (-10, 5) | (-1, -1) on 24 of 24 | +1.02 | 6.0 (15) | 0.24 |
| gl5ka / gl5kn | G09 (-8, -14) | (0, 0) | -1.75 | 3.8 (0) | 0.14 |
| gl5bp | G09 (-9, -15) | (0, 0) | -1.66 | 6.4 (20) | 0.88 |

GUAM holds 3 to 5 links in every run.

**E3, minutes 60.5 to 116.5 (gl5bp against gl5b0).** The same picture over the longer window:
- G09 is contradicted in every run: sfc S0 8.4 (20 epochs), gl5wd 13.0, gl5ka 9.9, gl5bp 6.4.
- gl5b0 has G03 at (-1, -1) on 34 of 63 epochs; gl5bp agrees with the two-band run on every link.
- GUAM holds 1 to 5 links.

**The two-band run's own G09 is wrong.** In `_rap_sfc_n146_6` GUAM G09 is decided at (-9, -15) at minute 65.5 and
released by sign at minute 99.0 (mean -2.26 mm, scale from one other link). It is decided again at (-10, -16) at minute
128.5 and held clean to minute 353.5 (S0 1.8 in E2). Every run walks G09 the same way:
- gl5wd: -8, then -9 at 111.5, then -10 at 225;
- gl5ka: -8, then -9 at 129;
- gl5bp: holds -9 through the window, contradicted.

G09 is between 22 and 47 degrees of elevation over minutes 60 to 130.

**Verdict on E1 and E3.** The two-band run's GUAM integer is itself contradicted, and the arms differ from each other
as much as from it (gl5wd moves G09, gl5ka moves G03, gl5bp moves neither). GUAM is a weak station on day 146 whatever
the bands (card HLA's family), so these two windows say nothing about the arms.

**E2, minutes 236 to 272 (gl5ka against gl5wd): the two-band run is clean and only the control differs.**

| Run | GUAM link | Integer against two bands (epochs off) | Mean b mm | max S0 (epochs over 5) | Released by sign at |
|---|---|---|---|---|---|
| sfc | G07, G09, G19, G21 | reference | -0.13 to +0.38 | 3.9 at most | |
| gl5ka | G07, G19, G21, G30 | (0, 0) on every compared epoch | -0.20 to +0.82 | 1.8 at most | |
| gl5wd | G07 (49, 80) | (1, 1) on 31 of 31 | -3.32 | 6.9 (20) | 269.0 |
| gl5wd | G30 (84, 187) | (1, 1) on 39 of 39 | -2.79 | 6.4 (14) | 275.0 |
| gl5wd | G21 (165, 268) | (0, 0) | +2.88 | 6.2 (20) | 271.0 |
| gl5wd | G22 (108, 54) | not held in sfc | +3.10 | 5.6 (20) | 251.5 |
| gl5wd | G09, G19 | (0, 0) | -0.20 to +0.15 | 1.1 | |

In gl5wd GUAM's held links split one narrow-lane cycle between {G07, G30} and {G19, G21, G22}. The two groups pull
in opposite signs, and the run's own release trips on four of them in 24 minutes. The satellite frames of these six
satellites agree between gl5wd and gl5ka at the other stations (0 for each, against the station median), so the split
is at GUAM alone. The raw integers of G07 and G30 are the same in both runs; it is GUAM's own level that moved:
G19 and G22 differ by -1 between gl5wd and gl5ka, while G07 and G30 differ by 0. S1 does not pass its level in E2 (largest 0.86;
1.04 on one epoch of gl5bp G01 in E3).

**Which band-5 state carries it.** gl5wd and gl5ka differ in one key, `network.ring_fix.cascade`, which holds band-5
integers. G07 and G22 have no L5 at GUAM (L5Q is tracked on G04, G06, G09, G11, G14, G21 and G30), so a band-5
ambiguity on the contradicted link cannot carry it. The carrier is GUAM's band-5 float ambiguities: free in gl5wd,
held by the cascade in gl5ka (G03, G08, G09 and G06 between minutes 57 and 214; G21 on 27 epochs of E2). They leave
GUAM's narrow-lane level free to sit one cycle off between links decided at different times. gl5wd decides G07 at
235.5, G21 at 237.5 and G30 at 241.5; G19 and G22 were held from 132.0 and 81.5. The receiver's band-5 code delay
(`GPS_IFB5`) moves with it: -1.7 cm from minute 220 to 245 in gl5wd against -1.0 cm in gl5ka. That is too small to
carry a cycle by itself, and from disk it cannot be separated from the float ambiguities. This is the same
float-third-band family as the evening entries (cards GL5 and GL5C). The cascade arm is on the right side of it at
GUAM in E2.

## 2026-12-18: continued in card HLA4

The audit of the held links by station (the five stations with most of the contradicted holds on the networks of
`runs_rr17`, one station's misfit at its neighbour, the higher-order ionosphere tried and refuted) continues in card
[HLA4](HLA4-FIVE-STATIONS-NEIGHBOUR-MISFIT.md), as this file approaches the 60 KB bar.
