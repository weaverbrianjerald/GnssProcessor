# TWE: two engines for a network at 1 s, a whole solve every 30 s and the satellite clocks every second beside it

**STATUS**

- **id:** TWE
- **topic:** perf
- **status:** open
- **summary:** One engine solves the whole network every 30 s on its own threads; a light one solves the satellite clocks every second from the last solve's values. Four pieces: the light solve, the hand-over, the fast epoch loop, the two side by side. Pre-registered with pieces 1 and 2, the light solve and the hand-over.
- **dates in the text:** 2026-11-24, 2026-12-27
- **knobs / posture:** `network.trace_solve_hand_over`, `network.trace_fast_solve` (default false, measure-only), `network.solve_hand_over_dir` (the slow process), `network.fast_engine.hand_over_dir`, `age_s`, `max_age_s`, `mw_wait_s` (the fast process; off without a folder); in no reference file.
- **code:** `network/solve/SolveHandOver` (what one finished solve hands on); `network/solve/FastSolve`, `network/solve/FastRows` (the light solve), `network/diag/FastSolveShadow` (its check); `network/solve/SolveHandOverFile` (the hand-over as a file); `network/solve/FastEngine` (the fast process).
- **run dirs:** `D:/GnssProcessorSupport/gates/solve_handover_1227/`, `D:/GnssProcessorSupport/gates/full_network_1227/fast/`.
- **source:** the author's words of 2026-12-27 on what real time means (the network delivers at 1 s, the nearly constant parameters at a slower rate); the agreed page `gates/full_network_1227/ONE_FORM.md` and `LONG_SOLVE.md`; the managing session's word of 2026-12-27 on form 1. The other form, one engine at two rates (card TRD of the branch `net/two-rate-stage2-2026-12-27`), is set aside.

**Outcome.** Pieces 1 to 3 stand (2026-12-27). A second process solves every epoch's satellite clocks on the hand-over files of the network's own run. With values 30 and 60 s old they differ from the network's by 1.9 and 2.4 mm rms on the simulator and by 1.4 and 1.9 mm on day 146, between satellites, against a bar of 5 mm, in a fifth of the network's time; its own answer to slips and second codes leaves 0.2 % of the data rows out. On 1 s and 5 s data of the simulator they differ by 3.2 mm one hour after a cold start. At 1 s the wide-lane slip test cuts falsely; kept silent (`mw_wait_s` longer than the run) nothing is cut falsely and 120 of 120 planted slips are found at once. The slow engine finds the same slips at its own next epoch, so no way in is built. Open: observed data at 1 s. Piece 4, the one product, is card TWP.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The four pieces

| | piece | owner | its check |
|---|---|---|---|
| 1 | the light solve as a function: a station's data rows and the held values in, the fast values out, satellite clocks as shared columns, held values with their uncertainty | session `newuser-fixes` | the unit case of the plan; the whole solve of the same epoch on the simulator |
| 2 | the hand-over of one finished solve | session `buildtime` | a round trip in a unit case; the slow engine's products equal to the byte |
| 3 | the fast engine's epoch loop on files | `newuser-fixes` | satellite clocks of the fast epochs against the whole solve, from a saved state |
| 4 | side by side: two sets of threads, one product with its own time per record, a late or missing solve (the product: [card TWP](TWP-ONE-PRODUCT-OF-TWO-ENGINES.md)) | `buildtime` | the paced clock of the rehearsals |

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

## 4. Piece 1: the light solve, its check and its forecast (frozen 12:07, before any run)

`FastSolve` (`include/network/solve/FastSolve.hpp`) solves one epoch's satellite clocks from every station's data rows. `FastRows` makes its input from a station's rows and the last hand-over.

| value | in the light solve |
|---|---|
| satellite clocks, receiver clocks, slant ionospheres | solved, free at every epoch |
| a line of sight's ambiguities and its phase colour | held with their joint covariance; the colour is carried on from the solve: its value decays, its variance returns to the stationary one |
| wet delay, inter-system bias, receiver biases, position | held, each with its own variance |
| satellite phase and code biases | held as they are; their error is common to all stations and goes into the clock |

- **The level** is the mean of the clocks' changes, weighted by what the rows know of each clock. A plain mean let one satellite known by its codes only blur the level of all others (found by a unit case).
- **A row needs all its held values.** One that lacks a value is left out and counted by reason: no value from the solve, born again, let go by a screen, seen to break after the solve's arc began, no variance.

**What the check can and cannot say.** `network.trace_fast_solve` (default false, measure-only) solves every epoch's rows again with held values 0, 30, 60 and 300 s old and compares the clocks with the network's, between satellites.
Age 0 is the floor: the network ties each clock to the epoch before, the light solve does not. The rows are those the network's own screens left, so the light engine's own screening is not tested here; that is piece 3.

1. **Unit cases:** the clocks, their deviations, the stations' values and the residuals equal one dense adjustment with every unknown written out (1e-7 m); the clocks that moved are found from the network's own types (1e-7 m).
2. **The key on against off,** 30 minutes from the saved states of the simulator and of day 146: products and every other trace the same bytes. *One different byte stops it.*
3. **The number that stops the form,** read here for the first time: between satellites, rms at 30 s and at 60 s, at most 5 mm on both beds.

| | forecast |
|---|---|
| time of the solve alone, 54 stations, one thread | 6 ms; 11 ms with the stations' own values and residuals (measured on made-up rows, `fast/bench.txt`) |
| rms at age 0 / 30 / 60 / 300 s, simulator and day 146 | 1.5 mm (0.8 to 2.5) / 1.9 (1.2 to 3) / 2.3 (1.5 to 3.5) / 5 (3 to 8) |
| clocks beyond 5 mm at 30 s | 2 % (0 to 6 %) |
| residuals in units of their sigma, 30 s | 0.6 to 1.2 |
| data rows left out at 30 s | under 1 % |

November's solve of the same kind, without the covariances, read 1.5 mm at age 0 and 2.4 mm at 60 s on day 129 of 2024 (card VRE).

## 5. The way between the engines: two processes and a file (agreed 2026-12-27, before the loop of piece 3)

Proposed by session `newuser-fixes`, checked by `buildtime`. The two engines are two processes of this program. The slow one is today's network and writes each finished solve's hand-over as a file; the fast one reads it.

| | one process, two sets of threads | **two processes, a file** |
|---|---|---|
| run context, estimator, station models, slip detectors | a second set beside the first, in every seam both use | each process has its own |
| the slow engine's products | equal by care | equal by construction |
| a crash | takes both | leaves the other running |
| threads | shared by rule | shared by the system; the fast one may have a higher priority |
| cost | | input read twice, memory taken twice |

**What the fast process may not take for granted,** since it has its own history:

1. **A state's linearization point is its own.** Only the arc's start says whether an arc is the same.
2. **Its own start is not a break.** Only a break seen while tracking is held against an arc's start.
3. **The wind-up count and the signal of each band may differ.** They are matched from the hand-over. Check: at the hand-over's own epoch the residuals at the held values are those of phase.
4. **Live, two processes would log in twice at every caster stream.** One process that receives and passes on avoids that; on files there is nothing to do.

