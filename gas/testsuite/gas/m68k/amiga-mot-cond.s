; Conditional assembly.  Each test emits its number if it passes.
	section	.text,code
zero	equ	0
one	equ	1
yes	macro
	dc.b	\1
	endm
	if	one
	dc.b	1
	else
	dc.b	$ff
	endc
	ifeq	zero
	dc.b	2
	elseif
	dc.b	$ff
	endif
	ifne	zero
	dc.b	$ff
	elseif	one
	dc.b	3
	else
	dc.b	$ff
	endc
	ifgt	one
	ifge	zero
	iflt	-1
	ifle	zero
	dc.b	4
	endc
	endc
	endc
	endc
	ifd	one
	ifnd	unknown
	dc.b	5
	endc
	endc
	ifc	'a b','a b'
	ifnc	"a","A"
	dc.b	6
	endc
	endc
	ifb
	ifnb	x
	dc.b	7
	endc
	endc
	ifmacrod yes
	ifmacrond no
	dc.b	8
	endc
	endc
	ifne	zero		; nested conditions in a skipped part
	if	unknown
	else
	bad	syntax "
	endc
ignored	else
	dc.b	9
	endc
	iif	one dc.b 10
	iif	zero dc.b $ff
	if	3>2&&1=1
	dc.b	11
	endc
	if1
	dc.b	12
	endc
	if2
	dc.b	$ff
	endc
	cnop	0,2

; The branch below may become shorter, so the conditions stay open until the
; end.  Both parts must have the same size.
base	bra	limit
	dc.w	1
limit
	ifeq	limit-base-4
	dc.b	'y'
	else
	dc.b	'n'
	endc
	ifgt	*-base-5
	fail	"too large"
	endc
	even
