# RIW: the regional ionosphere on the wire (what the wire must carry to reproduce RL0)

**STATUS**

- **id:** RIW
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-05 at the managing session's order after row RL0, as a design reading with
  offline arithmetic only (no build, no engine run, no download). Row RL0 (the Oregon base AK0 plus the plane ionosphere
  with the same-epoch sigma, the error state and the pivot anchor) reads the network's ionosphere from the network
  run's log folder; a real-time user has only the wire. The card reads what the log path takes from the network
  (section 1), compares two wire forms on the orgG logs of 2026 days 316 and 318 at the seven Oregon users (section 2),
  names what the product legend, the emit seam and the reader would need (section 3), states the events at both edges
  (section 4) and recommends (section 5). It builds on card [NIW](NIW-NETWORK-IONOSPHERE-ON-THE-WIRE.md), whose option A
  (the `K` and `L` records, `network.emit_link_iono` and `network.closed_loop.iono_source`) is built and on
  `int/2026-12-01`.
- **dates:** 2026-12-05 (pre-registered, read and computed); 2026-12-06 (the reader's code to 39d3899 checked: the reading stands).
- **knobs / posture:** none armed, none built. Read: RL0's keys (`network.closed_loop.iono_file`, `iono_file_logs`,
  `iono_file_combine` plane, `iono_file_sigma_form` epoch, `iono_file_stations` (45 orgG stations),
  `iono_file_error_state`, `iono_file_pivot_anchor`) and card NIW's two keys.
- **code read:** `int/2026-12-01` at 9ceea02 (merge round 14; engine m1205r14 built at 4dfd79b). The reader's files
  (`realtime/NetworkIono*`, `products/NetworkProductIO.cpp`, `network/emit/LinkIono.cpp`,
  `realtime/RealTimeEngineInit.cpp`) are unchanged from dbf5a29, where RL0's engine m1205r13 was built. File and line
  references below are to 9ceea02.
- **run dirs (read only):** network `D:/GnssProcessorSupport/runs_orgn/_rap_orgG_n{316,318}_24`; users
  `D:/GnssProcessorSupport/runs_orgn/_rap_oiRL0_<day>_<hh>_<site>` (98 starts: day 316 318; hh 03 06 09 12 15 18 21;
  site mcso tdls cond ukia cabl oakr p381). Scripts and outputs: `D:/GnssProcessorSupport/gates/orgn_iono_user/`
  (`wire_forms.py` with `wire_forms.txt` and `wire_forms_rows.csv`; `wire_forms_ref.py` with `wire_forms_ref.txt`).
- **source:** the managing session's order of 2026-12-05 (`local_e7e6ffa0`), item 3: "The user of RL0 reads the
  network's ionosphere from the network run's LOG FOLDER (`network.closed_loop.iono_file_logs`), not from the wire. A
  real-time user has only the wire. The card answers what the wire must carry so that a user reproduces RL0", parts a
  to e.

**Outcome.** Form (i), station values on the wire, reproduces RL0 exactly. The engine's plane, re-implemented from the four
network traces, equals RL0's applied value on all 120,594 rows, and card NIW's built `K` and `L` records carry the
traces' own text. Form (i) adds 12.1 KB per 30 s epoch to the Oregon wire's 2.0 KB (7.6 KB with usable links only;
about 1.6 KB binary at 0.1 mm, within 0.06 mm). Form (ii), regional coefficients, costs 1.2 KB, keeps the value
within 0.21 mm in its own frame, but moves the plane reference to the producer: re-referenced, 99 % within 16 mm, up to
85 mm. Recommended: form (i); RL0 through the wire needs no build, a live user one build.

> Results are appended TO THIS FILE, below the text, under dated headings.

## 1. What the log path reads today (part a)

### 1.1 Files, columns, stations, rate

- **Four traces of the network run, read whole once at initialization** (`NetworkIonoFile::read`,
  `src/core/realtime/NetworkIonoFile.cpp:100-199`, called from `RealTimeEngine::initNetworkIonoFile_`,
  `src/core/realtime/RealTimeEngineInit.cpp:324-376`):
  - `network_ring_fix.csv`: week, tow, station, sat, state. A row with state `held` or `decided` makes the link
    integer at that epoch (`:112-128`).
  - `network_chain_edges.csv`: week, tow, band, edge_sta, edge_sat, target_cyc. A row with a non-empty `target_cyc`
    pins one band; two bands pinned at the epoch make the link integer (`:130-148`).
  - `network_ionosphere.csv`: week, tow, station, sat, elevation_deg, iono_total_m (the slant delay on GPS L1 in
    metres, with the station's receiver and the satellite's geometry-free code-bias terms, card NIW section 1.1)
    (`:149-174`).
  - `network_stations.csv`: station, ecef_x, ecef_y, ecef_z (`:175-188`).
  On orgG these are 113, 50, 72 MB and 3 KB a day.
