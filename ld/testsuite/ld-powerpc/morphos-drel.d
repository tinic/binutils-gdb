#source: morphos.s
#as: --defsym BASEREL=1
#ld: -m morphos_baserel
#objdump: -dr
#name: MorphOS DREL references use r13

.*:     file format elf32-morphos

Disassembly of section \.text:

0+ <__start>:
.*3c 6d 00 00 .*addis.*r3,r13,0
.*80 63 80 00 .*lwz.*r3,-32768\(r3\)
.*3c 8d 00 00 .*addis.*r4,r13,0
.*80 84 7f ff .*lwz.*r4,32767\(r4\)
.*3c ad 00 01 .*addis.*r5,r13,1
.*80 a5 80 00 .*lwz.*r5,-32768\(r5\)
.*3c cd ff ff .*addis.*r6,r13,-1
.*80 c6 7f ff .*lwz.*r6,32767\(r6\)
.*4e 80 00 20 .*blr
