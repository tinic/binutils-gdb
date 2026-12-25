#name: movep with a displacement not known yet
#as: -m68000
#objdump: -dr

.*: +file format .*

Disassembly of section .text:

0+ <.*>:
   0:	0308 0006      	movepw %?a0@\(6\),%?d1
   4:	03c8 0008      	movepl %?d1,%?a0@\(8\)
   8:	0308 0002      	movepw %?a0@\(2\),%?d1
   c:	0308 0004      	movepw %?a0@\(4\),%?d1
  10:	0308 0000      	movepw %?a0@\(0\),%?d1
			12: (R_68K_16|RELOC16)	ext
  14:	03c8 0000      	movepl %?d1,%?a0@\(0\)
			16: (R_68K_16|RELOC16)	ext

0+18 <a>:
  18:	4e71           	nop

0+1a <b>:
  1a:	4e71           	nop