- **Stations.** Only the rows of `iono_file_stations` are kept (45 in RL0: every station of the orgG bed); a listed
  station with no row stops the run (`:189-197`).
- **Rate.** Every network epoch (30 s, 2,880 a day). The user's epoch takes the network epoch within 0.5 s
  (`NetworkIonoFile::epochAt`, `:210-215`); without one, every correction of the epoch is missing.
- **The user's own position** for the plane is the configured truth position `closed_loop.station.position_ecef`, from
  which the stations' east and north offsets in km are formed once (`RealTimeEngineInit.cpp:376`; `ionoFileOffsets`,
  `src/core/realtime/NetworkIonoConstraint.cpp:206-218`: the tangent frame at the user, geocentric latitude).

### 1.2 The plane per satellite and epoch (`planeSameEpoch`, `src/core/realtime/NetworkIonoSameEpoch.cpp:54-192`)

1. **Sites.** Each listed receiver belongs to the first listed receiver within 1 km (`kIonoSiteRadiusKm`, `:59-72`).
   The 45 orgG stations are 45 sites.
2. **Usable link.** Integer at the epoch and at or above `iono_file_min_elev_deg` (30 degrees) at the station
   (`:73-75`).
3. **Plane reference.** Among the user's offered satellites of the constellation, the one usable at the most
   receivers; ties go to the highest elevation at the user (`:76-87`). Under the error state the reference is held
   while it is offered and usable at 6 sites or more (`:88-97`).
4. **Per other satellite s.** The sites where s and the reference r are both usable; y = the site mean of
   I_s - I_r; an unweighted plane a + b E + c N on the sites' offsets; the value is a (the user is the origin)
   (`:99-167`). It needs `kIonoMinSites` = 6 sites, a non-zero residual scale and the user inside the sites' hull
   (`ionoInsideHull`, `:270-279`); otherwise the cause is `few sites`, `reference not integer` (s alone has 6 sites),
   `too few` or `outside hull`.
5. **The reference itself** is valid with value 0 and sigma 0 when any other satellite is valid (`:170-191`): its
   error is common to every correction and cancels in the rows.

### 1.3 The stated sigma, epoch form (`fillScale`, `:45-52`)

scale = s sqrt(1 + h_u), with s^2 = RSS / nu, nu = n - 3 and h_u = ((A^T A)^-1)_00 (the user at the origin, `:147`);
sigma = scale sqrt(nu / (nu - 2)); the innovation test's critical value is t(nu) at alpha 1e-3
(`kIonoEpochAlpha`, `include/realtime/NetworkIonoSameEpoch.hpp:59`). The epoch form reads no sigma table.

### 1.4 What the error state needs from the product (`realtime/NetworkIonoRowError`)

- **The plane residual of every site, per satellite and reference, at every epoch.** The correlation time tau is
  estimated per constellation from the series keyed (site, satellite, reference) at a 600 s lag over the last 3600 s,
  with at least 200 pairs (`IonoCorrelationTime::add`, `src/core/realtime/NetworkIonoRowError.cpp:27-66`).
- **The preceding hour.** At the user's first epoch tau is primed from the file's preceding hour
  (`primeRowError`, `NetworkIonoConstraint.cpp:797-812`), which walks the file's epochs with every satellite the
  network sees, at its mean network elevation (`walkFileResiduals_`, `:768-795`): a computation over network values
  only, apart from the user's frame and hull.
- **Each satellite's site set and the plane reference.** A pass is carried across a change of the plane reference only
  when the satellite's site set equals its own last one and the new reference's (`NetworkIonoRowError.cpp:89-111`).
- The pass's s-bar is the correction's sigma (section 1.3).

### 1.5 What the pivot anchor needs (`NetworkIonoConstraint.cpp:569-582`, `anchorPivot_` `:639-765`)

Only the user's own states: each correction minus the user's slant state, the state covariance and the user's own
between-satellite pivot. From the network it needs nothing beyond the corrections and their sigmas.

### 1.6 Summary: what reaches RL0's user from the network, per epoch

