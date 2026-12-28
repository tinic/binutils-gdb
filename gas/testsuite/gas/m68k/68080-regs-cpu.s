	move.l	%e1,%d0
	add.l	%d0,%e23
	clr.l	%e1
	fmove.l	%e2,%fp0
	move.l	%b1,%a0
	move.l	(%b0),%d1
	move.l	(4,%b0),x
	nop
x:	nop
