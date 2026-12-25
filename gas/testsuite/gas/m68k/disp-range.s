	move.w	low(%a0),%d0
	move.w	high(%a0),%d0
	move.w	high(%a0),x
	move.w	x,high(%a0)
	.set	low,-32768
	.set	high,32768
x:	nop
