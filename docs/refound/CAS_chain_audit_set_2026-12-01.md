# CAS: the chain and ring-fix audit set of 2026-11-18, consolidated

**STATUS**

- **id:** CAS
- **topic:** network-vehicle
- **status:** open
- **summary:** One card in place of six cards (eight files) of the post-reset program of 2026-11-18 on the network's chain datum and ring fix: the audit and its refactor (CHA, three files), the review of the branch that carried it (BRV), and four design or decision papers that followed from it (NSF, the native signal family; P3L, the host at a released re-host; CGL, a causal group-delay latch; XRS, the exact resume). The refactor S1 to S12 and the review's saved-state repairs are in main; the four designs are not built; the decisions listed in section 3 are the author's. The six cards are in the record, unchanged.
- **dates:** 2026-11-18 to 2026-11-20 (the replaced cards); consolidated 2026-12-01
- **source:** the replaced cards (section 5), each commit they name checked as an ancestor of main 98a05f7 (`git merge-base --is-ancestor`), the ledger `docs/CONFIG_promotion_ledger.json` and the reference files `config/golden/golden_{field,sim}_refound.json` read on 2026-12-01; extraction notes `D:/GnssProcessorSupport/gates/cards_consolidate/digest_chain.md`.

**Outcome.** The audit found the chain and the ring fix in about 12,800 lines of twelve files, with seven rules owned in more than one place. The refactor S1 to S12 gave each concept one owner at identical output, with one stated move (S8 (b), behind `network.ring_fix.entry_revalidate`, now armed), and ends in the onboarding page `docs/onboarding/09_chain_and_ring_fix.md`; all of it is in main. The review's saved-state repairs R1, R4 and R9 are in main, and its tracking-break finding became `network.ring_fix.resume_response` (release, armed). The native family, the host rule, the causal latch and option C of the exact resume are not built.

> Results are appended TO THIS FILE, below the text, under dated headings. Each replaced card still takes results in the record.

---

## 1. What is true now

1. **The refactor is in main.** Steps S1 to S11 of card CHA, with S7 (a), S7 (b), the chain dump and the posture step, are ancestors of main 98a05f7: S1 `0ab87eb`, S2 `be0f6db`, S3 `495d5ca`, S4 `5a98185`, S5 `e1bdc05`, S6 `0783ad1`, S8 (a) `8d71321`, S8 (b) `12ecc70`, S9 `700a0b7`, S7 (a) `5e033d8`, posture step `b98f983`, S7 (b) `7fb0737`, dump `8110c4c`, S10 `1de8d40`, S11 `7b93f54`. S12 is the onboarding page, added by `1b76e5a` (2026-11-19). Every step moved no product or trace on its controls except S8 (b), whose move was stated before it ran (CHA part 2 section 5; CHA part 3, gate rows).
2. **What the refactor settled.** A held entry's step has one owner (`chainEntryStep`, S8 (a)); keep-carry asks the cut's entry check when `network.ring_fix.entry_revalidate` is on (S8 (b): 172 kept re-hosts checked on the control `n147e`, none refused); each piece of chain state is written in one place (S9); the ring fix's 59 state members are declared in `kRunFields` (S7 (a)); the arc key and the satellite-band key are split with one owner (S6); the long seams are cut into stages (S10). Milestone C passed (seven controls, the Debug suite with no failure, the whole of DOY 147 identical); milestone D's short part passed (six controls, the Debug suite 4,451 cases, 0 failed); its whole-day run waited for the author's word and is not recorded as run (CHA part 3).
3. **The review's repairs are in main.** BRV reviewed 68 code, test and build files from `e5a7e44` to `7fb0737`: three HIGH findings (R1 restored pin lives judged against a cold arc ledger; R2 one-epoch gap evidence letting a held integer cross an unmeasured break; R3 a held link without a chord record released only by the monitor), thirteen MEDIUM, twenty LOW. R1, R4 and R9 were repaired in `b7f7edd` (in main; card NRF part 18 section 125.2); R14 was not built; R2 was answered by `network.ring_fix.resume_response` (BRV, section "2026-11-20: decisions 3 and 8 answered"). The other findings are not recorded as repaired.
4. **The adopted configuration on the points the audit raised.** In the configuration the audit ran (`d24_n147`), the pair family held for GPS only and Galileo was elected per signal (CHA part 2, note on section 3). With the single Galileo network, Galileo shows two signals of different bands and forms a pair, so a per-signal election on the adopted configuration is not shown to occur (card [CNN](../record/refound/CNN_counted_not_named_2026-11-18.md), Outcome). The single Galileo network (`network.phase_families`, `network.phase_family_codes`) is armed in both reference files; `network.disc_step_class_pairs` still lists the member pair `E:L1X/L5X` (BRV finding R17).
5. **The designs are not built.** The native signal family and its member code term (NSF, proposed key `network.member_code_bias`), the host rule at a released re-host (P3L, proposed key `network.ring_fix.rehost_consensus`) and the causal group-delay latch (CGL, proposed key `network.sat_gf_latch`) have no code and no ledger row. P3L concludes "no build now" until the five-day read of the single Galileo network counts single-link re-hosts and a simulator bed produces the case.
6. **The exact resume.** XRS found that a resumed run restored the chain's memory and its held integers but not the per-station state under them (wind-up accumulator restarted at the principal value: 28 arcs a whole cycle off on n147; slip detectors cold: 208 geometry-free flags against 42 in the first 20 epochs), so restored integers sat a turn off. The manager accepted its option A on 2026-11-19 as the basis of the build (card NRF part 19 section 127). Parts of option A were built later as the station memory section of card [WRS](../cards/harness/WRS-WARM-RESUME-REFERENCE.md) (keys default off), and card [RSG](../record/cards/harness/RSG-RESUME-HOLD-GUARD.md) (in main through 98a05f7) refuses a resume without that section under accumulated wind-up. Option C (the per-station covariance) is not built.

