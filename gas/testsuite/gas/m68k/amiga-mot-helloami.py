#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare HelloAmi release images. Runs the checkout's three Python builders."""
import argparse
from copy import copy
from pathlib import Path
import runpy
import shutil
import subprocess
import sys


def build(args):
    flat = runpy.run_path(str(Path(__file__).with_name("amiga-mot-projects.py")))["flat_binary"]
    args.out.mkdir()
    gas, ref = args.out / "gas", args.out / "reference"
    raw = ["HelloAmi.adf", "BootWB1x.adf", "Disk.info", "HelloAmi.info"]
    linked = ["HelloAmi", "Libs/icon.library", "Libs/version.library"]
    blocks = ["BBlock0x.bb"] + [f"BBlock0x.dos{i}.bb" for i in range(1, 8)]
    for dest in (gas, ref):
        for item in ["S/Startup-Sequence", "S/BootWB1x/Startup-Sequence",
                     *(n + ".asm" for n in raw + linked + blocks[:1]),
                     "HelloAmi.adf.py", "BootWB1x.adf.py", "BBlock0x.bb.py"]:
            (dest / item).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(args.checkout / item, dest / item)

    for i, name in enumerate(raw + blocks):
        # Keep outputs with identical stems (HelloAmi.adf, HelloAmi.info) apart.
        opt = copy(args)
        opt.out = args.out / str(i)
        opt.out.mkdir()
        flags, vflags = [], ["-no-fpu"]
        source = name + ".asm"
        if name in blocks:
            source = "BBlock0x.bb.asm"
            flags.append("--amiga-no-opt")
            vflags.extend(["-pic", "-no-opt"])
            for define in (f"BBLOCK0X_DOSVER={blocks.index(name)}", "BBLOCK0X_NOINFO=1"):
                flags.extend(["--defsym", define])
                vflags.append("-D" + define)
        (gas / name).write_bytes(flat(opt, gas, source, "68000", flags, vflags))

    for name in linked:
        obj = args.out / (Path(name).name + ".o")
        subprocess.run([args.assembler, "--amiga-mot", "-m68000", "-l",
                        "-o", obj, name + ".asm"], cwd=gas, check=True, timeout=30)
        subprocess.run([args.ld, "-s", "-o", name, obj], cwd=gas, check=True, timeout=30)

    # The original builders reuse preassembled files. Only the reference
    # directory gets an assembler, so missing GAS inputs cannot fall back to vasm.
    script = """
import runpy, sys
for name in ("HelloAmi", "BootWB1x"):
    mod = runpy.run_path(name + ".adf.py")
    cls = mod[name]
    cls._vasmm68k_mot = sys.argv[1]
    stamp = mod["DateStamp"]
    convert = stamp.gmtime if name == "HelloAmi" else stamp.from_gmtime
    cls.build(mdays=convert(secs=1609459200))
bb = runpy.run_path("BBlock0x.bb.py")["BBlock0x"]
bb._VASM = sys.argv[1]
for i in range(8):
    bb.build(i)
"""
    for dest in (gas, ref):
        subprocess.run([sys.executable, "-c", script,
                        args.reference if dest == ref else gas / "unused"],
                       cwd=dest, check=True, timeout=60)
    for name in raw + linked + blocks:
        result = (gas / name).read_bytes()
        if result != (ref / name).read_bytes():
            raise ValueError(f"{name} differs after packaging")
        print(name, len(result), "bytes matched after packaging")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("checkout", "assembler", "ld", "objdump", "objcopy", "reference"):
        parser.add_argument(name, type=lambda s: Path(s).resolve(strict=True))
    parser.add_argument("out", type=lambda s: Path(s).resolve())
    build(parser.parse_args())
