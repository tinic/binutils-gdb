#name: extended precision immediates
#as: -m68040
#objdump: -s -j .text

.*: +file format .*

Contents of section .text:
 0000 f23c4800 3fff0000 c0000000 00000000 .*
 0010 f23c48a2 bffb0000 cccccccc cccccccd .*
 0020 f23c4800 00000000 00000000 00000000 .*
 0030 f23c4800 3fff0000 c0000000 00000001 .*
 0040 f2000080 .*
 0050 3fff0000 c0000000 00000000 00000000 .*
 0060 bffb0000 cccccccc cccccccd .*
