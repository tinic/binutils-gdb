; Relocations against labels, imports and small data.
	section	.text,code
	xref	ext
	xdef	entry
entry	move.l	ext,d0
	move.l	#ext+4,d1
	jsr	ext
	bsr	ext
	lea	ext(pc),a0
	move.w	ext,d2
	move.b	#ext,d3
	lea	var,a1
	move.l	#var+4,a2
	bsr	other
	near	a4
	move.l	var(a4),d0
	move.l	ext(a4),d0
	lea	var,a0
	far
	lea	var,a0
	basereg	var,a5
	move.l	var+4(a5),d0
	endb	a5
	dc.l	entry,var,other,ext
	dc.l	var-*,ext-*
	dc.w	ext,entry\.local-entry
.local	rts
	section	second,code
	nop
other	rts
	section	.data,data
	dc.l	0
var	dc.l	entry,ext+8
	section	.bss,bss
	xdef	room
	ds.l	1
room	ds.l	1
	comm	shared,8
private	equ	42
