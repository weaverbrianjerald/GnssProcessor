# RFT: the ring fix's two time constants, measured against truth

**STATUS**

- **id:** RFT
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-01 on the GPS-only base of card GOR (E26 standard). The ring fix's event window (600 s) and persistence count (10 epochs) were constants; in hours 3 to 6 they refuse about ten times as many link-epochs as the gate's own tests (card GOR section 8a). Two keys, defaults equal to the constants, then a simulator curve against truth (window 450, 300, 150 s; persistence 7, 5, 3 epochs), the candidates on 2026 days 143 to 147 and the 85 user starts. Nothing armed.
- **dates in the text:** 2026-12-01
- **knobs / posture:** new keys `network.ring_fix.event_window_s` (default 600) and `network.ring_fix.persist_epochs` (default 10), ledger UNVALIDATED; nothing armed by this card.
- **code:** branch `chain/ringfix-time-keys-2026-12-01` from `int/2026-11-30` (`ec84d24`), worktree `D:/GnssProcessorSupport/worktrees/rft`; engine `gnss_processor_rft1201.exe`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_rft_*` and `_rap_agu3_rrft*`; tools and outputs `D:/GnssProcessorSupport/gates/rft/`.
- **source:** the managing session's order of 2026-12-01 (`local_b007c645`), from card GOR section 8a (branch `ref/gps-only-lineage-2026-11-30`) and the owner's request that every fixed constant be justified or removed.

**Outcome.** Pre-registered; no result yet.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Question

The ring fix decides a chord only when (i) its carried float has had no event for the event window (no re-level, latch,
release or tree-link spell, and a chord with a float throughout: NRF section 4.1, "the damage gate"), and (ii) the gate
has passed with the same integers at the last `persist` candidate epochs. Both numbers were frozen with the rule (600 s
and 10 epochs at 30 s). Card GOR section 8a counted what each refuses on the GPS-only reference: in hours 3 to 6 the
window and the persistence count refuse about ten times as many GPS link-epochs as the gate's own tests (fraction, odds,
lattice) on four of the five beds read.

Question: is each value justified by truth? For each constant, the shortest value at which the simulator's truth audit
stays clean (with every longer value tested also clean) is its candidate; if no shorter value is clean, the constant is
justified at today's value and the card names the value at which wrong decisions appear and the path that makes them.

**The path to look for when a value fails.** The parked two-rate work (stage 4) shortened counts and got wrong
decisions by this path: a re-expression at a chain re-host, the clock anchor trips, the residual monitor releases the
whole satellite, and the new decisions are two cycles off. Every wrong decision of a failing arm is read for it: the
satellite's chain re-host events and clock-anchor events in the 30 minutes before the decision, the releases of the
satellite's links by cause (monitor among them), and whether the wrong decisions of one satellite come in a burst after
such a release.

## 2. The build

1. Two keys under `network.ring_fix`, read only with `network.ring_fix.enable`:
   - `event_window_s` (s, in [0, 86400], default 600), the event window;
   - `persist_epochs` (in [1, 1000], default 10), the persistence count.
2. Each replaces its constant at every place the rule reads it, so a key changes one constant whole:
   - the window: the damage gate (`ringFixWindowOk`, also used by the re-attachment's candidates) and the time a
     crossing record waits for re-validation (`ringFixRevalidateCrossings`);
   - the persistence count: the decision's count (`ringFixDecideStep`), the agreements that re-validate a crossing
     record, and the epochs a cascade's third integer must stand.
   On the GPS-only reference the crossing record (`resume_response` revalidate) and the cascade are not armed, so there
   each key acts on the decision alone.
3. The constants become the loader defaults (`kRingFixWindowDefaultS`, `kRingFixPersistDefaultEpochs`); the run reads
   `NetworkRingFix::window_s` and `persist_epochs`. The two rows of the table of time windows become configuration rows,
   so the run-start table ("Network (time windows as armed)") prints the value in force and its default when they
   differ. A run-start line names both values when either differs from its default.
4. Ledger rows UNVALIDATED; RunFields rows; unit cases (`tests/network/test_ring_fix_time_keys.cpp`); the onboarding
   table of the ring fix's rules.

## 3. Bars and readings (fixed before any run)

Runs under `D:/GnssProcessorSupport/runs_gps`, through the run queue (`slots.py`) at priority 3, 4 threads, Release
only. Every arm is `rapid_arm.py make --base <E26 base> --hours <h>` with only the key under test (and the run paths)
changed.

**Bar (a), identity.** With the defaults, a 2 h simulator arm (`e26/base_gps_sim.json`) and a 2 h day-145 arm
(`e26/base_gps_n145.json`) on `gnss_processor_rft1201.exe` against `gnss_processor_int1130.exe`:
`scripts/nom_td_gate.py --whole` RESULT IDENTICAL on both (products and traces). A miss stops the card.

**The simulator curve.** `e26/base_gps_sim.json`, 6 h (from 00:31:00), on `rft1201`: a control (defaults) and six arms,
one key changed each: window 450, 300, 150 s; persistence 7, 5, 3 epochs. Readings per arm:

- the truth audit: wrong decisions and wrong held link-epochs (the run-end audit line);
- held share of G:L1C/L2W by hour and over hours 3 to 6 (`runs_gps/_tools/readings.py` rules);
- median minutes from an arc's first row to its hold (a link's rows in `network_ring_fix.csv`, split where the gap
  between rows exceeds 45 s; the time from a segment's first row to its first held row, over the segments that are
  held, with the count of segments never held);
- decisions per hour (RINGFIX hold events, action decide);
- releases by cause (RINGFIX release events, by action);
- the built-in user's 3D median by hour.

**Bar (b).** 0 wrong decisions and 0 wrong held link-epochs. The candidate of each key is its shortest value that
passes with every longer value of that key passing too. If no shorter value passes, the constant is justified at
today's value: the card states at which value wrong decisions appear and by which path (section 1), and that key
stops.

**The days.** The candidates on 2026 days 143 to 147, each from `e26/base_gps_n<doy>.json`, 6 h, on `rft1201`: a
control (defaults), each key alone at its candidate, then both together. Bars (c), each day against its control:

- (c1) GPS integers free of the frame: 0 DIFFERENT
  (`gates/adopt_2026-11-23/manager_check/manager_integer_frames2.py`, its `--self-test` PASS on the pair);
- (c2) minutes of holds the phase contradicts, card HLA's rule as card HLA2 applied it on these days
  (`runs_gps/_tools_gsr/contra.py`, each run against the day's third run `_rap_gsr_e_s15_n<doy>_6`), not above the
  control's;
- (c3) held share of G:L1C/L2W over hours 3 to 6 not lower than the control's by more than 0.2 point;
- (c4) the built-in user's 3D median in each of hours 3 to 6 not above the control's by more than 5 mm.

**The users.** On the arm that passes (c) on every day with the largest gain (held share over hours 3 to 6, then time
to hold), the 85 E26 starts (17 receivers, days 143 to 147, first epoch 03:00:00, 3 h; E26 README item 3 with
addendum 1), fixing and never fixing, paired against the baseline's starts `_rap_agu3_re26lx_*` and graded by
`runs_gps/_tools/grade_e26.py`:

- (c5) pooled 3D median over minutes 60 to 180 not above the baseline's by more than 0.1 cm, and hold-check flags not
  above the baseline's.

Nothing is armed by this card; a result is a recommendation to the managing session.
