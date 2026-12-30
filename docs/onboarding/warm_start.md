# Warm start: a network run resumed at a chosen time

A test of a response to a disturbance (an outage, a satellite clock step, a code-bias event) otherwise starts from a cold network one to three hours before the disturbance, because the network needs that long to converge and to fix its integers. A warm start resumes the network from a state saved just before the chosen time and runs from there. The tool is `scripts/warm_start.py`; it uses the seed and leg mechanics of `scripts/event_leg.py` ([Event legs](event_legs.md)). The measurements behind this page are card [WRS](../cards/harness/WRS-WARM-RESUME-REFERENCE.md).

## The command

```
set RAPID_RUNS_ROOT=D:/GnssProcessorSupport/runs_nom
python scripts/warm_start.py run --base <configuration> --start HH:MM --end HH:MM --name <name> --exe <Release exe> --gate
```

- `--base`: the configuration, a reference file (`config/golden/golden_field_refound.json`) or an arm's `arm.json`.
- `--start`, `--end`: times of day (GPS time, as the observation and product files) of the first resumed epoch and of the last epoch, on the day of the configuration's observations.
- `--name`: names the seed `evseed_<name>` and the leg `evleg_<name>` under the runs root.
- `--gate`: every engine run goes through the machine's run gate (`D:/GnssProcessorSupport/gates/run_queue/slots.py`).
- `--leg-extra '<json>'`: the keys under test, merged into the leg's configuration (the same keys go into a second leg without them for the comparison).

What it does, in order:
1. The seed. When `evseed_<name>` does not exist, it writes one: the configuration from its own start to `--start` plus `--margin-min` minutes (default 10), with every capture key armed and one snapshot copy at the epoch before `--start`. The seed is written once and reused by every later leg of the same name. The seed must hold a snapshot copy at the epoch before `--start`: when it does not (a seed written for another start, or an epoch gap in a new one), the tool stops before the leg and lists the copies the seed holds. A leg is never made from another copy.
2. The leg. It resumes from that copy with every restore key armed and runs to `--end`.
3. The checks (below). `python scripts/warm_start.py check --seed <seed dir> --leg <leg dir>` runs them alone.

## The checks that say the start is sound

| check | passes when |
|---|---|
| C1 | the leg exited 0 and resumed warm (a "warm resume restored" line, no refusal, no cold start) |
| C2 | every saved section the leg arms was restored and none refused or absent: the chain memory, the station memory, the built-in user's filter where the leg arms it |
| C3 | at the leg's first epoch the held links equal the seed's at the same epoch, with the same integers |
| C4 | at the leg's first epoch no topology event that the seed does not have: a station or satellite seen before the seam reads as present, never as a first sighting. The notes a resume writes about itself are left out: `verdict_windows_restarted`; `sta_user_started` of a station that was out before the start, whose proof of return begins again; and `sta_question_proof` of a station whose question (`network.station_verdict_question`) stood in the seed at the epoch before the start, measured from the same place, once a station and only where the leg's log says that the questions were restored. Such a question closes later than in the seed: its proof begins again, and the check names the station |
| C5 | reported: over the seed's margin, the between-satellite differences of clocks, code biases and phase biases (wrapped to the wavelength) against the seed, median and largest |

## What crosses the seam

The capture and restore keys the tool arms (every key under `network.` unless named otherwise):

