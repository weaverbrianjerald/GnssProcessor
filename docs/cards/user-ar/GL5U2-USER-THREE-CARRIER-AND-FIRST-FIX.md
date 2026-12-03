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
- **dates:** 2026-12-02 (pre-registration; the cascade replay, section 1; the design, section 2; the restart scope and its reruns, section 3; the phase-colour state and its truth-bed arms, section 4; smaller items, section 5; the WTZZ arms with the same-epoch sigma, section 6).
- **knobs / posture:** none armed; every key default off.
- **code:** branch `user/gps-l5-2026-12-02` (card GL5U's), with card IOS's `bde47f9` merged (`a10e9a2`) and
  integration's `9460044` merged (`d9fd640`); keys `third_signal_restart_scope` (`22da94f`) and `phase_colour_state`
  (`233a08c`), test fixes `43700c3`; engine `gnss_processor_gl5u1202l.exe`.
- **run dirs:** `D:/GnssProcessorSupport/runs_gps/_rap_{ck_*_s2,ck6_*,ck6r_*,kr_*,tbp_*,tbpi_*,tbpw_*}`; tools in
  `runs_gps/_user/dfg/` (`grade_ck.py`, `grade_tbi.py`, `calib.py`, `g2_integrity.py`).
- **source:** the managing session (`local_b007c645`), order of 2026-12-02 14:44 after card GL5U's three readings
  (a known ionosphere, an honest covariance, the network ionosphere at WTZZ).

**Outcome.** Open. The network's L5 restarts had cost the three-carrier user its holds through the release rules and the pivot; with `third_signal_restart_scope` it holds every L1/L2 link the dual user holds, on the same integers, at dual's hold share, with extra-wide lanes held half an hour each. A Gauss-Markov phase state at the user brings the odds close to honest on the truth bed but does not bring the first fix forward at the inherited level; with the ionosphere known it shortens the time to 10 cm (SZZ 58 to 28 min).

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
