#name: Motorola syntax: optimization
#as: --amiga-compat=vasm -m68020
#objdump: -d
#target: m68k-*-amigaos*

.*: +file format amiga

Disassembly of section \.text:

00000000 <start>:
   0:	7001           	moveq #1,%d0
   2:	91c8           	subal %a0,%a0
   4:	7402           	moveq #2,%d2
   6:	4842           	swap %d2
   8:	5880           	addql #4,%d0
   a:	5848           	addqw #4,%a0
   c:	43e9 0064      	lea %a1@\(100\),%a1
  10:	45ea fc18      	lea %a2@\(-1000\),%a2
  14:	4a81           	tstl %d1
  16:	4a50           	tstw %a0@
  18:	c07c 00ff      	andw #255,%d0
  1c:	5888           	addql #4,%a0
  1e:	45d1           	lea %a1@,%a2
  20:	2692           	movel %a2@,%a3@
  22:	2752 0004      	movel %a2@,%a3@\(4\)
  26:	4250           	clrw %a0@
  28:	3038 1234      	movew 1234 <far\+0x1152>,%d0
  2c:	303a ffd2      	movew %pc@\(0 <start>\),%d0
  30:	43fa ffce      	lea %pc@\(0 <start>\),%a1
  34:	4eba ffca      	jsr %pc@\(0 <start>\)
  38:	4efa ffc6      	jmp %pc@\(0 <start>\)
  3c:	6008           	bras 46 <near>
  3e:	6000 0006      	braw 46 <near>
  42:	6002           	bras 46 <near>
  44:	4e71           	nop

00000046 <near>:
  46:	6100 009a      	bsrw e2 <far>
  4a:	6700 0096      	beqw e2 <far>
  4e:	6000 0002      	braw 52 <next>

00000052 <next>:
  52:	203c 0000 009c 	movel #156,%d0
  58:	4cd8 0001      	moveml %a0@\+,%d0
  5c:	e348           	lslw #1,%d0
  5e:	7604           	moveq #4,%d3
	\.\.\.

000000e2 <far>:
  e2:	4e75           	rts
  e4:	203c 0000 0001 	movel #1,%d0
  ea:	7001           	moveq #1,%d0
  ec:	20bc 0000 0000 	movel #0,%a0@
  f2:	4e71           	nop
