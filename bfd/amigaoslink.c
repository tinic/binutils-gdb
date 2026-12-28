/* BFD back-end for Commodore-Amiga AmigaOS binaries. Linker routines.
   Copyright (C) 1990, 1991, 1992, 1993, 1994, 1995, 1996, 1997, 1998
   Free Software Foundation, Inc.
   Contributed by Stephan Thesing.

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
INODE
amigalink, , implementation, amiga
SECTION
	amigalink

This is the description of the linker routines for the amiga.
In fact, this includes a description of the changes made to the
a.out code, in order to build a working linker for the Amiga.
@menu
@* alterations::
@end menu

INODE
alterations, , , amigalink
SUBSECTION
	alterations

The file @file{aout-amiga.c} defines the amiga a.out backend. It differs from
the sun3 backend only in these details:
	o The @code{final_link} routine is @code{amiga_final_link}.
	o The routine to get the relocated section contents is
	  @code{get_relocated_section_contents}.

This ensures that the link is performed properly, but has the side effect of
loosing performance.

The amiga bfd code uses the same functions since they check for the used flavour.
@@*

The usage of a special linker code has one reason:
The bfd library assumes that a program is always loaded at a known memory
address. This is not a case on an Amiga. So the Amiga format has to take over
some relocs to an executable output file.
This is not the case with a.out formats, so there relocations can be applied at link time,
not at run time, like on the Amiga.
The special routines compensate this: instead of applying the relocations, they are
copied to the output file, if neccessary.
As as consequence, @code{final_link} and @code{get_relocated_section_contents} are nearly identical to
the original routines from @file{linker.c} and @file{reloc.c}.
*/

#include "sysdep.h"
#include "bfd.h"
#include "libbfd.h"
#include "bfdlink.h"
#include "genlink.h"
#include "libamiga.h"
#include "elf/m68k.h"
#include "elf/ppc.h"
#include <time.h>

#define bfd_msg (*_bfd_error_handler)

/*#define DEBUG_AMIGA 1*/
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

/* This one is used by the linker and tells us, if a debug hunk should be
   written out */
int write_debug_hunk = 1;

/* This one is used to indicate base-relative linking */
int amiga_base_relative = 0;

/* This one is used to indicate -resident linking */
int amiga_resident = 0;

/* Write HUNK_RELRELOC32 for pc-relative references to another hunk.
   LoadSeg knows it since V39.  */
int amiga_pcrel32_reloc = 0;

bool
default_indirect_link_order (bfd *, struct bfd_link_info *,
	 asection *, struct bfd_link_order *, bool);
bfd_byte *
get_relocated_section_contents (bfd *, struct bfd_link_info *,
	struct bfd_link_order *, bfd_byte *, bool, asymbol **);
bool
amiga_final_link (bfd *, struct bfd_link_info *);
bool
aout_amiga_final_link (bfd *, struct bfd_link_info *);

sec_ptr amiga_make_unique_section (bfd *, const char *);

static bfd_reloc_status_type
my_add_to (arelent *, void *, int64_t, int);
static void amiga_update_target_section (sec_ptr);
static bfd_reloc_status_type
amiga_perform_reloc (bfd *, arelent *, void *, sec_ptr, bfd *, char **);
static bfd_reloc_status_type
aout_perform_reloc (bfd *, arelent *, void *, sec_ptr, bfd *, char **);
static bfd_reloc_status_type
elf_perform_reloc (bfd *, arelent *, void *, sec_ptr, bfd *, char **);
static bool
amiga_reloc_link_order (bfd *, struct bfd_link_info *, asection *,
	struct bfd_link_order *);

enum { ADDEND_UNSIGNED=0x01, RELOC_SIGNED=0x02 };

int relocation;

extern reloc_howto_type howto_table[R__MAX];

/* A long jump: to SYMBOL plus ADDEND, at OFFSET in the output .text.  */
struct rel_chain {
  asymbol * symbol;
  signed addend;
  signed offset;
};

static struct rel_chain * rel_jumps;
static unsigned rel_jumps_count;
static unsigned rel_jumps_max;

/* handle datadata_reloc*/
static amiga_reloc_type ** r_datadata;
static unsigned r_datadata_count;
static unsigned r_datadata_max;
static int datadata_addend;

/* Whether the 16-bit pc-relative field at ADDRESS in CONTENTS is the
   displacement of a word branch: bra.w, bsr.w, Bcc.w or DBcc, which a long
   jump can take over.  Any other instruction, such as lea d16(pc), needs
   the address itself, so its reloc is left to fail as out of range.  */
static bool
amiga_word_branch_p (bfd *abfd, const bfd_byte *contents, bfd_vma address)
{
  unsigned int op;

  if (address < 2)
    return false;
  op = bfd_get_16 (abfd, contents + address - 2);
  return (op & 0xf0ff) == 0x6000 || (op & 0xf0f8) == 0x50c8;
}

