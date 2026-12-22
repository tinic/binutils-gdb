"""Compare NanoMig integration programs without running any project scripts."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import subprocess
import tempfile


def cases(root):
    for make in sorted(root.glob("*/Makefile")):
        text = make.read_text(encoding="utf-8").replace("\\\n", " ")
        groups = {}
        for key, value in re.findall(r"^(P5_68K|P5_VBR|PROGS)\s*[:+]?=(.*)", text, re.M):
            if value.strip() == "$(basename $(wildcard prog_*.s))":
                words = sorted(p.stem for p in make.parent.glob("prog_*.s"))
            else:
                words = value.partition("#")[0].split()
            group = groups.setdefault(key, [])
            for item in words:
                if item.startswith("$(") and item.endswith(")"):
                    group.extend(groups[item[2:-1]])
                elif re.fullmatch(r"[\w-]+", item):
                    group.append(item)
                else:
                    raise ValueError((make, item))
        for name in dict.fromkeys(groups.get("PROGS", [])):
            vbr = name in groups.get("P5_VBR", [])
            yield (make.parent / (name + ".s"), "68010" if vbr else "68000",
                   vbr or name in groups.get("P5_68K", []))


def extract(objdump, obj):
    # Only relocation against the zero-based CODE hunk is a no-op here.
    listing = subprocess.check_output([objdump, "-hrt", obj], text=True, errors="replace")
    sections = re.findall(r"^\s*\d+\s+(\S+)\s+(\w+)\s+\w+\s+\w+\s+(\w+)\s+2\*\*", listing, re.M)
    if len(sections) != 1 or sections[0][0] != "CODE":
        raise ValueError("expected a single CODE hunk")
    for block in listing.split("RELOCATION RECORDS FOR ")[1:]:
        for row in block.splitlines()[2:]:
            if row.strip() and not re.fullmatch(r"\s*\w+\s+RELOC32\s+CODE\s*", row):
                raise ValueError("unexpected relocation " + row)
    bounds = []
    for label in ("start", "end"):
        values = re.findall(r"^(\w+)\s+g\s+.* __amiga_org_" + label + "$", listing, re.M)
        if len(values) != 1:
            raise ValueError("missing or ambiguous origin " + label)
        bounds.append(int(values[0], 16))
    lo, hi = bounds
    if not 0 <= lo <= hi <= int(sections[0][1], 16):
        raise ValueError("invalid origin range")
    with obj.open("rb") as f:
        f.seek(int(sections[0][2], 16) + lo)
        data = f.read(hi - lo)
    if len(data) != hi - lo:
        raise ValueError("truncated hunk")
    return data


def probe(args, case):
    src, cpu, fixed = case
    name = src.relative_to(args.root).as_posix()
    common = ["-m" + cpu, "-I" + (args.root / "integration/harness").as_posix()]
    gas = [args.assembler, "--amiga-mot", "--amiga-org", "-l", *common]
    ref = [args.reference, "-quiet", "-Fbin", *common]
    if fixed:
        gas.append("--amiga-no-opt")
        ref.append("-no-opt")
    else:
        gas.append("--amiga-opt-speed")
    result = {"name": name, "cpu": cpu, "fixed": fixed}
    with tempfile.TemporaryDirectory() as tmp:
        obj, raw = Path(tmp) / "out.o", Path(tmp) / "ref.bin"
        for kind, cmd, dest in (("gas", gas, obj), ("reference", ref, raw)):
            r = subprocess.run([*cmd, "-o", dest, src.name], cwd=src.parent,
                               stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            if r.returncode:
                result[kind] = r.stdout.decode(errors="replace")[:2048] or str(r.returncode)
        if obj.is_file() and raw.is_file() and "gas" not in result and "reference" not in result:
            try:
                a, b = extract(args.objdump, obj), raw.read_bytes()
                result["sizes"] = [len(a), len(b)]
                result["equal"] = a == b
                if a != b:
                    i = next((j for j, (x, y) in enumerate(zip(a, b)) if x != y),
                             min(len(a), len(b)))
                    result["difference"] = [i, a[i:i+16].hex(), b[i:i+16].hex()]
            except (ValueError, subprocess.CalledProcessError) as exc:
                result["extract"] = str(exc)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("assembler", "objdump", "reference", "root", "out"):
        parser.add_argument(key, type=lambda s: Path(s).resolve())
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--filter", default="")
    args = parser.parse_args()
    inputs = [c for c in cases(args.root / "integration")
              if args.filter in c[0].relative_to(args.root).as_posix()]
    if not inputs:
        parser.error("no matching programs")
    matches = 0
    with args.out.open("x", encoding="utf-8") as log, ThreadPoolExecutor(args.jobs) as pool:
        for result in pool.map(lambda c: probe(args, c), inputs):
            print(json.dumps(result), file=log, flush=True)
            matches += bool(result.get("equal"))
    print(f"{matches}/{len(inputs)} flat images match")
    return int(matches != len(inputs))


if __name__ == "__main__":
    raise SystemExit(main())
