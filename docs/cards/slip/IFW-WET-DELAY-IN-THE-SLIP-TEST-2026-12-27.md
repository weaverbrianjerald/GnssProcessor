# IFW: the wet delay is missing in the IF-phase slip test's values

**STATUS**

- **id:** IFW
- **topic:** slip
- **status:** open
- **summary:** The IF-phase slip test compares a station's phases at two epochs after the model is taken out; the model holds no wet delay. Over 30 s its change is some millimetres, over an hour without data decimetres. After a stop of an hour a third of the arcs pass their bars without a slip, and route D of the earthquake response reads a westward displacement common to all stations. The key `network.cycle_slip.if_phase_td_wet_delay` (off) takes the change out with the zenith wet delay the network carries.
- **dates in the text:** 2026-12-27
- **knobs / posture:** `network.cycle_slip.if_phase_td_wet_delay`, default off, nothing armed.
- **code:** branch `net/slip-test-wet-delay-2026-12-27`, on the stop unit's bdc7042.
- **run dirs:** none yet; desk scripts `D:/GnssProcessorSupport/gates/stop_form_d_1227/wet_desk.py`, `wet_block.py`.
- **source:** a common westward displacement at every stop, measured by the session slipmove-r50b on 2026-12-27 (`gates/earthquake_r46/which_side/NOTE.md`) and explained by the session netstop-next.

**Outcome.** Open. On the values of kept runs the missing term is the network's own wet delay: fitted 12.3 to 14.1 cm where 12.4 to 14.1 are carried. With it taken out the common displacement of 3 to 8 cm is gone, the scatter of the stations' displacements falls from 5 to 9 cm to about 1 cm, and 32 to 49 arcs of about 570 pass the bar in place of 178 to 193. Built behind its key; not run.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-27: found, measured on kept runs, built

**What the test compares.** For each satellite of a station the ionosphere-free phase, observed less modelled, less that of the chain's reference satellite; then the difference between two epochs. The modelled phase holds the geometry, the clocks, the hydrostatic delay and the wind-up. It holds no wet delay, because the wet delay is estimated.

**What is left in the difference:** the zenith wet delay times the change of the wet mapping function, less the same for the reference. The test was built for epochs 1 to 30 s apart. A station that was silent is compared with its last epoch however long that was.

**Why it looks like a move to the west.** Seen from a station most satellites go from west to east. Over an hour those in the east sink and their path through the wet air grows; those in the west rise and theirs shrinks. A move of the station to the west does the same to the ranges.

**Measured** (`wet_desk.py`; the test's values at the first epoch after an hour's stop, nothing moved, runs on the files of the day; the zenith wet delay first fitted beside the displacement, then taken out with the value carried before the stop; medians over the stations, cm):

| stop | fitted | carried | common east, as now | common east, taken out | scatter east, as now | taken out | left by the fit, as now | taken out |
|---|---|---|---|---|---|---|---|---|
| Oregon, day 317 | 3.4 | 3.6 | -3.1 | 0.6 | 2.0 | 0.4 | 1.0 | 0.4 |
| day 146 | 14.1 | 14.0 | -5.1 | 0.0 | 7.4 | 1.1 | 5.5 | 1.0 |
| day 147 | 13.5 | 14.0 | -4.8 | 0.4 | 6.9 | 1.6 | 7.0 | 1.0 |
| day 154 | 12.3 | 14.1 | -3.4 | 0.0 | 4.8 | 1.2 | 8.4 | 0.9 |
| day 155 | 12.5 | 12.4 | -7.9 | 0.2 | 7.4 | 0.8 | 8.7 | 1.0 |

**What it does today** (`wet_block.py`):

- Arcs over the bar of 10.7 cm after the stop: 178, 193, 178 and 183 of 581, 583, 573 and 553 on the four days; with the change taken out 32, 49, 38 and 34.
- Route D on 30 of Oregon's 45 stations moved together, stations read by the size of the move, no row left out: 0 at 10 cm, 0 at 15, 10 at 20, 23 at 35, 25 at 50. With the change taken out 18, 24, 25, 26, 26. Nobody at rest is read in either form, at any of the five stops, nor in the block case.

**The change.** With the key on the detector keeps the mapping function of the epoch its stored values belong to. At the next epoch each stored value is moved by the carried zenith wet delay times the change of its mapping function, less the reference's, before the reference is judged. The wet delay is taken as constant between the two epochs. A station that never had a carried value is as before. One that was away for longer than the prune's horizon (900 s) has lost it in the network; the detector keeps the last value it was given and uses that.

**What is not known of the wet delay goes into the noise** (asked for by the session slipmove-r50b as second reader). A station at its first epoch can carry -0.64 m with a standard deviation of 0.97 m (MTCL00USA, day 317); taken out as if it were exact that would put decimetres on its arcs. With every value goes the carried standard deviation at that epoch (the variance of the carried prior plus the process noise `network.zwd_carry_q` over the gap, 1.4 cm after an hour, 3.3 cm after six) times the change of the mapping function less the reference's. It is added, root sum of squares, to the value's scale in the bars: the slip test's, the common-band preview's and the bar by which route D calls an arc slipped or kept. It is not in the scale of route D's rows. The error of the wet delay is one number for the whole station; in every row as if each had its own it widens the stated noise and does not show in what the fit leaves, by which route D divides. Tried on the desk by slipmove-r50b at seven stops with nothing moved, the largest reading at rest came to 0.97 of the bar (GOPE00CZE, day 155) with it in the rows and to 0.84 without (`gates/earthquake_r46/which_side/wet_floor.txt`, `wet_form.txt`).

**A value not known better than its own size stays in.** The square of the true delay is on average the square of the carried value less its variance. Taken out, an error of the size of the variance is left; left in, the delay itself. So it is taken out where its square is over twice the variance at that epoch. When a station's wet delay is first carried its standard deviation is about 60 cm; it is under 3 cm after 16 minutes in the middle and after 30 at the latest (slipmove-r50b, five networks of the record, `gates/stop_form_d_1227/SECOND_READING_slipmove_IFW.md`).

**It applies to every epoch and to route D's reading over a stop,** not only over gaps. The term is in every value and grows with the interval: up to about 1 cm on a low arc at 30 s, several times that at 300 s. A rule "only over gaps" would leave it in where the network runs at a slower rate. The price: every run's numbers move a little, so the record's rows are run with the key alone. A satellite that becomes the reference and was not there before has no known change; what it leaves is common to the chain and goes with the median by which a change of the reference moves it.

**Measured by the second reader** on five networks of the record, 2.7 million values at 30 s: the change is 0.7 mm in the middle, 8 to 9 mm at 99 %. With it out the scatter at 15 to 20 degrees falls from 9.1 to 8.0 mm, and two values pass their bar that did not before. Over an hour a station's wet delay changes by 0.4 cm in the middle, 1.9 at 95 % and 5.3 at most; 4.5 cm would be needed to bring an arc at 15 degrees to the bar of 10.7 cm.

**At the run's end** one line names the number of stations and the largest change taken out with the time it spans, the copies on which route D reads a stop included.

**Unit cases** (`tests/test_if_phase_wet_delay.cpp`): an hour's change is taken out; its uncertainty is published and enters the bar; a value not known yet stays in; the last value given is kept; a copy reports back; a slip keeps its size; a changed reference, one that was there before and one that was not; an unknown value, and one that becomes known.

**To be read:** the block at 50, 35, 20, 10 and 7 cm with the stop unit, the stops with nothing moved, then the record's rows with the key alone, since ordinary epochs change by millimetres as well.