## 2. What is armed, and where

Values read on 2026-12-01 from the ledger and from `config/golden/golden_field_refound.json` and `golden_sim_refound.json` (the same value in both).

| Key | Ledger verdict | Reference files | Card |
| --- | --- | --- | --- |
| `network.ring_fix.entry_revalidate` | RECOMMEND_SCOPED | true | CHA S8 (b) |
| `network.ring_fix.rehost_keep_carry` | RECOMMEND_SCOPED | true | CHA, P3L |
| `network.ring_fix.resume_response` | RECOMMEND_SCOPED | release | BRV decision 3 (built under card NRF section 130) |
| `network.phase_families` | RECOMMEND_SCOPED | `["E:L1X>L1C","E:L5X>L5Q"]` | CHA, NSF |
| `network.phase_family_codes` | RECOMMEND_SCOPED | true | CHA posture step, BRV decision 5 |
| `network.disc_step_class_pairs` | RECOMMEND_SCOPED | `["E:L1C/L5Q","E:L1X/L5X","G:L1C/L2W","G:L1W/L2W"]` | BRV decision 6 |
| `network.state_snapshot_chain_capture`, `network.resume_chain_restore` | UNVALIDATED | absent (off) | CHA S7 (b), XRS |
| `network.state_snapshot_station_memory_capture`, `network.resume_station_memory_restore` | RECOMMEND_SCOPED | absent (off) | XRS option A, built under WRS |
| `network.member_code_bias`, `network.ring_fix.rehost_consensus`, `network.sat_gf_latch` | no row | absent (not built) | NSF, P3L, CGL |

The chain's own keys (`network.phase_datum_eq34` and its family, event rows, carry shift and receiver phase bias in the block) and the ring fix's armed set are listed with their verdicts in [the onboarding page](../onboarding/09_chain_and_ring_fix.md) and in `CLAUDE.md`.

## 3. What is open: the decisions put to the author

One line per item, numbered as in the replaced card. "Open" means no ruling is recorded in the cards; where something was built without a recorded ruling, the line says so.

**CHA: the rule changes the audit suggested** (CHA part 2, milestone A; part 3, rule changes 11 and 12)

