import unittest

from secretstash_updater import registry


class BuildSourcesTests(unittest.TestCase):
    def test_builds_primary_and_named_mirrors_deterministically(self):
        doc = registry.build_sources(
            "https://primary.example.test/sscu/",
            ["https://mirror1.example.test/sscu/", "https://mirror2.example.test/"],
        )

        self.assertEqual(
            doc,
            {
                "format": "secret-stash-sources",
                "version": 1,
                "base_url": "https://primary.example.test/sscu",
                "sources": [
                    {"name": "primary", "url": "https://primary.example.test/sscu"},
                    {"name": "mirror-1", "url": "https://mirror1.example.test/sscu"},
                    {"name": "mirror-2", "url": "https://mirror2.example.test"},
                ],
            },
        )
        self.assertEqual(
            registry._json_bytes(doc),
            (
                '{"base_url":"https://primary.example.test/sscu","format":'
                '"secret-stash-sources","sources":[{"name":"primary","url":'
                '"https://primary.example.test/sscu"},{"name":"mirror-1","url":'
                '"https://mirror1.example.test/sscu"},{"name":"mirror-2","url":'
                '"https://mirror2.example.test"}],"version":1}\n'
            ).encode("utf-8"),
        )

    def test_without_mirrors_has_only_primary_and_rejects_bad_values(self):
        doc = registry.build_sources("https://example.test/")
        self.assertEqual(
            doc["sources"], [{"name": "primary", "url": "https://example.test"}]
        )
        self.assertEqual(doc["base_url"], "https://example.test")
        with self.assertRaises(ValueError):
            registry.build_sources("")
        with self.assertRaises(ValueError):
            registry.build_sources("https://example.test", [""])
        with self.assertRaises(ValueError):
            registry.build_sources("https://example.test", [123])


if __name__ == "__main__":
    unittest.main()
