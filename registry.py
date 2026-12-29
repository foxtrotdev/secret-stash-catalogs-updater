"""Static mini-registry builder, writer and local HTTP server."""

import json
import os
import tempfile
import threading
import time
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

from .catalog import catalog_sha256, catalog_stats

_FORMAT = "secret-stash-catalog"
_METADATA_PLACEHOLDER = b"{}"
_POST_ENDPOINTS = frozenset(
    {
        "/api/registry/hello",
        "/api/registry/event",
        "/api/registry/report",
        "/api/registry/package",
        "/api/registry/crash",
    }
)
_EMPTY_JSON = b"{}\n"


def _json_bytes(doc):
    text = json.dumps(doc, ensure_ascii=False, sort_keys=True, separators=(",", ":"))
    return (text + "\n").encode("utf-8")


def _validated_url(value, label):
    if not isinstance(value, str) or not value.strip():
        raise ValueError(f"{label} must be a non-empty URL string")
    return value.strip().rstrip("/")


def build_sources(base_url, mirrors=None):
    """Build the ``sources.json`` document listing primary URL and mirrors."""
    primary = _validated_url(base_url, "base_url")
    sources = [{"name": "primary", "url": primary}]
    for index, mirror in enumerate(mirrors or (), 1):
        sources.append(
            {
                "name": f"mirror-{index}",
                "url": _validated_url(mirror, f"mirror {index}"),
            }
        )
    return {
        "format": "secret-stash-sources",
        "version": 1,
        "base_url": primary,
        "sources": sources,
    }


def _format_changed(now):
    dt = datetime.fromtimestamp(now, timezone.utc)
    return dt.strftime("%Y-%m-%d %H:%M:%S.") + f"{dt.microsecond // 1000:03d}Z"


def _metadata_block(data):
    digest = catalog_sha256(data)
    return {"url": "/api/registry/metadata?hash=" + digest, "hash": digest}


def build_registry_listing(catalogs, base_url, now=None):
    if now is None:
        now = time.time()
    changed = _format_changed(now)
    base = base_url.rstrip("/")
    items = []
    for name in sorted(catalogs):
        data = catalogs[name]
        digest = catalog_sha256(data)
        url = base + "/catalogs/" + name + ".json"
        stats = catalog_stats(json.loads(data.decode("utf-8")))
        items.append(
            {
                "id": digest[:16],
                "name": name,
                "url": url,
                "format": _FORMAT,
                "hash": digest,
                "size": len(data),
                "titles": stats["titles"],
                "packages": stats["packages"],
                "apps": stats["apps"],
                "games": stats["games"],
                "updates": stats["updates"],
                "dlc": stats["dlc"],
                "direct": stats["direct"],
                "unpack": stats["unpack"],
                "hoster": stats["hoster"],
                "upvotes": 0,
                "downvotes": 0,
                "uses": 0,
                "commit": digest[:7],
                "source": url,
                "description": "",
                "changed": changed,
            }
        )
    return {
        "items": items,
        "limit": 500,
        "offset": 0,
        "metadata": _metadata_block(_METADATA_PLACEHOLDER),
        "time": int(now),
        "pending": [],
    }


def _announcements_doc(announcements):
    doc = {"format": "secret-stash-announcements", "version": 1, "announcements": []}
    if announcements is not None:
        if not isinstance(announcements, dict):
            raise TypeError("announcements must be a dict or None")
        doc.update(announcements)
    return doc


def _write_atomic(path, data):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp_name = tempfile.mkstemp(
        prefix="." + path.name + ".", suffix=".tmp", dir=str(path.parent)
    )
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(data)
        os.replace(tmp_name, path)
    except BaseException:
        try:
            os.unlink(tmp_name)
        except OSError:
            pass
        raise


def write_static_registry(out_dir, catalogs, base_url, announcements=None, metadata=None):
    out_dir = Path(out_dir)
    for name in sorted(catalogs):
        if (
            not isinstance(name, str)
            or not name
            or "/" in name
            or "\\" in name
            or name in (".", "..")
        ):
            raise ValueError(f"invalid catalog name: {name!r}")
    listing = build_registry_listing(catalogs, base_url)
    metadata_bytes = (
        _json_bytes(metadata) if metadata is not None else _METADATA_PLACEHOLDER
    )
    if metadata is not None:
        listing["metadata"] = _metadata_block(metadata_bytes)
    announcements_bytes = _json_bytes(_announcements_doc(announcements))
    for name in sorted(catalogs):
        _write_atomic(out_dir / "catalogs" / (name + ".json"), catalogs[name])
    _write_atomic(out_dir / "api" / "registry" / "catalogs", _json_bytes(listing))
    _write_atomic(out_dir / "api" / "registry" / "announcements", announcements_bytes)
    if metadata is not None:
        _write_atomic(out_dir / "api" / "registry" / "metadata.json", metadata_bytes)