1. P1, P2: decide a held entry's step once and ask the entry check on the keep-carry path. Built as S8 (b) behind `network.ring_fix.entry_revalidate`, armed since 2026-11-19 (card IRM). Answered.
2. P3: pin a re-host from the satellite's converged links instead of through one link. Open; taken up by P3L (no build now).
3. The slip latch of the usable entry read on one band (ring-fix cut) or on both (chain). Open (also BRV R15 and decision 4).
4. P9: persist the cold start's chain fields for a resumed run. Built as S7 (b) behind two UNVALIDATED keys, off; XRS recommends both stay off until option A lands. Open as a ruling.
5. P11: one chord table per epoch (would move the observatory's trace). Open.
6. P12: choose the walk's station order on purpose (S11 only named and pinned it). Open.
7. P13: lead edges take the new-edge test (`network.ring_fix.reattach`, `cascade_tree` off). Open.
8. P14: a near-null pair derived from the frequencies, with its own release cause (`network.ring_fix.nn_guard` KEEP_OFF). Open.
9. The held family defined once (the stream's flags count cascade thirds, the emitter's families do not). Open.
10. P15: rename the knob name that means two keys; declined in S2 for its 25 files outside the chain, "a rename at a merge point". Open.
11. Rule change 11: a causal group-delay latch, default off; designed in CGL. Open.
12. Rule change 12: an exact resume of the whole solve, with the phase wind-up accumulator. The manager accepted XRS as the basis of the build; parts built under WRS; arming is the author's ruling. Open.
13. A member term the network estimates but does not put on the corrections leaves a user of that receiver class without it: the alternative is a record per satellite, band and class on the stream (carried into NSF decision 6 and card SRP item 10). Open.
14. The place of the native build of the phase family: the manager, 2026-11-18, after two design packages (the native family, NSF; the joint network mathematics, card JNM) and the author's decision. Answered by the manager.

**BRV: decisions for the author** (BRV, "Decisions for the author" and "2026-11-20")

1. Whether the R1 and R9 repairs come before any run of card NRF section 125. The card marks it open; the repairs were built in `b7f7edd` before those runs (NRF part 18 section 125.2) with no ruling recorded.
2. The fingerprint rule for the capture and restore pair (R4). The card marks it open; the second form (chain memory tokens out of the whole-resume fingerprint, the section with its own header fingerprint) was built in `b7f7edd`.
3. Release or re-validate a held link on an unmeasured or unclean resumption of its own (station, satellite). Answered 2026-11-20: release, armed (`network.ring_fix.resume_response`).
4. Whether the keep-carry reach of `entry_revalidate` (R6) gets its own key; whether cascade keeps (R7) and the cut's one-band latch (R15) join the entry check. Open.
5. Whether copied code-bias records are declared on the stream (R8), and whether `network.phase_family_codes` stays armed until then. Open (card SRP item 10 recommends declared copies).
6. Whether `E:L1X/L5X` leaves `network.disc_step_class_pairs`, and whether the loader refuses member entries there and in the family pairs as it does in `network.ring_fix.pairs` (R17). Open.
7. Whether the phase-family check compares the signal band rather than the band digit (R10) and refuses chains and many-to-one rows (R23). Open.
8. Merge now with the saved-state keys off, or hold for the repairs. Answered by the merges of 2026-11-19 and 2026-11-20 with the keys off.

**NSF: the native signal family and the member code term** (NSF, "Decisions for the author", all standing after its corrections)

1. Whether to build the member term before the five-day read and before bar b of the native family.
2. Class scope (Trimble first or every make; make, model or firmware; whether the Leica pilot group is split).
3. The geometry-free part: zero by construction, released through held wide lanes, or seeded from a table.
4. The zero-sum form: over every carried column of the class, or time-linked and re-levelled at each class change.
5. The value of q (at most about 1e-9 m2/s) and the prior sigma (at most 5 cm plus margin).
6. Users: network-only, or a record per (satellite, band, class) on the stream.
7. The native intake as a new value of the table key or a separate key.
8. GPS: lifting the refusal of files that declare both a member and its identity where every receiver tracks both signals.
9. The order: the chain audit's later entry (native build after the author's decision) over card NRF section 123 item (d).

All open. Owed by NSF: the rank check on the real datum rows, the column-motion bar and the windowed drift test.

**P3L: the host at a released re-host** (P3L, "Decisions for the author")

