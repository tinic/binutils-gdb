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
 *10:	7141[ 	]+.*
 *12:	4cc8 16d5[ 	]+perm #1749,%?a0,%?d1
 *16:	714b[ 	]+.*
 *18:	4cc1 16d5[ 	]+perm #1749,%?d1,%?d1
 *1c:	7148[ 	]+.*
 *1e:	4cc1 26d5[ 	]+perm #1749,%?d1,%?d2
 *22:	7141[ 	]+.*
 *24:	4cc1 26d5[ 	]+perm #1749,%?d1,%?d2
#pass