**The file** (`network/solve/SolveHandOverFile`, key `network.solve_hand_over_dir`): one a solve, named by its epoch, numbers as in memory; mark, version, length and hash; whole or not there. Stations go by name. The product solution is not in it.
On files the reader takes the hand-over of a set age, never the newest one, so that two runs are the same.

**Forecast of the file (frozen 12:56, before any run):** 54 to 60 stations: 1.2 MB (0.6 to 3); 8 ms to write (3 to 40) on the quiet drive; the run that writes has the same products and traces to the byte.

## 2026-12-27, 13:17: results of piece 1. The bar is missed on day 146; a fault in what is held is the likely cause

Engine `gnss_processor_fast1.exe` (351c3a1), 30 minutes from the saved states of int 676b9c6, runs `runs_fast/evleg_p1_{on,off}_GE_{sim,n146}`, tables `gates/full_network_1227/fast/p1/RESULT.txt`.

1. **Unit cases:** 97 of 97 (03f7abf; at 351c3a1 three failed, all numbers pinned in tests).
2. **Key on against off:** products and every other trace the same bytes on both beds. The saved state differs in the time it was written only.
3. **The number:**

| between satellites, rms (mm) | bar | simulator | day 146 | forecast |
|---|---:|---:|---:|---:|
| values 0 s old (the floor) | | 5.29 | 6.12 | 1.5 (0.8 to 2.5) |
| 30 s | 5 | 4.84 | **6.30, missed** | 1.9 (1.2 to 3) |
| 60 s | 5 | 4.45 | **6.38, missed** | 2.3 (1.5 to 3.5) |
| 300 s | | 5.12 | 7.19 | 5 (3 to 8) |
| median at 30 s | | 1.52 | 0.90 | |
| clocks beyond 5 mm at 30 s | | 6.4 % | 4.2 % | 2 % (0 to 6) |
| data rows left out at 30 s | | 9.2 % | 7.9 % | under 1 % |
| residuals at 30 s, in units of their sigma | | 0.85 | 0.38 | 0.6 to 1.2 |
| time an epoch, 4 threads, residuals included | | 6.9 ms | 7.8 ms | |

**The stop rule holds: piece 3 is not begun.**

**It is not the age.** With nothing held old the difference is as large. On day 146 one satellite, E18, holds 88 % of the sum of squares; without it and three more the rms is 1.98 mm at 30 s (58 satellites).

**The likely cause, by reading and by count.** The hand-over calls an arc let go when nothing carries it on (`SolveHandOver.cpp`, `stationArcs`). The leveling harvest skips the arcs that are pinned as edges of the chain's tree, so these never have a
carried entry, though they are the best known of all. The fast solve therefore left out their phase rows: 300 an epoch on day 146 and 319 on the simulator, of 336 and 348 tree edges. E18 has one or two stations besides its tree edge; without
the edge its clock hangs on them alone. The unit cases of the hand-over have no pinned arc.

**Not shown:** what the number is with those rows in. That needs the mend and the same runs again.

## 2026-12-27, 13:39: piece 1 repeated after the mend, forecast (frozen before the mend was built)

The managing session's word: the hand-over rule is mended (an arc pinned as an edge of the chain's tree is held, not let go), the same four runs are repeated, the bar stays 5 mm between satellites at 30 s and at 60 s on both beds. **If it is still missed, the form is stopped.**

The runs: 30 minutes from the same saved states, simulator and day 146, the key `network.trace_fast_solve` off and on. With it on, `network.trace_solve_hand_over` too, whose count of arcs let go is the check of the mend.

| | simulator | day 146 |
|---|---|---|
| rms at 0 s | 1.4 mm (0.8 to 2.5) | 1.6 mm (0.8 to 4) |
| **rms at 30 s (bar 5)** | 1.9 mm (1.2 to 3) | 2.2 mm (1.2 to 5) |
| **rms at 60 s (bar 5)** | 2.3 mm (1.5 to 3.5) | 2.4 mm (1.5 to 5) |
| rms at 300 s | 4.5 mm (3 to 7) | 3.5 mm (2.5 to 7) |
| bar met, my odds | 97 % | 80 % |
| data rows left out at 30 s | under 1 % | under 1 % |
| E18: rms at 30 s, share of the sum of squares | | 10 mm (3 to 25), 30 % |

- **Why less sure of day 146:** two or three stations see E18. The network ties its clock to the epoch before, the light solve does not, and so few phases leave several millimeters of their own noise. The mend cannot change that.
- **Beside the bar, never in its place:** the rms without the clocks that fewer than three stations see in phase (new in the trace and the run-end line).
- **Age 0 is a floor and no more:** the hand-over's covariance then already holds this epoch's rows, so they count twice. From 30 s on nothing is counted twice.
- **Added 13:50, before the runs:** after a warm start no slip test can answer in the first epoch (found by `buildtime`, report 24). The bar is still read over the whole run, as registered; the rms without that epoch stands beside it.
## 2026-12-27, 13:41: piece 2, its check, and the rule for pinned arcs mended

**The check of section 3,** 30 minutes from the saved states of int 47879cf, engine of 351c3a1 (`gates/solve_handover_1227/runs`, against `runs_fast/evleg_p1_off_*`):

| | forecast | simulator | day 146 |
|---|---|---:|---:|
| products and traces, instrument on against off | the same bytes | the same bytes | the same bytes |
| largest difference of a data row, values put back by name | under 1e-6 m | 6.3e-10 m | 6.3e-10 m |
| size of the numbers | 1 MB (0.5 to 3) | 0.7 MB | 0.7 MB |
| time of one, shared machine | 6 ms (3 to 20) | 12.4 ms | 14.0 ms |
| lines of sight without a covariance | 0 | 0 | 21 of 54,237 (**missed**) |
| ionosphere-free sigma of a held pair, median; 95 % | 1.5 (0.5 to 3); 6 (3 to 10) mm | 6.2; 13.1 (**missed**) | 5.4; 11.6 (**missed**) |
| arcs let go after the solve | under 0.5 % | **18.2 %** (**missed**) | **16.9 %** (**missed**) |

- **The last line was a fault.** The arcs pinned as edges of the phase datum's tree are never harvested (`networkIsGaugePinned`), so they have no carried entry, and "no carried entry" was read as "let go": 319 and 300 arcs a solve, the best known
  of all. Session `newuser-fixes` found it from the 5 mm bar.
- **The sigmas** were forecast without the phase colour, which is held with the ambiguities and is 5 mm at the zenith.

**Mended.** A pinned arc is let go only when a re-seed is pending. Its start is the later of two times: the start of its admitted run in the arc ledger (which now keeps that time) and the last epoch a slip test freed it, noted right after the slip scan so
that an epoch without a solve counts. A carried entry it still holds from its time as a chord is not read. After a warm start the ledger's first epoch is no start: -1. The screen flag (`amb_flag_ep`) was considered and not used: the reference files do not
write it. Six unit cases. **Forecast for the repeated runs: arcs let go under 0.5 %, pinned arcs 330 to 350 a solve.**

## 2026-12-27, 14:10: piece 1 repeated. The bar is met on both beds

