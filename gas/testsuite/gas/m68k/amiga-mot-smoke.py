#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the Amiga GAS dialect, GNU ld Hunk output and VolamOS."""
import argparse
from pathlib import Path
import re
import shlex
import subprocess
import tempfile


# Doubled and empty angle brackets in macro arguments.
angle_macro = r"""m macro
 dc.b NARG,"[\1][\2]",0
 even
 endm
 m <>
 m <a>>
 m <a>>b>
 m <a>b
 m <>,<x>
"""


def run(*cmd, expected=0):
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=15)
    if p.returncode != expected:
        raise RuntimeError(f"{cmd} returned {p.returncode}, expected {expected}\n"
                           f"{p.stdout}{p.stderr}")
    return p.stdout


def compare_baseline(args, d):
    """Compare default GNU and MRI fixtures, including negative tests."""
    root = Path(__file__).resolve().parent.parent
    obj = d / "baseline.o"
    for mode in ("m68k", "mri"):
        count = accepted = 0
        for src in sorted((root / mode).glob("*.s")):
            if src.name.startswith("amiga-mot"):
                continue
            desc = src.with_suffix(".d")
            spec = desc.read_text(errors="replace") if desc.exists() else ""
            options = re.search(r"^#as:[ \t]*(.*)$", spec, re.M)
            flags = shlex.split(options[1]) if options else []
            if mode == "mri" and "-M" not in flags:
                flags.append("-M")
            results = []
            for binary in (args.baseline, args.assembler):
                obj.unlink(missing_ok=True)
                p = subprocess.run([binary.resolve(), *flags, "-o", obj, src.name],
                                   cwd=src.parent, capture_output=True, timeout=15)
                results.append((p.returncode, p.stdout, p.stderr,
                                obj.read_bytes() if obj.exists() else None))
            if results[0] != results[1] or p.returncode not in (0, 1):
                raise ValueError(f"baseline mismatch for {src} {flags}")
            count += 1
            accepted += p.returncode == 0
        print(f"{mode} baseline matched on {count} inputs ({accepted} accepted)")


