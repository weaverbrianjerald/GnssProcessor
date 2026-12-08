# PNS: a reference satellite needs states of its own

**STATUS**

- **id:** PNS
- **topic:** user-ar
- **status:** open
- **summary:** The differenced user keeps a constellation's ambiguities and ionospheres relative to one reference satellite. When
  the reference is handed to a satellite that has just entered, nothing is converted, because that satellite has no states yet. On
  the simulator this threw one user with nothing held by 26 m at a stated error of 6 cm. With the key
  `estimation.between_satellite_sd.pivot_needs_state` (default off) such a satellite is refused. Built 2026-12-08; not run.
- **source:** the managing session's orders of 2026-12-08 (decision S118); the desk study
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/RETURN_JUMP.md`.

**Outcome.** Open: built 2026-12-08, default off, not run on data. The cause of the 26 m is shown: Galileo's reference went to E25,
back from the Earth's shadow without states, while no satellite with states stood above the 45 degree threshold. It is rare: 20 of
3,334 user runs, at 3 simulator starts of 197 and at no field start. Nineteen held a set and moved by 2 cm or less; the one that
held nothing was thrown. That the key removes the jump is expected, not yet shown. Open for the author: nothing restarts a user that
moves 26 m in one epoch.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What is shown

**The case.** Simulator, two systems, start s27, 5 h, the user's fixing mask at 30 degrees, engine m1207r30
(`runs_fixmask/_rap_GL8sq0f30_s27`). At 02:32:00 the position goes from 0.116 m to 26.417 m in one epoch. It is still 4 m off at the
end and never holds a set; the stated error stays at 4 to 9 cm.

**E25 was away in the Earth's shadow** from 01:36:00 to 02:31:30. `processing.exclude_eclipsing_satellites` leaves it out at the
network and at the user alike, and the user removes its states. At its return the products say what is needed (the clock, code and
phase counters step, and it is unsettled). The user's rules read this, but find no state to reset.

**The defect, in order,** within `MeasurementModel::computeMeasurementUpdate`:

1. *The reference is chosen first.* The old one, E24, stands at 39.7 degrees, under the threshold of 45
   (`pivot_min_elevation`, the loader's default). E25, at 83.9, is the only Galileo satellite above it. The lack of states lowers
   its score, but the threshold comes before the score, so no satellite with states competes.
2. *The conversion does nothing.* `PivotManager` converts with the new reference's own ambiguities and ionosphere, and there are
   none. Nothing is logged.
3. *The states are added last.* E25's ambiguities are born as 0 and frozen there.

The rows are then differences against E25, while the states are still differences against E24. Both satellites stand at 0 with no
variance, so after the next handover E25 carries E24's converged ambiguities: stated to centimetres, wrong by metres.

**Why 26 m.** The post-fit rules re-seed ten satellites and keep what agrees with E25. The kept satellites fix the position in two
directions only (singular values 2.275, 1.539 and 0.004; 0.521 in place of the last with E25). The jump lies along the third, to
0.001 in each component. There the position rests on E25 alone.

**Why it stays.** The position is nearly free from epoch to epoch (55 m), and at the next epoch every ambiguity and ionosphere
agrees with it to centimetres. Each later reset starts from the wrong position. Only the code disagrees.

**One key removes it.** The same start with `pivot_min_elevation` 10 keeps its reference at E36: 10.7 cm at 02:32:00, and a set is held
from about minute 79.

**How often,** in 3,334 user runs of 197 starts (137 field, 60 simulator):

| | runs | starts | largest move in the epoch |
|---|---|---|---|
| a newcomer wins the reference, nothing held | 1 | s27 | **26.5 m** |
| the same, a set held | 19 | s27, s32, s37 | 2 cm |
| the same, in the field | 0 | 0 | |

A control: E25 returns at the same epoch to users at s19 and s32 that hold nothing (5 runs). Their reference stands above 45 degrees,
and nothing moves.

## 2. What is likely

- **The key removes the jump.** The choice that causes it cannot be made. Not run.
- **A held set saves the user** through the identification: at s27 it names E25 clear of the others and re-seeds it (correlation 0.12,
  against 0.997 with E24 when nothing is held). Those epochs were not followed pass by pass.
- **The field rows will not change.** No field run hands the reference to a newcomer.

## 3. What it does not show

- The counts are read from the traces. Only s27 with the mask at 30 is confirmed in the program's log.
- A satellite that lacks the state of one band only cannot be seen in the traces. If the field has such handovers, the rows do change,
  and the new log line names them.
- Post-processing has the same choice of reference and was not counted.

## 4. The rule

With the key on, a satellite can become a constellation's reference only if it has the states that the handover converts with: an
ambiguity for each phase signal it brings, and its ionosphere. If the usual choice lacks them, the first of these is taken:

1. the best satellite with states above the threshold;
2. the present reference, if it is observed and not excluded;
3. the best satellite with states at any elevation;
4. the usual choice: no satellite has states.

- **A signal of which no satellite of the constellation has an ambiguity asks for nothing.** Under single differences only the
  reference's own signals get ambiguities. If the reference lacks L5, no satellite has an L5 ambiguity, and asking for one would bar
  every satellite with L5 for good. A cold start and a new constellation are free for the same reason.
- **The replacement of a disturbed reference** follows the same rule, at any elevation. If no other satellite has states the
  reference stays and is zeroed in place, as it is today when there is no other satellite.
- **Both edges are events,** each one line of `pivot_manager.log`, which is on by default: a handover to a satellite without states
  (with the key off too) and a refusal, with the constellation, the satellites, their elevations and the case. The run-end line has
  both counts.

**Where.** `filter/PivotManager`: `markStateHolders` says which satellites have states; `pivotHoldingStates` is the rule, for the
choice of a reference (`keepPivotsWithStates`) and for the replacement of a disturbed one (`handleDisturbedPivot`). The two searches
for the best satellite are now one function, `bestCandidate`, with the same result. Post-processing shares the class. No network code
reads the key.

**What could go wrong.** The reference stays low for longer. Differencing does not mind; the post-fit rule for a faulty reference
might, since a low satellite has more multipath. A newcomer becomes the reference soon after, once it is seeded; that handover is
converted. While its phase bias is marked at every epoch the reference can still go back and forth, as in the held runs today.

**Not chosen.** `pivot_min_elevation` 10 needs no build but changes the choice of reference in every run. A wider rule, which also
bars a satellite just reset, would change handovers in the field.

**Unit cases.** `tests/test_pivot_needs_state.cpp` (`PivotNeedsState`).

## 5. To do

The Release build, then, fixed before any run:

| run | passes if |
|---|---|
| key off | every trace equal to the engine before, to the byte |
| s27, mask 30, key on | E25 refused at 02:32:00; no move over 0.2 m in one epoch after minute 20 |
| s27, s32, s37 at a ratio of 4, key on | no hold that the truth contradicts; the first lasting hold not later than with the key off |
| the field rows, key on | equal to the byte; a start that differs is read by its log lines |

## 6. Open for the author

**Nothing restarts a user that moves 26 m in one epoch** with 29 rows corrected, and the stated
error never shows it. This card closes one way into that state. Whether a user in it should be restarted, and on what sign, is not
studied.
