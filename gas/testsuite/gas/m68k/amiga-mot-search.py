#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Collect GitHub candidates using gh. Only read public repository metadata."""
import argparse
import csv
import hashlib
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path, PurePosixPath
import subprocess


queries = [
    "amiga language:Assembly", "amiga vasm in:readme language:Assembly",
    "amiga devpac in:readme", "amiga phxass in:readme",
    "amiga vasmm68k_mot in:readme", "amiga topic:amiga-assembly",
    "amiga assembler 68000", "amiga language:Assembly sort:updated",
]


def cached(path, endpoint, *args):
    if not path.exists():
        data = subprocess.check_output(["gh", "api", endpoint, *args])
        path.write_text(json.dumps(json.loads(data)))
    return json.loads(path.read_text())


def inventory(cache, pages, index):
    repos = {}
    for i, query in enumerate(queries):
        for number in range(1, pages + 1):
            path = cache / (f"{i}.json" if number == 1 else f"{i}-{number}.json")
            page = cached(path, "search/repositories", "--method", "GET",
                          "-f", "q=" + query + " fork:false", "-f", "per_page=100",
                          "-f", f"page={number}")
            if page["incomplete_results"]:
                print("Incomplete search", query, number)
            for item in page["items"]:
                if item["private"] or item["fork"]:
                    continue
                hits = repos.setdefault(item["id"], (item["full_name"], []))[1]
                if i not in hits:
                    hits.append(i)
            if number * 100 >= page["total_count"]:
                break
    print(len(repos), "unique search results")

    def scan(entry):
        name, hits = entry
        try:
            tree = cached(cache / (name.replace("/", "+") + ".json"),
                          f"repos/{name}/git/trees/HEAD?recursive=1")
        except subprocess.CalledProcessError:
            print("Skipped", name)
            return None
        if tree["truncated"]:
            print("Incomplete tree", name)
            return None
        sources, headers, recipes = [], [], []
        blobs = set()
        for blob in tree["tree"]:
            if blob["type"] != "blob" or blob["mode"] == "120000":
                continue
            path = PurePosixPath(blob["path"])
            if path.suffix.lower() in (".s", ".asm", ".a68", ".asm68k"):
                sources.append(str(path))
                blobs.add(blob["sha"])
            if path.suffix.lower() in (".i", ".inc", ".is"):
                headers.append(str(path))
                blobs.add(blob["sha"])
            if path.name.lower() in ("makefile", "smakefile", "gnumakefile",
                                      "build.sh", "build.bat", "build.ps1"):
                recipes.append(str(path))
        if not sources and not headers:
            return None
        fingerprint = hashlib.sha256("".join(sorted(blobs)).encode()).hexdigest()
        return dict(repo=name, revision=tree["sha"], queries=hits, fingerprint=fingerprint,
                    sources=sources, headers=headers, recipes=recipes)

    unique = {}
    with ThreadPoolExecutor(max_workers=3) as pool:
        for result in pool.map(scan, repos.values()):
            if result:
                unique.setdefault(result["fingerprint"], result)
    print(len(unique), "distinct candidate source sets")
    (cache / "inventory.json").write_text(json.dumps(list(unique.values()), indent=2))
    if index:
        with index.open("w", encoding="utf-8", newline="") as out:
            writer = csv.writer(out, lineterminator="\n")
            writer.writerow(["repository", "revision", "sources", "includes",
                             "recipes", "search_queries"])
            for entry in sorted(unique.values(), key=lambda e: e["repo"].lower()):
                writer.writerow([entry["repo"], entry["revision"],
                                 len(entry["sources"]), len(entry["headers"]),
                                 len(entry["recipes"]), " ".join(map(str, entry["queries"]))])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    parser.add_argument("--pages", type=int, choices=range(1, 11), default=1)
    parser.add_argument("--index", type=Path, help="write a compact CSV inventory")
    args = parser.parse_args()
    args.cache.mkdir(exist_ok=True)
    inventory(args.cache, args.pages, args.index)
