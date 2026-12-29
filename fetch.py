"""Polite, cached HTTP fetching for catalog sources.

Cache layout: one JSON file per URL in ``cache_dir``, named
``<sha256(url)>.json``. It stores ``url``, ``etag``, ``last_modified``,
``fetched_at``, ``sha256`` and ``data`` (the response body encoded as
base64 so arbitrary bytes round-trip exactly). Writes are atomic.
"""

import base64
import binascii
import collections
import hashlib
import json
import os
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path

DEFAULT_USER_AGENT = (
    "SecretStashCatalogsUpdater/0.1 (+https://github.com/)"
)
DEFAULT_TIMEOUT = 20.0

FetchResult = collections.namedtuple(
    "FetchResult", ["data", "from_cache", "changed", "etag", "last_modified"]
)


class FetchError(Exception):
    def __init__(self, message, status=None, url=None):
        super().__init__(message)
        self.status = status
        self.url = url


class ConditionalFetcher:
    def __init__(
        self,
        cache_dir,
        fetch=None,
        clock=None,
        min_interval=0.0,
        user_agent=DEFAULT_USER_AGENT,
        sleep=None,
        timeout=DEFAULT_TIMEOUT,
    ):
        self.cache_dir = Path(cache_dir)
        self._fetch = fetch or self._urllib_fetch
        self._clock = clock or time.time
        self._sleep = sleep or time.sleep
        self.min_interval = float(min_interval)
        self.user_agent = user_agent
        self.timeout = float(timeout)
        self._last_network = None
        self._failures = 0
        self._failure_backoff = 0.0

    def _cache_path(self, url):
        digest = hashlib.sha256(url.encode("utf-8")).hexdigest()
        return self.cache_dir / (digest + ".json")

    def _read_cache(self, url):
        path = self._cache_path(url)
        try:
            doc = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return None
        if not isinstance(doc, dict) or doc.get("url") != url:
            return None
        try:
            data = base64.b64decode(doc["data"].encode("ascii"))
            fetched_at = float(doc["fetched_at"])
        except (KeyError, TypeError, ValueError, binascii.Error):
            return None
        return {
            "url": url,
            "etag": doc.get("etag"),
            "last_modified": doc.get("last_modified"),
            "fetched_at": fetched_at,
            "data": data,
        }

    def _write_cache(self, url, data, etag, last_modified, fetched_at):
        self.cache_dir.mkdir(parents=True, exist_ok=True)
        doc = {
            "url": url,
            "etag": etag,
            "last_modified": last_modified,
            "fetched_at": fetched_at,
            "sha256": hashlib.sha256(data).hexdigest(),
            "data": base64.b64encode(data).decode("ascii"),
        }
        payload = json.dumps(doc, sort_keys=True, separators=(",", ":")).encode(
            "utf-8"
        )
        fd, tmp_name = tempfile.mkstemp(
            prefix=".", suffix=".tmp", dir=str(self.cache_dir)
        )
        try:
            with os.fdopen(fd, "wb") as handle:
                handle.write(payload)
            os.replace(tmp_name, self._cache_path(url))
        except BaseException:
            try:
                os.unlink(tmp_name)
            except OSError:
                pass
            raise

    def _wait_for_turn(self):
        if self._last_network is None:
            return
        required = max(self.min_interval, self._failure_backoff)
        wait = required - (self._clock() - self._last_network)
        if wait > 0:
            self._sleep(wait)

    def _record_failure(self):
        self._failures += 1
        self._failure_backoff = min(
            self.min_interval * (2 ** self._failures), 300.0
        )

    def _record_success(self):
        self._failures = 0
        self._failure_backoff = 0.0

    @staticmethod
    def _header(headers, name):
        target = name.lower()
        for key, value in (headers or {}).items():
            if key.lower() == target:
                return value
        return None

    def _urllib_fetch(self, url, headers):
        request = urllib.request.Request(url, headers=headers, method="GET")
        try:
            with urllib.request.urlopen(request, timeout=self.timeout) as resp:
                return resp.status, dict(resp.headers.items()), resp.read()
        except urllib.error.HTTPError as exc:
            if exc.code == 304:
                response_headers = (
                    dict(exc.headers.items()) if exc.headers else {}
                )
                return 304, response_headers, b""
            raise FetchError(
                f"HTTP {exc.code} for {url}: {exc.reason}", status=exc.code, url=url
            )
        except urllib.error.URLError as exc:
            raise FetchError(f"network error for {url}: {exc.reason}", url=url)

    def get(self, url, max_age=86400):
        cached = self._read_cache(url)
        now = self._clock()
        if cached is not None and max_age > 0:
            age = now - cached["fetched_at"]
            if 0 <= age < max_age:
                return FetchResult(
                    cached["data"], True, False, cached["etag"], cached["last_modified"]
                )
        headers = {"User-Agent": self.user_agent}
        if cached is not None:
            if cached["etag"]:
                headers["If-None-Match"] = cached["etag"]
            if cached["last_modified"]:
                headers["If-Modified-Since"] = cached["last_modified"]
        self._wait_for_turn()
        self._last_network = self._clock()
        try:
            status, response_headers, body = self._fetch(url, headers)
        except FetchError:
            self._record_failure()
            raise
        except Exception as exc:
            self._record_failure()
            raise FetchError(f"fetch failed for {url}: {exc}", url=url)
        if status == 304 and cached is not None:
            etag = self._header(response_headers, "etag") or cached["etag"]
            last_modified = (
                self._header(response_headers, "last-modified")
                or cached["last_modified"]
            )
            self._write_cache(
                url, cached["data"], etag, last_modified, self._clock()
            )
            self._record_success()
            return FetchResult(
                cached["data"], True, False, etag, last_modified
            )
        if status != 200:
            self._record_failure()
            raise FetchError(
                f"unexpected HTTP status {status} for {url}", status=status, url=url
            )
        etag = self._header(response_headers, "etag")
        last_modified = self._header(response_headers, "last-modified")
        self._write_cache(url, body, etag, last_modified, self._clock())
        self._record_success()
        return FetchResult(body, False, True, etag, last_modified)
