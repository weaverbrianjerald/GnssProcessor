# WDE: why the network decides integers wrongly more often near the equator

**STATUS**

- **id:** WDE
- **topic:** network-vehicle
- **status:** open
- **summary:** In eight whole days of 2026 today's two-system network decided 31 GPS and Galileo links on a wrong pair, nearly all at stations near the equator. Tested from kept runs, each with bars frozen before the count: the wet delay and the ionosphere are not shown as the main cause; the error of the float that makes them belongs to one direction in the sky at the station and is not in the stated sigma.
- **dates:** 2026-12-28.
- **code:** none.
- **run dirs:** `D:/GnssProcessorSupport/gates/full_network_1227/signals/reader_regional/` (`wetlat/`, `ionlat/`, `split/`, `slope/`); networks `D:/GnssProcessorSupport/gates/hpc_1227/l5_24h/Z_n<day>/`.
- **source:** the managing session's orders of 2026-12-28.

**Outcome.** Open, no build proposed; read twice. Ten minutes after an arc's start 5.9 % of the floats are 0.35 cycles or more off up to 15 degrees of latitude and 1.0 % beyond 40, for the same stated sigma. The errors of two new links of one station correlate to 0.76 within 15 degrees of azimuth and not at all from 90 on, at every latitude: their size grows toward the equator. The simulator does not show it, so it is no work of the network's handling. The links already held do not give its size. Wrong decisions cost 25 to 87 link-hours of 113,000.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. Before this card

The wet delay (bars missed, 8 of 18 and 11 of 18) and the ionosphere with its second-order term (bars missed, read twice) are on card [GCB part 4](GCB-GPS-BEIDOU-REFERENCE-part4.md), sections of 2026-12-28.

## Results, 2026-12-28: the parts of the early float's error

**The error** is the ionosphere-free float ten minutes after an arc's start, less the pair that is held later for an hour or more; no link is decided by then. 22,634 arcs at 15 to 30 degrees of elevation, today's network, 2026 days 143 to 147 and 153 to 155, whole days. Bars frozen before anything was read by latitude (`split/FORECAST.md`, sha256 128e550c45ef3128).

| tail: errors of 0.35 cycles or more | up to 15 degrees of latitude | beyond 40 | growth | of the whole's |
|---|---|---|---|---|
| whole | 0.0691 | 0.0123 | +0.0568 | |
| shared by a station's satellites at that hour | 0.0101 | 0.0015 | +0.0086 | 15 % |
| shared by a satellite's stations at that hour | 0.0020 | 0.0005 | +0.0015 | 3 % |
| coming back at the same place in the sky on other days | 0.0031 | 0.0003 | +0.0028 | 5 % |
| **own**, the rest | 0.0539 | 0.0101 | **+0.0438** | **77 %** |

- All three bars met: the whole grows; "own" makes at least half of the growth; the error over its stated sigma, at 95 %, is 1.75 times as large near the equator (bar 1.5).
- **Correction after the count:** 98 arcs carried a step of the network's numbering that the table had missed. Without them "own" makes 76 % and the ratio is 1.63; the bars stay met. The shares in the Outcome are without them.

**Seen after the count, confirmed by the second reader:** "own" is a wrong name. Correlation of the errors of two links of one station that start within ten minutes, by their angle in azimuth:

| | 0 to 15 | 15 to 30 | 30 to 60 | 60 to 90 | 90 to 120 | 120 to 150 | 150 to 180 |
|---|---|---|---|---|---|---|---|
| up to 15 degrees of latitude | 0.76 | 0.70 | 0.28 | 0.17 | -0.07 | 0.04 | -0.26 |
| beyond 40 | 0.71 | 0.55 | 0.49 | 0.19 | 0.01 | -0.14 | -0.06 |
| a plain slope of the air | 0.99 | 0.92 | 0.7 | 0.26 | -0.3 | -0.7 | -0.95 |
| simulator, the same network code, no such air | 0.12 | 0.08 | | 0.24 | 0.25 | | |

It fades with the time between the two starts (0.57 at 10 to 30 minutes, 0.36 at 30 to 60, 0.29 at 60 to 120), is shared by a GPS and a Galileo satellite (0.75), and does not come back the next day. So it is neither the network's handling nor the surroundings of the antenna. Moist air that differs over a few kilometers fits; it is likely and not proven. For the wrong decisions themselves it is thinly shown: 14 of 24 have no other new link near them.

## Results, 2026-12-28: the held links do not give the error's size

The phase residuals of the links that a station already holds, fitted by a clock, a wet delay and a slope, looked up in the direction of the new link (`slope/FORECAST.md`, sha256 82c89adc36cacca3; 4,711 arcs up to 15 degrees):

| | bar | found |
|---|---|---|
| mean square of the error | falls by 25 % | 8 %, **missed** |
| errors of 0.35 cycles or more | fall by a third | 10 %, **missed** |
| control, the opposite direction | falls by less than 5 % | rises by 15 %, met |
| wrong decisions under half a cycle afterwards | half | 3 of 22, **missed** |

- A planted slope is found to 77 % at the wrong decisions, so the test was strong enough. A slope state at each station (`network.estimate_tropo_gradients`, card [NOM5](../../record/refound/NOM5_station_parameter_set_tail_2026-10-30.md)) is not a remedy for these decisions.
- Seen afterwards: the forecast is 0.08 cycles or more at 10 of 22 wrong decisions, at 7 % of the right ones near the equator and 2 % beyond 40. It might serve as a reason to wait. That needs other days.

**What follows.** No build is proposed.

- **A larger sigma** (`network.ring_fix.sigma_scale`) would have stopped 14 of 24 wrong decisions at that moment at 1.6 times the stated value; what comes minutes later is open, because the error lasts. The price: 52 to 57 % of the right decisions wait as well (card NRF, section 28: with twice the sigma the network held 33 to 65 % for 82 to 87 %).
- **The harm is small:** 42 holds that the phase contradicts from the start are followed by another pair (25 link-hours), 36 more have no later hold to judge by (62 link-hours); all held links of the eight days make 113,000.

**Limits.** Arcs that never held a pair for an hour are left out (about 35 of 100). Late May and early June only. The receivers were not looked at. Read twice (sessions regional-loss and verdict-up, `gates/ruleK_1227/split2/READING.md`), but for the four parts by the frozen bars.
