#name: .quad with a value not known yet
#objdump: -s -j .text

.*: +file format .*

Contents of section .text:
 0000 00000001 80000000 00000001 7fffffff .*
 0010 ffffffff fffffffe 00000000 00000004 .*
 0020 ffffffff fffffffc 00000000 .*
