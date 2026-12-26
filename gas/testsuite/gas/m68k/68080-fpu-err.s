	fmove.w	%e2,%e3
	fsin.x	%fp0,%e1
	fetox.x	%e1,%fp0
	fabs.x	%fp0,%fp1,%fp2
	fadd.x	%fp0,%d1,%fp2
	fmovem.x	%e0-%e7,-(%sp)
