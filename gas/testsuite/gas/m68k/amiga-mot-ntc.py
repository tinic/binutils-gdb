#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare NTC Amiga flat binaries and boot discs with vasm -coalesced."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import shlex
import subprocess


def run(*cmd):
    p = subprocess.run(cmd, cwd=root, capture_output=True, timeout=90)
    if p.returncode:
        raise RuntimeError((cmd, p.returncode, p.stdout[-500:], p.stderr[-1200:]))
    return p.stdout


def packed(folder):
    obj = folder / "gas.o"
    listing = run(args.objdump, "-tr", obj).decode().replace("\r\n", "\n")
    for block in listing.split("RELOCATION RECORDS")[1:]:
        if not re.fullmatch(r"FOR \[CODE\]:\s+OFFSET\s+TYPE\s+VALUE"
                            r"(?:\s+[0-9a-fA-F]+\s+RELOC32\s+CODE)*", block.strip()):
            raise ValueError(f"unexpected relocation in {obj}")

    def symbol(name):
        return int(re.search(r"^([a-fA-F0-9]+)\s+\w\s+CODE\s+.* " + name + "$",
                             listing, re.MULTILINE)[1], 16)

    raw = folder / "memory.bin"
    run(args.objcopy, "-O", "binary", obj, raw)
    image = raw.read_bytes()
    # -coalesced emits the three ORG regions in address order, without
    # the hole between the initial RAM contents and the program.
    ram, end = symbol("ntc_ramend"), symbol("ntc_romend")
    if not (symbol("ntc_ram") == 1024 <= ram <= 65536 < end == symbol("__amiga_org_end")
            and 0 <= len(image) - end < 4 and not any(image[ram:65536])):
        raise ValueError(f"unexpected NTC layout in {obj}")
    return image[:ram] + image[65536:end]


def build(case):
    name, files, log = case
    folder = args.out / ("log" if log else "release") / name
    folder.mkdir(parents=True)
    flags = ["--log"] if log else []
    if name == "classes":
        # Reproduce the three deterministic files in amigaregress.sh.
        for label, data in (("HELLO.TXT", b"Hello, disc!"),
                            ("BIG", bytes((7*i + 13*(i >> 8)) & 255 for i in range(60000))),
                            ("TWO", bytes((3*i + 5) & 255 for i in range(20000)))):
            payload = folder / label
            payload.write_bytes(data)
            flags.append(f"--file={label}={payload}" + ("@2" if label == "TWO" else ""))
    run(args.node, root / "amigabuild.js", *files, *flags,
        "--out=" + str(folder / "ref.adf"), "--vasm=" + str(args.vasm))
    src = folder / "ref.s"
    defines = ["--defsym", "NTC_AMILOG=1"] if log else []
    run(args.assembler, "--amiga-mot", "--amiga-spaces", "--amiga-org",
        "--amiga-opt-speed", "-l", "-m68000", *defines, "-o", folder / "gas.o", src)
    data = packed(folder)
    (folder / "gas.bin").write_bytes(data)
    if data != (folder / "ref.bin").read_bytes():
        raise ValueError(f"packed program differs in {folder}")
    run(args.node, staged, *files, *flags, "--out=" + str(folder / "gas.adf"))
    if src.read_bytes() != (folder / "gas.s").read_bytes():
        raise ValueError(f"compiler output changed in {folder}")
    discs = ["", "_2"] if name == "classes" else [""]
    for suffix in discs:
        disc = (folder / f"gas{suffix}.adf").read_bytes()
        if len(disc) != 901120 or disc != (folder / f"ref{suffix}.adf").read_bytes():
            raise ValueError(f"disc {suffix} differs in {folder}")
    return len(data), len(discs)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("checkout", "assembler", "vasm", "objdump", "objcopy"):
        parser.add_argument(key, type=lambda s: Path(s).resolve(strict=True))
    parser.add_argument("out", type=lambda s: Path(s).resolve())
    parser.add_argument("--node", default="node")
    args = parser.parse_args()
    root = args.checkout / "test"
    args.out.mkdir()
    # Use the same disc builder with the preassembled gas.bin. Leave
    # both the external checkout and the generated assembly untouched.
    builder = (root / "amigabuild.js").read_text(encoding="utf-8")
    staged = args.out / "disc.js"
    for old, new in (("path.join(__dirname, 'cli.js')", "path.resolve('cli.js')"),
                     ("objR = cp.spawnSync(strVasm, arrCmd, { encoding: 'utf8' });",
                      "objR = {status: 0};")):
        if builder.count(old) != 1:
            raise ValueError("unrecognized amigabuild.js")
        builder = builder.replace(old, new)
    staged.write_text(builder, encoding="utf-8")
    cases = []
    for line in (root / "amigaregress.sh").read_text(encoding="utf-8").splitlines():
        if line.startswith("run "):
            _, name, _, _, *files = shlex.split(line.replace("$P/", "../src/bas/"))
            if not re.fullmatch(r"\w+", name):
                raise ValueError(name)
            cases.append((name, files))
    if len(cases) != 15:
        raise ValueError("unexpected amigaregress.sh case list")
    cases.append(("classes", ["amiga/Classes.bas"]))
    with ThreadPoolExecutor(max_workers=3) as pool:
        results = list(pool.map(build, [(n, f, log) for n, f in cases for log in (True, False)]))
    print(len(results), "programs,", sum(n for n, _ in results), "bytes,",
          sum(d for _, d in results), "ADF images matched")
