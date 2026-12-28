#name: 68080 registers for the 68040 disassembler
#as: -m68080
#source: 68080-dis.s
#objdump: -d -m m68k:68040 --stop-address=8

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	7104 *	\.short 0x7104
 *2:	2401 *	movel %d1,%d2
 *4:	7102 *	\.short 0x7102
 *6:	2401 *	movel %d1,%d2
#pass
