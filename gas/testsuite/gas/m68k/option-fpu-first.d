#name: -m68881 before the CPU
#as: -m68881 -m68020
#objdump: -s -j .text

.*: +file format .*

Contents of section .text:
 0000 49c0f200 00a2.*
