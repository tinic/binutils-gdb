; The precedence of the operators differs between the assemblers.
	section	.data,data
	dc.b	2*3&1,13|6&3,13|6^3,13=6<3,13~6
; These have the same value in all of them.
	dc.b	1<<4+2,-1>>28,7//4,-7//4,-7/2,!0,~0
	dc.b	1=1,1<>1,2>1,1>=2,1||0,1&&0,%1010,@17,$1f
	dc.w	'AB','a'+1,$ffffffff/2
	dc.l	"AB","MUSL",(1+2)*[3+4]
	dc.l	later/2,later//3,later>>16,later<0
	dc.l	$80000000/-1,$80000000//-1,min32/-1,min32//-1
later	equ	$fe000000
min32	equ	$80000000
