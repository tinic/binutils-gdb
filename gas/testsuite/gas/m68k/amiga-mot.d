#name: Amiga Motorola structure offsets without emission or padding
#as: --amiga-mot -m68030
#objdump: -s -j .text
#target: m68k-*-amigaos*

.*: +file format amiga

Contents of section .text:
 0000 00000001 00050009 000c0014 002a002b .*
 0010 00100020 000d0021 001e4e71 4e714e71 .*
 0020 202d0000 20350170 00000000 .*
