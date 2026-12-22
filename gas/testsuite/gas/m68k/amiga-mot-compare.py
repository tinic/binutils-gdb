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
    occurrences = Counter()

    def content_key(section):
        # Hunk permits separate CODE and DATA sections with the same
        # name. Preserve their dump order and validate each payload.
        occurrences[section] += 1
        return section if occurrences[section] == 1 else f"{section}\0{occurrences[section]}"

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
            name = content_key(line[len("Contents of section "):-1])
            contents[name] = bytearray()
        elif part == "headers" and re.match(r"^\s*\d+\s", line):
            # A quoted Hunk name may contain spaces.
            section, size, _, _, _, align = line.split(maxsplit=1)[1].rsplit(maxsplit=5)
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
    # objdump pads header names with spaces. Only the contents heading
    # preserves a quoted trailing space in names such as "Frantic - ".
    payloads = iter(contents.items())
    for index, (section, size, align, flags) in enumerate(sections):
        if "CONTENTS" not in flags or not size:
            continue
        key, payload = next(payloads, ("", b""))
        actual = key.split("\0", 1)[0]
        if actual.rstrip() != section or len(payload) != size:
            raise ValueError(f"Could not read {path} section {section}")
        sections[index] = (actual, size, align, flags)
    if next(payloads, None) is not None:
        raise ValueError(f"Unexpected section contents in {path}")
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


def load_image(path):
    """Read loadable hunks, ignoring symbols and debug records, normalizing relocations."""
    with path.open("rb") as stream:
        def word(width=4):
            data = stream.read(width)
            if len(data) != width:
                raise ValueError(f"Truncated Hunk in {path}")
            return int.from_bytes(data, "big")

        if word() != 1011 or word() != 0:  # HUNK_HEADER, no resident names
            raise ValueError(f"Unexpected load header in {path}")
        count = word()
        if not count or word() != 0 or word() != count - 1:
            raise ValueError(f"Unexpected Hunk table in {path}")
        sizes = [word() for _ in range(count)]  # include chip/fast flags
        image = []
        for size in sizes:
            kind, length = word(), word()
            # GenAm repeats the allocation flag in the section record.
            # Accept it only when the allocation table agrees.
            if kind >> 30 and kind >> 30 == size >> 30:
                kind &= 0x3fffffff
            if kind not in (1001, 1002, 1003) or length > (size & 0x3fffffff):
                raise ValueError(f"Unexpected section in {path}")
            payload = b"" if kind == 1003 else stream.read(4 * length)
            relocations = []
            marker = word()
            # HUNK_RELOC32, load-file HUNK_DREL32, HUNK_RELOC32SHORT.
            while marker in (1004, 1015, 1020):
                width = 4 if marker == 1004 else 2
                while (n := word(width)):
                    target = word(width)
                    for _ in range(n):
                        offset = word(width)
                        if target >= count or offset + 4 > len(payload):
                            raise ValueError(f"Invalid relocation in {path}")
                        relocations.append((offset, target))
                if stream.tell() % 4 and word(2):
                    raise ValueError(f"Unexpected relocation padding in {path}")
                marker = word()
            while marker in (1008, 1009):  # HUNK_SYMBOL or HUNK_DEBUG
                if marker == 1009:
                    stream.seek(4 * word(), 1)  # debug length in longwords
                else:
                    while (n := word()):
                        if n > 0xffffff:
                            raise ValueError(f"Invalid Hunk symbol length in {path}")
                        stream.seek(4 * n, 1)
                        word()  # symbol value
                marker = word()  # also catches truncated metadata
            if marker != 1010:  # HUNK_END
                raise ValueError(f"Unexpected Hunk record {marker} in {path}")
            relocations.sort()
            for a, b in zip(relocations, relocations[1:]):
                if a[0] + 4 > b[0]:
                    raise ValueError(f"Overlapping relocations in {path}")
            image.append((size, kind, length, payload, relocations))
        if stream.read(1):
            raise ValueError(f"Trailing Hunk records in {path}")
    return image


def startup_link(ld, folder):
    with tempfile.TemporaryDirectory() as tmp:
        target = Path(tmp) / "startup"
        subprocess.run([ld, "--unique", "-s", "-o", target, folder / "gas.o"],
                       timeout=30, check=True)
        return load_image(target) == load_image(folder / "reference.exe")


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
    p.add_argument("--startup-ld", type=Path,
                   help="compare startup load images with native PhxAss")
    args = p.parse_args()
    if args.startup_ld and args.project != "reference":
        p.error("--startup-ld requires --project reference")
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
                if args.startup_ld:
                    results[key]["load_image"] = startup_link(args.startup_ld, folder)
            elif args.startup_ld:
                raise ValueError(f"Missing startup object for {key}")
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
