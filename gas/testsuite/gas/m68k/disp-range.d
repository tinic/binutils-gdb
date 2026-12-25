#name: 16-bit displacement too large, not known yet
#as: -m68000
#error: \A[^\n]*: Assembler messages:
#error: \n[^\n]*:2: Error: value 32768 out of range
#error: \n[^\n]*:2: Error: value of 0*8000 too large for field of 2 bytes at [0-9a-f]+
#error: \n[^\n]*:3: Error: value 32768 out of range
#error: \n[^\n]*:3: Error: value of 0*8000 too large for field of 2 bytes at [0-9a-f]+
#error: \n[^\n]*:4: Error: value 32768 out of range
#error: \n[^\n]*:4: Error: value of 0*8000 too large for field of 2 bytes at [0-9a-f]+
#error: \n[^\n]*:6: Error: value 32768 out of range
#error: \n[^\n]*:6: Error: value of 0*8000 too large for field of 2 bytes at [0-9a-f]+
#error: \n[^\n]*:7: Error: value 32768 out of range
#error: \n[^\n]*:7: Error: value of 0*8000 too large for field of 2 bytes at [0-9a-f]+
#error: \n[^\n]*:8: Error: value -32769 out of range
#error: \n[^\n]*:8: Error: value of f*7fff too large for field of 2 bytes at [0-9a-f]+\Z
