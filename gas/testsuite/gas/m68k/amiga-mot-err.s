	section	.text,code
	broken	operand
	move.l	d0,d1,,
	bra.s	next
	ds.b	200
next	bra.s	.missing
	if	unknown
	endc
	fail	stop here
	popsection
	section	x,code,slow
	dc.q	1,x"
	dc.b	256
	dc.l	2$
one	equ	1
one	equ	2
many	set	later
	rept	20
many	set	many+many
	endr
self	set	self+1
self	set	self+1
	dc.	1
	ds.b	3000000000
	include	missing.i
	cnop	0,3
	opt	unheard
empty	equ
	else
	endc
	dc.w	later-one
	addq.w	#nine,d0
nine	equ	9
	ifne	0
