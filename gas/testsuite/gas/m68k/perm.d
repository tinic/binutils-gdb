#name: Apollo 68080 perm
#as: -m68080
#objdump: -dr -m m68k:68080

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	4cc0 0688 *	perm #1672,%d0,%d0
 *4:	4cc9 2000 *	perm #0,%a1,%d2
 *8:	4ccb cfff *	perm #4095,%a3,%a4
 *c:	4cc7 8123 *	perm #291,%d7,%a0
 *10:	7141 4cc8 16d5 *	perm #1749,%a0,%e1
 *16:	714b 4cc1 16d5 *	perm #1749,%e9,%e17
 *1c:	7148 4cc1 26d5 *	perm #1749,%e9,%d2
 *22:	7141 4cc1 26d5 *	perm #1749,%d1,%e2
#pass
