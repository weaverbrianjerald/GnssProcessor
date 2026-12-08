# USF: the user keeps a float through a satellite's unsettled time

**STATUS**

- **id:** USF
- **topic:** user-ar
- **status:** open
- **summary:** Until the network has settled a satellite, its stream marks that satellite at every epoch, and the user restarts both of
  its ambiguities each time. The key `network.closed_loop.unsettled_float` keeps their ionosphere-free part instead. Default off, armed
  nowhere; its first runs (2026-12-07) were stopped by a line set beforehand.
- **source:** the design `D:/GnssProcessorSupport/gates/unsettled_float/DESIGN.md` (2026-12-05); the specification and the results of
  the first runs, `UNSETTLED_MARK_SPEC.md`, `MARK_FORECAST.md` and `UNSETTLED_MARK_STAGE1.md` in
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/`.

**Outcome.** Default off and armed nowhere. The first runs, 74 GPS-only starts, stopped at the line on the stated error: at 146_kokb the
error is over three stated sigmas for 45 minutes more. No wrong integer was fixed, in the simulator or in the field, and the first hour
is better: at twelve poor starts of day 146 the middle error goes from 24.6 to 17.0 cm. But at two of them the kept float states less
error, so one satellite is refused at the fixing, and the others with it. The managing session keeps the key off. A regional network,
where the key should matter most, is not tested.

## 2026-12-08, 00:44: the key and its first runs

The key was built on 2026-12-05 (`ad4b8ed`, 19 unit cases, merged in round 12) and had no card. This one is opened with its first
runs, made on 2026-12-07. Their lines were written before them.

### What the key does

- **Today:** while a satellite's two integer flags are not both up, both phase counters step at every emission, and once more when they
  rise. At each step the user restarts both ambiguities.
- **With the key** (`step_variance`, the form that was run) the ionosphere-free part of the two is kept. The other direction is freed at each
  mark, and the step of the correction is added as variance.
- **Still restarted:** the user's reference satellite, and a satellite without two earlier epochs.
- **Unchanged:** an unsettled satellite cannot be fixed. That bar reads the stream and not the restart.

**Two faults of the key as it was run,** found at the desk the same day:

1. It reads clock plus phase bias, where the applied correction is clock less bias. By the desk's count this only makes it too cautious.
2. It keeps a pair that is held. This happens at four starts of the baselines and at none of these runs.

Both are mended on `user/applied-correction-2026-12-07` (`dc35bd7`), which is neither compiled nor merged.

### The forecast

Desk only, float only (`MARK_FORECAST.md`):

- **Never keep the float unconditionally.** The one real step in view (G19, day 153, 6 cm) would add 1.2 m at WTZZ and 1.4 m at UTQI, over
  twice the stated error. The key is safe there, since it adds the step as variance.
- **The gain is early, and day 146's.** For the twelve below it gave 21 cm (26 now, the middle of eleven). The runs gave 17.

### The runs

**77 runs, GPS-only, starts of 5 h,** engine m1207r30, `C:/GnssProcessorSupport/runs_usf`: 52 simulator starts with such marks, the 16 of
day 146, the six of day 153 that saw G19 step, and three controls. *The twelve* are the starts of day 146 with three or more marked
satellites.

| line that stops it | found | |
|---|---|---|
| 1. the controls | 3 of 3 the baseline's to the byte | pass |
| 2. the key acts | at all 73 starts where it must | pass |
| 3. wrong integers | simulator: 0 in 188,510 satellite-epochs; field: 0 in 319 arcs | pass |
| **4. errors stated too small** | **146_kokb 45 minutes more over three stated sigmas, 146_chti 7 (5 allowed); all starts 347 to 395 minutes** | **stop** |
| 5. worse after a real step | none of 42 starts, 13 better | pass |
| 6. a held pair kept | none | pass |

| line for a gain | found | |
|---|---|---|
| 1. the twelve hold sooner | 6 of them (8 asked), the middle by 1.5 minutes (5 asked) | missed |
| 2. their error in minutes 5 to 60 | the middle ratio 0.77 (0.75 asked) | missed |
| 3. 146_ascg halved | 135 to 65 cm | met |
| 4. the simulator | 35 starts hold sooner, 1 later | met |

*Not the line: without WTZZ the ratio is 0.71 and still 6 hold sooner. Line 4 without 146_kokb is 338 to 341 minutes. 146_chti is a
threshold: its height is half a centimetre further off, in hours where it is 9 cm off in both runs.*

**Why it fails at 146_kokb and 146_quin,** in the report's own words:

> *146_kokb.* The kept float is the nearer of the two. It is refused because it states less error. The integer is right: -0.03 cycle at the
> known position. The test refuses the set, not the satellite, so the holds run out as satellites set. From 04:40 the height is 8 to 12 cm
> off, with 3 cm stated.
>
> *146_quin:* the same, with no minute over three sigmas. Both runs refuse G04 from 02:40. The baseline lets it in at 03:24:00 (0.121
> cycle, 3.076 of 3.090); with the key it is 3.745 then, and G04 gets in at 05:36:30. Hours 3 to 5: 2.6 to 3.6 cm.

At 146_kokb, 02:43:00, G04 is 0.189 cycle off the integer with 0.060 stated in the baseline, which passes the test (3.126 of 3.144). With
the key it is 0.157 off with 0.042 stated, and is refused (3.712). The baseline passes by a hair at both starts. *With the sign mended the
key would state still less error, so the mend will likely not help here.*

### The decision

**The key stays off and unvalidated; no second stage.** Decided by the managing session in the author's absence. Its own reading of the
traces agrees with the figures at 146_kokb and 146_chti and with the controls. The gain is at starts made before the network has
converged, which the evaluation standard excludes.

**Open, the author's:**

1. The stated error of a kept float.
2. A whole set refused for one satellite.
3. The regional case: on the Oregon network every satellite pass opens unsettled, for 28 minutes in the middle. The simulator's result
   speaks for it.
