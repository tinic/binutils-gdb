	.text
	.globl __start
__start:
	lwz 3,v@drel@l(13)
	blr
	.section .sdata,"aw"
	.long 1,2,3,4
	.globl v
	.ifdef BSS
	.bss
v:	.space 4
	.else
	.data
v:	.long 5
	.endif
