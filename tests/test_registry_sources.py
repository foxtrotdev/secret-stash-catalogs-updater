import json
import tempfile
import unittest
import urllib.request
from pathlib import Path

from secretstash_updater import registry


class SourcesEndpointTests(unittest.TestCase):
    def test_server_serves_sources_json_from_registry_directory(self):
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            sources = {
                "format": "secret-stash-sources",
                "version": 1,
                "sources": [{"name": "primary", "url": "https://example.org"}],
            }
            (directory / "sources.json").write_text(json.dumps(sources), encoding="utf-8")
            server, port = registry.serve(directory)
            try:
                response = urllib.request.urlopen(
                    "http://127.0.0.1:%d/sources.json" % port, timeout=5
                )
                self.assertEqual(response.status, 200)
                self.assertEqual(json.loads(response.read()), sources)
            finally:
                server.shutdown()
                server.server_close()
                server.server_thread.join(timeout=2)


if __name__ == "__main__":
    unittest.main()
