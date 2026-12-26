#name: invalid operands of 68080 integer instructions
#as: -m68080
#error: \A[^\n]*: Assembler messages:
#error: \n[^\n]*:1: Error: operands mismatch[^\n]*
#error: \n[^\n]*:2: Error: operands mismatch[^\n]*
#error: \n[^\n]*:3: Error: operands mismatch[^\n]*
#error: \n[^\n]*:4: Error: operands mismatch[^\n]*
#error: \n[^\n]*:6: Error: invalid byte branch offset[^\n]*
#error: \n[^\n]*:7: Error: invalid byte branch offset[^\n]*
#error: \n[^\n]*:9: Error: the target of this branch must be known[^\n]*
#error: \n[^\n]*:10: Error: invalid byte branch offset[^\n]*\Z
