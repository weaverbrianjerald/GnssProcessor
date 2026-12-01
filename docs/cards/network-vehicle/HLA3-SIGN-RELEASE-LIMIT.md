# HLA3: the sign release's decision-fraction limit on the no-cap GPS-only lineage (continuation of card HLA2)

**STATUS**

- **id:** HLA3
- **topic:** network-vehicle
- **status:** open
- **summary:** Continuation of card [HLA2](HLA2-SIGN-RELEASE-GPS-ONLY.md) at the 60 KB bar. The sign release
  reaches only holds decided at a fraction of `network.ring_fix.sign_release_min_frac` or more (0.10 so far). On the
  GPS-only lineage without the decision cap the contradicted GUAM00GUM G09 of 2026 day 146 is decided at 0.098 and
  the release at 0.10 no longer reaches it. Limits 0.05 and 0.00 are measured on the new lineage file (no cap, the
  two pivot-change keys) under E26, with bars b1 to b6 and reading 4 registered before any run.
- **dates in the text:** 2026-12-01 (registration)
- **knobs / posture:** `network.ring_fix.sign_release` true with `network.ring_fix.sign_release_min_frac` 0.05 and
  0.00 (0.08 only if 0.05 fails a bar), on the GPS-only lineage files of `int/2026-12-01` at `cb83433`
  (`golden_sim_gps_refound`, `golden_field_gps_n143..n147_refound`: no cap, `network.datum_change_mark_scope` clock,
  `network.closed_loop.datum_change_keep_holds` true); the release is a candidate, not armed.
- **code:** branch `int/2026-12-01` (worktree `D:/GnssProcessorSupport/worktrees/int1201`), engine
  `gnss_processor_int1201b.exe` (sha256[:16] e92e4c17e43de89b).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gsr_l{05,00}_*`, plants `_rap_gsr_lp<code>_l{10,05,00}_s_6`,
  users `_rap_gsr_l<lim>ul_s_*`, `_rap_agu3_rgsrl<lim>{x,f}_*`; tools and outputs in `runs_gps/_tools_gsr/`.
- **source:** the managing session (`local_b007c645`), round-6 order of 2026-12-01, part B.

**Outcome.** Pre-registered. The limit 0.10 was set on the contradicted holds of 2024 days 129, 130 and 132 (the
lowest at 0.101) and kept on 2026 days 143 to 147 because limit 0 releases two to three times as many holds,
mostly holds that come back on the same integers, at about twice the cost in held link-epochs, with no fewer
contradicted minutes. Without the decision cap one contradicted hold falls below 0.10. Limits 0.05 and 0.00 are run
on the simulator, the eight plants and the five days, then on the 85 user starts for each limit that passes the
network bars; reading 4 asks whether any fixed limit, or a quantity in the decision's own scale, separates the
needed releases from the others.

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
