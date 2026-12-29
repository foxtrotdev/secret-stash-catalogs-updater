import hashlib
import http.client
import json
import tempfile
import unittest
from pathlib import Path

from secretstash_updater import registry
from secretstash_updater.catalog import serialize_catalog

BASE_URL = "https://catalogs.example.test/sscu/"
NOW = 1798525380.757
CHANGED = "2026-12-29 06:23:00.757Z"

DEMO_CATALOG_DOC = {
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
            "updates": [
                {
                    "sources": [
                        {"access": "hoster", "urls": ["https://example.test/u"]}
                    ]
                }
            ],
        },
        "CUSA00002": {
            "info": {"name": "Demo App", "type": "app"},
            "game": [
                {
                    "sources": [
                        {
                            "access": "hoster",
                            "urls": ["https://example.test/b"],
                            "archive": {"format": "zip"},
                        }
                    ]
                }
            ],
        },
    },
}
DEMO_CATALOG_BYTES = serialize_catalog(DEMO_CATALOG_DOC)

COUNTS_BY_NAME = {
    "demo-catalog": {
        "titles": 2,
        "packages": 3,
        "game": 2,
        "updates": 1,
        "dlc": 0,
        "apps": 1,
        "games": 1,
        "direct": 1,
        "hoster": 1,
        "unpack": 1,
    },
}

ITEM_KEYS = {
    "id",
    "name",
    "url",
    "format",
    "hash",
    "size",
    "titles",
    "packages",
    "apps",
    "games",
    "updates",
    "dlc",
    "direct",
    "unpack",
    "hoster",
    "upvotes",
    "downvotes",
    "uses",
    "commit",
    "source",
    "description",
    "changed",
}


class BuildRegistryListingTests(unittest.TestCase):
    def test_listing_items_match_catalogs_and_capture_fields(self):
        listing = registry.build_registry_listing(
            {"demo-catalog": DEMO_CATALOG_BYTES},
            BASE_URL,
            now=NOW,
        )

        self.assertEqual(
            set(listing), {"items", "limit", "offset", "metadata", "time", "pending"}
        )
        self.assertEqual(listing["limit"], 500)
        self.assertEqual(listing["offset"], 0)
        self.assertEqual(listing["pending"], [])
        self.assertEqual(listing["time"], int(NOW))
        metadata = listing["metadata"]
        self.assertEqual(set(metadata), {"url", "hash"})
        self.assertEqual(metadata["hash"], hashlib.sha256(b"{}").hexdigest())
        self.assertEqual(
            metadata["url"], "/api/registry/metadata?hash=" + metadata["hash"]
        )

        self.assertEqual(
            [item["name"] for item in listing["items"]], ["demo-catalog"]
        )
        item = listing["items"][0]
        digest = hashlib.sha256(DEMO_CATALOG_BYTES).hexdigest()
        counts = COUNTS_BY_NAME["demo-catalog"]
        url = BASE_URL.rstrip("/") + "/catalogs/demo-catalog.json"

        self.assertEqual(set(item), ITEM_KEYS)
        self.assertEqual(item["id"], digest[:16])
        self.assertEqual(item["url"], url)
        self.assertEqual(item["source"], url)
        self.assertEqual(item["format"], "secret-stash-catalog")
        self.assertEqual(item["hash"], digest)
        self.assertEqual(item["size"], len(DEMO_CATALOG_BYTES))
        self.assertEqual(item["titles"], counts["titles"])
        self.assertEqual(item["packages"], counts["packages"])
        self.assertEqual(item["apps"], counts["apps"])
        self.assertEqual(item["games"], counts["games"])
        self.assertEqual(item["updates"], counts["updates"])
        self.assertEqual(item["dlc"], counts["dlc"])
        self.assertEqual(item["direct"], counts["direct"])
        self.assertEqual(item["unpack"], counts["unpack"])
        self.assertEqual(item["hoster"], counts["hoster"])
        self.assertEqual(item["upvotes"], 0)
        self.assertEqual(item["downvotes"], 0)
        self.assertEqual(item["uses"], 0)
        self.assertIn(item["commit"], ("", digest[:7], digest[:40]))
        self.assertEqual(item["description"], "")
        self.assertEqual(item["changed"], CHANGED)

    def test_listing_uses_catalog_slugs_as_names(self):
        listing = registry.build_registry_listing(
            {
                "demo-catalog": DEMO_CATALOG_BYTES,
                "custom-slug": DEMO_CATALOG_BYTES,
            },
            BASE_URL,
            now=NOW,
        )
        names = [item["name"] for item in listing["items"]]
        urls = [item["url"] for item in listing["items"]]
        self.assertEqual(names, ["custom-slug", "demo-catalog"])
        self.assertEqual(
            urls,
            [
                BASE_URL.rstrip("/") + "/catalogs/custom-slug.json",
                BASE_URL.rstrip("/") + "/catalogs/demo-catalog.json",
            ],
        )


