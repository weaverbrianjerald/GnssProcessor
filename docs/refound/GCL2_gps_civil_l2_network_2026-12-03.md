# GCL2: GPS civil L2 (and the modern L1C) at the network, a design reading (2026-12-03)

**STATUS**

- **id:** GCL2
- **topic:** network-signals
- **status:** open
- **summary:** GPS all channels at the network, civil L2 first: which GPS channels the 55 network stations observe, by receiver type; what the network needs to carry a civil L2 code bias and the civil L2 phase as a family with L2W; what the civil channel buys at the network's own stations; the modern L1C briefly; a first build as a proposal. A design reading from disk: no build and no run.
- **dates in the text:** 2026-12-03
- **knobs / posture:** none armed, none added. Existing keys read: `network.second_code_channel` (armed in the reference, band 1 only), `network.sat_isc_state` (off), `network.phase_families`, `network.phase_family_codes`, `processing.channel_mode` (single).
- **code:** none (branch `docs/gcl2-civil-l2-2026-12-03`, documentation only).
- **run dirs:** readings in `D:/GnssProcessorSupport/gates/gl5/gcl2/` (`channels.py`, `channels.txt`, `channels_<doy>.json`, `mp2.py`, `mp2_146.txt`, `mp1c.py`, `mp1c_146.txt`, `l2q146/`, `code_isc146.txt`).
- **source:** the managing session's order of 2026-12-03 (evening): the next step of the author's order after the ionosphere step, whichever of the two he takes first; the gps-user session's reading (card GL5U3 section 1: civil L2 on 80 to 88 % of GPS satellite-epochs at all 17 held-out receivers, L1C on 29 to 32 % at 13 of 17; the user models L1 C/A and L2W only). Related: card L2Q (`docs/record/refound/L2Q_l2c_l2w_quarter_cycle_2026-11-06.md`), the second code channel (card SCC in the record), `network.sat_isc_state` (RF-0e).

