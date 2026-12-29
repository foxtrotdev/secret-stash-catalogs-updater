"""Command line interface for Secret Stash Catalogs Updater."""

import argparse
import sys
import time
from pathlib import Path

from . import registry

DEFAULT_BASE_URL = "https://foxtrotdev.github.io/secret-stash-catalogs-updater"
PACKAGE_DIR = Path(__file__).resolve().parent


def build_parser():
    parser = argparse.ArgumentParser(
        prog="python3 -m secretstash_updater",
        description="Build the static catalog registry and sources documents.",
    )
    subparsers = parser.add_subparsers(dest="command", required=True)

    build = subparsers.add_parser("build", help="build the static registry with no bundled catalogs")
    build.add_argument("--out", required=True, help="output directory")
    build.add_argument("--base-url", default=DEFAULT_BASE_URL)
    build.add_argument("--mirrors", nargs="+", default=[])

    serve = subparsers.add_parser("serve", help="serve the static registry locally")
    serve.add_argument("--dir", default=str(PACKAGE_DIR / "out" / "registry"))
    serve.add_argument("--host", default="0.0.0.0")
    serve.add_argument("--port", type=int, default=8787)
    return parser


def _cmd_build(args):
    out_dir = Path(args.out)
    catalogs = {}

    # Remove stale build outputs from earlier runs; keep unrelated files.
    for directory in (out_dir / "catalogs", out_dir / "registry" / "catalogs"):
        if not directory.is_dir():
            continue
        for path in sorted(directory.iterdir()):
            if path.is_file() and path.suffix == ".json":
                path.unlink()

    registry.write_static_registry(out_dir / "registry", catalogs, args.base_url)

    sources_bytes = registry._json_bytes(
        registry.build_sources(args.base_url, args.mirrors)
    )
    registry._write_atomic(out_dir / "registry" / "sources.json", sources_bytes)
    registry._write_atomic(out_dir / "sources.json", sources_bytes)

    print("built 0 catalogs")
    print(f"registry -> {out_dir / 'registry'}")
    print(f"sources -> {out_dir / 'registry' / 'sources.json'}")
    return 0


def _cmd_serve(args):
    directory = Path(args.dir)
    server, port = registry.serve(directory, host=args.host, port=args.port)
    print(
        f"Serving registry from {directory} at http://{args.host}:{port}/ "
        "(Ctrl+C to stop)",
        flush=True,
    )
    thread = getattr(server, "server_thread", None)
    try:
        if thread is not None:
            thread.join()
        else:
            while True:
                time.sleep(1.0)
    except KeyboardInterrupt:
        pass
    finally:
        server.shutdown()
        server.server_close()
        if thread is not None:
            thread.join(timeout=2)
    return 0


def main(argv=None):
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        if args.command == "build":
            return _cmd_build(args)
        if args.command == "serve":
            return _cmd_serve(args)
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    return 2


if __name__ == "__main__":
    sys.exit(main())
