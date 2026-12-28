#name: WarpOS PC-relative exception table references
#source: warpos-eh.s
#ld: -e _start
#objdump: -rs
#target: powerpc-*-warpos*

# The DW.ref and .LDFCM pointers for exception handling must live
# in the code hunk with the exception table that references them.

.*: +file format amiga
#...
RELOCATION RECORDS FOR \[\.text\]:
OFFSET +TYPE +VALUE
0+4 RELOC32 +\.text
0+8 RELOC32 +\.text
0+c RELOC32 +\.text
0+10 RELOC32 +\.text
#...
Contents of section .text:
 +0+ 4e800020 00000000 00000000 00000000 .*
 +0+10 00000000 00000000 ffffffec fffffff0 .*
 +0+20 ffffffe8 ffffffec .*
#pass
