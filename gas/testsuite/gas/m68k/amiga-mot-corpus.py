#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Measure assembly of unmodified Breathless sources, without invoking make."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys


# Sorgenti/Makefile at 668521bd038312dd870250d3371c88d4484ca1b1.
COMMON = """sincos Animations Presentation TMapMain Map c2p1x1_8_c5_bm_040
            c2p2x1_8_c5_bm c2p2x2_8_c5_bm Interrupt movement Text Scores
            devices Loader FileAccess Terminal Audio Player/Music Last c2pnew""".split()
VARIANT = ["TMap", "DrawScreen", "3d", "Objects"]


def link_suite(ld, out):
    """Use the same test-only Hunk layout as the standalone runtime test."""
    script = out / "corpus.x"
    shutil.copyfile(Path(__file__).with_name("amiga-mot-run.x"), script)
    results = {}
    for variant in ("030", "060", "lc060"):
        objects = [out / (variant + "-" + name + ".o") for name in VARIANT]
        objects += [out / ("030-" + name.replace("/", "-") + ".o")
                    for name in COMMON]
        for kind, flags in (("partial", ["-r"]),
                            ("full", ["-m", "amiga_bss", "-T", script])):
            key = kind + "-" + variant
            target = out / key
            cmd = [ld, *flags, "-Map", out / (key + ".map"), "-o", target,
                   *objects]
            with (out / (key + ".log")).open("wb") as log:
                status = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT,
                                        timeout=30).returncode
            ok = status == 0 and target.is_file() and target.stat().st_size > 0
            stable = None
            if ok and kind == "full":
                first = target.read_bytes()
                with (out / (key + ".log")).open("ab") as log:
                    repeat = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT,
                                            timeout=30)
                stable = repeat.returncode == 0 and first == target.read_bytes()
                ok = ok and stable
            results[key] = dict(linked=ok, status=status, repeatable=stable)
            print(key, "linked" if ok else "failed", "repeatable" if stable else "")
    (out / "links.json").write_text(json.dumps(results, indent=2))
    return all(r["linked"] for r in results.values())


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("assembler", type=Path)
    p.add_argument("sorgenti", type=Path)
    p.add_argument("ndk", type=Path)
    p.add_argument("out", type=Path)
    p.add_argument("--mode", choices=["mot", "mri", "default"], default="mot")
    p.add_argument("--ld", type=Path, help="also test GNU Amiga ld on all variants")
    args = p.parse_args()
    assembler = args.assembler.resolve(strict=True)
    src = args.sorgenti.resolve(strict=True)
    ndk = args.ndk.resolve(strict=True)
    out = args.out.resolve()
    out.mkdir()
    flags = {"mot": ["--amiga-mot", "--amiga-sdreg=5", "--amiga-phx-opt", "-l"],
             "mri": ["-M"], "default": []}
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
    if passed != len(results):
        return 1
    if args.ld:
        return int(not link_suite(args.ld.resolve(strict=True), out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
