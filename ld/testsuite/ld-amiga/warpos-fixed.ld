SECTIONS
{
  .startup : { *(startup) }
  .text : { *(.text) *(.got2) }
  .data : { _LinkerDB = . + 0x8000; *(.sdata) }
}
