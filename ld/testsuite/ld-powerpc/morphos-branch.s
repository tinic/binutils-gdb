	.text
	.globl __start
__start:
	.ifdef GLOBAL
	beq dest
	.globl dest
	.else
	bl dest
	.endif
	.ifdef SAME
	.section .text.end,"ax",@progbits
	.else
	.section .init,"ax",@progbits
	.endif
dest:	blr
