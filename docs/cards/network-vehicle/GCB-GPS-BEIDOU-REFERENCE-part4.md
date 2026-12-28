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

**Outcome.** Open, not armed. The simulator has 0 wrong integers in 24 hours; BeiDou is held at 81 to 90 % in every hour from 7 to 24; GPS and Galileo are decided wrongly as often as without BeiDou (32 and 31 holds in eight days). Receivers with BeiDou are better in the mean on all eight days. Two things stand against arming: the station test counts all systems together and acts late or not at all, and a receiver can hold a BeiDou satellite of its own against its phase (30 of 3,273 starts, most at CIBG and WUH2). Satellites that are off belong to the cold start.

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

## Correction, 2026-12-28: wrong decisions by length and phase, 32 and 31

The correction above counts by length alone (45 and 36 holds under an hour). Some short holds were right at first: 13 of the 45 and 5 of the 36 stood under 5 mm off their phase in their first half. Wrong from the decision on, by length and phase together, are **32 with BeiDou and 31 without** (`split24.py`). The two networks do not differ in this.

## Results, 2026-12-28: day 145, what ends BeiDou's holds, the hourly starts

Page `THREE_ANSWERS.md` in the gate folder. No new run.

**The seven holds of the run alone on day 145** (bar 1), read from the later floats of the same links. SOLO00SLB E07, G28 and G31: wrong by one cycle. SOLO G29 and G08: number probably right, carried off its phase by the network's wet delay, 15 to 22 mm too low from 16:00 to 18:00. SGOC00LKA E04: not decided. LCK400IND G20: number right, a passing disturbance. Six of the seven fall in hours when the two-system network had the station out. SOLO came back at its held place in this network, so a mend of the adoption at another place does not touch its five.

**BeiDou's holds that end far off, 104 of 18,953:**

| kind | BeiDou | GPS and Galileo, 86 of 42,028 |
|---|---|---|
| wide lane one off, (4, 5) | 27, WIND00NAM 25 | not counted |
| wrong from the decision on | 34 | 33 |
| right at first, then the station disturbed | 11 | 16 |
| right at first, then low at the end of the pass | 16 | 24 |
| right at first, none of these | 14 | 11 |
| number counted anew, not off | 2 | 2 |
| the satellite | 0 | 0 |

(33 here and 32 above: two scripts, one hold at the edge.) Without WIND the rate is 95 in 10,000 up to 15 degrees of latitude and 18 beyond, the same for BeiDou-2 and BeiDou-3. At WIND00NAM the free wide lane of a rising satellite stands more than half a cycle off in 24 % of the arcs, at all other stations in 1.8 %; the decision does not see it.

**Receivers, 3,273 hourly starts of three hours:** two systems, and three with the search by system as mended.

| | two systems | three |
|---|---|---|
| lasting fix within an hour | 97.2 % | 98.1 % |
| first lasting fix, middle | 12.5 min | 9.5 min |
| last hour, middle | 13.9 mm | 12.9 mm |
| over 50 mm, over 100 mm | 93, 19 | 80, 15 |

Three systems are better in the mean on eight days of eight (0.1 to 1.9 mm). BeiDou satellites are held over 1.5 stated sigmas off in 42 of 24,846 held spans. For 39 of the 42 another receiver held the same satellite within the hour, and it fits there every time (0.9 sigma at the most): these holds are the receivers' own and not the network's.

**A limit of this card:** two networks compared do not show a whole station shifted together. Where the text above says that no integer differs or that none is shown wrong, it excludes single links. What rests on more is the simulator's truth (0 wrong of 641,868 and of 2,809,929) and the receivers.

## Correction and results, 2026-12-28: SOLO00SLB after its return, and the test of the wet delay

**Five wrong decisions at SOLO00SLB on day 145, not three.** Beside E07, G28 and G31 of the section above, BeiDou C23 (17:14) and C07 (18:02) were one cycle off as well: the later number of the same arc shows it. They stood under 5 mm off their phase in their first half, so the count by length and phase took them for right at first. With the later number as a second sign the wrong decisions of the table above are 36 for BeiDou (34) and 35 for GPS and Galileo (33). Each of these counts is a lower one.

