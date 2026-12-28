# PLB: the phase a receiver starts on must be one the network corrects

**STATUS**

- **id:** PLB
- **topic:** user-ar
- **status:** open
- **summary:** A receiver decides one code and one phase signal per band at a constellation's first epoch and keeps both for the
  run. The code counted only satellites with a code bias on the stream (`network.closed_loop.code_latch_bias_coverage`, armed); the
  phase was decided by plain count. One missing L2W phase let L2S win band 2, the stream has no phase bias for L2S, and the rule for
  satellites without a phase bias left every GPS satellite out for the whole run. The phase is now counted the same way. No new key.
- **source:** the HPC session's report `D:/GnssProcessorSupport/gates/week_1221/reports/hpc_02.md`, section 4; the forecast
  `D:/GnssProcessorSupport/gates/userside_1221/latch/FORECAST_latch.md`.

**Outcome.** Mended under the armed key, without a new one. The fault stood at 28 of 3,272 three-hour starts with two systems and at 28
of 3,272 with GPS alone, none of them a start of the record. With the mend all 56 keep their GPS satellites, and no other start changes
by a byte. With two systems their first lasting fix comes at 12.5 minutes instead of 42.5 (middle). Two of the 28 are worse than the
forecast allowed: one settles 8.6 mm higher, one fixes 11 minutes later. Open: a stream without phase biases at the first epoch, a live
receiver that decides before the first correction, a receiver without L2W.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What is shown

**The case.** SCRZ, 2026 day 145, two systems, begun six epochs before a start of the record. At the first epoch ten GPS satellites
have L2S and nine have L2W. The plain count chooses L2S for the whole run.

1. The network emits phase biases for L1C and L2W. It has none for L2S, L2L or L1W.
2. `network.closed_loop.drop_unrecorded_phase_bias` (armed) leaves out a satellite whose modelled phase has no bias on the stream.
3. So every GPS satellite is left out at every epoch, and the receiver runs on Galileo alone.

Its half-hour medians are 646, 504, 301 and 294 mm in the first two hours. The start one epoch later, with L2W chosen, has 106, 19,
11 and 17 mm.

**How often** (the cluster, three-hour starts at 21 hours of eight days, engine of round 53):

| | two systems | GPS alone |
|---|---|---|
| starts | 3,272 | 3,272 |
| with this fault | 28 | 28 |
| first hour, median error | 116 mm (the others 19) | no position |
| first lasting fix, median | 42.5 min (the others 12.5) | none |

POHN 14, WUH2, KOKB and IISC 4 each, HARB and DUBO 1 each. With GPS alone the receiver has nothing left and gives no position.

## 2. The mend

- `RealTimeEngine::refreshLatchBiasCoverage_` collects the phase biases of the stream beside the code biases. It asks the store
  with the call and the age limit of the rule that leaves the satellites out.
- `PppModel::decideConstellationCanonicals` counts a phase candidate only on satellites whose bias for that phase is there. A band's
  code and phase are judged apart. A band without any phase bias on the stream keeps the plain count.
- Under the rule of preference (`network.closed_loop.signal_rule` "priority") the phase is decided first and the code follows its
  attribute, so there a ruled phase takes the code along.
- The run-end line says how often it acted: "phase cells ruled N (moved M)".

The key keeps its name, `code_latch_bias_coverage`, and now rules both.

## 3. Six starts

Engine of round 53 against the same sources with the mend, day files of the zero rule's arming:

| start | today | mended |
|---|---|---|
| 145 SCRZ, six epochs early | L2S 10 over L2W 9; lasting hold 132.5 min; last hour 44.7 mm | L2W; 27.5 min; 15.9 mm |
| 153 SCRZ, four epochs early | L2S 10 over L2W 8; 111.0 min; 26.6 mm | L2W; 26.5 min; 13.4 mm |
| each of these one epoch later; 145 SCRZ and 146 UTQI of the record | L2W | the same bytes in every table |

Every line of the forecast for these six is met.

## 4. Open

1. **No phase bias at all at the first epoch.** The plain count then decides for good, and the same missing L2W gives the same lost
   run. The code is already ruled there, so the phase with the ruled code's attribute (C2W: L2W) is the better fallback, when the
   receiver tracks it. The finished products of the record carry the biases from their first epoch.
2. **A live receiver may decide on an empty stream.** The signals are decided in the first epoch's model, before the engine asks
   whether corrections have arrived. Holding the decision for a constellation until the stream has a bias for it would close this
   and point 1 together.
