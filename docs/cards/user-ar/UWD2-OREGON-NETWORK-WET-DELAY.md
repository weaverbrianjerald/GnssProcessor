# UWD2: the network's station wet delays for the user, measured on the Oregon bed (continuation of card UWD)

**STATUS**

- **id:** UWD2
- **topic:** user-ar
- **status:** open
- **summary:** Continuation of card [UWD](UWD-USER-WET-DELAY-WUH2.md) at the 60 KB bar: its section W pre-registered the
  network's station wet delays as outside information for the user; this card holds the measurements on the Oregon bed
  of record (`_rap_orgF_n316_24`, 45 stations, P154 in the network, UKIA held out). The RINEX 2.11 static truth runs
  were made at the loader default `lli_slip_mask` 7, which used the satellites without L2C as code only; at 3 they
  move Up by 0.6 to 1.5 mm toward GipsyX and the wet delay by 0.5 to 2.5 mm in the mean, and become the truth of record.
  Record leave-one-out reading with the frozen reader: the height-reduced nearest three stations predict a station's wet
  delay to 7.4 mm robust, 8.9 rms (stated sds too small by 1.7), about half of it constant per station over the day,
  the rest decorrelating in 45 to 85 minutes. Mean and median of the three neighbours compared. First ten user starts:
  the user's own wet delay is 50 to 250 mm off in its first 45 minutes, the network 4 to 5 mm.
- **dates in the text:** 2026-12-05 (truth of record at mask 3; record reading on orgF; neighbour combination; first
  user starts)
- **knobs / posture:** no new key. Truth runs: card UWD W.c3's configuration plus `estimation.cycle_slip.lli_slip_mask`
  3 for the RINEX 2.11 stations. The user starts are gps-user's rows on card ORG's bed.
- **code:** none. Build design for vetting (text only): `D:/GnssProcessorSupport/gates/user_wet_delay/DESIGN_user_zwd_prior.md`.
- **run dirs:** `D:/GnssProcessorSupport/runs_orgn/_zwdL316_*`, `_zwdT316_*`, `_rap_orgF_n316_24`, `_rap_orgN_n316_24`,
  `_rap_oismk*_316_*`, `_rap_oihov_316_*`; readers and outputs in `D:/GnssProcessorSupport/gates/user_wet_delay/`.
- **source:** the managing session (`local_e7e6ffa0`), orders of 2026-12-05 on card UWD section W.

**Outcome.** On the Oregon bed the network's wet delay, height-reduced from the three nearest stations, is good to 7 to
9 mm at a point it did not see, with half of the error a per-station constant over the day and stated sds too small by a
factor of 1.7. That is too coarse to help a settled user (a few mm) and 10 to 50 times better than a new user's own wet
delay in its first 45 minutes, when the Up error follows it (slope -2.6). The static truth of the RINEX 2.11 stations
moves by 0.5 to 2.5 mm when their satellites without L2C are no longer reset every epoch. Nothing built; the design waits for
the R0 user row.

---

## 2026-12-05: truth of record at lli_slip_mask 3, the record leave-one-out reading on orgF, the first user starts

Order of the managing session (`local_e7e6ffa0`), 2026-12-05. Every number COMPUTED; readers and outputs in
`D:/GnssProcessorSupport/gates/user_wet_delay/`. The lines of card UWD (sections W to W.d) stand as written; this card adds to them. Section labels X.a to X.d
continue card UWD's lettering.

**X.a The RINEX 2.11 truth runs again at `estimation.cycle_slip.lli_slip_mask` 3.** The `_zwdT316_<sta>` runs are
copies of `config/ppp_start_dual.json`, which leaves the key out, so the loader default 7 applied, and bit 2 of the L2
loss-of-lock digit (the teqc 2.11 mark of the satellites without L2C) reset those satellites at every epoch. The
reference files pin 3 (the code reading is the managing session's: one function, `MwSlipDetector::hasAnyPhaseLockLoss`,
serves the standalone and the user paths). New runs `_zwdL316_<sta>` (maker `make_zwd_truth_lli3.py`; each arm is the
old arm plus that one key, `keydiff_zwdL316.txt`), one gate ticket at priority 06, `--n 1`, all exit 0; reader
`zwd_lli_compare.py`, output `zwd_lli_compare_out.txt`. Bit-2 satellites: set at 100 or more epochs in the file itself
(fewer: sporadic, counted with the others). Position: reduced by the header antenna height, against GipsyX.

