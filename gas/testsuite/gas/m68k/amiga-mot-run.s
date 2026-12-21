; A CLI Hunk test. Exit 42 after reading and updating data through A5.
	section .text,code
	xdef	_start
	xref	___a4_init
_start:
	move.l	a5,-(sp)
	lea	___a4_init,a5
	moveq	#10,d0
	cmpi.l	#"TEST",magic(a5)
	bne.s	.exit
	addq.l	#2,answer(a5)
	move.l	answer(a5),d0
.exit:
	move.l	(sp)+,a5
	rts
	section .data,data
magic	dc.b	"TEST"
answer	dc.l	40
