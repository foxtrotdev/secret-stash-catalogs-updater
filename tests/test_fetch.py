import unittest

from secretstash_updater.fetch import ConditionalFetcher, FetchError


class FakeClock:
    def __init__(self, start=1000.0):
        self.now = start
        self.sleeps = []

    def clock(self):
        return self.now

    def sleep(self, seconds):
        self.sleeps.append(seconds)
        self.now += seconds


class FetchTestBase(unittest.TestCase):
    def setUp(self):
        import tempfile
        from pathlib import Path

        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.cache_dir = Path(self._tmp.name) / "cache"
        self.clock = FakeClock()
        self.calls = []

    def make_fetcher(self, responses, **kwargs):
        responses = list(responses)

        def fake_fetch(url, headers):
            self.calls.append((url, dict(headers), self.clock.now))
            if not responses:
                raise AssertionError("unexpected network request")
            response = responses.pop(0)
            if isinstance(response, BaseException):
                raise response
            return response

        kwargs.setdefault("clock", self.clock.clock)
        kwargs.setdefault("sleep", self.clock.sleep)
        return ConditionalFetcher(self.cache_dir, fetch=fake_fetch, **kwargs)


class CacheBehaviorTests(FetchTestBase):
    def test_fresh_cache_returns_cached_bytes_without_network(self):
        fetcher = self.make_fetcher([(200, {"ETag": '"v1"'}, b'{"a":1}')])
        url = "https://example.test/catalog.json"

        first = fetcher.get(url, max_age=60)
        self.assertEqual(first.data, b'{"a":1}')
        self.assertFalse(first.from_cache)
        self.assertTrue(first.changed)
        self.assertEqual(first.etag, '"v1"')
        self.assertEqual(len(self.calls), 1)

        self.clock.now += 10
        second = fetcher.get(url, max_age=60)
        self.assertEqual(second.data, b'{"a":1}')
        self.assertTrue(second.from_cache)
        self.assertFalse(second.changed)
        self.assertEqual(second.etag, '"v1"')
        self.assertEqual(len(self.calls), 1)
        self.assertEqual(self.clock.sleeps, [])

    def test_stale_cache_sends_conditional_headers_and_updates_on_200(self):
        fetcher = self.make_fetcher(
            [
                (200, {"ETag": '"v1"', "Last-Modified": "Mon, 28 Dec 2026 00:00:00 GMT"}, b"old"),
                (200, {"etag": '"v2"', "last-modified": "Tue, 29 Dec 2026 00:00:00 GMT"}, b"new"),
            ],
            min_interval=5.0,
        )
        url = "https://example.test/catalog.json"

        fetcher.get(url, max_age=60)
        self.assertEqual(self.calls[0][1].get("User-Agent"), fetcher.user_agent)

        self.clock.now += 61
        result = fetcher.get(url, max_age=60)

        self.assertEqual(result.data, b"new")
        self.assertFalse(result.from_cache)
        self.assertTrue(result.changed)
        self.assertEqual(result.etag, '"v2"')
        self.assertEqual(result.last_modified, "Tue, 29 Dec 2026 00:00:00 GMT")
        self.assertEqual(len(self.calls), 2)
        _, headers, _ = self.calls[1]
        self.assertEqual(headers["If-None-Match"], '"v1"')
        self.assertEqual(
            headers["If-Modified-Since"], "Mon, 28 Dec 2026 00:00:00 GMT"
        )
        self.assertEqual(headers["User-Agent"], fetcher.user_agent)
        # 61s already elapsed, so the rate limit adds no wait.
        self.assertEqual(self.clock.sleeps, [])

        fresh = fetcher.get(url, max_age=60)
        self.assertEqual(fresh.data, b"new")
        self.assertTrue(fresh.from_cache)
        self.assertFalse(fresh.changed)
        self.assertEqual(len(self.calls), 2)

    def test_304_returns_cached_bytes_and_refreshes_cache_timestamp(self):
        fetcher = self.make_fetcher(
            [
                (200, {"ETag": '"v1"', "Last-Modified": "Mon, 28 Dec 2026 00:00:00 GMT"}, b"body"),
                (304, {}, b""),
            ]
        )
        url = "https://example.test/catalog.json"

        fetcher.get(url, max_age=60)
        self.clock.now += 61
        result = fetcher.get(url, max_age=60)

        self.assertEqual(result.data, b"body")
        self.assertTrue(result.from_cache)
        self.assertFalse(result.changed)
        self.assertEqual(result.etag, '"v1"')
        self.assertEqual(result.last_modified, "Mon, 28 Dec 2026 00:00:00 GMT")
        self.assertEqual(len(self.calls), 2)
        self.assertEqual(self.calls[1][1]["If-None-Match"], '"v1"')

        # The 304 refreshed fetched_at, so this read is fresh again.
        self.clock.now += 10
        again = fetcher.get(url, max_age=60)
        self.assertEqual(again.data, b"body")
        self.assertTrue(again.from_cache)
        self.assertEqual(len(self.calls), 2)

    def test_min_interval_waits_between_network_calls_only(self):
        fetcher = self.make_fetcher(
            [
                (200, {}, b"a"),
                (200, {}, b"b"),
                (200, {}, b"c"),
            ],
            min_interval=1.0,
        )
        url_a = "https://example.test/a.json"
        url_b = "https://example.test/b.json"
        url_c = "https://example.test/c.json"

        fetcher.get(url_a, max_age=60)
        fetcher.get(url_b, max_age=60)
        # Fresh cache hit: no sleep and no network.
        fetcher.get(url_a, max_age=60)
        fetcher.get(url_c, max_age=60)

        self.assertEqual(
            [(url, now) for url, _, now in self.calls],
            [(url_a, 1000.0), (url_b, 1001.0), (url_c, 1002.0)],
        )
        self.assertEqual(self.clock.sleeps, [1.0, 1.0])

    def test_failure_backoff_grows_and_resets_after_success(self):
        fetcher = self.make_fetcher(
            [
                OSError("boom"),
                (200, {}, b"ok"),
                OSError("boom2"),
                (200, {}, b"ok2"),
            ],
            min_interval=1.0,
        )
        url = "https://example.test/flaky.json"

        with self.assertRaises(FetchError):
            fetcher.get(url, max_age=0)
        self.assertEqual(fetcher.get(url, max_age=0).data, b"ok")
        with self.assertRaises(FetchError):
            fetcher.get(url, max_age=0)
        self.assertEqual(fetcher.get(url, max_age=0).data, b"ok2")

        self.assertEqual(self.clock.sleeps, [2.0, 1.0, 2.0])
        self.assertEqual([now for _, _, now in self.calls], [1000.0, 1002.0, 1003.0, 1005.0])

    def test_http_error_raises_fetch_error_and_preserves_last_good_cache(self):
        fetcher = self.make_fetcher(
            [
                (200, {"ETag": '"v1"'}, b"good"),
                (503, {}, b"unavailable"),
                (200, {"ETag": '"v2"'}, b"fresh"),
            ]
        )
        url = "https://example.test/catalog.json"

        fetcher.get(url, max_age=60)
        cache_files = sorted(self.cache_dir.iterdir())
        self.assertEqual(len(cache_files), 1)

        self.clock.now += 61
        with self.assertRaises(FetchError) as ctx:
            fetcher.get(url, max_age=60)
        self.assertEqual(ctx.exception.status, 503)
        self.assertIn("503", str(ctx.exception))
        self.assertEqual(ctx.exception.url, url)
        self.assertTrue(cache_files[0].is_file())

        # The last good cache survived and was still used for the conditional retry.
        result = fetcher.get(url, max_age=60)
        self.assertEqual(result.data, b"fresh")
        self.assertEqual(self.calls[2][1]["If-None-Match"], '"v1"')

    def test_network_error_and_missing_cache_304_raise_fetch_error(self):
        fetcher = self.make_fetcher(
            [OSError("connection reset"), (304, {}, b"")]
        )
        url = "https://example.test/no-cache.json"

        with self.assertRaises(FetchError) as first:
            fetcher.get(url, max_age=60)
        self.assertIn("connection reset", str(first.exception))

        with self.assertRaises(FetchError) as second:
            fetcher.get(url, max_age=60)
        self.assertEqual(second.exception.status, 304)


