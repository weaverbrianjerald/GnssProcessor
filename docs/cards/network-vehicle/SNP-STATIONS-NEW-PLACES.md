# SNP: where a stop moved most stations, each is opened about its new place

**STATUS**

- **id:** SNP
- **topic:** network-vehicle
- **status:** open
- **summary:** After a stop of a dense network during which most stations moved, the posture before this card keeps a part of them at their old places at 1 mm, which spoils the frame. With
  `network.station_open_field_place` every station that the smooth field read is opened about its old place plus the field's estimate, at the stated sigma, without the frame's floor. Some time later the network's own
  shape is asked whether the reading was right; if not, every station goes back. Built, default off, in no reference file.
  Judged with card NFR's key on three draws of unseen cases; not armed (last heading).
- **knobs / posture:** `network.station_open_field_place` (default false) with `_share` 0.40, `_sigmas` 1.6, `_judge_min` [30, 45, 60], `_judge_margin` 0.50, `_hold_one` false. Needs `network.station_open_move_field`; refused without it and
  so beside `network.station_open_move_block`.
- **code:** `include/network/slip/StationMovePlace.hpp`, the stage `passAStationMoveFieldStage`, route D (`networkStationOpenRouteD`), `net::StationPositionGiven`.
- **run dirs:** `D:/GnssProcessorSupport/runs_ff/`; pages and tools `D:/GnssProcessorSupport/gates/week_1228/frame_floor/`, cluster pages `gates/cluster_drop/done/ff_*`.
- **source:** the managing session's order of 2026-12-29 23:40 (`gates/week_1228/inbox/frame-floor.md`) on the reports `gates/week_1228/reports/frame-floor_01.md` and `_02.md`.

**Outcome.** Open; built 2026-12-29, off. With most stations of a dense network moved during a stop the harm comes from the moved stations that stay held, not from the number that leaves. On spent stops the built engine opens
all 45 about the field's places: no wrong link-epoch at 22 true fields (today's posture: 6,564), three false fields of three given back, the field's own bytes where few stations moved. The rule for when it acts and the judge
were chosen on these stops, so neither is proven. The judge closes nothing before its last time, and nobody that was read is held (last heading). Read by a second reader and judged on three draws of new
stops; not armed in round 66, for what a give-back costs the receivers in its first half hour (last heading).

## The rule

Stated in full in the head of `include/network/slip/StationMovePlace.hpp`.

| number | value | from |
|---|---|---|
| a station counts as moved | over 1.6 stated sigmas across | 1.5 cm over the 9.5 mm stated, on 22 seen stops |
| the share that has to be over it | 0.40 of the stations read (18 of 45) | the same stops: at most 15 where the field alone does as well, 19 and more at the others |
| the opened sigma | as stated across, 20 mm up | half and double gave the same (report 02, section 2); the up is read about a centimeter too small |
| beside the field or alone | 20 cm about the old place | one station of a fault, 126 mm off otherwise |
| the judge's times | 30, 45 and 60 minutes after the return | 30 from three false fields; at 10 one of them still fitted the wrong places. The later two are for a margin not met |
| the judge's margin | 0.15 of the stated mean square | the thinnest false field at 30 minutes stood at 0.24 (12.8 against 14.4 mm), the thinnest true one over 1 |
| a station's most | 5 cm in the shape | one far off does not decide for all |

## The two edges

The opening is route D's: `field_place` at every stop with a field (the count, whether it acts), `field_place_open` for each station with its place and sigma, beside route D's own `pos_open`. The judge writes `field_judge` each
time it is asked, with both numbers. Back to the old place is one `field_place_back` a station. Into the frame again is the response's own (`position_settled`, `frame_joined`), counted apart for a given place and
for a station that had gone back. The run's end has a line with every count.

**A restart between the return and the decision.** What the judge needs stands in the station's opening (`net::StationPositionGiven`, inside the declared field `pos`) and is written into the saved state's section of the
stations' positions as a line of its own (`PP`), only where there is one. A restarted run asks at the times still ahead. A build from before this card reads such a line as damage and starts that station at its held
coordinate.

## What it does not do

- A false field that is one shift common to all stations, or one on top of a true move, is not seen by the judge.
- Everybody moved by 3 to 5 cm is not read by the field, so nothing acts.
- The field's error is largely common to all stations: after the return the whole network may stand some millimeters to 2 cm off.
- A station opened without a place (beside the field or alone) does not go back with the others: it stands about its old place already and settles by itself.

