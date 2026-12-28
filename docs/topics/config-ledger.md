# `config-ledger` — The config ledger: one verdict per config key

**The ledger is [`CONFIG_promotion_ledger.json`](../CONFIG_promotion_ledger.json): one row,
one verdict, for every config key the network loader reads** (plus the few
other-section keys a network posture depends on).
[`CONFIG_promotion_ledger.md`](../CONFIG_promotion_ledger.md) is its reading view: a
hand-written head (procedure, regime vocabulary, bundles, history) and tables rendered by
`scripts/ledger_render.py`.

**Conventions and invariants**

- Verdicts: RECOMMEND_ON and RECOMMEND_SCOPED (the machine tiers: a regime predicate in
  the JSON and a row in the loader's posture table, `GnssConfigNetworkPosture.cpp`),
  ARMED (pinned in the goldens by a card decision), UNVALIDATED, KEEP_OFF, REMOVE (delete
  candidate), PARAM (a setting of a parent knob), TRACE (solve-inert output), CORE
  (structural input).
- A change is a JSON edit, `python scripts/ledger_render.py`, then
  `python scripts/make_golden_config.py --verify` and
  `python scripts/config_posture_check.py --verify-loader`. `ledger_render.py` also rewrites the
  table with which the program names unknown keys and idle ones (`scripts/gen_known_keys.py`). A key
  is called idle only when its row carries `idle_without_parent`: every reader was looked up, and none
  acts while the `parent` is off. `parent` alone does not say that. A new knob gets its row in
  the commit that adds it.
- **The start prints what a file asks beside what is in effect**, where the two differ, and the same for the
  built-in user beside its file (`include/config/SettingsInEffect.hpp`). The settings and their members come from
  the loader's source (`scripts/gen_settings_in_effect.py`, which `ledger_render.py` runs too; `--left` lists the
  settings it does not follow). What the network's knob snapshot decides afterwards is not in the table.
- There is no promotion step separate from the ledger: a RECOMMEND row in regime for a
  golden that the golden does not arm fails `make_golden_config.py --verify`.
- **A key that no reference file switches on also carries its state** (since 2026-12-26): `state`, `since` (the day it
  came into that state) and `next` (one line of at most 300 characters). States: `ready`, `author`, `one_run_missing`,
  `in_hand`, `to_mend` wait for something; `leave_off`, `remove`, `not_a_mend` wait for nothing. `ready` also names its
  `kind` (repair, new check, feature), its `test`
  (none, statistical, fixed size), where the claim was `counted` on the record's own products for two systems and for
  GPS alone, and the day the gate folders were `searched` for a later run. `read` says whether one or two readers judged
  the row. The commit that adds a key, switches one on or off, or lands a deciding result changes the row the same day.
- **Who switches a key on** (the author, 2026-12-27: "If an implementation addresses a problem and doesn't overall harm
  the network at a few millimeters, then we adopt"): the managing session, for a repair, a new check or a feature alike,
  after a second reader and against a forecast frozen before the runs. A wrong integer, a good station taken out or
  centimetres at a receiver is harm. `author` holds only what stays the author's: `main` and pushes, `CLAUDE.md`, the
  removal of settings, downloads and streams. What the rule turns down goes to `leave_off` with the number against it.
- [`LEFT_OFF.md`](../LEFT_OFF.md) is rendered from these fields, from `docs/branches_left.json` (branches never merged that
  hold a mend) and from `docs/faults_left.json` (faults of the reference files that nobody has mended). Its first line
  counts what waits and what has waited too long. `python scripts/ledger_render.py --show` prints it with today's ages,
  `--list <state>` the entries of one state; `--check` fails on a missing state and on a stale page.
- A verdict is only as good as its regime and its evidence: each row names the card that
  holds the measurement.

**Current posture (2026-10-13).** Rebuilt from the prose ledger (240 rows, 1.46 MB with its
JSON twin) into one row per key; stale pre-refound recommendations were demoted with their
posture rows. The goldens remain the posture
([GAD](../record/refound/GAD_galileo_adoption_2026-10-13.md)).
From 2026-10-14 the REMOVE rows are gone with their keys and code: 149 rows left the ledger (784 to 635, card
[RKD](../record/refound/RKD_retired_key_deletion_2026-10-14.md)) and no row carries REMOVE. From 2026-10-30 the loader names
each deleted key a configuration sets, once, from a declared table beside it (`include/config/RetiredConfigKeys.hpp`,
card [RKT](../record/refound/RKT_retired_key_tombstone_2026-10-30.md)).

**Current posture (2026-11-19).** The integer-fixing configuration is the main reference (the author's ruling of
2026-11-19, card [IRM](../record/refound/IRM_integer_reference_main_2026-11-19.md), ledger history row A18). The reference
files `config/golden/golden_field_refound.json` and `golden_sim_refound.json` carry the eq34 chain as the phase datum,
network integer fixing ring by ring with its scoped settings, the single Galileo network, the bad-epoch response,
exact epoch time and GPS band 1 on L1C first; the held-basis datum and the phase-bias hold are off there. The earlier
float-vehicle posture is kept as the frozen generated lineages `golden_field_rf0hv18` and `golden_sim_rf0hv18`, still
verified by `make_golden_config.py`; the BeiDou lineage extends the frozen field file. The rows the chain turns off
keep their verdict (no measured harm; the chain replaces them) with a note naming the lineages where they stay armed.

## Cards, oldest first

Status is one of `open`, `closed`, `parked`, `superseded`, `reference`; the verdict a card reached is in its summary and its text. Results are appended to the card file, never here.

_No split cards in this topic._

**Standing documents** (still at their original paths, indexed not moved):

- [CONFIG_promotion_ledger.md](../CONFIG_promotion_ledger.md)

---

Back to [INDEX.md](../INDEX.md).
