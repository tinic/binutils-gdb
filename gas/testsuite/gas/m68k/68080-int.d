#name: 68080 integer instructions
#as: -m68080
#objdump: -d -m m68k:68080

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	0e90 0010 *	movexl a0@,d0
 *4:	0e58 b010 *	movexw a0@\+,a3
 *8:	0e88 9010 *	movexl a0,a1
 *c:	0ea8 0810 0004 *	movexl d0,a0@\(4\)
 *12:	7141 *	\.short (0x)?7141[^,]*
 *14:	0e90 1010 *	movexl a0@,d1
 *18:	0e10 0051 *	move2b a0@,d0,d1
 *1c:	0e50 0851 *	move2w d0,d1,a0@
 *20:	0e98 9291 *	move2l a0@\+,a1,a2
 *24:	0e58 3013 *	movehw a0@\+,d3
 *28:	0e59 3813 *	movehw d3,a1@\+
 *2c:	0e10 1014 *	movsb a0@,d1
 *30:	0e50 1814 *	movsw d1,a0@
 *34:	7144 *	\.short (0x)?7144[^,]*
 *36:	0e41 2014 *	movsw d1,d2
 *3a:	0e00 1016 *	movzb d0,d1
 *3e:	0e60 1816 *	movzw d1,a0@-
 *42:	0e10 1092 *	movz2b a0@,d1,d2
 *46:	0e58 20d2 *	movz2w a0@\+,d2,d3
 *4a:	0e10 1000 *	movesb a0@,d1
 *4e:	4bc1 *	extubl d1
 *50:	710a *	\.short (0x)?710a[^,]*
 *52:	4dc1 *	extuwl d1
 *54:	f630 0c04 *	touch a0@\(4,d0:l:4\)
 *58:	317d fffb 0008 *	moviwl #-5,a0@\(8\)
 *5e:	7141 *	\.short (0x)?7141[^,]*
 *60:	323d 0005 *	moviwl #5,d1
 *64:	57c8 ff9b *	dbeql d0,(0x)?0[^,]*
 *68:	51c9 ff97 *	dbfl d1,(0x)?0[^,]*
 *6c:	7145 *	\.short (0x)?7145[^,]*
 *6e:	56c9 ff91 *	dbnel d1,(0x)?0[^,]*
 *72:	56c9 ff8c *	dbne d1,(0x)?0[^,]*
 *76:	f248 0001 ff87 *	fdbeql d0,(0x)?0[^,]*
 *7c:	6682 *	bnes (0x)?0[^,]*
 *7e:	6080 *	bras (0x)?0[^,]*
 *80:	6166 *	bsrs (0x)?e8[^,]*
 *82:	674b *	beqs2 (0x)?14e[^,]*
[ 	]*\.\.\.
 *e8:	6064 *	bras (0x)?14e[^,]*
[ 	]*\.\.\.
 *14e:	6098 *	bras (0x)?e8[^,]*
[ 	]*\.\.\.
 *168:	4e71 *	nop
 *16a:	67fd *	beqs2 (0x)?e8[^,]*
#pass
