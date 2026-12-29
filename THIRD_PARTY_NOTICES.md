# Third-party notices and attributions

This repository contains and/or depends on third-party components and
artwork. The MIT License in `LICENSE` covers the source code and software
only; the items below remain subject to their respective authors' rights.

## App icon (Secret Stash derivative)

- `ps4/assets/icon0.png` (and its source `ps4/assets/icon0-base.png`) is the
  SSCU application icon, derived from the **Secret Stash** icon by **ThaMrX**.
  All rights to the Secret Stash artwork and this derivative icon remain with
  the author. It is included for attribution and interoperability with Secret
  Stash, not relicensed under MIT.
- SSCU is an unofficial fan project and is not affiliated with Sony,
  PlayStation, or Secret Stash.

## Secret Stash 00.13 archival mirror

- The landing page links to a separate archival mirror of Secret Stash 00.13
  in the `secret-stash-archive` repository
  (`https://github.com/foxtrotdev/secret-stash-archive`). That mirror is not
  part of this repository; all rights to Secret Stash belong to its author.

## Gontserrat font

- **Gontserrat** — licensed under the SIL Open Font License 1.1. The license
  text is included at `ps4/assets/fonts/OFL.txt` and is packaged with the PS4
  app next to `Gontserrat-Regular.ttf`.

## OpenOrbis PS4 Toolchain / LibOrbisPkg

- **OpenOrbis PS4 Toolchain / LibOrbisPkg** — used to compile and package the
  PS4 homebrew app (`PkgTool.Core`, `create-fself`, `create-gp4`, libc/libc++
  stubs, headers and link script). See the OpenOrbis PS4 Toolchain repository
  for its licenses. These tools are not redistributed in this repository.

## Nayuki QR Code generator (C)

- `ps4/src/qrcodegen.c` and `ps4/src/qrcodegen.h`, Copyright (c) Project
  Nayuki, MIT License (https://www.nayuki.io/page/qr-code-generator-library).
  Used to render the local "Add from phone" QR code.

## registry_validate.cjs

- **`registry_validate.cjs`** — catalog format validator originating from the
  **Secret-Stash-Catalogs** project. Attribution for the validator belongs to
  that project; it is kept here as an independent format check used by the
  Python tests (only a legacy-format error message was neutralised).

## Catalog data and scope

The clean build and Pages site publish no catalog data (`catalogs: []`). The
PS4 app ships no bundled catalog and starts with zero catalogs; users may add
their own catalogs in **Catalogs > Add catalog** using catalog URLs or JSON
from third-party hosts of their choosing. Generated site files contain only
application metadata (version, download URL, size and SHA-256). No game files,
PKG files, cover images or other game content are hosted in this repository.
Test fixtures use synthetic entries (`TEST00001`, `example.org`).