class CacheStorageTests(FetchTestBase):
    def test_cache_files_are_per_url_atomic_and_persist_between_instances(self):
        import base64
        import hashlib
        import json

        url_a = "https://example.test/a.json"
        url_b = "https://example.test/b.json"
        fetcher = self.make_fetcher(
            [(200, {"ETag": '"a"'}, b"aaa"), (200, {}, b"bbb")]
        )

        fetcher.get(url_a, max_age=60)
        fetcher.get(url_b, max_age=60)

        files = sorted(path.name for path in self.cache_dir.iterdir())
        expected = sorted(
            hashlib.sha256(url.encode("utf-8")).hexdigest() + ".json"
            for url in (url_a, url_b)
        )
        self.assertEqual(files, expected)
        for name in files:
            doc = json.loads((self.cache_dir / name).read_text(encoding="utf-8"))
            self.assertEqual(
                doc["sha256"],
                hashlib.sha256(base64.b64decode(doc["data"])).hexdigest(),
            )

        second = self.make_fetcher([])
        hit = second.get(url_a, max_age=60)
        self.assertEqual(hit.data, b"aaa")
        self.assertTrue(hit.from_cache)
        self.assertEqual(hit.etag, '"a"')


class DefaultUrllibFetchTests(unittest.TestCase):
    def test_default_fetch_sets_request_headers_timeout_and_maps_http_error(self):
        import tempfile
        import urllib.error
        from unittest import mock

        from secretstash_updater import fetch as fetch_module
        from secretstash_updater.fetch import DEFAULT_USER_AGENT

        captured = {}

        class FakeResponse:
            status = 200
            headers = {
                "ETag": '"abc"',
                "Last-Modified": "Mon, 01 Jan 2024 00:00:00 GMT",
            }

            def read(self):
                return b'{"ok":true}'

            def __enter__(self):
                return self

            def __exit__(self, *exc):
                return False

        def fake_urlopen(request, timeout=None):
            captured["url"] = request.full_url
            captured["ua"] = request.get_header("User-agent")
            captured["timeout"] = timeout
            return FakeResponse()

        with tempfile.TemporaryDirectory() as tmp:
            fetcher = fetch_module.ConditionalFetcher(
                tmp, clock=lambda: 1000.0, sleep=lambda seconds: None
            )
            url = "https://example.test/default.json"
            with mock.patch.object(
                fetch_module.urllib.request, "urlopen", fake_urlopen
            ):
                result = fetcher.get(url, max_age=60)

            self.assertEqual(captured["url"], url)
            self.assertEqual(captured["ua"], DEFAULT_USER_AGENT)
            self.assertEqual(captured["timeout"], 20.0)
            self.assertEqual(result.data, b'{"ok":true}')
            self.assertEqual(result.etag, '"abc"')
            self.assertEqual(
                result.last_modified, "Mon, 01 Jan 2024 00:00:00 GMT"
            )

            error = urllib.error.HTTPError(
                "https://example.test/missing.json", 404, "Not Found", {}, None
            )

            def fake_error(request, timeout=None):
                raise error

            with mock.patch.object(
                fetch_module.urllib.request, "urlopen", fake_error
            ):
                with self.assertRaises(FetchError) as ctx:
                    fetcher.get(
                        "https://example.test/missing.json", max_age=60
                    )
            self.assertEqual(ctx.exception.status, 404)
            self.assertIn("404", str(ctx.exception))


if __name__ == "__main__":
    unittest.main()
