| A value halfway between two floating numbers rounds to the even one.
	.text
	.single	16777217.0, 16777219.0, 16777221.0, -16777217.0
	.double	9007199254740993.0, 9007199254740995.0
	| Packed decimal immediates keep the digits as written.
	fmove.p	#0r-1.5e-20, %fp0
	fmove.p	#0r-0.1, %fp0
