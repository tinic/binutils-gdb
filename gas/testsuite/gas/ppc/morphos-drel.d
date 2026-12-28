#objdump: -r -s -j .text
#name: MorphOS DREL suffixes, aliases and addends

.*: +file format elf32-morphos

RELOCATION RECORDS FOR \[\.text\]:
OFFSET   TYPE              VALUE
0+02 R_PPC_MORPHOS_DREL_HA  \.sdata
0+06 R_PPC_MORPHOS_DREL_LO  \.sdata
0+0a R_PPC_MORPHOS_DREL_HI  \.sdata\+0x0+04
0+0e R_PPC_MORPHOS_DREL_HA  \.sdata
0+12 R_PPC_MORPHOS_DREL_LO  \.sdata
0+16 R_PPC_MORPHOS_DREL_HI  \.sdata\+0x0+08
0+18 R_PPC_MORPHOS_DREL  \.sdata\+0x0+0c

Contents of section \.text:
 0000 3c6d0000 80630000 3c800000 3cad0000 .*
 0010 80a50000 3cc00000 00000000 .*
