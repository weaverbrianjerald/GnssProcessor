#!/usr/bin/env python3
"""Tests of the generated card list, scripts/card_list.py, on a small repository made for each test.

    python scripts/test_card_list.py        (or: python -m unittest scripts/test_card_list.py)

Covered: which cards the list holds and in which order, what a card must say, the step from the list written by hand to
the headers, and that a list so made says the same line for every card.
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import card_list as cl  # noqa: E402
import docs_record as dr  # noqa: E402
from test_docs_record import CARD, ARepository  # noqa: E402

BY_HAND = """# The open and parked cards

Words above the list.

- [SEN](../cards/network/SEN-STATION-ENTRY.md): open, 2026-11-22: a station's entry
  on two lines.
- [GL5](GL5_third_band_2026-12-02.md): open (2026-12-04: ranking proved), 2026-12-02: the third band.
- [GLM](GLM_gross_marks_2026-11-22.md): open, 2026-11-22: the marks.
"""


class AListByHand(ARepository):
    """The three cards of the document tool's tests; two topics that a group names, one that none does."""

    def setUp(self):
        super().setUp()
        for path, topic in (("docs/refound/GLM_gross_marks_2026-11-22.md", "slip"),
                            ("docs/refound/GL5_third_band_2026-12-02.md", "network-vehicle"),
                            ("docs/cards/network/SEN-STATION-ENTRY.md", "network-vehicle")):
            self.put(path, self.get(path).replace("- **topic:** test", f"- **topic:** {topic}"))
        self.put(cl.LIST, BY_HAND)
        self.git("add", "-A")
        dr._reset_cache()

    def lines(self):
        return [x for x in cl.render().split("\n") if x.startswith(("- [", "## "))]


class FromTheHandToTheHeaders(AListByHand):
    def test_every_card_gets_its_line_and_the_list_says_the_same(self):
        self.assertEqual(cl.adopt(), 3)
        self.assertIn("- **id:** SEN\n- **entry:** 2026-11-22: a station's entry on two lines.\n- **topic:**",
                      self.get("docs/cards/network/SEN-STATION-ENTRY.md"))
        equal, moved, here, there = cl.compare(BY_HAND)
        self.assertEqual((equal, len(moved), here, there), (2, 1, [], []))

    def test_a_note_beside_the_status_goes_behind_the_date(self):
        cl.adopt()
        self.assertIn("- [GL5](GL5_third_band_2026-12-02.md): open, 2026-12-02 (2026-12-04: ranking proved): the third band.", self.lines())

    def test_a_second_time_changes_nothing(self):
        cl.adopt()
        self.assertEqual(cl.adopt(), 0)


class WhatTheListHolds(AListByHand):
    def setUp(self):
        super().setUp()
        cl.adopt()

    def test_groups_by_topic_and_dates_inside(self):
        self.assertEqual([x[:7] for x in self.lines()], ["## The ", "- [SEN]", "- [GL5]", "## Slip", "- [GLM]"])

    def test_the_status_is_the_card_s(self):
        self.put("docs/refound/GLM_gross_marks_2026-11-22.md",
                 self.get("docs/refound/GLM_gross_marks_2026-11-22.md").replace("**status:** open", "**status:** parked"))
        dr._reset_cache()
        self.assertIn("- [GLM](GLM_gross_marks_2026-11-22.md): parked, 2026-11-22: the marks.", self.lines())

    def test_no_closed_card_and_no_part(self):
        self.set_closed("docs/refound/GLM_gross_marks_2026-11-22.md")
        self.put("docs/refound/GL5_third_band_2026-12-02_part2.md", CARD.format(id="GL5-part2", status="open", text="."))
        self.git("add", "-A")
        dr._reset_cache()
        self.assertEqual([x[:7] for x in self.lines()], ["## The ", "- [SEN]", "- [GL5]"])

    def test_a_topic_that_no_group_names(self):
        self.put("docs/cards/new/X-NEW.md", CARD.format(id="X", status="open", text=".").replace(
            "- **topic:** test", "- **entry:** 2026-12-27: new.\n- **topic:** something new"))
        self.git("add", "-A")
        dr._reset_cache()
        self.assertEqual(self.lines()[-2:], ["## " + cl.OTHER, "- [X](../cards/new/X-NEW.md): open, 2026-12-27: new."])


class ACloseUnderTheGeneratedList(AListByHand):
    def test_the_card_leaves_the_list_and_enters_the_record_s_with_its_last_status(self):
        cl.adopt()
        dr.write(cl.LIST, cl.render())
        self.git("add", "-A")
        self.set_closed("docs/refound/GLM_gross_marks_2026-11-22.md")
        self.close("GLM")
        self.assertEqual(self.rc, 0)
        self.assertIn("- [GLM](GLM_gross_marks_2026-11-22.md): closed, 2026-11-22: the marks.",
                      self.get("docs/record/refound/CARDS_part2.md"))
        self.assertNotIn("[GLM]", self.get(cl.LIST))
        self.assertIn("## The network", self.get(cl.LIST))
        dr._reset_cache()
        self.assertEqual(cl.problems(), [])


class WhatTheCheckFinds(AListByHand):
    def test_nothing_on_a_fresh_list(self):
        cl.adopt()
        dr.write(cl.LIST, cl.render())
        dr._reset_cache()
        self.assertEqual(cl.problems(), [])

    def test_a_stale_list_an_open_card_without_a_line_and_a_line_without_a_date(self):
        cl.adopt()
        dr.write(cl.LIST, cl.render())
        self.put("docs/refound/NEW_card.md", CARD.format(id="NEW", status="open", text="."))
        glm = "docs/refound/GLM_gross_marks_2026-11-22.md"
        self.put(glm, self.get(glm).replace("**entry:** 2026-11-22: the", "**entry:** the"))
        self.git("add", "-A")
        dr._reset_cache()
        found = "\n".join(cl.problems())
        self.assertEqual(len(cl.problems()), 3)
        for word in ("NEW_card.md: no \"entry\"", "begins with the date", "is stale"):
            self.assertIn(word, found)


if __name__ == "__main__":
    unittest.main()
