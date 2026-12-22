#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run Keir Fraser's native and GNU inflate sources under VolamOS."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import runpy
import subprocess
import tempfile
import zlib


def vectors():
    raw = b"Amiga Motorola assembly. A quick test of Huffman tables, with 0123456789. " * 40
    streams = []
    for kind, level, strategy in [(0, 0, 0), (1, 6, zlib.Z_FIXED), (2, 6, 0)]:
        obj = zlib.compressobj(level, zlib.DEFLATED, -15, 8, strategy)
        stream = obj.compress(raw) + obj.flush()
        if (stream[0] >> 1) & 3 != kind:
            raise ValueError(f"zlib did not generate block type {kind}")
        streams.append(stream)
    return raw, streams


def wrapper(tables):
    raw, streams = vectors()
    entry = "inflate_fromtables" if tables else "inflate"
    code = [" movem.l d2-d7/a2-a6,-(sp)", " lea workspace_end(pc),a6"]
    if tables:
        code.append(" bsr inflate_gentables")
    for i in range(len(streams)):
        code.extend(f""" lea output(pc),a4
 move.w #{len(raw)},d1
fill{i}:
 move.b #-1,(a4)+
 dbra d1,fill{i}
 lea output(pc),a4
 lea stream{i}(pc),a5
 bsr {entry}
 moveq #{i + 1},d0
 lea output(pc),a0
 lea expected(pc),a1
 move.w #{len(raw) - 1},d1
check{i}:
 cmpm.b (a0)+,(a1)+
 bne bad
 dbra d1,check{i}
 cmp.b #-1,(a0)
 bne bad""".splitlines())
    code.extend([" moveq #42,d0", "bad:", " movem.l (sp)+,d2-d7/a2-a6", " rts"])
    for i, data in enumerate([*streams, raw]):
        code.append(f"stream{i}:" if i < len(streams) else "expected:")
        data += bytes(4 + len(data) % 2)
        for pos in range(0, len(data), 24):
            code.append(" dc.b " + ",".join(map(str, data[pos:pos + 24])))
    code.extend(["output:", f" ds.b {len(raw) + 2}", " ds.b 6000", "workspace_end:"])
    return "\n".join(code) + "\n"


def check(args, case):
    _, cpu, defines = case
    tables = "OPT_PREGENERATE_TABLES=1" in defines and "OPT_STORAGE_OFFSTACK=1" in defines
    root = args.checkout / "inflate"
    here = Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp)

        def run(*command):
            return subprocess.run(command, cwd=d, capture_output=True, timeout=20)

        def checked(*command):
            p = run(*command)
            if p.returncode:
                raise RuntimeError((defines, command, p.stdout[:400], p.stderr[:500]))
            return p.stdout

        preprocessed = checked(args.gcc, "-E", "-P", "-Os", "-m" + cpu,
                               "-msoft-float", "-D__ASSEMBLY__",
                               *("-D" + s for s in defines), root / "inflate.S")
        flags = ["--register-prefix-optional", "-l", "--bitwise-or",
                 "--base-size-default-16", "--disp-size-default-16", "--pcrel"]
        driver = wrapper(tables).encode("ascii")
        for native in (False, True):
            src = d / ("native.s" if native else "gnu.s")
            if native:
                src.write_bytes(driver + b' include "inflate.asm"\n')
                flags = ["--amiga-mot", "--amiga-spaces", "-l", "-I" + root.as_posix()]
                for item in defines:
                    flags.extend(["--defsym", item])
            else:
                src.write_bytes(driver + preprocessed)
            cmd = ["-m" + cpu, *flags, "-o", "inflate.o", src.name]
            if not native:
                checked(args.baseline, *cmd)
                obj = (d / "inflate.o").read_bytes()
                (d / "inflate.o").unlink()
            checked(args.assembler, *cmd)
            if not native and obj != (d / "inflate.o").read_bytes():
                raise ValueError(f"GNU baseline mismatch for {defines}")
            checked(args.ld, "-m", "amiga_bss", "-T", here / "amiga-mot-run.x",
                    "-o", "inflate.hunk", "inflate.o")
            p = run(args.volamos, d / "inflate.hunk")
            if p.returncode != 42:
                raise RuntimeError((defines, src.name, p.returncode, p.stderr[:500]))
    return tables


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("checkout", "gcc", "baseline", "assembler", "ld", "volamos"):
        parser.add_argument(name, type=lambda s: Path(s).resolve(strict=True))
    args = parser.parse_args()
    projects = runpy.run_path(str(Path(__file__).with_name("amiga-mot-projects.py")))
    inputs = list(projects["cases"]("inflate", args.checkout, "68000"))
    with ThreadPoolExecutor(max_workers=4) as pool:
        results = list(pool.map(lambda c: check(args, c), inputs))
    print(f"{len(results)} GNU baseline matches, {2 * len(results)} executions, "
          f"{2 * sum(results)} with pre-generated tables")
