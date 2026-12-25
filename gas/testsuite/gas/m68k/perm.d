#name: Apollo 68080 perm
#as: -m68080
#objdump: -dr -m m68k:68080

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	4cc0 0688[ 	]+perm #1672,%?d0,%?d0
 *4:	4cc9 2000[ 	]+perm #0,%?a1,%?d2
 *8:	4ccb cfff[ 	]+perm #4095,%?a3,%?a4
 *c:	4cc7 8123[ 	]+perm #291,%?d7,%?a0
#pass
