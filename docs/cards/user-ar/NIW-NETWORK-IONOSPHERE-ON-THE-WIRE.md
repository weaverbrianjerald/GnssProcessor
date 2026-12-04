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
  2026-12-03 evening: the first build (option A through the replay path) is built and accepted on day 143. The
  product file with the key, minus its K and L records, equals the file without it. Every L record equals its trace
  row. The WTZZ00DEU user fed from the wire equals the trace-fed user byte for byte (pair and plane forms). The
  simulator's products with the key off equal the round engine's. A satellite GF re-anchor reaches the user as an event
  at both edges. 2026-12-04: the co-located ceiling of the fixed form on E26 (15 starts, existing keys): the WTZZ00DEU
  pair converges sooner on all five days (t10 -25.0, t5 -36.5 min median, hold share +29.6 points); ARHT00ATA from
  SCTB00ATA is harmed on all five days, its rows beyond the Wettzell sigma table; KOKB00USA from KOKV00USA is mixed.
  No held integer differs. WTZR00DEU alone with the table form keeps the WTZZ gain, within 3 mm of the pair; card
  IOF's opened search was not run (it does not map onto today's user without a build).
- **dates:** 2026-12-03 (pre-registered and written; the first build and its acceptance, evening); 2026-12-04 (the
  co-located ceiling, rule and results; the two arms at WTZZ).
- **knobs / posture:** none armed. Built 2026-12-03, default off and byte-identical off, ledger UNVALIDATED:
  `network.emit_link_iono` (producer) and `network.closed_loop.iono_source` (user, `file` or `wire`).
- **standing condition:** a live stream gets `network.emit_link_iono` only when every reader of that stream is of a
  build that knows the `K` and `L` records (an older live tail flags them as unknown and turns unhealthy).
