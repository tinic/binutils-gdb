; CMPA.W compares the whole address register.
	section	.text,code
	cmpa.w	#0,a0
	cmp.w	#0,a1
	cmpa.l	#0,a2
	cmpa.w	#4,a3
