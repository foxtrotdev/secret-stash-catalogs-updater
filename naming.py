"""Catalog naming conventions and cross-catalog title deduplication."""

import copy
import re
import unicodedata

_MAX_NAME = 200
_SYMBOLS = re.compile(r"[\u00ae\u2122\u00a9]")
_UNSAFE = re.compile(r"[<>\x00-\x1f\x7f]")
_NON_ALNUM = re.compile(r"[^a-z0-9]+")


def clean_title_name(name, fallback=""):
    """Return a readable display name within the catalog name limit."""
    if not isinstance(name, str):
        return fallback
    text = unicodedata.normalize("NFC", name)
    text = _SYMBOLS.sub("", text)
    text = _UNSAFE.sub(" ", text)
    text = " ".join(text.split()).strip()
    text = text[:_MAX_NAME].rstrip()
    return text or fallback


def normalize_name(name):
    """Return a comparison key ignoring symbols, case, accents and spacing."""
    if not isinstance(name, str):
        return ""
    text = _SYMBOLS.sub("", name)
    text = unicodedata.normalize("NFKD", text)
    text = text.encode("ascii", "ignore").decode("ascii")
    text = text.casefold()
    return _NON_ALNUM.sub(" ", text).strip()


def _catalog_order(catalogs, priority):
    ordered = []
    for slug in priority or ():
        if slug in catalogs and slug not in ordered:
            ordered.append(slug)
    for slug in catalogs:
        if slug not in ordered:
            ordered.append(slug)
    return ordered


def _entry_kind_name(entry):
    info = entry.get("info") if isinstance(entry, dict) else None
    if not isinstance(info, dict):
        return "game", ""
    kind = info.get("type")
    if not isinstance(kind, str) or not kind:
        kind = "game"
    name = info.get("name")
    return kind, normalize_name(name if isinstance(name, str) else "")


def _append_suffix(name, suffix):
    base = clean_title_name(name)
    max_base = _MAX_NAME - len(suffix)
    if max_base < 0:
        max_base = 0
    if len(base) > max_base:
        base = base[:max_base].rstrip()
    return base + suffix


def _collect_entries(result, slugs):
    entries = []
    for slug in slugs:
        titles = result[slug].get("titles")
        if not isinstance(titles, dict):
            continue
        for title_id in sorted(titles):
            entry = titles[title_id]
            if not isinstance(entry, dict):
                continue
            info = entry.get("info")
            if not isinstance(info, dict):
                continue
            name = info.get("name")
            if not isinstance(name, str):
                continue
            entries.append([slug, title_id, entry, normalize_name(name)])
    return entries


def _name_groups(entries):
    groups = {}
    for record in entries:
        groups.setdefault(record[3], []).append(record)
    return groups


def _has_different_title_ids(group):
    return len({record[1] for record in group}) > 1


def dedupe_catalogs(catalogs, priority=None):
    """Return new catalog documents with cross-catalog duplicates resolved."""
    if not isinstance(catalogs, dict):
        raise ValueError("catalogs must be a dict of slug -> catalog document")
    order = _catalog_order(catalogs, priority)
    result = {slug: copy.deepcopy(catalogs[slug]) for slug in catalogs}

    kept = {}
    for slug in order:
        doc = result[slug]
        titles = doc.get("titles") if isinstance(doc, dict) else None
        if not isinstance(titles, dict):
            continue
        for title_id in list(titles):
            entry = titles[title_id]
            kind, name = _entry_kind_name(entry)
            duplicate = False
            for _, _, other_kind, other_name in kept.get(title_id, ()):
                if other_kind == kind and other_name == name:
                    duplicate = True
                    break
            if duplicate:
                del titles[title_id]
            else:
                kept.setdefault(title_id, []).append((slug, entry, kind, name))

    for title_id, entries in kept.items():
        if len({record[0] for record in entries}) < 2:
            continue
        for _, entry, _, _ in entries:
            info = entry.get("info")
            if not isinstance(info, dict) or info.get("type") != "app":
                continue
            raw_name = info.get("name")
            base = clean_title_name(raw_name, title_id)
            if base.rstrip().endswith("[MOD]"):
                info["name"] = base
            else:
                info["name"] = _append_suffix(base, " [MOD]")

    entries = _collect_entries(result, order)
    for group in _name_groups(entries).values():
        if not _has_different_title_ids(group):
            continue
        for record in group:
            entry = record[2]
            region = entry.get("region")
            if isinstance(region, str) and region.strip():
                info = entry["info"]
                new_name = _append_suffix(
                    info.get("name", ""), " [" + region.strip() + "]"
                )
                info["name"] = new_name
                record[3] = normalize_name(new_name)

    for group in _name_groups(entries).values():
        if not _has_different_title_ids(group):
            continue
        for record in group:
            title_id = record[1]
            info = record[2]["info"]
            info["name"] = _append_suffix(
                info.get("name", ""), " [" + title_id + "]"
            )

    for slug in result:
        doc = result[slug]
        if not isinstance(doc, dict):
            continue
        titles = doc.get("titles")
        if isinstance(titles, dict):
            doc["titles"] = {title_id: titles[title_id] for title_id in sorted(titles)}
    return result
