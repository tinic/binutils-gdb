	.text
	.globl __start
__start:
	.ifdef BASEREL
	addis 3,13,foo@drel@ha
	lwz 3,foo@drel@l(3)
	# Exercise both sides of the HA carry, including a negative addend.
	addis 4,13,(foo+0xffff)@drel@ha
	lwz 4,(foo+0xffff)@drel@l(4)
	addis 5,13,(foo+0x10000)@drel@ha
	lwz 5,(foo+0x10000)@drel@l(5)
	addis 6,13,(foo-1)@drel@ha
	lwz 6,(foo-1)@drel@l(6)
	.else
	lis 3,foo@ha
	lwz 3,foo@l(3)
	bl target
	.section .text.end,"ax",@progbits
target:
	.endif
	blr
	.data
foo:	.long 1
bar:	.long foo
	.ifdef RESIDENT
	# The baserel script maps .dynsbss into the .sbss output section.
	.section .dynsbss,"aw",@progbits
	.balign 256
	.space 4
	.long foo
	.endif
