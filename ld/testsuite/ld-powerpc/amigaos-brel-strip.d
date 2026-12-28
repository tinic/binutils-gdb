#source: amigaos-brel.s
#ld: --defsym __abox__=1
#objcopy_linked_file: -S
#readelf: -Ws
#name: AmigaOS 4 strips the MorphOS-only ABox marker

Symbol table '\.symtab' contains 4 entries:
.*Num:.*
.*UND *
.*SECTION.*\.text
.*SECTION.*\.data
.*GLOBAL.*_start
