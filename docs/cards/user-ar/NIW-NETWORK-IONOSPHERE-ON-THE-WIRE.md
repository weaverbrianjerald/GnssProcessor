# NIW: the network ionosphere on the wire (design reading)

**STATUS**

- **id:** NIW
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered 2026-12-03 at the managing session's order of 15:25, as a design reading for the roadmap
  step after L5, "the network ionosphere for the user". Today the user's ionosphere rows come from four trace files of
  a network run (card [IOF](IOF-USER-IONOSPHERE-FROM-NETWORK.md)'s reader, with card
  [IOS](IOS-NETWORK-IONOSPHERE-SAME-EPOCH-SIGMA.md)'s same-epoch sigma and card IOG's error state); a real-time user
  has no trace file. The card reads what exists (section 1), sizes three options for a real-time user (section 2),
  states what an ionosphere-weighted and an ionosphere-fixed user each need (section 3), proposes a first build that
  reproduces the trace-file user through the wire (section 4) and lists what the code does not settle (section 5).
  No build, no run.
- **dates:** 2026-12-03 (pre-registered and written).
- **knobs / posture:** none. Proposed keys (section 4), none built: `network.emit_link_iono` (producer, default
  false) and `network.closed_loop.iono_source` (user, default `file`).
- **code read:** commit 8bb0052 (the gps-user worker's branch on `int/2026-12-01`, which carries card IOG's step 2),
  checkout `D:/GnssProcessorSupport/worktrees/niw_read`. File and line references below are to that commit.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gl5ka_n146_6` (the GPS-only network run of 2026 day 146 whose
  products and traces the card's sizes are measured on).
- **source:** the managing session's order of 2026-12-03 15:25 (`local_b007c645`): "THE NETWORK IONOSPHERE ON THE
  WIRE. Today the user's ionosphere rows come from a trace file of the network run ... a real-time user has no trace
  file. Read the code and write" sections 1 to 5.

**Outcome.** The wire carries no ionosphere today. The producer's slant value per (station, satellite) is metres on
GPS L1 and contains that station's receiver GF code bias and the satellite's GF code bias less broadcast T_GD; a
between-satellite difference at one station removes the receiver term, and the user must apply the network's code
biases with it. Option A (per-station slant rows plus an integer flag) adds 15.2 KB to today's 10.2 KB per epoch at 55
stations; the proposed first build is option A as two new record kinds, read into the existing reader's index, accepted
when the WTZZ00DEU user fed from the wire equals the trace-fed user byte for byte.

> Results are appended TO THIS FILE, below the text, under dated headings.

## 1. What exists

### 1.1 The producer's slant ionosphere and its datum

- **Parameter.** One state per (station, satellite), kind `SlantIono` (`include/common/ParamRef.hpp:80`), slot
  `StationParams::iono`, a map from satellite to column (`include/network/state/StationParams.hpp:172`). Unit: metres
  of delay on GPS L1 (`kIonoReferenceBand`, `include/common/GnssIdentity.hpp:1111`); the partial is +alpha on code and
  -alpha on phase, alpha = (f_L1 / f)^2 (`src/core/measurement/ObservationEquation.cpp:187-201`).
- **Birth.** Seeded once per satellite at the station from the geometry-free code, when the code has a bias-file entry,
  otherwise 0 as a linearization point only (`src/core/measurement/Seeds.cpp:124-160`,
  `src/core/network/assembly/LocalBirth.cpp:106-117`). The reference files run without a bias file; on
  `_rap_gl5ka_n146_6` the seed `x_lin_m` is 0 on all 329,404 rows of `network_ionosphere.csv`.
- **Not carried in the reference files.** `network.carry_iono_in_block` is false by default
  (`src/core/config/GnssConfigLoadNetwork.cpp:5462-5471`) and is absent from the run's configuration: the slant column
  is solved afresh every epoch around a fixed `x_lin`, and its continuity comes from the carried ambiguities
  (`src/core/network/carry/SlantIonoCarry.cpp:136-139`; the registry's route NotCarried,
  `src/core/network/assembly/ParamRegistry.cpp:208-212`). A link's slant is therefore as precise as its ambiguities:
  phase precision on a held or well-determined arc, code precision just after a refloat.
- **Satellite rank defect.** Shifting the slant at every station by beta^s is compensated by the satellite code
  biases (`include/config/NetworkConfigTypes.hpp:1381-1393`). Under `sat_gf_datum: broadcast_tgd` (the reference) one
  hard row per satellite pins the satellite GF code bias at c T_GD (BGD for E1/E5a)
  (`src/core/network/solve/Sbasis.cpp:1590-1640`); with `sat_gf_datum_time_linked` the row carries the previous solved
  value and re-asserts T_GD only at a first sighting or a return (`include/network/solve/Sbasis.hpp:830-834`).
- **Receiver rank defect.** One direction per (receiver, constellation) (`include/config/GnssConfigTypes.hpp:197-202`),
  held by `rx_code_bias_datum`: a loose DCB prior N(0, 10 m) re-folded each epoch
  (`src/core/network/carry/RxCodeBiasCarry.cpp:380-413`).
- **What a published slant contains.** The banner quotes the S-system result "the estimable ionosphere absorbs the
  true value (their Table 8: iota~ = iota + d_{r,GF} - d^s_{GF})" (`include/config/NetworkConfigTypes.hpp:1342-1344`),
  and the setup log requires the emitted ionosphere and biases to be applied as a pair
  (`src/core/network/driver/ApplicationNetworkSetup.cpp:677-684`). Written in this code's sign convention
  (`kSatBiasSign = +1`, `include/measurement/ObservationEquation.hpp:93`), the value is the L1 slant delay plus the
  satellite's GF code bias less c T_GD plus the station's own receiver DCB scaled by 1 / (1 - mu_2). This form is a
  derivation from the code, not a statement in it.
- **What a user differences.** Between satellites at one station: the receiver term goes. Between stations for one
  satellite: the satellite term goes. A user that applies the network's code biases carries the same satellite term in
  its own slant states, so between-satellite rows built from the network's slant values are consistent with its own
  states. The reader applies between-satellite differences only (`include/realtime/NetworkIonoConstraint.hpp:17-19`).
- **Trace.** `network_ionosphere.csv` (`network.trace_ionosphere`, `src/core/network/diag/RunTraces.cpp:42,126-136`;
  writer `ionoRows`, `src/core/network/diag/IonoDiag.cpp:104-139`): week, tow, station, sat, `iono_m` (the correction
  `x_r`, 4 decimals), elevation, azimuth, `x_lin_m`, `iono_total_m` (= `x_lin` + `x_r`, 6 decimals). No per-row sigma.
  Rows only for stations in the epoch's solve with the column in the block.
- **Slips, re-hosts, datum.** A slip never re-seeds the slant (birth skips existing states, `LocalBirth.cpp:106`); it
  refloats the ambiguity, which the slant then follows. A cold station entry drops the in-block iono carries
  (`src/core/network/solve/StationEntry.cpp:169-174`), inert with the carry off. A satellite GF re-anchor is counted
  (`n_sat_gf_reanchored`).
- **No producer-side planes, grids or tiles.** The spherical-harmonic VTEC code survives, off in the reference files
  (`network.estimate_iono_sh` false), and the SH and GIM ionosphere level are retired network rules (`CLAUDE.md`,
  "Retired network rules"). The only plane fit is the user's.

### 1.2 The wire today

- **Format.** One text file per run, `products.txt` (writer `src/core/products/NetworkProductIO.cpp:463-473`, built at
  `src/core/network/emit/SolPrep.cpp:1207`): an `S` contract line after a `# gnss_network_product v2` banner, a `#`
  legend declaring every tag (`NetworkProductIO.cpp:670-697`, enforced by the unit case
  `HeaderLegendDeclaresEveryEmittedField`), then per epoch an `E` line and its records `C` (clock), `B` (code bias),
  `P` (phase bias with integer flags), `U` (URA), `R`, `G`, `I`, `H` (heartbeat), `N` (signal roster); also `D`, `M`,
  `W` in use. Values are written as the shortest decimal that reads back to the same double
  (`include/products/NetworkProductIO.hpp:125-128`).
