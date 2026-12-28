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

**Outcome.** Mended under the armed key, without a new one. The cluster found the fault at 28 of 3,272 three-hour starts with two
systems and at 28 of 3,272 with GPS alone, none of them a start of the record. On six starts read here the two faulty ones now choose
L2W, keep their satellites and fix at 27.5 and 26.5 minutes instead of 132.5 and 111; the other four give the same bytes. Open: a
stream with no phase bias at all at the first epoch, a live receiver that decides before the first correction arrives, and a receiver
that tracks no L2W.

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
