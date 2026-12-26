#name: 68080 floating-point forms
#as: -m68080
#objdump: -d -m m68k:68080

.*: +file format .*

Disassembly of section \.text:

0+ <\.text>:
 *0:	f200 54a2 *	faddd %d0,%fp1
 *4:	f200 00a2 *	faddx %fp0,%fp1
 *8:	7144 f201 4122 *	faddl %e1,%fp2
 *e:	7740 f210 44a2 *	fadds %a0@,%fp1,%fp2
 *14:	7750 f210 44a2 *	fadds %a0@,%fp1,%e2
 *1a:	7171 f200 00a2 *	faddx %fp0,%e1,%e9
 *20:	7141 f200 0522 *	faddx %fp1,%e2
 *26:	7780 f23c 50a2 *	faddw #5,%fp1,%fp2
 *2c:	0005 *
 *2e:	7740 f200 00a8 *	fsubx %fp0,%fp1,%fp2
 *34:	7144 f200 00a8 *	fsubx %e0,%fp1
 *3a:	7754 f200 54a0 *	fdivd %e0,%fp1,%e2
 *40:	7f7d f200 1fa3 *	fmulx %e23,%e7,%e8
 *46:	7d54 f204 51a3 *	fmulw %e4,%fp3,%e5
 *4c:	7740 f200 00a7 *	fsglmulx %fp0,%fp1,%fp2
 *52:	7750 f200 00a4 *	fsgldivx %fp0,%fp1,%e2
 *58:	7741 f200 54e2 *	fsaddd %d0,%e1,%e2
 *5e:	7740 f200 00e7 *	fdmulx %fp0,%fp1,%fp2
 *64:	f200 5480 *	fmoved %d0,%fp1
 *68:	f200 7480 *	fmoved %fp1,%d0
 *6c:	7141 f210 5480 *	fmoved %a0@,%e1
 *72:	7144 f204 5180 *	fmovew %e4,%fp3
 *78:	7141 f200 0080 *	fmovex %fp0,%e1
 *7e:	7145 f200 0500 *	fmovex %e1,%e2
 *84:	7144 f210 6880 *	fmovex %e1,%a0@
 *8a:	7141 f210 4880 *	fmovex %a0@,%e1
 *90:	7144 f210 7480 *	fmoved %e1,%a0@
 *96:	7141 f201 6000 *	fmovel %fp0,%e1
 *9c:	7144 f210 6080 *	fmovel %e1,%a0@
 *a2:	7145 f201 4144 *	fdmovel %e1,%e2
 *a8:	7144 f200 0540 *	fsmovex %e1,%fp2
 *ae:	7141 f200 051a *	fnegx %fp1,%e2
 *b4:	7145 f200 049a *	fnegx %e1,%e1
 *ba:	f200 5498 *	fabsd %d0,%fp1
 *be:	7145 f200 0518 *	fabsx %e1,%e2
 *c4:	7143 f200 0384 *	fsqrtx %fp0,%e23
 *ca:	7141 f200 0081 *	fintx %fp0,%e1
 *d0:	7144 f200 0083 *	fintrzx %e0,%fp1
 *d6:	7144 f200 0538 *	fcmpx %e1,%fp2
 *dc:	7141 f200 08b8 *	fcmpx %fp2,%e1
 *e2:	7145 f200 043a *	ftstx %e1
 *e8:	7145 f201 403a *	ftstl %e1
 *ee:	f200 7801 *	fmoverzb %fp0,%d0
 *f2:	f200 7001 *	fmoverzw %fp0,%d0
 *f6:	f200 6001 *	fmoverzl %fp0,%d0
 *fa:	7145 f201 6001 *	fmoverzl %e0,%e1
 *100:	f200 6003 *	fmoveurzl %fp0,%d0
 *104:	7145 f203 7900 *	fstoreib %e2,%e3
 *10a:	7145 f203 7100 *	fstoreiw %e2,%e3
 *110:	7145 f203 6100 *	fstoreil %e2,%e3
 *116:	7145 f203 6500 *	fstoreis %e2,%e3
 *11c:	7145 f203 7500 *	fstoreid %e2,%e3
 *122:	7145 f202 5980 *	floadib %e2,%e3
 *128:	7145 f202 5180 *	floadiw %e2,%e3
 *12e:	7145 f202 4180 *	floadil %e2,%e3
 *134:	7145 f202 4580 *	floadis %e2,%e3
 *13a:	7145 f202 5580 *	floadid %e2,%e3
 *140:	f205 7580 *	fmoved %fp3,%d5
#pass