- **No ionosphere, no station list.** The `S` tokens `gfpin=` and `sat_gf_datum=` describe the ionosphere's frame,
  never a value (`NetworkProductIO.hpp:354-356`). The one slant channel, `SsrSlantIono` (L1 metres, sigma), is filled
  in-process only, from the SH field, and is documented as not part of the on-disk stream
  (`include/rtcm/RtcmTypes.hpp:355-373`; `src/core/network/emit/EmitStore.cpp:840`).
- **Size.** `_rap_gl5ka_n146_6/products.txt`: 7,349,527 bytes for 720 epochs at 30 s, GPS only, 55 stations: about
  10.2 KB per epoch (C 32 lines, U 31, B 136, P 106 per epoch; about 320 bytes per satellite).
- **Extension rules.** A new field is a `key=value` token written only when its producer key is on, so a key-off
  stream is byte-identical. Unknown tokens are skipped. An unknown record tag sets the parse result not-ok and parsing
  continues (`NetworkProductIO.cpp:424-425`): a warning in the replay, but the live tail's sticky `healthy()` turns
  false (the caveat recorded for `H`, `NetworkProductIO.hpp:117-120`). So a new record kind needs readers of the new
  build before a live stream carries it.
- **RTCM.** Decode only: no encoder (`include/products/NetworkProductEmitter.hpp:49`); message 1264 (SSR VTEC) and the
  IGS-SSR VTEC message are rejected as unsupported (`src/core/rtcm/RtcmSsrDecoder.cpp:68-90,440-442,491,505`).

