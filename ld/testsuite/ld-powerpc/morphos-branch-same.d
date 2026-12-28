#source: morphos-branch.s
#as: --defsym SAME=1
#ld:
#objdump: -dr
#name: MorphOS resolves branches within one output section

#...
0+ <__start>:
.*48 00 00 05 .*bl.*4 <dest>

0+4 <dest>:
.*4e 80 00 20 .*blr
