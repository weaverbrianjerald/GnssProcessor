# HSP: a held satellite that its own phase contradicts

**STATUS**

- **id:** HSP
- **topic:** user-ar
- **status:** open
- **summary:** Today's receiver never looks at a held satellite again. At 23 of 3,276 hourly starts it holds one that its own phase
  contradicts for half an hour or more; nine are proven wrong whole numbers, among them six of the eleven worst starts that hold
  anything. A reader finds them from one finished run. Two forms of a test for the receiver were tried on tables of finished runs and
  neither will do. The next step is a measuring addition to the detached float of card HRT2. Nothing is built.
- **knobs / posture:** none.
- **source:** the session userside, 2026-12-28; pages `D:/GnssProcessorSupport/gates/userside_1221/pohn/` (`RESULT.md`, `ARCS.md`,
  `HOURLY.md`, `NEIGHBOUR.md`) and `heldtest/DESIGN.md`; runs of the HPC session on the OSU cluster.

**Outcome.** Open. The reader works: over 1.5 of the stated sigma it names 23 of 3,276 hourly starts of today's receivers, 78 % of which
end over 50 mm (2.8 % of all), and nothing on the simulator, where the largest is 0.50. With BeiDou at the receiver the flagged starts
rise from 24 to 49. A test for the receiver is not found yet: the mean over its own standard error alarms at 1.8 % of the record's
satellites, for offsets of 2 to 5 mm; the cycles rebuilt from the residuals put proven wrong numbers at 0.3 to 0.6 of a cycle.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The fault

`estimation.ambiguity_resolution.hold_release_cyc` is 0.25 in the reference files and cannot fire: it compares a hold with the state that
the hold itself has fixed (card [HRT](HRT-USER-HOLD-RELEASE-TEST.md)). The post-fit rules look at one epoch.

**The case.** POHN, 2026 day 155, begun four epochs before 03:00. G30 is fixed one narrow-lane cycle wrong at minute 10 and held for
three hours. The last hour is 105 mm off instead of 44. In every single epoch its residual stays near the stated sigma. Its half-hour
means stand at 23 to 38 mm; held right, at 2.

## 2. The reader

`gates/userside_1221/pohn/held_mean.py` (with BeiDou `held_mean2.py`): the ionosphere-free post-fit phase residual of a satellite held on
both bands, less the middle of its system, meaned over 60 rows in a row, over the mean stated sigma. One finished run is enough.

| | satellites | the largest | over 1.5 |
|---|---|---|---|
| simulator, every integer right | 2,552 | 0.50 | 0 |
| the record, 311 observed starts | 7,201 | 1.43 | 0 |
| today's receivers, 3,276 hourly starts | 65,041 | 3.78 | 31, at 23 starts |

The line of 1.5 was chosen after the record was seen. Its test was the hourly set, with a forecast frozen before; all lines met.

**What the 23 starts are,** each satellite beside the same receiver begun one and two hours away (`neighbour.py`):

| | starts |
|---|---|
| a wrong whole number, one narrow-lane cycle | 9 (forecast 13 or more: missed) |
| the satellite's product at one time (G27, day 154) | 2 |
| the site at one time, alike in every begin (CIBG, day 147) | 3 |
| not decided | 9 |

**What it does not see:** several wrong satellites that carry the middle with them, and holds shorter than 30 minutes.

**A trap.** Between two begins, one whole cycle on both bands is a turn of wind-up in most pairs (21 of 24 on the record). A wrong narrow
lane looks the same in the integers. The residual tells them apart.

## 3. Two forms of a test, tried on tables of finished runs

The rule for a threshold: a named distribution, a stated level, nothing drawn from these eight days.

1. **The mean over its own standard error,** the scale and the memory taken from all other held satellites of the receiver. On the
   simulator 4 of 2,547 satellites pass a level of one in a million, on the record 127 of 7,181. It finds G30 after 19 minutes, and it
   finds offsets of 2 to 5 mm at quiet receivers, which are no wrong numbers. Forecast 0.5 %, found 1.8 %: refused.
2. **Does the phase name another whole number, given all other holds?** The cycles rebuilt from the residuals and the geometry, decided by
   the odds with which a lone satellite is fixed. Proven wrong numbers come out at 0.3 to 0.6 of a cycle, and satellites nobody has shown
   wrong pass. The filter's other states have learned from the wrong number and hide part of it; the tables do not hold them. Refused.

## 4. The next step, not begun

The second question is the right one and can only be answered inside the receiver, by a float that no hold has touched. Card
[HRT2](HRT2-DETACHED-HOLD-BUILD.md) built it (`detached_hold`, `hold_test`, both off). Its release test failed because that float states
too small an error: right holds stood above the level at 42 % of the test rows. The proposal is a measuring addition, no action:

- per held satellite the float's cycles given all other held integers, and their sigma from the detached filter;
- the sigma widened by the receiver's own memory of its phase, as in form 1;
- one trace line per satellite and epoch, a run-end line, off by default and byte-identical when off.

It is read on the hourly starts, whose wrong holds are known (section 2). A release is thought about only if it names at least seven of the
nine proven ones and at most one right satellite in 10,000. The starts at half past each hour stay unread for the proof.

**Beside it stands** card [FBC, part 2](FBC-FIX-BY-CONSTELLATION-part2.md): BeiDou at the receivers waits for this test.

## 2026-12-28: the flagged BeiDou satellites are not the network's

Found by the session regional-loss, counted a second time here with a script of its own (`gates/userside_1221/pohn/bds_whose.py`). Source:
the hourly starts with BeiDou and the search by system as mended (card [FBC, part 2](FBC-FIX-BY-CONSTELLATION-part2.md)): 24,846 held
BeiDou satellites, 42 of them over 1.5 of the stated sigma, at 30 starts. CIBG has 25, WUH2 9, POHN 3, QUIN 2, SEY2 2, TONG 1.

**Another receiver holding the same satellite within 60 minutes:** there is one for 39 of the 42, and its worst half hour fits in all 39
(0.93 at the most, 0.35 in the middle). So neither the satellite's product nor a whole number of the network for that satellite is the
cause. The other three are WUH2 at 21:00, with no such receiver.

**The same receiver begun at another hour,** within the same 60 minutes:

| | of 42 |
|---|---|
| strays the same way, over 1.5 | 20 |
| strays the other way, over 1.5 | 3 |
| between 1.0 and 1.5 | 4 |
| fits, under 1.0 | 8 |
| no other start | 7 |

"The receiver's own" is therefore not yet "a wrong whole number". The 20 are either the site at that hour (as at CIBG on day
147 with two systems) or the same wrong number found twice from the same observations. The table holds no integers and cannot tell. A
test for the receiver has to tell the two apart: a satellite that the site disturbs is not to be released as wrong.