### 1.3 What the reader computes at the user

- **Inputs** (`src/core/realtime/NetworkIonoFile.cpp:100-199`), whole files loaded once at initialization
  (`RealTimeEngineInit.cpp:304-307`), only the configured stations kept:
  - `network_ionosphere.csv`: week, tow, station, sat, `elevation_deg`, `iono_total_m`;
  - `network_ring_fix.csv`: a link with state `held` or `decided` at the epoch is integer;
  - `network_chain_edges.csv`: a link with two bands pinned (`target_cyc` non-empty) at the epoch is integer;
  - `network_stations.csv`: station ECEF positions.
  Index: epoch key round(10 (week 604800 + tow)), then station, then satellite; one L1 value per link, no signal
  index; epoch match within 0.5 s. The user's own position comes from the configuration
  (`closed_loop.station.position_ecef`), from which the stations' east and north offsets in km are formed once.
- **Pair form** (two stations A, B): links at or above the network-side elevation cut and integer; d_s = I_A - I_B,
  m = median(d) over at least 3 satellites; a satellite with |d_s - m| over the bound is refused; the correction is
  (I_A + I_B + m) / 2 (`NetworkIonoConstraint.cpp:39-72`). Its same-epoch sigma pools aligned d values over 300 s
  (`NetworkIonoSameEpoch.cpp:190-261`).
- **Plane form** (every configured station, at least 4; 6 sites for the same-epoch sigma): a reference satellite r
  (usable at the most receivers), per satellite y = I_s - I_r at each station, fitted unweighted as a + b E + c N on the
  stations' offsets from the user; the user's correction is a (`NetworkIonoConstraint.cpp:104-165`). Same-epoch sigma:
  stations within 1 km merged into a site, nu = n - 3, scale s sqrt(1 + h_u), no row when the user is outside the
  sites' hull (`NetworkIonoSameEpoch.cpp:62-187`).
- **Error state** (card IOG, key `iono_file_error_state`, needs plane and epoch sigma): `IOERR:<sat>` states, a
  first-order Gauss-Markov transition with q = s_bar^2 (1 - phi^2); tau estimated per constellation from the sites'
  plane residuals at a 600 s lag over the last 3600 s, at least 200 pairs (`NetworkIonoRowError.cpp:22-136`,
  constants `NetworkIonoRowError.hpp:46-55`).
