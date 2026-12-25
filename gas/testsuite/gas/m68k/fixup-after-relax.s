	move.w	lab,([ext1.l,%a0],%d0.w,ext2.l)
	nop
	move.w	lab,([small.w,%a0],%d0.w,later.l)
	nop
	move.w	(lab,%pc,%d0.w),([later.l,%a0],%d0.w,later+1.l)
lab:	nop
	.set	later,0x12345678
	.set	small,0x1234
