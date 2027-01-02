; Labels, their scopes and names of registers.
	section	.text,code
first:
.loop	bra.s	.loop
1$	bra.s	1$
	bra.s	.end
	bra.s	001$
.end	nop
001$	nop
Loop:					; a name in L starts a scope as well
.loop:	bra.s	.loop
1$:	bra.s	1$
	bra.s	first\.end
	bra.s	second\.loop
second	nop
.loop	nop
  indented:	nop
two::	three:	nop
	bra.s	three

; A local register name belongs to its label.
count$	equr	d5
list$	reg	d2/a2
	move.l	count$,d0
	movem.l	list$,-(sp)
third
count$	equr	d6
list$	reg	d3/a3
	move.l	count$,d0
	movem.l	list$,-(sp)

ptr	equr	a2
again	equr	ptr
	move.l	(again)+,(PTR)
	movem.l	later,-(sp)
	movem.l	(sp)+,later
	movem.l	d0-7/a0-6,-(sp)
	movem.l	d0-a0-a1,-(sp)
later	reg	d1/a1-a2

; Names of registers that only some instructions use can be labels.
vbr	nop
tc	nop
cc	nop
pc	nop
	clr.w	vbr
	movec	d0,vbr
	lea	tc(pc),a0
	bne	cc
	move.w	pc(pc),d0
	link	fp,#-4

; INLINE opens a scope inside of a scope.
.x	nop
	inline
.x	nop
	bra.s	.x
	einline
	bra.s	.x
	dc.l	@at
@at	rts
