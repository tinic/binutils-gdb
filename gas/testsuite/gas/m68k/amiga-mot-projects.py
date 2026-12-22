#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Probe external Amiga assembly and header trees without changing sources."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import shutil
import subprocess


def mixer_cases(root):
    # Mirror the object rules. Files normally copied by make are staged
    # under OUT so each example sees its own configuration headers.
    for name, flag in [
            ("Converter/converter", "CONVERTER"), ("Mixer/mixer", "MIXER"),
            ("Plugins/plugins", "PLUGINS"), ("Examples/GFX/font", "FONT"),
            ("Examples/GFX/blitter", "BLITTER"),
            ("Examples/GFX/copperlists", "COPPERLIST"),
            ("Examples/Support/support", "SUPPORT"),
            ("Examples/Data/tiles", "TILES"), ("Examples/Data/samples", "SAMPLES"),
            ("Examples/Data/module", "MOD"), ("Examples/PTPlayer/ptplayer", ""),
            ("Examples/LSP/LightSpeedPlayer", ""),
            ("Examples/LSP/LightSpeedPlayer_cia", "")]:
        yield name + ".asm", "68000", ["BUILD_" + flag + "=1"] if flag else []
    yield "Examples/Startup/PhotonsMiniWrapper.asm", "68010", []
    for directory, suffix in [
            ("SingleMixer", "SM"), ("SingleMixerHQ", "SM"),
            ("MultiMixer", "MM"), ("MultiPairedMixer", "MP"),
            ("MinimalMixer", ""), ("ExternalIRQ", ""), ("Callback", "CB"),
            ("Plugin", "PL"), ("CMixer", ""), ("OSLegal", "")]:
        base = "Examples/" + directory + "Source/"
        for path in sorted((root / base).glob("*.asm")):
            yield base + path.name, "68000", ["BUILD_DBUFFERS=1"] if suffix else []
        yield base + "Mixer/mixer.asm", "68000", ["BUILD_MIXER=1"]
        if suffix:
            yield base + "Support/strings.asm", "68000", ["BUILD_STRINGS_" + suffix + "=1"]
        if (root / base / "Plugins").is_dir():
            yield base + "Plugins/plugins.asm", "68000", ["BUILD_PLUGINS=1"]
    base = "Tools/PerformanceTestSource/"
    common = ["BUILD_MIXER_POSTFIX=1", "BUILD_MIXER_WRAPPER=1"]
    yield base + "PerformanceTest.asm", "68000", ["BUILD_DBUFFERS=1", common[1]]
    yield base + "Mixer/mixer_wrapper.asm", "68000", ["BUILD_MIXER=1", *common]
    yield base + "Plugins/plugins_wrapper.asm", "68000", [
        "BUILD_PLUGINS=1", *common, "BUILD_PLUGINS_WRAPPER=1"]
    yield base + "Support/strings.asm", "68000", ["BUILD_STRINGS_PMIX=1"]


def mixer_paths(root, ndk, source, folder):
    examples = root / "Examples"
    paths = [root, ndk, examples / "GFX", examples / "Data", root / "Converter",
             examples / "PTPlayer"]
    parts = source.relative_to(root).parts
    if parts[1].endswith("Source"):
        base = root.joinpath(*parts[:2])
        for sub in ("Mixer", "Plugins"):
            if not (base / sub).is_dir():
                continue
            dest = folder / sub
            dest.mkdir()
            for ext in (".asm", ".i"):
                filename = sub.lower() + ext
                shutil.copyfile(root / sub / filename, dest / filename)
                if source == base / sub / filename:
                    source = dest / filename
            for header in (base / sub).glob("*.i"):
                shutil.copyfile(header, dest / header.name)
            paths.append(dest)
        paths.append(base / "Support")
    elif parts[1] != "Startup":
        paths.append(root / "Mixer")
    paths.extend([examples / "Support", source.parent])
    return source, paths


def cases(project, root, cpu):
    if project == "mixer":
        yield from mixer_cases(root)
        return
    if project == "agaos":
        # Native src/Makefile inputs. Exclude the top-level .S file.
        for path in sorted((root / "src").glob("*/*.s")):
            yield path.relative_to(root).as_posix(), "68020", []
        return
    if project == "parcade":
        yield "IntroWrapper_1.2.s", "68000", []
        return
    if project == "xsysinfo":
        for name in ("cpu.S", "berr_trap.S"):
            yield "src/" + name, "68020", []
        return
    if project == "identify":
        # ID_EndCode.o is shared by the library variants. Skip the PPC
        # subdirectory, which uses a different assembler and object set.
        for group in ("identify", "expname", "rexxidentify", "tools"):
            for path in sorted((root / "src" / group).glob("*.s")):
                name = path.relative_to(root).as_posix()
                if group == "identify":
                    yield name, "68020", ["_MAKE_68020=1"]
                    if path.stem == "ID_EndCode":
                        continue
                yield name, "68000", []
        return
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


