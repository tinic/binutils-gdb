#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Probe external Amiga assembly and header trees without changing sources."""
import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import runpy
import shutil
import struct
import subprocess


PLAIN_HUNK = {"aoc23": ".", "loop-players": ".", "visitor": ".", "i2clib": "src", "cfd": "src"}
ADOOM_PHX = ("adoom-phx", "adoom-phx-xref")
SHAPE = ("shapeshifter", "shapeshifter-compat")
SHAPE_FIXED = ("src/MacEmulSERD.asm", "src/MacEmulVideo.asm")


def stage_shape(args, root):
    sdk, generated = args.extra_include
    # Follow asm.sh, keeping the SDK and original sources intact.
    header = args.out / "libraries/cybergraphics.i"
    header.parent.mkdir()
    data = (sdk / "cybergraphx/cybergraphics.i").read_bytes()
    data = re.sub(rb"0x([0-9a-fA-F]+)", rb"$\1", data)
    if args.project == "shapeshifter-compat":
        data, count = re.subn(rb"(?m)^(CYBRMREQ_\w+\s+EQU\s+\(CYBRMREQ_TB\+\d+)(?![\d)])",
                              rb"\1)", data)
        if count not in (0, 4):
            raise ValueError("unexpected CyberGraphX requester definitions")
        source = (root / "src/MacEmul.asm").read_bytes()
        for old, new in [(b"#~SF_SAR,", b"#($ffff-SF_SAR),"),
                         (b'"--\\"\\"\x60\\\x27\xf7 "', b'45,45,34,34,96,39,247,32')]:
            if source.count(old) != 1:
                raise ValueError("unexpected MacEmul source")
            source = source.replace(old, new)
        (args.out / "MacEmul.asm").write_bytes(source)
    header.write_bytes(data)
    shutil.copyfile(generated / "Strings.asm", args.out / "Strings.asm")


def check_swaptro(load, path, archive, ks13):
    image = load(path)
    expected = load(archive)
    if ks13:
        # vlink places the second code hunk before BSS and omits its
        # trailing zero storage. Verify the archived layout explicitly.
        if (len(expected) != 3 or len(image) != 3
                or [h[1] for h in expected] != [1001, 1001, 1003]
                or expected[1][2] != 20321 or expected[1][0] != 0x40005000):
            raise ValueError("unexpected archived 6_ks13 layout")
        expected = [expected[i] for i in (0, 2, 1)]
        for i, (size, kind, length, data, relocs) in enumerate(expected):
            if i == 2:
                length = size & 0x3fffffff
                data = data.ljust(length * 4, b"\0")
            mapped = sorted((offset, (0, 2, 1)[target]) for offset, target in relocs)
            expected[i] = (size, kind, length, data, mapped)
    if image != expected:
        raise ValueError(f"{path} differs from {archive} after layout adjustment")
    print(path.name, "matched", archive.name, "after layout adjustment" if ks13 else "load image")


def check_tdw(path, edition):
    # Mirror rebuild.py's packaging step only after checking the complete
    # single-hunk layout. Preserve every code byte and relocation offset.
    data = path.read_bytes()
    words = struct.unpack(f">{len(data) // 4}I", data)
    end = 8 + 0x69c7
    if (words[:8] != (1011, 0, 1, 0, 0, 0x69c7, 1001, 0x69c7)
            or words[end:end + 3] != (1004, 196, 0)
            or words[end + 199:] != (0, 1010)):
        raise ValueError(f"{path} unexpected TDW executable layout")
    result = [1011, 0, 2, 0, 1, words[5], 1, *words[6:end + 3],
              *sorted(words[end + 3:end + 199]), 0, 1010, 1003, 1, 1010]
    for program in (["TDWINTRO1", "TDWINTRO1-Chip"] if edition.name == "Recovery"
                    else ["TDWINTRO1"]):
        if program.endswith("-Chip") or edition.name == "Western-Australia":
            result[5] |= 0x40000000
        expected = edition / "Programs" / program
        if struct.pack(f">{len(result)}I", *result) != expected.read_bytes():
            raise ValueError(f"{path} differs from {expected}")
        print(path.name, edition.name, program, "packaged bytes matched")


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


def alpine_cases(root):
    # Only read the literal module and object lists of the pinned examples.
    # No make expansion or host commands are needed for these inputs.
    flags = {10: "SCREEN_COLORS=2", 11: "SCREEN_COLORS=32", 14: "INTERLACE=1",
             16: "FRAMERATE=10", 20: "INTERLACE=0 HAM_MODE=0",
             22: "INTERLACE=1 HAM_MODE=1", 23: "SECONDS_WAIT=10 INTERLACE=1 HAM_MODE=1",
             24: "NUM_COLORS=16", 25: "NUM_COLORS=4", 26: "NUM_COLORS=16",
             27: "NUM_COLORS=8"}
    for number in range(28):
        if number == 21:  # excluded by the top-level Makefile
            continue
        directory, = root.glob(f"{number:03d}.*")
        lines = (directory / "Makefile").read_text().splitlines()
        fields = dict(line.strip().split("=", 1) for line in lines
                      if line.startswith(("MODULE=", "EXAMPLE_NAME=", "OBJS=")))
        main = fields.get("MODULE") or fields["EXAMPLE_NAME"] + ".s"
        names = [main]
        for obj in fields.get("OBJS", "").split():
            if not re.fullmatch(r"out/\w+\.o", obj):
                raise ValueError(obj)
            names.append(Path(obj).stem + ".s")
        for name in names:
            if not re.fullmatch(r"\w+\.s", name):
                raise ValueError(name)
            yield directory.name + "/" + name, "68000", flags.get(number, "").split()


def stage_lessons(root, out):
    """Adapt the translated disk layout without changing checkout files."""
    if out.is_relative_to(root):
        raise ValueError("stage outside the source tree")
    stage = out / "lessons"
    shutil.copytree(root, stage)
    files = {p.relative_to(stage).as_posix().lower(): p for p in stage.rglob("*") if p.is_file()}
    edits = Counter()

    def volume(m):
        key = "sources" + m[2].decode() + "/" + m[3].decode("latin1").lower()
        if key not in files:
            return m[0]
        edits["volume"] += 1
        return m[1] + files[key].relative_to(stage).as_posix().encode("latin1")

    for path in files.values():
        if path.suffix.lower() != ".s":
            continue
        data = path.read_bytes()
        for op, reg in ((b"AND", b"1"), (b"CMP", b"2")):
            pattern = rb"(?im)^([ \t]*)" + op + rb"I(\.l[ \t]+d" + reg + rb",d0\b)"
            data, count = re.subn(pattern, rb"\1" + op + rb"\2", data)
            edits[op.decode()] += count
        data = re.sub(rb"""(?im)^([ \t]*(?:include|incbin)[ \t]+["'])assembler[23]:sorgenti(\d)/([^'"\r\n]+)""",
                      volume, data)
        path.write_bytes(data)
    print("Private copy changes", dict(edits))
    return stage


def editor_text(path):
    data = path.read_bytes()
    if data.startswith(b"\xf9\xfa" * 2):
        return data[44:]
    if data.startswith(bytes(40)):
        return data[40:]
    return data


HAGEN_VOLUMES = ("game", "duke_sources_4", "duke_sources_5", "df1", "codes", "data5")


def hagen_paths(root, out, reference):
    # Early disk layouts use short names which differ from the archive.
    # Keep each spelling local to this probe and never modify the checkout.
    aliases = {
        "logowaver": "Logo-Waver-Wobble", "logowobble2": "Logo-Wobble-2-AGA",
        "logowobble": "Logo-Wobble", "zoomscroller": "Zoom-Scroller",
        "intro1": "Intro1-Motion-Intro", "intro6": "Intro6-Motion-Jump-Scroller",
        "spirale2": "Spirale-Twist", "copsin": "Copper-Sinus-Scroller",
        "perraster": "Perspektivisches-Raster", "ballscroller": "Ball-Scroller",
        "alieneditor": "Argon-ShootEmUp-Game/-AlienEditor",
        "old": "Argon-ShootEmUp-Game/old", "zoomanim": "Copper-Animation",
        "copanim": "Copper-Animation", "bigscroll": "Big-Scroller",
        "zoomscroller2": "Zoom-Scroller2", "sinusscroller": "Sinus-Scroller",
        "intro2": "Intro2-JumpingChessfield", "makros": "Makros",
        "addtro": "Addtro", ".": "Tunes",
        "_Bauk\u00e4sten": "Argon-ShootEmUp-Game/_Bauk\u00e4sten",
    }
    raw = ["Argon-ShootEmUp-Game/raw", "Argon-ShootEmUp-Game/_Bauk\u00e4sten",
           "Beast-Scroller/Sprites", "Makros"]
    for alias, directory in [*aliases.items(), *(("raw", d) for d in raw)]:
        for path in (root / directory).iterdir():
            if not path.is_file():
                continue
            if alias == "raw" and directory == "Makros" and path.suffix.lower() != ".hex":
                continue
            for kind in (["gas", "reference"] if reference else ["gas"]):
                dest = out / kind / alias / path.name
                src = path
                if kind == "reference" and path.suffix.lower() in (".s", ".asm", ".i", ".hex"):
                    src = out / "vasm-src" / path.relative_to(root)
                    if not src.exists():
                        continue
                dest.parent.mkdir(parents=True, exist_ok=True)
                if dest.exists() and dest.read_bytes() != src.read_bytes():
                    raise ValueError(f"ambiguous asset {dest}")
                shutil.copyfile(src, dest)


def hagen_reference(data):
    # Limit grouping substitutions to immediate arithmetic, never to
    # 68020 memory indirect operands, strings or trailing comments.
    def convert(match):
        expr = match[2]
        if expr.count(b"[") != expr.count(b"]"):
            return match[0]
        return match[1] + expr.replace(b"[", b"(").replace(b"]", b")")

    data = re.sub(rb"""(?im)^([^;\r\n\x60'"]*?[ \t]#)(\[[\w.+*/\[\]()-]+)(?=,)""",
                  convert, data)
    data = re.sub(rb"(?im)^([\w.]*:?[ \t]+include[ \t]+)makros:", rb"\1Makros/", data)
    data = re.sub(rb"(?im)^([\w.]*:?[ \t]+\w+(?:\.\w+)?[ \t]+#)\x60([^'\x60\r\n]{1,4})\x60",
                  rb"\1'\2'", data)
    data = re.sub(rb"(?im)^([ \t]+)incdir[ \t]*(?=;|\r?$)", rb'\1incdir ""', data)
    volumes = "|".join(HAGEN_VOLUMES).encode("ascii")
    data = re.sub(rb"(?im)^([^;\r\n]*?\binc(?:lude|bin)[ \t]+[\x60\x22']?)(?:" +
                  volumes + rb"):", rb"\1", data)
    # GAS accepts case variants of macro invocations.  Match the
    # declarations for vasm without changing case-sensitive labels.
    macro_names = (b"KillSystem", b"StartVBI", b"RemoveVBI", b"SetWait")
    for name in macro_names:
        data = re.sub(rb"(?im)^([\w.]*:?[ \t]+)" + name + rb"(?=[ \t;\r\n]|$)",
                      rb"\1" + name, data)
    data = re.sub(rb"(?im)^([\w.]*:?[ \t]+ds\.[bwl][ \t]+)(\[[\w.+*/\[\]()-]+)",
                  convert, data)
    # The demos repeat fixed instruction sequences without side effects.
    data = re.sub(rb"(?im)^([ \t]+)qrept\b", rb"\1rept", data)
    data = re.sub(rb"(?im)^([ \t]+)endqr\b", rb"\1endr", data)
    # Preserve quotes in scroll text as their byte value.
    data = re.sub(rb"(?im)^([^;\r\n]*?\bdc\.b[ \t]+)\x60([^\x60\r\n]+)\x60",
                  lambda m: m[1] + b'"' + m[2].replace(b'"', b'",34,"') + b'"', data)
    return re.sub(rb"(?im)^([^\r\n;]*?\b(?:include|incbin)[ \t]+)\x60([^\x60\r\n\x22]+)\x60",
                  rb'\1"\2"', data)


def utility_reference(data):
    """Put FBlit data indexes last for vasm. Leave comments untouched."""
    index = rb"d[0-7](?:\.[wl])?(?:\*[1248])?"
    def reorder(match):
        line = re.sub(rb"\((" + index + rb"),(a[0-7])\)", rb"(\2,\1)", match[0], flags=re.I)
        line = re.sub(rb"\((bm_Planes),(" + index + rb"),(a[0-7])\)",
                      rb"(\1,\3,\2)", line, flags=re.I)
        return re.sub(rb"\((" + index + rb"),(bm_Planes),(a[0-7])\)",
                      rb"(\2,\3,\1)", line, flags=re.I)
    return re.sub(rb"(?m)^[^;\r\n]+", reorder, data)


PLAYGROUND_FIXED = {"projects/demos/reality/reality.s",
                    "projects/demos/unfinished/reality/reality.s",
                    "projects/demos/melonbb/melon.s",
                    "projects/demos/melonsf2/melon.s"}


def playground_paths(root, out, reference):
    """Recreate both disk layouts without changing GAS inputs."""
    if out.is_relative_to(root):
        raise ValueError("stage outside the source tree")
    projects = root / "projects"
    demos = projects / "demos"
    # DH1 contains the unfinished Reality, DH2 contains the later demo.
    for kind in (("gas", "reference") if reference else ("gas",)):
        dest = out / kind
        shutil.copytree(demos, dest / "dh2")
        shutil.copytree(demos / "unfinished", dest / "dh1")
        for folder in demos.iterdir():
            if folder.is_dir() and not (dest / "dh1" / folder.name).exists():
                shutil.copytree(folder, dest / "dh1" / folder.name)
        for device in ("dh1", "dh2"):
            shutil.copytree(demos / "unfinished", dest / device / "storage/unfinished")
        shutil.copytree(projects / "scroll", dest / "dh1/asmone/scroll")
        shutil.copyfile(demos / "other/Banner.txt", dest / "dh1/Banner.txt")
        if kind == "reference":
            shutil.copytree(projects, dest / "projects")
            for path in dest.rglob("*"):
                if path.is_file() and (path.suffix.lower() in (".i", ".s", ".asm")
                                       or path.name.lower() == "marantz.txt"):
                    data = editor_text(path)
                    data = re.sub(rb'(?i)(\b(?:include|incbin|incdir|inciff)\s+["\x27]?)(dh[012]):',
                                  rb"\1\2/", data)
                    path.write_bytes(data)


def playground_flags(out):
    return [f"--amiga-assign=dh{i}={out / 'gas' / ('dh' + str(i))}" for i in range(3)]


def leonardo_reference(data):
    return re.sub(rb"(?im)^[ \t]*bss[ \t]+(\w+),([^;\r\n]+)",
                  rb" pushsection\n bss\n\1: ds.b \2\n popsection", data)


# Additional consumers for headers that expect a caller's definitions.
# Keep these separate from the unmodified standalone DevPac probes.
DEVPAC_CONTEXT = {
    "dos/doshunks.i": ("exec/types.i", "HUNKB_CHIP,HUNKF_CHIP,HUNKF_FAST"),
    "utility/utility.i": ("exec/libraries.i", "LIB_SIZE,ub_Language,ub_Reserved"),
    "Scalos/preferences.i": ("exec/types.i", "ps_Size,ps_data,ps_SIZE,SCP_IconOffsets"),
    "libraries/muiclasses.i": ("libraries/muiextend.i", "MUIC_Test,MUIC_Any"),
    "ahi/ahi_sub.i": (None, "AHIAudioCtrlDrv_SIZEOF,AHIDB_UserBase,ID_AHIM"),
}


