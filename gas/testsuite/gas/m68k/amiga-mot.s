	section .text,code
	rsreset
field1	rs.b	1
field2	rs.w	2
field3	rs.l	1
total	rs.b	0
	dc.w	field1,field2,field3,total
	rsset	12
value1	rs.l	2
value2	rs.b	0
	dc.w	value1,value2
