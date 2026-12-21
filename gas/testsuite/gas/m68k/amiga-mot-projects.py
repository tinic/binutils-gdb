#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Probe external Amiga assembly and header trees without changing sources."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess


def cases(project, root, cpu):
    if project == "luett":
        # Eight distinct object inputs (8l and 8d are shared) and two libraries.
        for stem in ("luett", "luette"):
            for suffix in ("", "n", "8f", "8p"):
                yield f"src/{stem}{suffix}.asm", "68000", []
        for name in ("luett8l", "luett8d"):
            yield f"src/{name}.asm", "68000", []
        return
    for path in sorted(root.rglob("*")):
        if not path.is_file() or ".git" in path.parts:
            continue
        name = path.relative_to(root).as_posix()
        if project == "devpac":
            if path.suffix.lower() == ".i":
                yield name, "68030", []
        elif path.suffix.lower() in (".s", ".asm"):
            if project == "sample":
                yield name, cpu, []
            elif project == "adoom":
                if path.stem in ("c2p_020", "c2p_040"):
                    for depth in (6, 8):
                        yield name, "68030", [f"depth={depth}"]
                else:
                    yield name, "68030", []
            else:
                yield name, "68020", []
                if name.startswith("amigaasm/"):
                    yield name, "68060", ["version060=1"]


def probe(args, root, case):
    name, cpu, defines = case
    key = "/".join([cpu, *defines, name])
    folder = args.out / key
    folder.mkdir(parents=True)
    includes = [root, (root / name).parent]
    if args.project == "doomattack":
        includes.append(root / "plugins/Include")
    elif args.project == "luett":
        includes = [root / "include", root / "src"]
    if args.project == "devpac":
        source = folder / "probe.s"
        if any(c in name for c in '"\r\n'):
            raise ValueError(name)
        source.write_text(f' include "{name}"\n section .text,code\n nop\n')
    else:
        source = root / name
        includes.append(args.ndk)
    result = {}
    kinds = ["gas", "reference"]
    if args.project == "devpac" and args.reference:
        kinds.append("devpac")
    for kind in kinds:
        obj = folder / (kind + ".o")
        if kind == "gas":
            cmd = [args.assembler, "--amiga-mot", "-l", "-m" + cpu]
            if args.project in ("adoom", "doomattack"):
                cmd.append("--amiga-phx-branches")
            if args.project == "doomattack":
                cmd.append("--amiga-spaces")
            if args.phx_opt:
                cmd.append("--amiga-phx-opt")
            for item in defines:
                cmd.extend(["--defsym", item])
        elif not args.reference:
            continue
        else:
            cmd = [args.reference, "-quiet", "-Fhunk"]
            if kind == "devpac":
                cmd.append("-devpac")
            elif args.project == "luett":
                cmd.extend(["-wfail", "-x", "-kick1hunks"])
            elif args.project != "sample":
                cmd.append("-phxass")
            if args.project in ("adoom", "doomattack"):
                cmd.extend(["-nosym", "-ldots"])
            if args.project == "doomattack":
                cmd.extend(["-warncomm", "-spaces"])
            elif args.project == "adoom":
                cmd.append("-linedebug")
            cmd.append("-m68020up" if args.project == "doomattack" and cpu == "68020"
                       else "-m" + cpu)
            cmd.extend("-D" + item for item in defines)
        cmd.extend("-I" + str(p) for p in includes)
        cmd.extend(["-o", obj, source])
        with (folder / (kind + ".log")).open("wb") as log:
            try:
                status = subprocess.run(cmd, cwd=root, timeout=10,
                                        stdout=log, stderr=subprocess.STDOUT).returncode
            except subprocess.TimeoutExpired:
                status = "timeout"
        result[kind] = dict(status=status, ok=status == 0 and obj.is_file()
                            and obj.stat().st_size > 0)
    return key, result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("project", choices=["devpac", "adoom", "doomattack", "sample", "luett"])
    p.add_argument("--sample-cpu", default="68000")
    p.add_argument("--phx-opt", action="store_true",
                   help="enable optional instruction rewrites, including CCR changes")
    p.add_argument("assembler", type=Path)
    p.add_argument("checkout", type=Path)
    p.add_argument("out", type=Path)
    p.add_argument("--reference", type=Path, help="optional local vasmm68k_mot")
    p.add_argument("--ndk", type=Path)
    args = p.parse_args()
    if args.project != "devpac" and not args.ndk:
        p.error("--ndk is required for application probes")
    for key in ("assembler", "reference", "ndk"):
        path = getattr(args, key)
        if path:
            setattr(args, key, path.resolve(strict=True))
    subdir = {"adoom": "adoom_src", "doomattack": "gnudoom", "devpac": "Include",
              "sample": ".", "luett": "."}
    root = (args.checkout / subdir[args.project]).resolve(strict=True)
    args.out = args.out.resolve()
    args.out.mkdir()
    with ThreadPoolExecutor(max_workers=4) as pool:
        inputs = cases(args.project, root, args.sample_cpu)
        results = dict(pool.map(lambda c: probe(args, root, c), inputs))
    if not results:
        raise ValueError("no inputs found")
    (args.out / "summary.json").write_text(json.dumps(results, indent=2))
    counts = Counter(tuple(k for k, v in r.items() if v["ok"]) for r in results.values())
    print(args.project, len(results), dict(counts))
    return int(any(not r["gas"]["ok"] for r in results.values()))


if __name__ == "__main__":
    raise SystemExit(main())
