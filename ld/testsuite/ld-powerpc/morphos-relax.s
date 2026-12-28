	.text
	.globl __start, dest
__start:
	# Leave room for a reachable stub at the partial-link threshold.
	beq dest
	.long dest+8
	.space 0x7800 - (. - __start)
	.ifndef EXTERNAL
	.section .init,"ax",@progbits
	nop
dest:	blr
	.endif