static bool
insert_long_jumps (bfd *abfd, struct bfd_link_info *info, bfd *input_bfd, asection *input_section,
		   struct bfd_link_order *link_order, bfd_byte **datap, bool owned, asymbol **symbols)
{
  bfd_byte *data = *datap;
  /**
   * Check here for to large pcrel relocs which are to large.
   * hack the current input_section:
   * 1. append a jmp <symbol>   4ef9 0000 0000
   * 2. perform relocation to the new jmp
   * 3. patch the relent: address and howto
   * 4. patch output_offsets of all input_sections starting behind current input_section
   * 5. patch bfd_section_reloc_link_order entries since the linker already put an offset into these.
   *
   * Since the output offsets may change, a dry run is needed to precompute the new section sizes and offsets.
   *
   * All section with an output_offset into the output .text section are handled
   * s->compressed_size : track the original size
   * s->raw_size        : how large the section should be
   * s->size            : current size
   *
   * same for input_section
   *
   */
  static asection *target;
  // on first invocation there is no content yet in the output_section
  if (0 == strcmp (input_section->output_section->name, ".text") && !input_section->output_section->contents)
    {
      target = input_section->output_section;
      // record the current sizes;
      struct bfd_link_order *lol = link_order;
      for (; lol; lol = lol->next)
	{
	  if (lol->type != bfd_indirect_link_order)
	    continue;
	  asection *s = lol->u.indirect.section;
	  if (s->owner->xvec->flavour != bfd_target_amiga_flavour
	      && s->owner->xvec->flavour != bfd_target_aout_flavour
	      && s->owner->xvec->flavour != bfd_target_elf_flavour)
	    continue;

	  if (s->output_section != target)
	    continue;

	  s->compressed_size = s->rawsize;
	}

      /**
       * determine new section sizes, loop until output_section no longer changes.
       */
      for (;;)
	{
	  unsigned totalsize = input_section->output_section->rawsize;
	  rel_jumps_count = 0;

	  lol = link_order;
	  for (; lol; lol = lol->next)
	    {
	      if (lol->type != bfd_indirect_link_order)
		continue;
	      asection *s = lol->u.indirect.section;
	      /* Only the amiga reloc chain is scanned, so an out-of-range
		 16-bit branch in an ELF section gets no long jump and fails
		 the link as out of range.  Covering ELF would mean walking
		 its relocs from bfd_canonicalize_reloc here and in the jump
		 table pass below.  */
	      if (s->owner->xvec->flavour != bfd_target_amiga_flavour)
		continue;

	      if (s->output_section != target)
		continue;

	      if (s->reloc_count <= 0)
		continue;

	      DPRINT(10, ("%s: %d relocs\n", s->owner->filename, s->reloc_count));

	      // reset rawsize to initial size
	      unsigned cursize = s->rawsize;
	      s->rawsize = s->compressed_size;

	      amiga_reloc_type *src;
	      /* The section's own contents, read for the first reloc that
		 needs its instruction.  */
	      bfd_byte *contents = NULL;
	      amiga_sync_reloc_symbols (s, s->owner == input_bfd
					   ? symbols : s->owner->outsymbols);
	      for (src = (amiga_reloc_type*) s->relocation; src; src = src->next)
		{
		  signed from;
		  signed to;
		  signed dist;

		  // track all accesses to ___datadata_relocs
		  if (src->relent.howto->type == H_ABS32 && 0 == strcmp ("___datadata_relocs", src->symbol->name))
		    {
		      unsigned ri = 0;
		      for (; ri < r_datadata_count; ++ri)
			if (r_datadata[ri] == src)
			  break;
		      if (ri == r_datadata_count)
			{
			  if (r_datadata_count == r_datadata_max)
			    {
			      r_datadata_max += r_datadata_max + 2;
			      r_datadata = (amiga_reloc_type**) realloc (r_datadata,
									 r_datadata_max * sizeof(amiga_reloc_type*));
			    }
			  r_datadata[r_datadata_count++] = src;
			}
		      continue;
		    }

		  if (src->relent.howto->type != H_PC16 || src->symbol->section->output_section != target)
		    continue;

		  if (contents == NULL)
		    {
		      contents = bfd_malloc (s->compressed_size);
		      if (contents == NULL
			  || !bfd_get_section_contents (s->owner, s, contents, 0,
							s->compressed_size))
			{
			  free (contents);
			  return false;
			}
		    }
		  if (!amiga_word_branch_p (s->owner, contents, src->relent.address))
		    continue;

		  /* gas puts the target's offset from the reloc's symbol in the
		     field: for a label, often the offset in its section, since
		     the reloc is against the section's symbol.  */
		  signed addend = bfd_get_signed_16 (s->owner, contents + src->relent.address);

		  // check if relative jump is in 16 bit range
		  to = src->symbol->section->output_offset + src->symbol->value + addend;
		  from = s->output_offset + src->relent.address;
		  dist = to - from;

		  if (-32766 <= dist && dist <= 32766)
		    continue;

		  DPRINT(10, ("%s %d, ", src->symbol->name, dist));

		  // check last generated jumps
		  if (rel_jumps)
		    {
		      unsigned i = 0;
		      for (; i < rel_jumps_count; ++i)
			{
			  if (rel_jumps[i].symbol == src->symbol
			      && rel_jumps[i].addend == addend)
			    {
			      to = rel_jumps[i].offset;
			      dist = to - from;
			      break;
			    }
			}
		      // use an existing jump entry
		      if (-32766 <= dist && dist <= 32766)
			{
			  DPRINT(10, ("reuse %d, ", dist));
			  continue;
			}
		    }

		  // 2. calculate size for updated rel_jumps
		  unsigned slot = 0;
		  for (; slot < rel_jumps_count; ++slot)
		    {
		      if (rel_jumps[slot].offset - from < -32766)
			break;
		    }
		  if (slot == rel_jumps_max)
		    {
		      rel_jumps_max += 16;
		      rel_jumps = (struct rel_chain*) realloc (rel_jumps, sizeof(struct rel_chain) * rel_jumps_max);
		    }
		  rel_jumps[slot].symbol = src->symbol;
		  rel_jumps[slot].addend = addend;
		  rel_jumps[slot].offset = s->rawsize + s->output_offset;
		  if (slot == rel_jumps_count)
		    ++rel_jumps_count;

		  s->rawsize += 6;
		}
	      free (contents);

	      DPRINT(10, ("\n"));

	      // update sizes and offsets
	      unsigned delta = s->rawsize - cursize;
	      if (delta == 0)
		continue;

	      // move it by that delta
	      datadata_addend += delta;

	      struct bfd_link_order *lo;

	      // 5. also patch data's link statements with bfd_section_reloc_link_order, needed for CTs
	      // can be done multiple times since only the delta to the last state is applied
	      asection *xs = target;
	      for (; xs; xs = xs->next)
		{
		  for (lo = xs->map_head.link_order; lo; lo = lo->next)
		    {
		      if (lo->type == bfd_section_reloc_link_order && lo->u.reloc.p->u.section == target
			  && lo->u.reloc.p->addend >= s->size + s->output_offset)
			lo->u.reloc.p->addend += delta;
		    }
		}

	      s->size = s->rawsize;
	      target->rawsize += delta; // update output section's size
	      lol->size += delta;

	      // 4. update output_offsets
	      for (lo = lol->next; lo; lo = lo->next)
		{
		  if (lo->type == bfd_indirect_link_order)
		    {
		      asection *ss = lo->u.indirect.section;
		      if (ss->output_section == target)
			{
			  ss->output_offset += delta;
			  lo->offset += delta;
			}
		    }
		}
	    }

	  // stop if there was no size increase
	  if (target->rawsize == totalsize)
	    break;
	}

      input_section->output_section->size = target->rawsize;

      // reset count
      rel_jumps_count = 0;

      /* Grow the contents for the jumps.  The caller frees them with
	 free (), so they stay in malloc'd memory.  A buffer the caller
	 passed in (OWNED false) cannot grow: only ld's final link inserts
	 long jumps, with a buffer of its own.  On an error, the buffer in
	 *DATAP is still the caller's to free.  */
      if (input_section->compressed_size < input_section->rawsize)
	{
	  bfd_byte *grown;

	  if (!owned)
	    {
	      bfd_set_error (bfd_error_bad_value);
	      return false;
	    }
	  grown = bfd_realloc (data, input_section->rawsize);
	  if (grown == NULL)
	    return false;
	  *datap = data = grown;
	}

      /**
       * Now all sections have its final offset and size plus the old size in compressed_size.
       */
      if (datadata_addend)
	{
	  // patch all datadata_reloc refs
	  unsigned ri = 0;
	  for (; ri < r_datadata_count; ++ri)
	    {
	      amiga_reloc_type *rsrc = r_datadata[ri];
	      asymbol *sym = rsrc->symbol;
	      sym->value += (datadata_addend + 3) & ~3;
	      struct bfd_link_hash_entry *blh = (struct bfd_link_hash_entry*) sym->udata.p;
	      blh->u.def.value += (datadata_addend + 3) & ~3;
	    }

	  // patch __etext
	  unsigned oi = 0;
	  for (; oi < abfd->symcount; ++oi)
	    {
	      asymbol *sym = abfd->outsymbols[oi];
	      if (0 == strcmp ("__etext", sym->name) || 0 == strcmp ("___datadata_relocs", sym->name))
		sym->value += datadata_addend;
	    }
	}
    }

  /**
   * Create the jump tables.
   */
  if (input_section->owner->xvec->flavour == bfd_target_amiga_flavour && input_section->reloc_count > 0)
    {
      amiga_reloc_type *src;
      amiga_sync_reloc_symbols (input_section, symbols);
      for (src = (amiga_reloc_type*) input_section->relocation; src; src = src->next)
	{
	  signed from;
	  signed to;
	  signed dist;
	  if (src->relent.howto->type != H_PC16 || src->symbol->section->output_section != target
	      || !amiga_word_branch_p (input_bfd, data, src->relent.address))
	    continue;

	  /* The target's offset from the symbol, as in the sizing pass.  */
	  signed addend = bfd_get_signed_16 (input_bfd, data + src->relent.address);

	  // check if relative jump is in 16 bit range
	  to = src->symbol->section->output_offset + src->symbol->value + addend;
	  from = input_section->output_offset + src->relent.address;
	  dist = to - from;

	  if (-32766 <= dist && dist <= 32766)
	    continue;

	  // check last generated jumps
	  if (rel_jumps)
	    {
	      unsigned i = 0;
	      for (; i < rel_jumps_count; ++i)
		{
		  if (rel_jumps[i].symbol == src->symbol
		      && rel_jumps[i].addend == addend)
		    {
		      to = rel_jumps[i].offset;
		      dist = to - from;
		      break;
		    }
		}
	      // use an existing jump entry
	      if (-32766 <= dist && dist <= 32766)
		{
		  // 3.
		  signed relpos = src->relent.address;
		  signed noffset = rel_jumps[i].offset - input_section->output_offset - relpos;
		  data[relpos] = noffset >> 8;
		  data[relpos + 1] = noffset;

		  src->relent.address = 0x80000000;

		  DPRINT(10, ("reuse %s %d\n", src->symbol->name, dist));

		  continue;
		}
	    }

	  /* The jump goes at the end of the section, which can be out of
	     range too when the section is larger than 32K.  The target is
	     named with its offset from the symbol, which for a label is
	     often its section's.  */
	  signed endpos = input_section->compressed_size;
	  signed relpos = src->relent.address;
	  signed offset = endpos - relpos;
	  char plus[16] = "";
	  if (addend != 0)
	    sprintf (plus, "%c%#x", addend < 0 ? '-' : '+',
		     (unsigned) (addend < 0 ? -addend : addend));
	  if (offset > 32767)
	    info->callbacks->einfo
	      (_("%X%P: %pB(%pA+%#x): branch to `%s%s' cannot reach a long jump "
		 "at the end of its section\n"),
	       input_bfd, input_section, relpos, src->symbol->name, plus);
	  else
	    {
	      printf ("INFO: using long jump from %s to %s:%s%s\n",
		      input_section->owner->filename,
		      src->symbol->section->owner->filename, src->symbol->name, plus);
	      fflush (stdout);
	    }

	  // 1. append a long jump
	  input_section->compressed_size += 6;
	  data[endpos] = 0x4e;
	  data[endpos + 1] = 0xf9;
	  /* The absolute reloc below adds the symbol's address to this.  */
	  bfd_put_32 (input_bfd, addend, data + endpos + 2);

	  // update rel_jumps
	  unsigned slot = 0;
	  for (; slot < rel_jumps_count; ++slot)
	    {
	      if (rel_jumps[slot].offset - from < -32766)
		break;
	    }
	  rel_jumps[slot].symbol = src->symbol;
	  rel_jumps[slot].addend = addend;
	  rel_jumps[slot].offset = endpos + input_section->output_offset;
	  if (slot == rel_jumps_count)
	    ++rel_jumps_count;

	  // 2. apply relocation
	  data[relpos] = offset >> 8;
	  data[relpos + 1] = offset;

	  // 3. convert to ABS32 reloc
	  src->relent.howto = &howto_table[0];
	  src->relent.addend = 0;
	  src->relent.address = endpos + 2;
	}
    }

