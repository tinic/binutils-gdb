	section .text,code
start:
	perm	#@3210,d0,d0
	perm	#0,a1,d2
	perm	#$fff,a3,a4
	perm	#selector,d7,a0
selector equ 1
