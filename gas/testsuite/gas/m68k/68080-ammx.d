#name: 68080 AMMX instructions
#as: -m68080
#objdump: -d -m m68k:68080

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	fe12 d210 *	paddb a2@,%?e5,d2
 *4:	fe45 3910 *	paddb d5,d3,%?e17
 *8:	ffd8 8611 *	paddw b0@\+,%?e16,%?e14
 *c:	fe41 f911 *	paddw d1,%?e7,%?e17
 *10:	ffeb 7e12 0004 *	psubb b3@\(4\),%?e15,%?e22
 *16:	fec7 5012 *	psubb d7,%?e13,%?e8
 *1a:	fe38 5a13 1234 *	psubw (0x)?1234[^,]*,d5,%?e2
 *20:	fe0a 8113 *	psubw %?e2,%?e0,d1
 *24:	feef c414 0bb8 *	paddusb sp@\(3000\),%?e20,%?e12
 *2a:	fe84 0814 *	paddusb d4,%?e8,%?e0
 *2e:	fe1f 8215 *	paddusw sp@\+,%?e0,d2
 *32:	fe75 d215 7c06 *	paddusw a5@\(6,d7:l:4\),%?e5,%?e10
 *38:	ffc7 5816 *	psubusb %?e15,%?e13,%?e16
 *3c:	fe45 9916 *	psubusb d5,%?e1,%?e17
 *40:	fef2 0317 0206 *	psubusw a2@\(6,d0:w:2\),%?e8,%?e11
 *46:	ffe8 f217 0bb8 *	psubusw b0@\(3000\),%?e23,%?e10
 *4c:	ffd9 b118 *	pmul88 b1@\+,%?e19,%?e9
 *50:	feb8 4c18 1234 *	pmul88 (0x)?1234[^,]*,%?e12,%?e4
 *56:	ffed 1719 ffec *	pmula b5@\(-20\),%?e9,%?e15
 *5c:	feae 3119 ffec *	pmula a6@\(-20\),%?e11,d1
 *62:	ff77 251a 0206 *	pmulh b7@\(6,d0:w:2\),d2,%?e13
 *68:	ff8a 3c1a *	pmulh %?e18,%?e11,%?e4
 *6c:	ffc3 471b *	pmull %?e11,%?e12,%?e15
 *70:	ff4e 301b *	pmull %?e22,d3,%?e8
 *74:	fe6c 7209 ffec *	por a4@\(-20\),d7,%?e10
 *7a:	ff02 ff09 *	por %?e10,%?e7,%?e7
 *7e:	fe38 9508 1234 *	pand (0x)?1234[^,]*,%?e1,d5
 *84:	fff1 6a08 0206 *	pand b1@\(6,d0:w:2\),%?e14,%?e18
 *8a:	fe0d c20a *	peor %?e5,%?e4,d2
 *8e:	fef9 870a 1234 *	peor (0x)?12345678[^,]*,%?e16,%?e15
 *94:	5678 *
 *96:	fee6 140b *	pandn a6@-,%?e9,%?e12
 *9a:	fed5 970b *	pandn a5@,%?e17,%?e15
 *9e:	feb9 ff0c 1234 *	pavgb (0x)?12345678[^,]*,%?e23,%?e7
 *a4:	5678 *
 *a6:	fe0a 600c *	pavgb %?e2,d6,d0
 *aa:	ff19 a920 *	pcmpeqb b1@\+,%?e2,%?e1
 *ae:	fe02 2820 *	pcmpeqb d2,d2,%?e0
 *b2:	fe79 bf21 1234 *	pcmpeqw (0x)?12345678[^,]*,%?e3,%?e23
 *b8:	5678 *
 *ba:	fe5f 5f21 *	pcmpeqw sp@\+,d5,%?e23
 *be:	fe4c 6122 *	pcmphib %?e4,d6,%?e9
 *c2:	ffec 2d22 0bb8 *	pcmphib b4@\(3000\),%?e10,%?e21
 *c8:	fe9e 9323 *	pcmphiw a6@\+,%?e17,d3
 *cc:	ffb0 9e23 3006 *	pcmphiw b0@\(6,d3:w\),%?e17,%?e6
 *d2:	fe23 a529 *	bsel a3@-,%?e2,d5
 *d6:	fe5a 7029 *	bsel a2@\+,d7,%?e8
 *da:	fff3 162c 0320 *	pcmpgeb b3@\(12c,d0:w:2\),%?e9,%?e14
 *e0:	012c *
 *e2:	fecd 992c *	pcmpgeb %?e5,%?e17,%?e17
 *e6:	fe4d 8e2d *	pcmpgew %?e5,%?e0,%?e22
 *ea:	fe61 522d *	pcmpgew a1@-,d5,%?e10
 *ee:	ffd8 f82e *	pcmpgtb b0@\+,%?e23,%?e16
 *f2:	fe57 082e *	pcmpgtb sp@,d0,%?e16
 *f6:	ff9b 972f *	pcmpgtw b3@\+,%?e17,d7
 *fa:	fe85 7f2f *	pcmpgtw d5,%?e15,%?e7
 *fe:	fe79 9c30 1234 *	pminsb (0x)?12345678[^,]*,%?e1,%?e20
 *104:	5678 *
 *106:	ff68 a030 ffec *	pminsb b0@\(-20\),%?e2,%?e8
 *10c:	fe05 0431 *	pminsw d5,d0,d4
 *110:	fe71 8131 ae06 *	pminsw a1@\(6,a2:l:8\),%?e0,%?e9
 *116:	feb9 9a32 1234 *	pminub (0x)?12345678[^,]*,%?e17,%?e2
 *11c:	5678 *
 *11e:	ff54 f532 *	pminub b4@,%?e7,%?e13
 *122:	ffd9 2d33 *	pminuw b1@\+,%?e10,%?e21
 *126:	ffb4 3133 7d20 *	pminuw b4@\(12c,d7:l:4\),%?e11,d1
 *12c:	012c *
 *12e:	fef9 8434 1234 *	pmaxsb (0x)?12345678[^,]*,%?e16,%?e12
 *134:	5678 *
 *136:	feb8 8e34 1234 *	pmaxsb (0x)?1234[^,]*,%?e16,%?e6
 *13c:	fe91 a035 *	pmaxsw a1@,%?e18,d0
 *140:	fe40 bf35 *	pmaxsw d0,%?e3,%?e23
 *144:	ffdd 3936 *	pmaxub b5@\+,%?e11,%?e17
 *148:	ffcf 2936 *	pmaxub %?e23,%?e10,%?e17
 *14c:	fe4f 9337 *	pmaxuw %?e7,%?e1,%?e11
 *150:	fec0 7337 *	pmaxuw d0,%?e15,%?e11
 *154:	ff86 4d38 *	lslq %?e14,%?e12,%?e5
 *158:	fef8 bc38 1234 *	lslq (0x)?1234[^,]*,%?e19,%?e20
 *15e:	fec0 3c39 *	lsrq d0,%?e11,%?e20
 *162:	fe47 0d39 *	lsrq d7,d0,%?e21
 *166:	ff43 2e1c *	bflyb %?e11,d2,%?e22,%?e23
 *16a:	ffcc 2e1d *	bflyw %?e20,%?e10,%?e22,%?e23
 *16e:	fe48 0e02 *	transhi %?e0-%?e3,%?e22,%?e23
 *172:	fe48 0e03 *	translo %?e0-%?e3,%?e22,%?e23
 *176:	fe08 0a2a *	minterm %?e0-%?e3,%?e2
 *17a:	fe76 0d28 0320 *	c2p a6@\(12c,d0:w:2\),%?e21
 *180:	012c *
 *182:	fe71 0a01 ae06 *	load a1@\(6,a2:l:8\),%?e18
 *188:	fe39 1501 1234 *	loadi (0x)?12345678[^,]*,d5
 *18e:	5678 *
 *190:	ff07 9004 *	store %?e1,%?e15
 *194:	fe0c b104 *	storei %?e3,%?e4
 *198:	ff9e de24 *	storec %?e21,%?e6,b6@\+
 *19c:	fe79 6d05 1234 *	storem d6,%?e21,(0x)?12345678[^,]*
 *1a2:	5678 *
 *1a4:	fe29 f325 0bb8 *	storeilm %?e7,d3,a1@\(3000\)
 *1aa:	ff33 5c26 7d20 *	storem3 d5,%?e4,b3@\(12c,d7:l:4\)
 *1b0:	012c *
 *1b2:	fff3 6f06 3120 *	packuswb %?e14,%?e23,b3@\(12c,d3:w\)
 *1b8:	012c *
 *1ba:	ff8c 6c07 *	pack3216 %?e14,%?e4,%?e20
 *1be:	ffbf 8902 2676 *	vperm #0x267671b4,%?e10,%?e16,%?e1
 *1c4:	71b4 *
 *1c6:	fe21 e81c *	bflyb a1@-,%?e6,%?e0,%?e1
 *1ca:	fe04 a81d *	bflyw d4,%?e2,%?e0,%?e1
 *1ce:	fe39 081e 1234 *	unpack1632 (0x)?12345678[^,]*,%?e0,%?e1
 *1d4:	5678 *
 *1d6:	ff0c 0802 *	transhi %?e20-%?e23,%?e0,%?e1
 *1da:	ff0c 0803 *	translo %?e20-%?e23,%?e0,%?e1
 *1de:	ff4c 0e2a *	minterm %?e20-%?e23,%?e22
 *1e2:	fe79 0828 1234 *	c2p (0x)?12345678[^,]*,%?e16
 *1e8:	5678 *
 *1ea:	fe38 0601 1234 *	load (0x)?1234[^,]*,d6
 *1f0:	ff31 1f01 af20 *	loadi b1@\(12c,a2:l:8\),%?e7
 *1f6:	012c *
 *1f8:	ff89 6004 *	store %?e14,%?e17
 *1fc:	fe38 f104 1234 *	storei %?e7,(0x)?1234[^,]*
 *202:	ffa8 3a24 0004 *	storec %?e11,%?e2,b0@\(4\)
 *208:	fe38 5b05 1234 *	storem d5,%?e3,(0x)?1234[^,]*
 *20e:	fe8a 0125 *	storeilm %?e8,d1,%?e2
 *212:	feb2 2626 3120 *	storem3 %?e10,d6,a2@\(12c,d3:w\)
 *218:	012c *
 *21a:	fe30 8006 7d20 *	packuswb %?e0,d0,a0@\(12c,d7:l:4\)
 *220:	012c *
 *222:	fe78 1f07 1234 *	pack3216 d1,%?e23,(0x)?1234[^,]*
 *228:	ffff 0d09 fce2 *	vperm #0xfce21845,%?e17,%?e8,%?e21
 *22e:	1845 *
 *230:	ff47 041e *	unpack1632 %?e15,%?e12,%?e13
 *234:	fe10 0101 *	load a0@,d1
 *238:	fe07 0101 *	load d7,d1
 *23c:	fe0f 0101 *	load %?e7,d1
 *240:	ff00 0101 *	load %?e8,d1
 *244:	ff08 0101 *	load %?e16,d1
 *248:	fe19 0901 *	load a1@\+,%?e1
 *24c:	ff61 0101 *	load b1@-,%?e9
 *250:	ff6a 0f01 0004 *	load b2@\(4\),%?e23
 *256:	ff33 0101 3206 *	load b3@\(6,d3:w:2\),d1
 *25c:	fe30 0101 3f20 *	load a0@\(12c,d3:l:8\),d1
 *262:	012c *
 *264:	fe38 0101 1234 *	load (0x)?1234[^,]*,d1
 *26a:	fe39 0101 1234 *	load (0x)?12345678[^,]*,d1
 *270:	5678 *
 *272:	fe3c 0101 ffff *	load #0xfffffffffffffffb,d1
 *278:	ffff ffff fffb *
 *27e:	fe3c 0101 1234 *	load #0x123456789abcdef0,d1
 *284:	5678 9abc def0 *
 *28a:	ff3c 0101 1234 *	loadw #4660,d1
 *290:	fe3c 1210 0000 *	paddb #0x0000000000000001,d1,d2
 *296:	0000 0000 0001 *
 *29c:	fe3c 1238 0000 *	lslq #0x0000000000000003,d1,d2
 *2a2:	0000 0000 0003 *
 *2a8:	fe3c 1238 0000 *	lslq #0x0000000000000003,d1,d2
 *2ae:	0000 0000 0003 *
 *2b4:	fe10 0126 *	storem3 d0,#1,a0@
 *2b8:	fe10 0326 *	storem3 d0,#3,a0@
 *2bc:	ff18 0004 *	store d0,b0@\+
#pass