  /*
   * update the associated .stab if .stabstr
   */
  if (input_section->output_offset && 0 == strcmp(input_section->name, ".stabstr"))
    {
      sec_ptr s = input_bfd->sections;
      while (s && s->next != input_section)
	  s = s->next;

      if (s && s->output_section->contents) {
	  unsigned char * start = s->output_section->contents + s->output_offset;
	  unsigned char * end = start + s->rawsize;
	  while (start < end)
	    {
	      // update the name offset
	      unsigned noffset = bfd_getb32(start);
	      if (noffset)
		bfd_putb32(noffset + input_section->output_offset, start);

	      start += 12;
	    }
	}
    }

  return true;
}


/* This one is nearly identical to bfd_generic_get_relocated_section_contents
   in reloc.c */
bfd_byte *
get_relocated_section_contents (
     bfd *abfd,
     struct bfd_link_info *link_info,
     struct bfd_link_order *link_order,
     bfd_byte *data,
     bool relocateable,
     asymbol **symbols)
{
  /* Get enough memory to hold the stuff.  */
  bfd *input_bfd = link_order->u.indirect.section->owner;
  asection *input_section = link_order->u.indirect.section;

  long reloc_size = bfd_get_reloc_upper_bound (input_bfd, input_section);
  arelent **reloc_vector = NULL;
  long reloc_count;
  /* Whether DATA is ours, to grow and to free on an error, or the caller's.  */
  bool owned = data == NULL;
  bfd_reloc_status_type (*reloc_func)(bfd *, arelent *, void *, sec_ptr,
				      bfd *, char **);

  DPRINT(5,("Entering get_rel_sec_cont\n"));

  if (reloc_size < 0)
    goto error_return;

  if (bfd_get_flavour (input_bfd) == bfd_target_amiga_flavour)
    reloc_func = amiga_perform_reloc;
  else if (bfd_get_flavour (input_bfd) == bfd_target_aout_flavour)
    {
      reloc_func = aout_perform_reloc;
      if (!input_section->rawsize)
	input_section->rawsize = input_section->size;
    }
  else if (bfd_get_flavour (input_bfd) == bfd_target_elf_flavour
	   && (bfd_get_arch (input_bfd) == bfd_arch_m68k
	       || bfd_get_arch (input_bfd) == bfd_arch_powerpc))
    {
      reloc_func = elf_perform_reloc;
      if (!input_section->rawsize)
	input_section->rawsize = input_section->size;
    }
  else
    {
      bfd_set_error (bfd_error_bad_value);
      goto error_return;
    }

  reloc_vector = (arelent **) bfd_malloc ((bfd_size_type) reloc_size);
  if (reloc_vector == NULL && reloc_size != 0)
    goto error_return;

  DPRINT(5,("GRSC: GetSecCont()\n"));
  if (owned)
    {
      data = bfd_malloc (input_section->rawsize);
      if (data == NULL)
	goto error_return;
    }

  /* Read in the section.  */
  if (!bfd_get_section_contents (input_bfd,
				 input_section,
				 (void *) data,
				 (bfd_vma) 0,
				 input_section->rawsize))
    goto error_return;

  // hack to patch the version and the name into the library
  if (link_info->type == type_dll && input_bfd->my_archive == NULL)
    {
      static bool gotValues;
      static bool textDone;
      static bool dataDone;
      static char const * libName;
      static int major;
      static int minor;

      if (!gotValues)
	{
          struct bfd_sym_chain *sym;
          for (sym = link_info->gc_sym_list; sym != NULL; sym = sym->next)
            {
              if (0 == strncmp("libName=", sym->name, 8))
        	  libName = sym->name + 8;
              else if (0 == strncmp("libVersionMajor=", sym->name, 16))
        	major = strtoul(sym->name + 16, 0, 10);
              else if (0 == strncmp("libVersionMinor=", sym->name, 16))
        	minor = strtoul(sym->name + 16, 0, 10);
            }
          if (!libName)
            {
              libName = strdup(input_section->output_section->owner->filename);
              char * dot = (char *)strchr(libName, '.');
              if (dot)
        	*dot = 0;
            }
	  gotValues = true;
	}

      if (!textDone && 0 == strcmp(".text", input_section->name))
	{
          unsigned oi = 0;
	  for (; oi < input_bfd->symcount; ++oi)
	    {
	      asymbol *asym = input_bfd->outsymbols[oi];
	      if (0 == strcmp("___libName", asym->name))
		{
		  char * to = (char *)data + asym->value;
		  strncpy(to, libName, 24); // leave room for .library
		  strcat(to, ".library");
		  int l = strlen(to);
		  to += l + 1;
		  time_t t = time(NULL);
		  struct tm * tm = localtime(&t);
		  snprintf(to, 40, "%s %d.%d (%02d.%02d.%d)", libName, major, minor,
			   tm->tm_mday, tm->tm_mon + 1, tm->tm_year + 1900);
		  to += strlen(to) + 1;
		  // insert an ID
		  *to++ = 0x0b;
		  *to++ = 0xeb;
		  *to   = 0xb0;
		}
	      else if (0 == strcmp("___RomTag", asym->name))
		{
		  data[asym->value + 11] = major;
		  int addr = bfd_getb32(data + asym->value + 18);
		  addr += strlen(libName) + 9; // .library\0
		  bfd_putb32(addr, data + asym->value + 18);
		}
            }
          textDone = true;
	}
      if (!dataDone && 0 == strcmp(".data", input_section->name))
	{
          unsigned oi = 0;
	  for (; oi < input_bfd->symcount; ++oi)
	    {
	      asymbol *asym = input_bfd->outsymbols[oi];
	      if (0 == strcmp("___lib", asym->name))
		{
		  // 16, 18
		  data[asym->value + 20] = major >> 8;
		  data[asym->value + 21] = major;
		  data[asym->value + 22] = minor >> 8;
		  data[asym->value + 23] = minor;
		}
            }
	  dataDone = true;
	}
    }

  /* Long jumps are inserted against the final layout. A relocatable link
     keeps the out-of-range pc-relative relocs for the final link instead,
     and ld runs no relaxation pass for it, so the output section's rawsize
     the pass keys on is still zero and it would truncate the section.  */
  if (!relocateable
      && !insert_long_jumps (abfd, link_info, input_bfd, input_section,
			     link_order, &data, owned, symbols))
    goto error_return;

  /* We're not relaxing the section, so just copy the size info.  */
  input_section->size = input_section->rawsize;

  DPRINT(5,("GRSC: CanReloc\n"));
  reloc_count = bfd_canonicalize_reloc (input_bfd,
					input_section,
					reloc_vector,
					symbols);
  if (reloc_count < 0)
    goto error_return;

  if (reloc_count > 0)
    {
      arelent **parent;

      DPRINT(5,("reloc_count=%ld\n",reloc_count));

      for (parent = reloc_vector; *parent != (arelent *) NULL;
	   parent++)
	{
	  char *error_message = (char *) NULL;
	  bfd_reloc_status_type r;

	  DPRINT(5,("Applying a reloc\nparent=%lx, reloc_vector=%lx, "
		    "*parent=%lx\n",parent,reloc_vector,*parent));
	  r=(*reloc_func) (input_bfd,
			   *parent,
			   (void *) data,
			   input_section,
			   relocateable ? abfd : (bfd *) NULL,
			   &error_message);
	  if (relocateable && r == bfd_reloc_ok)
	    {
	      asection *os = input_section->output_section;

	      DPRINT(5,("Keeping reloc\n"));
	      /* A partial link: amiga_perform_reloc only moved the reloc to
		 its output offset, so keep every one for the final link.  */
	      os->orelocation[os->reloc_count] = *parent;
	      os->reloc_count++;
	    }
	  else if (r != bfd_reloc_ok)
	    {
	      switch (r)
		{
		case bfd_reloc_undefined:
		  ((*link_info->callbacks->undefined_symbol)
			(link_info, bfd_asymbol_name (*(*parent)->sym_ptr_ptr),
			 input_bfd, input_section, (*parent)->address,
			 true));
		  break;
		case bfd_reloc_dangerous:
		  BFD_ASSERT (error_message != (char *) NULL);
		  ((*link_info->callbacks->reloc_dangerous)
			(link_info, error_message, input_bfd, input_section,
			 (*parent)->address));
		  break;
		case bfd_reloc_overflow:
		  ((*link_info->callbacks->reloc_overflow)
			(link_info, 0, bfd_asymbol_name (*(*parent)->sym_ptr_ptr),
			 (*parent)->howto->name, (*parent)->addend,
			 input_bfd, input_section, (*parent)->address));
		  break;
		case bfd_reloc_outofrange:
		  /* A pc-relative reference into another hunk.  */
		  link_info->callbacks->einfo
		    (_("%X%P: %pB(%pA): relocation \"%pR\" goes out of range\n"),
		     input_bfd, input_section, *parent);
		  break;
		case bfd_reloc_notsupported:
		  link_info->callbacks->einfo
		    (_("%X%P: %pB(%pA): relocation \"%pR\" is not supported\n"),
		     input_bfd, input_section, *parent);
		  break;
		default:
		  link_info->callbacks->einfo
		    (_("%X%P: %pB(%pA): relocation \"%pR\" returns an "
		       "unrecognized value %x\n"),
		     input_bfd, input_section, *parent, r);
		  break;
		}
	    }
	}
    }
  if (reloc_vector != NULL)
    free (reloc_vector);
  DPRINT(5,("GRSC: Returning ok\n"));
  return data;

error_return:
  DPRINT(5,("GRSC: Error_return\n"));
  if (reloc_vector != NULL)
    free (reloc_vector);
  if (owned)
    free (data);
  return NULL;
}


