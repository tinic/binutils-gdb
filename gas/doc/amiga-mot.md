# Amiga Motorola syntax in m68k GAS

**Experimental.** The goal is full, tested Devpac and PhxAss source
compatibility for Amiga development. Preserve the existing GNU and MRI
interfaces. Allow programmers to assemble original sources, including
NDK headers and macro packages, without rewriting files. The first
switch is `--amiga-mot`. It currently enables MRI plus a small, explicitly
selected set of extensions. It is not a finished assembler dialect.

Use `--amiga-include-once` for projects built with vasm's
`-ignore-mult-inc`. GAS remembers each successfully resolved INCLUDE
path and skips later includes of that file. Missing files still produce
diagnostics. Repeated INCBIN directives always emit their data.

## GenAm

`--amiga-mot --amiga-genam` selects Devpac defaults with the encoding
choices observed in GenAm 2.14. These include immediate forms of ADD,
SUB, AND and OR to data registers, the register order of EXG An,Am,
integer .S byte suffixes and zero padding at the end of code. Use OPT C-
for the native -C switch. The AMOS probe in amiga-mot-samples.md compares
seven outputs with the native assembler.

OPT P+ rejects remaining absolute relocations. Local PC-relative
references, absolute numbers and resolved label differences remain legal.
OPT P- permits relocations again. The option applies at the source line
that creates the reference, including when relaxation delays encoding.

In Amiga Motorola mode, `iif 1>0 moveq #3,d2` assembles the instruction
on the same line when the absolute condition is nonzero. Separate the
condition and statement with whitespace. No ENDC is required.

## Asm-One sources

For names such as `Makros:-Base_Makros.s`, pass
`--amiga-mot --amiga-assign=Makros=/path/to/Makros`. Assign names
ignore case and the last mapping wins. INCLUDE, INCBIN and INCDIR use
these mappings. For a current-volume path such as `:ships.s`, GAS
searches for `ships.s` in the working directory and include directories.
Use `-I` to supply files from other disks. Other unmapped paths still
follow the normal search order. A relative INCDIR also adds a fallback
relative to the file containing the directive. Earlier -I entries and the
working-directory interpretation of that INCDIR take precedence.
For INCLUDE and INCBIN the original filename takes precedence. If it
cannot be opened, the assembler retries non-ASCII names by converting
Latin-1 to UTF-8. At the beginning of a seekable source or INCLUDE
file GAS skips a UTF-8 byte order mark. INCBIN preserves those bytes.
The assembler does not run editor commands such as
AUTO J/WB.

Unresolved local references in Hunk objects use the enclosing global
label, a space and the local spelling. For example, a reference to
`.loop` under `start` becomes `start .loop`. Matching this spelling does
not resolve a missing definition.

Backticks can delimit byte strings, messages and file names. In MOVEM,
`d0-7/a0-6` means `d0-d7/a0-a6`. Immediate expressions accept square
brackets for grouping. Memory-indirect addressing retains its usual
68020 syntax.

