#!/usr/bin/env python3
"""Build the GitHub Pages site for Secret Stash Catalogs Updater (SSCU).

Reads packed catalogs from an output directory produced by
``python3 -m secretstash_updater build`` and writes a self-contained ``site/``
directory with manifest.json, update.json and catalog JSON files.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import sys
from pathlib import Path

DEFAULT_VERSION = "0.24.1"
DEFAULT_ASSET_URL = (
    "https://github.com/foxtrotdev/secret-stash-catalogs-updater/"
    "releases/latest/download/SecretStashCatalogsUpdater.pkg"
)
DEFAULT_BASE_URL = "https://foxtrotdev.github.io/secret-stash-catalogs-updater"
REPO_URL = "https://github.com/foxtrotdev/secret-stash-catalogs-updater"
SECRET_STASH_PKG_URL = (
    "https://github.com/foxtrotdev/secret-stash-archive/"
    "releases/latest/download/SecretStash-00.13.pkg"
)


def render_index(version: str, asset_url: str, size: int, sha256: str) -> str:
    size_mb = f"{size / (1024 * 1024):.1f}"
    short_sha = sha256[:16]

    def glyph(name: str) -> str:
        if name == "x":
            return (
                '<span class="glyph x" aria-label="Cross">'
                '<svg viewBox="0 0 16 16"><path d="M4 4l8 8M12 4l-8 8"/></svg>'
                "</span>"
            )
        if name == "circle":
            return (
                '<span class="glyph circle" aria-label="Circle">'
                '<svg viewBox="0 0 16 16"><circle cx="8" cy="8" r="5"/></svg>'
                "</span>"
            )
        if name == "square":
            return (
                '<span class="glyph square" aria-label="Square">'
                '<svg viewBox="0 0 16 16"><rect x="4" y="4" width="8" height="8"/></svg>'
                "</span>"
            )
        if name == "triangle":
            return (
                '<span class="glyph triangle" aria-label="Triangle">'
                '<svg viewBox="0 0 16 16"><path d="M8 3.2 13 12H3z"/></svg>'
                "</span>"
            )
        if name in ("L1", "R1"):
            return f'<span class="glyph key" aria-label="{name}">{name}</span>'
        return ""

    bx = glyph("x")
    bs = glyph("square")
    bl1 = glyph("L1")
    br1 = glyph("R1")

    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Secret Stash Catalogs Updater</title>
<style>
:root{{color-scheme:dark;--bg:#0a1526;--header:#0c1729;--panel:#122238;--panel2:#0f1d31;--border:#223a5c;--accent:#38bdf8;--text:#eef4fb;--text2:#a9bdd8;--muted:#8fa3bf;--code:#08111e;--codeText:#d6e6ff}}
*{{box-sizing:border-box}}
html{{-webkit-text-size-adjust:100%}}
body{{margin:0;background:var(--bg);color:var(--text);font:16px/1.55 system-ui,-apple-system,Segoe UI,Roboto,sans-serif}}
main{{max-width:860px;margin:0 auto;padding:32px 20px 48px}}
header{{display:flex;align-items:center;gap:12px;flex-wrap:wrap}}
h1{{font-size:clamp(26px,4vw,34px);line-height:1.15;margin:0;letter-spacing:-.01em}}
.badge{{font-size:13px;font-weight:600;color:var(--accent);border:1px solid var(--border);background:var(--panel);border-radius:999px;padding:3px 10px}}
.tagline{{color:var(--text2);margin:8px 0 0;font-size:17px}}
p{{color:var(--text2);margin:12px 0}}
.actions{{display:flex;flex-wrap:wrap;gap:12px;margin:24px 0 10px}}
.btn{{display:inline-block;padding:12px 18px;border-radius:10px;text-decoration:none;font-weight:650;font-size:15px}}
.primary{{background:var(--accent);color:#07162f}}
.primary:hover{{background:#67c9f9}}
.secondary{{background:var(--panel);color:var(--text);border:1px solid var(--border)}}
.secondary:hover{{background:#17304d}}
.meta{{font-size:13px;color:var(--muted);margin:6px 0 0}}
.meta code{{font-size:12px}}
section{{border-top:1px solid var(--border);margin-top:34px;padding-top:22px}}
h2{{font-size:20px;line-height:1.25;margin:0 0 14px}}
.need{{list-style:none;padding:0;margin:0;display:grid;gap:8px}}
.need li{{background:var(--panel2);border:1px solid var(--border);border-radius:10px;padding:10px 14px;color:var(--text2)}}
.need strong{{color:var(--text)}}
.steps{{list-style:none;counter-reset:step;padding:0;margin:0}}
.steps>li{{counter-increment:step;position:relative;padding-left:54px;margin:0 0 20px}}
.steps>li:last-child{{margin-bottom:0}}
.steps>li::before{{content:counter(step);position:absolute;left:0;top:0;width:38px;height:38px;border-radius:50%;background:var(--panel);border:1px solid var(--border);color:var(--accent);font-weight:700;font-size:17px;line-height:36px;text-align:center}}
.steps h3{{font-size:17px;line-height:1.35;margin:6px 0 4px;color:var(--text)}}
.steps p{{margin:0}}
.sub{{font-size:13px;color:var(--muted);margin-top:6px}}
.optional{{background:var(--panel2);border:1px solid var(--border);border-radius:14px;padding:20px 20px 22px;margin-top:30px}}
.optional h2{{margin-top:0}}
code{{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-size:.9em;background:var(--code);border:1px solid var(--border);border-radius:6px;padding:2px 6px;color:var(--codeText);overflow-wrap:anywhere}}
.glyph{{display:inline-flex;align-items:center;justify-content:center;width:1.6em;height:1.6em;border-radius:50%;background:#1c2740;border:1px solid #344666;vertical-align:-.38em;margin:0 .1em;font-size:.85em;font-weight:700;line-height:1}}
.glyph svg{{width:.95em;height:.95em;fill:none;stroke:currentColor;stroke-width:2.4;stroke-linecap:round;stroke-linejoin:round}}
.glyph.x{{color:#a0cdff}}
.glyph.circle{{color:#ff6e82}}
.glyph.square{{color:#e08cff}}
.glyph.triangle{{color:#5adc8c}}
.glyph.key{{width:auto;border-radius:6px;padding:0 .38em;min-width:2em;height:1.55em;color:var(--text);font-size:.78em}}
ul.trouble{{margin:0;padding-left:20px;color:var(--text2)}}
ul.trouble li{{margin:8px 0}}
ul.trouble strong{{color:var(--text)}}
a{{color:var(--accent)}}
footer{{border-top:1px solid var(--border);margin-top:38px;padding-top:18px;font-size:13px;color:var(--muted)}}
footer p{{margin:0 0 6px;color:var(--muted)}}
footer nav{{display:flex;flex-wrap:wrap;gap:8px 16px}}
@media (max-width:560px){{
  main{{padding:24px 16px 40px}}
  .actions{{flex-direction:column}}
  .btn{{text-align:center}}
  .optional{{padding:16px}}
  .steps>li{{padding-left:46px}}
  .steps>li::before{{width:32px;height:32px;line-height:30px;font-size:15px}}
}}
</style>
</head>
<body>
<main>
<header><h1>Secret Stash Catalogs Updater</h1><span class="badge">v{version}</span></header>
<p class="tagline">Keeps Secret Stash catalogs up to date.</p>

<div class="actions">
<a class="btn primary" href="{asset_url}">Download SSCU PKG</a>
<a class="btn secondary" href="{SECRET_STASH_PKG_URL}">Download Secret Stash 00.13</a>
</div>
<p class="meta">SSCU v{version}: {size_mb} MB &middot; SHA-256 <code>{short_sha}&hellip;</code></p>
<p class="meta">Secret Stash 00.13 is an archival mirror maintained separately; all rights belong to its author. You only need it once.</p>

<section>
<h2>What you need</h2>
<ul class="need">
<li><strong>PS4 with GoldHEN</strong></li>
<li><strong>USB drive or FTP</strong> to copy the PKG files to the PS4</li>
<li><strong>Phone on the same Wi-Fi as the PS4</strong> (optional, for adding catalog links)</li>
</ul>
</section>

<section>
<h2>Setup (5 steps)</h2>
<ol class="steps">
<li>
<h3>Install Secret Stash</h3>
<p>Download <code>SecretStash-00.13.pkg</code> and copy it to the root of your USB drive. On the PS4 open GoldHEN &rarr; Debug Settings &rarr; Package Installer &rarr; install. Open Secret Stash once and close it.</p>
</li>
<li>
<h3>Install SSCU</h3>
<p>Download <code>SecretStashCatalogsUpdater.pkg</code> and copy it to your USB drive (or FTP it to <code>/data/pkg</code>). Install it with GoldHEN Package Installer and launch it.</p>
</li>
<li>
<h3>Catalogs &gt; Add catalog</h3>
<p>In SSCU open <strong>Catalogs</strong> and press {bs} to open <strong>Add catalog</strong>. Scan the QR code with your phone (on the same Wi-Fi) to add a catalog URL or paste the catalog JSON, or press {bs} on the PS4 to type a URL or local path with the keyboard.</p>
</li>
<li>
<h3>Home &gt; Update catalogs</h3>
<p>Open <strong>Home</strong>, press {bx} on <strong>Update catalogs</strong>, and wait for <strong>Done</strong>.</p>
</li>
<li>
<h3>Restart Secret Stash</h3>
<p>Restart Secret Stash, open <strong>Settings</strong> &rarr; <strong>Catalogs</strong>, select your catalog, then go to <strong>Games</strong> / <strong>Catalog</strong> and pick a title to download.</p>
</li>
</ol>
</section>

<section class="optional">
<h2>Adding another catalog or JSON</h2>
<p>Open <strong>Catalogs</strong> and press {bs} to open <strong>Add catalog</strong> (use {bl1} {br1} to switch tabs). On the <strong>Add from phone</strong> card scan the QR code with your phone camera, paste a catalog URL and press <strong>Send to PS4</strong>, or paste the whole JSON catalog and press <strong>Send JSON</strong>. In SSCU run <strong>Home</strong> &rarr; <strong>Update catalogs</strong> after adding links; pasted JSON appears in <strong>Packages</strong> and <strong>Catalogs</strong> on the next refresh. Restart Secret Stash to see new catalogs there.</p>
</section>

<section>
<h2>How to add your own catalog</h2>
<p>A catalog is a <code>.json</code> file with <code>format</code>, <code>version</code>, and <code>titles</code>. Add it on the <strong>Add catalog</strong> screen on the phone page as a URL or by pasting the whole JSON, or press {bs} to type a URL or local path on the PS4. Open <strong>Catalogs &gt; Add catalog &gt; View example JSON</strong> for a minimal example.</p>
</section>

<section>
<h2>Troubleshooting</h2>
<ul class="trouble">
<li><strong>No QR code?</strong> The PS4 and phone must be on the same Wi-Fi. If it is still missing, set <code>lan_ip=192.168.x.x</code> in <code>/data/SecretStashCatalogsUpdater/config.txt</code>.</li>
<li><strong>Update failed or no internet?</strong> SSCU keeps your existing catalogs; open <strong>Info &rarr; Logs</strong> to see what happened. If you have not added a catalog yet, use <strong>Catalogs &gt; Add catalog</strong>.</li>
<li><strong>Secret Stash: not found?</strong> Open Secret Stash once, then return to SSCU.</li>
<li><strong>Changed hosting or URLs?</strong> SSCU can be redirected with a Gist bootstrap or in <strong>Info &rarr; Update source</strong>.</li>
</ul>
</section>

<footer>
<p><strong>Disclaimers.</strong> SSCU is an unofficial fan project. Not affiliated with Sony, PlayStation, or Secret Stash.</p>
<p>The app icon is a derivative of the Secret Stash icon by ThaMrX; all rights to the icon belong to the author. Code is MIT (icon, font, and third-party components excepted).</p>
<p>No game files are hosted on this page. No telemetry. The phone server works only on your local network (LAN).</p>
<p>Secret Stash 00.13 is an archival mirror; rights belong to its author.</p>
<p>Gontserrat font OFL &middot; Nayuki QR MIT &middot; OpenOrbis/LibOrbisPkg &middot; registry_validate.cjs by Secret-Stash-Catalogs</p>
<nav>
<a href="{REPO_URL}">GitHub repository</a>
<a href="{REPO_URL}/releases">Releases</a>
<a href="{REPO_URL}/blob/main/README.md">README</a>
</nav>
</footer>
</main>
</body>
</html>
"""

