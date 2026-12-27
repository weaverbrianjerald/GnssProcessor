# ARNS: users on the network's integer stream (the series ARNF to ARNJ, consolidated)

**STATUS**

- **id:** ARNS
- **topic:** user-ar
- **status:** open
- **summary:** One card in place of the last five cards of the ARN series (ARNF, ARNG, ARNH, ARNI, ARNJ, 2026-11-15 to 2026-11-17), each opened when its predecessor neared the 60 KB bar: the user side of network integer fixing, graded on users replayed on the builder's streams. The series ended with an adopted package (settled flags by the largest tied set with a wait of 10 emissions, unsettled steps, GPS band 1 on L1C, a decision cap of 12, exact epoch time, the loss-of-lock mask 3 at the fixing users), armed in the reference files since 2026-11-19 (card IRM), and with the open items of section 3. The five cards are in the record, unchanged; the earlier cards ARN to ARNE were closed there on 2026-11-20.
- **dates:** 2026-11-15 to 2026-11-17 (the replaced cards); consolidated 2026-12-01
- **source:** the replaced cards (section 5), the ledger `docs/CONFIG_promotion_ledger.json` and the reference files `config/golden/golden_{field,sim}_refound.json` read on 2026-12-01, and the later user cards named in section 3; extraction notes `D:/GnssProcessorSupport/gates/cards_consolidate/digest_arn.md`.

**Outcome.** A stream that does not signal its steps gives users unsignalled steps of about one narrow-lane cycle on the families the network does not hold; a step declaration, release increments and settled flags remove them for a user that waits, and a user that carries no phase of an unsettled satellite is safe where one that only waits for the flag is not. On the final candidate arm a fixing user of both systems reached 15, 11, 8 and 7 mm (DOY 144) and 13, 10, 9 and 8 mm (DOY 145) in hours 3 to 6, with no wrong hold in 255,781 held pair-epochs, and kept its accuracy over two whole days. The adopted package is armed in the reference files. The open items are listed in section 3.

> Results are appended TO THIS FILE, below the text, under dated headings. Each replaced card still takes results in the record.

---

## 1. What is true now

