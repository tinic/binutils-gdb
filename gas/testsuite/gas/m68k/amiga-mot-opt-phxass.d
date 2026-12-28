#name: Motorola syntax: encodings of PhxAss
#source: amiga-mot-opt.s
#as: --amiga-compat=phxass -m68020
#objdump: -d
#target: m68k-*-amigaos*

.*: +file format amiga

Disassembly of section \.text:

00000000 <start>:
   0:	7001           	moveq #1,%d0
   2:	91c8           	subal %a0,%a0
   4:	243c 0002 0000 	movel #131072,%d2
   a:	5880           	addql #4,%d0
   c:	5848           	addqw #4,%a0
   e:	43e9 0064      	lea %a1@\(100\),%a1
  12:	45ea fc18      	lea %a2@\(-1000\),%a2
  16:	4a81           	tstl %d1
  18:	4a50           	tstw %a0@
  1a:	c07c 00ff      	andw #255,%d0
  1e:	5888           	addql #4,%a0
  20:	45d1           	lea %a1@,%a2
  22:	2692           	movel %a2@,%a3@
  24:	2752 0004      	movel %a2@,%a3@\(4\)
  28:	30bc 0000      	movew #0,%a0@
  2c:	3038 1234      	movew 1234 <far\+0x1154>,%d0
  30:	303a ffce      	movew %pc@\(0 <start>\),%d0
  34:	43fa ffca      	lea %pc@\(0 <start>\),%a1
  38:	61c6           	bsrs 0 <start>
  3a:	60c4           	bras 0 <start>
  3c:	6006           	bras 44 <near>
  3e:	6004           	bras 44 <near>
  40:	6002           	bras 44 <near>
  42:	4e71           	nop

00000044 <near>:
  44:	6100 009a      	bsrw e0 <far>
  48:	6700 0096      	beqw e0 <far>
  4c:	6000 0002      	braw 50 <next>

00000050 <next>:
  50:	203c 0000 009c 	movel #156,%d0
  56:	4cd8 0001      	moveml %a0@\+,%d0
  5a:	e348           	lslw #1,%d0
  5c:	7604           	moveq #4,%d3
	\.\.\.

000000e0 <far>:
  e0:	4e75           	rts
  e2:	7001           	moveq #1,%d0
  e4:	7001           	moveq #1,%d0
  e6:	20bc 0000 0000 	movel #0,%a0@
