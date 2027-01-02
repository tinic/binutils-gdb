; The choice of the encoding.
	section	.text,code
	machine	68020
start	move.l	#1,d0
	move.l	#0,a0
	move.l	#$20000,d2
	add.l	#4,d0
	add.w	#4,a0
	add.w	#100,a1
	sub.l	#1000,a2
	cmp.l	#0,d1
	cmp.w	#0,(a0)
	and.w	#$ff,d0
	lea	4(a0),a0
	lea	0(a1),a2
	move.l	0(a2),0(a3)
	move.l	zero(a2),four(a3)
	move.w	#zero,(a0)
	move.w	$1234,d0
	move.w	start,d0
	lea	start,a1
	jsr	start
	jmp	start
	bra	near
	bra.w	near
	bra.s	near
	nop
near	bsr	far
	beq	far
	bra	next
next	move.l	#far-near,d0
	movem.l	(a0)+,d0
	lsl.w	#1,d0
	move.l	#four,d3
	ds.b	130
far	rts
zero	equ	0
four	equ	4
	opt	o-
	move.l	#1,d0
	opt	o+
	move.l	#1,d0
	opt	p=68000
	move.l	#0,(a0)
	even
