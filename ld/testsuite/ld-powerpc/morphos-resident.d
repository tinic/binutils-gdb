#source: morphos.s
#as: --defsym BASEREL=1 --defsym RESIDENT=1
#ld: -m morphos_baserel --datadata-reloc
#readelf: -x ddrelocs
#name: MorphOS resident table records pointers in .sdata and aligned .sbss

#...
.*00000002 00000004 00000104.*
#pass
