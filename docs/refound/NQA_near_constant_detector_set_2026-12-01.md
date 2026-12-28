# NQA: the near-constant quantities, detectors and events audit set of 2026-11-18, consolidated

**STATUS**

- **id:** NQA
- **topic:** network-qc
- **status:** open
- **summary:** One card in place of four cards of the post-reset program of 2026-11-18 on what watches the network's stiff, slowly varying states: the table of near-constant quantities with their responses and tests (NCQ), the design of a watch on one satellite's code column (SCW2), the map of the slip detectors and the ways a held pair goes unwatched (SDM) and a library of eight injected events, none run (EVL). Nothing was built under these cards; two later builds answer parts of them (the held link's tracking-break release, armed; the window monitor, measure only). The threshold inventory THI, a companion, stays open on its own. The four cards are in the record, unchanged.
- **dates:** 2026-11-18 to 2026-11-19 (the replaced cards); consolidated 2026-12-01
- **source:** the replaced cards (section 5), each commit they name checked as an ancestor of main 98a05f7, the ledger `docs/CONFIG_promotion_ledger.json` and the reference files `config/golden/golden_{field,sim}_refound.json` read on 2026-12-01, and a name search of `src/`, `include/` and `scripts/` for the proposed keys; extraction notes `D:/GnssProcessorSupport/gates/cards_consolidate/digest_qc.md`.

**Outcome.** Of the satellite-side near-constant quantities only the satellite clock has a test of its carried value against the data with a loosening response; the satellite code and phase biases and the receiver phase and code biases hold stiff priors whose responses are unarmed or trip only above 0.5 m to 5 m, and no detector acts on a slow ramp or a constant per-link code offset. A one-satellite code step of 15 cm is seen by no armed statistic. The ring fix's release reads no gap, MW or IF-TD verdict on the held pair; a tracking break of the link's own station and satellite now releases it (armed 2026-11-20). None of the eight events has run.

> Results are appended TO THIS FILE, below the text, under dated headings. Each replaced card still takes results in the record.

---

## 1. What is true now

1. **Near-constant quantities.** Of the satellite-side quantities only the satellite clock has a test of its carried value against the data with a loosening response and a re-coupling. On the receiver side the armed RAIM prior channel resets a flagged receiver code-bias carry and the ring-fix monitor releases a held integer. The satellite code and phase biases, the receiver phase bias of the integer-fixing configuration and the receiver code-bias companions hold stiff priors whose responses are unarmed or trip only above 0.5 m to 5 m. No detector acts on a slow ramp or a constant per-link code offset; the block-Baarda report can measure the latter and writes nothing (NCQ Outcome and corrections 1 and 2). NCQ section 4 re-dates the valve table of [SPEC_prefit_census_observability.md](../SPEC_prefit_census_observability.md) section 13 to 2026-11-18.
2. **A satellite's code column.** No armed statistic sees a 15 cm step of one satellite's code column. The proposed statistic (a signed 2 h mean of the satellite's pooled code residuals normalised by the spread across satellites) detects at the 4.5 threshold, under 5 min code multipath, a 2 h step of at least 23 cm at 10 stations and 13 cm at 30 (lower bounds); the pooled Melbourne-Wubbena confirmation rarely reaches its bar, so a true step would seldom be classed a step (SCW2 Outcome and corrections 1 and 6). `network.cb_excursion_reinit` is KEEP_OFF and unarmed.
3. **Slip detectors and held pairs.** At the network "a held pair is always watched" is false, and a watched pair can be judged and still kept: the only slip input of the ring fix's release is the free-epoch latch, matched on exact signal strings; the release also fires on a missing, created or freed carry, the monitor, a root change and an absence beyond 900 s (SDM Outcome). Since 2026-11-20 a tracking break of the link's own station and satellite is a release input as well (`network.ring_fix.resume_response` release, armed in both reference files; card NRF part 19 sections 130 and 130.1, built in `e728e00`). The release still reads no MW or IF-TD verdict on the held pair. At the user the blind case is a slip equal on both bands.
4. **Loss-of-lock bits.** SDM found that loss-of-lock bits other than bit 0 blind the network MW. The reference files now set `estimation.cycle_slip.lli_slip_mask` 3 (bits 0 and 1), so bit 2 no longer blinds it; a bit-1-only loss of lock still withholds the MW sample.
5. **The event library.** The injector `network.inject` can inject seven of the eight events on the simulator bed, each one change against a 2 h control from 00:30:15; the broadcast group-delay change acts through a modified navigation file and checks only the run-start latch. On record, the satellite clock step has a full chain of detector, response, counters and trace rows; the station outages and the receiver clock jump failed in resumed runs; the satellite code step meets no detector and no mark (inferred). A mid-run group-delay step, a dispersive code step, a pin-pair re-election and a receiver time-tag jump cannot be injected. No event has run; the configuration files stay outside git in `D:/GnssProcessorSupport/gates/post_reset_program_2026-11-18/results/EVL_event_library_2026-11-18_parts/_scratch/` (EVL Outcome and summary).
6. **Built since, by other cards.** The window monitor for held links (`network.ring_fix.window_monitor`, card NRF part 19 sections 132 and 132.1, `3681795`, in main) is built, measure only and UNVALIDATED, off in the reference files; the injector kind `ring_fix_plant` was added with it. The proposed `network.ring_fix.held_pair_watch` (SDM), `network.sat_code_level_watch` and `_act` (SCW2) and the injector kind `sat_code_step` exist neither in the code nor in the ledger.
7. **Statements that no longer hold.** Several statements of these cards were conditional on the reference files of their day: "the near-null monitor off" (now `network.ring_fix.nn_monitor` true), "the loss-of-lock mask at its default 7" (now 3), "the GF arc jump off" (now `network.cycle_slip.gf_arc_jump` true) and "no phase families in the reference" (now set). The reference files became the integer-fixing configuration on 2026-11-19 (card IRM), which answers NCQ decision 6.

## 2. What is armed, and where

Read on 2026-12-01 from the ledger and from `golden_field_refound.json` and `golden_sim_refound.json` (the same value in both).

| Key | Ledger | Reference files | Card |
| --- | --- | --- | --- |
| `network.ring_fix.resume_response` | RECOMMEND_SCOPED | release | SDM decision 1 (built under card NRF) |
| `network.ring_fix.window_monitor` | UNVALIDATED | absent (off) | THI decision 1 (built under card NRF) |
| `network.ring_fix.nn_monitor` | TRACE | true | NCQ section 4 |
| `estimation.cycle_slip.lli_slip_mask` | RECOMMEND_SCOPED | 3 | SDM decision 4 |
| `network.cycle_slip.mw_lli_corroborate`, `network.cycle_slip.gf_arc_jump` | ARMED | true | SDM |
| `network.code_bias_disc_jump_test` | RECOMMEND_SCOPED | true | NCQ row S2, SCW2 |
| `network.raim_prior_channel` | ARMED | true | NCQ row R2 |
| `network.zwd_event_inflate_m` | RECOMMEND_SCOPED | 0.02 | NCQ row R6 |
| `network.shared_carry_var_floor_cb_m2` | UNVALIDATED | absent | NCQ decision 1 |
| `network.cb_excursion_reinit`, `network.inject` | KEEP_OFF | absent | SCW2, EVL |
| `network.ring_fix.held_pair_watch`, `network.sat_code_level_watch`, `_act` | no row | absent (not built) | SDM, SCW2 |

## 3. What is open: the decisions put to the author

One line per item, numbered as in the replaced card, in the form its corrections left it.

**NCQ** (NCQ, "Decisions for the author")

1. The first response to satellite code-bias stiffness: the existing `network.shared_carry_var_floor_cb_m2` (UNVALIDATED; its phase-bias sibling was graded neutral and kept off), a new per-satellite consistency test, or both in sequence. Open.
2. Whether the broadcast group-delay latch stays a run constant or gets an in-run report and response. Open (EVL event 3 records the same gap).
3. Whether the receiver phase-bias step guard follows the wavelength; the 0.5 m boundary is tested, the harvest-site erase and the sub-cycle threshold are the gap. Open.
4. Whether the receiver DCB prior folds once per birth (a new key). Open.
5. Whether a constant per-link code offset gets an acting response or stays measured by the block-Baarda report. Open.
6. That the integer-fixing configuration is the one every row is graded against. Answered by the reference change of 2026-11-19 (card IRM).
7. Whether station coordinate steps are in scope. Open.

Plan steps (NCQ section 7): step 1 (settle the adopted values) partly answered by the reference files (`ambiguity_vehicle` float_kf, `zwd_event_inflate_m` 0.02); steps 2 to 8 (fourteen response tests, a per-satellite carry-consistency test, receiver phase-bias and code-bias guards, valve-table repairs, a response to a constant per-link code offset, an in-run group-delay report) not built.

**SCW2** (SCW2, "Decisions for the author", after its corrections)

1. The E11 class (an estimate wandering under coupling): report only, or a response of its own. Open.
2. A station floor of 10, or a lower floor or longer window for Galileo X columns. Open.
3. Default-off identity of the response table, including the run-manifest record `param_responses`. Open.
4. Pin-signal re-reference: re-seed the IF row only, or the IF and GF rows. Open.
5. After 4 loose windows: withhold from the stream, or leave loose and report. Open.
6. Build the response at all only after step 0 shows a wandering free column in the integer-fixing configuration; the monitor alone until then. Open.
7. One residual formation shared by the post-fit trace and the watch, or a copy of its own. Open.
8. Whether a code-minus-phase level witness of the satellite becomes its own package (5 cm is out of reach of code residuals alone). Open.

Plan steps 0 to 5 (free-column inventory, injector kind `sat_code_step`, measure-only detector, confirmation, response, simulator and observed arms) are not built; bars S1 to S5 are pre-registered.

**SDM** (SDM, "Decisions for the author", after its corrections)

1. One held-pair row read directly by the release, behind one default-off key (for example `network.ring_fix.held_pair_watch`). Open as proposed; the tracking-break release (`resume_response`) covers the gap-resumption part.
2. On a held link, test an MW step against the held wide lane instead of the detector's rounding gate. Open.
3. Release a hold on any loss-of-lock bit on a held band regardless of station credibility. Open.
4. Have the network MW read loss of lock as bit 0. Partly met by configuration (mask 3 in the reference files); a bit-1-only loss of lock still withholds the sample.
5. Name the freed signals in `lli_slip` events; decide whether RAIM attribution events list freed arcs. Open.
6. At the user: make the real-time MW toggle effective or remove it; gate TurboEdit on the stream rate; decide whether sub-cycle suppression stays on by default. Open.
7. Whether a carried (value-only) phase-bias shift exempts the partner from `refloat_partner_signal`. Open.

Exceptions E1 to E7 (network) and U1 to U5 (user) stand as listed in SDM sections 5 and 6, with E6 partly met by the tracking-break release.

**EVL** (EVL, "Decisions for the author", after its corrections)

1. Approve the event list before any run, once the fifteen corrections are worked into the pre-registrations; events 3 and 6 are weaker checks than their titles. Open.
2. Keep G22 and G13 with a pre-run pivot check, or regenerate events 1 to 3 and 6 on the matrix rule. Open.
3. Event 2: remove the 22 L5Q take-back events. Open.
4. Event 5: add the 3 h variant and its control. Open.
5. Event 8 posture: the observed-data ring-fix configuration, or a rebuild from `kq12x_sim`; the engine must read `network.ring_fix.entry_revalidate` (main does since the merge of 2026-11-19). Open.
6. Event 7: accept the H0 / H1 pre-registration. Open.
7. Schedule the missing injections (a time-resolved group delay; a code-only satellite kind) as their own designs. Open (SCW2 step 1 asks for the second).
8. Fresh 2 h runs for the batch, the resumed short-run form kept available. Open.

## 4. Owed items named by the cards

- NCQ section 6: fourteen response tests that need no engine run; not recorded as written.
- NCQ section 7 and SCW2 section 6: the validation runs (a simulator code ramp on one satellite, receiver phase-bias and code steps, the DOY 146 codes kept apart and merged); none run.
- SDM: a two-mode slip bed, a band-loss bed, the five-day set with the F5 rule, 2 h identity controls with the key off, a Leica bit-2 station pair; none run.
- EVL section 4: ten 2 h runs (controls first) and two optional 3 h runs; a 10-epoch smoke of an event file exits 1 under the never-fired rule, so the controls and event files with events removed are the smoke; the `_comment` strings of the configuration files are incomplete (corrections item 15).

## 5. The replaced cards

Each moved, whole and unchanged in its text, into `docs/record/refound/` in the commit that filed this card; its STATUS reads `superseded`.

| Card | File | What it holds |
| --- | --- | --- |
| NCQ | [NCQ_near_constant_quantities_2026-11-18.md](../record/refound/NCQ_near_constant_quantities_2026-11-18.md) | Every near-constant quantity with its stiffness, response, unit test and arming; the risk ranking; the valve table re-dated; a plan in eight steps. |
| SCW2 | [SCW2_satellite_code_level_watch_2026-11-18.md](../record/refound/SCW2_satellite_code_level_watch_2026-11-18.md) | The design of a default-off watch on one satellite's code column, its reach, its bounded response and bars S1 to S5. |
| SDM | [SDM_slip_detector_map_2026-11-18.md](../record/refound/SDM_slip_detector_map_2026-11-18.md) | The slip detectors by tracking type and signal pair at the network and the user; how a held pair goes unwatched (E1 to E7, U1 to U5). |
| EVL | [EVL_event_library_2026-11-18.md](../record/refound/EVL_event_library_2026-11-18.md) | Eight injected events on the simulator bed, pre-registered against two controls; none run. |

Related cards that stay in the working set: [THI](../cards/tooling/THI_threshold_inventory_2026-11-19.md) (622 fixed thresholds; its decision 1 became the window monitor), [SMX](SMX_scenario_matrix_2026-10-24.md) (the standing scenario matrix) and card NRF part 19 (the tracking-break release and the window monitor).

## 2026-12-27: the wide-lane flags held through, none of them a slip that stayed

**The question** (card SDM, decision 2; small ruling 10 of 2026-12-27, desk first, nothing built): a wide-lane step that is not close to a whole cycle raises a flag, and with the ionosphere-free test silent nothing acts on it (`T0_band_scope`, `common_band`, basis `mw(...)flag;iftd(...)silent`). In November 302 such flags were held through on 2026 day 147. Was any of them a real slip?

**Read:** the eight observed days of the record on the armed files (`D:/GnssProcessorSupport/runs_rE/_rap_GE14_n*_6`, six hours each, 2026 days 143 to 147 and 153 to 155), not November's run of 24 hours. For each flag on a held link: the wide lane's middle over 10 minutes after against 10 minutes before, the geometry-free step at the flag, and what became of the hold.

| | eight days | day 147 |
|---|---|---|
| wide-lane flags nothing acted on | 2,042 | 291 |
| of them on a link held at that epoch; the step can be formed | 1,141; 1,128 | 161; 160 |
| with a wide-lane step over 0.45 cycle | 21 | none (largest 0.42) |
| of those, a break of the phase | 2 | none |

- **The two breaks** are REYK00ISL G12 and G32 on day 153 (01:48 and 01:47), steps of 82 and 64 wide lanes. Both links are released as slipped 30 seconds later by the other detectors: the flag is one epoch early.
- **The other 19 are the code.** They stand at REYK00ISL (11), WTZR00DEU (4), SOLO00SLB (2), HKSL00HKG and LMMF00MTQ, 13 of them under 35 degrees of elevation. The geometry-free step is under 3 cm at 16 and 6 to 9 cm at 3. A slip that moves the wide lane by one cycle and the geometry-free combination by under 3 cm moves the ionosphere-free phase by 0.76 m or more, and the test of that phase was silent.
- **Seven flagged links are held later at other integers.** Each was released by a slip of its own first, three of them the breaks above, the others 17 to 36 minutes after the flag.

**Outcome:** no such flag was a slip that a held integer survived, so on these days a release on it would have answered more than 1,100 flags for nothing. This speaks against decision 2 of card SDM as a release. **Not read:** the second half of that question, loss-of-lock flags at a station whose flags chatter. Programs and outputs: `D:/GnssProcessorSupport/gates/earthquake_r46/stop_quake/` (`mwflags.py`, `mwflags_all.txt`, `mw_look.txt`). Read once.
