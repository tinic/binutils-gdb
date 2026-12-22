#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare GNU tools with the AMOS tree's native GenAm under VolamOS."""
import argparse
from pathlib import Path
import runpy
import shutil
import subprocess


def stage(root, work):
    """Use saved generated inputs. Leave binary data and the checkout intact."""
    work.mkdir()
    for path in root.glob("+*.s"):
        shutil.copyfile(path, work / path.name)
    shutil.copyfile(root / "compiler/+Compiler_Config.s", work / "+Compiler_Config.s")
    for folder in ("includes", "bin"):
        shutil.copytree(root / folder, work / folder)
    for name in ("+LEqu.s", "+Lib_Size.s", "+Internal_Jumps.s",
                 "+Toktab_Verif.Bin", "+ILib_Functions.s", "+ILib_Size.s"):
        saved = root / "AMOSPro Sources" / name
        if not saved.exists():
            saved = saved.with_name(name.lower())
        shutil.copyfile(saved, work / name)
    for path in work.rglob("*"):
        if path.is_file() and path.suffix.lower() in (".s", ".asm", ".i"):
            path.write_bytes(path.read_bytes().replace(b"\r\n", b"\n"))
    # The official source has UTF-8 replacement bytes in message 18.
    # Keep the raw build too, so neither assembler gets a silent repair.
    config = (work / "+Compiler_Config.s").read_bytes()
    damaged = b"<\xef\xbf\xbd 1993 Europress Software Ltd.>"
    if config.count(damaged) != 1:
        raise ValueError("unexpected compiler message 18")
    (work / "+Compiler_Config_restored.s").write_bytes(
        config.replace(damaged, b"<\xa9 1993 Europress Software Ltd.>"))
    (work / "nocase.s").write_bytes(b" opt c-\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("assembler", "linker", "volamos", "checkout", "out"):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()
    root = args.checkout.resolve(strict=True)
    out = args.out.resolve()
    if out.is_relative_to(root):
        parser.error("choose an output directory outside the checkout")
    stage(root, out)
    load = runpy.run_path(str(Path(__file__).with_name("amiga-mot-compare.py")))["load_image"]

    def run(log, *cmd):
        with (out / log).open("wb") as stream:
            subprocess.run(cmd, cwd=out, stdout=stream, stderr=subprocess.STDOUT,
                           check=True, timeout=90)

    for name in ("W", "B", "Edit", "Monitor", "Lib", "Editor_Config", "Interpreter_Config",
                 "Compiler_Config", "Compiler_Config_restored"):
        source = "+" + name + ".s"
        native = out / (name + ".native")
        exe = out / (name + ".ld")
        obj = out / (name + ".o")
        run(name + ".native.log", args.volamos.resolve(), "--no-defaults",
            "-V", "work:" + str(out), "--cwd", "work:", root / "c/genim2",
            source, "-o" + native.name, *(["-C"] if name == "W" else []))
        run(name + ".gas.log", args.assembler.resolve(), "--amiga-mot", "--amiga-genam",
            "--fatal-warnings", "-l", "-m68000", "-o", obj, *(["nocase.s"] if name == "W" else []), source)
        run(name + ".ld.log", args.linker.resolve(), "--unique", "-s", "-o", exe, obj)
        image = load(native)
        if image != load(exe):
            raise ValueError(f"{source} load image mismatch")
        expected = native.read_bytes()
        if name == "Compiler_Config_restored":
            # compiler/acdata extracts the padded code hunk for both files.
            if len(image) != 1 or image[0][4]:
                raise ValueError("expected one relocation-free configuration hunk")
            for path in ("AMOS/AMOSPro_Compiler_Config",
                         "AMOS/Tutorial/Extra_Configs/Compiler_Config.Backup"):
                if image[0][3] != (root / path).read_bytes():
                    raise ValueError(f"{source} differs from {path}")
        if name == "W":
            if expected != (root / "AMOS/APSystem/AMOS.library").read_bytes():
                raise ValueError("native build differs from bundled AMOS.library")
            # GenAm repeats HUNKF_CHIP on the second section record.
            offset = 28 + 8 + len(image[0][3]) + 4
            if expected[offset:offset+4] != bytes.fromhex("400003ea"):
                raise ValueError("expected GenAm CHIP data record")
            expected = expected[:offset] + b"\x00" + expected[offset+1:]
        if exe.read_bytes() != expected:
            raise ValueError(f"{source} unexpected file difference")
        print(source, sum(len(i[3]) for i in image), "bytes,",
              sum(len(i[4]) for i in image), "relocations matched")


if __name__ == "__main__":
    main()
