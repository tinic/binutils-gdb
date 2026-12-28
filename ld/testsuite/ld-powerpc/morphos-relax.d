#ld: -r --relax -Ttext=0 --section-start=.init=0x8000
#readelf: -Wr
#name: MorphOS relaxed partial link

Relocation section '\.rela\.text' .* contains 3 entries:
.*Offset.*Info.*
0+4 +[0-9a-f]+01 R_PPC_ADDR32 +0+4 +dest \+ 8
0+7802 +[0-9a-f]+06 R_PPC_ADDR16_HA +0+4 +dest \+ 0
0+7806 +[0-9a-f]+04 R_PPC_ADDR16_LO +0+4 +dest \+ 0
