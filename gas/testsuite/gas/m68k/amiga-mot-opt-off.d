#name: Motorola syntax: --amiga-no-opt
#source: amiga-mot-opt.s
#as: --amiga-compat=vasm --amiga-no-opt -m68020
#objdump: -d
#target: m68k-*-amigaos*

.*: +file format amiga

Disassembly of section \.text:

00000000 <start>:
   0:	203c 0000 0001 	movel #1,%d0
   6:	207c 0000 0000 	moveal #0,%a0
   c:	243c 0002 0000 	movel #131072,%d2
  12:	d0bc 0000 0004 	addl #4,%d0
  18:	d0fc 0004      	addaw #4,%a0
  1c:	d2fc 0064      	addaw #100,%a1
  20:	95fc 0000 03e8 	subal #1000,%a2
  26:	b2bc 0000 0000 	cmpl #0,%d1
  2c:	0c50 0000      	cmpiw #0,%a0@
  30:	c07c 00ff      	andw #255,%d0
  34:	41e8 0004      	lea %a0@\(4\),%a0
  38:	45e9 0000      	lea %a1@\(0\),%a2
  3c:	276a 0000 0000 	movel %a2@\(0\),%a3@\(0\)
  42:	276a 0000 0004 	movel %a2@\(0\),%a3@\(4\)
  48:	30bc 0000      	movew #0,%a0@
  4c:	3039 0000 1234 	movew 1234 <far\+0x111e>,%d0
  52:	3039 0000 0000 	movew 0 <start>,%d0
  58:	43f9 0000 0000 	lea 0 <start>,%a1
  5e:	4eb9 0000 0000 	jsr 0 <start>
  64:	4ef9 0000 0000 	jmp 0 <start>
  6a:	6000 000a      	braw 76 <near>
  6e:	6000 0006      	braw 76 <near>
  72:	6002           	bras 76 <near>
  74:	4e71           	nop

00000076 <near>:
  76:	6100 009e      	bsrw 116 <far>
  7a:	6700 009a      	beqw 116 <far>
  7e:	6000 0002      	braw 82 <next>

00000082 <next>:
  82:	203c 0000 00a0 	movel #160,%d0
  88:	4cd8 0001      	moveml %a0@\+,%d0
  8c:	e348           	lslw #1,%d0
  8e:	263c 0000 0004 	movel #4,%d3
	\.\.\.

00000116 <far>:
 116:	4e75           	rts
 118:	203c 0000 0001 	movel #1,%d0
 11e:	7001           	moveq #1,%d0
 120:	20bc 0000 0000 	movel #0,%a0@
 126:	4e71           	nop