# PhxAss interprets long quoted equates as 32-bit numeric constants.
DEVPAC_PHX = {
    "datatypes/datatypesclass.i": "DATATYPESCLASS,DTA_Dummy",
    "datatypes/textclass.i": "TEXTDTCLASS,ID_CHRS",
    "datatypes/pictureclass.i": "PICTUREDTCLASS,PDTA_BitMapHeader",
    "Scalos/iconobject.i": "DATATYPESCLASS,IDTA_Type,IDTA_Text",
    "Scalos/scalos.i": "DATATYPESCLASS,SCA_IconObject,SCA_Stacksize,smrq_SIZEOF",
}


# Syntax adjustments for headers rejected by both assemblers. The
# ordinary devpac and devpac-context profiles never use this directory.
DEVPAC_ADJUSTED = {
    "datatypes/datatypesclass.i": "DTA_Dummy",
    "datatypes/pictureclass.i": "PDTA_ModeID,PDTA_BitMapHeader",
    "datatypes/soundclass.i": "SDTA_Dummy,SDTA_Sample",
    "datatypes/textclass.i": "ID_CHRS",
    "Scalos/iconobject.i": "IDTA_Type,IDTA_Text",
    "Scalos/scalos.i": "SCA_IconObject,SCA_Stacksize",
    "Scalos/pattern.i": "ID_PATT,ScaPatternPrefsThumbnailColors_SIZEOF",
    "prefs/pointer.i": "pp_Reserved,pp_Which,PointerPrefs_SIZEOF",
}


def stage_devpac(root, out):
    for name in DEVPAC_ADJUSTED:
        data = (root / name).read_bytes()
        if name.startswith("datatypes/"):
            data, count = re.subn(rb'''(?im)^(\w+CLASS)\s+equ\s+(['"][a-z.]+['"])[ \t]*\r?$''',
                                  rb"\1 macro\n dc.b \2,0\n even\n endm", data)
            if name == "datatypes/soundclass.i":
                data = data.replace(b"/* Sound attributes */", b"; Sound attributes")
        elif name == "Scalos/pattern.i":
            data, count = re.subn(rb"(?m)^//", b";", data)
        elif name == "prefs/pointer.i":
            data, count = re.subn(rb"ULONG[ \t]+pp_Reserved\[4\]", b"STRUCT pp_Reserved,4*4", data)
        elif name == "Scalos/scalos.i":
            data, count = re.subn(rb"(?m)^([ \t]+)IF([ \t]+0\r?)$", rb"\1IFNE\2", data)
        else:
            continue
        if count != (4 if name == "Scalos/pattern.i" else 1):
            raise ValueError(f"unexpected DevPac syntax in {name}")
        path = out / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


def cases(project, root, cpu):
    if project == "devpac-phx":
        for name in DEVPAC_PHX:
            yield name, "68030", []
        return
    if project == "devpac-adjusted":
        for name in DEVPAC_ADJUSTED:
            yield name, "68030", []
        return
    if project == "devpac-context":
        for name in DEVPAC_CONTEXT:
            yield name, "68030", []
        return
    if project == "chunky3d":
        yield "Doom.s", "68000", []
        return
    if project == "realtime3d":
        for i in range(1, 10):
            yield f"src/Program_{i:02}.s", "68000", []
        return
    if project in ("zero", "ramjam", "ramjam-compat"):
        for path in sorted(root.rglob("*")):
            if path.is_file() and path.suffix.lower() in (".s", ".asm"):
                cpu = "68020" if project == "zero" else "68000"
                yield path.relative_to(root).as_posix(), cpu, []
        return
    if project == "atari800":
        yield "c2p1x1_8_c5_040.s", "68060", []
        for cycle in ("0", "1"):
            for sampling in ([], ["PC6502_SAMPLE=1"]):
                yield "cpu-amiga.asm", "68060", [
                    "MEMORY_MEM_POINTER=1", "NEW_CYCLE_EXACT=" + cycle, *sampling]
        return
    if project == "ap040-flat":
        for path in sorted(root.glob("*_asm/*.s")) + sorted((root / "asm").glob("*.s")):
            # fpsp_lib depends on generated binaries outside the source tree.
            if path.parent.name != "fpsp_asm":
                yield path.relative_to(root).as_posix(), "68040", []
        return
    if project == "femu":
        for model in ("020", "040"):
            flags = ["CPU" + model + "=1", "STACK" + model + "=1"]
            if model == "040":
                flags.append("STACKEA=1")
            for extra in ([], ["NOMATHLIB=1"]):
                yield "femu.asm", "68020", flags + extra
        for name in ("genccc.asm", "gentruth.asm"):
            yield name, "68020", []
        return
    if project == "ptplayer":
        # SDATA uses IFD, so its off state must be undefined.
        switches = ["SDATA=1", "MINIMAL=1", "ENABLE_SAWRECT=0",
                    "NULL_IS_CLEARED=1", "VBLANK_MUSIC=1"]
        for mask in range(1 << len(switches)):
            yield "ptplayer.asm", "68000", [s for i, s in enumerate(switches) if mask & (1 << i)]
        return
    if project == "monochrome":
        yield "monochrome.s", "68000", []
        return
    if project == "menace":
        for path in sorted(root.rglob("*")):
            if path.is_file() and path.suffix.lower() in (".s", ".asm"):
                cpu = "68020" if path.parent.name == "Source" else "68000"
                yield path.relative_to(root).as_posix(), cpu, []
        return
    if project in ("playground-compat", "playground-flat"):
        for path in sorted((root / "projects").rglob("*")):
            if path.is_file() and path.suffix.lower() in (".s", ".asm"):
                name = path.relative_to(root).as_posix()
                if (name.lower() in PLAYGROUND_FIXED) == (project == "playground-flat"):
                    yield name, "68020", []
        return
    if project in ("leonardo", "leonardo-compat", "jetpac", "scoopex", "scoopex-flat", "playground"):
        for path in sorted(root.rglob("*")):
            if not path.is_file() or path.suffix.lower() not in (".s", ".asm"):
                continue
            if project.startswith("scoopex"):
                # These support files are assembled by GCC in GNU syntax.
                if path.parent.name == "support" and path.suffix.lower() == ".s":
                    continue
                fixed = path.name.lower() in ("tut7.s", "tut8.s", "tut9.s", "tut10.s", "tut11.s")
                if fixed != (project == "scoopex-flat"):
                    continue
            yield path.relative_to(root).as_posix(), "68000", []
        return
    if project in ("utils", "utils-compat"):
        for path in sorted(root.rglob("*")):
            if (path.is_file() and path.suffix.lower() in (".s", ".asm")
                    and not path.name.startswith("._")):
                yield path.relative_to(root).as_posix(), "68040", []
        return
    if project in ("vernon", "vernon-flat"):
        standalone = {"3d_example.s", "ccgame_main.s", "ccgame_main_commented.s",
                      "shotrack1custom.s"}
        for machine, target in (("A500", "68000"), ("A1200", "68020")):
            for path in sorted((root / machine).rglob("*")):
                if (path.is_file() and path.suffix.lower() in (".s", ".asm")
                        and (path.name.lower() in standalone) == (project == "vernon-flat")):
                    yield path.relative_to(root).as_posix(), target, []
        return
    if project in ("darko", "darko-kick1"):
        for path in sorted((root / "src").glob("[0-9]*/*")):
            if path.is_file() and path.suffix.lower() in (".asm", ".s"):
                yield path.relative_to(root).as_posix(), "68000", []
        return
    if project in ("egregious", "prevue"):
        yield "loader.s" if project == "egregious" else "src/Prevue.asm", "68000", []
        return
    if project == "defender":
        for directory in (root, root / "original"):
            makefile = (directory / "makefile").read_text(encoding="utf-8")
            sources = re.search(r"^ASM_FILES\s*=\s*(.+)$", makefile.replace("\\\n", " "), re.M)
            for name in sources[1].split():
                yield (directory / name).relative_to(root).as_posix(), "68000", []
        return
    if project == "amimsx":
        yield "AmiMSX_Main_v3.1.asm", "68020", []
        return
    if project == "mon-compat":
        # Preserve the A68k/Blink module order, with mon_main first.
        for stem in ("mon_main assemble disassemble disk_io eval execute mem_cmd "
                     "mon_dos mon_io mon_util registers sound variables misc_cmd "
                     "lister loadsym mon_misc stringstuff script patchtrace").split():
            yield stem + ".asm", "68000", []
        return
    if project == "aoc23":
        for day in range(1, 9):
            yield f"day{day}/main.s", "68000", []
        return
    if project == "loop-players":
        for player in ("test_hippoplayer", "test_lsplayer", "test_pt23f"):
            yield f"{player}/{player}.s", "68000", []
        return
    if project == "i2clib":
        for variant in ("bcu", "card", "disk"):
            yield f"i2c.library.{variant}.s", "68000", []
        for variant in ("par", "par2", "par3", "ser", "ser2", "ser3", "ser4"):
            yield "i2c.library.s", "68000", [], variant
        return
    if project == "cfd":
        for debug in ([], ["DEBUG=1"]):
            yield "cfd.s", "68000", debug
            yield "cfd.s", "68020", ["__68020__=1", *debug]
            yield "cfd_automount.s", "68000", debug
        return
    if project == "vecto":
        for directory in ("lib", "src", "test"):
            for source in sorted((root / directory).glob("*.s")):
                yield source.relative_to(root).as_posix(), "68000", []
        return
    if project == "visitor":
        for source in sorted((root / "src").glob("*.s")):
            yield source.relative_to(root).as_posix(), "68020", []
        return
    if project == "swo":
        yield "magsys.s", "68000", []
        return
    if project == "wtools":
        for stem in ("AllocAbs AllocMemReverse bin2pic CRC16 DIC FindAccess FreeAbs "
                     "ITD Reloc SaveMem SP WBuild WDate").split():
            yield stem + ".asm", "68000", []
        return
    if project == "desire-fm":
        for source in [root / "_main.asm", *sorted(root.glob("*/*.asm"))]:
            yield source.relative_to(root).as_posix(), "68000", ["DEBUG=0"]
        return
    if project == "swaptro":
        for variant in ("standard", "ks13"):
            yield "6.s", "68000", [], variant
        return
    if project == "sakura":
        for source in sorted(root.rglob("*.s")):
            cpu = "68020" if source.name.startswith("Show320x256x8") else "68000"
            yield source.relative_to(root).as_posix(), cpu, []
        return
    if project in SHAPE:
        mods = re.search(r'^MODS="([A-Za-z0-9 ]+)"', (root / "build.sh").read_text(), re.M)
        if not mods or len(mods[1].split()) != 24:
            raise ValueError("unexpected ShapeShifter module list")
        for stem in ["startup", *mods[1].split()]:
            yield "src/" + stem + ".asm", "68000", []
        yield "src/MacEmulGUI.s", "68000", []
        yield "Strings.asm", "68000", []
        return
    if project == "volamos-libs":
        for variant in range(4):
            yield "testlib_noauto.s", "68000", [f"VARIANT={variant}"], "default"
        return
    if project == "tdw":
        for edition in ("Recovery", "Western-Australia"):
            yield edition + "/Source/TDW1-vasm.asm", "68000", []
        return
    if project == "planartunnel":
        flags = ["TUNNEL_SCANLINES=64", "USE_BPL_SECTION=1", "USE_DBLBUF=1", "MATRIX_STACK_SIZE=0"]
        yield "tunnel.s", "68000", flags, "release"
        yield "tunnel.s", "68000", ["TUNNEL_SCANLINES=38", "USE_DBLBUF=1",
                                     "MATRIX_STACK_SIZE=0", "COLORDEBUG=1"], "debug"
        for stem in ("chordbase", "bassone", "exp-pi"):
            yield "musicilario/singleinstr/" + stem + ".s", "68000", flags
        return
    if project == "amipcengine":
        # Pin BUILDNUM so shallow clones produce identical titles.
        yield "src/Build.asm", "68020", ["BUILDNUM=455"], "test"
        for variant, switches in [("release", []), ("debug", ["DbgRows"]),
                                  ("colour", ["AGC"]), ("colourdebug", ["AGC", "DbgRows"]),
                                  ("rtgahi", ["AGC", "AHI"])]:
            flags = ["NO_BUILDINFO=1", "BUILDNUM=455"] + [s + "=1" for s in switches]
            yield "src/Build.asm", "68020", flags, variant
        yield "tools/padcheck/PadCheck.asm", "68000", []
        return
    if project == "amimastergear":
        main = "AmiMasterGear_Main.asm"
        yield main, "68020", [], "default"
        # Read literal switch groups without executing the project's shell script.
        script = (root.parent / "build.sh").read_text(encoding="utf-8")
        groups = dict(re.findall(r'^(\w+)="([A-Z0-9 \n]+)"', script, re.M))
        switches = []
        for release, group in [("rel11", "REL"), ("rel12", "REL12"), ("rel", "REL13"),
                               ("rtgrel", "RTG"), ("rtgrel21", "RTG21"), ("rtgrel22", "REL22")]:
            switches.extend(groups[group].split())
            if release == "rtgrel22":
                switches.append("V22")
            yield main, "68020", ["AMG_" + s + "=1" for s in switches], release
        return
    if project == "amigameboy":
        yield "AmiGameBoy_Main.asm", "68020", []
        yield "hybrid/hybrid.asm", "68020", ["HY_MENU=1"]
        return
    if project == "knightmare":
        yield "knightmare.asm", "68000", []
        return
    if project == "boing":
        yield "src/boing.s", "68000", []
        return
    if project in ("lessons", "lessons-compat"):
        for path in sorted(root.rglob("*")):
            if path.is_file() and path.suffix.lower() == ".s":
                yield path.relative_to(root).as_posix(), "68000", []
        return
    if project == "pt4-compat":
        yield "Protracker.asm", "68000", []
        return
    if project == "ab3di":
        yield "AB3DI.s", "68020", []
        return
    if project == "code198x":
        for path in sorted(root.rglob("*.asm")):
            yield path.relative_to(root).as_posix(), "68000", []
        return
    if project in ("tom", "tom-flat"):
        for path in sorted(root.rglob("*")):
            if path.is_file() and path.suffix.lower() in (".s", ".asm"):
                fixed = bool(re.search(rb"(?im)^\s*org\s", editor_text(path)))
                if fixed == (project == "tom-flat"):
                    yield path.relative_to(root).as_posix(), "68000", []
        return
    if project == "inflate":
        options = ("TABLE_LOOKUP", "INLINE_FUNCTIONS", "UNROLL_COPY_LOOP",
                   "STORAGE_OFFSTACK", "PREGENERATE_TABLES")
        for mask in range(1 << len(options)):
            yield "inflate.asm", "68000", [
                f"OPT_{option}={(mask >> bit) & 1}"
                for bit, option in enumerate(options)]
        return
    if project in ("adebug", "adebug-compat"):
        yield "adebug.s", "68000", []
        yield "adebug.s", "68000", ["debug=1", "C_EVAL=1"]
        yield "ldexp.s", "68000", []
        return
    if project == "winstalls":
        for path in sorted(root.rglob("*")):
            if path.is_file() and path.suffix.lower() in (".s", ".asm"):
                yield path.relative_to(root).as_posix(), "68000", []
        return
    if project == "sonnet":
        for directory in ("sonnetlib", "tools", "tools750fx"):
            for path in sorted((root / directory).glob("*.s")):
                yield path.relative_to(root).as_posix(), "68040" if directory == "sonnetlib" else "68020", []
        return
    if project == "diagrom":
        for path in sorted(root.glob("srcs/*/*.s")):
            yield path.relative_to(root).as_posix(), "68000", ["DEBUG=0"]
        return
    if project == "hrtmon":
        for name in ("assembler.s", "HRTboot.s", "src/HRTmonV2.s"):
            yield name, "68000", []
        return
    if project == "resource":
        yield "ReSource.asm", "68000", []
        return
    if project == "haujobb-c2p":
        rules = (root / "makefile").read_text()
        for name in re.findall(r"\$\(SRCDIR\)/([\w-]+\.s)", rules):
            yield "chunky/" + name, "68020", []
        return
    if project == "rocklobster":
        rules = (root / "build/build.bat").read_text()
        for name in re.findall(r'(?im)^vc .*?"\.\.\\([^"]+\.asm)"', rules):
            yield name.replace("\\", "/"), "68000", ["_DEMO=1"]
        return
    if project in ("t7d-examples", "t7d-demos"):
        directories = ("simple", "examples") if project == "t7d-examples" else ("scroller", "demos")
        for directory in directories:
            for source in sorted((root / directory).rglob("*.s")):
                defines = ["NDEBUG=1"] if source.parent.name in ("mercifully-short", "scroller") else []
                yield source.relative_to(root).as_posix(), "68000", defines
        return
    if project == "t7d":
        rules = (root / "Makefile").read_text()
        objects = re.search(r"^OBJS\s*=\s*(.+)$", rules, re.MULTILINE)
        if not objects:
            raise ValueError("missing T7D framework OBJS")
        for obj in objects[1].split():
            path = Path("src") / Path(obj).with_suffix(".s")
            if (root / path).is_file():
                yield path.as_posix(), "68000", []
            elif not (root / path.with_suffix(".c")).is_file():
                raise ValueError(f"missing source for {obj}")
        return
    if project == "alkis":
        for name in ("alkislibrary.asm", "tester.asm"):
            for defines in ([], ["NDEBUG=1"]):
                yield name, "68000", defines
        return
    if project == "fa18":
        yield "f18_main.s", "68000", ["HUNKEXE=1"]
        return
    if project == "storm":
        for path in sorted(root.rglob("*")):
            if path.is_file() and path.suffix.lower() in (".s", ".asm"):
                with path.open("rb") as stream:
                    if b"Storm C Compiler" in stream.read(60):
                        yield path.relative_to(root).as_posix(), "68030", []
        return
    if project == "uade":
        for path in sorted(root.rglob("*")):
            if path.is_file() and path.suffix.lower() in (".s", ".asm"):
                yield path.relative_to(root).as_posix(), "68020", []
        return
    if project in ("ambermoon", "ambermoon-19"):
        yield "LOADER/Ambermoon.s", "68030", []
        yield "AMBERMOON.S", "68030", []
        yield "AMBERMOON.S", "68030", ["DEBUG=1"]
        return
    if project == "ab3d2":
        for flavor in ("dev", "test", "release"):
            for target in ("030", "040", "060"):
                defines = ["mnu_nocode=1", "USE_16X16_TEXEL_MULS=1"]
                if flavor == "dev":
                    defines.extend(["DEV=1", "ZONE_DEBUG=1"])
                if target != "030":
                    defines.append(f"OPT{target}=1")
                yield "hires.s", "68060", defines, f"{flavor}-{target}"
        return
    if project == "blockyskies":
        makefile = (root / "Makefile").read_text()
        sources = re.search(r"^SRCS=(.+)$", makefile, re.M)[1].split()
        largest = max(p.stat().st_size for p in (root / "assets").glob("P61.*"))
        for loader in (0, 1):
            for name in ["blockyskies.s", *sources]:
                yield name, "68000", [f"TRACKLOADER={loader}", "SFX=1",
                                      f"MAX_P61_SIZE={largest}"]
        return
    if project == "ahi":
        for name in ("Drivers/Aura/asmfuncs.a", "Drivers/Toccata/asmfuncs.a",
                     "Drivers/Paula/debug.a", "Drivers/Paula/paula_audio.a",
                     "Drivers/Wavetools/wavetools_audio.a", "Toccata/stubs.a"):
            yield name, "68000", []
        yield "Drivers/Paula/paula_audio.a", "68020", []
        yield "Examples/Low-level/PT-AHIPlay/PT-AHIPlay.s", "68000", ["TEST=0"]
        return
    if project == "adoom-c2p-compat":
        for name in ("c2p_akiko.s", "c2p_020_cmp.s"):
            for depth in (6, 8):
                yield name, "68020", [f"depth={depth}"]
        return
    if project == "adoom-sound":
        for model in ("68020", "68030"):
            yield "doomsound.library.s", model, []
        return
    if project in ADOOM_PHX:
        # Active stand-alone PhxAss NOEXE rules in smakefile.
        for line in (root / "smakefile").read_text(encoding="latin1").splitlines():
            if line.lstrip().startswith("$(PHXASS) $(PFLAGS) "):
                depth = re.search(r'SET "(depth=[68])"', line)
                yield line.split()[-1], "68020", [depth[1]] if depth else [], "default"
        return
    if project == "fat95":
        for name in ("boot95", "dd", "debug95", "install95", "lsfsres", "setfilesize"):
            yield f"src/{name}.s", "68000", []
        yield "tools/noreq.asm", "68000", []
        yield "src/fat95.s", "68000", []
        defs = ["__68020__=1"]
        yield "src/fat95.s", "68020", defs
        defs = [*defs, "__68080__=1"]
        yield "src/fat95.s", "68020", defs
        yield "src/fat95.s", "68020", [*defs, "APOLLOON=1"]
        return
    if project == "resid":
        for name in ("testAudio.s", "testCycles.s", "resid-68k.s"):
            yield name, "68020", []
        return
    if project == "playsid":
        yield "playsid.asm", "68060", []
        return
    if project in ("hippo", "hippo-compat"):
        for flags in (["DEBUG=0"], ["DEBUG=1"], ["DEBUG=1", "SERIALDEBUG=1"]):
            yield "puu016.s", "68000", flags
        return
    if project == "symphonie":
        yield "Symphonie Source.Assembler", "68020", []
        return
    if project == "haujobb":
        yield "wickedlink.s", "68020", []
        yield "wickedquicklink.s", "68020", []
        yield "wos_v1.63.s", "68020", ["WTEST=1"]
        return
    if project == "startup":
        for mode in ("default", "all"):
            for source in ("test8bpl.s", "testham.s"):
                yield source, "68020", [], mode
        return
    if project == "alpine":
        yield from alpine_cases(root)
        return
    if project == "ldos":
        yield "greetings/greetings.asm", "68000", []
        yield "sprites_loader/sprite.asm", "68000", []
        return
    if project == "jst":
        for name in ("jst_abs", "jst_rel", "jst_deg", "jst_msgs", "jst_util_ro",
                     "lvo_dummy"):
            yield name + ".asm", "68000", []
        return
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
    if project == "kalms":
        for group in ("bitmap", "normal", "special", "testhelpers"):
            cmake = (root / group / "CMakeLists.txt").read_text()
            match = re.search(r"set\(ASM_SOURCES\s+([^)]*)\)", cmake)
            if not match:
                raise ValueError(f"no ASM_SOURCES in {group}")
            for name in match[1].split():
                yield f"{group}/{name}", "68020", []
        return
    if project in ("coppi", "coppi-extra"):
        for chapter in sorted(root.glob("chapter*")):
            make = chapter / "Makefile"
            listed = set()
            if make.exists():
                line = next(s for s in make.read_text().splitlines() if s.startswith("SRCS :="))
                listed.update(line.split()[2:])
            names = listed if project == "coppi" else {p.name for p in chapter.glob("*.s")} - listed
            for name in sorted(names):
                yield f"{chapter.name}/{name}", "68000", []
        return
    for path in sorted(root.rglob("*")):
        if not path.is_file() or ".git" in path.parts:
            continue
        name = path.relative_to(root).as_posix()
        if project == "devpac":
            if path.suffix.lower() == ".i":
                yield name, "68030", []
        elif project == "vamigats":
            if path.suffix.lower() != ".s":
                continue
            target = "68000"
            if (name.startswith("CPU/68010/")
                    or any(t in name for t in ("/MOVES/", "/BKPT/", "/MOVECCR/", "/stackframe3/"))):
                target = "68010"
            if name.startswith(("CPU/68020/", "FPU/", "CPU/CpuCol/", "CPU/Prefetch/")) or "/MOVEC/" in name:
                target = "68020"
            if name.startswith("CPU/MMU30/"):
                target = "68030"
            if "/stackframe1/" in name:
                target = "68040"
            yield name, target, []
        elif project == "mediapoint" and path.suffix.lower() in (".s", ".asm", ".a"):
            yield name, "68000", []
        elif path.suffix.lower() in (".s", ".asm"):
            if project == "rcman":
                yield name, "68000", []
            elif project in ("circumvent", "moon70", "chalamet", "sample", "hagen", "hagen-compat"):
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


