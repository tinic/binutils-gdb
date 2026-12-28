	.text
	.globl _start
_start:
	addis 3,2,(x+4)@brel@ha
	lwz 3,(x+4)@brel@l(3)
	blr
	.data
x:	.long 1, 2