/* Add a value to a location */
static bfd_reloc_status_type
my_add_to (
     arelent *r,
     void * data,
     int64_t add, int flags)
{
  bfd_reloc_status_type ret=bfd_reloc_ok;
  bfd_byte *p=((bfd_byte *)data)+r->address;
  int val;

  DPRINT(5,("Entering add_value\n"));

  /* A PowerPC branch displacement occupies bits 2..25.  Preserve the
     opcode above it and the AA/LK bits below it.  */
  if (r->howto->type == H_PC26)
    {
      bfd_vma insn = bfd_getb32 (p);
      int64_t disp = insn & 0x03fffffc;

      if (disp & 0x02000000)		/* sign-extend the 26-bit field */
	disp -= 0x04000000;
      disp += add;

      if ((disp & 3) != 0 || disp < -0x02000000 || disp > 0x01fffffc)
	ret = bfd_reloc_overflow;
      else
	bfd_putb32 ((insn & ~(bfd_vma) 0x03fffffc) | (disp & 0x03fffffc), p);

      return ret;
    }

  switch (r->howto->size)
    {
    case 1: /* byte size */
      if ((flags & ADDEND_UNSIGNED) == 0)
	val = ((*p & 0xff) ^ 0x80) - 0x80 + add;
      else
	val = (*p & 0xff) + add;
      /* check for overflow */
      if ((flags & RELOC_SIGNED) != 0) {
	if (val<-0x80 || val>0x7f)
	  ret = bfd_reloc_overflow;
      }
      else {
	if ((val&0xffffff00)!=0 && (val&0xffffff00)!=0xffffff00)
	  ret=bfd_reloc_overflow;
      }
      /* set the value */
      *p = val & 0xff;
      break;

    case 2: /* word size */
      if ((flags & ADDEND_UNSIGNED) == 0)
	val = bfd_getb_signed_16 (p);
      else
	val = bfd_getb16 (p);

      val += add;

      /* check for overflow */
      if ((flags & RELOC_SIGNED) != 0) {
	if (val<-0x8000 || val>0x7fff)
	  ret = bfd_reloc_overflow;
      }
      else {
	if ((val&0xffff0000)!=0 && (val&0xffff0000)!=0xffff0000)
	  ret=bfd_reloc_overflow;
      }
      /* set the value */
      bfd_putb16 (val, p);
      break;

    case 4: /* long word */
      val = bfd_getb_signed_32 (p) + add;
      /* If we are linking a resident program, then we limit the reloc size
	 to about +/- 1 GB.

	 When linking a shared library all variables defined in other
	 libraries are placed in memory >0x80000000, so if the library
	 tries to use one of those variables an error is output.

	 Without this it would be much more difficult to check for
	 incorrect references. */
      if (amiga_resident &&
	  (val & 0xc0000000)!=0 && (val&0xc0000000)!=0xc0000000) /* Overflow */
	{
	  ret=bfd_reloc_overflow;
	}
      bfd_putb32 (val, p);
      break;

    default: /* Error */
      ret=bfd_reloc_notsupported;
      break;
    }/* Of switch */

  DPRINT(5,("Leaving add_value\n"));
  return ret;
}


/* For base-relative linking place .bss symbols in the .data section.  */
static void
amiga_update_target_section (
     sec_ptr target_section)
{
  /* If target->out is .bss, add the value of the .data section to
     sym->value and set new output_section */
  /* If we access a symbol in the .bss section, we have to convert
     this to an access to .data section */
  /* This is done through a change to the output section of
     the symbol.. */
  if (!strcmp(target_section->output_section->name,".bss"))
    {
      /* get value for .data section */
      bfd *ibfd;
      sec_ptr s;

      ibfd=target_section->output_section->owner;
      for (s=ibfd->sections;s!=NULL;s=s->next)
	if (!strcmp(s->name,".data"))
	  {
	    target_section->output_offset+=s->rawsize;
	    target_section->output_section=s;
	  }
    }
}

/* A base-relative reloc is resolved as an offset from the start of the
   data hunk, so its target has to be in that hunk.  Call this after
   amiga_update_target_section() has folded .bss into .data.  Anything
   else, text or a read-only section the script placed in text, would get
   a displacement that is wrong but small enough to fit, and the program
   would read the wrong address with no diagnostic.  */
static bool
amiga_baserel_target_ok (sec_ptr target_section, asymbol *sym,
			 char **error_message)
{
  asection *out = target_section->output_section;

  if (out != NULL && strcmp (out->name, ".data") == 0)
    return true;

  /* The caller prints the message right away, so one static buffer
     is enough; a very long symbol name just gets truncated.  */
  static char msg[512];
  const char *name = bfd_asymbol_name (sym);
  if (strcmp (name, target_section->name) == 0)
    /* gas reduced the reloc to the section symbol.  */
    snprintf (msg, sizeof (msg),
	      _("base-relative reference into section %s, which is not "
		"in the data hunk (read-only object or custom section?)"),
	      target_section->name);
  else
    snprintf (msg, sizeof (msg),
	      _("base-relative reference to `%s' in section %s, which is "
		"not in the data hunk (read-only object or custom section?)"),
	      name, target_section->name);
  *error_message = msg;
  return false;
}

static bool
is_dwarf_reloc (asection *sec)
{
    const char *n = sec->name;
    return (strcmp(n, ".debug_info")    == 0 ||
            strcmp(n, ".debug_abbrev")  == 0 ||
            strcmp(n, ".debug_line")    == 0 ||
            strcmp(n, ".debug_aranges") == 0 ||
            strcmp(n, ".debug_frame")   == 0 ||
            strcmp(n, ".debug_str")     == 0);
}

/* Turn the bra.l or bsr.l whose 32-bit pc-relative displacement R relocates
   into a jmp or jsr to an absolute address, and R into an absolute reloc.
   Return false, with nothing changed, for any other instruction, and for
   data, where the two bytes before a displacement are not an opcode.  */
static bool
amiga_pcrel32_to_abs (arelent *r, sec_ptr sec, bfd_byte *data)
{
  unsigned int opcode;

  /* WarpOS links a 68k HUNK_CODE startup stub with PowerPC ELF.
     An object-wide architecture cannot distinguish the two.  */
  if (bfd_get_flavour (sec->owner) == bfd_target_amiga_flavour
      ? amiga_per_section (sec)->ppc_code
      : bfd_get_arch (sec->owner) != bfd_arch_m68k)
    return false;

  if (r->howto->type != H_PC32 || r->address < 2
      || (sec->flags & SEC_CODE) == 0)
    return false;

  opcode = bfd_get_16 (sec->owner, data + r->address - 2);
  if (opcode == 0x60ff)		/* bra.l */
    opcode = 0x4ef9;		/* jmp */
  else if (opcode == 0x61ff)	/* bsr.l */
    opcode = 0x4eb9;		/* jsr */
  else
    return false;

  bfd_put_16 (sec->owner, opcode, data + r->address - 2);
  r->howto = &howto_table[0];
  return true;
}