def ahi_includes(args, root, source, folder):
    # Two drivers expect private headers at SDK paths. Keep the original
    # source directories intact and give both assemblers the same overlay.
    stage = folder / "include"
    if source.parent.name == "Wavetools":
        # Paula's pushm and popm conflict with exec/macros.i. Wavetools
        # uses the mpush and mpop wrappers, so rename only their helpers.
        (stage / "devices").mkdir(parents=True)
        shutil.copyfile(source.parent / "dad_audio.i", stage / "devices/dad_audio.i")
        macros = (root / "Drivers/Paula/macros.i").read_bytes()
        (stage / "macros.i").write_bytes(
            macros.replace(b"pushm", b"ahi_pushm").replace(b"popm", b"ahi_popm"))
    elif source.parent.name == "Aura":
        (stage / "hardware").mkdir(parents=True)
        (stage / "hardware/all.i").write_text(
            " include hardware/cia.i\n include hardware/intbits.i\n"
            " include hardware/custom.i\nCUSTOM equ $dff000\nINTREQ equ intreq\n")
    else:
        stage.mkdir()
    return [stage, root / "Include/Asm", args.ndk, *args.extra_include, root / "Drivers/Paula"]


def native_phxass(args, root, source, folder, mode, executable=False, *,
                  defines=(), includes=(), cpu=None):
    """Assemble a native object with guest writes confined to OUT."""
    cmd = [args.volamos, "--cpu", "68030", "--no-defaults",
           "-V", f"work:{root}", "--read-only", "work",
           "-V", f"out:{folder}", "--cwd"]
    if args.project == "devpac-phx":
        return cmd + ["out:", args.reference, "FROM", source.name, "TO",
                      "out:reference.o", "NOEXE", "MACHINE", cpu, "INCPATH", "work:", "OPT", "!"]
    if args.project == "volamos-libs":
        return cmd + ["work:", args.reference, "FROM", source.name, "TO",
                      "out:reference.o", "NOEXE", "SET", defines[0] + " "]
    if args.project == "startup":
        options = ["OPT", "!"] if mode == "all" else []
        output = ["out:reference.exe"] if executable else ["out:reference.o", "NOEXE"]
        return cmd + ["work:", args.reference, "FROM", source.name, "TO",
                      *output, *options]
    inputs = [args.ndk, *args.extra_include]
    if args.project == "ahi":
        cmd.append("work:" + source.parent.relative_to(root).as_posix())
        inputs = includes[1:]
    else:
        cmd.append("work:" if args.project in ADOOM_PHX else "work:src")
    paths = []
    for i, path in enumerate(inputs):
        volume = f"inc{i}"
        paths.append(volume + ":")
        cmd.extend(["-V", f"{volume}:{path}", "--read-only", volume])
    if args.project in ("ahi", *ADOOM_PHX):
        options = (["OPT", "NRQBPSMD"] if args.project == "ahi"
                   else ["OPT", "2", "SMALLDATA", "4,-2"])
        guest_source = source.name
        if args.project == "adoom-phx-xref":
            # GAS infers these externals. PhxAss requires declarations.
            missing = {"amiga_plane.s": "_W_CacheLumpNum,_R_GetColumn",
                       "amiga_things.s": "_R_ProjectSprite"}
            if source.name in missing:
                (folder / "imports.s").write_text(
                    f' xref {missing[source.name]}\n include "work:{source.name}"\n',
                    encoding="ascii", newline="\n")
                guest_source = "out:imports.s"
        cmd.extend(["-a", "include:" + "+".join(paths), args.reference,
                    "FROM", guest_source, "TO", "out:reference.o", "NOEXE",
                    "MACHINE", cpu, *options, "I", "include:"])
        for define in defines:
            # VolamOS quotes arguments containing a space. Literal quote
            # characters become part of the symbol name in ReadArgs.
            cmd.extend(["SET", define + " "])
        return cmd
    return cmd + ["-a", "include:" + "+".join(paths), args.reference,
                  "FROM", source.relative_to(root / "src").as_posix(),
                  "TO", "out:reference.o", "OPT", "!", "NOEXE", "DL", "DS", "I", "/"]


