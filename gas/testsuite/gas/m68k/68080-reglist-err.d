#name: 68080 registers in register lists of movem
#as: -m68080
#error: \A[^\n]*: Assembler messages:
#error: \n[^\n]*:1: Error: operands mismatch[^\n]*
#error: \n[^\n]*:2: Error: b0 to b7 and e0 to e23 cannot be in a register list[^\n]*
#error: \n[^\n]*:3: Error: b0 to b7 and e0 to e23 cannot be in a register list[^\n]*
#error: \n[^\n]*:4: Error: b0 to b7 and e0 to e23 cannot be in a register list[^\n]*\Z
