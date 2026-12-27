# UOS: the user of a network file beside its file: its own elevation mask, and a line that prints what differs

**STATUS**

- **id:** UOS
- **topic:** user-ar
- **status:** open
- **summary:** Pre-registered and written 2026-12-27 on two of the managing session's small rulings of that day (24 and 26). `network.closed_loop.elevation_mask_deg` gives the user of a network-mode file an elevation mask of its own; unset it has the file's, as before. At its start the user prints four settings beside what its file asks, because three of them are not the file's. No value changes. Not built yet; whether the built-in user goes from 15 to 10 degrees is the author's question.
- **dates:** 2026-12-27 (written).
- **knobs / posture:** `network.closed_loop.elevation_mask_deg` (default unset, byte-identical; armed nowhere).
- **code:** `GnssConfig::deriveClosedLoopConsumerConfig` and the loader (`src/core/config/GnssConfigLoadNetwork.cpp`), `closedLoopUserReplacedLine` (`src/core/app/ClosedLoopUser.cpp`), its two call sites (the built-in user in `src/core/network/driver/SetupUser.cpp`, the replay and live user in `ClosedLoopUser.cpp`); unit cases in `tests/test_closed_loop_live_user.cpp`; branch `fix/user-rulings-2026-12-27`.
- **run dirs:** none yet.
- **source:** `D:/GnssProcessorSupport/gates/card_census_1222/SMALL_RULINGS.md`, rows 24 and 26 (2026-12-27).

**Outcome.** Open. The key and the line are written with their unit cases; no run has been made. The key unset leaves every user as it is. What is missing before the question can go to the author: the built-in users of the record's networks replayed at 10 degrees beside 15.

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
