| The additional registers e0 to e23 in the prefix word of the 68080.
	.text
	move.l	%e1,%d2
	move.l	%d1,%e2
	move.l	%e9,%e17
	move.l	%e10,%d1
	move.l	%e16,(%a0)
	move.l	(%a0),%e23
	addi.l	#5,%e1
	eor.l	%d0,%e11
	swap	%e1
	clr.l	%e9
	bfclr	%e1{#2:#3}
	bset	%d3,%e12
	dbra	%e1,.
	perm	#0,%e10,%d1
	| operands that are relaxed, and more bytes than the prefix can tell
	move.l	1f,%e1
	move.l	%e9,1f
	add.l	(1f,%pc,%d0.l),%e1
	move.l	([100000,%a0],%d1.l,200000),%e1
1:
