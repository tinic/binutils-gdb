#name: Motorola syntax: relocations and symbols
#as: --amiga-compat=vasm -m68020
#objdump: -drt
#target: m68k-*-amigaos*

.*: +file format amiga

SYMBOL TABLE:
00000000         \*UND\*      0005 81 ext
00000000         \*UND\*      0002 83 ext
00000000         \*UND\*      0001 8b ext
00000000         \*UND\*      0001 86 ext
00000000         \*UND\*      0001 88 ext
00000000         \*UND\*      0001 8a ext
00000000 g       \.text      0000 01 entry
00000002 l       second     0000 21 other
00000000         \*UND\*      0001 81 ext
00000004 l       \.data      0000 21 var
00000008 g       \*COM\*      0000 82 shared
00000004 g       \.bss       0000 01 room

Disassembly of section \.text:

00000000 <entry>:
   0:	2039 0000 0000 	movel 0 <ext>,%d0
			2: RELOC32	ext
   6:	223c 0000 0004 	movel #4,%d1
			8: RELOC32	ext
   c:	4eb9 0000 0000 	jsr 0 <ext>
			e: RELOC32	ext
  12:	6100 0000      	bsrw 14 <ext\+0x14>
			14: RELRELOC16	ext
  16:	41fa 0000      	lea %pc@\(18 <ext\+0x18>\),%a0
			18: RELRELOC16	ext
  1a:	3439 0000 0000 	movew 0 <ext>,%d2
			1c: RELOC32	ext
  20:	163c 0000      	moveb #0,%d3
			23: RELOC8	ext
  24:	43f9 0000 0004 	lea 4 <entry\+0x4>,%a1
			26: RELOC32	\.data
  2a:	45f9 0000 0008 	lea 8 <entry\+0x8>,%a2
			2c: RELOC32	\.data
  30:	6100 0002      	bsrw 34 <entry\+0x34>
			32: RELRELOC16	second
  34:	202c 0004      	movel %a4@\(4\),%d0
			36: DREL16	\.data
  38:	202c 0000      	movel %a4@\(0\),%d0
			3a: DREL16	ext
  3c:	41f9 0000 0004 	lea 4 <entry\+0x4>,%a0
			3e: RELOC32	\.data
  42:	41f9 0000 0004 	lea 4 <entry\+0x4>,%a0
			44: RELOC32	\.data
  48:	202d 0004      	movel %a5@\(4\),%d0
  4c:	0000 0000      	orib #0,%d0
			4c: RELOC32	\.text
  50:	0000 0004      	orib #4,%d0
			50: RELOC32	\.data
  54:	0000 0002      	orib #2,%d0
			54: RELOC32	second
  58:	0000 0000      	orib #0,%d0
			58: RELOC32	ext
  5c:	0000 0004      	orib #4,%d0
			5c: RELRELOC32	\.data
  60:	0000 0000      	orib #0,%d0
			60: RELRELOC32	ext
  64:	0000 0068      	orib #104,%d0
			64: RELOC16	ext
  68:	4e75           	rts
  6a:	4e71           	nop

Disassembly of section second:

00000000 <other-0x2>:
   0:	4e71           	nop

00000002 <other>:
   2:	4e75           	rts
