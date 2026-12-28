#name: WarpOS fixed address REL32 subtracts the source PC
#source: warpos-b.s
#source: warpos-rel32.s
#ld: -Ttext 0x1000 -e _start --defsym absolute=0x1200
#objdump: -s
#target: powerpc-*-warpos*

# The second input starts at 0x1008.  S + A - P = 0x1204 - 0x100c.

.*: +file format amiga
#...
Contents of section .text:
 +[0-9a-f]+ 48000008 4e800020 60000000 000001f8 .*
 +0+10 ffffeff4 00000000 .*
#pass
