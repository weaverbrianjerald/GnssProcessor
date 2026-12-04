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
  the height of the CODE-product PPP witness; the pivot-anchored iono rows and their screen on the truth bed and at
  WTZZ00DEU. Sections closed at 13 (the managing session, 2026-12-03 17:05); continued in card GL5U3.
- **dates:** 2026-12-02 (pre-registration; the cascade replay, section 1; the design, section 2; the restart scope and its reruns, section 3; the phase-colour state and its truth-bed arms, section 4; smaller items, section 5; the WTZZ arms with the same-epoch sigma, section 6; steps A and A2, the offset and checks a to d, section 7; the pivot anchor and the re-key, section 8; the anchor at WTZZ, section 9; from disk before the next engine, section 10; the small screen and the noise form on one engine, section 11; the weighted small screen, section 12; the full covariance by state class, section 13).
- **knobs / posture:** none armed; every key default off.
- **code:** branch `user/gps-l5-2026-12-02` (card GL5U's), with card IOS's `bde47f9` merged (`a10e9a2`) and
  integration's `9460044` merged (`d9fd640`); keys `third_signal_restart_scope` (`22da94f`) and `phase_colour_state`
  (`233a08c`), test fixes `43700c3`; engine `gnss_processor_gl5u1202l.exe`; card IOS's `be33831` merged (`93bd283`); keys
  `ewl_rekey_on_reference_change` (`775c2f0`) and `network.closed_loop.iono_file_pivot_anchor` (`53f3db6`), engine
  `gnss_processor_gl5u1202p.exe`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_{ck_*_s2,ck6_*,ck6r_*,kr_*,tbp_*,tbpi_*,tbpw_*,io{p,w}{j,e}_*,a3{d,e,t,k}_*,tbi*,iopa_*,iopo_*}`;
  tools in `runs_gps/_user/dfg/` (`grade_ck.py`, `grade_tbi.py`, `calib.py`, `g2_integrity.py`, `anchor_grade.py`,
  `slant_steps.py`, `stages.py`, `tb_gates.py`).
- **source:** the managing session (`local_b007c645`), order of 2026-12-02 14:44 after card GL5U's three readings
  (a known ionosphere, an honest covariance, the network ionosphere at WTZZ).

**Outcome.** Open; continued in GL5U3. With `third_signal_restart_scope` the three-carrier user keeps the dual user's L1/L2 holds. Rows anchored to the pivot remove the truth bed's common ionosphere part and cut SZZ's time to 10 cm from 58 to about 20 min, every held integer right; at WTZZ00DEU, with the screen in its full-covariance form, the anchor gives first hold 60.0 against 64.0 min, time to 10 cm 21.0 against 21.0 and settles 0.5 cm worse (open). Ruling of 2026-12-03: the anchor, its screen and the row-error state stay built, default off, not armed.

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

## 3. 2026-12-02: the third-signal restart scope, and the rerun on the cascade products

Order of the managing session of 14:50. Key `estimation.ambiguity_resolution.third_signal_restart_scope` (commit
`22da94f`, default off, one ledger row, UNVALIDATED):
- The release rules. A third signal's key that begins or ends while the satellite's primary keys carry on (its first
  entry when its bias settles, a counter step, loss of lock on it alone, its phase leaving the update) requests no
  partner refloat and does not forget the satellite's held pairs (a `THIRDRESTART` line, a counter). A primary key that
  restarts still refloats every signal, the third included. This agrees with card L5T2's rule (loss of lock on L1 or
  L2 resets L5 with the pair; on L5 alone, L5).
- The pivot. A disturbance confined to the pivot's third-signal columns (per-band basis) keeps the pivot: the column is
  re-zeroed in place and that signal's single differences of the other satellites are refloated (initial ambiguity
  variance, value kept, a discontinuity recorded), with no handover (`PivotManager::thirdSignalRestartOnPivot_`).
- Unit suites `ThirdSignalRestartScope` (first entry of L5 on a non-pivot, loss of lock on L5 alone, loss of lock on
  L1 with L5 carried) and `ThirdSignalRestartPivot` (first entry on the pivot, a counter step on the pivot, the key
  off, an L1 restart on the pivot); a run-end line.

The wire, from the network worker (card GL5): the family-wide L5Q counter steps of `_rap_gl5k1_s_6` are the L5 band's
chain events. Bursts of cut releases (137 cascade links at minute 126, 195 at 248.5, 148 at 317, 171 at 353, 88 at 192)
drop the settled flags and step the counters, which re-settle minutes later; minute 129 also carries 10 re-references
of the L5Q family. The network's `network.ring_fix.cascade_rehost_keep` keeps a held third-band integer when the chain
re-hosts onto a held cascade link; its products `_rap_gl5kr_s_6` (engine `gnss_processor_gl5f.exe`) have 194 cut
releases against 3,275, with one wave of L5 counter steps left (222 to 227.5 min, a chain re-attachment of G06).

Engine `gnss_processor_gl5u1202l.exe` (sha256[:16] 08c4e98caf5214d8, both keys of this card; the state of section 4
off in these arms). Grades without truth (the network's datum): (a) the L1/L2 integers held in common with the dual
reference (`g2_integrity.py --one`, now reading the rotated resolver log too); (b) position and holds; (c) the
extra-wide-lane holds and their misfit while held (float extra-wide lane from the trace's single differences against
the held integer; one cycle is 5.86 m); (d) the partner refloats with and without a primary-signal event
(`grade_ck.py`).

| products | run | hours 1 to 6 (cm) | first hold min | to 10 cm min | hold share | fixes | (a) common, differing | (d) partner refloats; third-only restarts |
|---|---|---|---|---|---|---|---|---|
| `gl5k1_s_6` | `_rap_ck6_d` dual | 120.8 16.8 5.5 3.3 2.8 2.0 | 165.5 | 147.5 | 54.0 % | 370 | (reference) | |
| | `_rap_ck6_t` triple, scope off | 101.0 29.5 7.7 10.3 24.4 23.3 | 194.0 | 149.5 | 2.6 % | 19 | 108, 0 | 98 (all without a primary event); 0 |
| | `_rap_ck6r_t` triple, scope on | 101.0 13.7 5.4 3.5 2.9 2.0 | 163.5 | 148.0 | 54.6 % | 364 | 4,196, 0 | 0; 173 |
| | `_rap_ck6r_e` + extra-wide lane, scope on | 101.0 14.3 5.2 3.5 3.1 1.9 | 162.5 | 148.0 | 54.9 % | 367 | 4,196, 0 | 0; 173 |
| `gl5kr_s_6` | `_rap_kr_d` dual | 120.8 16.7 5.5 3.3 2.9 2.0 | 165.5 | 147.5 | 54.0 % | 370 | (reference) | |
| | `_rap_kr_t0` triple, scope off | 100.9 26.0 5.6 4.3 12.8 6.9 | 166.0 | 149.5 | 23.2 % | 164 | 1,554, 0 | 45 (all without); 0 |
| | `_rap_kr_t` triple, scope on | 101.0 14.9 5.6 3.5 2.9 1.9 | 160.5 | 148.0 | 55.4 % | 370 | 4,196, 0 | 0; 80 |
| | `_rap_kr_e` + extra-wide lane, scope on | 101.0 15.2 5.3 3.5 3.0 1.9 | 160.5 | 147.5 | 55.4 % | 370 | 4,196, 0 | 0; 80 |

(a) With the scope on, the three-carrier user holds every L1/L2 link-epoch the dual reference holds (4,196) plus 62 to
92 more, none on a differing integer. (b) Position and hold share are not below dual in any hour; hour 2 is better (13.7
to 15.2 against 16.7 cm), the first hold 2 to 5 minutes sooner. (c) Extra-wide-lane holds: `ck6r_e` 46 (median 17.2
min held, longest 50.5, 942 minutes in all, 42 releases as absent, largest misfit while held 0.047 cycle); `kr_e` 36
(median 27.8 min, longest 61.5, 1,028 minutes, 32 released as absent, largest misfit 0.000 cycle); none off by half a
cycle. The releases are reference changes (the re-keying owed from card GL5U). (d) No partner refloat in a scoped run;
the pivot was kept 5 times on `gl5k1` (32 single differences refloated) and never needed on `gl5kr`. No L5 integer is
held under `third_signal_float` (L5 is held only through the extra-wide lane), so the L5 post-fit residual while held is
the extra-wide-lane misfit above; the trace leaves the per-satellite residual blank under BSSD (every row is a single
difference).

The network's re-host keep alone (`kr_t0`) halves the restarts (45 partner refloats against 98) but leaves the user at
23 % hold share; the user's scope alone (`ck6r_t`) restores dual on the old products. Both together reach dual with the
extra-wide lanes held about half an hour each.

## 4. 2026-12-02: the user's time-correlated phase state, and its truth-bed arms

GO of the managing session (14:54) with four conditions: no gap constant (the state is pruned with its satellite and
re-born from its stationary prior); the elevation in Q is the current epoch's; the predict applies F to the state as
well as to the covariance; the configured values are a truth-bed instrument only. Key `estimation.phase_colour_state`
(commit `233a08c`, default off, one ledger row, UNVALIDATED, built with section 3's key in the same engine):
- The user's flag `GnssConfig::userPhaseColourState`, set in the single-receiver filter and on the closed-loop
  consumer derived from a network configuration (`deriveClosedLoopConsumerConfig`), never on the producer. The family's
  birth gate, the measurement model's birth and the observation term read it besides `network.phase_colour_state`.
- The Gauss-Markov propagation in `StateManager`, under the flag only: F = exp(−dt / tau) on the state and the
  covariance; Q = sigma(e)² (1 − exp(−2 dt / tau)) at the elevation recorded this epoch; birth and re-birth at sigma(e)².
- Limitation found by the unit cases: the single-receiver loader does not read the `network` section, so a
  single-receiver user takes the defaults (5 mm, 300 s, 20 degrees); a network-mode consumer reads them (the truth-bed
  runs' run-end line: sigma_zen 0.0049 m, tau 300 s, 23 states born, 14 pruned at SZZ). Keys of the user's own come with
  the same-run fit (section 2, second step).
- Unit suites `UserPhaseColour` (the predict decays the estimate by exp(−k dt / tau) and returns the variance to
  sigma(e)² from above and below; the stationary variance follows the epoch's elevation; the law and its floor; key off:
  identity and no noise) and `UserPhaseColourNetwork` (the producer never arms it, its derived consumer does).

Arms on the truth bed with the fixture's colour (4.9 mm at zenith, 300 s, floor 20 degrees): `_rap_tbp_*` (6 h, against
`_rap_tbl_*`), `_rap_tbpi_*` (with the ionosphere known to 5 cm, 2 h, against `_rap_tbi05_*`) and `_rap_tbpw_*` (the
state with the fixture's 0.5 mm white phase noise in place of the user's 3 mm). Every held integer is right in every
arm. s1/n is the searched set's squared norm per pair on searches whose best set is right, before the first fix
(1 when the stated covariance is honest).

| receiver | arm | first fix min (satellites) | best set right for 10 min from | to 10 cm min | log-odds < 5: right / wrong | s1/n |
|---|---|---|---|---|---|---|
| SZZ | today (`tbl`) | 69.5 (5) | 38.5 | 61.5 | 13 / 65 | 3.79 |
| SZZ | state (`tbp`) | 88.5 (5) | 38.5 | 85.5 | 25 / 65 | 0.45 |
| SZZ | state, 0.5 mm white (`tbpw`) | 56.5 (6) | 43.0 | 56.5 | 15 / 74 | 3.22 |
| S05 | today | 62.5 (7) | 16.0 | 23.5 | 29 / 15 | 0.81 |
| S05 | state | 76.0 (7) | 16.0 | 23.5 | 56 / 15 | 0.34 |
| S05 | state, 0.5 mm white | 64.5 (7) | 16.0 | 57.5 | 45 / 14 | 0.55 |
| S10 | today | 75.0 (6) | 25.5 | 56.5 | 36 / 44 | 1.53 |
| S10 | state | 91.0 (6) | 25.0 | 34.0 | 56 / 30 | 0.42 |
| S10 | state, 0.5 mm white | 79.0 (6) | 30.0 | 37.0 | 35 / 40 | 0.43 |
| SZZ | ionosphere 5 cm (`tbi05`, 2 h) | 57.5 (6) | 10.0 | 58.0 | 46 / 10 | 2.95 |
| SZZ | + state (`tbpi`) | 54.0 (6) | 12.0 | 28.0 | 42 / 14 | 1.79 |
| S05 | ionosphere 5 cm | 51.0 (7) | 8.0 | 17.0 | 16 / 4 | 0.36 |
| S05 | + state | 53.0 (7) | 10.0 | 11.0 | 24 / 7 | 0.22 |
| S10 | ionosphere 5 cm | 63.0 (6) | 21.0 | 44.0 | 34 / 33 | 2.04 |
| S10 | + state | 61.5 (5) | 20.5 | 41.5 | 34 / 21 | 1.20 |

The calibration of the odds (`calib.py`, fraction of best sets right by log-odds bin 0 to 1, 1 to 2, 2 to 3, 3 to 4,
4 to 5; the formal values 0.50, 0.73, 0.88, 0.95, 0.98; every search at 5 or above right in every group):

| group | 0 to 1 | 1 to 2 | 2 to 3 | 3 to 4 | 4 to 5 |
|---|---|---|---|---|---|
| today (`tbl`, 2,121 searches) | 0.26 | 0.27 | 0.50 | 0.67 | 0.65 |
| state (`tbp`) | 0.35 | 0.37 | 0.73 | 0.89 | 1.00 |
| state, 0.5 mm white (`tbpw`) | 0.18 | 0.52 | 0.41 | 0.68 | 0.83 |
| ionosphere 5 cm (`tbi05`, 690) | 0.53 | 0.82 | 0.73 | 0.68 | 0.81 |
| ionosphere 5 cm + state (`tbpi`) | 0.29 | 0.73 | 1.00 | 1.00 | 1.00 |

Readings.
- With the user's 3 mm white noise, the state brings the odds close to the formal values (and with the ionosphere known,
  at or above them from log-odds 1), and s1/n falls from between 0.81 and 3.79 to between 0.34 and 0.45: the stated covariance is now
  larger than the error, not smaller. The 3 mm white noise, six times the fixture's, carries part of the colour twice.
- With the fixture's 0.5 mm white noise the odds swing back to over-confident at SZZ (s1/n 3.22), so the colour term
  alone does not account for everything coloured on this bed; the code multipath (2 cm on L1, 3 cm on L2 at zenith,
  tau 300 s) is the next term the same form can carry on the code rows.
- At the inherited level the first fix moves later with the honest-to-pessimistic state alone (13.5 to 19 minutes), and
  about the same with the ionosphere known to 5 cm (−3.5 to +2 minutes), while the time to 10 cm improves where the
  ionosphere is known (SZZ 58.0 to 28.0, S05 17.0 to 11.0, S10 44.0 to 41.5 min). The first fixes hold 5 to 7
  satellites; partial effects by elevation were not separated.
- The hypothesis that an honest covariance moves the first fix toward the time the right set is found is not met at
  this level: an honest covariance stops the over-confident odds (the wrong sets below 5) but also reports how little
  the float knows in the first hour. The gain it shows is the float's: with the ionosphere known, 10 cm in 11 to 42
  minutes.

## 5. 2026-12-02: smaller items

- The CODE-product PPP witness's height (card GL5U, section of the ionosphere): WTZZ's RINEX header carries
  `ANTENNA: DELTA H/E/N` 0.2840 0 0, and the PPP (`_rap_agu3_pppGps0_<doy>_wtzz`) moves its a priori from the marker to
  the antenna reference point ("Applied antenna H/E/N offset ... marker -> ARP") and writes the ARP in
  `state_trace.csv`, while the reference coordinate is the marker. The 24 to 30 cm up offset is the 28.4 cm antenna
  height plus the float PPP's own vertical error (−4.5 to +1.6 cm after convergence).
- The WTZZ arms with the same-epoch sigma of card IOS (`_rap_io{p,w}e_<doy>_wtzz`, made) are held at that card's
  request: its pooled-scale form failed its own tail bar and is being rebuilt on the per-satellite plane form. `bde47f9`
  is merged in this branch with its key off; the arms run when the new commit arrives, against the table arms on the
  same engine.

## 6. 2026-12-02: the network ionosphere at WTZZ with the same-epoch sigma of card IOS

Card IOS's corrected commit `be33831` (each satellite's own prediction interval in the plane form, a row needing 6 sites;
the pair form unchanged) merged as `93bd283` over `bde47f9`; engine `gnss_processor_gl5u1202o.exe` (sha256[:16]
abe8523734bfb559). Twenty arms on that one engine: the table arms re-run (`_rap_io{p,w}j_<doy>_wtzz`, card IOF's
30-degree settings and tables) and the same with `network.closed_loop.iono_file_sigma_form` = "epoch"
(`_rap_io{p,w}e_<doy>_wtzz`), so the two readings differ by the sigma alone. The re-run table arms are identical to the
`int1201u` arms of card GL5U (both traces, days 143 and 145). Arm / control (`agu3_rpbx`), all exit 0:

| day | arm | first hold min | to 10 cm min | to 5 cm min | settled cm | hold share after hour 1 % |
|---|---|---|---|---|---|---|
| 143 | pair, table / epoch | 65.5 / 65.5 | 21.0 / 21.0 | 49.0 / 49.5 | 1.2 / 1.3 | 94.6 / 95.4 |
| 143 | plane, table / epoch | 76.5 / 75.0 | 40.0 / 19.0 | 70.0 / 64.0 | 1.9 / 1.5 | 86.2 / 87.5 |
| 143 | control | 133.5 | 46.0 | 122.0 | 4.6 | 38.8 |
| 144 | pair | 61.5 / 62.0 | 13.5 / 13.5 | 17.0 / 22.0 | 2.4 / 2.1 | 95.8 / 97.5 |
| 144 | plane | 59.0 / 59.5 | 14.0 / 22.0 | 41.0 / 41.0 | 2.4 / 2.0 | 100.0 / 100.0 |
| 144 | control | 60.0 | 25.5 | 43.0 | 3.2 | 38.3 |
| 145 | pair | 65.0 / 64.5 | 42.0 / 41.5 | 64.5 / 64.0 | 1.9 / 1.8 | 95.0 / 95.4 |
| 145 | plane | 103.0 / 101.0 | 68.5 / 70.0 | 86.5 / 86.5 | 2.4 / 2.0 | 64.2 / 65.8 |
| 145 | control | 101.0 | 70.0 | 100.5 | 1.8 | 65.8 |
| 146 | pair | 62.5 / 64.0 | 18.5 / 18.5 | 35.0 / 35.0 | 1.3 / 1.3 | 97.1 / 95.8 |
| 146 | plane | 71.0 / 71.0 | 17.0 / 17.5 | 34.5 / 34.5 | 1.6 / 2.0 | 90.8 / 90.8 |
| 146 | control | 89.0 | 36.5 | 76.5 | 2.0 | 75.8 |
| 147 | pair | 58.5 / 59.0 | 30.5 / 30.5 | 54.0 / 40.0 | 1.9 / 1.7 | 97.5 / 97.5 |
| 147 | plane | 60.0 / 64.0 | 30.5 / 30.5 | 57.0 / 54.5 | 2.8 / 3.3 | 100.0 / 96.7 |
| 147 | control | 80.0 | 59.5 | 70.5 | 2.6 | 83.3 |

Medians over the five days, time to 10 cm: pair 21.0 with either sigma; plane 30.5 with the table, 22.0 with the epoch
sigma; control 46.0. Time to 5 cm: pair 49.0 (table) and 40.0 (epoch); plane 57.0 and 54.5; control 76.5. No held
integer differs from the control's in any of the ten epoch arms (`g2_integrity.py --one`). Over the epochs at which an
epoch arm holds a satellite the control does not, its median 3D error is 0.9 to 2.7 cm against the control's 1.5 to
6.8 cm.

The sigma's tail, from the run-end line (corrections applied beyond 2 and 3 sigma; about 950 to 1,100 rows a run):

| day | pair table | pair epoch | plane table | plane epoch |
|---|---|---|---|---|
| 143 | 0 / 0 | 13 / 0 | 200 / 83 | 75 / 42 |
| 144 | 1 / 0 | 1 / 0 | 53 / 10 | 31 / 14 |
| 145 | 1 / 0 | 1 / 0 | 91 / 1 | 63 / 25 |
| 146 | 2 / 1 | 4 / 1 | 1 / 1 | 29 / 11 |
| 147 | 2 / 0 | 4 / 2 | 11 / 0 | 0 / 0 |

The pair's epoch sigma holds its tail (at most 2 beyond 3 sigma a day). The plane's epoch sigma is tighter in the bulk
than the table but its 3-sigma tail still runs at 1 to 4 % of rows on four days (0.3 % nominal), on a few satellites
(G26, G28 and G29 on day 145; card IOS names G29 and G25 as the user's own slant states against the network).

The binding refusal between 10 cm and the first hold (`wait_10cm_to_hold.py`, the trace's ending per epoch):

| arm | 10 cm at | first hold at | endings in between |
|---|---|---|---|
| pair epoch, day 143 | 21.0 | 65.5 | ratio_low 87, pair_frac 1, fixed 1 (89 epochs) |
| plane epoch, day 143 | 19.0 | 75.0 | ratio_low 111, fixed 1 (112) |
| pair epoch, day 147 | 30.5 | 59.0 | ratio_low 35, success_rate 14, pair_frac 7, fixed 1 (57) |
| plane epoch, day 147 | 30.5 | 64.0 | ratio_low 36, success_rate 30, fixed 1 (67) |
| control, day 147 | 59.5 | 80.0 | ratio_low 24, success_rate 14, pair_frac 2, fixed 1 (41) |

Between the 10 cm and the first hold the ratio test ends most epochs, with the success-rate test behind it on day 147.
On the truth bed (card GL5U, the ratio test) an honest odds test at the inherited level fixed at the same epoch as the
ratio, so this wait is the float's evidence, not the form of the test.

## 7. 2026-12-02: steps A and A2, the offset in the floats, and checks a to d

The managing session's rulings of 16:49, 16:59 and 17:08. Step A: cold starts at 03:00 for 3 h of the three-carrier
user on the restart-free cascade products `_rap_gl5kr_s_6`, engine `gnss_processor_gl5u1202o.exe`, arms
`_rap_a3{d,e,t}_{szz,s05,s10}` (dual; triple with the extra-wide lane decided first; triple without it):

| receiver | dual first hold / 10 cm / share | triple + extra-wide lane | triple without it |
|---|---|---|---|
| SZZ000SIM | 74.0 min / 69.5 min / 58.9 % | 71.5 / 69.5 / 60.3 % | 93.0 / 71.5 / 48.3 % |
| S05000SIM | 68.5 / 65.0 / 61.9 % | 63.5 / 63.0 / 64.7 % | 64.0 / 63.5 / 64.4 % |
| S10000SIM | 109.5 / 43.0 / 39.2 % | 107.5 / 46.0 / 40.3 % | 107.5 / 45.0 / 40.3 % |

No L1/L2 integer differs from the dual arm's in any arm (`g2_integrity.py --one`). SZZ is the held-out evidence (gain
2.5 min); on the truth bed S05 and S10 are users like SZZ, so step A2's readings at all three count; the caveat of
step A (S05 and S10 are network stations there) applies to network products only. The triple without the extra-wide
lane is not a candidate posture.

Step A2: the truth bed with the ionosphere known (`make_iono_truth.py`, the fixture's slant delay plus white noise of 2
or 5 cm, `iono_file_combine` single), the triple user (`_rap_tbie{02,05}_*`) and the dual (`_rap_tbi{02,05}_*`):
first fix 23.0 and 25.5 min (triple) against 60.5 and 51.0 (dual) at S05, 23.0 and 27.0 against 63.0 at S10, 54.5 and
55.5 against 57.0 and 57.5 at SZZ. Every held integer right. At SZZ the narrow lane waits on the ratio test with s1/n
3.2 (squared norm per pair of the right best sets before the first fix; 1 when the covariance is honest).

**The offset in the floats** (`fam_fit.txt`). Each satellite's float single difference minus truth, in metres on L1C,
L2W and L5Q, fits range + alpha * iono (alpha 1, 1.647, 1.793) to 0.7 mm or better. The ionosphere part is common to
every satellite of the epoch: SZZ -1.3 to -2.7 cm, S10 -2.7 to -5.0 cm. The range part grows at low elevation (to about
-11 cm). The mechanism of the common part: the iono-file rows leave the pivot out (card IOF section 12) and difference
the active satellites against the highest one, so they carry n - 2 of the n - 1 between-satellite differences, and the
common shift of every satellite against the pivot stays free. A code bound at 0.32 m leaves s1/n unchanged (3.22, 0.55,
0.44 at SZZ, S05, S10). With the pivot G05 excluded at SZZ, the triple fixes at 37.5 min and the dual at 57.5. The S10
three-carrier hold loss of step A: every best set right; the floats carry the common offset (about 0.2 cycle) and the
pair test and the ratio test refuse.

**Checks a to d** (beside the build, the order of 17:16):

- (a) The user's estimated wet delay minus truth: within about 2 cm after 15 minutes at all three receivers (SZZ -1.8 to
  +0.3 cm); the stated sigma of the wet delay is not written by the consumer's trace, so the reading against it is not
  made.
- (b) The range part against elevation with the pivot's share removed: a mapping-function fit explains little of it,
  and S05 and S10 show a range scatter like SZZ's, so the range part is not specific to SZZ.
- (c) SZZ with a 20 degree mask, the ionosphere known to 2 cm: dual s1/n 1.41 (3.28 at 15 degrees) but first fix 76.0
  min and 10 cm at 88.5 (57.0 and 58.0 at 15 degrees); triple s1/n 2.71, first fix 53.5, 10 cm at 84.5. Every held
  integer right. (The truth grader re-based the wind-up only after a gap; with the 20 degree mask G12 first appears with
  a truth wind-up of +0.84 cycle and read as wrong; `tb_gates.py` and `tb_grade.py` now re-base at the first epoch of
  each arc too, and every earlier grade is unchanged.)
- (d) What differs at SZZ in the fixture: the fixture is of one kind at every receiver (phase colour rms 9.1 to 10.0
  mm, accumulated wind-up). SZZ is at 28.5 degrees north with a higher ionosphere (median slant 8.54 m against 5.94 and
  6.90 m at S05 and S10) but similar ionosphere rates and wet-delay variability. S05's standing 4 to 5 cm is height
  scatter (height standard deviation 4.2 cm against 2.2 cm at SZZ).

No model term is named at SZZ by a to d.

## 8. 2026-12-02: the rows anchored to the pivot and the re-key of the extra-wide-lane holds, one engine

The order of 17:16 (conditions 1 to 5) and step B of 16:49. Two keys, default off, ledger rows UNVALIDATED, built in
one engine `gnss_processor_gl5u1202p.exe` (sha256[:16] c5d49e85c69cb903): `ewl_rekey_on_reference_change` (`775c2f0`)
and `network.closed_loop.iono_file_pivot_anchor` (`53f3db6`). Debug suite on the touched suites: 111 passed, 13
skipped (the existing skips of ConfigAskedVsInEffectNetwork), 0 failed. Keys off: `_rap_iopo_143_wtzz` on the new
engine equals `_rap_iope_143_wtzz` byte for byte (both traces and the iono-file trace).

**The anchor.** Each active satellite becomes a row against the pivot through its frozen slant value,
z = (c_s - c_p) - (x_s - x_p), covariance sigma_s^2 I + sigma_p^2 11^T. Unit case: the information equals that of the
undifferenced corrections with one free common level per epoch. Before anchoring, the pivot's correction is screened in
the symmetric form: each satellite's correction minus its state against the epoch's common level over every satellite
with a correction (the pivot through its frozen value), the cross-section test of `network/qc/CrossSectionTest.hpp`
(median and MAD, Student t tail pooled over 10 epochs, alpha 1e-3). A missing or refused pivot, or fewer than 8 values,
falls back to today's rows, counted. A change of pivot re-anchors, counted; unit case: the posterior differences and
their variances do not move at a hand-over.

**The truth bed with the anchor** (`_rap_tbiea{02,05}_*` triple, `_rap_tbia{02,05}_*` dual, each a copy of its step
A2 arm with the key alone): every held integer right in all 12 arms (0 held samples off).

| arm | first fix min, A2 / anchored | to 10 cm min | s1/n |
|---|---|---|---|
| triple, 2 cm, SZZ | 54.5 / 53.0 | 58.0 / 20.5 | 3.20 / 3.02 |
| triple, 2 cm, S05 | 23.0 / 22.5 | 17.0 / 17.0 | 0.41 / 0.42 |
| triple, 2 cm, S10 | 23.0 / 22.5 | 23.0 / 22.5 | 1.74 / 1.66 |
| triple, 5 cm, SZZ | 55.5 / 54.0 | 21.5 / 19.5 | 3.09 / 3.01 |
| triple, 5 cm, S05 | 25.5 / 25.0 | 23.5 / 17.0 | 0.39 / 0.41 |
| triple, 5 cm, S10 | 27.0 / 26.5 | 23.0 / 22.5 | 1.58 / 1.47 |
| dual, 2 cm, SZZ | 57.0 / 55.5 | 58.0 / 19.5 | 3.28 / 3.18 |
| dual, 2 cm, S05 | 60.5 / 61.0 | 23.5 / 17.0 | 0.71 / 0.70 |
| dual, 2 cm, S10 | 63.0 / 63.0 | 39.0 / 30.0 | 2.19 / 2.16 |
| dual, 5 cm, SZZ | 57.5 / 55.0 | 58.0 / 13.5 | 2.95 / 2.79 |
| dual, 5 cm, S05 | 51.0 / 50.0 | 17.0 / 15.5 | 0.36 / 0.39 |
| dual, 5 cm, S10 | 63.0 / 63.0 | 44.0 / 30.0 | 2.04 / 1.89 |

The ionosphere part against its stated sigma (`anchor_grade.py`, `anchor_grade_a2.txt`; the user's slant state error
against truth, its part common to the satellites of the epoch, at 15, 30 and 45 minutes; it equals the family fit's
ionosphere part to 0.2 cm where both exist):

| arm | common part, A2 (cm) | common part, anchored (cm) | stated sigma, anchored (cm) |
|---|---|---|---|
| triple, 2 cm, SZZ | -1.7, -0.8, -2.4 | +0.1, -0.1, +0.3 | 0.8 |
| triple, 2 cm, S05 | +0.7, +1.9, +1.1 | -0.1, -0.3, -0.2 | 0.7 to 0.9 |
| triple, 2 cm, S10 | -4.1, -4.5, -3.8 | -0.1, -1.3, -1.1 | 0.7 to 0.9 |
| dual, 2 cm, SZZ | -8.4, -3.9, -6.5 | +0.2, -0.2, +0.4 | 0.9 to 1.0 |
| dual, 2 cm, S10 | -2.4, -6.5, -3.8 | -0.2, -1.6, -1.2 | 0.8 to 1.1 |
| triple, 5 cm, SZZ | -1.3, -0.5, -2.4 | -0.1, -0.3, +0.3 | 1.1 to 1.4 |
| dual, 5 cm, S10 | -2.4, -5.7, -3.3 | -1.2, -2.0, -1.2 | 1.1 to 1.6 |

Without the anchor the common part runs to -8.4 cm against a stated 2.5 to 4.3 cm (dual SZZ at 45 minutes: 1 of 9
satellites within 2 sigma). Anchored, at SZZ and S05 it is within 0.4 cm and every satellite within 2 sigma; at S10 it
is -1.1 to -2.0 cm from minute 30 against a stated 0.7 to 1.6 cm (4 to 7 of 7 or 8 satellites within 2 sigma), a part
the anchor does not remove. The anchor's run-end lines: anchored 211 epochs at SZZ (29 epochs with fewer than 8 values
fell back), 240 at S05 and S10, 0 pivots refused, re-anchored at each of the runs' 0 or 1 hand-overs.

Reading. The anchor takes the common ionosphere part out of the floats and with it most of the wait to 10 cm (SZZ 58
to 13.5 to 20.5 min), but the first fix moves 0.5 to 2.5 min and s1/n at SZZ stays at 3.0: the common part was not
what over-disperses SZZ's narrow-lane odds. What remains in the floats there is the range part (to about -11 cm at low
elevation, section 7).

**The re-key** (step A's cold starts rerun, `_rap_a3k_*`, and the cascade replay, `_rap_kr_k`, each a copy with the key
alone): the L1/L2 integers equal step A's in every link-epoch (SZZ 1,890, S05 2,469, S10 1,580 held in common with the
dual; the replay 4,493 with `_rap_kr_e`, 0 differ); first hold, time to 10 cm and hold share unchanged; 3D differences
at most 0.7 mm, starting at or after the first re-key. The extra-wide lanes: the same held segments for the same minutes
(SZZ 25 segments, 670 min; S05 23, 814; S10 22, 760; replay 36, 1,028), now decided 18, 9, 11 and 23 times instead of
25, 23, 22 and 36, with 8, 15, 13 and 15 segments carried at a change of reference; absent releases 13, 5, 5 and 17
instead of 21, 20, 18 and 32; every hold within 0.002 cycle of its float. Without the key a lane released as absent
was decided again in the same epoch, so the re-key changes the bookkeeping and the count of decisions, not the holds.
(`grade_ck.py` now follows an EWLREKEY line: it closes the old keys and opens the new one.)

## 9. 2026-12-02: the anchor at WTZZ00DEU, pair form, same-epoch sigma

Arms `_rap_iopa_<doy>_wtzz` (days 143 to 147), each a copy of `_rap_iope_<doy>_wtzz` (section 6) with the anchor
alone, engine `gnss_processor_gl5u1202p.exe`, all exit 0. No held integer differs from today's pair arms or from the
control `agu3_rpbx` on any day (`g2_integrity.py --one`). The anchor never engaged: the run-end line reads anchored 0
epochs, fallbacks too few 355 or 356 a day, refused 0, and on days 143 and 145 both traces equal the `iope` arms byte
for byte (on every day the held sets are the same). At card IOF's 30 degree cut the pair form has a median 5 and at most
6 GPS corrections per epoch (`iono_file_trace.csv`: the rest low elevation or missing), below the 8 values the
cross-section screen needs (`kCrossSectionMin`). From the same traces, a 15 degree cut would give a median of 8, at
least 8 in 191 to 193 of 360 epochs a day.

The baseline of the count card IOF sections 11 and 12 worried about, on today's pair arms (`slant_steps.py`,
`slant_steps_iope.txt`: a satellite's one-epoch change of the user's slant state minus the epoch's median change,
beyond 3 cm, from minute 10): 1 or 2 pivot changes a day, 1 to 3 steps at them, none on a satellite with a row; on
satellites not held and without a row 289 to 393 a day; on satellites not held with a row 2 to 6; on held satellites
with a row 0 to 90 (day 145: 90). The anchored arms' counts are the same (identical runs). The WTZZ reading of the
anchor waits on a decision: a 15 degree cut with its own controls on the same engine, or a screen for fewer than 8
values.

## 10. 2026-12-02: from disk, before the next engine (items e, f, g, the 5 cm reading, the small screen)

The managing session's orders of 21:05 and 21:35.

**Time to 5 cm** (section 8's anchored arms, `closed_loop_trace.csv`). The anchor leaves the standing level at S05 and
S10 where it was: median 3D by 20 minutes from minute 20 to 120 at S05 dual 3.1 5.0 2.1 3.4 3.1 cm without and 3.1 4.9
2.4 3.5 3.0 cm with it; at S10 dual 12.7 7.7 2.2 4.1 3.8 and 10.3 7.5 2.1 3.9 3.6 cm. Share of minutes 30 to 120 under
5 cm: S05 81 and 82 %, S10 55 and 53 %; the last epoch at or above 5 cm before minute 120 is the same (S05 115.0, S10
118.0). The later or missing 5 cm times are thresholds on a standing 2 to 4 cm level with excursions to 5 cm.

**e. The range part is the float height error, not the wet delay** (`range_vs_wet.py`, `range_vs_wet.txt`). Every 5
minutes from minute 10 to 120, the satellites' range part (single differences against the pivot) regressed on the
wet mapping function: median fitted zenith -0.2 cm (SZZ), +0.2 (S05), -0.6 (S10) against a wet-delay error of -0.2,
-0.2, +0.6 cm (`rt_engine.log` zwd= minus truth), correlation -0.13 to +0.20. The zenith fits of -2.2 to -3.3 cm at
SZZ in minutes 15 to 50 are the height pattern projected on the mapping function: a sin(e) regressor follows the
trace's up error (minutes 10 to 50: r +0.75 at SZZ, +0.81 anchored, +0.55 S10, +0.23 S05) and takes SZZ's range rms
from 3.6 to 1.6 cm. The next engine writes the wet delay's stated sigma beside its estimate on the user's epoch log
line (`zwd_sd=`, reporting only).

**g. The up error over its stated sigma before the first fix** (minutes 10 to 50, `g_up_sigma.txt`): without a
constraint (`_rap_tbl_*`) rms 1.59 (SZZ), 0.46 (S05), 1.94 (S10); dual, ionosphere known to 2 cm, 1.28, 0.69, 1.97;
triple 1.45 and anchored 1.27 at SZZ. SZZ is not the receiver whose float height is least consistent with its sigma
(S10 is), and the order of the three does not follow s1/n (SZZ 3.2, S10 1.7 to 2.2, S05 0.4). The float position is
therefore not what over-disperses SZZ's narrow-lane odds. **Open: SZZ's s1/n of 3** (the right best sets' squared norm
per pair before the first fix, three times the honest value; not the common ionosphere part (section 8), not the wet
delay (e), not the float position (g)). This line of inquiry ends here.

**f. S10's remaining common part** (-1.1 to -2.0 cm against a stated 0.7 to 1.6 cm, section 8). The truth bed's
corrections are white per satellite and epoch (`make_iono_truth.py`: one Gaussian draw per row, one seed), and the 5 cm
arms carry the 2 cm draws scaled by 2.5; the part does not scale (dual: -0.2, -1.6, -1.2 against -1.2, -2.0, -1.2 cm),
so it does not come from the drawn errors. Its onset is not S10's pivot hand-over (G31 to G03 at minute 65.5;
`f_s10_onset.txt`): under pivot G31 the part wanders -0.1 to -1.6 cm from minute 20 and fades by minute 50 (2 cm arms;
the 5 cm dual -0.5 to -2.8 cm). **Open**; no hand-over term is built.

**The small screen** (`network/qc/CrossSectionTest`: `crossSectionSmallPush`, `crossSectionSmallTest`). A null
simulation of Gaussian values at alpha 1e-3 with the tested value against the median and MAD of its own epoch flags
3.2e-2 at 3 values, 4.8e-3 at 4, 6.3e-3 at 5, 1.5e-3 at 7, 3.9e-4 at 8; against a MAD pooled over 10 epochs of
deviations from each epoch's median, 1.1e-2 to 8.4e-2 (the median value's own deviation is zero). The screen is
therefore the externally studentized form: T = (x_id - mean of the epoch's others) / (s sqrt(1 + 1/m)), s^2 the
pooled variance of the others about their epoch means over the last 10 epochs with the tested id left out of every
epoch, nu = the sum of (m_e - 1), refused at |T| > t(nu; 1 - alpha / 2). Under the Gaussian null T is exactly t(nu)
(the pooled variance about the epoch means is independent of the means); simulated 0.92e-3 to 1.09e-3 for 3 to 8
values and every pool fill (Monte Carlo standard deviation about 0.03e-3). Minimum 3 values: two others give a centre
and this epoch alone one degree of freedom; at nu = 1 (critical value 636) the test has no power and gains it as the
pool fills (nu 10 to 60 after 10 epochs of 3 to 8 values). In the anchor every satellite with a correction is tested in
the same pass, each left out of its own centre and scale; a refused satellite other than the pivot loses its row for
the epoch and leaves the pivot's centre and scale (one pass, no iteration), its refusal and its return counted. The
per-epoch family rate is about the number of satellites times alpha (5 to 9 GPS satellites: 5e-3 to 9e-3). The
network's median-and-MAD functions are unchanged. Consecutive epochs of real corrections are correlated, so the pool's
nu overstates the independent information there and the refused share may exceed alpha; a refusal falls back to
today's rows and is counted. The rule for the WTZZ report: a refused share beyond alpha by more than three binomial
standard deviations makes the remedy nu reduced by the run's own correlation time, never a factor.

## 11. 2026-12-03: the small screen and the noise form on one engine (truth bed, WTZZ pair and plane)

Branch `user/gps-l5-2026-12-02` with the merge round's tip `int/2026-12-01` 85488fe (`5ce4641`) and card IOG step 2,
`user/iono-row-gm-2026-12-03` 55b0a97 (`9725d1e`); commits `0fe04e1` (the small cross-section test), `5730ca6` (the
anchor's screen on it, every satellite tested in one pass) and `978c2d7` (`zwd_sd` on the epoch log line). Engine
`gnss_processor_gl5u1203c.exe` (sha256[:16] 88a5c8cd7de13ea7), default build (a unity build of the tip fails on two
helpers of `NetworkIonoSameEpoch.cpp` and `NetworkIonoConstraint.cpp` sharing a batch; integration's fix pending).
Named tests 70 of 70. Keys off: `_rap_iopq_143_wtzz`, `_rap_iowq_143_wtzz` and `_rap_tbieq02_szz` equal
`iope_143`, `iowe_143` and `tbie02_szz` byte for byte (both traces and the iono-file trace). Every arm carries
`files.enable_product_parse_cache` (card EPC: no output change).

**Truth bed** (`_rap_tbieb{02,05}_*`, `_rap_tbib{02,05}_*`, copies of section 8's anchored arms): every held integer
right in all 12. Anchored 239 to 240 of 240 epochs (the pivot refused once in the first epochs at SZZ and S05). First
fix within 0.5 min of section 8, s1/n unchanged (SZZ 3.05 to 3.26). Time to 10 cm: SZZ 19.5, 13.0, 14.0, 14.0 min
(triple 2 and 5 cm, dual 2 and 5 cm), S05 17.0, 17.0, 17.0, 15.5, S10 22.5, 22.5, 54.0, 30.0 (section 8: 30.0 for dual
S10 at 2 cm).

**The screen's defect.** Other satellites are refused in 8 to 82 satellite-epochs a run (about 1,900 tested; about 2
expected at alpha 1e-3). Most refusals are a satellite at its first correction (elevation 10 degrees) with a slant-state
variance of 0.4 to 0.8 m^2: its correction is sound and its state not yet converged. The tested value u_s = c_s - x_s
has variance sigma_s^2 + P_ss, not one variance common to the epoch, so the equal-weight form refuses exactly the rows
that would converge a new state. The weighted form (relative weights w_s^2 = sigma_s^2 + P_ss, centre the others'
weighted mean, s^2 the pooled weighted sum of squares, T = d / (s sqrt(w_id^2 + 1 / sum(1 / w_j^2))) ~ t(nu)) holds
the level in a null simulation with one 0.8 m value among 2.5 cm values (0.92e-3 to 1.1e-3 for 3 to 8 values and 1 or
10 epochs; the equal-weight form refuses the loose value 2.6e-2 to 0.91 of the time). Not built: a second engine waits
on the managing session.

**WTZZ00DEU, pair form with the anchor** (`_rap_iopb_<doy>_wtzz`, against today's pair arms `iope` and the control
`agu3_rpbx`): no held integer differs from either on any day. Anchored 350 to 356 epochs a day (2 hand-overs at most,
re-anchored; the pivot refused 0 to 6 epochs).

| day | first hold min, iope / iopb / control | to 10 cm | to 5 cm | settled cm | hold share after hour 1 % |
|---|---|---|---|---|---|
| 143 | 65.5 / 53.5 / 133.5 | 21.0 / 22.0 / 46.0 | 49.5 / 49.5 / 122.0 | 1.3 / 2.8 / 4.6 | 95.4 / 99.2 / 38.8 |
| 144 | 62.0 / 49.5 / 60.0 | 13.5 / 20.5 / 25.5 | 22.0 / 25.5 / 43.0 | 2.1 / 2.6 / 3.2 | 97.5 / 99.2 / 38.3 |
| 145 | 64.5 / 54.0 / 101.0 | 41.5 / 42.0 / 70.0 | 64.0 / 50.5 / 100.5 | 1.8 / 2.7 / 1.8 | 95.4 / 99.2 / 65.8 |
| 146 | 64.0 / 61.0 / 89.0 | 18.5 / 34.5 / 36.5 | 35.0 / 40.0 / 76.5 | 1.3 / 1.8 / 2.0 | 95.8 / 98.3 / 75.8 |
| 147 | 59.0 / 63.0 / 80.0 | 30.5 / 35.5 / 59.5 | 40.0 / 57.0 / 70.5 | 1.7 / 1.4 / 2.6 | 97.5 / 81.7 / 83.3 |

Medians: first hold 64.0 to 54.0 min, time to 10 cm 21.0 to 34.5, settled 1.7 to 2.6 cm. The screen refused other
satellites in 152 to 230 of about 1,810 satellite-epochs a day (8 to 13 %; alpha plus three binomial standard
deviations is about 0.3 %). The refusals are few and long: G31 70 to 72.5 minutes on four days and G28 6 to 32.5 minutes, each
from its entry at the 30 degree cut with a slant-state standard deviation of 4.5 to 12 cm against correction sigmas of
0.1 to 0.5 cm; while refused the state has no row, stays loose and stays refused. G25's short refusals at 35 to 40
degrees are its known site term (card IOF section 12). The excess is the equal-weight defect above, not the correlation
of consecutive epochs: the remedy of nu reduced by the run's correlation time is not indicated until the weighted form
is in, and this WTZZ reading of the anchor is confounded by the withheld rows.

Slant-state steps beyond 3 cm from minute 10 (`slant_steps_iopb.txt` against section 9's `slant_steps_iope.txt`): at
pivot changes 1 to 3 a day, none on a satellite with a row, as before; on satellites not held with a row 3, 20, 23, 2,
43 (before 2, 5, 6, 2, 4), the rows dropped and restored by the refusals; on held satellites with a row 0, 9, 71, 6, 0
(before 0, 23, 90, 6, 38).

**WTZZ00DEU, plane form with the noise form of card IOG** (`_rap_iowg_<doy>_wtzz`, copies of `iowe` with
`network.closed_loop.iono_file_error_state`): no held integer differs from the control on any day. First hold 74.0,
87.0, 107.0, 79.0, 74.0 min (`iowe` 75.0, 59.5, 101.0, 71.0, 64.0); time to 10 cm 40.5, 24.5, 77.5, 32.5, 33.0 (19.0,
22.0, 70.0, 17.5, 30.5); medians 79.0 against 71.0 and 33.0 against 22.0 min. Applied beyond 2 and 3 sigma against the
counts each row's own t expects: 93 / 50 against 139.8 / 44.9, 45 / 13 against 145.1 / 47.1, 112 / 51 against
160.3 / 58.8, 29 / 12 against 147.2 / 47.2, 22 / 0 against 147.4 / 47.2 (day 145 by satellite: G29 71 / 46). The
engine-against-offline check and the grade over passes are card IOG's (run directories sent).

## 12. 2026-12-03: the weighted small screen (second engine): truth bed and WTZZ pair form

The managing session's GO of 14:48 and split of 14:57. Commit `ea89a3b`: the small cross-section takes relative
variances per value (empty: the equal-weight form, bit for bit, unit case against a literal copy of the formula), and
the anchor passes w_s^2 = sigma_s^2 + P_ss. P_ss is the variance of the slant state as the row uses it: the state
vector's entry in the frame of the frozen pivot (zero for the pivot), the quantity u_s = c_s - x_s is formed from. The
form ignores the correlation of the states through the common pivot. Engine `gnss_processor_gl5u1203d.exe` (sha256[:16]
4b3e9a21778b8970), default build, named tests 74 of 74 (the weighted null with one loose value for 3 to 8 values, pool
full and filling; a 10 cm fault on a converged value refused, 0.87 of the time in the Python mirror against 0.000 for
equal weights). Keys off: `_rap_iopr_143_wtzz` and `_rap_tbier02_szz` equal `iope_143` and `tbie02_szz` byte for byte.
The plane arms are card IOG's third engine (the managing session's split).

**Refusals by cause on the first engine (equal weights)** (`refusal_causes.py`, `refusal_causes_1203c.txt`): at WTZZ
152 to 211 satellite-epochs a day (91 to 100 % of the refusals) in episodes that began at a satellite's first
correction, none below 15 degrees, 0 to 20 other; on the truth bed 6 to 80 at a first correction, 1 to 5 other.

**Truth bed, weighted** (`_rap_tbiec*`, `_rap_tbic*`): every held integer right in all 12 arms. No refusal at a first
correction; 1 to 8 other a run (0.05 to 0.36 %; S05 at 8 just above alpha plus three binomial standard deviations).
Time to 10 cm as on the first engine except dual S10 at 2 cm 54.0 back to 30.0 min and dual SZZ at 2 cm 14.0 back to
19.5 min; first fix and s1/n unchanged.

**WTZZ00DEU pair form with the anchor, weighted** (`_rap_iopc_<doy>_wtzz`): no held integer differs from the control
or from today's pair arms on any day.

| day | first hold min | to 10 cm | to 5 cm | settled cm | hold share after hour 1 % |
|---|---|---|---|---|---|
| 143 | 59.5 | 22.0 | 50.5 | 2.2 | 99.2 |
| 144 | 49.5 | 22.0 | 25.5 | 2.5 | 99.2 |
| 145 | 58.5 | 44.0 | 56.5 | 2.7 | 97.1 |
| 146 | 61.0 | 8.5 | 41.5 | 2.0 | 98.3 |
| 147 | 62.0 | 35.5 | 57.0 | 1.4 | 98.3 |

Medians, today's pair `iope` / equal weights `iopb` / weighted `iopc`: first hold 64.0 / 54.0 / 59.5 min, to 10 cm
21.0 / 34.5 / 22.0, settled 1.71 / 2.58 / 2.20 cm.

The refusals at WTZZ stay high: other satellites 10 to 214 satellite-epochs a day (0.6 to 11.7 %), of which 0 to 147
in episodes from a first correction (G31 70.0 and 72.5 minutes on days 146 and 145, G28 18.0 and 32.5 minutes on days
143 and 144), and the pivot refused in 10 to 80 epochs a day (0 to 6 with equal weights; 0 or 1 on the truth bed).
Two causes, read from `iono_file_trace.csv` at the refusal epochs:

- The common scale is under 1 on real data. The converged satellites scatter 0.1 to 0.5 cm about their weighted
  centre, below their stated sigma_s^2 + P_ss, so the pooled scale is about 0.4 to 0.5 and it shrinks a new
  satellite's tolerance with it. G28 at its entry sits 0.8 to 1.6 of its own stated standard deviation from the centre
  and is refused. G31 sits 9 to 10 cm from the centre for 30 minutes (2.2 to 3.5 of its own stated standard deviation,
  which shrinks while the offset does not): a persisting disagreement between its correction and its state, which a
  test against its own stated variance (scale 1) would also refuse after about half an hour.
- The correlation through the pivot (condition 4) is what the pivot's count measures. The pivot's value carries the
  correction's sigma only (its state variance is zero by the frame), and the others' states share the frame's error,
  which the form treats as independent; when the states' common level is off, the pivot is refused, which is when the
  anchor is wanted.

Open for the managing session: the scale floored at 1 (the pool may widen the stated variances, never narrow them),
and the pivot's test with the states' common error in its variance (the full covariance of the states, or the frame's
common variance added to the pivot's).

## 13. 2026-12-03: the full covariance by state class with the scale floored at 1 (shared engine)

The managing session's decision of 15:44. Commit `ea10891` on card IOG's repairs (`eabb1a2`, merged as `9b21b1b`).
The small cross-section takes a full relative covariance (the generalised least-squares centre of the others, the best
linear prediction of the tested value from them and its variance, the scale from the pooled whitened residuals over
nu = sum of (m_e - 1); exact under the model) and an optional floor on the scale at 1. The anchor builds the covariance
by state class: the correction's variance, plus for a held satellite its slant state's current covariance with the
other held satellites (the frame's common error), for a satellite not held its slant state's variance at birth with no
cross terms, for the pivot nothing. The birth variance is the one `StateManager::addIonosphereState` seeds:
`filter.initial_std.ionosphere` squared over sin^2 of the elevation, sin^2 floored at 0.01. The commit also fixes the
weighted screen of `ea89a3b`, whose removal of refused satellites from the pool's current epoch dropped their weights.
Engine `gnss_processor_gl5u1203e.exe` (sha256[:16] 5b89e4b7554a599c), default build, shared with card IOG's plane arms.
Named tests 79 of 79 as a one-slot ticket after a two-slot link (the Monte Carlo rate cases left the unit suite: each
form is checked on fixed inputs against an independent computation). Keys off: `_rap_iops_143_wtzz` and
`_rap_tbies02_szz` equal `iope_143` and `tbie02_szz` byte for byte.

**False-alarm rates** (`rate_tables.py`, `rate_tables.txt`: Python null simulation, alpha 1e-3, 100,000 trials a cell,
binomial standard deviation about 1e-4): for 3 to 8 values and pools of 1, 2, 5 and 10 epochs, equal weights 0.81e-3 to
1.20e-3; weights with one loose value, the tight value tested 0.78e-3 to 1.24e-3, the loose value 0.69e-3 to 1.21e-3;
the full covariance with a frame error common to all but the pivot, the pivot tested 0.86e-3 to 1.11e-3, another value
0.85e-3 to 1.26e-3; the pivot with the floor at 1 0 to 0.46e-3.

**Truth bed** (`_rap_tbied*`, `_rap_tbid*`): every held integer right in all 12 arms. First fix, s1/n and time to 10 cm
as on the second engine except triple SZZ at 5 cm (19.5 against 13.0 min). Refused: the pivot 0 to 1 of 240 epochs,
held satellites 0 or 1 a run, satellites not held 0.

**WTZZ00DEU pair form with the anchor** (`_rap_iopd_<doy>_wtzz`): no held integer differs from the control or from
today's pair arms on any day. Anchored 355 to 356 epochs a day; refused: pivot 0, held 0 (611 to 764 tests a day), not
held 0 (705 to 848 tests). G31 and G28 keep their rows from their first correction.

| day | first hold min | to 10 cm | to 5 cm | settled cm | hold share after hour 1 % |
|---|---|---|---|---|---|
| 143 | 60.0 | 21.0 | 50.5 | 2.3 | 99.2 |
| 144 | 49.0 | 15.5 | 41.5 | 2.3 | 99.2 |
| 145 | 55.5 | 44.0 | 51.5 | 2.5 | 99.2 |
| 146 | 61.0 | 8.5 | 40.5 | 1.7 | 98.3 |
| 147 | 61.5 | 35.5 | 57.0 | 1.3 | 82.9 |

Medians from the unrounded day values (today's pair `iope` / equal weights `iopb` / weights `iopc` / full covariance
`iopd`): first hold 64.0 / 54.0 / 59.5 / 60.0 min, to 10 cm 21.0 / 34.5 / 22.0 / 21.0, settled 1.71 / 2.58 / 2.17 /
2.25 cm. (Section 12's 2.20 cm for `iopc` was the median of the day values rounded to one decimal.)

**The floor binds almost always**: in 1,747 to 1,832 of 1,803 to 1,832 tests a day at WTZZ (raw pooled scale median 0.30
to 0.42) and in 1,804 to 2,087 of 2,067 to 2,207 on the truth bed (median 0.01 to 0.89). The satellites not held enter
with their birth variance (about 1 m at zenith), so their whitened residuals are near zero while they add degrees of
freedom, and the held satellites scatter less than their stated covariance. The screen is therefore in effect a test
against the stated covariance (scale 1) with a Student critical value at the pool's nu, which is conservative.

Open: every anchored pair arm settles about 0.5 cm worse than today's pair arms (2.17 to 2.58 against 1.71 cm), with or
without refusals; the anchor ties the common level of the slant states to the pivot's correction, and the settled
reading has not been traced further.
