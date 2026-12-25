#name: Motorola syntax: conditions
#as: --amiga-compat=vasm
#objdump: -s
#target: m68k-*-amigaos*
#warning_output: amiga-mot-cond.l

.*: +file format amiga

Contents of section \.text:
 0000 01020304 05060708 090a0b0c 60020001 .*
 0010 79004e71 .*