- **Application.** Between-satellite rows x_s - x_r = c_s - c_r within a constellation, covariance
  sigma_s^2 I + sigma_r^2 11^T, through `applyPseudoObservation`, after the measurement update and the other
  pseudo-observations and before the integer search (`RealTimeEngineEstimate.cpp:312-386`, `RealTimeEngine.cpp:560-576`).
- **Events at the user.** A missing network epoch releases every satellite; a released satellite returns after
  `iono_file_return_ep` passing epochs; a satellite no longer offered is released and its error state pruned; an
  innovation failure resets the satellite's slant variance; a change of the plane's reference satellite ends every
  error-state pass. A station leaving the plane raises no event: the fit uses whatever stations remain.

## 2. What a real-time user needs: three options

Sizes are for GPS only (Galileo about doubles the link count). Measured basis on `_rap_gl5ka_n146_6`: 457.5 links per
epoch at 55 stations (8.3 per station); a link row in text (`L,<station>,<sat>,<elevation>,<iono_total_m>,<flag>`)
averages 33.3 bytes. For 300 stations at the same density: about 2,495 links per epoch. Binary sizes assume a 2-byte
station index, a 1-byte satellite, a 3-byte value at 0.1 mm, an elevation byte and a flag bit (about 7 bytes a link).

| | 55 stations, 30 s | 300 stations, 1 s |
|---|---|---|
| today's wire (no ionosphere) | 10.2 KB / epoch (0.34 KB/s) | not measured |
| A: link rows, text | +15.2 KB / epoch (+0.51 KB/s) | 83 KB / epoch = 83 KB/s (665 kbit/s) |
| A: link rows, binary | +3.2 KB / epoch | 17.5 KB/s (140 kbit/s) |
| A: station list (once, and on change) | 4.5 KB | about 24 KB |
| B: tile planes, text | about 1 KB per tile per epoch | about 1 KB per tile per second |
| B: tile planes, binary | about 0.2 KB per tile per epoch | about 0.2 KB per tile per second |
| C: per-user values | about 0.3 KB per user per epoch | about 0.3 KB per user per second |

### A. Per-station slant values on the wire; the user fits the plane

- **Content.** Per epoch, one row per (station, satellite) link: the slant `iono_total_m`, the elevation at the
  station, and the link's integer flag (the reader's predicate: ring fix held or decided, or two chain-pinned bands).
  Once (and on change): the station list with ECEF positions.
- **The user must know** the station positions (from the wire), its own approximate position (the code's plane uses
  the configured truth position; a real-time user would use its own solution, see section 5) and the hull of the
  sites, which it forms itself.
- **Sigma and correlation time** at the user, exactly as today: the same-epoch sigma from the plane's residuals, tau
  from the sites' plane residuals over the run. Nothing new at the producer beyond the emit.
- **Events (both edges).**
  - *Network slip on a link:* the link's slant falls to code precision with its refloated ambiguity; the ring fix
    leaves held, the integer flag goes to 0 and the reader drops the link (decoupling edge). The link re-couples when
    the flag returns; at the user the plane's composition changes, and a change of the plane's reference satellite
    restarts the error-state passes (existing behaviour).
  - *Station leaving:* its rows stop; the plane loses a site, may fall under 6 sites (no row) or shrink its hull past
    the user (no row). *Station returning or re-hosted cold:* rows resume with the flag at 0 until the ring fix holds
    again; its receiver level may have changed, which the between-satellite form does not see.
  - *Satellite GF re-anchor at the producer:* the satellite term steps in every station's slant and in the network's
    code bias together; whether the existing discontinuity marks (`E` datum_changed, `R`) cover it is open (section 5).
  - The wire needs no event record for A: presence and flag per epoch are the events, counted at the user.
- **Cost.** Bandwidth grows with stations times satellites; every user receives every station unless the stream is
  split by region.

