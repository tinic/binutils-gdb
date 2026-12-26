#name: 68080 registers b0 to b7
#as: -m68080
#objdump: -d -m m68k:68080

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	5208 *	addql #1,b0
 *2:	500f *	addql #8,b7
 *4:	530a *	subql #1,b2
 *6:	c780 *	cmpl b0,d3
 *8:	4350 *	lea a0@,b1
 *a:	4f68 0004 *	lea a0@\(4\),b7
 *e:	41c9 *	lea b1@,a0
 *10:	1240 *	moveal d0,b1
 *12:	127c 0000 0005 *	moveal #5,b1
 *18:	1258 *	moveal a0@\+,b1
 *1a:	1009 *	movel b1,d0
 *1c:	1149 0004 *	movel b1,a0@\(4\)
 *20:	7101 *	\.short (0x)?7101[^,]*
 *22:	1009 *	movel b1,d0
 *24:	7104 *	\.short (0x)?7104[^,]*
 *26:	1441 *	moveal d1,b2
#pass