| quantity | log path | used by |
|---|---|---|
| slant I per (station, satellite), metres on L1 | `network_ionosphere.csv` `iono_total_m` | plane value, residuals |
| elevation at the station | `network_ionosphere.csv` `elevation_deg` | the 30 degree cut, the reference's tie (priming) |
| integer flag per (station, satellite) | `network_ring_fix.csv` state, `network_chain_edges.csv` pins | usable |
| station positions | `network_stations.csv` | offsets, sites, hull |
| the preceding hour of all the above | the same files | tau's priming |

## 2. Two wire forms on the orgG logs (part b)

### 2.1 Method and the check (`wire_forms.py`)

The script rebuilds, from the four orgG traces of each day, the value RL0's user applies for every satellite and epoch
of the 98 starts, and compares the forms against it:

- **E, the engine's plane re-implemented** (section 1.2), with the plane reference read from RL0's own trace
  (`iono_file_trace.csv`, column `plane_ref`), so the held reference needs no emulation. **E equals RL0 on all 120,594
  rows** (valid corrections other than the plane reference, 84 starts): the value within the trace's 5 decimals of
  `corr_m` and the scale within 6 decimals of `scale_m`, 0 rows not formed. The 14 CABL starts have no valid row
  (section 2.4).
- **(i) station values:** the user fits E from links on the wire. Card NIW's `L` records carry the trace's own text
  (elevation 2 decimals, slant 6 decimals), so the user's doubles are the trace's and (i) equals E exactly; NIW showed
  the same end to end on WTZZ00DEU (wire-fed user byte-identical to the trace-fed user in the plane form with the
  same-epoch sigma and the error state). Also computed with the slant rounded to 0.1 mm and to 1 mm (binary records).
- **(ii) regional coefficients:** the producer fits each satellite's plane in one tangent frame at the centroid of
  the 45 stations; the user evaluates it at its own coordinates in that frame.
  - (ii-q): against the user's reference q (isolates the frame);
  - (ii-p): against the producer's own reference p, the satellite usable at the most sites of the network epoch (ties:
    the highest mean network elevation), not held; the user re-references, value = P_s(u) - P_q(u) with P_p = 0.
    Its sigma for s comes from the (s - p) fit with the user's leverage from the sent (A^T A)^-1.

### 2.2 Values against RL0 at the seven users

|value - RL0| in mm, 120,594 rows (CABL none):

| form | median | 95 % | max | 95 % at user elevation 30-45 / 45-60 / 60-90 degrees |
|---|---|---|---|---|
| (i), the trace's text (built) | 0 | 0 | 0 | 0 / 0 / 0 |
| (i), slant at 0.1 mm | 0.006 | 0.018 | 0.06 | 0.019 / 0.018 / 0.018 |
| (i), slant at 1 mm | 0.062 | 0.182 | 0.75 | 0.188 / 0.178 / 0.180 |
| (ii-q), regional frame, user's reference | 0.006 | 0.049 | 0.21 | 0.061 / 0.038 / 0.040 |
| (ii-p), regional frame, producer's reference | 0.011 | 2.27 | 85.3 | 5.5 / 1.08 / 0.91 |

- Per user the rows are about 20,000 each; the 95 % of (ii-p) runs from 1.76 mm (P381) to 2.88 mm (MCSO), of (ii-q)
  from 0.024 mm (MCSO) to 0.075 mm (P381) (`wire_forms.txt`).
- **The frame costs nothing** (ii-q: under 0.21 mm). **The reference is what (ii) cannot reproduce.** RL0's plane
  reference equals the producer's at 34.6 % of the rows; where it differs, the re-referenced value moves by a median
  of 0.025 mm, 95 % 3.7 mm, 99 % 16.3 mm. The re-referenced plane is fitted on other site sets (the sites where s and
  p are both usable, and q and p, against the sites where s and q are), and the field is not a plane over the region.
  The largest moves are at user elevations near 30 degrees with 19 to 30 sites (G08 on day 316 at 18 UTC: 85 mm at
  COND).
- Against RL0's stated sigma, |(ii-p) - RL0| / sigma has median 0.0005, 99 % 0.51, max 4.77; 382 rows (0.32 %) exceed
  1 sigma.
- The (ii-p) sigma over RL0's sigma: median 1.000, 5 % 0.52, 95 % 1.48 (101,920 rows): the same scale on average, a
  different value per row.