/* Perform an Amiga relocation */
static bfd_reloc_status_type
amiga_perform_reloc (
     bfd *abfd ATTRIBUTE_UNUSED,
     arelent *r,
     void * data,
     sec_ptr sec,
     bfd *obfd,
     char **error_message)
{
  asymbol *sym; /* Reloc is relative to sym */
  sec_ptr target_section; /* reloc is relative to this section */
  bfd_reloc_status_type ret;
  bool copy;
  int flags;
  bool hard_reloc;
  bool ppc_rel32;

  /* Everything below reads amiga private data from the output bfd, so a
     hunk object cannot go into an output of another format, as with
     ld --oformat=elf32-m68k.  */
  if (bfd_get_flavour (sec->output_section->owner) != bfd_target_amiga_flavour)
    {
      *error_message = (char *) _("amigaos object linked into an output "
				  "of a different format");
      return bfd_reloc_dangerous;
    }
  hard_reloc = AMIGA_DATA(sec->output_section->owner)->vma_reloc;

  /* For DWARF sections we always want fully linked, absolute-style
     addresses relative to the final layout, not runtime relocation
     tables. */
  if (amiga_is_dwarf_section_name (sec->name))
    hard_reloc = true;

  DPRINT(5,("Entering APR\nflavour is %d (amiga_flavour=%d, aout_flavour=%d)\n",
	    bfd_get_flavour (sec->owner), bfd_target_amiga_flavour,
	    bfd_target_aout_flavour));

  /* If obfd==NULL: Apply the reloc, if possible. */
  /* Else: Modify it and return */

  if (obfd!=NULL) /* Only modify the reloc */
    {
      r->address+=sec->output_offset;
      sec->output_section->flags|=SEC_RELOC;
      DPRINT(5,("Leaving amiga_perf_reloc, modified\n"));
      return bfd_reloc_ok;
    }

  ppc_rel32 = (r->howto->type == H_PC32
	       && bfd_get_flavour (sec->owner) == bfd_target_elf_flavour
	       && bfd_get_arch (sec->owner) == bfd_arch_powerpc);

  /* Try to apply the reloc */

  sym=*(r->sym_ptr_ptr);

  target_section = sym->section;
  if (target_section->kept_section)
    {
      /* The FDE of a discarded one-only copy describes that copy's code,
	 not the kept one's, which may differ: the same inline function at
	 -O0 in one object and at -O2 in another.  Its pc_begin becomes 0,
	 which the unwinder skips, as an ELF linker drops the FDE.  */
      if (r->howto->type == H_ABS32 && strcmp (sec->name, ".eh_frame") == 0)
	{
	  bfd_put_32 (abfd, 0, (bfd_byte *) data + r->address);
	  return bfd_reloc_ok;
	}
      /* Any other reference goes to the kept copy.  A section symbol is
	 redirected for this reloc alone: the FDEs refer to it too.  */
      if (sym->flags & BSF_SECTION_SYM)
	r->sym_ptr_ptr = &target_section->kept_section->symbol;
      else
	sym->section = target_section->kept_section;
      sym = *r->sym_ptr_ptr;
      target_section = sym->section;
    }

  if (bfd_is_und_section(target_section))
    {
      if ((sym->flags & BSF_WEAK) == 0) /* Error */
	{
	  DPRINT(10,("amiga_perf_reloc: target_sec==UND\n"));
	  return bfd_reloc_undefined;
	}

      /* An undefined weak symbol is the absolute address 0, which no
	 offset from the base register can stand for, nor one from the pc
	 of code that is loaded at an address unknown at link time.  A
	 bra.l or bsr.l has an absolute form to use instead.  */
      if (r->howto->type == H_SD8 || r->howto->type == H_SD16
	  || r->howto->type == H_SD32)
	{
	  static char msg[512];
	  snprintf (msg, sizeof (msg),
		    _("base-relative reference to the undefined weak "
		      "symbol `%s', whose address 0 has no offset from the "
		      "base register (compile the reference without "
		      "-fbaserel?)"), bfd_asymbol_name (sym));
	  *error_message = msg;
	  return bfd_reloc_dangerous;
	}
      if (r->howto->pc_relative && r->howto->type != H_PC26
	  && !ppc_rel32 && !amiga_pcrel32_to_abs (r, sec, data))
	{
	  static char msg[512];
	  snprintf (msg, sizeof (msg),
		    _("pc-relative reference to the undefined weak "
		      "symbol `%s'"), bfd_asymbol_name (sym));
	  *error_message = msg;
	  return bfd_reloc_dangerous;
	}
      target_section = bfd_abs_section_ptr;
    }

  /* A symbol still defined in an LTO plugin placeholder after the
     compiled objects were added: the plugin reported it as IR-only
     (nothing outside the IR referenced it at that point) and gcc made it
     local, but a non-LTO object pulled in later, typically a library
     member satisfying a call the compiler synthesized, references it.
     The placeholder section is empty and lands at offset 0 of the text
     hunk, so emitting the reloc would silently point the reference at
     the first instruction of the program.  */
  if (target_section->owner != NULL
      && (target_section->owner->flags & BFD_PLUGIN) != 0)
    {
      /* The caller prints the message right away, so one static buffer
	 is enough; a very long symbol name just gets truncated.  */
      static char msg[512];
      const char *name = bfd_asymbol_name (sym);
      snprintf (msg, sizeof (msg),
		_("`%s' is defined in LTO IR but was made local by the "
		  "compiler, and a non-LTO object references it "
		  "(try -Wl,-u,%s)"), name, name);
      *error_message = msg;
      return bfd_reloc_dangerous;
    }

  relocation=0; flags=RELOC_SIGNED; copy=false; ret=bfd_reloc_ok;

  DPRINT(5,("%s: size=%u\n",r->howto->name,bfd_get_reloc_size(r->howto)));
  switch (r->howto->type)
    {
    case H_ABS8:
      /* LoadSeg has no 8-bit relocation, so the address of a hunk can't
	 be used.  */
      if (bfd_is_abs_section (target_section))
	relocation = sym->value;
      else
	ret = bfd_reloc_notsupported;
      break;

    case H_ABS16:
    case H_ABS32:
AbsReloc:
	/* DWARF: section-relative relocations */
	  if (is_dwarf_reloc(target_section))
		{
			relocation = sym->value + r->addend + target_section->output_offset;
		}
	  else if (hard_reloc)
	relocation= sym->value + target_section->output_offset + target_section->output_section->vma;
      else if (bfd_is_abs_section(target_section)) /* Ref to absolute hunk */
	relocation=sym->value;
      else if (bfd_is_com_section(target_section)) /* ref to common */
	{
	  relocation=0;
	  copy=true;
	}
      else
	{
	  if (0 == strcmp(sec->name, ".stab")
	      || 0 == strcmp(sec->name, ".stabstr")
	      || amiga_is_dwarf_section_name (sec->name))
	    {
	      relocation=sym->value + target_section->output_offset;
	    }
	  else
	    {
	    if (amiga_base_relative)
	      amiga_update_target_section (target_section);
	    relocation=0;
	    copy=true;
  	  }
	}
      break;

    case H_PC26:
      {
	/* Only the complete branch displacement needs to fit.  A RELA
	   addend on its own can be unaligned or outside the field.  */
	int64_t disp = (int32_t) r->addend;
	if (bfd_is_abs_section (target_section))
	  {
	    /* LoadSeg can put the code anywhere.  Use AA for absolute
	       destinations, including a missing weak definition.  */
	    bfd_byte *p = (bfd_byte *) data + r->address;
	    bfd_putb32 (bfd_getb32 (p) | 2, p);
	    disp += (int32_t) sym->value;
	  }
	else
	  {
	    if (bfd_is_com_section (target_section))
	      return bfd_reloc_undefined;
	    if (!hard_reloc
		&& sec->output_section != target_section->output_section)
	      return bfd_reloc_outofrange;
	    disp += sym->value;
	    disp += target_section->output_offset;
	    disp -= sec->output_offset;
	    disp -= r->address;
	    if (hard_reloc)
	      {
		disp += target_section->output_section->vma;
		disp -= sec->output_section->vma;
	      }
	  }
	return my_add_to (r, data, disp, flags);
      }

    case H_PC16:
      if (r->address == 0x80000000)
	return bfd_reloc_ok;
      /* fall through */
    case H_PC8: /* pcrel */
    case H_PC32:
      if (bfd_is_abs_section (target_section))
	{
	  relocation = sym->value;
	  if (ppc_rel32)
	    {
	      /* R_PPC_REL32 is S + A - P.  There is no loader fixup
		 to subtract a hunk's unknown load address.  */
	      if (!hard_reloc)
		{
		  *error_message = (char *) _("R_PPC_REL32 against an absolute "
					      "symbol requires a fixed address");
		  return bfd_reloc_dangerous;
		}
	      relocation -= (sec->output_section->vma
			     + sec->output_offset + r->address);
	    }
	}
      else if (bfd_is_com_section(target_section)) /* Error.. */
	{
	  ret=bfd_reloc_undefined;
	}
      else if (sec->output_section!=target_section->output_section) /* Error */
	{
	  if (amiga_pcrel32_to_abs (r, sec, data))
	    goto AbsReloc;

	  /* LoadSeg subtracts the address of the patched longword.
	     Leave the target offset to the hunk writer, just as for
	     ABS32.  Load-file RELRELOC32 uses 16-bit patch offsets.  */
	  if (amiga_pcrel32_reloc && r->howto->type == H_PC32 && !hard_reloc
	      && sec->output_offset <= 0xffff
	      && r->address <= 0xffff - sec->output_offset)
	    {
	      if (amiga_base_relative)
		amiga_update_target_section (target_section);
	      copy = true;
	      break;
	    }

	  DPRINT(5,("pc relative, but out-of-range\n"));
	  ret=bfd_reloc_outofrange;
	}
      else /* Same section */
	{
	  DPRINT(5,("PC relative\n"));

	  /* my_add_to() below adds this displacement to the field, which
	     gas filled with the target's offset within its section plus
	     any addend, for strong and weak targets alike.  */
	  relocation = sym->value + target_section->output_offset
	    - sec->output_offset - r->address;
	}
      break;

    case H_SD8: /* baserel */
    case H_SD16:
    case H_SD32:
      /* Relocs are always relative to the symbol ___a4_init */
      /* Relocs to .bss section are converted to a reloc to .data section,
	 since .bss section contains only COMMON sections...... and should
	 be following .data section.. */
      if (bfd_is_abs_section(target_section))
	relocation=sym->value;
      else if (!AMIGA_DATA(target_section->output_section->owner)->baserel)
	{
	  bfd_msg ("Base symbol for base relative reloc not defined: "
		   "section %s, reloc to symbol %s",sec->name,sym->name);
	  ret=bfd_reloc_notsupported;
	}
      else
	{
	  amiga_update_target_section (target_section);
	  if (!amiga_baserel_target_ok (target_section, sym, error_message))
	    return bfd_reloc_dangerous;
	  relocation = sym->value + target_section->output_offset + r->addend;

	  DPRINT(20,("symbol=%s (0x%lx)\nsection %s (0x%lx; %s; output=0x%lx)"
		     "\nrelocation @0x%lx\n", sym->name, sym->value,
		     target_section->name, target_section,
		     target_section->owner->filename, target_section->output_offset,
		     r->address));

	  relocation -= (AMIGA_DATA(target_section->output_section->owner))->a4init;
	}
      break;

    default:
      bfd_msg ("Error: unsupported reloc: %s(%d)",r->howto->name,r->howto->size);
      ret=bfd_reloc_notsupported;
      break;
    }/* Of switch */

  /* Add in relocation */
  if (relocation!=0)
    ret = my_add_to (r, data, relocation, flags);

  if (copy) /* Copy reloc to output section */
    {
      DPRINT(5,("Copying reloc\n"));
      target_section=sec->output_section;
      r->address+=sec->output_offset;
      target_section->orelocation[target_section->reloc_count++]=r;
      target_section->flags|=SEC_RELOC;
    }
  DPRINT(5,("Leaving amiga_perf_reloc with %d (OK=%d)\n",ret,bfd_reloc_ok));
  return ret;
}