1. Accept "no build now", with the five-day read and the `simb_hand` bed as the conditions for a build and the proposed threshold (more than 5 re-hosts a day at 0.10 cycle or more from three agreeing links, or one followed by more than 30 min unflagged).
2. Whether this narrower form falls under the parking of `network.ring_fix.reattach` (2026-11-17).
3. If the read shows P3 small, record it as inert under the single network and close it on that read.
4. Whether the RehostCertified row should come ahead of this rule once P11 is resolved.
5. Whether the tie-break uses remaining life (needs a second arc-life reader; `held_first_by_life` is parked).
6. Whether the bed also covers the birth-pin route of card NRF section 103.2.

All open.

**CGL: the causal group-delay latch** (CGL, "Decisions for the author", with the ninth added by its corrections)

1. Whether to build rule change 11 at all, now that S7 (b) saves the latch.
2. Variant A (`first_use`) as the rule; variant B (follow each broadcast change: about 60 steps on DOY 146) not built.
3. Availability by transmission time inside the new rule only.
4. At a day start some Galileo records are not available for up to about 45 minutes (DOY 146: 6 of 30 satellites wait 470 to 2,670 s): merge the previous day's navigation file, accept the counted fallback, or hold the satellites out.
5. In a stream, which hold-out mechanism a satellite with no available record reuses.
6. Whether to reserve the value `running` in the enumeration now.
7. Whether to run the 5 h GPS check on DOY 146 before adoption.
8. Whether a detector of a true geometry-free code jump of one satellite becomes its own design (an invariant 1 gap).
9. Whether the held value extends the `GD` line of the chain memory section or `GD` moves to the satellite table as its one owner.

All open.

**XRS: the exact resume** (XRS sections 7 and 8; no numbered decision list)

1. Option A in stages (wind-up accumulator; slip history with the epoch clocks continued, remedy R1; wide-lane and IF state only if needed). Build accepted by the manager on 2026-11-19 and partly done under WRS; arming open. Whether R1 was built is not stated.
2. Until A lands both chain memory keys stay off (true today); whether a service resume should refloat the carries meanwhile is open.
3. Option C (the per-station covariance) as a later separate decision with its own card. Open.
4. With A's engine: the latch's own window restored and station-ordered audit lines; whether line order belongs to "identical" is the author's ruling. Open.

## 4. Owed items named by the cards

- A line naming each constellation that falls back from the pair family to the per-signal election, with the run-end count split by constellation (CHA part 2, note on the pair family). Not recorded as built.
- A key forming one pair family per `network.ring_fix.pairs` entry (about 200 lines in 9 files; card IRD step IRD-3), taken up by card NRF section 121 (CHA part 2, milestone B).
- The unit test that calls the epoch form of `networkElectChainDatum` (CHA part 3, S10).
- The whole-day run of milestone D on the S11 engine, `_rap_chaD11_d24_n147`, on the author's word (CHA part 3).
- Four candidates that need a test, inferred and not shown on data (CHA part 2, end of section 4): a seed-deferred pin leaving 0 in `new_prev_target` for a station dropped from the solve; keep-carry decided per band in a pair family; `entry_revalidate` without the slip layer's qualification pass refusing every resumed entry; a link held in two configured families sharing a signal reading the first family's integer.
- BRV section 6 (what a merge into main would still need, items 1 to 8) and its "Not checked" list, for example how often R2 or R3 occurs on observed data.
- P3L: the five-day read of re-hosts onto unheld links, the `simb_hand` bed and the clean bed `m1_c`.
- XRS section 8: the seam comparison rests on one snapshot epoch; the second resumed epoch's prior-residual rows are not attributed.

## 5. The replaced cards

Each moved, whole and unchanged in its text, into `docs/record/refound/` in the commit that filed this card; its STATUS reads `superseded`.

