#objdump: -s -j .text
#name: forward movep displacements and 64-bit data
#as: -m68000

.*: +file format .*

Contents of section .text:
 0000 038b0008 034b000a 00000001 80000000 .*
 0010 00000001 7fffffff .*