### B. The producer fits per-satellite planes for tiles and sends coefficients with their sigma

- **Content.** A tile header (tile id, origin, reference satellite, member sites, a generation number, tau per
  constellation) and per (tile, satellite): a, b, c, the residual scale s, nu, and the six elements of (A^T A)^-1 so
  that the user can form its own leverage h_u = [1 E N] (A^T A)^-1 [1 E N]^T at its offset from the tile origin (the
  code today puts the origin at the user, so h_u is one element; a shared tile cannot). About 110 bytes text or 24
  bytes binary per set; a tile with about 9 satellites is about 1 KB text per epoch. Against A, a tile of n sites costs
  about n x 9 x 33 bytes of link rows (1.8 to 2.7 KB for 6 to 9 sites): B is 2 to 3 times smaller per tile, less when
  tiles overlap (A sends each station once).
- **The user must know** the tile's origin and hull (to know it is inside) and nothing about stations.
- **Sigma and correlation time** at the producer: s, nu and the leverage matrix give the user's prediction interval;
  tau is estimated by the producer and sent.
- **Events.** Any change of the tile's member sites or reference satellite bumps the generation; the user restarts
  the error-state pass at a new generation (the decoupling and re-coupling edge in one counter). A site's slip drops
  that site from the tile fit at the producer (flag 0, as in A), which also changes the generation.
- **Not in the code.** No producer-side tile, plane or region concept exists; the fit, its screen, the same-epoch sigma
  and tau would move from `realtime/` to the producer, with a tile layout to choose.

### C. What the code already half supports: per-user slant values in the store

