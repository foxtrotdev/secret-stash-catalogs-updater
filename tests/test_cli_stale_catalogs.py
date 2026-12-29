import tempfile
import unittest
from pathlib import Path

from secretstash_updater import __main__ as cli


class StaleCatalogCleanupTests(unittest.TestCase):
    def test_build_removes_stale_json_catalogs_and_keeps_unrelated_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "out"
            stale = [
                out / "catalogs" / "stale-extra.json",
                out / "registry" / "catalogs" / "stale-extra.json",
            ]
            for path in stale:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("{}", encoding="utf-8")
            keep = out / "catalogs" / "custom-note.txt"
            keep.write_text("keep", encoding="utf-8")

            rc = cli.main(
                [
                    "build",
                    "--out",
                    str(out),
                    "--base-url",
                    "https://example.org/sscu",
                ]
            )
            self.assertEqual(rc, 0)
            for path in stale:
                self.assertFalse(path.exists(), path)
            self.assertEqual(
                sorted(p.name for p in (out / "catalogs").iterdir()),
                ["custom-note.txt"],
            )
            self.assertEqual(
                sorted(p.name for p in (out / "registry" / "catalogs").iterdir()),
                [],
            )
            self.assertTrue(keep.is_file())


if __name__ == "__main__":
    unittest.main()
