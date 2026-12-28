#ld:
#objdump: -dr
#name: AmigaOS 4 resolves BREL references relative to r2

.*: +file format elf32-powerpc-amigaos
#...
.* <_start>:
.*3c 62 00 00 .*addis.*r3,r2,0
.*80 63 00 08 .*lwz.*r3,8\(r3\)
.*4e 80 00 20 .*blr
