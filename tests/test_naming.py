import copy
import json
import subprocess
import unittest
from pathlib import Path

from secretstash_updater import naming

HERE = Path(__file__).resolve().parent
VALIDATOR = HERE.parent / "registry_validate.cjs"


def _package(url):
    return {"sources": [{"access": "direct", "urls": [url]}]}


def _title(name, kind="game", region=None, url=None, title_id="CUSA00001"):
    entry = {
        "info": {"name": name, "type": kind},
        "game": [_package(url or "https://example.test/%s.pkg" % title_id)],
    }
    if region is not None:
        entry["region"] = region
    return entry


def _doc(titles):
    return {"format": "secret-stash-catalog", "version": 1, "titles": titles}


class CleanTitleNameTests(unittest.TestCase):
    def test_removes_symbols_sanitizes_and_collapses_whitespace(self):
        self.assertEqual(
            naming.clean_title_name("Test Drive Legends\u2122"),
            "Test Drive Legends",
        )
        self.assertEqual(
            naming.clean_title_name("Game\u00ae <Deluxe> \u00a9\x00 Edition\x7f"),
            "Game Deluxe Edition",
        )
        self.assertEqual(
            naming.clean_title_name("  Cafe\u0301   Edition  "),
            "Caf\u00e9 Edition",
        )

    def test_limits_to_200_chars_and_uses_fallback(self):
        self.assertEqual(len(naming.clean_title_name("A" * 250)), 200)
        self.assertEqual(naming.clean_title_name("   ", "CUSA00001"), "CUSA00001")
        self.assertEqual(naming.clean_title_name("", "fallback"), "fallback")
        self.assertEqual(naming.clean_title_name(" \x00 ", "fallback"), "fallback")
        self.assertEqual(naming.clean_title_name(None, "fallback"), "fallback")


class NormalizeNameTests(unittest.TestCase):
    def test_normalizes_symbols_case_accents_and_punctuation(self):
        self.assertEqual(
            naming.normalize_name("Test Drive Legends\u2122"),
            naming.normalize_name("Test Drive Legends"),
        )
        self.assertEqual(
            naming.normalize_name("  GRAND-theft: auto V! "),
            "grand theft auto v",
        )
        self.assertEqual(
            naming.normalize_name("Caf\u00e9 \u00c9dition"),
            "cafe edition",
        )

    def test_keeps_different_subtitles_distinct(self):
        self.assertNotEqual(
            naming.normalize_name(
                "Test Quest: The Following \u2013 Enhanced Edition"
            ),
            naming.normalize_name("Test Quest: The Following"),
        )


