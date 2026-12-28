#name: disassemble a last word that needs a second one
#objdump: -D -j .text -j .data

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	4e71 *	nop
 *2:	a000 *	\.short 0xa000

Disassembly of section \.data:

[0-9a-f]+ <\.data>:
 *[0-9a-f]+:	4e71 *	nop
 *[0-9a-f]+:	f200 *	\.short 0xf200
#pass