# Clean site: no catalog is published or bundled; the manifest lists catalogs: [].
# (manifest name, source path relative to --out, destination path relative to --site)
CATALOGS = ()


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _normalize_sha256(value: str) -> str:
    value = (value or "").strip().lower()
    if len(value) != 64 or any(c not in "0123456789abcdef" for c in value):
        raise ValueError("sha256 must be 64 hexadecimal characters")
    return value


def _load_json(path: Path):
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        raise ValueError(f"cannot read JSON {path}: {exc}") from exc


def validate_catalog_json(path: Path) -> None:
    doc = _load_json(path)
    if not isinstance(doc, dict):
        raise ValueError(f"catalog is not a JSON object: {path}")
    if doc.get("format") != "secret-stash-catalog":
        raise ValueError(f"catalog format is not secret-stash-catalog: {path}")
    if doc.get("version") != 1:
        raise ValueError(f"catalog version is not 1: {path}")
    titles = doc.get("titles")
    if not isinstance(titles, dict) or not titles:
        raise ValueError(f"catalog has no titles: {path}")


def resolve_pkg_meta(
    out_dir: Path,
    pkg_path: Path | None = None,
    pkg_size: int | None = None,
    pkg_sha256: str | None = None,
    pkg_meta: Path | None = None,
) -> tuple[str | None, int, str]:
    if pkg_meta is not None:
        meta = _load_json(pkg_meta)
        if not isinstance(meta, dict):
            raise ValueError(f"pkg meta is not a JSON object: {pkg_meta}")
        size = meta.get("size")
        if not isinstance(size, int) or size <= 0:
            raise ValueError(f"invalid size in pkg meta: {pkg_meta}")
        return (
            meta.get("version") if isinstance(meta.get("version"), str) else None,
            size,
            _normalize_sha256(meta.get("sha256", "")),
        )
    if pkg_path is not None:
        if not pkg_path.is_file():
            raise ValueError(f"PKG not found: {pkg_path}")
        return None, pkg_path.stat().st_size, sha256_file(pkg_path)
    if pkg_size is not None and pkg_sha256 is not None:
        if pkg_size <= 0:
            raise ValueError("pkg size must be positive")
        return None, int(pkg_size), _normalize_sha256(pkg_sha256)
    default_pkg = out_dir / "portable-ps4" / "SecretStashCatalogsUpdater.pkg"
    if default_pkg.is_file():
        return None, default_pkg.stat().st_size, sha256_file(default_pkg)
    raise ValueError(
        "release PKG metadata required: pass --pkg, --pkg-meta, or --pkg-size with --pkg-sha256"
    )


