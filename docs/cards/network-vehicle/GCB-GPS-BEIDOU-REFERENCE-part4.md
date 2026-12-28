# GCB part 4: BeiDou's integers over eight whole days (card GCB from 2026-12-28)

**STATUS**

- **id:** GCB-part4
- **topic:** network-vehicle
- **status:** open
- **summary:** Card GCB continued from [part 3](GCB-GPS-BEIDOU-REFERENCE-part3.md) (split by rule 4). The network of GPS, Galileo and BeiDou with BeiDou's integers (step E) on eight days of 2026 at 6 and at 24 hours against the two-system network of the same day, the simulator, and today's two-system receivers on its products.
- **dates:** 2026-12-28.
- **code:** none in this part (keys of the port, all off in the reference files).
- **run dirs:** the cluster; texts, tables and receiver rows `D:/GnssProcessorSupport/gates/hpc_1227/bds/`; arms, reader, frozen forecast and pages `D:/GnssProcessorSupport/gates/full_network_1227/beidou/hpc_full/`.
- **source:** the managing session's order of 2026-12-28 (02:55) in the author's program of the full network (2026-12-27).

**Outcome.** Open, not armed. Links that both networks hold have no wrong integer on BeiDou's side; BeiDou is held at 81 to 90 % in every hour from 7 to 24; the simulator has 0 wrong in six hours; today's receivers are served as before. Two gaps stand against arming: the station test counts all systems together and acts late or not at all, which leaves wrong GPS and Galileo holds at single stations, and a receiver that uses BeiDou loses its fix when one BeiDou satellite is off for everybody. Such satellites belong to the cold start: none is off for an hour after 06:30.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## Set-up and bars, 2026-12-28

- **Arms:** the two-system reference files of `fef870c` (days 143 to 147 and 153 to 155) plus the seven settings of step E (part 3): BeiDou active on B1I and B3I, `network.second_band_admission`, the pair C:L2I/L6I in `network.ring_fix.pairs`, `.nn_families` and `network.disc_step_class_pairs`, `.form_configured_pairs`. Every network starts cold. The BeiDou reference file is not used: it is the frozen posture of November.
- **Forecast** frozen before the first run (`FORECAST_FULL.md`, sha256 d392a4ce7f200ff2).
- **Bars:** (1) no GPS or Galileo link on another integer than in the control with its phase against the run, nor a hold of the run alone for 30 minutes or more at over 8 mm, MAJU00MHL on day 147 reported apart; (2) BeiDou held at 70 % or more from hour 3; (3) the built-in receiver within 10 mm; (4) no wrong integer on the simulator.

## Results, 2026-12-28

| Bar | Six hours, eight days | Whole days |
|---|---|---|
| 1 | held | **missed:** nine holds of the run alone (SOLO00SLB five on day 145; LCK400IND, SGOC00LKA, KIT300UZB, CUSV00THA one each), five in the control |
| 2 | held, 72.8 % or more | held, 81.4 % or more in each of the 144 hours from 7 to 24, 86.0 in the middle |
| 3 | missed on day 143, hour 3 (+13.1 mm) | one hour of 184 worse by over 10 mm, eight better |
| 4 | held, 0 wrong of 641,868 | open |

- **Integers held in both networks:** of 17 unlike GPS and Galileo links 13 only count the wind-up from another start. Of the four real ones the control is wrong at REYK00ISL E27 (day 153, four hours), LMMF00MTQ E06 (146) and YKRO00CIV E21 (143); MBAR00UGA E08 (143, nine epochs) is not decided.
- **Holds that the engine lets go and whose float then stands 0.35 cycle or more off** (`off_after.py`): 86 of 42,028 GPS and Galileo holds, 68 of 42,066 in the control. Chance alone moves this count by about ten. BeiDou's own: 103 of 18,953, 29 of them at WIND00NAM, whose wide lane is one cycle wrong.
- **The station test.** With BeiDou in the count rule K begins to read a station between 01:10 and 06:50 (control 01:10), then in every window. MAJU00MHL (day 147) is taken out at 07:00 for 04:20 and holds E30 one cycle off for 117 minutes for 12. LCK400IND (day 155) is not taken out. SOLO00SLB (day 145) comes back at 15:19 for 20:10 and holds five links against their phase afterwards. Stations out: 19 on both sides.
- **BeiDou satellites off for everybody:** seven spans of an hour or more (C23, C24, C25, C39; 100 to 330 minutes), all from the first hours, the last to 06:30; none after that. No build is proposed for them.
- **The built-in receiver** (uses BeiDou): 3,032 of 4,800 epochs fixed in hours 2 to 6 (control 4,784), 16,622 of 17,275 in hours 7 to 24 (17,147).
- **Today's two-system receivers,** 3,272 hourly starts: 13.8 mm in the middle of the last hour for 13.7; without a lasting fix 19 for 20; two starts end over 100 mm on this side alone (UTQI and CIBG), two on the control's side alone.
- **Processor time** 2.07 times the control's (day 146, first two hours, measured twice).

