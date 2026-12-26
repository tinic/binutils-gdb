#name: 68080 registers in register lists of movem
#as: -m68080
#error: \A[^\n]*: Assembler messages:
#error: \n[^\n]*:1: Error: operands mismatch[^\n]*
#error: \n[^\n]*:2: Error: invalid register list[^\n]*
#error: \n[^\n]*:3: Error: invalid register list[^\n]*
#error: \n[^\n]*:4: Error: invalid register list[^\n]*\Z