1. **The bench.** A user at a network receiver was graded against the network's whole numbers and against its own float sibling. Where the user's receiver model matches the stream, the wide lane is never wrong and the narrow lane follows (wide lane 99.9 %, narrow lane 98.0 % in hours 4 to 6); the user's own fixing is right in 99.9 % of verified holds with partial fixing off (ARNF sections 9, 12, 13).
2. **Unsignalled steps.** With network integer fixing at the formal sigma and the bad-epoch response, the held family (Galileo L1X/L5X) takes no fractional and no whole-cycle step from hour 1; the families not held step by about one narrow-lane cycle up to 18 times per satellite-hour with no discontinuity signal, and that, not the wet delays, kept users of both systems from integers (ARNF section 3 and Outcome).
3. **Declaration and flags.** A float user of both systems gains from the declared stream from hour 2; a fixing user that only waits for the flag is not safe (94.5 % and 91.8 % of verified holds right, bar 99.5 %); a user that carries no phase of an unsettled satellite reached 22.4, 14.8, 11.6 and 9.8 mm in hours 3 to 6 (ARNG sections 3.5 and 8.8). The emitter rule `network.ring_fix.unsettled_steps` does this at the source (ARNG section 9, ARNH section 11).
4. **The GPS signal of no held family.** A GPS signal tracked beside the held pair (L1W at 11 of 28 receivers) was carried on a drifting level and caused the DOY 145 failure; with GPS band 1 on L1C, 86 to 89 % of GPS links are tied from hour 3, every network receiver holds GPS pairs, and a GPS-only user is at 9 to 20 mm in hours 3 to 6 (ARNG sections 11.5 and 12; ARNH sections 7, 10, 14).
5. **The flag rule.** The flag on the largest tied set (rule L) with a wait of 10 emissions removes the two flagless hours of DOY 145 under the datum-receiver rule; the agreement rule (rule C) gives no gain and was not adopted (ARNH sections 2 and 8).
6. **The final candidate arm.** Flags by rule L with a wait of 10, unsettled steps with and without a held family, GPS band 1 on L1C, a decision cap of 12 and three held families pass every pre-registered bar on two days: at 28 network receivers 15, 11, 8, 7 mm (DOY 144) and 13, 10, 9, 8 mm (DOY 145) in hours 3 to 6, at 11 independent receivers 16, 10, 11, 9 and 13, 12, 9, 8 mm, no wrong hold in 255,781 held pair-epochs (ARNH sections 11.1 to 11.3). A user joining a running network is under 10 cm after 12 to 21 minutes and at 12 to 14 mm in its second hour (ARNH section 16).
7. **Exact epoch time.** Every calendar-parsed epoch was rounded through a double Julian date by up to 19.7 microseconds (a sawtooth of period 675 s). With `processing.exact_epoch_time` the users stay within 1 mm from hour 3 in 47 of 48 hourly cells, hold 285,731 pair-epochs with none wrong, move 20 to 30 % less from epoch to epoch and fix about 10 minutes earlier (ARNI section 8).
8. **Loss of lock at the Leica receivers.** The Leica receivers report loss-of-lock value 4 on Galileo L1C at every epoch (bit 2 is the tracking mode, not a loss of lock); `estimation.cycle_slip.lli_slip_mask` 3 repairs it at the fixing users, at a measured cost of 3.6 and 3.9 mm in hours 5 and 6 of DOY 145 at four receivers (ARNI sections 5 and 7).
9. **Whole days.** On DOY 146 and 147 the users keep their accuracy for 24 hours: the 28 network receivers at 15 and 10 mm in hour 3 and 4 to 9 mm from hour 6, fixing ahead of float in every hour, the 11 receivers outside under 16 mm from hour 3 (ARNJ section 6).
10. **A correction to ARNJ.** ARNJ's "no hold wrong by the float check in 1.24 million held pair-epochs" cannot see a hold taken without a code bias: card [CBG](../../record/cards/user-ar/CBG-USER-CODE-BIAS-GAP.md) counts 607 wrong epochs in 1.57 million Galileo held satellite-epochs of the day-long users, all from a missing code bias, and its response (`network.closed_loop.code_bias_gap_response` full) is armed in the reference files.
11. **Corrections inside the series.** ARNF sections 5 and 8 and 14 to 16 are superseded by its sections 11, 18 and 19: the remedy at a re-host as first built held wrong integers on DOY 144, and its narrowed form (`network.ring_fix.rehost_keep_carry`) reads zero on both days.

## 2. What is armed, and where

Read on 2026-12-01 from the ledger and from `golden_field_refound.json` and `golden_sim_refound.json` (the same value in both); armed there by card IRM on 2026-11-19.

| Key | Ledger | Reference files | Card |
| --- | --- | --- | --- |
| `network.ring_fix.settled_flags` | RECOMMEND_SCOPED | true | ARNF, ARNH |
| `network.ring_fix.settled_rule` | RECOMMEND_SCOPED | largest | ARNH |
| `network.ring_fix.settled_wait_emissions` | RECOMMEND_SCOPED | 10 | ARNH |
| `network.ring_fix.unsettled_steps`, `unsettled_steps_unheld` | RECOMMEND_SCOPED | true | ARNG, ARNH |
| `network.ring_fix.max_decisions_per_epoch` | RECOMMEND_SCOPED | 12 | ARNF |
| `network.ring_fix.sigma_scale` | RECOMMEND_SCOPED | 1.0 | ARNF |
| `network.ring_fix.rehost_keep_carry` | RECOMMEND_SCOPED | true | ARNF |
| `network.disc_step_class_pairs` | RECOMMEND_SCOPED | `["E:L1C/L5Q","E:L1X/L5X","G:L1C/L2W","G:L1W/L2W"]` | ARNF, ARNG |
| `network.require_signal_integer_for_ar` | ARMED | true | ARNF |
| `processing.exact_epoch_time` | RECOMMEND_SCOPED | true | ARNI |
| `estimation.cycle_slip.lli_slip_mask` | RECOMMEND_SCOPED | 3 | ARNI |
| GPS band 1 on L1C (`processing.signal_priorities`) | no row by that name | C1C and L1C before C1W and L1W | ARNG, ARNH |
| `estimation.ambiguity_resolution.enable_partial_ar` | no row | false | ARNF |
| `network.ring_fix.continuity_guard_cyc` | UNVALIDATED | absent | ARNG item G5 |

