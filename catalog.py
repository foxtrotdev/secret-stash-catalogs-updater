"""Catalog building, statistics and deterministic serialization."""

import hashlib
import json


def catalog_stats(doc):
    stats = {
        "titles": 0,
        "packages": 0,
        "game": 0,
        "updates": 0,
        "dlc": 0,
        "apps": 0,
        "games": 0,
        "direct": 0,
        "hoster": 0,
        "unpack": 0,
    }
    titles = doc.get("titles") if isinstance(doc, dict) else None
    if not isinstance(titles, dict):
        return stats
    stats["titles"] = len(titles)
    for title in titles.values():
        if not isinstance(title, dict):
            continue
        info = title.get("info")
        if isinstance(info, dict) and info.get("type") == "app":
            stats["apps"] += 1
        else:
            stats["games"] += 1
        for kind in ("game", "updates", "dlc"):
            packages = title.get(kind)
            if not isinstance(packages, list):
                continue
            for package in packages:
                if not isinstance(package, dict):
                    continue
                sources = package.get("sources")
                if not isinstance(sources, list) or not sources:
                    continue
                direct = False
                usable = 0
                all_archives = True
                for source in sources:
                    if not isinstance(source, dict):
                        continue
                    usable += 1
                    has_archive = "archive" in source
                    if not has_archive:
                        all_archives = False
                    if source.get("access") == "direct" and not has_archive:
                        direct = True
                stats["packages"] += 1
                stats[kind] += 1
                if usable > 0:
                    if direct:
                        stats["direct"] += 1
                    elif all_archives:
                        stats["unpack"] += 1
                    else:
                        stats["hoster"] += 1
    return stats


def serialize_catalog(doc):
    text = json.dumps(doc, ensure_ascii=False, sort_keys=True, separators=(",", ":"))
    return (text + "\n").encode("utf-8")


def catalog_sha256(data):
    return hashlib.sha256(data).hexdigest()
