#name: WarpOS ELF branches, GOT references and Hunk load relocations
#source: warpos-a.s
#source: warpos-b.s
#ld: -e _start
#objdump: -rs
#target: powerpc-*-warpos*

# The 68k stub loads _LinkerDB relative to the data hunk.  Native calls
# to callee and back must keep their opcodes and link bits.  The GOT
# displacement carries a 0x8000 addend, while absolute addresses in
# .got2 and .sdata need loader relocations.

.*: +file format amiga
#...
RELOCATION RECORDS FOR \[\.text\]:
OFFSET +TYPE +VALUE
0+ RELOC32 +\.data
#...
RELOCATION RECORDS FOR \[\.text\]:
OFFSET +TYPE +VALUE
0+18 RELOC32 +\.text
0+14 RELOC32 +\.data
#...
RELOCATION RECORDS FOR \[\.data\]:
OFFSET +TYPE +VALUE
0+ RELOC32 +\.text
#...
Contents of section .text:
 +0+ 00008000 .*
Contents of section .text:
 +0+4 4800000d 48000009 0000800c 4bfffff4 .*
 +0+14 4e800020 00000004 00000000 00000000 .*
Contents of section .data:
 +0+24 00000004 .*
#pass
