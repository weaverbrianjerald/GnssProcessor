# GL5U3: the fixing user on all GPS channels, and the three-band E26 row (GL5U2 continued)

**STATUS**

- **id:** GL5U3
- **topic:** user-ar
- **status:** open
- **summary:** Card GL5U2 continued (GL5U2 at the size bar). Pre-registered 2026-12-03 at the managing session's order
  of 17:05. Records: which GPS channels the 17 held-out receivers observe per band on 2026 days 143 to 147, which of
  them the user models today, and which biases a second channel on a band would need from the network (the reading
  for the roadmap step "all channels"); and the user side of the three-band E26 row (85 user starts against
  `agu3_rpbx`) when the reference session reports it.
- **dates:** 2026-12-03 (pre-registration; the channel reading, section 1).
- **knobs / posture:** none armed; reading only (no build, no run).
- **code:** none. Tool `D:/GnssProcessorSupport/runs_gps/_user/dfg/channels.py` (output `channels.txt`).
- **run dirs:** none (RINEX files under `C:/GnssProcessor/data/2026-<doy>/obs/`, network products
  `D:/GnssProcessorSupport/runs_gps/_rap_sfc_n143_6/products.txt`).
- **source:** the managing session (`local_b007c645`), order of 2026-12-03 17:05 after card GL5U2's rulings (the
  anchor, its screen and the row-error state stay built and off).

**Outcome.** Open. Every one of the 17 receivers tracks three GPS signals beyond what the user models: the civil L2
channel (L2X at JAVAD and Trimble, L2L at Septentrio, L2S at the Leica) on 80 to 88 % of satellite-epochs, L5 (X or Q)
on 57 to 67 %, and L1C (L1X or L1L) on about 30 % at 13 of them. The user models L1 C/A and L2W only, and the reference
network publishes biases for C1C, C1W, C2W, L1C and L2W only. A second channel on band 2 needs its code bias and a
phase bias from the network, but no phase shift (card L2Q: L2C and L2W phases aligned).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. 2026-12-03: which GPS channels the held-out receivers observe, and what a second channel would need

From each receiver's RINEX 3 files of days 143 to 147 (`channels.py`): the share of GPS satellite-epochs that carry a
value, median over the five days, for every GPS observation type of the header; a channel is listed at 1 % or more.
Phase and code shares agree within a few points, so the phase channels stand for both.

| receiver | receiver type | band 1 | band 2 | band 5 |
|---|---|---|---|---|
| WTZZ00DEU | JAVAD TRE_3 DELTA | L1C 100, L1W 99, L1X 30 | L2W 99, L2X 85 | L5X 63 |
| ARHT00ATA | JAVAD TRE_3 DELTA | L1C 100, L1W 99, L1X 29 | L2W 99, L2X 86 | L5X 64 |
| ASCG00SHN | TRIMBLE ALLOY | L1C 99, L1X 32 | L2W 97, L2X 86 | L5X 67 |
| BADG00RUS | JAVAD TRE_3 DELTA | L1C 100, L1W 98 | L2W 98, L2X 87 | L5X 65 |
| BAKE00CAN | SEPT POLARX5S | L1C 100, L1W 100 | L2W 100, L2L 87 | L5Q 66 |
| CEDU00AUS | TRIMBLE ALLOY | L1C 97, L1X 31 | L2W 97, L2X 88 | L5X 65 |
| CHTI00NZL | TRIMBLE ALLOY | L1C 100 | L2W 98, L2X 87 | L5X 67 |
| DAV100ATA | SEPT POLARX5 | L1C 99, L1L 31 (C1W 99) | L2W 99, L2L 87 | L5Q 65 |
| HARB00ZAF | SEPT POLARX5TR | L1C 97, L1L 30 (C1W 97) | L2W 97, L2L 86 | L5Q 65 |
| KOKB00USA | SEPT POLARX5TR | L1C 95, L1L 29 (C1W 94) | L2W 94, L2L 83 | L5Q 57 |
| POHN00FSM | SEPT POLARX5 | L1C 92, L1L 31 (C1W 92) | L2W 92, L2L 80 | L5Q 66 |
| QUIN00USA | JAVAD TRE_3 DELTA | L1C 100, L1W 98, L1X 29 | L2W 98, L2X 84 | L5X 63 |
| SCRZ00BOL | LEICA GR10 | L1C 99 | L2W 99, L2S 87 | L5Q 62 |
| STPM00SPM | TRIMBLE ALLOY | L1C 100, L1X 31 | L2W 98, L2X 87 | L5X 66 |
| UTQI00USA | JAVAD TR_G3TH | L1C 100, L1W 90, L1X 10 | L2W 90, L2X 87 | L5X 64 |
| WUH200CHN | JAVAD TR_2S | L1C 98, L1W 94, L1X 29 | L2W 94, L2X 86 | L5X 65 |
| CIBG00IDN | TRIMBLE ALLOY | L1C 99, L1X 31 | L2W 99, L2X 88 | L5X 65 |

