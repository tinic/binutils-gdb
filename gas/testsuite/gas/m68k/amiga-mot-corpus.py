#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Measure assembly of unmodified Breathless sources, without invoking make."""
import argparse
import json
from pathlib import Path
import subprocess
import sys


# Sorgenti/Makefile at 668521bd038312dd870250d3371c88d4484ca1b1.
COMMON = """sincos Animations Presentation TMapMain Map c2p1x1_8_c5_bm_040
            c2p2x1_8_c5_bm c2p2x2_8_c5_bm Interrupt movement Text Scores
            devices Loader FileAccess Terminal Audio Player/Music Last c2pnew""".split()
VARIANT = ["TMap", "DrawScreen", "3d", "Objects"]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("assembler", type=Path)
    p.add_argument("sorgenti", type=Path)
    p.add_argument("ndk", type=Path)
    p.add_argument("out", type=Path)
    p.add_argument("--mode", choices=["mot", "mri", "default"], default="mot")
    args = p.parse_args()
    assembler = args.assembler.resolve(strict=True)
    src = args.sorgenti.resolve(strict=True)
    ndk = args.ndk.resolve(strict=True)
    out = args.out.resolve()
    out.mkdir()
    flags = {"mot": ["--amiga-mot"], "mri": ["-M"], "default": []}
    results = {}
    for variant, cpu, files in [("030", "68030", VARIANT + COMMON),
                                ("060", "68060", VARIANT),
                                ("lc060", "68060", VARIANT)]:
        for name in files:
            key = variant + "-" + name.replace("/", "-")
            obj = out / (key + ".o")
            cmd = [assembler, *flags[args.mode], "--register-prefix-optional",
                   "-m" + cpu, "-I", ndk, "--defsym", "CHEATS=1",
                   "--defsym", "DEVMODE=1"]
            if variant == "060":
                cmd += ["-m68881", "--defsym", "USEFPU=1"]
            cmd += ["-o", obj, name + ".asm"]
            if "/" in name:
                cmd[1:1] = ["-I", (src / name).parent]
            with (out / (key + ".log")).open("wb") as log:
                try:
                    status = subprocess.run(cmd, cwd=src, stdout=log,
                                            stderr=subprocess.STDOUT, timeout=5).returncode
                except subprocess.TimeoutExpired:
                    status = "timeout"
            ok = status == 0 and obj.is_file() and obj.stat().st_size > 0
            results[key] = dict(assembled=ok, status=status)
            if ok:
                print("assembled", key)
    (out / "summary.json").write_text(json.dumps(results, indent=2))
    passed = sum(r["assembled"] for r in results.values())
    print(f"{passed}/{len(results)} assembled. Object equivalence is a separate check.")
    return int(passed != len(results))


if __name__ == "__main__":
    sys.exit(main())
