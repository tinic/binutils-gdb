#name: 68080 registers e0 to e23
#as: -m68080
#objdump: -d -m m68k:68080

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	7104 2401 *	movel %e1,%d2
 *4:	7101 2401 *	movel %d1,%e2
 *8:	710b 2201 *	movel %e9,%e17
 *c:	7108 2202 *	movel %e10,%d1
 *10:	710c 2080 *	movel %e16,%a0@
 *14:	7103 2e10 *	movel %a0@,%e23
 *18:	7181 0681 0000 *	addil #5,%e1
 *1e:	0005 *
 *20:	7102 b183 *	eorl %d0,%e11
 *24:	7105 4841 *	swap %e1
 *28:	710a 4281 *	clrl %e9
 *2c:	7145 ecc1 0083 *	bfclr %e1,2,3
 *32:	7102 07c4 *	bset %d3,%e12
 *36:	7105 51c9 fffc *	dbf %e1,0x36
 *3c:	7101 223a 0028 *	movel %pc@\(0x68\),%e1
 *42:	7188 23c1 0000 *	movel %e9,[^,]*
 *48:	(0068|0000) *
 *4a:	7141 d2bb 081a *	addl %pc@\(0x68,%d0:l\),%e1
 *50:	71c1 2230 1937 *	movel %a0@\(186a0\)@\(30d40,%d1:l\),%e1
 *56:	0001 86a0 0003 *
 *5c:	0d40 *
 *5e:	7148 23fb 1806 *	movel %pc@\([^,]*,%e1:l\),[^,]*
 *64:	0000 (0068|0000) *
#pass
