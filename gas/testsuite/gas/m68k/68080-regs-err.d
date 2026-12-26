#name: invalid use of the 68080 registers e0 to e23
#as: -m68080
#error: \A[^\n]*: Assembler messages:
#error: \n[^\n]*:1: Error: operands mismatch[^\n]*
#error: \n[^\n]*:2: Error: this operand cannot be one of the additional registers[^\n]*\Z
