#name: 68080 registers with -m68040
#source: 68080-regs-cpu.s
#as: -m68040
#error: \A[^\n]*: Assembler messages:
#error: \n[^\n]*:1: Error: registers b0 to b7 and e0 to e23 need a 68080[^\n]*
#error: \n[^\n]*:2: Error: registers b0 to b7 and e0 to e23 need a 68080[^\n]*
#error: \n[^\n]*:3: Error: registers b0 to b7 and e0 to e23 need a 68080[^\n]*
#error: \n[^\n]*:4: Error: registers b0 to b7 and e0 to e23 need a 68080[^\n]*
#error: \n[^\n]*:5: Error: registers b0 to b7 and e0 to e23 need a 68080[^\n]*
#error: \n[^\n]*:6: Error: registers b0 to b7 and e0 to e23 need a 68080[^\n]*
#error: \n[^\n]*:7: Error: registers b0 to b7 and e0 to e23 need a 68080[^\n]*\Z