def _compact_json_bytes(doc):
    return (
        json.dumps(doc, ensure_ascii=False, sort_keys=True, separators=(",", ":")) + "\n"
    ).encode("utf-8")


class WriteStaticRegistryTests(unittest.TestCase):
    def test_writes_catalog_registry_announcements_and_metadata_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "out"
            metadata = {"updated_by": "sscu"}

            registry.write_static_registry(
                out,
                {"demo-catalog": DEMO_CATALOG_BYTES},
                BASE_URL,
                metadata=metadata,
            )

            self.assertEqual(
                (out / "catalogs" / "demo-catalog.json").read_bytes(), DEMO_CATALOG_BYTES
            )

            listing_bytes = (out / "api" / "registry" / "catalogs").read_bytes()
            listing = json.loads(listing_bytes.decode("utf-8"))
            self.assertEqual(
                set(listing), {"items", "limit", "offset", "metadata", "time", "pending"}
            )
            self.assertEqual(
                [item["name"] for item in listing["items"]], ["demo-catalog"]
            )
            self.assertEqual(
                listing["items"][0]["hash"],
                hashlib.sha256(DEMO_CATALOG_BYTES).hexdigest(),
            )
            self.assertEqual(
                listing["items"][0]["url"],
                BASE_URL.rstrip("/") + "/catalogs/demo-catalog.json",
            )
            self.assertEqual(listing_bytes, _compact_json_bytes(listing))

            announcements_bytes = (
                out / "api" / "registry" / "announcements"
            ).read_bytes()
            announcements = json.loads(announcements_bytes.decode("utf-8"))
            self.assertEqual(
                announcements,
                {
                    "format": "secret-stash-announcements",
                    "version": 1,
                    "announcements": [],
                },
            )
            self.assertEqual(
                announcements_bytes, _compact_json_bytes(announcements)
            )

            metadata_bytes = (
                out / "api" / "registry" / "metadata.json"
            ).read_bytes()
            self.assertEqual(json.loads(metadata_bytes.decode("utf-8")), metadata)
            self.assertEqual(
                listing["metadata"]["hash"], hashlib.sha256(metadata_bytes).hexdigest()
            )
            self.assertEqual(
                listing["metadata"]["url"],
                "/api/registry/metadata?hash=" + listing["metadata"]["hash"],
            )

            files = sorted(
                str(path.relative_to(out))
                for path in out.rglob("*")
                if path.is_file()
            )
            self.assertEqual(
                files,
                [
                    "api/registry/announcements",
                    "api/registry/catalogs",
                    "api/registry/metadata.json",
                    "catalogs/demo-catalog.json",
                ],
            )


class ServeTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.out = Path(self._tmp.name) / "out"
        self.server, self.port = self._start_registry(
            self.out, metadata={"updated_by": "sscu"}
        )

    def _start_registry(self, out, metadata=None):
        registry.write_static_registry(
            out,
            {"demo-catalog": DEMO_CATALOG_BYTES},
            BASE_URL,
            metadata=metadata,
        )
        server, port = registry.serve(out, port=0)
        self.addCleanup(self._stop_server, server)
        return server, port

    @staticmethod
    def _stop_server(server):
        server.shutdown()
        server.server_close()
        thread = getattr(server, "server_thread", None)
        if thread is not None:
            thread.join(timeout=2)

    def _request(self, method, path, body=None, port=None, connection=None):
        own_connection = connection is None
        if own_connection:
            connection = http.client.HTTPConnection(
                "127.0.0.1", port if port is not None else self.port, timeout=2
            )
        try:
            connection.request(method, path, body=body)
            response = connection.getresponse()
            data = response.read()
            headers = {
                key.lower(): value for key, value in response.getheaders()
            }
            return response.status, headers, data
        finally:
            if own_connection:
                connection.close()

    def _get_json(self, path, port=None):
        status, headers, data = self._request("GET", path, port=port)
        return status, headers, json.loads(data.decode("utf-8"))

    def test_catalogs_listing_serves_json_and_keeps_connection_alive(self):
        connection = http.client.HTTPConnection("127.0.0.1", self.port, timeout=2)
        try:
            status, headers, body = self._request(
                "GET", "/api/registry/catalogs", connection=connection
            )
            self.assertEqual(status, 200)
            self.assertEqual(
                headers["content-type"], "application/json; charset=utf-8"
            )
            self.assertEqual(headers["access-control-allow-origin"], "*")
            listing = json.loads(body.decode("utf-8"))
            self.assertEqual(
                set(listing),
                {"items", "limit", "offset", "metadata", "time", "pending"},
            )
            self.assertEqual(
                [item["name"] for item in listing["items"]],
                ["demo-catalog"],
            )
            self.assertEqual(
                listing["items"][0]["hash"],
                hashlib.sha256(DEMO_CATALOG_BYTES).hexdigest(),
            )
            self.assertEqual(
                listing["items"][0]["url"],
                BASE_URL.rstrip("/") + "/catalogs/demo-catalog.json",
            )

            status2, headers2, body2 = self._request(
                "GET", "/api/registry/catalogs", connection=connection
            )
            self.assertEqual(status2, 200)
            self.assertEqual(
                headers2["content-type"], "application/json; charset=utf-8"
            )
            self.assertEqual(json.loads(body2.decode("utf-8")), listing)
        finally:
            connection.close()

    def test_keep_alive_uses_http_1_1_with_content_length(self):
        connection = http.client.HTTPConnection("127.0.0.1", self.port, timeout=2)
        try:
            connection.request("GET", "/api/registry/catalogs")
            response = connection.getresponse()
            self.assertEqual(response.version, 11)
            self.assertFalse(response.will_close)
            self.assertIsNotNone(int(response.getheader("Content-Length")))
            response.read()
            first_socket = connection.sock
            connection.request("GET", "/api/registry/catalogs")
            response2 = connection.getresponse()
            self.assertEqual(response2.status, 200)
            self.assertIs(connection.sock, first_socket)
            response2.read()
        finally:
            connection.close()

    def test_catalogs_query_limit_and_offset_slice_items(self):
        status, _, full = self._get_json("/api/registry/catalogs")

        status, headers, one = self._get_json("/api/registry/catalogs?limit=1")
        self.assertEqual(status, 200)
        self.assertEqual(headers["content-type"], "application/json; charset=utf-8")
        self.assertEqual(
            set(one), {"items", "limit", "offset", "metadata", "time", "pending"}
        )
        self.assertEqual(one["limit"], 1)
        self.assertEqual(one["offset"], 0)
        self.assertEqual(one["items"], full["items"][:1])
        self.assertEqual(one["metadata"], full["metadata"])
        self.assertEqual(one["time"], full["time"])
        self.assertEqual(one["pending"], [])

        status, _, past = self._get_json("/api/registry/catalogs?limit=1&offset=1")
        self.assertEqual(status, 200)
        self.assertEqual(past["limit"], 1)
        self.assertEqual(past["offset"], 1)
        self.assertEqual(past["items"], [])

        status, _, ignored = self._get_json(
            "/api/registry/catalogs?unknown=value&limit=500"
        )
        self.assertEqual(status, 200)
        self.assertEqual(len(ignored["items"]), 1)
        self.assertEqual(ignored["limit"], 500)
        self.assertEqual(ignored["offset"], 0)

        status, _, zero = self._get_json("/api/registry/catalogs?limit=0")
        self.assertEqual(status, 200)
        self.assertEqual(zero["items"], [])
        self.assertEqual(zero["limit"], 0)

    def test_announcements_endpoints_return_json_not_html(self):
        for path in ("/api/registry/announcements/", "/api/registry/announcements"):
            with self.subTest(path=path):
                status, headers, body = self._request("GET", path)
                self.assertEqual(status, 200)
                self.assertEqual(
                    headers["content-type"], "application/json; charset=utf-8"
                )
                self.assertEqual(headers["access-control-allow-origin"], "*")
                self.assertNotIn(b"<html", body.lower())
                self.assertEqual(
                    json.loads(body.decode("utf-8")),
                    {
                        "format": "secret-stash-announcements",
                        "version": 1,
                        "announcements": [],
                    },
                )

    def test_metadata_endpoint_returns_written_or_default_metadata_json(self):
        status, headers, body = self._request("GET", "/api/registry/metadata")
        self.assertEqual(status, 200)
        self.assertEqual(headers["content-type"], "application/json; charset=utf-8")
        self.assertEqual(headers["access-control-allow-origin"], "*")
        self.assertEqual(json.loads(body.decode("utf-8")), {"updated_by": "sscu"})

        with tempfile.TemporaryDirectory() as tmp:
            other_out = Path(tmp) / "plain"
            _, other_port = self._start_registry(other_out, metadata=None)
            status, headers, body = self._request(
                "GET", "/api/registry/metadata", port=other_port
            )
            self.assertEqual(status, 200)
            self.assertEqual(
                headers["content-type"], "application/json; charset=utf-8"
            )
            self.assertEqual(json.loads(body.decode("utf-8")), {})

    def test_catalog_files_served_as_exact_bytes_matching_hash(self):
        status, headers, body = self._request("GET", "/catalogs/demo-catalog.json")
        self.assertEqual(status, 200)
        self.assertEqual(headers["content-type"], "application/json; charset=utf-8")
        self.assertEqual(headers["access-control-allow-origin"], "*")
        self.assertEqual(body, DEMO_CATALOG_BYTES)

        _, _, listing = self._get_json("/api/registry/catalogs")
        by_name = {item["name"]: item for item in listing["items"]}
        self.assertEqual(
            by_name["demo-catalog"]["hash"], hashlib.sha256(body).hexdigest()
        )

        status, _, missing = self._request("GET", "/catalogs/missing.json")
        self.assertEqual(status, 404)
        self.assertNotIn(b"<html", missing.lower())

    def test_unknown_paths_return_json_404_not_html(self):
        cases = [
            ("GET", "/api/registry/does-not-exist"),
            ("GET", "/catalogs/Missing.json"),
            ("POST", "/api/registry/does-not-exist"),
        ]
        for method, path in cases:
            with self.subTest(method=method, path=path):
                body_arg = b'{"probe":1}' if method == "POST" else None
                status, headers, body = self._request(method, path, body=body_arg)
                self.assertEqual(status, 404)
                self.assertEqual(
                    headers["content-type"], "application/json; charset=utf-8"
                )
                self.assertEqual(headers["access-control-allow-origin"], "*")
                self.assertNotIn(b"<html", body.lower())
                payload = json.loads(body.decode("utf-8"))
                self.assertEqual(set(payload), {"status", "message"})
                self.assertEqual(payload["status"], 404)
                self.assertIsInstance(payload["message"], str)
                self.assertTrue(payload["message"])

    def test_telemetry_post_endpoints_return_empty_json_object(self):
        connection = http.client.HTTPConnection("127.0.0.1", self.port, timeout=2)
        try:
            for endpoint in ("hello", "event", "report", "package", "crash"):
                with self.subTest(endpoint=endpoint):
                    status, headers, body = self._request(
                        "POST",
                        "/api/registry/" + endpoint,
                        body=b'{"probe":1}',
                        connection=connection,
                    )
                    self.assertEqual(status, 200)
                    self.assertEqual(
                        headers["content-type"], "application/json; charset=utf-8"
                    )
                    self.assertEqual(headers["access-control-allow-origin"], "*")
                    self.assertEqual(json.loads(body.decode("utf-8")), {})
        finally:
            connection.close()


if __name__ == "__main__":
    unittest.main()
