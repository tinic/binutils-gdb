/* Test only. Keep the runtime base and GNU ld's DREL base identical.  */
OUTPUT_FORMAT("amiga")
OUTPUT_ARCH(m68k)
SECTIONS
{
  .text : { *(.text) }
  .data :
  {
    ___a4_init = 0x7ffe;
    ___a4_init2 = 0x7ffe;
    _LinkerDB = . + 0x7ffe;
    *(.data)
    __BSSBAS = .;
    *(__MERGED)
    __BSSLEN = ABSOLUTE((. - __BSSBAS) / 4);
  }
  .bss : { *(.bss) }
}
