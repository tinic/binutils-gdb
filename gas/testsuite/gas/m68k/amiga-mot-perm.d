#name: Amiga 68080 PERM selectors and registers
#as: --amiga-mot -m68080
#objdump: -d --architecture=m68k:68080
#target: m68k-*-amigaos*

.*: +file format amiga

Disassembly of section \.text:

0+ <start>:
 +0:	4cc0 0688 +	perm #1672,d0,d0
 +4:	4cc9 2000 +	perm #0,a1,d2
 +8:	4ccb cfff +	perm #4095,a3,a4
 +c:	4cc7 8001 +	perm #1,d7,a0
