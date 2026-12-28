#name: invalid operands that crashed the assembler
#as: -m68040
#error: \A[^\n]*: Assembler messages:
#error: \n[^\n]*:1: Error: floating-point immediate must be a constant[^\n]*
#error: \n[^\n]*:2: Error: floating-point immediate must be a constant[^\n]*
#error: \n[^\n]*:3: Error: operands mismatch[^\n]*
#error: \n[^\n]*:4: Error: too many operands[^\n]*\Z
