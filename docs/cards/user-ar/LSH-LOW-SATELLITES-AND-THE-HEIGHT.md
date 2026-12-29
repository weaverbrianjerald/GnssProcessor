# LSH: why the satellites between 10 and 15 degrees move the own receiver's height

**STATUS**

- **id:** LSH
- **topic:** user-ar
- **status:** open
- **summary:** With the mask at 10 degrees in place of 15 the networks' own receiver changes its height, by up to 18 mm at an epoch. Read on
  eight observed days and the simulator: the size is what further data may do (0.94 and 1.00 of the expected), and at WTZZ00DEU the change
  comes back every day with the satellites' geometry, 236 s earlier. The traces point to reflections at the antenna, as strong at its
  neighbors. They do not point to the wet delay's mapping nor to the pattern of the antenna model. No change is proposed.
- **knobs / posture:** `network.closed_loop.elevation_mask_deg` 10 in the seven two-system reference files (card
  [UOS](UOS-USER-OWN-SETTINGS.md)).
- **source:** the managing session's question of 2026-12-28, after the mask was armed; pages
  `D:/GnssProcessorSupport/gates/userside_1221/lowsat/`.

**Outcome.** Answered by reading finished runs and raw files; nothing built or run. The mask is not at fault. What is left is the height of
this receiver at either mask: 14 to 26 mm of spread, 1.0 to 1.7 of its stated sigma, the same curve every day. It is made of reflections of
a few millimeters on single phases, which the estimate of the wet delay enlarges. One receiver and one roof: what holds elsewhere is not
shown.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The size is the ordinary one

A solution that takes further data in moves by a variance of sigma(15)^2 less sigma(10)^2, if both state their accuracy rightly
(`expected.py`; held epochs from 90 minutes on):

| | moved, root mean square | expected | ratio | over 2 sigma, over 3 |
|---|---|---|---|---|
| eight observed days | 3.3 to 8.0 mm | 5.4 to 6.4 mm | 0.94 | 3 %, 0 % |
| simulator | 10.9 mm | 10.5 mm | 1.00 | 4 %, 0 % |

On the simulator the receiver's phase error is random by satellite, with the strength and the decay that the receiver assumes (4.9 mm in the
zenith, 300 s). Its height moves as much as it may, with no site and no weather behind it.

## 2. What it is not

| suspect | what it would do | what is seen |
|---|---|---|
| the wet delay's mapping at low elevation | go with the weather, not with the satellites | the change of the height comes back on all 13 pairs of days up to four days apart, likeness +0.60, and +0.04 one hour off |
| | | days 7 to 12 apart: likeness highest, +0.72, at a shift of 236 s a day, the geometry's own; +0.36 at the same time of day |
| the pattern of the antenna model | be alike at WTZR and WTZS, which have the same model, and fall out of a difference between receivers | the receiver's height follows its raw phases less its neighbors' (section 3) |
| a wrong whole number | stand out in the phase and differ between the masks | none; 0 of 137,778 held integers unlike (card UOS) |

The height and the wet delay do move together, by -2 mm a mm (likeness -0.85 to -0.95 on six of eight days), on the simulator as well
(-2.3). That is the geometry of the two unknowns and not a cause: what enters by the phases is shared out between them.

**Down on day 143, up on day 147** is one curve at two levels: the two days are alike to +0.71, at -5.5 and +4.3 mm in the middle. The
level differs from day to day by 3 mm; where it comes from is not known.

## 3. Where it comes from: the raw phases of three receivers on one roof

WTZZ, WTZR (1.6 m away) and WTZS (67 m), all LEIAR25.R3 LEIT. Between two of them satellites, products, troposphere, ionosphere, tides and
the pattern of the model fall out (`triangle.py`: integers by rounding against the known coordinates, one height an epoch, hours 1.5 to 6).

| own receiver's height against | likeness over eight days, 15 degrees | 10 degrees |
|---|---|---|
| WTZZ less WTZR | +0.23 to +0.82 | +0.32 to +0.83 |
| WTZZ less WTZS | +0.34 to +0.86 | +0.39 to +0.89 |
| WTZR less WTZS (knows nothing of WTZZ) | -0.44 to -0.06 | -0.44 to -0.01 |

So a large part of the height's error is made at WTZZ. The likeness leaves room for a part that the roof shares. **It is not a bad site:** the phases of the three pairs stray alike, 4 to 9 mm in the
ionosphere-free combination, five-minute means, at every elevation. That is the size of reflections on a roof.

**The low satellites themselves** (`whose_phase.py`): between 10 and 15 degrees the receiver's post-fit phase goes with the pairs that hold
WTZZ by +0.23 to +0.30, with the other pair by -0.06 to -0.09. Their profile over the elevation comes back from day to day, +0.53 in
the receiver and +0.84 in the raw difference. The link is there and weak: most of their error is taken up by the receiver's other unknowns.

**The forecast** (`FORECAST_lowsat.md`, frozen after day 143): met for the pair with WTZS (6 of 7 days over +0.5) and for the control (6 of
7 inside 0.4); missed for the pair with WTZR (5 of 7 days at 15 degrees; 4 at 10, a fifth at +0.50). The third line, the part that the low satellites move
seen in the pairs' heights, was met by its letter (6 of 7 positive) and says nothing: +0.0 to +0.5, one height an epoch with a wet delay
is good to 10 to 25 mm only.

## 4. What follows

1. **No change** of the mask, the mapping or the pattern on this ground.
2. **The stated error of this receiver is too small on most days** (1.0 to 1.7 of it), at either mask. Reflections last for tens of
   minutes; the receiver's noise model lets the phase's lasting part decay in 300 s (`user_colour_tau_s`). Whether a longer one would state
   the error rightly is a question for the receivers with too small a stated accuracy (UTQI, CIBG, WUH2, SCRZ, POHN), where the errors do
   not come back the next day, so that reflections alone do not explain them.
3. A map of a site's reflections would take this error away at a fixed receiver. It is of no use to a moving one and is not proposed.

**Not covered:** one receiver on one roof; the first six hours of the day; Galileo's geometry comes back after ten days only, which the pairs
of days 143 to 145 with 153 to 155 hold and the others do not.
