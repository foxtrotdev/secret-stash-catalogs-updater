import hashlib
import importlib.util
import io
import json
import re
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOOL_PATH = HERE.parent / "tools" / "build_site.py"
SPEC = importlib.util.spec_from_file_location("sscu_build_site", TOOL_PATH)
build_site = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(build_site)

ASSET_URL = (
    "https://github.com/foxtrotdev/secret-stash-catalogs-updater/"
    "releases/latest/download/SecretStashCatalogsUpdater.pkg"
)
NO_VENDOR_MENTIONS = re.compile("pkg" + r"[-_]?" + "zone", re.IGNORECASE)


def catalog_doc(title_id, name):
    return {
        "format": "secret-stash-catalog",
        "version": 1,
        "titles": {
            title_id: {
                "info": {"name": name, "type": "game"},
                "game": [
                    {
                        "version": "1.0",
                        "size": 123,
                        "sources": [
                            {"access": "direct", "urls": ["https://example.test/a.pkg"]}
                        ],
                    }
                ],
            }
        },
    }


def write_json(path, doc):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(doc, separators=(",", ":")), encoding="utf-8")


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


class BuildSiteTests(unittest.TestCase):
    def make_out(self, root: Path):
        out = root / "out"
        pkg = out / "portable-ps4" / "SecretStashCatalogsUpdater.pkg"
        pkg.parent.mkdir(parents=True, exist_ok=True)
        pkg.write_bytes(b"fake-pkg-bytes")
        return out, pkg

    def test_build_site_writes_manifest_update_and_empty_catalogs(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            out, pkg = self.make_out(root)
            site = root / "site"
            manifest = build_site.build_site(
                out,
                site,
                pkg_path=pkg,
                version="0.24.1",
                asset_url=ASSET_URL,
            )

            self.assertEqual(manifest["schema"], 1)
            self.assertEqual(manifest["app"], {
                "version": "0.24.1",
                "url": ASSET_URL,
                "size": pkg.stat().st_size,
                "sha256": sha256(pkg),
            })
            self.assertEqual(manifest["catalogs"], [])
            self.assertEqual(build_site.CATALOGS, ())
            self.assertTrue((site / ".nojekyll").is_file())
            self.assertFalse((site / "catalogs").exists())
            self.assertFalse(any(p.suffix == ".pkg" for p in site.rglob("*")))
            index = (site / "index.html").read_text(encoding="utf-8")
            for text in [
                "Secret Stash Catalogs Updater",
                "v0.24.1",
                "Keeps Secret Stash catalogs up to date.",
                "Download SSCU PKG",
                ASSET_URL,
                "Download Secret Stash 00.13",
                build_site.SECRET_STASH_PKG_URL,
                "What you need",
                "Setup (5 steps)",
                "Install Secret Stash",
                "Install SSCU",
                "Catalogs &gt; Add catalog",
                "Home &gt; Update catalogs",
                "Restart Secret Stash",
                "Settings",
                "Add from phone",
                "Send JSON",
                "How to add your own catalog",
                "Troubleshooting",
                "No QR code?",
                "Update failed or no internet?",
                "Secret Stash: not found?",
                "Info &rarr; Update source",
                "No game files are hosted on this page.",
                "No telemetry.",
                "phone server works only on your local network (LAN)",
                "Not affiliated with Sony, PlayStation, or Secret Stash.",
                "derivative of the Secret Stash icon by ThaMrX",
                "Code is MIT (icon, font, and third-party components excepted).",
                "archival mirror",
                "MIT",
                "OFL",
                f"{pkg.stat().st_size / (1024 * 1024):.1f} MB",
                sha256(pkg)[:16],
            ]:
                self.assertIn(text, index)
            self.assertIsNone(NO_VENDOR_MENTIONS.search(index))
            self.assertNotIn("<script", index)
            self.assertNotIn("<link", index)
            self.assertNotIn('src="http', index)

            self.assertEqual(
                sorted(p.name for p in site.iterdir()),
                [".nojekyll", "bootstrap.json", "index.html", "manifest.json", "update.json"],
            )

            on_disk_manifest = json.loads((site / "manifest.json").read_text("utf-8"))
            self.assertEqual(on_disk_manifest, manifest)
            update = json.loads((site / "update.json").read_text("utf-8"))
            self.assertEqual(update, manifest["app"])
            bootstrap = json.loads((site / "bootstrap.json").read_text("utf-8"))
            self.assertEqual(bootstrap, {
                "schema": 1,
                "base_url": build_site.DEFAULT_BASE_URL,
                "mirror_url": "",
                "manifest_url": "",
            })

    def test_build_site_uses_pkg_meta_and_defaults(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            out, _ = self.make_out(root)
            (out / "portable-ps4" / "SecretStashCatalogsUpdater.pkg").unlink()
            meta = root / "release.json"
            meta.write_text(
                json.dumps({
                    "version": "0.24.1",
                    "size": 123456,
                    "sha256": "a" * 64,
                }),
                encoding="utf-8",
            )
            site = root / "site"
            manifest = build_site.build_site(
                out, site, pkg_meta=meta,
                base_url="https://pages.example.test/sscu",
                mirror_url="https://mirror.example.test/sscu",
            )
            bootstrap = json.loads((site / "bootstrap.json").read_text("utf-8"))
            self.assertEqual(bootstrap, {
                "schema": 1,
                "base_url": "https://pages.example.test/sscu",
                "mirror_url": "https://mirror.example.test/sscu",
                "manifest_url": "",
            })
            self.assertEqual(manifest["app"]["version"], "0.24.1")
            self.assertEqual(manifest["app"]["size"], 123456)
            self.assertEqual(manifest["app"]["sha256"], "a" * 64)
            self.assertEqual(manifest["app"]["url"], ASSET_URL)
            self.assertEqual(manifest["catalogs"], [])
            self.assertEqual(build_site.DEFAULT_VERSION, "0.24.1")

            with self.assertRaises(ValueError):
                build_site.build_site(out, site, pkg_meta=meta, version="9.9.9")

    def test_build_site_ignores_unrelated_out_catalogs_and_requires_pkg_meta(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            out, pkg = self.make_out(root)
            write_json(out / "catalogs" / "unrelated.json", catalog_doc("CUSA00001", "Demo"))
            site = root / "site"
            manifest = build_site.build_site(out, site, pkg_path=pkg)
            self.assertEqual(manifest["catalogs"], [])
            self.assertFalse((site / "catalogs").exists())

            empty_out = root / "empty-out"
            empty_out.mkdir()
            with self.assertRaises(ValueError):
                build_site.build_site(empty_out, root / "site2")

    def test_validate_catalog_json_rejects_invalid_documents(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "catalog.json"
            write_json(path, catalog_doc("CUSA00001", "Demo"))
            build_site.validate_catalog_json(path)

            write_json(path, {"format": "wrong", "version": 1, "titles": {"X": {}}})
            with self.assertRaises(ValueError):
                build_site.validate_catalog_json(path)

            write_json(path, {"format": "secret-stash-catalog", "version": 1, "titles": {}})
            with self.assertRaises(ValueError):
                build_site.validate_catalog_json(path)

    def test_cli_main_builds_site(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            out, pkg = self.make_out(root)
            site = root / "site"
            stdout = io.StringIO()
            stderr = io.StringIO()
            with redirect_stdout(stdout), redirect_stderr(stderr):
                code = build_site.main(
                    [
                        "--out",
                        str(out),
                        "--site",
                        str(site),
                        "--pkg",
                        str(pkg),
                        "--version",
                        "0.24.1",
                        "--asset-url",
                        ASSET_URL,
                    ]
                )
            self.assertEqual(code, 0, stderr.getvalue())
            self.assertIn("site ->", stdout.getvalue())
            self.assertIn("0 catalogs", stdout.getvalue())
            self.assertTrue((site / "manifest.json").is_file())


if __name__ == "__main__":
    unittest.main()
