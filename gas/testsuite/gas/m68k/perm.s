	.set	selector,0x123
	perm	#0x688,%d0,%d0
	perm	#0,%a1,%d2
	perm	#0xfff,%a3,%a4
	perm	#selector,%d7,%a0
