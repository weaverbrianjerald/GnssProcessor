#!/usr/bin/env python3
"""Tests of the list of what was built and is not switched on (docs/LEFT_OFF.md) in scripts/ledger_render.py.

    python scripts/test_ledger_render.py        (or: python -m unittest scripts/test_ledger_render.py)

Most tests run on a small made-up ledger, two made-up reference files and one branch; the last class reads the
repository's own ledger.  Covered: which keys need a state, what a state must hold (check 1), the page with its ages
and warnings, and that the page is compared for its own day (check 4).
"""
import datetime
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ledger_render as lr  # noqa: E402

DAY = datetime.date(2026, 12, 23)
REFS = {"two_systems": {"network": {"slip": {"armed": True, "size": 8}, "mode": "off", "quiet": False}},
        "gps_only": {"network": {"slip": {"armed": True}, "stands": False}}}


def row(knob, verdict="UNVALIDATED", default="false", **more):
    return dict({"knob": knob, "verdict": verdict, "area": "Test", "default": default, "why": "."}, **more)


def ready(since="2026-12-20", **more):
    return dict({"state": "ready", "since": since, "next": "card ABC section 2", "kind": "repair", "test": "none",
                 "counted": "gates/a/count.txt", "searched": "2026-12-22"}, **more)


class WhichKeysNeedAState(unittest.TestCase):
    def names(self, *rows):
        return [n for n, _e in lr.left_off_entries({"knobs": list(rows)}, [], [], REFS)]

    def test_a_key_no_reference_file_uses(self):
        self.assertEqual(self.names(row("network.never_set"), row("network.quiet")), ["network.never_set", "network.quiet"])

    def test_a_key_that_one_file_switches_on_is_in_use(self):
        self.assertEqual(self.names(row("network.slip.armed"), row("network.slip.size", default="0")), [])

    def test_a_default_that_is_on_is_in_use(self):
        self.assertEqual(self.names(row("network.on_by_default", default="true")), [])

    def test_a_key_switched_off_on_purpose_is_in_use(self):
        self.assertEqual(self.names(row("network.stands", default="true"), row("network.quiet", default="0.5")), [])

    def test_a_mode_that_no_file_sets(self):
        self.assertEqual(self.names(row("network.other_mode", default="window"), row("network.mode", default="off")),
                         ["network.other_mode", "network.mode"])

    def test_values_traces_and_structural_inputs_need_none(self):
        self.assertEqual(self.names(*(row(f"network.{v}", v) for v in ("PARAM", "TRACE", "CORE"))), [])

    def test_every_branch_and_every_fault_of_the_lists(self):
        entries = lr.left_off_entries({"knobs": []}, [ready(branch="fix/one")], [{"fault": "late epoch"}], REFS)
        self.assertEqual([n for n, _e in entries], ["branch fix/one", "fault late epoch"])


class WhatAStateMustHold(unittest.TestCase):
    def errors(self, entry):
        return lr.entry_errors("network.x", entry, DAY)

    def test_a_complete_entry(self):
        self.assertEqual(self.errors(ready()), [])
        self.assertEqual(self.errors({"state": "not_a_mend", "since": "2026-12-22"}), [])

    def test_no_state(self):
        self.assertEqual(len(self.errors(row("network.x"))), 1)
        self.assertIn('no "state"', self.errors(row("network.x"))[0])

    def test_each_field_that_is_wrong_is_named(self):
        for change, word in (({"state": "done"}, "unknown state"), ({"since": "22 December"}, "must be a day"),
                             ({"since": ""}, "must be a day"), ({"since": "2026-12-24"}, "ahead of today"),
                             ({"next": " "}, "is empty"), ({"next": "x" * 301}, "one line"),
                             ({"next": "one\ntwo"}, "one line"), ({"kind": "mend"}, '"kind"'), ({"test": ""}, '"test"'),
                             ({"counted": ""}, '"counted"'), ({"searched": ""}, '"searched"'), ({"read": "three times"}, '"read"')):
            with self.subTest(change):
                found = self.errors(ready(**change))
                self.assertEqual(len(found), 1, found)
                self.assertIn(word, found[0])

    def test_only_ready_needs_kind_test_count_and_search(self):
        for state in ("author", "one_run_missing", "in_hand", "leave_off", "remove"):
            self.assertEqual(self.errors({"state": state, "since": "2026-12-01", "next": "something"}), [])


