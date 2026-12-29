# SBI: a check of a station's band identity at the network's input

**STATUS**

- **id:** SBI
- **topic:** network producer
- **status:** closed
- **summary:** A network station can write another band's measurements in a band's columns. One did on 2026 days 154 and 155, and it corrupted the stream without a mark. The check compares each satellite's Doppler on two bands with the two frequencies; for Galileo, a second trigger compares the phases of three bands (part C). It is an instrument (`network.band_identity.trace`) and a response (`network.band_identity.response` park: the station's constellation leaves the network until it reads sound again). All default off in the loader. Written and run 2026-12-07 (merge round 27): the bar passes; armed that day in the GPS + Galileo reference files (trace, response park, third band).
- **dates in the text:** 2026-12-07
- **knobs / posture:** `network.band_identity.trace`, `response`, `doppler_bound`, `min_doppler_hz`, `fail_span_s`, `return_span_s`, `doppler`, `third_band`, `third_band_bound`; `trace`, `response` park and `third_band` armed 2026-12-07 in the GPS + Galileo reference files.
- **code:** `src/core/network/assembly/BandIdentity.cpp` and `BandIdentityThird.cpp` (headers in `include/network/assembly/`), `include/config/BandIdentityConfig.hpp`; the constellation form of `networkStationColdDrop` (`src/core/network/solve/StationEntry.cpp`); `ringFixForgetStation` (`src/core/network/ar/RingFix.cpp`); the injector's `doppler_scale` (`src/core/network/carry/Inject.cpp`); tests `test_network_band_identity.cpp`, `test_band_identity_third.cpp`, `test_band_identity_config.cpp`, `test_ring_fix_forget.cpp`, `test_inject_doppler_scale.cpp` (`tests/network/`). Branch `net/station-band-identity-2026-12-07`.
- **run dirs:** `D:/GnssProcessorSupport/runs_ge/_rap_{BIT,BID,BIP,BI3,BIJ}_*_6`, against `_rap_GED_*_6_e27` and `_rap_GEH_*_6_e27`; record `D:/GnssProcessorSupport/gates/merge_1207r27/record.md`.
- **source:** the managing session's order of 2026-12-07; the studies `STATION_FAULT.md` and `THIRD_BAND_CHECK.md` in `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/`.

**Outcome.** Built, run and passed on 2026-12-07 (engine m1207r27) and armed that day in the GPS + Galileo reference files. From 02:39 on 2026 day 154 the station HKSL00HKG delivers E6 measurements as E5a, and Galileo phase corrections moved by up to 0.9 cycle. The check names that station alone, on 154 and 155, and none on six sound days, whose products stay identical. With the response its Galileo leaves 90 seconds into the fault, and no correction then stands a quarter of a cycle off for five minutes. For Galileo only PALM00ATA is covered by neither trigger. Closed 2026-12-28.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The fault

HKSL00HKG's file labels its measurements E5a (C5Q, L5Q, D5Q) from the first epoch of day 154 to the end of day 155. From 02:39 on 154 most of
them are E6: the Doppler ratio to E1 is 0.8117, E6's, in place of 0.7468. Satellites change between the two, 128 times on day 155. The network
took the measurements as E5a. Three Galileo phase corrections on 154 and eight on 155 moved by over 0.25 cycle (most: 0.50 and 0.90;
`HELD_OUT_DAYS.md`), and the stream carried no mark of it.

The network's own instruments see the station 27 minutes after the fault on 154 and an hour after it on 155. By then two satellites are close to
a quarter of a cycle off. The input check sees it at once.

## 2. The check

At every synchronised epoch, for each station and constellation:

- **The bands** are those the station's model has chosen (`PppModel::latchedCanonicalPhaseOnBandDigit`): the lowest is the reference, and each
  other one is judged against it.
- **A line of sight fails** when the ratio of its two Dopplers is more than `doppler_bound` (0.03) off the ratio of the frequencies.
- **It is not judged** when a Doppler is missing or zero (GOP6 writes zeros), or when the first band's is under `min_doppler_hz` (300 Hz).
- **The epoch fails** for the constellation when any line of sight of it fails. It is clean when three or more are judged and none fails.

The defaults come from 259 whole days of stations without a fault, and from HKSL's two days with it (`STATION_FAULT.md` section 6):