3. **A receiver without L2W** keeps L2S or L2L, and the rule leaves all its GPS satellites out for the run. Not new. Such a band
   would better give up its phase and leave the satellite on band 1.
4. **A thin start.** One satellite with a bias is enough to rule a band. On a stream with two phases of one band (every signal of the
   full network) a phase with one bias at the first epoch could win over the one every receiver tracks. A floor, such as half of
   the satellites that track the band, belongs in before such a stream is used.
5. **`channel_mode` "all"** models a second phase of the band, and a second phase without a bias still leaves the satellite out.

## 2026-12-28: the hourly starts and the five begins on the cluster

Engine of round 53's sources against the same with 2f9b620 (OSU cluster, Linux), files of 1bd2694. The hourly starts read the 24 h
networks of eight days, 21 hours a day. The forecast was frozen before (`latch/FORECAST_latch.md`).

| set | pairs | phase moved | differ without a move |
|---|---|---|---|
| hourly starts, two systems | 3,272 | 28 | 0 |
| hourly starts, GPS alone | 3,272 | 28 | 0 |
| record's starts and the simulator at five begins, two systems | 2,170 | 2 (SCRZ) | 0 |
| the same, GPS alone | 2,170 | 2 (SCRZ) | 0 |

- **The 868 starts of the record: none moved, the same bytes.**
- The 28 and 28 are the starts named before. GPS satellites left out at the start: more than three at 28 and 28, now at none.

| the moved hourly starts, middle | two systems, before | after | GPS alone, before | after |
|---|---|---|---|---|
| first hour, mm | 116.2 | 23.9 | 1,732 | 146 |
| after the first hour, mm | 22.3 | 19.2 | 1,732 | 26.7 |
| last hour, mm | 23.6 | 19.3 | 1,732 | 25.4 |
| first lasting fix, min | 42.5 | 12.5 | none at 28 | 49.8, none at 2 |

**The forecast:** every line on what should happen is met. **The line on harm is met too, at two starts with two systems** (a start that
settles over 5 mm worse or holds over 5 minutes later):

1. KOKB, day 146, 15:00: 18.4 to 27.0 mm after the first hour. Its fix comes sooner, at 39.0 minutes instead of 43.5.
2. IISC, day 145, 12:00: first lasting fix at 66.0 minutes instead of 55.0. It then settles better, 40.7 mm instead of 58.2.

Over 5 mm or 5 minutes among the 28: after the first hour 14 better, 1 worse; last hour 15 better, 4 worse; first fix 26 sooner, 1 later.
The three starts on either side settle at 11.8 to 21.3 mm at KOKB and fix at 13.5 to 38.5 minutes at IISC, with their GPS satellites
all along. So both starts stand a little outside what the receiver does in the hours around them. Why is not looked into.

**Ruling (the managing session, 2026-12-28 01:45): the mend rides round 54, without a key,** although the line on harm is met. Its
reason: both starts are among the 60 the mend is for, each is compared with a run that had lost every GPS satellite, and each is better
on the other measure. No start outside the 60 changes. The conditions:

1. **The two starts stay named, cause not looked into:** KOKB, day 146, 15:00 (fix 43.5 to 39.0 minutes, after the first hour 18.4 to
   27.0 mm) and IISC, day 145, 12:00 (fix 55.0 to 66.0 minutes, after the first hour 58.2 to 40.7 mm). One look at KOKB's 8.6 mm is
   owed after the round.
2. **Next step: the three gaps the mend leaves,** points 1 to 3 of section 4: no phase bias at all at the first epoch, a live receiver
   that starts before its first correction, a receiver that does not track L2W.
3. **The proof:** hourly starts and starts at five begins on the OSU cluster, both sides built and run on Linux. On Windows six starts
   and 64 unit cases ran, not the whole suite.

**A false warning, mended after the cluster's proof (7f52644).** As built, collecting the phase biases counted a miss at every tracked
phase the stream has no bias for, so every receiver logged "SSR bias attribute mismatches" for signals it does not use, such as L2S.
The integrating session found it. The collection now asks `SsrCorrectionStore::hasPhaseBias`, which counts nothing. The six starts of
section 3 again, on Windows: every table the same bytes as before this change, the line gone at all six. Against the engine without the
mend the whole log of the four starts whose phase does not move differs in three lines a run, those that now name the phase cells. 161
of 161 unit cases. The cluster's 10,884 pairs were not run again.