- **A held producer reference** (the user's rule moved to the producer, `wire_forms_ref.py`) changes 10 times a day on
  each day (unheld: 137 and 205), and equals RL0's plane reference at 43 to 54 % of the users' epochs (unheld: 33 to
  40 %). RL0's user changes its held reference once per 3 h start. A user whose reference started at its own first
  epoch and a producer whose reference started at midnight hold different satellites most of the time, so (ii)
  reproduces RL0 only when the user adopts the producer's reference, which is a new posture with values of the size
  above, not RL0.
- **The error state's tau from the producer:** tau formed by IonoCorrelationTime's rule on the producer's own plane
  residuals (all satellites with a plane, reference p) over RL0's tau at the same epochs: median 0.975, 5 % 0.69, 95 %
  1.37 (medians 1,088 against 1,084 s). A producer-sent tau is usable; it is not RL0's tau.

### 2.3 Counts and bytes per epoch (30 s; median and maximum over the 2,880 epochs of each day)

| | day 316 | day 318 | values per epoch |
|---|---|---|---|
| today's wire (`_rap_orgG_n<day>_24/products.txt`) | 1,992 B | 1,990 B | C 8.6, B 25.7, P 17.1, U 7.6 records |
| (i) `L` records, every link (as built) | 12,063 / 15,452 B | 12,071 / 15,423 B | 359 links (max 465) x elevation, slant, flag |
| (i) `L` records, usable links only (integer, at or above 30 degrees) | 7,570 / 11,894 B | 7,535 / 10,562 B | 224 links (max 356) |
| (i) binary, usable links, about 7 B a link (NIW section 2) | about 1.6 KB | about 1.6 KB | the same |
| (i) `K` records, once and at each re-broadcast | 2,385 B | 2,385 B | 45 stations |
| (ii) `Y` records, shortest round-trip decimal | 1,203 / 1,730 B | 997 / 1,714 B | 5 planes (max 7) x 12 numbers and a mask |
| (ii) with `Z` residual records | + 6,717 / 11,598 B | + 6,701 / 10,122 B | one per site of each plane |

- Form (i) as built adds about 6 times today's Oregon wire (0.40 KB/s at 30 s, text); sending only usable links
  saves 37 %; a binary record at 0.1 mm costs under 0.06 mm (section 2.2).
- Form (ii) is 6 to 10 times smaller than (i) in text, but only without residuals. With them (the user's own tau, the
  local term of row R4, `network.closed_loop.iono_file_local`, parked) it is as large as (i) with usable links.

### 2.4 Edge cases

- **A satellite at too few stations.** Both forms need 6 sites: a satellite seen by fewer than three stations never has
  a value in either. In RL0's traces at the six in-hull users, `few sites` is 35 % of the offered satellite-epochs
  (low satellites: user elevation median 19.9 degrees, 90 % below 27.4) and `reference not integer` 0.06 %; those
  satellites run on the user's own slant states without a row. In (ii) the producer sends no `Y`.
- **A station drops out.** Both forms refit on the remaining sites, so the value moves the same way in both: with the
  user's nearest station removed, median 0.47 mm, 95 % 2.6 mm, max 46 mm at the six users (2.2 to 3.2 mm by elevation
  band, largest at 30 to 45 degrees); 444 of 120,594 rows (0.37 %) are lost to fewer than 6 sites or the hull. The
  difference between the forms is the event: in (i) the user sees the station's rows stop; in (ii) only the site mask
  of each `Y` (or the generation) tells the user, and the error state needs it (section 1.4).
- **CABL, outside the hull.** No valid row in any of the 14 starts in RL0 (outside hull 22,682, few sites 19,828,
  reference not integer 24 satellite-epochs), so RL0 equals AK0 there. Form (i) refuses the same way from the `K`
  positions. Form (ii) needs the member sites (the mask over the `K` list) for the same refusal; a regional plane
  evaluated outside the hull is an extrapolation the code refuses today.
- In-hull users also meet `outside hull` for single satellites (6 to 7 % of their satellite-epochs): a satellite
  whose usable sites lie on one side of the user. Both forms refuse it the same way.

## 3. Product legend, emit seam and the user's reader (part c; fields named, no code)

### 3.1 Form (i), station values: built for the replay, three pieces short of a live user