| sta | bit-2 satellites | slip rows of those, 7 / 3 | arcs a day, 7 / 3 | dU mm, 7 / 3 | wet delay 3 minus 7, hours 2-24: mean / sd / largest mm |
|---|---|---|---|---|---|
| P446 | 4 | 2,935 / 3 | 2,980 / 50 | -7.6 / -6.8 | -1.1 / 1.6 / 6.7 |
| P063 | 4 | 2,956 / 0 | 3,000 / 45 | -6.1 / -4.8 | -1.7 / 1.6 / 6.5 |
| MDMT | 7 | 4,255 / 23 | 4,371 / 128 | -3.4 / -2.8 | -1.2 / 2.6 / 9.7 |
| P381 | 10 | 5,826 / 6 | 5,859 / 43 | +3.2 / +2.1 | -0.5 / 2.6 / 7.8 |
| CABL | 4 | 2,876 / 1 | 2,913 / 40 | -1.0 / +0.5 | -2.5 / 2.9 / 12.4 |
| P154 | 6 | 3,305 / 3 | 3,369 / 61 | -4.8 / -3.5 | -2.0 / 1.9 / 10.2 |
| MCSO (control) | none | 0 / 0 | 48 / 48 | -0.7 / -0.7 | 0.0 / 0.0 / 0.0 (state trace byte-identical) |

The other slip rows change little (17 to 16, 87 to 73, 34 to 26). East moves by up to 1.4 mm, North by 0.5 mm or less.
The formal sd at 06:00 falls by 0.1 to 0.3 mm. On a 24 h static GPS solution the defect costs 0.6 to 1.5 mm of Up (the
reduced Up moves toward GipsyX at all six stations) and a wet delay 0.5 to 2.5 mm high in the mean, up to 12 mm at
an epoch. The phase of the bit-2 satellites (4 to 10 of about 30) was used as code only all day. **The `_zwdL316`
runs are the truth of record for P446, P063, MDMT, P381, CABL, P154 and MCSO from this section on**; the RINEX 3.05
stations (ONAB, SPRA, BASQ, TDLS, COND, OAKR, UKIA) keep `_zwdT316` (GPS only: bit 2 marks Galileo BOC there).
UKIA, the new held-out user of the record bed: `_zwdT316_ukia`, RINEX 3.05, exit 0, position minus GipsyX +3.8 / +2.5 /
+0.6 mm E / N / U (antenna height 0 in the header).

**X.b Record reading on `_rap_orgF_n316_24`.** The bed of record holds 45 stations, with P154 back in the network and
UKIA held out; P154 is therefore a network station with truth here, no longer a user (W.c3 called it a user of the
dry-run bed). Reader: the frozen `loo_zwd.py`, sha256 5f99aebc69b1859a381e7aef0a0911827fbc5a8b2f642bb176ee472cfd96641c,
`uwd_lib.py` 91c4c4457ff27fb081874023ca71d00dbd7189300121421f07a214be89577639, both unchanged. Declared input
change: the truth file it reads (`zwdT316_series.csv` in its own folder) is the truth of record of X.a, so the reader
runs from a copy in `record316/` (same sha256) beside that file (sha256 54b6c73d...); the mask-7 series are kept as
`zwdT316_series_mask7.csv`. Output `record316/loo_zwd_record_orgF_out.txt`. Users MCSO, TDLS, COND, CABL, OAKR, P381,
UKIA.