| departure of the ratio, Galileo | 300 Hz floor (the default) | 200 Hz floor |
|---|---|---|
| sound stations, the largest of 6.9 million satellite-epochs | **0.0191** | 0.0308 (SOLO, day 146, at 225 Hz) |
| HKSL's E6 measurements | **0.05 to 0.08** | the same |

So the bound 0.03 lies between the two at 300 Hz and not at 200. The large departures of sound stations are all at 201 to 231 Hz. At 300 Hz
HKSL still has a failing satellite at every epoch after the fault. No sound station has two failing epochs in a row at either floor, so the
span of 90 s is never reached there.

**The instrument** (`trace`) writes an event where a satellite starts or stops failing, and a table at the run's end: the stations that failed,
with their longest run of failing epochs, and the count of stations that could not be judged.

**The response** (`response` park) also acts:

| edge | when | what |
|---|---|---|
| park | at a failing epoch, when the unbroken run of failing epochs began `fail_span_s` (90 s) earlier | the constellation's records leave the epoch, and what the station carries for it is erased |
| return | when the unbroken run of clean epochs began `return_span_s` (600 s) earlier | its records enter again; nothing carried comes back |

- A run of failing epochs ends only at an epoch that is judged without a failure. An epoch with nothing judged leaves it as it is.
- A run of clean epochs starts again at a failure and at an epoch with fewer than three judged.
- An epoch without data leaves both runs, so their spans run on through a gap.
- **GPS cannot be parked alone.** Without a GPS row the station's clock and its Galileo offset are one unknown, and the solve refuses the
  station at every epoch. A failing GPS parks the whole station, and the event says so.

## 3. Where it acts

`networkBandIdentity` runs after the second-band admission and before the epoch is formed, on that admission's contract: off, or with nothing
withheld, it returns the epoch it was given. A withheld record is a missing record for everything downstream. It cannot be an observer: an
observer reads the epoch after the withholding, so a parked constellation could never be judged again.

**The Doppler reaches the network only with a key armed.** `processing.rinex_types` is "CL" in every reference file; the loader adds D when either
key is on, with one log line. A record with Doppler alone is still dropped. No estimate reads it. One figure moves: the held-out user's count
of the raw signals of a satellite it left out (`TraceLogger`).

**With the keys off two log lines move:** the run-end listing of declared fields gains `station.band_identity`, and its count goes up by one.
The identity comparison requires exactly these two in a network run, by a rule written before any run
(`D:/GnssProcessorSupport/gates/merge_1207r27/LOG_RULE.md`).

## 4. What the park erases

Nothing the station carries for the constellation may cross the park: the carried values and the held integers both live 900 s without a
row, and the return comes after 600.

- **The carried values**, by `networkStationColdDrop`, which now also takes one constellation: the inter-system offset, receiver code and phase biases,
  slant ionospheres, phase colours, leveling ambiguities and the chain's memory of the station's arcs. The wet delay and the receiver clock are
  the station's and stay, except when the whole station is parked.
- **The satellites' parent edges stay.** The next election re-hosts a satellite whose parent station has no record of it, as at any gap. With
  the edge erased the satellite would count as returning (`childAbsentFromLastTree`), and the other stations' holds on it would be released.
- **The held links**, by `ringFixForgetStation`: released with the existing cause `gap`, and their records erased. Erasing the carried values
  alone would not be enough. While it is out a held link is inert: no row, no ring (`ringFixRings` reads present chords), no settled flag (the
  flag needs the link read in the epoch). But its integer could cross:
  - when the station leaves the tree, `ringFixApplyCuts` marks every held link the cut touches, absent ones too, to take its next stamps as
    its baseline (`rebase_stamps`), and `ringFixReleaseStep` then skips the `refloat` release at the return;
  - the held-first election could then take the old link as the station's tree edge. It reads the ring fix's links alone (`chainHeldArcs`), so
    an erased link is not offered to it.

  A link of the third signal held on such a link is released by the existing cause `pair`.

**The return is a return for the ledger** (standing invariant 7), and a first entry for the values.

## 5. Stated limits

- **Stations without second-band Doppler are not covered** (22 of 55). Their check is the ionosphere's factor from a third band. Sequenced.
- **The first epoch of a constellation is not judged:** the model chooses its bands inside that epoch, after this seam. On day 155 the fault is
  there from the first epoch, so the park comes at the fifth. The first four are in the cold start, and the park erases what they left at
  the station.
