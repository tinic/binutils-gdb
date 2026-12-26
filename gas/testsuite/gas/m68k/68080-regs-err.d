#name: invalid use of the 68080 registers e0 to e23
#as: -m68080
#error: \A[^\n]*: Assembler messages:
#error: \n[^\n]*:1: Error: operands mismatch[^\n]*
#error: \n[^\n]*:2: Error: this operand cannot be one of the additional registers[^\n]*
#error: \n[^\n]*:3: Error: invalid index register, e8-e23 are not supported[^\n]*
#error: \n[^\n]*:4: Error: invalid index register, e8-e23 are not supported[^\n]*
#error: \n[^\n]*:5: Error: b0 to b7 and e0 to e23 cannot be in a register list[^\n]*
#error: \n[^\n]*:6: Error: operands mismatch[^\n]*
#error: \n[^\n]*:7: Error: b0 to b7 and e0 to e23 cannot be in a register list[^\n]*
#error: \n[^\n]*:8: Error: this operand cannot be one of the additional registers[^\n]*\Z
