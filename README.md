# Secret Stash Catalogs Updater (SSCU)

SSCU is a PS4 homebrew app for **Secret Stash**. It starts with no bundled
catalog; you add your own catalogs in **Catalogs > Add catalog**, and SSCU
keeps them updated from the configured manifest and your custom sources. It
can also follow a remote bootstrap pointer if the project hosting ever moves.

## Clean catalog policy

- No bundled catalog: the PS4 PKG and the Pages workflow ship no catalog data;
  the clean manifest publishes `catalogs: []`. The app starts with 0 catalogs.
- Users add their own catalogs in **Catalogs > Add catalog** (phone QR page with
  URL or full JSON, or on-screen keyboard with a URL/local path). The phone
  page has **no preset links and no external catalog URLs**.
- Catalog files use the `secret-stash-catalog` v1 format (`format`, `version`,
  `titles`). The repository hosts no game files, PKGs, firmware, keys or cover
  images. Catalogs added by the user are optional, user-chosen external content.
- **Home > Update catalogs** syncs `manifest.json` catalogs plus custom sources
  from `/data/SecretStashCatalogsUpdater/sources.txt`.
- On startup SSCU removes leftover files from the old bundled default catalog
  (0.23 and earlier) from `/data/SecretStash/catalogs/` and
  `/data/SecretStashCatalogsUpdater/disabled/`. User-added catalogs are never
  touched.

## Features

- Native PS4 app (OpenOrbis) with tabs: **Home**, **Packages**, **Catalogs**,
  **Info**
- Starts with an empty catalog list; Home shows the first-step hint
  **Catalogs > Add catalog**, and Catalogs shows an empty-state hint
- Automatic startup cleanup of leftover old bundled default catalog files
  (active and disabled), with a log line per removal and a summary count;
  custom catalogs and user-added links are never removed
- **Catalogs > Add catalog** (Square on Catalogs): add catalog links or full
  JSON from your phone with a QR code, or type a URL/local path with the
  on-screen keyboard
- Manifest sync with size + SHA-256 checks, backups and rollback; failed
  downloads keep existing catalogs
- Flexible source discovery: remote bootstrap pointer (Gist / Pages / local file),
  `config.txt` override, in-app **Change update source**, optional mirror URL
- Absolute catalog/package URLs in `manifest.json`
- Self-update from GitHub Releases (`manifest.json` app / `update.json`) with
  size, SHA-256 and PS4 PKG magic checks
- **Packages** browser with package details and reconstructed **JSON** view
- **Catalogs** manager: disable active catalogs to a disabled folder, activate
  them again, or hold Triangle ~1s to permanently remove them. Square opens
  **Catalogs > Add catalog** for custom links/JSON and phone adding
- Home dashboard shows detected Secret Stash app version when readable (otherwise `Secret Stash: found` with path and `SSTH00001`), `/data/SecretStash`, and the last update time from `last_sync.txt` timestamp
- Info > About shows `Bootstrap: <TYPE> <URL/path>` for the actual resolved bootstrap source; Checks appends it to the `bootstrap` detail
- Info page with About, Checks and Logs; 9 UI languages (English default)
- Each custom catalog link can have an optional name; the list shows labels and
  the last sync status, and catalogs show their last update timestamp
- Clean dark UI with drawn PS4 button glyphs in the footer and inline prompts

## Install

