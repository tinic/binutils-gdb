| A displacement defined later must not assemble as zero.
	.text
	movep.w	%d1, later(%a3)
	movep.l	later+2(%a3), %d1
	| Nor may a 64-bit value lose its upper half.
	.quad	big, big-1
	.set	later, 8
	.set	big, 0x180000000
