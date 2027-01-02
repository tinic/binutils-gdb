#name: Motorola syntax: compare an address register with zero, PhxAss, 68000
#source: amiga-mot-cmpa.s
#as: --amiga-compat=phxass -m68000
#objdump: -s -j .text
#target: m68k-*-amigaos*

.*: +file format amiga

Contents of section \.text:
 0000 b0fc0000 b2fc0000 b5fc0000 0000b6fc.*
 0010 0004.*