class ThePage(unittest.TestCase):
    ENTRIES = [("network.young", dict(row("network.young"), **ready("2026-12-22"))),
               ("network.old", dict(row("network.old", card="docs/cards/slip/ABC-DEF.md"), **ready("2026-12-02", kind="new check"))),
               ("network.asked", dict(row("network.asked"), state="author", since="2026-11-18", next="his word of 11-17 | yes?")),
               ("branch fix/one", {"branch": "fix/one", "state": "in_hand", "since": "2026-12-20", "next": "session a"}),
               ("fault late epoch", {"fault": "late epoch", "place": "Admit.cpp:177", "state": "to_mend", "since": "2026-12-22",
                                     "next": "skip it", "read": "twice"}),
               ("network.gone", dict(row("network.gone"), state="remove", since="2026-12-22", next="card GHI"))]

    def test_the_first_line_counts_ages_and_warns(self):
        line = lr.waiting_line(self.ENTRIES, DAY)
        self.assertEqual(line, "**ready 2 (oldest 21 days), with the author 1 (oldest 35 days), one run missing 0, in hand 1 "
                               "(oldest 3 days), found and not mended 1 (oldest 1 days).** Waiting too long: 1 ready for over 2 days, 1 with the author for over 7 days.")

    def test_nothing_waits_too_long(self):
        self.assertNotIn("Waiting too long", lr.waiting_line(self.ENTRIES[:1], DAY))

    def test_oldest_first_with_kind_card_and_branch(self):
        page = lr.render_left_off(self.ENTRIES, DAY)
        self.assertLess(page.index("`network.old`"), page.index("`network.young`"))
        self.assertIn("| `network.old` | new check | none | 2026-12-02 | 21 | card ABC section 2 | gates/a/count.txt | 2026-12-22 |  | "
                      "[ABC-DEF](cards/slip/ABC-DEF.md) |", page)
        self.assertIn("| `network.asked` |  |  | 2026-11-18 | 35 |", page)
        self.assertIn("| branch `fix/one` |", page)
        self.assertIn("| late epoch: `Admit.cpp:177` |  |  | 2026-12-22 | 1 | skip it | twice |  |", page)
        self.assertIn("his word of 11-17 \\| yes?", page)
        self.assertIn("| remove | 1 |", page)
        self.assertNotIn("network.gone", page)

    def test_the_page_is_compared_for_its_own_day(self):
        page = lr.render_left_off(self.ENTRIES, DAY)
        later = DAY + datetime.timedelta(days=5)
        self.assertEqual(lr.left_off_problems(self.ENTRIES, page, later), [])
        moved = [(n, dict(e, state="in_hand") if n == "network.young" else e) for n, e in self.ENTRIES]
        self.assertEqual(lr.left_off_problems(moved, page, later), ["LEFT_OFF.md is stale: run python scripts/ledger_render.py"])
        self.assertEqual(len(lr.left_off_problems(self.ENTRIES, "", later)), 1)

    def test_a_missing_state_is_reported_before_the_page(self):
        found = lr.left_off_problems(self.ENTRIES + [("network.new", row("network.new"))], "", DAY)
        self.assertEqual(found, ['network.new: no "state", and no reference file switches it on'])


class TheRepositorysOwnLedger(unittest.TestCase):
    def test_the_reference_files_are_the_fourteen(self):
        refs = lr.reference_files()
        self.assertEqual(len(refs), 14, sorted(refs))
        self.assertFalse([n for n in refs if "rf0hv18" in n or "bds" in n])

    def test_armed_keys_need_no_state(self):
        rows = [r for r in lr.load()[0]["knobs"] if r["knob"] in ("network.ring_fix.enable", "estimation.cycle_slip.gf_jump_m")]
        self.assertEqual(len(rows), 2)
        self.assertEqual(lr.left_off_entries({"knobs": rows}, [], [], lr.reference_files()), [])

    def test_check_passes(self):
        self.assertEqual(lr.problems(), [])


if __name__ == "__main__":
    unittest.main()
