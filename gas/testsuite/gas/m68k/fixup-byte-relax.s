	move.b	lab,(ext,%a0,%d0.w)
	move.b	lab,(later,%a0,%d0.w)
lab:	nop
	.set	later,-5
