| Written as objdump prints it, so that the output assembles to the input.
	.text
	movel %e1,%d2
	movel %d1,%e10
	movel %e9,%e17
	movel %b1@,%d0
	movel %b2@+,%e23
	moveb %e8,%b7@-
	movew %b3@(4),%b4@(-8)
	movel %b1@(2,%d1:w:4),%d0
	movel %a1@(2,%e1:l:8),%d0
	movel %b1@(2,%b2:l),%e3
	movel %d0,%a1@(2,%b2:w)
	addl %e1,%b0@
	swap %e1
	clrl %e9
	negl %b1@
	jmp %b1@
	pea %b1@(2)
	bfclr %e1,2,3
	bfextu %e1,2,3,%d1
	mulsl %e4,%d2
	perm #1749,%e9,%e17
	| prefixes that the assembler doesn't write, or without an instruction
	.short 0x7104
	nop
	.short 0x7104
	swap %d1
	.short 0x7134
	movel %d1,%d2
	| the word after the prefix needs more than the section has
	.short 0x7104, 0
