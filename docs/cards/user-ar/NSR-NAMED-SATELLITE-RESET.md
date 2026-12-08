# NSR: a named satellite that is really broken is reset

**STATUS**

- **id:** NSR
- **topic:** user-ar
- **status:** open
- **summary:** The user resets a satellite only when a post-fit residual is over its limit, and a break that the update takes
  in leaves none. With this key the satellite the innovations name is reset then too, if its slip is large in the
  ionosphere-free combination. Key `estimation.innovation_identification_unprompted_slip_m`, default 0 (off).
- **source:** the managing session's order of 2026-12-07; the specification
  `D:/GnssProcessorSupport/gates/ge_port_2026-12-06/NAMED_RESET_SPEC.md`, with its amendments.

**Outcome.** Written, default off, not built and not run. In the baseline of 2026-12-07 (136 starts of 5 h) GPS-only names 68
broken satellites and leaves them in, two systems 60. At 8 cm the key would reset 67 and 60 of them, with 7 and 1 that are not
broken. The counts use a stand-in for the filter's own estimate, which the log does not give; the first reading of the run
checks it.

## 2026-12-07: the key, the code and the unit cases

**Why.** The user is run as a moving receiver, so the position takes most of a break. The broken satellites left in show 1.3 to
5.9 sigmas, median 3.0, against a limit of 6. Each moves the position at once, by 3 to 4 cm in GPS-only and 1 cm in two systems
(median).

**The rule.** At a pass with no row over the limit:

| the satellite the innovations name | |
|---|---|
| not clear of the others, or already reset at this epoch | nothing, as without the key |
| the pivot | left in: it has no ambiguity to reset |
| slip not on two frequencies | left in: no size |
| ionosphere-free slip under the key | left in |
| ionosphere-free slip at the key or over | **reset**, as by the identification today |

**Dual frequency only:** a satellite with three phases counts as "not on two frequencies" and is never reset by this rule. The
reference users take two.

The quarter-cycle floor of the identification's own reset stands. 0.08 m is proposed: one cycle on both phases is 10.7 cm for GPS
and 10.9 cm for Galileo, and a step of the ionosphere is 0.

**Why the size and not the statistic.** A quiet receiver names steps of a few centimetres that are no break: 145_tong alone names
88 to 155. A wrong reset moves the position by under 0.1 cm (mean).

**Both edges.** The reset is one line of the default log, with the size, beside the lines every reset has ("Post-fit phase row
back" marks the return). A named satellite left in is one line too, with the reason. The run-end line of the identification counts
them.

**How to read that line.** Its "post-fit actions on the named satellite" hold the resets by this rule too. The resets after a row
over the limit are that number less the rule's own "reset". In the same way "left to the worst-row rule" holds those that the
quarter-cycle floor refused, where no worst row was acted on.

**Where.** The size and the decision are `identityIonosphereFreeSlip` and `decideUnpromptedReset` in
`filter/InnovationIdentification`. The response is `KalmanFilter::resetNamedUnprompted_`, called from `dispatchWorstRow_`. The reset
itself is unchanged. The network does not read the key.

**Neither parked key.** The pivot handover and the iteration stay off and untouched. The iteration turns this key off.

**Unit cases.** `tests/test_innovation_unprompted.cpp` (`InnovationUnprompted`, `InnovationUnpromptedFilter`,
`InnovationUnpromptedConfig`). Written, not yet run.

**Reading rule.** Section 7 of the specification as amended, written before the code: GPS-only and the two systems are judged
apart, on the 78 starts of 5 h that can change.
