# Amiga assembly corpus shortlist

## Discovery

The [full CSV index](amiga-mot-index.csv) records a discovery snapshot
from 21 December 2026. Eight GitHub searches over 22 result pages
returned 798 distinct public repositories after excluding declared
forks. Of these, 32 had no matching filenames and nine more repeated
an entire set of source and include blobs. The index has 757 rows.
748 have source candidates, 414 have includes and 322 have both
source candidates and at least one recognized build filename.

The index is a queue for inspection. Search hits include other CPUs,
cross-platform repositories, collections, generated files and projects
which mention Amiga only in passing. Shared SDKs can still overlap
between otherwise different projects. Do not use the index as the
denominator of a compatibility percentage.

The revision column is the GitHub recursive HEAD response SHA. The
30 shortlisted pins were checked against commit metadata. The last
column lists zero-based query numbers in the search script. The recipes
column counts Makefile, GNUmakefile, smakefile, build.sh, build.bat and
build.ps1 files anywhere in the tree. A fresh cache refreshes the
snapshot. Reusing the original cache reproduced the CSV byte for byte.

```sh
python gas/testsuite/gas/m68k/amiga-mot-search.py "$CACHE" --pages 10 \
  --index gas/doc/amiga-mot-index.csv
```

Review newly discovered repositories before executing any code. Check
the target CPU, assembler switches, includes, generated prerequisites
and the translation unit named by the recipe. Prefer standalone sources
with a reproducible reference command. For mixed platforms, record only
the m68k subset in the test manifest. Keep repositories outside this tree.

## First 30 repositories

The links pin source revisions. The recipe link points to a build file
for inspection. The counts cover .s and .asm plus .a68 and .asm68k,
and .i, .inc and .is for includes, ignoring case. They include fragments
and other CPUs. A match on a suffix alone does not establish a dialect.

