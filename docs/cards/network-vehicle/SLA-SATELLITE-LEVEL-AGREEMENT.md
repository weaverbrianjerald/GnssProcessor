# SLA: a satellite's level follows its free links when they agree

**STATUS**

- **id:** SLA
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-29. A satellite that one station ties to the network takes that station's error as its phase level and keeps it through a change of the tie: every other link stands off the integers by the same part of a cycle and is refused, for one to three hours. The rule (`network.ring_fix.level_agreement`, default off) moves the tie onto a free link by a known step when five or more free links agree for ten minutes.
- **dates:** 2026-12-29
- **knobs / posture:** `network.ring_fix.level_agreement` (default off). Read beside it: `network.ring_fix.reattach` (parked, unchanged, refused together), `network.phase_datum_eq34_event_rows`, `network.disc_step_class_pairs`.
- **code:** branch `net/sat-level-one-link-2026-12-29` from `int/2026-12-01` (`b1bae24`): `network/ar/RingFixLevelAgreement`, the level row in `network/solve/ChainDatum.cpp`, a hold stage in `network/ar/RingFixSeams.cpp`; `tests/network/test_ring_fix_level_agreement.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_sl`; tools, forecasts and outputs `D:/GnssProcessorSupport/gates/week_1228/sat_level/`.
- **source:** row 69 of the open defects (satellite E30 with station S05 planted 10 cm off); the managing session's order and ruling of 2026-12-29 (`gates/week_1228/orders/sat_level.md`, `sat_level_ruling_01.md`).

**Outcome.** Built, not yet run. At the desk, on the tables of 42 networks, the rule asks for no move on eight fault-free simulator networks, for G04 on 2026 day 146 alone on the observed ones, and names the right step in 17 of 18 moves on networks with a planted station. A floor on the level's stated error, the structural alternative, does not help where no second tie exists and stops ordinary first holds.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The defect

The chain pins the first link of a satellite at the integer 0 (`draftPinTarget`), so the satellite's phase bias takes the
whole error of that link's station. The bias is carried at 1e-12 m²/s, and its stated error falls as if the station's error
averaged out: with S05's coordinate 10 cm off, 0.05 cycle and falling for an error of 0.27. All other links then stand off the
integers together and are refused beyond 0.20 cycle (`kRingFixMaxFracCyc`). When the station leaves, the new tie joins with a
known step of 0 (the kept row, or a held link of the rehost row) and the level stays. Where the step is unknown the satellite is
estimated afresh and comes right within ten minutes.

On the simulator 5 of 11 planted stations left a satellite 0.2 to 0.5 cycle off for 45 to 171 minutes. No fault-free network
showed it. On the observed days G04 on day 146 is the one long case.

## 2. The rule

`include/network/ar/RingFixLevelAgreement.hpp` states it with its constants. In short: five or more free links, three times the
held ones or more, agree within 0.10 cycle on a common fraction over 0.15 cycle and three stated sigmas for ten minutes; the next
election hangs the satellite on the link nearest that fraction, at that link's integers, with the known step that takes its
carried float there. The shift walk moves every carried value of the satellite and of what hangs below it. A branch below it that
a held link ties to the rest of the network is unseated first and stays where it is.

The edges: held links the step took off their integer are released and decided again; the old tie keeps no integer; the moved
satellites' phase biases carry the discontinuity mark. The clocks and a pending request are in the snapshot's chain section.

The parked re-attachment (`network.ring_fix.reattach`) has its own state and code, none of it changed; the loader refuses the two
keys together. It counts one held link as a tie and never asks for E30, and its step is unknown, so its satellite starts again.

## 3. The structural alternative: a floor on the stated error (desk, 2026-12-29)

Question: would a floor on the level's stated error, for as long as one station ties the satellite, let later links pull it in?
`floor_desk.py`, `floor_desk.txt`; the gate is a fraction of at most 0.20 cycle and log odds (1 - 2f) / (2 sigma^2) of 13.8 or more.

- **It does not touch the refusal.** In the eight long errors of eleven that began without a held link, 0 to 12 % of the free
  link-epochs were within 0.20 cycle, and 93 to 100 % of the refusals past the window were for the fraction. With no second tie
  the only data on the level are the tie's own, which say that nothing is wrong. Four of the eight never got one.
- **It stops the ordinary start.** Of 513 first holds of satellites on one station (eight observed days with two systems, and the
  simulator), 408 pass at the same epoch with a floor of 0.10 cycle, 65 with 0.15 and none with 0.19 or more. A floor that covers
  the error seen (0.27) lets no satellite be decided at all.
- **Where a second tie does exist** (three of the eleven from the start), a floor of 0.10 would let it pull harder, at the price of one ordinary
  first hold in five. It would also hide the agreement from the rule of section 2, which asks for three stated sigmas.

Not proposed.

## 4. Forecasts (frozen before any run of the rule)

`FORECAST_mend.md` (9bf75ecd05cb7c4e), `FORECAST_mend_2.md` (c8b2c530ec0321de) and `FORECAST_mend_rx.md` (acd817de114a0532, the
receivers' bar), with `frozen.txt` beside them.
