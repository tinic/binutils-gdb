#name: Amiga directive that cannot depend on a later condition
#as: --amiga-mot
#target: m68k-*-amigaos*
#notarget: m68k-*-amigaoself*
#error: \A[^\n]+: Assembler messages:
#error: \n[^\n]+:2: Error: `dc.q' cannot depend on an "\.if" condition that is not known yet\Z
