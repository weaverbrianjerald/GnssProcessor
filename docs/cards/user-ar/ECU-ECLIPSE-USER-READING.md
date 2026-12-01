# ECU: the user side of keeping shadow satellites in the products (GPS-only, E26, 2026 days 144, 146, 147)

**STATUS**

- **id:** ECU
- **topic:** user-ar
- **status:** reference
- **summary:** A reading from runs on disk, ordered by the managing session on 2026-12-01 (04:55), of the user starts with
  the eclipse exclusion off (the GPS reference session's networks `_rap_ecl0_n14x` and starts
  `_rap_agu3_recl0lx_<day>_<site>`) against the E26 baseline (`_rap_agu3_re26c0lx_<day>_<site>`), plus six one-key user
  replays. The shadow satellites' products through the shadow are smooth and unmarked. The losses are gate decisions
  tipping on millimetre changes of the products (BADG, WUH2) or the user's own use of a satellite inside its shadow
  (ASCG day 147), which the user's own exclusion controls apart from the products; SCRZ gains 32 cm only when the user
  uses them.
- **dates in the text:** 2026-12-01
- **knobs / posture:** `processing.exclude_eclipsing_satellites` (read by the network for the products and by the user
  for its own observations); no new key.
- **code:** no code. Engine of the replays `gnss_processor_gps1201.exe` (sha256[:16] ecb9be576656119b), the engine of
  the eclipse-off starts.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_ecl0_n14x`, `_rap_e26c0_n14x`, `_rap_agu3_recl0l{x,f}_*`,
  `_rap_agu3_re26c0l{x,f}_*` (the reference session's), `_rap_gusr_eclux_<day>_<site>` (this card); scripts and outputs
  in `D:/GnssProcessorSupport/runs_gps/_user/ecl/`.
- **source:** the managing session (`local_b007c645`), 2026-12-01 04:55, questions 1 to 4 and the closing line.

**Outcome.** The user side gives no reason to keep shadow satellites out of the products. In the eclipse-off products
the five shadow satellites (G08, G10, G23, G27, G29) are smooth through the shadow (clock second difference at most
3.6 mm, as outside) and carry no mark. BADG day 146 loses its holds on a gate that tips by 0.001 cycle (same integers);
WUH2 day 146 is limited by a site bias and a stream event shared by both lineages. Where the user itself uses a satellite
inside its shadow the effect goes both ways: SCRZ gains 32 cm and ASCG day 144 holds, while ASCG day 147 loses 32 min to
10 cm. That choice is the user's own exclusion, separate from the products.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-01: the reading

**What differs between the arms.** Network `_rap_ecl0_n<day>` against `_rap_e26c0_n<day>` (which equals
`_rap_eclc_n<day>`): `processing.exclude_eclipsing_satellites` false. Fixing start `_rap_agu3_recl0lx_<day>_<site>`
against `_rap_agu3_re26c0lx_<day>_<site>`: the replayed products AND the user's own `processing.exclude_eclipsing_satellites`
(false). One-key replays `_rap_gusr_eclux_<day>_<site>`: the eclipse-off start with the user's exclusion back on
(products eclipse-off, user excludes), engine `gps1201`, every run exit 0.

**The products** (`q8_products.py`, `q8_products_out.txt`). The eclipse-off networks carry five more satellites during
their shadow spans: day 146 G29 01:11:30 to 01:43:30, G23 02:13:30 to 02:29:00, G10 03:11:30 to 03:37:30, G27 04:26:30 to
05:13:00, G08 05:21:00 to the end (days 144 and 147 alike, a few minutes apart). G10 and G27 are the near-zenith
satellites of SCRZ that the GPS-user report found withheld (they are the eclipse rule's). Inside the shadow their clock
second difference is at most 3.6 mm, the same as outside (p99 1.2 to 3.1 mm); no discontinuity counter steps and no R
line (one phase counter step of G08 on day 146 at 03:35:30 is before its shadow). The two networks part from the first
shadow epoch (01:06:30 to 01:23:00): common satellites' clocks differ by up to 33 to 45 mm about the epoch median (the
returning satellites the most), phase biases by up to 45 to 62 mm (G01), code biases by up to 75 mm (G29). A satellite
that re-enters after its shadow in the baseline comes back at another integer level (tens of metres apart from the
eclipse-off run), which a user meets as a new arc.

**Per start** (`q9_starts.py`, `q9_starts_out.txt`; refusals `q10_refusals.py`; the first decision difference is the
first epoch where `ar_gate` or `n_held` differ):

| start | exclusion on | eclipse off | user excludes on eclipse-off products | first decision difference; what makes it |
|---|---|---|---|---|
| ASCG 146 | 3.26 cm, held 33.3 %, t5 81.0 | 3.96 cm, 7.5 %, 47.5 | 2.14 cm, 2.1 %, 55.5 | 03:56:00; at 05:20 the baseline fixes 3 pairs (ratio 91, max frac 0.095); the eclipse-off user's set holds G27, in its shadow 04:26:30 to 05:13:00 and used through it: pair G27-G32 frac 0.290 refuses the set; 128 of the 166 eclipse-off refusals naming a shadow pair are at this start |
| BADG 146 | 3.98 cm, 49.6 %, t5 95.5 | 4.78 cm, 7.9 %, 95.5 | identical to eclipse off | 05:00:00; no shadow satellite in view; the same 5 narrow-lane integers and ratio (17.96 / 17.77), max pair fraction 0.150 against 0.151 on G09-G21 (bound 0.150): the gate tips; first hold 05:00:30 against 05:50:30 |
| WUH2 146 | 11.29 cm, 25.0 % | 15.04 cm, 25.0 % | identical to eclipse off | 05:16:30, after the stream event of 05:13:30 (question 4); the recovery differs (minutes 120 to 150: 53 against 78 cm) |
| ASCG 144 | 5.73 cm, 0 %, t5 82.5 | 3.17 cm, 86.7 %, 64.0 | 6.88 cm, 0 % | 03:58:30; the eclipse-off user keeps G10 through its shadow (03:13 to 03:46): at 04:16 its wide lane is held (sigma 0.0021 cycle), in the baseline G10's new arc after the shadow is float (0.116) and the search fails (ratio 1.73) |
| ASCG 147 | 4.76 cm, 75.4 %, t10 39.5 | 5.39 cm, 67.5 %, 71.5 | 4.61 cm, 76.2 %, 38.5 | 04:00:00; at 04:29:30 the baseline fixes 4 pairs (ratio 318) with G10's post-shadow arc held; the eclipse-off user's G10, used through its shadow (03:11 to 03:32), has a wide lane 0.084 cycle off and the ratio is 3.30 |
| SCRZ 146 | 37.29 cm, 0 % | 5.21 cm, 59.6 % | 35.22 cm, 0 % | the gain needs the user to use G10 and G27 itself (its near-zenith satellites) |

Refusals over the 51 eclipse-off starts (`q10_refusals_out.txt`): 166 pair-fraction refusals name a shadow satellite
(104 inside its shadow, 62 within 30 minutes after), at ASCG 146 (128), SCRZ 147 (35), ARHT 146 (2) and ASCG 147 (1);
of the accepted narrow-lane pairs with a shadow satellite inside its shadow 25 % sit above 0.10 cycle, against 13 % of
the other pairs.

**Question 1, satellite, pair, gate, parting epoch:** in the table. **Question 2:** a shadow satellite is in view and in
use at ASCG (G10, G27, G08) and SCRZ (G10, G27, G08), not at BADG and WUH2. Its products show no step, drift or mark
through and after the shadow; what trips the user is its own observation of the satellite inside the shadow: the fraction
of a pair with the shadow satellite (G27-G32 0.290 at ASCG 146) and a biased wide lane after the shadow (G10 at ASCG
147). Removing only the user's use of it (`_rap_gusr_eclux_147_ascg`) restores ASCG 147 to the baseline (t10 38.5
against 39.5 min). A receiver-dependent error of an eclipsing satellite (the yaw manoeuvre's wind-up and antenna offset,
which the network can absorb only where it is common to its stations) fits this; not shown.

**Question 3, a decision or an unusable product:**
- BADG 146 and WUH2 146: decisions tipping on a small change. The same integers, another outcome of the pair-fraction gate
  (BADG) and another recovery path after a shared event (WUH2); the user's own exclusion changes nothing there.
- ASCG 146: tipping as well (the hold share falls with either change: 33.3 to 7.5 % eclipse-off, 2.1 % with only the
  products changed, while the settled error is 2.14 to 3.96 cm), with the shadow pair G27-G32 refusing the set in the
  eclipse-off run.
- ASCG 147: the user's own use of the satellite inside its shadow, not the product.
- **The five flags of ASCG day 144** (pair G24-G32, hold check "narrow -1", `q11_ascg144.py`, `q11_ascg144_out.txt`):
  the held pair (-125, +34 cycles on L1C, L2W, 04:18:30 to 05:06) is most likely right. Both never-fixing users
  wander away from it by more than a cycle and back (eclipse-off float -125.7 to -126.6 to -125.37; baseline float
  -124.7 to -125.9 to -125.35) while their positions are 3 to 11 cm off the reference coordinate. The held user stays at
  0.8 to 4.4 cm. After the hold leaves, the fixing user's own float sits at -125.11, nearer the held integer. No truth
  integer exists on the field; the position against the reference coordinate is the evidence.

**Question 4, what limits WUH2 day 146 (11 to 15 cm in both):**
- Before 05:13 the fixing user holds 5 pairs yet sits 7 to 14 cm off (3 to 4 sigmas), with a vertical bias of -11.6 cm.
  GPS-only standard PPP, which reads no network product, shows the same bias (-11.7 cm up; GPS + Galileo PPP -1.2 cm;
  `runs_gps/_user/q5_bias_out.txt`). WUH2's code residuals are among the largest of the 17 (3.6 m at 10 to 15 degrees,
  `q5_resid_out.txt`): a receiver-side bias that GPS-only geometry does not dilute.
- At 05:13:30 the stream marks G06 discontinuous in clock and phase although its products move by less than 2 mm. The
  network cause is a station re-entry at CUSV00THA (`T0_gap reentry_relevel`, `T4_prior` refloat). The user resets G06,
  then its own releases refloat G25, G11, G09, G05 and G12 within three minutes. Every WUH2 user, fixing and never
  fixing, in both lineages, goes from 0.10 m to 0.6 and then 1.4 m. CIBG, which also tracks G06, does not jump; why the cascade
  happens at WUH2 alone is not determined.

**Closing line.** The user side gives no reason not to keep shadow satellites in the products. Their products are smooth
and unmarked; where users lose it is a gate tipping on millimetres (BADG, WUH2) or the user's own use of the satellite
inside its shadow (ASCG 147), which `processing.exclude_eclipsing_satellites` at the user decides apart from the products.
That user-side choice is mixed on these starts (SCRZ needs the satellites, ASCG 147 is better without them inside the
shadow) and is not settled here.
