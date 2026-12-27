# Open items: what is left of rules that are switched on

A rule that the reference files switch on has done its card's work, so the card closes and moves to
[the record](../record/INDEX.md). What the card left open stands here, one line each, with the next
step. A line leaves this page when its step is read or when a card takes it. Begun on 2026-12-27 with
eight cards: CPW, GLM, SCE, SEN, CBG, USC, BER and NBF. The state of each line was read in the code
and the cards of 5479a8b (R: by how many readers).

What was built and is *not* switched on stands on [LEFT_OFF.md](../LEFT_OFF.md).

## Can change a result of today's files

| line | rule, card | what is left | R | next step |
| --- | --- | --- | --- | --- |
| AR1 | `network.gross_los_emit_edges`, `network.adm_bound_m` (GLM, SCE) | A line of sight that the gross code screen has declared can stay out for hours after its fault: it is released only after epochs in a row with every code row under 3 sigma, or after 15 minutes without data. On the simulator five of six were still out two hours after a fault of 30 minutes. In eight field networks all 14 declarations were released. | two | Test a standing declaration again with a fresh ambiguity after a stated time; proof: the planted event `code_step`. |
| AR2 | `network.closed_loop.drop_unrecorded` (USC) | On the simulator the user let two right fixes (E24, E18) go for nine minutes when another satellite's records came back. The test that did it was not logged, and the user's fixing has changed since. | one | The same event E2 on today's simulator user, with the resolver's log. |
| AR3 | the user's complete reset (USC) | After one complete reset a user stood 55 m off and stated 0.69 m. The cause is not known. What set the reset off, a satellite without its record, is kept out since 2026-11-23. | one | One provoked reset on the simulator user, the error read against the stated sigma, together with UB4 of [the code defects](OPEN_ITEMS_CODE_DEFECTS.md). |
| AR4 | the slip response (BER) | Integer decisions go on at the links of a station that has just had an event of its own (a congruence flag, a jump of its clock or wet delay): the waiting window reads the link's events only. | two | Count on the kept runs the decisions within ten minutes of a station's event, and how many of them are released or contradicted later. |
| AR5 | `network.code_pin_single_leg_hold` (CPW) | On the simulator the held code level still slides by 2.5 cm when the parked signal comes back; the other satellites move by 1.5 cm. | one | The one-station event on today's engine; trace the 2.5 cm. |
| AR6 | `network.closed_loop.code_bias_gap_response` (CBG) | If the satellite without a code bias is the user's reference satellite, its uncorrected code stays in every difference of that system, and no new fix is held back. No such row in 294 Oregon users and 11 built-in users. | one | Hand the reference over, or hold back new fixes of that system; together with the fault wire_rt-3 of [LEFT_OFF.md](../LEFT_OFF.md). |

## Comes due when a run restarts from a saved state

| line | rule, card | what is left | R | next step |
| --- | --- | --- | --- | --- |
| AR7 | the user of the reference files (USC, section 8) | It cannot save its state: the phase colour and the receiver-satellite code bias have no name in the saved file, so a restarted user starts cold ([warm start](../onboarding/warm_start.md)). | one | A name and a restore rule for both, then save and restore once on the simulator. |
| AR8 | `network.closed_loop.code_bias_gap_response` (CBG) | An open gap and its test window are not in the user's saved state. | one | With AR7. |
| AR9 | `network.code_pin_single_leg_hold` (CPW) | An open hold is not in the network's saved state, and the key is not in its fingerprint: after a restart the slide begins that the key prevents. | one | Save the open edge and add the word to the fingerprint. |

## On the stream

| line | rule, card | what is left | R | next step |
| --- | --- | --- | --- | --- |
| AR10 | `network.closed_loop.code_bias_gap_response` (CBG) | When only one station tracks a satellite's second signal, the network knows its code bias and sends none; every user then leaves the signal out. Sending the kept value was costed (`gates/e18_wide_lane/REPORT_2.md`, section 3) and never decided. | one | Decide, for regional networks first: the kept value on the stream, with a mark. |
| AR11 | `network.code_pin_single_leg_hold` (CPW) | While a code level is held, the stream does not say that this satellite's corrections are less certain. | one | Decide after AR5. |
| AR12 | `network.gross_los_emit_edges` (GLM) | A mark names the satellite and not the correction that moved. | two | In [OPEN_ITEMS.md](OPEN_ITEMS.md), RF-3c writer. |

## Not shown yet

| line | rule, card | what is left | R | next step |
| --- | --- | --- | --- | --- |
| AR13 | `network.closed_loop.code_bias_gap_antenna` (CBG) | The test after a gap has met no real gap at a GPS III satellite; E11 and E19, a receiver whose held GPS satellites are half GPS III (HARB) and a live stream were not run with the antenna corrections. | one | Read the response's run-end lines at every rerun of the record; six Oregon starts with a gap of E19 (day 318, 15 h) with the key; one planted gap at HARB00ZAF. |
| AR14 | `network.code_pin_single_leg_hold` (CPW) | E14's hold was not read at its return: on the day it was seen the signal did not come back. | one | Day 143 of 2026 has such a return: `event_bar.py` on it, with and without the key. |
| AR15 | `network.adm_bound_m` (SCE) | The simulator can add a constant error to a code, not one that grows. | one | An event `code_ramp` beside `code_step`: 7 m/s for 210 s on one band, with a unit case. |
| AR16 | `files.use_bias_file` (NBF) | The measurements behind the reference without the CODE bias file stand on two cards of an unmerged branch (`card/brp-broadcast-poster`, 15aa244: BRP, BRP2). | one | Merge the two card files. |

## With the next change of the code there

| line | rule, card | what is left | R | next step |
| --- | --- | --- | --- | --- |
| AR17 | the slip response (BER) | Two comments say that a reopened ambiguity's old value costs little because the epoch's data dominate it (`AmbFloat.cpp`, `AmbFloat.hpp`). The review showed that it has weight unless the drop covers the measured step. | one | Correct both sentences. |
| AR18 | `network.code_pin_single_leg_hold` (CPW) | The row that holds a code level is counted under the kind of the ordinary pin row. | one | A kind of its own. |
