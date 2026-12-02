# GL5U2: the fixing user on three carriers and its first fix (GL5U continued)

**STATUS**

- **id:** GL5U2
- **topic:** user-ar
- **status:** open
- **summary:** Card GL5U continued (GL5U at the size bar). Pre-registered 2026-12-02 at the managing session's order of
  14:44. Records: the three-carrier user on the network's L5 cascade products (it loses its holds: a third-carrier
  restart on the AR reference satellite refloats every satellite's L1/L2); the WTZZ00DEU arms of the network
  ionosphere repeated with the same-epoch sigma of card IOS; the design and the build of a time-correlated phase state
  at the user (a Gauss-Markov term per line of sight, the network's phase-colour state reused), with its truth-bed arms;
  the height of the CODE-product PPP witness.
- **dates:** 2026-12-02 (pre-registration; the cascade replay, section 1; the design, section 2).
- **knobs / posture:** none armed; every key default off.
- **code:** branch `user/gps-l5-2026-12-02` (card GL5U's), with card IOS's `bde47f9` merged (`a10e9a2`) and
  integration's `9460044` merged (`d9fd640`).
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_{ck_*_s2,ck6_*}`; tools in `runs_gps/_user/dfg/`.
- **source:** the managing session (`local_b007c645`), order of 2026-12-02 14:44 after card GL5U's three readings
  (a known ionosphere, an honest covariance, the network ionosphere at WTZZ).

**Outcome.** Open. On the network's L5 cascade products the three-carrier user holds 2.6 % of the time against dual's
54 %: the wire's three phase biases are consistent after the first hour, but each L5 settle or counter step on the AR
reference satellite releases the holds of every satellite and refloats its L1/L2. Candidate (a) of card GL5U (the
pivot's column kept, only that signal refloated) is the fix it points to. A time-correlated phase state is designed
(section 2) and not yet built.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 1. 2026-12-02: the three-carrier user on the network's cascade products

Products: the network worker's simulator run with L5 integers held (card GL5, `network.ring_fix.cascade`
`["G:L1C/L2W>L5Q"]` with its tree, odds gate, settle test and post-fit monitor, and the IIF band-5 class),
`_rap_gl5k1_s_2` (2 h) and `_rap_gl5k1_s_6` (6 h), both from 00:31:00; the user SZZ000SIM starts at the products'
first epoch (the network's own ignition). Engine `gnss_processor_gl5u1202h.exe`. Median 3D by hour:

| run | arm | hours 1 to 6 (cm) | first hold min | to 10 cm min | hold share | fixes |
|---|---|---|---|---|---|---|
| `_rap_ck6_d` | dual | 120.8 16.8 5.5 3.3 2.8 2.0 | 165.5 | 147.5 | 54.0 % | 370 |
| `_rap_ck6_t` | triple, U1 keys, `band5_unsettled_response` | 101.0 29.5 7.7 10.3 24.4 23.3 | 194.0 | 149.5 | 2.6 % | 19 |
| `_rap_ck6_e` | the same + `extra_signals`, `wl_from_float`, `ewl_decided_first`, `ewl_pivot_handover` | 101.0 27.5 7.3 10.9 22.5 24.0 | 193.5 | 149.0 | 2.8 % | 20 |

On the 2 h products no arm holds anything (`_rap_ck_{d,t,e}_s2`). The extra-wide lane (`ck6_e`): 90 calls, 21
admitted, 57 lanes held, 53 released as absent. The held integers cannot be graded with `tb_grade.py` on these
products (the user's ambiguities are in the network's datum, not the truth datum).

The wire. The geometry-free, ionosphere-free combination of the three phase biases,
(P_L5Q − P_L1C) − k (P_L2W − P_L1C) with k = 1.2262, against truth: on 23 of 32 satellites it moves 0.05 cm per epoch
(median) and about 1 cm over the run. Every step larger than 1 cm after the first hour (G07, G12, G26) comes with a
counter step on the record. The wire's biases are consistent with each other.

The user. Its stated 3D sigma jumps from about 3 cm to about 1 m at 203.5, 225.5, 251.5, 286.0 and 320.0 min. At each
jump an L5 phase re-enters with a fresh ambiguity (its bias just settled) or takes a counter-step reset, on satellites
that include the AR reference (G25 at second 278250; G24, G13, G12), and the engine logs "AR release: 9 satellite(s),
27 ambiguity key(s) refloated" with a `PARTNERREL` line ("one signal restarted while another carried on; refloating
all signals") on every satellite. A reset of the pivot's own column forces a handover (card GL5U, the reset path);
here the release and the partner refloat carry every satellite's L1/L2 along. On the float-L5 products of card GL5U's
replays this did not show, because the unsettled L5 phase was left out on nearly every epoch; the cascade's settled
flags let it in, and each settle or step is a restart.

The fix this points to, default off: an L5 restart on the pivot keeps the pivot column frozen and refloats only that
signal's single differences, with no handover (candidate (a) of card GL5U), and the partner refloat leaves the third
carrier out while `third_signal_float` decides the pairs on their primary bands. The end-to-end check is the rerun of
`_rap_ck6_{t,e}`.

## 2. Design: a time-correlated phase state at the user

Why. Card GL5U's sections of 2026-12-02: the right integer set is found 30 to 50 minutes before the float is sure of it;
with the ionosphere known to 2 cm the right set is found at 10.5 min and the first fix still waits 57 min; the odds are
over-confident below log-odds 5 with the 3 mm white phase noise and under-confident with the derived white inflation
(21.9 mm). The fixture's phase carries a Gauss-Markov term of 4.9 mm at zenith with tau 300 s, common to the bands, which
the user models as white.

**The state.** One band-common, phase-only Gauss-Markov term per satellite of the user (the line of sight's colour),
+1 on every phase row of the satellite and on no code row. This is the network's phase-colour state as it stands: the
family `StateFamily::PhaseColour` ("PCOL:", one column per bare satellite id in `phase_colour_indices_`), its birth in
the shared measurement model (`MeasurementModel::ensurePhaseColourStates`, which also records the satellite's
elevation) and its term in the one observation equation (`ObservationEquation.cpp`, `addPhaseColour`). `StateManager`
stays the one owner; no sibling state.

**What is new.**
1. A user key, `estimation.phase_colour_state` (default false, identical when off). It arms the family's birth in the
   single-receiver and consumer filter (the birth gate becomes the network key or the user key; with the user key off
   nothing changes, including a consumer whose copied configuration carries `network.phase_colour_state`).
2. The family's propagation in the user's filter: the family row gets a Gauss-Markov rule read only under the user key
   (the network does not use `StateManager`'s propagation for this family; it carries the estimate itself). In
   `StateManager::getTransitionMatrix`, F(i, i) = exp(−dt / tau); in `getProcessNoiseMatrix`,
   Q(i, i) = sigma(e)² (1 − exp(−2 dt / tau)), with sigma(e) = sigma_zen / sin(max(e, e_floor)) at the elevation the
   measurement model recorded. This keeps the state stationary at sigma(e)².
3. Its parameters: the user reads `network.phase_colour_sigma_zen_m`, `phase_colour_tau_s` and
   `phase_colour_elev_floor_deg` (defaults 0.005 m, 300 s, 20 degrees: the fixture's law). The truth-bed arms set the
   fixture's 0.0049 m and 300 s, the upper bound.

**Sigma and tau in the field, from the same run.** The statistic: the structure function of the user's own
between-satellite, ionosphere-free phase residual at lags k = 1 to K epochs, D(k) = E[(r(t + k) − r(t))²], over the run
so far, fitted as D(k) = 2 s_w² + 2 s_c² (1 − exp(−k dt / tau)): the white part s_w, the coloured part s_c (scaled to
zenith by the elevation law) and tau come out of one fit, with no past day. The colour is non-dispersive, so the
ionosphere-free combination keeps it whole while removing the ionosphere's own drift. Until the fit is formed (a burn-in
of a few tau), the state runs at the configured values. This part is a second step; the first build uses the configured
values only.

**Number of states.** One per GPS satellite in view (8 to 12 at the sim users, at most 14 at the field receivers);
pruned with the satellite (`prunePhaseColourStatesExcept`).

**Events (standing invariant 1).** The state is not zero-q and not stiff: it decays to its stationary prior in a few tau,
so a stale value cannot be carried past an event. The responses, decided before any run with it on:
- A cycle slip or a phase-bias reset refloats the ambiguity and keeps the colour state (the colour belongs to the line of
  sight, not the arc); the colour's prior bounds what the new ambiguity can absorb.
- A satellite absent longer than `phase_colour_max_gap_s` (900 s) is re-born from its stationary prior, as on the network.
- A pivot handover (BSSD) leaves the colour states as they are: each has its own prior, so the single differences stay
  regular and nothing is frozen.
- A hold constrains the ambiguities only; the colour stays float.
Each response is counted on a run-end line (born, re-born after a gap, pruned).

**Checks before the arms.** A unit case per edge (propagation at dt with the stationary variance; re-birth after a gap;
a slip that keeps the state); identical traces with the key off on the three truth-bed receivers.

**Arms.** Truth bed `_rap_tbl_{szz,s05,s10}` plus the key with the fixture's values; and the same plus the ionosphere
known to 5 cm. Reported in the form of card GL5U's known-ionosphere table: first fix, best set right from, time to 10
cm, and the calibration of the odds. If the odds become honest, the first fix should move toward the time the right set
is found; if not, the next coloured term is the code multipath (2 cm on L1 and 3 cm on L2 at zenith, tau 300 s), which
the same form can carry on the code rows.
