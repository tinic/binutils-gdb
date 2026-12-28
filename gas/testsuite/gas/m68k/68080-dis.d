#name: 68080 registers in the disassembler
#as: -m68080
#objdump: -d -m m68k:68080

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	7104 2401 *	movel %e1,%d2
 *4:	7102 2401 *	movel %d1,%e10
 *8:	710b 2201 *	movel %e9,%e17
 *c:	7104 2011 *	movel %b1@,%d0
 *10:	7107 2e1a *	movel %b2@\+,%e23
 *14:	7109 1f00 *	moveb %e8,%b7@-
 *18:	7185 396b 0004 *	movew %b3@\(4\),%b4@\(-8\)
 *1e:	fff8 *
 *20:	7144 2031 1402 *	movel %b1@\(2,%d1:w:4\),%d0
 *26:	7148 2031 1e02 *	movel %a1@\(2,%e1:l:8\),%d0
 *2c:	714d 2631 a802 *	movel %b1@\(2,%b2:l\),%e3
 *32:	7142 2380 a002 *	movel %d0,%a1@\(2,%b2:w\)
 *38:	7105 d390 *	addl %e1,%b0@
 *3c:	7105 4841 *	swap %e1
 *40:	710a 4281 *	clrl %e9
 *44:	7105 4491 *	negl %b1@
 *48:	7105 4ed1 *	jmp %b1@
 *4c:	7145 4869 0002 *	pea %b1@\(2\)
 *52:	7145 ecc1 0083 *	bfclr %e1,2,3
 *58:	7144 e9c1 1083 *	bfextu %e1,2,3,%d1
 *5e:	7144 4c04 2800 *	mulsl %e4,%d2
 *64:	714b 4cc1 16d5 *	perm #1749,%e9,%e17
 *6a:	7104 *	\.short 0x7104
 *6c:	4e71 *	nop
 *6e:	7104 *	\.short 0x7104
 *70:	4841 *	swap %d1
 *72:	7134 *	\.short 0x7134
 *74:	2401 *	movel %d1,%d2
 *76:	7104 *	\.short 0x7104
#pass
