# SVD: the station verdict: a whole station named faulty is barred from the datum roles and, confirmed, taken out

**STATUS**

- **id:** SVD
- **topic:** raim-qc
- **status:** open
- **summary:** Pre-registered 2026-12-17 on the managing session's order of that day (build 1 approved after the design of the station-fault study). A station whose data go wrong as a whole (an antenna moved, a clock or code stepped, noise grown) reaches the products through every satellite it serves. Build 1 joins two armed instruments: RAIM's attribution makes a station suspect (barred as datum receiver and satellite host, data kept), the congruence screen confirms it out (its observations withheld from the next epoch). The return edge is not built (build 2).
- **dates in the text:** 2026-12-17
- **knobs / posture:** new, default off: `network.station_verdict`; the test hook `network.station_verdict_plant`. No reference file armed (arming is the author's).
- **code:** branch `qc/station-verdict-2026-12-17` from `int/2026-12-01` at `2691aa2`, worktree `D:/GnssProcessorSupport/worktrees/verdict`.
- **run dirs:** proofs `D:/GnssProcessorSupport/runs_sv17/`; the fault study `D:/GnssProcessorSupport/runs_sf17/`, `runs_sfq/`, `runs_fn17/`.
- **source:** the study and the design `D:/GnssProcessorSupport/gates/station_faults_2026-12-17/STATION_FAULT_SPEC.md` (sections 13 to 16 and their addenda); build records `D:/GnssProcessorSupport/gates/station_verdict_build1/`.

**Outcome.** Open. The rule was read offline before any code: on 52 field networks (the networks of record and the rerun of 2026-12-17, days 143 to 147 and 153 to 155) it names no station; on the simulator it takes out a station moved by 5 cm or more within 1 to 6 minutes. It does not name a code step common to one signal (harmless), and it does not name a millisecond code clock jump or a tenfold noise burst, which hold wrong integers at the station: those need instruments of their own (STATION_FAULT_SPEC.md section 16.3). Build 1's proofs are appended below.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The rule of build 1

| from | to | when | effect from the next epoch |
|---|---|---|---|
| in | suspect | RAIM's attribution names the station with a robust prominence over 40 | not elected as a component's datum receiver, not seeded or grown as a satellite's host; data kept |
| suspect | in | no naming over the bar for 30 minutes | eligible again |
| suspect | out | a calibrated congruence sweep gives the station t over 4 | observations withheld at the network's input to the end of the run |

Nothing is read before the congruence screen is calibrated for the station nor in its first 10 minutes of sweeps (a cold network names stations at its first epochs). A suspect episode over an hour is reported once. Rule S (a station's share of GPS link-epochs the ring fix refuses for fraction at 8 times the network's median, read hourly from the third hour) is measure only.

## 2. What build 1 does not do

The return of an out station (build 2), an explicit release of its holds (its rows stop, as in an outage), a record on the product wire (the reader refuses an unknown record tag), and a carried state across a warm restart without `network.state_snapshot_station_memory_capture` (the state rides in the station memory section only).
