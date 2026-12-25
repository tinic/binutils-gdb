/* BFD back-end for Commodore-Amiga AmigaOS binaries.
   Copyright (C) 1990, 1991, 1992, 1993, 1994, 1995, 1996, 1997, 1998
   Free Software Foundation, Inc.
   Contributed by Leonard Norrgard.  Partially based on the bout
   and ieee BFD backends and Markus Wild's tool hunk2gcc.
   Revised and updated by Stephan Thesing.

This file is part of BFD, the Binary File Descriptor library.

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.  */

/*
SECTION
	amiga back end

This section describes the overall structure of the Amiga BFD back end.
The linker stuff can be found in @xref{amigalink}.
@menu
@* implementation::
@* amigalink::
@end menu

INODE
implementation, amigalink, amiga, amiga

SECTION
	implementation

The need for a port of the bfd library for Amiga style object (hunk) files
arose by the desire to port the GNU debugger gdb to the Amiga.
Also, the linker ld should be updated to the current version (2.5.2).
@@*
This port bases on the work done by Leonard Norrgard, who started porting
gdb. Raphael Luebbert, who supports the ixemul.library, has also worked on
implementing the needed @code{ptrace()} system call and gas2.5.

@menu
@* not supported::
@* Does it work?::
@* TODO::
@end menu

INODE
not supported, Does it work?, implementation, implementation

SUBSECTION
	not supported

Currently, the implementation does not support Amiga link library files, like
e.g. amiga.lib. This may be added in a later version, if anyone starts work
on it, or I find some time for it.

The handling of the symbols in hunk files is a little bit broken:
	  o The symbols in a load file are totally ignored at the moment, so gdb and gprof
	    do not work.
	  o The symbols of a object module (Hunk file, starting with HUNK_UNIT) are read in
	    correctly, but HUNK_SYMBOL hunks are also ignored.

The reason for this is the following:
Amiga symbol hunks do not allow for much information. Only a name and a value are allowed.
On the other hand, a.out format carries along much more information (see, e.g. the
entry on set symbols in the ld manual). The old linker copied this information into
a HUNK_DEBUG hunk. Now there is the choice:
	o ignoring the debug hunk, read in only HUNK_SYMBOL definitions => extra info is lost.
	o read in the debug hunk and use the information therein => How can clashs between the
	  information in the debug hunk and HUNK_SYMBOL or HUNK_EXT hunks be avoided?
I haven't decided yet, what to do about this.

Although bfd allows to link together object modules of different flavours,
producing a.out style executables does not work on Amiga :-)
It should, however, be possible to create a.out files with the -r option of ld
(incremental link).

INODE
Does it work?, TODO, not supported, implementation

SUBSECTION
	Does it work?

Currently, the following utilities work:
	o objdump
	o objcopy
	o strip
	o nm
	o ar
	o gas

INODE
TODO, , Does it work?, implementation

SUBSECTION
	TODO

	o fix FIXME:s

@*
BFD:
	o add flag to say if the format allows multiple sections with the
	  same name. Fix bfd_get_section_by_name() and bfd_make_section()
	  accordingly.

	o dumpobj.c: the disassembler: use relocation record data to find symbolic
	  names of addresses, when available.  Needs new routine where one can
	  specify the source section of the symbol to be printed as well as some
	  rewrite of the disassemble functions.
*/

#include "sysdep.h"
#include "bfd.h"
#include "bfdlink.h"
#include "libbfd.h"
#include "libamiga.h"

#define DBG_ENABLED 0  /* Set to 1 to enable debugging, 0 to disable */