- **code read:** commit 8bb0052 (the gps-user worker's branch on `int/2026-12-01`, which carries card IOG's step 2),
  checkout `D:/GnssProcessorSupport/worktrees/niw_read`. File and line references below are to that commit.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_gl5ka_n146_6` (the GPS-only network run of 2026 day 146 whose
  products and traces the card's sizes are measured on); the first build's acceptance: `_rap_niw_*` (same root),
  scripts `D:/GnssProcessorSupport/gates/niw/`.
- **code built:** branch `net/niw-wire-2026-12-03` (worktree `D:/GnssProcessorSupport/worktrees/niw_wire`): fa0de5f,
  f5c75a4 (with merges of `int/2026-12-01` at 7e8ad39 and of the gps-user worker's ea10891, and the merge fix bdb8ded);
  engine `gnss_processor_niw1.exe` (sha256[:16] eaa5df2cb7bd46de).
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

## 2026-12-03 (evening): the first build, option A through the replay path

**Order.** The managing session's GO of 15:56: option A (records `K` and `L`) behind `network.emit_link_iono`, the
user behind `network.closed_loop.iono_source`, replay path only, both keys off and byte-identical off; the hook on the
gps-user worker's committed engine; named Debug tests, one Release engine and the acceptance; two questions of
section 5 settled by test.

**Code.** Branch `net/niw-wire-2026-12-03`, worktree `D:/GnssProcessorSupport/worktrees/niw_wire`, from
`int/2026-12-01` at d52fcd3:
- fa0de5f, step 1:
  - the producer side: `products/NetworkProductIO` (the K and L records, the S token `liono=1`, the legend lines, the
    tags T and Y reserved) and `network/emit/LinkIono` (the epoch's facts and the seam `networkEmitLinkIono`, inside
    the ionosphere stage's timing bracket);
  - the integer flag noted in `networkRingFixDecideTrace` by the rule that writes the trace's state column, now one
    function;
  - the slant values from `IonoDiag`'s own computation;
  - the user's table builder `realtime/NetworkIonoWire`;
  - the two keys with ledger rows (UNVALIDATED) and a run-end line.
- Merges, then a merge fix:
  - 117ff34 merges `int/2026-12-01` at 7e8ad39 (the unity fix);
  - ad9c1be merges the gps-user worker's ea10891 (the shared engine);
  - bdb8ded is the merge fix: one call of `networkIonoLinkOf`. The unity fix renamed `linkOf`, and a new line of
    ea10891 still called it.
- f5c75a4, the hook: `RealTimeEngine::setNetworkIonoWireRecords` and the source switch in `initNetworkIonoFile_`,
  called by the replay driver.

**Tests and engine.**
- Named Debug tests, 8 files: 110 of 110 passed, after three test cases were corrected:
  - a token stripped in the wrong order;
  - the legend's v1 parity, which now leaves out the declarations only an armed contract writes;
  - a loader case first written on a PPP configuration, where the closed loop is not read.
- Engine `D:/GnssProcessorSupport/gates/exe/x64-Release/gnss_processor_niw1.exe`, sha256[:16] eaa5df2cb7bd46de.

**Runs.** 2026 day 143, folders `D:/GnssProcessorSupport/runs_gps/_rap_niw_*`, every run exit 0. Scripts and output:
`D:/GnssProcessorSupport/gates/niw/` (`make_niw.sh`, `make_niw2.sh`, `queue_niw.sh`, `grade_niw.py`, `grade_niw.txt`).
- `niw_n143_on`: the network run of `_rap_sfc_n143_6`, 5 h, with the key (363 s).
- `niw_n143_off`: the same without the key (360 s).
- `niw_n143_out`: `niw_n143_on` with G29 stripped at every network station from tow 531600 to 532200 (03:40 to
  03:50; a network-wide outage).
- `niw_s_off`: the simulator network of the round engine's run `_rap_m1202_s_post` (engine
  `gnss_processor_m1202_post.exe`), key off.
- WTZZ00DEU from 03:00 for 2 h, each fed from the traces (`file`) and from the product file (`wire`):
  - the pair form (WTZR00DEU and WTZS00DEU, same-epoch sigma; base `_rap_iope_143_wtzz`): `niw_pf` and `niw_pw` on
    `niw_n143_on`;
  - the plane form over nine sites with the same-epoch sigma and the error state (base `_rap_iowq_143_wtzz`):
    `niw_lonf` and `niw_lonw` on `niw_n143_on`, `niw_loutf` and `niw_loutw` on `niw_n143_out`.

**(1) Producer.**
- The key-on product file holds 13,392,751 bytes, against 4,267,891 without the key: 55 K and 273,838 L records,
  457 a 30 s epoch.
- With those records, the token and its two legend lines removed, it equals the key-off file byte for byte.
- All 38 CSV traces are identical except four wall-time columns (`ms` of network_datum_graph.csv, `loop_ms` and
  `ms_per_epoch` of network_run_summary.csv, `ms_per_epoch_window` of network_service_health.csv).
- Run end: 600 epochs, 214,887 of the 273,838 links with the integer flag (78.5 %): 163,287 from the ring fix,
  51,600 from two chain-pinned bands alone; no epoch dropped.

**(2) The wire against the traces, every station.**
- Each of the 273,838 L records carries the trace's own text of elevation and slant, and its integer flag equals
  the reader's rule over network_ring_fix.csv and network_chain_edges.csv: 0 differences of text, 0 of flag.
- Every trace link has its L record (no withheld epoch on this run).
- The chain's pinned bands therefore exist at emit time: they come from the epoch's chain record
  (`EpochEvents::PhaseDatum::chain`), built by the phase datum stage before the emit, and they give 51,600 flags the
  ring fix does not.

**(3) Users, file against wire.** Byte-identical in `closed_loop_trace.csv`, `closed_loop_sat_trace.csv`,
`consumer_replay_hourly.csv` and `iono_file_trace.csv`, with identical reader run-end lines, for:
- the pair form;
- the plane form with the error state;
- the plane form on the outage network.

The wire source's run-start line counts the same links and integer links as the trace reader: pair 9,562 links,
7,288 integer; plane 43,295 and 32,562.

**(4) Simulator, key off.** `niw_s_off`'s products equal the round engine's `_rap_m1202_s_post` byte for byte (sha256[:16]
03dfb2ca7f689dab, 1,489,463 bytes).

**(5) A satellite GF re-anchor reaches the user as an event at both edges** (G29, network-wide outage of 10 minutes).
- **At the network.** The run-end line counts 1 geometry-free datum row re-anchored at a satellite absent at the last
  kept epoch (`cb_time_link_reanchor`). For 21 epochs the wire carries no G29 record.
- **At the return epoch (tow 532230), on the wire:**
  - an `R` record for G29;
  - the clock discontinuity counter steps 0 to 1, the code counters 0 to 1, the phase counters 58 to 59;
  - the phase records drop the integer flag;
  - 22 of the 23 L records of G29 carry the integer flag 0.
  The re-anchor's own step on the code biases is 1.4 to 1.7 mm (C1C -2.9315275 to -2.9315417 m, C2W -4.8283000 to
  -4.8282833 m), far under the jump test's threshold. The mark therefore comes from the return, not from the step's
  size.
- **At the user (plane form, the wire and file sources identical):**
  - Decoupling edge: G29 is offered at 10 of the 30 epochs from tow 531500 to 532400, against 30 without the outage,
    and has no row while the network has no record. The user's store records `readmit_unrec` and `reset_disc` for G29
    (38 phase resets).
  - Re-coupling edge: G29's ionosphere row returns only once six or more sites hold its integers again, at tow 533190
    (16 minutes after the return; refused before as "few sites" 29 times and "outside hull" 12 times). It returns as
    a new error-state pass (`err_start` 2), with innovation 0.156 m against a bound of 1.208 m.
  - Without the outage, G29 stays active through tow 532230 (innovation 0.109 m, bound 0.625 m).

**What A's records keep for option B** (the producer's tile planes, the form for 300 stations at 1 s), so that B is
added without a second change of the readers:
- the `K` records name every station with its ECEF position, so a tile header can list its member sites by the same
  names and a user can check a tile's hull;
- the `L` records keep the elevation and the integer flag per link, the selection a producer-side fit must apply as
  the user's does;
- trailing `key=value` tokens on `K` and `L` are ignored by this reader, so a per-link sigma can be appended later;
- the tags `T` (tile header) and `Y` (tile plane) are reserved: a reader of this build parses them as known and
  skips them, so B's records do not turn a live tail of this build unhealthy. This build ignores an `S` token value
  other than `liono=1`, so B can declare itself with a new value.

**Standing condition** (not a note; also in the STATUS block): a live stream gets `network.emit_link_iono` only when
every reader of that stream is of a build that knows the `K` and `L` records. A live tail of an older build flags them
as unknown records, and its sticky `healthy()` turns false.

**Still open** (section 5, not settled by this build):
- the producer's own sigma of a slant value;
- the user's position for the plane in real time (the reader takes the configured truth position);
- whether the user's slip handling touches its slant states;
- option B's tile count and option C's producer cost;
- the wire precision once the equality is shown;
- a network at 1 s;
- the live tail: the wire source is fed by the replay path only, and an armed wire source with no records stops the
  user's initialization.

## 2026-12-04: the co-located ceiling of the fixed form on the E26 standard (rule, before the runs)

**Order.** The managing session's order of 00:42: one measurement with existing keys, no build. The co-located
ceiling of the ionosphere-fixed form on today's reference user, 15 starts. It is a reading for the author, not an
adoption and not the start of the roadmap's ionosphere step. This card owns the row because card IOS stands at 58 KB
against the 60 KB bar.

**Why this row.** Of the 17 held-out receivers, 14 have no network station within 500 km, and card IOG found no
measurable gain from stations 160 to 450 km away with an honest noise model. The ionosphere step's case on this network
therefore rests on the co-located form; this row measures its ceiling.

**Arms.**
- Names: `runs_gps/_rap_agu3_rpbi_<doy>_<site>`.
- Sites:
  - WTZZ00DEU: the pair WTZR00DEU and WTZS00DEU, 0.0 and 0.1 km.
  - ARHT00ATA: the single station SCTB00ATA, 3.1 km.
  - KOKB00USA: the single station KOKV00USA, 0.0 km.
- Days 143 to 147, cold from 03:00:00 for 3 h. Engine `gnss_processor_m1203r3.exe`.
- Each arm is `_rap_agu3_rpbx_<doy>_<site>/arm.json` with only the ionosphere keys of `network.closed_loop` set:
  - `iono_file` true, `iono_source` file;
  - `iono_file_logs` the day's E26 reference network `_rap_sfc_n<doy>_6/logs`, the network whose products the user
    already replays (no network re-run);
  - `iono_file_min_elev_deg` 30, `iono_file_test_k` 4, `iono_file_return_ep` 4 (loader defaults);
  - `iono_file_error_state` off.
- **Control:** `_rap_agu3_rpbr_<doy>_<site>`, the same engine. Its arm differs from agu3_rpbx's only in the name and in
  `files.enable_product_parse_cache`, which `rapid_arm.py` sets on every replay arm, the rpbi arms included. Over the 85
  starts its users equal agu3_rpbx's in every per-start reading of the rule (spread 0), so the control is used as it
  stands.

**The sigma form, with its reason.**
- **WTZZ** (pair): `iono_file_sigma_form` epoch. This is card IOS's same-epoch form: the sigma is formed in the run
  from the pair's own disagreement over 300 s, with no number from another day.
- **ARHT and KOKB** (single): the loader refuses the epoch form for a single station, so these take the table form.
  - The table is the WTZR00DEU minus WTZS00DEU agreement on the E26 networks, by card IOF section 4's method: integer
    links by the reader's rule, at or above 30 degrees, hours 3 to 6, the epoch median removed, a 4 robust sigma trim,
    made non-increasing.
  - Each day takes the table of the other four days. Edges 30, 40, 50, 60 degrees: 0.0036, 0.0022, 0.0021, 0.0019 m
    (0.0036, 0.0021, 0.0021, 0.0020 for day 145). Output in `gates/iono_ceiling/pair_table.txt`.
  - It is a site-pair agreement taken from Wettzell. ARHT's and KOKB's own receivers and sky may differ, and the
    innovation test (4 sigma) and the per-satellite events are the guard.

**What is carried across epochs with the error state off** (stated before the runs, from
`src/core/realtime/NetworkIonoConstraint.cpp` at int 9580e4b):
- The pair and single corrections themselves are formed afresh each epoch from that epoch's links.
- Carried: each satellite's release state and its return count (4 passing epochs); the same-epoch sigma's 300 s window
  of the pair's disagreement (WTZZ only); and, above all, the user's own slant states, which are carried by its filter.
- Each epoch's row is applied as a new independent observation. A slowly varying error of the network value is
  therefore applied again every 30 s and accumulates in the carried slant states, which card IOS section 8 met as a
  dawn error. This is the time-linked prior of standing invariant 1, and the user's slip response on these states is
  open (the inventory's item 1).

**Readings per start** (script `gates/iono_ceiling/grade_ceiling.py`, the definitions of card UTR's grader):
- minutes to 10 cm and to 5 cm;
- the first hold;
- the settled 3D (median from minute 60);
- the hold share after minute 60;
- wrong-looking holds (a hold with 3D above 20 cm for more than 5 minutes);
- held integers differing from the control, each judged by the 3D error of both runs at those epochs.

**Ionosphere rows per start:**
- satellite-epochs offered, valid and active, with the causes of the invalid ones and the release and return lines;
- every slip flag of the window (MW slip, TurboEdit, SSR phase-bias reset, single-satellite mark, three-carrier
  step), with that satellite's rows at the flag epoch and over the next 10 minutes.

A start with a slip flag is reported apart from the clean ones. ARHT is reported whatever it shows: the record says the
ionosphere is not that site's weakness, and it is the 3 km case.

**Harm** is named for a start that is worse than the control by more than the larger of the floor and the control's
paired spread, or that shows a wrong-looking hold the control does not have.
- The control's paired spread is the 95th percentile of |agu3_rpbr - agu3_rpbx| over 85 starts, measured 0 on every
  reading.
- The floors are card UTR's: 1 mm settled, 2 min for t10, t5 and the first hold, 1 point of hold share.

**No bar for adoption is written.** The row is a ceiling reading.

## 2026-12-04: the co-located ceiling, results

**Answer.** The ceiling depends on the site:
- **WTZZ00DEU (the pair):** the fixed form converges sooner on all five days, with no harm by the rule.
- **ARHT00ATA (single, 3.1 km):** harm on all five days, from rows whose disagreement exceeds the stated sigma.
- **KOKB00USA (single, 0.0 km):** harm by the rule on all five days, on readings that change sign between days. The
  settled 3D is worse on three days, with rows consistent with their sigma.

No held integer differs from the control on any start, and no wrong-looking hold appears in either run.

**Runs.**
- Folders: `runs_gps/_rap_agu3_rpbi_<doy>_{wtzz,arht,kokb}`. Every start exit 0, 20 to 43 s, engine
  `gnss_processor_m1203r3.exe`, priority 06.
- Arms: made by `gates/iono_ceiling/make_arms.py`. Each arm differs from `_rap_agu3_rpbr_*` only in the ionosphere keys
  and the output path. Every key is named with `--allow-unread`: the loader reads them through `cl.value` in
  `loadClosedLoopIonoFile`, which `rapid_arm.py`'s check cannot see.
- Grader output: `grade_ceiling.txt`; innovations: `innov_check.py` / `.txt`.

**Per site, medians over the five days, control / arm (paired median):**

| site | t10 min | t5 min | first hold min | settled mm | hold % after minute 60 |
|---|---|---|---|---|---|
| WTZZ | 46.0 / 21.0 (-25.0) | 76.5 / 40.0 (-36.5) | 89.0 / 64.0 (-25.0) | 26.1 / 17.1 (-9.0) | 65.8 / 95.8 (+29.6) |
| ARHT | 20.0 / 54.5 (+41.5) | 39.0 / 100.5 (+68.0) | 53.5 / 39.0 (-11.5) | 11.6 / 25.0 (+16.5) | 97.1 / 97.1 (0.0) |
| KOKB | 32.0 / 26.0 (-6.0) | 64.5 / 37.5 (-0.5) | 38.5 / 30.5 (-6.0) | 40.6 / 25.1 (+4.9) | 100.0 / 100.0 (0.0) |

**WTZZ, by day.**
- t10 is shorter by 12.0 to 29.0 min and t5 by 21.0 to 72.5 min.
- The hold share after minute 60 rises by 14.2 to 59.2 points, to 95.4 to 97.5 %.
- The settled 3D is better on four days and +0.2 mm on day 145. The first hold is later by 2.0 min on day 144, at the
  floor and not beyond it.
- The control at WTZZ is the weak case: it holds 38 to 83 % after minute 60. At ARHT and KOKB the control already
  holds 94 to 100 %, so the rows have no hold share to add there.

**ARHT, by day.**
- t5 is longer by 1.0 to 76.0 min, and the settled 3D worse by 6.3 to 34.0 mm.
- Day 147 holds nothing after minute 60 (0.0 % against 94.2 %).
- **The cause, in the run.** The rows from SCTB00ATA disagree with the user beyond the stated table: median |innovation|
  3.5 to 9.9 mm, 90th percentile 11.8 to 42.2 mm, rms of innovation over its test sigma 0.99 to 3.10 (one outlier on
  day 145 makes that day's rms meaningless), 5.3 to 29.2 % beyond 2 sigma.
- Each innovation release refloats the satellite: 5, 26, 5, 14 and 63 refloats on days 143 to 147, with 2, 12, 1, 4
  and 82 failed returns.
- **The table taken from Wettzell does not hold at the Antarctic site.** Whether the rest is the 3.1 km, the polar sky
  or the network's slant at SCTB00ATA (an edge station tracking L1C only) is not determined.

**KOKB, by day.**
- The rows are consistent with their sigma: rms of the innovation over its test sigma 0.29 to 0.42, at most 0.3 %
  beyond 2 sigma, no innovation release.
- The settled 3D changes by +11.6, +4.9, -3.8, -16.6 and +7.3 mm. The control's own settled 3D is 20 to 64 mm, the
  noisiest of the three sites.
- t5 changes by -0.5, -8.5, +9.5, +1.0 and -152.5 min. Day 146 is later to 10 cm by 27.0 min and loses 4.2 points of
  hold share.
- The harm marks therefore come with consistent rows, and the readings change sign between days. A cause is not
  determined.

**Standing invariant 1: slip flags and the rows.**
- Five starts have no slip flag: ARHT 144, KOKB 144, WTZZ 145 to 147.
- **The MW slips** never met an active row: WTZZ 143 G19 and 144 G28 at 03:00:30, ARHT 143 G08, 145 G16 and 147 G08
  (twice). Each fell on a satellite without a row: missing at the network receiver, below 30 degrees, or not integer.
- **The phase-bias resets met active rows.** These are the network's discontinuities, with the single-satellite mark;
  the row was not released by the user's reset and stayed active:
  - ARHT 143 G15 at 04:26:00 (innovation 14 mm against a bound of 787 mm);
  - ARHT 146 G08 at 03:35:30 (innovation -121 mm against a bound of 659 mm, -3 mm at the next epoch);
  - KOKB 143 G03 at 03:47:30.
- **A reset of the user's pivot satellite** moved the pivot: KOKB 143 and 146 G01, release of G04 as the new pivot and
  return of G01 within 1.5 min.
- ARHT 147 G17 (reset at 05:55:30) was released by its innovation 1.5 min later, with a refloat.
- No user slip released a row, because none fell on an active one. The response of item 1 of the inventory is therefore
  untested by this row.
- A 121 mm innovation passed its test at a reset because the bound carries the user's state variance (659 mm).

**What is carried with the error state off** (stated before the runs, confirmed in the run-end lines): the release
state and return counts, the same-epoch sigma's 300 s window at WTZZ, and the user's slant states, which take each
epoch's row as a new independent observation. Nothing in this row measures the accumulation directly. ARHT's innovations
beyond the table are the time-correlated case.

**What this row does not settle:**
- **The single form at WTZZ.** The pair and the single differ here also in the sigma form (same-epoch against table).
  The stated sigmas were of one size (medians 2.6 to 3.3 mm at WTZZ, 2.2 mm at KOKB, 3.6 mm at ARHT), but the single
  form at WTZZ (WTZR00DEU alone, table form) would separate the two.
- **ARHT with a sigma from its own site.** No second network receiver stands near ARHT, so a site table needs the
  user-side closure.

## 2026-12-04: two arms at WTZZ that close the ceiling (rule, before the runs)

**Order.** The managing session, after accepting the ceiling reading. No more runs at ARHT or KOKB. These two arms end
the ionosphere readings until the author chooses the step.

**What the WTZZ row says.** With the ionosphere known from a receiver at the same site, the float reaches 5 cm after
40 min (five-day median), and the first hold still comes at 64 min. The pace is then set by the user's own fixing rule,
not by the ionosphere: the 2026-12-02 finding (card IOS, card GL5U2) again.

**Arm a, `_rap_agu3_rpbj_<doy>_wtzz`** (days 143 to 147, 5 starts): WTZR00DEU alone with the table form, the form ARHT
and KOKB had.
- Keys: `iono_file_combine` single, `iono_file_stations` [WTZR00DEU], `iono_file_sigma_form` table.
- Table: the leave-one-day-out WTZR minus WTZS table of the ceiling row.
- Every other key as in rpbi; engine m1203r3, control agu3_rpbr, priority 06.
- Against rpbi it separates the pair from the single and the same-epoch sigma from the table. Against the control it
  says whether the single form is sound where the table belongs.
- Readings and harm rule: those of the ceiling row.

**Arm b, `agu3_rpbk`** (the pair plus card IOF's "search opened"): **not run, the mapping is not clean.** Card IOF's
search settings were three keys of `estimation.ambiguity_resolution`. Against today's reference user (the agu3_rpbx
arm), in `src/core/filter/AmbiguityResolver.cpp` at int 9580e4b:
- **`max_position_sigma_m` 0.20** (today 0.05). The gate stops a search while the float's 3D sigma is wide. Today's user
  arms `success_rate_replaces_sigma_gate`, under which a wide sigma passes on to the bootstrap success-rate test
  (lines 665 to 670). The gate is already open, and the key is inert.
- **`enable_partial_ar` true** (today false). When the full set fails, it searches a subset by backward elimination
  (lines 3042 to 3050). The subset is checked by `selectFixableSubset_` (lines 97 to 123) against the ratio threshold,
  the success rate and the fixed per-pair fraction bound `nl_max_per_pair_frac` only.
  - It is not checked against the pair tests today's user arms in the full-set path: `nl_pair_sigma_test`, the settle
    and common conditions and the small-call odds (lines 2971 to 3027). These tests protect against wrong fixes (card
    DFG).
  - A partial fix would therefore enter with fewer guards than a full one. Opening it is a change of the fixing rule,
    and the resolver needs a build to give the subset the same tests.
- **`min_epochs` 2** (today 10). The guard skips the first N calls (lines 551 to 557). This is the one key that maps
  cleanly, and alone it is not card IOF's "search opened".

The arm therefore waits for a build that gives the partial subset the full-set pair tests. That build is not ordered.

## 2026-12-04: the two arms at WTZZ, results

**Answer.** WTZR00DEU alone with the table form keeps WTZZ's gain against the control: the same time to 10 cm as the
pair, and on the other readings within a few minutes and millimetres of it. Against the pair it is level in time to
10 cm and +3.0 mm in the settled 3D (paired median). Its rows are consistent with the table: rms of the innovation over
its test sigma 0.37 to 0.58, at most 0.3 % beyond 2 sigma, no innovation release, no refloat.
- The single form and the table are therefore sound where the table belongs.
- ARHT's harm in the ceiling row came from the table taken to another site, not from the single form.
- The pair adds a few millimetres of settled 3D over the single station.

The arm b (search opened) was not run (the rule above).

**Runs.**
- Folders: `runs_gps/_rap_agu3_rpbj_<doy>_wtzz`, all exit 0, engine m1203r3, priority 06.
- Arms: `make_arms.py rpbj`. Each differs from rpbi only in the combine, the receivers and the sigma keys.
- Grader output: `grade_ceiling_agu3_rpbj_vs_agu3_rpbr.txt` and `_vs_agu3_rpbi.txt`.

**Five-day medians, control / rpbj (paired median against the control), and the paired median against rpbi:**

| reading | control / rpbj | against control | against rpbi |
|---|---|---|---|
| t10 min | 46.0 / 21.0 | -25.0 | 0.0 |
| t5 min | 76.5 / 48.0 | -39.5 | 0.0 |
| first hold min | 89.0 / 61.5 | -28.5 | -0.5 |
| settled mm | 26.1 / 15.7 | -4.2 | +3.0 |
| hold % after minute 60 | 65.8 / 97.5 | +33.3 | 0.0 |

**Against the control, by day.**
- t10 is shorter by 12.0 to 28.5 min and t5 by 12.0 to 73.5 min.
- The hold share rises by 14.2 to 57.5 points.
- Harm by the rule on one start: day 145, settled +4.6 mm (18.1 to 22.8).

**Against rpbi, by day.**
- t10 is equal to within 0.5 min on every day.
- t5 changes by -1.0, 0.0, -16.0, +2.0 and +18.5 min.
- Settled changes by +0.4, +7.3, +4.4, +3.0 and -3.0 mm.

**Integers and invariant 1.**
- No held integer differs from the control, and no wrong-looking hold appears.
- The slip flags are the two MW flags at 03:00:30 on days 143 and 144, on satellites without a row (as in rpbi).

**End of the ionosphere readings** until the author chooses the step. With the ionosphere known at the site, the float
reaches 5 cm in 40 to 48 min (five-day median) and the first hold comes at 61 to 64 min. The ionosphere has taken the
float as far as this user's fixing rule lets it go.
