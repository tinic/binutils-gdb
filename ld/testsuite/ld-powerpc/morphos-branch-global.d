#source: morphos-branch.s
#as: --defsym GLOBAL=1
#ld:
#error: .*R_PPC_REL14 relocation against dest crosses sections
#name: MorphOS rejects global conditional branches between output sections
