#!/usr/bin/env python3
"""Compare Amiga ILBM directives with external raw bitmaps and palettes."""

import argparse
from pathlib import Path
import runpy
import subprocess
import tempfile


# These files have a complete corresponding .int dump. Some other dumps
# in the same archive crop the last row or carry extra palette entries.
IMAGES = (
    "Intro5-Motion-Twist-Intro/Pic320x160x4",
    "Intro6-Motion-Jump-Scroller/BackDrop320x120x4",
    "Perspektivisches-Raster/PerRaster640x128x2",
    "Plasma/RGBPlasmaPic1320x140x5",
    "Plasma/RGBPlasmaPic2320x140x5",
)
WITH_PALETTE = (
    "Intro6-Motion-Jump-Scroller/Font320x80x4",
    "Intro6-Motion-Jump-Scroller/Logo320x150x4",
    "Zoom-Scroller/Motion2.320x57x5",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assembler", type=Path)
    parser.add_argument("objdump", type=Path)
    parser.add_argument("checkout", type=Path)
    args = parser.parse_args()
    inspect = runpy.run_path(Path(__file__).with_name("amiga-mot-compare.py"))["inspect"]
    root = (args.checkout / "Sources").resolve(strict=True)
    total = 0
    with tempfile.TemporaryDirectory() as tmp:
        source, obj = Path(tmp) / "image.s", Path(tmp) / "image.o"
        for name in IMAGES + WITH_PALETTE:
            image = root / (name + ".iff")
            expected = (root / (name + ".int")).read_bytes()
            text = f' inciff "{image.as_posix()}"\n'
            if name in WITH_PALETTE:
                text += f' inciffp "{image.as_posix()}"\n'
            source.write_text(text, encoding="utf-8")
            subprocess.run([args.assembler, "--amiga-mot", "-l", "-m68000",
                            "-o", obj, source], check=True)
            _, _, relocs, sections = inspect(args.objdump, obj)
            if relocs or list(sections.values()) != [expected]:
                raise ValueError(f"{name} did not reproduce the complete .int file")
            print(f"{name} matched {len(expected)} bytes")
            total += len(expected)
    print(f"{len(IMAGES) + len(WITH_PALETTE)} files matched {total} bytes")


if __name__ == "__main__":
    main()