def native_agaos(args, root, source, folder):
    """Run the project's native .s.o rule, with guest writes confined to OUT."""
    cmd = [args.volamos, "--cpu", "68030", "--no-defaults",
           "-V", f"work:{root}", "--read-only", "work",
           "-V", f"out:{folder}", "--cwd", "work:src"]
    paths = []
    for i, path in enumerate([args.ndk, *args.extra_include]):
        volume = f"inc{i}"
        paths.append(volume + ":")
        cmd.extend(["-V", f"{volume}:{path}", "--read-only", volume])
    return cmd + ["-a", "include:" + "+".join(paths), args.reference,
                  "FROM", source.relative_to(root / "src").as_posix(),
                  "TO", "out:reference.o", "OPT", "!", "NOEXE", "DL", "DS", "I", "/"]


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
    elif args.project == "identify":
        includes = [root / "include", root / "reference", args.ndk]
        includes.extend(args.extra_include)
        includes.append(args.locale or root / "build/locale")
    elif args.project == "xsysinfo":
        includes = [args.ndk]
    if args.project == "devpac":
        source = folder / "probe.s"
        if any(c in name for c in '"\r\n'):
            raise ValueError(name)
        source.write_text(f' include "{name}"\n section .text,code\n nop\n')
    else:
        source = root / name
        if args.ndk not in includes:
            includes.append(args.ndk)
        if args.project == "agaos":
            includes.extend(args.extra_include)
    if args.project == "mixer":
        source, includes = mixer_paths(root, args.ndk, source, folder)
    result = {}
    kinds = ["gas", "reference"]
    if args.project == "devpac" and args.reference:
        kinds.append("devpac")
    for kind in kinds:
        obj = folder / (kind + ".o")
        if kind == "gas":
            cmd = [args.assembler, "--amiga-mot", "-l", "-m" + cpu]
            if args.project == "mixer":
                cmd.append("--amiga-kick1-hunks")
                if cpu == "68010":
                    cmd.append("--amiga-no-opt")
            if (args.project in ("parcade", "devpac")
                    and not args.phx_opt and not args.opt_speed):
                cmd.append("--amiga-no-opt")
            if args.project in ("identify", "xsysinfo"):
                cmd.extend(["--amiga-esc", "--amiga-small-code", "--amiga-opt-speed"])
            elif args.opt_speed or (args.project == "mixer" and cpu != "68010"):
                cmd.append("--amiga-opt-speed")
            if args.project == "identify":
                # vasm also searches the source file's directory.
                cmd.append("-I" + str(source.parent))
            if args.project in ("adoom", "doomattack"):
                cmd.append("--amiga-phx-branches")
            if args.project == "doomattack":
                cmd.append("--amiga-spaces")
            if args.volamos:
                cmd.append("--amiga-phxass")
            elif args.phx_opt:
                cmd.append("--amiga-phx-opt")
            for item in defines:
                cmd.extend(["--defsym", item])
        elif not args.reference:
            continue
        else:
            cmd = [args.reference, "-quiet", "-Fhunk"]
            if kind == "devpac" or args.project == "parcade":
                cmd.append("-devpac")
            elif args.project == "mixer":
                cmd.extend(["-nowarn=62", "-kick1hunks", "-allmp"])
                if cpu == "68010":
                    cmd.append("-no-opt")
            elif args.project == "luett":
                cmd.extend(["-wfail", "-x", "-kick1hunks"])
            elif args.project in ("xsysinfo", "identify"):
                cmd.extend(["-esc", "-sc"])
            elif args.project != "sample":
                cmd.append("-phxass")
            if args.project in ("adoom", "doomattack"):
                cmd.extend(["-nosym", "-ldots"])
            if args.project == "doomattack":
                cmd.extend(["-warncomm", "-spaces"])
            elif args.project == "adoom":
                cmd.append("-linedebug")
            if args.project != "identify":
                up = args.project in ("doomattack", "xsysinfo") and cpu == "68020"
                cmd.append("-m68020up" if up else "-m" + cpu)
            cmd.extend("-D" + item for item in defines)
        if kind == "reference" and args.volamos:
            cmd = native_agaos(args, root, source, folder)
        else:
            cmd.extend("-I" + p.as_posix() for p in includes)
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
    subdir = {"adoom": "adoom_src", "doomattack": "gnudoom", "devpac": "Include",
              "sample": ".", "luett": ".", "identify": ".", "xsysinfo": ".",
              "parcade": "Source", "agaos": ".", "mixer": "."}
    p.add_argument("project", choices=subdir)
    p.add_argument("--sample-cpu", default="68000")
    p.add_argument("--opt-speed", action="store_true",
                   help="enable MOVEQ/ADD constant synthesis (changes flags)")
    p.add_argument("--phx-opt", action="store_true",
                   help="enable optional instruction rewrites, including CCR changes")
    p.add_argument("assembler", type=Path)
    p.add_argument("checkout", type=Path)
    p.add_argument("out", type=Path)
    p.add_argument("--reference", type=Path,
                   help="local vasmm68k_mot, or native PhxAss with --volamos")
    p.add_argument("--volamos", type=Path, help="run agaos reference via VolamOS")
    p.add_argument("--ndk", type=Path)
    p.add_argument("--extra-include", type=Path, action="append", default=[],
                   help="additional identify or agaos include root (repeatable)")
    p.add_argument("--locale", type=Path, help="identify FlexCat output directory")
    args = p.parse_args()
    if args.volamos and (args.project != "agaos" or not args.reference):
        p.error("--volamos requires agaos and --reference pointing at native PhxAss")
    if args.project != "devpac" and not args.ndk:
        p.error("--ndk is required for application probes")
    args.extra_include = [p.resolve(strict=True) for p in args.extra_include]
    for key in ("assembler", "reference", "ndk", "locale", "volamos"):
        path = getattr(args, key)
        if path:
            setattr(args, key, path.resolve(strict=True))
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