/* Perform an a.out relocation */
static bfd_reloc_status_type
aout_perform_reloc (
     bfd *abfd,
     arelent *r,
     void * data,
     sec_ptr sec,
     bfd *obfd,
     char **error_message ATTRIBUTE_UNUSED)
{
  asymbol *sym; /* Reloc is relative to sym */
  sec_ptr target_section; /* reloc is relative to this section */
  bfd_reloc_status_type ret;
  bool copy;
  int flags;

  DPRINT(5,("Entering aout_perf_reloc\n"));

  /* If obfd==NULL: Apply the reloc, if possible. */
  /* Else: Modify it and return */

  if (obfd!=NULL) /* Only modify the reloc */
    {
      r->address+=sec->output_offset;
      DPRINT(5,("Leaving aout_perf_reloc, modified\n"));
      return bfd_reloc_ok;
    }

  /* Try to apply the reloc */

  sym=*(r->sym_ptr_ptr);
  target_section=sym->section;

  if (bfd_is_und_section(target_section)) /* Error */
    {
      if ((sym->flags & BSF_WEAK) == 0)
        {
	  DPRINT(10,("aout_perf_reloc: target_sec==UND\n"));
	  return bfd_reloc_undefined;
	}
      target_section=bfd_abs_section_ptr;
    }

  relocation=0; flags=RELOC_SIGNED; copy=false; ret=bfd_reloc_ok;

  DPRINT(10,("RELOC: %s: size=%u\n",r->howto->name,bfd_get_reloc_size(r->howto)));
  switch (r->howto->type)
    {
    case H_ABS8: /* 8/16 bit reloc, pc relative or absolute */
    case H_ABS16:
      if (bfd_is_abs_section(target_section)) /* Ref to absolute hunk */
	relocation=sym->value;
      else if (bfd_is_com_section(target_section)) /* Error.. */
	{
	  bfd_msg ("pc relative relocation to common symbol \"%s\" in "
		   "section %s",sym->name,sec->name);
	  DPRINT(10,("Ref to common symbol...aout_perf_reloc\n"));
	  ret=bfd_reloc_undefined;
	}
      else if (sec->output_section!=target_section->output_section)
	{
	  // SBF: the if statement has been fixed, but the linker does no longer work.
	  // if ((target_section->output_section->flags&SEC_DATA)!=0)
	  // I replaced it with the old (obvious bogus) statement
	  // TODO: a better fix?
	  //if (target_section->output_section->flags & (SEC_DATA != 0))
	  if (amiga_base_relative)
	    goto baserel; /* Dirty, but no code duplication.. */
	  bfd_msg ("pc relative relocation out-of-range in section %s. "
		   "Relocation was to symbol %s",sec->name,sym->name);
	  DPRINT(10,("Section %s, target %s: Reloc out-of-range...not same "
		     "section, aout_perf\nsec->out=%s, target->out=%s, "
		     "offset=%lx\n",sec->name,target_section->name,
		     sec->output_section->name,
		     target_section->output_section->name,r->address));
	  ret=bfd_reloc_outofrange;
	}
      else
	{
	  /* Same section, this is a pc relative hunk... */
	  DPRINT(5,("Reloc to same section...\n"));
	  relocation=-(long)(r->address+sec->output_offset);
	}
      break;

    case H_ABS32: /* 32 bit reloc, pc relative or absolute */
      if (bfd_is_abs_section(target_section)) /* Ref to absolute hunk */
	relocation=sym->value;
      else if (bfd_is_com_section(target_section)) /* ref to common */
	{
	  relocation=0;
	  copy=true;
	}
      else
	{
	  if (amiga_base_relative)
	    amiga_update_target_section (target_section);
	  relocation=0;
	  copy=true;
	}
      DPRINT(10,("target->out=%s(%lx), sec->out=%s(%lx), symbol=%s\n",
		 target_section->output_section->name,
		 target_section->output_section,
		 sec->output_section->name,
		 sec->output_section,
		 sym->name));
      break;

     case H_PC16:
      if (r->address == 0x80000000)
	return bfd_reloc_ok;
      // fall through
    case H_PC8: /* pcrel */
    case H_PC32:
      if (bfd_is_abs_section(target_section)) /* Ref to absolute hunk */
	relocation=sym->value;
      else if (sec->output_section!=target_section->output_section) /* Error */
	{
	  DPRINT(5,("pc relative, but out-of-range\n"));
	  ret=bfd_reloc_outofrange;
	}
      else /* Same section */
	{
	  relocation = sym->value + target_section->output_offset
	    - sec->output_offset;
	}
      break;

    case H_SD16: /* baserel */
    case H_SD32:
    baserel:
      /* We use the symbol ___a4_init as base */
      if (bfd_is_abs_section(target_section))
	relocation=sym->value;
      else if (bfd_is_com_section(target_section)) /* Error.. */
	{
	  bfd_msg ("baserelative relocation to common \"%s\"",sym->name);
	  DPRINT(10,("Ref to common symbol...aout_perf_reloc\n"));
	  ret=bfd_reloc_undefined;
	}
      else if (!AMIGA_DATA(target_section->output_section->owner)->baserel)
	{
	  bfd_msg ("Base symbol for base relative reloc not defined: "
		   "section %s, reloc to symbol %s",sec->name,sym->name);
	  ret=bfd_reloc_notsupported;
	}
      else /* Target section and sec need not be the same.. */
	{
	  amiga_update_target_section (target_section);
	  if (!amiga_baserel_target_ok (target_section, sym, error_message))
	    return bfd_reloc_dangerous;
	  relocation = sym->value + target_section->output_offset;
	  /* if the symbol is in .bss, subtract the offset that gas has put
	     into the opcode */
	  if (target_section->index == 2 && !(sym->flags & BSF_GLOBAL))
	    relocation -= adata(abfd).datasec->rawsize;
	  DPRINT(20,("symbol=%s (0x%lx)\nsection %s (0x%lx; %s; output=0x%lx)"
		     "\nrelocation @0x%lx\n", sym->name, sym->value,
		     target_section->name, target_section,
		     target_section->owner->filename, target_section->output_offset,
		     r->address));

	  relocation -= (AMIGA_DATA(target_section->output_section->owner))->a4init;
	}
      DPRINT(10,("target->out=%s(%lx), sec->out=%s(%lx), symbol=%s\n",
		 target_section->output_section->name,
		 target_section->output_section,
		 sec->output_section->name,
		 sec->output_section,
		 sym->name));
      break;

    default:
      bfd_msg ("Error: unsupported reloc: %s(%d)",r->howto->name,r->howto->size);
      ret=bfd_reloc_notsupported;
      break;
    }/* Of switch */

  /* Add in relocation */
  if (relocation!=0)
    ret = my_add_to (r, data, relocation, flags);

  if (copy) /* Copy reloc to output section */
    {
      DPRINT(5,("Copying reloc\n"));
      target_section=sec->output_section;
      r->address+=sec->output_offset;
      target_section->orelocation[target_section->reloc_count++]=r;
    }
  DPRINT(5,("Leaving aout_perf_reloc with %d (OK=%d)\n",ret,bfd_reloc_ok));
  return ret;
}