| Repository | Sources | Includes | Recipe | Coverage to check | Both / reference / total |
|---|---:|---:|---|---|---:|
| [alexalkis/library](https://github.com/alexalkis/library/tree/479c3bb6f32fc683cfe151622f8ac37a5e27e6d8) | 2 | 5 | [build](https://github.com/alexalkis/library/blob/479c3bb6f32fc683cfe151622f8ac37a5e27e6d8/Makefile) | vasm -esc and NDK angle brackets | 2 / 2 / 2 |
| [alpine9000/amiga_examples](https://github.com/alpine9000/amiga_examples/tree/fd81af3cca204ba543dac8ef697aa41839b80155) | 147 | 50 | [build](https://github.com/alpine9000/amiga_examples/blob/fd81af3cca204ba543dac8ef697aa41839b80155/Makefile) | Trackdisk and music examples, VASM_EXTRA_ARGS | 59/59 match with staged assets |
| [amigadev/agaos](https://github.com/amigadev/agaos/tree/0462dd88f0888e8437e4187d54bd4ea5284c5509) | 41 | 1 | [build](https://github.com/amigadev/agaos/blob/0462dd88f0888e8437e4187d54bd4ea5284c5509/Makefile) | Native PhxAss, separate preprocessed .S | 38/40 match native 4.40 |
| [amigadev/trackloader](https://github.com/amigadev/trackloader/tree/53679d83aeb1e4f686849cae0ca87e271cdb115e) | 3 | 1 | [build](https://github.com/amigadev/trackloader/blob/53679d83aeb1e4f686849cae0ca87e271cdb115e/Makefile) | vasm -Fvobj -m68000 boot blocks | 2 / 2 / 3 |
| [arnaud-carre/ldos](https://github.com/arnaud-carre/ldos/tree/9eb7d694e30856c66d1529fad9c73545ff2638ca) | 15 | 2 | [build](https://github.com/arnaud-carre/ldos/blob/9eb7d694e30856c66d1529fad9c73545ff2638ca/demo/build.sh) | Demo build delegation to inspect | 2/2 match with branch relaxation |
| [AxisOxy/Planet-Rocklobster](https://github.com/AxisOxy/Planet-Rocklobster/tree/3eba7836b18aca13ddbf2c9b579ba926d0aa8b86) | 46 | 186 | [build](https://github.com/AxisOxy/Planet-Rocklobster/blob/3eba7836b18aca13ddbf2c9b579ba926d0aa8b86/demo/build/build.bat) | 68000 objects and 68010 launcher | 23/23 objects and both flat files match |
| [ChuckyGang/DiagROMV2](https://github.com/ChuckyGang/DiagROMV2/tree/7d7b1658274c5e73a99819bd392accfb26de956c) | 19 | 6 | [build](https://github.com/ChuckyGang/DiagROMV2/blob/7d7b1658274c5e73a99819bd392accfb26de956c/Makefile) | Diagnostic ROM with multiple entry files | 19/19 objects match |
| [cnvogelg/romdisk](https://github.com/cnvogelg/romdisk/tree/8c5b2fcb0e57424f8c73f27c0ad235df3c0fb879) | 6 | 0 | [build](https://github.com/cnvogelg/romdisk/blob/8c5b2fcb0e57424f8c73f27c0ad235df3c0fb879/Makefile) | -m68000 -Fhunk disk driver, EQUR | 6 / 6 / 6 |
| [DutchRetroGuy/AmigaAudioMixer](https://github.com/DutchRetroGuy/AmigaAudioMixer/tree/e132dc03bf19e761aa18c39fe477765770709fde) | 32 | 56 | [build](https://github.com/DutchRetroGuy/AmigaAudioMixer/blob/e132dc03bf19e761aa18c39fe477765770709fde/makefile) | Mixer and converter with shared headers | 45/45 object probes match |
| [dverite/adebug-amiga](https://github.com/dverite/adebug-amiga/tree/4dc370c86b62273405b996f736ad8b7118a83a7e) | 20 | 0 | [build](https://github.com/dverite/adebug-amiga/blob/4dc370c86b62273405b996f736ad8b7118a83a7e/src/Makefile) | Native asm inputs, vasm with adjusted CCR suffixes | 3 / 3 / 3 |
| [erique/playsid.library](https://github.com/erique/playsid.library/tree/76445fbbe2780f1d7d69c55727697ef565af635b) | 2 | 3 | [build](https://github.com/erique/playsid.library/blob/76445fbbe2780f1d7d69c55727697ef565af635b/Makefile) | -m68060 -kick1hunks and external includes | 0 / 0 / 2 generic, 1/1 with project rule |
| [itslauri/amiga-startup](https://github.com/itslauri/amiga-startup/tree/349c4341e48b1c51b854a3ea73c7fb4eedb29bf0) | 4 | 6 | [README](https://github.com/itslauri/amiga-startup/blob/349c4341e48b1c51b854a3ea73c7fb4eedb29bf0/README) | Startup and C2P | 4/4 generic and 4/4 native probes match |
| [jotd666/jst](https://github.com/jotd666/jst/tree/14ef776af3eb8ae61c5c2817b6ab0b87f6f45685) | 25 | 32 | [build](https://github.com/jotd666/jst/blob/14ef776af3eb8ae61c5c2817b6ab0b87f6f45685/src/Makefile) | -no-opt and local include roots | 6/6 match with WHDLoad headers |
| [keirf/amiga-stuff](https://github.com/keirf/amiga-stuff/tree/fdf7f28e6eb8e6084581df083d37d363052527fd) | 22 | 2 | [build](https://github.com/keirf/amiga-stuff/blob/fdf7f28e6eb8e6084581df083d37d363052527fd/Makefile) | inflate.asm and GNU inflate.S runtime controls | 32/32 object matches, 64 executions |
| [koobo/HippoPlayer](https://github.com/koobo/HippoPlayer/tree/00200975c036ff908c3b0d8658f6df5e85e95cb1) | 87 | 27 | [build](https://github.com/koobo/HippoPlayer/blob/00200975c036ff908c3b0d8658f6df5e85e95cb1/Makefile) | -kick1hunks -Fhunkexe with DEBUG variants | 3 GAS objects, 3 matches with adjusted reference |
| [leifo/haujobb-amiga](https://github.com/leifo/haujobb-amiga/tree/4ecc4f6e7a125dd7e0193422f8b7970aa8b9eda3) | 50 | 43 | [build](https://github.com/leifo/haujobb-amiga/blob/4ecc4f6e7a125dd7e0193422f8b7970aa8b9eda3/makefile) | -m68020 -m68882 floating point | 25/25 converters and 3/3 top-level objects match |
| [MastaTabs/Symphonie](https://github.com/MastaTabs/Symphonie/tree/c7d8854f9c9dafa9f74cb339838009072a20a404) | 9 | 47 | [build](https://github.com/MastaTabs/Symphonie/blob/c7d8854f9c9dafa9f74cb339838009072a20a404/build.sh) | -phxass -m68020 with NDK 3.9 | 1/1 object matches |
| [miniupnp/Amiga](https://github.com/miniupnp/Amiga/tree/6684404fc4fb255c6d93a141a0ccb07396e77a94) | 3 | 0 | [build](https://github.com/miniupnp/Amiga/blob/6684404fc4fb255c6d93a141a0ccb07396e77a94/PlayVOC/Makefile) | -kick1hunks -no-fpu and CODE | 3 / 3 / 3 |
| [nicodex/amiga-font-luett](https://github.com/nicodex/amiga-font-luett/tree/b6671ae50c502d2f7d1ee744ac3b2cb278d6732e) | 14 | 2 | [build](https://github.com/nicodex/amiga-font-luett/blob/b6671ae50c502d2f7d1ee744ac3b2cb278d6732e/Makefile) | Font data, library and executable targets | 0 / 0 / 14 |
| [nicodex/HelloAmi](https://github.com/nicodex/HelloAmi/tree/6dae73b6968cc2caaea356b7a35b0ae1dd78fe09) | 25 | 1 | [build](https://github.com/nicodex/HelloAmi/blob/6dae73b6968cc2caaea356b7a35b0ae1dd78fe09/HelloAmi.adf.py) | 15 packaged files match | 25 / 25 / 25 |
| [pararaum/amigaexamples](https://github.com/pararaum/amigaexamples/tree/5afeb7aea54a5a9ca4f6f64f04d18d2208317528) | 80 | 15 | [build](https://github.com/pararaum/amigaexamples/blob/5afeb7aea54a5a9ca4f6f64f04d18d2208317528/tools/Makefile) | Scroller and demos with shared include paths | 12 framework, 39 example and 27 staged demo paths match |
| [pulchart/fat95](https://github.com/pulchart/fat95/tree/45266f2df6fca99aac7700d9e813086cef762c7e) | 9 | 10 | [build](https://github.com/pulchart/fat95/blob/45266f2df6fca99aac7700d9e813086cef762c7e/Makefile) | -Fhunkexe with filesystem definitions | 8 / 8 / 9 |
| [reinauer/xSysInfo](https://github.com/reinauer/xSysInfo/tree/92b65746b025294f0da2987d1ab51bea51ead4fe) | 2 | 0 | [build](https://github.com/reinauer/xSysInfo/blob/92b65746b025294f0da2987d1ab51bea51ead4fe/Makefile) | -esc -sc -m68020up and mixed C | 2/2 match |
| [Sakura-IT/SonnetAmiga](https://github.com/Sakura-IT/SonnetAmiga/tree/34077367f68847729bc079d67167da38dfdeee96) | 10 | 7 | [build](https://github.com/Sakura-IT/SonnetAmiga/blob/34077367f68847729bc079d67167da38dfdeee96/Makefile) | Separate PowerPC and m68k modules | 7/7 68k objects match |
| [shred/identify](https://github.com/shred/identify/tree/0034863b9caae30f65406762ab5d8cb47eea5331) | 17 | 23 | [build](https://github.com/shred/identify/blob/0034863b9caae30f65406762ab5d8cb47eea5331/makefile) | -esc -sc with _MAKE_68020 variant | 25/25 match with generated headers |
| [uhef/amiga-assembly-crashcourse](https://github.com/uhef/amiga-assembly-crashcourse/tree/4493056a59bf6f3b240e27cd60ca783455abe562) | 1 | 0 | [build](https://github.com/uhef/amiga-assembly-crashcourse/blob/4493056a59bf6f3b240e27cd60ca783455abe562/build.sh) | Single-file -kick1hunks, DATA_C | 1 / 1 / 1 |
| [vilcans/amiga-startup](https://github.com/vilcans/amiga-startup/tree/089f9502d46fb628ee24ce9820fa494cb28200f0) | 5 | 0 | [build](https://github.com/vilcans/amiga-startup/blob/089f9502d46fb628ee24ce9820fa494cb28200f0/Makefile) | Startup code with -showopt | 2 / 2 / 5 |
| [wepl/hrtmon](https://github.com/wepl/hrtmon/tree/3af8d5105f1e01ecc7961475568826e564995068) | 16 | 0 | [build](https://github.com/wepl/hrtmon/blob/3af8d5105f1e01ecc7961475568826e564995068/Makefile) | basm and vasm alternatives | 3/3 objects match without -wfail |
| [wepl/ReSource](https://github.com/wepl/ReSource/tree/86f02653c4079f8e38261cef205d459f186a121b) | 1 | 0 | [build](https://github.com/wepl/ReSource/blob/86f02653c4079f8e38261cef205d459f186a121b/Makefile) | Single source with basm and vasm alternatives | 1/1 object matches without -wfail |
| [wepl/winstalls](https://github.com/wepl/winstalls/tree/e94516aff19350f2100530118da307141c286d95) | 86 | 63 | [build](https://github.com/wepl/winstalls/blob/e94516aff19350f2100530118da307141c286d95/Makefile) | Slave build rules, per-directory includes | 67/86 match, 19 shared failures |

The table uses standalone probes in sample mode, 68000
except 68060 for playsid.library. Both means both wrote an object.
Reference includes the shared successes. Of 70 inputs, 49 passed both
and 21 passed neither. These probes force Hunk
objects even for projects that normally produce executables, ROMs or
VOBJ. Reproduce each native recipe before attributing a failure to GAS.
No source, tools or binaries from these projects are vendored here.

## Additional reproducible probes

Use a fresh output directory for each invocation. Set AS, VASM and OBJDUMP
to the built GAS, local vasmm68k_mot and m68k-amigaos-objdump executables.
NDK points at ndk-include. SDK points at the extra include tree containing
mmu/mmubase.i. The profile names below select the source lists. The
generic sample mode also scans fragments, so keep its totals separate.

For [identify](https://github.com/shred/identify/tree/0034863b9caae30f65406762ab5d8cb47eea5331),
generate both headers using the project's template and
[FlexCat](https://github.com/adtools/flexcat/tree/38ad07cf0d2bb789826a929f4e6f7d26556414ff).
LOCALE must be an absolute path outside the checkout.

```sh
mkdir -p "$LOCALE"
(
  cd "$IDENTIFY" || exit 1
  flexcat locale/Identify.cd "$LOCALE/ID_Locale.i=include/vbcc_i.sd"
  flexcat locale/IdentifyTools.cd "$LOCALE/LocaleTools.i=include/vbcc_i.sd"
)
probe=gas/testsuite/gas/m68k/amiga-mot-projects.py
python "$probe" identify "$AS" "$IDENTIFY" "$OUT/identify" \
  --ndk "$NDK" --locale "$LOCALE" --extra-include "$SDK" --reference "$VASM"
python "$probe" xsysinfo "$AS" "$XSYSINFO" "$OUT/xsysinfo" \
  --ndk "$NDK" --reference "$VASM"
python "$probe" sample "$AS" "$ITSLAURI" "$OUT/startup" \
  --ndk "$NDK" --sample-cpu 68040 --opt-speed --reference "$VASM"
python "$probe" sample "$AS" "$FAT95" "$OUT/fat95" \
  --ndk "$NDK" --sample-cpu 68000 --opt-speed --reference "$VASM"
python "$probe" parcade "$AS" "$PARCADE" "$OUT/parcade" \
  --ndk "$DEVPAC/Include" --reference "$VASM"
for project in identify xsysinfo startup fat95 parcade; do
  python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
    "$OUT/$project" "$OUT/$project/cmp.json" --project reference
done
```

The identify profile covers both m68k variants, shares ID_EndCode and
excludes the PPC subdirectory. Without generated locale headers only
four probes reached a reference object. Without the MMU SDK two more
failed. xSysInfo feeds its two uppercase .S files directly to the
assembler as specified in the Makefile. The four itslauri files are
generic 68040 probes. The two C2P routines also appear in the examples.

[Parcade](https://github.com/jonathanbennett73/amiga-parcade/tree/37a71824eb70a45a235cd0ad8fed10cac03c0747)
uses Source/IntroWrapper_1.2.s as a single translation unit with the
DevPac headers, vasm -devpac and GAS --amiga-no-opt. Both reported missing
FUNCDEF with the tested NDK alone. The checkout needs case-insensitive
filename lookup for the supplied include spelling. Neither the wrapper
nor any included graphics or player data should be copied into tests.

### Native agaos objects

Supply a local PhxAss 4.40 Amiga executable in PHXASS and VolamOS
0.27.0 in VOLAMOS. Use a fresh output directory. The runner mounts
the source tree and include roots read-only and writes the reference
object to a separate directory for each input.

```sh
python "$probe" agaos "$AS" "$AGAOS" "$OUT/agaos" \
  --reference "$PHXASS" --volamos "$VOLAMOS" \
  --ndk "$NDK" --extra-include "$DEVPAC/Include"
python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
  "$OUT/agaos" "$OUT/agaos/cmp.json" --project reference
```

The 40 lowercase assembly inputs use MACHINE 68020. The native
assembler runs on an emulated 68030 from src with OPT ! NOEXE DL DS
and I /. GAS uses --amiga-phxass. DevPac provides exec/funcdef.i.
If available, supply the parent of hardware/bplbits.i as a second
--extra-include. The preprocessed top-level .S is a separate build.

### AmigaAudioMixer

Use the pinned checkout above as MIXER. The probe stages assembly and
include files in the output directory for examples whose make rules
copy the shared Mixer and Plugins files. It leaves the source tree
alone. The include path below uses DevPac headers in place of the
developer's local NDK 1.3 installation.

```sh
python "$probe" mixer "$AS" "$MIXER" "$OUT/mixer" \
  --reference "$VASM" --ndk "$DEVPAC/Include"
python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
  "$OUT/mixer" "$OUT/mixer/cmp.json" --project reference
```

The probe runs 44 68000 assembly rules and one unoptimized 68010
startup rule. Each assembler reads the same per-example configuration.
The reference uses -allmp -kick1hunks -nowarn=62. GAS uses
--amiga-kick1-hunks and either --amiga-opt-speed or --amiga-no-opt.
The C sources, generated executables and audio playback are outside
this object comparison.

### AHI native driver and player probes

Use [mheyer32/AHI](https://github.com/mheyer32/AHI/tree/e3fe57ead728fb3908bfea5e323344c8084fe67b)
and the two assembly headers under
[MediaPoint's Toccata developer includes](https://github.com/evaneykelen/mediapoint-amiga/tree/d81803d3d024151d73eb1ef1ccba1f0ff228a7a4/steve/xapp/TOC/Developer/include/libraries).
Place toccata.i under libraries and toccata_lib.i under lvo in TOCCATA.

```sh
python "$probe" ahi "$AS" "$AHI" "$OUT/ahi" --reference "$PHXASS" \
  --volamos "$VOLAMOS" --ndk "$NDK" --extra-include "$DEVPAC/Include" \
  --extra-include "$TOCCATA"
python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
  "$OUT/ahi" "$OUT/ahi/cmp.json" --project reference
```

The eight inputs are Aura, Toccata, Toccata stubs, Wavetools, Paula
debug, Paula audio for 68000 and 68020 and PT-AHIPlay with TEST=0.
Seven are assembly sources with .a suffixes, counting the two Paula
configurations separately. All eight match on the six checks with
PhxAss 4.40 NOEXE OPT NRQBPSMD. This compares objects without debugging
metadata, including for projects that normally produce executables.
GAS uses --amiga-phxass=nrqbpsmd, --amiga-spaces and --amiga-kick1-hunks.
The last option selects legacy relocation records for comparison only.

Both tools see the same private include tree. For Aura the probe supplies
hardware/all.i from the NDK CIA, interrupt and custom chip headers with
CUSTOM and INTREQ aliases. For Wavetools it places the project's
dad_audio.i under devices and renames the two private pushm and popm
helpers in a copy of Paula's macros.i to avoid conflicts with exec/macros.i.
No driver or player source is edited.

### ADoom native PhxAss rules

```sh
python "$probe" adoom-phx "$AS" "$ADOOM" "$OUT/adoom-phx" --reference "$PHXASS" \
  --volamos "$VOLAMOS" --ndk "$NDK" --extra-include "$DEVPAC/Include"
python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
  "$OUT/adoom-phx" "$OUT/adoom-phx/cmp.json" --project reference
```

This profile reads the 17 active PFLAGS object rules in the
[ADoom smakefile](https://github.com/mheyer32/ADoom/blob/3d61e5d37db6b6764d1619949ca8ff2e3b766cb3/adoom_src/smakefile).
The native commands use NOEXE MACHINE=68020 OPT=2 SMALLDATA=4,-2
and SET for the two depths of c2p_020 and c2p_040. A trailing space in
the SET argument triggers VolamOS 0.27 quoting for ReadArgs. The GAS
profile combines --amiga-phxass=default with --amiga-phx-branches and
--amiga-sdreg=4. It leaves forward label differences at their original
width and distinguishes CMP immediate from explicit CMPI for local
PC-relative addressing.

GAS accepts all 17. PhxAss 4.40 reports undefined _W_CacheLumpNum
and _R_GetColumn in amiga_plane.s and _R_ProjectSprite in amiga_things.s.
All six checks agree for the other 15. The disabled Macro68 rule,
sound server executable and C compilation are outside this profile.

The separate `adoom-phx-xref` profile uses the same command options
as `adoom-phx`. It adds a small wrapper only for the two native
PhxAss inputs that need explicit imports. The wrappers declare
_W_CacheLumpNum and _R_GetColumn for amiga_plane.s and _R_ProjectSprite
for amiga_things.s, then include the original source. GAS receives
the original sources directly and infers these imports. All 17 object
pairs agree on sections, exported names and values, relocation targets
and offsets, and bytes. The original 15/17 result is still measured
without the wrappers.

### ADoom sound library

    python amiga-mot-projects.py adoom-sound AS ADOOM OUT --ndk DEVPAC/Include --reference VASM --project-ld LD

Use the ADoom revision above and WDrijver/DevPac at 979237ca. The source
comments immediately after the missing devpac:system.gs include list
ten headers and the CALLSYS and CALLDOS macros. The runner removes the
leading comment markers in OUT/system.gs for each CPU. GAS receives the
original source with a devpac: assignment. Only the hosted vasm copy
substitutes a quoted filename for that volume path. Both assemblers
warn about redefining CALLDOS because the project uses PC-relative
_DOSBase instead of the macro in dos/dos_lib.i. GAS ignores the OUTPUT
path in favor of -o.

The 68020 and 68030 objects match all six checks including 409
relocations each. The stripped files differ in encoding but match as
decoded Hunk load images. The 68000 cannot encode the scaled indexing
and long division. This profile does not install or run the library.

### ADoom conversion routines and instrument bank

    python amiga-mot-projects.py adoom-c2p-compat AS ADOOM OUT1 --reference VASM
    python amiga-mot-projects.py adoom-midi AS ADOOM OUT2 --objcopy OBJCOPY --reference VASM

Keep these separate from the 19/23 generic run. Both tools assemble
private copies of c2p_akiko.s and c2p_020_cmp.s without the four-line
Macro68 MULTIPASS/debug preamble. The latter uses CNOP 0,4 in place
of both QUAD lines, following the corresponding labels in c2p_020.s.
For depths 6 and 8, all four 68020 objects match. This is a comparison
of adapted code. No native Macro68 result is available.

The MIDI_Instruments.s consumer generates 174 distinct sample files
with the lengths declared by the source. GAS reads the original source
with a devpac: assignment, a macro mapping ASEG to ORG 0 and an empty
OBJFILE macro so the caller controls output. The hosted vasm copy
uses ORG 0, DC.W and DC.L, redirects INCDIR and omits OBJFILE.
Both 2520092-byte banks match an independent calculation of the 182
offsets, sample headers, payloads and alignment bytes. These synthetic
samples test layout only. They cannot substitute for the missing audio.

### JST, LDOS and the Alpine examples

```sh
python "$probe" jst "$AS" "$JST" "$OUT/jst" --reference "$VASM" \
  --ndk "$NDK" --extra-include "$WHDLOAD/Include"
python "$probe" ldos "$AS" "$LDOS" "$OUT/ldos" --reference "$VASM" --ndk "$NDK"
python "$probe" alpine "$AS" "$ALPINE" "$OUT/alpine" --reference "$VASM" --ndk "$NDK"
for project in jst ldos alpine; do
  python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
    "$OUT/$project" "$OUT/$project/cmp.json" --project reference
done
```

JST uses the six assembly inputs from src/Makefile including
jst_util_ro.asm. The runner substitutes the supplied NDK and the
[WHDLoad developer package](https://www.whdload.de/) for the local
include path. The tested archive has SHA-256
`f43ca6e5abc228f37d561d3772aa0fa791e900a90a39a0e87b3f78711448d1f4`.
Without whdload.i and whdmacros.i only three objects built. The
reference uses -x -no-opt -nosym -kick1hunks. No version file is changed.

LDOS uses the greetings and sprites_loader demo entry points. These
are direct Hunk probes with -opt-allbra and --amiga-phx-branches.
The upstream scripts invoke a compiler driver. Without relaxation both
assemblers reject the greetings BEQ.S to .intError at displacement 182.

Alpine reads the literal module and object lists of the 27 enabled
examples. It excludes the bootblocks that need linked program binaries.
Use the original checkout for 32 matching objects, or stage a copy
including tools/external and generate the makefile inputs under each
example's out directory. The first 46 objects used the two copper
generators for 004 and 005, and imagecon for 001, 003, 006 through
010, 017, 024 and 025. The host build used zlib 1.3.1, libpng 1.6.58
and libimagequant 2.18.0. For all 59 objects, also stage the following
inputs using each example's Makefile in a separate checkout.

- For 011?015, 020 and 022 use tools/resize/reference/gigi.png as
  out/image.png, selecting gigi_laced.png instead for 014 and 022.
  These are the project's reference outputs for gigi_full.png at
  320x256 and 320x512 interlaced. Run imagecon via the out/image-palette.s
  target, or out/image-sham-copper.s for 015.
- For 016 split assets/test.gif with ImageMagick 7.1.2-38 to out/%05d.png
  and run convert.sh with the compiled copper_fun_generate to generate
  out/copper-new.s. For 018 and 019 build out/image-palette.s with the
  resize tool. Both host programs use GraphicsMagick 1.3.45.
- For 023 build out/P61.breath_of_life.lz plus out/image1-ham.lz through
  out/image7-ham.lz using the bundled doynamite68k encoder and imagecon.
- Build tools/mapgen against [libtmx](https://github.com/baylej/tmx/tree/b671187d51a5616b80774c94650a360ce48a872f),
  libxml2 and zlib. Generate out/main-map.s and out/tilemap.bin for 026.
  For 027 generate the foreground and background .bin and -map.s files
  and out/tilemap-palette.s.

All 59 staged objects match. The runner
does not invoke host build scripts. Reference options include -esc.
GAS uses --amiga-esc and --amiga-opt-speed.

### Blocky Skies

Use a private copy of [alpine9000/blockyskies](https://github.com/alpine9000/blockyskies/tree/08de70af9bfb9f89ac4401996b72e01762ddbfd4).
Build resize and croppa against GraphicsMagick 1.3.45, imagecon with
libpng and libimagequant, fade, and mapgen with [libtmx 0.16.0](https://github.com/baylej/tmx/tree/22e03b83d4d0f9192abbecd5405843031fe48ba7)
and -fcommon. Use SoX 14.4.2 on PATH. In game, adapt BSD sed -i ''
to GNU sed -i if necessary. Create out/adf and out/workbench.

The Makefile leaves eight background variables unset, emitting a bare
dollar sign that both assemblers reject. For this comparison take the
high nibble of each of the first three decimal channels of the corresponding
_BACKGROUND_COLOR_LONG. These are assumed colors, not verified against
a release. SoX also reported clipping during sample generation.

```sh
cd "$BLOCKY_STAGE/game"
printf 'include Makefile\nassembly-assets: $(ASSETS)\n' >asset.mk
colors=$(awk -F= '/^palette[A-H]_BACKGROUND_COLOR_LONG=/ {
  split($2,c," ")
  sub(/_LONG/,"",$1)
  printf "%s=%x%x%x ",$1,int(c[1]/16),int(c[2]/16),int(c[3]/16)
}' Makefile)
make -j1 -f asset.mk $colors assembly-assets out/credits_copperlist.i
cd -
python "$probe" blockyskies "$AS" "$BLOCKY_STAGE" "$OUT/blockyskies" \
  --reference "$VASM" --ndk "$NDK"
```

The 25 modules in SRCS and blockyskies.s match for TRACKLOADER=0 and 1,
with SFX=1 and MAX_P61_SIZE=31708. Both assemblers read the same staged
assets and original assembly sources. This excludes the boot block that
requires a linked game and does not test playback or graphics.

### Alien Breed 3D II

Use [mheyer32/alienbreed3d2](https://github.com/mheyer32/alienbreed3d2/tree/f56a5b50d7bf819817c6249742715c48bcc3f11c)
with media present and the standard NDK include tree.

```sh
python "$probe" ab3d2 "$AS" "$AB3D2" "$OUT/ab3d2" \
  --reference "$VASM" --ndk "$NDK"
```

The ab3d2_source Makefile assembles hires.s for dev, test and release
on 030, 040 and 060. All nine use -m68060 to permit runtime CPU detection.
The 040 and 060 builds define OPT040 and OPT060 respectively. Dev defines
DEV and ZONE_DEBUG. Test and release have identical assembler inputs.
The runner supplies mnu_nocode and USE_16X16_TEXEL_MULS, uses --amiga-align
for -align, and omits the shared listing file. All nine agree on section
contents, exports and relocations. This comparison excludes debug records,
the C modules, linking and execution.

The older targets in this checkout are excluded from the nine matches.
For ab3d/4000test.s the Makefile passes CD32VER=0 while the source defines
it as 1. Both assemblers also miss endfont0. Removing that definition
from the command and adding media/includes reveals a missing uglymonster.pal.
For ab3d2_old_source/lazerbolt.s both miss graphics/graphics_lib.i with the
current NDK. Supplying legacy headers also exposes missing CALLEXEC and
chunky.s on the given include path. No placeholder assets were used.
The OPT C+ and C- forms select case-sensitive and insensitive lookup for
subsequent symbols. D+ and D- toggle GAS local-symbol retention. LINE warns
that the requested line records are unsupported.

### NanoMig

The [NanoMig HRM tests](https://github.com/darius600/nanomig-hrm-tests/tree/73b491f2293ab87276d2e73e245a8a15efb7e4bc)
provide 1,811 assembly files in integration. The runner reads PROGS in
36 Makefiles without executing them. It expands the P5 lists, append
assignments and prog_*.s wildcard at this revision. The 1,766 targets
include wrappers that select variants. Additional source files serve
as includes or standalone experiments.

```sh
python gas/testsuite/gas/m68k/amiga-mot-nanomig.py \
  "$AS" "$OBJDUMP" "$VASM" "$NANOMIG" "$OUT/nanomig.jsonl" --jobs 6
```

Use a fresh output file. For a subset add --filter ch1-cpu-system.
The assembler and reference read the same harness and package directory.
The 1,746 default 68000 cases use --amiga-opt-speed for the reference's
constant and branch choices. Nine 68000 and eleven 68010 P5 programs
disable optimizations on both tools. Each temporary Hunk must have a
single CODE payload and only zero-base RELOC32 references to CODE.
The runner checks the actual load span against the reference binary
including gaps between ORG blocks. It reports lengths and the first
differing offset on failure. All 1,766 programs match. No RTL or hardware
assertions are evaluated here.

### Ambermoon

At [Pyrdacor/Ambermoon](https://github.com/Pyrdacor/Ambermoon/tree/96e686374838a53b97fd62c2709ceedd608ce804/AmbermoonSource),
the source mixes explicitly encoded and optimized modules. The project's
bundled vasm 1.9 honors individual optimization switches after -no-opt.
Version 2.0f leaves them disabled. The same sources therefore produce
different builds. Use the reference matching each profile.

```sh
python "$probe" ambermoon-19 "$AS" "$AMBER" "$OUT/amber19" \
  --reference "$AMBER/Disks/Bugfixing/Executables/vasmm68k_mot.exe" --project-ld "$LD"
python "$probe" ambermoon "$AS" "$AMBER" "$OUT/amber20" \
  --reference "$VASM" --project-ld "$LD"
```

Both runs compare the loader, default main program and DEBUG=1 build.
Use -m68030, -nosym, -kick1hunks, -keepempty and -no-opt, plus -align
for the main program. GAS and reference objects match on all six checks.
Using GNU ld --unique -s against -Fhunkexe, the 9,924-byte loader is
identical. The main executables have matching load images with different
relocation ordering. Default and debug sizes are 322,876 and 323,560
bytes with 1.9, and 323,796 and 324,480 bytes with 2.0f. GAS warns about
a truncated decimal power in HULL/NUMERIC.S. Its emitted low longword
matches both references. No game data or execution is required.

### DevPac header consumers, native GenAm and PhxAss

Use [WDrijver/DevPac](https://github.com/WDrijver/DevPac/tree/979237caa1a6adf78a4a62df80012503b04a38c9)
and a case-insensitive filesystem. AS, LD and OBJDUMP refer to this
toolchain. VASM is vasmm68k_mot 2.0f. SDK_INCLUDE contains devices/ahi.i.
GENAM is c/genim2 from [AMOS Professional](https://github.com/AOZ-Studio/AMOS-Professional-Official/tree/533b4b1f5acd604814513f78e02c7b4796cb0531).
Supply VolamOS 0.27.0 and GenAm 2.14 locally. Use new output directories.

```sh
t=gas/testsuite/gas/m68k
python "$t/amiga-mot-genam-headers.py" "$AS" "$LD" "$VOLAMOS" "$GENAM" "$DEVPAC" "$OUT/native"
python "$t/amiga-mot-projects.py" devpac-context "$AS" "$DEVPAC" "$OUT/context" \
  --reference "$VASM" --extra-include "$SDK_INCLUDE"
python "$t/amiga-mot-projects.py" devpac-adjusted "$AS" "$DEVPAC" "$OUT/adjusted" --reference "$VASM"
for group in context adjusted; do
  python "$t/amiga-mot-compare.py" "$OBJDUMP" "$OUT/$group" "$OUT/$group/cmp.json" --project reference
done
```

The native runner assembles each include twice with OPT C+ and compares
the GenAm executable against the stripped GNU ld image. Each marker is
a NOP and RTS pair. Programs are never launched. A byte match verifies
emitted data, allocations and relocations. Most headers only define
symbols or macros, so the marker tests mainly measure acceptance.

| Native GenAm comparison | Equal images | Different images | GAS only | Both rejected |
| --- | ---: | ---: | ---: | ---: |
| Include before section and marker | 267 | 4 | 3 | 13 |
| Section and markers around include | 271 | 0 | 3 | 13 |

In the first layout, libraries/mui_asm.asmone.i emits its table before
the marker section. GNU ld places .text first. The runner retries differing
images with --unique and an empty SECTIONS script while retaining the
original comparison. This matches GenAm for the MUI header, including all
40 relocations. Three lvo headers
(cybergraphics, iconobject and newicon) create empty sections retained
by GenAm. The three native rejections accepted by GAS are hw_examples.i,
gadgetclass.i and Scalos/palette.i. See each wrapper's logs and the
paired status codes in summary.json.

The regular `devpac` profile still compares 274 of 287 unmodified
wrappers with vasm -devpac. Two separate probes cover the 13 shared
failures. Keep these results separate from the original acceptance rate.

* `devpac-context` supplies prerequisites to five unmodified headers and
  emits actual field offsets, flags and a MUI test class. All five match,
  including the MUI relocations at offsets 0 and 22.
* `devpac-adjusted` stages headers under OUT for both assemblers. It
  changes four long string equates into data-emitting macros, converts
  C-style comments, spells IF 0 as IFNE 0 and replaces pp_Reserved[4]
  with the NDK's STRUCT pp_Reserved,4*4. All eight consumers match.
  This checks the remaining definitions and the emitted strings. The
  regular DevPac profile still rejects the long equates and C arrays.
* `devpac-phx` uses the unmodified headers with native PhxAss 4.40 and
  GAS --amiga-phxass. Run the project script with
  `devpac-phx AS DEVPAC OUT --reference PHXASS --volamos VOLAMOS`.
  All five objects match, including the last four bytes of each numeric
  equate and the field constants. For example, "sound.datatype" used
  in an EQU has the value $74797065. DC.B of a quoted string is a
  separate operation. The Scalos consumer supplies EasyStruct_SIZEOF
  from intuition/intuition.i's es_SIZEOF. Native PhxAss rejects the
  C comment in soundclass.i even with its prerequisites supplied, so
  that file is still covered by the adjusted profile only.

### AmiMSX, AmiMasterGear, AmiPCEngine and Defender

Use `amiga-mot-projects.py PROFILE AS CHECKOUT OUT --reference VASM`
with a new output directory per profile and vasm 2.0f. Include
`--project-ld LD` for the first three profiles. Use a case-insensitive
filesystem. The tests compare object sections, exports, relocation
targets and offsets, and section bytes. Linked images are compared
after decoding their Hunk records. The tests do not run the resulting
programs.

* `amimsx`, z00p/AmiMSX at
  `4836e2c015d4bd5efd5cadd096868caa2a239f42`. The runner generates
  buildid.i in OUT with the fixed string 22.12.2026 4836e2c and passes
  OPT NOCASE to GAS before the main file. Start with a clean checkout
  without a local buildid.i. The object matches including all 16488
  relocations. The MSX2 section is 385844 bytes. This exercises
  deferred menu table checks, CNOP 4,8 and 68020 offsets over 32 KiB.
* `amimastergear`, z00p/AmiMasterGear at
  `a1f5f1d9992f454be97fa957ecc73b2f3acb7329`. The default object has
  5615 relocations. The runner reads literal switch groups from build.sh
  for rel11, rel12, rel, rtgrel, rtgrel21 and rtgrel22. All seven
  objects and load images match.
* `amipcengine`, z00p/AmiPCEngine at
  `4955a6281bebb783dea84db726c8aa50f6ff043a`. The runner pins
  BUILDNUM to 455 and uses the release, debug, colour, colourdebug
  and rtgahi switches from build.sh with NO_BUILDINFO. It assembles
  Build.asm on 68020 and PadCheck.asm on 68000. The default test
  build uses a fixed date and revision in OUT/buildinfo.i. Start with
  a clean checkout without src/buildinfo.i. All seven objects and
  load images match.
* `defender`, jonsole/amiga-defender at
  `eaa29918692d0203032a009b4bdec2a2ae864c30`. The two makefiles
  list 35 sources. Both assemblers accept and match 32. Three files
  in the top directory (main.s, laser.s and player.s) require missing
  outputs of bmptoraw. The runner uses the checkout as supplied.
  The graphics.s test exercises a repeated shift with a comment, a
  case-sensitive macro suffix and a DATA hunk reopened as DATA_C.
  Its initialized BSS scalar reserves four bytes and emits a warning.

The `renestraub-boot` profile uses renestraub/amiga-crack at
`e039c2c47584ca4a7178d62ff27040dd64bd4d64`. Supply `--objdump OBJDUMP
--objcopy OBJCOPY` and omit `--project-ld`. The two boot sources at
$50000 use different capitalization for copperl and Copperl. With
OPT NOCASE and vasm -nocase, each matches 370 raw bytes. Both
assemblers warn about the ignored LOAD directive.

The generic `sample --opt-speed` run on renestraub/amiga-snackzone at
`6948d8b8c80bb61d67508a385e3bc38e344ec1c9` matches 21 objects from
39 inputs. Use the same NDK and reference as the other generic probes.

For mwulffn/AmiGalaga at `ed6098a0d0ca3c9b7189509493e2c9b352cb43f6`,
use game/ as the sample checkout and add `--extra-include game/include`
to `sample --opt-speed` with the NDK. This matches all 12 jointly
accepted modules of 26. The remaining 14 require generated includes
or binary inputs, including gfx.i, motion_data.s and snd_data.i.

### AmiGameBoy, Egregious and Prevue

Use `amiga-mot-projects.py PROFILE AS CHECKOUT OUT --reference VASM
--project-ld LD` with vasm 2.0f, the fork's ld and a case-insensitive
filesystem. Compare the Hunk objects with amiga-mot-compare.py. Load
image checks ignore debug records and symbols but retain allocation
flags, payloads and relocation locations and targets.

* `amigameboy`, z00p/AmiGameBoy at
  `2ed92a576b6e5b9fc56cae79065e9eec86a1256d`. Both 68020 menu builds
  match as objects and loaded images. The main build has 3561
  relocations and the hybrid menu has 4589. No game ROM is required.
  The embedded ROM configurations are separate from these tests.
* `egregious`, sboulais/Egregious-Kefrens-Amiga at
  `f1f316708c12350cb66bf9a0baa48eb8e3556dc4`. Also pass
  `--objdump OBJDUMP --objcopy OBJCOPY`. The 68000 payload at
  $10804 matches all 297222 bytes. The runner stages the loader in
  OUT with this payload. The complete 297384-byte executable matches
  byte for byte. The test does not run the demo.
* `prevue`, rickz0rz/esq-decomp at
  `2cd9882c86da111e409c3dd3ab48f1278b00a329`. The project entry point
  src/Prevue.asm matches as an object (9052 relocations) and a load
  image with line debugging enabled on the vasm side.

For individual source probes, use `sample` with `--opt-speed --ndk NDK`
and omit `--project-ld`. All jointly accepted files match across the
object checks for these checkouts.

* renestraub/amiga-rolling-ronny at
  `3aca92012f90906ca5377dfad3face52bd684f17`, 27 of 53 inputs.
  drawbob.s reuses 1$ after an L-prefixed global label and references
  0$ across an intervening dot-local label.
* Ozzyboshi/AProcessing at
  `b1326d6a4cbcd7d68e6e75ce741cb6c521b62092`, 62 of 88.
* cobour/amiga at
  `7879f26c37166d6bf38abf9cbf69f292835f1ed2`, 11 of 56.
* z00p/AmiGameBoy as above, 20 of 54.

### Circumvent, Moon70 and nested include directories

Run `amiga-mot-projects.py PROFILE AS CHECKOUT OUT --reference VASM
--ndk NDK` on a case-insensitive filesystem with vasm 2.0f. Count each
source separately, including files intended for inclusion in another unit.

* `circumvent`, djh0ffman/TTE_Circumvent at
  `b0998c674d1b785d6333160c29f7d1f5400c186a`. Of 92 inputs, 52 assemble
  with both tools and match in section contents. Three assemble only
  with GAS. Revbounce/main.s needs the 68000 expansion of a large LEA.
  In Revbounce/rgb_interpol.s, vasm places three RELOC8 entries on
  the index register byte. GAS uses the displacement bytes at 0x43,
  0x57 and 0x67. Linking the GAS object with rgb_interpoltable equ 6
  preserves the D4 index and gives 7 and 6 at the first two sites.
* `moon70`, Moon70/Amiga-sources at
  `9b0b6dc51c73229c3282c65c1d6e05651f3d5c90`. All 15 jointly accepted
  files of 169 match across all checks. Use speed optimization and
  align instructions in MoonLib1.0.S. Eight NUL-separated inputs
  produce empty vasm output and are rejected by GAS.
* `sample`, marcossilvano/amiga_dev at
  `e379e8d4fee98da869b7e730d57d9d7add9cab68`. Both tools accept 107
  of 214 inputs, including Bigscroll with relative INCDIR. All match.
* `sample`, pchalamet/Dreamdealers at
  `df9dbf0e96deb4c5fa74e336a01502d73202928f`. Both accept 43 of 165
  inputs and all 43 match.

### Nova68 ROM

Run `amiga-mot-projects.py nova68 AS CHECKOUT OUT --reference VASM
--objdump OBJDUMP --objcopy OBJCOPY` on MrSkutt/Nova68 at
`fc39a698b5819f316e79434c1265ca66f79674e1`. The ROM uses 68040
instructions and an origin of $F0000000. Optimized stream assembly
produces no relocations. Subtracting the origin from a final absolute
label gives 21738 bytes, all matching vasm 2.0f -Fbin. This excludes
two bytes of Hunk padding. The checked-in nova68.rom is 22260 bytes
and is not the reference for this test.

### Chalamet and MuzafferB archives

Run `amiga-mot-projects.py chalamet AS CHECKOUT OUT --reference VASM
--extra-include DevPac/Include --ndk NDK` with pchalamet/amiga-sources
at `035ca5c5e327a7a43de750bf7ce42f26f99d26e3`. Use a case-insensitive
filesystem. The runner maps Common under sources/ and ALU_System/Macros.i
under misc/ for both tools and includes Datas. On 68000, 103 of 243
standalone inputs assemble with both tools and match in bytes. Four more
assemble with GAS only. Rubber_Vektors.s uses --amiga-org-stream with
--amiga-opt-speed, and -nocase for vasm to cover the definitions before
OPT NOCASE. Both retain the unresolved potgor reference.
The sweep includes fragments and code for later CPUs.

102 pairs match all six checks. In 3d_InconvexII_original.s, the undefined
f_FrontColor indexes a MOVE.W. GAS places RELOC8 at offset 2549 and vasm
2.0f at 2548. With a test definition of 6, the fork's ld gives extension
word 0006 for GAS and 0600 for vasm. The latter changes the index scale.
Keep this discrepancy visible. The smoke test verifies the displacement
byte after linking. Debug, line, HCLN, CHKBIT, CHKIMM and numbered OW
options can warn about unsupported behavior. Metadata and diagnostic
parity are outside the object comparison.

The generic `sample` profile with NDK and vasm on MuzafferB/AmigaAssembly
at `90f9d08de396d302c4ee4bbc41e47e3543b0e6e5` gave 192 full matches
among 712 standalone inputs. GAS alone accepted 11. This archive overlaps
the RamJam material. Some translated sources lose indentation or use
typographic quotation marks in includes.

### RamJam listings

Use kant2002/amiga-book at `40770d367157df40ddd60c80ab7b1215e1b06f5f`
on a case-insensitive filesystem. Run `amiga-mot-projects.py PROFILE AS
CHECKOUT OUT --reference VASM` with separate output directories. Both
profiles scan the same 403 files on 68000. Compare the jointly accepted
objects even if the runner reports other inputs failed.

* `ramjam` leaves the GAS inputs intact. The vasm 2.0f copy removes only
  leading UTF-8 byte order marks in assembly and include files. All 171
  jointly accepted files match on all six checks. GAS alone accepts
  eight and both reject 224.
* `ramjam-compat` stages corrections for both assemblers. The repeated
  register operands in ANDI.L, CMPI.L and ORI.B require AND, CMP and OR.
  GenAm and PhxAss also reject these immediate mnemonics with register
  sources. Disk paths for sorgenti 2, 4, 6, 7 and 8 map to extraction
  directories 01, 03, 04, 05 and 06 respectively. Use the Sorgenti07
  headers, allow dots in reference labels and fold case in Rotation.s
  and 3DStars1.s. GAS uses --amiga-opt-speed. All 298 jointly accepted
  inputs match on all six checks. GAS alone accepts eight. Both reject
  97, including listings that reference absent graphics and modules.

### Amiga3dEngine

For Iceman1975/Amiga3dEngine at
`0b4f868b1606b4e53a01863e08cc646bcf2abfea`, use
`amiga-mot-projects.py chunky3d AS CHECKOUT OUT --reference VASM
--project-ld LD`. The default 68000 Doom.s build with --amiga-opt-speed
matches vasm 2.0f on all six object checks and the stripped load image.
ChipData contains 296036 bytes and Data contains 212528 bytes. Two
SUB.W instructions refer forward to MAP_X0_INIT, which evaluates to
zero. Comparisons against Z_CLIPPING can use TST.W even when the
field offset is still unknown.

### From Zero to Demo and Amiga Real-Time 3D

Run `amiga-mot-projects.py PROFILE AS CHECKOUT OUT --reference VASM
--project-ld LD` with a fresh output directory per project. All 120
object pairs match vasm 2.0f on all six checks. GNU ld uses --unique
and -s. The ten linked comparisons check loaded hunks and relocations
without executing the demos.

* `zero` uses from-zero-to-demo/amiga at
  `e010781f616090a25df79ca90fc6ad263e0f3726`. The 111 inputs include
  exercises and component files. GAS maps ZERO: to code/ using
  --amiga-assign. The reference copy removes this prefix from quoted
  paths. The final 68020 build ch18/zero.s matches the vasm load image.
* `realtime3d` uses johangardhage/amiga-realtime3d at
  `45743e8e6399e4c8f39018692005a391737ab9f8`. All nine 68000 programs
  from meson.build match the vasm load images. The startup file uses
  `move.l #DEPTH<<2,d0` before including the equate for DEPTH. GAS
  waits until the shift resolves to decide whether MOVEQ fits.

### Atari800 for 68060

Use `amiga-mot-projects.py atari800 AS CHECKOUT OUT --reference VASM`
with Estrayk/Atari800-Amiga060 at
`86037fd76a2378e7dbc102e6699475b769a1ea49`. The chunky-to-planar
routine and four CPU builds match vasm 2.0f with -phxass on all six
object checks. The CPU builds vary NEW_CYCLE_EXACT and PC6502_SAMPLE
with MEMORY_MEM_POINTER enabled. GAS uses --amiga-phx-branches to
widen short jumps to SOLVE. The assembler accepts L1 in the source
OPT list without changing the object output. Listing behavior is untested.

### AP68040 testbench

At ranzbak/AP68040-pipelined `0a07062640212e245b82e2a46647762d0f55368f`,
run `amiga-mot-projects.py ap040-flat AS CHECKOUT OUT --reference VASM
--objdump OBJDUMP --objcopy OBJCOPY`. The 100 standalone assembly
programs under tb/{asm,cache_asm,irq_asm,mmu_asm,pipe_asm} matched
vasm 2.0f across 1003880 bytes. Both tools target 68040 with optimization
disabled. Keep gaps between origins in the binary. Three inputs depend
on the distinction between an omitted memory-indirect displacement
and an explicit zero word. This excludes the generated FPSP payload
and the perf harness. The check compares binaries without running RTL.

### femu

At nonarkitten/femu `57ed60a4a357529d39a8684459a189e82858ae21`, run
`amiga-mot-projects.py femu AS CHECKOUT OUT --reference VASM`.
All six 68020 Hunk objects match vasm 2.0f on all six comparison fields.
The emulator builds use the CPU020 and CPU040 feature sets with and
without NOMATHLIB. GAS selects `--amiga-opt-speed` to convert local
jumps and calls into branches. The scratch buffer uses `cnop 64,4`,
which adds 64 bytes after alignment. The other inputs are genccc and
gentruth with the 68881 enabled. This check excludes the 68080 ftest.

### Menace, Monochrome and ptplayer

Run `amiga-mot-projects.py PROFILE AS CHECKOUT OUT --reference VASM`
with a separate output directory per profile. Compare the objects with
`amiga-mot-compare.py`. The following 50 pairs matched section layout,
bytes, exported names and values, relocation offsets and targets with
vasm 2.0f.

* `menace` uses davepoo/Menace-Amiga-Format at
  `2c799b69ca83ab5f27a6d6c7c26f49e9a8f94d97`. Add
  `--ndk NDK3.2/Include_I --extra-include DevPac/Include --project-ld LD`.
  The 68020 Source build exercises IIF in the DMA macro and matches
  the vasm executable's loaded image. The other 16 inputs use 68000
  and search the magazine installments for shared assets. Only the
  reference copy of Part 7 strips nine current-volume colons. The
  historical Part 7 executable differs from a GNU link with
  `--defsym=_SysBase=4` by 60 loaded bytes in size. The first differing
  opcode at offset 78 is ADDI.L in the archive and ADD.L in the rebuild.
* `monochrome` uses roger-wetzel/Monochrome at
  `d0810cd5ed612ab4a3ee054735a4a6ce385ae7c0`. Add `--project-ld LD`
  to compare the 68000 load images. They match despite an eight-byte
  file size difference.
* `ptplayer` uses AmigaPorts/ptplayer at
  `69c23e3694bc5e622830bb568bf06b9494a5183d`. The 32 combinations
  toggle SDATA, MINIMAL, ENABLE_SAWRECT, NULL_IS_CLEARED and VBLANK_MUSIC.
  Leave SDATA undefined for the default build. Defining it alone adds
  194 relocations and reduces section contents from 13292 to 12780 bytes.

### Leonardo, Jetpac, Scoopex and Amiga Playground

The following probes use a case-insensitive filesystem. All four use
68000 mode. The Jetpac and Playground probes use --amiga-opt-speed.

```sh
for mode in leonardo leonardo-compat; do
  python "$probe" "$mode" "$AS" "$LEONARDO" "$OUT/$mode" \
    --extra-include "$DEVPAC/Include" --ndk "$NDK" --reference "$VASM"
done
python "$probe" jetpac "$AS" "$JETPAC" "$OUT/jetpac" --reference "$VASM"
python "$probe" scoopex "$AS" "$SCOOPEX" "$OUT/scoopex" --reference "$VASM"
python "$probe" scoopex-flat "$AS" "$SCOOPEX" "$OUT/scoopex-flat" \
  --reference "$VASM" --objcopy "$OBJCOPY" --objdump "$OBJDUMP"
python "$probe" playground "$AS" "$PLAYGROUND" "$OUT/playground" \
  --extra-include "$DEVPAC/Include" --ndk "$NDK" --reference "$VASM"
```

[Leonardo at c5918b51](https://github.com/renestraub/amiga-leonardo/tree/c5918b51fe597b9eb6b7513eb45f8f9731866fd0)
uses CSEG and DSEG. A named BSS declaration reserves bytes and leaves
the current segment active. Bare BSS still switches sections. In a
reduced test vasm 2.0f accepted BSS name,size but left name undefined.
Of 68 inputs GAS accepted 31, with 29 pairs and 20 exact object matches.
For leonardo-compat the vasm copy spells out PUSHSECTION, BSS, a labeled
DS.B, and POPSECTION. All 29 pairs then match. Booter.S has overlapping
origins and cannot be extracted as a single flat image with either tool.

[Jetpac at 03033a5f](https://github.com/rozensoftware/astronautjetpac/tree/03033a5f04e07ef9613341cb3f8a0eb646f5e82d)
provides 86 checked-in asset and code inputs. All six measures match
for all 86. The probe does not generate code from the game sources.

[Scoopex at ae1e1ade](https://github.com/spec-chum/Amiga-Scoopex-C/tree/ae1e1adec9ea6488b8b4f3428824087a1c874fcc)
requests case folding in ASMSKOOL1-47. Three copper palette files contain
NUL-separated records. In the vasm copies only, use LF for each NUL and
remove the trailing Ctrl-Z. Of 53 object inputs, 44 pairs have identical
contents and 43 match all measures. The standalone 1.04 wrapper has
a RELRELOC16 at offset 76 to DEMO in GAS and Demo in vasm. Nine shared
failures include absent startup version 1.02 and missing player settings.
The five raw images from tutorials 7 through 11 match (270, 330, 590,
618 and 5,546 bytes). The 20 support/*.s files listed under s_sources
in the makefiles use GNU syntax and are excluded. They assembled separately
with m68k ELF GAS -m68000 --register-prefix-optional -D.

[Amiga Playground at 23b1b148](https://github.com/bronxc/amiga-playground-1/tree/23b1b1488f50ee50ced3c3e950831e7924111377)
has 99 inputs. With original paths, 35 pairs match all measures and one
additional file assembles in GAS. Hunk names can include spaces, including
a trailing space in Rally.s. The comparison uses the contents heading to
disambiguate objdump's padded section name.

```sh
python "$probe" playground-compat "$AS" "$PLAYGROUND" "$OUT/playground-compat" \
  --extra-include "$DEVPAC/Include" --ndk "$NDK" --reference "$VASM"
python "$probe" playground-flat "$AS" "$PLAYGROUND" "$OUT/playground-flat" \
  --reference "$VASM" --objdump "$OBJDUMP" --objcopy "$OBJCOPY"
```

These additional probes use 68020 mode. They recreate DH1 and DH2 from
the archive in private directories. The unfinished and later Reality
demos use different disks. The GAS command maps the assigns and reads
original sources. The reference copies remove editor headers and use
directory names in include paths. DarkRoom and DOtSMaNiA use -ldots.
Of 95 object inputs, 72 pairs match on all measures. GAS also accepts
ShadedBobs and AmigaDownUnder3, where vasm rejects a REPT count based on
a label difference. The other 21 fail in both tools, mostly for absent
assets. The flat profile checks MelonBB (112,852 bytes), MelonSF2
(165,806), Reality (11,306) and unfinished Reality (31,236). Each raw
image starts with a six-byte JMP before its fixed-origin payload.
MelonSF2 needs --amiga-phx-branches and -opt-allbra for short branches
that cannot reach their targets. All four complete raw files match.

### BlizKick and FBlit

Use [amiga_m68k_utils at 37718386](https://github.com/threader/amiga_m68k_utils/tree/377183866cb21de740808dd4b3b8be289d08d205)
with DevPac headers at 979237ca before the NDK headers. The probe uses
a case-insensitive filesystem. It excludes 22 AppleDouble metadata files
named with the ._ prefix. The gfxroute makefile builds C.

```sh
for mode in utils utils-compat; do
  python "$probe" "$mode" "$AS" "$UTILS" "$OUT/$mode" \
    --reference "$VASM" --ndk "$NDK" --extra-include "$DEVPAC/Include"
done
```

The initial CPU is 68040 for the control registers used in the alert
modules. Individual sources can switch CPU. FBlit uses --amiga-opt-speed.
Of 79 sources and fragments, GAS accepted 73. With original inputs vasm
2.0f accepted 55, and 52 pairs matched all six object measures. For
utils-compat only the vasm copy reorders FBlit indexed operands to put
the base before the index and the displacement first. This includes the
nested EmuBlit072.s. The adjustment changes 40 lines in nine files.
It raises the comparison to 59 pairs with 57 exact matches. GAS always
reads the original inputs.

Two differences remain after the adjustment. PatchMath020.ASM retains
zero displacements in GAS after OPT O-. GenAm 2.14 also preserves them
in a reduced test. FanVeVanScroll001.s references an unresolved _Planes
when assembled alone, and the two tools choose different index extension
widths. In the original FBltBitMap217.s vasm also treated a base register
as an external symbol. Check relocations before using any standalone
fragment. The six shared failures involve missing include files, Barfly
commands or generated dates. No utility was installed or run.

### AMOS Professional

Use [the official AMOS checkout at 533b4b1f](https://github.com/AOZ-Studio/AMOS-Professional-Official/tree/533b4b1f5acd604814513f78e02c7b4796cb0531).
The probe uses the checkout's native c/genim2 (GenAm 2.14) under VolamOS.
Run with a trusted checkout and a new output directory on a case-insensitive
filesystem. The harness mounts only the staging directory as WORK:.

```sh
python gas/testsuite/gas/m68k/amiga-mot-amos.py \
  "$AS" "$LD" "$VOLAMOS" "$AMOS" "$OUT/amos"
```

The probe copies sources, includes and binary inputs, converts CRLF to LF
in text sources and supplies the saved tables from AMOSPro Sources.
It does not run Make_Toktable or Make_Labels. For +W.s the native recipe
uses -C, so GAS reads a separate OPT C- line first. Other inputs use
case-sensitive names. Each GAS object is linked with GNU ld --unique -s.
The harness uses GenAm 2.14 throughout, including for targets whose
original scripts name Genam. It retains separate tool logs.

| Input | Loaded bytes including padding | Relocations |
| --- | ---: | ---: |
| +W.s | 46,896 | 0 |
| +B.s | 21,828 | 174 |
| +Edit.s | 37,188 | 2 |
| +Monitor.s | 11,828 | 0 |
| +Lib.s | 98,152 | 0 |
| +Editor_Config.s | 18,872 | 0 |
| +Interpreter_Config.s | 792 | 0 |
| +Compiler_Config.s | 1,532 | 0 |
| +Compiler_Config_restored.s | 1,532 | 0 |

All nine load images match. Eight whole files match. For +W.s GenAm
reproduces the bundled AMOS/APSystem/AMOS.library byte for byte.
GNU ld sets CHIP in the allocation table. GenAm repeats the flag on
HUNK_DATA as well. The probe checks this single byte difference and
rejects any other differences. This tests assembly and linking only.

The official compiler source has EF BF BD in message 18 where both
archived configurations contain A9. Compare both assemblers on the
original first. In a separate staged copy restore that byte alone and
check the entire padded hunk against AMOS/AMOSPro_Compiler_Config and
AMOS/Tutorial/Extra_Configs/Compiler_Config.Backup. Both match.
The original and restored payloads occupy 1531 and 1529 bytes before
padding respectively. The archived copies also confirm that the
apostrophe in message 41 does not quote the closing angle bracket.

### Knightmare

Use [KnightmareAmiga at 920dc94a](https://github.com/djh0ffman/KnightmareAmiga/tree/920dc94a7925594b9891a35bf3fc9fba97d28d29)
with the project assets in place.

```sh
python "$probe" knightmare "$AS" "$KNIGHTMARE" "$OUT/knightmare" \
  --reference "$VASM" --project-ld "$LD"
```

The project assembles knightmare.asm for the 68000. GAS uses
`--amiga-mot --amiga-include-once --amiga-opt-speed -l -m68000`.
The vasm 2.0f comparison uses `-Fhunk -ignore-mult-inc -nowarn=2047 -m68000`.
All six sections agree, including two BSS sections and 675,612 bytes
in four initialized sections. All 710 relocation targets and offsets
and all 16 exported names and values match. Enabling the GAS listing
also preserved the object contents in a separate check.

GNU ld with `--unique -s` produced equal loaded bytes, memory attributes
and relocation sets from both inputs. The executable file hashes differ.
This check covers neither the project's vlink build nor gameplay on hardware.

### Darko's assembly examples

Use [assembly-m68k](https://github.com/darkodraskovic/assembly-m68k/tree/54fdfaec00ca8c5fc13d8721ab9d53465e89c1b9)
and a GNU linker built from this branch.

```sh
for mode in darko darko-kick1
do
    python "$probe" "$mode" "$AS" "$DARKO" "$OUT/$mode" --reference "$VASM" --project-ld "$LD"
done
```

Each mode compares all 31 source programs and uses the shared headers
under src/include. The release reference uses -nosym, the debug reference
uses -kick1hunks. The probe compares Hunk objects and the corresponding
executable load images. All 62 pairs matched, including 353,904 loaded
payload bytes per mode. Fifteen release executables were identical as
files. The other files differ in representation or symbol records.
The loader comparison ignores HUNK_SYMBOL metadata. These checks do
not compare debugger behavior or execute the programs.

### Hagen demo archive

Use [Amiga-Demo-SourceCodes](https://github.com/hagen-gloetter/Amiga-Demo-SourceCodes/tree/35e0c357bbb3572d4fa362f04e582c75eea59c0d)
with a separate output directory for each run.

```sh
python "$probe" hagen "$AS" "$HAGEN" "$OUT/hagen" --ndk "$NDK" --reference "$VASM" --opt-speed
for cpu in 68000 68020
do
    python "$probe" hagen-compat "$AS" "$HAGEN" "$OUT/hagen-$cpu" \
        --ndk "$NDK" --reference "$VASM" --opt-speed --sample-cpu "$cpu"
done
```

GAS reads the originals, including editor headers. Both profiles stage
short directory names such as logowaver for Logo-Waver-Wobble and use
the bundled Makros and Tunes directories. GAS receives explicit
assigns for makros, game, duke_sources_4, duke_sources_5, df1, codes
and data5. Sources defining lowercase packedsongformat use case-insensitive
symbols in both tools for PRORunner. Zoom-Scroller2 also needs this for
Hoehe and hoehe. Run on a case-insensitive filesystem. The reference
tree strips editor position records and excludes binary source entries.

The hagen-compat profile also adapts only the private reference tree.
It replaces immediate and DS grouping brackets with parentheses, changes
backtick strings to quoted strings, resolves disk prefixes, matches the
declared case of KillSystem, StartVBI, RemoveVBI and SetWait and
uses REPT/ENDR for the demos' fixed QREPT blocks. This comparison
cannot establish general equivalence of the two repeat directives.
The GAS smoke test separately checks evaluation of SET inside QREPT.

On 68000 with the unadapted reference syntax, both tools assembled 66
of 457 inputs. All 66 match on all six checks. GAS alone assembled 225
more. Neither assembler accepted the remaining 166 inputs.

Of the same 457 input paths, the reference-adjusted tests matched all six
object checks for 265 pairs on 68000 and 307 pairs on 68020. GAS alone
accepted another 26 and 36 files respectively. Both assemblers rejected
166 and 114 inputs. Some inputs are include files, some lack data or
build-time constants and some contain unresolved local symbols. Object
agreement does not imply that the corresponding demo links or runs.

### ILBM assets

Run the [ILBM probe](../testsuite/gas/m68k/amiga-mot-iff.py) against
the same Hagen checkout.

```sh
python gas/testsuite/gas/m68k/amiga-mot-iff.py "$AS" "$OBJDUMP" "$HAGEN"
```

INCIFF emits word-padded plane rows in file order. INCIFFP packs each
CMAP color into a big-endian RGB4 word. The probe matches five bitmap
files and three bitmap-plus-palette files, 169,608 bytes in total.
The remaining paired dumps are excluded because their lengths differ.
This does not verify every native editor conversion mode.

The reader supports FORM ILBM with one to eight planes, uncompressed
or ByteRun1 data and no separate mask plane. It rejects malformed
runs and short chunks. It does not convert HAM or EHB colors.

### A500 and A1200 sources

Use [Amiga68000source](https://github.com/djvernon/Amiga68000source/tree/5dd728c85d3691f6e7809b189707ba3f2e1bc835)
with the bundled A500 includes and an NDK include tree.

```sh
python "$probe" vernon "$AS" "$VERNON" "$OUT/vernon" --ndk "$NDK" --reference "$VASM"
python "$probe" vernon-flat "$AS" "$VERNON" "$OUT/vernon-flat" --ndk "$NDK" --reference "$VASM"
```

The object run uses 68000 for A500 and 68020 for A1200. Of 298 inputs,
191 assembled with both tools, 11 with GAS alone and 96 with neither.
CompareMem.s uses OPT O+,O2-. The smoke test also checks that an
explicitly disabled zero-displacement optimization stays off for
forward equates even if O2+ precedes the equate definition.
The Carrier Command loader and Datastorm use --amiga-org-stream to embed
fixed code at $400 without inserting a 1,024-byte gap.
Count included fragments and missing dependencies
separately when investigating rejections. The four standalone fixed-origin
images agree over 674,476 bytes, including both Carrier Command listings.
These comparisons use vasm 2.0f -devpac. They do not test game execution.

189 of the 191 pairs agree on sections, bytes, exported names and
values, relocation targets and offsets. In Stunt_Fill_Total.s and
SampleMaker.s, vasm reads operands like `fp.y` and `fp.amplitude` as
A6. GAS preserves the declared data labels. For example, vasm encodes
`move.l d0,fp.amplitude` as $2C40 even with OPT O-. Replacing only the
`fp.` prefix with `varfp.` in temporary reference sources produced the
same 16,220 bytes and 110 relocations as GAS on the originals. The
score above excludes that diagnostic comparison.

### Boing

Use [amiga-boing](https://github.com/mbackschat/amiga-boing/tree/fdf1e8c40cc10162b6d09783b0d5589a45691348)
with the [DevPac Include tree](https://github.com/WDrijver/DevPac/tree/979237caa1a6adf78a4a62df80012503b04a38c9/Include).

```sh
python "$probe" boing "$AS" "$BOING" "$OUT/boing" --ndk "$DEVPAC/Include" \
    --reference "$VASM" --project-ld "$LD"
```

All 16,496 object bytes and 467 relocations match. The 18 loaded
sections agree between GNU ld and vasm -Fhunkexe. This does not test
vlink or hardware. In src/main.s the DMACON write uses logical OR
(||). Both assemblers encode $FFFF, although the comment describes
bitwise OR (|) and $8100. Matching the assembler does not establish
that the register write is correct.

### Amiga Assembler on Two Disks

Use the [translated course](https://github.com/RetroNick2020/Amiga-Assembler-on-Two-Disks/tree/d388dbb527a97ad36862001913df912edf9a5e5e).
Run on a case-insensitive filesystem for the mixed-case includes.

```sh
python "$probe" lessons "$AS" "$COURSE" "$OUT/lessons" --reference "$VASM"
python "$probe" lessons-compat "$AS" "$COURSE" "$OUT/lessons-compat" --reference "$VASM"
```

Both runs fold symbol case for Lezione11g2, g3, g6 and h3. Of 216
original inputs, 79 assemble with both tools and pass every check.
The second profile stages a private copy for both tools. It substitutes
AND.L D1,D0 and CMP.L D2,D0 for 131 instances each of the invalid
register-source immediate forms, and resolves 51 volume paths against
existing files. The 172 joint successes all match. GAS alone accepts
the bracketed expression in Lezione11i4.S. Both reject 43 inputs,
mostly because the referenced assets are missing.

### ProTracker 4.1

Use the [ProTracker snapshot](https://github.com/akustikrausch/protracker4/tree/b311eb0ba2c89719d5b725ba8eff892284a23800).
GAS assembles Protracker.asm directly. Vasm 2.0f rejects the inequality
operator in five IF assertions. The pt4-compat profile changes the ten
operators in those assertions from <> to != in a private reference copy.
The <> bytes in the keyboard string must survive. Likewise, the doubled
quote before the caret represents one literal double quote.

```sh
python "$probe" pt4-compat "$AS" "$PT4" "$OUT/pt4" --reference "$VASM" --project-ld "$LD"
```

All six object checks agree, including 376,888 bytes and 13,005
relocations. The stripped GNU ld and vasm executables have identical
load images after decoding relocation records. This compares fresh
builds with the default UNKNOWN stamp. The separate LHA release has
two dated build stamps and uses a different Hunk record encoding.

### Starbraze 2

Use the [Starbraze 2 snapshot](https://github.com/codeEbooks/Starbraze2_AMIGA/tree/9f7f5ba579db6c05e68bc110da859f48c027d3a5).
This probe executes Python code from the supplied checkout. It uses the
checked-in generated assets and the project's address calculation and
disk packaging routines. The assembler and symbol reader use GAS only.
Private EQU constants appear in the -as listing without being exported
in Hunk objects. This lets the level code and main program exchange
addresses on each pass.

```sh
python gas/testsuite/gas/m68k/amiga-mot-starbraze.py "$STARBRAZE" "$AS" \
    "$OBJCOPY" "$OUT/starbraze"
```

Use --case game for just the final pair. The full run covers game and
test configurations for the final source, ten chapters and 30 variants.
All 572 SHA-256 checks in reference/builds.json pass, including 82 full
901,120-byte ADF images. These checks include copied assets. They do
not exercise boot or gameplay.

### Alien Breed 3D I and Code198x

Use [AB3DI](https://github.com/Agrigaatti/Alien-Breed-3D-I/tree/5f6d7b9da6a94e05e240fb4ede5b6d40c372ee0f)
and the [Code198x Amiga tree](https://github.com/code198x/code-samples/tree/3e64d4a1f00ae3547dfcaafe11c09eb108c03094/commodore-amiga).
Pass each repository root. On Windows enable core.longpaths when cloning Code198x.

```sh
python "$probe" ab3di "$AS" "$AB3DI" "$OUT/ab3di" --reference "$VASM"
python "$probe" code198x "$AS" "$CODE198X" "$OUT/code198x" --reference "$VASM"
```

AB3DI.s is the main 68020 translation unit. All 12 sections, 965,564
content bytes, exports and 7,817 relocations agree. Runtime testing
requires external game data. The 68020 can use a full PC displacement
for a distant label while keeping short address register displacements.

The same ab3di command also covers the [P96/RTG experiment](https://github.com/Agrigaatti/Alien-Breed-3D-I-P96-RTG-Experiment/tree/974b460d6f72764f01aa2a737f7652a86bdea38c)
in a separate output directory. All six checks pass. Each INLINE in
the repeated pixel copy loop opens a fresh local label scope. EINLINE
restores the previous scope, including across nested blocks.

Code198x uses Asm198x in vasm dialect in its recipes. Here compare
68000 Hunk objects against vasm 2.0f with Kickstart 1.x relocations.
Of 514 inputs outside snippets directories, 513 pass every check.
Both tools reject the standalone ownership/requestsound.asm because
USE_PRIORITY is undefined. Of 124 snippets, 98 assemble with both,
six with GAS only and 20 with neither. All 98 match contents and 93
match relocations as well. Keep these partial inputs in the totals.

### amiga_tom

Use the [amiga_tom snapshot](https://github.com/matrevejo/amiga_tom/tree/54c7989d9c580e6cd87c42980cfc176455aa880e/SOURCES).
Select .s and .asm files under SOURCES. Split off sources with a line
starting with ORG after optional whitespace. Assemble from the original
source directory so INCBIN paths still work. Only the private vasm tree
has the editor prefix removed (F9 FA F9 FA and 40 bytes, or 40 zero
bytes). Skip reference files containing embedded NULs after that step.

```sh
python "$probe" tom "$AS" "$TOM" "$OUT/tom" --reference "$VASM" --ndk "$NDK"
python "$probe" tom-flat "$AS" "$TOM" "$OUT/tom-flat" --reference "$VASM" \
    --objdump "$OBJDUMP" --objcopy "$OBJCOPY"
```

Use case folding for LightPaint.S, LightPaint2.S and the fixed-address
images except tut7.S, which distinguishes Screen from screen. The 17
images match all 141,636 bytes after slicing by GAS origin symbols.
LOAD and JUMPPTR warn and emit no bytes. IF1 selects the true arm and
IF2 the false arm, with warnings for both single-pass assumptions.

Of 291 object inputs, 203 assemble with both tools, 81 fail with both
and seven assemble only with GAS (including logo.S and rombo-outline.S
with no usable reference due to embedded NULs). All 203 match contents.
202 pass all six checks. Collisions3.S has an unresolved local reference
at 0x150. The two assemblers spell the scoped name differently, so both
the target and the target-with-offset comparisons fail.

### All Amiga Code

Use the [rcman snapshot](https://github.com/rcman/All_Amiga_Code/tree/c19323520d06e85b224d372caa9fe97110a3cbbb/Assembler).
The 68000 sweep uses each source directory, the Assembler directory,
Random_Unfixed, its include directory and the NDK. The two readme
filenames that collide on Windows are outside the assembly selection.

```sh
python "$probe" rcman "$AS" "$RCMAN" "$OUT/rcman" --reference "$VASM" --ndk "$NDK"
```

Of 232 inputs, 57 failed on both assemblers and eight were accepted
only by GAS. All 167 jointly accepted objects have matching contents.
166 match on all six checks. In Random_Unfixed/asms/test_x.asm the
JSR ObjInit(a0,a1) extension word is 9000. GAS locates the EXT_ABSREF8
fixup at byte 9 (the displacement). Vasm 2.0f records byte 8 (the
index register and size). Both encode the literal 4(a0,a1) as 9004.
Keep the offset check enabled to expose this discrepancy.

Linking the two objects with GNU ld -m amiga_bss --defsym ObjInit=4
produces 9004 for GAS and 9400 for vasm. Use a linker built from this
branch for the following check. It exercises signed displacement limits,
in-place addends, overflow and rejection of section-relative definitions.

```sh
python gas/testsuite/gas/m68k/amiga-mot-abs8.py "$AS" "$LD" "$OBJCOPY"
```

### NTC BASIC

Use the [NTC snapshot](https://github.com/PrimalNinja/ntc/tree/2ec8140dbc4e373464419b0c3e157b5fcba05e1c)
with Node.js on PATH and vasm supporting -Fbin -coalesced. The script
executes the checkout's compiler and disk builder. It selects the 15
single-disc programs and the two-disc Classes case from amigaregress.sh,
both with and without NTC_AMILOG.

```sh
python gas/testsuite/gas/m68k/amiga-mot-ntc.py "$NTC" "$AS" "$VASM" \
  "$OBJDUMP" "$OBJCOPY" "$OUT/ntc"
```

The original builder generates Motorola source and reference binaries.
GAS assembles that source unchanged with --amiga-org. The runner checks
relocations, the three ORG regions and the empty gap before packing the
boot block, RAM contents and program in address order. It uses symbols
for the lengths. A private copy of the builder reuses the GAS binary
instead of launching vasm. The runner also verifies the regenerated
source and supplies the same three data files for the Classes discs.

All 32 programs match (206,526 bytes), as do all 34 complete 901,120-byte
ADF images. These comparisons do not include booting or transcript checks.

### Kalms chunky-to-planar tests

Use the [MintVID snapshot](https://github.com/boingball/MintVID-PiStorm/tree/a1613cc46fa74b899d7009fb260ebfc6fbba5ac7/player/vendor/kalms-c2p).
The profile follows the bitmap, normal, special and testhelpers CMake
assembly lists with 68020 and optimization disabled. All 35 objects
match, including the 16 binary inputs in testdata.s. The runtime check
uses the project's C tests and m68k-amigaos-gcc with register arguments.

```sh
python "$probe" kalms "$AS" "$MINTVID" "$OUT/kalms" --reference "$VASM" --ndk "$NDK"
for cpu in 68030 68060; do
  python gas/testsuite/gas/m68k/amiga-mot-kalms.py "$MINTVID" "$OUT/kalms" \
    "$GCC" "$VOLAMOS" --reference --cpu "$cpu"
done
```

On each emulated CPU, GAS and vasm each passed 35 of 40 project tests.
Five blitter cases stop at the unimplemented graphics.library/QBlit in
VolamOS 0.27.0. The runner reports these separately and fails on other
errors. It enables --fpsp for 68040 and 68060. The two-plane source test
calls the four-plane converter and shares its test name. The runner also
builds it separately with both entry points mapped to the two-plane
routine. This additional check passed for both assemblers on both CPUs.

### Amiga Assembly Game Programming

The [f4goh snapshot](https://github.com/f4goh/amiga/tree/75fe3bd91642af1ccca8c5729bc94a3741cf0202/ASM/sources/amiga_game_prog_assembly)
contains 23 chapter Makefiles. The coppi profile reads their SRCS lists
and uses the chapter directories and 68000 -linedebug -devpac settings.
The coppi-extra sweep picks up remaining .s files, including chapter20
main.s and chapters without a Makefile. In the latter chapters it also
searches the shared include and game programming directories.

```sh
for project in coppi coppi-extra; do
  python "$probe" "$project" "$AS" "$F4GOH" "$OUT/$project" --reference "$VASM"
done
```

All 188 listed and 145 additional objects match on six checks. These
include forward RS.B counts, malformed double-quoted includes accepted
with a warning, and two sections both named sounds. The comparator
checks repeated section payloads in order. Its relocation check uses
the names printed by objdump, which cannot distinguish targets with
identical names. Debug records and executable behavior are untested.

### Amiga Assembly

The [book snapshot](https://github.com/codeEbooks/Amiga_Assembly/tree/90acadede461a90c98150d8799a30189432d68b4)
contains 284 .asm files. The ebooks profile selects the 282 with a
neighboring .bin and compares against both that file and fresh vasm
-Fbin output. All 282 match, totaling 283,826 bytes.

```sh
python "$probe" ebooks "$AS" "$BOOK" "$OUT/ebooks" --reference "$VASM" \
  --objdump "$OBJDUMP" --objcopy "$OBJCOPY"
```

The runner supplies an ORG 0 prelude for flat addressing and a trailing
symbol to measure the payload before Hunk padding. It rejects unexpected
relocations. In this mode MOVE.L can use MOVEQ for an address in the
initial fixed fragment. Without the explicit origin the address retains
its relocation. The comparison ends before disk construction.

### vAmigaTS

Use the [vAmigaTS snapshot](https://github.com/dirkwhoffmann/vAmigaTS/tree/119af0adc097a93ce5b6d3bfd30f72efd44f0fa8)
on a case-insensitive filesystem. The standalone sweep includes startup
fragments. Each input uses its own directory, the NDK and the test
family directory for includes. For missing ministartup.s includes the
runner checks that all copies agree before staging a private fallback.

```sh
python "$probe" vamigats "$AS" "$VAMIGA_TS" "$OUT/vamigats" \
  --reference "$VASM" --ndk "$NDK"
```

The profile selects CPUs by test family and enables the 68881 for FPU
tests. Both assemblers run without optimization except for trace020_20
through trace020_23. Their short branches target the next instruction,
which vasm rejects with -no-opt. Those four use default vasm optimization
and --amiga-opt-speed in GAS.

Of 3,130 inputs, all 2,973 jointly accepted objects match on all six
checks. GAS alone accepted overscan2.s.
Both rejected 156, including missing copper lists, palettes and duplicate
BLTSIZE definitions. This compares objects only. It does not exercise
the emulator or verify disk images.

### MediaPoint

The [MediaPoint snapshot](https://github.com/evaneykelen/mediapoint-amiga/tree/d81803d3d024151d73eb1ef1ccba1f0ff228a7a4)
has 137 .s or .asm inputs plus 50 assembly files named .a. Use
[DevPac Include](https://github.com/WDrijver/DevPac/tree/979237caa1a6adf78a4a62df80012503b04a38c9/Include)
before the NDK, on a case-insensitive filesystem. The runner searches
the project headers first and creates private alibs and graphics aliases
from steve/WorkPage/inclibs. This is a standalone 68000 sweep with
--amiga-opt-speed, including fragments and older file revisions.

```sh
python "$probe" mediapoint "$AS" "$MP" "$OUT/mp" --reference "$VASM" \
  --ndk "$DEVPAC/Include" --extra-include "$NDK"
```

All 147 jointly accepted objects match. GAS alone accepted ten and both
rejected 30. Missing includes, device paths and test.uit account for
some of the remaining failures. GAS warns when interpreting Bcc.L as
a word displacement on 68000 or 68010. The tests retain long encoding
on 68020 and check CC and MASK labels, forward RS sizes and arithmetic
on forward constants.

### Alkis library

The [library Makefile](https://github.com/alexalkis/library/blob/479c3bb6f32fc683cfe151622f8ac37a5e27e6d8/Makefile)
uses -esc. Assemble alkislibrary.asm and tester.asm with and without
NDEBUG. All four objects match, including the diagnostic strings passed
as arguments to DBUG. The probes stop before linking the C components.

```sh
python "$probe" alkis "$AS" "$ALKIS" "$OUT/alkis" --reference "$VASM" --ndk "$NDK"
```

### Storm C

The [eXtropiaNG snapshot](https://github.com/0xABADCAFE/ancient-amigaos-exng/tree/ceb17ef81b0358ec6052ec999443ca15bdd8ebff)
mixes assembly dialects. Use the Storm C banner to select 32 compiler
outputs with MC68030 and MC68881. All 32 objects match with optimization
disabled on both sides. GAS uses original input throughout.

```sh
python "$probe" storm "$AS" "$EXNG" "$OUT/storm" --reference "$VASM"
```

For seven reference inputs the runner joins the 32-bit groups in 67
raw floating-point literals, spells 15 register-only FP operations with
.X and uses .W for the four FBOGE.B instructions in quickmath.s.
GAS warns about the word displacement. Both assemblers warn and discard
the text after an empty byte string in iolib_test2/test.s line 577,
including the intended format placeholder and trailing zero. Matching
those bytes does not validate the resulting message.

### F/A-18 Interceptor

The [original build](https://github.com/MarkyTurtle/FA18-Interceptor---Amiga/tree/c23bc5d3ac1f10981406406fc68af56c515c6b5b/original)
provides separate section-based and flat assembly paths. Select HUNKEXE
with optimization disabled and compare relocatable Hunk objects before
linking. All 185 sections and 8,441 relocation records match.
Run fa18-flat separately for the original executable. This path uses
the source's own header, relocation and symbol tables, with repeated
ORG 0 directives inside the bin section. Both tools read the original
assembly files.

```sh
python "$probe" fa18 "$AS" "$FA18" "$OUT/fa18" --reference "$VASM"
python "$probe" fa18-flat "$AS" "$FA18" "$OUT/fa18-flat" --reference "$VASM" \
  --objdump "$OBJDUMP" --objcopy "$OBJCOPY"
```

The runner rejects residual relocations and checks the extracted 331,232
bytes against vasm 2.0f -Fbin. The resulting SHA-1 matches the project's
published file identifier `0f64b302d22f4d1df1872d2f817a507d193c3ee8`.
This checks assembly only. No gameplay or hardware test was run.

### UADE

The [UADE snapshot](https://github.com/IntuitionAmiga/uade/tree/09015ae7913984b864fe8a59d0160e10f2d23587/amigasrc)
contains 186 .s and .asm files under amigasrc, including fragments. To
reproduce the Windows sweep, extract the .i files from Eagleplayer2.04/Include
in the [EaglePlayer source archive](https://ftp.fau.de/aminet/mus/play/Eagleplayer2.04-Sources.zip)
into a private EP_STAGE directory, preserving paths relative to Include.
Copy misc/EaglePlayer.i (2.02) to misc/EaglePlayer2.01.i there. In both
copies insert `USIB_8BIT EQU 1<<USIF_8Bit` immediately before the USIB_8Bit
definition for case-sensitive callers. Copy the NDK lvo directory to
EP_STAGE/lvo3.0 and amigasrc/score/rmacros.i to EP_STAGE/heikki/RMacros.i.
These aliases approximate the missing historical SDK versions.

```sh
python "$probe" uade "$AS" "$UADE" "$OUT/uade" --reference "$VASM" \
  --ndk "$NDK" --extra-include "$EP_STAGE" --extra-include "$WHD/Include"
```

The 68020 sweep uses vasm 2.0f with -ldots -opt-allbra and GAS with
--amiga-phx-branches --amiga-opt-speed. Only artofnoise uses case-insensitive
symbols. GAS reads the original sources. The runner removes F9 FA F9 FA
editor headers from seven files in a private reference copy and records
their lengths in editor-headers.json. GAS warns and ignores AUTO WB
editor requests without writing their output files.

All 163 jointly accepted objects match. Only GAS accepted the two
SoundMon2.x cases. Both assemblers rejected 21 inputs. The sweep checks
object structure and bytes and does not exercise audio playback.

### SonnetAmiga

Use DevPac Include plus the assembly headers from
[WarpUP V40](https://aminet.net/package/misc/os/WarpUP_V40)
(archive SHA256 671a96d7eeb9daa3215d513e121f6f0d6c93a58ccf17068a2b3c1c611c6b80d4).
In a private extraction, make the library offsets available under the
powerpc directory as expected by the sources.

```sh
cp "$WARP/lvo/powerpc_lib.i" "$WARP/include/powerpc/"
python "$probe" sonnet "$AS" "$SONNET" "$OUT/sonnet" \
  --reference "$VASM" --ndk "$DEVPAC/Include" --extra-include "$WARP/include"
```

The reference uses -m68020up -allmp for all seven files. GAS uses
-m68020 on the six tools and -m68040 for sonnetlib/powerpc.s because
it contains CPUSHL and CINVL. Verify the objects independently of the
PowerPC code and vlink. The wosdb sources are outside these Makefile rules.

### DiagROMV2

Use a separate staging checkout with libclang 16.0.6 in its Python
environment. Generate the offsets from the project's C header and use
the same fixed build date on both sides.

```sh
(cd "$DIAG" && mkdir -p build/srcs && \
  python tools/h2i.py srcs/globalvars.h -o build/srcs/globalvars.i -- -I libc && \
  printf '2026-12-21\n' > build/srcs/builddate.i)
python "$probe" diagrom "$AS" "$DIAG" "$OUT/diagrom" --reference "$VASM"
```

All 19 assembly rules in the Makefile match at DEBUG=0 with -no-opt,
including DOSearlystart.s. The data.s check includes seven absolute
exports from double-colon EQU declarations. These results cover assembly
only. The C objects, ROM packaging, checksums and hardware remain untested.

### fat95 Makefile builds

```sh
make -C "$FAT95" src/fat95_version.i src/install95_version.i src/dd_version.i \
  src/debug95_version.i src/setfilesize_version.i src/boot95_version.i src/lsfsres_version.i
python "$probe" fat95 "$AS" "$FAT95" "$OUT/fat95-build" --reference "$VASM" --project-ld "$LD"
python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
  "$OUT/fat95-build" "$OUT/fat95-build/cmp.json" --project reference
```

These eleven inputs all match on the six object checks. The four
handler configurations are 68000, 68020, 68080 and 68080 with APOLLOON.
The last two start in 68020 mode as in the Makefile. MACHINE 68080
selects PERM and, with APOLLOON, MOVS.B and CLR.Q before switching back.
In 68080 Motorola mode MOVS.B/W and MOVZ.B/W are extending loads.
Use MOVES for the privileged instruction.

Ten GNU ld --unique -s files match vasm -Fhunkexe byte for byte.
For dd only, vasm emits compact relocation records (11044 bytes total)
while GNU ld uses full-width records (11120 bytes). The runner checks
the load image, including all 36 relocation offsets and targets, section
sizes, memory flags and contents. This does not exercise the filesystem
or tools on a mounted volume.

### HelloAmi disk images and boot blocks

```sh
python gas/testsuite/gas/m68k/amiga-mot-helloami.py "$HELLOAMI" "$AS" "$LD" "$OBJDUMP" "$OBJCOPY" "$VASM" "$OUT/helloami"
```

Use the trusted revision above. This runs its three Python builders in
private directories with the disk date fixed to 2021-01-01 UTC. Only
the two tracked startup sequences are staged as optional files. The
GAS side assembles flat payloads with an end marker before removing Hunk
padding and links the program and libraries with GNU ld -s. The other
side uses the original vasm commands. Both use the same packaging code.

All 15 files match byte for byte after packaging. They include two
901120-byte ADFs, the two icons, HelloAmi, icon.library, version.library
and eight checksummed 1024-byte boot blocks (DOS versions 0 through 7).
This checks file generation only. The disks have not been booted.

### amiga-stuff inflate

```sh
python "$probe" inflate "$AS" "$AMIGA_STUFF" "$OUT/inflate" --reference "$VASM"
python gas/testsuite/gas/m68k/amiga-mot-inflate.py "$AMIGA_STUFF" "$GCC" "$BASELINE_AS" "$AS" "$LD" "$VOLAMOS"
```

The object probe runs the 32 combinations of table lookup, inlining,
copy-loop unrolling, off-stack storage and pre-generated tables in
inflate/inflate.asm. Use spaced expressions for both assemblers. Without
--amiga-spaces the subtraction in pregen_dispatch loses its right operand.

The second command uses a cross GCC preprocessor, an unmodified Amiga GAS,
the candidate assembler, GNU ld and VolamOS. It compares the GNU inflate.S
test objects byte for byte against the baseline. It then runs both source
forms assembled by the candidate on stored, fixed and dynamic Huffman
blocks, checking 2960 output bytes and a trailing sentinel for each.
All 64 executions returned 42. Only the eight configurations per dialect
with both off-stack storage and pre-generation enabled use inflate_gentables
and inflate_fromtables because those entry points expect a workspace in A6.
The other configurations call inflate directly.

### Adebug

```sh
python "$probe" adebug "$AS" "$ADEBUG" "$OUT/adebug" --reference "$VASM" --ndk "$DEVPAC/Include"
python "$probe" adebug-compat "$AS" "$ADEBUG" "$OUT/adebug-compat" --reference "$VASM" --ndk "$DEVPAC/Include"
```

GAS accepts the original adebug.s in release and debug=1,C_EVAL=1
configurations and the separate ldexp.s. Only ldexp.s assembles unchanged
with vasm 2.0f. The other two hit error 2035 in eval_128.s.
The second profile changes six occurrences of `and.w #0,ccr` to
`and.b #0,ccr` in a private copy for vasm alone. All six object checks
then agree, including 1506 relocations in the release build and 1523
in the debug build. These comparisons use vasm in place of the Makefile's
native asm. They do not verify the native executable or debugger metadata.
GAS recognizes OPT M+, OW-, W- and X+ without implementing their
listing, warning or debug controls.

### WHDLoad installs

```sh
python "$probe" winstalls "$AS" "$WINSTALLS" "$OUT/winstalls" --reference "$VASM"
```

This file-level sweep runs every .asm and .s in a private copy with each
file's parent as its working directory. It writes a fixed .date and uses
the repository's include and sources directories. The shared Maketools
options are used with -Fhunk, warnings allowed and no dependency generation.
The runner returns nonzero for the 19 shared failures. Check summary.json
and the two logs per path. In particular, the include/whdload fragments
expect a parent source, cddevice.s requires a device selection and the
imager for IK+ expects patcher.i.

All 67 reference objects agree on the six checks. This covers Flink's
68020 indexed displacement, Exodus3010's _MOVEMBYTES, Elvira's literal
spaces and exclamation marks, deferred SET updates in snoopspeed and
CNOP offsets in the timing macros. The probe does not package or run
installers. Native executable modes and Makefile-specific defines are
separate work.

### HRTmon

```sh
python "$probe" hrtmon "$AS" "$HRTMON" "$OUT/hrtmon" \
  --reference "$VASM" --ndk "$DEVPAC/Include"
```

Use the DevPac headers pinned below. The newer exec/execbase.i in the
toolchain defines the same 68060 flag as the monitor. The probe stages
a private copy with the same fixed date as ReSource and defines __VASM
for GAS so the source selects MC68030 and the OPT O1 macros. It compares
assembler.s, HRTboot.s and src/HRTmonV2.s as objects. Their section bytes
and relocations match, including 200868 bytes and 1995 relocations in the
monitor alone. The Makefile requests an executable for the monitor and
uses -wfail. vasm 2.0f warns about labels including pack, code and data.
The comparison allows those warnings and excludes the C loader and GUI.

The optional --amiga-opt-st substitution leaves condition codes intact
where MOVE would set them. The --amiga-opt-movem switch permits short
transfers to use individual moves. This can change flags and MOVEM.W
sign extension when loading data registers. Enable these only for code
expecting those assembler options. _MOVEMREGS holds the last integer
register mask in logical order, even for predecrement stores.

### ReSource

```sh
python "$probe" resource "$AS" "$RESOURCE" "$OUT/resource" --reference "$VASM"
```

The probe copies ReSource.asm unchanged and writes the fixed date
(21.12.2026) to .date in the output folder. The Makefile uses -Fhunkexe
and -wfail. vasm 2.0f reports warning 41 for the label ds, so the
differential test uses -Fhunk and allows warnings. The three sections
(237704, 352 and 1952 bytes) and all 1465 relocations agree. This result
covers object generation only.

Use --disp-size-default-32 for the long PC-indexed jumps, -l for ordinary
address-register displacements and --amiga-phx-branches for -opt-allbra.
The --amiga-opt-size switch includes the speed rewrites and can use shifts,
NOT, NEG and PEA to reduce code size. These can change condition flags.
Only use --amiga-opt-clr where a 68000 read before a write is acceptable.
Unqualified Motorola DW and DC.W differences use a word fixup so unsigned
offsets through 65535 can be stored without generating jump stubs.

### Planet Rocklobster

Use the 23 vc assembly inputs in demo/build/build.bat, including both
vectorizer paths. Run from demo/build with the demo.cfg assembler options
and _DEMO enabled. Supply the project's vasm 1.6a explicitly on a compatible
host (SHA256 712074cb96e2c8ee0b010ee318f811fe287f8700fdfb1d6454434d42f023ca5d).
vasm 2.0f rejects the MACRO<name> declarations in these sources.

```sh
python "$probe" rocklobster "$AS" "$ROCK" "$OUT/rocklobster" \
  --reference "$ROCK/demo/tools/vasmm68k_mot.exe" --ndk "$NDK"
python "$probe" rocklobster-flat "$AS" "$ROCK" "$OUT/rocklobster-flat" \
  --reference "$ROCK/demo/tools/vasmm68k_mot.exe" \
  --objdump "$OBJDUMP" --objcopy "$OBJCOPY"
```

All 23 match with --amiga-no-opt and --amiga-vasm-16. The latter fills
CNOP gaps and final code Hunk alignment with zeros. The default still
uses NOPs. This legacy profile also preserves paired MOVEM stack transfers
and long constants otherwise split into MOVEQ and SWAP. For aligned branch
targets it checks the word branch first, as in the speed profile.

The two 68010 rules use -phxass -Fbin and --amiga-phx-branches. The launcher
(11,464 bytes) and bootblock (994 bytes) both match. The probe measures
the GAS payload with a trailing symbol before removing Hunk padding.
These checks cover assembly, excluding disk image construction and booting.

### T7D framework and examples

Use a disposable copy of pararaum/amigaexamples at the revision in the
table. Set T7D to that directory. Materialize its Git symlinks before
building assets, especially bassing.modified.mod and rainbow.ilbm.
The probe also recognizes Windows text placeholders at the known paths.
The 39 example paths count part1.entry.s, a link to part0.entry.s,
as a separate build input. The framework profile reads the Makefile
object list and excludes sprite_multiplexer.c. No C compiler or linker
is needed for those 12 objects.

The staged demo run uses the project's convert_img2raw with SDL2,
SDL2_image, Boost headers, gengetopt and a C++20 compiler. Use gzip,
Python 3 and GNU make. In Bash, build the following assets before
probing. On MSYS2 the converter also needs -DSDL_MAIN_HANDLED.

```bash
make -C "$T7D/tools" convert_img2raw
export PATH="$T7D/tools:$PATH"
make -C "$T7D/demos/evoke2019" bassing.modified.mod.deflated \
  only_amiga.mod.deflated dns_sentinel.deflated evoke.introduction.5planes.i \
  fader.{flamewars,minidemo,presents,t7d}.i image.moirepattern{,2,3,4}.deflated
(cd "$T7D/demos/mercifully-short" && python3 ini2headers.py globals.ini && \
  make image.it_is.raw image.mercifully_short.raw image_2022-04-17_20-37-59.inc)
make -C "$T7D/demos/moneypositas" rainbow.i umwelt.mod.deflated \
  {animation,burning_earth,image.kaboom}.bpl~5.deflated \
  font.16x16.4bpls.deflated {futurewriter,logo.the_7th_division}.bpl~1.deflated \
  image.dollarbackground.bpl~2.deflated image.{future,past,present}.{asmpalette,deflated}
for project in t7d t7d-examples t7d-demos; do
  python "$probe" "$project" "$AS" "$T7D" "$OUT/$project" \
    --reference "$VASM" --ndk "$NDK"
  python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
    "$OUT/$project" "$OUT/$project/cmp.json" --project reference
done
```

The raw checkout gives 15 jointly accepted demo inputs. With assets,
all 27 match. The comparisons exercise dollar-suffixed register aliases,
indented macro labels, SO and RS offsets, CARGS stack layouts, nested
PUSHSECTION and POPSECTION, and repeated longword copper instructions.

### PlaySID and reSID

Use [erique](https://github.com/erique/playsid.library/tree/76445fbbe2780f1d7d69c55727697ef565af635b)
and [koobo](https://github.com/koobo/playsid.library/tree/47a913b95000235169382bb0d1338857233df6ec)
checkouts. Both pin resid-68k at ef2be1fff3176d78cd6ea1d9ca58a1eb52248253.
SDK_INCLUDE is the toolchain's m68k-amigaos/include directory with
devices/ahi.i, lvo/ahi.i, lvo/mmu.i and mmu/context.i.

```sh
for checkout in "$ERIQUE" "$PLAYSID"; do
  git -C "$checkout" submodule update --init -- resid-68k
  out="$OUT/playsid-$(git -C "$checkout" rev-parse --short HEAD)"
  python "$probe" playsid "$AS" "$checkout" "$out" --reference "$VASM" \
    --ndk "$NDK" --extra-include "$SDK_INCLUDE"
  python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
    "$out" "$out/cmp.json" --project reference
done
```

The runner generates git.gen.i in its output directory using the same
revision string as the Makefile. It assembles playsid.asm, which includes
external.asm and the reSID files, and checks the 68060 Hunk object.
The GAS profile defines __VASM=1 to select the source's OPT O- for the
main library and OPT O+ followed by OPT O4- for reSID. The latter keeps
explicit MOVEQ instructions while suppressing MOVE.L to MOVEQ rewrites.
The library's C objects and final link are outside this comparison.
The ten-project generic totals assume checkouts without submodules.
Recursing into the initialized erique submodule adds two jointly accepted
inputs. filter_f0_data.s matches. Standalone resid-68k.s differs from
offset 2001 when the generic profile omits __VASM and the surrounding
library's OPT directives.

The separate reSID Makefile builds two programs for the 68020. Stage
devices/timer_lib.i from DevPac as libraries/timer_lib.i under EXTRA
for the historical include spelling. The probe also checks resid-68k.s
in isolation with __VASM=1, branch relaxation and speed optimizations.

```sh
python "$probe" resid "$AS" "$PLAYSID" "$OUT/resid" --reference "$VASM" \
  --ndk "$DEVPAC/Include" --extra-include "$EXTRA" --resid-ld "$LD"
python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
  "$OUT/resid" "$OUT/resid/cmp.json" --project reference
```

All three objects match. GNU ld --unique -s produces byte-identical
testAudio (79896 bytes, 58 relocations) and testCycles (58412 bytes,
50 relocations) against vasm -Fhunkexe -kick1hunks -nosym. These are
file comparisons only. Neither hardware test was run.

### HippoPlayer

The checkout in the table needs the author's
[PlaySID fork](https://github.com/koobo/playsid.library/tree/47a913b95000235169382bb0d1338857233df6ec)
for OM_TRINITY. Use DevPac revision 979237caa1a6adf78a4a62df80012503b04a38c9
and the misc directory from [UADE 3.05](https://zakalwe.fi/uade/download.html).
The SDK below is a new directory outside the projects. On a case-sensitive
filesystem match the include spelling used by the source.

```sh
mkdir -p "$SDK"/{playsid.library,libraries,misc}
cp "$PLAYSID"/*.i "$SDK/playsid.library/"
cp "$DEVPAC/Include/devices/timer_lib.i" "$SDK/libraries/"
cp "$UADE/amigasrc/score/misc/DeliPlayer.i" "$SDK/misc/deliplayer.i"
cp "$UADE/amigasrc/score/misc/EaglePlayer.i" "$SDK/misc/eagleplayer.i"
for project in hippo hippo-compat; do
  python "$probe" "$project" "$AS" "$HIPPO" "$OUT/$project" \
    --reference "$VASM" --ndk "$NDK" --extra-include "$DEVPAC/Include" \
    --extra-include "$SDK"
done
python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
  "$OUT/hippo-compat" "$OUT/hippo-compat/cmp.json" --project reference
```

Both profiles select the CLI and xxhash32 code via __VASM=1 in GAS.
They build release, debug and serial debug as Hunk objects. The Makefile
uses executables, so this only tests the assembly stage. With unchanged
inputs vasm 2.0f rejects five IF expressions containing <>. The separate
hippo-compat profile writes a private reference copy with != in exactly
those expressions. GAS uses the original puu016.s throughout. Check
summary.json for the unmodified run, where no joint comparisons exist.
All three adjusted comparisons match, including relocation offsets.
The same results hold at the earlier revision 7642141207cfe592bc362b074c61dffe4ac469ea
with the erique PlaySID headers from 76445fbbe2780f1d7d69c55727697ef565af635b.

### Symphonie and Haujobb

Use the pinned checkouts in the table above. HippoPlayer supplies extra
library headers for Symphonie. Set OBJCOPY to the Amiga toolchain's objcopy.

```sh
python "$probe" symphonie "$AS" "$SYMPHONIE" "$OUT/symphonie" \
  --reference "$VASM" --ndk "$NDK" --extra-include "$HIPPO/Include"
python "$probe" haujobb-c2p "$AS" "$HAUJOBB" "$OUT/haujobb-c2p" \
  --reference "$VASM" --ndk "$NDK"
python "$probe" haujobb "$AS" "$HAUJOBB" "$OUT/haujobb" \
  --reference "$VASM" --ndk "$NDK" --objdump "$OBJDUMP" --objcopy "$OBJCOPY"
for project in symphonie haujobb-c2p haujobb; do
  python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
    "$OUT/$project" "$OUT/$project/cmp.json" --project reference
done
```

Symphonie exercises forward equates, two variable address fields in one
MOVE, aligned branches and cross-section references. The 135,592 bytes
of Hunkstart match with the speed and PhxAss branch options. Speed
optimizations can change condition codes. Native PhxAss is a separate
profile with different instruction choices.

The Haujobb staging step copies wos into the output directory. It reads
25 literal rules from sub/makefile and assembles with optimization off.
A second source file defines a symbol just after each payload to measure
its length before Hunk padding. All 25 payloads at origin zero match
vasm -Fbin. Both assemblers then use the checked GAS binaries in
wickedlink.s, wickedquicklink.s and the WTEST build of wos_v1.63.s.
The wrappers use the 68881 instruction set for the 68882 target.
These checks cover assembly and embedded bytes. Running the programs
on a real Amiga remains open.

### Native startup profile

The pinned itslauri README identifies test8bpl.s and testham.s.
Run each with the native default and OPT !. The runner requests
NOEXE for the object comparison and runs the same command without
NOEXE to obtain the native load file in the case directory.

```sh
python "$probe" startup "$AS" "$ITSLAURI" "$OUT/native-startup" \
  --reference "$PHXASS" --volamos "$VOLAMOS"
python gas/testsuite/gas/m68k/amiga-mot-compare.py "$OBJDUMP" \
  "$OUT/native-startup" "$OUT/native-startup/cmp.json" \
  --project reference --startup-ld "$LD"
```

These four cases reuse two of the generic 68040 inputs. The native
profile uses the sources' MACHINE 68020 directive. The comparison
does not launch the resulting graphics or audio demos.

### IRA base register round trips

AmigaPorts/ira at bb7c11384a32c409341fdb0d16d715b7959a0290 emits
BASEREG with a label and signed offset. For each N in 6, -4, 128, -128,
0, 32767 and -32759, write the following big-endian words to input,
with D equal to (8 - N) modulo 65536.

    202c D 4e75 4e71 0000 0001 0000 0002 0000 0003

    ira -binary -basereg=4,8,N input generated.asm
    as-new --amiga-mot --amiga-org-stream --amiga-no-opt -m68000 -l -o test.o generated.asm
    m68k-amigaos-objcopy -O binary test.o output
    cmp input output

All seven 20-byte files round-tripped. The smoke suite also checks
two simultaneous base registers, indexed access, and ENDB. The signed
offset cases use vasm as the syntax reference. PhxAss 4.40 rejected
the forward label with an offset in the test fixture.

### Planartunnel

Use Ozzyboshi/Planartunnel at 89436d42351208aad91e3db1441316011291851d
with AProcessing initialized at b1326d6a4cbcd7d68e6e75ce741cb6c521b62092.

    python amiga-mot-projects.py planartunnel AS CHECKOUT OUT --reference VASM --ndk INCLUDE --project-ld LD

The two 68000 tunnel.s builds use 64 scanlines and a separate bitplane
section, or 38 scanlines and COLORDEBUG. Both match on object contents,
174 relocations each and decoded load images. The single-instrument
programs chordbase, bassone and exp-pi also match, including the full
8788, 7048 and 18712 executable bytes respectively. The Makefiles specify
Devpac syntax, escape processing and Kickstart 1.x hunks. In particular
vasm expands the DEBUG macro in Devpac mode. Its generic mode treats the
name as a directive. Compression and disk packaging are outside this test.

### Numeric branch targets

SirL0LL0/amiga-m68k-decomp at 16949247754de13f20f20bd87e8688fb560b7f96
contains 178 generated functions. Run the sample profile on the checkout
with --sample-cpu 68000 --opt-speed and --reference VASM. All 178 objects
match vasm 2.0f. Previously 44 differed in contents. CALL_009074.s
contains DBRA D0,$8 at offset 18. The target is a section offset and the
word at offset 20 is -12. The test compares assembler outputs, without
assuming the generated source matches any original binary. The numeric
target rule applies outside the two explicit ORG modes.

### Timer arithmetic and register names

Thaolia/KickSlopStart at d4411dc420a5ceb2e960bed6bb916555b226a5bc
uses // for the remainder in src/exec/timer.s and srp for a variable
in tests/clipreg.s. Both objects match in the 68000 sample profile with
--opt-speed. PMOVE and MOVEC still recognize SRP as a control register.
Of 195 sample inputs, 127 objects match all comparisons and 67 are
rejected by both assemblers. The remaining src/rom/start.s uses ORG.
Run it separately with --amiga-mot --amiga-org-stream --amiga-opt-speed
-m68000 -l and extract with objcopy -O binary. This matches the 324
bytes from vasm -m68000 -Fbin. Packaging each with src/rom/mkrom.py
--size 256 yields identical 262144-byte hello images with checksum
0x3B34AC90. No boot or full VOBJ ROM build is implied.

The tests cover a forward sum of three EQU values in hamdpf_test,
a forward zero in irender_probe, a branch to pixset+4 in layers_probe,
and a length containing a DBRA in allocsnoop. The smoke suite also
tests GAS expanding a distant DBRA, which vasm rejects.

In Ozzyboshi/rc at 3038d29c1f29c0a7033b7b8d5ec37fdf1fbf5170,
rc_ocs/src/inputroutines/parallelport.s differs with --opt-speed.
GAS retains ANDI.B #$FF,_ciabddra. Replacing it with TST.B as vasm
does would remove a write to a CIA register.

### Assemble 68xxx

Use dverite/assemble-amiga at 8870160bd3a5bab6d516cbf8521ec200b695f59e.

    python amiga-mot-assemble.py AS LD OBJDUMP CHECKOUT OUT --volamos VOLAMOS

The runner builds all twelve makefile inputs unmodified, compares export
names against obj/ and links each set separately with the fork's GNU ld.
The script groups TEXT and CODE in input order for branch reachability.
The GAS image is 148308 bytes and the historical objects link to 148828
bytes. This is an export and link check, not byte identity. The current
assembler warns about OPT OW- and W- and two unsigned MOVEQ operands.

VolamOS 0.27 cannot open input.device. Both links then fail at DoIO.
The optional runtime check builds one extra copy of amigfile.s in OUT,
replacing the calls to InitHandler and RemHandler with NOPs. It uses the
resulting assembler to build a six-line program, checks its eight bytes
including two ASCIIZ strings, and runs it for exit code 42. It does not
exercise the handlers. Keep the input tree and historical objects intact.

For standalone comparisons, vasm treats a Ctrl-Z in an evone68k.s
comment as EOF. Replacing that byte by a space in the reference input
alone matched all 4688 bytes and 19 relocations. The regular sample
profile retains the original mismatch.

## TDW Intro 1

    python amiga-mot-projects.py tdw AS CHECKOUT OUT --reference VASM --project-ld LD

SkiltonUSA/Amiga-Demo-Groups-Archival-Code at b021d5c6 has two
TDW1-vasm.asm sources under tdw-intro-1. Build each from its own
Source directory for 68000 with case folding, optimisation disabled
and Kickstart 1 hunks. Both object comparisons matched.

With --project-ld, check the stripped GNU ld and vasm outputs separately
against Programs in each edition. Each single code hunk contains 108316
bytes and 196 relocations. Follow rebuild.py to sort the offsets, append
one longword of BSS and set the Chip flag for the two Chip variants.
Both builds reproduced all 109168 bytes of Recovery TDWINTRO1,
Recovery TDWINTRO1-Chip and Western-Australia TDWINTRO1 after packaging.
This check covers the programs only. It does not generate or boot disks.

## VolamOS cross-hunk data

    AS --amiga-mot -m68000 -o rr.o fixtures/relreloc32.s
    LD -amiga-pcrel32-reloc --unique -s -o rr rr.o
    cmp rr fixtures/relreloc32
    volamos rr

At sidick/volamos d7688fac the result matches the 176-byte vlink
fixture and returns zero on VolamOS 0.27. The target is at offset 4
in another data hunk. LoadSeg subtracts the address of the field at
offset 8, so the load file retains 4 as the addend. The compact
HUNK_RELRELOC32 format only represents patch offsets through 65535.
LoadSeg supports that record since dos.library V39, so the linker only
writes it with -amiga-pcrel32-reloc.

## VolamOS resident libraries

    python amiga-mot-projects.py volamos-libs AS CHECKOUT OUT --reference PHXASS --volamos VOLAMOS --project-ld LD

At sidick/volamos d7688fac, assemble fixtures/testlib_noauto.s with
VARIANT set to 0 through 3. Compare GAS --amiga-phxass=default against
native PhxAss under VolamOS. All four object contents match. With
--project-ld the two sets of linked images also match the four archived
libraries after decoding the load files. This test does not install
or expunge libraries.

The keep variant branches to the following instruction. PhxAss retains
the explicitly short BRA and widens it to 6000 0002. A two-byte branch
would have a zero displacement, which signals a word extension. Check
this separately from vasm and from unsized branches under OPT !.

## ShapeShifter

At lainejones/ShapeShifter f0a208eb, generate Strings.asm in an empty
directory outside the checkout. SDK is the toolchain include directory
containing cybergraphx/cybergraphics.i. NDK is ndk-include.

    python -I CHECKOUT/tools/catcomp.py code CHECKOUT/src/Catalogs/ShapeShifter.cd GENERATED/Strings.asm
    python amiga-mot-projects.py shapeshifter AS CHECKOUT OUT --reference VASM --ndk NDK --extra-include SDK --extra-include GENERATED
    python amiga-mot-projects.py shapeshifter-compat AS CHECKOUT OUT2 --reference VASM --ndk NDK --extra-include SDK --extra-include GENERATED

Use build.sh's 24 modules plus startup, MacEmulGUI and Strings. Put src
first to keep the SDK's unrelated macros.i from hiding the local file.
Disable optimisation for MacEmulSERD and MacEmulVideo. The other modules
use --amiga-opt-speed. Preserve the order of -phxass and -noesc for the
literal backslash in MacEmulSlot. Both probes mirror asm.sh's conversion
of C hexadecimal constants in a private copy of cybergraphics.i.

The unmodified sources matched in 23 of 27 cases. GAS rejected four
missing closing parentheses in the SDK header used by MacEmulPrefs,
MacEmulSetup and MacEmulVideo. Both tools rejected MacEmul for different
reasons. GAS diagnosed escaped quotes with escapes disabled. Vasm 2.0f
rejected the unmasked complement of SF_SAR in a word instruction.

The compatibility probe closes those four expressions, spells the eight
character codes numerically and limits the complemented mask to 16 bits
in OUT2. All 27 object comparisons matched including section bytes,
exported symbols and relocations. This covers the assembly modules only.
The C modules, final link and Macintosh emulation remain untested here.

## Sakura-IT programming examples

    python amiga-mot-projects.py sakura AS CHECKOUT OUT --reference VASM --ndk NDK --project-ld LD

Sakura-IT/Amiga-programming-examples at 4529f339 has 16 assembly inputs
under ASM. Use 68020 for Show320x256x8SimpleRaw and 68000 for the rest.
GAS sees unmodified sources, including two with 44-byte editor headers.
Map includes: to the NDK and ram: to private copies of the supplied RAW
assets, with the spelling and subdirectory expected by each example.
For vasm only, strip the two editor headers and remove ram: from the
five RAWImageView inputs so -I finds the same assets.

All 16 objects and decoded load images matched. Both executables in
OUT/68000/HelloWorld/helloworld.s printed Hello World! and returned
zero under VolamOS 0.27. Display, blitter and input hardware behavior
was not tested.

## Desire FM

    python amiga-mot-projects.py desire-fm AS CHECKOUT OUT --reference VASM --project-ld LD

At grahambates/desire-fm 62e95d8c, use the Makefile's Hunk input order,
68000 and DEBUG=0. Use the supplied data, without regenerating the
assets. All 13 objects matched on sections, contents, exports and
relocations. With --project-ld, link each set using the same GNU ld
without --unique so inter-module word displacements can resolve. Both
194216-byte programs produced the same six decoded hunks. The files
differ in encoding. The test does not check vlink, disk creation or
the display.

The memory macros repeatedly add forward sizes to _CHIP. The font
uses D1 through D4 for RS offsets, and logo.asm branches back across
EQUR declarations. The smoke tests isolate all three cases.

## Stage-Swaptro

    python amiga-mot-projects.py swaptro AS CHECKOUT OUT --reference VASM --project-ld LD

Ozzyboshi/Stage-Swaptro c63cd1b6 uses two builds of dec/6.s. The
standard version disables optimization and the Kickstart 1.3 version
uses Devpac mode with case folding. Both object comparisons match.
For each variant, check the stripped GNU ld and direct vasm programs
independently against the archived program.

The standard load image matches dec/6. The archived vlink output
dec/6_ks13 puts the second code hunk ahead of BSS and stores only
81284 of its allocated 81920 bytes. The check verifies that layout,
restores 636 zero bytes, reorders the hunks and remaps all relocation
targets. Both images match after those adjustments. No patches are
applied and the test does not check playback or boot a disk.

The separate speed-mode sample dec/code_from_48000.asm matches vasm
with a zero immediate OR rewritten to TST on indexed memory. This is
not the command used to reproduce the archived programs.

## Amiga Monitor

    python amiga-mot-projects.py mon-compat AS CHECKOUT OUT --reference VASM --ndk NDK --project-ld LD

The Makefile in vjouppi/mon at 83206e79 targets A68k and Blink.
Use its OBJS order, including stringstuff and script after mon_misc.
The separate patchtrace program consists of a single object.

The ordinary sample probe matched 19 unmodified sources. At line 903
of mon_main.asm, a quoted help string ending in a comma is followed
immediately by TAB. GAS rejects this. Vasm warns and drops the remaining
fields. The compatibility probe adds one separator after the closing
quote in OUT for both tools. This preserves the literal comma and the
two tabs in the archived help text.

All 20 object comparisons match. GNU ld -s produced identical files
from both sets of objects, 28016 bytes for mon and 116 for patchtrace.
The latter matches the archived program exactly. The archived monitor
is 28024 bytes and uses other encodings, including CMPI.B in place of
CMP.B with an immediate. This test does not claim A68k binary identity.

## CP/M-68K boot loader and disk utilities

Use `cpm-flat` with [juollila/cpm68k-amiga](https://github.com/juollila/cpm68k-amiga/tree/e68dfbd4f200528237a777c2fa64e95f41c9da5e)
and supply `--reference`, `--objdump` and `--objcopy`. This profile
runs the 68000 utilities and loader and the 68020 BIOS through GAS
with `--amiga-org-stream --amiga-opt-speed` and through vasm in binary
mode. All five flat outputs matched. The profile stages the CP/M
system in a 24 KiB slot, appends the 9,922-byte BIOS and checks the
35,840-byte loader image including sector padding. It calculates
the boot checksum independently and compares the first 25,600 bytes
and the three utility binaries against the archived ADF. The disk
contains a different BIOS. This test does not check booting or a
complete ADF rebuild.

## WHDLoad utilities

The `wtools` profile exercises all 13 assembly targets of the default
[wepl/wtools Makefile](https://github.com/wepl/wtools/blob/f63b2190d965bfbf667087bbf4cfee42cb7ee02e/Makefile).
Supply the NDK with `--ndk`, vasm with `--reference` and the Amiga GNU
linker with `--project-ld`. Pass `--extra-include` twice, first for
[wepl/winstalls include](https://github.com/wepl/winstalls/tree/e94516aff19350f2100530118da307141c286d95/include)
and then for [the WHD LVO files](https://github.com/stronkie/empty-amiga-game/tree/ec9a3e40bb0fc47b9312a21026641673684b8708/ndk/whd_lvo).
Each output directory gets the same generated `.date` value
`(01.01.2026)`. Both assemblers explicitly target the 68000 because
the choice of CPU affects whether register pairs use MOVEM.

All 13 object comparisons and load images matched. Nine stripped
executables matched byte for byte. AllocMemReverse, bin2pic, DIC and
ITD use different relocation record encodings. The profile excludes
C programs and the separate amos2exe.asm source, which uses BASM
directives including PURE and DOSCMD outside the default build.

## Mental Hangover fixed addresses

Run `mental-flat` on [sboulais/MentalHangover-Scoopex-Amiga](https://github.com/sboulais/MentalHangover-Scoopex-Amiga/tree/23f8c55446dac13fc96dec6132e431ecf99f9984)
with `--reference`, `--objdump` and `--objcopy`. The profile stages
src, include and data in a fresh output directory. It assembles main
before the loader so INCBIN sees the newly generated 31,076 bytes.
The boot block, main, loader and nine demo parts all matched
`vasmm68k_mot -Fbin -devpac -m68000`. The boot block and loader
including main also matched the first 32,130 bytes of the archived
ADF. There is no disk-wide comparison in this test.

Several parts use absolute equates above $7fff as PC targets. For
example, a reference to $106d8 from near $9000 fits in a signed
word once the runtime PC is subtracted. A range check on the target
address alone would reject valid 68000 code.

## Scene World Magazine

Run `swo` on [sixofdloc/SWOAmigaMagsys](https://github.com/sixofdloc/SWOAmigaMagsys/tree/b0e43f1d827831fb21492f23afdb21748a9deabb)
with `--ndk`, `--reference` and `--project-ld`. The checkout omits
its system includes. Pass `--extra-include` twice in this order.

1. [appblue/amiga-demo-framework tools/p61con/asm](https://github.com/appblue/amiga-demo-framework/tree/a3e19a2ebf5b155c1d4c6939a8d087feb886c8a4/tools/p61con/asm)
   provides exec, graphics and DOS library includes with call macros.
2. [erique/playsid.library](https://github.com/erique/playsid.library/tree/76445fbbe2780f1d7d69c55727697ef565af635b)
   provides playsidbase.i and playsid_lib.i.

Both assemblers use the same five headers staged under the output
directory. The Makefile uses vasm's PhxAss mode. All three sections
and 333 relocations matched. The reference executable matched the
439,304-byte archived magsys file exactly. GNU ld produced a
439,992-byte file with the same load image. The menus exercise a
forward zero equate in CMP.L against memory. Keeping the immediate
instead of selecting TST.L also pushes a nearby branch out of byte range.

## C0MAN boot block and fixed-origin payload

Use `c0man-flat` on [TFHFony/c0man-Amiga](https://github.com/TFHFony/c0man-Amiga/tree/6defa5ff283bcff9d726746ef4a26eb4150d3d48)
with `--reference`, `--objdump` and `--objcopy`. The position-independent
boot code and the main module at $8000 matched vasm at 1,024 and
8,296 bytes respectively. After applying the same boot checksum
calculation as the CP/M test, both matched the stored binaries and
the corresponding regions of the 901,120-byte ADF. The test also
checks that the rest of the disk contains only zeros.

## Visitor AGA and Vecto

The `visitor` profile assembles the 17 src files in
[Visitor AGA](https://github.com/MartinTheGuitarMan/visitor-aga/tree/b8cd49e34b731e693a5705cf508ebebfd8c45d84)
for the 68020. Use `--reference` and `--project-ld`. All object
comparisons and load images matched. The flasher, solid red and
machine takeover executables also matched byte for byte.

For [Vecto](https://github.com/johansmolinski/vecto/tree/e48eace5a8f5ec7014feebc1289bf5de46d81a45)
run `vecto` with `--ndk`, `--reference` (host vasm), `--project-ld`
and `--volamos`. Here VolamOS runs only the parser test, with the
local test/unit directory mounted as UNIT. The profile compares
the complete stdout of each .vt fixture to its .expected file.
parse.vt matched all 3,245 bytes on the emulated 68000.

The 13 objects matched, including the parser's two constant loads
expanded into MOVEQ and ADD. Linking each assembler's objects with
GNU ld produced identical stripped library, program and test files
of 8,468, 23,964 and 8,788 bytes. This checks GNU ld on both sets of
inputs. It does not compare against the project's vlink output.

## I2C, CompactFlash and tracker players

All three profiles accept `--reference` and `--project-ld`. Supply
`--ndk` for i2clib and loop-players. The load checks compare hunk
contents and relocations without operating hardware or playing audio.

* `i2clib` uses [Sakura-IT/i2clib](https://github.com/Sakura-IT/i2clib/tree/014011272cac41ecf11dc800d083106405e1db88).
  The bcu, card and disk variants have complete sources. For par,
  par2, par3 and ser through ser4 the profile generates a wrapper
  that includes the hardware header before i2c.library.s, as the
  original source describes for A68k. All ten 68000 objects and load
  images matched.
* `cfd` uses [pulchart/cfd](https://github.com/pulchart/cfd/tree/688ef7e00c8ee13f50554a480e9a69d40cf4ccf8)
  with its pinned [extern/ptable](https://github.com/pulchart/amigaos-ptable/tree/00a176171a1dce99bcb024a4a1cf877aeda33fe3)
  submodule. It tests the small and DEBUG builds of compactflash.device
  for 68000 and 68020, plus both 68000 builds of compactflash.automount.
  All six objects and load images matched using the checked-in version
  headers.
* `loop-players` uses [erique/the_loop_test](https://github.com/erique/the_loop_test/tree/f3d252fd594e683bfe1288396fd9422980a20230).
  The HippoPlayer harness defines __VASM for GAS to omit the standalone
  player entry and its external test module. HippoPlayer, LightSpeedPlayer
  and ProTracker 2.3F matched as objects. Their vasm executables matched
  the archived files exactly, and the GNU-linked load images matched
  those archives.

## Advent of Code 2023 and spaced asterisks

`aoc23` covers all eight days of [ap29600/aoc23](https://github.com/ap29600/aoc23/tree/cc3891075e567e029a1bf399b4f7e439b5367c56)
with `--reference` and optional `--project-ld`. GAS uses
--amiga-opt-speed --amiga-spaces --amiga-esc against vasm -spaces -esc.
All eight 68000 objects and load images matched. The programs were
not run.

The sources write `dcb.b 400 * KiB`, so an asterisk between spaces
must multiply. Probes of the reference assemblers showed that this
depends on the mode. For `dc.w 7 * k`

* vasm -spaces multiplies, and rejects `EQU $000F * 4 bit mask` from
  the NDK header hardware/dmabits.i.
* Native PhxAss 4.40 and vasm -phxass, with or without -spaces, start
  a comment at the asterisk and emit 7.

GAS follows each reference by mode. Outside the PhxAss modes it also
accepts the NDK comment, because two consecutive words cannot be an
operand. The AHI drivers depend on the PhxAss rule. For example
`EQU AHIDB_UserBase+0 * Boolean` ends with a one-word comment.