#if DBG_ENABLED
#define DBG(fmt, ...) fprintf(stderr, "[bfd-amigaos] " fmt "\n", ##__VA_ARGS__)
#else
/* Still compiled, so the arguments stay type-checked and in use.  */
#define DBG(fmt, ...) \
  do { if (0) fprintf(stderr, "[bfd-amigaos] " fmt "\n", ##__VA_ARGS__); } while (0)
#endif

#define BYTES_IN_WORD 4
#include "aout/aout64.h" /* struct external_nlist */

#define DEFAULT_BUFFERSIZE 8192


static inline bool
bfd_is_special_section (const asection *sec)
{
  return (bfd_is_abs_section (sec) || bfd_is_com_section (sec)
	  || bfd_is_und_section (sec) || bfd_is_ind_section (sec));
}

/* gcc puts each one-only (COMDAT) definition in a section of its own, named
   after it, such as .text._Z1fi.  */
static inline bool
amiga_one_only_name (const char *name)
{
  return strchr (name + 1, '.') != NULL;
}

/* A reloc the linker resolves by symbol name, through HUNK_EXT rather than
   HUNK_RELOC: one against an undefined, common or absolute symbol, or, in a
   unit, against a weak definition that one in another unit may override.
   A section of its own defining only weak symbols is a one-only copy (see
   the HUNK_EXT reader) whose duplicates are all weak, so relocs against it
   stay in HUNK_RELOC and do not cost the referencing section that status.  */
static inline bool
amiga_reloc_is_ext (bfd *abfd, const asymbol *sym)
{
  const asection *osec;

  if (bfd_is_special_section (sym->section))
    return true;
  if (AMIGA_DATA (abfd)->IsLoadFile || (sym->flags & BSF_WEAK) == 0)
    return false;
  osec = sym->section->output_section;
  return amiga_per_section (osec)->strong_def
	 || !amiga_one_only_name (osec->name);
}

typedef struct aout_symbol {
  asymbol symbol;
  short desc;
  char other;
  unsigned char type;
} aout_symbol_type;

struct arch_syms {
  unsigned long offset;		/* disk offset in the archive */
  unsigned long size;		/* size of the block of symbols */
  unsigned long unit_offset;	/* start of unit on disk */
  char * name; /* pre read name from .stabstr */
  struct arch_syms *next;	/* linked list */
};

typedef struct amiga_ardata_struct {
  /* generic stuff */
  struct artdata generic;
  /* amiga-specific stuff */
  unsigned long filesize;
  struct arch_syms *defsyms;
  unsigned long defsym_count;
  unsigned long outnum;
} amiga_ardata_type;

#define amiga_ardata(bfd) ((bfd)->tdata.amiga_ar_data)

#define bfd_msg (*_bfd_error_handler)

#define GL(x) bfd_get_32 (abfd, (bfd_byte *) (x))
#define GW(x) bfd_get_16 (abfd, (bfd_byte *) (x))
#define LONGSIZE(l) (((l)+3) >> 2)

/* AmigaOS doesn't like HUNK_SYMBOL with symbol names longer than 124 characters */
#define MAX_NAME_SIZE 124

aout_symbol_type  **
amiga_load_stab_symbols (bfd *abfd);
bool
aout_32_find_nearest_line (bfd *abfd, struct aout_symbol **symbols, sec_ptr section,
     bfd_vma offset, const char **filename_ptr, const char **functionname_ptr,
     unsigned int *line_ptr, unsigned int * discriminator_ptr);
bool
aout_32_translate_symbol_table (bfd *abfd, aout_symbol_type *in, struct external_nlist *ext,
     bfd_size_type count, char *str, bfd_size_type strsize, bool dynamic);

static bool amiga_reloc_long_p (unsigned long, bool);
static reloc_howto_type *howto_for_raw_reloc (unsigned long, bool);
static reloc_howto_type *howto_for_reloc (unsigned long);
static bool get_long (bfd *, unsigned long *);
static bool get_word (bfd *, unsigned long *);
static bfd_cleanup amiga_object_p (bfd *);
static sec_ptr amiga_get_section_by_hunk_number (bfd *, long);
static bool amiga_add_reloc (bfd *, sec_ptr, bfd_size_type,
	amiga_symbol_type *, long, reloc_howto_type *, long);
sec_ptr amiga_make_unique_section (bfd *, const char *);
static bool parse_archive_units (bfd *, int *, file_ptr,
	bool, struct arch_syms **, symindex *);
static bool amiga_digest_file (bfd *);
static bool amiga_read_unit (bfd *, file_ptr);
static bool amiga_read_load (bfd *);
static bool amiga_handle_cdb_hunk (bfd *, unsigned long,
	unsigned long, unsigned long, unsigned long);
static bool amiga_handle_rest (bfd *, sec_ptr, bool);
static bool amiga_mkobject (bfd *);
static bool amiga_mkarchive (bfd *);
static bool write_longs (const unsigned long *, unsigned long, bfd *);
static bool write_words (const unsigned long *, unsigned long, bfd *);
static void remove_section_index (sec_ptr, int *);
static bool amiga_write_object_contents (bfd *);
static bool write_name (bfd *, const char *, unsigned long);
static bool amiga_write_archive_contents (bfd *);
static bool amiga_write_armap (bfd *, unsigned int,
	struct orl *, unsigned int, int);
static int determine_type (arelent *);
static bool amiga_write_section_contents (bfd *, sec_ptr,
	sec_ptr, unsigned long, int *, int);
static bool amiga_write_symbols (bfd *, sec_ptr, bool);
static bool amiga_get_section_contents (bfd *, sec_ptr, void *,
	file_ptr, bfd_size_type);
static bool amiga_new_section_hook (bfd *, sec_ptr);
static bool amiga_slurp_symbol_table (bfd *);
static long amiga_get_symtab_upper_bound (bfd *);
static long amiga_canonicalize_symtab (bfd *, asymbol **);
static asymbol *amiga_make_empty_symbol (bfd *);
static void amiga_get_symbol_info (bfd *, asymbol *, symbol_info *);
static void amiga_print_symbol (bfd *, void *, asymbol *,
	bfd_print_symbol_type);
static long amiga_get_reloc_upper_bound (bfd *, sec_ptr);
static bool read_raw_relocs (bfd *, sec_ptr, unsigned long,
	unsigned long);
static bool amiga_slurp_relocs (bfd *, sec_ptr, asymbol **);
static long amiga_canonicalize_reloc (bfd *, sec_ptr, arelent **,
	asymbol **);
static bool amiga_set_section_contents (bfd *, sec_ptr, const void *,
	file_ptr, bfd_size_type);
static bool amiga_set_arch_mach (bfd *, enum bfd_architecture,
	unsigned long);
static int amiga_sizeof_headers (bfd *, struct bfd_link_info *);
static bool amiga_find_nearest_line (bfd *, asymbol **, sec_ptr,
	bfd_vma, const char **, const char **, unsigned int *, unsigned int *);
static reloc_howto_type *amiga_bfd_reloc_type_lookup (bfd *,
	bfd_reloc_code_real_type);
static bool amiga_bfd_copy_private_bfd_data (bfd *, bfd *);
static bool amiga_bfd_copy_private_section_data (bfd *,
	sec_ptr, bfd *, sec_ptr, struct bfd_link_info *);
static bool amiga_slurp_armap (bfd *);
static void amiga_truncate_arname (bfd *, const char *, char *);
static bfd_cleanup amiga_archive_p (bfd *);
static bfd *amiga_openr_next_archived_file (bfd *, bfd *);
static void * amiga_read_ar_hdr (bfd *);
static int amiga_generic_stat_arch_elt (bfd *, struct stat *);
static bool amiga_gc_sections (bfd *abfd, struct bfd_link_info *info);


/* #define DEBUG_AMIGA 1 */
#if DEBUG_AMIGA
#include <stdarg.h>
static void
error_print (const char *fmt, ...)
{
  va_list args;
  va_start (args, fmt);
  vfprintf (stderr, fmt, args);
  va_end (args);
}
#define DPRINT(L,x) if (L>=DEBUG_AMIGA) error_print x
#else
#define DPRINT(L,x)
#endif

reloc_howto_type howto_table[R__MAX] =
{
	HOWTO(H_ABS32,   /* type */
	  0,          /* rightshift */
      4,          /* size */
      32,         /* bitsize */
      false,      /* pc_relative */
      0,          /* bitpos */
      complain_overflow_bitfield,/* complain_on_overflow */
      0,          /* special_function */
      "RELOC32",  /* textual name */
      false,      /* partial_inplace */
      0xffffffff, /* src_mask */
      0xffffffff, /* dst_mask */
      false 	/* pcrel_offset */
  ),
  HOWTO(H_ABS16, 0,  2, 16, false, 0, complain_overflow_bitfield, 0, "RELOC16",    false, 0x0000ffff, 0x0000ffff, false),
  HOWTO(H_ABS8,  0,  1,  8, false, 0, complain_overflow_bitfield, 0, "RELOC8",     false, 0x000000ff, 0x000000ff, false),
  HOWTO(H_PC32,  0,  4, 32, true,  0, complain_overflow_signed,   0, "RELRELOC32", false, 0xffffffff, 0xffffffff, true ),
  HOWTO(H_PC16,  0,  2, 16, true,  0, complain_overflow_signed,   0, "RELRELOC16", false, 0x0000ffff, 0x0000ffff, true ),
  HOWTO(H_PC8,   0,  1,  8, true,  0, complain_overflow_signed,   0, "RELRELOC8",  false, 0x000000ff, 0x000000ff, true ),
  HOWTO(H_SD32,  0,  4, 32, false, 0, complain_overflow_bitfield, 0, "DREL32",     false, 0xffffffff, 0xffffffff, false),
  HOWTO(H_SD16,  0,  2, 16, false, 0, complain_overflow_bitfield, 0, "DREL16",     false, 0x0000ffff, 0x0000ffff, false),
  HOWTO(H_SD8,   0,  1,  8, false, 0, complain_overflow_bitfield, 0, "DREL8",      false, 0x000000ff, 0x000000ff, false),
  HOWTO(H_PC26,  0,  4, 26, true,  0, complain_overflow_signed,   0, "RELRELOC26", false, 0x03fffffc, 0x03fffffc, true )
};

/* Determine the on-disk relocation size.
   AmigaOS upto 3.9 goofed parsing HUNK_RELRELOC32 within an executable
   and reads the hunk data as 16bit words.  */
static bool
amiga_reloc_long_p (unsigned long type, bool isload)
{
  if (type == HUNK_RELOC32SHORT
      || (isload && (type == HUNK_DREL32 || type == HUNK_RELRELOC32)))
    return false;
  return true;
}

static reloc_howto_type *
howto_for_raw_reloc (unsigned long type, bool isload)
{
  switch (type)
  {
  case HUNK_ABSRELOC32:
  case HUNK_RELOC32SHORT:
    return &howto_table[R_ABS32];
  case HUNK_RELRELOC16:
    return &howto_table[R_PC16];
  case HUNK_RELRELOC8:
    return &howto_table[R_PC8];
  case HUNK_DREL32:
    return &howto_table[isload ? R_ABS32 : R_SD32];
  case HUNK_DREL16:
    return &howto_table[R_SD16];
  case HUNK_DREL8:
    return &howto_table[R_SD8];
  case HUNK_RELRELOC32:
    return &howto_table[R_PC32];
  case HUNK_ABSRELOC16:
    return &howto_table[R_ABS16];
  case HUNK_RELRELOC26:
    return &howto_table[R_PC26];
  default:
    return NULL;
  }
}

static reloc_howto_type *
howto_for_reloc (unsigned long type)
{
  switch (type)
  {
  case EXT_ABSREF32:
  case EXT_ABSCOMMON:
    return &howto_table[R_ABS32];
  case EXT_ABSREF16:
    return &howto_table[R_ABS16];
  case EXT_ABSREF8:
    return &howto_table[R_ABS8];
  case EXT_RELREF32:
  case EXT_RELCOMMON:
    return &howto_table[R_PC32];
  case EXT_RELREF16:
    return &howto_table[R_PC16];
  case EXT_RELREF8:
    return &howto_table[R_PC8];
  case EXT_DEXT32:
  case EXT_DEXT32COMMON:
    return &howto_table[R_SD32];
  case EXT_DEXT16:
  case EXT_DEXT16COMMON:
    return &howto_table[R_SD16];
  case EXT_DEXT8:
  case EXT_DEXT8COMMON:
    return &howto_table[R_SD8];
  case EXT_RELREF26:
    return &howto_table[R_PC26];
  default:
    return NULL;
  }
}

/* The following are gross hacks that need to be fixed.  The problem is
   that the linker unconditionally references these values without
   going through any of bfd's standard interface.  Thus they need to
   be defined in a bfd module that is included in *all* configurations,
   and are currently in bfd.c, otherwise linking the linker will fail
   on non-Amiga target configurations. */

/* This one is used by the linker and tells us, if a debug hunk should
   be written out. */
extern int write_debug_hunk;

/* used with base-relative linking */
extern int amiga_base_relative;

/* used with -resident linking */
extern int amiga_resident;

static bool
get_long (bfd * abfd, unsigned long *n)
{
  if (bfd_read ((void *)n, 4, abfd) != 4)
    return false;
  *n = GL (n);
  return true;
}

static bool
get_word (bfd * abfd, unsigned long *n)
{
  if (bfd_read ((void *)n, 2, abfd) != 2)
    return false;
  *n = GW (n);
  return true;
}

static bfd_cleanup
amiga_object_p (bfd * abfd)
{
  unsigned long x;
  char buf[8];

  /* An Amiga object file must be at least 8 bytes long.  */
  if (bfd_read (buf, sizeof(buf), abfd) != sizeof(buf))
    {
      bfd_set_error (bfd_error_wrong_format);
      return NULL;
    }

  if (bfd_seek (abfd, 0, SEEK_SET) != 0)
    return NULL;

  /* Does it look like an Amiga object file?  */
  x = GL (&buf[0]);
  if ((x != HUNK_UNIT) && (x != HUNK_HEADER))
    {
      /* Not an Amiga file.  */
      bfd_set_error (bfd_error_wrong_format);
      return NULL;
    }

  /* Can't fail and return (but must be declared bool to suit
     other bfd requirements).  */
  (void) amiga_mkobject (abfd);

  AMIGA_DATA(abfd)->IsLoadFile = (x == HUNK_HEADER);

  if (!amiga_digest_file (abfd))
    {
      /* Something went wrong.  */
      DPRINT(20,("bfd parser stopped at offset 0x%lx\n",bfd_tell(abfd)));
      return NULL;
    }

  if (AMIGA_DATA(abfd)->IsLoadFile)
    {
      /* A load file is an executable.  The hunk format doesn't store
	 section addresses, but ld placed the hunks one after the other
	 from 0 (see amiga_place_hunks), and the DWARF in the debug hunk
	 was resolved against those addresses.  Give the loadable sections
	 the same addresses, so that a debugger can relocate each hunk to
	 wherever AmigaOS loaded it.  The writer uses no addresses, so
	 objcopy and strip write the same hunks; as for an ELF executable,
	 --strip-unneeded drops every symbol.  */
      bfd_vma vma = 0;
      sec_ptr p;

      abfd->flags |= EXEC_P;
      for (p = abfd->sections; p != NULL; p = p->next)
	if ((p->flags & SEC_DEBUGGING) != 0)
	  /* The debug hunk is not loaded, so it takes no addresses: at
	     VMA 0 it would overlap the program's.  */
	  p->flags &= ~SEC_ALLOC;
	else if ((p->flags & SEC_ALLOC) != 0)
	  {
	    vma = BFD_ALIGN (vma, (bfd_vma) 1 << p->alignment_power);
	    p->vma = p->lma = vma;
	    vma += p->size;
	  }
    }

  /* Hunk headers do not encode the processor.  Prefer the traditional
     m68k default where supported, falling back to PowerPC for WarpOS.  */
  abfd->arch_info = bfd_scan_arch ("m68k:68000");
  if (abfd->arch_info == NULL)
    abfd->arch_info = bfd_scan_arch ("powerpc:common");

  return _bfd_no_cleanup;
}

static sec_ptr amiga_get_section_by_hunk_number (bfd *abfd, long hunk_number)
{
  /* The section found last, so we don't have to search the entire list
     every time.  It is kept in the bfd, which frees it: a bfd opened
     after this one was closed may get its address, as strip does with
     its second file or the next archive member.  */
  sec_ptr last = AMIGA_DATA (abfd)->last_hunk_section;
  sec_ptr p;

  if (last != NULL && last->target_index == hunk_number)
    return last;
  for (p = abfd->sections; p != NULL; p = p->next)
    if (p->target_index == hunk_number)
      {
	AMIGA_DATA (abfd)->last_hunk_section = p;
	return p;
      }
  BFD_FAIL ();
  return NULL;
}

static bool
amiga_add_reloc (
     bfd *abfd,
     sec_ptr section,
     bfd_size_type offset,
     amiga_symbol_type *symbol,
     long symidx,
     reloc_howto_type *howto,
     long target_hunk)
{
  amiga_reloc_type *reloc;
  sec_ptr target_sec;

  reloc = (amiga_reloc_type *) bfd_alloc (abfd, sizeof (amiga_reloc_type));
  if (reloc == NULL)
    return false;

  abfd->flags |= HAS_RELOC;
  section->flags |= SEC_RELOC;

  if (amiga_per_section(section)->reloc_tail)
    amiga_per_section(section)->reloc_tail->next = reloc;
  else
    section->relocation = &reloc->relent;
  amiga_per_section(section)->reloc_tail = reloc;

  reloc->relent.sym_ptr_ptr = &reloc->symbol;
  reloc->symidx = symbol == NULL ? -1 : symidx;
  reloc->relent.address = offset;
  reloc->relent.addend = 0;
  reloc->relent.howto = howto;

  reloc->next = NULL;
  if (symbol == NULL)
    { /* relative to section */
    target_sec = amiga_get_section_by_hunk_number (abfd, target_hunk);
    if (target_sec)
	  reloc->symbol = target_sec->symbol;
    else
      return false;
  }
  else
      reloc->symbol = &symbol->symbol;

  return true;
}

/* BFD doesn't currently allow multiple sections with the same
   name, so we try a little harder to get a unique name.  */
sec_ptr
amiga_make_unique_section (
     bfd *abfd,
     const char *name)
{
  sec_ptr section;

  bfd_set_error (bfd_error_no_error);
  section = bfd_make_section (abfd, name);
  if ((section == NULL) && (bfd_get_error() == bfd_error_no_error))
    {
      section = bfd_make_section_anyway (abfd, name);
    }
  return section;
}

#define AMIGA_LTO_DEBUG_MAGIC 0x4c544f31 /* "LTO1" */
#define AMIGA_LTO_GCCPK_UNDEF 2
#define AMIGA_LTO_GCCPK_WEAKUNDEF 3

static bool
amiga_is_lto_section_name (const char *name)
{
  return (name != NULL
	  && (strncmp (name, ".gnu.lto", 8) == 0
	      || strncmp (name, ".gnu.debuglto", 13) == 0));
}

static bool
amiga_skip_loadfile_section (const char *name)
{
  return (name != NULL
	  && (strcmp (name, ".stab") == 0
	      || strcmp (name, ".stabstr") == 0
	      || strcmp (name, ".dwarf2") == 0
	      || strcmp (name, ".comment") == 0
	      || strcmp (name, ".gnu.attributes") == 0
	      || amiga_is_lto_section_name (name)));
}

/* True for a section that write_section_contents emits as HUNK_DEBUG
   rather than as a code, data or bss hunk.  LoadSeg skips such hunks, so
   they must not be counted in the HUNK_HEADER table.  Besides the merged
   .dwarf2 and stab sections this covers whatever a linker script routes
   into an output section of its own without allocating it, such as a
   ".dwarf" section collecting the .debug_* input sections.  */

bool
amiga_is_loadfile_debug_section (const asection *p)
{
  return (amiga_skip_loadfile_section (p->name)
	  || amiga_is_dwarf_section_name (p->name)
	  || (p->flags & (SEC_CODE | SEC_DATA | SEC_LOAD | SEC_ALLOC)) == 0);
}

static bool
parse_archive_units (
     bfd *abfd,
     int *n_units,
     file_ptr filesize,
     bool one,			/* parse only the first unit? */
     struct arch_syms **syms,
     symindex *symcount)
{
  struct arch_syms *nsyms,*syms_tail=NULL;
  unsigned long unit_offset = (unsigned long)-1,defsym_pos=0;
  unsigned long hunk_type,type,len,no,n;
  symindex defsymcount=0;
  char * last_name = 0;
  bfd_vma stab_pos = 0;
  bfd_vma stabstr_pos = 0;
  unsigned stab_size = 0, stabstr_size = 0;

  *n_units = 0;
  while (get_long (abfd, &hunk_type))
    {
      switch (HUNK_VALUE(hunk_type))
	{
    case HUNK_END:
      break;
    case HUNK_UNIT:
      unit_offset = bfd_tell (abfd) - 4;
      (*n_units)++;
	  if (one && *n_units > 1)
	    {
	if (bfd_seek (abfd, -4, SEEK_CUR) != 0)
	  return false;
	return true;
      }
	  stab_pos = stabstr_pos = 0;
	  /* fall through */
    case HUNK_NAME:
	  if (!get_long (abfd, &len))
	    return false;

	  /* check for .stab and .stabstr. */
	  if (len <= 16)
	    {
	      static char name[16*4 + 1];
	      if (bfd_read (name, len<<2, abfd) != len<<2)
		return false;
	      name[len<<2] = 0;
	      last_name = name;
#ifdef DEBUG_AMIGA
	      if (HUNK_VALUE(hunk_type) == HUNK_UNIT)
		DPRINT(10, ("unit: %s\n", last_name));
#endif
	    }
	  else if (bfd_seek (abfd, HUNK_VALUE (len) << 2, SEEK_CUR))
	    return false;
	  break;
    case HUNK_CODE:
    case HUNK_DATA:
    case HUNK_PPC_CODE:
	  last_name = 0;
	  if (!get_long (abfd, &len) || bfd_seek (abfd, HUNK_VALUE (len) << 2, SEEK_CUR))
	    return false;
	  break;
	case HUNK_DEBUG:
	  if (!get_long (abfd, &len))
	    return false;
	  if (last_name)
	    {
	      if (0 == strcmp (".stab", last_name))
		{
		  stab_size = HUNK_VALUE (len) << 2;
		  stab_pos = bfd_tell (abfd);
		}
	      else if (0 == strcmp (".stabstr", last_name))
		{
		  stabstr_size = HUNK_VALUE (len) << 2;
		  stabstr_pos = bfd_tell (abfd);
		}
	      last_name = 0;

	      /*
	       * Create arch_syms for the stab entries.
	       */
	      if (stab_pos && stabstr_pos)
		{
		  bfd_vma last_pos = bfd_tell (abfd);
		  unsigned char * stabstrdata = (unsigned char *) bfd_alloc (abfd, stabstr_size);
		  if (!stabstrdata)
		    return false;
		  if (bfd_seek (abfd, stabstr_pos, SEEK_SET))
		    return false;
		  if (bfd_read (stabstrdata, stabstr_size, abfd) != stabstr_size)
		    return false;

		  unsigned char * stabdata = (unsigned char *) bfd_alloc (abfd, stab_size);
		  if (!stabdata)
		    return false;
		  if (bfd_seek (abfd, stab_pos, SEEK_SET))
		    return false;
		  if (bfd_read (stabdata, stab_size, abfd) != stab_size)
		    return false;

		  {unsigned i; for (i = 0; i < stab_size; i += 12)
		    {
		      unsigned str_offset = bfd_getb32 (stabdata + i);
		      char ctype = stabdata[i + 4];

		      switch (ctype)
			{
			default:
			  continue;

			case N_WARNING:
			case N_INDR | N_EXT:
			  i += 12; // skip next
			  break;
			}

		      if (str_offset > stabstr_size)
	return false;

		      nsyms = (struct arch_syms *) bfd_alloc (abfd, sizeof(struct arch_syms));
		      nsyms->next = NULL;
		      if (syms_tail)
			syms_tail->next = nsyms;
		      else
			*syms = nsyms;
		      syms_tail = nsyms;

		      nsyms->offset = stab_pos + 1;
		      nsyms->size = 12;
		      nsyms->unit_offset = unit_offset;

		      nsyms->name = (char *) stabstrdata + str_offset;
		      DPRINT(20,("sym: %s\n", nsyms->name));
		      ++defsymcount;
		    }}
		  if (bfd_seek (abfd, last_pos, SEEK_SET) != 0)
		    return false;
		  stab_pos = stabstr_pos = 0;
		}
	    }

	  if (bfd_seek (abfd, HUNK_VALUE (len) << 2, SEEK_CUR))
	    return false;
      break;
    case HUNK_BSS:
      if (!get_long (abfd, &len))
	return false;
      break;
    case HUNK_ABSRELOC32:
    case HUNK_RELRELOC16:
    case HUNK_RELRELOC8:
    case HUNK_SYMBOL:
    case HUNK_DREL32:
    case HUNK_DREL16:
    case HUNK_DREL8:
    case HUNK_RELRELOC32: /* 32bit data in an object file! */
    case HUNK_ABSRELOC16:
    case HUNK_RELRELOC26:
	  for (;;)
	    {
	/* read offsets count */
	if (!get_long (abfd, &no))
	  return false;
	if (!no)
	  break;
	/* skip hunk+offsets */
	if (bfd_seek (abfd, (no+1)<<2, SEEK_CUR))
	  return false;
      }
      break;
    case HUNK_RELOC32SHORT:
	  for (;;)
	    {
	/* read offsets count */
	if (!get_word (abfd, &no))
	  return false;
	if (!no)
	  break;
	/* skip hunk+offsets */
	if (bfd_seek (abfd, (no+1)<<1, SEEK_CUR))
	  return false;
      }
      if ((bfd_tell (abfd) & 2) && bfd_seek (abfd, 2, SEEK_CUR))
        return false;
      break;
    case HUNK_EXT:
      if (!get_long (abfd, &n))
	return false;
	  while (n)
	    {
	len = n & 0xffffff;
	type = (n>>24) & 0xff;
	if (EXT_HAS_FLAGS (type)) type &= ~(EXT_WEAK | EXT_LOCAL);
	      switch (type)
		{
	case EXT_SYMB:
	case EXT_DEF:
	case EXT_ABS:
	  /* retain the positions of defined symbols for each object
	     in the archive. They'll be used later to build a
	     pseudo-armap, which _bfd_generic_link_add_archive_symbols
	     needs */
	    defsym_pos = bfd_tell (abfd) - 4;
	  /* skip name & value */
	  if (bfd_seek (abfd, (len+1)<<2, SEEK_CUR))
	    return false;
	  break;

	case EXT_ABSREF32:
	case EXT_RELREF16:
	case EXT_RELREF8:
	case EXT_DEXT32:
	case EXT_DEXT16:
	case EXT_DEXT8:
	case EXT_RELREF32:
	case EXT_ABSREF16:
	case EXT_ABSREF8:
	case EXT_RELREF26:
	  /* skip name */
	  if (bfd_seek (abfd, len<<2, SEEK_CUR))
	    return false;
	  /* skip references */
	  if (!get_long (abfd, &no))
	    return false;
	  if (no && bfd_seek (abfd, no<<2, SEEK_CUR))
	    return false;
	  break;

	case EXT_ABSCOMMON:
		  defsym_pos = bfd_tell (abfd) - 4;
		  // fall through
	case EXT_RELCOMMON:
	case EXT_DEXT32COMMON:
	case EXT_DEXT16COMMON:
	case EXT_DEXT8COMMON:
	  /* skip name & value */
	  if (bfd_seek (abfd, (len+1)<<2, SEEK_CUR))
	    return false;
	  /* skip references */
	  if (!get_long (abfd, &no))
	    return false;
	  if (no && bfd_seek (abfd, no<<2, SEEK_CUR))
	    return false;
	  break;

	default: /* error */
		  bfd_msg ("unexpected type %ld(0x%lx) in hunk_ext1 at offset 0x%lx", type, type, (long unsigned int)bfd_tell (abfd));
	  return false;
	}

		if (defsym_pos != 0 && syms)
		  {
	/* there are some defined symbols, keep enough information on
	   them to simulate an armap later on */
	nsyms = (struct arch_syms *) bfd_alloc (abfd, sizeof (struct arch_syms));
	nsyms->next = NULL;
	if (syms_tail)
	  syms_tail->next = nsyms;
	else
	  *syms = nsyms;
	syms_tail = nsyms;
	nsyms->offset = defsym_pos;
	nsyms->size = bfd_tell (abfd) - defsym_pos;
	nsyms->unit_offset = unit_offset;
		    nsyms->name = 0;

		    ++defsymcount;
		    defsym_pos = 0;
      }

	      if (!get_long (abfd, &n))
		return false;
	    }
      break; /* of HUNK_EXT */

    default:
      return false;
    }
  }
  if (syms && symcount)
    *symcount = defsymcount;
  return (bfd_tell (abfd) == filesize);
}

static bool amiga_digest_file (
  bfd *abfd)
{
  ufile_ptr file_size;
  unsigned long tmp;

  if (!get_long (abfd, &tmp))
    {
      bfd_set_error (bfd_error_wrong_format);
      return false;
    }

  switch (HUNK_VALUE (tmp))
    {
    case HUNK_UNIT:
      /* Read the unit(s) */
      file_size = bfd_get_file_size(abfd);
/*
      while ((pos=bfd_tell (abfd)) < stat_buffer.st_size)
	{*/
      if (!amiga_read_unit (abfd, file_size))
	return false;
      if (abfd->arelt_data)
	arelt_size (abfd) = bfd_tell (abfd);
/*	}*/
      break;

    case HUNK_HEADER:
      /* This is a load file */
      if (!amiga_read_load (abfd))
	return false;
      break;
    }

  return true;
}/* of amiga_digest_file */


/* Read in Unit file */
/* file pointer is located after the HUNK_UNIT LW */
static bool
amiga_read_unit (
     bfd *abfd,
     file_ptr size)
{
  unsigned long hunk_number=0,hunk_type,tmp;

  /* read LW length of unit's name */
  if (!get_long (abfd, &tmp))
    return false;

  /* and skip it (FIXME maybe) */
  if (bfd_seek (abfd, tmp<<2, SEEK_CUR))
    return false;

  while (bfd_tell (abfd) < size)
    {
      if (!get_long (abfd, &hunk_type))
	return false;

      /* Now there may be CODE, DATA, BSS, SYMBOL, DEBUG, RELOC Hunks */
      switch (HUNK_VALUE (hunk_type))
	{
	case HUNK_UNIT:
	  /* next unit, seek back and return */
	  return (bfd_seek (abfd, -4, SEEK_CUR) == 0);

	case HUNK_DEBUG:
	  /* we don't parse hunk_debug at the moment */
	  if (!get_long (abfd, &tmp) || bfd_seek (abfd, tmp<<2, SEEK_CUR))
	    return false;
	  break;

	case HUNK_NAME:
	case HUNK_CODE:
	case HUNK_DATA:
	case HUNK_BSS:
	case HUNK_PPC_CODE:
	  /* Handle this hunk, including relocs, etc.
	     The finishing HUNK_END is consumed by the routine */
	  if (!amiga_handle_cdb_hunk (abfd, hunk_type, hunk_number++, 0, -1))
	    return false;
	  break;

	case HUNK_END:
		break;

	default:
	  /* Something very nasty happened: invalid hunk occured... */
	  bfd_set_error (bfd_error_wrong_format);
	  return false;
	  break;
	}/* Of switch hunk_type */

      /* Next hunk */
    }
  return true;
}

#ifdef __GNUC__
#pragma GCC diagnostic ignored "-Wstack-usage="
#endif
/* Read a load file */
static bool
amiga_read_load (
  bfd *abfd)
{
  unsigned long *hunk_attributes,*hunk_sizes;
  unsigned long max_hunk_number,hunk_type,i;
  char buf[16];

  /* Read hunk lengths (and memory attributes...) */
  /* Read in each hunk */

  if (bfd_read (buf, sizeof(buf), abfd) != sizeof(buf))
    return false;

  /* If there are resident libs: abort (obsolete feature) */
  if (GL (&buf[0]) != 0)
    return false;

  max_hunk_number = GL (&buf[4]);

  /* Sanity */
  if (max_hunk_number<1)
    {
      bfd_set_error (bfd_error_wrong_format);
      return false;
    }

  AMIGA_DATA(abfd)->nb_hunks = max_hunk_number;

  /* Num of root hunk must be 0 */
  if (GL (&buf[8]) != 0)
    {
      bfd_set_error (bfd_error_wrong_format);
      return false;
    }

  /* Num of last hunk must be mhn-1 */
  if (GL (&buf[12]) != max_hunk_number-1)
    {
      bfd_msg ("Overlay loadfiles are not supported");
      bfd_set_error (bfd_error_wrong_format);
      return false;
    }

  hunk_sizes = alloca (max_hunk_number * sizeof (unsigned long));
  hunk_attributes = alloca (max_hunk_number * sizeof (unsigned long));
  if (hunk_sizes == NULL || hunk_attributes == NULL)
    {
      bfd_set_error (bfd_error_no_memory);
      return false;
    }

  /* Now, read in sizes and memory attributes */
  for (i=0; i<max_hunk_number; i++)
    {
      if (!get_long (abfd, &hunk_sizes[i]))
	return false;
      switch (HUNK_ATTRIBUTE (hunk_sizes[i]))
	{
	case HUNK_ATTR_CHIP:
	  hunk_attributes[i] = MEMF_CHIP;
	  break;
	case HUNK_ATTR_FAST:
	  hunk_attributes[i] = MEMF_FAST;
	  break;
	case HUNK_ATTR_FOLLOWS:
	  if (!get_long (abfd, &hunk_attributes[i]))
	    return false;
	  break;
	default:
	  hunk_attributes[i] = 0;
	  break;
	}
      hunk_sizes[i] = HUNK_VALUE (hunk_sizes[i]) << 2;
    }

  for (i=0; i<max_hunk_number; i++)
    {
      if (!get_long (abfd, &hunk_type))
	return false;

      /* This may be HUNK_NAME, CODE, DATA, BSS, DEBUG */
      switch (HUNK_VALUE (hunk_type))
	{
	case HUNK_NAME:
	case HUNK_CODE:
	case HUNK_DATA:
	case HUNK_BSS:
	case HUNK_PPC_CODE:
	  if (!amiga_handle_cdb_hunk (abfd, hunk_type, i,
				      hunk_attributes[i], hunk_sizes[i]))
	    {
	      bfd_set_error (bfd_error_wrong_format);
	      return false;
	    }
	  break;

	case HUNK_DEBUG:
	  if (--i,!amiga_handle_cdb_hunk (abfd, hunk_type, -1, 0, 0))
	    {
	      bfd_set_error (bfd_error_wrong_format);
	      return false;
	    }
	  break;

	default:
	  /* invalid hunk */
	  bfd_set_error (bfd_error_wrong_format);
	  return false;
	  break;
	}/* Of switch */
    }

  /* read stab  */
  if (get_long (abfd, &hunk_type) && hunk_type == HUNK_DEBUG)
    {
      unsigned long sz;
      if (get_long (abfd, &sz))
	if (bfd_seek(abfd, -4, SEEK_CUR) >= 0)
	  amiga_handle_cdb_hunk (abfd, hunk_type, -1, 0, sz * 4);
    }

  return true;
}/* Of amiga_read_load */


/* Handle NAME, CODE, DATA, BSS, DEBUG Hunks */
static bool
amiga_handle_cdb_hunk (
     bfd *abfd,
     unsigned long hunk_type,
     unsigned long hunk_number,
     unsigned long hunk_attribute,
     unsigned long hunk_size)
/* If hunk_size==-1, then we are digesting a HUNK_UNIT */
{
  sec_ptr current_section;
  char *sec_name = "",*current_name=NULL;
  unsigned long len,tmp;
  int secflags,is_load=(hunk_size!=(unsigned long)-1);

  if (HUNK_NAME == HUNK_VALUE (hunk_type)) /* get name */
    {
      if (!get_long (abfd, &tmp))
	return false;

      len = HUNK_VALUE (tmp) << 2;
      if (len != 0)
	{
	  current_name = bfd_alloc (abfd, len+1);
	  if (!current_name)
	    return false;

	  if (bfd_read (current_name, len, abfd) != len)
	    return false;

	  current_name[len] = '\0';
	  if (current_name[0] == '\0')
	    {
	       bfd_release (abfd, current_name);
	       current_name = NULL;
	    }
	}

      if (!get_long (abfd, &hunk_type))
	return false;
    }

  /* file_pointer is now after hunk_type */
  secflags = 0;
  switch (HUNK_VALUE (hunk_type))
    {
    case HUNK_CODE:
    case HUNK_PPC_CODE:
      secflags = SEC_ALLOC | SEC_LOAD | SEC_CODE | SEC_HAS_CONTENTS;
      sec_name = ".text";
      goto do_section;

    case HUNK_DATA:
      secflags = SEC_ALLOC | SEC_LOAD | SEC_DATA | SEC_HAS_CONTENTS;
      sec_name = ".data";
      goto do_section;

    case HUNK_BSS:
      secflags = SEC_ALLOC;
      sec_name = ".bss";

    do_section:
      if (!current_name)
	current_name = sec_name;
      if (!get_long (abfd, &tmp))
	return false;
      len = HUNK_VALUE (tmp) << 2; /* Length of section */
      if (!is_load)
	{
	  /* The memory flags are in the size word, or in the type word as
	     Devpac and PhxAss write them.  */
	  hunk_attribute = HUNK_ATTRIBUTE (tmp);
	  if (hunk_attribute == 0)
	    hunk_attribute = HUNK_ATTRIBUTE (hunk_type);
	  hunk_attribute=(hunk_attribute==HUNK_ATTR_CHIP)?MEMF_CHIP:
			 (hunk_attribute==HUNK_ATTR_FAST)?MEMF_FAST:0;
	}

      /* Make new section */
      current_section = amiga_make_unique_section (abfd, current_name);
      if (!current_section)
	return false;

	  if (amiga_is_dwarf_section_name (current_section->name))
	    {
		  unsigned long real_len;
		  bfd_vma cpos = bfd_tell(abfd);

		  get_long (abfd, &real_len);
		  if (((real_len + 7) & ~3) == len)
		    {
			  len = real_len;
			  current_section->alignment_power = 0;
		    }
		  else if (bfd_seek (abfd, cpos, SEEK_SET))
		    return false;
	    }

      /* Read only the payload of an LTO section: the writer adds the
	 "LTO1" header again, and ld -r doubled it.  */
      if (amiga_is_lto_section_name (current_section->name) && len >= 8)
	{
	  unsigned long magic, payload_len;
	  bfd_vma cpos = bfd_tell (abfd);

	  if (!get_long (abfd, &magic) || !get_long (abfd, &payload_len))
	    return false;
	  if (magic == AMIGA_LTO_DEBUG_MAGIC && payload_len <= len - 8)
	    len = payload_len;
	  else if (bfd_seek (abfd, cpos, SEEK_SET))
	    return false;
	}

      current_section->filepos = bfd_tell (abfd);
      /* For a loadfile, the section size in memory comes from the
	 hunk header. The size on disk may be smaller. */
      current_section->size = current_section->rawsize =
	((hunk_size==(unsigned long)-1) ? len : hunk_size);
      current_section->target_index = hunk_number;
      bfd_set_section_flags (current_section, secflags);

      amiga_per_section(current_section)->disk_size = len; /* size on disk */
      amiga_per_section(current_section)->attribute = hunk_attribute;
      amiga_per_section (current_section)->ppc_code
	= HUNK_VALUE (hunk_type) == HUNK_PPC_CODE;

      /* SBF: reserve symbol space for parsed stabs. */
      if (HUNK_VALUE (hunk_type) == HUNK_DEBUG && current_name && (0 == strcmp (current_name, ".stab")))
	{
	  /* read the content and scan for stabs to create BSF_CONSTRUCTORS. */
	  char buf[12];
	  while (len > 0)
	    {
	      len -= sizeof(buf);
	      if (bfd_read (buf, sizeof(buf), abfd) != sizeof(buf))
		return false;

	      switch (buf[4])
		{
		case N_INDR | N_EXT:
		case N_WARNING:
		case N_UNDF | N_EXT:
		case N_ABS | N_EXT:
		case N_TEXT | N_EXT:
		case N_DATA | N_EXT:
		case N_SETV | N_EXT:
		case N_BSS | N_EXT:
		case N_COMM | N_EXT:
		case N_SETA:
		case N_SETA | N_EXT:
		case N_SETT:
		case N_SETT | N_EXT:
		case N_SETD:
		case N_SETD | N_EXT:
		case N_SETB:
		case N_SETB | N_EXT:
		case N_WEAKU:
		case N_WEAKA:
		case N_WEAKT:
		case N_WEAKD:
		case N_WEAKB:
		  abfd->symcount++;
		  break;
		}
	    }

	  /* We have symbols */
	  if (abfd->symcount)
	    abfd->flags |= HAS_SYMS;
	}
      else
	{
	  /* A code or data hunk of a load file can be shorter on disk
	     than in memory, where LoadSeg() clears the rest: the bss
	     that -fbaserel merges into the data hunk.  Read it now,
	     zero padded, as the section then reaches past the end of
	     the file, which bfd_get_full_section_contents refuses.  */
	  if ((secflags & SEC_LOAD) != 0 && len < current_section->size)
	    {
	      bfd_byte *contents = bfd_zalloc (abfd, current_section->size);

	      if (contents == NULL
		  || bfd_read (contents, len, abfd) != len
		  || bfd_seek (abfd, current_section->filepos, SEEK_SET))
		return false;
	      current_section->contents = contents;
	      current_section->flags |= SEC_IN_MEMORY;
	    }

	  /* skip the contents */
	  if ((secflags & SEC_HAS_CONTENTS)
	      && bfd_seek (abfd, (len + 3) & ~3, SEEK_CUR))
	    return false;
	}

      if (!amiga_handle_rest (abfd, current_section, is_load))
	return false;
      break;

      /* Currently, there is one debug hunk per executable, instead of one
	 per unit as it would with a "standard" AmigaOS implementation. So
	 the debug hunk is at the same level as code/data/bss.
	 This will change in the future */
    case HUNK_DEBUG:
      /* handle .stab and .stabs as real sections. */
      if (current_name && (0 == strcmp (current_name, ".stab") || 0 == strcmp (current_name, ".stabstr")
	  || amiga_is_dwarf_section_name (current_name)
	  || amiga_is_lto_section_name (current_name)))
	{
	  secflags = SEC_DEBUGGING | SEC_HAS_CONTENTS;
	  goto do_section;
	}

      /* format of gnu debug hunk is:
	  HUNK_DEBUG
	      N
	    ZMAGIC
	  symtabsize
	  strtabsize
	  symtabdata  [length=symtabsize]
	  strtabdata  [length=strtabsize]
	  [pad bytes]
	  */

      /* read LW length */
      if (!get_long (abfd, &tmp))
	return false;
      len = tmp << 2;
      if (len > 12)
	{
	  char buf[12];
	  if (bfd_read (buf, sizeof(buf), abfd) != sizeof(buf))
	    return false;
	  if (GL (&buf[0]) == ZMAGIC) /* GNU DEBUG HUNK */
	    {
	      amiga_data_type *amiga_data=AMIGA_DATA(abfd);
	      /* FIXME: we should add the symbols in the debug hunk to symtab... */
	      /* SBF: no, we should not. */
	      amiga_data->symtab_size = GL (&buf[4]);
	      amiga_data->stringtab_size = GL (&buf[8]);
	      adata(abfd).sym_filepos = bfd_tell (abfd);
	      adata(abfd).str_filepos = adata(abfd).sym_filepos + amiga_data->symtab_size;

	      /* SBF: the next sections are needed by gdb. */
	      /* Also make .stab section */
	      current_section = amiga_make_unique_section (abfd, ".stab");
	      if (!current_section)
	    	  return false;

	      current_section->filepos = adata(abfd).sym_filepos;
	      current_section->size = amiga_data->symtab_size;
	      current_section->target_index = hunk_number;
	      bfd_set_section_flags (current_section, SEC_ALLOC | SEC_DEBUGGING | SEC_HAS_CONTENTS);

	      amiga_per_section(current_section)->disk_size = amiga_data->symtab_size; /* size on disk */
	      amiga_per_section(current_section)->attribute = 0;

	      /* Also make .stabstr section */
	      current_section = amiga_make_unique_section (abfd, ".stabstr");
	      if (!current_section)
	    	  return false;

	      current_section->filepos = adata(abfd).str_filepos;
	      current_section->size = amiga_data->stringtab_size;
	      current_section->target_index = hunk_number + 1;
	      bfd_set_section_flags (current_section, SEC_ALLOC | SEC_DEBUGGING | SEC_HAS_CONTENTS);

	      amiga_per_section(current_section)->disk_size = amiga_data->stringtab_size; /* size on disk */
	      amiga_per_section(current_section)->attribute = 0;
	    }
	  else   /* Not ZMAGIC -> treat as merged DWARF2 container */
	    {
	      /* The entire HUNK_DEBUG payload is one merged DWARF2 block.
		 We create a synthetic section named ".dwarf2" that covers
		 the whole hunk.  Later, in amigaread.c, after symbols are
		 loaded, we will reconstruct the individual .debug_* sections
		 using the __debug_*_start/__debug_*_end symbols emitted by
		 the linker script.  */

	      bfd_size_type dwarf_size = len;   /* already known */
	      bfd_vma dwarf_filepos = bfd_tell (abfd) - sizeof(buf);     /* start of hunk data */

	      current_section = amiga_make_unique_section (abfd, ".dwarf2");
	      if (!current_section)
		  return false;

	      current_section->filepos      = dwarf_filepos;
	      current_section->size         = dwarf_size;
	      current_section->target_index = hunk_number;

	      bfd_set_section_flags (current_section,
				     SEC_ALLOC | SEC_DEBUGGING | SEC_HAS_CONTENTS);

	      amiga_per_section (current_section)->disk_size = dwarf_size;
	      amiga_per_section (current_section)->attribute = 0;

	      /* Nothing more to do here - the real DWARF sections (.debug_info,
		 .debug_abbrev, .debug_line, .debug_str, etc.) will be created
		 later in amigaread.c once the symbol table is available.  */

	      if (bfd_seek (abfd, len - sizeof(buf), SEEK_CUR))
	    	  return false;

	      if (!amiga_handle_rest (abfd, current_section, is_load))
	    	  return false;

			break;
	    }

	  len -= sizeof(buf);
	}
      if (bfd_seek (abfd, len, SEEK_CUR))
	return false;
      break;

    default:
      bfd_set_error (bfd_error_wrong_format);
      return false;
      break;
    }/* switch (hunk_type) */

  return true;
}/* Of amiga_handle_cdb_hunk */


/* Handle rest of a hunk
   I.e.: Relocs, EXT, SYMBOLS... */
static bool
amiga_handle_rest (
     bfd *abfd,
     sec_ptr current_section,
     bool isload)
{
  amiga_per_section_type *asect=amiga_per_section(current_section);
  unsigned long hunk_type,hunk_value,relno,type,len,no;
  raw_reloc_type *relp;

  for (relno=0;;)
    {
      if (!get_long (abfd, &hunk_type))
	return false;
      hunk_value = HUNK_VALUE (hunk_type);
      switch (hunk_value)
	{
	case HUNK_END:
	  if (relno)
	    {
	      abfd->flags |= HAS_RELOC;
	      current_section->flags |= SEC_RELOC;
	      current_section->reloc_count = relno;
	    }
	  return true;
	  break;

	case HUNK_ABSRELOC32:
	case HUNK_RELRELOC16:
	case HUNK_RELRELOC8:
	case HUNK_DREL32:
	case HUNK_DREL16:
	case HUNK_DREL8:
	case HUNK_RELOC32SHORT:
	case HUNK_RELRELOC32:
	case HUNK_ABSRELOC16:
	case HUNK_RELRELOC26:
	  /* count and skip relocs */
	  relp = (raw_reloc_type *) bfd_alloc (abfd, sizeof (*relp));
	  relp->next = asect->relocs;
	  asect->relocs = relp;
	  relp->pos = bfd_tell (abfd) - 4;
	  relp->num = 0;
	  if (amiga_reloc_long_p (hunk_value, isload))
	    {
	      for (;;)
		{
	      if (!get_long (abfd, &no))
		return false;
	      if (!no)
		break;
	      relp->num += no;
	      if (!get_long (abfd, &relp->hunk))
		return false;
	      if (bfd_seek (abfd, (no)<<2, SEEK_CUR))
		return false;
	    }
	  }
	  else
	    {
	      for (;;)
		{
	      if (!get_word (abfd, &no))
		return false;
	      if (!no)
		break;
	      relp->num += no;
	      if (!get_word(abfd, &relp->hunk))
		return false;
	      if (bfd_seek (abfd, (no)<<1, SEEK_CUR))
		return false;
	    }
	    if ((bfd_tell (abfd) & 2) && bfd_seek (abfd, 2, SEEK_CUR))
	      return false;
	  }
	  relno += relp->num;
	  break;

	case HUNK_SYMBOL:
	  /* In a unit, we ignore these, since all symbol information
	     comes with HUNK_EXT, in a load file, these are added */
	  if (!isload)
	    {
	      asect->hunk_symbol_pos = bfd_tell (abfd);
	      for (;;)
		{
		/* size of symbol */
		if (!get_long (abfd, &no))
		  return false;
		if (!no)
		  break;
		/* skip the name */
		if (bfd_seek (abfd, (no+1)<<2, SEEK_CUR))
		  return false;
	      }
	      break;
	    }
	  /* We add these, by falling through... */
	  /* fall through */
	case HUNK_EXT:
	  /* We leave these alone, until they are requested by the user */
	  asect->hunk_ext_pos = bfd_tell (abfd);
	  /* A section of its own, such as .text._Z1fi, whose symbols are
	     all weak definitions is gcc's one-only (COMDAT) output.  A plain
	     .text or .data whose symbols happen to be all weak is not: the
	     dedup goes by section name, and would keep only the first of
	     them in the link.  Flag it now, at object read time:
	     ld's section_already_linked pass runs when an input is added
	     to the link, before its symbol table is read, and keeps the
	     first copy it sees.  Later copies are discarded without a size
	     or contents check, as ELF does for COMDAT groups: the same
	     inline function compiled at -O0 in the user's object and at
	     -O2 in libstdc++ differs in size, and a warning about that on
	     every link is noise.  Early LTO debug sections carry a weak
	     compilation-unit marker but distinct contents, so they are
	     left alone.  */
	  bool one_only = true;
	  unsigned long nsyms = 0;
	  for (;;)
	    {
	      aname_list_type * nlt;
	      if (!get_long (abfd, &no))
		return false;
	      if (!no)
		break;

	      /* symbol type and length */
	      type = (no>>24) & 0xff;
	      len = no & 0xffffff;
	      nsyms++;
	      if (!EXT_HAS_FLAGS (type) || (type & EXT_WEAK) == 0)
		one_only = false;	/* not weak */

	      /* read symbol name */
	      nlt = (aname_list_type *)bfd_zalloc(abfd, sizeof(aname_list_type) + (len << 2) + 1);
	      if (bfd_read (nlt + 1, len<<2, abfd) != len << 2)
		return false;

	      nlt->name = (char const *)(nlt + 1);
	      nlt->next = asect->sym_names;
	      asect->sym_names = nlt;

	      /* We have symbols */
	      abfd->flags |= HAS_SYMS;
	      abfd->symcount++;

		if (EXT_HAS_FLAGS (type)) type &= ~(EXT_WEAK | EXT_LOCAL);
	      switch (type)
		{
		case EXT_SYMB: /* Symbol hunks are relative to hunk start... */
		case EXT_DEF: /* def relative to hunk */
		case EXT_ABS: /* def absolute */
		  /* skip the value */
		  if (!get_long (abfd, &no))
		    return false;
		  break;

		case EXT_ABSCOMMON: /* Common ref/def */
		case EXT_RELCOMMON:
		case EXT_DEXT32COMMON:
		case EXT_DEXT16COMMON:
		case EXT_DEXT8COMMON:
		  /* FIXME: skip the size of common block */
		  if (!get_long (abfd, &no))
		    return false;

		  /* Fall through */

		case EXT_ABSREF32: /* 32 bit ref */
		case EXT_RELREF16: /* 16 bit ref */
		case EXT_RELREF8: /* 8 bit ref */
		case EXT_DEXT32: /* 32 bit baserel */
		case EXT_DEXT16: /* 16 bit baserel */
		case EXT_DEXT8: /* 8 bit baserel */
		case EXT_RELREF32:
		case EXT_ABSREF16:
		case EXT_ABSREF8:
		case EXT_RELREF26:
		  if (type != EXT_ABSCOMMON && type != EXT_RELCOMMON
		      && type != EXT_DEXT32COMMON && type != EXT_DEXT16COMMON
		      && type != EXT_DEXT8COMMON)
		    one_only = false;	/* a reference, not a definition */
		  if (!get_long (abfd, &no))
		    return false;
		  if (no)
		    {
		      relno += no;
		      /* skip references */
		      if (bfd_seek (abfd, no<<2, SEEK_CUR))
			return false;
		    }
		  break;

		default: /* error */
		  bfd_msg ("unexpected type %ld(0x%lx) in hunk_ext2 at offset 0x%lx", type, type, (long unsigned int)bfd_tell (abfd));
		  bfd_set_error (bfd_error_wrong_format);
		  return false;
		  break;
		}/* of switch type */
	    }
	  if (nsyms && one_only
	      && amiga_one_only_name (current_section->name)
	      && (current_section->flags & SEC_DEBUGGING) == 0)
	    current_section->flags |= SEC_LINK_ONCE | SEC_LINK_DUPLICATES_DISCARD;
	  break;

	case HUNK_DEBUG:
	  /* If a debug hunk is found at this position, the file has
	     been generated by a third party tool and the debug info
	     here are useless to us. Just skip the hunk, then. */
	  if (!get_long (abfd, &no) || bfd_seek (abfd, no<<2, SEEK_CUR))
	    return false;
	  break;

	default: /* error */
	  if (bfd_seek (abfd, -4, SEEK_CUR) != 0)
	    return false;
	  bfd_msg ("HUNK_END missing: unexpected hunktype %ld(0x%lx) at offset 0x%lx", hunk_type, hunk_type,
		   (long unsigned int)bfd_tell (abfd));
	  switch (hunk_value)
	    {
	    default:
	      bfd_set_error (bfd_error_wrong_format);
	      return false;
	    case HUNK_CODE:
	    case HUNK_DATA:
	    case HUNK_BSS:
	      return true;
	  }
	  break;
	}/* Of switch */
    }/* Of for */
  return true;
}/* of amiga_handle_rest */

static bool
amiga_mkobject (
  bfd *abfd)
{
  amiga_data_type *rawptr;
  rawptr = (amiga_data_type *) bfd_zalloc (abfd, sizeof (*rawptr));
  abfd->tdata.amiga_data = rawptr;
  return (rawptr!=NULL);
}

static bool
amiga_mkarchive (
  bfd *abfd)
{
  amiga_ardata_type *ar;
  ar = (amiga_ardata_type *) bfd_zalloc (abfd, sizeof (*ar));
  amiga_ardata (abfd) = ar;
  return (ar!=NULL);
}

/* write nb long words (possibly swapped out) to the output file */
static bool
write_longs (
     const unsigned long *in,
     unsigned long nb,
     bfd *abfd)
{
  unsigned char out[10*4];
  unsigned long i;

  while (nb)
    {
      for (i=0; i<nb && i<10; in++,i++)
        bfd_putb32 (in[0], &out[i*4]);
      if (bfd_write ((void *)out, 4*i, abfd) != 4*i)
	return false;
      nb -= i;
    }
  return true;
}

static bool
write_words (
     const unsigned long *in,
     unsigned long nb,
     bfd *abfd)
{
  unsigned char out[10*2];
  unsigned long i;

  while (nb)
    {
      for (i=0; i<nb && i<10; in++,i++)
        bfd_putb16 (in[0], &out[i*2]);
      if (bfd_write ((void *)out, 2*i, abfd) != 2*i)
	return false;
      nb -= i;
    }
  return true;
}

/* Amiga hunk fields are fixed-width even when bfd_size_type is wider than
   unsigned long, as it is on 64-bit Windows hosts.  Convert the value rather
   than passing a pointer to an incompatible representation.  */
static bool
write_bfd_size_long (bfd_size_type in, bfd *abfd)
{
  unsigned long value;

  if (in > 0xffffffffUL)
    {
      bfd_set_error (bfd_error_bad_value);
      return false;
    }
  value = (unsigned long) in;
  return write_longs (&value, 1, abfd);
}

static bool
write_bfd_size_word (bfd_size_type in, bfd *abfd)
{
  unsigned long value;

  if (in > 0xffffUL)
    {
      bfd_set_error (bfd_error_bad_value);
      return false;
    }
  value = (unsigned long) in;
  return write_words (&value, 1, abfd);
}

/* The size in longs of the table a -resident program appends to its
   text hunk: a count, then the offset of each relocation in SECTION, the
   .data output section, to .data itself.  The startup code applies them
   to its copy of the data hunk.  */
long
amiga_datadata_relocs (
     bfd *abfd,
     sec_ptr section)
{
  sec_ptr insection;
  asymbol *sym_p;
  unsigned int i;
  long relocs=1;

  for (i=0;i<section->reloc_count;i++)
    {
      arelent *r=section->orelocation[i];
      if (r == NULL)
	continue;
      sym_p=*(r->sym_ptr_ptr); /* The symbol for this relocation */
      insection=sym_p->section;

      /* Is reloc relative to a special section? */
      if (amiga_reloc_is_ext (abfd, sym_p))
	continue; /* Nothing to do, since this translates to HUNK_EXT */
      if (insection->output_section == section)
	relocs++;
    }
  return relocs;
}

/* In a load file, whether output section P is a hunk that LoadSeg loads,
   and the size in bytes the HUNK_HEADER table gives it, before rounding to
   longs.  Empty sections are dropped, except in a base-relative program,
   where they may get contents later on; there .bss is the end of the data
   hunk instead of a hunk of its own.  The text hunk of a -resident program
   ends with the amiga_datadata_relocs table.  amiga_write_object_contents
   writes the HUNK_HEADER from this, and amiga_place_hunks gives ld's
   sections the addresses the reader gives the hunks.  */
bool
amiga_loadfile_hunk_size (bfd *abfd, sec_ptr p, bfd_size_type *size)
{
  bfd_size_type sz = p->rawsize != 0 ? p->rawsize : p->size;
  sec_ptr s;

  if (amiga_is_loadfile_debug_section (p)
      || (sz == 0 && !amiga_base_relative)
      || (amiga_base_relative && strcmp (p->name, ".bss") == 0))
    return false;

  if (amiga_base_relative && amiga_resident && strcmp (p->name, ".text") == 0
      && (s = bfd_get_section_by_name (abfd, ".data")) != NULL)
    sz += amiga_datadata_relocs (abfd, s) * 4;
  else if (amiga_base_relative && strcmp (p->name, ".data") == 0
	   && (s = bfd_get_section_by_name (abfd, ".bss")) != NULL)
    sz += s->rawsize != 0 ? s->rawsize : s->size;
  *size = sz;
  return true;
}

/* Adjust the indices map when we decide not to output the section <sec> */
static void
remove_section_index (
     sec_ptr sec,
     int *index_map)
{
  int i=sec->index;
  for (sec=sec->next,index_map[i++]=-1; sec; sec=sec->next)
    (index_map[i++])--;
}

/* Adjust the indices map for a section written as HUNK_DEBUG: it stays in
   the output, but LoadSeg does not number it, so every later hunk moves
   up by one for relocations.  */
static void
skip_section_index (
     sec_ptr sec,
     int *index_map)
{
  int i=sec->index+1;
  for (sec=sec->next; sec; sec=sec->next)
    (index_map[i++])--;
}

static char const * debug_names[] =
{
  ".debug_frame",
  ".debug_info",
  ".debug_abbrev",
  ".debug_loclists",
  ".debug_aranges",
  ".debug_rnglists",
  ".debug_line",
  ".debug_str",
  ".debug_line_str",
  ".debug_types",
  ".debug_macro",
  ".debug_ranges",
  ".debug_addr",
  ".debug_str_offsets",
  0
};

static bool
amiga_pack_dwarf_sections (bfd *abfd, asection *dwarf, asection *tail)
{
    /* Dwarf-Liste in Array nach Namen einsortieren */
    asection *ordered[sizeof(debug_names)/sizeof(debug_names[0]) - 1] = { 0 };
    asection *s;
    int section_count = 0;

    DBG("amiga_pack_dwarf_sections: starting merge");

    /* First pass: order sections and collect debug info */
    for (s = dwarf; s; s = s->next)
      {
        for (int i = 0; debug_names[i]; ++i)
          {
            if (strcmp (s->name, debug_names[i]) == 0)
              {
                ordered[i] = s;
                section_count++;
                DBG("  found section [%d]: %s (size=%ld, rawsize=%ld)",
                    i, s->name, (long)s->size, (long)s->rawsize);
                break;
              }
          }
      }

    DBG("  total DWARF sections found: %d", section_count);

    /* If no sections found, nothing to do */
    if (section_count == 0)
      {
        DBG("  no DWARF sections found, skipping merge");
        return true;
      }

    /* Gesamtgröße berechnen */
    bfd_size_type total = 0;
    int missing_count = 0;

    for (int i = 0; debug_names[i]; ++i)
      {
        s = ordered[i];
        if (!s)
          {
            total += 4;  /* length field for missing section */
            missing_count++;
            DBG("  section [%d]: %s - MISSING (adding 4 bytes for zero length)",
                i, debug_names[i]);
            continue;
          }

        bfd_size_type len = s->size; /* nur Payload */
        total += 4;                  /* Längenfeld */
        total += len;
        total = (total + 3) & ~ (bfd_size_type) 3; /* 4-byte align */

        DBG("  section [%d]: %s - size=%ld, aligned total=%ld",
            i, s->name, (long)len, (long)total);
      }

    DBG("  total merged size: %ld bytes, %d missing sections",
        (long)total, missing_count);

    /* Buffer allokieren */
    bfd_byte *buf = (bfd_byte *) bfd_alloc (abfd, total);
    if (!buf)
      {
        DBG("  ERROR: failed to allocate buffer of %ld bytes", (long)total);
        return false;
      }

    /* Inhalte packen */
    bfd_size_type pos = 0;

    for (int i = 0; debug_names[i]; ++i)
      {
        s = ordered[i];
        if (!s)
          {
            /* Fehlende Section -> Länge 0 schreiben */
            bfd_putb32 (0, buf + pos);
            pos += 4;
            DBG("  writing [%d]: %s - zero length at offset %ld",
                i, debug_names[i], (long)pos - 4);
            continue;
          }

        bfd_size_type len = s->size;

        /* Länge (nur Payload) */
        bfd_putb32 (len, buf + pos);
        pos += 4;

        DBG("  writing [%d]: %s - length=%ld at offset %ld",
            i, s->name, (long)len, (long)pos - 4);

        /* Payload */
        if (s->contents)
          {
            memcpy (buf + pos, s->contents, len);
            DBG("    copied %ld bytes from section contents", (long)len);
          }
        else
          {
            /* Section has no contents (shouldn't happen for debug sections) */
            DBG("    WARNING: section %s has no contents, zero-filling %ld bytes",
                s->name, (long)len);
            memset (buf + pos, 0, len);
          }
        pos += len;

        /* Padding bis 4-byte aligned */
        bfd_size_type aligned = (pos + 3) & ~ (bfd_size_type) 3;
        while (pos < aligned)
          {
            buf[pos++] = 0;
            DBG("    padding at offset %ld", (long)pos - 1);
          }
      }

    /* Erste existierende Dwarf-Section als Container verwenden */
    asection *first = NULL;
    int first_idx = -1;
    for (int i = 0; debug_names[i]; ++i)
      {
        if (ordered[i])
          {
            first = ordered[i];
            first_idx = i;
            break;
          }
      }

    if (!first)
      {
        DBG("  ERROR: no DWARF sections found (should not happen)");
        return false;
      }

    DBG("  using section [%d] %s as container", first_idx, first->name);

    first->contents = buf;
    first->size = first->rawsize = total;
    first->name = ".dwarf2";

    DBG("  container section now: %s (size=%ld)", first->name, (long)total);

    /* Restliche Dwarf-Sections aus der Liste entfernen und markieren */
    int removed_count = 0;
    for (s = dwarf; s; s = s->next)
      {
        if (s == first)
          continue;

        /* Mark as removed and clear flags */
        s->flags &= ~(SEC_HAS_CONTENTS | SEC_ALLOC | SEC_LOAD | SEC_DEBUGGING);
        s->size = 0;
        s->rawsize = 0;
        s->contents = NULL;
        removed_count++;
      }

    /* aus abfd->sections ausketten */
    sec_ptr *pp;
    for (pp = &abfd->sections; *pp; pp = &(*pp)->next)
      {
        if (*pp == first)
          {
            /* Remove first from current position */
            *pp = first->next;
            break;
          }
      }

    /* Container ans Ende hängen */
    if (tail)
      {
        tail->next = first;
        first->next = NULL;
        DBG("  appended container to end of section list");
      }
    else
      {
        DBG("  WARNING: tail is NULL, container not appended");
      }

    DBG("  removed %d DWARF sections, merged into single .dwarf2 section",
        removed_count);
    DBG("amiga_pack_dwarf_sections: merge complete (total=%ld, removed=%d)",
        (long)total, removed_count);

    return true;
}


/* Write out the contents of a bfd */
static bool
amiga_write_object_contents (
  bfd *abfd)
{
  long datadata_relocs=0,idx;
  int *index_map,max_hunk=-1;
  sec_ptr data_sec = 0, p, q, stab = 0, stabstr = 0, dwarf = 0;
  unsigned long n[5];

  /* Distinguish UNITS, LOAD Files
    Write out hunks+relocs+HUNK_EXT+HUNK_DEBUG (GNU format) */
  DPRINT(5,("Entering write_object_conts\n"));

  abfd->output_has_begun=true; /* Output has begun */

  /* The writer sizes hunks from rawsize, which the long-jump pass keeps up
     to date. A relocatable link never runs it, so take the plain size.  */
  for (p = abfd->sections; p != NULL; p = p->next)
    if (p->rawsize == 0)
      p->rawsize = p->size;

  if (AMIGA_DATA(abfd)->IsLoadFile)
    {
      // remove .stab and .stabstr or handle dwarf2 debug sections
      for (q = abfd->sections, p = q ? q->next : 0; p; p = q->next)
	{
	  if (0 == strcmp (p->name, ".stab"))
	    {
	      stab = p;
	      q->next = p->next;
	      if (!p->next)
		break;
	      continue;
	    }
	  if (0 == strcmp (p->name, ".stabstr"))
	    {
	      stabstr = p;
	      q->next = p->next;
	      if (!p->next)
	      break;
	      continue;
	    }
	  if (amiga_is_dwarf_section_name (p->name))
	    {
	      q->next = p->next;
	      p->next = dwarf;
	      dwarf = p;
	      if (!q->next)
	      break;
	      continue;
	    }
	  q = p;
	}
      // q points to last section - patch stab section and append
      if (write_debug_hunk) {
	  if (stab && stabstr)
	    {
	      unsigned total = 12 + stab->rawsize + stabstr->rawsize;
	      unsigned char * data = (unsigned char *)bfd_alloc(abfd, total);
	      bfd_putb32(ZMAGIC, data);
	      bfd_putb32(stab->rawsize, data + 4);
	      bfd_putb32(stabstr->rawsize, data + 8);
	      memcpy(data + 12, stab->contents, stab->rawsize);
	      memcpy(data + 12 + stab->rawsize, stabstr->contents, stabstr->rawsize);
	      stab->rawsize = stab->size = total;
	      stab->contents = data;
	      q->next = stab;
	      stab->next = 0;
	    }
	  if (dwarf)
	    {
	      if (!amiga_pack_dwarf_sections (abfd, dwarf, q))
	        return false;
	    }

      }
      int nn = 0;
      for (p = abfd->sections; p != NULL; p = p->next)
	p->index = nn++;
    }

  index_map = bfd_alloc (abfd, abfd->section_count * sizeof (int));
  if (!index_map)
    return false;

  for (idx=0, p=abfd->sections; p!=NULL; p=p->next)
    index_map[idx++] = p->index;

  /* Distinguish Load files and Unit files */
  if (AMIGA_DATA(abfd)->IsLoadFile)
    {
      DPRINT(5,("Writing load file\n"));

      /* Write out load file header */
      n[0] = HUNK_HEADER;
      n[1] = n[2] = 0;
      for (p = abfd->sections; p != NULL; p = p->next)
	{
	  bfd_size_type size;

	  if (amiga_loadfile_hunk_size (abfd, p, &size))
	    n[2]++;
	  /* Debug sections are written as HUNK_DEBUG, which LoadSeg skips:
	     keep their index so they are still written, but do not count
	     them in the header and renumber what follows.  */
	  else if (amiga_is_loadfile_debug_section (p)
		   && !amiga_is_lto_section_name (p->name)
		   && (amiga_base_relative || p->rawsize != 0 || p->size != 0))
	    skip_section_index (p, index_map);
	  else
	    remove_section_index (p, index_map);
	}
      n[3] = 0;
      n[4] = n[2] > 0 ? n[2]-1 : 0;
      if (bfd_seek (abfd, 0, SEEK_SET) != 0 || !write_longs (n, 5, abfd))
	return false;

      /* The table of a -resident program, written at the end of .text.  */
      if (amiga_base_relative && amiga_resident
	  && (data_sec = bfd_get_section_by_name (abfd, ".data")) != NULL)
	datadata_relocs = amiga_datadata_relocs (abfd, data_sec);

      /* Write out sizes and memory specifiers... */
      for (p=abfd->sections; p!=NULL; p=p->next)
	{
	  bfd_size_type size;
	  long ii;

	  if (!amiga_loadfile_hunk_size (abfd, p, &size))
	    continue;

	  /* convert to a size in long words */
	  n[0] = LONGSIZE(size);

	  ii = amiga_per_section(p)->attribute;
	  switch (ii)
	    {
	    case MEMF_CHIP:
	      n[0]|=HUNKF_CHIP;
	      ii = 1;
	      break;
	    case MEMF_FAST:
	      n[0]|=HUNKF_FAST;
	      ii = 1;
	      break;
	    case 0: /* nothing */
	      ii = 1;
	      break;
	    default: /* special one */
	      n[0]|=0xc0000000;
	      n[1] = ii;
	      ii = 2;
	      break;
	    }/* Of switch */

	  if (!write_longs (n, ii, abfd))
	    return false;
	}/* Of for */
    }
  else
    { /* Unit, no base-relative linking here.. */
      DPRINT(5,("Writing unit\n"));

      /* Write out unit header */
      n[0]=HUNK_UNIT;
      const char *unit = AMIGA_DATA (abfd)->unit_name;
      if (!write_longs (n, 1, abfd)
	  || !write_name (abfd, unit ? unit : abfd->filename, 0))
	return false;

      unsigned i;
      for (i = 0; i < bfd_get_symcount(abfd); i++)
	{
	  asymbol *sym_p = abfd->outsymbols[i];
	  sec_ptr osection = sym_p->section;
	  if (!osection || !osection->output_section
	      || !bfd_is_com_section(osection->output_section))
	    continue;

	  for (p = abfd->sections; p != NULL; p = p->next)
	    {
	      if (!strcmp (p->name, ".bss"))
		{
		  if (!p->rawsize && !p->size)
		    p->size = sym_p->value;
		  break;
		}
	    }
	  break;
        }

      /* Note the sections that amiga_write_symbols gives a non-weak
	 EXT_DEF, global or local, for amiga_reloc_is_ext: the HUNK_EXT
	 reader does not treat those as one-only.  */
      for (i = 0; i < bfd_get_symcount(abfd); i++)
	{
	  asymbol *sym_p = abfd->outsymbols[i];
	  if (sym_p->section == NULL
	      || bfd_is_special_section (sym_p->section)
	      || sym_p->section->output_section == NULL
	      || (sym_p->flags & (BSF_WEAK | BSF_WARNING | BSF_CONSTRUCTOR
				  | BSF_DEBUGGING)) != 0
	      || ((sym_p->flags & BSF_GLOBAL) == 0 && sym_p->name[0] == '.'))
	    continue;
	  amiga_per_section (sym_p->section->output_section)->strong_def = true;
	}

      for (p = abfd->sections; p != NULL; p = p->next)
	{
	  /* Keep empty LTO sections: an empty translation unit still has
	     an empty .gnu.lto_.symtab, and lto-plugin claims only objects
	     that have one.  */
	  if (p->rawsize == 0 && p->size == 0 && strcmp (".text", p->name)
	      && !amiga_is_lto_section_name (p->name))
	    {
	      // remove only if there are no symbols
	      bool remove = true;
	      for (i = 0; i < bfd_get_symcount(abfd); i++)
		{
		  asymbol *sym_p = abfd->outsymbols[i];
		  if (sym_p->section == p)
		    {
		      remove = false;
		      break;
		    }
		}
	      if (remove)
		remove_section_index (p, index_map);
	    }
        }
    }

  /* Compute the maximum hunk number of the ouput file */
  for (p=abfd->sections; p!=NULL; p=p->next)
    max_hunk++;

  /* Common definitions go out once, with .bss as the third section or
     else with the last section that is written.  */
  sec_ptr common_sec = NULL;
  for (p=abfd->sections; p!=NULL; p=p->next)
    if (index_map[p->index] >= 0
	&& (common_sec == NULL || common_sec->index != 2))
      common_sec = p;

  /* Write out every section */
  for (p=abfd->sections; p!=NULL; p=p->next)
    {
      if (index_map[p->index] < 0)
	continue;

#define ddrels (datadata_relocs&&!strcmp(p->name,".text")?datadata_relocs:0)
      if (!amiga_write_section_contents (abfd, p, data_sec, ddrels, index_map, max_hunk))
	return false;

      if (!amiga_write_symbols (abfd, p, p == common_sec)) /* Write out symbols + HUNK_END */
	return false;
    }/* of for sections */

  /* Write out debug hunk, if requested */
  if (AMIGA_DATA(abfd)->IsLoadFile && write_debug_hunk)
    {
      extern bool
	translate_to_native_sym_flags (bfd*, asymbol*, struct external_nlist*);

      unsigned int offset = 4, symbols = 0, ii;
      unsigned long str_size = 4; /* the first 4 bytes will be replaced with the length */
      asymbol *sym;
      sec_ptr s;

      /* We have to convert all the symbols in abfd to a.out style... */
      if (bfd_get_symcount (abfd))
	{
#define CAN_WRITE_OUTSYM(sym) (sym!=NULL && sym->section && \
				((sym->section->owner && \
				 bfd_get_flavour (sym->section->owner) == \
				 bfd_target_aout_flavour) || \
				 bfd_asymbol_flavour (sym) == \
				 bfd_target_aout_flavour))

	  for (ii = 0; ii < bfd_get_symcount(abfd); ii++)
	    {
	      sym = abfd->outsymbols[ii];
	      /* NULL entries have been written already... */
	      if (CAN_WRITE_OUTSYM (sym))
		{
		  str_size += strlen(sym->name) + 1;
		  symbols++;
		}
	    }

	  if (!symbols)
	    return true;

	  /* Now, set the .text, .data and .bss fields in the tdata struct
	     because translate_to_native_sym_flags needs them... */
	  for (ii = 0, s = abfd->sections; s != NULL; s = s->next)
	    if (!strcmp(s->name,".text"))
	      {
		ii |= 1;
		adata(abfd).textsec=s;
	      }
	    else if (!strcmp(s->name,".data"))
	      {
		ii |= 2;
		adata(abfd).datasec=s;
	      }
	    else if (!strcmp(s->name,".bss"))
	      {
		ii |= 4;
		adata(abfd).bsssec=s;
	      }

	  if (ii != 7) /* section(s) missing... */
	    {
	      bfd_msg ("Missing section, debughunk not written");
	      return true;
	    }

	  /* Write out HUNK_DEBUG, size, ZMAGIC, ... */
	  n[0] = HUNK_DEBUG;
	  n[1] = 3 + ((symbols * sizeof(struct external_nlist) + str_size + 3) >> 2);
	  n[2] = ZMAGIC; /* Magic number */
	  n[3] = symbols * sizeof(struct external_nlist);
	  n[4] = str_size;
	  if (!write_longs (n, 5, abfd))
	    return false;

	  /* Write out symbols */
	  for (ii = 0; ii < bfd_get_symcount(abfd); ii++) /* Translate every symbol */
	    {
	      sym = abfd->outsymbols[ii];
	      if (CAN_WRITE_OUTSYM (sym))
		{
		  amiga_symbol_type *t = amiga_symbol(sym);
		  struct external_nlist data;

		  bfd_h_put_16(abfd, t->desc, data.e_desc);
		  bfd_h_put_8(abfd, t->other, data.e_other);
		  bfd_h_put_8(abfd, t->type, data.e_type);
		  if (!translate_to_native_sym_flags(abfd,sym,&data))
		    {
		      bfd_msg ("Cannot translate flags for %s", sym->name);
		    }
		  bfd_h_put_32(abfd, offset, &data.e_strx[0]); /* Store index */
		  offset += strlen(sym->name) + 1;
		  if (bfd_write ((void *) &data, sizeof(data), abfd) != sizeof(data))
		    return false;
		}
	    }

	  /* Write out strings */
	  if (!write_longs (&str_size, 1, abfd))
	    return false;

	  for (ii = 0; ii < bfd_get_symcount(abfd); ii++)
	    {
	      sym = abfd->outsymbols[ii];
	      if (CAN_WRITE_OUTSYM (sym))
		{
		  size_t len = strlen(sym->name) + 1;

		  /* Write string tab */
		  if (bfd_write (sym->name, len, abfd) != len)
		    return false;
		}
	    }

	  /* Write padding */
	  n[0] = 0;
	  ii = (4 - (str_size & 3)) & 3;
	  if (ii && bfd_write ((void *) n, ii, abfd) != ii)
	    return false;

	  /* write a HUNK_END here to finish the loadfile, or AmigaOS
	     will refuse to load it */
	  n[0] = HUNK_END;
	  if (!write_longs (n, 1, abfd))
	    return false;
	}/* Of if bfd_get_symcount (abfd) */
    }/* Of write out debug hunk */

  bfd_release (abfd, index_map);
  return true;
}

/* Write a string padded to 4 bytes and preceded by it's length in
   long words ORed with <value> */
static bool
write_name (
     bfd *abfd,
     const char *name,
     unsigned long value)
{
  unsigned long n[1];
  size_t l;

  l = strlen (name);
  if (AMIGA_DATA(abfd)->IsLoadFile && l > MAX_NAME_SIZE)
    l = MAX_NAME_SIZE;
  n[0] = (LONGSIZE (l) | value);
  if (!write_longs (n, 1, abfd))
    return false;
  if (bfd_write (name, l, abfd) != l)
    return false;
  n[0] = 0;
  l = (4 - (l & 3)) & 3;
  return (l && bfd_write ((void *)n, l, abfd) != l ? false : true);
}

static bool
amiga_write_archive_contents (
  bfd *arch)
{
  struct stat status;
  bfd *object;

  for (object = arch->archive_head; object; object = object->archive_next)
    {
      unsigned long remaining;

      if (bfd_write_p (object))
	{
	  bfd_set_error (bfd_error_invalid_operation);
	  return false;
	}

      if (object->arelt_data != NULL)
	{
	  remaining = arelt_size (object);
	}
      else
	{
	  if (stat (object->filename, &status) != 0)
	    {
	      bfd_set_error (bfd_error_system_call);
	      return false;
	    }
	  remaining = status.st_size;
	}

      if (bfd_seek (object, 0, SEEK_SET))
	return false;

      while (remaining)
	{
	  char buf[DEFAULT_BUFFERSIZE];
	  unsigned long amt = sizeof(buf);
	  if (amt > remaining)
	    amt = remaining;
	  errno = 0;
	  if (bfd_read (buf, amt, object) != amt)
	    {
	      if (bfd_get_error () != bfd_error_system_call)
		bfd_set_error (bfd_error_malformed_archive);
	      return false;
	    }
	  if (bfd_write (buf, amt, arch) != amt)
	    return false;
	  remaining -= amt;
	}
    }
  return true;
}

static bool
amiga_write_armap (
     bfd *arch ATTRIBUTE_UNUSED,
     unsigned int elength ATTRIBUTE_UNUSED,
     struct orl *map ATTRIBUTE_UNUSED,
     unsigned int orl_count ATTRIBUTE_UNUSED,
     int stridx ATTRIBUTE_UNUSED)
{
  return true;
}

static int
determine_type (
  arelent *r)
{
  switch (r->howto->type)
    {
      case H_ABS32: /* 32 bit absolute */
	return 0;

      case H_ABS16: /* 16 bit absolute */
      return 0; // not working properly?

      case H_PC32:  /* 32 bit pcrel */
	return 2;

      case H_PC16:  /* 16 bit pcrel */
	return 3;

      case H_ABS8: /* 8 bit absolute */
      case H_PC8:  /* 8 bit pcrel */
	return 4;

      case H_SD32: /* 32 bit baserel */
	return 5;

      case H_SD16: /* 16 bit baserel */
	return 6;

      case H_SD8: /* 8 bit baserel */
	return 7;

      default: /* Error, can't represent this */
	bfd_set_error (bfd_error_nonrepresentable_section);
	return -1;
    }/* Of switch */
}

#define NB_RELOC_TYPES 8
static const unsigned long reloc_types[NB_RELOC_TYPES] = {
  HUNK_ABSRELOC32, HUNK_ABSRELOC16,
  HUNK_RELRELOC32, HUNK_RELRELOC16, HUNK_RELRELOC8,
  HUNK_DREL32,     HUNK_DREL16,     HUNK_DREL8
};

/* Write out section contents, including relocs */
static bool
amiga_write_section_contents (
     bfd *abfd,
     sec_ptr section,
     sec_ptr data_sec,
     unsigned long datadata_relocs,
     int *index_map,
     int max_hunk)
{
  sec_ptr insection;
  asymbol *sym_p;
  arelent *r;
  unsigned long zero=0,disksize,pad,n[2],k,l,s,on_disk;
  unsigned long lto_debug_header_size = 0;
  long *reloc_counts,reloc_count=0;
  unsigned char *values;
  int i,j,x,type;

  DPRINT(5,("Entering write_section_contents\n"));

  /* If we are base-relative linking and the section is .bss and abfd
     is a load file, then return */
  if (AMIGA_DATA(abfd)->IsLoadFile)
    {
      if (amiga_base_relative && !strcmp(section->name, ".bss"))
	return true; /* Nothing to do */
    }
  else
    {
      /* WRITE out HUNK_NAME + section name */
      n[0] = HUNK_NAME;
      if (!write_longs (n, 1, abfd) || !write_name (abfd, section->name, 0))
	return false;
    }
  /* LTO sections are compiler metadata, not loadable program data.  */
  if (amiga_is_dwarf_section_name (section->name)
      || 0 == strcmp (section->name, ".dwarf2")
      || amiga_is_lto_section_name (section->name))
    section->flags = ((section->flags
		       & ~(SEC_CODE | SEC_DATA | SEC_ALLOC | SEC_LOAD))
		      | SEC_DEBUGGING);

  /* Depending on the type of the section, write out HUNK_{CODE|DATA|BSS} */
  if (section->flags & SEC_CODE) /* Code section */
    n[0] = HUNK_CODE;
  else if (section->flags & (SEC_DATA | SEC_LOAD)) /* data section */
    n[0] = HUNK_DATA;
  else if (section->flags & SEC_ALLOC) /* BSS */
    n[0] = HUNK_BSS;
  else if (section->flags & SEC_DEBUGGING) /* debug section */
    n[0] = HUNK_DEBUG;
  else /* Error */
    {
      /* FIXME: Just dump everything we don't currently recognize into
	 a DEBUG hunk. */
      n[0] = HUNK_DEBUG;
    }

  DPRINT(10,("Section type is %lx\n",n[0]));

  /* Get real size in n[1], this may be shorter than the size in the header */
  on_disk = amiga_per_section(section)->disk_size;
  amiga_per_section(section)->disk_size = section->rawsize;

  /* A load file that objcopy or strip read keeps its code and data
     hunks as short on disk as they were, without the zeros at the end
     that LoadSeg() clears, such as the bss that -fbaserel merges into
     the data hunk.  ld's output sections start with no size on disk
     and are written in full.  */
  if (AMIGA_DATA(abfd)->IsLoadFile
      && (n[0] == HUNK_CODE || n[0] == HUNK_DATA)
      && on_disk != 0 && on_disk < section->rawsize
      && section->contents != NULL)
    {
      for (k = on_disk; k < section->rawsize; k++)
	if (section->contents[k] != 0)
	  break;
      for (l = 0; k == section->rawsize && l < section->reloc_count; l++)
	{
	  r = section->orelocation[l];
	  if (r != NULL && r->address + bfd_get_reloc_size (r->howto) > on_disk)
	    k = 0;
	}
      if (k == section->rawsize)
	amiga_per_section(section)->disk_size = on_disk;
    }

  /* SBF: prepend the unpadded section size: add 4 bytes */
  if (n[0] == HUNK_DEBUG && amiga_is_dwarf_section_name (section->name))
	  amiga_per_section(section)->disk_size += 4;

  if (!AMIGA_DATA(abfd)->IsLoadFile
      && amiga_is_lto_section_name (section->name)
      && (section->flags & SEC_DEBUGGING) != 0)
    lto_debug_header_size = 8;
  disksize = LONGSIZE (amiga_per_section(section)->disk_size
		       + lto_debug_header_size) + datadata_relocs;
  n[1] = disksize;

  /* in a load file, we put section attributes only in the header */
  if (!AMIGA_DATA(abfd)->IsLoadFile)
    {
      /* Get attribute for section */
      switch (amiga_per_section(section)->attribute)
	{
	case MEMF_CHIP:
	  n[1] |= HUNKF_CHIP;
	  break;
	case MEMF_FAST:
	  n[1] |= HUNKF_FAST;
	  break;
	case 0:
	  break;
	default: /* error, can't represent this */
	  bfd_set_error (bfd_error_nonrepresentable_section);
	  return false;
	  break;
	}
    }/* Of switch */

  if (!write_longs (n, 2, abfd))
      return false;

  DPRINT(5,("Wrote code and size=%lx\n",n[1]));

  /* If a BSS hunk, we're done, else write out section contents */
  if (HUNK_VALUE (n[0]) == HUNK_BSS)
    return true;

  DPRINT(5,("Non bss hunk...\n"));

  /* Traverse through the relocs, sample them in reloc_data, adjust section
     data to get 0 addend
     Then compactify reloc_data
     Set the entry in the section for the reloc to NULL */

  /* disksize also counts the LTO header, which is not in contents.  */
  if (amiga_per_section(section)->disk_size != 0)
    BFD_ASSERT ((section->flags & SEC_IN_MEMORY) != 0);

  reloc_counts = (long *) bfd_zalloc (abfd, NB_RELOC_TYPES * (max_hunk + 1) * sizeof(long));
  if (!reloc_counts)
    return false;

  DPRINT(5,("Section has %d relocs\n",section->reloc_count));

  for (l = 0; l < section->reloc_count; l++)
    {
      r = section->orelocation[l];
      if (r == NULL)
	continue;

      sym_p = *(r->sym_ptr_ptr); /* The symbol for this relocation */
      insection = sym_p->section;
      DPRINT(5,("Sec for reloc is %lx(%s)\n",insection,insection->name));
      DPRINT(5,("Symbol for this reloc is %lx(%s)\n",sym_p,sym_p->name));
      /* Is reloc relative to a special section? */
      if (amiga_reloc_is_ext (abfd, sym_p))
	continue; /* Nothing to do, since this translates to HUNK_EXT */

      r->addend += sym_p->value; /* Add offset of symbol from section start */

      /* Address of reloc has been unchanged since original reloc, or has
	 been adjusted by get_relocated_section_contents. */
      /* For relocs, the vma of the target section is in the data, the
	 addend is -vma of that section =>No need to add vma */
      /* Add in offset */
      r->addend += insection->output_offset;

      /* Determine which hunk to write, and index of target */
      x = index_map[insection->output_section->index];
      if (x < 0 || x > max_hunk)
	{
	  bfd_msg ("erroneous relocation to hunk %d/%s from %s", x, insection->output_section->name, insection->name);
	bfd_set_error (bfd_error_nonrepresentable_section);
	return false;
      }

      type = determine_type(r);
      if (type == -1)
	return false;
      if (type >= NB_RELOC_TYPES)
	{
	bfd_set_error (bfd_error_nonrepresentable_section);
	return false;
      }
      reloc_counts[type+(x*NB_RELOC_TYPES)]++;
      reloc_count++;

      /* There is no error checking with these... */
      DPRINT(5,("reloc address=%lx,addend=%lx\n",r->address,r->addend));
      values = &section->contents[r->address];

      switch (r->howto->size)
	{
	case 1: /* adjust byte */
	  x = ((char *)values)[0] + r->addend;
	  values[0] = x & 0xff;
	  break;
	case 2: /* adjust word */
	  k = values[1] | (values[0] << 8);
	  x = (int)k + r->addend;
	  values[0] = (x & 0xff00) >> 8;
	  values[1] = x & 0xff;
	  break;
	case 4: /* adjust long */
	  k = values[3] | (values[2] << 8) | (values[1] << 16) | (values[0] << 24);
	  x = (int)k + r->addend;
	  values[3] = x & 0xff;
	  values[2] = (x & 0xff00) >> 8;
	  values[1] = (x & 0xff0000) >> 16;
	  values[0] = ((unsigned int)x & 0xff000000) >> 24;
	  break;
	}/* of switch */

      r->addend = 0;
      DPRINT(5,("Did adjusting\n"));
    }/* of for l */

  DPRINT(5,("Did all relocs\n"));

  /* We applied all the relocs, as far as possible to obtain 0 addend fields */
  /* Write the section contents */
  if (amiga_per_section(section)->disk_size != 0
      || lto_debug_header_size != 0)
    {
      if (lto_debug_header_size != 0)
	{
	  unsigned char header[8];

	  bfd_putb32 (AMIGA_LTO_DEBUG_MAGIC, header);
	  bfd_putb32 (amiga_per_section(section)->disk_size, header + 4);
	  if (bfd_write ((void *)header, sizeof(header), abfd)
	      != sizeof(header))
	    return false;
	}

	  /* SBF: prepend the unpadded section size: write length */
	  if (n[0] == HUNK_DEBUG && amiga_is_dwarf_section_name (section->name))
	    {
		  if (!write_bfd_size_long (section->size, abfd))
			  return false;
		  if (bfd_write ((void *)section->contents, amiga_per_section(section)->disk_size - 4, abfd) !=
		      		  amiga_per_section(section)->disk_size - 4)
			  return false;
	    }
	  else if (bfd_write ((void *)section->contents, amiga_per_section(section)->disk_size, abfd) !=
    		  amiga_per_section(section)->disk_size)
	     return false;

      /* pad the section on disk if necessary (to a long boundary) */
      pad = (4 - ((amiga_per_section(section)->disk_size
		   + lto_debug_header_size) & 3)) & 3;
      if (pad && (bfd_write ((void *)&zero, pad, abfd) != pad))
	return false;
    }


  if (datadata_relocs)
    {
      datadata_relocs--;
      if (!write_longs (&datadata_relocs, 1, abfd))
	return false;
      for (s = 0; s < data_sec->reloc_count; s++)
	{
	  r = data_sec->orelocation[s];
	  if (r == NULL)
	    continue;

	  sym_p = *(r->sym_ptr_ptr); /* The symbol for this relocation */
	  insection = sym_p->section;
	  /* Is reloc relative to a special section? */
	  if (amiga_reloc_is_ext (abfd, sym_p))
	    continue; /* Nothing to do, since this translates to HUNK_EXT */

	  if (insection->output_section == data_sec)
	    {
	      if (determine_type(r) == 0)
		if (!write_bfd_size_long (r->address, abfd))
		  return false;
	    }
	}
    }

  DPRINT(10,("Wrote contents, writing relocs now\n"));

  if (reloc_count > 0)
    {

      /* do not use H_ABS32 and H_ABS16 simultaneous. */
      if (reloc_counts[0] && reloc_counts[1])
	{

	}

    /* Sample every reloc type */
      for (i = 0; i < NB_RELOC_TYPES; i++)
	{
      bool rel32 = amiga_reloc_long_p (reloc_types[i], AMIGA_DATA(abfd)->IsLoadFile);
      int written = false;
	  for (j = 0; j <= max_hunk; j++)
	    {
	long relocs;
	      while ((relocs = reloc_counts[i + (j * NB_RELOC_TYPES)]) > 0)
		{

		  if (!written)
		    {
	    if (!write_longs (&reloc_types[i], 1, abfd))
	      return false;
	    written = true;
	  }

	  if (relocs > 0xffff)
	    relocs = 0xffff;

	  n[0] = relocs;
	  n[1] = j;
		  if (rel32)
		    {
	    if (!write_longs (n, 2, abfd))
	      return false;
	  }
		  else
		    {
	    if (!write_words (n, 2, abfd))
	      return false;
	  }

	  reloc_counts[i+(j*NB_RELOC_TYPES)] -= relocs;
	  reloc_count -= relocs;

		  for (k = 0; k < section->reloc_count; k++)
		    {
	    int jj;

	    r = section->orelocation[k];
	    if (r == NULL) /* already written */
	      continue;

	    sym_p = *(r->sym_ptr_ptr); /* The symbol for this relocation */
	    insection = sym_p->section;
	    /* Is reloc relative to a special section? */
	    if (amiga_reloc_is_ext (abfd, sym_p))
	      continue; /* Nothing to do, since this translates to HUNK_EXT */
	    jj=index_map[insection->output_section->index];
		      if (jj == j && i == determine_type (r))
			{
	      section->orelocation[k] = NULL;
			  if (rel32)
			    {
		if (!write_bfd_size_long (r->address, abfd))
		  return false;
	      }
			  else
			    {
		if (!write_bfd_size_word (r->address, abfd))
		  return false;
	      }
	      if (--relocs == 0)
		break;
	    }
	  }
	}
      }
      /* write a zero to finish the relocs */
	  if (written)
	    {
	      if (rel32 || (bfd_tell (abfd) & 2) == 0)
		{
	  if (!write_longs (&zero, 1, abfd))
	    return false;
	}
	      else
		{
	  if (!write_words (&zero, 1, abfd))
	    return false;
	}
      }
    }
  }

  bfd_release (abfd, reloc_counts);
  DPRINT(5,("Leaving write_section...\n"));
  if (reloc_count > 0)
    {
    bfd_set_error (bfd_error_nonrepresentable_section);
    return false;
  }
  return true;
}


/* Write out symbol information, including HUNK_EXT, DEFS, ABS.
   In the case, we were linking base relative, the symbols of the .bss
   hunk have been converted already to belong to the .data hunk */

static bool
amiga_output_symbol_exists (bfd *abfd, const char *name)
{
  unsigned int i;

  if (name == NULL)
    return true;

  for (i = 0; i < bfd_get_symcount (abfd); i++)
    {
      asymbol *sym = abfd->outsymbols[i];

      if (sym != NULL && sym->name != NULL && strcmp (sym->name, name) == 0)
	return true;
    }

  return false;
}

static bool
amiga_write_lto_undefined_symbols (bfd *abfd,
				   unsigned int *symbol_count,
				   unsigned long symbol_header)
{
  asection *sec;

  for (sec = abfd->sections; sec != NULL; sec = sec->next)
    {
      bfd_byte *p;
      bfd_byte *end;
      bfd_size_type size;

      if (sec->name == NULL || strncmp (sec->name, ".gnu.lto_.symtab", 16) != 0)
	continue;

      if (sec->contents == NULL)
	continue;

      size = bfd_section_size (sec);
      p = sec->contents;
      end = sec->contents + size;
      if (size >= 8 && bfd_getb32 (sec->contents) == AMIGA_LTO_DEBUG_MAGIC)
	{
	  bfd_size_type payload_size = bfd_getb32 (sec->contents + 4);

	  if (payload_size > size - 8)
	    continue;
	  p = sec->contents + 8;
	  end = p + payload_size;
	}

      while (p < end)
	{
	  bfd_byte *name_end;
	  const char *symname = (const char *) p;
	  unsigned int kind;
	  unsigned long n[1];
	  unsigned long type;

	  name_end = memchr (p, '\0', end - p);
	  if (name_end == NULL)
	    break;
	  p = name_end + 1;

	  name_end = memchr (p, '\0', end - p);
	  if (name_end == NULL)
	    break;
	  p = name_end + 1;

	  if ((size_t) (end - p) < 14)
	    break;

	  kind = p[0];
	  p += 2 + 8 + 4;

	  if (kind != AMIGA_LTO_GCCPK_UNDEF
	      && kind != AMIGA_LTO_GCCPK_WEAKUNDEF)
	    continue;

	  if (amiga_output_symbol_exists (abfd, symname))
	    continue;

	  if ((*symbol_count)++ == 0)
	    {
	      if (!write_longs (&symbol_header, 1, abfd))
		return false;
	    }

	  type = EXT_ABSREF32;
	  if (kind == AMIGA_LTO_GCCPK_WEAKUNDEF)
	    type |= EXT_WEAK;

	  if (!write_name (abfd, symname, type << 24))
	    return false;

	  n[0] = 0;
	  if (!write_longs (n, 1, abfd))
	    return false;
	}
    }

  return true;
}

static bool amiga_write_symbols (
  bfd *abfd, sec_ptr section, bool commons)
{
  sec_ptr osection;
  asymbol *sym_p;
  arelent *r;
  unsigned long n[3],symbol_header,type;
  unsigned int i,j,idx,ncnt,symbol_count;

  /* If base rel linking and section is .bss ==> exit */
  if (amiga_base_relative && !strcmp(section->name,".bss"))
    return true;

  if (section->reloc_count==0 && bfd_get_symcount (abfd)==0)
    {/* Write HUNK_END */
    alldone:
      DPRINT(5,("Leaving write_symbols\n"));
      n[0]=HUNK_END;
      return write_longs (n, 1, abfd);
    }

  /* If this is Loadfile, then do not write HUNK_EXT, but rather HUNK_SYMBOL */
  symbol_header = AMIGA_DATA(abfd)->IsLoadFile ? HUNK_SYMBOL : HUNK_EXT;

  /* Write out all the symbol definitions, then HUNK_END

     Now, first traverse the relocs, all entries that are non NULL
     have to be taken into account */
  symbol_count = 0;

  DPRINT(10,("Traversing relocation table\n"));
  for (i=0;i<section->reloc_count;i++)
    {
      r=section->orelocation[i];
      if (r==NULL)
	continue;

      sym_p=*(r->sym_ptr_ptr); /* The symbol for this relocation */
      osection=sym_p->section; /* The section the symbol belongs to */
      /* this section MUST be a special section */

      DPRINT(5,("Symbol is %s, section is %lx(%s)\n",sym_p->name,osection,osection->name));

      /* group together relocations referring to the same symbol and howto */
      for(idx=i,j=i+1;j<section->reloc_count;j++)
	{
	  arelent *rj=section->orelocation[j];
	  if (rj==NULL || sym_p!=*(rj->sym_ptr_ptr) || r->howto!=rj->howto)
	    continue; /* no match */
	  if (++i == j)
	    continue; /* adjacent */
	  section->orelocation[j] = section->orelocation[i];
	  section->orelocation[i] = rj;
	}

      if ((symbol_count++)==0) /* First write out the HUNK_EXT */
	{
	  if (!write_longs (&symbol_header, 1, abfd))
	    return false;
	}

      if (!bfd_is_com_section(osection)) /* Not common symbol */
	{
	  DPRINT(5,("Non common ref\n"));
	  /* Determine type of ref */
	  switch (r->howto->type)
	    {
	    case H_ABS8:
	      type=EXT_ABSREF8;
	      break;

	    case H_ABS16:
	      type=EXT_ABSREF16;
	      break;

	    case H_ABS32:
	      type=EXT_ABSREF32;
	      break;

	    case H_PC8:
	      type=EXT_RELREF8;
	      break;

	    case H_PC16:
	      type=EXT_RELREF16;
	      break;

	    case H_PC32:
	      type=EXT_RELREF32;
	      break;

	    case H_SD8:
	      type=EXT_DEXT8;
	      break;

	    case H_SD16:
	      type=EXT_DEXT16;
	      break;

	    case H_SD32:
	      type=EXT_DEXT32;
	      break;

	    case H_PC26:
	      type=EXT_RELREF26;
	      break;

	    default: /* Error, can't represent this */
	      bfd_msg ("unexpected reloc %d(%s) at offset 0x%lx", r->howto->type, r->howto->name, (long unsigned int)bfd_tell (abfd));
	      bfd_set_error (bfd_error_nonrepresentable_section);
	      return false;
	      break;
	    }/* Of switch */
	  ncnt=0;
	}/* Of is ref to undefined or abs symbol */
      else /* ref to common symbol */
	{
	  DPRINT(5,("Common ref\n"));
	  switch (r->howto->type)
	    {
	    default:
	      bfd_msg ("Warning: bad reloc %s for common symbol %s", r->howto->name, sym_p->name);
	      // fall through
	    case H_ABS32:
	      type=EXT_ABSCOMMON;
	      break;

	    case H_PC32:
	      type=EXT_RELCOMMON;
	      break;

	    case H_SD8:
	      type=EXT_DEXT8COMMON;
	      break;

	    case H_SD16:
	      type=EXT_DEXT16COMMON;
	      break;

	    case H_SD32:
	      type=EXT_DEXT32COMMON;
	      break;
	    }/* Of switch */
	  n[0]=sym_p->value; /* Size of common block */
	  ncnt=1;
	}/* Of is common section */

	/* A weak reference.  Not one to a weak definition of this unit,
	   which also goes by name: see amiga_reloc_is_ext.  */
	if (bfd_is_und_section (osection) && (sym_p->flags & BSF_WEAK) != 0)
	  {
	    /* The types from EXT_DEXT32COMMON up, such as EHF's
	       EXT_RELREF26, have no room for the flag: rather than write a
	       strong reference, fail.  */
	    if (!EXT_HAS_FLAGS (type))
	      {
		_bfd_error_handler (_("%pB: weak reference to `%s' with a "
				      "relocation that hunk objects cannot "
				      "mark weak"), abfd, sym_p->name);
		bfd_set_error (bfd_error_bad_value);
		return false;
	      }
	    type |= EXT_WEAK;
	  }

	DPRINT(5,("Type is %lx\n",type));
	if (!write_name (abfd, sym_p->name, type << 24))
	  return false;
	n[ncnt]=i-idx+1; /* refs for symbol... */
	if (!write_longs (n, ncnt+1, abfd))
	  return false;
	for(;idx<=i;++idx)
	  {
	    n[0]=section->orelocation[idx]->address;
	    if (!write_longs (n, 1, abfd))
	      return false;
	  }
    }/* Of traverse relocs */

  /* Now traverse the symbol table and write out all definitions, that are relative
     to this hunk.
     Absolute defs are always only written out with the first hunk.
     Don't write out:
	local symbols
	undefined symbols
	indirect symbols
	warning symbols
	debugging symbols
	warning symbols
	constructor symbols
     since they are unrepresentable in HUNK format.. */

  DPRINT(10,("Traversing symbol table\n"));
  for (i=0;i<bfd_get_symcount (abfd);i++)
    {
      sym_p=abfd->outsymbols[i];
      osection=sym_p->section;

      DPRINT(5,("%d: symbol(%s), osec=%lx(%s)\n",
	i,sym_p->name,osection,osection?osection->name:"null"));

      if (osection==NULL) /* FIXME: Happens with constructor functions. */
	continue;

      if (bfd_is_und_section(osection)
	/*||bfd_is_com_section(osection)*/
	  ||bfd_is_ind_section(osection))
	continue; /* Don't write these */

      /* Only write abs defs, if not writing a Loadfile */
      if (bfd_is_abs_section(osection) && (section->index == 0) && !AMIGA_DATA(abfd)->IsLoadFile)
	{
	  DPRINT(5,("Abs symbol\n"));
	  /* don't write debug symbols, they will be written in a
	     HUNK_DEBUG later on */
	  if (sym_p->flags & BSF_DEBUGGING)
	    continue;

	  if ((symbol_count++)==0) /* First write out the HUNK_EXT */
	    {
	      if (!write_longs (&symbol_header, 1, abfd))
		return false;
	    }

	  if (!write_name (abfd, sym_p->name, (EXT_ABS
	      | ((sym_p->flags & BSF_WEAK) ? EXT_WEAK : 0)
	      | ((sym_p->flags & BSF_LOCAL) ? EXT_LOCAL : 0)
	      )<< 24))
	    return false;
	  n[0]=sym_p->value;
	  if (!write_longs (n, 1, abfd))
	    return false;
	  continue;
	}/* Of abs def */
      if (bfd_is_abs_section(osection))
	continue; /* Not first hunk, already written */

      /* If it is a warning symbol, or a constructor symbol or a
	 debugging, don't write it */
      if (sym_p->flags & (BSF_WARNING|BSF_CONSTRUCTOR|BSF_DEBUGGING))
	continue;

      if (0 == (sym_p->flags & (BSF_WEAK | BSF_GLOBAL)))
	{
	  if (sym_p->name[0] == '.')
	    continue;

	  sym_p->flags |= BSF_LOCAL;
	}

      if ((sym_p->flags & BSF_LOCAL) && symbol_header == HUNK_SYMBOL)
	continue;

      if (!osection->output_section)
	continue;

      /* Now, if osection==section, write it out */
      if (osection->output_section==section)
	{
	  DPRINT(5,("Writing it out\n"));

	  if ((symbol_count++)==0) /* First write out the header */
	    {
	      if (!write_longs (&symbol_header, 1, abfd))
		return false;
	    }

	  type = symbol_header == HUNK_EXT ? (EXT_DEF
	      | ((sym_p->flags & BSF_WEAK) ? EXT_WEAK : 0)
	      | ((sym_p->flags & BSF_LOCAL) ? EXT_LOCAL : 0)
	      )<< 24 : 0;
	  if (!write_name (abfd, sym_p->name, type))
	    return false;
	  n[0] = sym_p->value + sym_p->section->output_offset;
	  if (!write_longs (n, 1, abfd))
	    return false;
	}
      else
	{
	  /* write common definitions as bss common references */
	  if (bfd_is_com_section(osection->output_section) && commons)
	    {
	      if ((symbol_count++)==0) /* First write out the header */
		{
		  if (!write_longs (&symbol_header, 1, abfd))
		    return false;
		}

	      if (!write_name (abfd, sym_p->name, (EXT_ABSCOMMON
		  | ((sym_p->flags & BSF_WEAK) ? EXT_WEAK : 0)
		  | ((sym_p->flags & BSF_LOCAL) ? EXT_LOCAL : 0)
		  ) << 24))
		return false;
	      n[0]=sym_p->value;
	      n[1]=0;
	      if (!write_longs (n, 2, abfd))
		return false;
	    }
	}
    }/* Of for */

  if (symbol_header == HUNK_EXT && section->index == 0)
    {
      if (!amiga_write_lto_undefined_symbols (abfd, &symbol_count,
					      symbol_header))
	return false;
    }

  DPRINT(10,("Did traversing\n"));
  if (symbol_count) /* terminate HUNK_EXT, HUNK_SYMBOL */
    {
      n[0]=0;
      if (!write_longs (n, 1, abfd))
	return false;
    }
  DPRINT(5,("Leaving\n"));
  goto alldone;
  /* Write HUNK_END, return */
}

static bool
amiga_get_section_contents (bfd *abfd, sec_ptr section,
			    void * location,
			    file_ptr offset,
			    bfd_size_type count)
{
  unsigned long disk_size=amiga_per_section(section)->disk_size;

  if (bfd_seek (abfd, section->filepos + offset, SEEK_SET))
    return false;

  if (offset+count > disk_size)
    {
      /* the section's size on disk may be smaller than in memory
       in this case, pad the contents */
      if (bfd_read (location, disk_size-offset, abfd) != disk_size-offset)
      return false;
      memset ((char *) location + disk_size - offset, 0, count-(disk_size-offset));
    }
  else
    {
	  if (bfd_read (location, count, abfd) != count)
      return false;
    }
  return true;
}

static bool
amiga_new_section_hook (
     bfd *abfd,
     sec_ptr newsect)
{
  if (!_bfd_generic_new_section_hook (abfd, newsect))
    return false;
  newsect->used_by_bfd = (void *) bfd_zalloc (abfd, sizeof(amiga_per_section_type));
  newsect->alignment_power = 2;
  if (!strcmp (newsect->name, ".datachip") || !strcmp (newsect->name, ".bsschip"))
    amiga_per_section(newsect)->attribute |= MEMF_CHIP;
  if (!strcmp (newsect->name, ".datafast") || !strcmp (newsect->name, ".bssfast"))
    amiga_per_section(newsect)->attribute |= MEMF_FAST;
  return true;
}

/* Walk the LTO symbol records of every .gnu.lto_.symtab section of
   ABFD.  A record is "name\0" "comdat\0" followed by 14 bytes of
   metadata, kind first; see amiga_write_lto_undefined_symbols.  Only
   the undefined kinds are exposed, matching what that function writes
   to HUNK_EXT.

   With SYMPTRS NULL only count the symbols; otherwise fill *SYMPTRS
   and advance it.  Either way *COUNT receives the number of exposed
   symbols.  Both passes run this same loop, so they cannot disagree,
   and an unreadable section or a failed allocation fails the whole
   load (false) instead of being silently skipped by one pass only.  */

static bool
amiga_walk_lto_symbols (bfd *abfd, amiga_symbol_type **symptrs,
			unsigned long *count)
{
  sec_ptr sec;
  unsigned long n = 0;
  amiga_symbol_type *asp = symptrs != NULL ? *symptrs : NULL;

  for (sec = abfd->sections; sec != NULL; sec = sec->next)
    {
      bfd_byte *data, *p, *end;
      bfd_size_type size;

      if (sec->name == NULL || strncmp (sec->name, ".gnu.lto_.symtab", 16) != 0)
	continue;

      size = bfd_section_size (sec);
      if (size == 0)
	continue;

      data = bfd_malloc (size);
      if (data == NULL)
	return false;
      if (!bfd_get_section_contents (abfd, sec, data, 0, size))
	{
	  free (data);
	  return false;
	}

      p = data;
      end = data + size;
      if (size >= 8 && bfd_getb32 (p) == AMIGA_LTO_DEBUG_MAGIC)
	{
	  bfd_size_type payload_size = bfd_getb32 (p + 4);

	  if (payload_size > size - 8)
	    {
	      free (data);
	      return false;
	    }
	  p += 8;
	  end = p + payload_size;
	}

      while (p < end)
	{
	  const char *symname = (const char *) p;
	  bfd_byte *name_end;
	  size_t namelen;
	  unsigned int kind;

	  name_end = memchr (p, '\0', end - p);
	  if (name_end == NULL)
	    break;
	  namelen = name_end - p;
	  p = name_end + 1;

	  name_end = memchr (p, '\0', end - p);
	  if (name_end == NULL)
	    break;
	  p = name_end + 1;

	  if ((size_t) (end - p) < 14)
	    break;
	  kind = p[0];
	  p += 2 + 8 + 4;

	  if (kind != AMIGA_LTO_GCCPK_UNDEF
	      && kind != AMIGA_LTO_GCCPK_WEAKUNDEF)
	    continue;

	  /* The marker is already in HUNK_EXT.  */
	  if (strcmp (symname, "___gnu_lto_slim") == 0)
	    continue;

	  if (asp != NULL)
	    {
	      char *name_copy = bfd_alloc (abfd, namelen + 1);

	      if (name_copy == NULL)
		{
		  free (data);
		  return false;
		}
	      memcpy (name_copy, symname, namelen);
	      name_copy[namelen] = '\0';

	      asp->symbol.name = name_copy;
	      asp->symbol.the_bfd = abfd;
	      asp->symbol.section = bfd_und_section_ptr;
	      asp->symbol.flags
		= kind == AMIGA_LTO_GCCPK_WEAKUNDEF ? BSF_WEAK : 0;
	      asp->symbol.value = 0;
	      asp->type = EXT_ABSREF32;
	      asp->index = asp - AMIGA_DATA(abfd)->symbols;
	      asp->refnum = 0;
	      asp++;
	    }
	  n++;
	}

      free (data);
    }

  if (symptrs != NULL)
    *symptrs = asp;
  *count = n;
  return true;
}

static bool
amiga_slurp_symbol_table (bfd *abfd)
{
  amiga_data_type *amiga_data = AMIGA_DATA(abfd);
  amiga_symbol_type *asp;
  unsigned long l, len, type;
  sec_ptr section;
  sec_ptr stab = 0;
  sec_ptr stabstr = 0;
  sec_ptr sbss = 0;
  sec_ptr sdata = 0;
  sec_ptr stext = 0;

  if (amiga_data->symbols)
    return true; /* already read */

  unsigned totalsymcount = bfd_get_symcount(abfd);

  /* Count STAB symbols */
  for (section = abfd->sections; section != NULL; section = section->next)
    {
      if (strcmp (section->name, ".stab") == 0)
	{
	  amiga_per_section_type *astab = amiga_per_section(section);
	  totalsymcount += astab->disk_size / 12;
	  break;
	}
    }

  /* Count LTO symbols.  The same loop fills them in below.  */
  unsigned long lto_count;
  if (!amiga_walk_lto_symbols (abfd, NULL, &lto_count))
    return false;

  if (totalsymcount == 0 && lto_count == 0)
    return true;

  /* Allocate space for ALL symbols at once */
  asp = (amiga_symbol_type *) bfd_zalloc (abfd,
	sizeof(amiga_symbol_type) * (totalsymcount + lto_count));
  if ((amiga_data->symbols = asp) == NULL)
    return false;

  /* Symbols are associated with every section */
  if (totalsymcount)
  for (section=abfd->sections; section!=NULL; section=section->next)
    {
      amiga_per_section_type *asect=amiga_per_section(section);

      /* remember the stabstr section. */
      if (0 == strcmp (section->name, ".stabstr"))
	stabstr = section;
      else if (0 == strcmp (section->name, ".stab"))
	stab = section;
      else if (0 == strcmp (section->name, ".data"))
	sdata = section;
      else if (0 == strcmp (section->name, ".text"))
	stext = section;
      else if (0 == strcmp (section->name, ".bss"))
	sbss = section;

      if (asect->hunk_ext_pos == 0)
	continue;

      if (bfd_seek (abfd, asect->hunk_ext_pos, SEEK_SET))
	return false;

      for (asect->amiga_symbols=asp; get_long (abfd, &l) && l; asp++)
	{
	  ++asect->amiga_symbol_count;
	  type = l>>24;	/* type of entry */
	  len = (l & 0xffffff) << 2; /* namelength */

	  /* read the name */
	  if ((asp->symbol.name = bfd_alloc (abfd, len+1))==NULL)
	    return false;
	  if (bfd_read ((void *)asp->symbol.name, len, abfd) != len)
	    return false;
	  ((char *)asp->symbol.name)[len] = '\0';

	  asp->symbol.the_bfd = abfd;
	  asp->symbol.flags = BSF_GLOBAL;
	  /*asp->desc = 0;
	  asp->other = 0;*/
	  asp->type = type;
	  asp->index = asp - amiga_data->symbols;

	  bool weak = EXT_HAS_FLAGS (type) && (type & EXT_WEAK) != 0;
	  if (weak)
	    {
	      asp->symbol.flags = BSF_WEAK | BSF_GLOBAL;
	      type &= ~EXT_WEAK;
	    }
	  else if (EXT_HAS_FLAGS (type) && (type & EXT_LOCAL))
	    {
	      asp->symbol.flags = BSF_LOCAL;
	      type &= ~EXT_LOCAL;
	    }

	  switch (type)
	    {
	  case EXT_ABSCOMMON: /* Common reference/definition */
	  case EXT_RELCOMMON:
	  case EXT_DEXT32COMMON:
	  case EXT_DEXT16COMMON:
	  case EXT_DEXT8COMMON:
	    asp->symbol.section = bfd_com_section_ptr;
	    /* size of common block -> symbol's value */
	    if (!get_long (abfd, &l))
	      return false;
	    asp->symbol.value = l;
	    /* skip refs */
	    if (!get_long (abfd, &l) || bfd_seek (abfd, l<<2, SEEK_CUR))
	      return false;
	    asp->refnum = l;
	    break;
	  case EXT_ABS: /* Absolute */
	    asp->symbol.section = bfd_abs_section_ptr;
	    goto rval;
	    break;
	  case EXT_DEF: /* Relative Definition */
	  case EXT_SYMB: /* Same as EXT_DEF for load files */
	    asp->symbol.section = section;
	  rval:
	    /* read the value */
	    if (!get_long (abfd, &l))
	      return false;
	    asp->symbol.value = l;
	    break;
	  default: /* References to an undefined symbol */
	    asp->symbol.section = bfd_und_section_ptr;
	    asp->symbol.flags = weak ? BSF_WEAK : 0;
	    /* skip refs */
	    if (!get_long (abfd, &l) || bfd_seek (abfd, l<<2, SEEK_CUR))
	      return false;
	    asp->refnum = l;
	    break;
	  }
	}
      {
	unsigned i = 0;
	for (i = 0; i < asect->amiga_symbol_count; ++i)
	  {
	    if (asect->amiga_symbols[i].symbol.value == 0)
	    {
	      section->symbol->name = asect->amiga_symbols[i].symbol.name;
	      section->symbol->flags |= BSF_GLOBAL;
	    }
	  }
	if (i == asect->amiga_symbol_count)
	  section->symbol->name = section->name;
      }
    }

  /* add the constructor symbols defined by stab. */
  if (stab && stabstr)
    {
      amiga_per_section_type *astab = amiga_per_section(stab);
      amiga_per_section_type *astabstr = amiga_per_section(stabstr);

      astab->amiga_symbols = asp;
      astabstr->amiga_symbols = asp;

      if (sbss == 0)
	sbss = amiga_make_unique_section (abfd, ".bss");

      if (sdata == 0)
	sdata = amiga_make_unique_section (abfd, ".data");

      unsigned char * stabstrdata = (unsigned char *) bfd_alloc (abfd, astabstr->disk_size);
      if (!stabstrdata)
	return false;
      if (bfd_seek (abfd, stabstr->filepos, SEEK_SET))
	return false;
      if (bfd_read (stabstrdata, astabstr->disk_size, abfd) != astabstr->disk_size)
	return false;

      stabstr->contents = stabstrdata;

      unsigned char * stabdata = (unsigned char *) bfd_alloc (abfd, astab->disk_size);
      if (!stabdata)
	return false;
      if (bfd_seek (abfd, stab->filepos, SEEK_SET))
	return false;
      if (bfd_read (stabdata, astab->disk_size, abfd) != astab->disk_size)
	return false;

      stab->contents = stabdata;

      {unsigned i; for (i = 0; i < astab->disk_size; i += 12)
	{
	  unsigned str_offset = bfd_getb32 (stabdata + i);
	  char ctype = stabdata[i + 4];
	  unsigned value = bfd_getb32 (stabdata + i + 8);
	  unsigned flags = BSF_GLOBAL;

	  switch (ctype)
	    {
	    default:
	      continue;

	    case N_WARNING:
	      asp->symbol.section = bfd_und_section_ptr;
	      flags |= BSF_WARNING;
	      break;
	    case N_INDR | N_EXT:
	      asp->symbol.section = bfd_ind_section_ptr;
	      flags |= BSF_INDIRECT;
	      break;
	    case N_UNDF | N_EXT:
	      if (value == 0)
		{
		  asp->symbol.section = bfd_und_section_ptr;
		  flags = 0;
		}
	      else
		asp->symbol.section = bfd_com_section_ptr;
	      break;
	    case N_ABS | N_EXT:
	      asp->symbol.section = bfd_abs_section_ptr;
	      break;
	    case N_TEXT | N_EXT:
	      asp->symbol.section = stext;
	      break;
	    case N_DATA | N_EXT:
	    case N_SETV | N_EXT:
	      asp->symbol.section = sdata;
	      break;
	    case N_BSS | N_EXT:
	      asp->symbol.section = sbss;
	      break;
	    case N_COMM | N_EXT:
	      asp->symbol.section = bfd_com_section_ptr;
	      break;
	    case N_SETA:
	    case N_SETA | N_EXT:
	      flags |= BSF_CONSTRUCTOR;
	      asp->symbol.section = bfd_abs_section_ptr;
	      break;
	    case N_SETT:
	    case N_SETT | N_EXT:
	      flags |= BSF_CONSTRUCTOR;
	      asp->symbol.section = stext;
	      break;
	    case N_SETD:
	    case N_SETD | N_EXT:
	      flags |= BSF_CONSTRUCTOR;
	      asp->symbol.section = sdata;
	      break;
	    case N_SETB:
	    case N_SETB | N_EXT:
	      flags |= BSF_CONSTRUCTOR;
	      asp->symbol.section = sbss;
	      break;
	    case N_WEAKU:
	      asp->symbol.section = bfd_und_section_ptr;
	      flags |= BSF_WEAK;
	      break;
	    case N_WEAKA:
	      asp->symbol.section = bfd_abs_section_ptr;
	      flags |= BSF_WEAK;
	      break;
	    case N_WEAKT:
	      asp->symbol.section = stext;
	      flags |= BSF_WEAK;
	      break;
	    case N_WEAKD:
	      asp->symbol.section = sdata;
	      flags |= BSF_WEAK;
	      break;
	    case N_WEAKB:
	      asp->symbol.section = sbss;
	      flags |= BSF_WEAK;
	      break;
            }

	  ++astab->amiga_symbol_count;
	  ++astabstr->amiga_symbol_count;
	  asp->symbol.flags = flags;
	  asp->symbol.the_bfd = abfd;
	  asp->type = 0x81; //??
	  asp->index = asp - amiga_data->symbols;

	  if (str_offset > astabstr->disk_size)
	    return false;

	  asp->symbol.name = (char *) stabstrdata + str_offset;

	  asp->symbol.value = value;

	  ++asp;
	}}
    }

  /* Add LTO symbols at the end */
  if (lto_count)
    {
      unsigned long added;

      if (!amiga_walk_lto_symbols (abfd, &asp, &added))
	return false;
      BFD_ASSERT (added == lto_count);
      /* Publish the number actually initialized, not the capacity
	 reserved for it.  */
      abfd->symcount = asp - amiga_data->symbols;
    }

  return true;
}

/* Get size of symtab */
static long amiga_get_symtab_upper_bound (
  bfd *abfd)
{
  if (!amiga_slurp_symbol_table (abfd))
    return -1;
  return (bfd_get_symcount (abfd)+1) * (sizeof (amiga_symbol_type *));
}

static long amiga_canonicalize_symtab (
  bfd *abfd,asymbol **location)
{
  if(!amiga_slurp_symbol_table (abfd))
    return -1;
  if (bfd_get_symcount (abfd))
    {
      amiga_symbol_type *symp=AMIGA_DATA(abfd)->symbols;
      unsigned int i;
      for (i = 0; i < bfd_get_symcount (abfd); i++, symp++)
	*location++ = &symp->symbol;

    }
  return bfd_get_symcount (abfd);
}


static asymbol *
amiga_make_empty_symbol (
  bfd *abfd)
{
  amiga_symbol_type *new = (amiga_symbol_type *) bfd_zalloc (abfd, sizeof(amiga_symbol_type));
  new->symbol.the_bfd = abfd;
  return &new->symbol;
}


static void
amiga_get_symbol_info (
     bfd *ignore_abfd ATTRIBUTE_UNUSED,
     asymbol *symbol,
     symbol_info *ret)
{
  bfd_symbol_info (symbol, ret);
  if (symbol->name[0] == ' ')
    ret->name = "* empty table entry ";
  if (bfd_is_abs_section(symbol->section))
    ret->type = (symbol->flags & BSF_LOCAL) ? 'a' : 'A';
}


static void
amiga_print_symbol (
  bfd *abfd,
  void * afile,
asymbol *symbol,
bfd_print_symbol_type how)
{
  FILE *file = (FILE *)afile;

    switch (how)
      {
  case bfd_print_symbol_name:
    fprintf (file, "%s", symbol->name);
    break;
  case bfd_print_symbol_more:
    fprintf (file, "%4lx %2x",
	     amiga_symbol(symbol)->refnum,
	     (unsigned int)amiga_symbol(symbol)->type);
    break;
  case bfd_print_symbol_all:
    if (symbol->name[0] == ' ')
      {
	fprintf (file, "* empty table entry ");
      }
    else
      {
	bfd_print_symbol_vandf (abfd, (void *)file, symbol);
	fprintf (file, " %-10s %04lx %02x %s",
		 symbol->section->name,
		 amiga_symbol(symbol)->refnum,
		 (unsigned int)amiga_symbol(symbol)->type,
		 symbol->name);
      }
    break;
  }
}


static long
amiga_get_reloc_upper_bound (
     bfd *abfd ATTRIBUTE_UNUSED,
     sec_ptr asect)
{
  return (asect->reloc_count + 1) * sizeof (arelent *);
}


static bool
read_raw_relocs (
     bfd *abfd,
     sec_ptr section,
     unsigned long d_offset,	/* offset in the bfd */
  unsigned long count) /* number of relocs */
{
  unsigned long hunk_number,offset,type,no,j;
  reloc_howto_type *howto;

  if (bfd_seek (abfd, d_offset, SEEK_SET))
    return false;
  while ((long)count > 0)
    {
      /* first determine type of reloc */
      if (!get_long (abfd, &type))
	return false;

      howto = howto_for_raw_reloc (type, AMIGA_DATA(abfd)->IsLoadFile);
      if (howto == NULL)
	{
	  bfd_set_error (bfd_error_wrong_format);
	  return false;
	}

	  /* read reloc count, hunk number and offsets */
      if (amiga_reloc_long_p (type, AMIGA_DATA(abfd)->IsLoadFile))
	{
	  for (;;)
	    {
	    /* read offsets and hunk number */
	    if (!get_long (abfd, &no))
	      return false;
	    if (!no)
	      break;
	    count -= no;
	    if (!get_long (abfd, &hunk_number))
	      return false;
	    /* add relocs */
	      for (j = 0; j < no; j++)
		{
		  if (!get_long (abfd, &offset) || !amiga_add_reloc (abfd, section, offset, NULL, -1, howto, hunk_number))
		return false;
	    }
	  }
	}
      else
	{
	  for (;;)
	    {
	    /* read offsets and hunk number */
	    if (!get_word (abfd, &no))
	      return false;
	    if (!no)
	      break;
	    count -= no;
	    if (!get_word (abfd, &hunk_number))
	      return false;
	    /* add relocs */
	      for (j = 0; j < no; j++)
		{
		  if (!get_word (abfd, &offset) || !amiga_add_reloc (abfd, section, offset, NULL, -1, howto, hunk_number))
		return false;
	    }
	  }
	}
    }

  return true;
}


/* slurp in relocs, amiga_digest_file left various pointers for us */
static bool
amiga_slurp_relocs (
     bfd *abfd,
     sec_ptr section,
     asymbol **symbols ATTRIBUTE_UNUSED)
{
  amiga_per_section_type *asect=amiga_per_section(section);
  reloc_howto_type *howto;
  amiga_symbol_type *asp;
  raw_reloc_type *relp;
  unsigned long offset,type,n,i;

  if (section->relocation)
    return true;

  for (relp=asect->relocs; relp!=NULL; relp=relp->next)
    if (relp->num && !read_raw_relocs (abfd, section, relp->pos, relp->num))
      return false;

  /* Now step through the raw_symbols and add all relocs in them */
  if (!AMIGA_DATA(abfd)->symbols && !amiga_slurp_symbol_table (abfd))
    return false;

  if (asect->hunk_ext_pos == 0)
    return true;

  if (bfd_seek (abfd, asect->hunk_ext_pos, SEEK_SET))
    return false;

  for (asp=asect->amiga_symbols; get_long (abfd, &n) && n; asp++)
    {
      type = (n>>24) & 0xff;
      n &= 0xffffff;

      /* skip the name */
      if (bfd_seek (abfd, n<<2, SEEK_CUR))
	return false;

      if (EXT_HAS_FLAGS (type))
	type &= ~(EXT_WEAK | EXT_LOCAL);

      switch (type)
	{
	case EXT_SYMB:
	case EXT_DEF:
	case EXT_ABS: /* no relocs here */
	  if (bfd_seek (abfd, 4, SEEK_CUR))
	    return false;
	  break;

	  /* same as below, but advance lp by one to skip common size */
	case EXT_DEXT32COMMON:
	case EXT_DEXT16COMMON:
	case EXT_DEXT8COMMON:
	case EXT_RELCOMMON:
	case EXT_ABSCOMMON:
	  if (bfd_seek (abfd, 4, SEEK_CUR))
	    return false;
	  /* Fall through */
	default: /* reference to something */
	  /* points to num of refs to hunk */
	  if (!get_long (abfd, &n))
	    return false;
	  /* determine howto */
	  howto = howto_for_reloc (type);
	  if (howto == NULL)
	    return false;
	  /* Add relocs to this section, relative to asp */
	  for (i=0;i<n;i++) /* refs follow */
	    {
	      if (!get_long (abfd, &offset))
		return false;
	      if (!amiga_add_reloc (abfd, section, offset,
				    abfd->outsymbols ? amiga_symbol(abfd->outsymbols[asp->index]) : asp,
				    asp->index, howto, -4))
		return false;
	    }
	  break;
	}/* of switch */
    }
  return true;
}/* Of slurp_relocs */

/* The relocs of a section are read once and keep the symbols they were read
   against.  The generic final link then replaces entries of the input's
   symbol table with the symbol of the hash table entry
   (_bfd_generic_link_output_symbols), so relocs read before it, as ld does
   to locate the reference that triggered a link warning, would still see
   the undefined symbol.  Point them at the current entries of SYMBOLS, and
   bind sym_ptr_ptr to the slot of SYMBOLS, as for the other backends.  */
void
amiga_sync_reloc_symbols (sec_ptr section, asymbol **symbols)
{
  amiga_reloc_type *src;

  if (symbols == NULL)
    return;
  for (src = (amiga_reloc_type *) section->relocation; src; src = src->next)
    if (src->symidx >= 0)
      {
	src->symbol = symbols[src->symidx];
	src->relent.sym_ptr_ptr = &symbols[src->symidx];
      }
}

static long
amiga_canonicalize_reloc (
     bfd *abfd,
     sec_ptr section,
     arelent **relptr,
     asymbol **symbols)
{
  amiga_reloc_type *src;

  if (!section->relocation && !amiga_slurp_relocs (abfd, section, symbols))
    return -1;

  amiga_sync_reloc_symbols (section, symbols);
  for (src = (amiga_reloc_type *)section->relocation; src; src = src->next)
    *relptr++ = &src->relent;
  *relptr = NULL;

  return section->reloc_count;
}


/* Set section contents */
/* We do it the following way:
   If this is a bss section ==> error
   Otherwise, we try to allocate space for this section,
   if this has not already been done
   Then we set the memory area to the contents */
static bool
amiga_set_section_contents (
     bfd *abfd,
     sec_ptr section,
  const void * location,
file_ptr offset,
bfd_size_type count)
{
  if ((section->flags&SEC_HAS_CONTENTS)==0) /* BSS */
    {
      bfd_set_error (bfd_error_no_contents);
      return false;
    }

  /* Not in memory, so alloc space.  objcopy copies SEC_IN_MEMORY from
     an input section read into memory, without the contents.  */
  if ((section->flags&SEC_IN_MEMORY)==0 || section->contents == NULL)
    {
      /* rawsize is only set once a section has been relaxed; a relocatable
	 link never relaxes, so it is still zero there.  */
      bfd_size_type alloc = section->rawsize > section->size
			    ? section->rawsize : section->size;

      section->contents = (bfd_byte *) bfd_zalloc (abfd, alloc);
      if (section->contents == NULL)
	return false;
      section->flags |= SEC_IN_MEMORY;
	DPRINT(5,("Allocated %lx bytes at %lx\n",section->rawsize,section->contents));
    }

  /* Copy mem */
  memmove(&section->contents[offset],location,count);

  return true;
}/* Of set_section_contents */


/* FIXME: Is this everything? */
static bool
amiga_set_arch_mach (
     bfd *abfd,
     enum bfd_architecture arch,
     unsigned long machine)
{
  bfd_default_set_arch_mach(abfd, arch, machine);
  if (arch == bfd_arch_powerpc)
    return true;
  if (arch == bfd_arch_m68k)
    {
      switch (machine)
	{
	case bfd_mach_m68000:
	case bfd_mach_m68008:
	case bfd_mach_m68010:
	case bfd_mach_m68020:
	case bfd_mach_m68030:
	case bfd_mach_m68040:
	case bfd_mach_m68060:
	case bfd_mach_m68080:
	case 0:
	  return true;
	default:
	  break;
	}
    }
  return false;
}

static int
amiga_sizeof_headers (
     bfd *ignore_abfd ATTRIBUTE_UNUSED,
     struct bfd_link_info * ignore ATTRIBUTE_UNUSED)
{
  /* The amiga hunk format doesn't have headers. */
  return 0;
}

/*
 * Load the stab symbols if both sections .stab and .stabstr exist.
 * For Loadables use the stabs DEBUG section, if present
 */
aout_symbol_type  **
amiga_load_stab_symbols (bfd *abfd)
{
  amiga_data_type *amiga_data = AMIGA_DATA(abfd);
  if (amiga_data->stab_symbols)
    return amiga_data->stab_symbols;

  /* search the stab sections. */
  unsigned char * stab = 0;
  unsigned char * stabstr = 0;
  sec_ptr s;
  for (s = abfd->sections; s; s = s->next)
    {
      if (0 == strcmp(".text", s->name))
	amiga_data->a.textsec = s;
      else
      if (0 == strcmp(".data", s->name))
	amiga_data->a.datasec = s;
      else
      if (0 == strcmp(".bss", s->name))
	amiga_data->a.bsssec = s;
      else
      if (0 == strcmp(".stab", s->name))
	{
	  amiga_data->symtab_size = s->size;
	  stab = s->contents;
	}
      else
      if (0 == strcmp(".stabstr", s->name))
	{
	  amiga_data->stringtab_size = s->size;
	  stabstr = s->contents;
	}
    }

  if (!stab || !stabstr)
    {
      if (!adata(abfd).sym_filepos || !adata(abfd).str_filepos)
	return 0;

      // executable - load the data now.
      stab = (unsigned char *)bfd_alloc(abfd, amiga_data->symtab_size);
      if (bfd_seek (abfd, adata(abfd).sym_filepos, SEEK_SET) != 0
	  || bfd_read (stab, amiga_data->symtab_size, abfd) != amiga_data->symtab_size)
	return 0;

      stabstr = (unsigned char *)bfd_alloc(abfd, amiga_data->stringtab_size);
      if (bfd_seek (abfd, adata(abfd).str_filepos, SEEK_SET) != 0
	  || bfd_read (stabstr, amiga_data->stringtab_size, abfd) != amiga_data->stringtab_size)
	return 0;
    }

  unsigned num = amiga_data->symtab_size / sizeof(struct external_nlist);
  struct aout_symbol * asyms = (struct aout_symbol *)bfd_zalloc(abfd, num * sizeof(struct aout_symbol));
  if (!aout_32_translate_symbol_table(abfd, asyms, (struct external_nlist *) stab, num, (char *)stabstr, amiga_data->stringtab_size, 0))
    return 0;

  struct aout_symbol ** ss = (struct aout_symbol **)bfd_alloc(abfd, (1 + num) * sizeof(struct aout_symbol  *));
  unsigned i;
  for (i = 0; i < num; ++i)
    ss[i] = &asyms[i];
  ss[num] = 0;

  amiga_data->stab_symbols = ss;
  return ss;
}

/* Provided a BFD, a section and an offset into the section, calculate
   and return the name of the source file and the line nearest to the
   wanted location.  */
bool
amiga_find_nearest_line (
     bfd *abfd ATTRIBUTE_UNUSED,
     asymbol **symbols ATTRIBUTE_UNUSED,
     sec_ptr section ATTRIBUTE_UNUSED,
     bfd_vma offset ATTRIBUTE_UNUSED,
     const char **filename_ptr ATTRIBUTE_UNUSED,
     const char **functionname_ptr ATTRIBUTE_UNUSED,
     unsigned int *line_ptr ATTRIBUTE_UNUSED,
     unsigned int *discriminator_ptr ATTRIBUTE_UNUSED)
{
  aout_symbol_type  **stab_symbols = amiga_load_stab_symbols(abfd);
  if (stab_symbols)
    return aout_32_find_nearest_line(abfd, stab_symbols, section, offset, filename_ptr, functionname_ptr, line_ptr, discriminator_ptr);

  *filename_ptr = abfd->filename;
  *functionname_ptr = NULL;
  *line_ptr = 0;
  if (discriminator_ptr)
    *discriminator_ptr = 0;

  asymbol * best_sym = NULL;
  bfd_vma best_vma = 0;
  unsigned int index;
  for (index = 0; index < abfd->symcount; ++index)
    {
      asymbol * asym = symbols[index];

      // search only first section
      if (asym->section != abfd->sections)
	continue;

      if (asym->value > offset)
	continue;

      if (asym->value < best_vma)
	continue;

      best_sym = asym;
      best_vma = asym->value;
    }

  if (best_sym != NULL)
    {
      *functionname_ptr = best_sym->name;
    }

  return best_sym != NULL;
}

static reloc_howto_type *
amiga_bfd_reloc_type_lookup (
     bfd *abfd ATTRIBUTE_UNUSED,
     bfd_reloc_code_real_type code)
{
  DPRINT(5,("reloc: %s (%d)\n",bfd_get_reloc_code_name(code),code));
  switch (code)
    {
    case BFD_RELOC_8_PCREL:    return &howto_table[R_PC8];
    case BFD_RELOC_16_PCREL:   return &howto_table[R_PC16];
    case BFD_RELOC_32_PCREL:   return &howto_table[R_PC32];
    case BFD_RELOC_8:          return &howto_table[R_ABS8];
    case BFD_RELOC_16:         return &howto_table[R_ABS16];
    case BFD_RELOC_32:         return &howto_table[R_ABS32];
    case BFD_RELOC_8_BASEREL:  return &howto_table[R_SD8];
    case BFD_RELOC_16_BASEREL: return &howto_table[R_SD16];
    case BFD_RELOC_32_BASEREL: return &howto_table[R_SD32];
    case BFD_RELOC_CTOR:       return &howto_table[R_ABS32];
      /* FIXME: everything handled? */
    default:                   return NULL;
    }
}

static bool
amiga_bfd_copy_private_bfd_data (
     bfd *ibfd,
     bfd *obfd)
{
  if (bfd_get_flavour (ibfd) == bfd_target_amiga_flavour
      && bfd_get_flavour (obfd) == bfd_target_amiga_flavour) {
    AMIGA_DATA(obfd)->IsLoadFile = AMIGA_DATA(ibfd)->IsLoadFile;
  }
  return true;
}

static bool
amiga_bfd_copy_private_section_data (
     bfd *ibfd ATTRIBUTE_UNUSED,
     sec_ptr isec,
     bfd *obfd ATTRIBUTE_UNUSED,
     sec_ptr osec,
     struct bfd_link_info *info ATTRIBUTE_UNUSED)
{
  if (bfd_get_flavour (osec->owner) == bfd_target_amiga_flavour
      && bfd_get_flavour (isec->owner) == bfd_target_amiga_flavour)
    {
      amiga_per_section (osec)->disk_size  = amiga_per_section (isec)->disk_size;
      amiga_per_section (osec)->attribute = amiga_per_section (isec)->attribute;
    }

  return true;
}

/* There is no armap in the amiga libraries, so we fill carsym entries
   one by one after having parsed the whole archive. */
static bool
amiga_slurp_armap (
  bfd *abfd)
{
  struct arch_syms *syms;
  carsym *defsyms,*csym;
  unsigned long symcount;

  /* allocate the carsyms */
  syms = amiga_ardata(abfd)->defsyms;
  symcount = amiga_ardata(abfd)->defsym_count;

  defsyms = (carsym *) bfd_alloc (abfd, sizeof (carsym) * symcount);
  if (!defsyms)
    return false;

  bfd_ardata(abfd)->symdefs = defsyms;
  bfd_ardata(abfd)->symdef_count = symcount;

  for (csym = defsyms; syms; syms = syms->next)
    {
    unsigned long len, n;
    char *symblock;

	if(csym >= defsyms + symcount)
	{
	  fprintf(stderr, "slurp_armap: read to many symbols\n");
	  exit(1);
	}

      if (syms->name)
	{
	  csym->u.file_offset = syms->unit_offset;
	  csym->name = syms->name;
	  ++csym;
	  continue;
	}

      if (bfd_seek (abfd, syms->offset, SEEK_SET))
	return false;
      symblock = (char *) bfd_alloc (abfd, syms->size);
      if (!symblock)
	return false;
      if (bfd_read (symblock, syms->size, abfd) != syms->size)
	return false;

      n = GL(symblock);

      symblock += 4;
      len = n & 0xffffff;
      len <<= 2;
      csym->name = symblock;
      symblock[len] = '\0';
      csym->u.file_offset = syms->unit_offset;
      ++csym;
    }

  if(csym != defsyms + symcount)
    {
      fprintf(stderr, "slurp_armap: read not enough symbols\n");
      exit(1);
    }
  abfd->has_armap = true;
  return true;
}

static void
amiga_truncate_arname (
     bfd *abfd ATTRIBUTE_UNUSED,
     const char *pathname ATTRIBUTE_UNUSED,
     char *arhdr ATTRIBUTE_UNUSED)
{
}

static bfd_cleanup
amiga_archive_p (
  bfd *abfd)
{
  struct arch_syms *symbols=NULL;
  struct stat stat_buffer;
  symindex symcount=0;
  int units;

  if (bfd_stat (abfd, &stat_buffer) < 0)
    {
      bfd_set_error (bfd_error_wrong_format);
      return NULL;
    }

  if (stat_buffer.st_size != 0)
    {
      /* scan the units */
      if (!parse_archive_units (abfd, &units, stat_buffer.st_size, false,
				&symbols, &symcount))
	{
	  bfd_set_error (bfd_error_wrong_format);
	  return NULL;
	}

      /* if there is only one unit, file suffix is not .a and .lib, we
	 consider it an object, not an archive. Obviously it's not
	 always true but taking objects for archives makes ld fail,
	 so we don't have much of a choice */
      if (units == 1)
	{
	  const char *p = strrchr (abfd->filename, '.');
	  if (p == NULL || (strcmp (p, ".a") && strcmp (p, ".lib")))
	    {
	      bfd_set_error (bfd_error_wrong_format);
	      return NULL;
	    }
	}
    }

  if (abfd->arelt_data)
    arelt_size (abfd) = bfd_tell (abfd);

  if (bfd_seek (abfd, 0, SEEK_SET) != 0)
    return NULL;
  abfd->arch_info = bfd_scan_arch ("m68k:68000");
  if (abfd->arch_info == NULL)
    abfd->arch_info = bfd_scan_arch ("powerpc:common");

  if (amiga_mkarchive (abfd))
    {
      bfd_ardata(abfd)->first_file.file_offset = 0;
      amiga_ardata(abfd)->filesize = stat_buffer.st_size;
      amiga_ardata(abfd)->defsyms = symbols;
      amiga_ardata(abfd)->defsym_count = symcount;
      if (amiga_slurp_armap (abfd))
	{
	  bfd_set_error (bfd_error_no_more_archived_files);
	return _bfd_no_cleanup;
    }
    }

  return NULL;
}

static bfd *
amiga_openr_next_archived_file (
     bfd *archive,
     bfd *last_file)
{
  file_ptr filestart;

  if (!last_file)
    filestart = bfd_ardata (archive)->first_file.file_offset;
  else
    {
      unsigned int size = arelt_size (last_file);
      /* Pad to an even boundary... */
      filestart = last_file->origin + size;
      filestart += filestart % 2;
    }

  return _bfd_get_elt_at_filepos (archive, filestart, NULL);
}

static void *
amiga_read_ar_hdr (
bfd *abfd)
{
  struct areltdata *ared;
  unsigned long start_pos,len;
  char buf[8],*base,*name;

  start_pos = bfd_tell (abfd);
    if (start_pos >= amiga_ardata(abfd)->filesize)
      {
    bfd_set_error (bfd_error_no_more_archived_files);
    return NULL;
  }

  /* get unit type and name length in long words */
  if (bfd_read (buf, sizeof(buf), abfd) != sizeof(buf))
    return NULL;

  if (GL (&buf[0]) != HUNK_UNIT)
    {
      bfd_set_error (bfd_error_malformed_archive);
      return NULL;
    }

  ared = calloc (1, sizeof (struct areltdata));
  if (ared == NULL)
    return NULL;

  len = GL (&buf[4]) << 2;

  ared->filename = bfd_alloc (abfd, len+1 > 16 ? len+1+16 : 32);
  if (ared->filename == NULL)
    return NULL;

  switch (len)
    {
    default:
      if (bfd_read (ared->filename, len, abfd) != len)
	return NULL;
      ared->filename[len] = '\0';
      /* strip path part */
      base = strchr (name = ared->filename, ':');
      if (base != NULL)
	name = base + 1;
      for (base = name; *name; ++name)
	{
	  if (*name == '/')
	    base = name + 1;
	}
    if (*base != '\0')
      {
	char *const p = strrchr (ared->filename = base, '.');
	if (!p || (strcmp (p, ".o") && strcmp (p, ".obj")))
	  sprintf (name, "-%08lu.o", ++amiga_ardata(abfd)->outnum);
	break;
      }
      /* Fall through */
    case 0: /* fake a name */
      sprintf (ared->filename, "obj-%08lu.o", ++amiga_ardata(abfd)->outnum);
      break;
  }

  if (bfd_seek (abfd, start_pos+4, SEEK_SET))
    return NULL;

  if (!amiga_read_unit (abfd, amiga_ardata(abfd)->filesize))
    return NULL;

  ared->parsed_size = bfd_tell (abfd) - start_pos;
  if (bfd_seek (abfd, start_pos, SEEK_SET))
    return NULL;

  return (void *) ared;
}

static int
amiga_generic_stat_arch_elt (
     bfd *abfd,
     struct stat *buf)
{
  if (abfd->arelt_data == NULL)
    {
      bfd_set_error (bfd_error_invalid_operation);
      return -1;
    }

  /* No header in amiga archives. Let's set reasonable default values */
  buf->st_mode = 0644;
  buf->st_uid = 0;
  buf->st_gid = 0;
  buf->st_mtime = 2922*24*60*60;
  buf->st_size = arelt_size (abfd);

  return 0;
}

struct bfd_hash_entry *
ref_section_hash_newfunc (struct bfd_hash_entry *entry,
			struct bfd_hash_table *table, const char *string)
{
  /* Allocate the structure if it has not already been allocated by a
     subclass.  */
  if (entry == NULL)
    entry = (struct bfd_hash_entry *)
	bfd_hash_allocate (table, sizeof (struct ref_section_entry));
  if (entry == NULL)
    return NULL;

  /* Call the allocation method of the superclass.  */
  entry = bfd_hash_newfunc (entry, table, string);

  if (entry != NULL)
    {
      /* Initialize the local fields.  */
      struct ref_section_entry *ret = (struct ref_section_entry *) entry;
      ret->section = NULL;
    }

  return entry;
}


static bool
amiga_keep_section (struct bfd_hash_table *ht, struct bfd_section *sec)
{
  asymbol *sym;
  amiga_reloc_type *src;

  if (sec == NULL)
    {
      DBG("keep_section: NULL section encountered");
      return true;
    }

  if (sec->flags & SEC_KEEP)
    {
      DBG("keep_section: already kept: %s (%s)",
          sec->name, sec->owner ? sec->owner->filename : "<no-owner>");
      return true;
    }

  DBG("keep_section: KEEP %s (%s)",
      sec->name, sec->owner ? sec->owner->filename : "<no-owner>");

  sec->flags |= SEC_KEEP;

  /* An a.out object, such as ixemul's startup code, has no Amiga
     relocations to follow: keep the definitions of every symbol it
     refers to instead.  */
  if (bfd_get_flavour (sec->owner) != bfd_target_amiga_flavour)
    {
      unsigned j;

      for (j = 0; j < sec->owner->symcount; ++j)
	{
	  sym = sec->owner->outsymbols[j];
	  if (bfd_is_und_section (sym->section)
	      || bfd_is_com_section (sym->section))
	    bfd_hash_lookup (ht, sym->name, true, true);
	}
      return true;
    }

  amiga_slurp_relocs(sec->owner, sec, 0);

  for (src = (amiga_reloc_type *) sec->relocation; src; src = src->next)
    {
      sym = *src->relent.sym_ptr_ptr;
      struct bfd_section *symsec = sym->section;

      DBG("keep_section:   reloc -> symbol %s in section %s",
          sym->name,
          symsec ? symsec->name : "<NULL>");

      if (symsec == NULL)
        {
          DBG("keep_section:   WARNING: symbol %s has NULL section", sym->name);
          continue;
        }

      if (!bfd_is_com_section(symsec)
          && !bfd_is_und_section(symsec)
          && !bfd_is_abs_section(symsec))
        {
          DBG("keep_section:   recurse into %s", symsec->name);
          amiga_keep_section(ht, symsec);
        }
      else if (symsec->flags & SEC_CODE)
	{
	  DBG("keep_section: marking code section KEEP: %s", symsec->name);
	  amiga_keep_section(ht, symsec);
        }
      else
        {
          DBG("keep_section:   mark pseudo-section KEEP (%s)", symsec->name);
          symsec->flags |= SEC_KEEP;
          bfd_hash_lookup(ht, sym->name, true, true);
        }
    }

  return true;
}

/**
 * keep this section if it resolves an unresolved symbol.
 */
static bool
amiga_collect (struct bfd_hash_table *ht, asection *sec)
{
  amiga_per_section_type *asect = amiga_per_section(sec);
  unsigned j;

  DBG("collect: scanning section %s (%s)",
      sec->name, sec->owner ? sec->owner->filename : "<no-owner>");

  if (asect)
    {
      for (j = 0; j < asect->amiga_symbol_count; ++j)
        {
          asymbol *sym = &asect->amiga_symbols[j].symbol;

          DBG("collect:   symbol %s %08x ref to section %s",
              sym->name, sym->flags, sym->section->name);

          /* LTO can internalize symbols that are still linker GC roots,
	     such as an entry point named with -e.  Let local symbols in
	     plugin-generated output satisfy those roots; keep ordinary local
	     HUNK symbols private.  */
          if (!(sym->flags & (BSF_GLOBAL | BSF_WEAK))
	      && (sec->owner == NULL || !sec->owner->lto_output))
            continue;

          if (bfd_is_und_section(sym->section)
              || bfd_is_abs_section(sym->section)
              || bfd_is_com_section(sym->section))
            continue;

          struct ref_section_entry *he =
            (struct ref_section_entry *) bfd_hash_lookup(ht, sym->name, false, false);

          if (he)
            {
              if (!he->section)
		{
		  DBG("collect: add  symbol %s resolves to section %s",
		      sym->name, sec->name);

		  he->section = sec;
		}
	      amiga_keep_section(ht, sec);
            }
        }
    }
  else
    {
      DBG("collect:   a.out fallback path");

      for (j = 0; j < sec->owner->symcount; ++j)
        {
          asymbol *sym = sec->owner->outsymbols[j];
          struct ref_section_entry *he;

	  /* Only a definition resolves a symbol: crt0.o refers to _main,
	     which the program defines.  */
	  if (!(sym->flags & (BSF_GLOBAL | BSF_WEAK))
	      || bfd_is_und_section (sym->section)
	      || bfd_is_com_section (sym->section))
	    continue;

          he = (struct ref_section_entry *) bfd_hash_lookup(ht, sym->name, false, false);
          if (he)
            {
              if (!he->section)
                {
                  DBG("collect: add symbol %s resolves to section %s",
                      sym->name, sec->name);

                  he->section = sec;
                }
              amiga_keep_section(ht, sec);
            }
        }
    }

  return true;
}

/**
 * Mark all not kept as SEC_EXCLUDE
 */
static bool
amiga_purge (asection *sec, bool print)
{
  if (!sec->owner)
    {
      DBG("purge: section %s has no owner -> KEEP", sec->name);
      sec->flags |= SEC_KEEP;
    }

  if (sec->flags & SEC_KEEP)
    {
      DBG("purge: KEEP %s", sec->name);
      return true;
    }

  if (0 == strcmp(sec->name, "COMMON")
      || 0 == strncmp(sec->name, ".stab", 5))
    {
      DBG("purge: KEEP special section %s", sec->name);
      return true;
    }

  DBG("purge: EXCLUDE %s (%s)",
      sec->name, sec->owner ? sec->owner->filename : "<no-owner>");

  sec->flags |= SEC_EXCLUDE;

  if (print && sec->rawsize)
    _bfd_error_handler(_("removing unused section '%pA' in file '%pB'"),
                       sec, sec->owner);

  sec->output_section = NULL;
  return true;
}

/* Keep all symbols undefined on the command-line. */
static void
amiga_gc_keep (struct bfd_hash_table *ht, struct bfd_link_info *info)
{
  struct bfd_sym_chain *sym;

  DBG("gc_keep: marking command-line undefined symbols");

  for (sym = info->gc_sym_list; sym != NULL; sym = sym->next)
    {
      DBG("gc_keep:   root symbol %s", sym->name);
      bfd_hash_lookup(ht, sym->name, true, true);
    }
}


static bool
amiga_gc_sections (bfd *abfd ATTRIBUTE_UNUSED, struct bfd_link_info *info)
{
  bfd *ibfd;
  asection *sec;
  struct bfd_hash_table referenced;
  unsigned i;

  /* The collector reads the amiga (or a.out) private data of every input
     section, which ELF sections do not have.  Supporting ELF input would
     mean finding its references with bfd_canonicalize_reloc instead; until
     then keep everything.  */
  for (ibfd = info->input_bfds; ibfd != NULL; ibfd = ibfd->link.next)
    if (bfd_get_flavour (ibfd) == bfd_target_elf_flavour)
      {
	_bfd_error_handler (_("%pB: --gc-sections is not supported with ELF "
			      "input, keeping all sections"), ibfd);
	return true;
      }

  bfd_hash_table_init(&referenced, ref_section_hash_newfunc, 101);

  // mark all provided symbols as wanted.
  amiga_gc_keep (&referenced, info);

  // keep all from first/startup module
  for (sec = info->input_bfds->sections; sec != NULL; sec = sec->next)
    amiga_keep_section(&referenced, sec);

  // keep all init sections starting with .list_ or .dlist_
  for (ibfd = info->input_bfds; ibfd != NULL; ibfd = ibfd->link.next)
    for (sec = ibfd->sections; sec != NULL; sec = sec->next)
      if (startswith (sec->name, ".list_")
	  || startswith (sec->name, ".dlist_")
	  || startswith (sec->name, ".data.export"))
    	amiga_keep_section(&referenced, sec);
  // loop until nothing new was added.
  for(i = 0;i != referenced.count;)
    {
      i = referenced.count;
      for (ibfd = info->input_bfds; ibfd != NULL; ibfd = ibfd->link.next)
	for (sec = ibfd->sections; sec != NULL; sec = sec->next)
	  amiga_collect(&referenced, sec);
    }

  // discard all not visited stuff
  for (ibfd = info->input_bfds; ibfd != NULL; ibfd = ibfd->link.next)
    for (sec = ibfd->sections; sec != NULL; sec = sec->next)
      amiga_purge(sec, info->print_gc_sections);

  // free all relocs - these are read again, with correct output sections.
  for (ibfd = info->input_bfds; ibfd != NULL; ibfd = ibfd->link.next)
    for (sec = ibfd->sections; sec != NULL; sec = sec->next)
      {
	amiga_per_section_type *asect = amiga_per_section(sec);
	if (!asect)
	  continue;

	asect->reloc_tail = 0;
	sec->relocation = 0;
      }
  return true;
}

/* Entry points through BFD_JUMP_TABLE_GENERIC */
#define amiga_close_and_cleanup		_bfd_generic_close_and_cleanup
#define amiga_bfd_free_cached_info	_bfd_generic_bfd_free_cached_info
/* amiga_new_section_hook defined above */
/* amiga_get_section_contents defined above */

/* Entry points through BFD_JUMP_TABLE_COPY */
#define amiga_bfd_merge_private_bfd_data _bfd_generic_bfd_merge_private_bfd_data
/*#define amiga_bfd_copy_private_section_data _bfd_generic_bfd_copy_private_section_data*/
#define amiga_bfd_copy_private_symbol_data _bfd_generic_bfd_copy_private_symbol_data
#define amiga_bfd_set_private_flags _bfd_generic_bfd_set_private_flags
#define amiga_bfd_print_private_bfd_data _bfd_generic_bfd_print_private_bfd_data

/* Entry points through BFD_JUMP_TABLE_ARCHIVE */
/*#define amiga_slurp_armap		bfd_slurp_armap*/
#define amiga_slurp_extended_name_table	_bfd_slurp_extended_name_table
#define amiga_construct_extended_name_table _bfd_archive_bsd_construct_extended_name_table
/*#define amiga_truncate_arname		bfd_gnu_truncate_arname*/
/*#define amiga_write_armap		bsd_write_armap*/
/*#define amiga_read_ar_hdr		_bfd_generic_read_ar_hdr*/
/*#define amiga_openr_next_archived_file	bfd_generic_openr_next_archived_file*/
#define amiga_get_elt_at_index		_bfd_generic_get_elt_at_index
/*#define amiga_generic_stat_arch_elt	bfd_generic_stat_arch_elt*/
#define amiga_update_armap_timestamp	_bfd_archive_bsd_update_armap_timestamp

/* Entry points through BFD_JUMP_TABLE_SYMBOLS */
/* amiga_get_symtab_upper_bound defined above */
/* amiga_get_symtab defined above */
/* amiga_make_empty_symbol defined above */
/* amiga_print_symbol defined above */
/* amiga_get_symbol_info defined above */
#define amiga_bfd_is_local_label_name	bfd_generic_is_local_label_name
#define amiga_get_lineno		_bfd_nosymbols_get_lineno
/* amiga_find_nearest_line defined above */
#define amiga_find_nearest_line_with_alt _bfd_nosymbols_find_nearest_line_with_alt
#define amiga_bfd_make_debug_symbol	_bfd_nosymbols_bfd_make_debug_symbol
#define amiga_read_minisymbols		_bfd_generic_read_minisymbols
#define amiga_minisymbol_to_symbol	_bfd_generic_minisymbol_to_symbol

/* Mark the undefined symbols of an archive's non-LTO members as regular
   references before the LTO plugin resolution.

   ld reports a symbol defined in IR as IR-only when nothing outside the
   IR references it yet, and gcc then makes it local.  But the compiled
   LTO output adds calls that were not in the IR symbol table (memcpy for
   a struct copy, snprintf from folding), and the libnix members those
   pull in later reference user-defined variables such as _SysBase.

   ELF never sees this because glibc references no user symbols; libnix
   does, so the fix lives in this backend.

   Slim LTO members are skipped, their references come from IR.  */

static bool
amiga_member_is_slim_lto (asymbol **syms, long count)
{
  long i;
  for (i = 0; i < count; i++)
    if (syms[i]->name != NULL
	&& strcmp (syms[i]->name, "___gnu_lto_slim") == 0)
      return true;
  return false;
}

static void
amiga_mark_archive_refs (bfd *archive, struct bfd_link_info *info)
{
  bfd *member = NULL;

  while ((member = bfd_openr_next_archived_file (archive, member)) != NULL)
    {
      long storage, count, i;
      asymbol **syms;

      if (!bfd_check_format (member, bfd_object))
	continue;
      storage = bfd_get_symtab_upper_bound (member);
      if (storage <= 0)
	continue;
      syms = (asymbol **) bfd_malloc (storage);
      if (syms == NULL)
	continue;
      count = bfd_canonicalize_symtab (member, syms);
      if (count > 0 && !amiga_member_is_slim_lto (syms, count))
	for (i = 0; i < count; i++)
	  if (bfd_is_und_section (syms[i]->section) && syms[i]->name != NULL)
	    {
	      /* Existing entries only: a fresh one would make the generic
		 archive scan take its "already defined" shortcut and
		 never load the defining member.  */
	      struct bfd_link_hash_entry *h
		= bfd_link_hash_lookup (info->hash, syms[i]->name,
					false, false, true);
	      if (h != NULL)
		h->non_ir_ref_regular = true;
	    }
      free (syms);
    }
}

static bool
amiga_link_add_symbols (bfd *abfd, struct bfd_link_info *info)
{
  if (bfd_get_format (abfd) == bfd_archive
      && info->lto_plugin_active
      && !info->lto_all_symbols_read)
    amiga_mark_archive_refs (abfd, info);
  return _bfd_generic_link_add_symbols (abfd, info);
}

/* Entry points through BFD_JUMP_TABLE_LINK
   NOTE: We use a special get_relocated_section_contents both in amiga AND in a.out files.
   In addition, we use an own final_link routine, which is nearly identical to _bfd_generic_final_link */
bfd_byte *
get_relocated_section_contents (bfd *, struct bfd_link_info *,
	struct bfd_link_order *, bfd_byte *, bool, asymbol **);
#define amiga_bfd_get_relocated_section_contents get_relocated_section_contents
#define amiga_bfd_relax_section		bfd_generic_relax_section
#define amiga_bfd_link_hash_table_create _bfd_generic_link_hash_table_create
#define amiga_bfd_link_add_symbols	amiga_link_add_symbols
#define amiga_bfd_link_just_syms	_bfd_generic_link_just_syms
bool amiga_final_link (bfd *, struct bfd_link_info *);
#define amiga_bfd_final_link		amiga_final_link
#define amiga_bfd_link_split_section	_bfd_generic_link_split_section
#define amiga_bfd_gc_sections		amiga_gc_sections
#define amiga_bfd_discard_group		bfd_generic_discard_group

#define amiga_finalize_section_relocs _bfd_generic_finalize_section_relocs

#if defined (amiga)
#undef amiga /* So that the JUMP_TABLE() macros below can work.  */
#endif

#define amiga_bfd_copy_private_header_data	_bfd_generic_bfd_copy_private_header_data
#define amiga_write_ar_hdr		_bfd_generic_write_ar_hdr
#define amiga_get_symbol_version_string	_bfd_nosymbols_get_symbol_version_string

#define amiga_find_line         _bfd_nosymbols_find_line
#define amiga_find_inliner_info _bfd_nosymbols_find_inliner_info

#define amiga_bfd_is_target_special_symbol         _bfd_bool_bfd_asymbol_false

#define amiga_bfd_reloc_name_lookup          _bfd_norelocs_bfd_reloc_name_lookup

#define amiga_bfd_copy_link_hash_symbol_type \
  _bfd_generic_copy_link_hash_symbol_type
#define amiga_bfd_link_check_relocs                _bfd_generic_link_check_relocs

#define amiga_bfd_lookup_section_flags             bfd_generic_lookup_section_flags
#define amiga_bfd_is_group_section                 bfd_generic_is_group_section
#define amiga_bfd_group_name			  bfd_generic_group_name
#define amiga_section_already_linked               _bfd_generic_section_already_linked
#define amiga_bfd_define_common_symbol             bfd_generic_define_common_symbol
#define amiga_bfd_link_hide_symbol _bfd_generic_link_hide_symbol
#define amiga_bfd_define_start_stop                bfd_generic_define_start_stop


const bfd_target amiga_vec =
{
  "amiga",		/* name */
  bfd_target_amiga_flavour,
  BFD_ENDIAN_BIG,	/* data byte order */
  BFD_ENDIAN_BIG,	/* header byte order */
  HAS_RELOC | EXEC_P | HAS_LINENO | HAS_DEBUG | HAS_SYMS | HAS_LOCALS | WP_TEXT, /* object flags */
  SEC_HAS_CONTENTS | SEC_ALLOC | SEC_LOAD | SEC_RELOC | SEC_CODE | SEC_DATA, /* section flags */
  '_',			/* symbol leading char */
  ' ',			/* ar_pad_char */
  15,			/* ar_max_namelen (15 for UNIX compatibility) */
  0,				/* match priority.  */

  false, // do not keep unused symbols
  false, /* merge_sections: the hunk writer has no _bfd_write_merged_section
	    path, so SEC_MERGE sections must be copied verbatim.  */
  bfd_getb64, bfd_getb_signed_64, bfd_putb64,
  bfd_getb32, bfd_getb_signed_32, bfd_putb32,
  bfd_getb16, bfd_getb_signed_16, bfd_putb16, /* data */
  bfd_getb64, bfd_getb_signed_64, bfd_putb64,
  bfd_getb32, bfd_getb_signed_32, bfd_putb32,
  bfd_getb16, bfd_getb_signed_16, bfd_putb16, /* hdrs */
  {
    /* bfd_check_format */
    _bfd_dummy_target,
    amiga_object_p,
    amiga_archive_p,
    _bfd_dummy_target
  },
  {
    /* bfd_set_format */
    _bfd_bool_bfd_false_error,
    amiga_mkobject,
    amiga_mkarchive,
    _bfd_bool_bfd_false_error
  },
  {
    /* bfd_write_contents */
    _bfd_bool_bfd_false_error,
    amiga_write_object_contents,
    amiga_write_archive_contents,
    _bfd_bool_bfd_false_error
  },
  BFD_JUMP_TABLE_GENERIC (amiga),
  BFD_JUMP_TABLE_COPY (amiga),
  BFD_JUMP_TABLE_CORE (_bfd_nocore),
  BFD_JUMP_TABLE_ARCHIVE (amiga),
  BFD_JUMP_TABLE_SYMBOLS (amiga),
  BFD_JUMP_TABLE_RELOCS (amiga),
  BFD_JUMP_TABLE_WRITE (amiga),
  BFD_JUMP_TABLE_LINK (amiga),
  BFD_JUMP_TABLE_DYNAMIC (_bfd_nodynamic),
  NULL,
  NULL
};