## 3. What is open

Items the series left open, owed or failing, one line each with its source. "Carried" names the card that holds the item now.

1. **The user's first hour.** Users started with the network read 383 to 598 mm in hour 1 on the final arm (ARNH section 11.1); joining users are at 36 to 50 mm in their own first hour (ARNH section 16). Open for the started-with-network case.
2. **Receivers whose float never reaches whole numbers** (CIBG, WUH2, YKRO00CIV; ARNF section 17). Open.
3. **The two-start audit at the decision cap of 12** (ARNF section 20). Open.
4. **SCRZ at 1 m with Galileo alone** (ARNF section 4); SCRZ is among the Leica receivers with loss-of-lock value 4 (ARNI section 5); the link is not stated. Open.
5. **Receivers over 15 mm on the final arm** (LCK4, LMMF, UTQI, QUIN; ARNH section 11.4). UTQI stays untraced (card UFA names a UTQI wrong hold); LCK400IND's offset is an elevation-dependent error at the station (15 degrees: -30.6 mm, 10 degrees: +0.8 mm; ARNJ section 5), the mask-10 read is in card NRF part 10 section 85, not adopted; the reference files keep 15 degrees. Open.
6. **The tree-edge waiver.** The "wide lane never off" bar is waived for a satellite at the receiver hosting its tree edge (BOGT00COL E18, KOKV00USA E14, both eccentric-orbit satellites); which of user and network is right there is untested (ARNH sections 3 and 16). Open.
7. **The float offset at the Leica receivers** (WTZR00DEU Galileo-alone float 31 to 38 mm in hours 4 to 6 of DOY 145; REYK00ISL, WROC00POL), with code sigma, antenna type, a receiver constant and restarts ruled out (ARNI section 7). Open.
8. **PALM00ATA never converges with Galileo alone** (406 and 1,528 mm; 3,628 L1C resets in six hours; ARNI section 7). Open.
9. **Flagged Galileo segments over 0.15 cycle**, 26.7 against 14.4 % on DOY 145 (opposite on DOY 144), accepted as scatter (ARNI section 8). Open.
10. **Bar 7 of the whole day fails:** joining users with a first fix within two hours miss the count at five of ten start hours; one GPS pair a fifth of a cycle off trips `nl_max_per_pair_frac` 0.15 and holds back the whole first fix (ARNJ section 6; card NRF part 11 section 91.2). Open.
11. **The DOY 146 whole-day hold totals** are the builder's; the users' resolver logs keep only the last 15 to 17 hours (ARNJ section 6). Open.
12. **A satellite-wide half-cycle code-phase disagreement** of the network's biases (E11, E19, 106 segments, 7,741 epochs) is not counted as wrong (card CBG section 7). Open.
13. **No way out of a wrong user hold**, and the user's formal sigma 5 to 8 times smaller than its error in the first hours (ARNF sections 12, 13, 17; ARNG section 8.4). Carried by card [UFA](../../refound/UFA_user_fixing_audit_2026-11-18.md) (the self-confirming hold) and the trace design of card UHT (now in card SCA).
14. **A flagged satellite that walks** (E05 moves 0.42 cycle in five hours under constant counters; E30 a third of a cycle in three hours with both flags up; ARNG section 4, ARNJ section 7). The continuity guard `network.ring_fix.continuity_guard_cyc` is built (card NRF part 11 section 90), UNVALIDATED and off; the choice of a consensus datum is the author's. Carried.
15. **The second Galileo family's flagged levels move on DOY 144** (ARNH sections 11.4, 15, 17); the two families carry one level per satellite in the ionosphere-free and wide-lane directions (ARNJ section 7). Carried by card NRF part 9 sections 75 to 75.2; the single Galileo network (`network.phase_families`) is armed.
16. **Bar 5 of the whole day fails:** the Galileo reference satellite changes too often at the receivers of the L1C/L5Q family (ARNJ sections 6 and 7; card NRF part 11 sections 91 to 93.1). Carried by card [URS](URS-USER-RESOLVER-STAGES.md) (the reference switching, drafted, not built).
17. **A Galileo wide-lane error the float check cannot see** (548 held pair-epochs on DOY 146, 0.09 %; 204 on DOY 147; the pair (3, 4) on E1/E5a costs 5.6 mm and 0.051 narrow-lane cycle; ARNJ section 6). The same mechanism is named by card UFA (a wide lane admitted by the code test alone); not repaired.
18. **The third frequency at the user:** a third-frequency run carries a wrong cycle at the user; no third-signal integer on observed data until the cause is found (ARNI sections 4 and 6; card NRF part 9 sections 79.1 and 79.2). Carried by card NRF.
19. **Receiver-satellite code-bias states cannot be tried in the replay users** (ARNI section 7). Carried by card [RSCB](RSCB-USER-RECEIVER-SATELLITE-CODE-BIAS.md).
20. **The first fix comes 28 to 52 minutes after start**, later than the float's own convergence (ARNH section 16). Carried by card [IOF](IOF-USER-IONOSPHERE-FROM-NETWORK.md) (the network's ionosphere at the user).

