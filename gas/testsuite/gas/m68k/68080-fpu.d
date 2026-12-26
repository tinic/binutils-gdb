#name: 68080 floating-point forms
#as: -m68080
#objdump: -d -m m68k:68080

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	f200 54a2 *	faddd d0,%?fp1
 *4:	f200 00a2 *	faddx %?fp0,%?fp1
 *8:	7144 *	\.short (0x)?7144[^,]*
 *a:	f201 4122 *	faddl d1,%?fp2
 *e:	7740 *	\.short (0x)?7740[^,]*
 *10:	f210 44a2 *	fadds a0@,%?fp1
 *14:	7750 *	\.short (0x)?7750[^,]*
 *16:	f210 44a2 *	fadds a0@,%?fp1
 *1a:	7171 *	\.short (0x)?7171[^,]*
 *1c:	f200 00a2 *	faddx %?fp0,%?fp1
 *20:	7141 *	\.short (0x)?7141[^,]*
 *22:	f200 0522 *	faddx %?fp1,%?fp2
 *26:	7780 *	\.short (0x)?7780[^,]*
 *28:	f23c 50a2 0005 *	faddw #5,%?fp1
 *2e:	7740 *	\.short (0x)?7740[^,]*
 *30:	f200 00a8 *	fsubx %?fp0,%?fp1
 *34:	7144 *	\.short (0x)?7144[^,]*
 *36:	f200 00a8 *	fsubx %?fp0,%?fp1
 *3a:	7754 *	\.short (0x)?7754[^,]*
 *3c:	f200 54a0 *	fdivd d0,%?fp1
 *40:	7f7d *	\.short (0x)?7f7d[^,]*
 *42:	f200 1fa3 *	fmulx %?fp7,%?fp7
 *46:	7d54 *	\.short (0x)?7d54[^,]*
 *48:	f204 51a3 *	fmulw d4,%?fp3
 *4c:	7740 *	\.short (0x)?7740[^,]*
 *4e:	f200 00a7 *	fsglmulx %?fp0,%?fp1
 *52:	7750 *	\.short (0x)?7750[^,]*
 *54:	f200 00a4 *	fsgldivx %?fp0,%?fp1
 *58:	7741 *	\.short (0x)?7741[^,]*
 *5a:	f200 54e2 *	fsaddd d0,%?fp1
 *5e:	7740 *	\.short (0x)?7740[^,]*
 *60:	f200 00e7 *	fdmulx %?fp0,%?fp1
 *64:	f200 5480 *	fmoved d0,%?fp1
 *68:	f200 7480 *	fmoved %?fp1,d0
 *6c:	7141 *	\.short (0x)?7141[^,]*
 *6e:	f210 5480 *	fmoved a0@,%?fp1
 *72:	7144 *	\.short (0x)?7144[^,]*
 *74:	f204 5180 *	fmovew d4,%?fp3
 *78:	7141 *	\.short (0x)?7141[^,]*
 *7a:	f200 0080 *	fmovex %?fp0,%?fp1
 *7e:	7145 *	\.short (0x)?7145[^,]*
 *80:	f200 0500 *	fmovex %?fp1,%?fp2
 *84:	7144 *	\.short (0x)?7144[^,]*
 *86:	f210 6880 *	fmovex %?fp1,a0@
 *8a:	7141 *	\.short (0x)?7141[^,]*
 *8c:	f210 4880 *	fmovex a0@,%?fp1
 *90:	7144 *	\.short (0x)?7144[^,]*
 *92:	f210 7480 *	fmoved %?fp1,a0@
 *96:	7141 *	\.short (0x)?7141[^,]*
 *98:	f201 6000 *	fmovel %?fp0,d1
 *9c:	7144 *	\.short (0x)?7144[^,]*
 *9e:	f210 6080 *	fmovel %?fp1,a0@
 *a2:	7145 *	\.short (0x)?7145[^,]*
 *a4:	f201 4144 *	fdmovel d1,%?fp2
 *a8:	7144 *	\.short (0x)?7144[^,]*
 *aa:	f200 0540 *	fsmovex %?fp1,%?fp2
 *ae:	7141 *	\.short (0x)?7141[^,]*
 *b0:	f200 051a *	fnegx %?fp1,%?fp2
 *b4:	7145 *	\.short (0x)?7145[^,]*
 *b6:	f200 049a *	fnegx %?fp1,%?fp1
 *ba:	f200 5498 *	fabsd d0,%?fp1
 *be:	7145 *	\.short (0x)?7145[^,]*
 *c0:	f200 0518 *	fabsx %?fp1,%?fp2
 *c4:	7143 *	\.short (0x)?7143[^,]*
 *c6:	f200 0384 *	fsqrtx %?fp0,%?fp7
 *ca:	7141 *	\.short (0x)?7141[^,]*
 *cc:	f200 0081 *	fintx %?fp0,%?fp1
 *d0:	7144 *	\.short (0x)?7144[^,]*
 *d2:	f200 0083 *	fintrzx %?fp0,%?fp1
 *d6:	7144 *	\.short (0x)?7144[^,]*
 *d8:	f200 0538 *	fcmpx %?fp1,%?fp2
 *dc:	7141 *	\.short (0x)?7141[^,]*
 *de:	f200 08b8 *	fcmpx %?fp2,%?fp1
 *e2:	7145 *	\.short (0x)?7145[^,]*
 *e4:	f200 043a *	ftstx %?fp1
 *e8:	7145 *	\.short (0x)?7145[^,]*
 *ea:	f201 403a *	ftstl d1
 *ee:	f200 7801 *	fmoverzb %?fp0,d0
 *f2:	f200 7001 *	fmoverzw %?fp0,d0
 *f6:	f200 6001 *	fmoverzl %?fp0,d0
 *fa:	7145 *	\.short (0x)?7145[^,]*
 *fc:	f201 6001 *	fmoverzl %?fp0,d1
 *100:	f200 6003 *	fmoveurzl %?fp0,d0
 *104:	7145 *	\.short (0x)?7145[^,]*
 *106:	f203 7900 *	fmoveb %?fp2,d3
 *10a:	7145 *	\.short (0x)?7145[^,]*
 *10c:	f203 7100 *	fmovew %?fp2,d3
 *110:	7145 *	\.short (0x)?7145[^,]*
 *112:	f203 6100 *	fmovel %?fp2,d3
 *116:	7145 *	\.short (0x)?7145[^,]*
 *118:	f203 6500 *	fmoves %?fp2,d3
 *11c:	7145 *	\.short (0x)?7145[^,]*
 *11e:	f203 7500 *	fmoved %?fp2,d3
 *122:	7145 *	\.short (0x)?7145[^,]*
 *124:	f202 5980 *	fmoveb d2,%?fp3
 *128:	7145 *	\.short (0x)?7145[^,]*
 *12a:	f202 5180 *	fmovew d2,%?fp3
 *12e:	7145 *	\.short (0x)?7145[^,]*
 *130:	f202 4180 *	fmovel d2,%?fp3
 *134:	7145 *	\.short (0x)?7145[^,]*
 *136:	f202 4580 *	fmoves d2,%?fp3
 *13a:	7145 *	\.short (0x)?7145[^,]*
 *13c:	f202 5580 *	fmoved d2,%?fp3
 *140:	f205 7580 *	fmoved %?fp3,d5
#pass
