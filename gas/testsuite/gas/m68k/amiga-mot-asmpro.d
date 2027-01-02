#name: Motorola syntax: ASM-Pro directives
#as: --amiga-compat=vasm
#objdump: -s -j .data -j dates
#target: m68k-*-amigaos*

.*: +file format amiga

Contents of section \.data:
 0000 00112233 00446f6e 63656561 63686561 .*
 0010 63686561 63686561 63680305 .*
Contents of section dates:
 0000 [0-9a-f]{4}2d[0-9a-f]{2} [0-9a-f]{4}2d[0-9a-f]{2} [0-9a-f]{6}2d [0-9a-f]{4}2d[0-9a-f]{2} .*
 0010 [0-9a-f]{6}2d [0-9a-f]{4}2d[0-9a-f]{2} [0-9a-f]{6}2e [0-9a-f]{4}2e[0-9a-f]{2} .*
 0020 [0-9a-f]{6}3a [0-9a-f]{4}3a[0-9a-f]{2} [0-9a-f]{2}dead00 .*
