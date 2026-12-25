; Coprocessors and privileged registers.
	section	.text,code
	machine	68030
	fpu	1
value	equ.x	1.5
list	freg	fp2-fp4
	fmove.x	#1.5,fp0
	fmove.x	#value,fp1
	fmove.s	#$.3f800000,fp2
	fmove.d	#$.3ff80000.00000000,fp3
	fmove.l	#3,fp4
	fmovem.x	list,-(sp)
	fmovem.x	(sp)+,fp2/fp3/fp4
	fmovem.l	fpcr/fpsr,-(sp)
	fmove.p	fp0,(a0){3}
	fmove	fpcr,d0
	pmove	tc,(a0)
	pmove	mmusr,(a0)
	machine	68040
	movec	tc,d0
	pflusha
