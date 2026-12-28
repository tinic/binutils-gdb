#name: Motorola syntax: coprocessors
#as: --amiga-compat=vasm
#objdump: -d --architecture=m68k:68030
#target: m68k-*-amigaos*

.*: +file format amiga

Disassembly of section \.text:

00000000 <\.text>:
   0:	f23c 4800 3fff 	fmovex #0e1\.5,%fp0
   6:	0000 c000 0000 *
   c:	0000 0000 *
  10:	f23c 4880 3fff 	fmovex #0e1\.5,%fp1
  16:	0000 c000 0000 *
  1c:	0000 0000 *
  20:	f23c 4500 3f80 	fmoves #0e1,%fp2
  26:	0000 *
  28:	f23c 5580 3ff8 	fmoved #0e1\.5,%fp3
  2e:	0000 0000 0000 *
  34:	f23c 4200 0000 	fmovel #3,%fp4
  3a:	0003 *
  3c:	f227 e01c      	fmovemx %fp2-%fp4,%sp@-
  40:	f21f d038      	fmovemx %sp@\+,%fp2-%fp4
  44:	f227 b800      	fmoveml %fpsr/%fpcr,%sp@-
  48:	f210 6c03      	fmovep %fp0,%a0@{#3}
  4c:	f200 b000      	fmovel %fpcr,%d0
  50:	f010 4200      	pmove %tc,%a0@
  54:	f010 6200      	pmove %psr,%a0@
  58:	4e7a 0003      	movec %tc,%d0
  5c:	f518           	\.short 0xf518
  5e:	4e71           	nop
