#name: two displacements after a relaxed operand
#as: -m68020
#objdump: -s -r -j .text

.*: +file format .*

RELOCATION RECORDS FOR \[\.text\]:
OFFSET +TYPE +VALUE.*
0*06 (R_68K_32|RELOC32) +ext1
0*0a (R_68K_32|RELOC32) +ext2


Contents of section \.text:
 0000 31ba002a 01370000 00000000 00004e71 .*
 0010 31ba001a 01271234 12345678 4e7131bb .*
 0020 000c0137 12345678 12345679 4e71.*
