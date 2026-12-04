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
- [GL5](GL5_gps_l5_third_band_2026-12-02.md): open, 2026-12-02: GPS L5 as a third band of the GPS-only lineage; the receiver band-5 delay without a bias file (shared stand-in key); the event-window stamp fixed, so the float band holds more L1/L2 links than the control on the simulator; the cascade planned.
- [GL5C](GL5C_gps_l5_cascade_2026-12-02.md): open, 2026-12-02: GPS L5 integers through the cascade from the held L1C/L2W pair, both groups (L5Q, L5X); the wire's counter and the to-tree release fixed first; its tests as statistic, null and level on its own keys.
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
- [GOR](GOR_gps_only_reference_2026-11-30.md): open, 2026-11-30: the GPS-only L1/L2 reference lineage (`golden_{field,sim}_gps_refound.json`, step 1 of the depth-first roadmap) and its baseline; continued in GOR2.
- [GOR2](GOR2_gps_only_reference_continued_2026-12-01.md): open, 2026-12-01: GOR continued: no decision cap in the GPS-only lineage; the 2026 days 143 to 147 as generated files; day 146's slip-flag burst.
- [HLA](../cards/network-vehicle/HLA-HELD-LINK-AUDIT.md): open, 2026-11-23: do the held integers fit the phase? A float's stated sigma is not its uncertainty where post-fit rows are time-correlated; the specification of the sign release.
- [HLA2](../cards/network-vehicle/HLA2-SIGN-RELEASE-GPS-ONLY.md): open, 2026-11-30: the sign release of held ring-fix links measured on the GPS-only base (identity, plants, clean simulator, 2026 days 143 to 147).
- [HLA3](../cards/network-vehicle/HLA3-SIGN-RELEASE-LIMIT.md): open, 2026-12-01: the release's decision-fraction limit; armed with no limit in the GPS-only lineage (the author's "Yes, arm it"); the measure-only sign trace built.
- [TET](../cards/network-vehicle/TET-TREE-EDGE-TEST.md): open, 2026-11-23: a tree edge of the chain tested against the chords that cross it, after one hold made a tree edge split the network into two frames.
- [RFT](../cards/network-vehicle/RFT-RING-FIX-TIME-KEYS.md): open, 2026-12-01: the ring fix's event window and persistence as keys with today's values, measured against the simulator's truth and the five days.
- [RFB](../cards/network-vehicle/RFB-RING-FIX-FRACTION-BOUND.md): open, 2026-12-01: the ring fix's fixed fraction bound of 0.20 cycle behind a key (default identical); the bound off against the odds test alone, bars B1 to B7.
- [DHH](../cards/user-ar/DHH-DATUM-HANDOVER-HOLDS.md): open, 2026-12-01: the user keeps its holds through a pure datum change of the network; armed in the GPS-only lineage (the author's "default on").
- [SMK](../cards/user-ar/SMK-SINGLE-SATELLITE-MARK-KEEP.md): open, 2026-12-01: the user keeps a satellite at a single-satellite mark whose products did not step (six robust sigmas, no clamp); u1, u2, u5 met, u3 not met, u4 three of four.
- [DFG](../cards/user-ar/DFG-USER-FIXING-GATES-DATA-DRIVEN.md): open, 2026-12-01: the user's fixing gates as data-driven tests; stage 1 supports forms for gates 1, 4 and 5; the quarter-cycle floor stays.
- [DFG2](../cards/user-ar/DFG2-USER-IDENTIFICATION-STEP.md): open, 2026-12-02: the identification step ahead of the user's post-fit reset (continuation of DFG); field checks met, sent to integration; the simulator's slips stay undetected.
- [GL5U](../cards/user-ar/GL5U-USER-GPS-L5-THREE-CARRIER.md): open, 2026-12-02: the fixing user on GPS L1/L2/L5, one channel per band; inventory (no L5 fixing today), design (extra-wide lane first under the adopted tests) and the step's hypothesis; no code, no run.
- [GL5U2](../cards/user-ar/GL5U2-USER-THREE-CARRIER-AND-FIRST-FIX.md): open, 2026-12-02 to 2026-12-03: GL5U continued; the restart scope, the phase-colour state, the pivot-anchored iono rows and their small cross-section screen (truth bed gain, no field gain at WTZZ; built, off); sections closed at 13, continued in GL5U3.
- [GL5U3](../cards/user-ar/GL5U3-USER-ALL-CHANNELS-AND-THREE-BAND-ROW.md): open, 2026-12-03: GL5U2 continued; which GPS channels the 17 held-out receivers observe and what a second channel needs from the network; the user side of the three-band E26 row.
- [ECU](../cards/user-ar/ECU-ECLIPSE-USER-READING.md): reference, 2026-12-01: the user side of keeping shadow satellites in the products (GPS-only, E26, days 144, 146, 147), from runs on disk and six one-key replays.
- [ECA](ECA_eclipse_attitude_2026-12-01.md): open, 2026-12-01: GPS yaw laws through the shadow and the noon and midnight turns per block (`processing.enable_eclipse_attitude`); armed in the GPS-only field files ("Default on!"); continued in ECA2.
- [ECA2](ECA2_eclipse_attitude_low_beta_2026-12-01.md): open, 2026-12-01: ECA at a low sun angle (2026 days 153 to 155); the Block IIF cut below 0.65 deg; the arming record and the GPS-only sum row.
- [GFB](../cards/slip/GFB-GF-JUMP-BURST.md): open, 2026-12-01: the slip-flag burst of 2026 day 146 at five high-latitude stations (the geometry-free jump trigger), flags classed real, unchanged or undecided; the witness and rule forms built and off.
- [PSF](../cards/slip/PSF-POSTFIT-SLIP-FLAG.md): open, 2026-12-01: a post-fit slip flag with a repeated update (`network.raim_postfit_slip`, off); the clock-datum station's slip detectors under the chain (`network.cycle_slip.unpinned_station_detectors`).
- [GFI](../cards/slip/GFI-GF-IONO-RESIDUAL.md): open, 2026-12-01: the geometry-free jump trigger at 30 s with a data-driven account of the ionospheric residual; the joint test of the geometry-free, wide-lane and ionosphere-free steps (`network.cycle_slip.gf_arc_jump_joint_bar`, off).
- [PSF2](../cards/slip/PSF2-HELD-MONITOR-SETTLE.md): open, 2026-12-02: card PSF continued: the held-link monitor's second round (pooled degrees of freedom, station events) and the settle test before a ring-fix decision (`network.ring_fix.settle_test`, off).
- [GFI2](../cards/slip/GFI2-GF-CROSS-SECTION-TEST.md): open, 2026-12-01: the geometry-free jump test from the epoch's cross-section (stage 3 of card GFI, by replay); the cross-section alone holds alpha but loses detection (7 of 9 ladder slips); the link's own variance restores it; not built.
- [EPC](../cards/perf/EPC-ENGINE-EPOCH-COST.md): open, 2026-12-01: where the engine's time goes in the GPS-only network run and the fixing user start; the largest parts cut one change per commit at identical output.
- [BLD](../cards/perf/BLD-BUILD-TIME.md): open, 2026-12-02: where a build spends its time (front end, header fan-out) and the build changes that cut it at identical output: a precompiled header of third-party headers (`GNSS_PCH`), the debug-information format, the link, a test target of named files.
- [GOR3](GOR3_gps_only_reference_continued_2026-12-02.md): open, 2026-12-02: GOR2 continued (GOR2 at the size bar): the GPS-only lineage's records from the night of 2026-12-01 to 02 on; first, the contradicted-minutes grader corrected.
- [IOS](../cards/user-ar/IOS-NETWORK-IONOSPHERE-SAME-EPOCH-SIGMA.md): open, 2026-12-02: the network's slant ionosphere at a user (about 4 cm inside the network, 0.2 to 0.3 cm at a site) and its same-epoch sigma, each satellite's own prediction interval (within the bar on all five days); built default off (`iono_file_sigma_form` epoch), engine equal to the offline reader.
- [L5T](../cards/slip/L5T-L1-L2-L5-THREE-CARRIER.md): open, 2026-12-02: GPS L1/L2/L5 single channel from the RINEX files (no engine): three-band coverage, the L5 satellite phase bias by block, and IF(L1,L2) minus IF(L1,L5) as a slip test free of the ionosphere; L5 in every file, the IIF bias up to 100 mm per hour, the test in card GFI2's hybrid form (m 4) holds its rate through the day-146 burst. The engine form (`network.cycle_slip.three_carrier_m`, off): code outliers, hold then spike or step, the identification rule.
- [IOG](../cards/user-ar/IOG-IONO-ROW-GAUSS-MARKOV-ERROR.md): open, 2026-12-02: the plane ionosphere row's error at the user as a first-order Gauss-Markov state, its correlation time from the sites' residuals in the run (card IOS section 9, form 4); step 1, the model and its unit cases, equal to the offline reader.
- [NIW](../cards/user-ar/NIW-NETWORK-IONOSPHERE-ON-THE-WIRE.md): open, 2026-12-03: design reading for the network ionosphere on the wire: the slant value's datum (station receiver and satellite GF terms, between-satellite at the user, applied with the network's code biases), the wire today (no ionosphere, 10.2 KB per epoch), options A (link rows, +15.2 KB per epoch at 55 stations), B (tile planes) and C (per-user values in the store), and a first build reproducing the trace-fed user through the wire; no build.
- [UFC](../cards/user-ar/UFC-USER-FLOAT-CALIBRATION.md): open, 2026-12-03: the user filter's own calibration before the first hold (float position and slant states against their stated sd, code residual autocorrelation, where the float's sd comes from); from disk, a proposal only.
- [L5T2](../cards/slip/L5T2-THREE-CARRIER-USER.md): open, 2026-12-02: card L5T continued: the three-carrier slip test at the user (`estimation.cycle_slip.three_carrier_m`, off); a held step resets L1, L2 and L5 (no IF-TD at the user); run on the truth bed: the user's existing responses already reset the injected slips; adds no detection there; not adopted.
- [GCL2](GCL2_gps_civil_l2_network_2026-12-03.md): open, 2026-12-03: GPS civil L2 (and the modern L1C) at the network, a design reading: the 55 stations' channels by receiver type, the code bias and phase family civil L2 needs, what it buys (not code precision at the network's geodetic receivers), a first build proposed; no build, no run.
- [NFP](../cards/network-vehicle/NFP-NETWORK-FLOAT-PERSISTENCE.md): open, 2026-12-03: is the network's own float over-confident the way the user's is? Post-fit phase and code persistence per station (rho_k, Lambda) on the two-band reference networks of days 143 to 147, against the holds the post-fit phase contradicts, the ring fix's refusals and its decisions' fractions and stated sigmas; pre-registered, from disk.
- [SPP](../cards/user-ar/SPP-SEARCH-PIVOT-PAIR.md): open, 2026-12-04: the user's integer search includes the pivot's own pair (search reference minus frozen pivot), one key default off (`estimation.ambiguity_resolution.search_includes_pivot`); pre-registered, bed and field rule before the runs.
