# SVD3: the up check at a station's return, and the proof that goes on once (continuation of card SVD2)

**STATUS**

- **id:** SVD3
- **topic:** raim-qc
- **status:** open
- **summary:** Continuation of card [SVD2](SVD2-STATION-VERDICT-RULES-K-AND-PULL.md) at the 60 KB bar, from round 50b.
  Two changes to the return of a station the verdict took out. The up check: a proof whose height differs from the held
  coordinate by more than 5 cm is reported with both heights, and an operator's coordinate it contradicts is refused.
  The extension: a proof that reaches its 180 minutes failing on the up sigma alone goes on once.
- **dates in the text:** 2026-12-21 (the two rulings, the desk table, the two forecasts)
- **knobs / posture:** new, default off: `network.station_verdict_up_check` (the up check) and
  `network.station_verdict_extend_s` (the extension, seconds, 0). No reference file armed (arming is the author's).
- **code:** branch `qc/verdict-up-at-return-2026-12-21` from `int/2026-12-01` at c99405b, worktree
  `D:/GnssProcessorSupport/worktrees/verdict`. It rides in integration round 50b.
- **run dirs:** `D:/GnssProcessorSupport/runs_r50v/` (engine of record `gnss_processor_m1221r49_eq.exe`, sha256[:16]
  c916f7da4d8d11e0).
- **source:** the managing session's two rulings of 2026-12-21. Gate folder
  `D:/GnssProcessorSupport/gates/station_verdict_r44/`: `UP_AT_RETURN_DESK.md` (tools `up_at_return.py`,
  `up_bar_desk.py`), `R50V_FORECASTS.md`, maker `r50v_make.py`.

**Outcome.** Open. Registered before the code and before either run was read. The desk table sets the up check's bar at
5 cm: 0 of 30 proofs at stations with a right coordinate lie above it on the observed days (LCK4 apart), and the one
wrong operator's height on record, 7.22 cm, does. Station LCK4 lies above it in 2 of its 3 proofs with a right
coordinate, so the response for a station's own coordinate is a report only.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The up check at the return (ruling 1)

**The problem.** Run W5c of round 48 (card SVD2, "round 48's proofs"): an operator returned S48 with a coordinate 8 cm
too high. The proof found the station 7.22 cm lower, with nothing across. An up-only offset is never adopted (round 44c),
so the station came back 8 cm high, and one measure-only event (`sta_antenna_like`) was the only word on it.

**The desk table.** 149 return and adoption events on disk, 77 separate proofs. The scatter is of the proof's height less
the true one:

| proofs with a right coordinate | n | RMS | largest |
| --- | --- | --- | --- |
| observed days, 22 stations, LCK4 apart | 30 | 1.77 cm | 3.80 cm |
| simulator, one fault in the network | 10 | 1.42 cm | 2.15 cm |
| simulator, an earthquake at 20 stations | 34 | 2.88 cm | 6.33 cm |
| LCK4 (days 146, 153, 155) | 3 | 6.83 cm | 8.97 cm |

The stated up sigma is 0.79 to 1.00 cm at every return, since the settle rule ends the proof at 1.0 cm; it understates
the scatter by a factor of 1.9 and cannot sharpen the bar.

**The bar: 5 cm** on the absolute up difference (`StationUserRule::kUpCheckM`), and three stated sigmas as for every
floor of the return. Level 0.46 % on a normal null of 1.77 cm, 3.4 % at that value's upper 95 % bound; 1.32 times the
largest healthy proof; W5c's difference is 1.44 times the bar. The power against an 8 cm error, 96 %, is computed: only
one wrong operator's height is on record.

**The rule** (`network.station_verdict_up_check`, needs the verdict and its return). At a settled proof with no
horizontal move and an up difference over the bar:

- **A coordinate the operator gave for this proof is refused.** The station stays out, final reason
  `operator_refused`, event `sta_operator_refused` with the held and the proven height. No retry is set: the question is
  the operator's. A `return` with another coordinate is proven against that one. A `return` without a coordinate is the
  operator's second word for the coordinate already given: the station is proven again, comes back at it, and the
  difference is reported.
- **Any other held coordinate: the station comes back as without the key**, with a report line and the event
  `sta_up_contradicted` (measure only) with both heights.

A horizontal move is adopted whole as before, and an up-only offset is never adopted.

**What the refusal costs.** At a station like LCK4, whose station-user settles 4 to 9 cm low, a right surveyed height is
refused at first. That is 1 of the 23 stations with a proof on the observed days. The report names both heights and says
that either can be the wrong one.

## 2. The proof that goes on once (ruling 2)

**The problem.** The up sigma's bar sets the proof's length (card SVD2, "the proof's length and its limit"). With 19
stations out at one epoch (run RQ7), 5 of the 6 that had not settled at 180 minutes failed on the up sigma alone.

**The rule** (`network.station_verdict_extend_s`, seconds, default 0, needs the return). At the settle limit, a proof
whose last epoch failed the stated sigma's bar only, with east and north inside their bars, goes on for this many seconds
more, once (event `sta_proof_extended` with the sigma). Any other bar failing ends the proof as before. The value is read
from the run below, not assumed.

**A correction to card SVD2.** That section and the state file say that `network.trace_station_return` carries a
station-user's sigma. It does not: it writes how a returning station's carried rows were routed (`epochs_absent`, `rows`,
`exact`, `scalar`, `fallback`, `absent_updates`). No output of the network carries that sigma before a proof settles. It
is read here from still users that replay the run's own products in the engine's form of a station-user.

## 3. The two runs before the code, and their forecasts

Forecasts in full: `gates/station_verdict_r44/R50V_FORECASTS.md`, written before either run. Bed:
`simnet60_quiet_col_24h` (synthetic, dated 2024 day 129).

1. **W5c for 24 hours** (`_rap_W5c24`). Forecast: the pull names S48 again at about 12:31 (range 11:11 to 17:11) with an
   up offset of 4.8 to 5.5 cm; the station waits 2 hours, returns at the same wrong height at about 16:30, and is named
   again near 20:30.
2. **RQ7 with 25 still users** (`_rap_RQ7t`, `_rap_RQ7u15_*`, `_rap_RQ7u10_*`). Forecast: the five stand at 1.01 to
   1.12 cm at 180 minutes and need 2 to 35 minutes more.

## 4. The proofs after the build (round 50b)

1. Keys off: the round's equality, products and events.
2. W5c with `network.station_verdict_up_check`: S48 refused at 08:32:30 with both heights, out to the end; W5a and W5b
   (a right coordinate, and one wrong across) as without the key.
3. A station's own coordinate: LCK4 on 2026 day 155 returns at the same epoch as without the key, with the report.
4. RQ7 with `network.station_verdict_extend_s` at the value read from run 2 above.
