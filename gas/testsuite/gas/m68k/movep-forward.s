| A displacement defined later must not assemble as zero.
	.text
	movep.w	%d1, later(%a3)
	movep.l	later+2(%a3), %d1
	.set	later, 8
