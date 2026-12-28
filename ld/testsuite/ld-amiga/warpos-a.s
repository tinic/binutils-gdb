	.section startup,"ax"
	.long _LinkerDB
	.text
	.align 4
	.globl _start
_start:
	bl callee
	bl callee@plt
	.long .got2+0x8000-.
	.section .got2,"aw"
	.long value+4
	.long _start
	.section .sdata,"aw"
value:
	.long _start+4