- **Content.** Per user, per satellite: a slant value on L1 and its sigma, computed by the producer at the user's
  position (a two-way service: the user's position goes up, as for a virtual reference station). About 30 bytes per
  satellite, independent of network size.
- **Half built.** The store type `SsrSlantIono` (L1 metres, per-LOS sigma, time stamp), its push from the producer
  (`EmitStore.cpp:840`, today from the SH field) and its consumer, `applyNetworkIonoPrior`
  (`src/core/realtime/RealTimeEngineEstimate.cpp:225-295`): an undifferenced prior per satellite with a same-epoch
  freshness gate and a common-mode block per constellation. It is in-process only (no file or RTCM record).
- **Sigma and tau** at the producer, per user. A per-satellite pass counter on each value would carry the events.
- **Cost.** One plane fit per user and satellite per epoch at the producer, plus an upstream channel; the user's
  position must be good enough for the plane (metres suffice for a plane over hundreds of km).

## 3. The ionosphere-weighted user against the ionosphere-fixed user

Both apply between-satellite rows (the code has no hard constraint: "fixed" means a tight sigma), and both must apply
the network's code biases with them, because the satellite term of the slant is the network's satellite GF code bias
datum (the `S` token `sat_gf_datum`).

- **Ionosphere-fixed** (the pair form: a network station within about 1 km; card IOS measured the site pair's own
  noise at 2 to 6 mm, and card IOF's site pair met its bar once the search was opened): needs the slant values and
  integer flags of one or two co-located stations at the epoch. Under A that is about 18 rows (0.6 KB) per epoch;
  under B it is not served (a plane needs 6 sites); under C the producer sends the site's values with the tight sigma.
- **Ionosphere-weighted** (the plane: card IOS measured 3.8 cm robust sd inside the network and 5 to 7.6 cm outside the
  hull): needs at least 6 sites around the user with the user inside their hull, their positions (A) or a tile's
  coefficients and leverage (B), the per-satellite same-epoch sigma, and the correlation time for the error state.

## 4. A first build (proposal only)

The smallest emit and read that reproduces today's trace-file user through the wire: option A as two record kinds,
read into the reader's existing index, replay path only.

1. **Producer, key `network.emit_link_iono`** (default false; a ledger row, UNVALIDATED).
   - After the legend, one `K,station,ecef_x,ecef_y,ecef_z` record per station (the values `network_stations.csv`
     writes, at its precision).
   - Per epoch, after the epoch's records, one `L,station,sat,elevation_deg,iono_total_m,integer` record per link that
     `network_ionosphere.csv` writes, with the trace's own rounding (elevation 2 decimals, `iono_total_m` 6 decimals), so
     that the user reads the same doubles as from the trace. This departs from the wire's shortest-round-trip rule on
     purpose, for the acceptance below; the rule can return once the equality is shown.
   - `integer` is the reader's predicate computed at emit: the link's ring-fix state held or decided at this epoch, or
     two bands pinned by the chain at this epoch.
   - An `S` token `liono=1` and legend lines for `K` and `L`; with the key off, neither appears and `products.txt` is
     byte-identical.
   - Seams: a new `network/emit/LinkIono.{hpp,cpp}` called from `networkEmitStore`
     (`ApplicationNetworkEpoch.cpp:526`, after `networkRingFixDecide` at 512, so the epoch's ring-fix states exist);
     the row values from one function shared with `IonoDiag`'s `ionoRows` (which runs at 530), so that the trace and
     the wire cannot drift; the records written through `products/NetworkProductIO` with the legend extended.
2. **User, key `network.closed_loop.iono_source`** (`file` default, `wire`; a ledger row, UNVALIDATED).
   - `products/NetworkProductIO` parses `K` and `L` into the record.
   - A second builder of the reader's index, `NetworkIonoFile::fromProducts`, fills the same map (epoch key, station,
     satellite: elevation, `iono_total_m`, integer) and the station positions from the records the replay has already
     read. `realtime/NetworkIonoConstraint`, `NetworkIonoSameEpoch` and the row-error model are untouched.
   - Replay path only (`ApplicationConsumerReplay`, which reads the whole product file at start, as the trace reader
     reads whole traces at initialization). The live tail (`NetworkProductTail`) needs an incremental index: a second
     step.
3. **Acceptance.**
   - Producer: with the key on, `products.txt` minus its `K` and `L` records and the `liono=1` token equals the key-off
     file byte for byte, and every trace is byte-identical.
   - User: on WTZZ00DEU (the plane form with the same-epoch sigma and the error state, card IOG's arm; and the pair
     form), the user fed with `iono_source: wire` equals the user fed with `iono_source: file`:
     `closed_loop_trace.csv`, `closed_loop_sat_trace.csv`, `consumer_replay_hourly.csv` byte-identical and the reader's
     run-end counters identical.
   - Units: `K` and `L` written and read back; the legend case extended; `fromProducts` equal to the trace builder on a
     synthetic set; key off byte-identical.
   - Release only for the runs; a Debug build of the named tests before the commit.
4. **Live readers.** An older live tail meeting `L` turns unhealthy (section 1.2); the producer key is armed on a live
   stream only once every reader is of this build.

## 5. What the code does not settle

- Whether the existing discontinuity marks (`E` datum_changed, `R`) are raised at a satellite GF re-anchor, and what
  the user's slant states for that satellite then need (re-seed or release).
- Whether the chain's pinned bands per link are held in run state at emit time, or exist only inside the solve's chain
  frame (`src/core/network/solve/ChainFrame.cpp:870`); the emit-time integer predicate depends on it.
- Whether `x_lin` is non-zero in any posture the wire would serve (0 on every row of `_rap_gl5ka_n146_6`, which runs
  without a bias file).
- The producer's own sigma of a slant value: the trace has none, and the solve's covariance of the slant column is not
  written anywhere read here.
- The user's position for the plane in real time: the reader takes the configured truth position; the effect of using
  the user's own solution was not read.
- Whether the user's slip handling (`detectAndRepairSlips`) touches its slant states.
- Option B's tile count for a given service area, and the producer's cost for option C with many users.
- The wire precision after the equality test (6 decimals against shortest round trip), and the bandwidth a real-time
  channel allows.
- How a network at 1 s would form these values (the variable-rate work is open; the 300-station row assumes the
  link density of the 55-station run).
