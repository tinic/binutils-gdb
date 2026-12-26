| The forms that the 68080 has for b0 to b7.
	.text
	addq.l	#1,%b0
	addq.l	#8,%b7
	subq.l	#1,%b2
	cmp.l	%b0,%d3
	lea	(%a0),%b1
	lea	(4,%a0),%b7
	lea	(%b1),%a0
	move.l	%d0,%b1
	move.l	#5,%b1
	movea.l	(%a0)+,%b1
	move.l	%b1,%d0
	move.l	%b1,(4,%a0)
	move.l	%b1,%e0
	move.l	%e1,%b2
