; Hunk names, types and memory attributes.
	idnt	unit_name
	section	first,code
	nop
	section	"two words",data
	dc.l	1
	section	gfx,data_c
	dc.l	2
	section	gfx,bss,chip		; the same name with another type
	ds.l	1
	section	work,bss_f
buffer	ds.b	5
	section	first,code
	bss	extra,6			; reserves space, keeps the section
	rts
	pushsection
	section	gfx,data_c
	dc.l	3
	popsection
	lea	extra,a0
	data
	dc.w	4
	xdef	buffer
