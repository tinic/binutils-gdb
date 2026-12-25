	.set	selector,0x123
	perm	#0x688,%d0,%d0
	perm	#0,%a1,%d2
	perm	#0xfff,%a3,%a4
	perm	#selector,%d7,%a0
	| the example of the 68080 manual, and other banked registers
	perm	#03325,%a0,%e1
	perm	#03325,%e9,%e17
	perm	#03325,%e9,%d2
	perm	#03325,%d1,%e2
