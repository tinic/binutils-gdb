#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build Starbraze 2 with GAS and check its published artifact hashes."""
import argparse
import contextlib
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("checkout", "assembler", "objcopy", "out"):
        parser.add_argument(key, type=Path)
    parser.add_argument("--case", action="append", help="key from reference/builds.json")
    args = parser.parse_args()
    root = args.checkout.resolve(strict=True)
    output = args.out.resolve()
    if output.is_relative_to(root):
        parser.error("use an output directory outside the checkout")
    assembler = args.assembler.resolve(strict=True)
    objcopy = args.objcopy.resolve(strict=True)
    references = json.loads((root / "reference/builds.json").read_text())
    output.mkdir()
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(root / "tools"))
    import build

    def read_symbols(name):
        listing = (folder / (name + ".lst")).read_text(errors="replace")
        return {key: int(value, 16) for value, key in re.findall(
            r"(?:CODE|\*ABS\*):([0-9a-fA-F]+) (\w+)$", listing, re.M)}

    def symbols(name):
        # Only source symbols are shared between independently assembled levels.
        return {key: value for key, value in read_symbols(name).items()
                if key not in ("REPTN", "CARG", "TEST_BUILD") and not key.startswith("__")}

    def assemble(unused, name):
        obj, raw, listing = (folder / (name + ext) for ext in (".o", ".bin", ".lst"))
        subprocess.run([assembler, "--amiga-mot", "--amiga-org", "--amiga-no-opt",
                        "-m68000", "-L", "-l", "-as=" + str(listing), "--defsym",
                        f"TEST_BUILD={build.TEST}", "-I", build.SRC, "-I", folder,
                        "-I", build.GEN, "-o", obj, Path(build.SRC) / (name + ".s")],
                       check=True, timeout=60)
        subprocess.run([objcopy, "-O", "binary", obj, raw], check=True, timeout=60)
        table = read_symbols(name)
        lo, hi = table["__amiga_org_start"], table["__amiga_org_end"]
        data = raw.read_bytes()
        if lo > hi or not 0 <= len(data) - hi < 4:
            raise ValueError(f"{obj} invalid origin bounds")
        raw.write_bytes(data[lo:hi])
        return data[lo:hi]

    # Reuse the project's address convergence loop, generated assets and ADF
    # packer. Replace only the assembler call and its listing parser.
    build.assemble = assemble
    build.symbols = symbols
    disks = artifacts = 0
    for case in args.case or references:
        if case not in references or not (output / case).resolve().is_relative_to(output):
            parser.error(f"invalid case {case}")
        game = root / case if case == "game" else root / case / "game"
        build.SRC = str(game / "src")
        build.STEP = None if case == "game" else json.loads((game / "step.json").read_text())
        for mode, checks in references[case].items():
            folder = output / case / mode
            folder.mkdir(parents=True)
            build.BUILD = str(folder)
            build.TEST = int(mode == "test")
            if build.STEP:
                levels = (Path(build.GEN) / "levels.i").read_text()
                levels, n = re.subn(r"^(LEVEL_COUNT\s+equ )\d+",
                                    r"\g<1>%d" % build.STEP["levels"], levels, flags=re.M)
                if n != 1:
                    raise ValueError("missing LEVEL_COUNT")
                build.write(str(folder / "levels.i"), levels)
            with (folder / "build.log").open("w") as log, contextlib.redirect_stdout(log):
                build.build_one(None)
            for name, expected in checks.items():
                path = folder / name
                if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
                    raise ValueError(f"{path} differs from published hash")
                artifacts += 1
            if "starbraze2.adf" not in checks or (folder / "starbraze2.adf").stat().st_size != 901120:
                raise ValueError(f"{folder} missing full disk comparison")
            disks += 1
            print(case, mode, len(checks), "matched", flush=True)
    print(disks, "disks,", artifacts, "hashes matched")


if __name__ == "__main__":
    main()
