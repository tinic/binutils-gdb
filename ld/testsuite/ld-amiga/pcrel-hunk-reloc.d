#name: Amiga pc-relative reference into another hunk, left to the loader
#source: pcrel-hunk.s
#ld: -e _start -amiga-pcrel32-reloc
#target: m68k-*-amigaos*
#objdump: -sr

.*: +file format amiga

RELOCATION RECORDS FOR \[\.text\]:
OFFSET +TYPE +VALUE
00000004 RELRELOC32 +\.data


Contents of section \.text:
 0000 41fb0170 00000002 4e750000 .*
Contents of section \.data:
#pass