Engine `gnss_processor_fast2.exe` (afd482c), the same saved states (sha256[:16] 8726ad53e3537db5, 21d1a6644c02e3f2), runs `runs_fast/evleg_p2_{on,off}_GE_{sim,n146}`, tables `gates/full_network_1227/fast/p2/RESULT.txt`. 244 of 244 unit cases. With the keys on, products and every
other trace the same bytes; the manifest differs in paths and time, the saved state in the time it was written.

| between satellites, rms (mm) | bar | simulator | forecast | day 146 | forecast |
|---|---:|---:|---:|---:|---:|
| values 0 s old | | 4.60 | 1.4 (0.8 to 2.5) | 1.73 | 1.6 (0.8 to 4) |
| **30 s** | 5 | **4.24, met** | 1.9 (1.2 to 3) | **1.82, met** | 2.2 (1.2 to 5) |
| **60 s** | 5 | **3.75, met** | 2.3 (1.5 to 3.5) | **1.79, met** | 2.4 (1.5 to 5) |
| 300 s | | 4.69 | 4.5 (3 to 7) | 3.11 | 3.5 (2.5 to 7) |
| 30 s without the run's first epoch | | 3.46 | | 1.60 | |
| 30 s after the first five epochs | | 1.86 | | 1.34 | |
| data rows left out at 30 s | | 0.11 % | under 1 % | 0.12 % | under 1 % |
| arcs let go | | 0 | under 0.5 % | 0 | under 0.5 % |
| time an epoch, 4 threads, residuals included | | 6.2 ms | | 7.2 ms | |

- **The simulator misses my forecast,** by a factor of two. 82 % of its sum of squares stands in the first five epochs after the warm start, with 19 and 23 mm in the first two; then it reads 1.7 to 2.2 mm an epoch. It was not looked for why the network's own clocks and the light
  solve's part there; the resumed run is known to differ from the uninterrupted one in its first epochs. For piece 3 this means: the first epochs after a warm start say little.
- **E18 on day 146** reads 3.4 mm at 30 s and holds 6 % of the sum of squares, against 47 mm and 88 % before the mend. The lost rows were the cause.
- **The hand-over:** 675 and 670 pairs at whole numbers, 0.7 MB, 6.5 and 7.7 ms to take; put back by name, its values give the solve's rows to 6e-10 m.

**Next: piece 3,** on the managing session's word for a met bar.

## 2026-12-27, 14:13: piece 3, the fast process's epoch loop: design and forecast (before its code)

**One key turns the program into the fast process:** `network.fast_engine.hand_over_dir`, the folder the slow run wrote (empty: off, nothing changes). `network.fast_engine.age_s` (default 30): the age of the hand-over an epoch uses, taken by its epoch and never the newest.

**An epoch of it** runs today's stages up to the station rows and nothing that belongs to a network solve:

| stage | in the fast process |
|---|---|
| injected events, pair, band and band-identity admissions, signal roster, time and length of the run | as today |
| models, slip scan, two-station prefilter, flicker and gap check, admission screen | as today, on its own stations; the scan counts as warm from the first epoch, or it would see slips and not act |
| election of the phase tree, receiver phase-bias allocation, ring fix, ambiguity drops, coupling, carried priors, normals of the network | not run |
| shared columns | every satellite signal its stations have; a signal without a handed value costs its rows |
| receiver phase biases | created from the hand-over, since the election creates them in the network |
| station rows | as today (births and data rows only) |
| satellite clocks | the light solve of piece 1 |

**What it matches from the hand-over** (the five points agreed with `buildtime`):

1. **An arc is known by its start,** not by its linearization point. A break the fast scan saw at s needs an arc of the slow engine that began at or after s. The fast process's own start is no break.
2. **Wind-up:** at the hand-over's epoch both counts are of the same geometry, so they differ by whole turns; each turn is moved into the held ambiguity, one wavelength each. For that the fast process keeps its own counts of the last epochs. A satellite without a count of its
   own at that epoch is left out.
3. **Signals:** a row counts only when the solve used the same signal on that line of sight; so a line of sight the slow engine's screens had out is out here too.
4. **Warm from the start,** as in the table.
5. **The values are absolute,** so the fast process's own linearization points do not matter.

**No screen of its own yet.** A row the slow engine would have thrown out within the epoch stays in. How often that matters is read from the residuals before a screen is built.

**Checks, in this order**

1. Unit cases: an arc by its start, whole turns moved with the right sign, a signal the solve did not use, receiver phase biases created, a missing file.
2. **The held values fit:** at the hand-over's own epoch the residuals, in units of their sigma, are those of piece 1 at age 0 (0.82 on the simulator, 0.36 on day 146) within a tenth. A whole turn or a code bias astray shows here at once. *Not met: the loop is wrong, nothing else is read.*
3. **The bar:** between satellites, rms against the network's clocks of the same epoch at most 5 mm at 30 s and at 60 s, simulator and day 146, over the whole run.
4. Key off: the network's products and traces the same bytes (one hour is not needed: 30 minutes from the saved state).

**The runs:** the slow run from the saved state with `network.solve_hand_over_dir`, 30 minutes, then the fast run on its files, cold, over the same minutes, at 30 s and at 60 s.

| | simulator | day 146 |
|---|---|---|
| **rms at 30 s (bar 5)** | 4.3 mm (3.5 to 6) | 2.0 mm (1.5 to 4) |
| **rms at 60 s (bar 5)** | 3.9 mm (3 to 6) | 2.0 mm (1.5 to 4) |
| after the first five epochs, 30 s | 2.0 mm (1.6 to 3) | 1.5 mm (1.2 to 3) |
| bar met, my odds | 75 % | 88 % |
| data rows left out at 30 s, from the third epoch on | 0.5 % (0.1 to 3) | 1 % (0.2 to 5) |
| time an epoch, 4 threads | 0.23 of a plain solve (0.18 to 0.30) | the same |

- **The simulator's odds** are lower for one known reason: piece 1 read 4.24 mm there, most of it from the two epochs after the warm start, and those are in this number too.

## 2026-12-27, 17:20: how the difference grows with the age; forecast for 120, 180 and 300 s in the fast process (before its runs)

**The question** comes from the design of the one product (`buildtime`, `gates/full_network_1227/ONE_PRODUCT.md` section 4): how long may the last solve be used when the next one is missing?

**A correction to the reading of piece 1's repeat above.** 60 s does not read better than 30 s. The two numbers stand on different epochs: at 30 s the run's second epoch after the warm start is in, at 60 s it is not. On the epochs that all ages share (51, from
300 s into the run) the difference grows at every step. Tables `gates/full_network_1227/fast/p3/age_inside.txt` and `age_law.txt`, runs `runs_fast/evleg_p2_on_GE_{sim,n146}`.

| between satellites, rms (mm), shared epochs | simulator | day 146 |
|---|---:|---:|
| values 0 s old | 1.22 | 1.01 |
| 30 s | 1.87 | 1.35 |
| 60 s | 2.36 | 1.58 |
| 300 s | 4.69 | 3.11 |
| differences over 5 mm at 300 s | 26 % | 10 % |
| part from the age, per root second, at 30, 60, 300 s | 0.260, 0.261, 0.261 | 0.162, 0.156, 0.170 |

