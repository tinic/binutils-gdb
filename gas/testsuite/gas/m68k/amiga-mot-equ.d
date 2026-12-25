#name: Motorola syntax: assignments
#as: --amiga-compat=vasm
#objdump: -st
#target: m68k-*-amigaos*

.*: +file format amiga

SYMBOL TABLE:
00000012 l       \.text      0000 21 last
0000000c l       \.text      0000 21 first
00000012 l       \.text      0000 21 here
00001234 g       \*ABS\*      0000 02 public
00005678 g       \*ABS\*      0000 02 shown

Contents of section \.text:
 0000 0304050a 0f010203 00060003 00000000 .*
 0010 00000006 36280008 .*