def probe(args, root, case):
    name, cpu, defines, *variants = case
    mode = variants[0] if variants else "all"
    # The release name identifies the complete switch set. Expanding all
    # switches into directory names exceeds Windows path length limits.
    key_defines = [] if args.project == "amimastergear" else defines
    key = "/".join([cpu, *variants, *key_defines, name])
    folder = args.out / key
    folder.mkdir(parents=True)
    includes = [root, (root / name).parent]
    if args.project == "sample":
        includes.extend(args.extra_include)
    if args.project == "amimsx":
        includes.insert(0, args.out)
    if args.project == "planartunnel":
        includes = [(root / name).parent, args.ndk]
    if args.project == "amipcengine":
        includes = [args.out, root / "src"]
    if args.project == "defender":
        includes = [(root / name).parent / "include"]
    if args.project == "amigameboy" and name.startswith("hybrid/"):
        includes = [root / "engine", root]
    if args.project == "chalamet":
        includes = [root, (root / name).parent, root / "Common", root / "Datas",
                    args.out / "aliases", *args.extra_include, args.ndk]
    elif args.project == "realtime3d":
        includes = [root / "src/lib", root / "include"]
    elif args.project == "jst":
        includes = [root, args.ndk, root.parent / "include", *args.extra_include]
    elif args.project == "doomattack":
        includes.append(root / "plugins/Include")
    elif args.project == "luett":
        includes = [root / "include", root / "src"]
    elif args.project == "identify":
        includes = [root / "include", root / "reference", args.ndk]
        includes.extend(args.extra_include)
        includes.append(args.locale or root / "build/locale")
    elif args.project == "xsysinfo":
        includes = [args.ndk]
    if args.project == "devpac-adjusted":
        source = folder / "probe.s"
        includes = [args.out / "headers", root]
        lines = [" section .text,code", f' include "{name}"', " dc.l " + DEVPAC_ADJUSTED[name]]
        if name.startswith("datatypes/") or name in ("Scalos/iconobject.i", "Scalos/scalos.i"):
            lines.append(" DATATYPESCLASS")
        if name.startswith("datatypes/") and not name.endswith("/datatypesclass.i"):
            lines.append(" " + Path(name).stem.removesuffix("class").upper() + "DTCLASS")
        source.write_text("\n".join(lines) + "\n")
    elif args.project == "devpac-phx":
        source = folder / "probe.s"
        includes = [root]
        prefix = (' include "intuition/intuition.i"\nEasyStruct_SIZEOF equ es_SIZEOF\n'
                  if name == "Scalos/scalos.i" else "")
        source.write_bytes((prefix + f' include "{name}"\n section code,code\n'
                            f' dc.l {DEVPAC_PHX[name]}\n end\n').encode("ascii"))
    elif args.project == "devpac-context":
        source = folder / "probe.s"
        includes = [root, *args.extra_include]
        prerequisite, fields = DEVPAC_CONTEXT[name]
        lines = [" section .text,code"]
        if prerequisite:
            lines.append(f' include "{prerequisite}"')
        lines.append(f' include "{name}"')
        if name == "libraries/muiclasses.i":
            lines.extend(["MUIC_Test_T set 1", "MUIC_Test_S set 1",
                          ' MUIClass Test,MUIC_Any,"Test.mui"'])
        lines.append(" dc.l " + fields)
        source.write_text("\n".join(lines) + "\n")
    elif args.project == "devpac":
        source = folder / "probe.s"
        if any(c in name for c in '"\r\n'):
            raise ValueError(name)
        source.write_text(f' include "{name}"\n section .text,code\n nop\n')
    else:
        source = root / name
        if args.ndk and args.ndk not in includes:
            includes.append(args.ndk)
        if args.project in ("agaos", "symphonie", "resid"):
            includes.extend(args.extra_include)
    if args.project == "mon-compat" and name == "mon_main.asm":
        # The archived help string includes the literal comma. Add
        # only the missing separator before the first TAB.
        original = source.read_bytes()
        if original.count(b"[addr2],'TAB") != 1:
            raise ValueError("expected one missing TAB separator")
        source = folder / name
        source.write_bytes(original.replace(b"[addr2],'TAB", b"[addr2],',TAB"))
    if args.project in SHAPE:
        includes = [root / "src", root / "include", args.out, args.ndk, args.extra_include[0]]
        if name == "Strings.asm" or (name == "src/MacEmul.asm" and args.project == SHAPE[1]):
            source = args.out / Path(name).name
    if args.project == "adoom-c2p-compat":
        # Remove only the Macro68 pass/debug preamble. The sibling
        # c2p_020.s uses CNOP 0,4 before mybltnode and chunky.
        lines = source.read_bytes().splitlines(keepends=True)
        if [line.strip() for line in lines[1:5]] != [
                b"multipass", b"if (_eval(DEBUG)&$8000)", b"debug\ton,lattice4", b"endc"]:
            raise ValueError(f"unexpected Macro68 preamble in {name}")
        data, count = re.subn(rb"(?m)^[ \t]+quad[ \t]*\r?$", b" cnop 0,4",
                              lines[0] + b"".join(lines[5:]))
        if count != (2 if name == "c2p_020_cmp.s" else 0):
            raise ValueError(f"unexpected alignment in {name}")
        source = folder / name
        source.write_bytes(data)
    if args.project == "adoom-sound":
        # The source lists the contents of the missing Devpac global
        # symbols file as a commented block, including its own CALLDOS.
        lines = source.read_bytes().splitlines()
        start, = (i for i, line in enumerate(lines) if b"devpac:system.gs" in line)
        block = lines[start + 2:start + 21]
        if (len(block) != 19 or not all(line.startswith(b";") for line in block)
                or b"exec/exec.i" not in block[0] or b"CALLDOS" not in block[15]):
            raise ValueError("unexpected doomsound.library.s header")
        (folder / "system.gs").write_bytes(b"\n".join(line[1:] for line in block) + b"\n")
        includes = [folder, args.ndk]
    if args.project in ("t7d-examples", "t7d-demos"):
        # Windows Git can materialize this symlink as its target name.
        if (name == "examples/simple_bootblock/part1.entry.s"
                and source.read_bytes() == b"part0.entry.s"):
            source = source.with_name("part0.entry.s")
        includes = [args.ndk, root / "framework/asminc", root / "framework/asminc/t7d",
                    root / "framework"]
    if args.project == "t7d":
        includes = [args.ndk, root / "asminc"]
    if args.project == "playsid":
        revision = subprocess.check_output(
            ["git", "describe", "--always"], cwd=root, text=True).strip()
        if not re.fullmatch(r"[a-zA-Z0-9._-]+", revision):
            raise ValueError("unexpected PlaySID revision")
        (folder / "git.gen.i").write_text(
            f'GIT MACRO\n dc.b "{revision}"\n ENDM\n')
        includes = [folder, args.ndk, *args.extra_include, root / "resid-68k"]
    hippo = args.project in ("hippo", "hippo-compat")
    if hippo:
        includes = [*args.extra_include, args.ndk, root, root / "Include"]
    if args.project == "mixer":
        source, includes = mixer_paths(root, args.ndk, source, folder)
    cwd = source.parent if args.project in ("tdw", "defender", "planartunnel", "amipcengine", "amigameboy", "ldos", "alpine", "t7d-examples", "t7d-demos") else root
    if args.project == "sakura":
        cwd = source.parent
        includes = [args.ndk]
        if cwd.name == "RAWImageView":
            # Model the two RAM: layouts in the sources. Use lower-case
            # aliases for the filenames that differ on case-sensitive hosts.
            ram = folder / "ram"
            assets = ram if source.name.startswith("640") else ram / "raw"
            assets.mkdir(parents=True)
            for path in (cwd / "RAW").iterdir():
                if path.is_file():
                    alias = {"Kubus16.raw": "kubus16.raw", "Lilia.raw": "lilia.raw"}
                    shutil.copyfile(path, assets / alias.get(path.name, path.name))
            includes.insert(0, ram)
    if args.project == "devpac-adjusted":
        cwd = args.out / "headers"
    if args.project == "tom":
        cwd, includes = source.parent, [root, args.ndk]
    if args.project == "code198x":
        cwd, includes = source.parent, [source.parent]
    if args.project == "boing":
        includes = [args.ndk]
    if args.project == "menace":
        headers = ([args.ndk] if name.startswith("Source/")
                   else [*args.extra_include, args.ndk])
        cwd, includes = source.parent, [source.parent, *headers]
        if name.startswith("AmigaFormat/"):
            includes.extend(root / "AmigaFormat/ArticleFiles" / part
                            for part in ("Part2", "Part5", "Part7"))
    if args.project in ("utils", "utils-compat"):
        cwd = source.parent
        includes = [*args.extra_include, args.ndk, root / "BlizKick/BlizKick/Modules",
                    root / "fblit_source/FBlit_Library", root / "fblit_source"]
    if args.project in ("leonardo", "leonardo-compat", "jetpac", "scoopex", "playground", "playground-compat"):
        cwd, includes = source.parent, [source.parent, root]
        includes.extend(p for p in (root / "ASMSKOOL1-47", root / "macros",
                                    root / "source", root / "pengi") if p.is_dir())
        includes.extend(args.extra_include)
        if args.ndk:
            includes.append(args.ndk)
    if args.project == "knightmare":
        cwd, includes = root, []
    if args.project in ("darko", "darko-kick1"):
        cwd, includes = source.parent, [root / "src/include"]
    if args.project == "vernon":
        cwd = source.parent
        includes = [cwd, root / name.split("/")[0] / "Source", root / "A500/include",
                    root / "A500", args.ndk]
    if args.project in ("hagen", "hagen-compat"):
        cwd = source.parent
        includes = [root, root / "Makros", root / "Argon-ShootEmUp-Game/old",
                    root / "Tunes", args.ndk]
    if args.project == "rcman":
        cwd = source.parent
        shared = root / "Random_Unfixed"
        includes = [root, shared, shared / "include", args.ndk]
    if args.project == "kalms":
        cwd, includes = source.parent, [args.ndk]
    if args.project in ("coppi", "coppi-extra"):
        cwd = source.parent
        includes = [] if (cwd / "Makefile").exists() else [root / "include", root]
    if args.project == "ahi":
        cwd = source.parent
        includes = [cwd, *ahi_includes(args, root, source, folder)]
    ambermoon = args.project in ("ambermoon", "ambermoon-19")
    if ambermoon:
        cwd, includes = source.parent, []
    if args.project == "ab3d2":
        media = root.parent / "media"
        includes = [root.parent, args.ndk, media, media / "includes"]
    if args.project == "rocklobster":
        cwd = root / "build"
        includes = [args.ndk, root / "includes"]
    if args.project in ("adebug", "adebug-compat"):
        includes = [args.ndk]
    if args.project == "winstalls":
        cwd = source.parent
        includes = [root / "include", root / "sources"]
    if args.project == "sonnet":
        cwd = source.parent
        includes = [root / "common", *args.extra_include, args.ndk]
    if args.project == "diagrom":
        includes = [root, root / "build/srcs", root / "srcs/asm/amiga"]
    if args.project == "hrtmon":
        includes = [args.ndk]
    if args.project == "mediapoint":
        page = root / "steve/WorkPage"
        includes = [source.parent, page / "inclibs", page / "asm",
                    root / "steve/WorkAnim/asm", root / "pascal/include",
                    args.out / "aliases", args.ndk, *args.extra_include]
    if args.project == "aoc23":
        cwd, includes = source.parent, []
    if args.project == "loop-players":
        cwd = source.parent
        includes = [args.ndk, cwd] if cwd.name == "test_hippoplayer" else []
    if args.project == "i2clib" and name == "i2c.library.s":
        source = folder / "variant.s"
        source.write_text(f' include "{mode}.i"\n include "{name}"\n')
    if args.project == "cfd":
        includes = [root, root.parent / "extern/ptable/src"]
        if not (includes[-1] / "ptable_pub.i").is_file():
            raise ValueError("cfd needs its extern/ptable submodule")
    if args.project == "vecto":
        local = "src" if name.startswith("src/") else "lib"
        includes = [root / "include", args.ndk, root / local]
    if args.project == "swo":
        sdk, playsid = args.extra_include
        overlay = folder / "include"
        for item in ("exec/exec_lib.i", "graphics/graphics_lib.i", "libraries/dos_lib.i"):
            (overlay / item).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(sdk / item, overlay / item)
        for header in ("playsidbase.i", "playsid_lib.i"):
            shutil.copyfile(playsid / header, overlay / "libraries" / header)
        includes = [overlay, args.ndk]
    if args.project == "wtools":
        cwd = folder
        includes = [root / "includes", root / "sources", *args.extra_include, args.ndk]
        (folder / ".date").write_bytes(b"(01.01.2026)")
    if args.project == "resource":
        source = folder / "ReSource.asm"
        shutil.copyfile(root / source.name, source)
        (folder / ".date").write_bytes(b"(21.12.2026)")
        cwd, includes = folder, []
    if args.project == "vamigats":
        cwd = source.parent
        # Some shared includes count from the test family directory.
        includes = [args.ndk, root.joinpath(*Path(name).parts[:3]), args.out / "shared"]
        spaces = name.startswith(("Misc/Init/Registers/", "Memory/Ram/memspeed/",
                                  "Denise/Misc/Overscan/overscan2/"))
        # The trace payload deliberately branches to the next instruction.
        trace = bool(re.fullmatch(r"CPU/68020/Trace/trace020_2[0-3]/.*", name))
    result = {}
    kinds = ["gas", "reference"]
    if args.project == "devpac" and args.reference:
        kinds.append("devpac")
    for kind in kinds:
        obj = folder / (kind + ".o")
        if kind == "gas":
            cmd = [args.assembler, "--amiga-mot", "-l", "-m" + cpu]
            if args.project == "swaptro":
                if mode == "ks13":
                    cmd.extend(["--amiga-devpac", args.out / "nocase.s"])
                else:
                    cmd.append("--amiga-no-opt")
            if args.project == "aoc23":
                cmd.extend(["--amiga-opt-speed", "--amiga-spaces", "--amiga-esc"])
            if args.project == "loop-players" and cwd.name == "test_hippoplayer":
                cmd.extend(["--defsym", "__VASM=1"])
            if args.project in ("loop-players", "i2clib", "cfd", "mon-compat", "desire-fm"):
                cmd.append("--amiga-opt-speed")
            if args.project == "sakura":
                cmd.extend(["--amiga-opt-speed", "--amiga-assign=includes=" + args.ndk.as_posix()])
                if cwd.name == "RAWImageView":
                    cmd.append("--amiga-assign=ram=" + ram.as_posix())
            if args.project in SHAPE:
                cmd.append("--amiga-no-opt" if name in SHAPE_FIXED else "--amiga-opt-speed")
            if args.project in ("hagen", "hagen-compat"):
                cmd.append("--amiga-assign=makros=" + str(root / "Makros"))
                cmd.extend(f"--amiga-assign={v}={args.out / kind}" for v in HAGEN_VOLUMES)
            if args.project == "chalamet" and name.endswith("/Rubber_Vektors.s"):
                cmd.append("--amiga-org-stream")
            if args.project == "moon70" and source.name.lower() == "moonlib1.0.s":
                cmd.append("--amiga-align")
            if args.project in ("circumvent", "moon70", "chunky3d", "chalamet", "prevue"):
                cmd.append("--amiga-opt-speed")
            if args.project == "zero":
                cmd.append(f"--amiga-assign=ZERO={root}")
            if args.project == "vamigats":
                cmd.append("--amiga-opt-speed" if trace else "--amiga-no-opt")
                if spaces:
                    cmd.append("--amiga-spaces")
                if name.startswith("CPU/MMU30/"):
                    cmd.remove("-l")
                if name.startswith("FPU/"):
                    cmd.append("-m68881")
            if args.project == "alkis":
                cmd.append("--amiga-esc")
            if args.project == "playground-compat":
                cmd.extend(playground_flags(args.out))
            if (args.project in ("jetpac", "playground", "playground-compat")
                    or (args.project in ("utils", "utils-compat") and name.startswith("fblit_source/"))):
                cmd.append("--amiga-opt-speed")
            if args.project == "knightmare":
                cmd.extend(["--amiga-include-once", "--amiga-opt-speed"])
            if args.project in ("storm", "fa18", "kalms", "pt4-compat"):
                cmd.append("--amiga-no-opt")
            if args.project in ("fa18", "pt4-compat"):
                cmd.append("--amiga-kick1-hunks")
            if args.project == "uade":
                cmd.extend(["--amiga-phx-branches", "--amiga-opt-speed"])
            if ambermoon:
                cmd.extend(["--amiga-no-opt", "--amiga-kick1-hunks"])
                if args.project == "ambermoon-19":
                    cmd.append("--amiga-vasm-19")
                if name == "AMBERMOON.S":
                    cmd.append("--amiga-align")
            if args.project == "ab3d2":
                cmd.append("--amiga-align")
            if args.project == "fat95" and name == "src/fat95.s":
                cmd.extend(["--amiga-phx-branches", "--amiga-kick1-hunks"])
            if args.project in ("adebug", "adebug-compat"):
                cmd.extend(["--amiga-opt-speed", "--amiga-phx-branches"])
            if args.project == "winstalls":
                cmd.extend(["--defsym", "__VASM=1", "--amiga-opt-st",
                            "--amiga-opt-size", "--amiga-opt-clr", "--amiga-phx-branches"])
            if args.project == "vecto":
                cmd.extend(["--amiga-opt-speed", "--amiga-phx-branches"])
            if args.project == "swo":
                cmd.extend(["--amiga-spaces", "--amiga-vasm-16", "--amiga-phx-branches"])
            if args.project == "wtools":
                cmd.append("--amiga-include-once")
            if args.project in ("wtools", "hrtmon"):
                cmd.extend(["--defsym", "__VASM=1", "--amiga-opt-st",
                            "--amiga-opt-movem", "--amiga-opt-size",
                            "--amiga-opt-clr", "--amiga-phx-branches"])
            if args.project == "resource":
                cmd.extend(["--amiga-opt-size", "--amiga-opt-clr",
                            "--amiga-phx-branches", "--disp-size-default-32"])
            if args.project in ("playsid", "resid"):
                cmd.extend(["--amiga-kick1-hunks", "--defsym", "__VASM=1"])
            if hippo:
                # Select the CLI build and the MC68020 guard around xxhash32.
                cmd.extend(["--amiga-case-macros", "--amiga-kick1-hunks",
                            "--defsym", "__VASM=1"])
            if args.project == "rocklobster":
                cmd.append("--amiga-vasm-16")
            if args.project == "diagrom":
                cmd.append("-I" + str(source.parent))
            if args.project in ("haujobb-c2p", "rocklobster", "diagrom"):
                cmd.append("--amiga-no-opt")
            if args.project == "femu":
                cmd.append("--amiga-opt-speed" if name == "femu.asm" else "-m68881")
            if args.project == "haujobb":
                cmd.append("-m68881")
            if args.project in ("symphonie", "atari800"):
                cmd.append("--amiga-phx-branches")
            if args.project in ("alpine", "blockyskies"):
                cmd.append("--amiga-esc")
            if args.project == "adoom-sound":
                cmd.extend(["--amiga-devpac", "--amiga-assign=devpac=" + folder.as_posix()])
            if args.project == "tdw":
                cmd.extend(["--amiga-no-opt", "--amiga-kick1-hunks", args.out / "nocase.s"])
            if args.project == "planartunnel":
                cmd.extend(["--amiga-devpac", "--amiga-kick1-hunks", "--amiga-esc"])
            if args.project in ("vernon", "menace", "amigameboy", "egregious", "amimsx", "amipcengine", "amimastergear"):
                cmd.append("--amiga-devpac")
                if source.name.lower() in ("ccgame_start.s", "datastorm400.s"):
                    cmd.append("--amiga-org-stream")
            if args.project in ("code198x", "darko-kick1"):
                cmd.append("--amiga-kick1-hunks")
            if args.project == "jst":
                cmd.extend(["--amiga-kick1-hunks", "--amiga-no-opt"])
            if args.project == "mixer":
                cmd.append("--amiga-kick1-hunks")
                if cpu == "68010":
                    cmd.append("--amiga-no-opt")
            if (args.project in ("parcade", "devpac", "devpac-context", "devpac-adjusted", "coppi", "coppi-extra")
                    and not args.phx_opt and not args.opt_speed):
                cmd.append("--amiga-no-opt")
            if args.project in ("identify", "xsysinfo"):
                cmd.extend(["--amiga-esc", "--amiga-small-code", "--amiga-opt-speed"])
            elif (args.opt_speed or hippo or args.project in ("adoom-c2p-compat", "mediapoint", "rcman", "tom", "code198x", "ab3di")
                  or args.project in ("lessons", "lessons-compat", "boing")
                  or args.project in ("blockyskies", "alpine", "haujobb", "symphonie", "resid", "fat95",
                                      "t7d", "t7d-examples", "t7d-demos")
                  or (args.project == "mixer" and cpu != "68010")):
                cmd.append("--amiga-opt-speed")
            if args.project == "identify":
                # vasm also searches the source file's directory.
                cmd.append("-I" + str(source.parent))
            if args.project in ("adoom", "doomattack", "ldos", "resid"):
                cmd.append("--amiga-phx-branches")
            if args.project == "ahi":
                cmd.append("--amiga-kick1-hunks")
            if args.project == "defender":
                cmd.append("--amiga-spaces")
                cmd.append("--amiga-devpac" if name.startswith("original/") else "--amiga-opt-speed")
            if args.project in ("doomattack", "inflate", "ahi"):
                cmd.append("--amiga-spaces")
            if args.project in ADOOM_PHX:
                cmd.extend(["--amiga-sdreg=4", "--amiga-phx-branches"])
            if args.volamos:
                cmd.append("--amiga-phxass=" + ("nrqbpsmd" if args.project == "ahi" else mode))
            elif args.phx_opt:
                cmd.append("--amiga-phx-opt")
            if args.project in ("amimsx", "amipcengine"):
                cmd.append(args.out / "nocase.s")
            for item in defines:
                cmd.extend(["--defsym", item])
        elif not args.reference:
            continue
        else:
            cmd = [args.reference, "-quiet", "-Fhunk"]
            if args.project == "swaptro":
                cmd.extend(["-devpac", "-nocase"] if mode == "ks13"
                           else ["-ldots", "-no-opt", "-wfail"])
            if args.project == "aoc23":
                cmd.extend(["-spaces", "-esc"])
            if args.project == "vecto":
                cmd.extend(["-x", "-opt-allbra"])
            if args.project == "swo":
                cmd.append("-nosym")
            if args.project == "desire-fm":
                cmd.extend(["-opt-fconst", "-nowarn=62", "-x", "-linedebug"])
            if args.project == "sakura" and cwd.name == "RAWImageView":
                data = source.read_bytes()
                if data.startswith(bytes.fromhex("f9faf9fa")):
                    data = data[44:]
                source = folder / "reference.s"
                source.write_bytes(data.replace(b"ram:", b""))
            if args.project in SHAPE:
                cmd.extend(["-phxass", "-x", "-noesc"])
                if name in SHAPE_FIXED:
                    cmd.append("-no-opt")
                elif name == "src/MacEmulExtFS.asm":
                    cmd.append("-nowarn=62")
            if args.project == "kalms":
                cmd.append("-no-opt")
            elif args.project in ("coppi", "coppi-extra"):
                cmd.extend(["-linedebug", "-devpac"])
            elif kind == "devpac" or args.project in ("parcade", "devpac-context", "devpac-adjusted"):
                cmd.append("-devpac")
            elif args.project == "vamigats":
                if not trace:
                    cmd.append("-no-opt")
                if spaces:
                    cmd.append("-spaces")
                if name.startswith("FPU/"):
                    cmd.append("-m68881")
            elif args.project == "alkis":
                cmd.append("-esc")
            elif args.project in ("fa18", "pt4-compat"):
                cmd.extend(["-no-opt", "-kick1hunks", "-nosym"])
            elif args.project == "storm":
                cmd.append("-no-opt")
                data = source.read_bytes()
                if b"#$." in data:
                    # vasm requires contiguous raw bits and architectural sizes.
                    data = re.sub(rb"#\$\.([\da-fA-F]{8})(?:\.([\da-fA-F]{8}))?",
                                  rb"#$\1\2", data)
                    data = re.sub(rb"(fneg|fmove)\.s(\s+fp\d(?:,fp\d)?\s*$)",
                                  rb"\1.x\2", data, flags=re.M)
                    source = folder / "vasm-compat.s"
                    source.write_bytes(data.replace(b"fboge.b", b"fboge.w"))
            elif args.project == "fat95":
                cmd.append("-nosym")
                if name == "src/fat95.s":
                    cmd.extend(["-kick1hunks", "-opt-allbra"])
            elif args.project == "inflate":
                cmd.append("-spaces")
            elif args.project == "mixer":
                cmd.extend(["-nowarn=62", "-kick1hunks", "-allmp"])
                if cpu == "68010":
                    cmd.append("-no-opt")
            elif args.project in ("adebug", "adebug-compat"):
                cmd.extend(["-ldots", "-allmp", "-opt-allbra"])
                if args.project == "adebug-compat":
                    cwd = args.out / "vasm-src"
                    source = cwd / name
            elif args.project == "winstalls":
                cmd.extend(["-ignore-mult-inc", "-nosym", "-opt-allbra", "-opt-clr",
                            "-opt-lsl", "-opt-nmoveq", "-opt-pea", "-opt-size",
                            "-opt-st", "-ldots"])
            elif args.project == "sonnet":
                cmd.append("-allmp")
            elif args.project in ("wtools", "hrtmon"):
                if args.project == "wtools":
                    cmd.append("-wfail")
                cmd.extend(["-ignore-mult-inc", "-nosym", "-opt-allbra", "-opt-clr",
                            "-opt-lsl", "-opt-movem", "-opt-nmoveq", "-opt-pea",
                            "-opt-size", "-opt-st"])
            elif args.project == "resource":
                cmd.extend(["-ldots", "-nosym", "-opt-clr", "-opt-lsl",
                            "-opt-nmoveq", "-opt-pea", "-opt-size", "-opt-allbra"])
            elif args.project == "jst":
                cmd.extend(["-x", "-no-opt", "-nosym", "-kick1hunks"])
            elif args.project == "luett":
                cmd.extend(["-wfail", "-x", "-kick1hunks"])
            elif args.project in ("xsysinfo", "identify"):
                cmd.extend(["-esc", "-sc"])
            elif args.project == "uade":
                cmd.extend(["-ldots", "-opt-allbra"])
            elif ambermoon:
                cmd.extend(["-nosym", "-kick1hunks", "-keepempty", "-no-opt"])
                if name == "AMBERMOON.S":
                    cmd.append("-align")
            elif args.project == "ab3d2":
                cmd.extend(["-linedebug", "-chklabels", "-align"])
            elif args.project == "blockyskies":
                cmd.extend(["-esc", "-allmp"])
            elif args.project == "alpine":
                cmd.append("-esc")
            elif args.project == "defender":
                cmd.extend(["-ldots", "-spaces"])
                if name.startswith("original/"):
                    cmd.extend(["-linedebug", "-devpac"])
            elif args.project == "prevue":
                cmd.append("-linedebug")
            elif args.project in ("amigameboy", "amimsx", "amipcengine", "amimastergear"):
                cmd.append("-devpac")
                if not name.startswith("hybrid/"):
                    cmd.append("-nocase")
            elif args.project == "adoom-sound":
                cmd.append("-devpac")
                # Hosted vasm cannot resolve an Amiga volume path.
                data = source.read_bytes().replace(b"devpac:system.gs", b'"system.gs"')
                source = folder / "reference.s"
                source.write_bytes(data)
            elif args.project == "tdw":
                cmd.extend(["-no-opt", "-nocase", "-kick1hunks"])
            elif args.project == "planartunnel":
                cmd.extend(["-devpac", "-kick1hunks", "-esc"])
            elif args.project in ("vernon", "menace", "egregious"):
                cmd.append("-devpac")
            elif args.project in ("chunky3d", "realtime3d", "monochrome"):
                cmd.append("-nosym")
            elif args.project == "boing":
                cmd.append("-linedebug")
            elif args.project == "knightmare":
                cmd.extend(["-ignore-mult-inc", "-nowarn=2047"])
            elif args.project in ("darko", "darko-kick1"):
                cmd.append("-nosym" if args.project == "darko" else "-kick1hunks")
            elif args.project == "code198x":
                cmd.append("-kick1hunks")
            elif args.project in ("playsid", "resid"):
                cmd.extend(["-kick1hunks", "-nosym"])
                if args.project == "playsid":
                    cmd.append("-showcrit")
            elif hippo:
                cmd.extend(["-kick1hunks", "-nosym"])
            elif args.project == "rocklobster":
                cmd.extend(["-x", "-maxerrors=50", "-no-opt", "-align", "-phxass"])
            elif args.project in ("haujobb-c2p", "diagrom"):
                cmd.append("-no-opt")
            elif args.project == "haujobb":
                cmd.append("-m68882")
            elif args.project == "ldos":
                cmd.append("-opt-allbra")
            elif args.project in ("t7d-examples", "t7d-demos"):
                cmd.append("-opt-speed")
            elif args.project == "chalamet" and name.endswith("/Rubber_Vektors.s"):
                # NOCASE follows the first RS definitions in the source.
                cmd.append("-nocase")
            elif args.project == "femu":
                if name != "femu.asm":
                    cmd.append("-m68881")
            elif args.project not in (*SHAPE, "vecto", *PLAIN_HUNK, "mon-compat", "swaptro", "desire-fm", "sakura", "circumvent", "moon70", "chalamet", "ramjam-compat", "ramjam", "zero", "ptplayer", "leonardo", "leonardo-compat", "jetpac", "scoopex", "playground",
                                      "playground-compat", "utils", "utils-compat", "sample", "hagen", "hagen-compat", "t7d", "mediapoint", "rcman", "tom", "ab3di",
                                     "lessons", "lessons-compat"):
                cmd.append("-phxass")
            if args.project in ("adoom", "doomattack"):
                cmd.extend(["-nosym", "-ldots"])
            if args.project == "doomattack":
                cmd.extend(["-warncomm", "-spaces"])
            elif args.project == "adoom":
                cmd.append("-linedebug")
            if args.project != "identify":
                up = (args.project == "sonnet"
                      or (args.project in ("doomattack", "xsysinfo") and cpu == "68020"))
                cmd.append("-m68020up" if up else "-m" + cpu)
            cmd.extend("-D" + item for item in defines)
        if kind == "reference" and args.volamos:
            cmd = native_phxass(args, root, source, folder, mode, defines=defines,
                                includes=includes, cpu=cpu)
        else:
            if args.project == "uade":
                tree = root if kind == "gas" else args.out / "vasm-src"
                source = tree / name
                cwd = source.parent
                includes = [cwd, args.extra_include[0], args.ndk, *args.extra_include[1:],
                            tree / "score", tree / "players/tracker/common", cwd.parent / "include"]
                if cwd.name == "artofnoise":
                    if kind == "reference":
                        cmd.append("-nocase")
                    else:
                        cmd.append(args.out / "nocase.s")
            if (args.project in ("lessons", "lessons-compat") and source.stem.lower()
                    in ("lezione11g2", "lezione11g3", "lezione11g6", "lezione11h3")):
                # These copper-list examples mix case in numeric constants.
                cmd.append("-nocase" if kind == "reference" else args.out / "nocase.s")
            if args.project == "pt4-compat" and kind == "reference":
                # vasm 2.0f rejects <> in five build assertions. Preserve
                # <> bytes in strings and comments elsewhere in this tree.
                cwd = folder / "vasm-src"
                for sub in ("src", "include"):
                    shutil.copytree(root / sub, cwd / sub)
                shutil.copyfile(source, cwd / name)
                source, includes = cwd / name, [cwd]
                for file, count in (("include/pt_structs.i", 9), ("src/data/bss.asm", 1)):
                    path = cwd / file
                    original = path.read_bytes()
                    data = re.sub(rb"(?im)^[ \t]+IF[ \t]+[^;\r\n]*",
                                  lambda m: m[0].replace(b"<>", b"!="), original)
                    if original.count(b"<>") - data.count(b"<>") != count:
                        raise ValueError(f"{path} assertion count changed")
                    path.write_bytes(data)
            if args.project in ("tom", "hagen", "hagen-compat"):
                if args.project != "tom" and (b"packedsongformat" in source.read_bytes()
                                              or name.startswith("Zoom-Scroller2/")):
                    # PRORunner options and Hoehe/hoehe differ in case.
                    cmd.append("-nocase" if kind == "reference" else args.out / "nocase.s")
                if args.project == "tom" and source.name in ("LightPaint.S", "LightPaint2.S"):
                    cmd.append("-nocase" if kind == "reference" else args.out / "nocase.s")
                if kind == "reference":
                    tree = args.out / "vasm-src"
                    source = tree / name
                    if not source.exists():
                        result[kind] = dict(status="binary", ok=False)
                        continue
                    if args.project in ("hagen", "hagen-compat"):
                        includes = [source.parent, tree, tree / "Makros",
                                    tree / "Argon-ShootEmUp-Game/old", cwd, *includes]
                    else:
                        includes = [source.parent, tree, cwd, root, args.ndk]
            if args.project in ("hagen", "hagen-compat"):
                includes = [args.out / kind, *includes, root / "Argon-ShootEmUp-Game",
                            root / "Beast-Scroller/med-res", root / "Argon-ShootEmUp-Game/old/raw"]
            if args.project in ("zero", "ramjam", "ramjam-compat") and kind == "reference":
                cwd = args.out / "reference"
                source = cwd / name
                includes = [cwd, source.parent]
            if args.project == "ramjam-compat":
                # Only these listings mix case in references to local definitions.
                if name.lower() in ("ramjam_sorgenti3d01/3d1/rotation.s",
                                    "ramjam_sorgenti3d02/3dstars1.s"):
                    cmd.append("-nocase" if kind == "reference" else args.out / "nocase.s")
                if kind == "gas":
                    cmd.append("--amiga-opt-speed")
                includes.extend([cwd / "RamJam_Sorgenti07/Include", cwd / "RamJam_Sorgenti07"])
                if kind == "reference":
                    cmd.append("-ldots")
            if args.project == "playground-compat" and kind == "reference":
                source = args.out / "reference" / name
                includes = [args.out / "reference", *includes]
                if source.name.lower() in ("darkroom.s", "dotsmania.s"):
                    cmd.append("-ldots")
            if args.project == "scoopex" and name.startswith("ASMSKOOL1-47/"):
                cmd.append("-nocase" if kind == "reference" else args.out / "nocase.s")
                # The three palette files use NUL as the record separator.
                if kind == "reference" and name.lower().endswith(".copper.s"):
                    data = source.read_bytes().rstrip(b"\x1a").replace(b"\0", b"\n")
                    source = folder / "palette.s"
                    source.write_bytes(data)
            if kind == "reference" and args.project == "leonardo-compat":
                data = leonardo_reference(source.read_bytes())
                source = folder / "manx.s"
                source.write_bytes(data)
            cmd.extend("-I" + p.as_posix() for p in includes)
            if kind == "reference" and args.project == "utils-compat" and name.startswith("fblit_source/"):
                source = args.out / "vasm-src" / name
                cwd = source.parent
            if (kind == "reference" and args.project == "menace"
                    and name == "AmigaFormat/ArticleFiles/Part7/MENACE.S"):
                # Hosted vasm has no current Amiga volume.
                data, count = re.subn(rb'(?im)(\b(?:incbin|include)[ \t]+):',
                                      rb'\1', source.read_bytes())
                if count != 9:
                    raise ValueError("unexpected Menace volume paths")
                source = folder / "volume.s"
                source.write_bytes(data)
            if kind == "reference" and args.project == "hippo-compat":
                # vasm 2.0f rejects <>. Change only these five assertions in
                # a private reference copy, never in the input seen by GAS.
                data, count = re.subn(rb"(?im)^([ \t]*if[ \t]+\w+)<>",
                                      rb"\1!=", source.read_bytes())
                if count != 5:
                    raise ValueError("expected five HippoPlayer comparisons")
                source = folder / "vasm-compat.s"
                source.write_bytes(data)
            cmd.extend(["-o", obj, source])
        with (folder / (kind + ".log")).open("wb") as log:
            try:
                status = subprocess.run(cmd, cwd=cwd, timeout=30 if hippo else 10,
                                        stdout=log, stderr=subprocess.STDOUT).returncode
            except subprocess.TimeoutExpired:
                status = "timeout"
        result[kind] = dict(status=status, ok=status == 0 and obj.is_file()
                            and obj.stat().st_size > 0)
        if kind == "reference" and args.project_ld and args.project in ("knightmare", "volamos-libs"):
            # The project's build uses vlink. Compare the two objects with
            # the same GNU linker so differences are attributable to GAS.
            load = runpy.run_path(str(Path(__file__).with_name("amiga-mot-compare.py")))["load_image"]
            images = []
            for tool in ("gas", "reference"):
                exe = folder / (tool + ".exe")
                subprocess.run([args.project_ld, "--unique", "-s", "-o", exe,
                                folder / (tool + ".o")], timeout=15, check=True)
                images.append(load(exe))
            if args.project == "volamos-libs":
                suffix = ("", "_nullret", "_refuse", "_keep")[int(defines[0].split("=")[1])]
                if images[0] != load(root / (source.stem + suffix)):
                    raise ValueError(f"{key} differs from archived library")
                print(key, "archived library matched")
            if images[0] != images[1]:
                raise ValueError(f"{key} GNU ld load images differ")
            print(key, "GNU ld load images matched")
        elif (kind == "reference" and args.project_ld and args.project not in ("vecto", "mon-compat", "desire-fm")
              and name != "resid-68k.s"
              and (args.project != "zero" or name == "ch18/zero.s")
              and (args.project != "menace" or name == "Source/MENACE.S")):
            exe = folder / "reference.exe"
            cmd[cmd.index("-Fhunk")] = "-Fhunkexe"
            if args.project == "boing":
                cmd[cmd.index("-linedebug")] = "-nosym"
            elif args.project in (*PLAIN_HUNK, "swaptro", "sakura", "tdw", "adoom-sound", "zero", "menace", "amigameboy", "egregious", "amimsx", "amipcengine", "amimastergear"):
                cmd.insert(1, "-nosym")
            cmd[cmd.index(obj)] = exe
            with (folder / "executable.log").open("wb") as log:
                subprocess.run(cmd, cwd=cwd, timeout=15, check=True,
                               stdout=log, stderr=subprocess.STDOUT)
                target = folder / "gas.exe"
                subprocess.run([args.project_ld, "--unique", "-s", "-o", target, folder / "gas.o"],
                               timeout=15, check=True, stdout=log, stderr=subprocess.STDOUT)
            if args.project == "swaptro":
                load = runpy.run_path(str(Path(__file__).with_name("amiga-mot-compare.py")))["load_image"]
                archive = root / ("6_ks13" if mode == "ks13" else "6")
                for image in (target, exe):
                    check_swaptro(load, image, archive, mode == "ks13")
            elif args.project in ("swo", "loop-players"):
                load = runpy.run_path(str(Path(__file__).with_name("amiga-mot-compare.py")))["load_image"]
                archive = root / "magsys" if args.project == "swo" else cwd / cwd.name
                if exe.read_bytes() != archive.read_bytes() or load(target) != load(archive):
                    raise ValueError(f"{key} load image differs from archive")
                print(key, "archived load image matched")
            elif args.project == "tdw":
                for image in (target, exe):
                    check_tdw(image, cwd.parent)
            elif target.read_bytes() != exe.read_bytes():
                if (args.project not in (*PLAIN_HUNK, "wtools", "sakura", "adoom-sound", "planartunnel", "amimsx", "amipcengine", "amimastergear", "prevue", "egregious", "amigameboy", "chunky3d", "realtime3d", "zero", "monochrome", "menace", "darko", "darko-kick1")
                        and name not in ("src/dd.s", "AMBERMOON.S", "Protracker.asm", "src/boing.s")):
                    raise ValueError(f"{key} stripped executable differs")
                compare = Path(__file__).with_name("amiga-mot-compare.py")
                load = runpy.run_path(str(compare))["load_image"]
                if load(target) != load(exe):
                    raise ValueError(f"{key} load image differs")
                print(key, "load image matched despite file encoding or symbol differences")
            else:
                print(key, target.stat().st_size, "executable bytes matched")
    if args.project == "startup":
        cmd = native_phxass(args, root, source, folder, mode, executable=True)
        with (folder / "executable.log").open("wb") as log:
            subprocess.run(cmd, cwd=root, timeout=15, check=True,
                           stdout=log, stderr=subprocess.STDOUT)
    return key, result