def check(args, d):
    if args.baseline:
        compare_baseline(args, d)
    here = Path(__file__).resolve().parent
    obj = d / "test.o"
    exe = d / "test.hunk"
    source = here / "amiga-mot.s"
    run(args.assembler, "--amiga-mot", "-m68030", "-o", obj, source)
    dump = run(args.objdump, "-s", "-j", ".text", obj)
    lines = [s for s in (here / "amiga-mot.d").read_text().splitlines()
             if s and not s.startswith("#")]
    actual = [s for s in dump.splitlines() if s]
    if len(lines) != len(actual) or any(not re.fullmatch(regex, s)
                                        for regex, s in zip(lines, actual)):
        raise ValueError(f"unexpected fixture bytes\n{dump}")
    relocs = run(args.objdump, "-r", obj)
    expected = [("00000022", "DREL16", "external"),
                ("00000028", "RELOC32", "external"),
                ("000000d2", "DREL16", "__MERGED"),
                ("000000d8", "DREL16", "__MERGED"),
                ("000000dc", "RELOC32", "__MERGED")]
    if sorted(re.findall(r"^(\w{8})\s+(\S+)\s+(\S+)", relocs, re.M)) != expected:
        raise ValueError(relocs)
    symbols = run(args.objdump, "-t", obj)
    if ("field1" in symbols or "bit1" in symbols
            or not re.search(r"^00000005\s+g\s+__MERGED.* packed$", symbols, re.M)
            or not re.search(r"^00dff000\s+g\s+\*ABS\*.* custom$", symbols, re.M)):
        raise ValueError(symbols)
    print("Fixture bytes, relocations and absolute symbol visibility passed")
    private = d / "private.s"
    listing = d / "private.lst"
    private.write_text("field_width equ 6\n dc.w field_width\n")
    run(args.assembler, "--amiga-mot", "-as=" + str(listing), "-o", obj, private)
    if ("*ABS*:00000006 field_width" not in listing.read_text(errors="replace")
            or "field_width" in run(args.objdump, "-t", obj)):
        raise ValueError("listing lost a private equate or Hunk exported it")
    macros = d / "macros.s"
    (d / "macros.i").write_text("""Chosen macro
 dc.w 2
 endm
""")
    macros.write_text("""SomeSymbol equ 1
 include <macros.i>
 ifmacrond SomeSymbol
 dc.w 1
 endc
 ifmacrod Chosen
 Chosen
 endc
 ifmacrod CHOSEN
 fail wrong spelling
 endc
 ifmacrond chosen
 dc.w 3
 endc
 dc.b 'FILL',':'&$df,0
 dc.w 'A'+1
 dc.l "B"+1
""")
    run(args.assembler, "--amiga-mot", "-I", d, "-o", obj, macros)
    dump = run(args.objdump, "-s", obj)
    if "00010002 00034649 4c4c1a00 00420000" not in dump or "0010 0043" not in dump:
        raise ValueError(dump)
    (d / "short.i").write_text(" dc.w 123\n")
    for eol in (b"\n", b"\r\n"):
        macros.write_bytes(eol.join([b' include "short.i', b" dc.w 456", b""]))
        run(args.assembler, "--amiga-mot", "-I", d, "-o", obj, macros)
        if "007b01c8" not in run(args.objdump, "-s", obj):
            raise ValueError("missing quote swallowed following statement")
    macros.write_text(" include <macros.i\n")
    run(args.assembler, "--amiga-mot", "-I", d, "-o", obj, macros, expected=1)
    print("Macro predicates, angle includes and quoted arithmetic passed")
    guard = d / "guard.s"
    for condition, body, status in [
            ("limit-base-4", ' fail "bad size"', 0),
            ("limit-base-4", " fail", 0),
            ("limit-base>3", " fail", 1),
            ("limit-base>3", " fail bad size", 1),
            ("unknown", " fail unresolved", 1),
            ("limit-base-4", " dc.w 1", 1),
            ("limit-base-4", " fail bad size\n dc.w 1", 1),
            ("1", ' fail "bad size"', 1),
            ("1", " fail 500", 1)]:
        guard.write_text(f"""base bra limit
 dc.w 1
limit
 if {condition}
{body}
 endc
 rts
""")
        run(args.assembler, "--amiga-mot", "-o", obj, guard, expected=status)
    for count, status in [(2, 0), (3, 1)]:
        guard.write_text(f"""CheckTable macro
 ifne (*-\\1)-((\\2)*4)
 fail "invalid table size"
 endc
 endm
Table: dc.l 1,2
 CheckTable Table,entries
entries equ {count}
 rts
""")
        run(args.assembler, "--amiga-mot", "-o", obj, guard, expected=status)
    print("Deferred size assertions and unconditional FAIL passed")
    for predicate, first, second, expected in [
            ("ifeq limit-base-4", "dc.b ' '", "dc.b 1", "207b"),
            ("ifgt limit-base-4", "dc.b 1", "dc.b limit-base+'0'", "347b"),
            ("ifle limit-base-4", "dc.w $1234", "dc.w 0", "12347b"),
            ("ifne limit-base-4", "dc.l 0", "dc.l $12345678", "12345678 7b"),
            ("ifeq missing", "dc.b 1", "dc.b 2", None),
            ("ifeq limit-base-4", "dc.b 1", "dc.w 2", None),
            ("ifeq limit-base-4", "dc.b 'AB'", "dc.b 0", None),
            ("ifeq limit-base-4", "dc.b 256", "dc.b 0", None),
            ("ifeq limit-base-4", "dc.b 1,2", "dc.b 0", None),
            ("ifeq limit-base-4", "dc.l external", "dc.l 0", None)]:
        guard.write_text(f"""base bra limit
 dc.w 1
limit
 {predicate}
 {first}
 else
 {second}
 endc
 dc.b 123
""")
        run(args.assembler, "--amiga-mot", "-o", obj, guard,
            expected=0 if expected else 1)
        if expected:
            dump = run(args.objdump, "-s", obj)
            if "60020001 " + expected not in dump:
                raise ValueError(dump)
    print("Fixed-width conditional data and invalid alternatives passed")
    forward = d / "forward.s"
    for source, flags, chunks in [
        (" opt l+,o+,o3-\n move.w $1234,d0\n move.w num,d0\n move.w d0,num\n"
         " lea target,a0\n opt a-,o3+\n move.w $1234,d0\n move.w num,d0\n"
         " move.w d0,num\n lea target,a1\n opt a+\n lea target,a2\ntarget: rts\nnum equ $1234",
         [], ["30390000 12343039 00001234 33c00000", "123441fa 00183038 12343038 123431c0",
              "123443f9 0000002c 45fa0002", "00000024 RELOC32"]),
        (" opt o+,a+\n move.l #usagelen,d3\nusage: ds.b 505\n even\nusagelen equ *-usage",
          ["--amiga-devpac"], ["263c0000 01fa"]),
        (" opt l+,o+\n move.l #0,a2\n move.l #12,a3\n move.l #-1,a1\n move.l #12,d0\n"
         " cmp.w #0,d0\n cmpi.w #0,d0\n cmp.w #0,(a0)\n and.l #1,d1\n sub.l #4,a0\n"
         " lea 4(a0),a0\n add.l #20,a0\n move.w #0,(a0)\n rts", ["--amiga-devpac"],
         ["347c0000 367c000c 327cffff 700cb07c", "00000c40 00000c50 0000c2bc 00000001",
          "59885888 41e80014 30bc0000 4e75"]),
        (" opt o+\n move.l #usagelen,d3\nusage: ds.b 151\n even\nusagelen equ *-usage",
         ["--amiga-devpac"], ["764cd643"]),
        ("v set 0\n qrept 2\nv set v+1\n dc.w v\n qrept 3\n nop\n endqr\n endqr\n"
         " qrept 0\n ignored\n endqr\n dc.w v", [],
         ["00014e71 4e714e71 00014e71 4e714e71", "00014e71"]),
        (" bra.w .missing\nscope: bra.w .absent", [],
         ["RELRELOC16", ".missing", "scope .absent"]),
        (" dc.b 1\nbefore:\nmark: even\n dc.w before,mark", [],
         ["01000001 00024e71"]),
        (" incdir\n move.l #`HAZE`,d0\n cmp.w #`XX`,d2\n move.l #`A, B`,d1",
         [], ["203c4841 5a45b47c 5858223c 412c2042"]),
        (" move d0,chsize*0(a0)\n move d0,chsize*1(a0)\n rts\n rsreset\n rs.b 98\n"
         "chsize rs 1", [], ["30803140 00624e75"]),
        (" opt p+\n cmp.s #32,d0\n cmpi.w #100,d2\n exg d2,d3\n exg a2,a3\n"
         " exg a2,d3\n exg d2,a3\n add.w #100,d2\n add.w #1,d2\n sub.w #2,d2\n rts",
         ["--amiga-genam"], ["b03c0020 0c420064 c543c74a c78ac58b",
                             "06420064 06420001 04420002 4e750000"]),
        (" opt p+\n move.w d0,(a0)*comment\n move.w #(1+2)*4,d2\n"
         " dc.b %00000 * 59 \";\"\n dc.b %00011 * 60 \"<\"\n"
         " lea dest(pc),a0\n opt p-\n dc.l dest\n opt p+\ndest: rts",
         ["--amiga-genam"], ["3080343c 000c0003 41fa0006 00000010", "0000000c RELOC32"]),
        ("offset1 equ 8\n move.l (d3*4,offset1,a3),d0\n move.l d0,(d3*4,offset1,a4)\n"
         " move.l (d3.l*4,-4,a3),d0\n rts", [], ["20333408 29803408 20333cfc 4e754e71"]),
        (" move.l ([0,a3,d7.l],4),d2\n move.l ([a3,d7.l],4),d2\n"
         " move.l ([0,a3],d7.l,0),d2\n move.l ([a3],d7.l),d2\n move.l ([a3],0),d2",
         ["--amiga-no-opt"], ["24337922 00000004 24337912 00042433",
                              "79260000 00002433 79152433 01520000"]),
        (" nop\n cnop 8,4\n rts", [], ["4e714e71 4e714e71 4e714e71 4e754e71"]),
        (" opt P=68040,L1,O+\n beq.s target\n ds.b 132\ntarget: rts",
         ["--amiga-phx-branches"], ["67000086"]),
        (" move.l #DEPTH<<2,d0\n move.l #DEPTH>>1,d1\n move.l #DEPTH<<7,d2\nDEPTH equ 4",
         [], ["70107202 243c0000 02004e71"]),
        (" machine 68000\n sub.w zero(a0),d0\n cmp.w #0,field(a1)\n"
         " cmp.w #zero,field(a1)\n cmp.w #0,zero(a0)\n cmp.w #one,zero(a0)\n"
         "zero equ 0\none equ 1\nfield equ 16",
         [], ["90504a69 00104a69 00104a50 0c500001"]),
        (" opt NODEBUG,NOLINE,NOHCLN\n opt O+,OW-,OW1+,OW6+\n opt NOCHKBIT,CHKIMM\n"
         " or.w #$c000,mask-base(a6)\n eor.w #1,mask-base(a5)\n"
         " sub.w #12,mask-base(a4)\nbase:\nmask: dc.l 0",
         [], ["0056c000 0a550001 0454000c 00000000"]),
        (" movem.l d0-d1,field-base(a5)\n movem.l field-base(a5),d0-d1\n"
         "base:\nfield: dc.l 0", [], ["48d50003 4cd50003 00000000"]),
        (" move.w Y(pc),d1\nY dc.w 3\nY equr d1\n add.w Y,Y\n dc.l Y",
         [], ["323a0002 0003d241 00000004", "00000008 RELOC32"]),
        (" opt O+,OW-,C+ trailing comment\n eor.b #$ff,field-base(a5)\n"
         "base: dc.w 0\nfield: dc.w 0", [], ["462d0002 00000000"]),
        (" opt nocase\n dc.l Mixed,MiXeD\n xref external\n dc.l EXTERNAL",
         [], ["00000000 RELOC32           Mixed", "00000004 RELOC32           Mixed",
              "00000008 RELOC32           external"]),
        (" opt o+,o2-\n lea 0(a1),a2\n lea off(a1),a2\n move.l d0,off(a2)\n"
         " movem.l d1-d2,off(a1)\n tst.w off(a0)\n opt o2+\n move.l off(a0),d0\noff equ 0",
         [], ["45e90000 45e90000 25400000 48e90006", "00004a68 00002010"]),
        (" lea forward(a3),a3\n lea back(a4),a4\n lea forward(a0),a1\nforward equ 4\nback equ -8",
         [], ["588b518c 43e80004"]),
        (" machine 68000\n lea 32768(a3),a0\n lea -32769(a2),a1\n lea 70000(a2),a2\n lea $10000(a6),sp",
         [], ["204bd1fc 00008000 224ad3fc ffff7fff", "d5fc0001 11702e4e dffc0001 00004e71"]),
        (" lea 32768(a3),a0", [], ["41f30170 00008000"]),
        (" lea fwd+3(a1),a1\n lea fwd-4(a2),a2\n lea fwd-8(a3),a3\n opt o11-\n lea fwd(a4),a4\nfwd equ 4",
         [], ["5e89598b 49ec0004"]),
        (" clr.w (-4.W,[8.W,A3])\n lea ($12.L),a4\n lea target.L,a1\n"
         " move.b foo(a3,d3.w*4),d1\nfoo equ 125\ntarget: rts",
         ["--amiga-devpac"], ["42730162 0008fffc 49f90000 001243f9",
                              "00000018 1233347d 4e754e71", "00000010 RELOC32"]),
        ("NextFunc: bra.s 1$\n nop\n1$: rts\nLWaitFunc: bra.s 1$\n nop\n1$: rts",
         [], ["60024e71 4e756002 4e714e75"]),
        ("Main: nop\n0$: nop\n.NextPlane: dbf d5,0$\n rts",
         [], ["4e714e71 51cdfffc 4e754e71"]),
        (" move.w foo:W(a5),d0\n move.w foo.W(a5),d0", [],
         ["302d0000 302d0000", "00000002 DREL16", "00000006 RELOC16"]),
        (" move.l #3,offset(a3)\n move.l offset(a3),d0\n lea offset(a3),a1\n"
         " move.w delta(a5,d1.w*2),d0\n move.w small(a0),d1\n"
         "offset equ -46526\ndelta equ 48774\nsmall equ 32767", ["--amiga-devpac"],
         ["27bc0000 00030170 ffff4a42 20330170", "ffff4a42 43f30170 ffff4a42 30351330",
          "0000be86 32287fff"]),
        (" nop\n cnop 4,8\n rts\n cnop 0,8\n rts", ["--amiga-devpac"],
         ["4e710000 00000000 00000000 4e750000", "4e754e71"]),
        (" move.l ofs(a0),ofs(a1)\n move.l #2,ext(a1)\n move.l ext(a1),d1\n"
         " move.w offs.w(a2),d0\nofs equ 65536\noffs equ 7", ["--amiga-devpac"],
         ["23b00170 00010000 01700001 0000237c", "00000002 00002229 0000302a 00074e71",
          "00000014 RELOC16", "00000018 RELOC16"]),
        ("even macro\n ds.w 0\n endm\n dc.b 1\n even\n dc.w $1234", [], ["01001234"]),
        (" dc.b 1\nlabel:\n nop\n dc.l label\n dc.b 1\nfoo: nop\n dc.l foo",
         ["--amiga-opt-speed"], ["01004e71 00000001 01004e71 0000000a"]),
        ("mfoo macro\n dc.b \"<\\0>\"\n endm\n mfoo\n mfoo.b\n mfoo.W",
         [], ["3c773e3c 623e3c57 3e"]),
        ("mfoo macro\n dc.b \"<\\0>\"\n endm\n mfoo\n mfoo.b\n mfoo.W",
         ["--amiga-genam"], ["3c573e3c 623e3c57 3e"]),
        ("mfoo macro\n dc.b \"<\\0>\"\n endm\n mfoo\n mfoo.b\n mfoo.W",
         ["--amiga-phxass=default"], ["3c573e3c 423e3c57 3e"]),
        ("Which macro\n dc.b '\\0'\n ifc W,'\\0'\n dc.b 1\n else\n dc.b 2\n endc\n endm\n"
         " Which.W 1\n Which.w 1\n ifc \"hi\",<hi>\n dc.w 3\n endc\n rts",
         [], ["57017702 00034e75"]),
        ("mode equ 5 * Open existing file\nmask equ $f * 4 bit mask\n dc.w mode,mask\n"
         " movem.l (a0),d2-d5 * get coordinates\n rts",
         ["--amiga-spaces"], ["0005000f 4cd0003c 4e75"]),
        ("a equ 5 * Boolean\nb equ $f * 4 bit mask\nk equ 3\n dc.w a,b\n dc.w 7 * k\n"
         " dc.w (4 * k)\n move.w d1,d0 * k\n rts",
         ["--amiga-spaces", "--amiga-phxass=nrqbpsmd"], ["0005000f 0007000c 30014e75"]),
        # An undefined routine named like its section stays external.
        (" section main,code\n nop\n lea x(pc),a0\n jsr main\n bsr main\nx rts\n", [],
         ["RELOC32           main", "main"]),
        ("vbr dc.w 0\nfps dc.w 1\npsr dc.w 2\n clr.w vbr\n clr.w fps\n movec d0,vbr\n"
         " movec CACR,d1\n fmove.l fpcr,d0\n fmovem.l fpsr/fpiar,-(sp)\n rts",
         ["--amiga-opt-speed", "-m68882"],
         ["00024e7b 08014e7a 1002f200 b000f227", "ac004e75"]),
        (" not.w z(a3)\n and.w d1,z(a3)\n pea z(a3)\n bset #3,z(a3)\n mulu.w z(a3),d1\n"
         " fmove.s z(a3),fp1\n rts\nz equ 0", ["--amiga-opt-speed", "-m68882"],
         ["4653c353 485308d3 0003c2d3 f2134480", "4e75"]),
        (" clr.w v\n addi.w #1,v\n addi.w #99,v\n movem.l d1-d3,v+2\n clr.w base+c-l+2\n"
         " jsr base+c-l\n clr.w big\n rts\nl dc.w 1,2\nc dc.w 3\nbase equ $700\nv equ $700\n"
         "big equ $12345", ["--amiga-opt-speed"],
         ["42780700 52780700 06780063 070048f8", "000e0702 42780706 4eb80704 42790001", "23454e75"]),
        (" andi.b #$ff,(a0)\n and.w #$ffff,4(a0)\n and.b #$fe,(a0)\n rts",
         ["--amiga-opt-speed"], ["4a104a68 00040210 00fe4e75"]),
        (" fcmp.x #2147483648.0,fp0\n fdiv.x #4.0,fp0\n fmove.d #100.0,fp3\n fmul.x #1.5,fp0\n"
         " fdiv.x #3.0,fp0\n fmove.p #5,fp0\n fmove.d #0.1,fp0\n rts",
         ["--amiga-opt-speed", "-m68882"],
         ["f23c4438 4f000000 f23c4423 3e800000", "f23c5180 0064f23c 44233fc0 0000f23c",
          "50200003 f23c4c00 00000005 00000000", "00000000 f23c5400 3fb99999 9999999a"]),
        # A constant in n(PC) is the displacement, also when defined later.
        (" lea z(pc),a0\n jmp z(pc,d0.w)\n move.w neg(pc),d0\n clr.w cop+c-l+2\n rts\n"
         "l: dc.w 1,2\nc: dc.w 3\nz equ 8\nneg equ -4\ncop equ $700", ["-m68020"],
         ["41fa0008 4efb0008 303afffc 42780706", "4e750001 00020003"]),
        ("cop equ $700\n clr.w cop+c-l+2\n move.l z(a1,d1.w),z(a2,d2.w)\n rts\n"
         "l: dc.w 1,2\nc: dc.w 3\nz equ 8", ["-m68020"],
         ["42780706 25b11008 20084e75 00010002"]),
        (angle_macro, [], ["015b5d5b 5d00015b 613e5d5b 5d00015b",
                           "613e625d 5b5d0000 015b615d 5b5d0000", "025b5d5b 785d0000"]),
        (angle_macro, ["--amiga-phxass"],
         ["015b5d5b 5d00015b 613e3e5d 5b5d0000", "015b613e 3e625d5b 5d00015b 61625d5b",
          "5d00025b 5d5b785d 0000"]),
        # Distances across fragments are not known until layout.
        (" move.l #(e-s)/4,d1\n cmp.l #(e-s)/8000,d1\n add.l #z,d1\n rts\n"
         " section b,bss\nx: ds.b 6\ns: ds.b 40000\n ds.w 4\ne:\nz equ (e-s)/4000", [],
         ["223c0000 2712b2bc 00000005 d2bc0000", "000a4e75"]),
        (" moveq #z,d1\n addq.w #1<<two,d0\n subq.l #two*3,(a0)\n rts\nz equ 169\ntwo equ 2",
         [], ["72a95840 5d904e75"]),
        ("f equ 3\n if f>4\n dc.w 1\n elif f<16\n dc.w 2\n else\n dc.w 3\n endif", [], ["0002"]),
        (" dc.b \"\"\"%')*\"\n even\n addq.w #1,a0 ` ; x\n rts", [], ["22252729 2a005248 4e75"]),
        (" lea PC,a0\n move.w PC(pc),d0\n jmp PC(pc,d0.w)\n rts\nPC: dc.w 1", ["-m68000"],
         ["41fa000c 303a0008 4efb0004 4e750001"]),
        (" movem.l d0-a0-a1,-(sp)\n dc.w 1\n cnop 4,0\n rts", [], ["48e7ffc0 00010000 00004e75"]),
        # Differences through EQUs with later constants and across EVEN.
        (" clr.b first-vars(a5)\n clr.b next-vars(a5)\n move.b d1,last-vars(a1,d0.w)\n rts\n"
         "vars:\ntext: dc.b 1\n even\nlast: ds.b 4\nfirst equ text+ZERO\nnext equ ONE+first\n"
         "ZERO equ 0\nONE equ 1", [],
         ["4215422d 00011381 00024e75 01000000"]),
        # A word immediate can be an external minus a local label.
        (" xref ext\nhere: nop\n move.w #ext-here,d0\n cmp.w #ext-here,d1\n rts", [],
         ["00000004 RELRELOC16        ext", "00000008 RELRELOC16        ext",
          "4e71303c 0004b27c 00084e75"]),
        # Devpac options without an effect on the object.
        (" opt d-,s-,o-\n opt e+,s+,t-,u-,y+\n move.l #1,d0\n rts", [], ["203c0000 00014e75"]),
        # SET from its own value and a constant that is defined later.
        ("pos set 0\n rept 3\npos set pos+STEP\n move.w pos(a5),d1\n endr\n rts\nSTEP equ 3", [],
         ["322d0003 322d0006 322d0009 4e75"]),
        # Register lists defined after their use, as vbcc writes them.
        (" movem.l l1,-(sp)\n beq x\n movem.w l2,8(a0)\nx: movem.l (sp)+,l1\n"
         " movem.l l0,-(sp)\n movem.l (sp)+,l0\n fmovem.x l3,-(sp)\n fmovem.x (sp)+,l3\n rts\n"
         "l1 reg d2-d3/a2\nl2 reg d0/a6\nl0 reg\nl3 freg fp2/fp3\n movem.l l0,-(sp)",
         ["-m68881"], ["48e73020 670648a8 40010008 4cdf040c", "f227e00c f21fd030 4e75"]),
        # Macros whose names differ only in case are separate.  Another
        # spelling still finds a macro unless it is an instruction.
        ("Wait: macro\n dc.b 1\n endm\nWAIT: macro\n dc.b 2\n endm\n Wait\n WAIT\n wait\n"
         "One: macro\n dc.b 3\n endm\n one\n purgem WAIT\n WAIT\n even\n"
         "Move: macro\n move.l \\1,d1\n endm\n Move d0\n move.w d0,d2\n"
         "moves: macro\n dc.w \\1\n endm\n moves 7\n"
         "Addx: macro\n dc.w 1\n endm\n addx.l d0,d1", [],
         ["01020203 01002200 34000007 d3804e71"]),
        # \?n is the length of an argument as written, \?0 is always one.
        ("len: macro\n dc.b \\?0,\\?1,\\?2,\\?9\n endm\n len abc,\"de\"\n len.b <a b>", [],
         ["01030400 01030000"]),
        (" opt all-\n lea x,a0\n opt all+\n lea x,a0\nx: rts\n export x\n import y\n dc.l y",
         [], ["41f90000 000a41fa 00024e75 00000000"]),
        # The end of global\.w names a local label, not a size.
        (" bsr error\\.w\n rts\nerror: nop\n nop\n.w: rts\n movem.l (a0)+,a1/a2\n"
         " movem.w (a0)+,a1/a2\n movem.l (a1)+,a1/a2\n move.l d0,0*size+first(a5)\n"
         "size equ 8\nfirst equ 0", [],
         ["61064e75 4e714e71 4e752258 24583258", "34584cd9 06002a80"]),
        (" opt i+,w+\n text,text\n move.l a0,v\\w\n rts\nv equ 8", [], ["21c80008 4e75"]),
        ("open macro\n if 1\n endm\n open\n dc.w 7\n endc\n assert 1==1,\"x\"\n rts",
         [], ["00074e75"]),
        (" rs.x 2\na rs.b 1\n dc.w a\n fpu 1\n fmove.x fp0,fp1\n rts", [], ["0018f200 00804e75"]),
        (" section b,data_c the blitter\n dc.b 4,1", [], ["0401"]),
        (" cmp.l #z,a1\n cmp.l #0*z,a1\n rts\nz equ -9", ["--amiga-opt-speed"], ["b2fcfff7"]),
        # Later constants shorten immediates, with the destination's own
        # extension words and relocations following.
        (" move.w #z,l\n move.b #z,d1\n and.w #z,4(a1,d0.w)\n eor.w #m,(a1)\n"
         " add.b #q,([$400.w],6)\n cmp.l #z,l\n or.l #9*q,(a1)\n rts\nl: dc.l 0\n"
         "z equ 0\nm equ -1\nq equ 3", [],
         ["42790000 00224201 42710004 46515630", "01e20400 00064aba 000a0091 0000001b"]),
        (" add.w #z,a1\n suba.w #z*2,a1\n adda.w #z/3,a1\n cmpa.l #z*2,a1\n rts\nz equ 6",
         ["--amiga-opt-speed"], ["5c4943e9 fff45449 b2fc000c 4e75"]),
        (" beq l\n bne l\n bra l\nl: rts", [], ["4e754e71"]),
        (" movem.l 6(a7),a4\n movem.w (a0),a1\n movem.l (a1)+,a1\n movem.l (a0),d1",
         [], ["286f0006 32504cd9 02004cd0 0002"]),
        # A constant branch target is an offset in the section.
        (" nop\n nop\n bra.w z\n dbf d0,z\n bra.s z\n bsr z\n beq.w 2\nz equ 2",
         [], ["4e714e71 6000fffc 51c8fff8 60f46100", "fff26700 ffee"]),
        ("d1: cmp.l #d1,d0\n move.w d1,d2", [], ["b0bc0000 00003401", "RELOC32"]),
        # A program address never fits a word, wherever it is defined.
        (" move.b l(a0),d1\n move.b l(a0,d0.w),d1\n move.l ([l,a0],m),d1\n rts\n"
         "l: dc.w 0\nm: dc.w 0", [],
         ["12300170 0000001e 12300130 0000001e", "22300173 0000001e 00000020 4e75"]),
        (" move.l l(pc),([$404.w],q)\n move.l ([$400.w],r),d0\n rts\nl: dc.w 0\n"
         "q equ $18000\nr equ 6", [],
         ["21ba0014 01e30404 00018000 203001e2", "04000006 4e75"]),
        (" move.w z(a0),d0\n rts\nz equ $12345", ["-m68020"], ["30300170 00012345"]),
        ("fp dc.b 1,fp-*\nd1: move.w d1,d0\n move.l (fp),d0\n dc.l d1", [],
         ["01ff3001 20160000 0002"]),
        (" link fp,#-4\n move.l 4(fp),d0\n unlk fp", [], ["4e56fffc 202e0004 4e5e"]),
        (" data,data\n opt oc+,oj+\n auto cs\\x\\0\\\n dc.w 1", [], ["0001"]),
        (" section 'A',code\n dc.w 1\n section A,code\n dc.w 2", [], ["00010002"]),
        # Narrowing 0.1 from extended precision would change its value.
        (" fmove.x #0.1,fp0\n dc.p 1.5\n dc.q $123456789abcdef0\n rts",
         ["--amiga-opt-speed", "-m68882"],
         ["f23c4800 3ffb0000 cccccccc cccccccd", "00000001 50000000 00000000 12345678", "9abcdef0"]),
        ("k equ 3\n dc.w 4 * k\n dcb.b 2 * k\n move.l #4 * 3,d0\n rts",
         ["--amiga-spaces"], ["000c0000 00000000 700c4e75"]),
        (" move.l #(1+3) * 3,d0\n move.l d1,(a0)+ * Save register\n rts",
         ["--amiga-spaces"], ["700c20c1 4e754e71"]),
        ("aa equ 320*200/8\nbb equ 320*height/8\n add.l #aa+bb,a3\n add.l #bb+4,a1\n"
         " sub.l #bb+4,a2\n add.l #height+4,a4\n add.l #height*2,a5\nheight equ 10\n rts",
         ["--amiga-opt-speed"], ["47eb20d0 43e90194 45eafe6c 49ec000e", "4bed0014 4e754e71"]),
        (" add.l #v-10,a0\n add.l #v-6,a1\n sub.l #v+32758,a2\n add.l #v+32758,a3\n"
         " add.l #ext+4,a4\nv equ 10\n xref ext\n rts", ["--amiga-opt-speed"],
         ["588945ea 8000d7fc 00008000 d9fc0000", "00044e75", "0000000e RELOC32"]),
        ("stride equ (2 * 4)\n rept 2\n dc.w ((stride << 2) + 2) ; shift\n"
         " dc.w 3 ; second\n endr\n rts", ["--amiga-spaces"],
         ["00220003 00220003 4e754e71"]),
        (" shs.b 6(a2)\n slo.b d0\n shs d1\n slo d2\n dbhs d0,*\n dblo d1,*",
         [], ["54ea0006 55c054c1 55c254c8 fffe55c9", "fffe4e71"]),
        (" traphs\n traplo\n traphs.w #3\n traplo.l #4\n dblo.w d0,*",
         [], ["54fc55fc 54fa0003 55fb0000 000455c8", "fffe4e71"]),
        (" move.b 7(a1),d0,\n add.w d1,d2,\n clr.l d3,", [], ["10290007 d4417600"]),
        (" bra.s 001$\n1$ nop\n01$ nop\n001$: bra.s 01$\n bra.s 1$\n"
         " bra.s 09$\n nop\n09$ rts\nLoop: bra.s 01$\n nop\n01$ rts",
         [], ["60044e71 4e7160fc 60f86002 4e714e75", "60024e71 4e754e71"]),
        (" opt o-\n nop\n dbra d0,$0\n dbne d1,$4\n bra.w $0\n bne.s $0",
         [], ["4e7151c8 fffc56c9 fffc6000 fff466f0"]),
        (" opt o-\n nop\n bsr.l $0\n bne.w $a\n dblo d0,$4\n bra.s $0",
         [], ["4e7161ff fffffffc 66000000 55c8fff6", "60ee4e71"]),
        (" opt o+\n nop\n bra $0\n bsr $0\n bne $4",
         [], ["4e716000 fffc6100 fff86600 fff84e71"]),
        (" machine 68030\n pmove srp,(a0)\n pmove (a1),srp\n machine 68040\n"
         " movec srp,d0\n movec d1,srp\n move.l srp(pc),a1\nsrp: dc.l 0",
         [], ["f0104a00 f0114800 4e7a0807 4e7b1807", "227a0002 00000000"]),
        (" dc.w 17//5,17/5,-17//5,-17/5\n mulu #100003//1000,d1",
         [], ["00020003 fffefffd c2fc0003"]),
        (""" move.l #bm_SIZE+ri_SIZE+rp_SIZE,d0
 move.l #bm_SIZE+ri_SIZE,d1
 move.l #rp_SIZE//ri_SIZE,d2
 move.l #bm_SIZE+ri_SIZE+rp_SIZE+1000,d3
bm_SIZE EQU 40
ri_SIZE EQU 12
rp_SIZE EQU 100""", ["--amiga-opt-speed"],
         ["704cd040 72347404 263c0000 04804e71"]),
        (" move.l #foo,a1\n move.l #foo+1,a3\nfoo equ 0", [], ["93c9367c 00014e71"]),
        (" bra pixset+4\npixset: lea arr(pc),a3\n rts\narr: dc.w 1\n"
         " bsr next+2\nnext: nop\n rts\n bra here-2\nhere: nop",
         ["--amiga-opt-speed"], ["600447fa 00044e75 00016102 4e714e75", "60fe4e71"]),
        (""" move.l #wend-wrap,d0
wrap: nop
 dbra d1,wrap
 ds.b 200
 even
wend: rts""", ["--amiga-opt-speed"], ["7067d040 4e7151c9 fffc0000"]),
        # GAS can expand a distant DBRA. The encoded length must include
        # the extra eight bytes even when a MOVEQ pair precedes the loop.
        (""" machine 68000
 move.l #wend-wrap,d0
wrap: nop
 dbra d1,faraway
 ds.b 200
 even
wend: rts
 ds.b 34000
faraway: rts""", ["--amiga-opt-speed"], ["706bd040 4e7151c9 00046006 4ef90000"]),
        ("foo equ 'abcd1234'\nbar equ \"sound.datatype\"\n ifeq foo-'1234'\n"
         " dc.l 1\n else\n dc.l 2\n endc\n dc.l foo>>8,bar",
         ["--amiga-phxass"], ["00000001 00313233 74797065"]),
        (""" add.l #(size/4),d0
 sub.l #(size/4),d1
 addi.w #(size/2),d2
 add.l #(size/16),d3
 rts
hdr: ds.l 8
size equ *-hdr""", ["--amiga-opt-speed"], ["50805181 06420010 54834e75"]),
        (r"""prt macro
 dc.b \1,0
 endm
 prt <"a > b">
 prt <'x < y'>
 prt <"c,d">""", [], ["61203e20 62007820 3c207900 632c6400"]),
        (' asciiz ".o"\n asciiz ""', [], ["2e6f0000"]),
        (" iif 1 nop\n iif 0 dc.w 42\n iif 1>0 moveq #3,d2\n rts",
         ["--amiga-genam"], ["4e717403 4e750000"]),
        ("height = (rows-1)*h\nstride = 180*h\nh = 32\nrows = 12\nitem = (height/4)-32-4\n"
         " move.l #item,d0\n add.l #((rows/2)-1)*stride,a1\n rts",
         ["--amiga-opt-speed"], ["703443e9 70804e75"]),
        (" rsreset\nhead: rs.l size1*32\ntail: rs.b size2+size1\nlast: rs.b 0\n"
         "size1 equ 3\nsize2 equ 4\n dc.w head,tail,last", [], ["00000180 0187"]),
        ("demo1 macro\n nop\n.finish endm\n demo1\n auto j\\wb\\start\\end\\\n rts",
         [], ["4e714e75"]),
        (" printt\n printt 10\n printt `Hello world`\n dc.b `A  B;C`,0,0\n"
         " movem.l d0-7/a0-6,-(a7)\n move #[32*4*64]+[32/16],$58(a6)",
         [], ["41202042 3b430000 48e7fffe 3d7c2002", "00584e71"]),
        (" opt o+\n add.w #len*6,a4\n add.w #len,a5\nlen equ 8",
         ["--amiga-devpac"], ["49ec0030 504d4e71"]),
        (" opt o+\n addi.w #2,d2\n subi.w #3,d3\n addi.l #1,(a2)\n subi.b #8,(a1)",
         ["--amiga-devpac"], ["54425743 52925111"]),
        (" opt o+\n move.l #$ff80ffff,d0\n move.l #$ff7fffff,d1\n"
         " move.l #$fffeffff,d2\n move.l #-1,d3", ["--amiga-devpac"],
         ["70804840 223cff7f ffff74fe 484276ff"]),
        (" nop\nsp: nop\n move.l sp,d0\n dc.l sp\n move.l d0,-(SP)", ["--amiga-devpac"],
         ["4e714e71 200f0000 00022f00", "00000006 RELOC32"]),
        (" bra.s DFC\n nop\nDFC: movec dfc,d0\n movec sfc,d1\n mc68881\n"
         " fmove.x fp6,fp0\n move.l d0,FP6\nFP6: dc.l 0", ["--amiga-devpac"],
         ["60024e71 4e7a0001 4e7a1000 f2001800", "23c00000 00160000"]),
        (" nop trailing comment\n cnop 0,8 align here\n dc.b 1\nvar: dc.w $1234\n"
         " dc.b 1\ninst: movem.l d0-d2,(a0)\n dc.w inst-var", ["--amiga-devpac"],
         ["4e710000 00000000 01001234 010048d0", "00070004"]),
        (" dc.l $fe000000/2,$ffffffff/2,$80000000/2,$ffffffff>>1\n"
         " dc.l $fffffffb%3,(-5)%3,(-5)>>1,$ffffffff<0\n"
         " dc.l later/2,(later)%3,later>>16,later<0\nlater equ $fe000000", [],
         ["ff000000 00000000 c0000000 ffffffff", "fffffffe fffffffe fffffffd ffffffff",
          "ff000000 fffffffe fffffe00 ffffffff"]),
        (" dc.w 1||2,1&&2,0||0,0&&1,1|2,1&2\n dc.w !0,!1,1=1,1<2\n"
         " dc.w first||second,first&&second\nfirst equ 1\nsecond equ 2",
         [], ["ffffffff 00000000 00030000 00010000", "ffffffff ffffffff"]),
        (' dc.b "abc""^",0', [], ["61626322 5e00"]),
        ("foo:\n.x: nop\n inline\n.x: nop\n inline\n.x: nop\n bra.s .x\n"
         " einline\n bra.s .x\n einline\n bra.s .x", [], ["4e714e71 4e7160fc 60f860f4"]),
        (" rept 2\n inline\n bra.s .end\n nop\n.end: rts\n einline\n endr",
         [], ["60024e71 4e756002 4e714e75"]),
        ("_CHIP set 10\n_CHIP set _CHIP+size\n dc.l _CHIP\n"
         "_CHIP set _CHIP+size\n dc.l _CHIP\n_CHIP set _CHIP+2\n"
         " dc.l _CHIP\nsize equ 4", [], ["0000000e 00000012 00000014"]),
        ("base: nop\n.loop: nop\ntmp equr d0\nfield rs.b 1\n"
         " moveq #1,tmp\n bra.s .loop", [], ["4e714e71 700160fa"]),
        (" ori.w #0,(a0)\n eori.b #0,(a1)\n eori.l #0,d3", [],
         ["00500000 0a110000 4a83"]),
        (" ori.w #0,0(a1,d0.w)\n or.w #0,(a1)+\n ori.l #0,-(a2)\n"
         " eori.w #0,(a1)\n ori.w #0,sr\n ori.b #0,ccr\n ori.w #0,addr\n"
         "addr: dc.l 0", ["--amiga-opt-speed"],
         ["4a710000 4a594aa2 4a51007c 0000003c", "00004a79 00000018", "RELOC32"]),
        (" rsset 10\nD1 rs.b 1\nD2 rs.b 1\n dc.b D1,D2\n"
         " move.l #D1,d0\n move.l D1,D2", [], ["0a0b700a 2401"]),
        (" addq.l #finish-begin,a1\n subq.w #finish-begin,4(a2)\n"
         " lsr.b #finish-begin,d3\nbegin: dc.l 0\nfinish: rts", [],
         ["5889596a 0004e80b 00000000 4e75"]),
        (" addq.l #cnt,a1\n lsr.b #step,d3\n subq.w #off,addr(a2)\n"
         "cnt equ 6\nstep equ 8\noff equ 1\naddr equ 4", [], ["5c89e00b 536a0004"]),
        (" STATUS      : nop\n clr.b STATUS\nthere : rts", [], ["4e714239 00000000 4e75"]),
        (" lea target(pc),a1\n ds.b 32768\ntarget: rts", [], ["43fb0170 00008006"]),
        (" lea 0,a2\n rts", ["--amiga-opt-speed"], ["95ca4e75"]),
        # Macro expansion must restore the outer single-quote delimiter
        # when the string straddles the scrubber's output boundary.
        ('m macro\n dc.b "abc"\n endm\n m\n' + "\n" * (32768 - 50)
         + " dc.b '" + " " * 40 + "' ;6", [], ["61626320 20202020"]),
        (" if1\n dc.w 1\n else\n dc.w 2\n endc\n if2\n dc.w 3\n else\n dc.w 4\n endc",
         [], ["00010004"]),
        (' incdir ""\nCop0: nop\n lea Cop0(pc),a2', [], ["4e7145fa fffc"]),
        (" move.l d0,dosbase\n rsset $1a0\ndosbase rs.l 1", [], ["21c001a0"]),
        (" mc68851\n pmove crp,(a0)\n pvalid val,(a1)", [], ["f0104e00 f0112800"]),
        ("val: dc.w 1\nCRP: dc.w 2\n lea CRP(pc),a1\n move.w val(pc),d0",
         [], ["00010002 43fafffc 303afff6"]),
        (" dc.b 'ok' ,3\n dc.b \"hi\" ,5", [], ["6f6b0368 6905"]),
        (" move.l #tail-msg,d3\nmsg: dcb.b 190,0\n cnop 0,4\ntail: nop",
         ["--amiga-opt-speed"], ["7660d643"]),
        (" move.l #tail-msg,d3\n nop\nmsg: dcb.b 190,0\n cnop 0,4\ntail: nop",
         ["--amiga-opt-speed"], ["765fd643 4e71"]),
        (" move.l #tail-msg,d3\nmsg: dcb.b 254,0\n cnop 0,4\ntail: nop",
         ["--amiga-opt-speed"], ["263c0000 00fe"]),
        (" rsreset\nitem rs.l 2\nsize rs.w\n dc.w size,__RS", [], ["00080008"]),
        (" rsset 3\nfoo rs.w cnt\nbar rs.l cnt2\nlast rs.b 0\n"
         " dc.w foo,bar,last,__RS\n rsreset\ncnt equ 7\ncnt2 equ 10",
         [], ["00030011 00390039"]),
        (" add.w #step,d1\n sub.l #step,d3\n addi.w #step,d4\n subi.l #step,d5\n"
         " or.w #0,d1\n ori.w #0,d1\nstep equ 6", [], ["5c415d83 5c445d85 4a414a41"]),
        (" add.w #step,d1\n sub.l #step,d3\nstep equ 9", [], ["d27c0009 96bc0000 0009"]),
        (" add.w #step,d1\n or.w #0,d1\nstep equ 6", ["--amiga-no-opt"],
         ["d27c0006 827c0000"]),
        (" adda.w #$8000,a2\n adda.w #-32768,a2", [], ["d4fc8000 45ea8000"]),
        ("Control: nop\nBad1: lea Control(pc),a0\n bra.s Bad1\n"
         " mc68851\n pmove bad1,(a0)", [], ["4e7141fa fffc60fa f0107204"]),
        (" ds.b 4,1\n ds.w 2,$4e71\n ds.l 1,$12345678\n dcb.w 2,$4e71",
         [], ["00000000 00000000 00000000 4e714e71"]),
        (" mc68030\n pmove mmusr,(a2)\n pmove (a2),mmusr", [], ["f0126200 f0126000"]),
        (" mc68881\n fmove.p fp0,(a2){3}\n fmove.p fp1,(a2)\n"
         " fmove.p fp2,(a2){d1}\n fmovem d1,(a0)\n fmovem (a3)+,d2",
         [], ["f2126c03 f2126c80 f2127d10 f210f810", "f21bd820"]),
        (" mc68881\n fmove.x #1,fp0\n fmove.d #42,fp0\n fadd #1,fp0\n"
         " fmove.x #$1,fp0", ["--amiga-no-opt"],
         ["f23c4800 3fff0000 80000000 00000000", "f23c5400 40450000 00000000 f23c5022",
          "0001f23c 48000000 00000000 00000000", "0030 0001"]),
        ("pick macro\n dc.b CARG\n dc.b \\+\n dc.b \\.\n dc.b \\-\n dc.b \\.\n"
         " endm\n pick 10,20,30", [], ["010a1414 0a000000"]),
        ("pick macro\n rept 3\n dc.b \\+\n endr\n dc.b CARG\n endm\n"
         " pick 10,20,30,40", [], ["0a141e04"]),
        ("pick macro\n dc.b \\+,\\+,\\-,\\.,CARG\n ifeq 1\n dc.b \\+\n endc\n"
         " dc.b CARG\n endm\n pick 10,20,30,40", [], ["0a141e14 02034e71"]),
        ("inner macro\n dc.b \\+,CARG\n endm\nouter macro\n dc.b \\+\n inner 9\n"
         " dc.b \\-,CARG,\\.\n endm\n outer 11,22", [], ["0b090216 010b4e71"]),
        ("inner macro\n dc.b CARG,\\.\nCARG set 2\n dc.b \\.\n endm\n"
         "outer macro\nCARG set 4\n rept 4\n ifnb \\.\n dc.b \\.\n endc\n"
         "CARG set CARG-1\n endr\nCARG set 2\n inner 5,6\n dc.b CARG,\\.\n endm\n"
         " outer 12,34,56", [], ["38220c01 05060222"]),
        (" mc68881\n fmove fpcr,(a2)+\n fmove fpsr,(a2)+\n fmove fpiar,(a2)+\n"
         " fmove (a2)+,fpcr", [], ["f21ab000 f21aa800 f21aa400 f21a9000"]),
        (" move.l #count-3,d3\n move.l #count+107,d4\n sub.l d0,off(a1)\n"
         " add.l d0,off(a1)\ncount equ 21\noff equ 0",
         ["--amiga-opt-speed"], ["76127840 d8449191 d1914e71"]),
        ("vstring macro\n dc.b 'Test)\\n\\r',13,10,0\n endm\n vstring",
         [], ["54657374 296e720d 0a00"]),
        ("cc: nop\n bne cc\n move.l mask(pc),d3\nmask: dc.l 0",
         [], ["4e7166fc 263a0002 00000000"]),
        (" mc68000\n bsr.l here\n bra.l here\n bne.l here\n nop\nhere: rts",
         [], ["6100000c 60000008 66000004 4e714e75"]),
        (" mc68020\n bsr.l here\n nop\nhere: rts", [], ["61ff0000 00064e71"]),
        (" sub.l #sz,a5\n sub.w #sz,a6\n add.l #32,off(a1)\nsz equ 24\noff equ 0",
         [], ["4bedffe8 4deeffe8 06910000 00204e71"]),
        (" mc68030\n mc68881\n fmove.x fp0,fp1\n mc68882\n fadd.x fp2,fp3\n"
         " mc68851\n pmove tc,(a0)", [], ["f2000080 f20009a2 f0104200"]),
        (" mc68881\n fmove.s #$.3B800000,fp2\n fmul.d #$.400921FB.544486DA,fp0\n"
         " fmove.s #$.BF800000,fp0\n fmove.d #$.BFF00000.00000000,fp3",
         [], ["f23c4500 3b800000 f23c5423 400921fb", "544486da f23c4400 bf800000 f23c5580",
              "bff00000 00000000"]),
        (" mc68881\n fmove.s fp0,fp7\n fneg.s fp1\n fboge.b next\n nop\nnext: rts",
         [], ["f2000380 f200049a f2830004 4e714e75"]),
        (" dc.b 'Hi',$a,''%s'',0\n dc.b 1,2,3,4", [], ["48690a01 02030400"]),
        (" jsr distant\n ds.b 126\ndistant: rts",
         ["--amiga-opt-speed", "--amiga-phx-branches"], ["61000080"]),
        (" suba.w #last-first,a1\n suba.l #last-first,a6\nfirst: ds.b 36\nlast: rts",
         [], ["43e9ffdc 4deeffdc"]),
        (" movem.l (a0)+,a1\n movem.l (a0)+,d1\n andi.b #$20,x-y(a6)\n"
         " btst #1,x-y(a4)\n move.w tab-ms(a5,d1.w),d6\nx:\ny:\ntab: ds.b 128\nms: rts",
         [], ["22584cd8 00020216 00200814 00013c35", "0010 1080"]),
        (" moveq #0,d0 * it's a comment ;-)\n rts\n AUTO wb\\VolList\\VolListEnd",
         [], ["70004e75"]),
        (" opt o2+,o4+,o5+,o11+\n move.l #1,d0\n move.l 0(a2),d0\n"
         " add.w #2,d2\n lea 2(a0),a0\n opt o2-,o4-,o5-,o11-\n"
         " move.l #1,d0\n move.l 0(a2),d0\n add.w #2,d2\n lea 2(a0),a0",
         ["--amiga-no-opt", "--amiga-vasm-19"],
         ["70012012 54425488 203c0000 0001202a", "0000d47c 000241e8 0002"]),
        (" opt o2+,o4+,o5+,o11+\n move.l #1,d0\n move.l 0(a2),d0\n"
         " add.w #2,d2\n lea 2(a0),a0", ["--amiga-no-opt"],
         ["203c0000 0001202a 0000d47c 000241e8", "0002"]),
        (" rsreset\nfirst rs.b 1\nsecond rs.w 1\nthird rs.l 1\n"
         " dc.w first,second,third\n dc.b \"\",0,'',42", ["--amiga-align"],
         ["00000002 0004002a"]),
        (" clrfo\nf0 fo.l 1\nf1 fo.l 1\nf2 fo.w 1\nf3 fo.l 1\n dc.w f0,f1,f2,f3",
         ["--amiga-align"], ["fffafff4 fff0ffea"]),
        (" ifeq 0\n dc.w 2\n else\nX1: ifd MUT_D\n dc.w 3\n else\n"
         " dc.w 4\n endc\n endc\n rts", [], ["00024e75"]),
        ("LOC0 equ A1\nLOC1 equ A0L\nA1 equ $61000\nA0L equ $60100\n"
         " dc.l LOC0,LOC1", [], ["00061000 00060100"]),
        (" opt P=68020,D+,LINE\n opt c+,d+\nFoo equ 1\nfoo equ 2\n dc.b foo,Foo\n"
         " opt c-,d-\nMixedName equ 3\n dc.b mixedname", [], ["02010300"]),
        (r'''val set 42
emit MACRO
 dc.b "a\<val> b\<$val>"
val set val+1
 dc.b "\<val>"
 ENDM
 emit
 dc.b "\<val>"''', [], ["61343220 62324134 335c3c76 616c3e00"]),
        (" tst.w fieldoff(a2,d0.w)\n move.w fieldoff(a0,d4.l*2),d1\n"
         " tst.l fieldoff+120(a2,d2.w)\nfieldoff equ 8", [],
         ["4a720008 32304a08 4ab22120 0080"]),
        (" tas (addr,d0.w)\n addq.l #1,(addr+4,d0.w*4)\naddr: rts", [],
         ["4af001b0 00000010 52b005b0 00000014"]),
        (" dc.b 1\nfoo: ds.w 0\n dc.b 2\nbar: dc.w 42\n dc.b 3\nbaz:\n dc.l 4\n"
         " dc.w foo-*,bar-*,baz-*", ["--amiga-align"],
         ["01000200 002a0300 00000004 fff6fff6", "fff7"]),
        (" dc.b 1\n align 64\n dc.b 2", [], ["0102"]),
        (" opt o+\n bsr.w foo\n bra.w foo\n bne.w foo\n cmp #0,var\n cmpi.w #0,var\n"
         " lea 0,a2\n move.l #200,d1\n nop\nfoo: rts\nvar: dc.w 0", [],
         ["6100001a 60000016 66000012 4a7a0010", "4a7a000c 95ca7264 d2414e71 4e750000"]),
        (r' dc.b "aa \"AS IS\" and "', ["--amiga-esc"],
         ["61612022 41532049 53222061 6e642000"]),
        (" add.w #0,a1\n sub.l #0,a2\n rts", [], ["4e75"]),
        (" add.w #0,a1\n sub.l #0,a2", ["--amiga-no-opt"], ["d2fc0000 95fc0000 0000"]),
        (" add.l #last-first,a1\nfirst: ds.b 42\n align 4\nlast: rts", [], ["43e9002c"]),
        (" add.l #last-first,a1\nfirst: ds.b 32767\n align 4\nlast: rts",
         [], ["d3fc0000 800a"]),
        (""" add.l #second-first,a5
 add.l #off,a0
 add.l #off-off2,a0
 add.l #off2-off,a1
off equ second-first
off2 equ third-second
first: ds.b 8
second: ds.b 4
third: rts""", [], ["508d5088 58885989"]),
        ("""std equrl d2-d7/a2-a6
fpreglist fequrl fp2-fp4
fplist freg fp2-fp4
 movem.l std,-(sp)
 movem.l (sp)+,std
 fmovem.x fpreglist,-(sp)
 fmovem.x (sp)+,fplist""", ["--amiga-phxass=nrqbpsmd", "-m68881"],
         ["48e73f3e 4cdf7cfc f227e01c f21fd038"]),
        (" beq done\n ds.b 126\ndone: rts", ["--amiga-phxass=all"], ["67000080"]),
        (" beq done\n beq done\n ds.b 124\ndone: rts", ["--amiga-phxass=all"], ["677e677c"]),
        (" beq done\n beq done\n ds.b 124\ndone: rts", ["--amiga-phxass=nrqbpsmd"],
         ["67000080 677c"]),
        (" mc68000\n sf.b (a0)\n move.b #-1,d1\n move.l #0,-(sp)\n"
         " move.l #$320000,-(sp)\n lsl.w #1,d1\n rts", ["--amiga-phxass=nrqbpsmd"],
         ["421050c1 42a74879 00320000 e3494e75"]),
        ("start:\n movea.l #16,a1\n movea.l #tail-start,a1\n movea.l #tail,a2\n"
         " move.l #tail-start,d2\n cmpa.l #42,a1\ntail: rts",
         ["--amiga-phxass=default"],
         ["327c0010 227c0000 001c247c 0000001c", "243c0000 001cb3fc 0000002a 4e754e71"]),
        (" cmpa.l #1,a0\n cmpa.l #-1,a1\n cmpa.l #0,a0\n cmpa.l #$ff,a1\n"
         " cmpa.w #0,a2\n rts", ["--amiga-phxass=all"],
         ["b1fc0000 0001b3fc ffffffff 4a88b3fc", "000000ff 4a4a4e75"]),
        (" cmpi.b #12,tail\n cmp.b #12,tail\n mc68040\n cmpi.b #12,tail\n"
         " cmp.b #12,tail\ntail: rts", ["--amiga-phxass=default"],
         ["0c3a000c 00180c39 000c0000 001c0c3a", "000c000a 0c39000c 0000001c"]),
        (" machine 68080\n perm #selector,a1,a3\nselector equ @3210", [], ["4cc9b688"]),
        (" machine 68080\n perm #@3210,d0,d0\n perm #0,a1,d2\n perm #$fff,a3,a4\n"
         " perm.l #1,d0,a0\n movs.b (a0)+,d0\n movs.w (a1),d2\n movz.b (a2),d3\n"
         " movz d0,d1\n moves.b (a0)+,d0\n machine 68020\n movs.b (a0)+,d0", [],
         ["4cc00688 4cc92000 4ccbcfff 4cc08001", "a118a551 a792a3c0 0e180000 0e180000"]),
        (" beq.s nxt\nnxt: rts", ["--amiga-vasm-16"], ["4e714e75"]),
        (" beq.s nxt\nnxt: rts\n bra.s next\nnext: nop\n bra last\nlast: rts",
         ["--amiga-phxass=default"], ["67000002 4e756000 00024e71 60000002", "4e75"]),
        (" beq.s nxt\nnxt: rts\n bra.b next\nnext: nop\n bra last\nlast: rts",
         ["--amiga-phxass=all"], ["67000002 4e756000 00024e71 4e75"]),
        (" bra.b dest\n ds.b 126\ndest: rts", ["--amiga-phxass=nrqbpsmd"], ["607e0000"]),
        (" bsr.s target\ntarget: rts\n bra.s far\n ds.b 140\nfar: rts",
         ["--amiga-phxass=default"], ["61000002 4e756000 008e"]),
        (" mc68000\n move.l table(pc,d0.w),field(a6)\ntable: dc.l $12345678\n"
         "field equ 12\n move.l #len,d0\n offset 0\n ds.b 40000\nlen:", [],
         ["2d7b0004 000c1234 5678203c 00009c40"]),
        (" opt p=68030,p=68882\n moveq #$bb,d2\n asl.l #1,d6\n opt o10-\n"
         " adda.w #16,a0\n suba.l #40,a0\n adda.l #later,a2\n opt o10+\n"
         " adda.w #16,a0\nlater equ 28\n beq.s nxt\nnxt: and.w #0,ccr\n rts", [],
         ["74bbdc86 d0fc0010 90fc0028 d4fc001c", "41e80010 4dd6023c 00004e75"]),
        ("""start: nop
foo: cnop 0,8
bar: dc.w foo-start,bar-start
 nop
baz:
 cnop 2,8
endx: dc.w baz-start,endx-start""", [],
         ["4e710000 00000000 00080008 4e714e71", "4e71000e 00124e71"]),
        (r"""stuff macro
 dc.b "\2"
 endm
 stuff 1,<ab  cd  >
 stuff 2,<!!>
 ifeq 1
 fail
.skip endc
 movem.l d0/d1,-(sp)
 dc.w _MOVEMBYTES
 movem.w (sp)+,d0/d1
 dc.w _MOVEMBYTES
WIDTH equ 5
 bfextu (a1){d2:WIDTH},d1
 bra test
 nop
test: nop
 cnop 2,4
 rts""", [],
         ["61622020 63642020 212148e7 c0000008", "4c9f0003 0004e9d1 18856002 4e714e71",
          "0020 4e714e75"]),
        ("""length = (enddata-startdata)/4
offset set 12
offset set offset+length*4
copy equ offset
offset set offset+4
 lea (offset),a0
 dc.w copy,offset
startdata: dc.l 42
enddata: rts""", [], ["41f80014 00100014 0000002a 4e754e71"]),
        (" mc68040\n move.l #$20000,d0\n move.l #later,d1\n"
         " and.w #0,d0\n and.l #0,d1\n mc68020\n move.l #later,d2\nlater equ $20000",
         [], ["203c0002 0000223c 00020000 42404281", "0010 74024842"]),
        (""" machine 68000
 movem.l d2-d7/a2-a4,-(sp)
 dw _MOVEMREGS
 movem.l (sp)+,_MOVEMREGS
 movem.l d0-d1,-(sp)
 movem.w (a4)+,d0-d1
 move.b #$ff,(a0)
 machine 68020
 movem.l d0-d1,-(sp)
 opt o1-
 bra.w next
 nop
next: opt o1+
 bra.w done
 nop
done: rts""", ["--amiga-opt-size", "--amiga-opt-st", "--amiga-opt-movem"],
         ["48e73f38 1cfc4cdf 1cfc48e7 c000301c",
          "321c50d0 2f012f00 60000004 4e716002", "4e714e75"]),
        ("pc.msg: db '\\',0\nccr.msg: dw $1234\n dl ccr.msg-pc.msg\n"
         " dx.b 2\n dx.w 1\n dx.l 1\n dw $1122\n lea (pc.msg-ccr.msg,a6),a0",
         [], ["5c001234 00000002 00000000 00000000", "112241ee fffe4e71"]),
        (" machine 68000\n move.l #129,d1\n move.l #$400,d2\n move.l #-130,d3\n"
         " move.l #$ff81,d4\n move.l #$80000070,-(sp)\n move.l #later,d0\n"
         " ori.b #0,d0\n move.w #0,(a0)+\nlater equ $2c00",
         ["--amiga-opt-size", "--amiga-opt-clr"],
         ["727e4601 7440e94a 76bfd643 787f4444", "48798000 00707058 ef484a00 42584e71"]),
        ("base: dw target-base\n ds.b 65532\ntarget: rts", [],
         ["0000 fffe0000", "fff0 00000000 00000000 00000000 00004e75"]),
        (" machine 68010\n movem.l (sp)+,a0-a1\n movem.l (sp)+,d0-d1\n"
         " movem.l d0-d1,-(sp)\n movem.l (sp)+,a0\n move.l #$30000,d1\n"
         " cmpi.w #0,b-a(a0)\n subq.w #1,b-a(a5)\na:\nb: rts",
         ["--amiga-vasm-16", "--amiga-phx-branches"],
         ["4cdf0300 4cdf0003 48e7c000 205f223c", "00030000 4a505355 4e750000"]),
        (" MACRO<TEST>\n nop\n ENDM\n TEST\n cnop 0,8\n rts\n"
         " section sprites,bss,chip\n ds.l 1", ["--amiga-vasm-16"],
         ["4e710000 00000000 4e750000"]),
        ("count = (last-first)/2\n ds.w count*2\n ds.l count\n"
         "first: dc.w 1,2\nlast: dc.l $11223344", [],
         ["00000000 00000000 00000000 00000000", "0010 00010002 11223344"]),
        (" cargs first,second.b,third.w,fourth.l,fifth\n"
         " dc.w first,second,third,fourth,fifth\n"
         " cargs #4+4,sixth$.b,seventh$.b,eighth$.l,ninth$\n"
         " dc.w sixth$,seventh$,eighth$,ninth$", [],
         ["00040006 0008000a 000e0008 000a000c", "00104e71"]),
        (r"""waitbit macro
 .loop\@:
 btst #6,2(a5)
 bne .loop\@
 endm
first:
regname$: equr a5
list$: reg regname$
 movem.l list$,-(sp)
again$: waitbit
 bne again$
second:
regname$: equr a2
list$: reg regname$
again$: movem.l list$,-(sp)
 bne again$
 rts""", [],
         ["48e70004 082d0006 000266f8 66f648e7", "002066fa 4e754e71"]),
        (""" section first,code
 nop
 pushsection
 section middle,data
 dc.w $1234
 pushsection
 section last,bss
 ds.l 1
 popsection
 dc.w $5678
 popsection
 rts""", [], ["4e714e75", "12345678"]),
        (" rsset 10\nitem rs.b 1\n clrso\nalpha so.w 1\nbeta so.l 3\n"
         "tail rs.b 1\n dc.w item,alpha,beta,tail,__RS,__SO", [],
         ["000a0000 0002000e 000f000f"]),
        (" dcb.l 4352,$01feeaea\n dcb.w 1025,$beef\n rts", [],
         ["43f0 01feeaea 01feeaea 01feeaea 01feeaea", "4c00 beef4e75"]),
        (" dc.l @Open\n@Open: moveq #@17,d0\n bsr @Close\n nop\n@Close: rts",
         [], ["00000004 700f6102 4e714e75", "00000000 RELOC32"]),
        (""" opt o4-
 move.l #1,d1
 move.l #$20000,d2
 move.l #142,d3
 move.l #0,d4
 add.l #1,d0
 clr.l d2
 moveq #5,d5
 opt o4+
 move.l #3,d6""", ["--amiga-opt-speed"],
         ["223c0000 0001243c 00020000 263c0000", "008e4284 52807400 7a057c03"]),
        (" near\n pea slot\n move.l slot(a4),d1\n far\n pea slot\n"
         " section __MERGED,bss\nslot: ds.l 1",
         [], ["486c0000 222c0000 48790000 00004e71", "00000002 DREL16",
              "00000006 DREL16", "0000000a RELOC32"]),
        (" opt o-\n near a3\n pea slot\n move.l #1,d0\n far\n opt o+\n"
         " move.l #1,d0\n section __MERGED,bss\nslot: ds.l 1",
         [], ["48790000 0000203c 00000001 70014e71", "00000002 RELOC32"]),
        (r"""Push macro
 dc.w 1
 endm
push macro
 dc.w 2
 endm
 Push
 push
 rem *** skip
 badword 5
 erem
 rsreset * offsets
f1 rs 1 * word
f2 rs.b 1
 dc.w f1,f2
 bra foo\.local
foo: nop
.local: nop
bar: lea foo\.local(pc),a1
.local: rts
 mc68000
 abcd.b d0,d6
 sbcd.b d1,d3
 move.l #'MTM',d0
 move.l #'.GZ'<<8,d1""", ["--amiga-case-macros"],
         ["00010002 00000002 60024e71 4e7143fa",
          "fffc4e75 cd008701 203c004d 544d223c", "2e475a00"]),
        (""" basereg table+6,a4
 move.l item(a4),d0
 move.l 10(a4),d1
 endb a4
 basereg table-4,a3
 move.l item+2(a3),d2
 endb a3
 rts
table: dc.l 1,2
item: dc.l 3
 end""", [],
         ["202c0002 222c000a 242b000e 4e750000", "00010000 00020000 00034e71"]),
        (""" basereg table+6,a4
 basereg table-4,a3
 move.l table+4(a4),d0
 move.l table(a3),d1
 move.l item(a4,d0.w),d2
 endb a4
 move.l item(a3),d3
 endb a3
 rts
table: dc.l 1,2
item: dc.l 3
 end""", [],
         ["202cfffe 222b0004 24340002 262b000c", "4e750000 00010000 00020000 00034e71"]),
        (""" basereg base,a2
 move.l base(a2),d0
 move.w field(a2),d1
 move.l 8(a2),d2
 move.l field+4(a2),d3
 move.l field-base(a2),d4
 endb a2
base: dc.l 0
field: dc.l 0""", [],
         ["2012322a 0004242a 0008262a 0008282a", "00040000 00000000 00004e71"]),
        (""" nop
 dr start,next,finish
start: nop
next: dr.w start,next,finish
 dr.l start,finish
finish: rts""", [],
         ["4e710006 00060012 4e71fffe fffe000a", "fffffff8 00000004 4e754e71"]),
        (" move.l #finish-start+120,d4\nstart: dc.b 'ab',0,0,0,0,0,0\nfinish: rts",
         ["--amiga-opt-speed"], ["7840d844"]),
        (" mulu.l factor,d3\nfactor: dc.l 1", [], ["4c3a3003 00020000 00014e71"]),
        (" move.l #(units*2*$10000/360),d0\nunits equ 360\n rts",
         [], ["70024840 4e754e71"]),
        (" beq.w target\n ds.b 126\n cnop 0,4\ntarget: rts",
         ["--amiga-phx-branches", "--amiga-opt-speed"], ["67000082", "00004e71 4e754e71"]),
        (" beq.w target\n ds.b 124\n cnop 0,4\ntarget: rts",
         ["--amiga-phx-branches", "--amiga-opt-speed"], ["677e0000"]),
        (""" move.l zero(a0),zero(a1)
 move.w one(a1),zero(a2)
 move.l zero(a3),one(a4)
 move.l one(a5),one(a6)
 move.l #finish-start-4,d1
 move.l #finish-start+125,d3
start: nop
finish: rts
zero equ 0
one equ 1""", [],
         ["229034a9 00012953 00012d6d 00010001", "72fe767f 4e714e75"]),
        ("b1: dc.l 0\nE8: dc.l b1\n machine 68080\n move.l e8,b1",
         [], ["00000000 00000000 71092240", "00000004 RELOC32"]),
        (" ds.b 1\nsolo:\nhere: rts\n dc.l solo,here", ["--amiga-opt-speed"],
         ["00004e75 00000001 00000002", "00000004 RELOC32", "00000008 RELOC32"]),
        (" dc.b 1\n cnop 1,4\nlab: rts\n dc.l lab", ["--amiga-opt-speed"],
         ["01004e71 00004e75 00000006", "00000008 RELOC32"]),
        (" dc.b 1\n cnop 0,3\n rts", ["--amiga-opt-speed"], ["01000000 4e754e71"]),
        (" section foo,code\n ds.b 1\n section bar,code\n rts\n section foo,code\n"
         "here: bra next\n ds.b 1\nnext: rts\n dc.l here,next", ["--amiga-opt-speed"],
         ["00006002 00004e75 00000002 00000006", "00000008 RELOC32", "0000000c RELOC32"]),
        (" nop\n bra first\n cnop 0,4\nfirst:\n bra second\n cnop 0,4\n"
         "second:\n bra third\nthird:\n rts",
         ["--amiga-opt-speed"], ["4e716000 00044e71 60024e71 4e754e71"]),
        (" cmp.l #Z,(a1)\n cmp.w #Z,(a2)+\n cmpi.l #Z,-(a3)\n cmp.l #NZ,(a1)\n"
         " cmp.l #ext,(a4)\nZ equ 0\nNZ equ 7\n xref ext\n rts", [],
         ["4a914a5a 4aa30c91 00000007 0c940000", "00004e75", "0000000e RELOC32"]),
        (" move #0,$dff106\n cmpi.w #zero,d1\n cmpi.l #zero,d2\n"
         " cmpi.w #one,d3\n cmpi.l #external,d4\nzero equ 0\none equ 1\n"
         " xref external\n rts", [],
         ["427900df f1064a41 4a820c43 00010c84", "00000000 4e754e71", "RELOC32"]),
        (" cmp.b table+offset,d6\n cmpi.w #-4,offset2(a5)\n eor.w #$ffff,d1\n"
         " andi.w #$ffff,d6\ntable: dc.l 0\noffset equ 2\noffset2 equ 0",
         [], ["bc3a000c 0c55fffc 46414a46 00000000"]),
        (""" move.w #zero,zero(a0)
 move.w #zero,field(a1)
 move.w #one,zero(a2)
 move.w #one,field(a3)
 cmpi.w #zero,zero(a4)
 cmpi.w #zero,field(a5)
 cmpi.w #one,zero(a6)
 cmpi.w #one,field(a0)
 move.w #ext,field(a1)
 cmpi.w #ext,zero(a2)
zero equ 0
one equ 1
field equ 16
 xref ext
 rts""", [],
         ["42504269 001034bc 0001377c 00010010",
          "4a544a6d 00100c56 00010c68 00010010",
          "337c0000 00100c52 00004e75", "00000022 RELOC16", "00000028 RELOC16"]),
    ]:
        forward.write_text(" machine 68020\n" + source + "\n")
        run(args.assembler, "--amiga-mot", "-l", "-m68020", *flags, "-o", obj, forward)
        dump = run(args.objdump, "-sr", obj)
        assert all(chunk in dump for chunk in chunks), (source, dump)
    for bad in (" dc.l dest", " move.l #dest,d0", " lea dest,a0"):
        forward.write_text(" opt p+\n" + bad + "\n opt p-\ndest: rts\n")
        run(args.assembler, "--amiga-mot", "--amiga-genam", "-m68000", "-o", obj,
            forward, expected=1)
    forward.write_text(" section a,data\n dc.b 2*3&1,13|6&3,13|6^3,13=6<3,13~6\n")
    for flag, ranks in (("-l", "020f0d00 0b"), ("--amiga-devpac", "02030cff 0b"),
                        ("--amiga-genam", "02030cff 0b"), ("--amiga-phxass", "00030cff 0b")):
        run(args.assembler, "--amiga-mot", flag, "-o", obj, forward)
        dump = run(args.objdump, "-s", obj)
        assert ranks in dump, (flag, dump)
    for bad in (" cnop -1,4", " iif missing nop", " iif 1,dc.w 42", " endqr", " qrept 2\n nop", " qrept 2\n dc.l ext\n endqr",
                " qrept -2\n nop\n endqr", " qrept 3\n cnop 0,8\n endqr"):
        forward.write_text(bad + "\n")
        run(args.assembler, "--amiga-mot", "-o", obj, forward, expected=1)
    forward.write_text(" lea 0(pc),a6\n lea -4(pc),a6\n")
    run(args.assembler, "--amiga-mot", "-m68000", "-o", obj, forward)
    dump = run(args.objdump, "-sr", obj)
    assert "4dfa0000 4dfafffc" in dump and "RELOCATION RECORDS" not in dump, dump
    forward.write_text(" section end_probe,data\n xdef kept\nkept: dc.b $11\n end\n"
                       " invalid_after_end\n xdef dropped\ndropped: dc.b $22\n")
    for flags in ([], ["--amiga-devpac"]):
        run(args.assembler, "--amiga-mot", *flags, "-o", obj, forward)
        dump = run(args.objdump, "-srt", obj)
        assert re.search(r"^00000000\s+g\s+end_probe.* kept$", dump, re.M), dump
        assert "11000000" in dump and "dropped" not in dump, dump
        assert "RELOCATION RECORDS" not in dump, dump
    signature = bytes.fromhex("f9faf9fa")
    forward.write_text(" fmove fpcr,(a2)+\n")
    for options in (["-m68881", "-m68020"], ["-m68020", "-m68881"], ["-m68881"]):
        run(args.assembler, "--amiga-mot", *options, "-o", obj, forward)
        assert "f21ab000" in run(args.objdump, "-s", obj)
    forward.write_text(" mc68881\n fmove.s #unknown,fp2\n")
    run(args.assembler, "--amiga-mot", "-o", obj, forward, expected=1)
    for size in (0, 40):
        forward.write_bytes(signature + bytes(size) + b"\n nop\n rts\n")
        run(args.assembler, "--amiga-mot", "-o", obj, forward)
        assert "4e714e75" in run(args.objdump, "-s", obj)
    files = d / "demo files"
    files.mkdir()
    (files / "data.i").write_bytes(signature + bytes.fromhex("fff5772f") * 10 + b" dc.w $1234\n")
    (files / "again.i").write_text(" dc.w $789a\n")
    (files / "again.bin").write_bytes(bytes.fromhex("abcd"))
    forward.write_text(' include "again.i"\n include "./again.i"\n'
                       ' incbin "again.bin"\n incbin "again.bin"\n')
    for flags, words in (([], "789a789a abcdabcd"), (["--amiga-include-once"], "789aabcd abcd")):
        run(args.assembler, "--amiga-mot", *flags, "-I", files, "-o", obj, forward)
        assert words in run(args.objdump, "-s", obj)
    forward.write_text("off1 = next-start\n lea off1(a4),a3\n rts\n section table,data\n"
                       "start: dc.l 1\n dc.l 2\nnext: dc.l 3\n")
    for listing in ([], [f"-al={d / 'offset.lst'}"]):
        run(args.assembler, "--amiga-mot", *listing, "-m68000", "-o", obj, forward)
        assert "47ec0008 4e754e71" in run(args.objdump, "-s", obj)
    (files / "raw bytes").write_bytes(bytes.fromhex("abcd"))
    forward.write_text(" include `Src:data.i`\n incbin `src:raw bytes`\n")
    run(args.assembler, "--amiga-mot", "--amiga-assign=src=unused",
        f"--amiga-assign=SRC={files}", "-o", obj, forward)
    assert "1234abcd" in run(args.objdump, "-s", obj)
    nested = d / "src" / "nested"
    headers = d / "src" / "inc"
    nested.mkdir(parents=True)
    headers.mkdir()
    (headers / "private.i").write_text(" dc.w $4567\n")
    (headers / "data.i").write_text(" dc.w $ffff\n")
    module = nested / "module.s"
    module.write_text(' incdir "../inc"\n include private.i\n include data.i\n')
    run(args.assembler, "--amiga-mot", "-I", files, "-o", obj, module)
    assert "45671234" in run(args.objdump, "-s", obj)
    bom = b"\xef\xbb\xbf"
    (files / "marked.i").write_bytes(bom + b" dc.b $12\n")
    (files / "marked.bin").write_bytes(bom)
    forward.write_bytes(bom + b" include marked.i\n incbin marked.bin\n")
    run(args.assembler, "--amiga-mot", "-I", files, "-o", obj, forward)
    assert "12efbbbf" in run(args.objdump, "-s", obj)
    (files / "raw.bin").write_bytes(bytes.fromhex("abcd"))
    forward.write_text(" include :data.i\nblob incbin :raw.bin\n incbin ':raw.bin'\n")
    run(args.assembler, "--amiga-mot", "-I", files, "-o", obj, forward)
    assert "1234abcd abcd" in run(args.objdump, "-s", obj)
    (files / "Bauk\u00e4sten").write_bytes(bytes.fromhex("aabbccdd"))
    forward.write_bytes(b" incbin src:Bauk\xe4sten\n")
    run(args.assembler, "--amiga-mot", f"--amiga-assign=src={files}", "-o", obj, forward)
    assert "aabbccdd" in run(args.objdump, "-s", obj)
    forward.write_text(" nop\n")
    for bad in ("x", "=test", "src=", "src:=test"):
        run(args.assembler, "--amiga-mot", "--amiga-assign=" + bad, "-o", obj, forward, expected=1)
    def chunk(name, data):
        return name + len(data).to_bytes(4, "big") + data + bytes(len(data) % 2)

    def ilbm(body, compression=1):
        header = bytes.fromhex("0010 0001 0000 0000 0200") + bytes([compression]) + bytes(9)
        palette = bytes.fromhex("fab987 001020")
        return chunk(b"FORM", b"ILBM" + chunk(b"BMHD", header) + chunk(b"JUNK", b"x")
                     + chunk(b"CMAP", palette) + chunk(b"BODY", body))

    iff = files / "image.iff"
    forward.write_text(" inciff src:image.iff\n inciffp src:image.iff\n")
    iff_cmd = [args.assembler, "--amiga-mot", f"--amiga-assign=src={files}", "-o", obj, forward]
    for data in (ilbm(bytes.fromhex("8001abcdff77")), ilbm(bytes.fromhex("abcd7777"), 0)):
        iff.write_bytes(data)
        run(*iff_cmd)
        assert "abcd7777 0fb80012" in run(args.objdump, "-s", obj)
    for data in (b"FORM", ilbm(b"\x00"), ilbm(b"\xfe\x42"), ilbm(b"\xff\x00")[:-1],
                 ilbm(b"\xff\x00\xff\x00", 2), ilbm(b"\xff\x00\xff\x00").replace(b"CMAP", b"SKIP")):
        iff.write_bytes(data)
        run(*iff_cmd, expected=1)
    print("ILBM plane rows, ByteRun1 and RGB4 palette checks passed")
    forward.write_bytes(signature + bytes(12))
    run(args.assembler, "--amiga-mot", "-o", obj, forward, expected=1)
    forward.write_text("""first:: equ 42
    second:: equ 99
third:: = 17
fourth:: set 9
    fifth:: dc.l first,second,third,fourth
""")
    run(args.assembler, "--amiga-mot", "-o", obj, forward)
    exports = run(args.objdump, "-t", obj)
    for value, name in [(42, "first"), (99, "second"), (17, "third"), (0, "fifth")]:
        assert re.search(rf"^{value:08x}\s+g\s+.* {name}$", exports, re.M), exports
    assert " fourth" not in exports
    forward.write_text(""" jmp next

next: move.l #last-first,d0
 cmp.w #zero,d4
 cmp.w #five,d4
 rts
first: dc.w 0
 rept 199
 dc.w 0
 endr
last:
zero equ 0
five equ 5
""")
    # HUNK_UNIT embeds the output path, so reuse it for a byte comparison.
    objects = []
    for flags in ([], ["-al=" + str(d / "test.lst")]):
        run(args.assembler, "--amiga-mot", "--amiga-opt-size", "--amiga-phx-branches",
            "-m68000", *flags, "-o", obj, forward)
        objects.append(obj.read_bytes())
    assert "7064e548 4a44b87c 00054e75" in run(args.objdump, "-s", obj)
    assert objects[0] == objects[1]
    forward.write_text(" data_c\n dc.l 1\n data\n dc.l 2\n text\n rts\n")
    run(args.assembler, "--amiga-mot", "-o", obj, forward)
    headers = run(args.objdump, "-h", obj)
    assert re.findall(r"^\s*\d+\s+(\S+)", headers, re.M) == ["DATA_C", "DATA", "CODE"], headers
    forward.write_text(" cargs #4,broken.z\n")
    run(args.assembler, "--amiga-mot", "-o", obj, forward, expected=1)
    forward.write_text(" popsection\n")
    run(args.assembler, "--amiga-mot", "-o", obj, forward, expected=1)
    forward.write_text(" bsr.s nxt\nnxt: rts\n")
    run(args.assembler, "--amiga-mot", "-o", obj, forward, expected=1)

    control = d / "control.s"
    control.write_text(""" machine 68040
 movec TC,d0
 movec d1,tc
 move.l #tc,d2
tc:
 rts
 machine 68030
 pmove tc,(a0)
 pmove (a1),tc
""")
    run(args.assembler, "--amiga-mot", "-o", obj, control)
    dump = run(args.objdump, "-s", obj)
    if ("4e7a0003 4e7b1003 243c0000 000e4e75" not in dump
            or "f0104200 f0114000" not in dump):
        raise ValueError(dump)
    control.write_text(""" xref someword
 cmpi.l #0,someword
 add.l #limit-base,a1
base:
 ds.b 256
limit:
 rts
""")
    run(args.assembler, "--amiga-mot", "-m68000", "-o", obj, control)
    dump = run(args.objdump, "-sr", obj)
    if ("4ab90000 000043e9 0100" not in dump
            or not re.search(r"00000002 +RELOC32 +someword", dump)):
        raise ValueError(dump)
    print("TC register and label, memory fixups and forward ADDA passed")
    pc = d / "pc.s"
    pc.write_text(""" section .text,code
 xref there
here: dc.l there-here
 dc.l there-here
 dc.l there-*
""")
    target = d / "target.o"
    script = d / "pc.ld"
    script.write_text("SECTIONS { .text 0 : { *(.text) } }\n")
    run(args.assembler, "--amiga-mot", "-m68000", "-o", obj, pc)
    dump = run(args.objdump, "-sr", obj)
    if dump.count("RELRELOC32") != 3 or "00000000 00000004 00000000" not in dump:
        raise ValueError(dump)
    pc.write_text(" section .text,code\n xdef there\nthere: rts\n")
    run(args.assembler, "--amiga-mot", "-m68000", "-o", target, pc)
    run(args.ld, "-T", script, "-o", d / "pc", obj, target)
    dump = run(args.objdump, "-s", d / "pc")
    if "0000000c 0000000c 00000004 4e75" not in dump:
        raise ValueError(dump)
    # Check both the compact load-file record and the loader's use of
    # the patch address, including a nonzero offset in each data hunk.
    pc.write_text(""" section code,code
 lea slot,a0
 add.l (a0),a0
 move.l (a0),d0
 rts
 section first,data
 dc.l 0,0
slot: dc.l answer-slot
 section second,data
 dc.l 0
answer: dc.l 42
""")
    run(args.assembler, "--amiga-mot", "-m68000", "-o", obj, pc)
    exe = d / "cross"
    run(args.ld, "--unique", "-s", "-o", exe, obj, expected=1)
    run(args.ld, "-amiga-pcrel32-reloc", "--unique", "-s", "-o", exe, obj)
    record = bytes.fromhex("00000004 000003fd 0001 0002 0008 0000 000003f2")
    if exe.read_bytes().count(record) != 1:
        raise ValueError("incorrect HUNK_RELRELOC32 in load file")
    run(args.volamos, exe, expected=42)
    for offset, status in [(65534, 0), (65536, 1)]:
        pc.write_text(f""" section first,data
 ds.b {offset}
slot: dc.l answer-slot
 section second,data
answer: dc.l 42
""")
        run(args.assembler, "--amiga-mot", "-m68000", "-o", obj, pc)
        run(args.ld, "-amiga-pcrel32-reloc", "--unique", "-s", "-o", exe, obj,
            expected=status)
    print("cross-hunk RELRELOC32, load-time displacement and offset limits passed")
    for operand, flags in [("$100008000", []), ("32768", ["--amiga-no-opt"])]:
        pc.write_text(f" lea {operand}(a0),a2\n")
        run(args.assembler, "--amiga-mot", "-m68000", *flags, "-o", obj, pc, expected=1)
    # A brief index uses the low byte for its displacement. A fixup one
    # byte early changes the index scale instead.
    pc.write_text(" section .text,code\n xref field\n move.w field(a2,d0.w),54(a5)\n rts\n")
    run(args.assembler, "--amiga-mot", "-l", "-m68000", "-o", obj, pc)
    assert "00000003 RELOC8" in run(args.objdump, "-r", obj)
    pc.write_text(" xdef field\nfield equ 6\n")
    run(args.assembler, "--amiga-mot", "-m68000", "-o", target, pc)
    run(args.ld, "-T", script, "-o", d / "indexed", obj, target)
    assert "3b720006 00364e75" in run(args.objdump, "-s", d / "indexed")
    pc.write_text(""" cmpi.l #0,(a1)+
 addi.l #1,d1
 subi.w #2,(a0)
 addi.w #8,12(a1)
 rts
""")
    run(args.assembler, "--amiga-mot", "-m68000", "-o", obj, pc)
    dump = run(args.objdump, "-s", obj)
    if "4a995281 55505069 000c4e75" not in dump:
        raise ValueError(dump)
    print("Linked external differences and immediate rewrites passed")
    repeat = d / "repeat.s"
    repeat.write_text(r""" xdef before,after
before:
put macro
 bra.s .n_\<REPTN>
 nop
.n_\<REPTN>
 dc.w REPTN
 endm
 rept 2
 put
 endr
 printv 12
 shs d0
 slo d1
 rept 3
 dc.b REPTN
 rept 2
 dc.b REPTN
 endr
 dc.b REPTN
 endr
 dc.b REPTN
after:
.value set 1
 if .value=0
 fail equality
 endc
 if .value=1
 dc.b $55
 endc
 rept 2
 dc.b \+
 endr
""")
    out = run(args.assembler, "--amiga-mot", "-m68000", "-o", obj, repeat)
    dump = run(args.objdump, "-st", obj)
    if ('$C 12 "...." %00000000000000000000000000001100' not in out
            or "60024e71 00006002 4e710001 54c055c1" not in dump
            or "00000100 01000101 02000102 ff550001" not in dump
            or any(not re.search(rf" g .* {name}$", dump, re.M)
                   for name in ("before", "after"))):
        raise ValueError(out + dump)
    print("Nested repeat indices, local SET, equality and exports passed")
    legacy = d / "legacy.s"
    legacy.write_text(""" xref ext
 dc.b ext,0
 dc.w ext
 dc.l ext
 jsr ext(a6)
 bsr.w ext
""")
    for flags, expected in [
            ([], ["RELOC8", "RELOC16", "RELOC16", "RELOC32", "RELRELOC16"]),
            (["--amiga-kick1-hunks"], ["RELRELOC8", "RELRELOC16", "RELRELOC16",
                                       "RELRELOC16", "RELOC32"])]:
        run(args.assembler, "--amiga-mot", "-m68000", "-l", *flags, "-o", obj, legacy)
        dump = run(args.objdump, "-sr", obj)
        records = re.findall(r"^[0-9a-f]+ +(\S+) +ext$", dump, re.M)
        if records != expected:
            raise ValueError(dump)
        if "00000000 00000000 4eae0000 61000000" not in dump:
            raise ValueError(dump)
    legacy.write_text(" dc.l ext-*\n")
    run(args.assembler, "--amiga-mot", "--amiga-kick1-hunks",
        "-o", obj, legacy, expected=1)
    print("Modern and Kickstart 1.x external references passed")
    unoptimized = d / "no-opt.s"
    unoptimized.write_text(""" bra.s nearby
 nop
nearby:
 bra done
 clr.l d0
 move.w d0,0(a1)
done:
 rts
""")
    run(args.assembler, "--amiga-mot", "--amiga-no-opt", "-m68000",
        "-o", obj, unoptimized)
    dump = run(args.objdump, "-s", obj)
    if "60024e71 60000008 42803340 00004e75" not in dump:
        raise ValueError(dump)
    for flags in [[], ["--amiga-mot", "--amiga-opt-speed"]]:
        run(args.assembler, "--amiga-no-opt", *flags, "-o", obj,
            unoptimized, expected=1)
    print("DevPac explicit short and implicit word branches passed")
    native = d / "native.s"
    native.write_text(""" machine 68020
 move.l #220,d0
 movem.l d2-d3,-(sp)
 movem.l (sp)+,d2-d3
 lsl.w #1,d0
 asl.w #1,d0
 move.w #0,lab
 cmp.w #1,lab
 cmp.w #0,lab
 cmp.w d1,d2
 tst.w lab
lab: rts
""")
    for mode, rows in [
            ("default", ["203c0000 00dc48e7 30004cdf 000ce348",
                         "d04033fc 00000000 002e0c79 00010000",
                         "002e4a79 0000002e b4414a7a 00024e75"]),
            ("all", ["203c0000 00dc48e7 30004cdf 000cd040",
                     "d0404279 0000002c 0c790001 0000002c",
                     "4a790000 002cb441 4a7a0002 4e754e71"])]:
        run(args.assembler, "--amiga-mot", "--amiga-phxass=" + mode,
            "-m68020", "-l", "-o", obj, native)
        dump = run(args.objdump, "-sr", obj)
        if dump.count("RELOC32") != 3 or any(row not in dump for row in rows):
            raise ValueError(dump)
    run(args.assembler, "--amiga-mot", "--amiga-phxass=bad", "-o", obj,
        native, expected=1)
    print("Default and OPT ! native instruction selections passed")
    fp = d / "fp.s"
    fp.write_text(""" machine 68020
 fpu
fraction equ.x 1.1
 ifnd fraction
 fail missing floating equate
 endc
 dc.x fraction
 fmove.x #fraction,fp1
 rts
""")
    for flags, last in [([], "cccccccd"), (["--amiga-phx-opt"], "cccccccd"),
                        (["--amiga-phxass"], "ccccd000")]:
        run(args.assembler, "--amiga-mot", *flags, "-o", obj, fp)
        dump = run(args.objdump, "-s", obj)
        if (f"3fff0000 8ccccccc {last} f23c4880" not in dump
                or f"3fff0000 8ccccccc {last} 4e75" not in dump):
            raise ValueError(dump)
    fp.write_text(""" machine 68020
 fpu
one equ 1
 fmove.s #one,fp0
 fmove.s #$1,fp1
 fmove.s #1+1,fp2
 fmove.s #1.5,fp3
 fmove.s #-2,fp4
 fdiv.s fp0,fp7
 fneg fp2
tmp equ -((48*3))(a5)
 lea.l tmp,a2
 movem.l d0-d1/a0,-(sP)
 moveq.w #-1,d5
 moveq.b #1,d3
 st.l d1
""")
    run(args.assembler, "--amiga-mot", "--amiga-phxass", "-o", obj, fp)
    dump = run(args.objdump, "-s", obj)
    for row in ("f23c4400 3f800000 f23c4480 00000001",
                "f23c4500 40000000 f23c4580 3fc00000",
                "f23c4600 c0000000 f20003a0 f200091a",
                "45f8ff70 48e7c080 7aff7601 50c1"):
        if row not in dump:
            raise ValueError(dump)
    fp.write_text("broken equ.x invalid\n")
    run(args.assembler, "--amiga-mot", "-o", obj, fp, expected=1)
    print("PhxAss and full-precision floating point encodings passed")
    features = d / "features.s"
    features.write_text(r""" machine 68020 pmmu
 machine 68851
 pflusha
 machine 68030
 pmove.l tc,(sp)
 pmove.d crp,(sp)
 machine mc68040
 pflusha
 machine 68881
 lsr.w d3
 bhs exit
 blo exit
 nop
exit rts
 clrfo
aaa fo.b 1
bbb fo.w 1
ccc fo.l 2
ddd fo.w 0
 dc.w aaa,bbb,ccc,ddd,__FO
 setfo 7
eee fo.b 1
 dc.w eee,__FO
sized macro
 move.\0 \1,\2
 endm
 sized.b d0,d1
 sized.w d0,d1
 dc.b "K\xF6\n",0
 section shared,bss_c
 cnop 0,6
 ds.b 6
 section shared,data_c
 dc.l 1
 section shared,bss_c
 ds.b 6
 section shared,data_c
 dc.l 2
""")
    run(args.assembler, "--amiga-mot", "--amiga-esc", "-o", obj, features)
    dump = run(args.objdump, "-sh", obj)
    for pattern in (r"f0002400 f0174200 f0174e00 f518e24b",
                    r"64046502 4e714e75 fffffffd fff5fff5",
                    r"fff50006 00061200 32004bf6 0a004e71",
                    r"shared\s+0000000c", r"shared\s+00000008",
                    r"00000001 00000002"):
        if not re.search(pattern, dump):
            raise ValueError(dump)
    features.write_text(" section text,code\n public marker\nmarker ds.w 0\n")
    run(args.assembler, "--amiga-mot", "-o", obj, features)
    dump = run(args.objdump, "-ht", obj)
    if ".text " in dump or not re.search(r"00000000\s+g\s+text.* marker", dump):
        raise ValueError(dump)
    print("Coprocessors, frame offsets, macro suffixes and named hunks passed")
    features.write_text(r"""testargs macro
 ifne \#-2
 fail wrong argument count
 endc
 if \1>0&&\2<=\1
 fail bad order
 endc
 endm
 testargs 1,2
 echo "Count ",123,",",not_defined
 fpu
 machine 68060
 machine 68000
 fsqrt.x fp1
 cmp.b #"\247",d0
""")
    output = run(args.assembler, "--amiga-mot", "--amiga-esc", "-o", obj, features)
    dump = run(args.objdump, "-s", obj)
    if "Count 123,<undefined>" not in output or "00a7" not in dump:
        raise ValueError(output + dump)
    for size, status in [(4, 0), (3, 1)]:
        features.write_text(f"""base bra limit
 dc.w 1
limit
 ifgt (*-base)-{size}
 fail "too large"
 endc
""")
        run(args.assembler, "--amiga-mot", "-o", obj, features, expected=status)
    structure = d / "structure.s"
    for count in ("missing", "label"):
        structure.write_text(f" rsreset\nfield rs.w {count}\n rsreset\nlabel: nop\n")
        run(args.assembler, "--amiga-mot", "-o", obj, structure, expected=1)
    structure.write_text(""" dc.w __RS
 rsreset
field rs.w 3
size equ __RS
 rsset 12
 dc.w __RS,size
 adda.w #2,a1
 adda.l #2,a1
 suba.w #2,a1
 adda.w #-3,a2
""")
    run(args.assembler, "--amiga-mot", "-o", obj, structure)
    dump = run(args.objdump, "-sr", obj)
    if "0000000c 00065449 54895549 574a4e71" not in dump or "RELOC" in dump:
        raise ValueError(dump)
    distance = d / "distance.s"
    distance.write_text(""" jsr external
 jmp external
 lea external,a0
 move.l external,d0
 jsr other
 jsr external.l
 move.l #254,d1
 section two,code
other rts
""")
    for options, calls, constant in [
            ([], 0, "223c0000 00fe"),
            (["--amiga-small-code"], 2, "223c0000 00fe"),
            (["--amiga-opt-speed"], 0, "727fd241"),
            (["--amiga-small-code", "--amiga-opt-speed"], 2, "727fd241")]:
        run(args.assembler, "--amiga-mot", *options, "-l", "-o", obj, distance)
        dump = run(args.objdump, "-sr", obj)
        code = "".join(re.findall(r"^ [\da-f]{4} (.{35})", dump, re.M)).replace(" ", "")
        if (len(re.findall(r"RELRELOC16\s+external", dump)) != calls
                or len(re.findall(r"\bRELOC32\s+external", dump)) != 5 - calls
                or not re.search(r"RELOC32\s+two", dump)
                or constant.replace(" ", "") not in code):
            raise ValueError(dump)
    distance.write_text(""" jsr close
 jsr close(pc)
 jmp close
 nop
close rts
 jsr faraway
 ds.b 33000
faraway rts
""")
    run(args.assembler, "--amiga-mot", "-m68000", "-o", obj, distance)
    dump = run(args.objdump, "-sr", "--stop-address=28", obj)
    if ("61084eba 00066002 4e714e75 4eb90000" not in dump
            or not re.search(r"0000000e\s+RELOC32\s+CODE", dump)):
        raise ValueError(dump)
    distance.write_text(""" move.l #low,d0
 move.l #high,d1
 move.l #outside,d2
 move.l #external,d3
 move.l #data_label,d4
low equ -128
high equ 127
outside equ 128
 data
data_label dc.l 0
""")
    run(args.assembler, "--amiga-mot", "-o", obj, distance)
    dump = run(args.objdump, "-sr", obj)
    if ("7080727f 243c0000 0080263c" not in dump
            or not re.search(r"0000000c\s+RELOC32\s+external", dump)
            or not re.search(r"00000012\s+RELOC32\s+DATA", dump)):
        raise ValueError(dump)
    distance.write_text(""" move.l #limit-base,d7
 move.l #large-base,d2
 move.l #base,d0
 data
base ds.b 127
limit dc.b 0
large dc.b 1
 align 1
 dc.b 2
 align 3
 dc.b 3
""")
    run(args.assembler, "--amiga-mot", "-o", obj, distance)
    dump = run(args.objdump, "-sr", obj)
    if ("7e7f243c 00000080 203c0000" not in dump
            or not re.search(r"0000000a\s+RELOC32\s+DATA", dump)
            or "0080 01000200 00000000 03000000" not in dump):
        raise ValueError(dump)
    distance.write_text(""" movea.l #limit-base,a1
 movea.l #large-base,a2
base ds.b 32767
limit dc.b 0
large rts
""")
    run(args.assembler, "--amiga-mot", "-m68030", "-o", obj, distance)
    dump = run(args.objdump, "-s", "--stop-address=16", obj)
    if "327c7fff 247c0000 80000000" not in dump:
        raise ValueError(dump)
    distance.write_text(""" movea.l #endcode-base,a1
base bra.s endcode
 ds.b 200
endcode rts
""")
    run(args.assembler, "--amiga-mot", "--amiga-phx-branches", "-m68030",
        "-o", obj, distance)
    dump = run(args.objdump, "-s", "--stop-address=16", obj)
    if "327c00cc 600000ca" not in dump:
        raise ValueError(dump)
    forward = d / "forward.s"
    forward.write_text(""" section text,code
 near a4
 xref ext
 move.l d0,first(a4)
 move.l first(a0),later(a3)
 move.l first(a0),ext(a4)
 move.l d1,ext(a4)
first equ 0
later equ 8
""")
    run(args.assembler, "--amiga-mot", "-m68030", "-l", "-o", obj, forward)
    dump = run(args.objdump, "-sr", obj)
    if ("28802750 00082950 00002941 00004e71" not in dump
            or len(re.findall(r"^0000000[8c]\s+DREL16\s+ext$", dump, re.M)) != 2):
        raise ValueError(dump)
    addresses = d / "addresses.s"
    addresses.write_text(""" section text,code
 xref ext
 movea.l #tgt,a0
 move.l #tgt+2,a1
 move.l #ext,a2
 movea.l #tgt-2,a3
tgt nop
 rts
""")
    run(args.assembler, "--amiga-mot", "-m68030", "-o", obj, addresses)
    dump = run(args.objdump, "-sr", obj)
    if ("41fa0010 43fa000e 45f90000 000047fa" not in dump
            or "00004e71 4e754e71" not in dump
            or not re.search(r"^0000000a\s+RELOC32\s+ext$", dump, re.M)):
        raise ValueError(dump)
    fields = d / "fields.s"
    fields.write_text(r"""offset set 0
reserve macro
\1 equ offset
offset set offset+\2
 endm
 reserve header, 20
 reserve body,4
 dc.l body,offset
""")
    run(args.assembler, "--amiga-mot", "-o", obj, fields)
    dump = run(args.objdump, "-s", obj)
    if "00000014 00000018" not in dump:
        raise ValueError(dump)
    aliases = d / "aliases.s"
    aliases.write_bytes(b" xref entry\nsrc_ptr equr a2\nptr equr src_ptr\n"
                        b"result_reg equr d3\nentry move.l (ptr)+,result_reg\n"
                        b" dc.b 'A\x1aB',0\n rts\n\x1a")
    run(args.assembler, "--amiga-mot", "-o", obj, aliases)
    dump = run(args.objdump, "-st", obj)
    if ("261a411a 42004e75" not in dump
            or not re.search(r"^00000000\s+g\s+CODE.* entry$", dump, re.M)):
        raise ValueError(dump)
    aliases.write_text("pair equr d0/d1\n nop\n")
    run(args.assembler, "--amiga-mot", "-o", obj, aliases, expected=1)
    empty = d / "empty.s"
    empty.write_text(""" section offsets
 xdef exported
exported equ -30
 section .text,code
 nop
""")
    run(args.assembler, "--amiga-mot", "-o", obj, empty)
    dump = run(args.objdump, "-t", obj)
    if not re.search(r"^ffffffe2\s+g\s+\*ABS\*.* exported$", dump, re.M):
        raise ValueError(dump)
    data_first = d / "data-first.s"
    data_first.write_text(""" section .data,data
 dc.l entry
 section .text,code
entry rts
""")
    run(args.assembler, "--amiga-mot", "-o", obj, data_first)
    dump = run(args.objdump, "-hr", obj)
    if (not re.search(r"^\s*0\s+\.data\s+00000004", dump, re.M)
            or not re.search(r"^\s*1\s+\.text\s+00000004", dump, re.M)
            or not re.search(r"^00000000\s+RELOC32\s+\.text$", dump, re.M)):
        raise ValueError(dump)
    constants = d / "constants.s"
    constants.write_text(""" cmpa.l #256,a1
 cmp.l #-1,a2
 cmpa.l #32768,a3
 cmp.l #0,d0
 cmpi.w #0,d1
 cmp.b #0,d2
 cmp.l #0,a0
 movea.l #464,a1
 move.l #0,a2
 move.l #-2,a3
""")
    for cpu, tail in (("68000", "4a414a02 b0fc0000 327c01d0 95ca367c"),
                      ("68030", "4a414a02 4a88327c 01d095ca 367cfffe")):
        run(args.assembler, "--amiga-mot", "-m" + cpu, "-o", obj, constants)
        dump = run(args.objdump, "-s", obj)
        if "b2fc0100 b4fcffff b7fc0000 80004a80" not in dump or tail not in dump:
            raise ValueError(dump)
    spaces = d / "spaces.s"
    spaces.write_text(""" section text,code
 move.l #3*4,d0
 move.l d1,(a0)+ * Save register
 move.w d0,slot + 2
slot dc.l 0
 dc.l 1 | 2 | 16
""")
    run(args.assembler, "--amiga-mot", "--amiga-spaces", "-o", obj, spaces)
    dump = run(args.objdump, "-sr", obj)
    if ("700c20c1 33c00000 000c0000 00000000" not in dump
            or "0010 00134e71" not in dump
            or not re.search(r"^00000006\s+RELOC32\s+text$", dump, re.M)):
        raise ValueError(dump)
    absolute = d / "absolute.s"
    absolute.write_text(""" opt 0
 lea target,a0
 move.l 4,d0
 move.l 0(a2),d1
 move.l d2,0(a1)
target bra.s done
 nop
done rts
""")
    run(args.assembler, "--amiga-mot", "--amiga-phx-branches", "-o", obj, absolute)
    dump = run(args.objdump, "-s", obj)
    if ("41f90000 00142039 00000004 222a0000" not in dump
            or "23420000 60000004 4e714e75" not in dump):
        raise ValueError(dump)
    restore = d / "restore.s"
    restore.write_text(""" movem.l a6,-(sp)
 movem.l (sp)+,a6
 movem.l a2-a3,-(sp)
 movem.l (sp)+,a2-a3
 movem.l d2/d4,-(sp)
 movem.l (sp)+,d2/d4
 movem.l d3,-(sp)
 movem.l (sp)+,d3
""")
    run(args.assembler, "--amiga-mot", "-m68030", "-o", obj, restore)
    dump = run(args.objdump, "-s", obj)
    if ("48e70002 2c5f48e7 0030245f 265f48e7" not in dump
            or "28004cdf 001448e7 10004cdf 00084e71" not in dump):
        raise ValueError(dump)
    branches = d / "branches.s"
    branches.write_text(""" output ignored_name
 section text,code
 bne.s distant
 ds.b 200
distant move.l (4 + 2,a1),d0
""")
    run(args.assembler, "--amiga-mot", "-m68030", "-o", obj, branches, expected=1)
    run(args.assembler, "--amiga-mot", "--amiga-phx-branches", "-m68030",
        "-o", obj, branches)
    dump = run(args.objdump, "-s", obj)
    if "660000ca" not in dump or "20290006" not in dump:
        raise ValueError(dump)
    branches.write_text(" beq.w nearby\n nop\nnearby rts\n")
    for flags, expected in (([], "67000004 4e714e75"),
                            (["--amiga-phx-branches"], "67024e71 4e754e71")):
        run(args.assembler, "--amiga-mot", "-m68030", *flags, "-o", obj, branches)
        dump = run(args.objdump, "-s", obj)
        if expected not in dump:
            raise ValueError(dump)
    unoptimized = d / "unoptimized.s"
    unoptimized.write_text(""" opt 0
 move.l #1,d0
 lea 4(a0),a0
 bra target
 nop
target rts
""")
    run(args.assembler, "--amiga-mot", "-m68020", "-o", obj, unoptimized)
    dump = run(args.objdump, "-s", "-j", "CODE", obj)
    if "203c0000 000141e8 00046000 00044e71" not in dump:
        raise ValueError(dump)
    split = d / "split.s"
    split.write_text(" section .text\n dc.l 1\n section other\n dc.l 2\n")
    run(args.assembler, "--amiga-mot", "-o", obj, split)
    dump = run(args.objdump, "-h", obj)
    for name in (".text", "other"):
        if not re.search(r"^\s*\d+\s+" + re.escape(name)
                         + r"\s+00000004.*\n.*\bCODE\b", dump, re.M):
            raise ValueError(dump)
    split.write_text(" dc.l 1\n section .text,code\n dc.l 2\n")
    run(args.assembler, "--amiga-mot", "-o", obj, split)
    for name, value in (("CODE", "00000001"), (".text", "00000002")):
        dump = run(args.objdump, "-s", "-j", name, obj)
        if "0000 " + value not in dump:
            raise ValueError(dump)
    near = d / "near.s"
    near.write_text(""" section text,code
 xref ext
 near a4,-2
 move.l ext(a4),d0
 move.l ext+6(a4),d1
 bra.b 1$
 nop
1$ rts
""")
    run(args.assembler, "--amiga-mot", "-m68030", "-o", obj, near)
    dump = run(args.objdump, "-sr", obj)
    if ("202c0000 222c0006 60024e71 4e754e71" not in dump
            or len(re.findall(r"^0000000[26]\s+DREL16\s+ext$", dump, re.M)) != 2):
        raise ValueError(dump)
    cpu = d / "cpu.s"
    cpu.write_text(""" section text,code
 dc.l __CPU
 mc68040
 dc.l __CPU
 machine 68020
 dc.l __CPU
 blk.w 2,$abcd
""")
    run(args.assembler, "--amiga-mot", "-m68030", "-o", obj, cpu)
    dump = run(args.objdump, "-s", obj)
    if "000109be 000109c8 000109b4 abcdabcd" not in dump:
        raise ValueError(dump)
    memory = d / "memory.s"
    memory.write_text(""" idnt test_module
 section text,code_c
 nop
 section points,Data_C
 dc.l 5
 section buffer,bss_f
 ds.l 1
""")
    run(args.assembler, "--amiga-mot", "-o", obj, memory)
    # HUNK_UNIT, then three named hunks. GNU stores memory flags on sizes.
    expected = bytes.fromhex("""
        000003e7 00000003 74657374 5f6d6f64 756c6500
        000003e8 00000001 74657874 000003e9 40000001 4e714e71 000003f2
        000003e8 00000002 706f696e 74730000 000003ea 40000001 00000005 000003f2
        000003e8 00000002 62756666 65720000 000003eb 80000001 000003f2
    """)
    if obj.read_bytes() != expected:
        raise ValueError("incorrect unit or chip/fast memory records")
    memory.write_text(" section buf,bss\n dc.l 1\n section buf,bss_c\n ds.l 1\n")
    run(args.assembler, "--amiga-mot", "-o", obj, memory)
    if bytes.fromhex("000003eb 40000002") not in obj.read_bytes():
        raise ValueError("reopened BSS lost its allocation size or chip flag")
    memory.write_text(" section buf,bss_c\n section buf,bss_f\n")
    run(args.assembler, "--amiga-mot", "-o", obj, memory, expected=1)
    redefine = d / "redefine.s"
    redefine.write_text("""LABEL macro
 dc.l 1
 endm
Label macro
 dc.l 2
 endm
 code
 LABEL
 Label
 data_f
 dc.l 3
 bss_c
 ds.l 2
""")
    run(args.assembler, "--amiga-mot", "-o", obj, redefine)
    dump = run(args.objdump, "-hs", obj)
    if ("00000001 00000002" not in dump or "CODE" not in dump
            or "DATA_F" not in dump or "BSS_C" not in dump):
        raise ValueError(dump)
    # An unreferenced common has to reach the linker from an object with
    # a single section too.
    (d / "common.s").write_text(" section code,code\n comm shared,32\n rts\n")
    (d / "user.s").write_text(" section code,code\n xref shared\n lea shared,a0\n rts\n")
    run(args.assembler, "--amiga-mot", "-o", d / "common.o", d / "common.s")
    run(args.assembler, "--amiga-mot", "-l", "-o", d / "user.o", d / "user.s")
    run(args.ld, "-o", d / "common.exe", d / "common.o", d / "user.o")
    bss = d / "reserve.s"
    bss.write_text(""" cseg
 lea buf,a0
 bss buf,5
 rts
 dseg
 bss more,3*2
 dc.l more
 cseg
 nop
 xdef buf,more
""")
    run(args.assembler, "--amiga-mot", "-l", "-m68000", "-o", obj, bss)
    dump = run(args.objdump, "-hsrt", obj)
    if (not re.search(r"BSS\s+0000000c", dump)
            or not re.search(r"^00000005\s+g\s+BSS.* more$", dump, re.M)
            or "41f90000 00004e75 4e714e71" not in dump
            or dump.count("RELOC32           BSS") != 2
            or "Contents of section DATA:" not in dump):
        raise ValueError(dump)
    bss.write_text(""" section regs,bss
 org $1000
 xdef first,second
first ds.l 1
second ds.w 2
""")
    run(args.assembler, "--amiga-mot", "-o", obj, bss)
    dump = run(args.objdump, "-ht", obj)
    if (".text" in dump or not re.search(r"regs\s+00000008", dump)
            or not re.search(r"^00001004\s+g\s+\*ABS\*.* second$", dump, re.M)):
        raise ValueError(dump)
    print("BSS-only layout and absolute ORG reservations passed")
    fixed = d / "fixed.s"
    org_args = [args.assembler, "--amiga-mot", "--amiga-org", "-l", "-m68000",
                "-o", obj, fixed]
    # In a fixed image labels are numbers in any expression.
    fixed.write_text(""" opt p+
 dc.l top
 org $10
top: bra tail
 nop
 dcb.w 8-((*-top)/2),$1234
tail: dcb.l 2+(*-tail)/4,top
 ifeq top
 fail a label above zero
 endc
 ifgt *-$38
 fail too long
 endc
 dc.w top+tail,(top<<4)>>2
 dc.l top
 rsset top
 rs.b 1
 rseven
two rs.w 1
 dc.w two
scope: rts
.x: nop
other: rts
scope\\.y: nop
 dc.w scope\\.y-scope\\.x
""")
    run(*org_args, "--amiga-opt-speed")
    dump = run(args.objdump, "-s", obj)
    fixed.write_text(" org $10\nl: bra m\n nop\nm: rts\n ifgt *-$16\n fail too long\n endc\n")
    run(*org_args)
    fixed.write_text(" org $10\nl: bra m\n nop\nm: rts\n ifgt *-$15\n fail too long\n endc\n")
    run(*org_args, expected=1)
    if any(row not in dump for row in (
            "0000 00000010 00000000", "0010 600e4e71 12341234 12341234 12341234",
            "0020 00000010 00000010 00300040 00000010", "0030 00124e75 4e714e75 4e710004")):
        raise ValueError(dump)
    fixed.write_text(" org $20\n bra.s $38\n bra.w $38\n dbf d0,$38\n bne $38\n"
                     " beq.w target\n dbf d1,target\ntarget equ $38\n")
    run(*org_args)
    dump = run(args.objdump, "-sr", obj)
    if ("60166000 001451c8 0010660c 6700000a" not in dump
            or "51c90006" not in dump or "RELOC" in dump.replace("RELOCATION", "")):
        raise ValueError(dump)
    fixed.write_text(""" org 0
 dc.b "abcd", 0, "xyz"
 dcb.b $10-*,0
 org $200
src: dc.w 0
dst: dc.w 0
last equ src+$7dff
far equ src+$7e00
 org $10000
 move.w src,dst
 move.w src,far
 move.w far,dst
 move.w last,d0
 move.w far,d0
 lea $10000-(finish-begin),a0
 lea $50000-(finish-begin),a1
begin: dc.w 1
finish:
""")
    run(*org_args, "--amiga-spaces", "--amiga-opt-speed")
    low = run(args.objdump, "-s", "--stop-address=16", obj)
    high = run(args.objdump, "-s", "--start-address=0x10000", obj)
    if ("61626364 0078797a 00000000 00000000" not in low
            or "31f80200 020233f8 02000000 800031f9" not in high
            or "00008000 02023038 7fff3039 00008000" not in high
            or "41faffdc 43f90004 fffe0001" not in high):
        raise ValueError((low, high))
    for origin, expected in [(0, "327c0008 307c0008 4e750000"),
                             (65536, "227c0001 000c207c 0001000c 4e750001")]:
        fixed.write_text(f" org {origin}\n load {origin}\n jumpptr there\n"
                         " move.l #there,a1\n movea.l #there,a0\n"
                         "there: rts\n dc.w (there>>16)&$ffff\n")
        run(*org_args)
        dump = run(args.objdump, "-s", obj)
        if expected not in dump:
            raise ValueError(dump[-200:])
    fixed.write_text(" org 0\n dc.l 0\nhere: move.l #here,d3\n")
    run(*org_args)
    dump = run(args.objdump, "-sr", obj)
    if "00000000 7604" not in dump or "RELOC" in dump:
        raise ValueError(dump)
    fixed.write_text(" dc.l 0\nhere: move.l #here,d3\n")
    run(*org_args)
    dump = run(args.objdump, "-sr", obj)
    if "00000000 263c0000 0004" not in dump or "RELOC32" not in dump:
        raise ValueError(dump)
    fixed.write_text(" org $20\nhi: dc.b $ac\n org $10\nlo: dc.l hi\n rts\n")
    run(*org_args)
    dump = run(args.objdump, "-srt", obj)
    if (not re.search(r"^00000010\s+g\s+\*ABS\*.* __amiga_org_start$", dump, re.M)
            or not re.search(r"^00000021\s+g\s+CODE.* __amiga_org_end$", dump, re.M)
            or "00000020 4e750000 00000000 00000000" not in dump
            or not re.search(r"^ 0020 ac", dump, re.M)):
        raise ValueError(dump)
    fixed.write_text(" org $80400\n jmp $80410\n jsr $80420\n move.l $80490,d0\n")
    run(*org_args)
    dump = run(args.objdump, "-s", "--start-address=0x80400", obj)
    if "600e611c 203a008a" not in dump:
        raise ValueError(dump)
    fixed.write_text(" jmp $10000\n org $10000\n"
                     " dc.w (block+2)/65536,(block+2)&65535\nblock: rts\n")
    run(*org_args)
    dump = run(args.objdump, "-t", obj)
    if not re.search(r"^00000006\s+g\s+CODE.* __amiga_org_prefix_end$", dump, re.M):
        raise ValueError(dump)
    dump = run(args.objdump, "-s", "--start-address=0x10000", obj)
    if "00010006 4e754e71" not in dump:
        raise ValueError(dump)
    fixed.write_text(" org $10000\n lea $18002(pc),a0\n rts\n")
    run(*org_args, expected=1)
    run(*(("-m68020" if arg == "-m68000" else arg) for arg in org_args))
    dump = run(args.objdump, "-s", "--start-address=0x10000", obj)
    if "41fb0170 00008000 4e75" not in dump:
        raise ValueError(dump)
    fixed.write_text(" org $10000\n lea $18000(pc),a0\n lea here-$18000(a0),a1\nhere: rts\n")
    run(*org_args)
    dump = run(args.objdump, "-s", "--start-address=0x10000", obj)
    if "41fa7ffe 43e88008 4e75" not in dump:
        raise ValueError(dump)
    for bad in (" ds.b 8\n org 4\n rts", " section a,code\n nop\n org 4\n rts",
                " org $20\n dc.l 1\n org $22\n dc.b 2", " org -1", " org $1000000",
                " org missing"):
        fixed.write_text(bad + "\n")
        run(*org_args, expected=1)
    print("Fixed origins, ordering, PC displacements and overlap diagnostics passed")
    stream = [args.assembler, "--amiga-mot", "--amiga-no-opt", "--amiga-org-stream",
              "-m68000", "-l", "-o", obj, fixed]
    fixed.write_text(" section bin,code\n org 0\n dc.l last/4,foo,bar\n org 0\n"
                     "foo: bra.s bar\n nop\nbar: lea foo(pc),a2\nlast:\n"
                     " org 0\n dc.l last,foo,bar\n")
    run(*stream)
    dump = run(args.objdump, "-srt", obj)
    assert "00000002 00000000 00000004 60024e71" in dump, dump
    assert "45fafffa 00000008 00000000 00000004" in dump, dump
    assert "RELOCATION RECORDS" not in dump, dump
    fixed.write_text(" section bin,code\n org 0\n dc.b 1\n org 0\nstart: dc.b 2\n"
                     " even\nthing: dc.l start,thing\n org 0\nother: dc.w other-start,thing-other\n")
    run(*stream)
    dump = run(args.objdump, "-srt", obj)
    assert "01020000 00000000 00000200 000002" in dump, dump
    assert re.search(r"^0000000f\s+g\s+bin.* __amiga_org_end$", dump, re.M), dump
    for bad in (" org 1", " org 0\n dc.l missing", " nop\n org 0"):
        fixed.write_text(bad + "\n")
        run(*stream, expected=1)
    print("Sequential ORG 0 blocks and block-local offsets passed")
    optimized = ["--amiga-opt-speed" if arg == "--amiga-no-opt" else arg for arg in stream]
    fixed.write_text("base=$6000\n opt nocase\n move.l #stack,sp\n lea payload(pc),a0\n"
                     "payload:\n org base\nstart: bra done\n dc.l start\n"
                     "done: lea start(pc),a1\n rts = end\nstack=$5000\n")
    run(*optimized)
    dump = run(args.objdump, "-sr", obj)
    assert "3e7c5000 41fa0002 60040000 600043fa" in dump and "fff84e75" in dump
    assert "RELOCATION RECORDS" not in dump
    wide = ["-m68020" if arg == "-m68000" else arg for arg in optimized]
    fixed.write_text(" org $9000\n lea $9008.w(pc),a0\n lea $9008(pc,d0.w),a1\n rts\n")
    for command in (optimized, wide):
        run(*command)
        dump = run(args.objdump, "-sr", obj)
        assert "41fa0006 43fb0002 4e75" in dump and "RELOCATION RECORDS" not in dump, dump
    fixed.write_text(" org $9000\n lea $19100(pc),a0\n lea $19000(pc,d1.l),a1\n rts\n")
    run(*optimized, expected=1)
    run(*wide)
    dump = run(args.objdump, "-sr", obj)
    assert "41fb0170 000100fe 43fb1930 0000fff6" in dump and "RELOCATION RECORDS" not in dump, dump
    fixed.write_text(" org $9000\n lea $11002(pc),a0\n")
    run(*optimized, expected=1)
    fixed.write_text(" org $201\nhere: rts\n dc.w here\n")
    run(*optimized)
    dump = run(args.objdump, "-sr", obj)
    assert "004e7502 02000000" in dump and "RELOCATION RECORDS" not in dump, dump
    fixed.write_text(" org $4e4\n move.l #foo,a0\n move.l #foo+4,a1\n lea foo,a2\nfoo: rts\n")
    run(*optimized)
    dump = run(args.objdump, "-sr", obj)
    assert "307c04f0 327c04f4 45f804f0 4e75" in dump and "RELOCATION RECORDS" not in dump, dump
    fixed.write_text(" org $66000\n lea $64f50,a0\n lea $64f50.l,a1\n"
                     " move.l #$64f50,a2\n move.l $64f50,d0\n rts\n")
    run(*optimized)
    dump = run(args.objdump, "-sr", obj)
    assert "41faef4e 43f90006 4f50247c 00064f50" in dump and "203aef3e 4e75" in dump, dump
    assert "RELOCATION RECORDS" not in dump
    fixed.write_text(" org $20000\n lea $18002,a0\n lea $28005,a1\n"
                     " lea $2800a,a2\n lea $1800f,a3\n")
    run(*optimized)
    dump = run(args.objdump, "-sr", obj)
    assert "41fa8000 43fa7fff 45f90002 800a47f9" in dump and "0001800f" in dump, dump
    assert "RELOCATION RECORDS" not in dump
    fixed.write_text(" org $100\n dc.b 1\n rorg 6,$aa\nhere: dc.w here\n"
                     " org $40\n dc.b 2\n rorg 4\nend2: dc.w end2\n")
    run(*optimized)
    dump = run(args.objdump, "-sr", obj)
    assert "01aaaaaa aaaa0106 02000000 00444e71" in dump, dump
    fixed.write_text(" org $200\n bra lab\n rorg 12\nlab: rts\n")
    run(*optimized)
    dump = run(args.objdump, "-sr", obj)
    assert "600a0000 00000000 00000000 4e754e71" in dump, dump
    fixed.write_text(" org $200\n dc.l 2\n rorg 2\nfoo: dc.w foo\n")
    run(*optimized)
    dump = run(args.objdump, "-sr", obj)
    assert "00000002 02044e71" in dump, dump
    fixed.write_text(" org $200\n rorg -1\n")
    run(*optimized, expected=1)
    fixed.write_text(" org $f0000000\nstart: dc.l start\n lea start(pc),a1\n rts\n")
    run(*optimized)
    dump = run(args.objdump, "-sr", obj)
    assert "f0000000 43fafffa 4e754e71" in dump and "RELOCATION RECORDS" not in dump
    for origin, expected in (("$6000", "327c6000 4e710000 60004e71"),
                             ("$16000", "227c0001 60004e71 00016000")):
        fixed.write_text(f" move.l #payload,a1\n org {origin}\npayload: nop\n dc.l payload\n")
        run(*optimized)
        dump = run(args.objdump, "-sr", obj)
        assert expected in dump and "RELOCATION RECORDS" not in dump, dump
    for origin, expected in (("$6010", "4e71600e 4e7160ee 4e754e71"),
                             ("$6100", "4e716000 00fe4e71 6000fefe 4e754e71")):
        fixed.write_text(" nop\n org $6000\nstart: bra next\n nop\n"
                         f" org {origin}\nnext: bra start\n rts\n")
        run(*optimized)
        assert expected in run(args.objdump, "-s", obj)
    fixed.write_text(" section loader,code_f\n dc.l payload,entry\npayload:\n org $402\n"
                     "entry: bra.s done\n dc.l entry\ndone: lea entry(pc),a0\n"
                     " cnop 0,8\n dc.l *\n")
    run(*stream, "--amiga-devpac")
    dump = run(args.objdump, "-srt", obj)
    assert "00000008 00000402 60040000 040241fa" in dump, dump
    assert "fff80000 00000000 04104e71" in dump, dump
    assert dump.count("RELOC32") == 1 and "00000000 RELOC32" in dump, dump
    assert "__amiga_org_end" not in dump, dump
    print("Embedded Devpac origin, loader relocation and physical padding passed")
    quotes = d / "quotes.s"
    quotes.write_text("""\
 section .text,code
 move.l #"A, B", d0
 move.l #"IT'S", d1
 move.l d0, d1 * "
 rts
""")
    run(args.assembler, "--amiga-mot", "--fatal-warnings", "-o", obj, quotes)
    if "203c412c 2042223c 49542753 22004e75" not in run(args.objdump, "-s", obj):
        raise ValueError("quoted operands differ")
    quotes.write_text(' move.l #"bad,d0\n rts\n')
    run(args.assembler, "--amiga-mot", "-o", obj, quotes, expected=1)
    print("Quoted operands, comments and malformed input passed")
    forms = d / "forms.s"
    forms.write_text("""\
 section .text,code
 sub.w #56,sp
 add.l #40,a1
 and.w #123,d2
 andi.w #123,d2
 clr.l d0
 move.l #0,a2
 muls.l d5,d1
 mulu.l d5,d2
 muls.l d5,d1:d2
 move.l #0,(a0)
""")
    run(args.assembler, "--amiga-mot", "-m68030", "-o", obj, forms)
    dump = run(args.objdump, "-s", obj)
    if ("4fefffc8 43e90028 c47c007b 0242007b" not in dump
            or "700095ca 4c051801 4c052002 4c052c01" not in dump
            or "42904e71" not in dump):
        raise ValueError(dump)
    forms.write_text(" move.l #0,(a0)\n rts\n")
    run(args.assembler, "--amiga-mot", "-m68000", "-o", obj, forms)
    if "20bc0000 00004e75" not in run(args.objdump, "-s", obj):
        raise ValueError("early CPU zero store changed")
    print("Motorola encodings and CPU-specific zero stores passed")
    forms.write_text("""\
 movem.l d0/a3,-(sp)
 movem.l (sp)+,d0/a3
 lsl.w #1,d0
 jsr target
 nop
target:
 rts
""")
    for cpu, flags, expected in [
            ("68030", [], "48e78010 4cdf0801 e3484eba"),
            ("68030", ["--amiga-phx-opt"], "2f0b2f00 201f265f d0406102"),
            ("68060", ["--amiga-phx-opt"], "2f0b2f00 201f265f e3486102")]:
        run(args.assembler, "--amiga-mot", "-m" + cpu, *flags, "-o", obj, forms)
        dump = run(args.objdump, "-s", obj)
        if expected not in dump:
            raise ValueError(dump)
    print("Optional branch, MOVEM and shift rewrites passed")
    forms.write_text(r""" opt o+
 move.l 4(sp),alias-base(a5)
 move.l 8(sp),other-base(a5)
 bra.s next
next:
 move.l #192,d0
 lea 8(a0),a0
 move.l #127,-(sp)
 cmpa.w #0,a3
 dc.b 'q\_s','a\nb',0
base:
alias:
 dc.l 0
other:
 dc.l 0
""")
    run(args.assembler, "--amiga-mot", "--amiga-phx-opt", "-m68030",
        "-o", obj, forms)
    dump = run(args.objdump, "-s", obj)
    if ("2aaf0004 2b6f0008 00047060 d0405088" not in dump
            or "4878007f 4a8b7171 5f73610a 6200" not in dump):
        raise ValueError(dump)
    print("Forward differences, fall-through branches and escapes passed")
    source = here / "amiga-mot-run.s"
    for bad in (" opt o+\n bra.s distant\n ds.b 130\ndistant: rts",
                " einline",
                " addq.w #finish-begin,d0\nbegin: ds.b 9\nfinish: rts",
                " lsr.b #finish-begin,d3\nbegin:\nfinish: rts",
                " addq.w #cnt,d0\ncnt equ 9", " subq.l #cnt,a0\ncnt equ 0",
                " lsl.w #unknown,d0", " ror.b #target,d2\ntarget: nop",
                " emitbad macro\n dc.b \"\\<missing>\"\n endm\n emitbad",
                " machine 68080\n perm #-1,d0,d1",
                " machine 68080\n perm #4096,d1,d2",
                " machine 68080\n perm #unknown,d1,d2",
                " machine 68080\n perm #too_big,d1,d2\ntoo_big equ 4096",
                " machine 68080\n perm #1,(a1),d1",
                " machine 68020\n perm #1,d0,d1",
                " machine 68080\n movs.l (a1),d1",
                "base: dw target-base\n ds.b 65534\ntarget: rts",
                " opt o-\n dbra d0,$10002", " bne $10000", " bra.s $2",
                " move.b 7(a1),", " add.w ,d2",
                " machine 68000\n clr.b z(a5)\nz equ $12345",
                " machine 68000\n jmp z(pc,d0.w)\nz equ 200",
                " assert 1==2,\"x\"", " fpu 2", " addq.w #1<<z,d0\nz equ 5", " move.l d0,d1,,",
                " MACRO<test\n ENDM", " section sprites,bss,unknown"):
        invalid = d / "invalid.s"
        invalid.write_text(bad + "\n")
        run(args.assembler, "--amiga-mot", "-o", obj, invalid, expected=1)
    for flags in (["--amiga-opt-st"], ["--amiga-opt-movem"],
                  ["--amiga-opt-size"], ["--amiga-opt-clr"],
                  ["--amiga-vasm-16"], ["--amiga-sdreg=5"], ["--amiga-mot", "--amiga-sdreg=8"]):
        run(args.assembler, *flags, "-o", obj, source, expected=1)
    for cpu in ("68000", "68030", "68060"):
        run(args.assembler, "--amiga-mot", "--amiga-sdreg=5", "-m" + cpu,
            "-o", obj, source)
        run(args.ld, "-m", "amiga_bss", "-T", here / "amiga-mot-run.x",
            "-o", exe, obj)
        run(args.volamos, exe, expected=42)
        print(f"VolamOS returned 42 for -m{cpu}")
    reserve = d / "merged.s"
    reserve.write_text(""" section .text,code
 xref _LinkerDB,__BSSBAS,__BSSLEN
 move.l a5,-(sp)
 lea _LinkerDB,a5
 moveq #10,d0
 lea __BSSBAS,a0
 move.l #__BSSLEN,d1
 cmp.l #2,d1
 bne.s done
 tst.l word2(a5)
 bne.s done
 move.l #42,4(a0)
 move.l word2(a5),d0
done:
 move.l (sp)+,a5
 rts
 section __MERGED,bss
word1 ds.l 1
word2 ds.l 1
""")
    run(args.assembler, "--amiga-mot", "--amiga-sdreg=5", "--amiga-phx-opt",
        "-m68030", "-o", obj, reserve)
    run(args.ld, "-m", "amiga_bss", "-T", here / "amiga-mot-run.x",
        "-o", exe, obj)
    run(args.volamos, exe, expected=42)
    print("VolamOS verified __BSSBAS, __BSSLEN and A5-relative access")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, help="unmodified upstream assembler")
    for name in ("assembler", "objdump", "ld", "volamos"):
        parser.add_argument(name, type=Path)
    with tempfile.TemporaryDirectory() as tmp:
        check(parser.parse_args(), Path(tmp))