## 2026-12-28, after round 54: together with the wait of 90 s

The wait (`network.closed_loop.epoch_wait_s`, card [RGW](RGW-REGIONAL-PAIR-ON-THE-WIRE.md)) was proven on round 53's engine, which has no
mend; the mend was proven on files without the wait. The six starts of section 3 on round 54's engine (`gnss_processor_m1228r54.exe`,
f4c0b2411e826792, Windows), at a wait of 0 and of 90 s: every table the same bytes in six of six, and the phase moved at the same two
starts. The forecast was frozen before (`D:/GnssProcessorSupport/gates/userside_1221/latch/FORECAST_wait_and_latch.md`) and is met. The
reason: the satellites' biases reach the receiver at the handover of each network epoch, before it computes that epoch, with the wait and
without it.

## 2026-12-28: the two starts of the line on harm, looked into

The condition of the ruling of 01:45. The HPC session ran both starts again with full traces, on both sides, and the mended starts one hour
before and after (`gates/hpc_1227/keepplb/`); readers `gates/userside_1221/latch/kokb.py` and `same_hour.py`. Medians in the same hour of
the day, epochs with held integers:

| | the receiver | 3D, mm | height, mm | stated 3D, mm |
|---|---|---|---|---|
| KOKB, day 146, 17:00 to 18:00 | 15:00, before the mend (Galileo alone) | 12.2 | -5 | 27.3 |
| | 15:00, mended | 22.1 | -20 | 18.8 |
| | 16:00, both systems all along | 20.4 | -19 | 18.9 |
| IISC, day 145, 14:00 to 15:00 | 12:00, before the mend (Galileo, at times one or two of GPS) | 49.7 | +48 | 42.1 |
| | 12:00, mended | 38.2 | +37 | 23.0 |
| | 13:00, both systems all along | 25.4 | +25 | 24.3 |

- **KOKB's 8.6 mm are not a fault of the mend.** The mended start stands where the start of 16:00 stands, within 2 mm, with the same
  integers: of the satellites held in both, none differs, nor against 14:00 or the start before the mend. With GPS the height is about
  20 mm too low in that hour, whatever the begin. Galileo alone stood nearer to the truth there, inside its larger stated error.
- **IISC fixes 11 minutes later because more is asked.** Before the mend six Galileo pairs pass at minute 54.5. With the mend 11 or 12
  pairs of both systems are searched, their test refuses until minute 65.5, and 11 satellites are held at 66. The integers are the
  same as before the mend and as in the start of 13:00. The error from then on is smaller.

So neither start shows harm by the mend. What is not explained is why GPS lowers the height at KOKB in that hour.

## 2026-12-28: the same fault, and the mend, inside the network's proof of a station

Found by the session slipmove-r50b (page `gates/week_1221/kit3_144/KIT300UZB_day144.md`). The network proves a station that was taken out
with a receiver engine of its own, which reads the same stream and chooses its signals by the same first epoch.

**The case.** 2026 day 144, whole day, two systems. KIT300UZB goes out at 20:00 (rule K) and its engine starts at 20:00:30, with L2L on nine
GPS satellites and L2W on eight. The stream has phase biases for L1C and L2W.

| | round 53 | with the mend |
|---|---|---|
| code rows in the first window of the proof, 20:05:30 | 114, Galileo alone | 254 |
| the end | 23:00:30, unsettled after three hours, by its stated error | **21:00:00, returned** |

- **It is this mend and no other piece of round 54:** the HPC session ran round 53 with 2f9b620 alone; the station returns at the same epoch and
  `products.txt` equals round 54's to the byte.
- **The return is right:** within 4 mm horizontally of the place before the outage; none of its holds contradicted by the rule of the
  held-link audit (one short hold, G08, not decided); no integer of the rest of the network differs in 223,088 held link-epochs.
- So the fault also kept a sound station out of the network for the rest of a day. Round 53 and older runs of whole days carry it wherever
  a station's proof begins at such an epoch. The record's six-hour networks do not (products equal in 18 of 18).

The station's file and the events of both runs were read again for this entry (`latch/kit3.py`, `kit3_ev.py`): the counts above agree.

**Open, 6. Nothing names the phases that a station's engine has taken.** The lines of the choice ("Canonical latch ...") go to the engine's
own log, which the network's run does not keep. One row in `network_events.csv` at the engine's first epoch, the signals by system and
band, would have shown this at once. Measure only; the rows of runs with a station under proof grow by one.
