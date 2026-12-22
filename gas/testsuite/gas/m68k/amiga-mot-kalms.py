#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run the bundled Kalms C tests against objects made by the kalms profile."""
import argparse
from collections import Counter
from pathlib import Path
import re
import subprocess


def sources(folder, kind):
    text = (folder / "CMakeLists.txt").read_text()
    return re.search(r"set\(" + kind + r"_SOURCES\s+([^)]*)\)", text)[1].split()


def build(args, group, kind):
    folder = args.root / ("normal" if group == "two" else group)
    obj = args.corpus / "68020" / folder.name
    exe = args.corpus / f"{group}-{kind}.hunk"
    flags = []
    if group == "two":
        # The shipped two-plane test calls the four-plane converter.
        # Retain that test in normal and separately exercise its intended
        # target with the same register ABI, input and expected bytes.
        tests = ["normal_test.c", "c2p1x1_2_c5_gen_test.c"]
        routines = ["c2p1x1_2_c5_gen.s"]
        flags = ["-Dc2p1x1_4_c5_gen=c2p1x1_2_c5_gen",
                 "-Dc2p1x1_4_c5_gen_init=c2p1x1_2_c5_gen_init"]
    else:
        tests = [name for name in sources(folder, "C") if name.endswith(".c")]
        routines = sources(folder, "ASM")
    objects = [obj / name / (kind + ".o") for name in routines]
    objects.append(obj.parent / "testhelpers/testdata.s" / (kind + ".o"))
    subprocess.run([args.gcc, "-m68020", "-O2", "-noixemul", *flags,
                    "-I" + str(args.root / "testhelpers"),
                    *(folder / name for name in tests), *objects, "-o", exe],
                   cwd=args.corpus, check=True, timeout=120)
    return exe


def test(args, exe, expected):
    cmd = [args.volamos, "--cpu", args.cpu, "--stack", "128K", "--ram", "16M"]
    if args.cpu in ("68040", "68060"):
        cmd.append("--fpsp")
    cmd.append(exe)
    names = subprocess.check_output([*cmd, "--list-tests"], cwd=args.corpus,
                                    timeout=30, text=True).splitlines()
    if len(names) != expected:
        raise ValueError(f"{exe} listed {len(names)} tests, expected {expected}")
    blocked = []
    for name, count in Counter(names).items():
        p = subprocess.run([*cmd, "--filter=" + name], cwd=args.corpus,
                           timeout=30, capture_output=True, text=True)
        if (p.returncode == 98 and "graphics.library/QBlit (-276) is not implemented" in p.stderr
                and re.fullmatch(r"normal\.c2p(?:2x1_[68]_c4b1_gen|1x1_[568]_c3b1_030)", name)):
            blocked.append(name)
        elif p.returncode or "[  PASSED  ]" not in p.stdout or p.stdout.count("[       OK ]") != count:
            raise RuntimeError((exe, name, p.returncode, p.stdout[-500:], p.stderr[-500:]))
    print(exe.name, expected - len(blocked), "passed, QBlit unavailable for", blocked)
    return blocked


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("checkout", "corpus", "gcc", "volamos"):
        parser.add_argument(name, type=lambda s: Path(s).resolve(strict=True))
    parser.add_argument("--cpu", default="68030")
    parser.add_argument("--reference", action="store_true")
    args = parser.parse_args()
    args.root = args.checkout / "player/vendor/kalms-c2p"
    for group, expected in (("normal", 23), ("bitmap", 16), ("special", 1), ("two", 1)):
        blocked = test(args, build(args, group, "gas"), expected)
        if args.reference and test(args, build(args, group, "reference"), expected) != blocked:
            raise ValueError(f"{group} execution coverage differs")
