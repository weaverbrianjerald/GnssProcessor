#!/usr/bin/env python3
"""Tests of the document tool, scripts/docs_record.py, on a small repository made for each test.

    python scripts/test_docs_record.py        (or: python -m unittest scripts/test_docs_record.py)

Covered: which status counts, how `close` finds a card by its id, what a close moves and re-points (links, the card's
list entry, its path in the ledger), and what happens to a new document that is not staged yet.  The checks that
`close` runs at its end are stand-ins here: they belong to other files.
"""
import contextlib
import io
import json
import os
import subprocess
import sys
import tempfile
import types
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import docs_record as dr  # noqa: E402

CARD = """# {id}: a card

**STATUS**

- **id:** {id}
- **topic:** test
- **status:** {status}
- **summary:** .
- **source:** .

**Outcome.** None yet.

## 1. Text

{text}
"""
LIST = """# The open and parked cards

- [GLM](GLM_gross_marks_2026-11-22.md): open, 2026-11-22: the marks.
- [SEN](../cards/network/SEN-STATION-ENTRY.md): open, 2026-11-22: a station's entry.
- [GL5](GL5_third_band_2026-12-02.md): open, 2026-12-02: the third band.
"""


class ARepository(unittest.TestCase):
    """Three open cards, their list, a page that links to them, the ledger, and an empty record."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = self._tmp.name
        self._kept = dr.ROOT, dr.HERE, dr._AUTOCRLF
        dr.ROOT, dr.HERE, dr._AUTOCRLF = self.root, os.path.join(self.root, "scripts"), None
        dr._reset_cache()
        self.git("init", "-q")
        self.git("config", "core.autocrlf", "false")
        for tool in ("ledger_render.py", "docs_index_check.py", "docs_split.py", "make_golden_config.py"):
            self.put("scripts/" + tool, "print('stand-in')\n")
        self.put("scripts/docs_map/README.md", "No split documents here.\n")
        self.put("docs/INDEX.md", "# Index\n\n[cards](refound/CARDS.md)\n")
        self.put("docs/refound/CARDS.md", LIST)
        self.put("docs/refound/GLM_gross_marks_2026-11-22.md", CARD.format(id="GLM", status="open", text="."))
        self.put("docs/refound/GL5_third_band_2026-12-02.md", CARD.format(
            id="GL5", status="open", text="Marks: [GLM](GLM_gross_marks_2026-11-22.md)."))
        self.put("docs/cards/network/SEN-STATION-ENTRY.md", CARD.format(id="SEN", status="open", text="."))
        self.put("docs/record/refound/CARDS_part2.md", "# The record's cards\n")
        self.put("docs/record/path_map.json", "{}\n")
        self.put("docs/CONFIG_promotion_ledger.md", ".\n")
        self.put("docs/CONFIG_promotion_ledger.json", json.dumps(
            {"knobs": [{"knob": "network.marks", "card": "docs/refound/GLM_gross_marks_2026-11-22.md"}]}) + "\n")
        self.git("add", "-A")

    def tearDown(self):
        dr.ROOT, dr.HERE, dr._AUTOCRLF = self._kept
        dr._reset_cache()
        self._tmp.cleanup()

    def git(self, *args):
        return subprocess.run(["git", *args], cwd=self.root, capture_output=True, text=True, check=True).stdout

    def put(self, path, text):
        full = os.path.join(self.root, path)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(text)

    def get(self, path):
        with open(os.path.join(self.root, path), encoding="utf-8") as fh:
            return fh.read()

    def there(self, path):
        return os.path.exists(os.path.join(self.root, path))

    def close(self, name):
        """-> what the command prints.  The status is set first, as the commit that closes a card does."""
        dr._reset_cache()
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.rc = dr.cmd_close(types.SimpleNamespace(card=name))
        return out.getvalue()

    def set_closed(self, path, stage=True):
        self.put(path, self.get(path).replace("- **status:** open", "- **status:** closed", 1))
        if stage:
            self.git("add", "--", path)


class WhichStatusCounts(unittest.TestCase):
    def test_the_header_s(self):
        self.assertEqual(dr.status_of(CARD.format(id="A", status="parked", text=".")), "parked")

    def test_not_that_of_a_draft_quoted_in_a_section(self):
        draft = CARD.format(id="B", status="closed", text=".").replace("## 1. Text", "")
        self.assertIsNone(dr.status_of("# A, part 2\n\nGoes on from part 1.\n\n## 7. The draft card\n\n" + draft))
        self.assertEqual(dr.status_of(CARD.format(id="A", status="open", text=draft)), "open")


class HowCloseFindsACard(ARepository):
    def found(self, name):
        dr._reset_cache()
        return dr.find_card(name)

    def test_by_its_id_in_either_folder(self):
        self.assertEqual(self.found("GLM"), "docs/refound/GLM_gross_marks_2026-11-22.md")
        self.assertEqual(self.found("SEN"), "docs/cards/network/SEN-STATION-ENTRY.md")

    def test_by_its_file_name_and_its_path(self):
        for name in ("SEN-STATION-ENTRY", "SEN-STATION-ENTRY.md", "docs/cards/network/SEN-STATION-ENTRY.md"):
            self.assertEqual(self.found(name), "docs/cards/network/SEN-STATION-ENTRY.md")

    def test_the_card_and_not_its_part(self):
        self.put("docs/refound/GLM_gross_marks_2026-11-22_part2.md", "# GLM, part 2\n")
        self.git("add", "-A")
        self.assertEqual(self.found("GLM"), "docs/refound/GLM_gross_marks_2026-11-22.md")

    def test_two_cards_whose_names_begin_alike(self):
        self.put("docs/cards/network/GL5-USER-SIDE.md", CARD.format(id="GL5-USER", status="open", text="."))
        self.git("add", "-A")
        self.assertEqual(self.found("GL5"), "docs/refound/GL5_third_band_2026-12-02.md")

    def test_a_name_that_no_card_has(self):
        with self.assertRaises(SystemExit):
            self.found("GL")


class WhichPageHasTheEntry(unittest.TestCase):
    def test_the_folder_decides(self):
        for card, page in (("docs/refound/NRF_x_2026-11-14.md", dr.ACTIVE_LIST), ("docs/cards/network-vehicle/HLA-X.md", dr.ACTIVE_LIST),
                           ("docs/cards/raim-qc/SVD-X.md", dr.ACTIVE_LIST), ("docs/cards/user-ar/DHH-X.md", dr.SECOND_PAGE),
                           ("docs/cards/slip/LLN-X.md", dr.SECOND_PAGE), (None, dr.ACTIVE_LIST)):
            self.assertEqual(dr.list_page_of(card), page, card)

    def test_a_wrong_page_and_a_second_entry_are_named(self):
        user, net = "- [DHH](../cards/user-ar/DHH-X.md): open.\n", "- [NRF](NRF_x.md): open.\n"
        self.assertEqual(dr.list_problems({dr.ACTIVE_LIST: [net, user]}), [])            # one page: every card on it
        self.assertEqual(dr.list_problems({dr.ACTIVE_LIST: [net], dr.SECOND_PAGE: [user]}), [])
        wrong = dr.list_problems({dr.ACTIVE_LIST: [net, user], dr.SECOND_PAGE: []})
        self.assertEqual(len(wrong), 1)
        self.assertIn(dr.SECOND_PAGE, wrong[0])
        twice = dr.list_problems({dr.ACTIVE_LIST: [net], dr.SECOND_PAGE: [user, user]})
        self.assertEqual([x for x in twice if "two entries" in x], twice)
        self.assertEqual(len(twice), 1)


class WhatACloseMoves(ARepository):
    def test_the_file_its_entry_its_links_and_its_path_in_the_ledger(self):
        self.set_closed("docs/refound/GLM_gross_marks_2026-11-22.md")
        self.close("GLM")
        self.assertEqual(self.rc, 0)
        self.assertFalse(self.there("docs/refound/GLM_gross_marks_2026-11-22.md"))
        self.assertTrue(self.there("docs/record/refound/GLM_gross_marks_2026-11-22.md"))
        self.assertNotIn("[GLM]", self.get("docs/refound/CARDS.md"))
        self.assertIn("- [GLM](GLM_gross_marks_2026-11-22.md)", self.get("docs/record/refound/CARDS_part2.md"))
        self.assertIn("(../record/refound/GLM_gross_marks_2026-11-22.md)", self.get("docs/refound/GL5_third_band_2026-12-02.md"))
        ledger = json.loads(self.get("docs/CONFIG_promotion_ledger.json"))
        self.assertEqual(ledger["knobs"][0]["card"], "docs/record/refound/GLM_gross_marks_2026-11-22.md")

    def test_a_stray_carriage_return_in_the_list_joins_no_entries(self):
        path = os.path.join(self.root, "docs/refound/CARDS.md")
        with open(path, "wb") as fh:
            fh.write(LIST.replace("entry.\n", "entry.\r\n").replace("\n", "\r\n").encode())     # SEN's line ends CR CR LF
        self.git("add", "-A")
        self.set_closed("docs/refound/GLM_gross_marks_2026-11-22.md")
        self.close("GLM")
        self.assertEqual([x[:6] for x in self.get("docs/refound/CARDS.md").split("\n") if x.startswith("- [")], ["- [SEN", "- [GL5"])

    def test_an_entry_leaves_the_second_page(self):
        self.put("docs/cards/user-ar/DHH-HOLDS.md", CARD.format(id="DHH", status="open", text="."))
        second = "# The second page\n\n- [DHH](../cards/user-ar/DHH-HOLDS.md): open, 2026-12-01: the holds.\n"
        self.put(dr.SECOND_PAGE, second)
        self.git("add", "-A")
        self.set_closed("docs/cards/user-ar/DHH-HOLDS.md")
        self.close("DHH")
        self.assertEqual(self.rc, 0)
        self.assertEqual(self.get(dr.SECOND_PAGE), "# The second page\n\n")
        self.assertEqual(self.get("docs/refound/CARDS.md"), LIST)                     # the first page is not touched
        self.assertIn("- [DHH](../cards/user-ar/DHH-HOLDS.md)", self.get("docs/record/refound/CARDS_part2.md"))
        self.assertTrue(self.there("docs/record/cards/user-ar/DHH-HOLDS.md"))

    def test_an_open_card_stays(self):
        with self.assertRaises(SystemExit):
            self.close("GLM")
        self.assertTrue(self.there("docs/refound/GLM_gross_marks_2026-11-22.md"))


class ANewDocumentThatIsNotStaged(ARepository):
    NEW = "docs/refound/NEW_card_2026-12-27.md"

    def test_its_links_are_corrected_and_it_stays_unstaged(self):
        self.put(self.NEW, CARD.format(id="NEW", status="open", text="From [GLM](GLM_gross_marks_2026-11-22.md)."))
        self.set_closed("docs/refound/GLM_gross_marks_2026-11-22.md")
        printed = self.close("GLM")
        self.assertIn(self.NEW, printed)
        self.assertIn("(../record/refound/GLM_gross_marks_2026-11-22.md)", self.get(self.NEW))
        self.assertIn("?? " + self.NEW, self.git("status", "--short", "--untracked-files=all"))

    def test_it_cannot_be_the_card_that_closes(self):
        self.put(self.NEW, CARD.format(id="NEW", status="closed", text="."))
        with self.assertRaisesRegex(SystemExit, "not staged"):
            self.close("NEW")
        self.assertTrue(self.there(self.NEW))


if __name__ == "__main__":
    unittest.main()