## 2026-12-30: the built engine on spent stops

Commit 843127e00 (this branch, `main` 55ccbc7 merged in). Forecast frozen before each group of runs (`gates/week_1228/frame_floor/FORECAST_build.md`, `frozen_build.txt`); page `gates/week_1228/reports/frame-floor_03.md`.

**Key off:** 19 of 19 networks and 4,340 of 4,340 receivers the bytes of 55ccbc7; 7,956 unit cases, 7,899 passed, 57 skipped, 0 failed (`ff_build_off`). **The field's key alone:** the bytes of 22283fd at six stops of six (`ff_build_field`).

Two hours after the return; the tasks `ff_build_a` and `_b`, every run with exit 0:

| | today | the field | the proof engine | built |
|---|---:|---:|---:|---:|
| three quarters moved, 10 stops: right links | 0 | -3.4 % | +4.3 % | +3.5 % |
| the same: wrong link-epochs; stations over 2 cm, of 450 | 1,390; 361 | 1,674; 329 | 0; 12 | 0; 6 |
| a field with a shape, 3 stops: right links; wrong | 0; 5,148 | 0; 5,148 | +22.1 %; 0 | +21.3 %; 0 |
| a false field, 3 stops: right links; wrong | 0; 0 | 0; 0 | -8.0 %; 101 | -6.5 %; 34 |
| a part moved, 16 stops: right links; wrong | 0; 26 | +4.2 %; 0 | +3.6 %; 0 | +2.6 %; 0 |
| the same: stations over 2 cm, of 720 | 236 | 110 | 6 | 6 |

The whole network stands 0 to 7 mm off two hours after the return at 28 of the 32 stops, and 11, 14, 14 and 16 mm at four of those with three quarters moved.

**Nobody is held now, and that has a price.** The proof engine still kept one station of 45 at its old place at 1 mm, the one least shown to move. Without it the right links are 0.8 percent lower with three quarters moved and 1.8 percent lower at the nine stops
where a part moved and the key acts. That this is the cause is by reading: nothing else that acts differs between the two engines at those stops, but no run held one station in the built engine.

**One step to each side** (`ff_build_steps`; a step is run where a decision changes):

| | lower | taken | higher |
|---|---|---|---|
| share | 0.35: no change | 0.40 | 0.45: one stop (nsim_3, fault) goes to the field: +9.9 % right links for +7.0 %, 3 stations over 2 cm for 0 |
| limit, sigmas | 1.4: one stop more acts (nsim_2, fault): -1.3 % for +4.5 % | 1.6 | 1.8: the same stop as share 0.45 |
| first time, minutes | 20: **one false field of three is kept**, 18 mm off, 305 wrong | 30 | 45: all three go back, wrong 196 for 34 |
| margin | 0.10: no change | 0.15 | 0.20: no change; 0.50: the thinnest false field is asked again and goes back at 45 minutes |

At 30 minutes the true fields lead by 1.3 to 5.1 for the given places, the false ones by 0.22, 1.16 and 2.49 for the old. The thinnest false one led by 0.4 for the wrong side five minutes earlier. A margin of 0.50 would ask
again in such a case where 0.15 may keep a false field for good; it was not taken, because it was seen on these stops only.

## 2026-12-30, later: the judge, one station held or nobody, and stations that were not read

Four changes, all reached only with the key on (commits d9326cc and 958d6dd; the managing session's word of 01:34 and the second reader's points of 01:47). They take the place of what the sections above say on the same points.

**The judge closes nothing early.** At each of its times the stations go back if the old places lead by the margin. A lead for the given places closes nothing before the last time, since they stand anyway; there the judge says
"keep" or "undecided". The margin is 0.50 for 0.15. The lead every five minutes (`frame_floor/fb_leads5.txt`, `fb_lead_sum.txt`; above 0 the old places fit better):

| minutes after the return | 10 | 20 | 30 | 45 | 60 |
|---|---:|---:|---:|---:|---:|
| 22 true fields, the nearest to the old places | -1.15 | -1.40 | -1.33 | -1.38 | -1.41 |
| the thinnest false field (psim_2) | -1.85 | -1.01 | 0.21 | 1.62 | gone back |
| the two others | 0.83, 0.20 | 1.87, 0.64 | 2.47, 1.15 | gone back | |

psim_2's false field now goes back at 45 minutes; the 15 minutes more cost it 196 wrong link-epochs for 34.

**Its minutes are minutes with data.** A further stop of more than five minutes, or a restart's gap, defers the times still ahead. A new reading still ends the question about the one before, with its event.

