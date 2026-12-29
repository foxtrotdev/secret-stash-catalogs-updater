import io
import json
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest import mock

import secretstash_updater.__main__ as cli_module

main = cli_module.main

BASE_URL = "https://primary.example.test/sscu/"


def run_main(argv):
    stdout = io.StringIO()
    stderr = io.StringIO()
    with redirect_stdout(stdout), redirect_stderr(stderr):
        code = main(argv)
    return code, stdout.getvalue(), stderr.getvalue()


class CliBuildTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.tmp = Path(self._tmp.name)
        self.out = self.tmp / "out"

    def test_build_writes_empty_registry_and_sources_without_catalogs(self):
        code, stdout, stderr = run_main(
            [
                "build",
                "--out",
                str(self.out),
                "--base-url",
                BASE_URL,
                "--mirrors",
                "https://mirror1.example.test/sscu/",
                "https://mirror2.example.test/sscu/",
            ]
        )

        self.assertEqual(code, 0, stderr)
        self.assertEqual(stderr, "")
        self.assertIn("built 0 catalogs", stdout)
        self.assertFalse((self.out / "catalogs").exists())
        self.assertFalse((self.out / "registry" / "catalogs").exists())

        listing = json.loads(
            (self.out / "registry" / "api" / "registry" / "catalogs").read_text(
                encoding="utf-8"
            )
        )
        self.assertEqual(listing["items"], [])
        self.assertEqual(listing["pending"], [])
        announcements = json.loads(
            (self.out / "registry" / "api" / "registry" / "announcements").read_text(
                encoding="utf-8"
            )
        )
        self.assertEqual(announcements["format"], "secret-stash-announcements")

        expected_sources = {
            "format": "secret-stash-sources",
            "version": 1,
            "base_url": "https://primary.example.test/sscu",
            "sources": [
                {"name": "primary", "url": "https://primary.example.test/sscu"},
                {"name": "mirror-1", "url": "https://mirror1.example.test/sscu"},
                {"name": "mirror-2", "url": "https://mirror2.example.test/sscu"},
            ],
        }
        sources_bytes = (self.out / "registry" / "sources.json").read_bytes()
        self.assertEqual(json.loads(sources_bytes.decode("utf-8")), expected_sources)
        self.assertEqual((self.out / "sources.json").read_bytes(), sources_bytes)
        self.assertFalse((self.out / ".cache").exists())


class FakeThread:
    def __init__(self):
        self.join_calls = []

    def join(self, timeout=None):
        self.join_calls.append(timeout)
        if len(self.join_calls) == 1:
            raise KeyboardInterrupt


class FakeServer:
    def __init__(self):
        self.server_thread = FakeThread()
        self.shutdown_called = False
        self.close_called = False

    def shutdown(self):
        self.shutdown_called = True

    def server_close(self):
        self.close_called = True


class CliServeTests(unittest.TestCase):
    def _run_serve(self, argv, port=8787):
        server = FakeServer()
        calls = {}

        def fake_serve(directory, host="127.0.0.1", port=0):
            calls["directory"] = Path(directory)
            calls["host"] = host
            calls["port"] = port
            return server, port

        with mock.patch.object(cli_module.registry, "serve", fake_serve):
            code, stdout, stderr = run_main(argv)
        return code, stdout, stderr, calls, server

    def test_serve_passes_options_prints_url_and_shuts_down_cleanly(self):
        directory = Path(tempfile.gettempdir()) / "sscu-registry-test"
        code, stdout, stderr, calls, server = self._run_serve(
            [
                "serve",
                "--dir",
                str(directory),
                "--host",
                "127.0.0.1",
                "--port",
                "8787",
            ]
        )

        self.assertEqual(code, 0, stderr)
        self.assertEqual(stderr, "")
        self.assertEqual(calls, {"directory": directory, "host": "127.0.0.1", "port": 8787})
        self.assertIn("http://127.0.0.1:8787", stdout)
        self.assertTrue(server.shutdown_called)
        self.assertTrue(server.close_called)

    def test_serve_defaults_to_lan_host_port_8787_and_package_registry_dir(self):
        code, stdout, stderr, calls, server = self._run_serve(["serve"])

        self.assertEqual(code, 0, stderr)
        self.assertEqual(calls["host"], "0.0.0.0")
        self.assertEqual(calls["port"], 8787)
        self.assertEqual(
            calls["directory"],
            Path(cli_module.__file__).resolve().parent / "out" / "registry",
        )
        self.assertIn("http://0.0.0.0:8787", stdout)
        self.assertTrue(server.shutdown_called)
        self.assertTrue(server.close_called)


if __name__ == "__main__":
    unittest.main()
