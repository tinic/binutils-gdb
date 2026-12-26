; What ASM-One does unlike the other assemblers.
	section	code,code
; It optimizes only one instruction, and has no word default for FPU
; instructions.
	clr.l	d3
	add.l	#1,d0
	cmp.w	#0,d1
	move.l	#1,d0
	bra	next
next	setfpu	on
	fmove	#0,fp0
	setfpu	off
; The constant in front of the parenthesis counts from the instruction.
	move.w	4(pc),d0
	move.w	(4,pc),d0
	move.w	4(pc,d1.w),d0
	move.w	next(pc),d0
; Memory indirect displacements are longwords.
	setcpu	020
	move.l	([4,a0],d0.w*2,8),d1
	move.l	([4.w,a0],d0.w*2),d1
	setcpu	push
	setcpu	040
	move16	(a0)+,(a1)+
	setcpu	pull
	extb.l	d0
	line_a	#$123
	linef	#$1234
regs	regf	fp0-fp1/fp7
cregs	regf	fpcr/fpsr
	setfpu	on
	fmovem.x	regs,-(sp)
	fmovem.l	(sp)+,cregs

	section	data,data
	entry	table
table	dc.w	2^3,2*3^2,2^3^2,-2^2,5!3&1,2^-1
	dc.s	1.5+2^3
one	equs	1.5
	fmove.s	#one,fp0
	blk	2,7
	blk.b	2,'a'
	odd
	dc.b	1
	odd
	dc.b	2
	align	0,4
	dc.b	3
	align	2,4
	dc.b	4,5
	text
one ;2
	a|12|b
	etext
; Only the second pass is left.
	if1
	dc.b	1
	else
	dc.b	2
	endc
	if2
	dc.b	3
	endc
; CMEXIT leaves a macro that is nested too deeply.
down	macro
	dc.b	\1
	cmexit	3
	down	\1+1
	endm
	down	1
	dc.b	$ff
; Offsets don't take part in the section.
	offset	10
first	ds.b	2
second	ds.w	1
	endoff
	even
	dc.w	first,second
	jumperr	table