**All five lie in the hours in which the station's wet delay was wrong after its return.** At the return the network starts the wet delay from nothing (1,366 mm, sigma 645). Ten minutes later it stands at 339 mm, where the station alone has 383, and it needs three hours to recover. The place is handed over at a return, the wet delay is not. Whether it should be is a question of the station test (card [SVD4](../raim-qc/SVD4-STATION-VERDICT-DAY-147-AND-FIRST-LINK.md)).

**A wrong wet delay is not shown to be the main cause of the wrong decisions near the equator.** Test with two bars frozen before the runs (`FORECAST_fair.md`, sha256 01306f40832231db), on 18 wrong decisions not looked at before, with 26 runs of single receivers:

| | bar | found |
|---|---|---|
| error of the wet delay of 20 mm or more along the line of sight, against the other decisions at the same elevation | three times as often | 8 of 18 (44 %) against 22 %: 2.0 times, **missed** |
| the later float lies where the error asks for | 13 of 18 | 11 of 18, **missed** |

A part of the effect is not excluded: 44 for 22 % comes up by chance in about 3 of 100 draws. No mend follows from it. Counted twice, with two readers. Pages `RESULT_fair.md` (`full_network_1227/signals/reader_regional/wetlat/`) and `READING.md` (`returned/` beside it).

## Results, 2026-12-28: the ionosphere and the wrong decisions near the equator

**Not shown as the main cause either.** Bars frozen before the count (`FORECAST.md`, sha256 2522ccfc138ac500); 29 wrong decisions of GPS and Galileo links in today's network over the eight whole days, after its first two hours, against the good holds of the same station-day within 5 degrees of elevation. The links' slant delay is read from the raw phases of the half hour before the decision. No run.

| | bar | found | controls |
|---|---|---|---|
| decided between sunset and local midnight | 15 of 29 | 6 of 29, **missed** | 24 % |
| scatter of the slant delay in the upper sixth of the controls | 14 of 28 | 7 of 28, **missed** | 18 % |
| its rate of change, the same | 14 of 28 | 2 of 28, **missed** | 18 % |
| the link's own part of the second-order term, 10 mm or more | half | 0 of 27, largest 5.3 mm, **missed** | largest 8.7 mm |
| the later float lies where that term asks for | 20 of 29 | 14 of 27, **missed** | half |

- The evening makes at most a fifth of these decisions, a restless link at most a third (97.5 % limits). A test that lets restless links wait would catch one wrong decision in four and stop one good link in six. No mend follows.
- The second-order term, which the reference files leave out, is excluded by its size: a wrong decision needs a float at least half a cycle off, 54 mm.
- 31 wrong decisions of BeiDou links, as a second set: evening 10 of 31 against 22 %, scatter 8 of 31 against 20 %, rate 7 of 31 against 21 %.
- Seen afterwards: three of the 29 (YKRO00CIV G19 and E25, MAJU00MHL E09, all on day 145 between 20:58 and 22:22 local time) had 7 to 35 breaks of the phase in the half hour, as scintillation makes them.
- Of all 4,487 decisions between 15 and 28 degrees at the eleven stations, 26 of the 29 wrong ones were made on links no more than twice as restless as usual (0.6 %; the more restless ones 3 of 294, 1.0 %).
- **Limit: the season.** All eight days lie at the end of May and the beginning of June. In most regions near the equator the evening irregularities are strongest around the equinoxes, so nothing is said of March or October.

Lines 1 and 2 were counted twice, with two readers and two measures of restlessness (evening the same six cases, restless links 7 of 28 and 7 of 29); the BeiDou set and the direction of the second-order term once. Page `RESULT.md`, programs beside it (`D:/GnssProcessorSupport/gates/full_network_1227/signals/reader_regional/ionlat/`).
