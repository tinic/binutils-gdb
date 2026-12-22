	section .text,code
	rsreset
field1	rs.b	1
field2	rs.w	2
field3	rs.l	1
total	rs.b	0
	dc.w	field1,field2,field3,total
	rsset	12
value1	rs.l	2
value2	rs.b	0
	dc.w	value1,value2
WORD	macro	(field, [size])
	dc.w	\1+1
	endm
emit	macro	*value
	word	\1
	endm
	emit	41
	WoRd	42
mask	macro
\@temp	equ	1<<\1
	dc.w	\@temp
	endm
	mask	4
	mask	5
	emit	(3<<2)
	word	(1<<5)
	ifeq	__CPU-68060
	dc.w	60
	elseif
	dc.w	__CPU-68000
	endc
	cnop	0,8
	near	a5
	move.l	external(a5),d0
	far
	move.l	external(a5),d0
bit1=1
bit2 = 2
entry::
	dc.w	bit1|bit2
	exg.l	d5,d6
	dc.b	"A B!"
	move.l	#"MUSL",d1
	bne.s	next
next:
	rts
outer1:
	bra.s	.done
	nop
.done:
outer2:
	bra.s	.done
	nop
.done:
	opt	o1+
	bra.s	.further
	ds.b	130
.further:
	opt	o-
message	macro
	dc.b	\1
	endm
	message	"A B!"
	opt	o+
	near	a3
	pea	slot
	move.l	slot.w(a3,d0.w*4),d1
	far
	pea	slot
	dc.b	1
	dc.w	$2233
	dc.b	4
	rts
	section __MERGED,bss
slot	ds.l	1
	ds.b	1
	xdef	packed
packed	ds.l	1
	section constants,bss
	org	$dff000
	xdef	custom
custom	ds.l	1