def fixed_image(args, root, name, cpu):
    src = root / name
    folder = args.out / name
    folder.mkdir(parents=True)
    obj, raw, ref = (folder / f for f in ("gas.o", "gas.bin", "reference.bin"))
    tom = args.project in ("tom-flat", "scoopex-flat")
    fold = tom and src.name != "tut7.S"
    playground = args.project == "playground-flat"
    modes = ["--amiga-opt-speed" if tom or playground else "--amiga-devpac"]
    if args.project == "ap040-flat":
        modes = ["--amiga-no-opt"]
    relax = playground and src.parent.name.lower() == "melonsf2"
    if playground:
        modes.extend(playground_flags(args.out))
        if relax:
            modes.append("--amiga-phx-branches")
    subprocess.run([args.assembler, "--amiga-mot", *modes, "--amiga-org",
                    "-l", "-m" + cpu, "-o", obj, *([args.out / "nocase.s"] if fold else []),
                    src], cwd=src.parent, check=True, timeout=30)
    listing = subprocess.check_output([args.objdump, "-tr", obj], text=True, timeout=30)
    start = re.search(r"^(\w+)\s+g\s+\*ABS\*.* __amiga_org_start$", listing, re.I | re.M)
    end = re.search(r"^(\w+)\s+g\s+(\S+).* __amiga_org_end$", listing, re.I | re.M)
    if not start or not end:
        raise ValueError(f"{name} lacks origin bounds")
    section = re.escape(end[2])
    for block in listing.split("RELOCATION RECORDS")[1:]:
        if not re.fullmatch(rf"FOR \[{section}\]:\s+OFFSET\s+TYPE\s+VALUE"
                            rf"(?:\s+\w+\s+RELOC32\s+{section})*", block.strip()):
            raise ValueError(f"{name} requires additional relocation")
    subprocess.run([args.objcopy, "-O", "binary", obj, raw], check=True, timeout=30)
    lo, hi = int(start[1], 16), int(end[1], 16)
    data = raw.read_bytes()
    if lo > hi or not 0 <= len(data) - hi < 4:
        raise ValueError(f"{name} invalid origin bounds")
    image = data[lo:hi]
    if playground:
        prefix = re.search(r"^(\w+)\s+g\s+\S+.* __amiga_org_prefix_end$", listing, re.I | re.M)
        if not prefix or int(prefix[1], 16) != 6 or data[:6] != b"\x4e\xf9" + lo.to_bytes(4, "big"):
            raise ValueError(f"{name} lacks a matching jump to its origin")
        image = data[:6] + image
    raw.write_bytes(image)
    if args.reference:
        ref_flags = (["-nocase"] if fold else []) if tom else ["-devpac"]
        if args.project == "ap040-flat":
            ref_flags = ["-no-opt"]
        ref_src = args.out / "vasm-src" / name if tom else src
        if playground:
            ref_flags = ["-I" + (args.out / "reference").as_posix()]
            ref_src = args.out / "reference" / name
            if relax:
                ref_flags.append("-opt-allbra")
        # The AP040 testbench loads a continuous image including ORG gaps.
        layout = [] if args.project == "ap040-flat" else ["-coalesced"]
        subprocess.run([args.reference, "-quiet", "-Fbin", *layout, "-m" + cpu,
                        *ref_flags, "-o", ref, ref_src],
                       cwd=src.parent, check=True, timeout=30)
        if image != ref.read_bytes():
            raise ValueError(f"{name} raw bytes differ")
    print(name, len(image), "bytes", "matched" if args.reference else "assembled")