QREPT and ENDQR copy the bytes of a fixed block, including nested
blocks. A zero count skips the body. A positive count evaluates the
body once, including any SET directives. This implementation rejects
relocations, variable layouts and alignment fragments, including those
inserted by automatic alignment. A colonless label on ENDM is ignored
with a warning. Use a separate line to preserve the definition.
See the [demo archive probes](amiga-mot-samples.md#hagen-demo-archive).

## Devpac options

Use `--amiga-mot --amiga-devpac` for automatic word alignment,
zero-filled CNOP and initially disabled optimizations. Source `OPT O+`
enables quick instructions and short addresses. `OPT O3-` disables
absolute shortening. `OPT A+` and `OPT A-` control local PC-relative
rewrites separately. `OPT ALL+` and `OPT ALL-` mean the same as `A+` and
`A-`, as in vasm, and do not switch the other optimizations. Forward
operands retain the settings at the instruction. The Devpac letters E, I,
M, T, U, W, X and Y are accepted with a warning that they have no effect,
and S, which only affects the listing, is accepted silently.
On 68020 and later, a forward Devpac MOVE or LEA offset can grow from a
signed word to a full extension with a long displacement. With `-l`,
unresolved references still get a word relocation. Explicit sizes stay
fixed. Both the alignment and the offset of CNOP use zero fill in this
mode.
See the [A500 and A1200 comparisons](amiga-mot-samples.md#a500-and-a1200-sources).
This profile models selected vasm -devpac behavior. For direct comparisons
with native GenAm 2.14 see the [header tests](amiga-mot-samples.md#devpac-header-consumers-and-native-genam).
Other native Devpac versions remain unverified.

Amiga integer comparisons, division, remainder and arithmetic right
shifts interpret the sign bit of a 32-bit operand. Parenthesize the
left-hand symbol in `(later)%3` to avoid a vasm identifier ambiguity.

## Fixed-origin binary comparisons

[The NanoMig runner](../testsuite/gas/m68k/amiga-mot-nanomig.py)
compared 1,766 flat program images across 36 integration directories.
All 35,821,766 bytes matched vasm 2.0f -Fbin. The assembly tests do not
run the hardware simulation. See [the recipe](amiga-mot-samples.md#nanomig).

With --amiga-mot --amiga-org, set the address of the code with an
absolute ORG.
A six-byte absolute JMP to the same address can precede the first ORG.
When present, __amiga_org_prefix_end marks the end of that entry jump.
Prepend those six bytes to the extracted payload and omit the intervening
gap. Other code before the first ORG starts at address zero. In a fixed
image n(PC)
uses the numeric target address for an unsized displacement. A 68000
requires a signed word displacement. The 68020 can use a long form.
Each origin must fit 24 bits. GAS orders disjoint blocks by address and
diagnoses overlaps. It still emits a Hunk object. The half-open interval
from __amiga_org_start to __amiga_org_end excludes leading space and
final Hunk alignment. Use this code at base zero. PC-relative rewrites
of numeric addresses assume the fixed layout. The runner only extracts
a single CODE hunk with no external dependencies. Ordinary MRI syntax
and the separate BSS reservation convention retain their defaults.

For a file that explicitly starts each payload at zero within one named
code section, use --amiga-mot --amiga-no-opt --amiga-org-stream. Each
ORG 0 resets label values, alignment and PC displacements. Bytes remain
in source order. Extract the section up to __amiga_org_end to exclude
final Hunk padding. This mode is limited to self-contained zero-based
blocks. It rejects nonzero origins and unresolved references in a block.
The [F/A-18 flat check](amiga-mot-samples.md#fa-18-interceptor) matched
all 331,232 bytes of the original executable.

With `--amiga-mot --amiga-devpac --amiga-org-stream`, a relocatable
loader can precede the first ORG. Each block can specify a 24-bit
address. The assembler appends its bytes directly and uses the specified
address for symbols, PC-relative references and alignment within the
block. Keep labels for the loader's relocated payload pointers before
ORG. The containing Hunk retains its physical padding. This combination
omits the extraction marker. The stream must stay in one code section.

For a loader with optimized instructions use `--amiga-mot
--amiga-opt-speed --amiga-org-stream`. This combination also omits
the extraction marker. Branches between blocks are sized for the
addresses given by ORG. Absolute references to undefined symbols may
still require a linker. Inspect the object before extracting raw bytes.

In a stream, `RORG offset[,fill]` pads to a minimum byte offset from
the current block's start. The optional fill byte defaults to zero.
Reaching or passing the offset leaves the output unchanged. In a
sorted image the offset is relative to the current ORG address.
The optimized stream can use MOVEA.W for low addresses and PC-relative
addressing for nearby literals. An explicit absolute long suffix
preserves the long operand.

## Current differential results

The counts below supersede the earlier development notes. Each match
checks ordered sections, export names and values, relocation targets
and offsets, and section contents. Reference acceptance is the number
that produced a Hunk object under the tested vasm 2.0f options, except for the
native PhxAss rows, the Ambermoon 1.9 row and Planet Rocklobster (bundled vasm 1.6a).

| Corpus | Probes | Reference accepted | GAS accepted | All six checks |
|---|---:|---:|---:|---:|
| Breathless | 32 | 32 | 32 | 32 |
| DevPac header wrappers (-devpac) | 287 | 274 | 274 | 274 |
| ADoom (vasm sweep) | 23 | 19 | 19 | 19 |
| AHI (native PhxAss 4.40, staged headers) | 8 | 8 | 8 | 8 |
| ADoom (native PhxAss 4.40 smakefile rules) | 17 | 15 | 17 | 15 |
| ADoom (PhxAss with three explicit imports) | 17 | 17 | 17 | 17 |
| DoomAttack | 38 | 38 | 38 | 38 |
| Ten generic project checkouts | 70 | 49 | 49 | 48 |
| Same checkouts with --opt-speed | 70 | 49 | 49 | 49 |
| Luett Makefile inputs | 10 | 8 | 10 | 8 |
| xSysInfo m68k inputs | 2 | 2 | 2 | 2 |
| identify with FlexCat and MMU includes | 25 | 25 | 25 | 25 |
| itslauri startup (native PhxAss 4.40, two modes) | 4 | 4 | 4 | 4 |
| itslauri startup probes (68040, --opt-speed) | 4 | 4 | 4 | 4 |
| fat95 Makefile (four handler configurations, seven tools) | 11 | 11 | 11 | 11 |
| fat95 subset (--opt-speed) | 9 | 8 | 8 | 8 |
| JST with WHDLoad includes | 6 | 6 | 6 | 6 |
| LDOS demos with branch relaxation | 2 | 2 | 2 | 2 |
| Alpine examples with staged assets | 59 | 59 | 59 | 59 |
| Blocky Skies with staged assets, two loaders | 52 | 52 | 52 | 52 |
| Alien Breed 3D II hires.s CPU and build variants | 9 | 9 | 9 | 9 |
| Ambermoon with bundled vasm 1.9 | 3 | 3 | 3 | 3 |
| Ambermoon with vasm 2.0f | 3 | 3 | 3 | 3 |
| UADE amigasrc with staged SDK | 186 | 163 | 165 | 163 |
| Storm C output, seven reference copies normalized | 32 | 32 | 32 | 32 |
| F/A-18 Interceptor original, HUNKEXE object | 1 | 1 | 1 | 1 |
| Boing with DevPac headers | 1 | 1 | 1 | 1 |
| Amiga Assembler on Two Disks, original | 216 | 79 | 79 | 79 |
| Same lessons with path and operand corrections | 216 | 172 | 173 | 172 |
| ProTracker 4.1, comparison copy with rewritten vasm assertions | 1 | 1 | 1 | 1 |
| Alien Breed 3D I P96/RTG main source | 1 | 1 | 1 | 1 |
| Starbraze 2 full disk builds, checked against published hashes | 82 | 82 | 82 | 82 |
| Alien Breed 3D I main source | 1 | 1 | 1 | 1 |
| Code198x Amiga assembly including snippets | 638 | 611 | 617 | 606 |
| amiga_tom standalone object sources | 291 | 203 | 210 | 202 |
| amiga_tom fixed-address images | 17 | 17 | 17 | 17 |
| All Amiga Code standalone assembler sources | 232 | 167 | 175 | 166 |
| NTC packed Amiga builds, with and without logging | 32 | 32 | 32 | 32 |
| MintVID bundled Kalms C2P and test data | 35 | 35 | 35 | 35 |
| Coppi chapter Makefile inputs | 188 | 188 | 188 | 188 |
| Coppi additional sources | 145 | 145 | 145 | 145 |
| Amiga Assembly paired book binaries | 282 | 282 | 282 | 282 |
| vAmigaTS standalone sources and fragments | 3130 | 2973 | 2974 | 2973 |
| MediaPoint with DevPac headers | 187 | 147 | 157 | 147 |
| Alkis library and tester, debug and release | 4 | 4 | 4 | 4 |
| AmigaAudioMixer object rules | 45 | 45 | 45 | 45 |
| agaos (native PhxAss 4.40) | 40 | 38 | 38 | 38 |
| Parcade DevPac wrapper | 1 | 1 | 1 | 1 |
| Symphonie (68020, -phxass) | 1 | 1 | 1 | 1 |
| SonnetAmiga 68k Makefile inputs | 7 | 7 | 7 | 7 |
| DiagROMV2 with generated globalvars.i | 19 | 19 | 19 | 19 |
| winstalls file probes (warnings allowed) | 86 | 67 | 67 | 67 |
| amiga-stuff inflate.asm (five binary switches) | 32 | 32 | 32 | 32 |
| reSID core and 68020 test programs | 3 | 3 | 3 | 3 |
| Adebug (original sources) | 3 | 1 | 3 | 1 |
| Adebug (six CCR suffixes adjusted for vasm only) | 3 | 3 | 3 | 3 |
| HRTmon (warnings allowed, object mode) | 3 | 3 | 3 | 3 |
| ReSource (warnings allowed, object mode) | 1 | 1 | 1 | 1 |
| Planet Rocklobster demo objects | 23 | 23 | 23 | 23 |
| T7D framework assembly rules | 12 | 12 | 12 | 12 |
| T7D simple and examples paths | 39 | 39 | 39 | 39 |
| T7D demos and scroller with generated assets | 27 | 27 | 27 | 27 |
| PlaySID library with reSID (erique and koobo) | 2 | 2 | 2 | 2 |
| Haujobb chunky-to-planar routines | 25 | 25 | 25 | 25 |
| Haujobb wrappers and WTEST | 3 | 3 | 3 | 3 |
| HippoPlayer, unchanged inputs | 3 | 0 | 3 | 0 |
| HippoPlayer, five reference comparisons adjusted | 3 | 3 | 3 | 3 |

The HippoPlayer rows cover the same builds. See the
[reproduction notes](amiga-mot-samples.md#hippoplayer) for the vasm-only
syntax change. GAS reads the original files in both runs. Its optional
`--amiga-case-macros` mode distinguishes Push and push without changing
mnemonic or pseudo-op lookup. By default names that differ only in case,
such as WaitBlit and WAITBLIT, are separate macros and an exact spelling
calls the matching one. Another spelling calls the latest of them, unless
it is an instruction: a macro named Move can use `move.l` in its body. A
macro spelled exactly like an instruction replaces it. vasm, GenAm and
PhxAss do not allow that.
A macro can inspect the size suffix through `\0`. The default profile
preserves explicit case and supplies a lowercase w when omitted.
GenAm mode supplies uppercase W for an omitted suffix. Native PhxAss
mode supplies uppercase W and folds explicit single letters to uppercase.
Inside Motorola macros, `CARG` starts at one. `\.` reads the current
argument, `\+` reads it and advances, and `\-` reads it and steps back.
A nested macro restores its caller's cursor. A selector inside REPT
is evaluated on each iteration. Outside a macro, `\+` inside REPT
retains its zero-based iteration number. Selection precedes conditional
assembly, so a skipped statement can still change the cursor.
A leading empty argument remains an open difference. Some vasm 2.0f
probes with a leading comma exhausted memory or failed to terminate,
so the comparison suite uses nonempty first arguments.

`CARGS [#offset,]name[.size],...` defines stack offsets independently
of CARG. The first offset defaults to four. Byte, word and unsized
arguments occupy two bytes, and long arguments occupy four.

EVEN takes precedence over an identically named fallback macro.
In speed mode instructions align to even runtime addresses, including
after DS reservations, CNOP padding and odd stream origins. A label
on the instruction moves with it. A standalone label on the previous
line stays in place. CNOP uses whole NOP words at even code addresses
and zero bytes for the leading or trailing partial word.

IFC and IFNC compare the contents of quoted and angle-delimited arguments.

A repeated SECTION declaration may add a chip or fast requirement to
an unconstrained hunk. The requirement applies to the entire hunk.
Conflicting chip and fast attributes remain an error. A nonzero
constant in BSS reserves its full size and triggers a warning because
an Amiga BSS hunk has no storage for initial values.

Luett and the generic probes overlap. The header wrappers exercise
inclusion and a sentinel, not all macro expansions. Shared failures
in ADoom and DevPac remain open. Treat these as object comparisons,
not application execution or proof of universal compatibility. All six Breathless
GNU ld outputs match. Four startup load images agree with native
PhxAss after normalizing the order of independent relocations.
The 53 baseline fixtures and original VolamOS smoke programs pass.
Physical hardware, vlink and private object metadata remain unverified.

## Working agreement

Before each work session check the branch, remotes and tree for safety.
**Always pull AmigaPorts upstream before doing development.** In the
original checkout origin is AmigaPorts/binutils-gdb and tinic is
tinic/binutils-gdb. On a fresh clone verify these names before use.
Work only on `work/amiga-mot` in the fork. Preserve work from other
sessions. Do not force push, repeat branch cleanup, or change the default
toolchain. Keep the upstream PR a draft until its open questions are settled. A simultaneous edit or merge conflict is a reason
to pause and report the conflict.

```sh
git status -sb
git remote -v
git pull --no-rebase --no-edit origin amiga-2.47
git fetch tinic work/amiga-mot
git merge --ff-only FETCH_HEAD
```

The original upstream base was 0f83cca59cfa3c82f19dfc48ca78c458ba57757d.
Use a clean worktree. If a fresh remote update and an upstream merge
diverge, resolve the situation explicitly before proceeding. Keep a
single reviewed line of development. Each session should leave a
reproducible test, one coherent improvement, and an updated checkpoint.
Verify any push with `git ls-remote --heads tinic refs/heads/work/amiga-mot`.
Never include external application sources, proprietary tools, SDK
headers or built objects in commits. Write new, minimal tests.

## What counts as 100%

Start with an inventory of language features, supported versions and
command-line modes. Track Devpac and PhxAss separately when semantics
differ. Use documented behaviors and independently written fixtures.
Record the reference version, target CPU, options and source revision
for every comparison. Distinguish the original assemblers from vasm's
compatibility modes. A vasm comparison alone cannot establish either
original assembler's behavior for every input.

For each supported combination track these checks independently.

1. Source acceptance, including call-site diagnostics, intentionally
   rejected inputs and invalid operand/CPU combinations. No dropped
   statements, unbounded includes or hidden warnings.
2. Object semantics including section order, names, types, alignment,
   memory attributes, sizes, contents, symbol binding, values, addends,
   relocation kind, width, offset and destination. Include debug records.
   Show all differences. Classify padding or optional metadata explicitly.
3. Unmodified build success with the established linker first. Compare
   map, section placement and executable behavior. GNU ld parity is a
   separate experiment to keep assembler failures attributable.
4. Run correctness checks under an appropriate emulator and on real
   hardware where required. Compare observable output or frame checksums
   on identical inputs. Compare timing and size separately from correctness.
5. No regressions in the ordinary m68k GAS, MRI, compiler-generated
   assembly, existing Amiga Hunk tests, and non-Amiga configurations
   affected by shared parser edits. Run the native DejaGNU tests on
   suitable hosts and keep build/test evidence.

Full compatibility requires every agreed feature and corpus gate to
pass, including negative tests. A successful return code is one metric.
Expand the corpus when a new incompatibility appears. Do not claim
unrestricted universal compatibility from a finite sample.

## Build and reproduce

Use a separate build directory. From a checkout named binutils-check
with the build directory next to it, the original configure command was

```sh
mkdir ../mot-build
cd ../mot-build
bash ../binutils-check/configure --target=m68k-amigaos --disable-nls \
  --disable-werror --disable-gdb --disable-gprof --disable-sim \
  --disable-ld --disable-binutils --disable-gprofng --disable-gold --disable-shared
make -j8 MAKEINFO=true all-gas
```

This builds only GAS and its dependencies. Provide GNU make, a C
compiler, flex, bison, m4 and ordinary Unix build tools. On the first
Windows host, use MSYS2 bash. The existing sibling mot-tools directory
holds local build prerequisites. For incremental runs in that shell

```sh
cd ../mot-build
export PATH="$PWD/../mot-tools/usr/bin:$PWD/../app/bin:$PATH"
export M4="$PWD/../mot-tools/usr/bin/m4.exe"
export BISON_PKGDATADIR="$PWD/../mot-tools/usr/share/bison"
make -C gas -j8 MAKEINFO=true
gas/as-new.exe --version
```

The source checkout is sparse with LF checkout enabled. Some upstream
files have CRLF in Git. Avoid repository-wide line ending changes.
From the source root run the following with the build and installed
Amiga binutils on PATH. On Windows the MSYS2 usr/bin directory must be
on PATH for the locally built executable. In PowerShell pass the .exe
suffix to Python. Use fresh output directories for each run.

```sh
t=gas/testsuite/gas/m68k
as=../mot-build/gas/as-new.exe
"$as" --amiga-mot -m68030 -o ../mot-build/rs.o "$t/amiga-mot.s"
m68k-amigaos-objdump -s -j .text ../mot-build/rs.o
python3 "$t/amiga-mot-corpus.py" "$as" ../Breathless/Sorgenti \
  ../app/m68k-amigaos/ndk-include ../mot-build/corpus-next
```

The corpus script exits nonzero until every job assembles. Read the
per-file logs and summary.json. Use `--mode mri` and `--mode default`
for controls. Each child has a five second timeout. Check slow machines
for false timeouts. The list mirrors Breathless Sorgenti/Makefile
revision 668521bd038312dd870250d3371c88d4484ca1b1. It contains 20
common 030 objects and four variant objects for each of 030, 060 with
USEFPU, and LC060. Those are 32 unique assembly jobs, not 72 independent
objects. The driver sets CHEATS and DEVMODE as in that Makefile. Keep
the source read-only. Verify the list against the Makefile if updating
the revision. Preserve the target's link order. The runner does not
invoke a third-party makefile, linker, or game.

## Implementation roadmap

### 1. Establish the baseline and compatibility harness

- Keep accepted jobs, diagnostic counts, timeouts and object matches
  separate. Capture the GAS version, compiler triple and NDK revision.
- Add a portable Hunk comparison tool or normalize output from objdump,
  nm and raw section extraction. Check differences at the first failing
  section/offset. Reject truncated or malformed output.
- Add independent minimal fixtures for every known issue. Include mixed
  case, LF/CRLF, optional whitespace, comments, quoted names, local
  paths with spaces, missing includes and recursive include diagnostics.
- Add Linux and Windows checks using generated fixtures and an optional
  local corpus job without redistributing any SDK or application.

### 2. Source reader and symbols

- Keep generic reader changes behind small target hooks. MRI supplies a
  starting grammar. Do not assume all its assumptions apply to Amiga.
- Test labels with and without colons, double-colon exports, dotted
  labels, temporary scope, numeric labels, equals assignments and
  reassignment, EQU/SET, case handling, XDEF/XREF and forward references.
- Match expression precedence, hexadecimal/binary constants, character
  strings, unary operators, current location and comment rules. Avoid
  converting valid filenames or literals with the wrong quote rules.
- Audit command-line defines, local symbols and absolute equates.
  Command-line constants must not leak into every Hunk as public symbols.

### 3. NDK macros and conditional assembly

- First reduce the errors from funcdef.i, exec/types.i and exec/alerts.i
  to small original fixtures. Test a macro definition with trailing
  commentary, a macro named BYTE/WORD/LONG/STRUCT shadowing a pseudo-op,
  positional references, omitted parameters, macro invocation suffixes,
  concatenation and unique local labels. Keep ordinary GAS precedence.
- Check nested IF(D/ND), IFEQ/IFNE, ELSE/ENDC, IFC/IFNC, REPT/ENDR,
  exit directives, includes and predefined __CPU values. Validate both
  taken and skipped branches, including inactive includes.
- Verify RSRESET/RSSET and RS sizes, overflow, negative counts, duplicate
  labels, alignment policy, nested structures and references in macros.
  Match NDK offsets against independently verified expectations.

### 4. Sections, data and metadata

- Implement CODE/DATA/BSS and chip/fast variants, common declarations,
  repeated sections and section attributes. Test arbitrary names such
  as __MERGED, TABLES and CUSTOM. Do not infer type from the name alone.
- Cover DC, DCB, DS, strings, binary includes, alignment, EVEN and CNOP
  with both offset and boundary. Compare executable padding to the
  selected reference. Do not normalize away a real code or data difference.
- Replace provisional OPT warnings with verified semantics for options
  that influence object output, debug info, listings and optimization.
  Keep unsupported requests visible and test failure behavior.

### 5. Effective addresses, CPUs and optimization

- Build an instruction/operand matrix for 68000 through 68060, including
  applicable FPU/MMU instructions, encodings, register lists and mixed
  address syntax. Cover explicit sizes, branch bounds and relaxation.
- Support NEAR/FAR and chosen base registers including A5 and the Audio
  interrupt's A1. Handle external small-data references and explicit
  overrides. Check addends on same-hunk, cross-hunk and undefined targets.
- AmigaPorts already generates base-relative relocations. In the initial
  030 probe, foo(a5) produced RELOC32, foo.w(a5) produced RELOC16, and
  foo.W(a5) produced DREL16. GNU mode retains that convention.
  With --amiga-mot, dot suffixes are case insensitive. Use foo:W(a5)
  for the explicit AmigaPorts base-relative form. A Motorola global
  label starts a fresh numeric dollar scope even if its name starts
  with L. A dot-local label keeps the current scope.
- Test the effects of optimizations on flags, branch reach, alignment
  and address-sensitive code. Separate mandatory compatibility from
  optional code quality choices and preserve explicit disable controls.

### 6. Link, execute, expand and release

- Establish reference maps for all three Breathless targets. Validate
  _LinkerDB, __BSSBAS and __BSSLEN and the units expected by the startup
  clear loop. A scratch GNU ld script linked the original 24 vasm objects
  after changing the __MERGED placement and base symbols. That was not a
  validated replacement for vlink. The stock amiga_bss script can consume
  __MERGED via its underscore wildcard before it reaches BSS.
- Add unrelated applications, assembly-only libraries, mixed C/assembly
  builds and a second independent Devpac-oriented corpus. Include
  NDK macros, chip memory, interrupt code and CPU-specific workloads.
- Only after object and execution checks pass, evaluate command-line
  compatibility or a small option adapter for existing build systems.
  Keep Amiga-specific policy in one place, document option conflicts,
  and prepare an upstream-quality patch series for user review.

## Checkpoint 1

The opt-in flag, single/double-quoted includes, comma spacing, IFD/IFND,
basic RS offsets, typed sections and initial OPT diagnostics are present.
ALINK, DEBUG, LINE and O+/O- warn that they have no effect. The MRI
parser still owns many semantics. The integrated DejaGNU fixture was
run manually with the local assembler. Its expected .text hex is
`00000001 00050009 000c0014`. A single-quoted include followed by a
double-quoted include and an IFND emitted `00010002 00030004`. Conflicting
BSS and CODE declarations were rejected. Plain MRI rejected the new
RS fixture. The full DejaGNU suite remains to be run.

With the local Windows build, 2/32 original assembly jobs assembled
with warnings, 30 failed and none timed out in the final first run.
The 030 jobs were sincos and Last. The original installed toolchain had
accepted 0/24 030 sources in default GAS and MRI modes. The new results
are source acceptance only. No complete executable has been produced
by this assembler mode.

- sincos has 11,280 bytes in .text. The first 11,278 bytes and exported
  table offsets match the reference. The final two bytes are zero in
  GAS versus a NOP in the reference. CHEATS and DEVMODE are extra
  absolute symbols. Compare actual contents rather than only lengths.
- Last now produces a four-byte uninitialized __MERGED and LastBSSdata
  at offset zero. Extra symbols and an empty .text still differ.
- The most useful next step is macro compatibility for the NDK, including
  shadowing built-in pseudo-ops. Add regression fixtures before changing
  dispatch. Also test source diagnostics for malformed quoted includes
  and fix symbol visibility. Keep this checkpoint factual and append
  new evidence after each step.

### Positional macro checkpoint

The macro fixture exercises annotated definitions, nested invocations,
mixed-case shadowing, unique symbol prefixes and shifts. The local
assembler now accepts 5/32 cases. The three additional c2p objects
still differ in .text from the local reference objects. For 1x1 the
lengths are 888 and 884 bytes. The two 2x variants have equal lengths
but 22 and 24 differing bytes respectively. Check disassembly and
relocations before attributing these differences to optimizations.
The 030 3d log has 33 errors, down from 1400. Investigate NEAR,
__CPU, empty ELSEIF and CNOP next.

### CPU, alignment and relocation checkpoint

17/32 assemble after adding the CPU conditional, empty ELSEIF, CNOP
with zero offset and NEAR/FAR for address-register displacements.
The 060 FPU test now enables the GAS coprocessor switch explicitly.
In the fixture, objdump -r reports DREL16 at 0x22 and RELOC32 at 0x28
after FAR. The first two references in Animations match DREL16 and
the expected addends. Its immediate zero stores still differ from
the optimized reference. Check indexed operands and nonzero CNOP
offsets separately.

### Expression and instruction checkpoint

25/32 assemble. The fixture checks actual assignment values, OR,
double quotes, EXG.L and a zero short displacement. The reference
c2pnew memory shifts encode E3D2 and E2D2. GAS now emits those words
with warnings about size, two bytes later than the reference.
Check label scoping in TMap and Music, absolute BSS ORG in TMapMain,
and out-of-range short branches in movement and Text. The corpus
driver adds the source directory to the include path for nested files.

### Source acceptance checkpoint

32/32 assemble after dot-label scoping, branch relaxation with OPT O+,
absolute ORG in empty BSS, and INCDIR/INCBIN. Check the Music .text
against periods (1184 bytes at offset 1918) and vibtab (512 at 5434).
Both matched on the first complete build. The exported _custom value
is absolute 0xdff000. A relocatable link of the 24 base objects fails
because SOFFSET is exported as an absolute definition by multiple
modules. Passing assembly is only the first gate.

### Link checkpoint

Private absolute symbols are now omitted unless needed by relocations.
XDEF and double-colon exports survive. Quoted macro arguments retain
their delimiters, fixing spurious undefined references to words in
messages. Append `--ld /path/to/m68k-amigaos-ld` to the corpus command
to run six checks after successful assembly. All 32 assemblies and
all six links passed here. Keep each output directory for comparison.

The driver generates corpus.x from the installed GNU ld amiga_bss
script. It removes the text wildcard that captures __MERGED and
defines the program's BSS boundaries and base symbol. This is a
test-specific layout. Default scripts and other linkers need separate
verification. Review links.json, the logs and the generated maps.

The 030 .text is 0x1c560 versus 0x1be44 from the reference objects,
1820 bytes larger. Movement (+844), Music (+428) and Text (+228) are
the largest contributors. Both maps give __BSSLEN = 0x1f3b. The
reference also contains a four-byte CUSTOM BSS reservation and
GAS lacks it. No runtime equivalence has been established.

### Small data and emulator checkpoint

Use `--amiga-mot --amiga-sdreg=5` to start with A5 as the small data
register. The corpus driver now does so to match the Makefile. This
fixes long absolute displacements where there is no explicit NEAR.
The first movement references now have DREL16 offsets 2, 8 and 0x14.
All 32 assemblies and six GNU ld checks still pass. The 030 text gap
is now 768 bytes (0x1c144 versus 0x1be44).

Run the independent smoke test with four executable paths. Use the
linker built from this branch. Older linkers can reject RELOC8 in the
indexed displacement test.

```sh
python gas/testsuite/gas/m68k/amiga-mot-smoke.py \
  ../mot-build/gas/as-new m68k-amigaos-objdump ../mot-ld/ld/ld-new volamos
```

It verifies fixture bytes, relocations, visibility, rejected options,
and a data read/modify/write through A5. All three CPU builds returned
42 under VolamOS 0.27.0. These are assembler CPU selections, not
different physical CPUs. The installed default amiga_bss script placed
___a4_init2 in BSS, eight bytes after the data base in this example.
That caused DREL16 overflow. The test script deliberately puts both
symbols in data. The corpus link uses a separate BSS layout with zero
initialized data. Neither test proves a hardware application will run.

### Object comparison checkpoint

Use the existing GAS -l flag for short references in this corpus.
Indexed operands now honor NEAR, and relaxable absolute references
into __MERGED retain the register in effect at the point of use.
The fixture checks forward references to a BSS symbol under A3
and again after FAR. All 32 assemblies and six links passed.

```sh
python gas/testsuite/gas/m68k/amiga-mot-compare.py \
  m68k-amigaos-objdump CORPUS REFERENCE NEW-REPORT.json
```

Use a new report path. The default reference directory should contain
24 base objects named by module, including Music.o. With --all-variants
provide 32 objects with the same prefixed names as the corpus driver.
The comparison returns nonzero when selected properties differ. A
self-comparison passed all six checks for 32 objects. Against the local
base references, 24 match exported names and relocation counts by
section, type and target. Nine match export values, seven match section
headers, six match relocation offsets, and two match section contents.
Text is 252 bytes larger overall. The tool does not compare debug
records or validate execution. A matching text length is insufficient.

### Packed data checkpoint

The Amiga dialect now disables implicit MRI alignment for DC and DS.
The fixture requires 01 22 33 04 4e 75 4e 71 for a packed byte, word,
byte, RTS and Hunk tail, and checks a longword label at BSS offset 5.
Reference vasm 2.0f with -Fhunk -phxass -m68030 filled one- and
three-byte code tails with zeros and two-byte tails with 4e71.
All non-text exports match across 24 base objects. The sine table
contents now match. Three objects match contents and the base .text
gap is 204 bytes. The other five object metrics are unchanged.

### All variants and quote handling

Reference comparison now covers all 32 modules using local vasm
2.0f, -Fhunk -phxass -sd -extsd -sdreg=5 -linedebug -nowarn=62
-quiet, the NDK include path, -DCHEATS -DDEVMODE, -m68030 for the
base, -m68060 for both 060 builds, and -DUSEFPU only for the FPU set.
Use --all-variants. All 32 match export names and relocation targets
with multiplicity, 11 match export values, eight match sections, six
match relocation offsets, and three match contents. The smoke test
also exercises quote characters in trailing comments, apostrophes
within packed strings, comma-space separators and a malformed input.

### Instruction selection checkpoint

The new tests distinguish AND from ANDI, verify register-pair versus
single-result multiply fields, and cover address arithmetic, zeroing
and CPU-specific stores. Keep MOVE for memory zeroing on early CPUs.
The smoke test passes, as do 32 assemblies and six links. With all
variants, 13 section layouts, 15 export value sets, 12 relocation
offset sets and nine contents match. All names and relocation targets
still match. The 030 text difference is +108 bytes. Test the exact
OPT grammar further. Standalone and combined option lists can behave
differently in the reference assembler. Do not assume all alternate
instruction encodings preserve flags, fault behavior or bus accesses.

### Optional PhxAss-style instruction selection

The corpus uses --amiga-phx-opt in addition to -l and --amiga-sdreg=5.
This is an explicit choice because MOVEM expansion and LSL to ADD
can affect condition codes. It is disabled in plain --amiga-mot.
Keep shifts for the initially selected 68060 even when P=68020 is
encountered later. Default unspecified indexes to word size for
Amiga syntax. Validate --base-size-default-32 when testing overrides.
All assemblies, links and smoke cases pass. With 32 local reference
objects, 19 match contents, 20 match relocation offsets, 21 match
export values and 19 match sections. All match exported names and
relocation targets. Base text is 64 bytes larger. Check the remaining
branches, alignment and non-text section differences independently.

### Matching contents checkpoint

32/32 match all section bytes, export names and values, relocation
types, targets and offsets with the above profile. 30/32 match section
headers. Remaining differences are an extra empty .text in Last and
the missing CUSTOM reservation in TMapMain. Base linked code is now
0x1be44 bytes. Covered cases include a forward difference between
coincident labels, short branches across CNOP, and optional legacy
escape processing. Unknown escapes warn in this mode. In a probe
the reference emitted the previous byte twice for an unknown escape,
then the unknown letter. This is not a general guarantee about escapes
at the beginning of a string. Debug output and runtime remain separate.

### All six object comparisons pass

Last now drops unused implicit sections. A BSS-only probe also checks
that the first real Hunk receives exported absolute symbols. ORG
followed by DS now preserves both absolute values and BSS reservations.
The CUSTOM section in TMapMain has size 4. All six measured properties
match on all 32 local reference objects. This does not cover local
symbols, debug hunks, full-file identity, other assemblers or hardware.

Repeatability matters. In the initial GNU ld script with __MERGED
inside .bss, repeated links of identical input, including reference
objects, produced differing bytes in the data Hunk. Do not distribute
those earlier outputs or treat their matching lengths as proof.

### Repeatable GNU ld comparison

The shared test script is now amiga-mot-run.x. It places __MERGED
after input data and keeps the base symbols together. With this
corpus __MERGED remains a storage-only Hunk. The driver copies that
layout to corpus.x and repeats each full link to check reproducibility.
This supersedes the earlier generated linker script. A separate
VolamOS program checks that __BSSLEN is measured in longwords, that
the second word is initially zero and that absolute and A5-relative
references address the same storage.

Run the complete checks from the repository root, with GNU binutils
and VolamOS in PATH, a new output directory and the matching local
32-object reference set. Pass paths to the actual executables for
the corpus driver (which resolves them before changing directory).

```sh
t=gas/testsuite/gas/m68k
python "$t/amiga-mot-smoke.py" "$AS" "$OBJDUMP" "$LD" "$VOLAMOS"
python "$t/amiga-mot-corpus.py" "$AS" "$SRC" "$NDK" "$OUT" --ld "$LD"
python "$t/amiga-mot-compare.py" "$OBJDUMP" "$OUT" "$REF" \
  "$OUT/comparison.json" --all-variants --ld "$LD"
```

Sorting fixups by address and grouping external references in first-use
order makes the final GNU ld output identical for both object sets.
The three unstripped files have lengths 126348, 127688 and 130980.
The stripped files have lengths 117320, 118660 and 121952. All six
SHA-256 digests matched pairwise. These are comparisons with the same
GNU linker, flags and script on both sides. They say nothing about
vlink output or the application on real hardware. No application or
reference binaries belong in this repository.

## Wider corpus and regression loop

At 74f282d5 the 32 Breathless comparisons and six links still match.
Add `--baseline /path/to/unmodified/as-new` to the smoke command to
compare stdout, stderr, status and object bytes on 38 m68k and 15 MRI
sources. Build both assemblers for the same target. Seven m68k sources
were rejected by both under these flags. This is a differential check,
not a substitute for the complete DejaGNU suite.

Use separate checkouts and fresh output directories. REF_AS denotes
the local vasmm68k_mot executable. All reference runs here used 2.0f.

```sh
t=gas/testsuite/gas/m68k
python "$t/amiga-mot-projects.py" devpac "$AS" "$DEVPAC" out-i --reference "$REF_AS"
python "$t/amiga-mot-projects.py" adoom "$AS" "$ADOOM" out-a --reference "$REF_AS" --ndk "$NDK"
python "$t/amiga-mot-projects.py" doomattack "$AS" "$DOOMATTACK" out-d --reference "$REF_AS" --ndk "$NDK"
python "$t/amiga-mot-projects.py" sample "$AS" "$CHECKOUT" out-s --reference "$REF_AS" --ndk "$NDK"
python "$t/amiga-mot-search.py" /path/to/new-cache
```

| Revision | Both | Reference only | GAS only | Neither |
|---|---:|---:|---:|---:|
| [DevPac](https://github.com/WDrijver/DevPac/tree/979237caa1a6adf78a4a62df80012503b04a38c9) | 267 | 4 | 3 | 13 |
| [ADoom](https://github.com/mheyer32/ADoom/tree/3d61e5d37db6b6764d1619949ca8ff2e3b766cb3) | 8 | 11 | 0 | 4 |
| [DoomAttack](https://github.com/mheyer32/DoomAttack/tree/db37a0cd20d8d9ae5b702287e42ca7ed5799a9d4) | 28 | 10 | 0 | 0 |

The driver returns nonzero if any GAS case fails. Inspect summary.json
and the corresponding logs. An accepted case only requires exit zero
and a nonempty object. The header probes include one file at a time
without the NDK and append a NOP. They do not invoke every macro.
ADoom includes two depths for each of two converters. DoomAttack
adds five version060 cases. These are source probes, not game builds.

The GitHub search uses authenticated gh, the first 100 results per
query, and caches metadata outside the checkout. Use a new directory
to refresh. Eight queries yielded 386 repositories. Collapsing exact
sets of source and include blob IDs left 357 candidates, 353 with
source extensions and 171 with both sources and a build filename.
See the [30 pinned projects](amiga-mot-samples.md) before choosing
more. Do not count mirrors, fragments or other CPUs as independent
coverage. Use assembly only and inspect recipes before running tools.

Next, check IDNT against HUNK_UNIT and the duplicate Label macro,
NEAR a4,-2 relocation semantics, FPU, chip memory section flags, CODE,
EQUR and angle-bracket includes. Re-run the three dedicated probes and
the ten sample checkouts after each change. Add small original tests,
then compare object contents and relocations for accepted cases.
Keep expanding the verified project list beyond the first 30.

### IDNT and memory placement

IDNT now sets HUNK_UNIT independently of the output path. CODE_C,
DATA_C, BSS_C and the corresponding _F types request chip or fast RAM.
GAS keeps the GNU flag placement on the size word for existing linkers.
BFD also accepts flags on the record type when absent from the size.
A local BFD readback of both objects returned chip, chip, fast for the
three smoke sections. The two encodings differ bytewise. This brings
DevPac to 270 shared successes and the ten samples to 21. ADoom and
DoomAttack counts are unchanged. All 53 baseline inputs, 32 Breathless
objects and six links still match.

### DevPac reference modes and abbreviated sections

The header driver now runs both vasm -phxass (reference) and -devpac
(devpac). The latter accepted 274 of 287, exactly the same set as GAS.
The former accepted 271. The three extra cases use trailing C comments
in cgxvideo.i and blit.i, or a macro argument with spaces in palette.i.
All three assemblers or modes rejected the same remaining 13, including
missing prerequisites, a missing devices/ahi.i and six failures rooted
in datatypesclass.i. Keep raw probes separate from future wrappers
that supply the expected prerequisites.

The case-insensitive LABEL and Label definitions now warn and replace
the prior definition in Amiga mode. Both invocations emit the newer
body as in vasm. CODE, DATA and BSS and their _C and _F forms select
named sections. The sample count is now 24 of 49 reference successes
with all three miniupnp cases passing. Bare FPU enables 68881 opcodes.
ADoom and DoomAttack still have the same acceptance counts. The 53
upstream comparisons, 32 Breathless objects and six links still match.

### Project object comparison and NEAR

NEAR a4,-2 leaves external and local DREL16 addends unchanged in the
reference Hunk test. The driver now defaults to ordinary Motorola mode.
Use --phx-opt to reproduce the earlier application runs. Compare the
intersection of the accepted cases with fresh report paths.

```sh
python "$t/amiga-mot-compare.py" "$OBJDUMP" out-a a.json --project reference
python "$t/amiga-mot-compare.py" "$OBJDUMP" out-d d.json --project reference
python "$t/amiga-mot-compare.py" "$OBJDUMP" out-i i.json --project devpac
```

| Tree | Both accepted | Contents equal | Contents equal with --phx-opt |
|---|---:|---:|---:|
| DevPac | 274 | 273 | 273 |
| ADoom | 16 | 9 | 4 |
| DoomAttack | 28 | 12 | 14 |

Most wrappers emit only the sentinel. Investigate libraries/mui_asm.asmone.i
which emits code and differs in sections and fixups. The new numeric
dollar labels omit the colon. Check their scope in longer modules.
Remaining ADoom failures include OUTPUT, a short branch and c2p_030.s.
For DoomAttack check OPT 0, branch sizing and the initial CODE section.
Use a consistent option set per project, never cherry-pick per object.

### Implicit CODE and OPT 0

Implicit code now uses CODE and stays separate from a subsequent
explicit .text. This resolved the MUI wrapper. All 274 mutually
accepted DevPac wrappers match all six object checks. This does not
verify arbitrary header macro expansions or the 13 shared failures.
OPT 0 suppresses quick conversions, address arithmetic rewrites and
shortening of unsized branches in the tested cases. The three more
DoomAttack inputs assemble but still differ. Of 38, 31 now assemble
and 12 match all six comparisons. ADoom has 16 accepted and 9 matches.
The 53 baseline inputs, 32 Breathless objects, six links and VolamOS
fixture runs passed again. Next investigate explicit short branches
with forward local labels and per-source optimization settings.

### Explicit short branches and project acceptance

The reference accepts a BNE.S over 200 bytes in PhxAss mode, emitting
6600 00ca. DevPac mode rejects it. The ADoom and DoomAttack drivers
enable --amiga-phx-branches independently of --amiga-phx-opt. Strict
short branches remain the default. OUTPUT warns and leaves the output
path under caller control. Spaces inside parentheses no longer start
the MRI comment field.

All 19 reference-accepted ADoom cases assemble. The other four fail
on both sides. Two use MULTIPASS and _eval, one needs devpac:system.gs,
and MIDI_Instruments.s uses ASEG and OBJFILE. All 38 DoomAttack cases
assemble. All six object checks agree on 9/19 and 14/38 respectively.
Compare the first differing instruction and its fixups next, especially
in the 020 and 040 converters. Keep shared failures visible.
The 274 DevPac comparisons still match. The ten extra repositories
remain at 24 shared successes in 70 standalone probes.

### Expanded GitHub discovery

Use the [full discovery index](amiga-mot-index.csv) and the
[shortlist and refresh command](amiga-mot-samples.md) for new projects.
The paginated run supersedes the earlier first-page search. It includes
757 distinct candidate source sets and 322 with sources and a build
filename. All 30 initial commit pins are still present. Next verify
the projects' native include directories and entry points, then add
focused driver cases for diagnostics, audio, system libraries and demos.
Keep the 70 generic probes separately for longitudinal comparison.

### Named sections and register restores

SECTION with a name alone selects a named code section. Default
MOVEM.L postincrement stack restores of one or two address registers
use MOVEA, preserving CCR. Reference encodings were checked for
68000, 020, 030, 040 and 060. Data registers and pushes still require
explicit --amiga-phx-opt for this rewrite. All six object comparisons
now match on 13/19 ADoom and 25/38 DoomAttack inputs. Reusing the same
section name for two different types remains unsupported. The baseline,
DevPac, Breathless and VolamOS checks still pass.

### Spaced operands and OPT 0 addressing

The DoomAttack driver pairs vasm -spaces with --amiga-spaces. This
keeps spaces in instruction operands, including the addend in a
reference like slot + 2, and handles trailing whitespace and spaced
asterisk comments. In directive expressions, a spaced asterisk can
multiply a value by a symbol. NDK-style comments with consecutive
words following the asterisk are still recognized. In the PhxAss modes
a spaced asterisk outside parentheses always starts a comment, as in
native PhxAss 4.40 and vasm -phxass -spaces. OPT 0 keeps unsized absolute addresses long, retains zero
displacements and emits word branches for Bcc.S and Bcc.B as observed
in PhxAss mode. All 38 DoomAttack relocation target sets match and
30 objects match on all six checks. ADoom stays at 13/19. All baseline,
Breathless, DevPac and VolamOS checks passed.

### Section ordering and immediate widths

Preallocated sections now follow first use when a later section is
already populated. Empty unreferenced leading hunks no longer hide
absolute exports. Regression fixtures cover data before text with a
relocation, an empty LVO section, signed word limits for MOVEA and
CMPA, and compare-to-zero conversions. Local jump relaxation records
the branch option at the instruction instead of consulting the final
source setting. ADoom matches 14/19 and DoomAttack matches 32/38 on
all six properties. The 274 DevPac, 53 upstream and 32 Breathless
comparisons, six links and VolamOS smoke tests still pass.

### Register aliases and recipe-specific font objects

EQUR now aliases a single register for instruction and address operands.
REG remains a register mask. The list can be empty and can follow the
MOVEM or FMOVEM.X that uses it, as in vbcc's output, if the other operand
is `(An)`, `(An)+`, `-(An)` or a constant `d16(An)`. An empty list removes
the instruction unless optimizations are off. XREF symbols defined in the same source
are exported. A final SUB byte is ignored in Amiga source files, with
an embedded SUB preserved. All six cnvogelg/romdisk standalone probes
now match every object comparison, including the included rnc_1.s
fragment. Generic probes across the ten checkouts are at 27 shared
successes out of 49 reference successes in 70 cases.

Use the pinned checkouts in the [shortlist](amiga-mot-samples.md).

```sh
python "$t/amiga-mot-projects.py" sample "$AS" "$ROMDISK" out-rom --reference "$REF_AS" --ndk "$NDK"
python "$t/amiga-mot-projects.py" luett "$AS" "$LUETT" out-font --reference "$REF_AS" --ndk "$NDK"
python "$t/amiga-mot-compare.py" "$OBJDUMP" out-rom rom.json --project reference
python "$t/amiga-mot-compare.py" "$OBJDUMP" out-font font.json --project reference
```

The luett profile follows the Makefile's include paths, -kick1hunks,
-wfail and -x. All eight distinct object targets match. GAS also
accepts both aggregate library inputs. Reference warning 86 on symbols
declared external then defined becomes fatal under -wfail. Keep these
two discrepancies and the generic missing-include failures visible.
No font executable, driver link or hardware behavior was tested.

ADoom stays at 14/19 matching objects, DoomAttack at 32/38. All 53
upstream comparisons, 274 DevPac wrappers, 32 Breathless objects,
six links and VolamOS fixtures passed. Investigate structure offsets
in c2p_030.s and fall-through branches in r_engine.asm next.

### Structure macro arguments

In Amiga mode, whitespace after an argument separator no longer ends
the argument list. This restores the missing structure size in
c2p_030.s and removes its missing operand warning. ADoom now matches
15/19 on all six comparisons. DoomAttack remains at 32/38. The
upstream, DevPac, Luett, generic sample, Breathless and VolamOS results
are unchanged. Check local MOVEA.L immediates in amiga_music.s next.

### Branches, addresses and forward fields

PhxAss branch mode now relaxes word branches and handles branches to
the following label, preserving calls. Local MOVEA.L symbol immediates
use the LEA relaxation path. With -l, zero forward structure fields in
MOVE operands can fold to register indirect. External A4 displacements
retain DREL16. The spaces option also covers MRI data expressions.

All 38 DoomAttack and 18 of 19 ADoom reference successes now match all
six checks. c2p8_040_amlaukka.s has forward label differences used as
MOVEA immediates. Other regression results are unchanged.

### Forward MOVEA distances

The assembler now bounds the total span before narrowing a forward
MOVEA.L label difference to MOVEA.W. The bound includes fixed fill and
the full possible growth of intervening machine-dependent fragments.
Unknown layouts stay long. A final fixup computes the actual value.
Tests cover 32767 versus 32768 and a growing branch. This closes the
last ADoom mismatch. All 57 accepted ADoom and DoomAttack cases now
agree on all six properties. No project sources were modified.

Next compare the three miniupnp examples, the three remaining jointly
accepted HelloAmi differences and the one fat95 difference. Investigate
the 22 inputs accepted only by the reference, starting with angle
brackets and IF conditions. Keep generic and recipe-specific results
separate. Continue verifying the pinned shortlist and adding projects.

### Macro predicates and include syntax

IFMACROD and IFMACROND check the original spelling of macro names
independently of ordinary symbols. INCLUDE accepts angle brackets.
Quoted characters can start arithmetic in DC operands, including
byte masks. These changes add 20 matching objects to the generic
suite. The BootWB1x difference also disappeared on rerun. Two
reference-only cases still use conditional assembly on label distances.

### Boot images, structure offsets and 68000 relaxation

ALIGN uses an exponent in Motorola mode. RS directives update __RS.
The assembler can shrink bounded forward distances and absolute forward
EQU values to MOVEQ, including distances between labels in another
section. External addresses retain their long relocations. Local
absolute calls and jumps on 68000 can shrink to relative branches,
with an absolute fallback beyond word range. Explicit PC operands stay
PC-relative. Small ADDA and SUBA constants can use quick instructions.

An unresolved IF or IFNE guarding a single FAIL checks the condition
after layout. Undefined conditions and other unresolved bodies are
errors. FAIL treats its argument as a diagnostic, including numeric
arguments. Tests exercise both sides of the size boundary.

The three miniupnp sources, both accepted trackloader probes and 24
HelloAmi objects agree on all six checks. HelloAmi.adf.asm still needs
conditional data emission. The main fat95 source differs in arithmetic
rewrites that can alter the flags. Enabling the complete PhxAss option
set also changes other files in that project. Keep testing these
separately.

### Coprocessors, macros and additional projects

See [sample profiles](amiga-mot-samples.md) for exact inputs and
header dependencies. MACHINE supports MC prefixes, 68851, 68881,
68882 and the PMMU qualifier. FPU stays enabled across CPU changes.
Zero-operand instructions now check the current processor, including
the different PFLUSHA encodings. Added PUBLIC, ECHO, frame offsets,
macro size qualifiers, argument counts and implicit shift counts.
Use --amiga-align for the Motorola -align convention on multi-byte DC,
DCB and DS directives. This includes DS.W 0. RS and FO also align their
structure counters with this option. A label on the directive
moves past padding, while a label on a preceding line retains its value.
In Motorola mode ALIGN takes an exponent. Values from 32 through INT_MAX
are reduced modulo 32 with a warning, matching the 32-bit reference
shift count. Native PhxAss mode retains the previous handling.

Within a macro, `\<name>` and `\<$name>` insert the current unsigned 32-bit
value of an absolute symbol in decimal and uppercase hexadecimal respectively.
A SET on an earlier line of the expansion takes effect immediately.
OPT O+ keeps explicitly sized branches unless --amiga-phx-branches
is used. OPT O1+ also requests branch relaxation.

Use --amiga-vasm-19 with --amiga-no-opt when the source selectively
enables OPT O2 (zero displacement), O4 (MOVEQ), O5 (ADDQ/SUBQ) or O11
(LEA to quick arithmetic). The default --amiga-no-opt behavior follows
2.0f, which leaves those transformations disabled.

Use --amiga-esc for escapes in DC.B strings and double-quoted immediate
constants independently of PhxAss optimizations.

Same-name BSS and data hunks can be reopened independently. Nonbinary
CNOP boundaries and nonzero offsets currently require a fixed section
prefix. Deferred FAIL checks now include relational IF directives.
Before --amiga-no-opt, eight Parcade code sections differed from vasm -devpac.
The identify profile uses -sc on the reference side. GAS still needs
the corresponding small-code relocation behavior and an independent
opt-in for constant rewrites. Keep these choices explicit because
they affect link range and processor flags.

### Small code and constant synthesis

Use --amiga-small-code for the external JSR/JMP behavior of -sc.
The linker must place these targets within signed word range. Explicit
long operands, known targets in other hunks and ordinary data references
keep their absolute relocations. --amiga-opt-speed allows even positive
constants from 128 through 254 to become MOVEQ plus ADD.W. This can
change the extend flag. The two switches work independently and both
require --amiga-mot. The identify and xSysInfo profiles request both.

Tests cover all four switch combinations, ADDA.W with a forward
difference, zero-displacement Scc, and a zero compare with a memory
operand on 68020 and later. The fat95 row is a second run of the same
inputs in the ten-project suite. It does not add nine new files.

### Conditional data after layout

For an unresolved IF with one scalar DC.B, DC.W or DC.L on each side
of ELSE, GAS reserves the common width and selects the absolute value
after symbol resolution. Different widths, additional statements,
unresolved conditions and relocatable selected values are errors.
This is a limited alternative to a general second source pass. A
conditional that changes layout or defines symbols still needs a known
condition at parse time.

HelloAmi.adf.asm now agrees on all six checks. In the ten-project set
all 49 inputs accepted by vasm match with --opt-speed. Without that
option the main fat95 source still differs. The remaining 21 probes
fail in both assemblers. These results compare objects, not disk boot
behavior.

### Native PhxAss

Use `--amiga-mot --amiga-phxass` for the tested native assembler.
It enables `--amiga-phx-opt` and its flag-changing optimizations.
Keep using `--amiga-phx-opt` alone for Breathless under vasm. The
native profile selects CMPI, leaves some long immediate moves intact
and zero-fills odd CNOP gaps. It also treats a trailing address
register on an absolute EQU as discarded, with a warning. For example
`tmp equ -8(a5)` followed by `lea tmp,a1` loads absolute -8.

EQU.X supports a decimal literal and subsequent floating uses and
definition tests. General floating expressions remain outside this
subset. An extended immediate occupies twelve bytes including the
exponent pad. The native profile rounds decimal extended values
through double precision and converts integer FPU immediates to the
requested floating format. A radix prefix selects literal bits, so
`fmove.s #1,fp0` and `fmove.s #$1,fp0` differ.

The agaos profile compares individual objects only. BuildDisplay.s
and WriteCopperPtrs.s require hardware/bplbits.i in both assemblers.
See [the external sample instructions](amiga-mot-samples.md) for
the include setup and invocation.

### Preserving instruction widths

Use `--amiga-mot --amiga-no-opt` for the Parcade and DevPac probes.
This starts with rewrites disabled, retains zero displacements and
uses word branches by default. Explicit .S and .B stay short, unlike
PhxAss OPT 0. An in-source OPT O+ can re-enable optimizations.
The option conflicts with --amiga-phx-opt, --amiga-phxass,
--amiga-phx-branches and --amiga-opt-speed. Parcade now matches
across all eight previously differing sections, including relocation
offsets. All 274 accepted DevPac wrappers still agree.

### Repeated code and legacy references

The AmigaAudioMixer probes cover 45 objects including variants of the
same source with different configuration headers. REPTN starts at zero
and returns to the enclosing index after ENDR, or -1 outside a repeat.
Macro labels can embed the index with `\<REPTN>`. Local SET and EQU
use the same scope as references. A single equals sign compares values
inside expressions. PRINTV displays a resolved 32-bit value in hex,
decimal, printable bytes and binary.

The speed option also substitutes ADD for ASL by one on pre-060
targets. It leaves LSL alone. The optimizer folds zero displacements
in LEA and can omit an identity LEA. Use --amiga-no-opt for code
that depends on fixed widths.

**Linker caveat.** Use --amiga-kick1-hunks only with a consumer
expecting the older external reference convention. With this option,
8-bit and 16-bit absolute external references use EXT_REF8 and
EXT_REF16. GNU objdump interprets them as RELRELOC8 and RELRELOC16.
There is no longer a distinct record for the absolute case. External
32-bit PC-relative references are rejected. Normal GAS output retains
the distinct relocation types. Matching these legacy objects does
not establish correct runtime addresses under a modern linker.

### External differences and immediate arithmetic

In Motorola mode a deferred expression such as `endCode-byteMap`
stores the distance from byteMap to the relocation field. The linker
then subtracts the field address. The two-object regression checks
the object addends and the three linked longwords for two references
relative to a fixed label and one relative to the current location.

The optimizer can replace immediate addition or subtraction by one
through eight with ADDQ or SUBQ and a comparison against zero with
TST. OR and EOR with an immediate zero can also become TST on data
registers. For memory destinations this rewrite requires explicit speed
optimisation. It removes the write cycle, so avoid --amiga-opt-speed
and OPT O+ for code that relies on writes to device registers. The status register
and CCR retain their original instructions.

Destination fixups move with their extension words. A forward
ADDA.L label difference can use LEA when the existing distance bound
proves it fits. TC is a register in MOVEC and PMOVE operands and can
also name data elsewhere.

### Startup load images

The short spelling --amiga-phxass continues to select the tested
OPT ! behavior, also named --amiga-phxass=all. Use
--amiga-phxass=default for the native assembler without OPT !.
Adding --amiga-phx-branches to default selects the tested OPT 2
forward-branch behavior. The separate --amiga-phxass=nrqbpsmd mode
models the optimization set in AHI. It preserves one-bit logical
shifts and tests reach before shortening intervening forward branches.
The modes cover these tested instruction selections. They do not
parse arbitrary combinations of PhxAss optimization letters.
Both modes retain paired MOVEM transfers and long constants that
vasm can synthesize with MOVEQ and ADD. The native default leaves
logical shifts and immediate zero stores in place. With OPT !,
single stack transfers, logical shifts by one, and immediate
address loads can use shorter or faster forms.

The startup check links GAS objects with GNU ld --unique -s. The
unique-section option prevents the linker from combining BSS and
data hunks that share a name. The test compares each resulting
load image with a direct native assembly. Record order differs in
HUNK_RELOC32. The checker compares relocation pairs sorted by
offset and target and rejects overlapping fields. It retains
section order, memory flags, allocation sizes and payload bytes.
This check covers stripped load files containing only CODE, DATA,
BSS, RELOC32 and END records after the header.

### Generated matrices and generic GAS fixes

Generated one-instruction sources (442 operand and label cases, 540
constant, immediate and control-register cases) were compared with vasm.
Three faults were in GAS itself and are fixed for every m68k syntax:

- MOVEP with a forward or external displacement silently assembled a
  zero displacement. It now emits a fixup.
- Floating constants exactly halfway between two representable values
  rounded up. They now round to even, as IEEE 754 specifies. This is in
  `atof-ieee.c`, which other targets share.
- `fmove.p #constant` failed or emitted garbage. Packed decimal
  immediates are now converted, using the shortest decimal that
  identifies the double.

- A symbol defined later as a constant outside the signed word range was
  accepted in `d16(An)` and wrapped to a negative displacement. It is now
  an error.

`fp-round`, `movep-forward` and `disp-range` are ordinary dump tests for
these.

An instruction split into several variable parts could not have words or
relocations after the last part. The emitter now uses each part's own
bounds. Only the Motorola dialect creates such instructions so far.

With `--amiga-mot`:

- Control register names such as VBR and FPS are registers only in
  instructions that take them, and are otherwise usable as labels.
- An undefined symbol named like its section stays external.
- DC.P, DC.Q, DCB.P, DCB.Q and DS.Q are accepted.
- `n(PC)` and `n(PC,Xn)` use a constant as the displacement itself, also
  when it is defined after its use. With --amiga-org it is an address.
- In a macro `\?1` to `\?9` give the length of that argument as written,
  including its quotes. `\?0` is always 1. EXPORT and IMPORT are the same
  as XDEF and XREF.
- `>>` inside `<...>` is part of the macro argument, and an empty argument
  counts in NARG. Devpac stores one `>` and drops text after the closing
  bracket. PhxAss stores both and appends the text. Both were checked by
  running the original assemblers.
- Forward zero displacements and forward absolute-short addresses are
  selected for all instructions, unless optimization is off.
- An immediate defined later is shortened like a known one: to CLR, TST,
  NOT, ADDQ, SUBQ, LEA or a word, or the instruction is removed. Its
  value can be a constant, an expression or a distance between labels.
  Distances are not trusted before their addresses are assigned.
- The address of a program label always gets a long displacement in
  `label(An)`, `label(An,Xn)` and `([label,An],label)` on 68020 and
  later, also with -l and when it is defined later. LoadSeg could not
  relocate a word. External symbols still follow -l.
- `d16(An)` with a constant defined later grows to a long displacement
  on 68020 and later when the constant needs it.
- Several branches in a row to the label that follows are all removed.
- A constant branch destination is an address in a fixed image and
  otherwise an offset from the start of the section, for every width,
  for DBcc, and also when the constant is defined after its use.
- Operators rank as in vasm 2.0f: shifts, `&`, `^`, `|` and `!`,
  `*` and `/`, `+` and `-`, `<` and `>`, `=`, `&&`, `||`. GenAm 3.04 and
  3.16 give `& ^ | !` one rank and the comparisons another; PhxAss 4.40
  also puts `*` and `/` above the bitwise operators. The --amiga-devpac,
  --amiga-genam and --amiga-phxass options follow those. All were
  measured by running the assemblers.
- With --amiga-org a label is a number in every expression. Code before
  the first ORG without a SECTION starts at address zero. RSSET can name
  a label, DCB can repeat an address up to a later one, and OPT P+
  accepts addresses.
- IF on a label or a distance is decided while reading when every
  possible layout gives the same answer. Otherwise only FAIL and data of
  equal width can depend on it, and are decided after layout. vasm
  decides FAIL on early sizes and can report a failure that the final
  layout does not have.
- `global\.local:` defines a local label of another scope, and RSEVEN
  rounds the RS counter up.
- FP is A6. The Amiga GCC syntax of this port uses the name for A5.
- A label can have a register's name. Operands still mean the register.
  Data expressions, and `#name` after the label, mean the label.
- ELIF, ASSERT, RS.S/D/X/P/Q, FPU with a coprocessor number, OPT oc, om
  and ot, `data,data`, a macro that leaves IF open for its caller, and
  INCLUDE beside the including file are accepted. Asm-One AUTO and OPT
  letters without an effect give a warning.
- `dc.b 'Couldn't stop',0` is an error. vasm 2.0f stops at the second
  quote and silently loses the rest, including the final zero.
- vasm's OPT OB, OJ, OL and OP, which vbcc writes in each function, and
  PhxAss letter words such as OPT NRQB have no effect or are rejected.
  Use --amiga-phxass=nrqbpsmd for that set. Without them vbcc's code is
  correct but longer.
- An EQU that is a floating-point expression, or a floating-point value
  used before its EQU, is rejected.
- After `OPT C-`, labels defined earlier are found by their exact
  spelling. vasm 2.0f does not find them.

With `--amiga-opt-speed`, exact floating immediates use the smallest
format, and division by a power of two becomes multiplication. Inexact extended constants keep their
precision, where vasm narrows them to double. AND #$ff.B or #$ffff.W to
memory becomes TST, which drops the write cycle. Do not use this option
for hardware registers that depend on that write.
