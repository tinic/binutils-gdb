	.text
	move.w	n(%a1),%d0
	move.w	z(%a1),%d0
	.set	n, -32768
	.set	z, 40000
