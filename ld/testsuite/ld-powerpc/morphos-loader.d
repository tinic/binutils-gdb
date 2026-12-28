#source: morphos.s
#ld: -s --defsym __abox__=1
#objcopy_linked_file: -S
#readelf: -Wr -s
#name: MorphOS preserves loader relocations and the ABox marker

Relocation section '\.rela\.text' .* contains 2 entries:
.*Offset.*Info.*
0+2 .*R_PPC_ADDR16_HA.*\.data \+ 0
0+6 .*R_PPC_ADDR16_LO.*\.data \+ 0

Relocation section '\.rela\.data' .* contains 1 entry:
.*Offset.*Info.*
0+4 .*R_PPC_ADDR32.*\.data \+ 0
#...
.*ABS __abox__
#pass
