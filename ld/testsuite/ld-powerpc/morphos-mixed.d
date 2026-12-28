#source: morphos.s
#source: morphos-sdk.s
#ld:
#warning: .*uses MorphOS SDK 42, expected 1.*mixing MorphOS SDK versions may cause crashes
#objdump: -f
#name: MorphOS diagnoses a mixed SDK link

.*: +file format elf32-morphos
#pass