struct generic_write_global_symbol_info
{
  struct bfd_link_info *info;
  bfd *output_bfd;
  size_t *psymalloc;
  bool failed;
};

/* Perform an m68k or PowerPC ELF relocation in a hunk link: turn it into the amiga
   reloc of the same size and kind, and let amiga_perform_reloc apply it or
   keep it for the loader.  ELF relocs carry their addend in the reloc
   (RELA), amiga ones in the section data, so fold the addend into the
   data first, except for final PowerPC branches whose range check must
   include the symbol and place.  */
static bfd_reloc_status_type
elf_perform_reloc (
     bfd *abfd,
     arelent *r,
     void *data,
     sec_ptr sec,
     bfd *obfd,
     char **error_message)
{
  static char msg[256];
  bfd_reloc_status_type ret;
  int index;

  if (bfd_get_arch (sec->owner) == bfd_arch_powerpc)
    {
      /* A duplicate COMDAT has no code to describe.  Its .eh_frame
	 and .stab relocations must stay zero, including any RELA addend.  */
      if (obfd == NULL && discarded_section ((*r->sym_ptr_ptr)->section)
	  && (strcmp (sec->name, ".eh_frame") == 0
	      || strncmp (sec->name, ".stab", 5) == 0))
	return bfd_reloc_ok;

      switch (r->howto->type)
	{
	case R_PPC_NONE:
	  return bfd_reloc_ok;
	case R_PPC_ADDR32:
	  index = R_ABS32;
	  break;
	case R_PPC_REL32:
	  index = R_PC32;
	  break;
	case R_PPC_PLTREL24:
	  /* The addend selects a GOT entry in ELF.  A static hunk
	     link branches directly to the destination.  */
	  r->addend = 0;
	  /* Fall through.  */
	case R_PPC_REL24:
	case R_PPC_LOCAL24PC:
	  index = R_PC26;
	  break;
	default:
	  return bfd_reloc_notsupported;
	}
    }
  else
    switch (r->howto->type)
      {
      case R_68K_NONE:
	return bfd_reloc_ok;
      case R_68K_32:
	index = R_ABS32;
	break;
      case R_68K_16:
	index = R_ABS16;
	break;
      case R_68K_8:
	index = R_ABS8;
	break;
      case R_68K_PC32:
	index = R_PC32;
	break;
      case R_68K_PC16:
	index = R_PC16;
	break;
      case R_68K_PC8:
	index = R_PC8;
	break;
      default:
	/* GOT and PLT relocs would need the linker to build a GOT in a data
	   hunk, and a4-relative small data has no standard ELF reloc; code
	   for a hunk target should not need either.  */
	snprintf (msg, sizeof (msg),
		_("ELF reloc %s cannot be represented in an amiga hunk"),
		r->howto->name);
	*error_message = msg;
	return bfd_reloc_dangerous;
      }

  r->howto = &howto_table[index];
  if (r->addend != 0 && (index != R_PC26 || obfd != NULL))
    {
      ret = my_add_to (r, data, r->addend, 0);
      if (ret != bfd_reloc_ok)
	return ret;
      r->addend = 0;
    }

  return amiga_perform_reloc (abfd, r, data, sec, obfd, error_message);
}

extern bool _bfd_generic_link_write_global_symbol(struct generic_link_hash_entry *, void *);
extern bool _bfd_generic_link_output_symbols(bfd *, bfd *, struct bfd_link_info *, size_t *);

/* A weak reference and a strong one to the same symbol, from two inputs,
   make it a strong undefined symbol, but all their relocs go through one
   asymbol, the first seen, and _bfd_generic_link_output_symbols leaves its
   flags alone.  If that was the weak one, drop BSF_WEAK: the perform_reloc
   functions would link the undefined symbol as 0 and say nothing, and
   ld -r would write the strong reference out as a weak one.  */
static void
amiga_strengthen_undefined (bfd *abfd, bfd *input, struct bfd_link_info *info)
{
  asymbol **sym_ptr = _bfd_generic_link_get_symbols (input);
  asymbol **sym_end = sym_ptr + _bfd_generic_link_get_symcount (input);

  for (; sym_ptr < sym_end; sym_ptr++)
    {
      asymbol *sym = *sym_ptr;
      struct bfd_link_hash_entry *h;

      if ((sym->flags & BSF_WEAK) == 0
	  || !bfd_is_und_section (bfd_asymbol_section (sym)))
	continue;
      h = bfd_wrapped_link_hash_lookup (abfd, info, bfd_asymbol_name (sym),
					false, false, true);
      if (h != NULL && h->type == bfd_link_hash_undefined)
	sym->flags &= ~BSF_WEAK;
    }
}

/* A hunk file records no addresses: the reader (amiga_object_p) puts the
   hunks of an executable one after the other from 0, each as large as the
   hunk the writer makes, rounded up to a long.  ld's layout differs where
   the long jumps grow .text, where a -resident program's table of
   data-to-data relocs goes at the end of the text hunk, where a section
   from an ELF object asks for more than 4-byte alignment, and where a
   script gives a first hunk other than .text another address (a nonzero
   .text is an absolute link, which keeps its addresses).  Give the loaded
   sections the reader's addresses, so that the debug information,
   relocated after this, matches what a debugger reads back.  In a
   base-relative program, .bss is the end of the data hunk, as
   amiga_update_target_section has it, wherever the script lists it.  */
static void
amiga_place_hunks (bfd *abfd)
{
  asection *o, *data, *bss;
  bfd_vma vma = 0;
  bfd_size_type size;

  for (o = abfd->sections; o != NULL; o = o->next)
    if (amiga_loadfile_hunk_size (abfd, o, &size))
      {
	o->vma = o->lma = vma;
	vma += (size + 3) & ~(bfd_size_type) 3;
      }

  data = bfd_get_section_by_name (abfd, ".data");
  bss = bfd_get_section_by_name (abfd, ".bss");
  if (amiga_base_relative && data != NULL && bss != NULL)
    bss->vma = bss->lma = data->vma + (data->rawsize != 0
				       ? data->rawsize : data->size);
}

/* Copy and relocate the input sections of output section O.  */
static bool
amiga_link_section (bfd *abfd, struct bfd_link_info *info, asection *o)
{
  struct bfd_link_order *p;

  for (p = o->map_head.link_order; p != NULL; p = p->next)
    switch (p->type)
      {
      case bfd_section_reloc_link_order:
      case bfd_symbol_reloc_link_order:
	if (!amiga_reloc_link_order (abfd, info, o, p))
	  return false;
	break;
      case bfd_indirect_link_order:
	if (!default_indirect_link_order (abfd, info, o, p, false))
	  return false;
	break;
      default:
	if (!_bfd_default_link_order (abfd, info, o, p))
	  return false;
	break;
      }
  return true;
}

/* The final link routine, used both by Amiga and a.out backend */
/* This is nearly a copy of linker.c/_bfd_generic_final_link */
bool
amiga_final_link (
     bfd *abfd,
     struct bfd_link_info *info)
{
  bfd *sub;
  asection *o;
  struct bfd_link_order *p;
  size_t outsymalloc;
  struct generic_write_global_symbol_info wginfo;
  bool load_file;
  
  struct bfd_link_hash_entry *h2 =
    bfd_link_hash_lookup (info->hash, "___a4_init2", false, false, true);

  /* insert an empty data section if bss exists. */
  if (amiga_base_relative)
    {
      asection *ds = NULL;
      asection *bs = NULL;
      asection *s;

      for (s = abfd->sections; s != NULL; s = s->next)
        {
          if (!strcmp (s->name, ".data"))
            ds = s;
          if (!strcmp (s->name, ".bss"))
            bs = s;
        }

      if (bs && !ds)
        {
          asection *section = bs->output_section;
          section->name = ".data";
          section->flags |= (SEC_ALLOC | SEC_LOAD | SEC_DATA
                             | SEC_HAS_CONTENTS | SEC_IN_MEMORY);

          section->contents = bfd_alloc (abfd, 8);
          if (!section->contents)
            return false;
          memset (section->contents, 0, 8);
          amiga_per_section (section)->disk_size = 0;
        }
    }

  if (amiga_base_relative && h2 && h2->type == bfd_link_hash_defined)
    AMIGA_DATA (abfd)->a4init = h2->u.def.value;
  else
    AMIGA_DATA (abfd)->a4init = 0x7ffe;

  AMIGA_DATA (abfd)->baserel = amiga_base_relative;

