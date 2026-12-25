#name: Amiga pc-relative reference to another hunk beyond 64 KiB
#ld: -e _start -amiga-pcrel32-reloc
#target: m68k-*-amigaos*
#error: .*\(\.text\): relocation "\.data\+0x0 \(type RELRELOC32\)" goes out of range
