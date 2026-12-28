#name: WarpOS branches to absolute and missing weak symbols
#source: warpos-weak.s
#ld: -e _start --defsym abs=0x1000 --defsym odd=3 --defsym neg=8
#objdump: -fs
#target: powerpc-*-warpos*

# Only the final values of odd+1 and neg-0x2000004 are aligned and in range.
# The weak branches use AA so they refer to address 0 regardless of where
# the loader places the code.  The bl instruction must retain LK too.

.*: +file format amiga
architecture: powerpc:common, .*
#...
Contents of section .text:
 +0+ 48000003 48000002 00000000 48001003 .*
 +0+10 48001006 48001003 48000007 4a000007 .*
 +0+20 00000000 .*
#pass