  DPRINT (5, ("Entering final_link\n"));

  if (bfd_get_flavour (abfd) == bfd_target_aout_flavour)
    return aout_amiga_final_link (abfd, info);

  abfd->outsymbols = (asymbol **) NULL;
  abfd->symcount = 0;
  outsymalloc = 0;

  /* Mark all sections which will be included in the output file.  */
  for (o = abfd->sections; o != NULL; o = o->next)
    for (p = o->map_head.link_order; p != NULL; p = p->next)
      if (p->type == bfd_indirect_link_order)
        p->u.indirect.section->linker_mark = true;

  /* Build the output symbol table.  */
  for (sub = info->input_bfds; sub != (bfd *) NULL; sub = sub->link.next)
    if (! _bfd_generic_link_output_symbols (abfd, sub, info, &outsymalloc))
      return false;

  for (sub = info->input_bfds; sub != (bfd *) NULL; sub = sub->link.next)
    amiga_strengthen_undefined (abfd, sub, info);

  DPRINT(10,("Did build output symbol table\n"));

  /* Accumulate the global symbols.  */
  wginfo.info = info;
  wginfo.output_bfd = abfd;
  wginfo.psymalloc = &outsymalloc;
  _bfd_generic_link_hash_traverse (_bfd_generic_hash_table (info),
				   _bfd_generic_link_write_global_symbol,
				   (void *) &wginfo);

  DPRINT(10,("Accumulated global symbols\n"));

  DPRINT(10,("Output bfd is %s(%lx)\n",abfd->filename,abfd));

  /* Allocate space for the output relocs for each section.  */
  for (o = abfd->sections; o != (asection *) NULL; o = o->next)
    {
      DPRINT (10, ("Section in output bfd is %s (%lx)\n", o->name, o));

      o->reloc_count = 0;
      for (p = o->map_head.link_order;
           p != (struct bfd_link_order *) NULL;
           p = p->next)
        {
          if (p->type == bfd_section_reloc_link_order
              || p->type == bfd_symbol_reloc_link_order)
            ++o->reloc_count;
          else if (p->type == bfd_indirect_link_order)
            {
              asection *input_section = p->u.indirect.section;
              bfd *input_bfd = input_section->owner;
              long relsize;
              arelent **relocs;
              asymbol **symbols;
              long reloc_count;

              DPRINT (10, ("\tIndirect section from bfd %s, section is %s(%lx)\n",
                           input_bfd->filename, input_section->name,
                           input_section));

              relsize = bfd_get_reloc_upper_bound (input_bfd, input_section);
              if (relsize < 0)
                return false;

              relocs = (arelent **) bfd_malloc ((bfd_size_type) relsize);
              if (!relocs && relsize != 0)
                return false;

              symbols = _bfd_generic_link_get_symbols (input_bfd);
              reloc_count = bfd_canonicalize_reloc (input_bfd,
                                                    input_section,
                                                    relocs,
                                                    symbols);
              free (relocs);
              if (reloc_count < 0)
                return false;

              o->reloc_count += reloc_count;
            }
        }

      if (o->reloc_count > 0)
        {
          bfd_size_type amt = o->reloc_count * sizeof (arelent *);
          o->orelocation = (arelent **) bfd_alloc (abfd, amt);
          if (!o->orelocation)
            return false;
          o->reloc_count = 0;
        }
    }

  DPRINT (10, ("Got all relocs\n"));

  /* The WarpOS emulation records an explicit .text address before final
     link.  Also recognize scripts that move the location counter before
     .text without giving the output section an address of its own.  */
  for (o = abfd->sections; o != NULL; o = o->next)
    {
      /* Padding between the 68k startup stub and aligned PowerPC text
	 does not make a fixed-address image.  Keep loader relocations.  */
      if (o->vma != 0 && strncmp (".text", o->name, 5) == 0
	  && (o->prev == NULL
	      || BFD_ALIGN (o->prev->vma + o->prev->size,
			   (bfd_vma) 1 << o->alignment_power) != o->vma))
	{
	  AMIGA_DATA (abfd)->vma_reloc = true;
	  break;
	}
    }

  /* Set before the relocs are counted for the -resident table.  This
     function also links a.out output, whose tdata is not an amiga_data.  */
  load_file = (bfd_get_flavour (abfd) == bfd_target_amiga_flavour
	       && !bfd_link_relocatable (info));
  if (load_file)
    AMIGA_DATA (abfd)->IsLoadFile = true;

  /* In a load file, link the loaded sections first: then .text has its
     long jumps and .data its relocs, and the hunks can be placed before
     the debug sections are relocated against their addresses.  An
     absolute link (vma_reloc) already used the addresses in its code and
     data.  */
  if (load_file && !AMIGA_DATA (abfd)->vma_reloc)
    {
      for (o = abfd->sections; o != NULL; o = o->next)
	if (!amiga_is_loadfile_debug_section (o)
	    && !amiga_link_section (abfd, info, o))
	  return false;

      amiga_place_hunks (abfd);

      for (o = abfd->sections; o != NULL; o = o->next)
	if (amiga_is_loadfile_debug_section (o)
	    && !amiga_link_section (abfd, info, o))
	  return false;
    }
  else
    for (o = abfd->sections; o != NULL; o = o->next)
      if (!amiga_link_section (abfd, info, o))
	return false;

  DPRINT (10, ("Leaving final_link\n"));
  return true;
}


/* The final link routine, used both by Amiga and a.out backend */
/* This is nearly a copy of linker.c/_bfd_generic_final_link */

/* Handle reloc link order.
   This is nearly a copy of linker.c/_bfd_generic_reloc_link_order */
static bool
amiga_reloc_link_order (
     bfd *abfd,
     struct bfd_link_info *info,
     asection *sec,
     struct bfd_link_order *link_order)
{
  arelent *r;

  DPRINT(5,("Entering amiga_reloc_link_order\n"));

  if (sec->orelocation == (arelent **) NULL)
    {
      DPRINT(10,("aborting, since orelocation==NULL\n"));
      abort ();
    }

  /* We generate a new ***AMIGA*** style reloc */
  r = (arelent *) bfd_zalloc (abfd, (bfd_size_type) sizeof (amiga_reloc_type));
  if (r == (arelent *) NULL)
    {
      DPRINT(5,("Leaving amiga_reloc_link, no mem\n"));
      return false;
    }

  r->address = link_order->offset;
  r->howto = bfd_reloc_type_lookup (abfd, link_order->u.reloc.p->reloc);
  if (r->howto == 0)
    {
      bfd_set_error (bfd_error_bad_value);
      DPRINT(5,("Leaving amiga_reloc_link, bad value\n"));
      return false;
    }

  /* Get the symbol to use for the relocation.  */
  if (link_order->type == bfd_section_reloc_link_order)
    r->sym_ptr_ptr = &link_order->u.reloc.p->u.section->symbol;
  else
    {
      struct generic_link_hash_entry *h;

      h = ((struct generic_link_hash_entry *)
	   bfd_wrapped_link_hash_lookup (abfd, info,
					 link_order->u.reloc.p->u.name,
					 false, false, true));
      if (h == (struct generic_link_hash_entry *) NULL
	  || ! h->written)
	{
	  ((*info->callbacks->unattached_reloc)
		 (info, link_order->u.reloc.p->u.name,
		  (bfd *) NULL, (asection *) NULL, (bfd_vma) 0));
	  bfd_set_error (bfd_error_bad_value);
	  DPRINT(5,("Leaving amiga_reloc_link, bad value in hash lookup\n"));
	  return false;
	}
      r->sym_ptr_ptr = &h->sym;
    }
  DPRINT(5,("Got symbol for relocation\n"));
  /* Store the addend */
  r->addend = link_order->u.reloc.p->addend;

  /* If we are generating relocateable output, just add the reloc */
  /* Try to apply the reloc */
    {
      void * data=(void *)sec->contents;
      bfd_reloc_status_type ret;
      char *em=NULL;

      DPRINT(5,("Apply link_order_reloc\n"));

      /* FIXME: Maybe, we have to get the section contents, before we
	  use them, if they have not been set by now.. */
      BFD_ASSERT (data!=NULL);

      if (bfd_get_flavour(abfd)==bfd_target_amiga_flavour)
	ret=amiga_perform_reloc(abfd,r,data,sec,NULL,&em);
      else
	ret=aout_perform_reloc(abfd,r,data,sec,NULL,&em);

      if (ret!=bfd_reloc_ok)
	{
	  if (bfd_link_relocatable (info))
	    {
	      DPRINT(5,("Adding reloc\n"));
	      sec->orelocation[sec->reloc_count] = r;
	      ++sec->reloc_count;
	      sec->flags|=SEC_RELOC;
	    }
	  else
	    {
	      DPRINT(5,("Leaving amiga_reloc_link, value false\n"));
	      return false;
	    }
	}
    }
  DPRINT(5,("Leaving amiga_reloc_link\n"));
  return true;
}
