	.section .text
	.globl _start
_start:
	blr
	.section .sdata.DW.ref.foo,"aw"
r1:
	.long _start
	.section .data.rel.local.DW.ref.bar,"aw"
r2:
	.long _start
	.section .data.rel.DW.ref.baz,"aw"
r3:
	.long _start
	.section .gcc_except_table,"a"
	.long r1-.
	.long r2-.
	.long r3-.
	.long r4-.
	.section .data.rel.local..LDFCM0,"aw"
r4:
	.long _start
