#name: WarpOS cannot express an absolute REL32 in a movable hunk
#source: warpos-rel32.s
#ld: -e _start --defsym absolute=0x1200
#target: powerpc-*-warpos*
#error: .*R_PPC_REL32 against an absolute symbol requires a fixed address