def adoom_midi(args, root):
    """Check the bank layout with deterministic stand-ins for missing audio."""
    src = root / "MIDI_Instruments.s"
    text = src.read_text(encoding="ascii")
    records = re.findall(r"(?m)^(\w+)\s+INSTR\s+(\d+),(\d+),(\d+),(m[ip]_\d+)$", text)
    if len(records) != 174 or len({r[4] for r in records}) != len(records):
        raise ValueError("unexpected ADoom instrument list")
    raw = args.out / "DAMNED" / "raw"
    raw.mkdir(parents=True)
    # 128 instruments, seven empty slots, and 47 percussion slots.
    expected = bytearray(182 * 4)
    expected.extend(b"\x4e\x71" * 4)
    offsets = {}
    for index, (label, loop, size, pitch, name) in enumerate(records, 1):
        offsets[label] = len(expected)
        expected.extend(struct.pack(">I5H", 11025, int(loop), 0, int(size), 0, int(pitch)))
        sample = bytes([index]) * int(size)
        (raw / name).write_bytes(sample)
        expected.extend(sample)
        if len(expected) % 2:
            expected.append(0)
        if len(expected) % 4:
            expected.extend(b"\x4e\x71")
    names = re.findall(r"(?m)^\s*dc\.l\s+(\w+)-InstrBase", text)
    if len(names) != 175 or set(names) != set(offsets):
        raise ValueError("unexpected ADoom offset table")
    for i, name in enumerate(names):
        slot = i if i < 128 else i + 7
        struct.pack_into(">I", expected, slot * 4, offsets[name])

    pre = args.out / "preamble.s"
    pre.write_text("ASEG macro\n org 0\n endm\nOBJFILE macro\n endm\n")
    obj = args.out / "bank.o"
    bank = args.out / "bank.bin"
    subprocess.run([args.assembler, "--amiga-mot", "--amiga-org-stream", "--amiga-no-opt",
                    "--amiga-assign=devpac=" + args.out.as_posix(), "-m68000",
                    "-o", obj, pre, src], cwd=args.out, check=True, timeout=30)
    subprocess.run([args.objcopy, "-O", "binary", obj, bank], check=True, timeout=30)
    if bank.read_bytes() != expected:
        raise ValueError("GAS bank differs from calculated records")
    if args.reference:
        ref = args.out / "reference.s"
        ref.write_text(text.replace("ASEG", "org 0").replace("OBJFILE", ";OBJFILE")
                       .replace("DEVPAC:DAMNED/raw", "DAMNED/raw/")
                       .replace("\tdl\t", "\tdc.l\t").replace("\tdw\t", "\tdc.w\t"))
        binary = args.out / "reference.bin"
        subprocess.run([args.reference, "-quiet", "-Fbin", "-m68000", "-o", binary, ref],
                       cwd=args.out, check=True, timeout=30)
        if binary.read_bytes() != expected:
            raise ValueError("reference bank differs from calculated records")
    print(len(records), "synthetic samples,", len(expected), "bank bytes verified")


def compare_linked_group(args, program, group):
    files = []
    for kind in ("gas", "reference"):
        objects = [args.out / key / (kind + ".o") for key in group]
        exe = args.out / (program + "." + kind)
        subprocess.run([args.project_ld, "-s", "-o", exe, *objects], check=True, timeout=30)
        files.append(exe.read_bytes())
    if files[0] != files[1]:
        raise ValueError(f"{program} GNU ld files differ")
    print(program, len(files[0]), "linked bytes matched")
    return files[0]


