	.text
	.globl	_start
_start:	rts
	.space	0xfffe
	lea	_var(%pc),%a0
	.data
	.globl	_var
_var:	.long	1
