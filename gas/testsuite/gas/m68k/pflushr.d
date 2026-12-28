#name: pflushr, all kinds of memory operands
#as: -m68020 -m68851
#objdump: -d -m m68k:68020

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	f010 a000 *	pflushr %a0@
 *4:	f019 a000 *	pflushr %a1@\+
 *8:	f022 a000 *	pflushr %a2@-
 *c:	f02b a000 0008 *	pflushr %a3@\(8\)
 *12:	4e71 *	nop
#pass