def build_site(
    out_dir: Path | str,
    site_dir: Path | str,
    pkg_path: Path | str | None = None,
    pkg_size: int | None = None,
    pkg_sha256: str | None = None,
    pkg_meta: Path | str | None = None,
    version: str | None = None,
    asset_url: str = DEFAULT_ASSET_URL,
    base_url: str = DEFAULT_BASE_URL,
    mirror_url: str = "",
) -> dict:
    out_dir = Path(out_dir)
    site_dir = Path(site_dir)
    if pkg_path is not None:
        pkg_path = Path(pkg_path)
    if pkg_meta is not None:
        pkg_meta = Path(pkg_meta)
    if not asset_url.startswith(("https://", "http://")):
        raise ValueError("asset URL must start with https:// or http://")
    if not base_url.startswith(("https://", "http://")):
        raise ValueError("base URL must start with https:// or http://")
    if mirror_url and not mirror_url.startswith(("https://", "http://")):
        raise ValueError("mirror URL must start with https:// or http://")

    meta_version, size, sha = resolve_pkg_meta(
        out_dir, pkg_path, pkg_size, pkg_sha256, pkg_meta
    )
    if version is None:
        version = meta_version or DEFAULT_VERSION
    elif meta_version is not None and version != meta_version:
        raise ValueError(
            f"version mismatch: --version {version} vs pkg meta {meta_version}"
        )
    if not isinstance(version, str) or not version.strip():
        raise ValueError("version must not be empty")

    if site_dir.exists():
        shutil.rmtree(site_dir)
    site_dir.mkdir(parents=True)

    catalogs = []
    for name, src_rel, dst_rel in CATALOGS:
        src = out_dir / src_rel
        if not src.is_file():
            raise ValueError(f"missing catalog file: {src}")
        validate_catalog_json(src)
        dst = site_dir / dst_rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src, dst)
        catalogs.append(
            {
                "name": name,
                "path": dst_rel,
                "size": dst.stat().st_size,
                "sha256": sha256_file(dst),
            }
        )

    app = {
        "version": version,
        "url": asset_url,
        "size": size,
        "sha256": sha,
    }
    manifest = {"schema": 1, "app": app, "catalogs": catalogs}

    (site_dir / ".nojekyll").write_bytes(b"")
    manifest_path = site_dir / "manifest.json"
    update_path = site_dir / "update.json"
    manifest_path.write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    update_path.write_text(
        json.dumps(app, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    bootstrap = {
        "schema": 1,
        "base_url": base_url,
        "mirror_url": mirror_url,
        "manifest_url": "",
    }
    bootstrap_path = site_dir / "bootstrap.json"
    bootstrap_path.write_text(
        json.dumps(bootstrap, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    index_path = site_dir / "index.html"
    index_path.write_text(render_index(version, asset_url, size, sha), encoding="utf-8")

    # Validate every JSON file written to the site.
    for json_path in [manifest_path, update_path, bootstrap_path] + [
        site_dir / dst_rel for _, _, dst_rel in CATALOGS
    ]:
        _load_json(json_path)
    return manifest


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Build the SSCU GitHub Pages site directory."
    )
    parser.add_argument("--out", default="out", help="catalog build output directory")
    parser.add_argument("--site", default="site", help="site output directory")
    parser.add_argument("--version", default=None, help=f"app version (default {DEFAULT_VERSION})")
    parser.add_argument("--asset-url", default=DEFAULT_ASSET_URL, help="release PKG URL")
    parser.add_argument("--base-url", default=DEFAULT_BASE_URL, help="Pages base URL")
    parser.add_argument("--mirror-url", default="", help="optional mirror base URL")
    parser.add_argument("--pkg", default=None, help="local PKG path (size and sha256 computed)")
    parser.add_argument("--pkg-size", type=int, default=None)
    parser.add_argument("--pkg-sha256", default=None)
    parser.add_argument("--pkg-meta", default=None, help="JSON with version/size/sha256")
    return parser


def main(argv=None) -> int:
    args = build_parser().parse_args(argv)
    try:
        manifest = build_site(
            args.out,
            args.site,
            pkg_path=args.pkg,
            pkg_size=args.pkg_size,
            pkg_sha256=args.pkg_sha256,
            pkg_meta=args.pkg_meta,
            version=args.version,
            asset_url=args.asset_url,
            base_url=args.base_url,
            mirror_url=args.mirror_url,
        )
    except (OSError, ValueError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    print(
        f"site -> {args.site}: app v{manifest['app']['version']}, "
        f"{len(manifest['catalogs'])} catalogs"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
