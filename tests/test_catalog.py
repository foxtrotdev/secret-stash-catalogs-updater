import hashlib
import json
import unittest

from secretstash_updater.catalog import (
    catalog_sha256,
    catalog_stats,
    serialize_catalog,
)


class CatalogStatsTests(unittest.TestCase):
    def test_source_kinds_and_title_types_follow_validator_semantics(self):
        direct = {"access": "direct", "urls": ["https://example.test/file.pkg"]}
        direct_archive = {
            "access": "direct",
            "urls": ["https://example.test/file.pkg"],
            "archive": {"format": "zip"},
        }
        hoster = {"access": "hoster", "urls": ["https://example.test/page"]}
        hoster_archive = {
            "access": "hoster",
            "urls": ["https://example.test/page"],
            "archive": {"format": "rar"},
        }
        doc = {
            "format": "secret-stash-catalog",
            "version": 1,
            "titles": {
                "CUSA00001": {
                    "game": [
                        {"sources": [direct]},
                        {"sources": [direct_archive]},
                    ],
                    "updates": [{"sources": [hoster]}],
                    "dlc": [{"sources": [direct, hoster]}],
                },
                "CUSA00002": {
                    "info": {"name": "Demo App", "type": "app"},
                    "game": [{"sources": [hoster_archive]}],
                },
                "CUSA00003": {
                    "info": {"name": "Demo Game", "type": "game"},
                    "updates": [{"sources": [direct_archive, hoster]}],
                    "dlc": [{"sources": [hoster]}],
                },
            },
        }

        stats = catalog_stats(doc)

        self.assertEqual(
            stats,
            {
                "titles": 3,
                "packages": 7,
                "game": 3,
                "updates": 2,
                "dlc": 2,
                "apps": 1,
                "games": 2,
                "direct": 2,
                "hoster": 3,
                "unpack": 2,
            },
        )


class SerializationTests(unittest.TestCase):
    def test_serialize_catalog_is_deterministic_compact_utf8(self):
        doc = {
            "titles": {
                "CUSA00002": {"info": {"name": "Zażółć"}},
                "CUSA00001": {},
            },
            "version": 1,
            "format": "secret-stash-catalog",
        }
        reordered = {
            "format": "secret-stash-catalog",
            "version": 1,
            "titles": {
                "CUSA00001": {},
                "CUSA00002": {"info": {"name": "Zażółć"}},
            },
        }

        first = serialize_catalog(doc)
        second = serialize_catalog(reordered)

        self.assertIsInstance(first, bytes)
        self.assertEqual(first, second)
        self.assertEqual(
            first,
            (
                '{"format":"secret-stash-catalog","titles":{"CUSA00001":{},'
                '"CUSA00002":{"info":{"name":"Zażółć"}}},"version":1}\n'
            ).encode("utf-8"),
        )
        self.assertEqual(json.loads(first.decode("utf-8")), reordered)

    def test_catalog_sha256_returns_hex_digest_of_bytes(self):
        data = serialize_catalog({"format": "secret-stash-catalog", "version": 1, "titles": {}})

        self.assertEqual(catalog_sha256(data), hashlib.sha256(data).hexdigest())
        self.assertEqual(
            catalog_sha256(b"abc"),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
        )


if __name__ == "__main__":
    unittest.main()
