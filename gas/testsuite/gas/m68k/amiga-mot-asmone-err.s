	section	code,code
	endoff
	setcpu	pull
	setcpu	68020
	setfpu	maybe
	line_a	5
	cmexit	1
	dc.w	2^code
code	dc.w	0
	text
never ends
