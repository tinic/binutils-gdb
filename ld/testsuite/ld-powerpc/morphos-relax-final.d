#source: morphos-relax.s
#ld: --relax -Ttext=0 --section-start=.init=0x8000
#readelf: -Wr
#name: MorphOS relaxed final link emits section-relative loader relocations

Relocation section '\.rela\.text' .* contains 3 entries:
.*Offset.*Info.*
0+7802 +[0-9a-f]+06 R_PPC_ADDR16_HA +0+ +\.init \+ 4
0+7806 +[0-9a-f]+04 R_PPC_ADDR16_LO +0+ +\.init \+ 4
0+4 +[0-9a-f]+01 R_PPC_ADDR32 +0+ +\.init \+ c
