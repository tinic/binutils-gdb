#name: packed-decimal immediates out of range
#as: -m68020 -m68881
#error: \A[^\n]*: Assembler messages:
#error: \n[^\n]*:1: Error: operand out of range[^\n]*
#error: \n[^\n]*:2: Error: operand out of range[^\n]*
#error: \n[^\n]*:3: Error: operand out of range[^\n]*\Z
