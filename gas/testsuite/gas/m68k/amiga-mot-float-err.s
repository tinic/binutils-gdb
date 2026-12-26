	section	.text,code
	fpu	1
	fmove.s	#later*1.5,fp0
	fmove.d	#1.5/0,fp0
	fmove.s	#1.5+,fp0
	dc.s	later*2
one	=	1.5
one	=	2
two	=	later*1.5
two	set	2
two	set	1.5
later	=	1
