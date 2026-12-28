# UOS: the user of a network file beside its file: its own elevation mask, and a line that prints what differs

**STATUS**

- **id:** UOS
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered and written 2026-12-27 on two of the managing session's small rulings of that day (24 and 26). `network.closed_loop.elevation_mask_deg` gives the user of a network-mode file an elevation mask of its own; unset it has the file's, as before. At its start the user prints four settings beside what its file asks, because three of them are not the file's. No value changes. Built and read on six networks on 2026-12-27: at 10 degrees the built-in user holds sooner in all six.
- **dates:** 2026-12-27 (written).
- **knobs / posture:** `network.closed_loop.elevation_mask_deg` (default unset, byte-identical; armed nowhere).
- **code:** `GnssConfig::deriveClosedLoopConsumerConfig` and the loader (`src/core/config/GnssConfigLoadNetwork.cpp`), `closedLoopUserReplacedLine` (`src/core/app/ClosedLoopUser.cpp`), its two call sites (the built-in user in `src/core/network/driver/SetupUser.cpp`, the replay and live user in `ClosedLoopUser.cpp`); unit cases in `tests/test_closed_loop_live_user.cpp`; branch `fix/user-rulings-2026-12-27`.
- **run dirs:** `D:/GnssProcessorSupport/runs_uszs/_rap_MK15_*` and `_rap_MK10_*`.
- **source:** `D:/GnssProcessorSupport/gates/card_census_1222/SMALL_RULINGS.md`, rows 24 and 26 (2026-12-27).

**Outcome.** Open. The key and the line are built with their unit cases. Read on six networks (last section): at 10 degrees the built-in user has its first lasting hold sooner in all six, hours 2 to 6 are better in five and 0.6 mm worse in one, and no held integer differs. What is missing before an arming: the record's other networks once, and a second reader.

> Results are appended TO THIS FILE, below the text.

---

## 1. What was found

`processing.elevation_mask_deg` masks the network's stations and the network file's user together. The reference files state 15 degrees, so their built-in user runs at 15, while the receivers of the record are replayed at 10. One table that holds both compares receivers under two masks.

The user is derived from the file (`GnssConfig::deriveClosedLoopConsumerConfig`), and the derivation replaces three settings without a word in the log. On the reference files (`golden_field_refound.json`, `golden_sim_refound.json`):

| setting | the file | the user |
|---|---|---|
| rule that picks a band's tracking signal (`processing.canonical_signal_rule`) | priority | count |
| variance factor of a code without a bias (`no_bia_code_downweight`) | 1 | 100 |
| age limit on the network's code and phase biases (`processing.enable_ssr_bias_max_age`) | none | 30 s |

Each replacement has its reason in the code (the rule is a lever of the network, a single receiver should not weigh an uncorrected code fully, a held bias must not grow old unnoticed). A reader of the file alone does not see them.

## 2. What is built

- **The key.** Set, it replaces the mask at the users only: the built-in user, the replay user and the live user, which share the derivation. The fixing mask (`estimation.ambiguity_resolution.elevation_mask`) stays as it is. A value outside [0, 90) degrees, or no number, is refused at load. Unset, the user has the file's mask.
- **The line.** "the user beside its file": the three settings above and the mask, each with the file's value or "as the file". Printed by the built-in user and by the replay and live user.

## 3. What is asked of a run

1. The key unset: every product and trace of the record's networks and receivers the same to the byte. The log has one line more.
2. For the author's question: the built-in user of each network of the record, replayed at 10 degrees beside 15 (first lasting hold, time to 10 cm, settled error, integers).

## 2026-12-27: the built-in user at 10 degrees beside 15, six networks

The built-in user (WTZZ00DEU, SZZ000SIM) replayed from rerun F's products with the file's mask at 15 and at 10 degrees, six hours from the network's start. At 15 the replay gives the built-in user's own
trace to the last digit, so the replay stands for it. Forecast and readers: `D:/GnssProcessorSupport/gates/userside_1221/adopt/` (`FORECAST_adopt.md`, section MK).

| | two systems, three networks | GPS alone, three networks |
|---|---|---|
| first lasting hold | sooner in all three | sooner in all three |
| hours 2 to 6, middle, 15 and 10 degrees (mm) | 17.8 and 14.7; 15.1 and 13.3; 20.7 and 18.9 | 37.6 and 30.2; 41.4 and 32.5; 35.8 and 36.4 |

The hold comes 0.5 to 58 minutes sooner. None of 57,186 held integers differs. The error is never over three stated sigmas with either mask. In one start hour 2 is up to 80 mm
worse, before any fix. The key itself was not used in these runs: the mask was set in the replay's own file.

**Correction to section 1:** in the reference files the user's age limit on the network's biases is 20 s, not 30: it is the file's `processing.ssr_max_age_s`; 30 s is the loader's default.

## 2026-12-27: the still user that proves a station's return keeps the network's mask

Found by the second reader (cards-census, `D:/GnssProcessorSupport/gates/card_census_1222/SECOND_READING_user_rulings.md`): `GnssConfig::deriveStationUserConfig` starts from the user's configuration, so the key also reached the user that proves
a station before it returns to the network (`network.station_verdict_return`, on in the reference files). That proof is about the network's own observations of the station. It now has the file's mask whatever the key says; unit case in `ClosedLoopLiveUser.TheUsersOwnElevationMask`.
