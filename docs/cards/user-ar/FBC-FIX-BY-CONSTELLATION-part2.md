# FBC part 2: a smaller set holds at least two systems (card FBC from 2026-12-27, evening)

**STATUS**

- **id:** FBC-part2
- **topic:** user-ar
- **status:** open
- **summary:** Card FBC continued from [part 1](FBC-FIX-BY-CONSTELLATION.md) (split by rule 4 as part 1 approached 60 KB). Part 1 holds the first two forms of `estimation.ambiguity_resolution.fix_by_constellation` and the 434 two-system starts that refuted the second for an arming: one system alone, fixed against the refusal of both, was wrong at 2 of 16 first fixes. This part holds the third form, in which a smaller set holds at least two whole systems, its registration, the second reader's points and its results.
- **dates:** 2026-12-27 (built on its branch; twelve starts registered).
- **knobs / posture:** `estimation.ambiguity_resolution.fix_by_constellation`, default false, armed nowhere.
- **code:** branch `user/fix-by-system-two-2026-12-27`: 4f62f85 (the bound in `AmbiguityResolver::searchBySystem_`), 23b0378 (the endings per constellation); unit tests `tests/test_ar_fix_by_constellation.cpp`, `tests/test_ar_wl_fallback.cpp`.
- **run dirs:** `D:/GnssProcessorSupport/runs_uszs/_rap_FT_*`; tools, forecasts and readings `D:/GnssProcessorSupport/gates/userside_1221/fbc/`.
- **source:** [part 1](FBC-FIX-BY-CONSTELLATION.md), its last section before the split; the managing session's ruling of 2026-12-27, 21:45.

**Outcome.** Open. The third form tries the whole set first and then only sets of two or more whole systems. A receiver with two systems therefore has the integers of the key switched off, by construction. A receiver with three keeps the key's purpose: GPS and Galileo are fixed although a bad BeiDou satellite refuses the common set. The second reader agrees to the merge with the key off. Twelve starts are registered and decide whether round 54 carries it. An arming needs a full set on networks with BeiDou.

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-27, 21:44: the third form: a smaller set holds at least two systems (registered before its build and any run)

Branch `user/fix-by-system-two-2026-12-27`, code 4f62f85: one bound in `AmbiguityResolver::searchBySystem_`. The whole set first, as before. Refused, the sets of all but one, down to two systems. No smaller set of one system is searched.

**Why this bound.** The key is for a receiver with three systems where one BeiDou satellite refuses GPS and Galileo together with it. There the smaller set is two whole systems. In the 21 runs with three systems that stand (`fbc/SIZES3.txt`) it was two systems at 1,199 epochs and
one alone at 17. A receiver with two systems has the integers of the key switched off, by construction: nothing gained, nothing lost. A receiver left with candidates of GPS and BeiDou alone is refused by one bad BeiDou satellite, as with the key off.

**One system alone can still be fixed another way, with the key off too:** a refused set is searched again over the rule's own lanes (`wl_rounding_adds`), and those can all be of one system. Counted by the second reader: 22 epochs in 14 of the 434 starts, once as the first fix of all (BADG, day 145, 03:08:30, two
Galileo pairs, rightly). This stays as it is. Since 23b0378 the column `ar_gate_by_sys` names only the systems with lanes in the accepted set.

**Unit cases:** one system is not searched alone after a refusal, though it passes every test by itself; a system with no lane in an accepted second search is not named fixed; with one BeiDou pair off, GPS and Galileo get the result they have together, and only their rows are written; of three of which any two pass, the first two in letter order are fixed.

**Registered,** twelve starts, engine `gnss_processor_user54_eq.exe`, runs `runs_uszs/_rap_FT_*`, forecast `D:/GnssProcessorSupport/gates/userside_1221/fbc/FORECAST_two.md`, reader `fbc/read_two.py`:

1. Two systems, six starts (the four of part 1's last table and two that the second form fixed sooner and rightly): the record's bytes in every table, two trace columns more.
2. Three systems, three starts that never fixed one system alone: the digits of the earlier run with the key on.
3. Three systems, three starts that did: the last hour within 1 mm of the earlier run, no first fix later by over 1 minute; WTZZ on day 143 passes at 237 or more of 260 epochs.
4. At all twelve: **no fix by one system alone where the whole set was refused,** but for the second search over the rule's own lanes, and that only where the run with the key off has it too. With the second form it made the first fix of all at 16 of 434 starts.

**Harm:** a hold that is wrong where the earlier run or the record has it right; line 1 missed at one start; the first lasting hold of WTZZ on day 143 later than 15 minutes.

**Passing decides** whether round 54 may carry it, key off. The arming needs a full set on networks with BeiDou, with two counts more (second reader): first fixes by two systems against the third, compared in integers with the key off, and pairs that join while the third refuses for over 30 minutes.
Six of the 21 starts began that way and none looks wrong; six cannot exclude the rate seen for one system.

**Second reader:** regional-loss, 2026-12-27, agrees to the merge of 4f62f85 and 23b0378 with the key off (code read, not built by it); the points above are its own (`fbc/READER_two_regional.md`).
