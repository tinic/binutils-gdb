	.text
	.globl _start
_start:
	lis 3,value@ha
	bla value
	ba value
	beqa value
	.data
value:
	.long 1
