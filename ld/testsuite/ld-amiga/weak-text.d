#name: Amiga plain .text sections with only weak definitions
#source: weak-text.s
#source: weak-text-a.s
#source: weak-text-b.s
#ld: -e f
#objdump: -d
#target: m68k-*-amigaos*

# Both objects' .text is linked, though each has only weak definitions:
# a plain .text is not one-only, unlike .text.inl in oneonly.d.

.*: +file format amiga
#...
[0-9a-f]+ <(__stext|f)>:
 +[0-9a-f]+:	4eb9 [0-9a-f]{4} [0-9a-f]{4} 	jsr [0-9a-f]+ <ga>
 +[0-9a-f]+:	4eb9 [0-9a-f]{4} [0-9a-f]{4} 	jsr [0-9a-f]+ <gb>
 +[0-9a-f]+:	4e75           	rts
#...
[0-9a-f]+ <ga>:
 +[0-9a-f]+:	7001           	moveq #1,%d0
 +[0-9a-f]+:	4e75           	rts
#...
[0-9a-f]+ <gb>:
 +[0-9a-f]+:	7002           	moveq #2,%d0
 +[0-9a-f]+:	4e75           	rts
#pass