Built by card NIW (on `int/2026-12-01`): the records `K,station,ecef_x_m,ecef_y_m,ecef_z_m` (once, in the first
emitted epoch's block) and `L,station,sat,elevation_deg,iono_total_m,integer` (per epoch), the `S` token `liono=1`
and their legend lines (`src/core/products/NetworkProductIO.cpp:660-669, 747-748`); the producer seam
`networkEmitLinkIono` (`src/core/network/emit/LinkIono.cpp:56`, called at
`src/core/network/driver/ApplicationNetworkEpoch.cpp:540`) with the integer predicate computed at emit; the user's
builder `networkIonoFileFromProducts` (`src/core/realtime/NetworkIonoWire.cpp`), which fills the same table as the
trace reader. The plane, the sigma, the error state and the anchor are untouched. Missing for a live user:

1. **The live hook.** `initNetworkIonoFile_` throws when the source is `wire` and no records reached the consumer:
   only the replay passes them (`RealTimeEngineInit.cpp:333-336`; `ApplicationConsumerReplay.cpp:369-370`). A live
   user needs the table filled epoch by epoch from the product tail's completed epochs (`NetworkProductTail` already
   parses `K` and `L` into each epoch, `NetworkProductIO.cpp:284-298`): a name such as `NetworkIonoFile::addEpoch`,
   called from the real-time loop of `ApplicationRealtime`.
2. **The station list for a late joiner.** `K` is written once, in the first emitted epoch's block, so a tail that
   starts at the end of the file never sees it. Needed: `K` re-broadcast with the `S` contract's re-broadcast (or
   every N epochs), the reader keeping the last position per station.
3. **The error state's priming.** The priming reads the preceding hour (section 1.4). A live user that joins
   mid-stream has no hour of `L` records: it either reads the hour back from the stream's start (a file tail can), or
   receives the producer's tau (a per-constellation token, for example `tau=G:<s>` on a new epoch record), or starts
   without tau and withholds rows until tau forms (the behaviour card IOG section 6 repaired).

### 3.2 Form (ii), regional coefficients: new records and a producer-side fit

