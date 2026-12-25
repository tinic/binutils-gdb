	.globl	_start
_start:
	move.b	(abs8+4,%a0,%d0.w),%d1
	move.b	(abs8n-29,%a0,%d0.w),%d1
	move.b	(hunk,%a0,%d0.w),%d1
