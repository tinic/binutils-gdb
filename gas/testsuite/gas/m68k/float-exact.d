#name: exact conversion of decimal floating-point constants
#objdump: -s -j .text

.*: +file format .*

Contents of section \.text:
 0000 4bcfe780 4b800001 00800000 3dcccccd .*
 0010 429ca203 ff21c569 3e7ad7f2 9abcaf48 .*
 0020 3ff00000 00000000 00100000 00000000 .*