class DedupeCatalogsTests(unittest.TestCase):
    def test_same_title_id_name_and_kind_keeps_priority_winner(self):
        catalogs = {
            "homebrew-main": _doc(
                {"CUSA00419": _title("Test Drive Legends", title_id="CUSA00419")}
            ),
            "custom-a": _doc(
                {"CUSA00419": _title("Test Drive Legends\u2122", title_id="CUSA00419")}
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        self.assertEqual(set(result), set(catalogs))
        self.assertEqual(set(result["homebrew-main"]["titles"]), {"CUSA00419"})
        self.assertEqual(result["custom-a"]["titles"], {})
        self.assertEqual(result["homebrew-main"]["format"], "secret-stash-catalog")
        self.assertEqual(result["homebrew-main"]["version"], 1)
        self.assertEqual(
            result["homebrew-main"]["titles"]["CUSA00419"]["info"]["name"],
            "Test Drive Legends",
        )

    def test_priority_order_resolves_shared_title_ids(self):
        catalogs = {
            "homebrew-main": _doc(
                {"CUSA00001": _title("Same Game", title_id="CUSA00001")}
            ),
            "custom-b": _doc(
                {
                    "CUSA00001": _title("Same Game", title_id="CUSA00001"),
                    "CUSA00002": _title("Same Game 2", title_id="CUSA00002"),
                }
            ),
            "custom-a": _doc(
                {
                    "CUSA00001": _title("Same Game", title_id="CUSA00001"),
                    "CUSA00002": _title("Same Game 2", title_id="CUSA00002"),
                }
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        self.assertEqual(set(result["homebrew-main"]["titles"]), {"CUSA00001"})
        self.assertEqual(set(result["custom-b"]["titles"]), {"CUSA00002"})
        self.assertEqual(result["custom-a"]["titles"], {})

    def test_custom_priority_can_pick_other_catalog(self):
        catalogs = {
            "homebrew-main": _doc(
                {"CUSA00001": _title("Same Game", title_id="CUSA00001")}
            ),
            "custom-a": _doc(
                {"CUSA00001": _title("Same Game", title_id="CUSA00001")}
            ),
        }
        result = naming.dedupe_catalogs(
            catalogs, priority=["custom-a", "homebrew-main"]
        )
        self.assertEqual(result["homebrew-main"]["titles"], {})
        self.assertEqual(set(result["custom-a"]["titles"]), {"CUSA00001"})

    def test_same_title_id_different_kind_keeps_both_and_marks_app_as_mod(self):
        catalogs = {
            "homebrew-main": _doc(
                {
                    "CUSA03991": _title(
                        "Test Quest: The Following \u2013 Enhanced Edition",
                        kind="game",
                        title_id="CUSA03991",
                    )
                }
            ),
            "custom-a": _doc(
                {
                    "CUSA03991": _title(
                        "Test Quest: The Following \u2013 Enhanced Edition",
                        kind="app",
                        title_id="CUSA03991",
                    )
                }
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        self.assertIn("CUSA03991", result["homebrew-main"]["titles"])
        self.assertIn("CUSA03991", result["custom-a"]["titles"])
        self.assertEqual(
            result["homebrew-main"]["titles"]["CUSA03991"]["info"]["name"],
            "Test Quest: The Following \u2013 Enhanced Edition",
        )
        self.assertEqual(
            result["custom-a"]["titles"]["CUSA03991"]["info"]["name"],
            "Test Quest: The Following \u2013 Enhanced Edition [MOD]",
        )

    def test_app_with_existing_mod_suffix_is_not_doubled(self):
        catalogs = {
            "homebrew-main": _doc(
                {"CUSA00001": _title("Base Game", title_id="CUSA00001")}
            ),
            "custom-a": _doc(
                {
                    "CUSA00001": _title(
                        "Base Game [MOD]",
                        kind="app",
                        title_id="CUSA00001",
                    )
                }
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        self.assertEqual(
            result["custom-a"]["titles"]["CUSA00001"]["info"]["name"],
            "Base Game [MOD]",
        )

    def test_same_title_id_different_name_both_kept(self):
        catalogs = {
            "homebrew-main": _doc(
                {"CUSA00001": _title("Game One", title_id="CUSA00001")}
            ),
            "custom-a": _doc(
                {"CUSA00001": _title("Game Two", title_id="CUSA00001")}
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        self.assertIn("CUSA00001", result["homebrew-main"]["titles"])
        self.assertIn("CUSA00001", result["custom-a"]["titles"])
        self.assertEqual(
            result["homebrew-main"]["titles"]["CUSA00001"]["info"]["name"],
            "Game One",
        )
        self.assertEqual(
            result["custom-a"]["titles"]["CUSA00001"]["info"]["name"],
            "Game Two",
        )

    def test_same_display_name_different_title_ids_gets_region_suffixes(self):
        catalogs = {
            "homebrew-main": _doc(
                {
                    "CUSA00001": _title(
                        "Test Drive Legends\u2122", region="EU", title_id="CUSA00001"
                    ),
                    "CUSA00002": _title(
                        "Rogue Galaxy", region="EU", title_id="CUSA00002"
                    ),
                }
            ),
            "custom-a": _doc(
                {
                    "CUSA00003": _title(
                        "Test Drive Legends", region="US", title_id="CUSA00003"
                    ),
                }
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        self.assertEqual(
            result["homebrew-main"]["titles"]["CUSA00001"]["info"]["name"],
            "Test Drive Legends [EU]",
        )
        self.assertEqual(
            result["custom-a"]["titles"]["CUSA00003"]["info"]["name"],
            "Test Drive Legends [US]",
        )
        self.assertEqual(
            result["homebrew-main"]["titles"]["CUSA00002"]["info"]["name"],
            "Rogue Galaxy",
        )

    def test_same_name_same_region_collision_falls_back_to_title_ids(self):
        catalogs = {
            "homebrew-main": _doc(
                {
                    "CUSA00001": _title(
                        "Red Dead Redemption 2", region="EU", title_id="CUSA00001"
                    ),
                    "CUSA00002": _title(
                        "Red Dead Redemption 2", region="EU", title_id="CUSA00002"
                    ),
                }
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        names = {
            tid: result["homebrew-main"]["titles"][tid]["info"]["name"]
            for tid in ("CUSA00001", "CUSA00002")
        }
        self.assertEqual(names["CUSA00001"], "Red Dead Redemption 2 [EU] [CUSA00001]")
        self.assertEqual(names["CUSA00002"], "Red Dead Redemption 2 [EU] [CUSA00002]")

    def test_missing_region_collision_falls_back_to_title_ids(self):
        catalogs = {
            "homebrew-main": _doc(
                {
                    "CUSA00001": _title("Same Name", title_id="CUSA00001"),
                    "CUSA00002": _title("Same Name", title_id="CUSA00002"),
                }
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        self.assertEqual(
            result["homebrew-main"]["titles"]["CUSA00001"]["info"]["name"],
            "Same Name [CUSA00001]",
        )
        self.assertEqual(
            result["homebrew-main"]["titles"]["CUSA00002"]["info"]["name"],
            "Same Name [CUSA00002]",
        )

    def test_symbols_are_cleaned_when_adding_suffixes(self):
        catalogs = {
            "homebrew-main": _doc(
                {
                    "CUSA00001": _title(
                        "Game\u00ae", region="EU", title_id="CUSA00001"
                    ),
                    "CUSA00002": _title(
                        "Game\u2122", region="US", title_id="CUSA00002"
                    ),
                    "CUSA00003": _title("App\u00a9", kind="app", title_id="CUSA00003"),
                }
            ),
            "custom-a": _doc(
                {
                    "CUSA00003": _title(
                        "App\u00a9", kind="game", title_id="CUSA00003"
                    ),
                }
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        pkg = result["homebrew-main"]["titles"]
        self.assertEqual(pkg["CUSA00001"]["info"]["name"], "Game [EU]")
        self.assertEqual(pkg["CUSA00002"]["info"]["name"], "Game [US]")
        self.assertEqual(pkg["CUSA00003"]["info"]["name"], "App [MOD]")

    def test_truncation_keeps_names_within_200_chars_and_distinct(self):
        long_name = "Very Long Game Title " + "X" * 220
        catalogs = {
            "homebrew-main": _doc(
                {
                    "CUSA00001": _title(
                        long_name, region="EU", title_id="CUSA00001"
                    ),
                    "CUSA00002": _title(
                        long_name, region="EU", title_id="CUSA00002"
                    ),
                }
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        pkg = result["homebrew-main"]["titles"]
        first = pkg["CUSA00001"]["info"]["name"]
        second = pkg["CUSA00002"]["info"]["name"]
        self.assertLessEqual(len(first), 200)
        self.assertLessEqual(len(second), 200)
        self.assertNotEqual(first, second)
        self.assertTrue(first.endswith("[CUSA00001]"))
        self.assertTrue(second.endswith("[CUSA00002]"))

    def test_unique_names_are_untouched_and_titles_sorted(self):
        catalogs = {
            "homebrew-main": _doc(
                {
                    "CUSA00002": _title("Zeta Game", title_id="CUSA00002"),
                    "CUSA00001": _title("Alpha Game", title_id="CUSA00001"),
                }
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        titles = result["homebrew-main"]["titles"]
        self.assertEqual(list(titles), ["CUSA00001", "CUSA00002"])
        self.assertEqual(titles["CUSA00001"]["info"]["name"], "Alpha Game")
        self.assertEqual(titles["CUSA00002"]["info"]["name"], "Zeta Game")

    def test_input_documents_are_not_mutated(self):
        catalogs = {
            "homebrew-main": _doc(
                {
                    "CUSA00001": _title(
                        "Test Drive Legends", region="EU", title_id="CUSA00001"
                    ),
                    "CUSA00002": _title(
                        "Test Drive Legends", region="EU", title_id="CUSA00002"
                    ),
                }
            ),
            "custom-a": _doc(
                {
                    "CUSA00001": _title(
                        "Test Drive Legends", kind="app", title_id="CUSA00001"
                    ),
                }
            ),
        }
        before = copy.deepcopy(catalogs)
        result = naming.dedupe_catalogs(catalogs)
        self.assertEqual(catalogs, before)
        self.assertIsNot(result["homebrew-main"], catalogs["homebrew-main"])
        self.assertIsNot(
            result["homebrew-main"]["titles"]["CUSA00001"],
            catalogs["homebrew-main"]["titles"]["CUSA00001"],
        )

    def test_priority_slugs_come_first_in_given_order_and_rest_stably(self):
        catalogs = {
            "zeta": _doc({"CUSA00001": _title("Game", title_id="CUSA00001")}),
            "alpha": _doc({"CUSA00001": _title("Game", title_id="CUSA00001")}),
            "homebrew-main": _doc(
                {"CUSA00001": _title("Game", title_id="CUSA00001")}
            ),
        }
        result = naming.dedupe_catalogs(catalogs, priority=["homebrew-main"])
        self.assertEqual(set(result["homebrew-main"]["titles"]), {"CUSA00001"})
        self.assertEqual(result["zeta"]["titles"], {})
        self.assertEqual(result["alpha"]["titles"], {})
        self.assertEqual(
            result, naming.dedupe_catalogs(catalogs, priority=["homebrew-main"])
        )
        result2 = naming.dedupe_catalogs(catalogs, priority=["zeta", "homebrew-main"])
        self.assertEqual(set(result2["zeta"]["titles"]), {"CUSA00001"})
        self.assertEqual(result2["homebrew-main"]["titles"], {})
        self.assertEqual(result2["alpha"]["titles"], {})

    def test_deterministic_output(self):
        catalogs = {
            "homebrew-main": _doc(
                {"CUSA00001": _title("Same", region="EU", title_id="CUSA00001")}
            ),
            "custom-a": _doc(
                {"CUSA00002": _title("Same", region="US", title_id="CUSA00002")}
            ),
        }
        self.assertEqual(
            naming.dedupe_catalogs(catalogs),
            naming.dedupe_catalogs(catalogs),
        )

    def test_official_validator_accepts_deduped_renamed_fixture(self):
        catalogs = {
            "homebrew-main": _doc(
                {
                    "CUSA00001": _title(
                        "Test Drive Legends\u2122",
                        region="EU",
                        title_id="CUSA00001",
                    ),
                    "CUSA00002": _title(
                        "Test Drive Legends",
                        region="US",
                        title_id="CUSA00002",
                    ),
                    "CUSA00010": _title(
                        "Test Quest", kind="game", title_id="CUSA00010"
                    ),
                    "CUSA00011": _title("Dup Name", title_id="CUSA00011"),
                    "CUSA00012": _title("Dup Name", title_id="CUSA00012"),
                }
            ),
            "custom-a": _doc(
                {
                    "CUSA00010": _title(
                        "Test Quest", kind="app", title_id="CUSA00010"
                    ),
                    "CUSA00001": _title(
                        "Test Drive Legends",
                        region="US",
                        title_id="CUSA00001",
                    ),
                }
            ),
        }
        result = naming.dedupe_catalogs(catalogs)
        script = (
            "const fs=require('fs');"
            "const v=require(process.argv[1]).validateCatalog;"
            "const r=v(fs.readFileSync(0,'utf8'));"
            "process.stdout.write(JSON.stringify(r));"
        )
        for slug, doc in result.items():
            with self.subTest(slug=slug):
                try:
                    proc = subprocess.run(
                        ["node", "-e", script, str(VALIDATOR)],
                        input=json.dumps(doc),
                        text=True,
                        capture_output=True,
                        timeout=20,
                    )
                except FileNotFoundError:
                    self.skipTest("node is not installed")
                self.assertEqual(proc.returncode, 0, proc.stderr)
                validation = json.loads(proc.stdout)
                self.assertTrue(validation["ok"], validation["errors"])


if __name__ == "__main__":
    unittest.main()
