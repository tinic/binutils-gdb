; Floating-point expressions.
	section	.text,code
	fpu	1
	dc.s	0.02*4,(1+2.5)*2,-(1.5)
	dc.s	1+2.5*2, 7/2, 10-2.5-1
	dc.d	3.1415/4,1/3
	dc.x	0.02*4
	dc.p	1/4
	dc.s	$3f800000,$10
half	=	0.5
third	equ	half/3*2
count	=	7/2
	dc.s	half,half*count,third
	dc.w	count
value	set	1.5
	dc.s	value
value	set	value*2
	dc.s	value
a	fequ.s	0.25
b	fequ	3
c	equ.d	a*b
	dc.s	a,b,c
	dcb.s	count-1,half*3
	fmove.d	#2*3.1415927,fp2
	fcmp.s	#0.02*8,fp0
	fmove.s	#(count+2)/2,fp0
	fadd	#half*3,fp1
	fmove.w	#7/2,fp0
	fmove.l	#count*2,fp0
