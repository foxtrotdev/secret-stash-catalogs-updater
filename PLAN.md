# Secret Stash Catalogs Updater (SSCU) — clean plan (v0.24.1)

Cel: utrzymywać czysty projekt SSCU dla Secret Stash 00.13 na PS4: apka
homebrew bez wbudowanego katalogu i statyczny rejestr na GitHub Pages bez
domyślnych katalogów. Użytkownik dodaje własne katalogi przez
**Catalogs > Add catalog** (QR / telefon / URL lub JSON) albo klawiaturę;
**Home > Update catalogs** synchronizuje manifest i własne źródła.

Zasady: praca lokalna, bez push/commit bez polecenia; brak treści gier,
domyślnych katalogów, plików PKG, firmware, kluczy i okładek w repo.

## v0.21 — clean split
- [x] Usunięte narzędzia dodatkowe i ich testy/fixtures z czystego repo.
- [x] `__main__.py build` buduje pusty rejestr (bez wbudowanego katalogu);
      czyszczenie nieaktualnych plików `.json` w katalogach wyjściowych.
- [x] Landing: mirror Secret Stash 00.13 w `secret-stash-archive`, atrybucja
      ikony ThaMrX, disclaimery, brak telemetrii, LAN-only phone server.
- [x] `LICENSE` i `THIRD_PARTY_NOTICES.md` z wyjątkiem dla ikony i atrybucjami.

## v0.22 — zarządzanie katalogami
- [x] `Catalogs`: Active/Disabled, usuwanie do `disabled/` i przywracanie,
      licznik paczek, czyszczenie `catalog-counts`.
- [x] Bootstrap Gist → raw `site-data`, mirror Pages, self-update PKG.

## v0.23.2 — prostszy flow i UI
- [x] Zakładki: Home / Packages / Catalogs / Info.
- [x] Catalogs: Active/Disabled, `Cross` Disable/Activate, `Triangle` hold ~1 s
      Remove z paskiem postępu, `Square` → Add catalog (QR/telefon + linki).
- [x] Add catalog: opcjonalna nazwa linku w `sources.txt` (`url<TAB>nazwa`),
      automatyczna nazwa z pliku; QR + formularz „Send straight to your PS4”.
- [x] Info: pełny URL bootstrapu w About/Checks; Home: `found` + ścieżka/ID
      Secret Stash (wersja z `param.sfo` tylko gdy sandbox pozwoli).
- [x] Leak guard: `-DNDEBUG` + prefix-map + `create-fself` bez ścieżek lokalnych,
      guard w `build.sh` i `tests/test_no_local_paths.py`.
- [x] Timestampy: `last_sync.txt` (`timestamp=`) i `catalog_times.txt` →
      `Last update` i `Updated:` bez polegania na `stat` (na PS4 zwraca 0).

## v0.24.0 — bez wbudowanego katalogu
- [x] Usunięty domyślny/wbudowany katalog z apki, PKG, workflow Pages, landingu,
      testów i dokumentacji; repo i `site/` bez katalogów (`catalogs: []`).
- [x] Apka startuje z 0 katalogów; pusty stan Home i Catalogs prowadzi do
      **Catalogs > Add catalog**; Update syncuje manifest + własne źródła.
- [x] Landing: ogólny flow (Secret Stash 00.13 → SSCU → Catalogs > Add catalog
      → Home > Update catalogs → restart Secret Stash / Settings > Catalogs).
- [x] Wersja 0.24.0, SFO 24.00, UA 0.24, release.json po buildzie PKG.

## v0.24.1 — czyszczenie starych pozostałości
- [x] Automatyczne czyszczenie przy starcie (przed UI/skanem, idempotentne)
      starych plików domyślnego katalogu z 0.23 w
      `/data/SecretStash/catalogs/` i `/data/SecretStashCatalogsUpdater/disabled/`;
      usuwa tylko stare nazwy domyślnego katalogu, nigdy własnych katalogów.
- [x] Każde usunięcie logowane (`legacy cleanup removed=... dir=...`), podsumowanie
      `legacy cleanup summary removed=N`; przy usunięciach czyści
      `/data/SecretStash/catalog-counts`; brak katalogów ignorowany bezpiecznie,
      katalog `disabled/` nie jest tworzony bez potrzeby.
- [x] Wersja 0.24.1, SFO 24.01, UA 0.241, release.json po buildzie PKG.

## Kolejne kroki (po stronie właściciela)
- [ ] Test na PS4: zakładki, hold Remove, Add catalog/QR, timestampy.
- [ ] Homebrew Store: zgłoszenie czystego PKG (gdy właściciel zdecyduje).
- [ ] Opcjonalnie: poprawki nazewnictwa/UI po teście na konsoli.

## TDD / weryfikacja
- Testy offline: `python3 -m unittest discover -s secretstash_updater/tests`
  (uruchamiane po zmianach; wynik w raporcie).
- Walidator formatu: `registry_validate.cjs` (Node).
- Build PKG: `bash ps4/build.sh` (OpenOrbis) i zgodność z `ps4/release.json`.
