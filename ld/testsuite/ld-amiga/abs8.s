	.globl	_start
_start:
	move.b	(abs8,%a0,%d0.w),%d1
	move.b	(abs8+3,%a0,%d0.w),%d1
	move.b	(abs8n,%a0,%d0.w),%d1
	.byte	abs8,abs8n-28
	rts
