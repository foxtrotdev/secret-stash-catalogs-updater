import hashlib
import json
import subprocess
import tempfile
import unittest
import urllib.request
from pathlib import Path
from urllib.parse import urlsplit

from secretstash_updater import __main__ as cli
from secretstash_updater import registry
from secretstash_updater.catalog import serialize_catalog

HERE = Path(__file__).resolve().parent
VALIDATOR = HERE.parent / "registry_validate.cjs"

DEMO_CATALOG = {
    "format": "secret-stash-catalog",
    "version": 1,
    "titles": {
        "CUSA00001": {
            "info": {"name": "Demo Game", "type": "game"},
            "game": [
                {
                    "sources": [
                        {"access": "direct", "urls": ["https://example.test/a.pkg"]}
                    ]
                }
            ],
        }
    },
}
DEMO_CATALOG_BYTES = serialize_catalog(DEMO_CATALOG)


class RegistryConsumerEndToEndTests(unittest.TestCase):
    """Simulate the PS4 app consuming the clean registry and a catalog."""

    def test_clean_build_registry_serves_no_catalogs(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "out"
            rc = cli.main(
                [
                    "build",
                    "--out",
                    str(out),
                    "--base-url",
                    "https://example.org",
                ]
            )
            self.assertEqual(rc, 0)
            server, port = registry.serve(out / "registry", port=0)
            try:
                base = "http://127.0.0.1:%d" % port
                listing = json.loads(
                    urllib.request.urlopen(
                        base + "/api/registry/catalogs?limit=500", timeout=5
                    ).read()
                )
                self.assertEqual(listing["items"], [])
                self.assertFalse((out / "registry" / "catalogs").exists())
            finally:
                server.shutdown()
                server.server_close()
                server.server_thread.join(timeout=2)

    def test_registry_lists_user_catalog_with_matching_hash_and_valid_json(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "out"
            registry.write_static_registry(
                out, {"demo-catalog": DEMO_CATALOG_BYTES}, "https://example.org"
            )
            server, port = registry.serve(out, port=0)
            try:
                base = "http://127.0.0.1:%d" % port
                listing = json.loads(
                    urllib.request.urlopen(
                        base + "/api/registry/catalogs?limit=500", timeout=5
                    ).read()
                )
                self.assertEqual(len(listing["items"]), 1)
                item = listing["items"][0]
                self.assertEqual(item["name"], "demo-catalog")
                path = urlsplit(item["url"]).path
                body = urllib.request.urlopen(base + path, timeout=5).read()
                self.assertEqual(hashlib.sha256(body).hexdigest(), item["hash"])
                doc = json.loads(body)
                self.assertEqual(doc["format"], "secret-stash-catalog")
                self.assertEqual(doc["version"], 1)
                self.assertEqual(item["titles"], 1)
                self.assertEqual(path, "/catalogs/demo-catalog.json")
            finally:
                server.shutdown()
                server.server_close()
                server.server_thread.join(timeout=2)

            script = (
                "const fs=require('fs');"
                "const v=require(process.argv[1]).validateCatalog;"
                "const r=v(fs.readFileSync(process.argv[2],'utf8'));"
                "process.stdout.write(JSON.stringify(r));"
            )
            try:
                proc = subprocess.run(
                    ["node", "-e", script, str(VALIDATOR), str(out / "catalogs" / "demo-catalog.json")],
                    text=True,
                    capture_output=True,
                    timeout=20,
                )
            except FileNotFoundError:
                self.skipTest("node not installed")
            self.assertEqual(proc.returncode, 0, proc.stderr)
            result = json.loads(proc.stdout)
            self.assertTrue(result["ok"], result["errors"])


if __name__ == "__main__":
    unittest.main()
