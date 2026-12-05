# UTQ: the UTQI user's narrow-lane search refuses almost every epoch and its jump test fires 8 to 28 times a start

**STATUS**

- **id:** UTQ
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-05. On the E26 starts at UTQI (2026 days 143 to 146) the wide-lane passes as at
  HARB, but after minute 60 the narrow-lane search's ratio refuses in 190 to 238 of 240 epochs (search ratio median
  1.7 to 2.0 against the threshold 5.0; HARB about 5e7), and the jump test fires 8 to 28 times a start against 0 to
  6 at HARB. With nothing held, UTQI's East stands 3 to 5 cm off; where a start holds integers it is within 1 cm. The
  cause is not yet named. No code, no run of a fix yet.
- **dates in the text:** 2026-12-05 (pre-registration)
- **knobs / posture:** none.
- **code:** none.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_agu3_r9_*_utqi` (the reference user, engine m1204r9); readers
  in `D:/GnssProcessorSupport/runs_gps/_user/dfg/` (items A3b and A3c (ii) of card
  [UWD](UWD-USER-WET-DELAY-WUH2.md)).
- **source:** the managing session (`local_b007c645`), order of 2026-12-05 00:52, from item A3c (ii) of the WUH2
  diagnosis.

**Outcome.** Pre-registered, nothing built. The reading comes from disk on the reference user. UTQI's float does not
separate the narrow-lane candidates: the ratio stays near 2 for most of three hours while the wide-lane, the
candidate count and the pairs match HARB's. The receiver also drops L2W on low satellites and re-locks with a real
phase step (median 1.09 m across the gap), which partner-refloats a satellite 122 times in the five starts, and the
jump test fires often. The card names three candidate causes and the reading that tells them apart, before any fix.

## 1. What is read (items A3b and A3c (ii), card UWD)

- After minute 60: wide-lane passes (10 candidates, 5 pairs, as at HARB). Narrow-lane: `ratio_low` in 190, 237, 233
  and 238 of 240 epochs on days 143 to 146; search ratio median 1.7 to 2.0 against `ratio_threshold` 5.0 (HARB about
  5e7); then `pair_frac`, `success_rate`, `no_nl_candidate`.
- Jump test: 8 to 28 fires a start at UTQI, 0 to 6 at HARB.
- Partner refloats: 122 at UTQI in the five starts, every one after an L2W dropout (C2W, L2W, S2W empty in the RINEX,
  satellites at 10 to 24 degrees); the L2W phase returns with a different integer (|geometry-free change across the
  gap| median 1.09 m, 79 of 87 over 5 cm). Held again 4 of 122.
- Post-fit phase RMS 2.9 to 3.0 mm (HARB 1.1 mm). Ionosphere state rates 1.6 to 5.5 cm per 30 s (HARB 0.6 to 0.7).
- East: with nothing held (days 143 to 146) +3 to +5 cm; where the start holds 4 to 5 integers (day 147; rows T and
  E on day 145) 0.1 to 0.6 cm.

## 2. Candidate causes (to tell apart before a fix)

1. Short arcs: the dropouts and re-locks keep restarting ambiguities, so the float never accumulates enough geometry
   for the narrow lane. Reading: ratio against the arc age of the candidate set, by epoch.
2. Ionosphere: a high-latitude site with fast ionosphere (rates three to eight times HARB's) leaves the narrow-lane
   float wide against its stated sd. Reading: the narrow-lane float's fractions against their stated sd (the
   float's calibration, as card HRT2 found for the field), and the network's same-epoch ionosphere sigma at UTQI.
3. Jump test and refloats feeding back: each fire or refloat restarts part of the float. Reading: the ratio in the 10
   minutes before and after each fire.

## 3. Bars for a fix (pre-registered; any fix is one user key, default off)

- b1: key off, byte-identical on the 85 starts.
- b2: UTQI: the narrow-lane refusal share after minute 60 below 50 % on at least three of five days, with no
  wrong-looking hold added.
- b3: the 85 starts: no site's settled value worse by more than 0.5 cm in the median of its days; no wrong-looking
  hold added.