def _empty_listing():
    return {
        "items": [],
        "limit": 500,
        "offset": 0,
        "metadata": _metadata_block(_METADATA_PLACEHOLDER),
        "time": 0,
        "pending": [],
    }


def _query_int(query, key, default):
    values = query.get(key)
    if not values:
        return default
    try:
        return int(values[0])
    except (TypeError, ValueError):
        return default


def _load_registry_listing(directory):
    path = Path(directory) / "api" / "registry" / "catalogs"
    if path.is_file():
        return json.loads(path.read_text(encoding="utf-8"))
    return _empty_listing()


def _load_announcements(directory):
    api_dir = Path(directory) / "api" / "registry"
    for path in (api_dir / "announcements", api_dir / "announcements" / "index.json"):
        if path.is_file():
            return path.read_bytes()
    return _json_bytes(_announcements_doc(None))


def _load_metadata(directory):
    api_dir = Path(directory) / "api" / "registry"
    for path in (api_dir / "metadata.json", api_dir / "metadata"):
        if path.is_file():
            return path.read_bytes()
    return _METADATA_PLACEHOLDER


def _load_catalogs(directory):
    catalog_dir = Path(directory) / "catalogs"
    files = {}
    if catalog_dir.is_dir():
        for path in sorted(catalog_dir.iterdir()):
            if path.is_file():
                files[path.name] = path.read_bytes()
    return files


class _RegistryServer(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, server_address, handler_class, directory):
        self.directory = Path(directory)
        self.listing = _load_registry_listing(self.directory)
        self.listing_bytes = _json_bytes(self.listing)
        self.announcements_bytes = _load_announcements(self.directory)
        self.metadata_bytes = _load_metadata(self.directory)
        self.sources_bytes = self._load_root_file("sources.json")
        self.catalog_files = _load_catalogs(self.directory)
        super().__init__(server_address, handler_class)

    def _load_root_file(self, name):
        path = self.directory / name
        if path.is_file():
            return path.read_bytes()
        return None


class _RegistryHandler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def _send_bytes(self, status, data):
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        self.wfile.write(data)

    def _send_json(self, status, doc):
        self._send_bytes(status, _json_bytes(doc))

    def _not_found(self):
        path = urlsplit(self.path).path
        self._send_json(404, {"status": 404, "message": "Not found: " + path})

    def _discard_body(self):
        length_header = self.headers.get("Content-Length")
        if not length_header:
            return
        try:
            remaining = int(length_header)
        except ValueError:
            return
        while remaining > 0:
            chunk = self.rfile.read(min(remaining, 65536))
            if not chunk:
                break
            remaining -= len(chunk)

    def do_POST(self):
        self._discard_body()
        path = urlsplit(self.path).path.rstrip("/") or "/"
        if path in _POST_ENDPOINTS:
            self._send_bytes(200, _EMPTY_JSON)
            return
        self._not_found()

    def do_GET(self):
        parts = urlsplit(self.path)
        raw_path = parts.path
        path = raw_path.rstrip("/") or "/"
        if raw_path.startswith("/catalogs/"):
            name = raw_path[len("/catalogs/") :]
            data = self.server.catalog_files.get(name)
            if data is not None:
                self._send_bytes(200, data)
                return
            self._not_found()
            return
        if path == "/api/registry/announcements":
            self._send_bytes(200, self.server.announcements_bytes)
            return
        if path == "/sources.json" and self.server.sources_bytes is not None:
            self._send_bytes(200, self.server.sources_bytes)
            return
        if path == "/api/registry/metadata":
            self._send_bytes(200, self.server.metadata_bytes)
            return
        if path == "/api/registry/catalogs":
            listing = self.server.listing
            query = parse_qs(parts.query, keep_blank_values=True)
            default_limit = int(listing.get("limit", 500) or 0)
            default_offset = int(listing.get("offset", 0) or 0)
            limit = _query_int(query, "limit", default_limit)
            offset = _query_int(query, "offset", default_offset)
            if limit < 0:
                limit = 0
            if offset < 0:
                offset = 0
            if limit == default_limit and offset == default_offset:
                self._send_bytes(200, self.server.listing_bytes)
            else:
                sliced = dict(listing)
                sliced["items"] = listing.get("items", [])[offset : offset + limit]
                sliced["limit"] = limit
                sliced["offset"] = offset
                self._send_json(200, sliced)
            return
        self._not_found()

    def log_message(self, format, *args):
        pass


def serve(directory, host="127.0.0.1", port=0):
    server = _RegistryServer((host, port), _RegistryHandler, directory)
    thread = threading.Thread(
        target=server.serve_forever,
        kwargs={"poll_interval": 0.02},
        name="secretstash-registry",
        daemon=True,
    )
    server.server_thread = thread
    thread.start()
    return server, server.server_address[1]