- **What the failing epochs put into the satellites is not undone.**
- **After a warm resume every constellation is unparked**, and a station that still fails enters again for `fail_span_s`.
- **The simulator is not covered:** its fixture has no Doppler. The table says so in one line.
- **The check says that two bands disagree,** not which of them is wrong.

Sequenced, not in this card: a response on the network's own instruments (the station's post-fit phase); the stream's word on a satellite no
station holds.

## 6. The bar

| arm | passes when |
|---|---|
| keys off, the fixed identity list | identical to round 26's engine (m1207r26); no log line moved but the two of section 3 |
| `trace` alone, eight days (143 to 147, 153 to 155) | products and network traces identical but for the figure of section 3; the table names HKSL00HKG alone on 154 and 155, and no station on the other six |
| `response` park, the six sound days | products identical to off |
| `response` park, 154 and 155 | HKSL's Galileo parked 90 s into the fault (154) and at the fifth epoch (155), never returned; no Galileo correction 0.25 cycle from the runs without the station; on 154 the satellites that hang on HKSL at the park are re-hosted at the next election, and the park releases no hold of any other station |
| the injected fault, one sound station | below |

**The injected fault.** The event harness gets the kind `doppler_scale`: at a named station and constellation, for a window, the Doppler of one
band multiplied by a factor (E6 over E5a: 1.08696). The arm: a sound station, the fault for five minutes. It passes when

1. the park comes 90 s after the fault's start;
2. the return comes 600 s after the first clean epoch, the one after the fault's last (at 30 s: 630 s after the last failing epoch);
3. no held integer and no carried value of that constellation at that station crosses the park;
4. the park releases no hold of any other station;
5. the other satellites' corrections, against the run without the injection, are reported.

The fault is in the Doppler alone, which no estimate reads, so the arm shows the response and its edges and nothing of the damage.

With them: the static checks, the seam gate, the snapshot pair, the full Debug suite.

## Results, 2026-12-07: the code and its unit cases

Written on bddd205 (round 26). Nothing run on data, no Release build.

- The full Debug suite passes: 6,095 cases in 879 suites, 5,993 passed, 102 skipped, 0 failed. 37 cases are new.
- `nom_epoch_lint.py`, `nom_n4_verify.py --whole` and `docs_record.py verify` pass.

## Part C, 2026-12-07: the third-band trigger

A second trigger of the same park, ordered the same day for the stations whose files carry no second-band Doppler. It lifts two limits of
section 5: 21 of those 22 stations are covered, and so is the simulator. The study, on 436 sound station-days and HKSL's two:
`D:/GnssProcessorSupport/gates/ge_port_2026-12-06/THIRD_BAND_CHECK.md`.

**Keys.** `third_band` (default off) and `doppler` (default on) switch the two triggers; `trace` and `response` act on those that are on. An armed
check with neither is refused. `third_band_bound` is 0.12. The other numbers below are constants of the key's struct.

### The figure

Galileo only. Band 3 is E5 where the station has it, else E5b. With the phases in metres and g = (f1 / f)^2, per satellite:

    I = (L1 - L3) / (g3 - 1)        the ionosphere, from bands 1 and 3
    e = (L2 - L1) + (g2 - 1) I      band 2 less what the other two say it should be

A sound column gives a constant e. A column with another signal gives an e that follows the ionosphere: the slope d of -e on I is that signal's g
less the column's.

| E5a column carries | E5a | E5 | E5b | E6 | E1 |
|---|---|---|---|---|---|
| d | 0 | -0.046 | -0.090 | **-0.275** | -0.793 |

| rule | value |
|---|---|
| a stretch ends | at a missing epoch or phase, at a step of e over 0.05 m or of I over 0.15 m, when a signal changes |
| the window | the last 1800 s of the stretch, at least 600 s; one pair every 30 s at most, so 60 pairs at any data rate |
| a satellite is judged | when the standard deviation of d is at most 0.03 (with a residual of at least 0.005 m) |
| the station fires | at an epoch where three judged satellites have a d over the bound |
| the station passes | at an epoch where three or more are judged and none is over |

At a sound station the third largest d never passes 0.049. At HKSL it stands at 0.28.

### What a fire does

A fire says that one of three columns is wrong. The network does not use the third, so a witness is asked:

| at that epoch | the station |
|---|---|
| the Doppler judges three or more satellites and none fails | reports a wrong third column, parks nothing |
| E5 fires and the station's E5b passes | the same |
| otherwise (E5b fires too, or no witness can speak) | parks its Galileo at once, and the event says whether the band could be told |