1. Download `SecretStashCatalogsUpdater.pkg` from
   [Releases](https://github.com/foxtrotdev/secret-stash-catalogs-updater/releases).
2. Install it with **GoldHEN Package Installer** (or another PKG installer).
3. Run **Secret Stash** once so `/data/SecretStash/registry.json` exists.
   Secret Stash 00.13 is available as an archival mirror in the separate
   [secret-stash-archive repository](https://github.com/foxtrotdev/secret-stash-archive/releases/latest/download/SecretStash-00.13.pkg);
   all rights belong to the Secret Stash author.
4. Launch **Secret Stash Catalogs Updater**, open **Catalogs**, press **Square**
   to open **Add catalog**, and add your own catalog URL or JSON (phone QR page
   or keyboard). Then press **X** on **Home > Update catalogs**.
5. Restart **Secret Stash** and open **Secret Stash > Settings > Catalogs**.

The app does not exit automatically; close it with the **PS** button.

## Controls

| Button | Action |
| --- | --- |
| **L1 / R1** | Switch tabs: Home, Packages, Catalogs, Info |
| **D-pad** | Move / scroll |
| **X** | Start update / open / select / show JSON / change update source (Info); Disable/Activate catalog (Catalogs) |
| **O** | Back one level; return from Add catalog to Catalogs; cancel in the keyboard |
| **Square** | Refresh Packages or checks (Info); open Add catalog (Catalogs); add a link (Catalogs > Add catalog) |
| **Triangle** | Delete selected link (Catalogs > Add catalog); hold ~1s to remove selected catalog (Catalogs); reset `config.txt` override (Info) |

The footer draws PS4 button glyphs (Cross, Circle, Square, Triangle, L1/R1,
D-pad) with short action labels in all 9 languages. Inline prompts use the
same icons, for example Home shows a Cross badge on the first update step and
Catalogs > Add catalog shows a Square badge next to **Add link**.

## Add catalogs from your phone (Catalogs > Add catalog)

On **Catalogs** press **Square** to open the **Add catalog** child screen
(`Catalogs > Add catalog`). The left panel shows each link with its name
(custom label or file name derived from the URL) and a second line with the
truncated URL and sync status, followed by three short steps and a dark inline
JSON example. Footer button glyphs show the actions: D-pad Move, Square Add,
Triangle Delete, Cross View example JSON, Circle Back: Catalogs, L1/R1 Tab.
The right panel shows the **Add from phone** QR code and URL
`http://<PS4-IP>:<port>/` (port **8767**, fallback 8768/8769). Scan the QR
with your phone camera (phone and PS4 on the same Wi-Fi) and choose one of two
methods:

1. **Catalog link** — paste a catalog `.json` URL, optionally enter a
   **Name (optional)** (up to 40 characters) and press **Send to PS4**. The URL
   is validated; duplicates show **Already added.** without overwriting. The
   link is saved to `/data/SecretStashCatalogsUpdater/sources.txt` (http/https
   URL or `/data/`/`/mnt/` path; max 32) as `url<TAB>label` when the name is
   set, or plain `url` otherwise. Existing plain-URL lines stay valid and
   keyboard-added links have no label, so their name is derived from the URL.
2. **Paste JSON catalog** — paste a full `secret-stash-catalog` v1 JSON
   (100 bytes–512 KB) and press **Send JSON**. It is validated (object with
   `format` and `titles`, balanced braces) and saved atomically as
   `/data/SecretStash/catalogs/custom-N.json` (next free number, never
   overwrites). It is a local catalog file; `sources.txt` is unchanged.

Nothing is downloaded automatically: press **X** on Home (Update) to fetch
added links into `/data/SecretStash/catalogs/`. Pasted JSON appears in
**Packages** and **Catalogs** on the next refresh/open or when returning to
Catalogs. If automatic LAN IP detection fails, set
`lan_ip=192.168.x.x` in `/data/SecretStashCatalogsUpdater/config.txt` or put
the IP in `/data/SecretStashCatalogsUpdater/lan_ip.txt`; detection order is
config/local IP, `getifaddrs`, UDP route probe, logged as
`lan_ip source=config|ifaddrs|udp`. The phone page is English only and has
**no preset links and no external catalog URLs**. Logs include request/result,
`phone json added file=custom-N.json`, and the Checks page has `phone_server`.
The phone server listens on the local network (LAN) only while SSCU is open.

## Catalogs manager (disable / activate / remove)

Open the **Catalogs** tab. The manager has two sections:

- **Active** — every `*.json` file in `/data/SecretStash/catalogs/`, sorted,
  with its size, package count (or `-` if the file cannot be parsed) and
  `Updated` timestamp from `/data/SecretStashCatalogsUpdater/catalog_times.txt`
  when known. When empty it shows a hint to use **Catalogs > Add catalog**.
- **Disabled** — every `*.json` file in
  `/data/SecretStashCatalogsUpdater/disabled/`, sorted, with its size and
  `Updated` timestamp from `catalog_times.txt` when known.

Controls (shown in the footer with PS4 icons): D-pad Move, **Cross** Disable
on an active row or Activate on a disabled row, **Triangle** held ~1s to
Remove on either row (permanent delete, no confirmation; a short tap only
shows a hint, and a progress bar fills while holding), and **Square** opens
**Catalogs > Add catalog**. The manager refreshes when opened, when returning
from Add catalog, after every action, and when a phone-added JSON catalog
arrives. Disabling moves the file atomically into
`/data/SecretStashCatalogsUpdater/disabled/`; activating moves it back into
`/data/SecretStash/catalogs/`. Existing files are never overwritten: conflicts
get `-2`, `-3`, ... (disable) or `-restored`, `-restored-2`, ... (activate).
Removing deletes the selected file from its folder. After every action SSCU
removes `/data/SecretStash/catalog-counts` so Secret Stash recounts its
catalogs.

Disabled files live outside `/data/SecretStash/catalogs/`, so neither Secret
Stash nor SSCU's Packages browser loads them. Catalog files are never seeded or
recreated automatically; the app always starts with whatever catalogs you have
added or updated. Restart Secret Stash after changing catalogs so its catalog
list and counts refresh.

## How updates work

- On **Home** press **X**. The app resolves the update source (see below),
  fetches `manifest.json`, and compares each listed catalog with the local file
  by size and SHA-256. Successful downloads, unchanged checks and custom sources
  record their time in `/data/SecretStashCatalogsUpdater/catalog_times.txt`;
  `last_sync.txt` stores a `timestamp=<epoch>` used by the Home `Last update`
  line (file mtime fallback).
- Unchanged catalogs are skipped. Changed ones are downloaded to a temporary
  file, verified, backed up to `/data/SecretStashCatalogsUpdater/backup/` and
  atomically swapped into `/data/SecretStash/catalogs/`.
- Failed downloads or verification keep the previous good file. Custom sources
  (URLs or local paths from `sources.txt`) are processed during the same update;
  there is no bundled catalog fallback.
- App updates use the manifest `app` entry (or `update.json` as fallback).
  Downloaded PKG files are checked for size, SHA-256 and PS4 PKG magic before
  install. Logs and `last_sync.txt` include `bootstrap=` and source details.

Manifest catalogs are dynamic: `manifest.json` may list any safe catalog names
with `path` (relative) or an absolute `https://` URL, `size` and `sha256`.
All manifest catalogs are stored in `/data/SecretStash/catalogs/<name>`.
The clean Pages manifest lists `catalogs: []`; user-added custom sources are
still synced from `sources.txt`.

## Flexible hosting / if the author disappears

The compiled fallback chain does not depend on one permanent host:

1. **Local config override** — `/data/SecretStashCatalogsUpdater/config.txt`
   with an explicit valid `base_url=` wins over everything:
   ```ini
   base_url=https://your-host.example/sscu
   mirror_url=https://your-mirror.example/sscu
   ```
   You can also set it without FTP: **Info > X Change** opens the on-screen
   keyboard prefilled with the current source; **OK** saves `config.txt`
   atomically. **Triangle** on Info removes the override and returns to the
   bootstrap chain.
2. **Remote bootstrap JSON** (max 8 KB), tried in this order:
   - `https://gist.githubusercontent.com/foxtrotdev/33a6d7ab053b8fbeb1e7760eeead2bfb/raw/sscu-bootstrap.json`
   - `https://foxtrotdev.github.io/secret-stash-catalogs-updater/bootstrap.json`
   - local file `/data/SecretStashCatalogsUpdater/bootstrap.json` (can be
     placed via FTP/USB if the network bootstrap hosts are unavailable)
3. Compiled default: `https://foxtrotdev.github.io/secret-stash-catalogs-updater`

Bootstrap JSON format:

```json
{
  "schema": 1,
  "base_url": "https://host.example/secret-stash-catalogs-updater",
  "mirror_url": "https://mirror.example/secret-stash-catalogs-updater",
  "manifest_url": "https://optional.example/manifest.json"
}
```

`base_url` is required; `mirror_url` and `manifest_url` are optional absolute
`http(s)://` URLs. `manifest_url` overrides the manifest location without
moving the whole base. A community can move hosting by editing the Gist (or
putting a local bootstrap file) — no new app build is required as long as one
bootstrap source remains reachable or a local bootstrap is provided. The last
successful bootstrap is cached for display; source names are logged and stored
in `last_sync.txt` (`local_config`, `bootstrap_gist`, `bootstrap_pages`,
`bootstrap_local`, `default`).

## Languages

English is the default. Supported: `en`, `pl`, `es`, `pt`, `fr`, `de`, `it`,
`nl`, `tr`. Change the language in **Info** with Left/Right on the Language
row; the choice is saved in `/data/SecretStashCatalogsUpdater/settings.txt`.

## Build (PS4 PKG)

Requirements: [OpenOrbis PS4 Toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain)
(at `/tmp/oo/OpenOrbis/PS4Toolchain` or set `OO_PS4_TOOLCHAIN`), clang/clang++,
`ld.lld` and Python 3. `ps4/build.sh` selects the macOS or Linux binaries in
`$OO_PS4_TOOLCHAIN/bin/{macos,linux}` automatically and honors `CC`, `CCX`
and `LD`.

```bash
# macOS
OO_PS4_TOOLCHAIN=/tmp/oo/OpenOrbis/PS4Toolchain \
LD=/tmp/clang+llvm-18.1.8-arm64-apple-macos11/bin/ld.lld \
CC=clang CCX=clang++ bash ps4/build.sh
```

```bash
# Linux
export OO_PS4_TOOLCHAIN=/tmp/oo/OpenOrbis/PS4Toolchain
export CC=clang CCX=clang++ LD="$(command -v ld.lld)"
bash ps4/build.sh
```

Outputs: `out/portable-ps4/SecretStashCatalogsUpdater.pkg` and
`ps4/build/SecretStashCatalogsUpdater.pkg`. The PKG is attached to GitHub
Releases only. `ps4/release.json` records the version, size and SHA-256 used
by the Pages manifest.

## Catalogs, Pages and workflows

- `.github/workflows/pages.yml` (daily 05:23 UTC, manual, push to `main`)
  builds the clean Pages site from `ps4/release.json` with `catalogs: []`, no
  catalog data and no bundled catalog, pushes the `site-data` branch, and
  deploys `site/` to GitHub Pages using official Pages actions.
- `site/` contains `.nojekyll`, `index.html` (step-by-step download/setup guide),
  `manifest.json`, `update.json` and `bootstrap.json` only. Site JSON, landing
  and bootstrap files are build artifacts; they are not committed to `main`.
- Enable **Settings > Pages > Source: GitHub Actions** in the repository.
- `.github/workflows/release.yml` is an optional manual workflow that builds
  the PS4 PKG on Ubuntu, verifies it matches `ps4/release.json`, and creates or
  updates a GitHub Release asset.
- `python3 -m secretstash_updater build --out out` builds the static registry
  and `sources.json` with no bundled catalogs (and cleans stale catalog JSON
  from earlier builds).

## Repository layout

- `__main__.py`, `catalog.py`, `naming.py`, `registry.py`, `fetch.py`,
  `__init__.py` — clean static registry/sources builder and catalog helpers
- `tools/build_site.py` — builds the clean Pages `site/` directory
- `ps4/` — PS4 app sources, `build.sh`, font/icon assets, `release.json`
- `tests/` — offline clean Python tests with synthetic entries
- `.github/workflows/` — Pages and optional release workflows
- `registry_validate.cjs` — catalog format validator (see notices)
- `PLAN.md` — current clean plan

## Tests

Run from the parent directory of `secretstash_updater` (or any directory containing
`secretstash_updater`):

```bash
python3 -m unittest discover -s secretstash_updater/tests
```

## Legal, privacy and disclaimers

- **Code license**: MIT (see `LICENSE`). The MIT license covers the source
  code and software only. It excludes the app icon artwork (based on the
  Secret Stash icon by ThaMrX; all rights belong to the author) and
  third-party components/fonts. See `THIRD_PARTY_NOTICES.md`.
- **Not affiliated**: SSCU is an unofficial fan project. It is not affiliated
  with Sony, PlayStation, or Secret Stash.
- **No game files**: the app, clean build and repository host no catalog data,
  game files, PKGs, firmware, keys or cover images. The optional Secret Stash
  00.13 archival mirror lives in the separate `secret-stash-archive` repository;
  all rights belong to its author.
- **Third-party components**: Gontserrat font (SIL OFL), Nayuki QR Code
  generator (MIT), `registry_validate.cjs` from Secret-Stash-Catalogs, and
  OpenOrbis/LibOrbisPkg. See `THIRD_PARTY_NOTICES.md`.
- **Privacy / telemetry**: SSCU has no telemetry. The clean site publishes
  static JSON only. The phone server is LAN-only while the app is open and
  serves a local page; it does not send data to a remote server. Network
  requests happen only for the configured update source and optional catalog
  links the user adds. Logs stay on the PS4 in
  `/data/SecretStashCatalogsUpdater/sscu.log`.
- **Optional catalogs**: external catalog links and JSON are optional and
  chosen by the user in **Catalogs > Add catalog**. Legality and terms of use
  of external hosts and any linked content are the responsibility of the user
  and the host.

## Binary leak guard

`ps4/build.sh` compiles with `-DNDEBUG` and prefix maps, runs `create-fself`
with relative paths, and fails if the build outputs contain local build paths
or token patterns. `tests/test_no_local_paths.py` checks tracked text files and
the guard itself.
