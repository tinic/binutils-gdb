#name: WarpOS fixed text address coinciding with alignment after startup
#source: warpos-a.s
#source: warpos-b.s
#ld: -e _start -T warpos-fixed.ld -Ttext 0x10
#objdump: -rs
#target: powerpc-*-warpos*

# Create .startup first.  Its four bytes would naturally align the PPC
# text to 0x10, but -Ttext requests a fixed image.  The reader numbers
# hunks consecutively, so check the addresses in the words themselves:
# _start is 0x10, value is 0x2c, and no loader relocations are needed.

.*: +file format amiga
Contents of section \.text:
 +0+ 0000802c .*
Contents of section \.text:
 +0+4 4800000d 48000009 0000800c 4bfffff4 .*
 +0+14 4e800020 00000030 00000010 .*
Contents of section \.data:
 +0+20 00000014 .*
#pass