**Forecast:** missed on six lines: rule K within six hours (five days, six asked), spans of satellites that are off (fewer), bar 1 over whole days (nine links, one to three expected), the receiver's hours over 10 mm (fewer), processor time (1.3 to 1.7 expected), and no start over 100 mm on this side alone (two). Account by line: `RESULT_FULL.md`.

**What is asked before arming:** the station question of card SVD4 counted by system, and `estimation.ambiguity_resolution.fix_by_constellation` (card FBC) for receivers that use BeiDou, then both with BeiDou's integers as one set over the same eight days.

## Results, 2026-12-28: receivers that use BeiDou, and REYK00ISL E27

- **Receivers should not use BeiDou yet, with the per-system key or without** [taken back the same day, see the next section] (card FBC; 3,273 hourly starts of three hours). Last hour over 100 mm: 19 starts with two systems, 13 with three and the key off, 15 with the key on; over 50 mm 93, 83, 80; a lasting fix within an hour 97.1, 96.9, 98.0 %. BeiDou helps in the count and changes which starts fail. The key is not armed as it stands (integers shown wrong at four starts, first fixes by one system alone at 15). So the second item asked above is not met by the key alone.
- **Two reasons:** a satellite that is off for hours after a start takes the fix from a receiver that runs long (network); a receiver at low latitude states too small an error and holds satellites of a third system wrong as well (receiver; CIBG on day 145 at 09:00 and 10:00, when no satellite was off on the network).
- **REYK00ISL E27, day 153:** the two networks' pairs lie (3, 4) apart, which the phase hardly sees. The code decides for the BeiDou network: 3 code outliers against 27, and no near-null alarm against one from 09:28 with short breaks.

## Correction, 2026-12-28: BeiDou at receivers is a gain on the whole, not yet proven safe

The sentence above went too far; the count by start hour (card FBC) shows it. With the per-system key on, three systems are ahead of two before 07:00 and after: a lasting fix within an hour at 98.2 for 96.8 % (936 starts from 01:00 to 06:00) and 98.0 for 97.3 % (2,337 starts from 07:00 to 21:00), the first one after 9.5 for 12.5 minutes in the middle, over 50 mm in the last hour 80 for 93 starts, over 100 mm 15 for 19. The satellites that are off after a cold start hurt a receiver that runs through those hours without the key.

Against it stand GPS or Galileo integers shown wrong at four starts and first fixes by one system alone at 15. The key is not armed; it is mended for the second and run again, and the word on BeiDou at receivers comes after that.

## Correction, 2026-12-28: the count of holds that end far off

The count above (86 against 68) mixes wrong decisions with holds that were right for an hour or more and ended in a disturbance. Wrong from the decision on are 45 of 42,028 GPS and Galileo holds with BeiDou and 36 of 42,066 without. Seven of the 45 are SOLO00SLB on day 145 after its early return, so without them the two networks are alike. BeiDou's own: 58 of 18,953, 15 of them at WIND00NAM.

## Results, 2026-12-28: the simulator over 24 hours

Bar 4 holds for the whole day: 0 wrong of 2,809,929 held values (BeiDou 953,544, Galileo 803,945, GPS 1,052,440), and none of 1,717,671 GPS and Galileo integers differs from the control. BeiDou is held at 92.0 % or more in every hour from the third. No station is out, no BeiDou satellite is off for half an hour. None of the troubles of the observed days shows up on this bed, so it cannot prove a mend for them. The set is complete.
