#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build dverite/assemble-amiga and optionally run its CLI in VolamOS."""
import argparse
from pathlib import Path
import re
import runpy
import subprocess


MODULES = ("asm doea68k fpu68k eval68k evone68k patch68k amigfile "
           "tree68k perror amg_ienv sprintf amgflush").split()
inspect = runpy.run_path(str(Path(__file__).with_name("amiga-mot-compare.py")))["inspect"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("assembler", "ld", "objdump", "root", "out"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--volamos", type=Path, help="also run a copy without input.device calls")
    args = parser.parse_args()
    root, out = args.root.resolve(), args.out.resolve()
    if out.is_relative_to(root):
        parser.error("use a new output directory outside the checkout")
    out.mkdir(parents=True)
    script = out / "sections.ld"
    script.write_text("SECTIONS { .text : { *(TEXT CODE) } .data : { *(DATA) } "
                      ".bss : { *(BSS) } }\n")

    def assemble(src):
        obj = out / (src.stem + ".o")
        with obj.with_suffix(".log").open("wb") as log:
            subprocess.run([args.assembler.resolve(), "--amiga-mot", "--amiga-opt-speed",
                            "-l", "-m68000", "-o", obj, src], cwd=root, timeout=30,
                           stdout=log, stderr=subprocess.STDOUT, check=True)
        return obj

    def link(name, objects):
        exe = out / name
        subprocess.run([args.ld.resolve(), "-T", script, "-s", "-o", exe, *objects],
                       timeout=30, check=True)
        return exe

    objects = {name: assemble(root / (name + ".s")) for name in MODULES}
    historical = {name: root / "obj" / obj.name for name, obj in objects.items()}
    for name, obj in objects.items():
        a, b = [inspect(str(args.objdump.resolve()), path) for path in (obj, historical[name])]
        if set(a[1]) != set(b[1]):
            raise ValueError(f"{name} export names differ")
    for name, group in (("assemble", objects), ("historical", historical)):
        exe = link(name, group.values())
        print(name, exe.stat().st_size, "bytes")
    print(len(objects), "modules matched historical export names")
    if not args.volamos:
        return

    # The unmodified program issues DoIO even when input.device fails to
    # open. Keep both original links intact and replace just this module.
    source = out / "noinput.s"
    data = (root / "amigfile.s").read_bytes()
    for handler in (b"InitHandler", b"RemHandler"):
        data, count = re.subn(rb"(?im)^[ \t]*bsr[ \t]+" + handler + rb"\b", b" nop", data)
        if count != 1:
            raise ValueError(f"unexpected call count for {handler!r}")
    source.write_bytes(data)
    exe = link("noinput", [assemble(source) if n == "amigfile" else obj
                           for n, obj in objects.items()])
    guest = [args.volamos.resolve(), "--cpu", "68030", "--no-defaults",
             "-V", f"work:{out}", "--cwd", "work:"]
    (out / "tiny.s").write_bytes(b' section TEXT\n moveq #42,d0\n rts\n asciiz ".o"\n asciiz ""\n end\n')
    subprocess.run([*guest, exe, "tiny.s"], check=True, timeout=15)
    tiny = out / "tiny"
    payload = inspect(str(args.objdump.resolve()), tiny)[3]
    if list(payload.values()) != [bytes.fromhex("702a4e75 2e6f0000")]:
        raise ValueError("unexpected program bytes")
    if subprocess.run([*guest, tiny], timeout=15).returncode != 42:
        raise ValueError("assembled program did not return 42")
    print("VolamOS program bytes matched and returned 42")


if __name__ == "__main__":
    main()
