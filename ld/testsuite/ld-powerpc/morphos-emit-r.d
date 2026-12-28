#source: morphos-branch.s
#ld: -r -q
#readelf: -Wr
#name: MorphOS partial links preserve branches between output sections

#...
.*R_PPC_REL24.*\.init \+ 0
