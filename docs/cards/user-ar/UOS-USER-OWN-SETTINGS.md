# UOS: the user of a network file beside its file: its own elevation mask, and a line that prints what differs

**STATUS**

- **id:** UOS
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered and written 2026-12-27 on two of the managing session's small rulings of that day (24 and 26). `network.closed_loop.elevation_mask_deg` gives the user of a network-mode file an elevation mask of its own; unset it has the file's, as before. At its start the user prints four settings beside what its file asks, because three of them are not the file's. No value changes. Built, and read on all 18 networks of the record on 2026-12-27: at 10 degrees the built-in user is better in nine of nine networks with two systems and in seven of nine with GPS alone; it goes into the seven two-system files.
- **dates:** 2026-12-27 (written).
- **knobs / posture:** `network.closed_loop.elevation_mask_deg` (default unset, byte-identical; armed nowhere).
- **code:** `GnssConfig::deriveClosedLoopConsumerConfig` and the loader (`src/core/config/GnssConfigLoadNetwork.cpp`), `closedLoopUserReplacedLine` (`src/core/app/ClosedLoopUser.cpp`), its two call sites (the built-in user in `src/core/network/driver/SetupUser.cpp`, the replay and live user in `ClosedLoopUser.cpp`); unit cases in `tests/test_closed_loop_live_user.cpp`; branch `fix/user-rulings-2026-12-27`.
- **run dirs:** `D:/GnssProcessorSupport/runs_uszs/_rap_MK15_*` and `_rap_MK10_*`.
- **source:** `D:/GnssProcessorSupport/gates/card_census_1222/SMALL_RULINGS.md`, rows 24 and 26 (2026-12-27).

**Outcome.** Open. The key and the line are built with their unit cases and merged (round 52). Read on all 18 networks of the record (last section): at 10 degrees hours 2 to 6 are better in nine of nine networks with two systems (middle 2.7 mm) and no held integer differs. With GPS alone seven of nine are better (middle 8.9 mm) and day 154 is 16 mm worse, by the low satellites themselves. Second reader newuser-fixes: agree. The managing session adopts it for the seven two-system files; the GPS-only files keep 15 degrees.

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

## 2026-12-27: the built-in user at 10 degrees on all 18 networks of the record

The other twelve networks, replayed as in the section on six. 3D error, middle of hours 2 to 6, mm; "days" are 2026 days:

| | sim | 143 | 144 | 145 | 146 | 147 | 153 | 154 | 155 |
|---|---|---|---|---|---|---|---|---|---|
| two systems, 15 degrees | 20.7 | 17.8 | 13.9 | 17.8 | 15.1 | 23.4 | 20.0 | 20.7 | 22.5 |
| two systems, 10 degrees | 18.9 | 14.7 | 12.3 | 15.1 | 13.3 | 23.0 | 17.2 | 15.4 | 18.3 |
| GPS alone, 15 degrees | 35.8 | 38.2 | 36.1 | 54.0 | 37.6 | 43.8 | 41.4 | 28.8 | 42.8 |
| GPS alone, 10 degrees | 36.4 | 28.1 | 29.9 | 37.7 | 30.2 | 32.6 | 32.5 | 45.1 | 32.5 |

- First lasting hold: sooner in 16 of 18, one minute later in one, much later on day 154 with GPS alone. No held integer differs, free of frames.
- Minutes over three stated sigmas, the nine networks together: 6.0 to 1.0 with two systems, 22.0 to 31.5 with GPS alone, by day 154 alone.
- Missed in the forecast: "none worse by over 5 mm" (day 154).

**Day 154 with GPS alone, the same receiver at eight masks:**

| mask, degrees | 15 | 14 | 13 | 12 | 11 | 10 | 9 | 8 |
|---|---|---|---|---|---|---|---|---|
| minutes 180 to 240, all of them holding, mm | 25.1 | 28.8 | 31.2 | 32.6 | 32.7 | 38.0 | 40.8 | 43.5 |
| fraction of the pair G18-G29 at 04:42, cycle | 0.192 | 0.193 | 0.205 | 0.213 | 0.220 | 0.235 | 0.255 | 0.264 |
| fixed again at 04:42 | yes | yes | no | no | no | no | no | no |
| hours 2 to 6, mm | 28.8 | 28.2 | 40.2 | 41.5 | 43.1 | 45.1 | 51.0 | 50.9 |

The low satellites pull the height with every degree less while the receiver still holds. The same pull takes the pair's fraction over the test's bound between 14 and 13 degrees: a right integer refused, worth 12 of the 16 mm. What the low satellites carry on that day is not known.

**Ruling of the managing session, 2026-12-27:** 10 degrees in the seven two-system files. The GPS-only files keep 15 for now, because their loss on day 154 is the low satellites' doing and not one decision alone. Two masks therefore stand side by side, and a table that holds the GPS-only files' own user beside the record's 17 receivers, which run at 10, says so. Page `D:/GnssProcessorSupport/gates/userside_1221/ARM_READY_mask.md`; tools and forecasts in `adopt/` of that folder.
