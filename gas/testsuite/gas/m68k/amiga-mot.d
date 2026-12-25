#name: Motorola syntax: a whole source
#as: --amiga-compat=vasm -m68030
#objdump: -hrst
#target: m68k-*-amigaos*

.*: +file format amiga

Sections:
Idx Name          Size      VMA       LMA       File off  Algn
  0 \.text         000000e4  00000000  00000000  .*  2\*\*2
                  CONTENTS, ALLOC, LOAD, RELOC, CODE
  1 __MERGED      0000000c  00000000  00000000  .*  2\*\*2
                  ALLOC
  2 constants     00000004  00000000  00000000  .*  2\*\*2
                  ALLOC
SYMBOL TABLE:
00000000         \*UND\*      0001 86 external
00000000         \*UND\*      0001 8a external
00000028 g       \.text      0000 01 entry
00000038 l       \.text      0000 21 next
0000003a l       \.text      0000 21 outer1
0000003e l       \.text      0000 21 outer2
00dff000 g       \*ABS\*      0000 02 custom
00000000 l       __MERGED   0000 21 slot
00000005 g       __MERGED   0000 01 packed

RELOCATION RECORDS FOR \[\.text\]:
OFFSET   TYPE              VALUE
000000ce DREL16            __MERGED
000000d4 DREL16            __MERGED
000000d8 RELOC32           __MERGED
00000022 DREL16            external
00000026 RELOC16           external

Contents of section \.text:
 0000 00000001 00050009 000c0014 002a002b .*
 0010 00100020 000d0021 001e4e71 4e714e71 .*
 0020 202d0000 202d0000 0003cb46 41204221 .*
 0030 223c4d55 534c4dd6 4e756002 4e716002 .*
 0040 4e716000 00840000 00000000 00000000 .*
 0050 00000000 00000000 00000000 00000000 .*
 0060 00000000 00000000 00000000 00000000 .*
 0070 00000000 00000000 00000000 00000000 .*
 0080 00000000 00000000 00000000 00000000 .*
 0090 00000000 00000000 00000000 00000000 .*
 00a0 00000000 00000000 00000000 00000000 .*
 00b0 00000000 00000000 00000000 00000000 .*
 00c0 00000000 00000000 41204221 486b0000 .*
 00d0 22330520 00004879 00000000 01223304 .*
 00e0 4e754e71 .*
