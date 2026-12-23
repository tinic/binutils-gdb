#objdump: -s -j .text
#name: movep with a forward displacement
#as: -m68000

.*: +file format .*

Contents of section .text:
 0000 038b0008 034b000a .*
