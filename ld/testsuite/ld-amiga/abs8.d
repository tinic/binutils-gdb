#name: Amiga 8-bit references to absolute symbols
#source: abs8.s -m68000
#source: abs8-def.s
#ld: -e _start
#objdump: -s -j .text
#target: m68k-*-amigaos*

.*: +file format amiga

Contents of section .text:
 0000 1230007c 1230007f 1230009c 7c804e75 .*
