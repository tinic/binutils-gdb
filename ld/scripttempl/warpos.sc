cat <<EOF
OUTPUT_FORMAT("${OUTPUT_FORMAT}")
OUTPUT_ARCH(${ARCH})

${RELOCATING+${LIB_SEARCH_DIRS}}
${STACKZERO+${RELOCATING+${STACKZERO}}}
${SHLIB_PATH+${RELOCATING+${SHLIB_PATH}}}

SECTIONS
{
  ${RELOCATING+PROVIDE(___machtype = 0x0);}
  ${RELOCATING+. = ${TEXT_START_ADDR};}
  .startup :
  {
    *(startup)
  }
  .text :
  {
    ${RELOCATING+__stext = .;}
    *(.text)
    *(.text.main)
    *(.text*)
    *(_*)
    *(.rodata*)
    *(.data.rel.ro*)
    *(.gnu.linkonce.t.*)
    *(.gnu.linkonce.r.*)
    . = ALIGN(4);
    *(.init)
    . = ALIGN(4);
    *(.fini)
    /* LoadSeg places hunks independently.  PC-relative references to
       the GOT and exception tables must stay in the code hunk.  */
    *(.got2)
    *(SORT_BY_NAME(.got2.*))
    *(SORT_BY_NAME(.sdata.DW.ref.*))
    *(SORT_BY_NAME(.data.rel.DW.ref.*))
    *(SORT_BY_NAME(.data.rel.local.DW.ref.*))
    *(SORT_BY_NAME(.data.rel.local..LDFCM*))
    . = ALIGN(4);
    ${RELOCATING+__EH_FRAME_BEGIN__ = .;}
    *(.eh_frame)
    ${RELOCATING+LONG(0)}
    *(.gcc_except_table*)
    ${RELOCATING+*(SORT_BY_NAME(.list___EH_FRAME*))}
    ${RELOCATING+*(SORT_BY_NAME(.list_*))}
    ${RELOCATING+*(.end_of_lists)}
    ${RELOCATING+___datadata_relocs = .;}
    ${RELOCATING+__etext = .;}
    ${PAD_TEXT+${RELOCATING+. = ${DATA_ALIGNMENT};}}
  }
  ${RELOCATING+___text_size = SIZEOF(.text);}
  ${RELOCATING+. = ${DATA_ALIGNMENT};}
  .data :
  {
    ${RELOCATING+__sdata = .;}
    *(.data)
    *(SORT_BY_NAME(.data.*))
    ${RELOCATING+__sdata_start = .;}
    *(.sdata)
    *(SORT_BY_NAME(.sdata.*))
    . = ALIGN(4);
    *(.ctors)
    *(SORT_BY_NAME(.ctors.*))
    . = ALIGN(4);
    *(.dtors)
    *(SORT_BY_NAME(.dtors.*))
    ${CONSTRUCTING+CONSTRUCTORS}
    ${RELOCATING+*(SORT_BY_NAME(.dlist___EH_FRAME_OBJECT*))}
    ${RELOCATING+*(SORT_BY_NAME(.dlist_*))}
    ${RELOCATING+*(.end_of_dlists)}
    *(.data.__EH_FRAME_OBJECT__*)
    *(.gnu.linkonce.d.*)
    ${RELOCATING+__edata = .;}
    /* These must be INSIDE .data: an assignment outside an output
       section yields an absolute symbol, and amiga_perform_reloc
       resolves absolute symbols in place with no hunk relocation, so the
       68k stub's "move.l #_LinkerDB" would load a link-time constant
       and r2 would not point at the loaded data.  */
    ${RELOCATING+LinkerDB = __sdata_start + 0x8000;}
    ${RELOCATING+_LinkerDB = __sdata_start + 0x8000;}
    ${RELOCATING+___LinkerDB = __sdata_start + 0x8000;}
  }
  ${RELOCATING+___data_size = SIZEOF(.data);}
  .bss :
  {
    ${RELOCATING+__bss_start = .;}
    *(.bss)
    *(.bss.*)
    *(.sbss)
    *(SORT_BY_NAME(.sbss.*))
    *(COMMON)
    ${RELOCATING+__end = .;}
  }
  ${RELOCATING+___bss_size = SIZEOF(.bss);}
  .datachip :
  {
    *(.datachip)
  }
  .bsschip :
  {
    *(.bsschip)
  }

  /*
   * Individual DWARF sections are collected here.
   * The BFD backend (amigaos.c) will merge them into a single .dwarf2
   * section with length prefixes for the AmigaOS debug format.
   * The order here must match the order expected by amiga_pack_dwarf_sections()
   * in amigaos.c
   */
  .debug_frame 0 : { *(.debug_frame) }
  .debug_info 0 : { *(.debug_info) *(.gnu.linkonce.wi.*) }
  .debug_abbrev 0 : { *(.debug_abbrev) }
  .debug_loclists 0 : { *(.debug_loclists) }
  .debug_aranges 0 : { *(.debug_aranges) }
  .debug_rnglists 0 : { *(.debug_rnglists) }
  .debug_line 0 : { *(.debug_line) *(.debug_line.*) }
  .debug_str 0 : { *(.debug_str) }
  .debug_line_str 0 : { *(.debug_line_str) }
  /* Additional DWARF sections for completeness */
  .debug_types 0 : { *(.debug_types) }
  .debug_macro 0 : { *(.debug_macro) }
  .debug_ranges 0 : { *(.debug_ranges) }
  .debug_addr 0 : { *(.debug_addr) }
  .debug_str_offsets 0 : { *(.debug_str_offsets) }
}
EOF
