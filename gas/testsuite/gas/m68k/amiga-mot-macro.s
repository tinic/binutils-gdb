; Macros and repetition.  Every group of data is preceded by its number.
	section	.text,code
size	macro				; \0 is the size, w by default
	dc.b	"\0"
	endm
	dc.b	$f1
	size
	size.b
	size.L

args	macro
	dc.b	NARG,"[\1][\2]",\?1
	endm
	dc.b	$f2
	args
	args	<>
	args	a,b
	args	<a,b>,<c d>
	args	<a>>b>			; a doubled > is part of the argument
	args	x,e(f,g)
	args	; no argument, only a comment
	args	x	and text after the operands

label	macro				; a name before the directive
\@l	equ	\1
	dc.b	\@l
	endm
	macro	other			; or after it
	dc.b	\1+1
	endm
	dc.b	$f3
	label	1
	label	2
	other	2
	other	<'>'>			; a quoted > does not end the argument

next	macro				; \+ \. and \- step through the arguments
	rept	2
	dc.b	\+
	endr
	dc.b	CARG,\.,\-,\.
	endm
	dc.b	$f4
	next	10,20,30,40

outer	macro
	dc.b	\+
	next	1,2,3
	dc.b	\+
	endm
	outer	50,60

early	macro
	dc.b	1
	ifeq	\1
	mexit
	endc
	dc.b	2
	endm
	dc.b	$f5
	early	0
	early	1

value	set	42			; the value of a symbol as text
number	macro
	dc.b	"\<value>,\<$value>"
value	set	value+1
	dc.b	"\<value>"
	endm
	dc.b	$f6
	number

Name	macro				; the case matters if it can
	dc.b	1
	endm
NAME	macro
	dc.b	2
	endm
	dc.b	$f7
	Name
	NAME
	purgem	NAME
	name

cr	macro				; labels in repeated macros
	bra.s	.skip\@
	nop
.skip\@
	endm
	cnop	0,2
	rept	2
	cr
	endr
	dc.b	$f8
	rept	2
	dc.b	REPTN
	rept	2
	dc.b	REPTN+$10
	endr
	endr
	rept	2
	dc.b	\+
	endr
	dc.b	REPTN
