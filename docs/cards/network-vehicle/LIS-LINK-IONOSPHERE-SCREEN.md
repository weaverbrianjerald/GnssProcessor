# LIS: the link ionosphere screen, a held pair against its neighbours at one epoch

**STATUS**

- **id:** LIS
- **topic:** network-vehicle
- **status:** open
- **summary:** Registered 2026-12-21. The network holds Galileo pairs one wide lane off, 3 cycles on E1 and 4 on E5a, which the ionosphere-free phase cannot see and the ionosphere shows as 0.565 m. The screen reads every link's ionosphere against its neighbours' at the epoch, refuses such a decision, releases such a hold and cuts such a tree edge. Built default off; not compiled beyond the syntax check and not run.
- **dates in the text:** 2026-12-21
- **knobs / posture:** `network.ring_fix.link_iono_screen` (default false), `network.ring_fix.link_iono_screen_false_per_day` (default 1.6). Both UNVALIDATED or PARAM, in no reference file.
- **code:** branch `net/link-iono-screen-2026-12-21` from `int/2026-12-01` at d6ee868. `network/qc/LinkIonoScreen` (the test), `network/ar/RingFixScreen` (what it reads and does).
- **run dirs:** none yet. Desk readings: `D:/GnssProcessorSupport/gates/vrs_rover_1221/` (the cases) and `D:/GnssProcessorSupport/gates/link_iono_screen_1221/` (the test on paper, the forecast).
- **source:** the managing session's order of 2026-12-21 (`gates/week_1221/orders/link_ionosphere_screen_order.md`), after the desk report `gates/week_1221/reports/vrs-rover_02.md`.

**Outcome.** Registered, with the forecast of its runs written before the code. On the kept Oregon runs of 2026 days 316 and 318 the test names 4,440 of the 4,646 link-epochs that stand on a wrong lane, cannot test the other 206, and names none of 3.2 million right ones. On two global networks and the simulator no link can be tested, so nothing changes there.

## 1. The fault

On the two Oregon days 14 Galileo links are held one wide lane off, for 1.5 to 7 hours each (0.44 and 0.17 % of the
Galileo link-epochs), and one GPS link on day 318. The global network of day 146 holds two at REYK, one of them for
4 h 27 min. In every case the code averaged over the held arc stands on the neighbours' lane, within 0.12 cycle. The
decision was taken 23 to 55 minutes into a low pass, on code still 0.4 to 1.3 cycle off, with a stated wide-lane sigma
6 to 17 times smaller than the error. The link's own phase residual stays under 7 mm, because the pair (3, 4) moves the
ionosphere-free phase by 5.6 mm.

## 2. The test

One epoch and one satellite system: ionosphere = a level, an east and a north slope per satellite, and one offset per
station, weighted by the squared sine of the elevation, over every link whose pair is whole. A link about to be decided
is read at the pair it would take: the geometry-free phase turns the two floats' distance to the pair into a move of
the ionosphere, with no other quantity.

1. The largest misfit of a link to the fit without it, over the scale without it, is read against Student's t. Beyond
   the critical value the link leaves and the rest is read again.
2. Each link that left is read against the links that stand. It is named when zero is refused, a whole step of its pair
   is not, the same holds with any one other link of its station or satellite let go, and most links of its station and
   of its satellite stand.

**Nothing is set but the rate.** The level is a share of the refusals a day accepted over the network, by the time the
epoch covers and the links it tests: 1.6 a day is 1e-6 a link and epoch on 45 stations at 30 s. The steps follow from the
frequencies: 0.565 and 1.131 m for Galileo E1/E5a, 0.628, 0.711 and 1.338 m for GPS L1/L2 (a wide lane one or two cycles
off; this limit of two is the one number carried over from the desk reading). The least number of links follows from
the fit having to exist without the link. The reach follows from the scatter: a link whose critical value reaches half
a step is not tested.

**No distance is needed.** With a limit of 300, 600 and 1,000 km the Oregon verdicts are the same as without one. On
the global network of day 146 a limit would open 5 to 10 European stations, none with a wrong pair; REYK has no
neighbour at any of the three. Without a limit a flat surface over the globe leaves metres, and 0 of 55 stations are
tested.

## 3. The events, at both edges

| The link | Closed | Opened again |
|---|---|---|
| About to be decided | Refused, cause `neighbours`; the count of equal epochs starts again | The ring fix's own gate; the pair it brings is tested at that epoch |
| Held | Released before the next PASS B by the monitor's path, trigger `neighbours`; both bands' carried entries open; the integer mark leaves the wire's link record in the same epoch | The same |
| A tree edge | Cut at the next election by the chain's slip row, cause `tree_edge_split`; its mark leaves the wire in the same epoch | It returns as a chord, then the same. Named again while its last cut is younger than the ring fix's event window: counted, not cut twice |
| Not tested | Decided and held as without the screen; counted by cause (few links, lone station, wide scale, not told apart, split evenly) | |

The pair is never moved. The code-based guard moved it, and on the simulator 12 of its 13 moves took a right link to a
wrong pair (`network.ring_fix.nn_guard`).

## 4. The proof

The forecast, one number a reading and what falsifies it, is
`D:/GnssProcessorSupport/gates/link_iono_screen_1221/FORECAST.md`. The runs belong to round 50c.

## 5. What it does not reach

- A station without neighbours keeps the fault. The decision itself (a wide-lane sigma that slow code error exceeds) is
  another item.
- The first three links of a rising satellite, and the fourth, cannot be told apart: a wrong one among them stands until
  the fifth. ONAB E02 on day 316 is such a case, for five minutes.
- A reader of the network's trace files, not of its wire, sees a named hold as held for the one epoch before its release.