- **Records** (tags `T` and `Y` reserved by card NIW; a reader of today's build parses and skips them):
  - `T,region,origin_x,origin_y,origin_z,generation,ref:<const>:<sat>,tau:<const>:<s>` once per epoch: the region's
    tangent-frame origin, the producer's held plane reference per constellation, a generation number that steps at
    every change of reference or member set, and tau per constellation;
  - `Y,sat,reference,a,b,c,s,nu,n00,n01,n02,n11,n12,n22,mask` per satellite with a plane: the coefficients in the
    region's frame, the residual scale and nu, the six elements of (A^T A)^-1 (the user's leverage at its own
    coordinates), and the member sites as a bit mask over the `K` list (the hull test and the error state's site set);
  - optionally `Z,sat,station,residual` per site (the user's own tau and any local term: section 2.3 sizes it);
  - the `S` token `liono=2`, legend lines for `T`, `Y` (and `Z`).
- **Producer:** a seam after `networkEmitLinkIono` (name: `network/emit/RegionIono`) reading the same epoch facts
  (slant, elevation, integer predicate); its held reference and its tau series are run state (a `NetworkCarryState`
  member with its `net::kRunFields` row, per the producer's rules in `CLAUDE.md`), and the producer's own counters go
  in its run-end report.
- **User:** a reader (name: `realtime/NetworkIonoRegion`) that turns `Y` into the same `IonoFileCorrection` the plane
  produces (value, scale, nu, leverage, inside, sites), so that the event owner, the error state and the anchor stay
  untouched; the user's re-referencing rule when its reference is not the producer's (section 2.2).

## 4. Events (part d; standing invariant 7)

| event | decoupling edge at the user | re-coupling edge | counters today | counters to add |
|---|---|---|---|---|
| the regional values stop (no network epoch, or an epoch withheld) | every correction `missing`: active satellites released; error-state passes end as left | each satellite returns after `iono_file_return_ep` (4) passing epochs, as a new pass | `IonoFileCounters` releases by cause, `returns_validated`, `returns_failed`; `IonoRowErrorCounters` `ends_left`; producer: the link-iono `withheld` count (NIW) | wire: epochs whose `E` arrived without ionosphere records, kept apart from epochs not yet arrived (the `H` heartbeat's `withheld` says which) |
| a satellite's links lose the integer flag (slip, ring fix leaves held) | the satellite falls under 6 usable sites: `few sites` or `reference not integer`, released | returns when 6 sites hold again, after the 4 passing epochs, a new pass | the same release causes | none |
| a satellite's geometry-free datum re-anchors at the producer | card NIW section 5, measured: an `R` record, the discontinuity counters step, 22 of 23 `L` flags 0; the user releases the satellite | the row returns once 6 sites hold (16 min after the return in NIW's outage) as a new pass | NIW's run-end lines, `readmit_unrec`, `reset_disc` | none for (i); for (ii) the plane is withheld until its sites hold and the generation steps |
| the plane reference changes | the error-state passes that cannot be carried end (`ends_reference`, `frame_restarts`) | carried passes continue (`carried`) | `reference_changes`, `carried`, `ends_reference`, `ends_sites`, `frame_restarts` | for (ii): the producer's generation changes and how many users kept their own reference |
| a station leaves or returns | the plane's site set changes; a pass continues across a reference change only with equal site sets; no event otherwise (card NIW section 1.3) | rows resume with the flag 0 until the station's ring fix holds again; a returning station may carry a new receiver level, which the between-satellite form does not see | `ends_sites` (reference changes only) | per satellite, epochs whose site set changed; for (ii) the mask changes per `Y` |

The two edges of the first row are already wired and counted in file mode; on the wire the only addition is to tell
the user's "no records" apart from "no epoch yet", which the live tail's heartbeat allows.

## 5. Recommendation and cost (part e)

**Recommendation: form (i), station values (card NIW's `K` and `L` records).**

- It is the only form that reproduces RL0: the values are equal by construction, and the user keeps its own frame,
  reference, site sets, hull, residuals, tau and anchor (sections 1.2 to 1.5). Form (ii) moves the reference to the
  producer and cannot follow a user's held reference without re-referencing (99 % within 16 mm, up to 85 mm).
- It is built and on `int/2026-12-01`; engine m1205r14 carries both keys.
- Its bytes are modest at Oregon's size (12 KB per 30 s epoch as text, 7.6 KB with usable links only, about 1.6 KB
  binary at 0.1 mm). Form (ii) remains the later form for a large service (card NIW option B, 300 stations at 1 s),
  where its producer-side reference and tau would be a new posture graded by its own row.

**Cost.**

1. **RL0 through the wire, replay path: no build, four or more run steps.**
   - Two network runs of orgG with `network.emit_link_iono` true (days 316 and 318, 24 h, one slot each).
     Acceptance: `products.txt` minus its `K` and `L` records and the token equals the same engine's key-off file,
     every trace identical (NIW's test). These runs are on m1205r14; orgG ran on an earlier engine, so the user
     comparison is made within the new runs.
   - RL0's arms twice on those runs, `iono_source` file and wire (14 starts suffice: one per site and day; all 98 for
     the full row). Acceptance: `closed_loop_trace.csv`, `closed_loop_sat_trace.csv`, `iono_file_trace.csv`
     byte-identical, and the reader's run-end lines identical.
2. **A live user: one build, then one run pair.**
   - The live hook (`NetworkIonoFile::addEpoch` from the tail's completed epochs, called from `ApplicationRealtime`),
     `K` re-broadcast with the contract's re-broadcast, and a priming source for tau (the hour read back, or a
     producer-sent tau), each default off, with named Debug tests (a product file appended epoch by epoch through
     `NetworkProductTail`).
   - Acceptance: a tailed user equal to the replayed wire user on the same product file, and a late joiner's first
     row and tau counted.
3. **Form (ii)** is not proposed now: a producer seam, run state for the reference and tau, two records, a reader,
   and a row of its own against RL0.

## 2026-12-06: the reader's code on the integration branch since the reading

The card reads `int/2026-12-01` at 9ceea02. To 39d3899 (merge round 19) the files of section 1 changed in eight
commits, none of which changes what RL0's user takes from the network:

- 43212b0, 2298acb, a9e5f52: the ionosphere file and the product reader read in blocks and parse numbers with
  `std::from_chars` (optimization items C1 and C8, class 1: the same doubles, gated by their own identity tests).
- 429957e, ebee674: a third combination, `network.closed_loop.iono_file_combine` "nearest" with
  `iono_file_nearest_sites`, default unchanged; RL0 runs "plane".
- 47c8d99, 4d23f2e: the wet-delay seed's sigma rule (`network.closed_loop.zwd_prior_sigma_rule`, default "fixed"),
  outside the ionosphere path.
- 05df98b: one predicate for the phase-colour column (`network.closed_loop.user_colour_own_key_only`, default off).

The values, counts, bytes and recommendation of sections 2 to 5 stand. File and line references stay those of 9ceea02.