| Card | File | What it holds |
| --- | --- | --- |
| CHA | [CHA_chain_audit_2026-11-18.md](../record/refound/CHA_chain_audit_2026-11-18.md) | The map of the chain and ring fix in epoch order and the identities their keys name. |
| CHA part 2 | [CHA_chain_audit_2026-11-18_part2.md](../record/refound/CHA_chain_audit_2026-11-18_part2.md) | The rules as one table, the defects in priority order, the refactor plan, what it enables, steps S1 to S6. |
| CHA part 3 | [CHA_chain_audit_2026-11-18_part3.md](../record/refound/CHA_chain_audit_2026-11-18_part3.md) | Steps S7 to S12, milestones C and D, rule changes 11 and 12, the native build's design note. |
| BRV | [BRV_branch_since_main_review_2026-11-18.md](../record/refound/BRV_branch_since_main_review_2026-11-18.md) | The review of `e5a7e44` to `7fb0737`: findings R1 to R36, X1, X2, eight decisions. |
| NSF | [NSF_native_signal_family_2026-11-18.md](../record/refound/NSF_native_signal_family_2026-11-18.md) | The native Galileo phase family and the member code term per (satellite, receiver make). |
| P3L | [P3L_level_at_link_end_2026-11-18.md](../record/refound/P3L_level_at_link_end_2026-11-18.md) | The host choice at a released re-host; no build now. |
| CGL | [CGL_causal_group_delay_latch_2026-11-18.md](../record/refound/CGL_causal_group_delay_latch_2026-11-18.md) | The causal group-delay latch (variant A, `first_use`) and every read past the served epoch. |
| XRS | [XRS_exact_resume_2026-11-19.md](../record/refound/XRS_exact_resume_2026-11-19.md) | What an exact warm resume must carry, its size, options A, B and C. |

Related cards that stay in the working set: [WRS](../cards/harness/WRS-WARM-RESUME-REFERENCE.md) (the warm resume as built), [JNM](JNM_joint_network_mathematics_2026-11-18.md) (the joint network mathematics, the second design package of CHA item 14) and card NRF (parts 17 to 20), where the graded runs of these steps are recorded.

## 2026-12-22: item 4 of the exact resume, the station-ordered audit lines

Built, not merged: branch `net/station-lines-in-order-2026-12-22` (`2177e38`). The station's model hands the lines "Canonical signals audited for" to the slip scan, which logs
them after its parallel loop, in the roster's order and with the epoch's time; the two lines a station writes at its first epoch go the same way. The other parallel
loops were searched as the item's source asks (card XRS, section 6): none writes a line in a run on the reference files. Two legs from one seed should then write
equal logs, so the ruling whether the order of lines belongs to "identical" is no longer needed for them. Record: card
[MNR2](../cards/tooling/MNR2-BATCHES-C-ON.md), the section of the same date. The other half of the item, the latch's own window restored, stays open.

## 2026-12-27: item 3 of the open decisions, the entry link's slip read on one band: the code stays

**Ruled (the managing session, 2026-12-27):** the test in `networkRingFixHoldCuts` stays as it is, with the reason beside it. Nothing passes it in a configuration of the reference files.

**Why.** Every reference file with the ring fix sets `network.phase_datum_eq34_family` to `pair`, so one tree serves both bands. A slipped arc that becomes a tree edge is released on its slipped band with an
unknown step (`applySlipRow`). A held pair with one band of unknown step is released, and so is every held link across the cut (`ringFixApplyCuts`). The verdict on the band without the slip has no effect.

**Counted** in the 18 network runs of rerun E (`runs_rE`: eight days of 2026 and the simulator, GPS alone and GPS with Galileo, 6 h each):

| | |
| --- | --- |
| Cuts (a tree edge released, its moved side re-referenced) | 742, of them 739 on both bands |
| Of these, the entry link slipped at the same epoch | 23, all 23 cut on both bands |
| Of the 23, the entry link was held | 3 (URUM00CHN G05 and URUM00CHN E05 on day 155, HKSL00HKG E13 on day 154): all released, `step=unknown` |
| Held links that became tree edges | 4,569, none with a slip or a refused entry of the same link at that epoch |
| Control of the count: held links released for a slip whose slip row is found | 2,438 of 2,440 |

A slip is a row `gf_jump`, `lli_slip`, `mw_wl_slip`, `if_slip`, `refsat_reset` or `reentry_relevel` of `network_events.csv` with a response (rows marked `diagnostic` left out in the count of the cuts). Readers and
tables: `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/entry12/`, `count_cuts` and `count_entries`.

**What stays open.** The loader allows the ring fix without the pair family. One band can then be cut alone, and a slip on the other band does not count at the entry link. No reference file does this. It stands
in [LEFT_OFF.md](../LEFT_OFF.md) among the faults found and not mended. The mend would ask both signals, as the chain does (`chainHeldLinkUsable`); it may change counters of the record in the three cases above.