Since 2026-11-22 (the author's adoption of the warm start) `scripts/event_leg.py` and `scripts/warm_start.py` arm the four memory keys by default, each where its prerequisite holds: `state_snapshot_station_memory_capture` where the seed accumulates its wind-up, `state_snapshot_park_capture` where `readmit_seed_horizon_s` is above zero, and each restore where the seed wrote its section. `--no-station-memory-restore` and `--no-park-restore` of `scripts/event_leg.py` give the null legs. The four keys stay off in the loader and in the reference files.

| state | write key | read key |
|---|---|---|
| shared carries, satellite records | always | always |
| the values the reference clocks are pinned at, each clock's last steps (`network/state/ClockStepMemory.hpp`) | always, where measured clock steps are applied | always, there; a run that applies none refuses a state whose reference clock has moved |
| clock and phase-anchor frame | `state_snapshot_frame_capture` | `resume_frame_restore` |
| coupling and dense border | `state_snapshot_coupling_capture` | `resume_coupling_restore` |
| eq34 tree, code-bias datum | `state_snapshot_datum_capture` | `resume_datum_restore` |
| emit re-base | `state_snapshot_emit_capture` | `resume_emit_restore` |
| station layer, canonical signals | `state_snapshot_station_capture`, `state_snapshot_signal_capture` | `resume_station_restore`, `resume_signal_canon_restore` |
| chain and ring fix memory | `state_snapshot_chain_capture` | `resume_chain_restore` |
| wind-up accumulators, slip epoch counter, GF arc-jump arcs, IF triple-difference chains, raw slip history, gross line-of-sight screen | `state_snapshot_station_memory_capture` | `resume_station_memory_restore` |
| parked carries of departed satellites | `state_snapshot_park_capture` | `resume_park_restore` |
| built-in user (consumer filter, seed latches) | `closed_loop.state_snapshot`, `realtime.state_snapshot_latch_capture` | the leg's `realtime.state_snapshot_path`, `realtime.state_snapshot_latch_restore` |

A state goes to a run with the same epoch interval. The station section holds the writer's interval (line `IM`). At another one the slip tests' lines (`GH`, `IE`, `IC`) are left with a warning, and those parts begin anew. The lines `GA` of the jump arcs are taken at any interval, and their robust scale comes from the writer's steps, so the rule of use stays: the same interval (card SVM).

The stations' learned positions cross in a section of their own (`PSMEM`, `network/state/StationPositionMemory.hpp`), with each station's opening by the earthquake response and the time of its first position. A state written before that section existed starts every station at the coordinate it is held at, and an earthquake in the first ten minutes after such a start is not answered: the response takes no station in its first 600 s (event `station_move_refused`, cause guard; card SVM). A test with a planted earthquake therefore needs a state with the section, or moves planted later.

Since 2026-12-28 the state also holds each station's joint covariances (`JCMEM`, `network/state/StationJointMemory.hpp`), the wide-lane test's memory (lines `MS` to `MB` of the station section), the sign statistic of the held links with the bars of its releases (`RSB`, `RSG` of the chain section) and the station verdict's windows (`VN`, `VW`, `VV`). Where the wide-lane lines are there, the warm-up of `network.resume_slip_warmup_ep` is left out, whatever the key says; from an older state the key acts as before.

Since 2026-12-29 it also holds the scale of the stated clock accuracies with the census's phase (`VF`, `VC`), the marks still owed to a satellite (`DP`), the last two clocks behind the scope of a datum change (`EDH`, chain section), the coordinate screen's scale and the window after an earthquake (`KS`, `KO`), and the edges that stand open: a pinned pair of code biases with one leg left (`OP`), a station that is away (`OA`), the bands of a line of sight (`OB`). A state is taken from a network at least an hour old: one stopped in its first twenty minutes comes back some centimetres off (card SVM).

What does not cross is listed by field in [`docs/status/saved_state_verdicts.tsv`](../status/saved_state_verdicts.tsv): every declared field that lives across epochs and that no snapshot record holds, with its verdict (`held` or `part` of the state, begun `anew` without harm, for a `report` only, `named` as a known difference, `off` in the reference files, `HOLE`) and the reason. A new field needs a line there, or the case `SavedStateVerdicts` of the unit suite fails. The question behind each line is the same: in the case that fills this field, what does a started network do otherwise than the one that did not stop?

The built-in fixing user of the reference files cannot be saved: the consumer snapshot refuses its state layout, so the leg's built-in user starts cold. A test of a user-side response from a warm start uses a replay user on the leg's products.

A seed belongs to the engine that wrote it: the station memory section carries its format version and its own fingerprint, and a leg of an engine that does not read that version refuses the section (check C2 fails). The present version is v5; v4 is read too, and the slip tests' memory that it does not hold begins anew. After an engine change the seed is written again (`--name` with a new name, or the old seed folder removed).

**Two engines from one state:** the state has to be one that the older engine wrote. An engine does not read a state with a section it does not know (since 2026-12-28 the clocks' `CKMEM`), so the older side would start cold, and only its log says so.

## What a leg can be compared with

**A seed is not a long run of another length in its biases.** The broadcast group delay that pins each satellite's geometry-free code bias is latched once per run over that run's processing window, and Galileo's broadcast value changes within a day: E04 on 26 May 2026 carries -5.5879 ns until 05:20, -4.1910 ns from 05:30 to 17:10 and -5.3551 ns after, so a day-long run latches -4.1910 ns (first C1C code bias -1.2564 m) and a 3.5 h seed -5.5879 ns (-1.6752 m). On that day 88 of 216 code-bias keys of the seed differ from the day-long run's by a constant above 1 cm (up to 0.876 m) and the phase biases by the opposite constant, while the clocks agree to 0.1 mm. Two rules follow:
- A user, an ionosphere file or a comparison stays inside one seed and its legs: a leg's products are never mixed with those of a run of another length (its user state, ionosphere corrections or code biases).
- A leg compared with a long run is read in clocks as they are, and in code and phase biases only with each key's constant removed.


**On the simulator, neither truth audit can judge a leg.** The engine's run-end line and `audit_free_of_frames.py` count whole turns of wind-up from an arc's first epoch in the run, and in a leg that epoch lies before the start. A leg of 30 minutes on 2026-12-27 read 9,587 link-epochs WRONG while all 38,059 integers it shared with its seed's continued run were equal and that run's own audit read 0 WRONG. The integers of a leg are compared with the seed's margin, or with a second leg.

A leg is not the uninterrupted run (card WRS measures how far it is and for how long). Compare a leg with the keys under test against a leg without them from the same seed (two legs from one seed are repeatable: identical products and traces, card NRF section 125.5, B4), and read the hours that matter to the test after the seam's transient.
