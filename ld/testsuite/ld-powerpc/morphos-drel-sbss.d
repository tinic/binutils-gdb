#source: morphos-drel-sections.s
#as: --defsym BSS=1
#ld: -m morphos_baserel
#objdump: -dr
#name: MorphOS resolves DREL to .bss mapped into .sbss after .sdata

#...
0+ <__start>:
.*80 6d 80 10 .*lwz.*r3,-32752\(r13\)
.*4e 80 00 20 .*blr