**One station held, or nobody** (`_hold_one`; `ff_hold_a`, `ff_hold_b`; `fb_hold.txt`, `fb_heldvec.txt`). Held is the station whose estimate across is the smallest in its stated sigmas, if it is under the limit of 1.6.

| two hours after the return | nobody held | one held |
|---|---:|---:|
| three quarters moved, 10 stops: right links against the posture of the day; wrong | +3.5 %; 0 | +4.2 %; 0 |
| the same: stations over 2 cm, of 450; largest shift of the network | 6; 16 mm | **50; 24 mm** |
| a field with a shape, 3 stops: right links; wrong; over 2 cm; largest shift | +21.3 %; 0; 0; 6 mm | +22.1 %; 0; 0; 5 mm |
| false fields, 3 stops: right links; wrong | -7.0 %; 196 | -6.6 %; 185 |

The default is nobody, by the rule frozen before the runs (one held only without more than five stations more over 2 cm). The gain in right links is real and confirms the reading in the section above. The shift hardly gains: one at rest
moves the network by 0 to 2 mm. In one stop of thirteen (tsim_b) the station with the smallest estimate, 0.14 sigma, had moved by 49 mm; it pulled the network 12 mm further off, to 24, and all 45 stations with it. No number that the field states tells such a
station. **A moved station held alone, planted** (its estimate falsified to zero, 50 and 49 mm of true move): the network goes 6 and 4 mm further off, its shape stays at 1.6 and 1.9 mm, no wrong link. The error of the one held bounds the shift;
the stated sigmas of the 44 others keep it between a twelfth and a quarter of that.

**A station that was not read** has a carried position and no reading: no record or no value at the first epoch, out of the field's reach, or too few satellites. Where the key acts it is opened at 20 cm about its old place, with a `field_place_open` row "unread".
Its opening begins anew at each epoch until the station is seen again, so that it stands its full two hours from then on. None of the runs had one: unit cases only.

## 2026-12-30, 12:20: a give-back hands the whole frame back

Found by the engine on a natural quiet stop of two hours (Oregon, 2026 day 307, 19:00; `gates/cluster_drop/done/fq_quiet5/uore_1_rest_m_new`): the judge gave a false field back at 45 minutes and the whole network then walked 79 mm and stayed there.

**Traced** (`gates/cluster_drop/done/fg_trace1`; report `gates/week_1228/reports/frame-giveback_00.md`). The solve did not move the network. The frame's condition removes the mean change of the stations in the frame from every station. The give-back took
the 39 given stations out of the frame and left three that had not been read, opened at 20 cm. They had passed the test for the frame at a stated sigma of 7 cm, which is the test's own tolerance, and stood 80 mm off in the mean. With their mean
held, their settling went to the network with the opposite sign: 43 mm and 71 mm were removed from all in 75 minutes, while the other stations' own change stayed under 1 mm.

**The rule.** At a give-back every station opened over the stop without a given place leaves the frame with the given ones, or goes on waiting outside it (`field_place_rest`, action `leaves` or `waits`). Its opening goes on: no variance is added and its
offset is kept. While a station that went back is still settling, two hours at the most, only those that went back enter the frame, by the test or by the limit. No new key; where every station had a place nothing changes.

**Not touched:** without a give-back a loose station still enters the frame at a stated sigma of centimetres and takes its share in the mean, diluted by the others.

