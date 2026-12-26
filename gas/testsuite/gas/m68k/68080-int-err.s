	touch	(%a0)
	touch	(%a0,%e1.l)
	moviw.l	#5,%a0
	movz2.b	%d0,%d1:%d2
1:	.skip	128
	bra.s2	1b
	bra.s2	2f
	.skip	256
2:	bra.s2	ext
	bra.s2	3f
3:
