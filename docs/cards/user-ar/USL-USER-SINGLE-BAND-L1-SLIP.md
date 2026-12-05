# USL: an undetected L1 slip on a single-band satellite goes into the user's slant ionosphere (WUH2 G04)

**STATUS**

- **id:** USL
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-05. On 2026 days 143 and 144 the WUH2 user carries G04 on L1 alone (the
  receiver drops L2W at low elevation). An L1 slip of about 87 to 96 cycles with no loss-of-lock flag passes every
  detector; with one band the slant ionosphere and the L1 ambiguity trade freely, so the update puts the step into
  the ionosphere state, and the post-fit screen then excludes the code row, the one row that would pull the state
  back. Response to design: reset, not repair. No code, no run of a response yet.
- **dates in the text:** 2026-12-05 (pre-registration)
- **knobs / posture:** none yet. The response, when built, is one user key, default off and identical when off.
- **code:** none yet.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_agu3_r9_{143,144}_wuh2` (the reference user, engine m1204r9);
  readers in `D:/GnssProcessorSupport/runs_gps/_user/dfg/` (item A3c of card [UWD](UWD-USER-WET-DELAY-WUH2.md)).
- **source:** the managing session (`local_b007c645`), order of 2026-12-05 00:52, from item A3c (i) of the WUH2
  diagnosis.

**Outcome.** Pre-registered, nothing built. The defect is read from disk on two days at one receiver: an L1 slip on
a single-band satellite with no loss-of-lock flag reaches the update undetected, the slant ionosphere state takes the
step (5.0 m to 21.0 m on day 144) and the post-fit screen removes the code row that disagrees by 12 to 13 m, so the
error stands for 10 minutes until a reseed. The identification step names the satellite but does not act, because
the post-fit test acts on the code row. The card asks for a reset of the satellite's phase states on this event and
states its bars before any build.

## 1. The event (from item A3c (i), card UWD)

- G04 is single-band in those epochs: C2W, L2W and S2W are empty in the RINEX (S2W median 13 to 15.5 dB-Hz before
  the dropouts, elevation 10 to 24 degrees).
- At 03:45:00 on day 144 (second of day 13500) and 03:49:00 on day 143 (13740) the L1C code-minus-carrier steps
  +18.4 m and +16.5 m (about 96 and 87 L1 cycles). No loss-of-lock flag.
- The state was right until the slip (slant ionosphere 5.0 m). The update moved it to as much as 21.0 m on day 144.
  The code row then disagreed by -12 to -13 m and the post-fit screen excluded it as the worst row at every epoch,
  18 epochs in a row.
- The identification step names G04 at that epoch (T 742.7 and 892.6, clear). No reset follows: the post-fit test
  acts on the code row, not on a phase row. The streak ends 10 minutes later with a reseed.

## 2. Why the detectors miss it

- The Melbourne-Wubbena and geometry-free detectors need two bands; G04 has one.
- No test fired on this step (no slip flag and no reset at the slip epoch). Whether any single-band test runs on a user row at
  all, and with which bound, is not yet read from the code: it is the first item of section 3 (file and line).

## 3. Design questions (to answer before a build)

1. Inventory: every slip test that runs on a user row carried on one band, its bound and its counter (file and line).
2. The trigger: the post-fit screen excluding the same satellite's code row as the worst row in consecutive epochs
   while its phase row stays, together with the identification step naming that satellite, is an event the code
   already sees. The response: reset (refloat) the satellite's phase ambiguity and its slant ionosphere state to the
   code-seeded value and sd, with a counter at both edges (standing invariant 7). No repair (no integer estimate of
   the slip).
3. Single-band carriage as such: whether a satellite on one band should carry a slant ionosphere state at all, or
   its ionosphere sd should be widened on the change from two bands to one.

## 4. Bars (pre-registered)

- b1: key off, byte-identical to the reference user on the 85 starts.
- b2: day 144 and day 143 WUH2: the G04 streak ends within 2 epochs of the slip; the code row of G04 is not excluded
  more than 2 epochs in a row after it.
- b3: the 85 starts: no site's settled value worse by more than 0.5 cm in the median of its days; no wrong-looking
  hold added; resets counted and listed per start.
- b4: the simulator: no reset on a clean run.