- **The part from the age grows like its square root** on both beds, as a random walk does. By that law 5 mm is reached at about 345 s on the simulator and 830 s on day 146.
- **Single satellites are worse.** Simulator G25, there for 22 of the 51 epochs, reads 19.6 mm at 300 s; why was not looked for. On day 146 E18 (2.3 links on average) reads 6.3 mm and E15 (5.3 links) 5.7 mm.
- **These are differences from the network's clocks of the same epoch and the same data,** not errors against the truth.

**The runs:** the fast process at `age_s` 120, 180 and 300 on the hand-over files of the slow runs of piece 3, engine `gnss_processor_fast3.exe`, 30 minutes each, both beds. Read on the shared epochs of all five ages by `fast/read_age.py apart`, and only if check 2 of piece 3 is met.

| rms (mm), shared epochs, fast process | simulator | day 146 |
|---|---|---|
| 30 s | 1.9 (1.7 to 3) | 1.4 (1.2 to 3) |
| 60 s | 2.4 (2.1 to 3.5) | 1.7 (1.4 to 3) |
| 120 s | 3.1 (2.7 to 4.5) | 2.2 (1.8 to 3.5) |
| 180 s | 3.8 (3.3 to 5.5) | 2.6 (2.1 to 4) |
| 300 s | 4.8 (4.2 to 7) | 3.3 (2.8 to 5.5) |
| data rows left out at 300 s | 2 % (0.5 to 8) | 3 % (0.5 to 10) |

What the fast process can add to the numbers above is rows left out: with the age, more arcs broke since the solve, and more signals are new since it.

## 2026-12-27, 18:16: the solve in use is kept until the next one may be taken: rule and checks (before its code)

**Why now.** The loop of piece 3 asks for the hand-over that is exactly `age_s` old. On 1 s data that file exists at every thirtieth second only, so 29 of 30 epochs would have no clocks. On 30 s data it never showed. Agreed with `buildtime`: written here, the one product of piece 4 is built on it.

**The rule**

1. An epoch uses **the newest solve that is at least `age_s` old, by its epoch.** On 1 s data a solve is then 30 to 59 s old. What is in use depends on the files' epochs and not on the clock on the wall, so a run on files can be repeated.
2. The solve in use is kept with its whole turns of wind-up. The process keeps its own wind-up counts back to the oldest solve that may still be taken up.
3. **An upper limit, `network.fast_engine.max_age_s` (default 300):** an older solve is not used, and the epoch has no clocks. The default is the age to which the difference is measured (4.7 and 3.1 mm on shared epochs, above); it is no result of its own.
4. A file that cannot be read is passed over once and for all; the solve before it goes on.
5. **Each epoch says what became of its solve:** none yet, taken up, goes on, goes on although the next is due, too old. With it go the epoch of the solve in use and the epochs of the solves that were finished since and never used, whose marks the one product has to join.

"The next is due" needs the solves' spacing: the shortest between the files that are there.

**A new trace, `network_fast_clocks.csv`,** only in the fast process: every epoch's clocks with the age of their solve and the stations that give each a phase row. The comparison with the network (`network_fast_solve.csv`) exists only where the network has an epoch, which at 1 s is every thirtieth.

**Checks, in this order**

1. Unit cases, one for each of the five states, and for a solve taken back up after a pause.
2. **With every file there, on 30 s data:** `network_fast_solve.csv` equal to the byte to that of the engine before, at 30 and at 60 s, both beds.
3. **With every second file taken away, on 30 s data, `age_s` 30:** the solves are 30 and 60 s old in turn. The rows of the first kind must equal the 30 s run's and those of the second the 60 s run's, digit for digit, since a solve's result must not depend on what was in use before it. At the epochs without a new file the state is "the next is due".
4. **With the files of ten minutes taken away:** no clocks from 300 s after the last solve until the next is taken up, and the same rows as the full run from then on.
5. Key off: the same bytes.

**Forecast:** 2, 3 and 4 hold to the digit. The one thing that could break 3 is a station state that remembers the epoch before: births and linearization points do, and the values are absolute, so it should not reach the clocks' printed digits (odds 85 %). An epoch without a new solve costs 5 to 10 ms less, the reading of its file.

## 2026-12-27, 18:50: piece 3 read. The bar is met on both beds; three findings

Engine `gnss_processor_fast3.exe` (7d11b5a, sha256[:16] af928acfe5d4bf47), slow runs from the saved states, 30 minutes, runs `runs_fast/evleg_p3_{slow,fast30,fast60}_GE_{sim,n146}`, tables `gates/full_network_1227/fast/p3/RESULT.txt`. Read in the order fixed above.

