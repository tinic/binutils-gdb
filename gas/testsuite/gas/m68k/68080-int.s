| Integer instructions of the 68080.
	.text
1:
	movex.l	(%a0),%d0
	movex.w	(%a0)+,%a3
	movex.l	%a0,%a1
	movex.l	%d0,(4,%a0)
	movex.l	(%a0),%e1
	move2.b	(%a0),%d0:%d1
	move2.w	%d0:%d1,(%a0)
	move2.l	(%a0)+,%a1:%a2
	moveh.w	(%a0)+,%d3
	moveh	%d3,(%a1)+
	movs.b	(%a0),%d1
	movs.w	%d1,(%a0)
	movs.w	%e1,%d2
	movz.b	%d0,%d1
	movz.w	%d1,-(%a0)
	movz2.b	(%a0),%d1:%d2
	movz2.w	(%a0)+,%d2:%d3
	moves.b	(%a0),%d1
	extub.l	%d1
	extuw.l	%e9
	touch	(4,%a0,%d0.l*4)
	moviw.l	#-5,(8,%a0)
	moviw.l	#5,%e1
	dbeq.l	%d0,1b
	dbra.l	%d1,1b
	dbne.l	%e1,1b
	dbne	%d1,1b
	fdbeq.l	%d0,1b
	bne.s2	1b
	bra.s2	1b
	bsr.s2	2f
	beq.b2	3f
	.skip	100
2:	bra.s2	3f
	.skip	100
3:	bra.s2	2b
	.skip	24
	nop
	beq.s2	2b
