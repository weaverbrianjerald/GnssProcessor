# SBI: a check of a station's band identity at the network's input

**STATUS**

- **id:** SBI
- **topic:** network producer
- **status:** open
- **summary:** A network station can write another band's measurements in a band's columns. One did on 2026 days 154 and 155, and it corrupted the stream without a mark. The check compares each satellite's Doppler on two bands with the two frequencies. It is an instrument (`network.band_identity.trace`) and a response (`network.band_identity.response` park: the station's constellation leaves the network until it reads sound again). Both default off. Written 2026-12-07; the unit cases pass, no run yet.
- **dates in the text:** 2026-12-07
- **knobs / posture:** `network.band_identity.trace`, `response`, `doppler_bound`, `min_doppler_hz`, `fail_span_s`, `return_span_s`; in no reference file.
- **code:** `src/core/network/assembly/BandIdentity.cpp`, `include/network/assembly/BandIdentity.hpp`, `include/config/BandIdentityConfig.hpp`; the constellation form of `networkStationColdDrop` (`src/core/network/solve/StationEntry.cpp`); `ringFixForgetStation` (`src/core/network/ar/RingFix.cpp`); the injector's `doppler_scale` (`src/core/network/carry/Inject.cpp`); tests `test_network_band_identity.cpp`, `test_band_identity_config.cpp`, `test_ring_fix_forget.cpp`, `test_inject_doppler_scale.cpp` (`tests/network/`). Branch `net/station-band-identity-2026-12-07`.
- **run dirs:** none yet.
- **source:** the managing session's order of 2026-12-07; the study `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/STATION_FAULT.md`.

**Outcome.** Open, nothing run. From 02:39 on 2026 day 154 the station HKSL00HKG delivers E6 measurements as E5a. It moved Galileo phase corrections by up to 0.9 cycle, and users lost their fixes or took wrong ones. The station's own file shows the fault: its Doppler ratio is 0.8117 where E5a gives 0.7468. With the response armed, such a station's Galileo is taken out 90 seconds after the fault and returns after ten minutes without one. 22 of the 55 stations write no second-band Doppler and are not covered.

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
