* The text of the lines: comments, blanks, quotes and case.
	SECTION	 .text , CODE  ; blanks after a comma
	Move.L	#'a;b', d0	; a string with a semicolon
	move.l	D0,(A0)+	don't take this as a string ; really
	MOVE.L	( a0 ),d1	* the sum
	nop	and text
	rts;adjacent
 * an indented comment
label;adjacent
	dc.b	"it's",'"',0	;"
	even
.a:	nop	.b: is not a label
	move.b	7(a1),d0,
	dc.l	(1+2)*4 ) or any other text
	opt	case
	dc.b	Upper,upper
	opt	nocase
	dc.b	UPPER,uppER
Upper	equ	1
upper	equ	2
	END
	this is not read