**Outcome.** Every one of the 55 network stations tracks both C2W and a civil L2 channel (C2L at the 23 Septentrio
receivers, C2X at the 28 Trimble and JAVAD, C2S at the 4 Leica), so the satellite civil-minus-C2W code bias is
observable everywhere; CODE puts it at -0.40 to +0.45 m by satellite. The civil L2 phase sits at a zero fraction from
L2W at all 12 receiver types on 2026 day 146 (L2Q's result repeated). At these geodetic receivers the civil code is not
quieter than the semi-codeless C2W (0.19 against 0.15 m): civil L2 buys service to receivers without codeless L2W, not
precision at the network. First build proposed: the band-2 second code channel with the satellite inter-signal state;
the phase by the existing family table.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. The channels the network observes

The 55 stations of the E26 networks (the reference networks `_rap_sfc_n143..147_6`), RINEX headers and the share of GPS
satellite-epochs on which each type carries a value, over the first 6 h of each of days 143 to 147 (`channels.py`). The
same 55 stations on every day; the medians over station-days by receiver type (types under 1 % left out):

| Receiver type | Stations | Band 1 | Band 2 | Band 5 |
|---|---|---|---|---|
| SEPT POLARX5 | 18 | C1C 99, C1W 96, C1L 30; L1C 97, L1W 100, L1L 29 | C2W 96, C2L 85; L2W 96, L2L 86 | C5Q 64, L5Q 63 |
| TRIMBLE ALLOY | 11 | C1C 100, C1X 34; L1C 100, L1X 34 | C2W 99, C2X 87; L2W 99, L2X 87 | C5X 64, L5X 64 |
| JAVAD TRE_3 DELTA | 8 | C1C 100, C1W 99, C1X 28; L1C 100, L1W 99, L1X 28 | C2W 99, C2X 90; L2W 99, L2X 90 | C5X 63, L5X 63 |
| JAVAD TRE_3 | 4 | C1C 98, C1W 95, C1X 26; L1C 98, L1W 95, L1X 26 | C2W 95, C2X 80; L2W 95, L2X 80 | C5X 59, L5X 59 |
| SEPT POLARX5TR | 4 | C1C 99, C1W 95, C1L 30; L1C 95, L1L 28 | C2W 95, C2L 89; L2W 95, L2L 86 | C5Q 64, L5Q 63 |
| LEICA GR50 | 3 | C1C 100; L1C 100 | C2W 100, C2S 88; L2W 100, L2S 88 | C5Q 62, L5Q 62 |
| TRIMBLE NETR9 | 2 | C1C 100; L1C 100 | C2W 99, C2X 90; L2W 99, L2X 90 | C5X 66, L5X 66 |
| JAVAD TRE_G3TH DELTA | 1 | C1C 100, C1W 95, C1X 9; L1C 100, L1W 95, L1X 9 | C2W 95, C2X 84; L2W 95, L2X 84 | C5X 64, L5X 64 |
| JAVAD TR_2S | 1 | C1C 99, C1W 96, C1X 37; L1C 99, L1W 96, L1X 37 | C2W 96, C2X 90; L2W 96, L2X 90 | C5X 58, L5X 58 |
| SEPT ASTERX4 | 1 | C1C 97, C1W 86; L1C 87 | C2W 86, C2L 81; L2W 86, L2L 76 | C5Q 56, L5Q 53 |
| JAVAD TRE_3S DELTA | 1 | C1C 99, C1W 96, C1X 26; L1C 99, L1W 96, L1X 26 | C2W 96, C2X 88; L2W 96, L2X 88 | C5X 62, L5X 62 |
| LEICA GR30 | 1 | C1C 100, C1L 31; L1C 99, L1L 31 | C2W 99, C2S 91; L2W 99, L2S 91 | C5Q 64, L5Q 64 |

- Every station tracks C2W/L2W (86 to 100 %) and a civil L2 channel (76 to 91 %, the satellites that broadcast L2C).
  No station is civil-only on band 2; the canonical latch (`priority`, C2W first) takes C2W everywhere.
- The modern L1C (C1L/L1L at Septentrio and the Leica GR30, C1X/L1X at Trimble Alloy and JAVAD) is on 26 to 37 % of
  satellite-epochs (the GPS III satellites) at 47 stations, and absent at the Leica GR50, Trimble NetR9 and Septentrio
  AsteRx4 (6 stations).
- The simulator fixture (`runs/simnet60_quiet_col_24h`) carries GPS C1C L1C C2W L2W C5Q L5Q only: no civil L2, no
  modern L1C.

## 2. What the network must add for civil L2

**Code.** One satellite code bias per (satellite, civil L2 code) and one receiver inter-signal state per (station, civil
L2 code).
- The satellite side exists as `network.sat_isc_state` (RF-0e, default off, needs `network.sat_gf_datum`, which the
  reference sets to `broadcast_tgd`): a band-2 companion beside C2W gets its own per-(satellite, signal) column
  b(C2X) = b(C2W) + ISC with the ISC free; C2W stays pinned at the broadcast T_GD, so its bias and everything a C2W
  user reads keep their datum. The ISC is a pure bias difference, estimable at any station tracking both signals of the
  satellite: here every station. A satellite with no such station keeps the companion pinned (ISC = 0), counted, and
  its record is not emitted (`isc=obs` only on observed records).
- The receiver side exists for band 1 as the second code channel (`network.second_code_channel`, armed in the reference
  with C1C and C1W): a station contributes every allow-listed code besides its canonical one as code-only rows, each
  with its own receiver inter-signal state `<system>_ISC_<signal>`, restored across epochs (`carry_rx_code_bias`), its
  null direction closed by the family's time-linked sum-to-zero row. The loader refuses band-2 entries ("band 2 is left
  to a follow-up: it would make the `sat_isc_state` bridging roster non-empty for the first time").
- The size: CODE's day-146 biases (`code_isc146.txt`) put the satellite C2L - C2W at -0.40 to +0.45 m (median -0.07,
  28 satellites), C2S - C2W and C2X - C2W likewise; a user applying the C2W bias to a civil code would be off by up to
  half a metre. C2L and C2X differ from each other by up to 0.175 m, so the tracking kinds keep separate biases (the
  codes-shared family form, `phase_family_codes`, is not for civil L2 against C2W, and between C2L, C2X and C2S it is a
  question for the first build's readings).

**Phase.** The civil L2 phase as a member of L2W's family: `network.phase_families` entries "G:L2L>L2W", "G:L2X>L2W",
"G:L2S>L2W" (an existing key: on one band, the member's phase shares the identity's satellite phase bias, receiver phase
bias, chain group, ring-fix family and stream records; its codes, code biases, ambiguities and slip checks stay its own).
- The evidence: card L2Q measured L2C minus L2W at a zero fraction on 2024 days 128 to 132 (294 stations, 21 receiver
  types). It covers every receiver type of the network but the JAVAD TR_2S. Re-run here on 2026 day 146 with its script
  (`scripts/l2_quarter_cycle.py`, `l2q146/`): 3,590 arcs at the 55 stations, all 12 types at 0 (station offsets -0.009 to
  +0.007 cycle, mean distance to zero 0.0048 cycle against a uniform null of 0.25), the TR_2S included (-0.0026 cycle,
  78 arcs). `model_corrections.apply_phase_shifts` stays off.
- With the latch on L2W at every station, the civil phase is read only where a station loses L2W (a codeless loss of
  lock) or under a second phase channel; the family table's main effect is on the wire: a P record for L2L, L2X and L2S
  as a copy of L2W's (value, flags, counter), which a civil-L2 user needs.

**Roster and wire.** The signal identities exist (`SignalId::fromObsCode` parses any RINEX type); the roster gains the
civil codes in the band-2 `co=` list of the N record and the family members in its `ph=` list; the stream gains B records
for C2L/C2X/C2S (with `isc=obs`) and P records for L2L/L2X/L2S (family copies). The wire's grammar already declares
unknown keys ignorable and carries per-signal records (`network.n3c_wire_per_signal`, armed).

**What a two-band user that reads only C2W must not notice.** Its records (C1C, C1W, C2W, L1C, L2W) keep their datum:
C2W pinned at T_GD, the phase family identity unchanged. New records are extra lines it does not read. The rest of the
solution moves only through the new rows' information (a second code at every station on band 2): to be graded as the
L1/L2 quantity a C2W user reads, wire against wire and against CODE (card GL5C part 2, section "evening, 3", the method:
a few millimetres is the scale of a non-change).

## 3. What it buys at the network's stations

The multipath combination MP2 of each L2 code with the same L1C and L2W phases (geometry, clocks, troposphere and
first-order ionosphere free), per arc with its mean removed, RMS per arc, median over arcs; day 146, first 6 h, the
stations tracking both codes (`mp2.py`, `mp2_146.txt`; C1C's MP1 for scale):

| Receiver type (stations) | Above 30 degrees: C2W / civil / C1C (m) | 10 to 30 degrees: C2W / civil / C1C (m) |
|---|---|---|
| SEPT POLARX5 (17) | 0.147 / 0.185 (C2L) / 0.170 | 0.325 / 0.420 / 0.384 |
| TRIMBLE ALLOY (11) | 0.138 / 0.154 (C2X) / 0.162 | 0.278 / 0.293 / 0.244 |
| JAVAD TRE_3 DELTA (8) | 0.137 / 0.225 (C2X) / 0.212 | 0.368 / 0.474 / 0.450 |
| JAVAD TRE_3 (4) | 0.164 / 0.239 (C2X) / 0.192 | 0.377 / 0.468 / 0.378 |
| SEPT POLARX5TR (4) | 0.174 / 0.198 (C2L) / 0.226 | 0.420 / 0.403 / 0.420 |
| LEICA GR50 (3) | 0.143 / 0.133 (C2S) / 0.163 | 0.262 / 0.240 / 0.210 |
| All stations (681 / 987 arcs) | 0.150 / 0.190 / | 0.332 / 0.413 / |

- At these geodetic receivers the semi-codeless C2W is not noisier than the civil code: the civil channel's MP2 is 1.24
  to 1.27 times C2W's over all stations, worse at JAVAD and the PolaRx5, level at Trimble and Leica, better only at the
  single AsteRx4 (0.197 against 0.298 m). The receivers' C2W is aided and smoothed; what reaches the RINEX file is what
  the network and the users read.
- So civil L2 adds little code precision to the network's own estimation, and a second band-2 code row per station adds
  information mainly to the receiver and satellite inter-signal states.
- What it buys is service: a receiver that tracks civil L2 and no codeless L2W (the case of many low-cost and some
  survey receivers; not measured here, none of the 17 held-out receivers is one) has no code bias for its band-2 code
  today and cannot use the network on band 2. For the held-out geodetic receivers, which track C2W, the network-side
  gain is the civil code itself, and on this reading the user's convergence would not gain from it.
- Limits of the reading: one day, 6 h, arcs with both codes (the civil channel where C2W is lost is not read: C2W is on
  86 to 100 % of satellite-epochs, so those epochs are few); the multipath combination's phase noise is common to both
  codes.

## 4. The modern L1C, briefly

- *Channels:* C1L/C1X on the GPS III satellites only (26 to 37 % of satellite-epochs), at 47 of 55 stations (section 1).
- *Code:* quieter than C1C at the stations that track it (`mp1c.py`, `mp1c_146.txt`): MP1 0.147 against 0.178 m above
  30 degrees and 0.313 against 0.380 m below (ratio 0.83), most at JAVAD (0.13 against 0.20 m); worse only at the Leica
  GR30 (0.100 against 0.070 m). CODE's satellite C1L - C1C and C1X - C1C are +0.01 to +0.34 m (10 satellites).
- *What it needs:* a band-1 entry the second code channel already admits by name (C1L and C1X "are admitted only if
  listed, never by default, and are unvalidated"), the satellite inter-signal state on band 1 (the band-1 companion is
  already free under the pin), and for the phase the L1C (modern) against L1 C/A alignment, which no card has measured
  (L2Q measured L2 and, in passing, L1 header records only).
- *Order recommended:* civil L2 first (every station, 76 to 91 % of satellite-epochs, the service to civil-only band-2
  receivers, the phase evidence complete); the modern L1C after it (GPS III only, a real code gain on JAVAD and
  Septentrio, the phase alignment to be measured first with L2Q's method on L1).

## 5. A first build, proposed (not built)

- *Keys:*
  - `network.second_code_band2_signals` (list, default empty): the band-2 codes a station contributes besides its canonical
    one, under the second code channel; the loader refuses an entry outside C2L, C2X, C2S, and refuses the list without
    `network.second_code_channel`, `network.carry_rx_code_bias` and `network.sat_isc_state`. Empty: byte-identical.
  - `network.sat_isc_state` true (existing key, default off; no code change expected).
  - `network.phase_families` plus "G:L2L>L2W", "G:L2X>L2W", "G:L2S>L2W" (existing key; no code change expected beyond what
    the first readings show).
  - One ledger row (UNVALIDATED) for the new key, every key in one commit; the fingerprint entry only when non-empty.
- *Identity when off:* the empty list leaves the loader's band-1 refusal path, the station split and the wire unchanged:
  a same-build golden comparison on the simulator and day 146 (products and traces byte-identical).
- *Acceptance on the simulator:* the fixture carries no civil L2, so the key on is an identity check there (no civil
  observation, nothing changes: byte-identical). A truth grade needs a fixture with civil L2 (the generator emitting
  C2L/L2L for the L2C satellites with a known ISC and a zero L2C - L2W phase fraction): a generator change, proposed
  separately.
- *Acceptance on day 146* (6 h, against the reference network on the same engine):
  - the L1/L2 quantity a C2W user reads, wire against wire and against CODE (card GL5C part 2's method): unchanged within
    millimetres;
  - the pair's held share by hour and its held integers free of frames: unchanged within the same-engine control's spread;
  - the estimated satellite ISC (C2L, C2X, C2S against C2W) against CODE's OSB differences: median and largest departure
    per satellite, the first grade of the new states;
  - the wire: the new B and P records present on every satellite-epoch where they are observed, `isc=obs` where the ISC is
    observed; the C2W user's records byte-identical in datum (records present, values within the solution's change);
  - then a user that reads the civil L2 code (the gps-user session's side), on the 17 held-out receivers.

### What is not in this card

No arming and no run. The user's side (a user model with civil L2) belongs to the gps-user session; this card states only
what the network must publish for it.
