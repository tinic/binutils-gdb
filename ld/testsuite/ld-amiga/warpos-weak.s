	.text
	.weak optional
	.globl _start
_start:
	bl optional@plt
	b optional
	.long optional
	bl abs
	b abs+4
	bl absolute
	.globl absolute
	.set absolute, 0x1000
	bl odd+1
	bl neg-0x2000004
