#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare selected Hunk properties with locally supplied reference objects."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile


def inspect(objdump, path):
    dump = subprocess.check_output([objdump, "-h", "-t", "-r", "-s", path],
                                   text=True, errors="replace", timeout=15)
    sections = []
    symbols = {}
    relocs = []
    contents = {}
    part = None
    lines = dump.splitlines()
    for i, line in enumerate(lines):
        if line == "Sections:":
            part = "headers"
        elif line == "SYMBOL TABLE:":
            part = "symbols"
        elif line.startswith("RELOCATION RECORDS FOR ["):
            part = "relocs"
            name = line.split("[", 1)[1].split("]", 1)[0]
        elif line.startswith("Contents of section "):
            part = "contents"
            name = line[len("Contents of section "):-1]
            contents[name] = bytearray()
        elif part == "headers" and re.match(r"^\s*\d+\s", line):
            _, section, size, _, _, _, align = line.split()
            sections.append((section, int(size, 16), align, lines[i+1].strip()))
        elif part == "symbols" and re.match(r"^[\da-f]{8}\s+g\s", line):
            value, _, section, _, _, symbol = line.split(maxsplit=5)
            symbols[symbol] = (section, int(value, 16))
        elif part == "relocs" and re.match(r"^[\da-f]{8}\s", line):
            offset, kind, target = line.split(maxsplit=2)
            relocs.append((name, kind, target, int(offset, 16)))
        elif part == "contents" and re.match(r"^ [\da-f]+ ", line):
            contents[name].extend(bytes.fromhex(line.split(maxsplit=1)[1][:35]))
    if not sections:
        raise ValueError(f"No Hunk sections found in {path}")
    for section, size, _, flags in sections:
        if "CONTENTS" in flags and len(contents.get(section, b"")) != size:
            raise ValueError(f"Could not read {path} section {section}")
    return sections, symbols, relocs, contents


def compare(actual, reference):
    a, sa, ra, ca = actual
    b, sb, rb, cb = reference
    counts = lambda rs: Counter(r[:3] for r in rs)
    result = dict(sections=a == b, export_names=sa.keys() == sb.keys(),
                  export_values=sa == sb, reloc_targets=counts(ra) == counts(rb),
                  reloc_offsets=sorted(ra) == sorted(rb), contents=ca == cb)
    result["text_delta"] = len(ca.get(".text", b"")) - len(cb.get(".text", b""))
    result["exports_changed"] = sorted(k for k in sa.keys() | sb.keys()
                                       if sa.get(k) != sb.get(k))
    result["first_difference"] = {}
    for name in ca.keys() | cb.keys():
        x, y = ca.get(name, b""), cb.get(name, b"")
        if x != y:
            result["first_difference"][name] = next(
                (i for i, pair in enumerate(zip(x, y)) if pair[0] != pair[1]),
                min(len(x), len(y)))
    return result


def compare_links(args, summary):
    """Link both sets in Makefile order with one GNU ld and layout."""
    results = {}
    keys = list(summary)
    script = Path(__file__).with_name("amiga-mot-run.x")
    variants = ("030", "060", "lc060") if args.all_variants else ("030",)
    with tempfile.TemporaryDirectory() as tmp:
        for variant in variants:
            names = [k.replace("030-", variant + "-", 1) for k in keys[:4]]
            names.extend(keys[4:24])
            for strip in (False, True):
                key = variant + ("-stripped" if strip else "-full")
                digests = {}
                for tag, folder in (("gas", args.corpus), ("ref", args.reference)):
                    files = names
                    if tag == "ref" and not args.all_variants:
                        files = [k.split("-")[-1] for k in names]
                    target = Path(tmp) / key
                    cmd = [args.ld, "-m", "amiga_bss", "-T", script]
                    if strip:
                        cmd.append("-s")
                    cmd.extend(["-o", target])
                    cmd.extend(folder / (k + ".o") for k in files)
                    subprocess.run(cmd, check=True, timeout=30)
                    digests[tag] = hashlib.sha256(target.read_bytes()).hexdigest()
                results[key] = dict(digests, identical=digests["gas"] == digests["ref"])
                print(key, "identical" if results[key]["identical"] else "different")
    return results


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("objdump", type=Path)
    p.add_argument("corpus", type=Path)
    p.add_argument("reference", type=Path, nargs="?")
    p.add_argument("report", type=Path)
    p.add_argument("--project", choices=["reference", "devpac"],
                   help="compare jointly accepted amiga-mot-projects.py cases")
    p.add_argument("--all-variants", action="store_true",
                   help="require reference objects with the same variant prefixes")
    p.add_argument("--ld", type=Path, help="compare stripped and full GNU ld output")
    args = p.parse_args()
    if args.project and (args.reference or args.all_variants or args.ld):
        p.error("project mode uses only objdump, corpus and report")
    if not args.project and not args.reference:
        p.error("missing reference directory")
    summary = json.loads((args.corpus / "summary.json").read_text())
    results = {}
    for key in summary:
        if args.project:
            case = summary[key]
            if case["gas"]["ok"] and case[args.project]["ok"]:
                folder = args.corpus / key
                results[key] = compare(inspect(args.objdump, folder / "gas.o"),
                                       inspect(args.objdump, folder / (args.project + ".o")))
            continue
        if not args.all_variants and not key.startswith("030-"):
            continue
        ref = key if args.all_variants else key.split("-")[-1]
        results[key] = compare(inspect(args.objdump, args.corpus / (key + ".o")),
                               inspect(args.objdump, args.reference / (ref + ".o")))
    if args.project:
        print(f"Jointly accepted {len(results)}/{len(summary)}")
        if not results:
            raise ValueError("No jointly accepted objects")
    elif len(results) != (32 if args.all_variants else 24):
        raise ValueError("Incomplete corpus")
    ok = True
    for field, value in next(iter(results.values())).items():
        if isinstance(value, bool):
            passed = sum(r[field] for r in results.values())
            print(f"{field} {passed}/{len(results)}")
            ok &= passed == len(results)
    if args.ld:
        links = compare_links(args, summary)
        results["links"] = links
        ok &= all(link["identical"] for link in links.values())
    with args.report.open("x") as out:
        json.dump(results, out, indent=2, sort_keys=True)
    return int(not ok)


if __name__ == "__main__":
    raise SystemExit(main())
