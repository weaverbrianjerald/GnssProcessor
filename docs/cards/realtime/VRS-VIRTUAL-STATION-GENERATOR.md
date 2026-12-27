# VRS: a virtual reference station written from the network's corrections

**STATUS**

- **id:** VRS
- **topic:** realtime
- **status:** open
- **summary:** Pre-registered 2026-12-27. An ordinary RTK rover cannot read the network's corrections; it reads the observations of a base station near it. This card builds those observations for a chosen place from the network's own output: the satellite clocks and biases on the wire, the stations' slant ionosphere and their wet delays. Step 1 is an offline run that writes a RINEX file. No RTCM, no server, no network connection. The desk check of 2026-12-21 says that it works inside a dense network under two conditions, a publication rule and a finer ionosphere than the plane.
- **dates:** 2026-12-21 (design and desk check), 2026-12-27 (pre-registration of step 1)
- **knobs / posture:** `network.closed_loop.virtual_station` (`output`, `wait_s`, `max_leverage`), absent by default, in no reference file
- **code:** branch `app/virtual-station-2026-12-27`, from int/2026-12-01 at b306dd8
- **source:** the managing session's orders of 2026-12-21 and 2026-12-26; design `D:/GnssProcessorSupport/gates/vrs_rover_1221/VRS_DESIGN.md`

**Outcome.** Nothing is built. On paper the virtual phase agrees with held-out Oregon receivers to 5 to 13 mm on the first band. A simulated one-epoch rover that allows for 2 cm of ionosphere finds the right integers at 98.4 % or more of the epochs at five inside stations on two days. Step 1 has to reproduce that in the engine and pass one test the desk could not make: a real receiver fixed against the virtual station by the project's own baseline engine.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. What step 1 writes

One RINEX 3 observation file for one place, at the network's epochs (30 s), with the signals of the network's pairs: GPS L1C and L2W, Galileo E1 and E5a, code and phase. A baseline program reads it as a base station with
a perfect clock. The place comes from the configuration (Earth-fixed coordinates of the antenna reference point).

Each value is the engine's own prediction for a receiver that has no clock error, no bias and no noise:

    modeled range (tides, relativity, satellite antenna, wind-up, dry delay)
      + satellite clock and bias of the wire + slant ionosphere + wet delay  (+ a whole number of cycles on the phase)

The sum is `observationEquation` (measurement/ObservationEquation.hpp) and nothing beside it. The generator is a fourth reader of that equation, after the network, the user and the seeds. The receiver antenna is the null
antenna, and the header says so.

## 2. Where the pieces come from

| Piece | Taken from |
|---|---|
| The wire: clocks, code and phase biases, integer marks, counters | `NetworkProductReader`, `SsrCorrectionStore` |
| The modeled range | `PppModel::computeModels` on placeholder observations of every satellite above the mask |
| Slant ionosphere at the place | `ionoSameEpochCorrections` with the local term (realtime/NetworkIonoSameEpoch) |
| Wet delay at the place | `zwdInterpolate` (realtime/NetworkZwdPrior) |
| The file | `RinexObsWriter` (sim/), moved to a folder that both programs use |

New code: the epoch loop, the publication rule, the kept whole numbers, the configuration section, their unit cases.

## 3. The publication rule

A satellite is written when all of these hold, and left out otherwise. Leaving a satellite out costs the rover little. A wrong one costs it the fix.

1. The wire marks both phases of its pair as integer, for at least 13 minutes without a break.
2. The place lies inside the network for this satellite: the leverage of the ionosphere surface at the place is at most 0.2.
3. The network that made the ionosphere ran the link ionosphere screen (`network.ring_fix.link_iono_screen`), or the file's header says that it did not.

Events at the wire's edge:

| Event | Answer |
|---|---|
| The phase correction steps by whole cycles | taken into the kept whole number, nothing in the file |
| It steps by anything else over a tenth of a cycle, the clock taken into account | loss-of-lock indicator on that satellite's phases |
| The network gives no epoch | no epoch is written; old values are not carried on |
| A new solution (generation), or a gap over two epochs | loss-of-lock indicator on every phase, once |

## 4. How it is judged

Oregon, 2026 days 316 and 318, on networks made from the armed reference files, the seven held-out receivers. The numbers of the rule were chosen on day 316; day 318 has not been used for them.

| | Reading | Bar |
|---|---|---|
| V1 | The file against the desk script at the five inside receivers, phase, both bands | 5 mm rms |
| V2 | The file against the receiver's own observations, between satellites, first band | 5 to 13 mm rms at the five inside receivers, as on the desk |
| V3 | **The project's baseline engine** with the virtual station 5 km from the receiver as base, integers on | the right integers at 95 % of the epochs after ten minutes, and no wrong set held for over five minutes, at four of the five on both days |
| V4 | The same against a real station of the network at 25 to 40 km | the virtual station is not worse in time to fix or in height |
| V5 | Without the keys | every existing run unchanged to the byte |

A frozen forecast goes before every run that decides one of them.

## 5. What step 1 does not do

A rover at 1 Hz (the wire is at 30 s), RTCM messages, a caster, GLONASS, BeiDou, GPS L5, Galileo E5b, places outside the network. Steps 2 to 4 of the design (RTCM writer, a caster on this machine only, faster clocks) each
need the author's word; opening a port is his alone.