(In brackets: a code channel without its phase channel. The Septentrio receivers write C1W but no L1W.)

**What the receivers observe.** On band 1 every receiver has L1 C/A (L1C, 92 to 100 %); the semi-codeless P(Y) on L1
(L1W) appears at the six JAVAD receivers and BAKE, and as code only (C1W) at four Septentrio receivers; the new
civil L1C signal (L1X at JAVAD and Trimble, L1L at Septentrio) at 13 of 17 receivers on 29 to 32 % of satellite-epochs
(10 % at UTQI), consistent with the share of the sky that is GPS III; BADG, BAKE, CHTI and SCRZ do not record it. On band 2 every receiver
has the semi-codeless L2W (90 to 100 %) and the civil L2 channel on 80 to 88 % (the satellites from block IIR-M on), in
three spellings: L2X (M+L) at JAVAD and Trimble, L2L (L) at Septentrio, L2S (M) at the Leica. On band 5 every receiver
has L5 on 57 to 67 % (blocks IIF and III), L5X (I+Q) at JAVAD and Trimble, L5Q at Septentrio and the Leica. No receiver
records L5I alone.

**What the user models today** (the reference user `agu3_rpbx`): `processing.frequency_mode` dual,
`processing.channel_mode` single, the canonical signal by priority: band 1 C1C / L1C (L1 C/A), band 2 C2W / L2W. One
channel per band; the civil L2, L1C and L5 channels are read and dropped. The engine already has
`processing.channel_mode` "all" (every tracking attribute per band its own observation) and the three-carrier path of
cards GL5U and GL5U2 (L5 as a third band, one channel).

**What the network publishes** (the reference products `_rap_sfc_n143_6`, day 143): GPS code biases for C1C, C1W and
C2W, phase biases for L1C and L2W, nothing else, and no declared signal roster (no N record). The three-band simulator
products of card GL5 add C5Q and L5Q. Galileo is published per phase family (`network.phase_families`: E:L1X=L1C,
E:L5X=L5Q, a member's P record repeating its identity's value).

**What a second channel on a band would need from the network:**

- **Band 2, civil L2 (L2X, L2L, L2S) beside L2W.** Phase: card L2Q (2026-11-06) measured the L2C minus L2W fraction at 0
  at every receiver type (294 stations, 34,482 arcs; station offsets -0.007 to +0.018 cycle, the satellite part at most
  0.004 cycle), so the civil L2 phase needs no quarter-cycle shift and can share the L2W phase bias as a GPS phase
  family (G:L2L=L2W, the same mechanism as Galileo's), the receiver offsets left to the user's own phase bias. Code: its
  own code bias (C2L, C2X or C2S against C2W differ by the satellite's code bias between the two signals, which bias
  products list separately; not measured here), which the network estimates only if its stations' civil L2 code
  enters the solution; the three spellings are one signal
  (the L code at Septentrio, M+L at JAVAD and Trimble, M at the Leica) up to a receiver-dependent part.
- **Band 1, L1C (L1X, L1L) beside L1 C/A.** A different signal on the same carrier, on GPS III only (about 30 % of the
  sky): its code bias (C1L / C1X) and its phase relation to L1 C/A are not measured in this project; a reading like card
  L2Q's on L1L against L1C is the first step.
- **Band 5.** The three-carrier work of cards GL5U and GL5U2 (one channel, L5Q or L5X): the network's L5 code and phase
  biases (the cascade products) and, for a second spelling, the same family question (L5X against L5Q, as Galileo's
  E:L5X=L5Q).
- **Band 1, L1W beside L1 C/A.** Semi-codeless, its phase at 7 of 17 receivers, with the network's C1W already published; its
  phase would need an L1W phase bias, and it carries the same information as L2W's partner, so its gain is the
  smallest.

The largest step in observations is the civil L2 channel (every receiver, 80 to 88 % of satellite-epochs) and then L5
(every receiver, about 65 %); both need code biases the network does not publish today, and the civil L2 phase can ride
on L2W's.
