; ASM-Pro directives: ODD, CNOP *,1 after relaxed branch, EXTERN,
; INCSRC/INCS/INCSOURCE, INCLUDE: assign fallback, %getdate/%gettime.
FORMAT_CDN	equ	3

	extern	exported_sym
	section	.text,code
exported_sym:
	bra	.far
	ds.b	200
.far:
	cnop	1,1
	dc.b	$aa

	section	.data,data
	odd
	dc.b	$11,$22
	odd
	dc.b	$33
	cnop	1,4
	dc.b	$44
	incsrc	amiga-mot-inc.i
	incs	"amiga-mot-inc.i"
	incsource	<amiga-mot-inc.i>
	include	include:amiga-mot-inc.i

	section	dates,data
	%getdate
	%getdate 1
	%getdate 2
	%getdate FORMAT_CDN
	%gettime
	dc.b	$de,$ad

	offset	0
off_a:	ds.b	2
	odd
off_b:	ds.b	2
	odd
off_c:	ds.b	1

	section	.data,data
	dc.b	off_b,off_c
