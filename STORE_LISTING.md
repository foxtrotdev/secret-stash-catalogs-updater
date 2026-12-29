# Homebrew Store Listing — Secret Stash Catalogs Updater

## Name
Secret Stash Catalogs Updater (SSCU)

## Short description (EN)
Catalog manager and updater for Secret Stash on PS4. Starts empty, add your own catalog via QR/phone URL or JSON, hold-to-remove, 9 languages.

## Long description (EN)
Secret Stash Catalogs Updater (SSCU) helps you keep the catalogs used by
Secret Stash on a jailbroken PS4 up to date.

- No bundled catalog: SSCU starts with 0 catalogs. Add your own catalog in
  Catalogs > Add catalog using the phone QR page (URL or full JSON) or the
  on-screen keyboard.
- On startup SSCU removes leftover files from the old bundled default catalog
  in active and disabled folders; user-added catalogs and links are never
  removed.
- Home / Packages / Catalogs / Info tabs: browse packages, manage installed
  catalog files (Active/Disabled), add catalog links or JSON from your phone
  with a QR code, and update catalogs and the app from a manifest.
- Home > Update catalogs syncs the manifest and your custom catalog sources.
- Catalogs: Cross disables/activates a catalog file, hold Triangle ~1 second
  permanently removes it (progress bar + hint; no accidental deletion).
- Named catalog links: scan the QR on the PS4, open the phone page on the same
  Wi-Fi, paste a catalog URL or JSON and send it to the console. Links can have
  an optional name.
- Update timestamps on Home and Catalogs; bootstrap source URL visible in
  Info > About and Checks.
- 9 UI languages (English default): English, Polish, Spanish, Portuguese,
  French, German, Italian, Dutch, Turkish.
- No telemetry; the phone server only runs on the local network while SSCU is
  open. Built with OpenOrbis; source code is MIT (icon, font and third-party
  components excepted; see LICENSE and THIRD_PARTY_NOTICES.md).

Requirements: GoldHEN (Package Installer) and Secret Stash 00.13. Install
Secret Stash first (open it once), then install SSCU. SSCU stores its data in
`/data/SecretStashCatalogsUpdater/` and writes catalogs to
`/data/SecretStash/catalogs/`.

No game files, PKGs, firmware, keys or cover images are hosted in the
repository; the clean app and manifest ship no catalog data (`catalogs: []`).

## Metadata
- Title ID: `SSCU00001`
- Content ID: `IV0000-SSCU00001_00-SSCU000000000001`
- Version: `0.24.1`
- SFO APP_VER / VERSION: `24.01`
- PKG filename: `SecretStashCatalogsUpdater.pkg`
- PKG size: `6619136` bytes
- PKG SHA-256: `ff85ece504ed416c811743a9428021d788a917374fc04da10ae12433f9b1dfc7`
- PKG URL: https://github.com/foxtrotdev/secret-stash-catalogs-updater/releases/latest/download/SecretStashCatalogsUpdater.pkg
- Release page: https://github.com/foxtrotdev/secret-stash-catalogs-updater/releases/tag/v0.24.1
- Source / repository: https://github.com/foxtrotdev/secret-stash-catalogs-updater
- Landing page: https://foxtrotdev.github.io/secret-stash-catalogs-updater/
- Secret Stash 00.13 mirror: https://github.com/foxtrotdev/secret-stash-archive/releases/latest/download/SecretStash-00.13.pkg
- Icon: `ps4/assets/icon0.png` in the repository (derivative of the Secret Stash
  icon by ThaMrX; attribution and disclaimers in `THIRD_PARTY_NOTICES.md` and
  `LICENSE`)
- License: MIT for code; icon, font and third-party components excepted
- Category: Utility / Homebrew
- Minimum firmware: 5.05 (OpenOrbis homebrew; requires GoldHEN)

## Features
- No bundled catalog; starts with 0 catalogs and clear Add catalog hints
- Packages browser with details and JSON view
- Catalog manager: Active/Disabled, Disable/Activate, hold-to-Remove
- Add catalog via QR/phone (URL or full JSON) or on-screen keyboard
- Catalog links with optional names and last-sync status
- Self-update via GitHub Releases with size, SHA-256 and PKG magic checks
  (fallback: `/data/pkg/SecretStashCatalogsUpdater-update.pkg`)
- Flexible update source: Gist bootstrap, Pages mirror, local config override
- Info: About, Checks, Logs, language, update source, bootstrap URL
- 9 languages, LAN-only phone server, no telemetry

## Assets to attach when submitting (optional if store requires)
- Icon: `ps4/assets/icon0.png`
- Screenshots (capture on PS4 / store form): Home, Packages, Catalogs,
  Add catalog (QR), Info > About
- Video: optional

## Submission message (English)
Hello! I would like to submit my PS4 homebrew app to the Homebrew Store.

Name: Secret Stash Catalogs Updater (SSCU)
Title ID: SSCU00001
Content ID: IV0000-SSCU00001_00-SSCU000000000001
Version: 0.24.1 (SFO 24.01)
Category: Utility / Homebrew
Minimum firmware: 5.05 (GoldHEN)
PKG: https://github.com/foxtrotdev/secret-stash-catalogs-updater/releases/latest/download/SecretStashCatalogsUpdater.pkg
Size: 6619136 bytes
SHA-256: ff85ece504ed416c811743a9428021d788a917374fc04da10ae12433f9b1dfc7
Source: https://github.com/foxtrotdev/secret-stash-catalogs-updater
Landing: https://foxtrotdev.github.io/secret-stash-catalogs-updater/
Icon: https://raw.githubusercontent.com/foxtrotdev/secret-stash-catalogs-updater/main/ps4/assets/icon0.png
License: MIT (icon/font/third-party excepted; notices in repo)

SSCU is a catalog manager/updater for Secret Stash 00.13. It ships no bundled
catalog, lets you add your own catalog via phone QR (URL or JSON) or keyboard,
manages installed catalog files, and self-updates from GitHub Releases. No
telemetry; phone server is LAN-only. The icon is a derivative of the Secret
Stash icon by ThaMrX with attribution in THIRD_PARTY_NOTICES.md.
