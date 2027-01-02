#name: Motorola syntax: compare an address register with zero, PhxAss
#source: amiga-mot-cmpa.s
#as: --amiga-compat=phxass -m68020
#objdump: -s -j .text
#target: m68k-*-amigaos*

.*: +file format amiga

Contents of section \.text:
 0000 4a884a89 4a8ab6fc 0004.*
