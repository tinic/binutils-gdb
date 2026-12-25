#name: byte displacement after a relaxed operand
#as: -m68000
#objdump: -s -r -j .text

.*: +file format .*

RELOCATION RECORDS FOR \[\.text\]:
OFFSET +TYPE +VALUE.*
0*05 (R_68K_8|RELOC8) +ext


Contents of section \.text:
 0000 11ba000a 000011ba 000400fb 4e71.*
