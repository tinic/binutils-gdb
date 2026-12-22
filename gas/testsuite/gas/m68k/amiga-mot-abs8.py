"""Check Amiga EXT_ABSREF8 at the displacement byte of an indexed JSR."""
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory


def check(assembler, linker, objcopy):
    with TemporaryDirectory() as tmp:
        d = Path(tmp)
        src, obj, exe, raw = (d / name for name in ("a.s", "a.o", "a", "a.bin"))
        for addend, value in [(0, 4), (0, -128), (0, 127), (-1, 128), (1, -129),
                              (0, -129), (0, 128), (1, 127), (0, 0x7fffffff),
                              (0, None)]:
            src.write_text(f" xref ObjInit\n jsr ObjInit{addend:+d}(a0,a1)\n rts\n")
            subprocess.run([assembler, "--amiga-mot", "-m68000", "-o", obj, src],
                           check=True)
            if value is None:
                src.write_text(" xdef ObjInit\nObjInit: rts\n")
                definition = [d / "code.o"]
                subprocess.run([assembler, "--amiga-mot", "-m68000", "-o",
                                definition[0], src], check=True)
            else:
                definition = ["--defsym", f"ObjInit={value}"]
            result = subprocess.run([linker, "-m", "amiga_bss", "-o", exe, obj,
                                     *definition],
                                    capture_output=True)
            if value is None or not -128 <= value + addend <= 127:
                if not result.returncode or b"RELOC8" not in result.stderr:
                    raise RuntimeError((addend, value, result.stderr))
                continue
            result.check_returncode()
            subprocess.run([objcopy, "-O", "binary", exe, raw], check=True)
            expected = bytes.fromhex("4eb090") + bytes([(value + addend) & 255])
            if not raw.read_bytes().startswith(expected + bytes.fromhex("4e75")):
                raise RuntimeError((addend, value, raw.read_bytes().hex()))
    print("Amiga indexed byte relocations passed")


if __name__ == "__main__":
    check(*sys.argv[1:])