**Measured** (engine 904fe74, today's posture as the control; `gates/cluster_drop/done/fg_quiet5`, `fg_draw`, `fg_off`; report `gates/week_1228/reports/frame-giveback_01.md`).

| at the stop of day 307, 19:00 | without the rule | with it | bar |
|---|---:|---:|---:|
| the 45 stations from today's run at the last epoch, median, mm | 79.1 | 4.6 | 10 |
| 22 receiver starts from today's place, middle, mm | 79.8 | 3.6 | 10 |
| held link-epochs after the return, % of today's | 81.5 | **81.0** | 95, **missed** |

The bar on the held links is out of reach of any rule at the give-back: 20,446 of the 30,765 link-epochs missing are lost in the 45 minutes before it, while the false field stands (35 % of today's there), so the most it could reach is 87.4 %. From the
give-back on the 39 stations that went back hold 96.4 % of today's, the six unread 48.8 %.

The four other quiet stops and ten stops of the draw (five with a give-back, five true ones, `rsim_1_unr` with two unread stations included) keep their products to the byte: none of them has a give-back with unread stations. **The rule is therefore
shown at one stop only,** the one it was built on.

## 2026-12-30, 15:47: the unread stations go back too

Order `gates/week_1228/orders/frame_tip.md`; tip on `net/frame-tip-2026-12-30`, which joins this card's give-back with the question's place (card SVD6, section 14). No new key.

**Traced at the same stop** (day 307, 19:00; `gates/week_1228/frame_tip/trace_events.txt`). Six stations could not be read there: BASQ, JIME, KFRC, ONTO, PTSG and RSBG. The field alone opened them, at 20 cm. When the judge said at 45 minutes that nobody had moved, they were still loose by 4 to 9 cm,
and RSBG stood 288 mm east and 104 mm north of its old place. The rule above left them there: they closed at their limit after 145.5 minutes, RSBG 99 mm and ONTO 34 mm from today's run at the end.

**The rule.** At a give-back a station that was opened over the stop without having been read goes back with the others (`field_place_back`, action `back_unread`): to its old place, at the sigma it was known to before the opening (kept with the opening since, and in the saved state) and the prior's own.
The ties of its loose position to its other parameters go with the loose place; those parameters keep what they are worth without the position. It enters the frame by the same test as the others and holds nobody up when it is not seen, since its two hours run from the give-back.
What the section above says of the stations without a given place holds from here on only for one opened for a reason of its own: read beside the field or alone, or by route D's reading of its own values. That one leaves the frame or waits outside it, whether its opening began at the stop or before.

**The station verdict's question after a give-back.** A station that went back, read or unread, is as one never opened: it is read from its held coordinate and may begin afresh there. Where its old place was itself carried away from that coordinate by an earlier move (over 20 mm across or the floor up), it is read from the carried place as card SVD6 says.

**Measured** (engine 39b9ab5; `gates/cluster_drop/done/ft_quiet`, `ft_known`; today's posture on 9009fa8 as the control; report `gates/week_1228/reports/frame-tip_01.md`).

| at the stop of day 307, 19:00, against today's run | without the return of the unread | with it |
|---|---:|---:|
| the 45 stations at the last epoch, median, mm | 4.6 | 3.9 |
| the farthest, mm | 99.2 (RSBG) | 16.5 (WDBN) |
| RSBG, ONTO, mm | 99.2, 34.4 | 0.2, 1.3 |
| held link-epochs after the return, % of today's | 81.0 | 86.3 |
| the same in the last hour | 92.7 | 99.8 |

The other four quiet stops keep their products to the byte, and so do the fifteen known cases of the two pieces beside the merge without this rule (wrong link-epochs 138 at `rsim_2_fth` as before, none elsewhere on the simulator). In one of them (`rsim_4_fl5`) a station was asked after a give-back:
KFRC is read from its held coordinate and not from the carried place 1 to 4 mm away, with the same answers. **The return of the unread is again shown at one stop only,** the one it was built on.

## 2026-12-30, 16:50: a station still open from an earlier stop does not go back

From the second reading of the tip (`gates/week_1228/frame_tip/SECOND_READING_reader-c.md`, section 3, point 1), by reading. A station that has been away since a true stop is opened anew at each later stop where the field acts. The looseness of an opening is added only when the station is used again,
so it still carries millimetres about its place before the first stop. Had the later stop been misread and handed back, it would have gone back to that place at about 1 mm, as if the first stop had not been.

**The rule.** A station whose earlier opening still stood when the stop opened it anew was not opened only because of the field. Its record says that its old place is not known (the kept sigma is 0; the saved state has the same form), and at a give-back it leaves the frame or waits outside it, as the others with a reason of their own do.
A station that had just gone back and was still settling counts as open too.

**Shown by a unit case of two stops only.** The case has not been run on data.

## 2026-12-30, 17:10: the share is of all stations of the network, not of those read

Replaces the denominator in the table of "The rule" above; the threshold stays at 0.40 (18 of 45). Found at a natural stop of three hours where nobody had moved (Oregon, 2026 day 319, 09:30 to 12:30, `vore_3`; report `gates/week_1228/reports/frame-proof_04.md`). Only 17 of 44 stations could be read there and 14 were over the limit.
Of the stations read 7 were enough, so the key opened all 44, 27 of them unread. The false field was nearly one shift common to all, which the judge cannot see. The network ended 70 mm off and said that it knew its place.

**The rule.** The count over the limit is held against every station that the key would open: those read and those with a carried position that could not be read. The row `field_place` names the number (`of=`). Under the share the field answers as without the key.

**The known price,** by a desk count over 34 finished runs with a true move where the key acted: one would no longer act, `qore_5` with the tilt, 15 over the limit of 43. The rule was found after the fact at `vore_3`; it needs new stops.

**17:37: a wide reading that the network does not confirm opens nobody.** Where the count reaches the share among the stations read and not among all, the field opens no station at that stop (`field_place`, `unconfirmed`), and the other routes answer as without the field. At `vore_3` the field alone had still opened six stations on the same false reading (three ended 47 to 63 mm off).
Under the share among those read too, a local move opens its stations as before; at the share among all the key acts. One threshold serves both counts, no new key.
**The price:** a wide true move that is read at too few stations falls back to today's posture. `qore_5` with the tilt is one (15 over the limit, 36 read of 43).

## 2026-12-30, 20:44: a station handed back begins anew

Found in the second draw of new cases (`xsim_4` with a false field; `gates/week_1228/reports/frame-proof_05.md`): three minutes after a give-back the station BASQ fixed new links wrong, nine in all, and its height went 140 mm low at a stated 2 mm. The 138 wrong link-epochs of `rsim_2_fth` in the tables above are the same fault, at WDBN.

**Traced** (`gates/cluster_drop/done/ft_basq`, `ft_basq0`, `ft_back1` to `ft_back5`). At the opening BASQ lost all held links but one, so its wet delay was born again from code. At the give-back it stood 93 mm off at a stated 16 mm, and the float links up to 1.9 cycles off at 0.2. The give-back put the place back and nothing else. One satellite, G08,
hangs from BASQ alone in the phase datum's tree, so its phase bias had been learned through that wrong state. A neighbour (ARLN) had fixed a link to it wrong by a cycle 90 seconds before the give-back.

**The rule.** A station that goes back, read or not, has its place known to the prior's own sigma again (or better known before the opening: as then), without its ties. Its wet delay is erased. Every carried ambiguity in no held link begins anew as after a slip (`pos_restart`, `form=floats`), and so does the edge from which a satellite hangs from it alone.
New links wait for the ring fix's own windows: the first came 14.5 minutes after the give-back in every case. No new key, no new number.

| tried in turn on `xsim_4` | wrong held link-epochs at BASQ after the give-back | its wet delay one epoch after, mm (true run 122) |
|---|---:|---:|
| before | 653 | not read |
| place and floats | 634 | 21 |
| and the wet delay | 632 | 19 |
| and every integer decided while open | 557 | 4 |
| and the receiver phase biases | 549 | 3 |
| place, floats, wet delay and the hung satellite | **0** | 90 (62 stated) |

The integers decided while the stations stood at the given places stay: of 2,422 at ten give-backs of the simulator one was wrong, ARLN's, fixed to the hung satellite. Giving them all up changed no wrong link and cost 5 to 24 points of the held links after the return.

**Measured** (engine 3e468fb against 39a2d13, frame keys on; `gates/cluster_drop/done/ft_cure`): 21 cases, eleven of them with a give-back. The ten without keep every byte.

| after the give-back | before | with the rule |
|---|---:|---:|
| wrong held link-epochs, `xsim_4`: BASQ, ARLN | 653, 2 | 0, 0 |
| the same, `rsim_2_fth`: WDBN | 138 | 0 |
| the same, the six other simulator cases | 0 | 0 |
| middle of the stations from today's run at the end, `xsim_4`, `vsim_1`, `vsim_4`, `vsim_5`, mm | 3.4, 4.4, 4.6, 3.1 | 0.6, 0.5, 1.6, 0.6 |
| the same at the natural stops, `xore_5`, `vore_1`, mm | 4.1, 6.9 | 0.8, 1.4 |

In the four older simulator cases with a give-back the middle of the stations ends 1.1 to 1.6 mm from the true places (2.9 to 9.0 before) and nobody over 3 mm (WDBN 33 before).

**The price:** held links in the first half hour after a give-back, in % of today's: `xore_5` 66 for 89, `xsim_4` 68 for 79, the four others 85 to 91 for 97 to 99. From half an hour on they are level.

**Read while still open from an earlier stop** (added 2026-12-30, from the second reading; found by reading, no case of the draw has such a station). Its old place was only half settled, yet it went back there at the prior's own sigma.
It now goes back at the sigma each axis had when it was opened anew, the looseness of an opening not yet used included, where that is over the prior's own; `field_place_back` then carries `old_sigma_enu_m`, and the saved state keeps the three numbers.
One unit case: two stops, the station read at both, a give-back, before and after a restart. No new key; the unread stations keep their rule.

## 2026-12-30: three draws of unseen cases; not armed in round 66

Proven on three draws of unseen cases; not armed in round 66: receivers started at the network's return stand 3 to 149 mm from today's in the first half hour after a give-back; the arming waits for a give-back that costs the receivers less, or for the end-to-end check.

The managing session had armed the two keys on the whole table below and on the author's words of 2026-12-30 ("I don't care about a loss of a few mm when the fix solves a problem that causes tens, or more, mm error"), and took the arming back
after the first stage of round 66: 128 mm for half an hour at a natural stop is no loss of a few millimeters.

| both keys against neither | with | without |
|---|---|---|
| second draw, the two true moves taken up: stations over 2 cm off | 0, 0 | 44, 14 |
| the same: wrong link-epochs | 0, 0 | 515, 1,074 |
| first draw, four true moves: wrong link-epochs | 0 | 9,441 |
| the same: receivers, the middle, mm | 3, 14, 8, 11 | 77, 74, 26, 18 |
| second draw, eight natural stops of three hours: the network from its run without the keys, mm | 0 to 4.1 | |
| the two natural give-backs on the last form, at the end, mm | 0.8, 1.4 | |
| 15 give-backs with truth on the last form: wrong held links after them | 0 | |
| the same at BASQ and WDBN before a station handed back began anew | 653, 138 | |

**Receivers at 13 give-back cases,** two starts each, with all armed keys and both frame keys on beside today's (`gates/merge_r66/giveback66.out`, 616 runs; middle of the 3D distances, mm). The starts at the network's return are the ones
in the first half hour.

| case | give-back, minutes after the return | at the end, from today's receivers | first half hour after the give-back: from today's | from the truth | today's own from the truth |
|---|---|---|---|---|---|
| xore_5 rest (natural) | 60 | 7.7 | 129.6 | 128.3 | 12.2 |
| vore_1 rest (natural) | 60 | 2.2 | 12.1 | 31.2 | 21.4 |
| xsim_4 fun | 30 | 2.2 | 149.2 | 157.7 | 17.3 |
| vsim_1 fun | 45 | 2.5 | 114.7 | 160.3 | 114.1 |
| vsim_4 fun | 45 | 7.6 | 28.3 | 41.2 | 20.6 |
| vsim_5 fun | 30 | 1.0 | 59.2 | 78.1 | 28.4 |
| ysim_2 fun | 60 | 2.2 | 38.8 | 38.7 | 10.7 |
| ysim_3 fun | 30 | 0.9 | 2.8 | 29.6 | 33.2 |
| ysim_4 fal | 45 | 1.6 | 34.8 | 32.4 | 22.2 |
| ysim_5 fun | 30 | 0.9 | 83.6 | 90.8 | 17.2 |
| ysim_6 fun | 30 | 1.0 | 28.5 | 38.1 | 24.3 |
| ysim_7 fal | 45 | 4.1 | 12.6 | 18.3 | 10.2 |
| ysim_8 fal | 30 | 1.8 | 64.7 | 58.6 | 38.2 |

**Known losses**

1. A flat false field that the judge cannot see is taken up and kept: the network and the receivers end 13 to 16 mm off (second draw, two planted cases).
2. A false field after a stop of two hours that the judge has not handed back by its last look at 60 minutes stays: one station about 40 mm off for two hours at a stated 8 to 9 mm, the network 5.2 mm (third draw, `ysim_1`).
3. Until a false field is handed back, 30 to 60 minutes, the network stands up to 25 mm off with 25 to 89 % of the held links that it has without the keys. In the first half hour after a give-back it holds 76 to 93 %, and as many as without the keys from then on.
4. A wide true move read at too few stations, or not read at all, is not taken up: the answer is that without the keys (second draw, four of six true moves).
5. One true move too small for the field took a station out that stays in without the keys (YONC, `xsim_3 thr`).
6. Shown by unit cases alone: the rebirth check, and the two mends for a station still open from an earlier stop.
7. In the first half hour after a give-back receivers started at the network's return stand, in the middle, 3 to 149 mm from those without the keys (at a natural stop, xore_5, 128 mm from the truth for 12), and within 7.7 mm at the end of each of 13 cases.

The frame keys change no product at the 19 reference networks; the simulator's stop writes one event more (`gates/cluster_drop/done/r66_cut_frame`). Not tried: two stops in a row with a station still open, broadcast clocks, GPS alone.