## 4. Where the evidence is

The run folders are under `D:/GnssProcessorSupport/runs_nom/` (builder streams `_rap_o2*`, `_rap_o5*` to `_rap_o10*`, `_rap_f11*` to `_rap_f13*`, `_rap_u12*`, `_rap_l12*`, `_rap_p12*`, `_rap_x14*`, `_rap_k1t_n144`, `_rap_d24*`; user replays `_rap_nw_*`); the tools and grades are under `D:/GnssProcessorSupport/presentation/agu26/fixing_control/` (`tools/`, `grades_arnd/<set>/`). Each replaced card names its own runs, labels and tools in its sections; the builder's side is card NRF parts 5 to 11 (branch `irdu/user-integers`). The predecessors ARN, ARNB, ARNC, ARND and ARNE are in `docs/record/cards/user-ar/`.

## 5. The replaced cards

Each moved, whole and unchanged in its text, into `docs/record/cards/user-ar/` in the commit that filed this card; its STATUS reads `superseded`.

| Card | File | What it holds |
| --- | --- | --- |
| ARNF | [ARNF-USERS-ON-THE-HELD-STREAM.md](../../record/cards/user-ar/ARNF-USERS-ON-THE-HELD-STREAM.md) | Users on the streams with the bad-epoch response, the stream read without a user, the user bench against the network's whole numbers, the remedy at a re-host. |
| ARNG | [ARNG-USERS-ON-THE-DECLARED-STREAM.md](../../record/cards/user-ar/ARNG-USERS-ON-THE-DECLARED-STREAM.md) | Users on the stream that declares its steps and flags settled signals; the GPS signal of no held family. |
| ARNH | [ARNH-USERS-UNDER-THE-FLAG-RULES.md](../../record/cards/user-ar/ARNH-USERS-UNDER-THE-FLAG-RULES.md) | The flag rules at the user, GPS on L1C, the final candidate arm and its bars, users joining a running network. |
| ARNI | [ARNI-EXACT-EPOCH-TIME-AT-THE-USER.md](../../record/cards/user-ar/ARNI-EXACT-EPOCH-TIME-AT-THE-USER.md) | The exact epoch time at the user, the third-frequency run, the loss-of-lock mask at the Leica receivers. |
| ARNJ | [ARNJ-USERS-ON-A-24-HOUR-DAY.md](../../record/cards/user-ar/ARNJ-USERS-ON-A-24-HOUR-DAY.md) | Users on two whole days (DOY 146 and 147), joining users, the offset between the two Galileo families. |