| group | primary robust sd / rms mm | secondary robust sd / rms mm |
|---|---|---|
| all rows (123,941) | 9.4 / 10.6 | 7.4 / 8.9 |
| hours 2-6 / 7-12 / 13-18 / 19-24 | 10.4, 8.4, 10.3, 8.5 | 8.5, 7.1, 7.6, 6.6 |
| nearest 25-50 km (19 sta) | 8.6 / 9.7 | 6.8 / 7.1 |
| nearest 50-75 km (23 sta) | 10.2 / 10.4 | 7.9 / 9.1 |
| nearest 75-110 km (7 sta) | 8.2 / 14.6 | 7.9 / 13.9 (mean +5.8) |
| height difference 0-200 / 200-500 / over 500 m | 8.3, 11.1, 9.8 | 7.8, 7.0, 5.3 |

Actual over stated: robust sd 1.72, rms 1.92; 1.13 % beyond 3.29 sd. Time correlation (secondary): lag to 0.5 median
44.5 min (12.0 to 212.5), to 1/e 83.0 min (19.0 to 234.0); constant share 0.44. The network against the static truth
at seven truth stations: common part +6.6, +9.6, +4.6, +3.8 mm by block (ONAB +27.2 in hours 2-6). Users, secondary
form, raw rms against truth by block: MCSO 3.5 to 5.9, TDLS 4.9 to 9.5, COND 3.7 to 14.5, CABL 8.1 to 14.6, OAKR 5.2 to
17.3, P381 6.9 to 16.1, UKIA 2.4 to 7.7 mm. The dry-run bed (`_rap_orgN_n316_24`, the preliminary reading,
`REPORT_loo_prelim_orgN.md`) gave the same robust sd within 0.5 mm in every group; the rms of the 50-75 and 75-110 km bins moved
(+1.0 and -1.6 mm, secondary) as P154 and UKIA changed places; its truth sections used the mask-7 series. The managing session re-computed the secondary form with its own script (fixed scale height 1,570 m): 7.3 mm
robust, equal.

**X.c Mean or median of the three neighbours** (`loo_median_test.py`; the frozen secondary re-built, max difference
0.0000 mm). rms mm on orgN / orgF:

| rows | weighted mean | median of three | mean after dropping a neighbour whose own leave-one-out residual exceeds 20 mm |
|---|---|---|---|
| all | 8.9 / 8.9 | 9.4 / 9.4 | 8.8 / 8.8 |
| hour 22, HALF among the neighbours | 12.6 / 14.3 | 7.6 / 11.0 | 5.6 / 9.7 |
| hours 2-6, ONAB among the neighbours | 9.5 / 9.5 | 7.9 / 7.9 | 10.4 / 10.5 |
| hour 22, HALF left out | 58.8 / 58.3 | 61.0 / 59.9 | 60.4 / 60.0 |

The gap between rms 8.9 and robust 7.4 is mostly the left-out station's own error, which no neighbour combination
removes and which a user does not carry. The neighbour test is best over all rows on both beds; the median is best at
ONAB.

**X.d First user starts** (`user_start_zwd.py`, truth of record; ten 1 to 3 h starts of MCSO, TDLS and P381 replaying
`_rap_orgN_n316_24`; the R0 row not yet run). Declared before reading: the prior can gain only where the user's state
and the network's prediction differ by more than 8 mm.

| minute | 5 | 10 | 20 | 30 | 45 | 60 | 90 | 120 |
|---|---|---|---|---|---|---|---|---|
| user minus truth, rms mm | 105 | 80 | 98 | 52 | 20 | 9.4 | 9.0 | 9.7 |
| user stated sd, median mm | 184 | 112 | 60 | 33 | 12 | 4.8 | 4.1 | 2.9 |
| prediction minus truth, rms mm | 4.5 | 4.9 | 4.6 | 4.9 | 4.0 | 4.4 | 3.3 | 4.5 |
| starts past the 8 mm gate | 10 of 10 | 9 of 10 | 8 of 10 | 7 of 10 | 7 of 10 | 3 of 4 | 2 of 4 | 1 of 4 |
| network the closer to truth, gated | 10 | 9 | 8 | 7 | 6 | 2 | 2 | 1 |

Up follows the user's wet delay error in minutes 5 to 45 (correlation -0.70, slope -2.6). The room for a gain is the
first 45 minutes; the build design for vetting is `DESIGN_user_zwd_prior.md` (a seed row first, an error-state stream
only on data), nothing built.
