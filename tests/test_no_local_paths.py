import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SKIP_DIRS = {".git", "__pycache__", "build", "out"}
SKIP_SUFFIX = {".ttf", ".png", ".pkg", ".o", ".elf", ".oelf", ".bin", ".so"}
PATTERNS = [
    re.compile(r"/Users/"),
    re.compile(r"/home/"),
    re.compile(r"/private/var"),
    re.compile(r"myprojects"),
    re.compile(r"ghp_[A-Za-z0-9]"),
    re.compile(r"github_pat_[A-Za-z0-9_]"),
]
NO_BUNDLED_VENDOR = re.compile("pkg" + r"[-_]?" + "zone", re.IGNORECASE)


class NoLocalPathLeakTests(unittest.TestCase):
    def test_text_files_have_no_local_paths_or_tokens(self):
        bad = []
        skip_names = {"test_no_local_paths.py", "build.sh"}
        for p in ROOT.rglob("*"):
            if not p.is_file() or p.suffix in SKIP_SUFFIX or p.name in skip_names:
                continue
            if any(part in SKIP_DIRS for part in p.parts):
                continue
            try:
                text = p.read_text(encoding="utf-8")
            except (UnicodeDecodeError, OSError):
                continue
            for pat in PATTERNS:
                if pat.search(text):
                    bad.append(f"{p.relative_to(ROOT)}: {pat.pattern}")
        self.assertEqual(bad, [], "local paths or tokens found: " + "; ".join(bad))

    def test_repo_has_no_bundled_catalog_vendor_mentions(self):
        bad = []
        skip_dirs = {".git", "__pycache__", "build", "out", "site"}
        # Startup legacy cleanup in sscu_core.c must match the old bundled
        # filename prefix; this is the only allowed vendor reference in code.
        cleanup_allowlist = {Path("ps4") / "src" / "sscu_core.c"}
        for p in ROOT.rglob("*"):
            if not p.is_file() or p.suffix in SKIP_SUFFIX:
                continue
            if any(part in skip_dirs for part in p.parts):
                continue
            rel = p.relative_to(ROOT)
            if rel in cleanup_allowlist:
                continue
            try:
                text = p.read_text(encoding="utf-8")
            except (UnicodeDecodeError, OSError):
                continue
            if NO_BUNDLED_VENDOR.search(text):
                bad.append(str(rel))
        self.assertEqual(bad, [], "bundled vendor mentions found: " + "; ".join(bad))
        cleanup_src = (ROOT / "ps4" / "src" / "sscu_core.c").read_text(encoding="utf-8")
        self.assertIn("sscu_cleanup_legacy_catalogs", cleanup_src)
        self.assertIn("legacy cleanup removed=%s dir=%s", cleanup_src)
        self.assertIn("legacy cleanup summary removed=%d", cleanup_src)

    def test_build_script_strips_debug_and_has_leak_guard(self):
        script = (ROOT / "ps4" / "build.sh").read_text(encoding="utf-8")
        self.assertIn("-DNDEBUG", script)
        self.assertIn("-ffile-prefix-map=", script)
        self.assertIn("leak guard", script)
        self.assertIn('LEAK_RE=', script)
        self.assertIn("cd \"$BUILD\" && \"$CREATE_FSELF\"", script)


if __name__ == "__main__":
    unittest.main()