**The four fast runs ended with exit 1.** They went through every epoch. The code comes from one run-end line that judges a network solve (the float vehicle's "zero joint blocks"), and the fast process makes none. It is their only error. Mended in the code after these runs.

| | bar or forecast | simulator | forecast | day 146 | forecast |
|---|---|---:|---:|---:|---:|
| **check 2:** residuals at the hand-over's own epoch, in sigma | piece 1 within 0.1 | 0.83, met | 0.82 | 0.39, met | 0.36 |
| **check 3: rms at 30 s (mm)** | **at most 5** | **1.93, met** | 4.3 (3.5 to 6) | **1.43, met** | 2.0 (1.5 to 4) |
| **rms at 60 s (mm)** | **at most 5** | **2.41, met** | 3.9 (3 to 6) | **1.89, met** | 2.0 (1.5 to 4) |
| 30 s after the first five epochs | | 1.92 | 2.0 (1.6 to 3) | 1.37 | 1.5 (1.2 to 3) |
| data rows left out at 30 s | | **3.4 %** | 0.5 % (0.1 to 3) | **8.5 %** | 1 % (0.2 to 5) |
| time an epoch, 4 threads, shared machine | | 0.23 of the slow run's | 0.23 (0.18 to 0.30) | 0.17 | the same |
| **check 4:** the network's own run against the engine before | same bytes | met | | met | |

- **Check 4 in full:** products and traces equal to the byte (43 files; 4 more but for measured times or the driver's rows). What differs is the hand-over files themselves, the run's own configuration and manifest, and in the saved state the time it was written.
- **Better than forecast at the start.** The 19 and 23 mm of piece 1's first two epochs are gone (2.2 mm here), with the same handed values. So they came from the resumed engine's own first rows and not from the hand-over.
- **The rows left out missed the forecast on both beds.** The two causes are different, and both are faults of the fast process:

**1. Day 146: every row of a band's second code was left out** (C1W beside C1C: 311.0 rows an epoch left out at the hand-over's own epoch, 311.0 second codes open on average; at 30 s 18,900 of 19,600 rows). Such rows carry a mark of their own, and neither the hand-over's list of used signals nor the reader's test knew it. Mended after these runs, with unit cases. It would have
hit a network with every signal hardest.

**2. Simulator: 63 lines of sight were cut by false breaks and never came back.** All 126 arcs broke in the first three epochs after the cold start, 61 of the 63 pairs in the second one, by the wide-lane test. The slow run raises the same 63 flags at the same epochs and only notes them, since its slip answers wait five epochs after a start. The fast process counts as warm
from its first epoch and acts. The slow engine never began those arcs again, so they stayed out to the end. After the third epoch no arc was cut on the simulator in 28 minutes.

**3. A line of sight that comes back after a gap with a slip is not noticed.** Day 146, DARW00AUS and G20: away at 185250, back at 185280 with loss of lock flagged on both bands and a step of 2.1 m. The slow run begins its arcs anew at the return. That answer works on the carried levels, which the fast process does not have, so with values 60 s old it went
on with the old ambiguity: G20's clock is 50 mm off for that one epoch. With values 30 s old the solve in use no longer had the station, and nothing showed. This is the largest single difference of all four runs.

**What follows.** Findings 2 and 3 are the step that was set for after piece 3, the way in for the fast engine's slips; they are its first two cases. On 1 s data a gap of a few seconds inside the 30 to 59 s of a solve's use is common, so finding 3 has to be answered before the first run at 1 s is judged.

## 2026-12-27, 18:57: the fast process's own answer to slips: rule, counts and checks (before the code)

It answers findings 2 and 3 of piece 3. **It is not the way in** for the fast engine's slips to the slow one (`ONE_FORM.md`, 11:41): that stays unbuilt, and the count below decides whether it is needed.

**The rules**

1. **A held ambiguity is carried from the solve's epoch to now only over unbroken tracking.** The process notes for each phase signal since when it has had it without a missing epoch. A signal whose stretch began after the solve's epoch waits for a solve at or after its return. The slow engine answers the gap itself, with its carried levels; the fast process has
   none, so it asks no question a level would answer. This rule also covers the process's own start.
2. **The wide-lane test waits after the start,** because its mean stands on two samples then: `network.fast_engine.mw_wait_s`, 150 s. A network started from a saved state is given the same time, as five epochs of 30 s (`network.resume_slip_warmup_ep`, which the reference files do not set); here it is a time, whatever the interval.
3. A break that the process sees stays as it was: the arc needs a solve whose arc began at or after the break.

**What is counted**

- **Rows left out** get three reasons in place of one: a break after the solve (the next solve heals it), **a break that the solve did not see** (it stays), and a stretch that began after the solve.
- **Each break gets a verdict** at the first solve in use from its epoch or later: the slow engine cut the arc too, or the fast process alone. One row of `network_events.csv` each, with the cause, so on the simulator the false ones can be told by the truth.
- **Each clock is handed on with its stations:** those that give it a phase row now, and those that did in the solve.

**What 30 s data cannot say.** Both processes see the same epochs there and cut alike. How many links only the fast process cuts, and how that adds up, can come from 1 s data only: the first run on `sim_sets/simnet60_field_1s`.

**Checks, in this order,** on the runs of piece 3 with the engine that has the second codes too:

1. Unit cases: a stretch that breaks and begins anew, a returned signal left out until a solve has it, both verdicts, the waiting time at 30 s and at 1 s.
2. The hand-over's own epoch: residuals within 0.1 of piece 1's (0.82 and 0.36).
3. Between satellites at most 5 mm at 30 and 60 s, both beds.
4. Simulator: no arc cut by the fast process alone. Day 146: G20 at 185280 under 5 mm with values 60 s old.
5. The network's own run: products and traces the same bytes; its hand-over files may differ in the lists of used signals only.

| forecast | simulator | day 146 |
|---|---|---|
| rms at 30 s | 1.9 mm (1.6 to 2.5) | 1.4 mm (1.2 to 2) |
| rms at 60 s | 2.4 mm (2 to 3) | 1.7 mm (1.4 to 2.3) |
| data rows left out at 30 s | 0.2 % (0.05 to 1) | 0.7 % (0.2 to 2.5) |
| arcs cut by the fast process alone | 0 | 0 to 6 |

## 2026-12-27, 19:02: the growth with the age, read in the fast process. All in the forecast

Runs `runs_fast/evleg_p3_fast{120,180,300}_GE_{sim,n146}` (engine 7d11b5a, exit 1 by the known run-end line only), tables `gates/full_network_1227/fast/p3/age_apart.txt` and `risen_apart.txt`. Shared epochs of the five ages.

| rms between satellites (mm) | simulator | forecast | by the root law | day 146 | without G20's one epoch | forecast | by the root law |
|---|---:|---|---:|---:|---:|---|---:|
| 30 s | 1.93 | 1.9 (1.7 to 3) | 1.87 | 1.38 | 1.38 | 1.4 (1.2 to 3) | 1.35 |
| 60 s | 2.42 | 2.4 (2.1 to 3.5) | 2.36 | 1.92 | 1.70 | 1.7 (1.4 to 3) | 1.58 |
| 120 s | 3.13 | 3.1 (2.7 to 4.5) | 3.11 | 2.31 | 2.12 | 2.2 (1.8 to 3.5) | 2.12 |
| 180 s | 3.75 | 3.8 (3.3 to 5.5) | 3.71 | 2.66 | 2.50 | 2.6 (2.1 to 4) | 2.49 |
| 300 s | 4.71 | 4.8 (4.2 to 7) | 4.69 | 3.17 | 3.17 | 3.3 (2.8 to 5.5) | 3.11 |

- **The law of piece 1 holds:** the part from the age grows with its root. At 120 and 180 s, where the law had not been fitted, it is within 0.04 mm on the simulator.
- **A slip across a gap costs the same at 60, 120 and 180 s:** G20's 50 mm of finding 3 is one epoch in each.
- **A satellite that has just risen ages faster.** G25 on the simulator, the only one that rose, by its time in view at the solve: in the first five minutes 7.2, 10.1, 13.6, 19.5 and 26.7 mm at the five ages, in the next five 2.0, 3.5, 8.7, 10.8 and 10.2 mm, against 1.9 to 4.6 mm of the others at the same epochs
  (expectation frozen in `fast/p3/FORECAST_risen.md`; all in it). One satellite: a case and no law. Its stated accuracy stays at 12 mm.
- **Data rows left out at 300 s:** 5.1 % and 10.0 % (forecast 2 % (0.5 to 8) and 3 % (0.5 to 10)); most are findings 1 and 2.

**For the limit of a missing solve** (piece 4): 300 s keeps the rms under 5 mm on both beds. A satellite in view for less than ten minutes at the solve needs a shorter one.

## 2026-12-27, 19:40: rulings, and the first run on 1 s data: readings and forecast (before the runs)

**Rulings of the managing session** (on report 08): the second codes are run first, then the slip across a gap, then the false cuts at the start; no 1 s run is judged before the slip across a gap is mended. **The working rate of the proofs is 5 s,** a setting and not a form; the 1 s run goes ahead and measures what the end rate
costs and gains. The engine is offered switched off in round 54.

**The data:** `sim_sets/simnet60_field_1s` (session `orbit-design`): 61 stations, 00:00:30 to 01:15:29, GPS, Galileo and BeiDou, code noise that lasts 10 s, no slips. Its 30 s and 5 s twins are every 30th and every 5th second of the same files (`fast/thin.py`). The saved states do not fit it: the wind-up counts from a
file's first epoch and the wet delay is drawn anew.

**The runs** (`fast/one_s.py`, engine 5de3cd8, GPS and Galileo as in the reference file):

1. The network's own run, cold, on the 30 s twin, 75 minutes, with its hand-overs. On the 30 s set of the same recipe it held 617 of 720 links after an hour.
2. The fast process on the 1 s files and on the 5 s twin, `age_s` 30, from 01:02:00; read over the last ten minutes, 01:05:30 to 01:15:29.

**Set for these runs:** `network.epoch_sync_tolerance_s` 0.4. The reference file's 1.0 s cannot keep epochs of 1 s apart.

| reading, last ten minutes | bar | forecast at 1 s | forecast at 5 s |
|---|---|---|---|
| 1. at the network's own epochs, between satellites, rms | 5 mm | 2.4 mm (1.7 to 4) | within 0.2 mm of the 1 s run |
| 2. between them, against the straight line of the network's clocks | 5 mm | 2.5 mm (1.8 to 4.2) | 2.5 mm (1.8 to 4.2) |
| 3. arcs cut by the fast process alone, every one false | | 20 (0 to 200) of about 1,700 | 5 (0 to 60) |
| 4. time an epoch, 4 threads | under 1 s | 0.15 s (0.08 to 0.35) | the same |
| 5. data rows left out | | 1.5 % (0.2 to 6) | 1 % (0.2 to 5) |

- **Why a straight line:** this set's satellite clocks are the 30 s file interpolated. A fast clock that leaves the line is the light solve's own error. For the same reason this set **cannot show what a higher rate gains;** that needs clocks that move between the records, which `orbit-design` is building.
- **Reading 3 decides about the way in** for the fast process's slips to the slow engine. Under 17 arcs in ten minutes (1 %) it can wait. Above that the first question is why the test cuts falsely at a short interval, and not how to pass the cuts on: a false cut passed on would let go of a held integer.

## 2026-12-27, 19:46: the kept solve read. Every check holds to the last digit

Engine `gnss_processor_fast4.exe` (bb4d7b4, sha256[:16] 2f620de778fc0b06), 260 of 260 unit cases, runs `runs_fast/evleg_k_*` and `evleg_p3_slowk_*`, 30 minutes each, table `gates/full_network_1227/fast/kept/RESULT.txt`. The fast runs end with exit 1 by the known run-end line only (mended in 6222446).

| check | simulator | day 146 |
|---|---|---|
| 2. every file there, 30 and 60 s: the trace against the engine before | the same bytes | the same bytes |
| 3. every second file taken away: solves 30 s and 60 s old in turn, against the full runs | 30 and 30 epochs, equal in every digit | the same |
| 4. ten minutes of files taken away | | clocks up to an age of 300 s, 11 epochs without, taken up again at once; 40 epochs equal in every digit |
| 5. the network's own run | the same bytes | the same bytes |

- **Check 3 was first read from the wrong trace:** the comparison with the network has a row only where the network's file of the same epoch is there, and those were taken away. It is read from `network_fast_clocks.csv`, which has every epoch.
- **One statement of the rule's section does not hold:** with every second file missing the state is "goes on" and not "the next is due", because the spacing is taken from the files that are there. A slow engine that leaves out solves here and there is told; one that regularly solves half as often is not. The age of the solve in use shows it.
- **The time saved could not be read** (forecast 5 to 10 ms an epoch): on the shared machine the same run took 175 to 390 ms an epoch, whatever the number of files.

## 2026-12-27, 20:58: the slip step read, in the ruled order. Every check holds

Engine `gnss_processor_fast5.exe` (5de3cd8, sha256[:16] 4b6d42e174d2842b), 266 of 266 unit cases, runs `runs_fast/evleg_p3_slow5_*` and `evleg_s_fast{30,60}_*`, 30 minutes each, table `gates/full_network_1227/fast/p5/RESULT.txt`: 15 of 15.

| | simulator | forecast | day 146 | forecast |
|---|---|---|---|---|
| exit | 0 | 0 | 0 | 0 |
| residuals at the solve's own epoch | 0.82 | 0.82 | 0.37 | 0.36 |
| rms between satellites at 30 s | 1.88 mm | 1.9 (1.6 to 2.5) | 1.42 mm | 1.4 (1.2 to 2) |
| rms at 60 s | 2.35 mm | 2.4 (2 to 3) | 1.62 mm | 1.7 (1.4 to 2.3) |
| data rows left out at 30 s | 0.20 % (3.4 before) | 0.2 (0.05 to 1) | 0.23 % (8.5 before) | 0.7 (0.2 to 2.5) |
| arcs cut by the fast process alone | 0 | 0 | 0 | 0 to 6 |

1. **Second codes:** they are used now. What is left of day 146's rows on a signal the solve did not use is 260 in 31 minutes, against 311 an epoch before.
2. **The slip across a gap:** G20 at 185280 is 1.7 mm off with values 60 s old, against 50 mm.
3. **The false cuts at the start:** none is left on the simulator.
4. **The network's own run:** the same bytes in every product and trace. Its hand-over files are the same bytes on the simulator and differ in the lists of used signals only on day 146, as they should.

**A fault of the count of breaks.** On day 146, 19 of the 56 breaks at 30 s (22 at 60 s) had no verdict. All stand on three lines of sight that slip at one epoch after the other (WARK00NZL/G27, CPVG00CPV/G24, GAMB00PYF/E29), at 60 s also on CUSV00THA/G19 at the end of the run: the next break was written over
the one that waited (`fast/no_verdict.py`). No clock changes by it. On 1 s data it would hide the very arcs the count is for, those cut again and again. Now every break waits for its own verdict, at the first solve from its epoch on; without its arc in that solve it gets none.

**Forecast of the mend,** day 146 at 30 s, before its run: the clocks the same bytes; 56 breaks, 56 in both, 0 alone, 0 without a verdict.

**Reading 3 of the 1 s runs, made exact before them:** an arc counts once for each solve that gives a verdict on it, however often it broke since the solve before. The bar of 17 stands.

**Known limit until round 53's mend is merged:** a loss-of-lock flag in the first 150 s is noted and not answered, as in every network started from a saved state (day 146: two, at 183660 and 183720).

## 2026-12-27, 22:05: the count of breaks proven; round 53 merged in; what the offer is read on

**The mend of the count:** engine `gnss_processor_fast6.exe` (90e4cac, sha256[:16] 9e7c8553f2b0eb65), every unit case passed, run `runs_fast/evleg_b_fast30_GE_n146` against `evleg_s_fast30_GE_n146`, table `gates/full_network_1227/fast/p6/RESULT.txt`. As forecast: the clocks the same bytes; 56 breaks, 56 in both processes, 0 alone,
0 without a verdict.

**Round 53** (int b370dc0) is merged in as 6be9ffb. It ends the known limit of the section before: a loss-of-lock flag in the first 150 s is answered.

**The last check before the offer, frozen before its runs.** The record's 16 observed networks and two simulator rows, six hours each, on the engine of 6be9ffb with none of this card's keys, against round 53's own runs (`runs_r53rec`, `runs_r53sim`, engine m1227r53): `products.txt` the same bytes in 18 of 18; every other file the same but for
measured times; no log line on one side only. One row that differs stops the offer. Runs `runs_fast/rec7/`, table `gates/full_network_1227/fast/rec7/RESULT.txt`. The build, the unit cases and these runs are the whole set.

**The 1 s and 5 s runs** use the same engine.

## 2026-12-27, 22:28: the check before the offer in its short form (frozen before its runs)

By the managing session's word the 18 rows at six hours are the round's own check on its assembled tip, and none of them ran here. For the offer: three networks of thirty minutes from the saved states of 02:59:30, the engine of 6be9ffb with none of this card's keys against round 53's engine from the same state: the simulator (its earlier
data set, on which the state was saved) and 2026 day 146 with two systems, 2026 day 143 with GPS alone.

**Bar:** in three of three `products.txt` the same bytes, every other file the same but for measured times, no log line on one side only; every unit case passed. One that differs stops the offer. Runs `runs_fast/evleg_t0_{r53,tip}_*`, table `gates/full_network_1227/fast/t0/RESULT.txt`.

## 2026-12-27, 22:48: the short check read: with the keys off nothing moves

Engine `gnss_processor_fast7.exe` (6be9ffb, sha256[:16] ffb471046195aa18), 284 of 284 unit cases, against `gnss_processor_m1227r53_eq.exe` (93f25f780cd371ff), 61 epochs each, every run exit 0. Tables `gates/full_network_1227/fast/t0/RESULT.txt` and `REST.txt`.

| | simulator | day 146, two systems | day 143, GPS alone |
|---|---|---|---|
| `products.txt` | the same bytes | the same bytes | the same bytes |
| files the same to the byte | 43 | 43 | 40 |
| files that differ in measured times only | 7 | 7 | 7 |
| log lines on one side only | the two that end in a measured time | the same two | the same two |

**The comparison tool counts two more files as different,** so its own verdict reads "not met" three times. They were read in full: of the start record's 4,599, 4,735 and 4,178 fields only the build's date, the time of writing, the measured time of an epoch and the hash of the settings file differ, and that hash differs by the run
folder's name in the file; of the saved state one line of 27,186, 32,327 and 17,091, the one with the time of writing. The bar is met.

## 2026-12-27, 22:59: round 53's mend acts in the fast process too: up to 0.003 mm on day 146

Measured by session `buildtime` on the one product (`gates/bg_writer_1227/r54same/FORECAST.md`), an engine without round 53 against one with it. A loss-of-lock flag in the first 150 s is answered now: the first is CPVG00CPV/G26 at 183660, "diagnostic" before and "refloat" after. On day 146 the clocks' distance from the network's own moves
by at most 0.003 mm rms in any five minutes; on the simulator nothing moves. With `mw_wait_s` 0 both engines write the same product to the byte, so this is the whole cause. The clock numbers above were read before round 53 and stand to the digits given.

## 2026-12-27, 23:15: second reading (session `buildtime`): nothing stops the offer; one sentence is wrong, five points stay open

Read: the branch at 436a63b against int b370dc0, without the hand-over and its file, which are `buildtime`'s; those were read by `newuser-fixes`. Without the keys every path is closed.

**Correction to the rules of 14:13, number 3 (signals).** "So a line of sight the slow engine's screens had out is out here too" does not hold. The hand-over lists the signals of all data rows of the solve. The test within the epoch and the screen of gross lines of sight leave rows out on copies of their own, so a row they left out still counts as used and
comes in here with its full weight. Neither half hour of the proofs has such a case; a day of the record has one or two gross lines of sight in six hours. `buildtime` hands the left-out rows over after round 54.

**Open, by weight:**

1. **A gap of the whole network.** A stretch of tracking goes on when the signal was there at this process's last epoch. When all stations are away together, that last epoch lies before the gap, and the stretch goes on over it. A bound on the time itself closes it; how long a gap may be at 1 s, where single seconds are missing often, has to be read
   on observed 1 s data first.
2. **No test of an outlier.** One undetected phase error of a cycle at one of 15 stations moves that satellite's clock by about 13 mm until the next solve. The residuals for a test are there.
3. **A covariance that is not positive definite** is not noticed when the held values are whitened; one that is not a number is.
4. **Runs on files solve twice at each network epoch:** the hand-over of the epoch itself is there, taken for the comparison, and also creates receiver phase biases that a live process would not have yet. The time an epoch holds both solves there.
5. **After a flicker the slow engine weighs a phase down until its arc has settled** (`networkSignalIntegrity`); the fast process has no carried arcs and exempts nearly all (day 146: 3,943 of 4,018).

## 2026-12-27, 23:22: the first runs on 1 s data read. The clocks hold the bar at 1 s and at 5 s; at 1 s the wide-lane test cuts falsely

Engine `gnss_processor_fast7.exe` (6be9ffb), runs `runs_fast/evleg_1s_{slow,fast1s_age30,fast5s_age30}`, every run exit 0, table `gates/full_network_1227/fast/one/RESULT.txt`. The network's own run held 40,106 link-epochs right and none wrong. Read over the last ten minutes, solves 30 to 59 s old.

| reading | bar | at 1 s | forecast | at 5 s | forecast |
|---|---|---:|---|---:|---|
| 1. at the network's epochs, between satellites, rms | 5 mm | 3.30 mm | 2.4 (1.7 to 4) | 3.17 mm | within 0.2 of the 1 s run |
| 2. between them, against the straight line | 5 mm | 3.82 mm | 2.5 (1.8 to 4.2) | 3.65 mm | 2.5 (1.8 to 4.2) |
| 3. arcs cut by the fast process alone | under 17 | **464** | 20 (0 to 200) | 2 | 5 (0 to 60) |
| 4. time an epoch, 4 threads, shared machine | under 1 s | 0.20 s | 0.15 (0.08 to 0.35) | 0.19 s | the same |
| 5. data rows left out, the whole run | | **7.7 %** | 1.5 (0.2 to 6) | 2.1 % | 1 (0.2 to 5) |

- **The clocks are less good than on the earlier set** (1.9 mm at 30 s), inside the forecast: this network is one hour old. E24, in view for less than half an hour, is 8 mm off and gives 11 % of the sum of squares.
- **In its first 30 to 60 s the fast process has clocks from code alone** (up to 1 m off): a held phase needs a solve from after its start. Such a clock says 0 stations; a writer has to leave it out, as the one product does.
- **The way in for slips is not needed at 5 s.** At 1 s the count is far over its bar, and every cut is false: the set has no slips.

**Why the wide-lane test cuts falsely at 1 s.** It compares the deviation from the running mean with 8 times the spread of neighbouring samples (`estimation.cycle_slip.mw_detect_reference`, `hatch_mean`). For independent samples that spread is 1.41 times the level's, and the bar stands at 11 sigma. When the code noise lasts 10 s, neighbours at
1 s are nearly equal and the bar falls to 3.5 sigma of what is tested. Counted against this law (`fast/mw_law.py`):

| | law, noise of 10 s | measured |
|---|---:|---:|
| spread of neighbours over spread of the level, 1 s | 0.436 | 0.445 |
| the same, 5 s | 0.887 | 0.897 |
| lines of sight cut falsely in ten minutes, 1 s | 246 | 232 |
| the same, 5 s | 0 | 1 |

The roof receiver's code lasts longer than 10 s on some signals, so observed 1 s data will be worse. **The law holds for every user of this test at a short interval,** the receivers in real time included.

**The mend to try, frozen before its run:** `mw_detect_reference` `time_difference`, which is in the code: the step from one sample to the next against its own spread. Forecast at 1 s: arcs cut alone in the last ten minutes 0 (0 to 16); data rows left out 2.1 % (1.5 to 3); reading 1 3.17 mm (3.0 to 3.35). The bar in metres stays the
same, 8 times the same spread, but a slip is met once, at its own epoch, and not again at each later one; what that costs has to be read on data with slips.

## 2026-12-27, 23:28: the wide-lane test on time differences read: the false cuts are gone

Run `runs_fast/evleg_1s_fast1s_age30_td`, the engine and the data of the 1 s run before, one setting changed, exit 0, table `gates/full_network_1227/fast/one/RESULT_td.txt`.

| at 1 s | running mean (as today) | time differences | forecast | at 5 s, as today |
|---|---:|---:|---|---:|
| arcs cut alone in the last ten minutes | 464 | 2 | 0 (0 to 16) | 2 |
| data rows left out, the whole run | 7.7 % | 2.1 % | 2.1 (1.5 to 3) | 2.1 % |
| reading 1, at the network's epochs | 3.30 mm | 3.17 mm | 3.17 (3.0 to 3.35) | 3.17 mm |
| reading 2, between them | 3.82 mm | 3.67 mm | none was frozen | 3.65 mm |
| stations a satellite (in the solve 15.7) | 13.3 | 15.6 | none was frozen | 15.6 |

- **The way in for the fast process's slips can wait** at 1 s too: 2 arcs in ten minutes against the bar of 17, on this set.
- **What is left out now** (2.1 %) is nearly all from the first minute: phases tracked only since this process began, until a solve from after its start is in use.
- **Not shown:** that the test still finds a slip. The set has none. A slip is met once now, at its own epoch. At 1 s the tests on phase alone (geometry-free, ionosphere-free) are the sharper ones; planted slips have to show it.

## 2026-12-27, 23:29: two limits of that mend, from the ledger

- **It is not proven on observed data, and there is a reason for doubt.** The ledger keeps `mw_detect_reference` `time_difference` off for receivers at 30 s (2026-12-06, 85 field starts). It brings a second check with a fixed bound: the running mean against the median of the last 20 samples, 0.4 of a wide lane. Slow code error passed that bound at SCRZ and UTQI, 236 Galileo
  and 179 GPS flags against 24 and 72. At 1 s the median covers 20 s, so slow code error may do the same. The set here cannot show it: its code noise lasts 10 s and no longer. If observed 1 s data show it, the test of the step is needed without that second check.
- **"The receivers in real time included" was too wide.** `realtime_ppp_rtk.json`, `realtime_igs_ntrip.json` and `sbf_replay_covl145.json` set `time_difference` already; `realtime_ppp_rtk_AR.json` and `sbf_replay.json` run the test as it is by default.

## 2026-12-27, 23:32: slips planted in the 1 s files: design and forecast (before the runs)

120 slips on 120 lines of sight above 15 degrees at 52 stations (`fast/slips_1s.py`, drawn with a fixed seed), without a loss-of-lock flag: 30 of one cycle on the first band, 30 on the second, 30 on both, 30 that the geometry-free combination cannot see (GPS 9 and 7 cycles, Galileo 4 and 3). The hand-overs are those of the
network's own run without slips, so each cut is the fast process's own. Two runs, the wide-lane test on time differences and on the running mean.

**Forecast,** both runs: cut at their own epoch 118 of 120 (112 to 120), by the tests on phase alone; the wide-lane test finds only GPS's 9 and 7 at once (two wide lanes, 1.72 m, against a bar near 1.3 m). Clocks with time differences 3.2 mm (3.1 to 3.6). **Bar:** at most 2 of the 30 of any kind never cut. More than that, and the fast process
is not fit for 1 s data, whatever the wide-lane setting.

## 2026-12-27, 23:46: the planted slips read: 120 of 120 at their own epoch, with either wide-lane setting

Runs `runs_fast/evleg_1s_slips_{td,mean}`, exit 0, table `gates/full_network_1227/fast/one/RESULT_slips.txt`.

| | time differences | running mean, as today |
|---|---:|---:|
| slips cut at their own epoch, first / second / both / 9 and 7 or 4 and 3 | 30 / 30 / 30 / 30 | 30 / 30 / 30 / 30 |
| of them seen by the wide-lane test at all | 2 | 13 |
| arcs cut falsely in the last ten minutes | 2 | 444 |
| clocks at the network's epochs | 3.25 mm | 3.37 mm |

- **The wide-lane test adds nothing here.** Every slip was found by the joint jump test (`network.cycle_slip.gf_arc_jump`, armed in the reference files), most by the ionosphere-free step test too. The joint test weighs the geometry-free, the ionosphere-free and the wide-lane step together and named the planted pairs; so the fourth kind is not
  invisible to it, as the design said, only to the geometry-free step alone.
- **What it does not show:** this ionosphere is quiet. On observed data at 1 s the steps are larger.

**So the test can stay silent at 1 s, without the setting the ledger warns of.** `network.fast_engine.mw_wait_s` already holds it back after the start; with a time longer than the run it only notes. **Forecast,** the same files, `mw_wait_s` 100000, frozen before the run: 120 of 120 (118 to 120), arcs cut falsely 0 (0 to 2), clocks 3.25 mm
(3.15 to 3.35).

## 2026-12-27, 23:51: the wide-lane test kept silent at 1 s: no false cut, every slip found

Run `runs_fast/evleg_1s_slips_silent`, `mw_wait_s` 100000, everything else as today, exit 0, table `gates/full_network_1227/fast/one/RESULT_slips.txt`. All in the forecast: **120 of 120 slips cut at their own epoch, 0 arcs cut falsely, clocks 3.25 mm.** The 240 cuts of the run are the two signals of each planted slip and nothing else.

**For 1 s this is the setting to take:** a key of this card, no code, and none of the doubt about `time_difference` on observed data. At 5 s and 30 s the default of 150 s stays.

**Does the slow engine meet these slips itself?** A slip stays in the data, so its next epoch, at most 30 s later, holds it. Whether its tests at 30 s find all that the tests at 1 s find decides what a way in for the fast process's slips would be worth. To be read: the network's own run on the 30 s copy of the same files (`slips_1s.py slow`).
**Forecast, frozen before the run:** 118 of 120 (110 to 120) cut at the next epoch of 30 s; those missed, if any, of the kind "both". Bar: a kind of which more than 2 of 30 are missed asks for the way in.

## 2026-12-28, 00:01: the slow engine finds the same slips itself: no way in is needed

Run `runs_fast/evleg_1s_slips_slow` (30 s, cold, exit 0), table `gates/full_network_1227/fast/one/RESULT_slipslow.txt`: **120 of 120 flagged and answered at the next epoch of 30 s,** no flag on another line, 38,831 held link-epochs right and none wrong. In a quiet ionosphere. Results from here on go to a card of their own: this file is near its size limit.
