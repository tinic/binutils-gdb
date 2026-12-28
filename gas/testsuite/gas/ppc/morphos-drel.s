	.text
	addis 3,13,x@drel@ha
	lwz 3,x@drel@l(3)
	lis 4,(x+4)@drel@h
	addis 5,13,x@drelha
	lwz 5,x@drell(5)
	lis 6,(x+8)@drelh
	.long (x+12)@drel
	.section .sdata,"aw"
x:	.long 0, 0, 0, 0