There is no span of epochs: the window is the waiting time.

**The return** is the 600 s of section 2. An epoch is clean when no Doppler fails, no fire stands, and at least one of these holds: the Doppler
judges three or more, the third band passes, or a fire is cleared. So either trigger's pass can bring a constellation back, and a failure of
either keeps it out.

### Where it acts

In the same seam and before the same withholding. The third phase is read from the epoch's records (the parser keeps it already). Nothing is
written into them, so no model and no roster sees it. The stretches live in `station.band_identity`, outside the snapshot, so the declared fields
and the log rule of section 3 are unchanged.

**Report.** Events `band_identity_third_fire` and `band_identity_third_pass`; the park's event names its trigger. At the run's end: per station
its third band, the share of epochs judged and the largest d of three satellites; the epochs fired; the parks by trigger.

### Stated limits of part C

- **The first epoch of a constellation is not read**, as in section 5. A run that starts at 00:00 on day 155 fires at 00:10:00, where the study's
  file reading gives 00:09:30.
- **Blind for the first 600 s**, of a station and of a resumed run.
- **PALM is judged 22 % of the time:** its ionosphere hardly changes. For the same reason the fault hardly acts there.
- **GPS is left to the Doppler.** The L5 of its older satellites drifts by up to 17 cm a day, and a failing GPS parks the whole station.
- **Not seen:** a fault in the code alone; E5 or E5b in the E5a column (under the bound); a column in another band's cycles (its e steps at every
  epoch, so no stretch is long enough).
- **Data slower than 30 s is never judged:** a gap over 45 s ends a stretch. At a faster rate a loss of under 45 s ends it only if e or I steps.

### The bar's additions

| arm | passes when |
|---|---|
| `trace` with `third_band`, eight days | products identical; the table names HKSL00HKG alone, from 02:52 on 154 and 00:10:00 on 155 |
| the same, the simulator | judged (by E5b), never fires |
| `doppler` off, `third_band` on, `response` park, 154 and 155 | HKSL's Galileo parked at those times, never returned; no Galileo correction 0.25 cycle from the runs without the station |

### Results, 2026-12-07: part C's code and its unit cases

Nothing run on data, no Release build.

