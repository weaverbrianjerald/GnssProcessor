# TWE: two engines for a network at 1 s, a whole solve every 30 s and the satellite clocks every second beside it

**STATUS**

- **id:** TWE
- **topic:** perf
- **status:** open
- **summary:** One engine solves the whole network every 30 s on its own threads; a light one solves the satellite clocks every second from the last solve's values. Four pieces: the light solve, the hand-over, the fast epoch loop, the two side by side. Pre-registered with piece 2, the hand-over.
- **dates in the text:** 2026-11-24, 2026-12-27
- **knobs / posture:** `network.trace_solve_hand_over` (default false, measure-only); in no reference file.
- **code:** `network/solve/SolveHandOver` (what one finished solve hands on).
- **run dirs:** `D:/GnssProcessorSupport/gates/solve_handover_1227/`.
- **source:** the author's words of 2026-12-27 on what real time means (the network delivers at 1 s, the nearly constant parameters at a slower rate); the agreed page `gates/full_network_1227/ONE_FORM.md` and `LONG_SOLVE.md`; the managing session's word of 2026-12-27 on form 1. The other form, one engine at two rates (card TRD of the branch `net/two-rate-stage2-2026-12-27`), is set aside.

**Outcome.** Pre-registered; nothing graded yet. The form was chosen because the rows of the seconds between two solves would sharpen the slow values by 1.0 % only, so the whole solve does not need them, and because a solve of 12 to 26 s (300 stations, every band, projected) cannot stand in the path of a clock that is due every second.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The four pieces

| | piece | owner | its check |
|---|---|---|---|
| 1 | the light solve as a function: a station's data rows and the held values in, the fast values out, satellite clocks as shared columns, held values with their uncertainty | session `newuser-fixes` | the unit case of the plan; the whole solve of the same epoch on the simulator |
| 2 | the hand-over of one finished solve | session `buildtime` | a round trip in a unit case; the slow engine's products equal to the byte |
| 3 | the fast engine's epoch loop on files | `newuser-fixes` | satellite clocks of the fast epochs against the whole solve, from a saved state |
| 4 | side by side: two sets of threads, one product with its own time per record, a late or missing solve | `buildtime` | the paced clock of the rehearsals |

**The number that stops the form (piece 3):** between-satellite clocks of the fast epochs more than 5 mm from the whole solve, read at 30 s and at 60 s after a solve.

## 2. Piece 2: what is handed on

`SolveHandOver` (`include/network/solve/SolveHandOver.hpp`) records one solve whole and owns every value, so a copy can be read while the next solve runs. It is taken in two steps: the values when the solve is accepted, before the emit
rewrites the solution; the rest at the end of the epoch, because RAIM and the gross line-of-sight screen may still let an arc go and the harvest writes when an arc's level was last let go.

| handed on | from its owner |
|---|---|
| shared values by label, local values by `ParamRef` with their linearization point | the estimator, the station's parameter set |
| covariance of a line of sight's ambiguities and phase colours, the slant ionosphere free and every other state known | the inverse of the line's own block of the station's normal equations |
| deviation of the station's common values (wet delay, position, receiver biases), the satellites' values known | the same equations |
| each arc's start as this engine cut it, and whether a screen let it go after the solve | the leveling carry (`relevel_s`), the reseed marks |
| code and phase signals of the rows | the rows' tags |
| accumulated wind-up of the line of sight | the station's observation model |
| pairs held at whole numbers, with the time of the decision | the ring fix |

**Why not the ambiguity's own variance.** A young arc's ambiguity is as unsure as one epoch of code leaves the ionosphere (decimeters), while its ionosphere-free pair is as sure as one epoch of phase (about 9 mm). Only the covariance of
the pair says so. An error common to every station of a satellite, or to every satellite of a station, goes into a clock that the reader solves, as it does in the solve itself; it is left out on purpose.

**Why not the harvest's block.** `PlHarvestBlock` has the satellites' values known and the station's common states (receiver clock, receiver biases, wet delay) free. Its part of one line of sight still holds what is common to the station.

**Not covered:** double-difference priors folded into the equations (`network.carry_invariant`, off in the reference files) are not in the covariance.

## 3. The check of piece 2, and its forecast (frozen 11:55, before any run)

1. **Unit case, the round trip:** a reader who holds the handed values and solves only the two satellite clocks, two receiver clocks and four ionospheres from the same rows finds the solve's own, within 1e-7 m.
2. **`network.trace_solve_hand_over` on against off,** 30 minutes on the simulator and on day 146: products and every trace equal to the byte. *One different byte stops it.*
3. The run-end line of the instrument, 54 to 60 stations at 4 threads:

| | forecast |
|---|---|
| largest difference of a data row between the values put back by name and the solve | under 1e-6 m |
| size of the numbers | 1 MB (0.5 to 3) |
| time to take one | 6 ms (3 to 20) |
| lines of sight without a covariance | 0 |
| ionosphere-free sigma of a held phase pair, median and 95 % | 1.5 mm (0.5 to 3); 6 mm (3 to 10) |
| arcs let go by a screen after the solve | under 0.5 % |