def checked_boot_image(boot):
    """Insert the boot block checksum with end-around carry."""
    if len(boot) < 1024 or boot[4:8] != bytes(4):
        raise ValueError("expected a boot block with an empty checksum field")
    total = sum(struct.unpack(">256I", boot[:1024]))
    while total >> 32:
        total = (total & 0xffffffff) + (total >> 32)
    return boot[:4] + struct.pack(">I", total ^ 0xffffffff) + boot[8:]


def flat_binary(args, cwd, name, cpu, gas_flags, ref_flags, folder=None, *, origin=None):
    folder = folder or args.out
    stream = "--amiga-org-stream" in gas_flags
    markers = []
    if not stream or origin is not None:
        marker = folder / "end.s"
        marker.write_text(" xdef __amiga_flat_end\n__amiga_flat_end:\n")
        markers.append(marker)
    base = folder / Path(name).stem
    obj, raw, ref = (base.with_suffix(ext) for ext in (".o", ".raw", ".ref"))
    subprocess.run([args.assembler, "--amiga-mot", *gas_flags,
                    "-m" + cpu, "-l", "-o", obj, name, *markers],
                   cwd=cwd, check=True, timeout=30)
    listing = subprocess.check_output([args.objdump, "-tr", obj],
                                      text=True, timeout=30)
    symbol = r"bin\s+.* __amiga_org_end" if stream else r"CODE\s+.* __amiga_flat_end"
    if origin is not None:
        symbol = r"\*ABS\*\s+.* __amiga_flat_end"
    end = re.search(r"^([0-9a-fA-F]+)\s+g\s+" + symbol + "$", listing, re.MULTILINE)
    # At origin zero the only supported fixups are absolute references
    # to the same code section. Their addends are already in the bytes.
    relocations = listing.split("RELOCATION RECORDS")[1:]
    if stream and relocations:
        raise ValueError(f"{name} has unresolved stream relocations")
    if not end or any(not re.fullmatch(r"FOR \[CODE\]:\s+OFFSET\s+TYPE\s+VALUE"
                                        r"(?:\s+[0-9a-fA-F]+\s+RELOC32\s+CODE)*",
                                        block.strip()) for block in relocations):
        raise ValueError(f"{name} needs one flat code payload")
    subprocess.run([args.objcopy, "-O", "binary", obj, raw],
                   check=True, timeout=30)
    # Hunk sizes include longword padding. Never strip actual trailing
    # NOPs or zeros, or use the reference length to truncate GAS output.
    data = raw.read_bytes()
    size = int(end[1], 16) - (origin or 0)
    if not 0 <= len(data) - size < 4:
        raise ValueError(f"{name} has unexpected section padding")
    if args.reference:
        subprocess.run([args.reference, "-quiet", "-Fbin", *ref_flags,
                        "-m" + cpu, "-o", ref, name],
                       cwd=cwd, check=True, timeout=30)
        if data[:size] != ref.read_bytes():
            raise ValueError(f"{name} raw bytes differ")
    result = data[:size]
    raw.write_bytes(result)
    print(name, size, "bytes", "matched" if args.reference else "assembled")
    return result


def stage_haujobb(args, root):
    """Build the INCBIN payloads in a private copy of wos."""
    if args.out.is_relative_to(root):
        raise ValueError("stage outside the source tree")
    stage = args.out / "wos"
    shutil.copytree(root, stage)
    sub = stage / "sub"
    for name, cpu, _ in cases("haujobb-c2p", sub, None):
        data = flat_binary(args, sub, name, cpu, ["--amiga-no-opt"], ["-no-opt"])
        (sub / name).with_suffix(".bin").write_bytes(data)
    return stage