- The full Debug suite passes: 6,118 cases in 884 suites, 6,016 passed, 102 skipped, 0 failed. 23 cases are new with part C.
- Added to the run-end report at the managing session's word: one line per constellation that names the stations the Doppler does not judge and
  those no trigger does (judged: at half of the station's epochs or more). Two cases more.
- `nom_epoch_lint.py`, `nom_n4_verify.py --whole` and `docs_record.py verify` pass.

## Results, 2026-12-07: the runs

Merge round 27. Engine m1207r27 (sha256[:16] 02326f7568382ffd), built at d78754f, against m1207r26; the arms run 6 h. The record, with the pairs and
the arms by name: `D:/GnssProcessorSupport/gates/merge_1207r27/record.md`.

| arm of the bar | result |
|---|---|
| keys off | 197 user starts, 9 networks, 17 pairs of round 25's list and the snapshot pair: no byte differs but timing, no log line moved but the two of section 3 |
| `trace`, both triggers, eight days and the simulator (`_rap_BIT_*`) | products identical to off; HKSL00HKG alone, on 154 and 155; the figure of section 3 did not move |
| `trace`, the Doppler alone, 154 and 155 (`_rap_BID_*`) | the same Doppler table, products identical to off |
| park, both triggers, six sound days and the simulator (`_rap_BIP_*`) | products and traces identical to off, no park |
| park, both triggers, 154 and 155 (`_rap_BIP_*`) | below |
| park, the third band alone, 154 and 155 (`_rap_BI3_*`) | below |
| the injected fault (`_rap_BIJ_n145_6`) | its five points pass, below |
| file checks, seam gate, snapshot pair, suite | pass; 6,120 cases in 884 suites, 6,018 passed, 102 skipped, 0 failed. The seam gate's own tool says FAIL: its network arm shows the two log lines of section 3 and nothing else. The managing session ruled that it passes under the log rule |

### What the two triggers read

| day | largest departure of the Doppler ratio, Galileo (bound 0.03) | largest d of three satellites (bound 0.12) |
|---|---|---|
| 143 to 147, 153 | 0.0086 to 0.0153 | 0.028 to 0.046 |
| **154** | **0.0664**, HKSL, failing from 02:39:30 | **0.296**, HKSL, firing from 02:52:00 |
| **155** | **0.0665**, HKSL, failing from 00:00:30 | **0.290**, HKSL, firing from 00:10:00 |
| simulator | no Doppler | 0.013; all 60 stations judged, by E5b |

For Galileo only PALM00ATA is covered by neither trigger: the third band judges it at 0 to 17 % of these runs' epochs. For GPS the 22 stations
without a second-band Doppler are covered by nothing.

### The park on 154 and 155

| | both triggers, 154 | both triggers, 155 | third band alone, 154 | third band alone, 155 |
|---|---|---|---|---|
| parked at | 02:41:00, 90 s into the fault | 00:02:00, the fifth epoch | 02:52:00 | 00:10:00 |
| returned | never | never | never | never |
| other stations' releases changed by the park, in the next ten minutes | none | none | none | none |
| satellites 0.25 cycle off for five minutes in a row, from 00:20 | 0 | 0 | 0 | 0 |
| satellite-epochs 0.25 cycle off or more, after the park | 0 | **7** | 0 | **4** |
| the same, after 01:00 | 0 | 0 | 0 | 0 |
| the same, after 01:00, keys off | 232 | 707 | 232 | 707 |

A correction's distance is to the run without the station (`_rap_GEJ_n154_6`, `_rap_GEJ_n155_6`), in narrow-lane cycles. Every run emits all its 720
epochs.

- **The 0.25 cycle line of the bar.** "For five minutes in a row, from 00:20" is the measure written before the build, and it holds in all four runs.
  Read for every single epoch, the line is broken on 155. With both triggers: E10 at 00:02:30 and 00:03:00; E18 at 00:24:00, 00:24:30, 00:25:00,
  00:28:00 and 00:28:30; 0.35 at most. With the third band alone: E18 at four epochs from 00:23:30 to 00:28:30, 0.27 at most. All lie in
  the first half hour of the cold start. With the keys off E18 reaches 0.16 in those minutes, so there the parked runs are further from the
  reference. The cause was not traced.
- **What the third band's 13 minutes of waiting left on 154:** at most 0.019 cycle (E15 at 02:52:00), 0.001 twenty minutes later.
- **The re-hosting line of the bar has nothing to show on 154.** HKSL has no data in the network from 02:33:00, and the fault comes with its return. Its
  links were released in that gap, and no satellite hung on it at the park. The injected fault shows the re-hosting.

### The injected fault

DJIG00DJI on day 145: its Galileo D5 times 1.08696, from 03:00:00 for 300 s.

1. Parked at 03:01:30, 90 s after the start.
2. Returned at 03:15:00, 600 s after the first clean epoch.
3. Nothing crossed. The park released 7 held links and erased 34 carried values. At the return all 16 ambiguities are new; the first new holds come at
   03:29:30. The six links held both before and after differ by one common shift (-3 and +2 cycles), the receiver's own bias, so the new integers
   agree with the old.
4. No hold of another station was released, at the park or in the next ten minutes.
5. The corrections of the other satellites move by at most 1.8 mm.

The two satellites that hung on DJIG were re-hosted at the park's own epoch (E08 to SYOG, E32 to YKRO), and neither counted as returning.

## 2026-12-22: the position a station learned stays through a park, and that is meant

A reading of the code (finding other-3, `D:/GnssProcessorSupport/gates/latex_docs_1222/CODE_FINDINGS_2.md`) noted that the park of a whole station erases everything the station carries but its position offset (`network.station_position_prior`), and proposed to erase it too. **It gets no mend.**

- The ruling of 2026-12-18 (card [SPC](../../cards/network-vehicle/SPC-STATION-POSITION-CONSTRAINT.md), "the re-birth serves every return of a station to the solve") says that the position comes back at the coordinate it had, held plus learned. The position belongs to the station, not to the measurements that left.
- The size speaks for it as well (`gates/week_1221/reports/cards-census_19.md`): the one fault traced moved the offset by 0.01 mm, and erasing it would lose the 2.5 mm that the station had learned.
- No run read parks a whole station. The parks on record are Galileo's alone.

Only the comment above the park in `BandIdentity.cpp` was wrong ("nothing crosses the park"). It is corrected in addd539, with the same sentence in `BandIdentity.hpp`.
