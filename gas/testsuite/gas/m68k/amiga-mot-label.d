#name: Motorola syntax: labels and register names
#as: --amiga-compat=vasm -m68020
#objdump: -dr
#target: m68k-*-amigaos*

.*: +file format amiga

Disassembly of section \.text:

00000000 <first>:
   0:	60fe           	bras 0 <first>
   2:	60fe           	bras 2 <first\+0x2>
   4:	6002           	bras 8 <first\+0x8>
   6:	6002           	bras a <first\+0xa>
   8:	4e71           	nop
   a:	4e71           	nop
   c:	60fe           	bras c <first\+0xc>
   e:	60fe           	bras e <first\+0xe>
  10:	60f6           	bras 8 <first\+0x8>
  12:	6002           	bras 16 <second\+0x2>

00000014 <second>:
  14:	4e71           	nop
  16:	4e71           	nop

00000018 <indented>:
  18:	4e71           	nop

0000001a <two>:
  1a:	4e71           	nop
  1c:	60fc           	bras 1a <two>
  1e:	2005           	movel %d5,%d0
  20:	48e7 2020      	moveml %d2/%a2,%sp@-

00000024 <third>:
  24:	2006           	movel %d6,%d0
  26:	48e7 1010      	moveml %d3/%a3,%sp@-
  2a:	249a           	movel %a2@\+,%a2@
  2c:	48e7 4060      	moveml %d1/%a1-%a2,%sp@-
  30:	4cdf 0602      	moveml %sp@\+,%d1/%a1-%a2
  34:	48e7 fffe      	moveml %d0-%a6,%sp@-
  38:	48e7 ffc0      	moveml %d0-%a1,%sp@-

0000003c <vbr>:
  3c:	4e71           	nop

0000003e <tc>:
  3e:	4e71           	nop

00000040 <cc>:
  40:	4e71           	nop

00000042 <pc>:
  42:	4e71           	nop
  44:	4279 0000 003c 	clrw 3c <vbr>
			46: RELOC32	\.text
  4a:	4e7b           	\.short 0x4e7b
  4c:	0801 41fa      	btst #-6,%d1
  50:	ffee           	\.short 0xffee
  52:	66ec           	bnes 40 <cc>
  54:	303a ffec      	movew %pc@\(42 <pc>\),%d0
  58:	4e56 fffc      	linkw %a6,#-4
  5c:	4e71           	nop
  5e:	4e71           	nop
  60:	60fc           	bras 5e <pc\+0x1c>
  62:	60f8           	bras 5c <pc\+0x1a>
  64:	0000 0068      	orib #104,%d0
			64: RELOC32	\.text

00000068 <@at>:
  68:	4e75           	rts
  6a:	4e71           	nop
