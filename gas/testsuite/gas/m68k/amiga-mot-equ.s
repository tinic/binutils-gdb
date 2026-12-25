; Assignments.
	section	.text,code
one	equ	1
two=2
three	=	3
four	set	3
	dc.b	four
four	set	four+1
	dc.b	four
pos	set	0		; STEP is not known yet
	rept	3
pos	set	pos+STEP
	dc.b	pos
	endr
STEP	equ	5
	dc.b	one,two,three
length	equ	last-first
	dc.w	length,length/2
first	ds.b	6
last
here	equ	*
	dc.w	here-first
d3x	equ	8
	move.w	d3x(a0),d3
	xdef	public
public	equ	$1234
shown::	equ	$5678
