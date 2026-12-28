| a000 and f000 could be instructions with a second word.
	.text
	nop
	.short	0xa000
	.data
	nop
	.short	0xf200