def main():
    p = argparse.ArgumentParser(description=__doc__)
    subdir = {**dict.fromkeys(SHAPE, "."), "vecto": ".", **PLAIN_HUNK, "swo": ".", "wtools": ".", "mon-compat": ".", "swaptro": "dec", "desire-fm": ".", "sakura": "ASM", "volamos-libs": "fixtures", "ahi": ".", **dict.fromkeys(ADOOM_PHX, "adoom_src"), "adoom-sound": "adoom_src", "adoom-midi": "adoom_src", "adoom-c2p-compat": "adoom_src", "adoom": "adoom_src", "doomattack": "gnudoom", "devpac": "Include", "devpac-phx": "Include", "devpac-context": "Include", "devpac-adjusted": "Include",
              "sample": ".", "hagen": "Sources", "hagen-compat": "Sources", "storm": ".", "fa18": "original", "fa18-flat": "original",
              "rcman": "Assembler",
              "tom": "SOURCES", "tom-flat": "SOURCES",
              "vernon": ".", "vernon-flat": ".",
              "code198x": "commodore-amiga",
              "ab3di": ".",
              "jetpac": "assets", "scoopex": ".", "scoopex-flat": ".", "playground": ".",
              "c0man-flat": ".", "mental-flat": ".", "cpm-flat": ".", "playground-flat": ".", "playground-compat": ".",
              "leonardo": ".", "leonardo-compat": ".",
              "utils": ".", "utils-compat": ".",
              "renestraub-boot": ".", "defender": ".", "amimsx": ".", "amipcengine": ".", "tdw": "tdw-intro-1", "planartunnel": ".", "amimastergear": "src", "amigameboy": "src", "egregious": ".", "prevue": ".",
              "circumvent": ".", "moon70": ".", "nova68": "rom", "chalamet": ".", "ramjam-compat": "src", "ramjam": "src", "chunky3d": ".", "realtime3d": ".", "zero": "code", "atari800": "amiga68k", "ap040-flat": "tb", "femu": "src", "ptplayer": ".", "menace": ".", "monochrome": ".",
              "knightmare": ".", "boing": ".", "darko": ".", "darko-kick1": ".",
              "pt4-compat": ".",
              "lessons": "DISKS", "lessons-compat": "DISKS",
              "kalms": "player/vendor/kalms-c2p",
              "coppi": "ASM/sources/amiga_game_prog_assembly",
              "coppi-extra": "ASM/sources/amiga_game_prog_assembly",
              "mediapoint": ".", "alkis": ".", "vamigats": ".", "ebooks": ".",
              "luett": ".", "identify": ".", "xsysinfo": ".",
              "parcade": "Source", "agaos": ".", "mixer": ".", "jst": "src", "ldos": "demo",
              "uade": "amigasrc", "ambermoon": "AmbermoonSource/src", "ambermoon-19": "AmbermoonSource/src",
              "ab3d2": "ab3d2_source", "blockyskies": "game", "alpine": ".", "startup": ".", "haujobb": "wos", "symphonie": ".",
              "haujobb-c2p": "wos/sub", "hippo": ".", "hippo-compat": ".",
              "playsid": ".", "resid": "resid-68k", "t7d": "framework", "t7d-examples": ".",
              "t7d-demos": ".", "rocklobster": "demo", "rocklobster-flat": "demo", "resource": ".", "hrtmon": ".", "diagrom": ".", "sonnet": ".", "winstalls": ".",
              "adebug": "src", "adebug-compat": "src", "inflate": "inflate", "fat95": "."}
    p.add_argument("project", choices=subdir)
    p.add_argument("--sample-cpu", default="68000")
    p.add_argument("--project-ld", "--resid-ld", type=Path, help="link reSID, Ambermoon or fat95")
    p.add_argument("--objdump", type=Path, help="extract flat binaries with --objcopy")
    p.add_argument("--objcopy", type=Path, help="extract flat binaries with --objdump")
    p.add_argument("--opt-speed", action="store_true",
                   help="enable MOVEQ/ADD constant synthesis (changes flags)")
    p.add_argument("--phx-opt", action="store_true",
                   help="enable optional instruction rewrites, including CCR changes")
    p.add_argument("assembler", type=Path)
    p.add_argument("checkout", type=Path)
    p.add_argument("out", type=Path)
    p.add_argument("--reference", type=Path,
                   help="local vasmm68k_mot, or native PhxAss with --volamos")
    p.add_argument("--volamos", type=Path, help="run native PhxAss, or the linked parser test for vecto")
    p.add_argument("--ndk", type=Path)
    p.add_argument("--extra-include", type=Path, action="append", default=[],
                   help="additional project include root (repeatable)")
    p.add_argument("--locale", type=Path, help="identify FlexCat output directory")
    args = p.parse_args()
    if args.project in ("volamos-libs", "startup", *ADOOM_PHX, "ahi", "devpac-phx") and not args.volamos:
        p.error(f"{args.project} requires --volamos")
    # Vecto uses a host reference assembler. Only the test runs on AmigaOS.
    parser_runner = None
    if args.project == "vecto" and args.volamos:
        if not args.project_ld:
            p.error("vecto with --volamos requires --project-ld")
        parser_runner = args.volamos.resolve(strict=True)
        args.volamos = None
    if args.volamos and (args.project not in ("volamos-libs", "agaos", "startup", *ADOOM_PHX, "ahi", "devpac-phx") or not args.reference):
        p.error("--volamos requires volamos-libs, agaos, ahi, adoom-phx, adoom-phx-xref, devpac-phx or startup and --reference pointing at native PhxAss")
    if args.project == "devpac-context" and not args.extra_include:
        p.error("devpac-context requires --extra-include with devices/ahi.i")
    if args.project not in ("aoc23", "c0man-flat", "visitor", "cfd", "mental-flat", "cpm-flat", "swaptro", "desire-fm", "volamos-libs", "tdw", "adoom-midi", "adoom-c2p-compat", "devpac-phx", "devpac-adjusted", "devpac-context", "renestraub-boot", "defender", "amimsx", "amipcengine", "amimastergear", "prevue", "amigameboy", "egregious", "nova68", "ramjam-compat", "ramjam", "chunky3d", "realtime3d", "zero", "atari800", "ap040-flat", "femu", "ptplayer", "monochrome", "jetpac", "scoopex", "scoopex-flat", "playground-flat", "devpac", "startup", "rocklobster-flat", "resource", "diagrom",
                            "tom-flat", "vernon-flat", "knightmare", "darko", "darko-kick1", "code198x", "ab3di", "pt4-compat", "lessons", "lessons-compat",
                            "winstalls", "inflate", "fat95", "ambermoon", "ambermoon-19",
                            "storm", "fa18", "fa18-flat", "ebooks", "coppi", "coppi-extra") and not args.ndk:
        p.error("--ndk is required for application probes")
    args.extra_include = [p.resolve(strict=True) for p in args.extra_include]
    for key in ("assembler", "reference", "ndk", "locale", "volamos", "objdump", "objcopy"):
        path = getattr(args, key)
        if path:
            setattr(args, key, path.resolve(strict=True))
    if args.project_ld:
        if (args.project not in ("vecto", *PLAIN_HUNK, "swo", "wtools", "mon-compat", "swaptro", "desire-fm", "sakura", "volamos-libs", "tdw", "adoom-sound", "planartunnel", "amimsx", "amipcengine", "amimastergear", "prevue", "egregious", "amigameboy", "chunky3d", "realtime3d", "zero", "monochrome", "menace", "resid", "fat95", "ambermoon", "ambermoon-19", "pt4-compat",
                                 "boing", "darko", "darko-kick1", "knightmare")
                or not args.reference or (args.volamos and args.project != "volamos-libs")):
            p.error("--project-ld requires volamos-libs with PhxAss or vecto, visitor, aoc23, loop-players, i2clib, cfd, swo, wtools, mon-compat, swaptro, desire-fm, sakura, tdw, adoom-sound, planartunnel, amimsx, amipcengine, amimastergear, prevue, egregious, amigameboy, chunky3d, realtime3d, zero, monochrome, menace, resid, Ambermoon, pt4-compat, boing, darko, darko-kick1, knightmare or fat95 with a vasm reference")
        args.project_ld = args.project_ld.resolve(strict=True)
    root = (args.checkout / subdir[args.project]).resolve(strict=True)
    args.out = args.out.resolve()
    if args.project == "swo" and len(args.extra_include) != 2:
        p.error("swo needs --extra-include P61_ASM and --extra-include PLAYSID")
    if args.project == "wtools" and len(args.extra_include) != 2:
        p.error("wtools needs --extra-include WHD_INCLUDE and --extra-include WHD_LVO")
    if args.project in SHAPE and len(args.extra_include) != 2:
        p.error("ShapeShifter needs --extra-include SDK and --extra-include STRINGS_DIR")
    args.out.mkdir()
    if args.project in SHAPE:
        stage_shape(args, root)
    if args.project in ("swaptro", "tdw"):
        (args.out / "nocase.s").write_text(" opt nocase\n")
    if args.project == "devpac-adjusted":
        stage_devpac(root, args.out / "headers")
    if args.project == "amipcengine":
        if (root / "src" / "buildinfo.i").exists():
            p.error("amipcengine needs a clean checkout without src/buildinfo.i")
        (args.out / "buildinfo.i").write_text(
            "\tDC.B\t'AmiPC-Engine Emulator  -  test build 455 22.12.2026 (4955a62)',0\n")
        (args.out / "nocase.s").write_text(" opt nocase\n")
    if args.project == "amimsx":
        # Generate a deterministic equivalent of tools/buildid.sh outside
        # the checkout. Both assemblers must see the same date and revision.
        (args.out / "buildid.i").write_text('\tDC.B\t"22.12.2026 4836e2c"\n')
        (args.out / "nocase.s").write_text(" opt nocase\n")
    if args.project == "utils-compat" and args.reference:
        if args.out.is_relative_to(root):
            p.error("stage outside the source tree")
        for path in (root / "fblit_source").rglob("*"):
            if path.is_file() and not path.name.startswith("._") and path.suffix.lower() in (".i", ".s"):
                dest = args.out / "vasm-src" / path.relative_to(root)
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(utility_reference(path.read_bytes()))
    if args.project in ("lessons", "lessons-compat"):
        (args.out / "nocase.s").write_text(" opt c-\n")
        if args.project == "lessons-compat":
            root = stage_lessons(root, args.out)
    if args.project == "scoopex":
        (args.out / "nocase.s").write_text(" opt c-\n")
    if args.project in ("scoopex-flat", "tom", "tom-flat", "hagen", "hagen-compat"):
        (args.out / "nocase.s").write_text(" opt c-\n")
        if args.reference:
            if args.out.is_relative_to(root):
                p.error("stage outside the source tree")
            for path in root.rglob("*"):
                if path.is_file() and path.suffix.lower() in (".s", ".asm", ".i", ".hex"):
                    data = editor_text(path)
                    if b"\0" in data:
                        continue
                    dest = args.out / "vasm-src" / path.relative_to(root)
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    if args.project == "hagen-compat":
                        data = hagen_reference(data)
                    dest.write_bytes(data)
    if args.project in ("hagen", "hagen-compat"):
        hagen_paths(root, args.out, args.reference)
    if args.project == "renestraub-boot":
        if not args.objcopy or not args.objdump:
            p.error("renestraub-boot requires --objcopy and --objdump")
        nocase = args.out / "nocase.s"
        nocase.write_text(" opt nocase\n")
        for name in ("boot_block.S", "disk1/boot.S"):
            flat_binary(args, root, name, "68000",
                        ["--amiga-org-stream", "--amiga-opt-speed", nocase],
                        ["-nocase"], origin=0x50000)
        return
    if args.project == "egregious":
        if not args.objcopy or not args.objdump:
            p.error("egregious requires --objcopy and --objdump")
        data = flat_binary(args, root, "egregious.s", "68000",
                           ["--amiga-devpac", "--amiga-org-stream"], ["-devpac"],
                           origin=0x10804)
        # Assemble the loader against this run's payload, even if the
        # project working tree already contains a different binary.
        (args.out / "egregious.bin").write_bytes(data)
        (args.out / "loader.s").write_bytes((root / "loader.s").read_bytes())
        root = args.out
    if args.project == "adoom-midi":
        if not args.objcopy:
            p.error("adoom-midi requires --objcopy")
        adoom_midi(args, root)
        return
    if args.project == "nova68":
        if not args.objcopy or not args.objdump:
            p.error("nova68 requires --objcopy and --objdump")
        include = "-I" + str(root.parent / "sdk")
        flat_binary(args, root, "nova68.s", "68040",
                    ["--amiga-org-stream", "--amiga-opt-speed", include],
                    [include], origin=0xf0000000)
        return
    if args.project == "chalamet":
        aliases = args.out / "aliases"
        shutil.copytree(root / "Common", aliases / "sources")
        (aliases / "misc").mkdir()
        shutil.copyfile(root / "Sources/ALU_System/Macros.i", aliases / "misc/macros.i")
    if args.project == "ramjam-compat":
        (args.out / "nocase.s").write_text(" opt c-\n")
        tree = args.out / "corrected"
        shutil.copytree(root, tree)
        root = tree
        # Disk directories in this extraction use different numbers.
        disks = {2: 1, 4: 3, 6: 4, 7: 5, 8: 6}
        for path in tree.rglob("*"):
            if not path.is_file() or path.suffix.lower() not in (".s", ".asm"):
                continue
            data = path.read_bytes()
            data = re.sub(rb"(?im)^([ \t]*(?:and|cmp|or))i(\.[bl][ \t]+d[0-7],d[0-7]\b)",
                          rb"\1\2", data)
            data = re.sub(rb'(?i)"(?:assembler[23]|df0):sorgenti([24678])/',
                          lambda m: f'"RamJam_Sorgenti{disks[int(m[1])]:02}/'.encode(), data)
            path.write_bytes(data)
    if args.project in ("ramjam", "ramjam-compat") and args.reference:
        tree = args.out / "reference"
        shutil.copytree(root, tree)
        for path in tree.rglob("*"):
            if path.is_file() and path.suffix.lower() in (".s", ".asm", ".i"):
                data = path.read_bytes()
                if data.startswith(b"\xef\xbb\xbf"):
                    path.write_bytes(data[3:])
    if args.project == "zero" and args.reference:
        tree = args.out / "reference"
        shutil.copytree(root, tree)
        for path in tree.rglob("*.s"):
            path.write_bytes(path.read_bytes().replace(b'"ZERO:', b'"'))
    if args.project in ("playground-flat", "playground-compat"):
        playground_paths(root, args.out, args.reference)
    if args.project in ("ap040-flat", "playground-flat", "scoopex-flat", "tom-flat", "vernon-flat"):
        if not args.objcopy or not args.objdump:
            p.error("fixed images require --objcopy and --objdump")
        for name, cpu, _ in cases(args.project, root, args.sample_cpu):
            fixed_image(args, root, name, cpu)
        return
    if args.project == "vamigats":
        # A few sources omit a local copy of the common startup. Only
        # use the fallback when every checked-in copy agrees.
        startup = {p.read_bytes() for p in root.rglob("ministartup.s")}
        if len(startup) != 1:
            p.error("expected one distinct ministartup.s payload")
        (args.out / "shared").mkdir()
        (args.out / "shared/ministartup.s").write_bytes(startup.pop())
    if args.project == "mediapoint":
        libs = root / "steve/WorkPage/inclibs"
        aliases = args.out / "aliases"
        shutil.copytree(libs, aliases / "alibs")
        (aliases / "graphics").mkdir()
        shutil.copyfile(libs / "graphics_libv39.i", aliases / "graphics/graphics_libv39.i")
    if args.project == "uade":
        if not args.extra_include:
            p.error("uade requires the staged EaglePlayer include tree")
        (args.out / "nocase.s").write_text(" opt c-\n")
        if args.reference:
            stage = args.out / "vasm-src"
            if stage.is_relative_to(root):
                p.error("stage outside the source tree")
            shutil.copytree(root, stage)
            stripped = {}
            for path in stage.rglob("*"):
                if path.is_file() and path.suffix.lower() in (".s", ".asm", ".i"):
                    data = path.read_bytes()
                    if data.startswith(bytes.fromhex("f9faf9fa")):
                        size = 44 if data[4:5] == b"\0" else 4
                        if len(data) < size:
                            p.error(f"truncated editor header in {path}")
                        stripped[path.relative_to(stage).as_posix()] = size
                        path.write_bytes(data[size:])
            (args.out / "editor-headers.json").write_text(json.dumps(stripped, indent=2))
    if args.reference and args.project == "adebug-compat":
        stage = args.out / "vasm-src"
        if stage.is_relative_to(root):
            p.error("stage outside the source tree")
        shutil.copytree(root, stage)
        path = stage / "eval_128.s"
        data = path.read_bytes()
        if data.count(b"and.w #0,ccr") != 6:
            p.error("expected six word-sized CCR operations in eval_128.s")
        path.write_bytes(data.replace(b"and.w #0,ccr", b"and.b #0,ccr"))
    if args.project in ("hrtmon", "winstalls"):
        stage = args.out / "stage"
        if stage.is_relative_to(root):
            p.error("stage outside the source tree")
        shutil.copytree(root, stage, ignore=shutil.ignore_patterns(".git", ".date"))
        folders = {stage}
        if args.project == "winstalls":
            folders = {(stage / name).parent for name, _, _ in cases("winstalls", stage, None)}
        for folder in folders:
            (folder / ".date").write_bytes(b"(21.12.2026)")
        root = stage
    if args.project == "t7d-demos":
        stage = args.out / "stage"
        if stage.is_relative_to(root):
            raise ValueError("stage outside the source tree")
        for directory in ("framework", "data", "demos", "scroller"):
            shutil.copytree(root / directory, stage / directory, symlinks=True)
        # Some Windows checkouts contain the link text instead of the asset.
        for link, target in (("scroller/ramcharg.mod", "../data/ramcharg.mod"),
                             ("scroller/music.mod", "ramcharg.mod"),
                             ("demos/evoke2019/bassing.modified.mod", "../../data/bassing.modified.mod"),
                             ("demos/moneypositas/rainbow.ilbm", "../evoke2019/rainbow.ilbm")):
            dst = stage / link
            if not dst.is_symlink() and dst.read_bytes() == target.encode("ascii"):
                shutil.copyfile(dst.parent / target, dst)
        root = stage
    if args.project == "ebooks":
        if not (args.objdump and args.objcopy):
            p.error("ebooks requires --objdump and --objcopy")
        origin = args.out / "origin.s"
        origin.write_text(" org 0\n")
        sources = sorted(s for s in root.rglob("*.asm") if s.with_suffix(".bin").is_file())
        if not sources:
            p.error("no paired .asm and .bin files")
        total = 0
        for source in sources:
            folder = args.out / source.relative_to(root)
            folder.mkdir(parents=True)
            data = flat_binary(args, source.parent, source.name, "68000",
                               ["--amiga-opt-speed", "--amiga-org", origin], [], folder)
            if data != source.with_suffix(".bin").read_bytes():
                raise ValueError(f"{source} differs from stored binary")
            total += len(data)
        print(len(sources), "stored binaries matched,", total, "bytes")
        return 0
    if args.project == "c0man-flat":
        if not (args.objdump and args.objcopy and args.reference):
            p.error("c0man-flat requires --objdump, --objcopy and --reference")
        boot = flat_binary(args, root, "src/bootblock.asm", "68000", ["-Isrc"], ["-Isrc"])
        payload = flat_binary(args, root, "src/main.asm", "68000",
                              ["--amiga-org-stream", "--amiga-opt-speed", "-Isrc"],
                              ["-Isrc"], origin=0x8000)
        boot = checked_boot_image(boot)
        archive = root / "build"
        disk = (archive / "c0man-amiga.adf").read_bytes()
        if (len(boot) != 1024 or len(disk) != 901120
                or boot != (archive / "bootblock.bin").read_bytes()
                or boot != disk[:1024]
                or payload != (archive / "payload.bin").read_bytes()
                or payload != disk[1024:1024 + len(payload)]
                or any(disk[1024 + len(payload):])):
            raise ValueError("boot block, payload or padding differs from archive")
        print("Boot block, payload and disk padding matched")
        return 0
    if args.project == "mental-flat":
        if not (args.objdump and args.objcopy and args.reference):
            p.error("mental-flat requires --objdump, --objcopy and --reference")
        # Keep the loader's INCBIN independent of any previous project build.
        for directory in ("src", "include", "data"):
            shutil.copytree(root / directory, args.out / directory)
        (args.out / "build").mkdir()
        flags = ["--amiga-devpac", "--amiga-org-stream"]

        def assemble(name, origin):
            return flat_binary(args, args.out, "src/" + name, "68000",
                               flags, ["-devpac"], origin=origin)

        boot = assemble("bootblock.s", 0)
        main = assemble("main.s", 0x21e)
        (args.out / "build/main.bin").write_bytes(main)
        loader = assemble("loader.s", 0x30000)
        disk = (root / "Scoopex-MentalHangover.adf").read_bytes()
        if (len(boot) != 1024 or len(main) != 31076 or loader[30:] != main
                or boot + loader != disk[:32130]):
            raise ValueError("boot block, loader or main program differs from archive")
        print("Boot block, loader and embedded main matched archived disk")
        parts = sorted((args.out / "src").glob("part*.s"))
        if [p.name.split("_")[0] for p in parts] != [f"part{i}" for i in range(1, 10)]:
            raise ValueError("expected nine Mental Hangover parts")
        for part in parts:
            assemble(part.name, 0x8000 if part.name.startswith("part4_") else 0x9000)
        return 0
    if args.project == "cpm-flat":
        if not (args.objdump and args.objcopy and args.reference):
            p.error("cpm-flat requires --objdump, --objcopy and --reference")
        cwd = root / "amiga/bios"
        flags = ["--amiga-org-stream", "--amiga-opt-speed"]
        disk = (root / "amiga/adf/cpm-boot.adf").read_bytes()
        for program, offset, length in (("format", 761856, 896),
                                        ("setbaud", 763904, 1024),
                                        ("setmap", 765952, 1280)):
            data = flat_binary(args, cwd, f"../programs/{program}.asm",
                               "68000", flags, [], origin=0x4e4)
            if data != disk[offset:offset + length]:
                raise ValueError(f"{program} differs from archived disk")
        bios = flat_binary(args, cwd, "bios.asm", "68020", flags, [], origin=0x66000)
        system = (root / "cpm/system/cpm60000.bin").read_bytes()
        payload = system[:24576].ljust(24576, b"\0") + bios
        (args.out / "cpm.bin").write_bytes(payload)
        loader = "boot_loader.asm"
        (args.out / loader).write_bytes((cwd / loader).read_bytes())
        boot = flat_binary(args, args.out, loader, "68000", flags, [], origin=0)
        if (len(boot) != 35840
                or boot[1024:1024 + len(payload)] != payload
                or boot[1024 + len(payload):] != b"\x4e\x71" * ((-len(payload) % 512) // 2)):
            raise ValueError("unexpected boot payload layout")
        image = checked_boot_image(boot)
        (args.out / "boot-with-checksum.bin").write_bytes(image)
        # The archived BIOS differs from the version built from source.
        if image[:25600] != disk[:25600]:
            raise ValueError("boot block or CP/M system differs from archived disk")
        print("Boot block, system and three utilities matched archived disk")
        return 0
    if args.project == "fa18-flat":
        if not (args.objdump and args.objcopy):
            p.error("fa18-flat requires --objdump and --objcopy")
        flat_binary(args, root, "f18_main.s", "68000",
                    ["--amiga-no-opt", "--amiga-org-stream"], ["-no-opt"])
        return 0
    if args.project == "rocklobster-flat":
        if not (args.objdump and args.objcopy):
            p.error("rocklobster-flat requires --objdump and --objcopy")
        include = "-I" + str(root / "includes")
        for name in ("launcher", "bootblock"):
            flat_binary(args, root / "build", "../launcher/" + name + ".asm",
                        "68010", ["--amiga-vasm-16", "--amiga-phx-branches", include],
                        ["-phxass", include])
        return 0
    if args.project != "egregious" and (args.objdump or args.objcopy):
        if args.project != "haujobb" or not (args.objdump and args.objcopy):
            p.error("--objdump and --objcopy must be used together for haujobb")
        root = stage_haujobb(args, root)
    with ThreadPoolExecutor(max_workers=4) as pool:
        inputs = cases(args.project, root, args.sample_cpu)
        results = dict(pool.map(lambda c: probe(args, root, c), inputs))
    if not results:
        raise ValueError("no inputs found")
    (args.out / "summary.json").write_text(json.dumps(results, indent=2))
    counts = Counter(tuple(k for k, v in r.items() if v["ok"]) for r in results.values())
    print(args.project, len(results), dict(counts))
    if args.project == "vecto" and args.project_ld:
        modules = [key for key in results if key.startswith("68000/lib/") and not key.endswith("/lib.s")]
        programs = [key for key in results if key.startswith("68000/src/") and not key.endswith("/main.s")]
        groups = {"library": ["68000/lib/lib.s", *modules],
                  "program": ["68000/src/main.s", *programs],
                  "vxtest": ["68000/test/vxtest.s", *modules]}
        for name, group in groups.items():
            compare_linked_group(args, name, group)
        if parser_runner:
            unit = root / "test/unit"
            scripts = sorted(unit.glob("*.vt"))
            if not scripts:
                raise ValueError("no Vecto parser fixtures found")
            for script in scripts:
                output = subprocess.check_output(
                    [parser_runner, "--no-defaults", "--cpu", "68000", "-V", f"UNIT:{unit}",
                     args.out / "vxtest.gas", "UNIT:" + script.name], timeout=30)
                if output != script.with_suffix(".expected").read_bytes():
                    raise ValueError(f"{script.name} parser output differs")
                print(script.name, len(output), "output bytes matched")
    if args.project == "mon-compat" and args.project_ld:
        keys = list(results)
        for program, group in (("mon", keys[:-1]), ("patchtrace", keys[-1:])):
            data = compare_linked_group(args, program, group)
            if program == "patchtrace" and data != (root / program).read_bytes():
                raise ValueError("patchtrace differs from archive")
    if args.project == "desire-fm" and args.project_ld:
        # pool.map preserves the Makefile order. Keep same-named input
        # sections together for the inter-module word displacements.
        load = runpy.run_path(str(Path(__file__).with_name("amiga-mot-compare.py")))["load_image"]
        images = []
        for kind in ("gas", "reference"):
            objects = [args.out / key / (kind + ".o") for key in results]
            exe = args.out / (kind + ".exe")
            subprocess.run([args.project_ld, "-s", "-o", exe, *objects], check=True, timeout=30)
            images.append(load(exe))
        if images[0] != images[1]:
            raise ValueError("Desire FM load images differ")
        print(len(images[0]), "hunks matched")
    return int(any(not r["gas"]["ok"] for r in results.values()))


if __name__ == "__main__":
    raise SystemExit(main())
