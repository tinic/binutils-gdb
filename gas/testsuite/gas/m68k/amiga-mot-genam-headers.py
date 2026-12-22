#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare DevPac header consumers with native GenAm via VolamOS."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import runpy
import subprocess


HERE = Path(__file__).resolve().parent
load_image = runpy.run_path(str(HERE / "amiga-mot-compare.py"))["load_image"]


def run(folder, name, *command):
    with (folder / (name + ".log")).open("wb") as log:
        return subprocess.run(command, stdout=log, stderr=subprocess.STDOUT,
                              timeout=30).returncode


def probe(args, name):
    folder = args.out / name
    folder.mkdir(parents=True)
    parent = Path(name).parent
    if any(c in name for c in '"\r\n'):
        raise ValueError(name)
    marker = " nop\n rts\n"
    section = " section .text,code\n"
    include = f' include "{name}"\n'
    results = {}
    for layout in ("standalone", "bracketed"):
        # A header can emit data in an implicit section or switch to a
        # new one. Keep both layouts, including empty-hunk differences.
        source = folder / (layout + ".s")
        body = (include + section if layout == "standalone"
                else section + marker + include)
        source.write_bytes((" opt c+\n" + body + marker).encode("ascii"))
        obj = folder / (layout + ".o")
        native = folder / (layout + ".native")
        linked = folder / (layout + ".ld")
        gas = run(folder, layout + ".gas", args.assembler, "--amiga-mot",
                  "--amiga-genam", "-l", "-m68030", "-I" + str(args.root),
                  "-I" + str(args.root / parent), "-o", obj, source)
        cwd = "inc:" + (parent.as_posix() if parent.parts else "")
        genam = run(folder, layout + ".genam", args.volamos, "--no-defaults",
                    "-V", "work:" + str(folder), "-V", "inc:" + str(args.root),
                    "--cwd", cwd, args.genam, "work:" + source.name,
                    "-owork:" + native.name, "-C", "-iinc:")
        if genam == 0 and not native.is_file():
            raise ValueError(f"{name}: GenAm produced no output")
        case = results[layout] = {"gas": gas, "genam": genam}
        if not gas and not genam:
            ld = run(folder, layout + ".link", args.ld, "--unique", "-s",
                     "-o", linked, obj)
            case["ld"] = ld
            case["equal"] = not ld and load_image(native) == load_image(linked)
            if not ld and not case["equal"]:
                # Diagnose the default script's .text ordering independently
                # of the assembler. Do not replace the primary comparison.
                ordered = folder / (layout + ".ordered")
                status = run(folder, layout + ".ordered", args.ld, "--unique",
                             "-s", "-T", args.out / "input-order.ld",
                             "-o", ordered, obj)
                case["ordered_equal"] = not status and load_image(native) == load_image(ordered)
    return name, results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("assembler", "ld", "volamos", "genam", "checkout", "out"):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    args.root = (args.checkout / "Include").resolve(strict=True)
    args.out = args.out.resolve()
    if args.out.is_relative_to(args.root):
        parser.error("use an output directory outside Include")
    args.out.mkdir()
    (args.out / "input-order.ld").write_text("SECTIONS {}\n")
    cases = runpy.run_path(str(HERE / "amiga-mot-projects.py"))["cases"]
    names = [name for name, _, _ in cases("devpac", args.root, "68030")]
    if not names:
        parser.error("no headers found")
    with ThreadPoolExecutor(max_workers=4) as pool:
        results = dict(pool.map(lambda name: probe(args, name), names))
    (args.out / "summary.json").write_text(json.dumps(results, indent=2) + "\n")
    for layout in ("standalone", "bracketed"):
        counts = Counter()
        for name, pair in results.items():
            row = pair[layout]
            if row["gas"] or row["genam"]:
                label = ("both rejected" if row["gas"] and row["genam"] else
                         "GenAm only" if row["gas"] else "GAS only")
            else:
                label = "matched" if row["equal"] else "different"
            counts[label] += 1
            if label not in ("matched", "both rejected"):
                print(layout, name, label, "(matches in input order)" if row.get("ordered_equal") else "")
        print(layout, dict(counts))
        if not counts["matched"]:
            raise ValueError(f"{layout}: no matching load images, check tool logs")


if __name__ == "__main__":
    main()
