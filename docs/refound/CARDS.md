# The open and parked cards

Every open, parked and reference card of the working set, one line each. Program cards of the network
re-founding ([NETWORK_REFOUNDING_2026-09-14.md](NETWORK_REFOUNDING_2026-09-14.md)) live in this folder;
other cards live in `docs/cards/<topic>/`. Closed and superseded cards are in the record, listed in
[record/refound/CARDS.md](../record/refound/CARDS.md) and [record/refound/CARDS_part2.md](../record/refound/CARDS_part2.md).
The current posture, the reference configurations and the baseline are in `CLAUDE.md` (section
"Network runs: start from a golden").

The entries are in reading order for a newcomer, in six groups: the network's integer program and
its posture (NRF to PIV); events and admissions at the network (GLM to NBF); the user side (ARNS to
IBW); the stream, quality control and events (SCA to SMX); configuration, tools and infrastructure
(CFA to SSR-BIAS-SIGN); L5 and the parked add-backs (L5B to SCU); then the reference card JNM. A new
card is pre-registered by appending its entry at the end (rule 3 of [the index](../INDEX.md)); when
it closes, `python scripts/docs_record.py close <card>` moves the card into the record and its entry
to [the record's card list](../record/refound/CARDS_part2.md). The cards of work in progress on
branches not yet merged into `main` appear here when their branches land.

- [NRF](NRF_network_ring_fixing_2026-11-14.md): open, 2026-11-14: network integer fixing ring by ring from the chain's root; armed in the reference files since 2026-11-19; results in parts 2 to 20.
- [IRD](IRD_integer_recovering_datum_2026-10-13.md): open, 2026-10-13: the integer-recovering datum on the eq34 chain (derivation, event table, bars); the chain with its six event rows is the reference phase datum since 2026-11-19.
- [IRDB](IRDB_integer_recovering_datum_continued_2026-10-30.md): open, 2026-10-30: IRD continued: the IRD-1 instruments, the IRD-2 stop and its bisection.
- [IRDC](IRDC_integer_recovering_datum_events_2026-11-02.md): open, 2026-11-02: IRD continued: the stop's event causes, IRD-3 (pair family), the certification rulings, IRD-4's kept row.
- [IRDD](IRDD_integer_recovering_datum_rows_2026-11-03.md): open, 2026-11-03: IRD continued: the cold pin behind the epoch-88 divergence; the returning, rehost and root rows.
- [IRDE](IRDE_integer_recovering_datum_slip_2026-11-06.md): open, 2026-11-06: IRD continued: the slip and merge_split rows; the receiver floor behind metre-level wet delays; D0 and D-N are the author's.
- [CAS](CAS_chain_audit_set_2026-12-01.md): open, 2026-12-01: the chain and ring-fix audit set (CHA, BRV, NSF, P3L, CGL, XRS): refactor S1 to S12 in main; four designs not built; the author's decisions listed.
- [BER](BER_bad_epoch_response_2026-11-15.md): open, 2026-11-15: the network's response to a bad epoch (a slipped band's drop covers its step, the free gap cover, the wet-delay inflation); armed since 2026-11-19.
- [CPW](CPW_single_station_code_pin_2026-11-19.md): open, 2026-11-19: the single-station code pin; armed since 2026-11-20; owed: the simulator trigger and the degraded declaration.
- [XBD](XBD_extra_band_datum_2026-11-19.md): open, 2026-11-19: the datum of a third band, proven by exact rank; `network.rx_gf_datum` built default off; L5 sequenced.
- [PIV](PIV_pivot_election_coverage_2026-10-17.md): open, 2026-10-18: the clock pivot elected by predicted coverage; built default off, not armed (a clause fails at ARHT00ATA on two of five days).
- [GLM](GLM_gross_los_emit_marks_2026-11-22.md): open, 2026-11-22: the gross line-of-sight screen marks a declaration's edges only; armed since 2026-11-23; G4's value bound and STPM's held share stand.
- [SCE](../cards/raim-qc/SCE-STATION-CODE-EVENT.md): open, 2026-11-23: one receiver's free-running code loop (BSHM00ISR G22); the 300 m admission bound armed since 2026-11-23; three items open (section 10).
- [SEN](../cards/network-vehicle/SEN-STATION-ENTRY.md): open, 2026-11-22: a station's entry: switch A (park a rowless local column) armed since 2026-11-23; switch B (cold entry) off.
- [NBF](../cards/network-vehicle/NBF-NO-BIAS-FILE-REFERENCE.md): open, 2026-11-23: the reference without the CODE bias file, in force since 2026-11-23; two wrong network integers on day 130 open.
- [ARNS](../cards/user-ar/ARNS-USERS-ON-THE-NETWORK-INTEGER-STREAM.md): open, 2026-12-01: users on the network's integer stream (ARNF to ARNJ): the adopted package, armed; twenty open or carried items.
- [UFA](UFA_user_fixing_audit_2026-11-18.md): open, 2026-11-18: the audit of user integer fixing: the self-confirming hold, the code-only Galileo wide lane, the lost release lists (two files).
- [CBG](../cards/user-ar/CBG-USER-CODE-BIAS-GAP.md): open, 2026-11-21: the user fixing on a code without its bias; `network.closed_loop.code_bias_gap_response` full armed since 2026-11-22.
- [USC](../cards/user-ar/USC-USER-SATELLITE-WITHOUT-RECORD.md): open, 2026-11-22: the user leaves out a satellite without its stream record; armed since 2026-11-23.
- [IOF](../cards/user-ar/IOF-USER-IONOSPHERE-FROM-NETWORK.md): open, 2026-11-21: the network's slant ionosphere at the user; the ionosphere alone missed its bar; with the search opened, sooner on every day.
- [RSCB](../cards/user-ar/RSCB-USER-RECEIVER-SATELLITE-CODE-BIAS.md): open, 2026-11-13: a receiver-satellite code-bias state at the user, built default off, checked on data, not graded against a bar.
- [URS](../cards/user-ar/URS-USER-RESOLVER-STAGES.md): open, 2026-11-19: the user resolver split into named stages; steps 1 and 2 in main; steps 3 to 6 drafted, not built.
- [QHO](../cards/user-ar/QHO-QUIN-HEIGHT-OFFSET.md): parked, 2026-11-21: the height offset at QUIN00USA, an elevation-dependent site term; no defect in the user's path.
- [IBW](../cards/user-ar/IBW-USER-INTER-BLOCK-WIDELANE-OFFSET.md): parked, 2026-11-13: a block-common wide-lane fraction for GPS III at the user; a draft for the author, no code.
- [SCA](SCA_stream_audit_set_2026-12-01.md): open, 2026-12-01: the correction-stream and user-reaction audit set (CSC, SRP, URE, UHT); the replay fixes in main; the rulings and fix steps listed.
- [NQA](NQA_near_constant_detector_set_2026-12-01.md): open, 2026-12-01: the near-constant quantities, detectors and events audit set (NCQ, SCW2, SDM, EVL); nothing built under them; eight events not run.
- [THI](../cards/tooling/THI_threshold_inventory_2026-11-19.md): open, 2026-11-19: 622 fixed thresholds in the decision paths with their sources; the second stage not released.
- [SMX](SMX_scenario_matrix_2026-10-24.md): open, 2026-10-24: the standing fault-scenario matrix on the simulator (22 of 55 cells passed in version 1); nothing armed.
- [CFA](CFA_configuration_audit_set_2026-12-01.md): open, 2026-12-01: the configuration and code-organisation audit set (CFG, CRT, CRP, CNN, HDR, NSM); two items built; the author's decisions listed.
- [WRS](../cards/harness/WRS-WARM-RESUME-REFERENCE.md): open, 2026-11-21: the warm network resume as a development tool (`scripts/warm_start.py`); station memory saved behind keys that are off.
- [NETVIEW](../cards/tools/NETVIEW-network-view.md): open, 2026-11-15: the interactive page of one network run and the live monitor (`scripts/netview/netview.py`).
- [PSM](../cards/perf/PSM_perf_scaling_300_2026-11-19.md): open, 2026-11-19: a scaling model of the network engine to 300 stations at 1 s; 1 s by optimization alone stays closed.
- [DRF](DRF_docs_record_folder_2026-11-09.md): open, 2026-11-09: the docs working set and the record folder (`scripts/docs_record.py`), in force; decisions 2 to 6 wait for the author.
- [SSR-BIAS-SIGN](../cards/realtime/SSR-BIAS-SIGN.md): open, 2026-10-29: the SSR decoder's bias sign corrected; the live narrow lane is still not integer.
- [L5B](L5B_band5_receiver_delay_2026-10-10.md): open, 2026-10-10: the receiver band-5 code delay and the MAJU00MHL event; L5 sequenced; R-1d is the author's design call.
- [L5B6](L5B6_l5_six_hour_read_2026-11-10.md): open, 2026-11-10: L5B continued: the 6 h read with the floor; the three-band loss is the user's, from Block IIF L5.
- [AB3](AB3_lanes_2026-09-20.md): open, 2026-09-20: the lanes add-back: field wide-lane integers exist; sequenced after L5; the design is owed.
- [AB1](AB1_sh_consumer_product_2026-09-20.md): parked, 2026-09-20: the SH VTEC add-back: the frozen rule fails; the consumer constraint kept off.
- [BCL](BCL_previous_border_on_clones_2026-10-08.md): parked, 2026-10-08: the whole previous border on clones: nil or failed G2; nothing armed.
- [SCU](SCU_station_coordinates_unknowns_2026-09-22.md): parked, 2026-09-22: station coordinates: MIZU00JPN dropped; constrained coordinate states deferred.
- [JNM](JNM_joint_network_mathematics_2026-11-18.md): reference, 2026-11-18: the rank defects, S-basis and integer combinations of one network over several systems, bands and channels.
