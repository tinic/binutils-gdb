#name: Amiga 8-bit references out of range
#source: abs8-range.s -m68000
#source: abs8-def.s
#ld: -e _start
#target: m68k-*-amigaos*
#error: .*\.text\+0x3\): relocation truncated to fit: RELOC8 against `abs8'
#error: .*\.text\+0x7\): relocation truncated to fit: RELOC8 against `abs8n'
#error: .*relocation ".*\(type RELOC8\)" is not supported
