#source: morphos-drel-sections.s
#as: --defsym BSS=1
#ld:
#error: .*R_PPC_MORPHOS_DREL_LO relocation against v in wrong section \.bss
#name: MorphOS rejects DREL to separate .bss
