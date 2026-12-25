/* tc-m68k.c -- Assemble for the m68k family
   Copyright (C) 1987-2026 Free Software Foundation, Inc.

   This file is part of GAS, the GNU Assembler.

   GAS is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3, or (at your option)
   any later version.

   GAS is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with GAS; see the file COPYING.  If not, write to the Free
   Software Foundation, 51 Franklin Street - Fifth Floor, Boston, MA
   02110-1301, USA.  */

#include "as.h"
#include <limits.h>
#include "safe-ctype.h"
#include "obstack.h"
#include "subsegs.h"
#include "dwarf2dbg.h"
#include "dw2gencfi.h"

#include "opcode/m68k.h"
#include "m68k-parse.h"

#if defined (OBJ_ELF)
#include "elf/m68k.h"

static void m68k_elf_cons (int);
static void m68k_elf_gnu_attribute (int);

#endif

#ifdef TE_AMIGA
extern const bfd_target amiga_vec;
int amiga_mot;
static enum m68k_register amiga_near_reg;
static expressionS amiga_bases[8];
static bool amiga_relax_branches;
static bool amiga_optimize = true;
static bool amiga_fixed_arithmetic (symbolS *, int *);
static void amiga_later_list (bool);
static bool amiga_opt_o, amiga_all_branches;
static bool amiga_opt_zero;
static bool amiga_no_opt;
static bool amiga_no_moveq;
static bool amiga_no_zero_disp, amiga_no_addq, amiga_no_lea_quick;
static bool amiga_vasm_19;
static bool amiga_no_lea;
static bool amiga_no_pc, amiga_no_abs_short;
bool amiga_genam;
bool amiga_devpac, amiga_include_once, amiga_no_reloc;
static bool amiga_no_branch_opt;
static symbolS *amiga_movem_regs;
static symbolS *amiga_movem_bytes;
static bool amiga_vasm_16;
static bool amiga_opt_size;
static bool amiga_opt_clr, amiga_opt_movem, amiga_opt_st;
static bool amiga_kick1_hunks;
bool amiga_spaces;
bool amiga_phx_opt, amiga_native_phx;
static bool amiga_phx_default, amiga_phx_nrqbpsmd;
bool amiga_esc, amiga_auto_align, amiga_org;
bool amiga_org_stream;
static bool amiga_small_code;

struct amiga_assign
{
  const char *name;
  size_t length;
  struct amiga_assign *next;
};

static struct amiga_assign *amiga_assigns;

/* Assigns are case-insensitive.  The most recent mapping wins.  */
const char *
amiga_volume (const char *name, size_t length)
{
  for (struct amiga_assign *a = amiga_assigns; a; a = a->next)
    if (a->length == length && !strncasecmp (name, a->name, length))
      return a->name + length + 1;
  return NULL;
}
bool amiga_opt_speed, amiga_case_macros;
static bool amiga_index_explicit;
static bool amiga_tune_060;
static symbolS *amiga_cpu_symbol;
static bool amiga_explicit_fpu;
static symbolS *amiga_rs_symbol;
static struct amiga_count
{
  expressionS exp;
  const char *file;
  unsigned int line;
  struct amiga_count *next;
} *amiga_counts;
static symbolS *amiga_so_symbol;
static symbolS *amiga_fo_symbol;

/* PhxAss 4.40 evaluates decimal constants in double precision before
   storing its 96-bit extended format.  Use target bits rather than
   host floating point, keeping the explicit integer bit and pad.  */
static void
amiga_extend_double (uint64_t bits, char *dest)
{
  unsigned sign = (bits >> 48) & 0x8000;
  unsigned exponent = (bits >> 52) & 0x7ff;
  uint64_t fraction = bits << 12 >> 1;
  uint64_t integer = UINT64_C (1) << 63;
  if (exponent)
    {
      exponent = exponent == 0x7ff ? 0x7fff : exponent + 16383 - 1023;
      fraction |= integer;
    }
  else if (fraction)
    {
      exponent = 1 + 16383 - 1023;
      while (!(fraction & integer))
	{
	  fraction <<= 1;
	  --exponent;
	}
    }
  bfd_putb16 (sign | exponent, dest);
  bfd_putb16 (0, dest + 2);
  bfd_putb64 (fraction, dest + 4);
}

/* Relaxation appends fixups after earlier passes.  Restore source
   address order, grouping external references by first use so the
   Hunk writer need not swap unrelated records to group them.  */
struct amiga_ref
{
  arelent *reloc;
  bfd_vma first;
  unsigned int ordinal;
};

static hashval_t
amiga_ref_hash (const void *p)
{
  const struct amiga_ref *ref = p;
  return htab_hash_pointer (*ref->reloc->sym_ptr_ptr) ^ ref->reloc->howto->type;
}

static int
amiga_ref_equal (const void *x, const void *y)
{
  const struct amiga_ref *a = x, *b = y;
  return (*a->reloc->sym_ptr_ptr == *b->reloc->sym_ptr_ptr
	  && a->reloc->howto == b->reloc->howto);
}

static int
amiga_ref_order (const void *x, const void *y)
{
  const struct amiga_ref *a = x, *b = y;
  if (a->first != b->first)
    return a->first < b->first ? -1 : 1;
  if (a->reloc->address != b->reloc->address)
    return a->reloc->address < b->reloc->address ? -1 : 1;
  return (a->ordinal > b->ordinal) - (a->ordinal < b->ordinal);
}

static void
amiga_order_relocs (asection *s)
{
  unsigned int n = s->reloc_count;
  if (n < 2)
    return;
  struct amiga_ref *refs = XNEWVEC (struct amiga_ref, n);
  htab_t groups = htab_create (n, amiga_ref_hash, amiga_ref_equal, NULL);
  for (unsigned int i = 0; i < n; ++i)
    {
      refs[i].reloc = s->orelocation[i];
      refs[i].first = refs[i].reloc->address;
      refs[i].ordinal = i;
    }
  qsort (refs, n, sizeof (*refs), amiga_ref_order);
  for (unsigned int i = 0; i < n; ++i)
    if (bfd_is_und_section ((*refs[i].reloc->sym_ptr_ptr)->section)
	|| bfd_is_com_section ((*refs[i].reloc->sym_ptr_ptr)->section))
      {
	void **slot = htab_find_slot (groups, &refs[i], INSERT);
	if (*slot)
	  refs[i].first = ((struct amiga_ref *) *slot)->first;
	else
	  *slot = &refs[i];
      }
  htab_delete (groups);
  qsort (refs, n, sizeof (*refs), amiga_ref_order);
  for (unsigned int i = 0; i < n; ++i)
    s->orelocation[i] = refs[i].reloc;
  free (refs);
}

static bool
amiga_unused_section (asection *candidate)
{
  if (candidate->size || candidate->reloc_count)
    return false;
  for (unsigned int i = 0; i < bfd_get_symcount (stdoutput); i++)
    if (stdoutput->outsymbols[i]->section == candidate)
      return false;
  for (asection *s = stdoutput->sections; s; s = s->next)
    for (unsigned int i = 0; i < s->reloc_count; ++i)
      {
	arelent *r = s->orelocation[i];
	if (r->sym_ptr_ptr && *r->sym_ptr_ptr
	    && (*r->sym_ptr_ptr)->section == candidate)
	  return false;
      }
  return true;
}

/* Preserve length-prefixed scope keys during lookup.  An unresolved
   local reference leaves the object as a Hunk EXT name, where vasm
   separates a nonempty scope and its local label with a space.  */
static void
amiga_external_locals (void)
{
  for (symbolS *sym = symbol_rootP; sym; sym = symbol_next (sym))
    {
      if (S_IS_DEFINED (sym))
	continue;
      const char *name = S_GET_NAME (sym);
      if (!name || !startswith (name, ".L") || !ISDIGIT (name[2]))
	continue;
      char *end;
      unsigned long n = strtoul (name + 2, &end, 10);
      if (*end != '.' || n >= strlen (end + 1))
	continue;
      const char *scope = end + 1;
      const char *local = scope + n;
      if (*local != '.' && local[strlen (local) - 1] != '$')
	continue;
      if (n)
	{
	  char *external = notes_alloc (strlen (scope) + 2);
	  memcpy (external, scope, n);
	  external[n] = ' ';
	  strcpy (external + n + 1, local);
	  symbol_get_bfdsym (sym)->name = external;
	}
      else
	symbol_get_bfdsym (sym)->name = local;
    }
}

/* The Hunk writer places absolute symbols in section zero.  Skip empty
   sections before the first real Hunk, retaining referenced
   sections and keeping an anchor for a file with no allocated data.  */
void
amiga_mot_finish_sections (void)
{
  unsigned int index = 0;
  asection *s;

  if (!amiga_mot)
    return;
  amiga_external_locals ();
  for (s = stdoutput->sections; s; s = s->next)
    amiga_order_relocs (s);
  while (amiga_counts)
    {
      struct amiga_count *count = amiga_counts;
      if (!resolve_expression (&count->exp) || count->exp.X_op != O_constant)
	as_bad_where (count->file, count->line, _("RS count must be absolute"));
      amiga_counts = count->next;
      free (count);
    }
  if (!amiga_unused_section (text_section))
    {
      /* Preserve the GNU section anchor during assembly.  Only rename
	 implicit code when no explicit SECTION chose its name.  */
      if (!seg_info (text_section)->stab_seen
	  && !bfd_get_section_by_name (stdoutput, "CODE"))
	bfd_rename_section (text_section, "CODE");
    }
  for (s = stdoutput->sections; s; s = s->next)
    if ((s->flags & SEC_ALLOC) && !amiga_unused_section (s))
      break;
  if (!s)
    return;
  while ((s = stdoutput->sections) != NULL
	 && (s->flags & SEC_ALLOC)
	 && amiga_unused_section (s))
    {
      bfd_section_list_remove (stdoutput, s);
      stdoutput->section_count--;
    }
  for (s = stdoutput->sections; s; s = s->next)
    s->index = index++;
}

/* A forward branch at the edge of byte range may only fit if shortening
   it also moves a following aligned block.  Speed and vasm 1.6 test the
   word form first.  Two bytes of padding absorb the extra word.  */
bool
amiga_keep_word_branch (fragS *frag, offsetT aim)
{
  if (!amiga_mot || !frag->fr_symbol
      || !frag->fr_opcode || (frag->fr_opcode[0] & 0xf0) != 0x60)
    return false;
  fragS *target = symbol_get_frag (frag->fr_symbol);
  /* Without PhxAss T, test forward reach before shortening other
     forward branches.  Account only for branches still in byte form.
     A word displacement includes its own extension word.  */
  if (amiga_native_phx && target->relax_marker != frag->relax_marker)
    {
      /* Explicit .B/.S starts short even on the first pass.  */
      if (frag->tc_frag_data.absolute.explicit_byte_branch)
	return false;
      bool total = !amiga_phx_nrqbpsmd && (!amiga_phx_default || amiga_relax_branches);
      if (total && aim < 126)
	return false;
      aim += 2;
      for (fragS *f = frag->fr_next; f && f != target; f = f->fr_next)
	{
	  if (f->fr_type == rs_machine_dependent && f->fr_opcode
	      && !f->tc_frag_data.absolute.explicit_byte_branch
	      && (f->fr_opcode[0] & 0xf0) == 0x60 && f->fr_next
	      && f->fr_next->fr_address == f->fr_address + f->fr_fix)
	    {
	      /* T tries a byte displacement again after another branch
		 in the span has shrunk.  */
	      if (total)
		return false;
	      aim += 2;
	      if (aim > 127)
		return true;
	    }
	}
      return aim > 127;
    }
  if (!(amiga_opt_speed || amiga_vasm_16) || aim < 126)
    return false;
  /* JMP/JSR first become a word branch.  Unlike an explicit branch,
     the candidate must be in byte range before losing the word.  */
  if (frag->tc_frag_data.absolute.from_jump
      && target->relax_marker != frag->relax_marker)
    return true;
  if (target->region == frag->region || target->relax_marker == frag->relax_marker)
    return false;
  for (fragS *f = frag->fr_next; f && f != target; f = f->fr_next)
    if ((f->fr_type == rs_align_code || f->fr_type == rs_align)
	&& f->fr_offset >= 2 && f->fr_next)
      return f->fr_next->fr_address == f->fr_address + f->fr_fix;
  return false;
}

/* Hunk code ends on a longword boundary.  Only a two-byte tail is
   filled with a NOP.  Odd tails are zero-filled.  */
void
amiga_mot_handle_align (fragS *frag)
{
  if (amiga_vasm_16 || amiga_genam)
    return;
  if (amiga_mot && frag->fr_type == rs_align_code
      && frag->tc_frag_data.phx_cnop)
    {
      /* PhxAss fills an odd gap entirely with zeroes.  */
      valueT gap = frag->fr_next->fr_address - frag->fr_address - frag->fr_fix;
      if (gap & 1)
	frag->fr_literal[frag->fr_fix] = 0;
      else
	{
	  memcpy (frag->fr_literal + frag->fr_fix, "\x4e\x71", 2);
	  frag->fr_var = 2;
	}
      return;
    }
  if (amiga_mot && frag->fr_type == rs_align_code
      && !frag->fr_next->fr_next
      && frag->fr_next->fr_address - frag->fr_address - frag->fr_fix == 2)
    {
      frag->fr_literal[frag->fr_fix] = 0x4e;
      frag->fr_literal[frag->fr_fix + 1] = 0x71;
      frag->fr_var = 2;
    }
}

/* Use the same prefix for qualified forward references and for local
   definitions.  Include the length so a.b + .c differs from a + .b.c.  */
char *
amiga_label_prefix (const char *name)
{
  char id[32];
  sprintf (id, ".L%lu.", (unsigned long) strlen (name));
  return notes_concat (id, name, NULL);
}

static const char *amiga_scope = ".L0.";

/* Each INLINE block starts a fresh local scope, including each copy
   expanded by REPT.  Global labels can still change the inner scope.  */
static void
amiga_inline (int end)
{
  static struct scope_frame
  {
    const char *saved;
    struct scope_frame *prev;
  } *top;
  static unsigned long serial;

  if (!end)
    {
      char name[48];
      struct scope_frame *frame = XNEW (struct scope_frame);
      frame->prev = top;
      frame->saved = amiga_scope;
      top = frame;
      sprintf (name, ".Linline%lu.", ++serial);
      amiga_scope = notes_strdup (name);
    }
  else if (!top)
    as_bad (_("EINLINE without INLINE"));
  else
    {
      struct scope_frame *frame = top;
      amiga_scope = frame->saved;
      top = frame->prev;
      free (frame);
    }
  ignore_rest_of_line ();
}

/* Called just after the first zero.  Motorola 01$ and 1$ are distinct,
   so keep the spelling of padded labels instead of converting to int.  */
char *
amiga_padded_label (int definition)
{
  char *p = input_line_pointer;
  if (!ISDIGIT (*p))
    return NULL;
  while (ISDIGIT (*p))
    ++p;
  if (*p != '$' || (definition && p[1] != ':' && !is_whitespace (p[1])
		     && !is_end_of_stmt (p[1])))
    return NULL;

  char *start = input_line_pointer - 1;
  input_line_pointer = p + 1;
  char saved = p[1];
  p[1] = 0;
  char *label = notes_concat (amiga_scope, start, NULL);
  p[1] = saved;
  return label;
}

/* Leading dots and trailing dollars share the current global scope.  */
char *
amiga_scope_label (char *name, int definition)
{
  size_t len = strlen (name);
  if (*name != '.' && !(len > 1 && name[len - 1] == '$'))
    {
      if (definition)
	{
	  /* BFD regards L-prefixed names as local, but a Motorola
	     label such as Loop starts a new scope for 1$ as well.  */
	  dollar_label_clear ();
	  amiga_scope = amiga_label_prefix (name);
	}
      return name;
    }
  if (!name[1])
    return name;
  return notes_concat (amiga_scope, name, NULL);
}
#endif
long
md_pcrel_from_m68k (fixS *fixP, segT current_section);


/* This string holds the chars that always start a comment.  If the
   pre-processor is disabled, these aren't very useful.  The macro
   tc_comment_chars points to this.  We use this, rather than the
   usual comment_chars, so that the --bitwise-or option will work.  */
#if defined (TE_SVR4) || defined (TE_DELTA)
const char *m68k_comment_chars = "|#";
#else
const char *m68k_comment_chars = "|";
#endif

/* This array holds the chars that only start a comment at the beginning of
   a line.  If the line seems to have the form '# 123 filename'
   .line and .file directives will appear in the pre-processed output */
/* Note that input_file.c hand checks for '#' at the beginning of the
   first line of the input file.  This is because the compiler outputs
   #NO_APP at the beginning of its output.  */
/* Also note that comments like this one will always work.  */
const char line_comment_chars[] = "#*";

const char line_separator_chars[] = ";";

/* Chars that can be used to separate mant from exp in floating point nums.  */
const char EXP_CHARS[] = "eE";

/* Chars that mean this number is a floating point constant, as
   in "0f12.456" or "0d1.2345e12".  */

const char FLT_CHARS[] = "rRsSfFdDxXeEpP";

/* Also be aware that MAXIMUM_NUMBER_OF_CHARS_FOR_FLOAT may have to be
   changed in read.c .  Ideally it shouldn't have to know about it at all,
   but nothing is ideal around here.  */

/* Are we trying to generate PIC code?  If so, absolute references
   ought to be made into linkage table references or pc-relative
   references.  Not implemented.  For ELF there are other means
   to denote pic relocations.  */
int flag_want_pic;

static int flag_short_refs;	/* -l option.  */
static int flag_long_jumps;	/* -S option.  */
static int flag_keep_pcrel;	/* --pcrel option.  */
static int flag_small_code;	/* -sc option */

#ifdef REGISTER_PREFIX_OPTIONAL
int flag_reg_prefix_optional = REGISTER_PREFIX_OPTIONAL;
#else
int flag_reg_prefix_optional;
#endif

/* Whether --register-prefix-optional was used on the command line.  */
static int reg_prefix_optional_seen;

/* The floating point coprocessor to use by default.  */
static enum m68k_register m68k_float_copnum = COP1;

/* If this is non-zero, then references to number(%pc) will be taken
   to refer to number, rather than to %pc + number.  */
static int m68k_abspcadd;

/* If this is non-zero, then the quick forms of the move, add, and sub
   instructions are used when possible.  */
static int m68k_quick = 1;

/* If this is non-zero, then if the size is not specified for a base
   or outer displacement, the assembler assumes that the size should
   be 32 bits.  */
static int m68k_rel32 = 1;

/* This is non-zero if m68k_rel32 was set from the command line.  */
static int m68k_rel32_from_cmdline;

/* The default width to use for an index register when using a base
   displacement.  */
static enum m68k_size m68k_index_width_default = SIZE_LONG;

/* The current label.  */

static struct m68k_tc_sy *current_label;

/* Pointer to list holding the opcodes sorted by name.  */
static struct m68k_opcode const ** m68k_sorted_opcodes;

/* It's an arbitrary name:  This means I don't approve of it.
   See flames below.  */
static struct obstack robyn;

struct m68k_incant
  {
    const char *m_operands;
    unsigned long m_opcode;
    short m_opnum;
    short m_codenum;
    int m_arch;
    struct m68k_incant *m_next;
  };

#define getone(x)	((((x)->m_opcode)>>16)&0xffff)
#define gettwo(x)	(((x)->m_opcode)&0xffff)

static const enum m68k_register m68000_ctrl[] = { 0 };
static const enum m68k_register m68010_ctrl[] = {
  SFC, DFC, USP, VBR,
  0
};
static const enum m68k_register m68020_ctrl[] = {
  SFC, DFC, USP, VBR, CACR, CAAR, MSP, ISP,
  0
};
static const enum m68k_register m68040_ctrl[] = {
  SFC, DFC, CACR, TC, ITT0, ITT1, DTT0, DTT1,
  USP, VBR, MSP, ISP, MMUSR, URP, SRP,
  0
};
static const enum m68k_register m68060_ctrl[] = {
  SFC, DFC, CACR, TC, ITT0, ITT1, DTT0, DTT1, BUSCR,
  USP, VBR, URP, SRP, PCR,
  0
};
static const enum m68k_register mcf_ctrl[] = {
  CACR, TC, ACR0, ACR1, ACR2, ACR3, VBR, ROMBAR,
  RAMBAR0, RAMBAR1, RAMBAR, MBAR,
  0
};
static const enum m68k_register mcf51_ctrl[] = {
  VBR, CPUCR,
  0
};
static const enum m68k_register mcf5206_ctrl[] = {
  CACR, ACR0, ACR1, VBR, RAMBAR0, RAMBAR_ALT, MBAR,
  0
};
static const enum m68k_register mcf5208_ctrl[] = {
  CACR, ACR0, ACR1, VBR,  RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf5210a_ctrl[] = {
  VBR, CACR, ACR0, ACR1, ROMBAR, RAMBAR, RAMBAR1, MBAR,
  0
};
static const enum m68k_register mcf5213_ctrl[] = {
  VBR, RAMBAR, RAMBAR1, FLASHBAR,
  0
};
static const enum m68k_register mcf5216_ctrl[] = {
  VBR, CACR, ACR0, ACR1, FLASHBAR, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf5221x_ctrl[] = {
  VBR, FLASHBAR, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf52223_ctrl[] = {
  VBR, FLASHBAR, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf52235_ctrl[] = {
  VBR, FLASHBAR, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf5225_ctrl[] = {
  VBR, CACR, ACR0, ACR1, FLASHBAR, RAMBAR, MBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf52259_ctrl[] = {
  VBR, FLASHBAR, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf52277_ctrl[] = {
  VBR, CACR, ACR0, ACR1, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf5235_ctrl[] = {
  VBR, CACR, ACR0, ACR1, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf5249_ctrl[] = {
  VBR, CACR, ACR0, ACR1, RAMBAR0, RAMBAR1, RAMBAR, MBAR, MBAR2,
  0
};
static const enum m68k_register mcf5250_ctrl[] = {
  VBR,
  0
};
static const enum m68k_register mcf5253_ctrl[] = {
  VBR, CACR, ACR0, ACR1, RAMBAR0, RAMBAR1, RAMBAR, MBAR, MBAR2,
  0
};
static const enum m68k_register mcf5271_ctrl[] = {
  VBR, CACR, ACR0, ACR1, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf5272_ctrl[] = {
  VBR, CACR, ACR0, ACR1, ROMBAR, RAMBAR_ALT, RAMBAR0, MBAR,
  0
};
static const enum m68k_register mcf5275_ctrl[] = {
  VBR, CACR, ACR0, ACR1, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf5282_ctrl[] = {
  VBR, CACR, ACR0, ACR1, FLASHBAR, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf53017_ctrl[] = {
  VBR, CACR, ACR0, ACR1, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf5307_ctrl[] = {
  VBR, CACR, ACR0, ACR1, RAMBAR0, RAMBAR_ALT, MBAR,
  0
};
static const enum m68k_register mcf5329_ctrl[] = {
  VBR, CACR, ACR0, ACR1, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcf5373_ctrl[] = {
  VBR, CACR, ACR0, ACR1, RAMBAR, RAMBAR1,
  0
};
static const enum m68k_register mcfv4e_ctrl[] = {
  CACR, ASID, ACR0, ACR1, ACR2, ACR3, MMUBAR,
  VBR, PC, ROMBAR0, ROMBAR1, RAMBAR0, RAMBAR1,
  MBAR, SECMBAR,
  MPCR /* Multiprocessor Control register */,
  EDRAMBAR /* Embedded DRAM Base Address Register */,
  /* Permutation control registers.  */
  PCR1U0, PCR1L0, PCR1U1, PCR1L1, PCR2U0, PCR2L0, PCR2U1, PCR2L1,
  PCR3U0, PCR3L0, PCR3U1, PCR3L1,
  /* Legacy names */
  TC /* ASID */, BUSCR /* MMUBAR */,
  ITT0 /* ACR0 */, ITT1 /* ACR1 */, DTT0 /* ACR2 */, DTT1 /* ACR3 */,
  MBAR1 /* MBAR */, MBAR2 /* SECMBAR */, MBAR0 /* SECMBAR */,
  ROMBAR /* ROMBAR0 */, RAMBAR /* RAMBAR1 */,
  0
};
static const enum m68k_register mcf5407_ctrl[] = {
  CACR, ASID, ACR0, ACR1, ACR2, ACR3,
  VBR, PC, RAMBAR0, RAMBAR1, MBAR,
  /* Legacy names */
  TC /* ASID */,
  ITT0 /* ACR0 */, ITT1 /* ACR1 */, DTT0 /* ACR2 */, DTT1 /* ACR3 */,
  MBAR1 /* MBAR */, RAMBAR /* RAMBAR1 */,
  0
};
static const enum m68k_register mcf54418_ctrl[] = {
  CACR, ASID, ACR0, ACR1, ACR2, ACR3, ACR4, ACR5, ACR6, ACR7, MMUBAR, RGPIOBAR,
  VBR, PC, RAMBAR1,
  /* Legacy names */
  TC /* ASID */, BUSCR /* MMUBAR */,
  ITT0 /* ACR0 */, ITT1 /* ACR1 */, DTT0 /* ACR2 */, DTT1 /* ACR3 */,
  RAMBAR /* RAMBAR1 */,
  0
};
static const enum m68k_register mcf54455_ctrl[] = {
  CACR, ASID, ACR0, ACR1, ACR2, ACR3, MMUBAR,
  VBR, PC, RAMBAR1,
  /* Legacy names */
  TC /* ASID */, BUSCR /* MMUBAR */,
  ITT0 /* ACR0 */, ITT1 /* ACR1 */, DTT0 /* ACR2 */, DTT1 /* ACR3 */,
  RAMBAR /* RAMBAR1 */,
  0
};
static const enum m68k_register mcf5475_ctrl[] = {
  CACR, ASID, ACR0, ACR1, ACR2, ACR3, MMUBAR,
  VBR, PC, RAMBAR0, RAMBAR1, MBAR,
  /* Legacy names */
  TC /* ASID */, BUSCR /* MMUBAR */,
  ITT0 /* ACR0 */, ITT1 /* ACR1 */, DTT0 /* ACR2 */, DTT1 /* ACR3 */,
  MBAR1 /* MBAR */, RAMBAR /* RAMBAR1 */,
  0
};
static const enum m68k_register mcf5485_ctrl[] = {
  CACR, ASID, ACR0, ACR1, ACR2, ACR3, MMUBAR,
  VBR, PC, RAMBAR0, RAMBAR1, MBAR,
  /* Legacy names */
  TC /* ASID */, BUSCR /* MMUBAR */,
  ITT0 /* ACR0 */, ITT1 /* ACR1 */, DTT0 /* ACR2 */, DTT1 /* ACR3 */,
  MBAR1 /* MBAR */, RAMBAR /* RAMBAR1 */,
  0
};
static const enum m68k_register fido_ctrl[] = {
  SFC, DFC, USP, VBR, CAC, MBO,
  0
};
#define cpu32_ctrl m68010_ctrl

static const enum m68k_register *control_regs;

/* Internal form of a 68020 instruction.  */
struct m68k_it
{
  const char *error;
  const char *args;		/* List of opcode info.  */
  int numargs;

  int numo;			/* Number of shorts in opcode.  */
  short opcode[11];

  short bank;

  struct m68k_op operands[6];
#ifdef TE_AMIGA
  bool source_disp;
  bool raw_fp_immediate;
  bool storm_fp_immediate;
  bool control_operand;
  bool function_code_operand;
  bool fp_control_operand;
  bool fp_operand;
  bool movem_operand;
  /* The REG symbol of a MOVEM list that is defined later.  */
  symbolS *later_list;
  bool numeric_branch;
  bool explicit_byte_branch;
  bool from_movea;
  /* The displacement operand of each variable part, and whether it
     uses the effective address in the low bits.  */
  struct m68k_exp *disp_operand[6];
  /* The extension word that an outer displacement belongs to.  */
  int outer_ext[6];
  /* An operand is relative to PC, as opposed to a branch target.  */
  bool pc_operand;
  bool low_ea;
  symbolS *immediate_base;
  symbolS *word_immediate;
  expressionS *quick_count;
  /* Replacements for a deferred immediate, or zero.  */
  unsigned short fold_zero, fold_ones, fold_quick;
  unsigned char fold_size;
#endif

  int nexp;			/* Number of exprs in use.  */
  struct m68k_exp exprs[4];

  int nfrag;			/* Number of frags we have to produce.  */
  struct
    {
      int fragoff;		/* Where in the current opcode the frag ends.  */
      symbolS *fadd;
      offsetT foff;
      int fragty;
    }
  fragb[6];

  int nrel;			/* Num of reloc structs in use.  */
  struct
    {
      int n;
      expressionS exp;
      char wid;
      char pcrel;
      /* In a pc relative address the difference between the address
	 of the offset and the address that the offset is relative
	 to.  This depends on the addressing mode.  Basically this
	 is the value to put in the offset field to address the
	 first byte of the offset, without regarding the special
	 significance of some values (in the branch instruction, for
	 example).  */
      int pcrel_fix;
      /* The CPU sign-extends this word.  */
      bool signed_word;
#ifdef OBJ_ELF
      /* Whether this expression needs special pic relocation, and if
	 so, which.  */
      enum pic_relocation pic_reloc;
#endif
      char baserel;
      /* Whether the CPU sign-extends this word.  */
      bool signed_word;
    }
  reloc[5];			/* Five is enough???  */
};

#define cpu_of_arch(x)		((x) & (m68000up | mcfisa_a | fido_a))
#define float_of_arch(x)	((x) & mfloat)
#define mmu_of_arch(x)		((x) & mmmu)
#define arch_coldfire_p(x)	((x) & mcfisa_a)
#define arch_coldfire_fpu(x)	((x) & cfloat)

/* Macros for determining if cpu supports a specific addressing mode.  */
#define HAVE_LONG_DISP(x)	\
	((x) & (m68020|m68030|m68040|m68060|m68080|cpu32|fido_a|mcfisa_b|mcfisa_c))
#define HAVE_LONG_CALL(x)	\
	((x) & (m68020|m68030|m68040|m68060|m68080|cpu32|fido_a|mcfisa_b|mcfisa_c))
#define HAVE_LONG_COND(x)	\
	((x) & (m68020|m68030|m68040|m68060|m68080|cpu32|fido_a|mcfisa_b|mcfisa_c))
#define HAVE_LONG_BRANCH(x)	\
	((x) & (m68020|m68030|m68040|m68060|m68080|cpu32|fido_a|mcfisa_b))
#define LONG_BRANCH_VIA_COND(x) (HAVE_LONG_COND(x) && !HAVE_LONG_BRANCH(x))

static struct m68k_it the_ins;	/* The instruction being assembled.  */

#define op(ex)		((ex)->exp.X_op)
#define adds(ex)	((ex)->exp.X_add_symbol)
#define subs(ex)	((ex)->exp.X_op_symbol)
#define offs(ex)	((ex)->exp.X_add_number)

/* Macros for adding things to the m68k_it struct.  */
#define addword(w)	(the_ins.opcode[the_ins.numo++] = (w))

/* Like addword, but goes BEFORE general operands.  */

static void
insop (int w, const struct m68k_incant *opcode)
{
  int z;
  for (z = the_ins.numo; z > opcode->m_codenum; --z)
    the_ins.opcode[z] = the_ins.opcode[z - 1];
  for (z = 0; z < the_ins.nrel; z++)
    the_ins.reloc[z].n += 2;
  for (z = 0; z < the_ins.nfrag; z++)
    the_ins.fragb[z].fragoff++;
  the_ins.opcode[opcode->m_codenum] = w;
  the_ins.numo++;
}

/* The numo+1 kludge is so we can hit the low order byte of the prev word.
   Blecch.  */
static void
add_fix (int width, struct m68k_exp *exp, int pc_rel, int pc_fix, int base_rel)
{
  the_ins.reloc[the_ins.nrel].n = (width == 'B' || width == '3'
				   ? the_ins.numo * 2 - 1
				   : (width == 'b'
				      ? the_ins.numo * 2 + 1
				      : the_ins.numo * 2));
  the_ins.reloc[the_ins.nrel].exp = exp->exp;
  the_ins.reloc[the_ins.nrel].wid = width;
  the_ins.reloc[the_ins.nrel].pcrel_fix = pc_fix;
  the_ins.reloc[the_ins.nrel].signed_word = false;
#ifdef OBJ_ELF
  the_ins.reloc[the_ins.nrel].pic_reloc = exp->pic_reloc;
#endif  
  the_ins.reloc[the_ins.nrel].pcrel = pc_rel;
  the_ins.reloc[the_ins.nrel].signed_word = false;
  the_ins.reloc[the_ins.nrel++].baserel = base_rel;
}

/* Add a fix for a 16-bit displacement from an address register.  A base
   relative one isn't final until the linker subtracts the base.  */
static void
add_disp_fix (struct m68k_exp *exp)
{
  add_fix ('w', exp, 0, 0, exp->baserel);
  the_ins.reloc[the_ins.nrel - 1].signed_word = !exp->baserel;
}

/* Cause an extra frag to be generated here, inserting up to 10 bytes
   (that value is chosen in the frag_var call in md_assemble).  TYPE
   is the subtype of the frag to be generated; its primary type is
   rs_machine_dependent.

   The TYPE parameter is also used by md_convert_frag_1 and
   md_estimate_size_before_relax.  The appropriate type of fixup will
   be emitted by md_convert_frag_1.

   ADD becomes the FR_SYMBOL field of the frag, and OFF the FR_OFFSET.  */
static void
add_frag (symbolS *add, offsetT off, int type)
{
  the_ins.fragb[the_ins.nfrag].fragoff = the_ins.numo;
  the_ins.fragb[the_ins.nfrag].fadd = add;
  the_ins.fragb[the_ins.nfrag].foff = off;
  the_ins.fragb[the_ins.nfrag++].fragty = type;
}

#define isvar(ex) \
  (op (ex) != O_constant && op (ex) != O_big)

#ifdef TE_AMIGA
/* Whether an expression with operator OP can still become a constant.  */
static bool
amiga_pending_count (operatorT op)
{
  switch (op)
    {
    case O_add: case O_subtract: case O_multiply: case O_divide:
    case O_modulus: case O_left_shift: case O_right_shift:
      return true;
    default:
      return false;
    }
}
#endif

static char *crack_operand (char *str, struct m68k_op *opP);
static int get_num (struct m68k_exp *exp, int ok);
static int reverse_16_bits (int in);
static int reverse_8_bits (int in);
static void install_gen_operand (int mode, int val);
static void install_operand (int mode, int val);
static void s_bss (int);
static void s_data1 (int);
static void s_data2 (int);
static void s_even (int);
static void s_proc (int);
static void s_chip (int);
static void s_fopt (int);
static void s_opt (int);
static void s_reg (int);
static void s_restore (int);
static void s_save (int);
static void s_mri_if (int);
static void s_mri_else (int);
static void s_mri_endi (int);
static void s_mri_break (int);
static void s_mri_next (int);
static void s_mri_for (int);
static void s_mri_endf (int);
static void s_mri_repeat (int);
static void s_mri_until (int);
static void s_mri_while (int);
static void s_mri_endw (int);
static void s_m68k_cpu (int);
static void s_m68k_arch (int);

struct m68k_cpu
{
  unsigned long arch;	/* Architecture features.  */
  const enum m68k_register *control_regs;	/* Control regs on chip */
  const char *name;	/* Name */
  int alias;       	/* Alias for a canonical name.  If 1, then
			   succeeds canonical name, if -1 then
			   succeeds canonical name, if <-1 ||>1 this is a
			   deprecated name, and the next/previous name
			   should be used. */
};

/* We hold flags for features explicitly enabled and explicitly
   disabled.  */
static int current_architecture;
static int not_current_architecture;
static const struct m68k_cpu *selected_arch;
static const struct m68k_cpu *selected_cpu;
static int initialized;

/* Architecture models.  */
static const struct m68k_cpu m68k_archs[] =
{
  {m68000,					m68000_ctrl, "68000", 0},
  {m68010,					m68010_ctrl, "68010", 0},
  {m68020|m68881|m68851,			m68020_ctrl, "68020", 0},
  {m68030|m68881|m68851,			m68020_ctrl, "68030", 0},
  {m68040,					m68040_ctrl, "68040", 0},
  {m68060,					m68060_ctrl, "68060", 0},
  {m68080,					m68060_ctrl, "68080", 0},
  {cpu32|m68881,				cpu32_ctrl, "cpu32", 0},
  {fido_a,					fido_ctrl, "fidoa", 0},
  {mcfisa_a|mcfhwdiv,				NULL, "isaa", 0},
  {mcfisa_a|mcfhwdiv|mcfisa_aa|mcfusp,		NULL, "isaaplus", 0},
  {mcfisa_a|mcfhwdiv|mcfisa_b|mcfusp,		NULL, "isab", 0},
  {mcfisa_a|mcfhwdiv|mcfisa_c|mcfusp,		NULL, "isac", 0},
  {mcfisa_a|mcfhwdiv|mcfisa_b|mcfmac|mcfusp,	mcf_ctrl, "cfv4", 0},
  {mcfisa_a|mcfhwdiv|mcfisa_b|mcfemac|mcfusp|cfloat, mcfv4e_ctrl, "cfv4e", 0},
  {0,0,NULL, 0}
};

/* For -mno-mac we want to turn off all types of mac.  */
static const unsigned no_mac = mcfmac | mcfemac;

/* Architecture extensions, here 'alias' -1 for m68k, +1 for cf and 0
   for either.  */
static const struct m68k_cpu m68k_extensions[] =
{
  {m68851,					NULL, "68851", -1},
  {m68881,					NULL, "68881", -1},
  {m68881,					NULL, "68882", -1},

  {cfloat|m68881,				NULL, "float", 0},

  {mcfhwdiv,					NULL, "div", 1},
  {mcfusp,					NULL, "usp", 1},
  {mcfmac,					(void *)&no_mac, "mac", 1},
  {mcfemac,					NULL, "emac", 1},

  {0,NULL,NULL, 0}
};

/* Processor list */
static const struct m68k_cpu m68k_cpus[] =
{
  {m68000,					m68000_ctrl, "68000", 0},
  {m68000,					m68000_ctrl, "68ec000", 1},
  {m68000,					m68000_ctrl, "68hc000", 1},
  {m68000,					m68000_ctrl, "68hc001", 1},
  {m68000,					m68000_ctrl, "68008", 1},
  {m68000,					m68000_ctrl, "68302", 1},
  {m68000,					m68000_ctrl, "68306", 1},
  {m68000,					m68000_ctrl, "68307", 1},
  {m68000,					m68000_ctrl, "68322", 1},
  {m68000,					m68000_ctrl, "68356", 1},
  {m68010,					m68010_ctrl, "68010", 0},
  {m68020|m68881|m68851,			m68020_ctrl, "68020", 0},
  {m68020|m68881|m68851,			m68020_ctrl, "68k", 1},
  {m68020|m68881|m68851,			m68020_ctrl, "68ec020", 1},
  {m68030|m68881|m68851,			m68020_ctrl, "68030", 0},
  {m68030|m68881|m68851,			m68020_ctrl, "68ec030", 1},
  {m68040,					m68040_ctrl, "68040", 0},
  {m68040,					m68040_ctrl, "68ec040", 1},
  {m68060,					m68060_ctrl, "68060", 0},
  {m68060,					m68060_ctrl, "68ec060", 1},
  {m68080,					m68060_ctrl, "68080", 0},

  {cpu32|m68881,				cpu32_ctrl, "cpu32",  0},
  {cpu32|m68881,				cpu32_ctrl, "68330", 1},
  {cpu32|m68881,				cpu32_ctrl, "68331", 1},
  {cpu32|m68881,				cpu32_ctrl, "68332", 1},
  {cpu32|m68881,				cpu32_ctrl, "68333", 1},
  {cpu32|m68881,				cpu32_ctrl, "68334", 1},
  {cpu32|m68881,				cpu32_ctrl, "68336", 1},
  {cpu32|m68881,				cpu32_ctrl, "68340", 1},
  {cpu32|m68881,				cpu32_ctrl, "68341", 1},
  {cpu32|m68881,				cpu32_ctrl, "68349", 1},
  {cpu32|m68881,				cpu32_ctrl, "68360", 1},

  {mcfisa_a|mcfisa_c|mcfusp,                    mcf51_ctrl, "51", 0},
  {mcfisa_a|mcfisa_c|mcfusp,                    mcf51_ctrl, "51ac", 1},
  {mcfisa_a|mcfisa_c|mcfusp,                    mcf51_ctrl, "51ag", 1},
  {mcfisa_a|mcfisa_c|mcfusp,                    mcf51_ctrl, "51cn", 1},
  {mcfisa_a|mcfisa_c|mcfusp|mcfmac,  		mcf51_ctrl, "51em", 1},
  {mcfisa_a|mcfisa_c|mcfusp|mcfmac,  		mcf51_ctrl, "51je", 1},
  {mcfisa_a|mcfisa_c|mcfusp|mcfemac,            mcf51_ctrl, "51jf", 1},
  {mcfisa_a|mcfisa_c|mcfusp|mcfemac,            mcf51_ctrl, "51jg", 1},
  {mcfisa_a|mcfisa_c|mcfusp,  			mcf51_ctrl, "51jm", 1},
  {mcfisa_a|mcfisa_c|mcfusp|mcfmac,  		mcf51_ctrl, "51mm", 1},
  {mcfisa_a|mcfisa_c|mcfusp,                    mcf51_ctrl, "51qe", 1},
  {mcfisa_a|mcfisa_c|mcfusp|mcfemac,            mcf51_ctrl, "51qm", 1},

  {mcfisa_a,					mcf_ctrl, "5200", 0},
  {mcfisa_a,					mcf_ctrl, "5202", 1},
  {mcfisa_a,					mcf_ctrl, "5204", 1},
  {mcfisa_a,					mcf5206_ctrl, "5206", 1},

  {mcfisa_a|mcfhwdiv|mcfmac,			mcf5206_ctrl, "5206e", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5208_ctrl, "5207", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5208_ctrl, "5208", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfmac|mcfusp,	mcf5210a_ctrl, "5210a", 0},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfmac|mcfusp,	mcf5210a_ctrl, "5211a", 1},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfmac|mcfusp,	mcf5213_ctrl, "5211", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfmac|mcfusp,	mcf5213_ctrl, "5212", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfmac|mcfusp,	mcf5213_ctrl, "5213", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5216_ctrl, "5214", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5216_ctrl, "5216", 0},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5216_ctrl, "521x", 2},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfmac|mcfusp,   mcf5221x_ctrl, "5221x", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfmac|mcfusp,   mcf52223_ctrl, "52221", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfmac|mcfusp,   mcf52223_ctrl, "52223", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,  mcf52235_ctrl, "52230", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,  mcf52235_ctrl, "52233", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,  mcf52235_ctrl, "52234", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,  mcf52235_ctrl, "52235", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfmac|mcfusp,   mcf5225_ctrl, "5224", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfmac|mcfusp,   mcf5225_ctrl, "5225", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,  mcf52277_ctrl, "52274", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,  mcf52277_ctrl, "52277", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5235_ctrl, "5232", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5235_ctrl, "5233", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5235_ctrl, "5234", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5235_ctrl, "5235", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5235_ctrl, "523x", 0},

  {mcfisa_a|mcfhwdiv|mcfemac,			mcf5249_ctrl, "5249", 0},
  {mcfisa_a|mcfhwdiv|mcfemac,			mcf5250_ctrl, "5250", 0},
  {mcfisa_a|mcfhwdiv|mcfemac, 			mcf5253_ctrl, "5253", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf52259_ctrl, "52252", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf52259_ctrl, "52254", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf52259_ctrl, "52255", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf52259_ctrl, "52256", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf52259_ctrl, "52258", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf52259_ctrl, "52259", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5271_ctrl, "5270", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5271_ctrl, "5271", 0},

  {mcfisa_a|mcfhwdiv|mcfmac,			mcf5272_ctrl, "5272", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5275_ctrl, "5274", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5275_ctrl, "5275", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5282_ctrl, "5280", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5282_ctrl, "5281", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5282_ctrl, "5282", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5282_ctrl, "528x", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf53017_ctrl, "53011", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf53017_ctrl, "53012", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf53017_ctrl, "53013", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf53017_ctrl, "53014", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf53017_ctrl, "53015", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf53017_ctrl, "53016", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf53017_ctrl, "53017", 0},

  {mcfisa_a|mcfhwdiv|mcfmac,			mcf5307_ctrl, "5307", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5329_ctrl, "5327", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5329_ctrl, "5328", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5329_ctrl, "5329", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5329_ctrl, "532x", 0},

  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5373_ctrl, "5372", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5373_ctrl, "5373", -1},
  {mcfisa_a|mcfisa_aa|mcfhwdiv|mcfemac|mcfusp,	mcf5373_ctrl, "537x", 0},

  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfmac,		mcf5407_ctrl, "5407",0},

  {mcfisa_a|mcfisa_c|mcfhwdiv|mcfemac|mcfusp,   mcf54418_ctrl, "54410", -1},
  {mcfisa_a|mcfisa_c|mcfhwdiv|mcfemac|mcfusp,   mcf54418_ctrl, "54415", -1},
  {mcfisa_a|mcfisa_c|mcfhwdiv|mcfemac|mcfusp,   mcf54418_ctrl, "54416", -1},
  {mcfisa_a|mcfisa_c|mcfhwdiv|mcfemac|mcfusp,   mcf54418_ctrl, "54417", -1},
  {mcfisa_a|mcfisa_c|mcfhwdiv|mcfemac|mcfusp,   mcf54418_ctrl, "54418", 0},

  {mcfisa_a|mcfisa_c|mcfhwdiv|mcfemac|mcfusp,   mcf54455_ctrl, "54450", -1},
  {mcfisa_a|mcfisa_c|mcfhwdiv|mcfemac|mcfusp,   mcf54455_ctrl, "54451", -1},
  {mcfisa_a|mcfisa_c|mcfhwdiv|mcfemac|mcfusp,   mcf54455_ctrl, "54452", -1},
  {mcfisa_a|mcfisa_c|mcfhwdiv|mcfemac|mcfusp,   mcf54455_ctrl, "54453", -1},
  {mcfisa_a|mcfisa_c|mcfhwdiv|mcfemac|mcfusp,   mcf54455_ctrl, "54454", -1},
  {mcfisa_a|mcfisa_c|mcfhwdiv|mcfemac|mcfusp,   mcf54455_ctrl, "54455", 0},

  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5475_ctrl, "5470", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5475_ctrl, "5471", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5475_ctrl, "5472", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5475_ctrl, "5473", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5475_ctrl, "5474", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5475_ctrl, "5475", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5475_ctrl, "547x", 0},

  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5485_ctrl, "5480", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5485_ctrl, "5481", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5485_ctrl, "5482", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5485_ctrl, "5483", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5485_ctrl, "5484", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5485_ctrl, "5485", -1},
  {mcfisa_a|mcfisa_b|mcfhwdiv|mcfemac|mcfusp|cfloat, mcf5485_ctrl, "548x", 0},

  {fido_a,				fido_ctrl, "fidoa", 0},
  {fido_a,				fido_ctrl, "fido", 1},

  {0,NULL,NULL, 0}
  };

static const struct m68k_cpu *m68k_lookup_cpu
(const char *, const struct m68k_cpu *, int, int *);
static int m68k_set_arch (const char *, int, int);
static int m68k_set_cpu (const char *, int, int);
static int m68k_set_extension (const char *, int, int);
static void m68k_init_arch (void);

/* This is the assembler relaxation table for m68k. m68k is a rich CISC
   architecture and we have a lot of relaxation modes.  */

/* Macros used in the relaxation code.  */
#define TAB(x,y)	(((x) << 2) + (y))
#define TABTYPE(x)      ((x) >> 2)

/* Relaxation states.  */
#define BYTE		0
#define SHORT		1
#define LONG		2
#define SZ_UNDEF	3

/* Here are all the relaxation modes we support.  First we can relax ordinary
   branches.  On 68020 and higher and on CPU32 all branch instructions take
   three forms, so on these CPUs all branches always remain as such.  When we
   have to expand to the LONG form on a 68000, though, we substitute an
   absolute jump instead.  This is a direct replacement for unconditional
   branches and a branch over a jump for conditional branches.  However, if the
   user requires PIC and disables this with --pcrel, we can only relax between
   BYTE and SHORT forms, punting if that isn't enough.  This gives us four
   different relaxation modes for branches:  */

#define BRANCHBWL	0	/* Branch byte, word, or long.  */
#define BRABSJUNC	1	/* Absolute jump for LONG, unconditional.  */
#define BRABSJCOND	2	/* Absolute jump for LONG, conditional.  */
#define BRANCHBW	3	/* Branch byte or word.  */

/* We also relax coprocessor branches and DBcc's.  All CPUs that support
   coprocessor branches support them in word and long forms, so we have only
   one relaxation mode for them.  DBcc's are word only on all CPUs.  We can
   relax them to the LONG form with a branch-around sequence.  This sequence
   can use a long branch (if available) or an absolute jump (if acceptable).
   This gives us two relaxation modes.  If long branches are not available and
   absolute jumps are not acceptable, we don't relax DBcc's.  */

#define FBRANCH		4	/* Coprocessor branch.  */
#define DBCCLBR		5	/* DBcc relaxable with a long branch.  */
#define DBCCABSJ	6	/* DBcc relaxable with an absolute jump.  */

/* That's all for instruction relaxation.  However, we also relax PC-relative
   operands.  Specifically, we have three operand relaxation modes.  On the
   68000 PC-relative operands can only be 16-bit, but on 68020 and higher and
   on CPU32 they may be 16-bit or 32-bit.  For the latter we relax between the
   two.  Also PC+displacement+index operands in their simple form (with a non-
   suppressed index without memory indirection) are supported on all CPUs, but
   on the 68000 the displacement can be 8-bit only, whereas on 68020 and higher
   and on CPU32 we relax it to SHORT and LONG forms as well using the extended
   form of the PC+displacement+index operand.  Finally, some absolute operands
   can be relaxed down to 16-bit PC-relative.  */

#define PCREL1632	7	/* 16-bit or 32-bit PC-relative.  */
#define PCINDEX		8	/* PC + displacement + index. */
#define ABSTOPCREL	9	/* Absolute relax down to 16-bit PC-relative.  */
#ifdef TE_AMIGA
#define ABSTOSD		11	/* Absolute to small data displacement.  */
#define AMIGA_DISP	12	/* Forward word displacement in MOVE.  */
#define AMIGA_INDEX	14	/* Indexed extension with a forward EQU.  */
#define AMIGA_BASE	16	/* Forward Devpac displacement on 68020+.  */
#define AMIGA_ABS	15	/* Fixed-origin absolute destination.  */
#define AMIGA_IMM	13	/* MOVE or MOVEA label difference.  */
#define AMIGA_OUTER	17	/* Outer displacement, memory indirect.  */
#define AMIGA_REGS	18	/* MOVEM register list defined later.  */
#endif

/* This relaxation is required for branches where there is no long
   branch and we are in pcrel mode.  We generate a bne/beq pair.  */
#define BRANCHBWPL	10      /* Branch byte, word or pair of longs
				   */

/* Note that calls to frag_var need to specify the maximum expansion
   needed; this is currently 12 bytes for bne/beq pair.  */
#define FRAG_VAR_SIZE 12

/* The fields are:
   How far Forward this mode will reach:
   How far Backward this mode will reach:
   How many bytes this mode will add to the size of the frag
   Which mode to go to if the offset won't fit in this one

   Please check tc-m68k.h:md_prepare_relax_scan if changing this table.  */
relax_typeS md_relax_table[] =
{
  {   127,   -128,  0, TAB (BRANCHBWL, SHORT) },
  { 32767, -32768,  2, TAB (BRANCHBWL, LONG) },
  {     0,	0,  4, 0 },
  {     1,	1,  0, 0 },

  {   127,   -128,  0, TAB (BRABSJUNC, SHORT) },
  { 32767, -32768,  2, TAB (BRABSJUNC, LONG) },
  {	0,	0,  4, 0 },
  {	1,	1,  0, 0 },

  {   127,   -128,  0, TAB (BRABSJCOND, SHORT) },
  { 32767, -32768,  2, TAB (BRABSJCOND, LONG) },
  {	0,	0,  6, 0 },
  {	1,	1,  0, 0 },

  {   127,   -128,  0, TAB (BRANCHBW, SHORT) },
  {	0,	0,  2, 0 },
  {	1,	1,  0, 0 },
  {	1,	1,  0, 0 },

  {	1, 	1,  0, 0 },		/* FBRANCH doesn't come BYTE.  */
  { 32767, -32768,  2, TAB (FBRANCH, LONG) },
  {	0,	0,  4, 0 },
  {	1, 	1,  0, 0 },

  {	1,	1,  0, 0 },		/* DBCC doesn't come BYTE.  */
  { 32767, -32768,  2, TAB (DBCCLBR, LONG) },
  {	0,	0, 10, 0 },
  {	1,	1,  0, 0 },

  {	1,	1,  0, 0 },		/* DBCC doesn't come BYTE.  */
  { 32767, -32768,  2, TAB (DBCCABSJ, LONG) },
  {	0,	0, 10, 0 },
  {	1,	1,  0, 0 },

  {	1, 	1,  0, 0 },		/* PCREL1632 doesn't come BYTE.  */
  { 32767, -32768,  2, TAB (PCREL1632, LONG) },
  {	0,	0,  6, 0 },
  {	1,	1,  0, 0 },

  {   125,   -130,  0, TAB (PCINDEX, SHORT) },
  { 32765, -32770,  2, TAB (PCINDEX, LONG) },
  {	0,	0,  4, 0 },
  {	1,	1,  0, 0 },

  {	1,	1,  0, 0 },		/* ABSTOPCREL doesn't come BYTE.  */
  { 32767, -32768,  2, TAB (ABSTOPCREL, LONG) },
  {	0,	0,  4, 0 },
  {	1,	1,  0, 0 },

  {   127,   -128,  0, TAB (BRANCHBWPL, SHORT) },
  { 32767, -32768,  2, TAB (BRANCHBWPL, LONG) },
  {     0,	0,  10, 0 },
  {     1,	1,  0, 0 },
#ifdef TE_AMIGA
  { 0, 0, 0, 0 },
  { 0, 0, 2, 0 },		/* ABSTOSD is always a word.  */
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },
  { 0, 0, 2, 0 },		/* AMIGA_DISP unless folded to (An).  */
  { 0, 0, 4, 0 },		/* Immediate followed by displacement.  */
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },		/* AMIGA_IMM byte inside MOVEQ.  */
  { 0, 0, 2, 0 },		/* AMIGA_IMM sign-extended word.  */
  { 0, 0, 4, 0 },		/* AMIGA_IMM full longword.  */
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },
  { 0, 0, 2, 0 },		/* AMIGA_INDEX full extension plus word.  */
  { 0, 0, 4, 0 },		/* Full extension plus long.  */
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },		/* AMIGA_ABS decided during estimation.  */
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },
  { 0, 0, 2, 0 },		/* AMIGA_BASE d16(An).  */
  { 0, 0, 6, 0 },		/* Full extension plus long displacement.  */
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },
  { 0, 0, 2, 0 },		/* AMIGA_OUTER word.  */
  { 0, 0, 4, 0 },		/* Long.  */
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },		/* AMIGA_REGS decided during estimation.  */
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },
  { 0, 0, 0, 0 },
#endif
};

/* These are the machine dependent pseudo-ops.  These are included so
   the assembler can work on the output from the SUN C compiler, which
   generates these.  */

/* This table describes all the machine specific pseudo-ops the assembler
   has to support.  The fields are:
   pseudo-op name without dot
   function to call to execute this pseudo-op
   Integer arg to pass to the function.  */
const pseudo_typeS md_pseudo_table[] =
{
  {"data1", s_data1, 0},
  {"data2", s_data2, 0},
  {"bss", s_bss, 0},
  {"even", s_even, 0},
  {"skip", s_space, 0},
  {"proc", s_proc, 0},
#ifdef OBJ_ELF
  {"align", s_align_bytes, 0},
  {"swbeg", s_ignore, 0},
  {"long", m68k_elf_cons, 4},
  {"gnu_attribute", m68k_elf_gnu_attribute, 0},
#endif
  {"extend", float_cons, 'x'},
  {"ldouble", float_cons, 'x'},

  {"arch", s_m68k_arch, 0},
  {"cpu", s_m68k_cpu, 0},

  /* The following pseudo-ops are supported for MRI compatibility.  */
  {"chip", s_chip, 0},
  {"comline", s_space, 1},
  {"fopt", s_fopt, 0},
  {"mask2", s_ignore, 0},
  {"opt", s_opt, 0},
  {"reg", s_reg, 0},
  {"restore", s_restore, 0},
  {"save", s_save, 0},

  {"if", s_mri_if, 0},
  {"if.b", s_mri_if, 'b'},
  {"if.w", s_mri_if, 'w'},
  {"if.l", s_mri_if, 'l'},
  {"else", s_mri_else, 0},
  {"else.s", s_mri_else, 's'},
  {"else.l", s_mri_else, 'l'},
  {"endi", s_mri_endi, 0},
  {"break", s_mri_break, 0},
  {"break.s", s_mri_break, 's'},
  {"break.l", s_mri_break, 'l'},
  {"next", s_mri_next, 0},
  {"next.s", s_mri_next, 's'},
  {"next.l", s_mri_next, 'l'},
  {"for", s_mri_for, 0},
  {"for.b", s_mri_for, 'b'},
  {"for.w", s_mri_for, 'w'},
  {"for.l", s_mri_for, 'l'},
  {"endf", s_mri_endf, 0},
  {"repeat", s_mri_repeat, 0},
  {"until", s_mri_until, 0},
  {"until.b", s_mri_until, 'b'},
  {"until.w", s_mri_until, 'w'},
  {"until.l", s_mri_until, 'l'},
  {"while", s_mri_while, 0},
  {"while.b", s_mri_while, 'b'},
  {"while.w", s_mri_while, 'w'},
  {"while.l", s_mri_while, 'l'},
  {"endw", s_mri_endw, 0},

  {0, 0, 0}
};

/* The mote pseudo ops are put into the opcode table, since they
   don't start with a . they look like opcodes to gas.  */

const pseudo_typeS mote_pseudo_table[] =
{

  {"dcl", cons, 4},
  {"dc", cons, 2},
  {"dcw", cons, 2},
  {"dcb", cons, 1},

  {"dsl", s_space, 4},
  {"ds", s_space, 2},
  {"dsw", s_space, 2},
  {"dsb", s_space, 1},

  {"xdef", s_globl, 0},
#ifdef OBJ_ELF
  {"align", s_align_bytes, 0},
#else
  {"align", s_align_ptwo, 0},
#endif
  {0, 0, 0}
};

/* Truncate and sign-extend at 32 bits, so that building on a 64-bit host
   gives identical results to a 32-bit host.  */
#define TRUNC(X)	((valueT) (X) & 0xffffffff)
#define SEXT(X)		((TRUNC (X) ^ 0x80000000) - 0x80000000)

#define issbyte(x)	((valueT) SEXT (x) + 0x80 < 0x100)
#define isubyte(x)	((valueT) TRUNC (x) < 0x100)
#define issword(x)	((valueT) SEXT (x) + 0x8000 < 0x10000)
#define isuword(x)	((valueT) TRUNC (x) < 0x10000)

#define isbyte(x)	((valueT) SEXT (x) + 0xff < 0x1ff)
#define isword(x)	((valueT) SEXT (x) + 0xffff < 0x1ffff)
#define islong(x)	(1)

static char notend_table[256];
static char alt_notend_table[256];
#define notend(s)						\
  (! (notend_table[(unsigned char) *s]				\
      || (*s == ':'						\
	  && alt_notend_table[(unsigned char) s[1]])))

#ifdef OBJ_ELF

/* Return zero if the reference to SYMBOL from within the same segment may
   be relaxed.  */

/* On an ELF system, we can't relax an externally visible symbol,
   because it may be overridden by a shared library.  However, if
   TARGET_OS is "elf", then we presume that we are assembling for an
   embedded system, in which case we don't have to worry about shared
   libraries, and we can relax any external sym.  */

#define relaxable_symbol(symbol) \
  (!((S_IS_EXTERNAL (symbol) && EXTERN_FORCE_RELOC) \
     || S_IS_WEAK (symbol)))

/* Compute the relocation code for a fixup of SIZE bytes, using pc
   relative relocation if PCREL is non-zero.  PIC says whether a special
   pic relocation was requested.  */

static bfd_reloc_code_real_type
get_reloc_code (int size, int pcrel, enum pic_relocation pic)
{
  switch (pic)
    {
    case pic_got_pcrel:
      switch (size)
	{
	case 1:
	  return BFD_RELOC_8_GOT_PCREL;
	case 2:
	  return BFD_RELOC_16_GOT_PCREL;
	case 4:
	  return BFD_RELOC_32_GOT_PCREL;
	}
      break;

    case pic_got_off:
      switch (size)
	{
	case 1:
	  return BFD_RELOC_8_GOTOFF;
	case 2:
	  return BFD_RELOC_16_GOTOFF;
	case 4:
	  return BFD_RELOC_32_GOTOFF;
	}
      break;

    case pic_plt_pcrel:
      switch (size)
	{
	case 1:
	  return BFD_RELOC_8_PLT_PCREL;
	case 2:
	  return BFD_RELOC_16_PLT_PCREL;
	case 4:
	  return BFD_RELOC_32_PLT_PCREL;
	}
      break;

    case pic_plt_off:
      switch (size)
	{
	case 1:
	  return BFD_RELOC_8_PLTOFF;
	case 2:
	  return BFD_RELOC_16_PLTOFF;
	case 4:
	  return BFD_RELOC_32_PLTOFF;
	}
      break;

    case pic_tls_gd:
      switch (size)
	{
	case 1:
	  return BFD_RELOC_68K_TLS_GD8;
	case 2:
	  return BFD_RELOC_68K_TLS_GD16;
	case 4:
	  return BFD_RELOC_68K_TLS_GD32;
	}
      break;

    case pic_tls_ldm:
      switch (size)
	{
	case 1:
	  return BFD_RELOC_68K_TLS_LDM8;
	case 2:
	  return BFD_RELOC_68K_TLS_LDM16;
	case 4:
	  return BFD_RELOC_68K_TLS_LDM32;
	}
      break;

    case pic_tls_ldo:
      switch (size)
	{
	case 1:
	  return BFD_RELOC_68K_TLS_LDO8;
	case 2:
	  return BFD_RELOC_68K_TLS_LDO16;
	case 4:
	  return BFD_RELOC_68K_TLS_LDO32;
	}
      break;

    case pic_tls_ie:
      switch (size)
	{
	case 1:
	  return BFD_RELOC_68K_TLS_IE8;
	case 2:
	  return BFD_RELOC_68K_TLS_IE16;
	case 4:
	  return BFD_RELOC_68K_TLS_IE32;
	}
      break;

    case pic_tls_le:
      switch (size)
	{
	case 1:
	  return BFD_RELOC_68K_TLS_LE8;
	case 2:
	  return BFD_RELOC_68K_TLS_LE16;
	case 4:
	  return BFD_RELOC_68K_TLS_LE32;
	}
      break;

    case pic_none:
      if (pcrel)
	{
	  switch (size)
	    {
	    case 1:
	      return BFD_RELOC_8_PCREL;
	    case 2:
	      return BFD_RELOC_16_PCREL;
	    case 4:
	      return BFD_RELOC_32_PCREL;
	    }
	}
      else
	{
	  switch (size)
	    {
	    case 1:
	      return BFD_RELOC_8;
	    case 2:
	      return BFD_RELOC_16;
	    case 4:
	      return BFD_RELOC_32;
	    }
	}
    }

  if (pcrel)
    {
      if (pic == pic_none)
	as_bad (_("Can not do %d byte pc-relative relocation"), size);
      else
	as_bad (_("Can not do %d byte pc-relative pic relocation"), size);
    }
  else
    {
      if (pic == pic_none)
	as_bad (_("Can not do %d byte relocation"), size);
      else
	as_bad (_("Can not do %d byte pic relocation"), size);
    }

  return BFD_RELOC_NONE;
}

/* Here we decide which fixups can be adjusted to make them relative
   to the beginning of the section instead of the symbol.  Basically
   we need to make sure that the dynamic relocations are done
   correctly, so in some cases we force the original symbol to be
   used.  */
int
tc_m68k_fix_adjustable (fixS *fixP)
{
  /* Adjust_reloc_syms doesn't know about the GOT.  */
  switch (fixP->fx_r_type)
    {
    case BFD_RELOC_8_GOT_PCREL:
    case BFD_RELOC_16_GOT_PCREL:
    case BFD_RELOC_32_GOT_PCREL:
    case BFD_RELOC_8_GOTOFF:
    case BFD_RELOC_16_GOTOFF:
    case BFD_RELOC_32_GOTOFF:
    case BFD_RELOC_8_PLT_PCREL:
    case BFD_RELOC_16_PLT_PCREL:
    case BFD_RELOC_32_PLT_PCREL:
    case BFD_RELOC_8_PLTOFF:
    case BFD_RELOC_16_PLTOFF:
    case BFD_RELOC_32_PLTOFF:
    case BFD_RELOC_68K_TLS_GD32:
    case BFD_RELOC_68K_TLS_GD16:
    case BFD_RELOC_68K_TLS_GD8:
    case BFD_RELOC_68K_TLS_LDM32:
    case BFD_RELOC_68K_TLS_LDM16:
    case BFD_RELOC_68K_TLS_LDM8:
    case BFD_RELOC_68K_TLS_LDO32:
    case BFD_RELOC_68K_TLS_LDO16:
    case BFD_RELOC_68K_TLS_LDO8:
    case BFD_RELOC_68K_TLS_IE32:
    case BFD_RELOC_68K_TLS_IE16:
    case BFD_RELOC_68K_TLS_IE8:
    case BFD_RELOC_68K_TLS_LE32:
    case BFD_RELOC_68K_TLS_LE16:
    case BFD_RELOC_68K_TLS_LE8:
      return 0;

    case BFD_RELOC_VTABLE_INHERIT:
    case BFD_RELOC_VTABLE_ENTRY:
      return 0;

    default:
      return 1;
    }
}

#else /* !OBJ_ELF */

#define get_reloc_code(SIZE,PCREL,OTHER) NO_RELOC

/* PR gas/3041 Weak symbols are not relaxable
   because they must be treated as extern.  */
#define relaxable_symbol(symbol)   (!(S_IS_WEAK (symbol)))

#endif /* OBJ_ELF */

arelent *
tc_gen_reloc (asection *section ATTRIBUTE_UNUSED, fixS *fixp)
{
  arelent *reloc;
  bfd_reloc_code_real_type code;

#ifdef TE_AMIGA
  if ((fixp->tc_fix_data & AMIGA_FIX_NO_RELOC) && !fixp->fx_pcrel
      && !(fixp->fx_addsy && !fixp->fx_subsy
	   && amiga_origin_section (S_GET_SEGMENT (fixp->fx_addsy))))
    {
      as_bad_where (fixp->fx_file, fixp->fx_line,
		    _("relocation not allowed under OPT P+"));
      return NULL;
    }
#endif

  /* If the tcbit is set, then this was a fixup of a negative value
     that was never resolved.  We do not have a reloc to handle this,
     so just return.  We assume that other code will have detected this
     situation and produced a helpful error message, so we just tell the
     user that the reloc cannot be produced.  */
  if (fixp->fx_tcbit)
    {
      if (fixp->fx_addsy)
	as_bad_where (fixp->fx_file, fixp->fx_line,
		      _("Unable to produce reloc against symbol '%s'"),
		      S_GET_NAME (fixp->fx_addsy));
      return NULL;
    }

  if (fixp->fx_r_type != BFD_RELOC_NONE)
    {
      code = fixp->fx_r_type;

      /* Since DIFF_EXPR_OK is defined in tc-m68k.h, it is possible
         that fixup_segment converted a non-PC relative reloc into a
         PC relative reloc.  In such a case, we need to convert the
         reloc code.  */
      if (fixp->fx_pcrel)
	{
	  switch (code)
	    {
	    case BFD_RELOC_8:
	      code = BFD_RELOC_8_PCREL;
	      break;
	    case BFD_RELOC_16:
	      code = BFD_RELOC_16_PCREL;
	      break;
	    case BFD_RELOC_32:
	      code = BFD_RELOC_32_PCREL;
	      break;
	    case BFD_RELOC_8_PCREL:
	    case BFD_RELOC_16_PCREL:
	    case BFD_RELOC_32_PCREL:
	    case BFD_RELOC_8_GOT_PCREL:
	    case BFD_RELOC_16_GOT_PCREL:
	    case BFD_RELOC_32_GOT_PCREL:
	    case BFD_RELOC_8_GOTOFF:
	    case BFD_RELOC_16_GOTOFF:
	    case BFD_RELOC_32_GOTOFF:
	    case BFD_RELOC_8_PLT_PCREL:
	    case BFD_RELOC_16_PLT_PCREL:
	    case BFD_RELOC_32_PLT_PCREL:
	    case BFD_RELOC_8_PLTOFF:
	    case BFD_RELOC_16_PLTOFF:
	    case BFD_RELOC_32_PLTOFF:
	    case BFD_RELOC_68K_TLS_GD32:
	    case BFD_RELOC_68K_TLS_GD16:
	    case BFD_RELOC_68K_TLS_GD8:
	    case BFD_RELOC_68K_TLS_LDM32:
	    case BFD_RELOC_68K_TLS_LDM16:
	    case BFD_RELOC_68K_TLS_LDM8:
	    case BFD_RELOC_68K_TLS_LDO32:
	    case BFD_RELOC_68K_TLS_LDO16:
	    case BFD_RELOC_68K_TLS_LDO8:
	    case BFD_RELOC_68K_TLS_IE32:
	    case BFD_RELOC_68K_TLS_IE16:
	    case BFD_RELOC_68K_TLS_IE8:
	    case BFD_RELOC_68K_TLS_LE32:
	    case BFD_RELOC_68K_TLS_LE16:
	    case BFD_RELOC_68K_TLS_LE8:
	      break;
	    default:
	      as_bad_where (fixp->fx_file, fixp->fx_line,
			    _("Cannot make %s relocation PC relative"),
			    bfd_get_reloc_code_name (code));
	    }
	}
    }
  else if (fixp->tc_fix_data & 1)
    {
      switch (fixp->fx_size)
	{
	case 1: code = BFD_RELOC_8_BASEREL; break;
	case 2: code = BFD_RELOC_16_BASEREL; break;
	case 4: code = BFD_RELOC_32_BASEREL; break;
	default:
	  abort ();
	}
    }
  else
    {
#define F(SZ,PCREL)		(((SZ) << 1) + (PCREL))
      switch (F (fixp->fx_size, fixp->fx_pcrel))
	{
#define MAP(SZ,PCREL,TYPE)	case F(SZ,PCREL): code = (TYPE); break
	  MAP (1, 0, BFD_RELOC_8);
	  MAP (2, 0, BFD_RELOC_16);
	  MAP (4, 0, BFD_RELOC_32);
	  MAP (1, 1, BFD_RELOC_8_PCREL);
	  MAP (2, 1, BFD_RELOC_16_PCREL);
	  MAP (4, 1, BFD_RELOC_32_PCREL);
	default:
	  abort ();
	}
    }
#undef F
#undef MAP

#ifdef TE_AMIGA
  /* Kickstart 1.x has no separate EXT_ABSREF8/16 records.  Only
     change the external record after the original addend has been
     computed.  Modern linkers may interpret these as PC relative.  */
  if (amiga_kick1_hunks && OUTPUT_FLAVOR == bfd_target_amiga_flavour
      && fixp->fx_addsy && S_GET_SEGMENT (fixp->fx_addsy) == undefined_section)
    {
      if (code == BFD_RELOC_8)
	code = BFD_RELOC_8_PCREL;
      else if (code == BFD_RELOC_16)
	code = BFD_RELOC_16_PCREL;
      else if (code == BFD_RELOC_32_PCREL)
	{
	  as_bad_where (fixp->fx_file, fixp->fx_line,
			_("32-bit PC-relative external reference in Kickstart 1.x Hunk"));
	  return NULL;
	}
    }
#endif
  reloc = notes_alloc (sizeof (arelent));
  reloc->sym_ptr_ptr = notes_alloc (sizeof (asymbol *));
  *reloc->sym_ptr_ptr = symbol_get_bfdsym (fixp->fx_addsy);
  reloc->address = fixp->fx_frag->fr_address + fixp->fx_where;

#ifndef OBJ_ELF
  if (OUTPUT_FLAVOR == bfd_target_aout_flavour
      && fixp->fx_addsy
      && S_IS_WEAK (fixp->fx_addsy)
      && ! bfd_is_und_section (S_GET_SEGMENT (fixp->fx_addsy)))
    {
      /* PR gas/3041 References to weak symbols must be treated as extern
	 in order to be overridable by the linker, even if they are defined
	 in the same object file. So the original addend must be written
	 "as is" into the output section without further processing.
	 The addend value must be hacked here in order to force
	 bfd_install_relocation() to write the original value into the
	 output section.
	 1) MD_APPLY_SYM_VALUE() is set to 1 for m68k/a.out, so the symbol
	 value has already been added to the addend in fixup_segment(). We
	 have to remove it.
	 2) bfd_install_relocation() will incorrectly treat this symbol as
	 resolved, so it will write the symbol value plus its addend and
	 section VMA. As a workaround we can tweak the addend value here in
	 order to get the original value in the section after the call to
	 bfd_install_relocation().  */
      reloc->addend = fixp->fx_addnumber
		      /* Fix because of MD_APPLY_SYM_VALUE() */
		      - S_GET_VALUE (fixp->fx_addsy)
		      /* Fix for bfd_install_relocation() */
		      - (S_GET_VALUE (fixp->fx_addsy)
			 + S_GET_SEGMENT (fixp->fx_addsy)->vma);
    }
  else if (OUTPUT_FLAVOR == bfd_target_amiga_flavour)
    {
      /* md_apply_fix already stored the offset in the field, and the
	 hunk writer adds the symbol value when it folds the reloc into
	 the symbol's section.  A weak symbol is kept in the fixup, and
	 its value is already in the field, so cancel the writer's copy.
	 The PC bias is left to the linker for every deferred reloc.  */
      if (fixp->fx_addsy
	  && S_IS_WEAK (fixp->fx_addsy)
	  && ! bfd_is_und_section (S_GET_SEGMENT (fixp->fx_addsy)))
	reloc->addend = - S_GET_VALUE (fixp->fx_addsy);
      else
	reloc->addend = 0;
    }
  else if (fixp->fx_pcrel)
    reloc->addend = fixp->fx_addnumber;
  else
    reloc->addend = 0;
#else

  
  if (!fixp->fx_pcrel)
    reloc->addend = fixp->fx_addnumber;
  else
    reloc->addend = (section->vma
		     /* Explicit sign extension in case char is
			unsigned.  */
		     + ((fixp->fx_pcrel_adjust & 0xff) ^ 0x80) - 0x80
		     + fixp->fx_addnumber
		     + md_pcrel_from_m68k (fixp, section));
#endif

  reloc->howto = bfd_reloc_type_lookup (stdoutput, code);
  gas_assert (reloc->howto != 0);

  return reloc;
}

/* Handle of the OPCODE hash table.  NULL means any use before
   m68k_ip_begin() will crash.  */
static htab_t op_hash;

#ifdef TE_AMIGA
/* Whether the current CPU has an instruction NAME, in lower case.  A
   GNU name with a size letter such as moveb does not count.  */

bool
amiga_is_instruction (const char *name)
{
  const struct m68k_incant *op = str_hash_find (op_hash, name);
  while (op && !(op->m_arch & current_architecture))
    op = op->m_next;
  if (!op)
    return false;
  size_t len = strlen (name);
  if (len > 2 && strchr (*name == 'f' ? "bwlsdxp" : "bwls", name[len - 1]))
    {
      char *base = xmemdup0 (name, len - 1);
      bool sized = str_hash_find (op_hash, base) != NULL;
      free (base);
      return !sized;
    }
  return true;
}
#endif

/* Multiply NUMBER, whose *SIZE digits of base 10000 start with the
   lowest one, by FACTOR and add CARRY.  */

static void
decimal_multiply_add (unsigned short *number, unsigned int *size,
		      unsigned int factor, unsigned int carry)
{
  unsigned int i;

  for (i = 0; i < *size; i++)
    {
      carry += number[i] * factor;
      number[i] = carry % 10000;
      carry /= 10000;
    }
  for (; carry != 0; carry /= 10000)
    number[(*size)++] = carry % 10000;
}

/* Convert generic_floating_point_number to the 6 WORDS of a packed
   decimal number with 17 digits.  Return false if the exponent needs
   more than three digits.  */

static bool
gen_to_packed (LITTLENUM_TYPE *words)
{
  /* 10**1000 has 208 littlenums, and 10**-1000 as many after the point.  */
  enum { MAX_SCALE = 208 };
  const FLONUM_TYPE *f = &generic_floating_point_number;
  /* A littlenum adds at most 16 * log10 (5) digits, less than 12.  */
  unsigned short number[(MAX_SCALE + SIZE_OF_LARGE_NUMBER) * 3];
  char digits[ARRAY_SIZE (number) * 4 + 1];
  const LITTLENUM_TYPE *lp;
  unsigned int size = 0, count, i;
  long scale = f->exponent, exponent = 0;
  char *d = digits;

  memset (words, 0, 6 * sizeof (*words));

  if (f->sign != '+' && f->sign != '-')
    {
      /* Infinity has a fraction of 0, anything else is not a number.  */
      words[0] = f->sign == 'N' ? 0xffff : 0x7fff;
      if (f->sign != 'P' && f->sign != 'N')
	memset (words + 2, 0xff, 4 * sizeof (*words));
      return true;
    }

  if (f->sign == '-')
    words[0] = 0x8000;
  if (f->low > f->leader)
    return true;

  gas_assert (f->leader - f->low < SIZE_OF_LARGE_NUMBER);
  if (scale > MAX_SCALE || scale + (f->leader - f->low) < -MAX_SCALE - 1)
    return false;

  for (lp = f->leader; lp >= f->low; lp--)
    decimal_multiply_add (number, &size, 1 << LITTLENUM_NUMBER_OF_BITS, *lp);
  if (size == 0)
    return true;
  for (; scale > 0; scale--)
    decimal_multiply_add (number, &size, 1 << LITTLENUM_NUMBER_OF_BITS, 0);
  /* 2**-16 is 5**16 * 10**-16.  */
  for (; scale < 0; scale++, exponent -= 16)
    for (i = 0; i < 4; i++)
      decimal_multiply_add (number, &size, 5 * 5 * 5 * 5, 0);

  for (i = size; i-- != 0; d += 4)
    sprintf (d, "%04u", number[i]);
  count = d - digits;
  for (d = digits; *d == '0'; d++)
    count--;
  exponent += count - 1;

  /* Pad short numbers, and round long ones to even.  */
  for (i = 0; i < 17; i++)
    number[i] = i < count ? d[i] - '0' : 0;
  if (count > 17
      && (d[17] > '5'
	  || (d[17] == '5'
	      && ((number[16] & 1) != 0
		  || strspn (d + 18, "0") != count - 18))))
    {
      while (i != 0 && number[i - 1] == 9)
	number[--i] = 0;
      if (i != 0)
	number[i - 1]++;
      else
	{
	  number[0] = 1;
	  exponent++;
	}
    }

  if (exponent < 0)
    {
      words[0] |= 0x4000;
      exponent = -exponent;
    }
  if (exponent > 999)
    return false;
  words[0] |= (exponent / 100 << 8 | exponent / 10 % 10 << 4 | exponent % 10);
  words[1] = number[0];
  for (i = 1; i < 17; i++)
    words[2 + (i - 1) / 4] |= number[i] << (12 - (i - 1) % 4 * 4);
  return true;
}

#ifdef TE_AMIGA
/* An equals sign after a zero-operand opcode starts its comment.
   Column-one labels and unspaced assignments use the ordinary path.  */
bool
amiga_no_operand_opcode (const char *name)
{
  char key[16];
  size_t n = strlen (name);
  if (n >= sizeof (key))
    return false;
  for (size_t i = 0; i <= n; ++i)
    key[i] = TOLOWER (name[i]);
  const struct m68k_incant *op = str_hash_find (op_hash, key);
  return op && op->m_operands && !*op->m_operands;
}

/* Build a long constant from a sign-extended MOVEQ and one word.
   ADD, shifts, NOT and NEG can change flags and require an explicit
   optimization profile.  Use the same selection for deferred equates.  */
static unsigned
amiga_constant_pair (int32_t value, unsigned reg, unsigned *byte, bool no_swap)
{
  if (amiga_no_moveq || amiga_native_phx)
    return 0;
  /* SWAP leaves the sign extension of the quick byte in the low word.  */
  if (!no_swap && !amiga_vasm_16
      && ((value > 0 && value < 0x800000 && !(value & 0xffff))
	  || (value < -1 && value >= -0x800000 && (value & 0xffff) == 0xffff)))
    {
      *byte = ((uint32_t) value >> 16) & 255;
      return 0x4840 | reg;
    }
  if ((amiga_opt_speed || amiga_phx_opt) && !(value & 1)
      && ((value >= 128 && value <= 254) || (value >= -256 && value < -128)))
    {
      *byte = (value / 2) & 255;
      return 0xd040 | (reg << 9) | reg;
    }
  if (!amiga_opt_size)
    return 0;
  if (value >= 128 && value <= 255)
    {
      *byte = value ^ 255;
      return 0x4600 | reg;
    }
  if ((value >= 0xff81 && value <= 0xffff)
      || (value >= -65535 && value <= -65408))
    {
      *byte = -value & 255;
      return 0x4440 | reg;
    }
  if (value >= 256 && value <= 127 * 256)
    for (unsigned shift = 2; shift <= 8; ++shift)
      if ((value >> shift) <= 127 && !(value & ((1 << shift) - 1)))
	{
	  *byte = value >> shift;
	  return 0xe148 | ((shift & 7) << 9) | reg;
	}
  return 0;
}

/* Restoring address registers with MOVEA preserves the CCR.  All other
   rewrites here require the explicit legacy optimization option.  */
static void
amiga_phx_encoding (unsigned op)
{
  unsigned reg = (op >> 9) & 7;
  bool push = (op & ~0x40) == 0x48a7;
  /* One or two address registers can be loaded with MOVEA, which does
     not change the flags either.  */
  unsigned regs = (unsigned short) the_ins.opcode[1];
  bool address_pop = !amiga_native_phx && (op & 0xffb8) == 0x4c98
    && the_ins.numo == 2 && !(regs & 0xff)
    && !(regs & (regs - 1) & ((regs & (regs - 1)) - 1));
  bool pop = address_pop || (op & ~0x40) == 0x4c9f
    || (amiga_opt_movem && (op & ~0x47) == 0x4c98);

  if (amiga_phx_nrqbpsmd && (op & 0xff38) == 0xe308)
    return;
  if (amiga_phx_default && (op & 0xff38) != 0xe300)
    return;
  if ((op & 0xf1ff) == 0x203c && the_ins.numo == 3)
    {
      unsigned byte;
      uint32_t value = ((uint32_t) the_ins.opcode[1] << 16
			| (unsigned short) the_ins.opcode[2]);
      unsigned second = amiga_constant_pair (value, reg, &byte,
					     cpu_of_arch (current_architecture) == m68040);
      if (second)
	{
	  the_ins.opcode[0] = 0x7000 | (reg << 9) | byte;
	  the_ins.opcode[1] = second;
	  the_ins.numo = 2;
	}
    }
  else if (!amiga_phx_opt
	   && !address_pop && !(amiga_opt_movem && (push || pop))
	   && !(amiga_opt_size && op == 0x2f3c)
	   && (amiga_native_phx || (op & 0xff38) != 0xe300)
	   && !(amiga_opt_size && (op & 0xff38) == 0xe308)
	   && (op != 0x4cdf || the_ins.numo != 2 || (the_ins.opcode[1] & 0xff)))
    return;
  else if (op == 0x2f3c && the_ins.numo == 3
	   && the_ins.opcode[1] == (the_ins.opcode[2] < 0 ? -1 : 0))
    {
      /* A sign-extended word can be pushed with absolute-short PEA.  */
      the_ins.opcode[0] = 0x4878;
      the_ins.opcode[1] = the_ins.opcode[2];
      the_ins.numo = 2;
    }
  else if ((amiga_opt_size || amiga_native_phx) && op == 0x2f3c && the_ins.numo == 3)
    the_ins.opcode[0] = 0x4879;
  else if ((op & 0xff30) == 0xe300 && (op & 0xc0) != 0xc0
	   && !amiga_tune_060 && !amiga_devpac)
    {
      /* ASL or LSL by one becomes ADD Dn,Dn.  */
      the_ins.opcode[0] = 0xd000 | ((op & 7) << 9) | (op & 0xc7);
    }
  else if ((push || pop) && (amiga_opt_movem || address_pop || (op & 0x40))
	   && the_ins.numo == 2)
    {
      /* Single and paired MOVEM stack transfers.  The predecrement
	 mask is reversed.  Never split transfers involving SP itself.  */
      unsigned int mask = (unsigned short) the_ins.opcode[1];
      unsigned int count = 0;
      unsigned int words[2];
      for (unsigned int i = 0; i < 16; ++i)
	if (mask & (1u << i))
	  {
	    unsigned int r = push ? 15 - i : i;
	    if (r == (push ? 15 : 8 + (op & 7)) || count == 2)
	      return;
	    unsigned word = (push ? 0x2f00 | r
			     : 0x2018 | (op & 7) | ((r & 7) << 9) | ((r & 8) << 3));
	    words[count++] = word | ((op & 0x40) ? 0 : 0x1000);
	  }
      if (amiga_opt_movem && push && count == 2
	  && !(current_architecture & m68020up))
	return;
      if (count == 1 || (count == 2 && !amiga_native_phx && !amiga_vasm_16))
	{
	  the_ins.numo = count;
	  for (unsigned int i = 0; i < count; ++i)
	    the_ins.opcode[i] = words[i];
	}
    }
}

/* Store a floating immediate in the smallest format that holds the
   same value.  Division by a power of two becomes multiplication by
   its reciprocal.  Constants that would have to round stay as is.  */
static void
amiga_shorten_fp_constant (void)
{
  unsigned int ext = (unsigned short) the_ins.opcode[1];
  unsigned int format = (ext >> 10) & 7;
  unsigned int opmode = ext & 0x7f;
  int words = format == 1 ? 2 : format == 2 ? 6 : format == 5 ? 4 : 0;
  uint64_t mantissa = 0;
  int exponent;

  if (!words || (ext & 0xe000) != 0x4000 || the_ins.nrel || the_ins.nfrag
      || the_ins.raw_fp_immediate || the_ins.numo != 2 + words)
    return;
  for (int i = format == 2 ? 2 : 0; i < words; ++i)
    mantissa = (mantissa << 16) | (unsigned short) the_ins.opcode[2 + i];
  unsigned int head = (unsigned short) the_ins.opcode[2];
  bool negative = (head & 0x8000) != 0;
  if (format == 2)
    {
      exponent = (int) (head & 0x7fff) - 16383;
      if (exponent == 16384 || (mantissa && !(mantissa >> 63)))
	return;
    }
  else
    {
      int bits = format == 1 ? 23 : 52;
      int bias = format == 1 ? 127 : 1023;
      exponent = (int) ((mantissa >> bits) & (2 * bias + 1)) - bias;
      mantissa &= ((uint64_t) 1 << bits) - 1;
      if (exponent == bias + 1 || (exponent == -bias && mantissa))
	return;
      if (exponent != -bias)
	mantissa = (mantissa | ((uint64_t) 1 << bits)) << (63 - bits);
    }
  /* MANTISSA now has its integer bit on top, or is zero.  */
  if (!mantissa)
    {
      if (negative)
	return;
      the_ins.opcode[1] = (ext & ~0x1c00) | 4 << 10;
      the_ins.opcode[2] = 0;
      the_ins.numo = 3;
      return;
    }
  bool division = (opmode & ~0x44) == 0x20
    && mantissa == (uint64_t) 1 << 63 && exponent > -127 && exponent < 127;
  if (division)
    {
      /* FDIV, FSGLDIV, FSDIV and FDDIV differ from the corresponding
	 multiplication by three.  */
      ext += 3;
      exponent = -exponent;
    }
  if (!division && exponent >= 0 && exponent <= 15
      && !(mantissa << (exponent + 1)))
    {
      int32_t value = mantissa >> (63 - exponent);
      if (value <= 32767 || (negative && value == 32768))
	{
	  the_ins.opcode[1] = (ext & ~0x1c00) | 4 << 10;
	  the_ins.opcode[2] = negative ? -value : value;
	  the_ins.numo = 3;
	  return;
	}
    }
  if (exponent >= -126 && exponent <= 127 && !(mantissa & 0xffffffffffu))
    {
      uint32_t single = ((uint32_t) negative << 31
			 | (uint32_t) (exponent + 127) << 23
			 | ((uint32_t) (mantissa >> 40) & 0x7fffff));
      the_ins.opcode[1] = (ext & ~0x1c00) | 1 << 10;
      the_ins.opcode[2] = single >> 16;
      the_ins.opcode[3] = single;
      the_ins.numo = 4;
    }
  else if (format == 2 && exponent >= -1022 && exponent <= 1023
	   && !(mantissa & 0x7ff))
    {
      uint64_t bits = ((uint64_t) negative << 63
		       | (uint64_t) (exponent + 1023) << 52
		       | ((mantissa >> 11) & 0xfffffffffffffu));
      the_ins.opcode[1] = (ext & ~0x1c00) | 5 << 10;
      for (int i = 0; i < 4; ++i)
	the_ins.opcode[2 + i] = bits >> (48 - 16 * i);
      the_ins.numo = 6;
    }
}

/* The one-word instruction that replaces the immediate instruction OP,
   in its ORI/ANDI/SUBI/ADDI/EORI/CMPI form, when its operand is IMM.
   Return zero if there is none.  */
static unsigned int
amiga_fold_immediate (unsigned int op, offsetT imm)
{
  unsigned int group = op & 0xff00;
  bool memory = (op & 0x38) != 0;
  valueT ones = (op & 0x80) ? 0xffffffffu : (op & 0x40) ? 0xffffu : 0xffu;

  if (group == 0x0c00 && !imm && memory)
    return 0x4a00 | (op & 0xff);
  if ((group == 0x0600 || group == 0x0400) && imm >= 1 && imm <= 8
      && m68k_quick && !amiga_no_addq)
    return (0x5000 | ((imm & 7) << 9) | (op & 0xff)
	    | (group == 0x0400 ? 0x100 : 0));
  if (amiga_native_phx || (op & 0x3f) == 0x3c)
    return 0;
  /* A memory TST drops the write cycle.  Require explicit speed
     optimisation for memory operands, which can address device I/O.  */
  if (!imm && !amiga_genam && (group == 0 || group == 0x0a00)
      && (amiga_opt_speed || !memory))
    return 0x4a00 | (op & 0xff);
  if (!imm && group == 0x0200
      && (amiga_opt_clr || (current_architecture & (m68010 | m68020up))))
    return 0x4200 | (op & 0xff);
  if ((imm == -1 || (valueT) imm == ones)
      && (group == 0x0a00
	  || (group == 0x0200
	      && (!memory || (amiga_opt_speed && !amiga_genam)))))
    return (group == 0x0a00 ? 0x4600 : 0x4a00) | (op & 0xff);
  return 0;
}

/* Whether E is an ordinary address in the program, which LoadSeg can
   place anywhere.  A word cannot hold it.  */
static bool
amiga_program_label (struct m68k_exp *e)
{
  return (amiga_mot && !amiga_org && !amiga_org_stream && !amiga_native_phx
	  && !e->baserel && e->exp.X_op == O_symbol
	  && S_IS_DEFINED (e->exp.X_add_symbol)
	  && SEG_NORMAL (S_GET_SEGMENT (e->exp.X_add_symbol)));
}

/* An immediate defined later may still turn out to be zero, all ones or
   a quick count.  Remember what each would allow and move the operand to
   a variable part, ahead of any words for the destination.  */
static void
amiga_defer_immediate (void)
{
  unsigned int op = (unsigned short) the_ins.opcode[0];
  unsigned int fold = op, size = (op >> 6) & 3;
  bool move = false;

  if (!amiga_optimize || amiga_native_phx || amiga_devpac || amiga_genam
      || the_ins.bank || the_ins.error || the_ins.word_immediate
      || arch_coldfire_p (current_architecture)
      || the_ins.numargs != 2 || the_ins.operands[0].mode != IMMED
      || !the_ins.nrel || the_ins.reloc[0].baserel || the_ins.reloc[0].pcrel)
    return;
  if (!(op & 0xc000) && (op & 0x3000) && (op & 0x3f) == 0x3c
      && (op & 0x1c0) != 0x40)
    {
      if (the_ins.nfrag || (op & 0xf1ff) == 0x203c)
	return;
      move = true;
      size = (op & 0x3000) == 0x1000 ? 0 : (op & 0x3000) == 0x3000 ? 1 : 2;
    }
  else if ((op & 0x8000) && (op & 0x13f) == 0x3c)
    {
      switch (op & 0xf000)
	{
	case 0x8000: fold = 0; break;
	case 0xc000: fold = 0x0200; break;
	case 0x9000: fold = 0x0400; break;
	case 0xd000: fold = 0x0600; break;
	case 0xb000: fold = 0x0c00; break;
	default: return;
	}
      fold |= (op & 0xc0) | ((op >> 9) & 7);
    }
  else if ((op & 0xf100) || (op & 0xff00) == 0x0800 || (op & 0xff00) == 0x0e00
	   || (op & 0x38) == 8 || (op & 0x3f) == 0x3c)
    return;
  if (size == 3)
    return;

  int words = size == 2 ? 2 : 1;
  expressionS *value = &the_ins.reloc[0].exp;
  if (the_ins.reloc[0].n != (size ? 2 : 3) || the_ins.numo <= words
      || (the_ins.nfrag && (the_ins.nfrag > 1
			    || the_ins.fragb[0].fragoff <= words)))
    return;
  if (value->X_op == O_symbol
      ? (S_IS_DEFINED (value->X_add_symbol)
	 && S_GET_SEGMENT (value->X_add_symbol) != expr_section)
      : !amiga_pending_count (value->X_op))
    return;
  for (int i = 1; i < the_ins.nrel; ++i)
    if (the_ins.reloc[i].pcrel || the_ins.reloc[i].n < 2 + 2 * words)
      return;

  the_ins.fold_zero = the_ins.fold_ones = the_ins.fold_quick = 0;
  if (move)
    {
      if (amiga_opt_clr || (current_architecture & (m68010 | m68020up)))
	the_ins.fold_zero = (0x4200 | (size << 6) | ((op >> 3) & 0x38)
			     | ((op >> 9) & 7));
    }
  else
    {
      the_ins.fold_zero = amiga_fold_immediate (fold, 0);
      if (!the_ins.fold_zero && !(fold & 0x38)
	  && ((fold & 0xff00) == 0x0c00 || !(fold & 0xff00)))
	the_ins.fold_zero = 0x4a00 | (fold & 0xff);
      the_ins.fold_ones = amiga_fold_immediate (fold, -1);
      the_ins.fold_quick = amiga_fold_immediate (fold, 8);
    }
  if (!the_ins.fold_zero && !the_ins.fold_ones && !the_ins.fold_quick)
    return;

  the_ins.fold_size = 1 << size;
  the_ins.immediate_base = NULL;
  if (the_ins.nfrag)
    {
      the_ins.fragb[1] = the_ins.fragb[0];
      the_ins.fragb[1].fragoff -= words;
      the_ins.disp_operand[1] = the_ins.disp_operand[0];
      the_ins.outer_ext[1] = the_ins.outer_ext[0] - words;
    }
  the_ins.nfrag++;
  the_ins.fragb[0].fragoff = 1;
  the_ins.fragb[0].fragty = TAB (AMIGA_IMM, SZ_UNDEF);
  the_ins.fragb[0].foff = value->X_op == O_symbol ? value->X_add_number : 0;
  the_ins.fragb[0].fadd = (value->X_op == O_symbol
			   ? value->X_add_symbol : make_expr_symbol (value));
  the_ins.numo -= words;
  memmove (the_ins.opcode + 1, the_ins.opcode + 1 + words,
	   (the_ins.numo - 1) * sizeof (the_ins.opcode[0]));
  the_ins.nrel--;
  memmove (the_ins.reloc, the_ins.reloc + 1,
	   the_ins.nrel * sizeof (the_ins.reloc[0]));
  for (int i = 0; i < the_ins.nrel; ++i)
    the_ins.reloc[i].n -= 2 * words;
}

/* Choose the Motorola spelling's encoding after normal operand checks.
   Do not change the size of an instruction carrying fixups.  */
static void
amiga_select_encoding (const char *mnemonic)
{
  unsigned int op = (unsigned short) the_ins.opcode[0];
  unsigned int reg = (op >> 9) & 7;

  if (op == 0xf23c && amiga_opt_speed && amiga_optimize
      && !amiga_native_phx && !amiga_genam && !amiga_devpac)
    {
      amiga_shorten_fp_constant ();
      return;
    }

  if (the_ins.bank || the_ins.error || the_ins.later_list
      || arch_coldfire_p (current_architecture))
    return;

  /* An empty register list moves nothing.  */
  if (amiga_optimize && the_ins.movem_operand && the_ins.numo >= 2
      && (op & 0xfb80) == 0x4880 && (op & 0x38) && !the_ins.opcode[1]
      && (the_ins.operands[0].mode == REGLST
	  || the_ins.operands[1].mode == REGLST))
    {
      the_ins.numo = the_ins.nrel = the_ins.nfrag = 0;
      return;
    }

  /* GenAm 2.14 puts the second address register in the high field.
     EXG of two data registers uses the usual order.  */
  if (amiga_genam && (op & 0xf1f8) == 0xc148)
    the_ins.opcode[0] = 0xc148 | ((op & 7) << 9) | reg;

  /* In a single-result long multiply, repeat the destination in the
     unused high-result field.  Leave register pairs untouched.  */
  if ((op & 0xffc0) == 0x4c00 && the_ins.numo >= 2
      && !(the_ins.opcode[1] & 0x400))
    the_ins.opcode[1] |= (the_ins.opcode[1] >> 12) & 7;

  /* A pending An displacement follows the immediate.  Removing the
     immediate only moves the start of that fragment.  */
  if (the_ins.nfrag
      && !(the_ins.nfrag == 1
	   && (the_ins.fragb[0].fragty == TAB (AMIGA_DISP, SHORT)
	       || the_ins.fragb[0].fragty == TAB (AMIGA_ABS, SZ_UNDEF))
	   && the_ins.operands[0].mode == IMMED && !the_ins.word_immediate))
    return;
  if (amiga_devpac && (op & 0xf1ff) == 0x207c && the_ins.nrel)
    return;

  /* Keep the addressing mode and move any destination fixups along
     with the extension words when removing the constant operand.  */
  if (amiga_optimize && the_ins.numargs == 2
      && (!amiga_devpac || (op & 0xff00) == 0x0600 || (op & 0xff00) == 0x0400)
      && the_ins.operands[0].mode == IMMED
      && the_ins.operands[0].disp.exp.X_op == O_constant
      && (op & 0xc0) != 0xc0)
    {
      offsetT imm = the_ins.operands[0].disp.exp.X_add_number;
      int words = (op & 0xc0) == 0x80 ? 2 : 1;
      unsigned int replacement = amiga_fold_immediate (op, imm);
      if (replacement && the_ins.numo > words)
	{
	  for (int i = 0; i < the_ins.nrel; ++i)
	    if (the_ins.reloc[i].n < 2 + 2 * words)
	      return;
	  for (int i = 0; i < the_ins.nrel; ++i)
	    the_ins.reloc[i].n -= 2 * words;
	  if (the_ins.nfrag)
	    the_ins.fragb[0].fragoff -= words;
	  the_ins.opcode[0] = replacement;
	  the_ins.numo -= words;
	  memmove (the_ins.opcode + 1, the_ins.opcode + 1 + words,
		   (the_ins.numo - 1) * sizeof (the_ins.opcode[0]));
	  return;
	}
    }

  if (the_ins.nfrag)
    return;

  /* A forward CMP or CMPI immediate may turn out to be zero.
     Only defer destinations with no extension words of their own.  */
  if (amiga_optimize && !amiga_devpac && (op & 0xff00) == 0x0c00
      && ((op & 0x38) == 0
	  || (!amiga_native_phx && !amiga_genam
	      && (op & 0x38) >= 0x10 && (op & 0x38) <= 0x20))
      && ((op & 0xc0) == 0x40 || (op & 0xc0) == 0x80)
      && the_ins.nrel == 1 && the_ins.reloc[0].n == 2
      && the_ins.reloc[0].exp.X_op == O_symbol
      && !the_ins.reloc[0].exp.X_add_number && !the_ins.reloc[0].baserel
      && !S_IS_DEFINED (the_ins.reloc[0].exp.X_add_symbol)
      && (!strncasecmp (mnemonic, "cmpi", 4)
	  || ((amiga_opt_size || amiga_opt_speed || (op & 0x38))
	      && !strncasecmp (mnemonic, "cmp", 3))))
    {
      if (!(op & 0x38) && TOLOWER (mnemonic[3]) != 'i')
	the_ins.opcode[0] = 0xb03c | ((op & 7) << 9) | (op & 0xc0);
      the_ins.immediate_base = NULL;
      the_ins.nrel = 0;
      the_ins.numo = 1;
      add_frag (the_ins.reloc[0].exp.X_add_symbol, 0,
		TAB (AMIGA_IMM, SZ_UNDEF));
      return;
    }
  /* CMPA.L with a later constant can use a sign-extended word.  */
  if (amiga_optimize && amiga_opt_speed && !amiga_native_phx && !amiga_devpac
      && (op & 0xf1ff) == 0xb1fc && the_ins.nrel == 1
      && the_ins.reloc[0].n == 2 && !the_ins.reloc[0].baserel
      && (amiga_pending_count (the_ins.reloc[0].exp.X_op)
	  || (the_ins.reloc[0].exp.X_op == O_symbol
	      && !S_IS_DEFINED (the_ins.reloc[0].exp.X_add_symbol))))
    {
      expressionS *value = &the_ins.reloc[0].exp;
      bool simple = value->X_op == O_symbol;
      the_ins.immediate_base = NULL;
      the_ins.nrel = 0;
      the_ins.numo = 1;
      add_frag (simple ? value->X_add_symbol : make_expr_symbol (value),
		simple ? value->X_add_number : 0, TAB (AMIGA_IMM, SZ_UNDEF));
      return;
    }
  /* AND #n,Dn and ANDI #n,Dn have distinct, equal-sized encodings.
     Likewise for the other arithmetic and logical operations below.  */
  if (the_ins.numargs == 2 && the_ins.operands[0].mode == IMMED
      && the_ins.operands[1].mode == DREG && !(op & 0xf038)
      && (op & 0xc0) != 0xc0)
    {
      unsigned int base;
      switch (op & 0xff00)
	{
	case 0x0000: base = 0x8000; break;
	case 0x0200: base = 0xc000; break;
	case 0x0400: base = 0x9000; break;
	case 0x0600: base = 0xd000; break;
	case 0x0c00: base = 0xb000; break;
	default: return;
	}
      if (amiga_optimize && !amiga_devpac && (base == 0xb000
			     || (base == 0x8000 && !amiga_native_phx))
	  && !the_ins.nrel
	  && the_ins.operands[0].disp.exp.X_op == O_constant
	  && the_ins.operands[0].disp.exp.X_add_number == 0)
	{
	  /* TST produces the same flags as comparing or ORing with zero.  */
	  the_ins.opcode[0] = 0x4a00 | (op & 0xc7);
	  the_ins.numo = 1;
	  return;
	}
      if ((!amiga_genam || base == 0xb000)
	  && !(amiga_native_phx && base == 0xb000)
	  && TOLOWER (mnemonic[base == 0x8000 ? 2 : 3]) != 'i')
	the_ins.opcode[0] = base | ((op & 7) << 9) | (op & 0xc0) | 0x3c;
      /* A forward equate may fit ADDQ/SUBQ.  Retain both the spelling
	 and the field width until we know it is an absolute constant.  */
      if (amiga_optimize && !amiga_native_phx && !amiga_no_addq
	  && m68k_quick && (base == 0x9000 || base == 0xd000)
	  && (op & 0xc0) && the_ins.nrel == 1 && the_ins.reloc[0].n == 2
	  && !the_ins.reloc[0].baserel && !the_ins.reloc[0].pcrel
	  && ((the_ins.reloc[0].exp.X_op == O_symbol
	       && !S_IS_DEFINED (the_ins.reloc[0].exp.X_add_symbol))
	      || the_ins.reloc[0].exp.X_op == O_divide))
	{
	  expressionS *value = &the_ins.reloc[0].exp;
	  bool division = value->X_op == O_divide;
	  the_ins.immediate_base = NULL;
	  the_ins.nrel = 0;
	  the_ins.numo = 1;
	  add_frag (division ? make_expr_symbol (value) : value->X_add_symbol,
		    division ? 0 : value->X_add_number, TAB (AMIGA_IMM, SZ_UNDEF));
	}
      return;
    }
  /* A selected LEA rewrite does not require general optimization.  */
  if (!amiga_no_lea_quick && !the_ins.nrel
      && (op & 0xf1ff) == (0x41e8 | reg) && the_ins.numo == 2
      && the_ins.opcode[1] && the_ins.opcode[1] >= -8 && the_ins.opcode[1] <= 8)
    {
      int delta = the_ins.opcode[1];
      the_ins.opcode[0] = ((delta < 0 ? 0x5188 : 0x5088)
			   | ((abs (delta) & 7) << 9) | reg);
      the_ins.numo = 1;
      return;
    }
  if (!amiga_optimize)
    return;
  /* ADDA.W and LEA use the same signed displacement.  A forward
     difference can retain its original word fixup unchanged.  */
  bool defer_adda = (!amiga_devpac && !amiga_native_phx && !amiga_genam
		     && !amiga_no_addq && (op & 0xf1ff) == 0xd0fc);
  if (!amiga_no_lea && (op & 0xf1ff) == 0xd0fc && !defer_adda
      && the_ins.numo == 2 && the_ins.nrel == 1
      && (the_ins.reloc[0].exp.X_op == O_subtract
	  || (amiga_devpac && the_ins.reloc[0].exp.X_op != O_symbol
	      && !the_ins.reloc[0].baserel)))
    {
      the_ins.opcode[0] = 0x41e8 | (reg << 9) | reg;
      return;
    }
  if (!amiga_native_phx && !amiga_no_lea
      && ((op & 0xf1ff) == 0x90fc || defer_adda
	  || (amiga_devpac && (op & 0xf1ff) == 0xd0fc))
      && the_ins.numo == 2 && the_ins.nrel == 1 && the_ins.reloc[0].n == 2
      && (the_ins.reloc[0].exp.X_op == O_subtract
	  || (!amiga_devpac && !amiga_genam
	      && amiga_pending_count (the_ins.reloc[0].exp.X_op))
	  || (the_ins.reloc[0].exp.X_op == O_symbol
	      && (!defer_adda
		  || !S_IS_DEFINED (the_ins.reloc[0].exp.X_add_symbol)
		  || (S_GET_SEGMENT (the_ins.reloc[0].exp.X_add_symbol)
		      == expr_section))))
      && !the_ins.reloc[0].baserel)
    {
      expressionS *value = &the_ins.reloc[0].exp;
      the_ins.immediate_base = value->X_op == O_subtract ? value->X_op_symbol : NULL;
      the_ins.nrel = 0;
      the_ins.numo = 1;
      if (value->X_op != O_symbol && value->X_op != O_subtract)
	{
	  value->X_add_symbol = make_expr_symbol (value);
	  value->X_add_number = 0;
	}
      add_frag (value->X_add_symbol, value->X_add_number, TAB (AMIGA_IMM, SZ_UNDEF));
      return;
    }
  if (amiga_no_moveq && ((op & 0xf1ff) == 0x203c
			 || ((op & 0xfff8) == 0x4280
			     && !strncasecmp (mnemonic, "move", 4))))
    return;
  if (((op & 0xf1ff) == 0x207c || (op & 0xf1ff) == 0x203c
       || (op & 0xf1ff) == 0xd1fc
       || ((op & 0xf1ff) == 0x91fc && !amiga_native_phx && !amiga_no_lea))
      && the_ins.nrel == 1
      && the_ins.reloc[0].n == 2 && !the_ins.reloc[0].pcrel
      && !the_ins.reloc[0].baserel)
    {
      /* Reuse LEA relaxation for a simple symbol and addend.  External
	 and out-of-range targets retain their absolute long relocation.  */
      expressionS *value = &the_ins.reloc[0].exp;
      /* PhxAss keeps the width of a forward label difference.  OPT !
	 still changes MOVEA to LEA with the same absolute operand.  */
      if (amiga_native_phx && value->X_op == O_subtract)
	{
	  if (!amiga_phx_default && (op & 0xf1ff) == 0x207c)
	    the_ins.opcode[0] = 0x41f9 | (reg << 9);
	  return;
	}
      /* With explicit ORG 0 a label in the initial fixed fragment has
	 a known absolute address.  Never fold ordinary Hunk addresses.  */
      if (amiga_zero_origin && amiga_optimize && !amiga_native_phx
	  && (op & 0xf1ff) == 0x203c && value->X_op == O_symbol
	  && value->X_add_symbol && relaxable_symbol (value->X_add_symbol)
	  && S_GET_SEGMENT (value->X_add_symbol) == S_GET_SEGMENT (amiga_zero_origin)
	  && symbol_get_frag (value->X_add_symbol) == symbol_get_frag (amiga_zero_origin))
	{
	  valueT v = S_GET_VALUE (value->X_add_symbol) + value->X_add_number
	    - S_GET_VALUE (amiga_zero_origin);
	  if (v + 128 < 256)
	    {
	      the_ins.opcode[0] = 0x7000 | (reg << 9) | (v & 255);
	      the_ins.nrel = 0;
	      the_ins.numo = 1;
	      return;
	    }
	}
      /* An address adjustment may combine a known addend with a
	 forward EQU.  Keep the whole expression until relaxation.  */
      bool address_adjust = ((op & 0xb1ff) == 0x91fc && !amiga_native_phx
			     && !amiga_no_lea && !amiga_no_addq);
      bool defer_expression = (address_adjust
			       || ((op & 0xf1ff) == 0x203c && !amiga_native_phx));
      if (defer_expression
	  && (value->X_op == O_add || value->X_op == O_multiply
	      || value->X_op == O_divide || value->X_op == O_modulus
	      || value->X_op == O_left_shift || value->X_op == O_right_shift))
	{
	  symbolS *expr = make_expr_symbol (value);
	  the_ins.nrel = 0;
	  the_ins.numo = 1;
	  add_frag (expr, 0, TAB (AMIGA_IMM, SZ_UNDEF));
	}
      else if (value->X_add_symbol
	  && ((value->X_op == O_subtract && value->X_op_symbol)
	      || ((!value->X_add_number || defer_expression)
		  && (op & 0xf1ff) != 0x207c && value->X_op == O_symbol
		  && (!S_IS_DEFINED (value->X_add_symbol)
		      || ((address_adjust || (!amiga_native_phx && (op & 0xf1ff) == 0xd1fc))
			  && S_GET_SEGMENT (value->X_add_symbol) == expr_section)))))
	{
	  the_ins.immediate_base = (value->X_op == O_subtract
				    ? value->X_op_symbol : NULL);
	  the_ins.nrel = 0;
	  the_ins.numo = 1;
	  add_frag (value->X_add_symbol, value->X_add_number,
		    TAB (AMIGA_IMM, SZ_UNDEF));
	}
      else if ((op & 0xf1ff) != 0x207c || amiga_phx_default)
	return;
      else if (amiga_org && amiga_fixed_origin () && value->X_op == O_symbol
	       && value->X_add_symbol && !amiga_native_phx)
	{
	  /* A flat image fixes the address.  Shorten the MOVEA field
	     when possible, keeping the original immediate addressing.  */
	  the_ins.nrel = 0;
	  the_ins.numo = 1;
	  add_frag (value->X_add_symbol, value->X_add_number,
		    TAB (AMIGA_ABS, SZ_UNDEF));
	}
      else if (value->X_op == O_symbol && value->X_add_symbol
	       && !flag_long_jumps && !amiga_no_pc)
	{
	  the_ins.from_movea = true;
	  the_ins.opcode[0] = 0x41fa | (reg << 9);
	  the_ins.nrel = 0;
	  the_ins.numo = 1;
	  add_frag (value->X_add_symbol, value->X_add_number,
		    TAB (ABSTOPCREL, SZ_UNDEF));
	}
      else
	the_ins.opcode[0] = 0x41f9 | (reg << 9);
      return;
    }
  if (the_ins.nrel)
    return;
  if (!amiga_devpac && (amiga_opt_size || amiga_opt_o || amiga_opt_speed)
      && (op & 0xf1ff) == 0x41f8
      && the_ins.numo == 2 && !the_ins.opcode[1])
    {
      the_ins.opcode[0] = 0x91c8 | (reg << 9) | reg;
      the_ins.numo = 1;
      return;
    }
  /* A zero displacement is redundant and LEA preserves the CCR.  */
  if (!amiga_no_zero_disp && (op & 0xf1f8) == 0x41e8
      && the_ins.numo == 2 && !the_ins.opcode[1])
    {
      op = (op & ~0x38) | 0x10;
      the_ins.opcode[0] = op;
      the_ins.numo = 1;
    }
  if ((op & 0xf1ff) == (0x41d0 | reg) && the_ins.numo == 1)
    {
      the_ins.numo = 0;
      return;
    }
  /* Native PhxAss preserves the CMPA size, including when a zero
     immediate turns into TST on the 68020 and later.  */
  if (amiga_native_phx && (op & 0xf0ff) == 0xb0fc)
    {
      bool wide = (op & 0x0100) != 0;
      if ((current_architecture & m68020up)
	  && the_ins.numo == (wide ? 3 : 2) && !the_ins.opcode[1]
	  && (!wide || !the_ins.opcode[2]))
	{
	  the_ins.opcode[0] = (wide ? 0x4a88 : 0x4a48) | reg;
	  the_ins.numo = 1;
	}
      return;
    }
  /* MOVEA.W and CMPA.W sign extend the immediate to 32 bits.  */
  if (((op & 0xf1ff) == 0x207c || (op & 0xf1ff) == 0xb1fc)
      && the_ins.numo == 3
      && the_ins.opcode[1] == (the_ins.opcode[2] < 0 ? -1 : 0))
    {
      op ^= (op & 0x8000) ? 0x0100 : 0x1000;
      the_ins.opcode[0] = op;
      the_ins.opcode[1] = the_ins.opcode[2];
      the_ins.numo = 2;
    }
  if (amiga_devpac && ((op & 0xf1ff) == 0x307c || (op & 0xfff8) == 0x4280))
    return;
  amiga_phx_encoding (op);
  if ((op & 0xf1ff) == 0xb0fc && the_ins.numo == 2 && !the_ins.opcode[1]
      && (current_architecture & m68020up))
    {
      the_ins.opcode[0] = 0x4a88 | reg;
      the_ins.numo = 1;
    }
  if ((op & 0xfff8) == 0x4280)
    the_ins.opcode[0] = 0x7000 | ((op & 7) << 9); /* CLR.L Dn -> MOVEQ.  */
  else if (((op & 0xf1ff) == 0x207c && the_ins.numo == 3
	    && !the_ins.opcode[1] && !the_ins.opcode[2])
	   || ((op & 0xf1ff) == 0x307c && the_ins.numo == 2
	       && !the_ins.opcode[1]))
    {
      the_ins.opcode[0] = 0x91c8 | (reg << 9) | reg; /* SUBA.L An,An.  */
      the_ins.numo = 1;
    }
  else if (amiga_native_phx && !amiga_phx_default
	   && (op & 0xe1ff) == 0x207c)
    the_ins.opcode[0] = (the_ins.numo == 2 ? 0x41f8 : 0x41f9) | (reg << 9);
  else if ((op & 0xb0ff) == 0x90fc && the_ins.numo >= 2)
    {
      /* ADDA/SUBA of a signed displacement can use LEA without
	 changing condition codes.  Negate in wide arithmetic.  */
      int64_t displacement = the_ins.opcode[1];
      /* A positive word literal above 32767 is not a signed LEA
	 displacement, even though the encoded extension is identical.  */
      if (!(op & 0x100) && !amiga_native_phx
	  && the_ins.operands[0].disp.exp.X_op == O_constant
	  && the_ins.operands[0].disp.exp.X_add_number > 32767)
	return;
      if (op & 0x100)
	{
	  if (the_ins.numo != 3)
	    return;
	  displacement = displacement * 65536 + (unsigned short) the_ins.opcode[2];
	}
      if (!(op & 0x4000))
	displacement = -displacement;
      if (!displacement && !amiga_native_phx && !amiga_no_lea)
	the_ins.numo = 0;
      else if (!amiga_no_addq && displacement && displacement >= -8 && displacement <= 8)
	{
	  unsigned magnitude = displacement < 0 ? -displacement : displacement;
	  the_ins.opcode[0] = (0x5008 | (displacement < 0 ? 0x100 : 0)
			       | (the_ins.numo == 3 ? 0x80 : 0x40)
			       | ((magnitude & 7) << 9) | reg);
	  the_ins.numo = 1;
	}
      else if (amiga_no_lea)
	{
	  int64_t value = (op & 0x4000) ? displacement : -displacement;
	  if (value >= -32768 && value <= 32767)
	    {
	      the_ins.opcode[0] &= ~0x100;
	      the_ins.opcode[1] = value;
	      the_ins.numo = 2;
	    }
	}
      else if (displacement >= -32768 && displacement <= 32767)
	{
	  the_ins.opcode[0] = 0x41e8 | (reg << 9) | reg;
	  the_ins.opcode[1] = displacement;
	  the_ins.numo = 2;
	}
    }
}

/* A literal in d(PC) or d(PC,Xn) is a target address in a fixed
   image.  Keep it symbolic for the width check and the final PC fixup.
   A stream's runtime PC is independent of its physical section offset.  */
static bool
amiga_pc_target (struct m68k_op *operand)
{
  if (operand->reg != PC || op (&operand->disp) != O_constant
      || !(amiga_org || amiga_org_stream) || !amiga_fixed_origin ())
    return false;
  operand->disp.exp.X_op = O_symbol;
  operand->disp.exp.X_add_symbol = (amiga_org_stream
				   ? &abs_symbol : section_symbol (now_seg));
  return true;
}

/* These destinations use the low effective-address bits, unlike MOVE.
   Keep selection and the later displacement rewrite in sync.  */
static bool
amiga_low_ea_destination (unsigned op)
{
  return ((op & 0xffc0) == 0x0800  /* BTST */
	  || (op & 0xff00) == 0x0000  /* ORI */
	  || (op & 0xff00) == 0x0200  /* ANDI */
	  || (op & 0xff00) == 0x0400  /* SUBI */
	  || (op & 0xff00) == 0x0a00  /* EORI */
	  || (op & 0xff00) == 0x0600  /* ADDI */
	  || (op & 0xb100) == 0x9100  /* ADD/SUB Dn,<ea> */
	  || (op & 0xff00) == 0x0c00  /* CMPI */
	  || (op & 0xff00) == 0x4a00  /* TST after folding CMPI #0 */
	  || (op & 0xff00) == 0x4600  /* NOT after folding EORI #-1 */
	  || (op & 0xff00) == 0x4200  /* CLR after folding ANDI #0 */
	  || (op & 0xff80) == 0x4880  /* MOVEM registers to memory */
	  || (op & 0xf000) == 0x5000); /* ADDQ/SUBQ */
}
#endif

/* Assemble an m68k instruction.  */

static void
m68k_ip (char *instring)
{
  char *p;
  struct m68k_op *opP;
  const struct m68k_incant *opcode;
  const char *s;
  int tmpreg = 0, baseo = 0, outro = 0, nextword;
  char *pdot, *pdotmove;
  enum m68k_size siz1, siz2;
  char c;
  int losing;
  int opsfound;
  struct m68k_op operands_backup[6];
  LITTLENUM_TYPE words[6];
  LITTLENUM_TYPE *wordp;
  unsigned long ok_arch = 0;

  if (is_whitespace (*instring))
    instring++;			/* Skip leading whitespace.  */

  /* Scan up to end of operation-code, which MUST end in end-of-string
     or exactly 1 space.  */
  pdot = 0;
  for (p = instring; *p != '\0'; p++)
    {
      if (is_whitespace (*p))
	break;
      if (*p == '.')
	pdot = p;
    }

  if (p == instring)
    {
      the_ins.error = _("No operator");
      return;
    }

  /* p now points to the end of the opcode name, probably whitespace.
     Make sure the name is null terminated by clobbering the
     whitespace, look it up in the hash table, then fix it back.
     Remove a dot, first, since the opcode tables have none.  */
  if (pdot != NULL)
    {
      for (pdotmove = pdot; pdotmove < p; pdotmove++)
	*pdotmove = pdotmove[1];
      p--;
    }

  c = *p;
  *p = '\0';
  opcode = str_hash_find (op_hash, instring);
#ifdef TE_AMIGA
  /* GenAm also accepts .S as an integer byte suffix.  Preserve
     existing short branches and single-precision FP instructions.  */
  if (amiga_genam && pdot && p == pdot + 1 && *pdot == 's'
      && (!opcode || !strcmp (instring, "moves")))
    {
      *pdot = 'b';
      opcode = str_hash_find (op_hash, instring);
    }
  /* Older 68000 sources use .L to distinguish a word displacement
     from a short branch.  Leave real long encodings on 68020+.  */
  if (amiga_mot && opcode && pdot && *pdot == 'l'
      && (current_architecture & (m68000 | m68010))
      && !HAVE_LONG_BRANCH (current_architecture)
      && opcode->m_opnum == 1 && !strcmp (opcode->m_operands, "BL"))
    {
      *pdot = 'w';
      opcode = str_hash_find (op_hash, instring);
      *pdot = 'l';
      if (opcode)
	as_warn (_("using word displacement for long branch on this processor"));
    }
  /* Storm C uses .B for the shortest FBcc displacement.  The hardware
     supports only word and long forms.  GAS spells the word form FBcc.  */
  if (amiga_mot && !opcode && pdot && p == pdot + 1
      && !strncasecmp (instring, "fb", 2) && (*pdot == 'w' || *pdot == 'b'))
    {
      char suffix = *pdot;
      *pdot = 0;
      opcode = str_hash_find (op_hash, instring);
      *pdot = suffix;
      if (opcode && suffix == 'b')
	as_warn (_("floating-point branch uses word displacement"));
    }
  /* PhxAss accepts register-only FP arithmetic without the .X suffix.
     Use the ordinary extended form and its CPU/operand checks.  */
  if (amiga_mot && !opcode && !pdot && TOLOWER (*instring) == 'f'
      && p - instring < 30)
    {
      char extended[32];
      memcpy (extended, instring, p - instring);
      strcpy (extended + (p - instring), "x");
      opcode = str_hash_find (op_hash, extended);
    }
  /* On Apollo, MOVS is a sign-extending load.  Keep MOVES for the
     privileged transfer and leave the GNU MOVS alias alone elsewhere.  */
  if (amiga_mot && (current_architecture & m68080))
    {
      if (!strcasecmp (instring, "movsb"))
	opcode = str_hash_find (op_hash, "mvsb");
      else if (!strcasecmp (instring, "movsw") || !strcasecmp (instring, "movs"))
	opcode = str_hash_find (op_hash, "mvsw");
      else if (!strcasecmp (instring, "movsl"))
	opcode = NULL;
      else if (!strcasecmp (instring, "movzb"))
	opcode = str_hash_find (op_hash, "mvzb");
      else if (!strcasecmp (instring, "movzw") || !strcasecmp (instring, "movz"))
	opcode = str_hash_find (op_hash, "mvzw");
      else if (pdot && pdot == instring + 4 && !strncasecmp (instring, "perm", 4)
	       && instring[4] && !instring[5] && strchr ("bBwWlL", instring[4]))
	opcode = str_hash_find (op_hash, "perm");
    }
  if (amiga_native_phx && amiga_optimize
      && (!strcasecmp (instring, "sf") || !strcasecmp (instring, "sfb")))
    opcode = str_hash_find (op_hash, "clrb");
  if (amiga_mot && pdot && !strcasecmp (instring, "abcdb"))
    opcode = str_hash_find (op_hash, "abcd");
  if (amiga_mot && pdot && !strcasecmp (instring, "sbcdb"))
    opcode = str_hash_find (op_hash, "sbcd");
  /* PMOVE encodes the width in its MMU register, not the mnemonic.  */
  if (amiga_mot && pdot && (!strcasecmp (instring, "pmovel")
			    || !strcasecmp (instring, "pmoved")))
    opcode = str_hash_find (op_hash, "pmove");
  if (amiga_mot && pdot && !strcasecmp (instring, "stl"))
    opcode = str_hash_find (op_hash, "st");
  if (amiga_mot && pdot && (!strcasecmp (instring, "moveqw")
			    || !strcasecmp (instring, "moveqb")))
    opcode = str_hash_find (op_hash, "moveq");
  if (amiga_mot && pdot && strcasecmp (instring, "exgl") == 0)
    opcode = str_hash_find (op_hash, "exg");
  if (amiga_mot && pdot && pdot == instring + 3
      && (strcasecmp (instring, "lsll") == 0
	  || strcasecmp (instring, "lsrr") == 0)
      && c && !strchr (p + 1, ',') && strchr (p + 1, '('))
    {
      as_warn (_("memory shift uses word size"));
      opcode = str_hash_find (op_hash, TOLOWER (instring[2]) == 'l'
			      ? "lslw" : "lsrw");
    }
#endif
  *p = c;

  if (pdot != NULL)
    {
      for (pdotmove = p; pdotmove > pdot; pdotmove--)
	*pdotmove = pdotmove[-1];
      *pdot = '.';
      ++p;
    }

  if (opcode == NULL)
    {
      the_ins.error = _("Unknown operator");
      return;
    }

  /* Found a legitimate opcode, start matching operands.  */
  while (is_whitespace (*p))
    ++p;

  if (opcode->m_operands == 0)
    {
      char *old = input_line_pointer;
      *old = '\n';
      input_line_pointer = p;
      /* Ahh - it's a motorola style pseudo op.  */
      mote_pseudo_table[opcode->m_opnum].poc_handler
	(mote_pseudo_table[opcode->m_opnum].poc_val);
      input_line_pointer = old;
      *old = 0;

      return;
    }

#ifdef TE_AMIGA
  /* The MRI shortcut below picks the first encoding unconditionally.
     Let normal architecture matching choose between zero-operand
     variants (notably PFLUSHA on 68851/68030 versus 68040).  */
  if (amiga_mot && opcode->m_opnum == 0)
    p += strlen (p);
  else
#endif
  if (flag_mri && opcode->m_opnum == 0)
    {
      /* In MRI mode, random garbage is allowed after an instruction
         which accepts no operands.  */
      the_ins.args = opcode->m_operands;
      the_ins.numargs = opcode->m_opnum;
      the_ins.numo = opcode->m_codenum;
      the_ins.opcode[0] = getone (opcode);
      the_ins.opcode[1] = gettwo (opcode);
      return;
    }

#ifdef TE_AMIGA
  /* PhxAss and vasm accept one trailing separator.  Leave operand
     count and empty interior operands to the normal matcher.  */
  if (amiga_mot)
    {
      char *end = p + strlen (p);
      while (end > p && is_whitespace (end[-1]))
	--end;
      if (end - p > 1 && end[-1] == ',')
	end[-1] = '\0';
    }
  the_ins.movem_operand = amiga_mot && !strncasecmp (instring, "movem", 5);
  the_ins.function_code_operand = (amiga_mot
				   && (!strncasecmp (instring, "movec", 5)
				       || !strncasecmp (instring, "pflush", 6)
				       || !strncasecmp (instring, "pload", 5)
				       || !strncasecmp (instring, "ptest", 5)));
  the_ins.control_operand = (amiga_mot
			     && (!strncasecmp (instring, "movec", 5)
				 || !strncasecmp (instring, "cinv", 4)
				 || !strncasecmp (instring, "cpush", 5)
				 || !strncasecmp (instring, "pvalid", 6)
				 || !strncasecmp (instring, "pmove", 5)));
  the_ins.fp_control_operand = amiga_mot && !strncasecmp (instring, "fmove", 5);
  the_ins.fp_operand = TOLOWER (*instring) == 'f';
  if (amiga_mot && *p == '#' && p[1] && strchr ("$%@", p[1]))
    the_ins.raw_fp_immediate = true;
  the_ins.storm_fp_immediate = (amiga_mot && TOLOWER (*instring) == 'f'
			       && !strncmp (p, "#$.", 3));
#endif
  for (opP = &the_ins.operands[0]; *p; opP++)
    {
      p = crack_operand (p, opP);

      if (opP->error)
	{
	  the_ins.error = opP->error;
	  return;
	}
    }

  opsfound = opP - &the_ins.operands[0];

#ifdef TE_AMIGA
  if (amiga_mot && opsfound == 2
      && (the_ins.movem_operand
	  || (!strncasecmp (instring, "fmovem", 6)
	      && (is_whitespace (instring[6])
		  || !strncasecmp (instring + 6, ".x", 2)))))
    amiga_later_list (!the_ins.movem_operand);
  /* A missing packed-decimal k-factor is zero.  Motorola syntax also
     permits a literal in braces without an immediate prefix.  */
  if (amiga_mot && pdot && !strncasecmp (instring, "fmove.p", 7)
      && opsfound >= 2 && the_ins.operands[0].mode == FPREG)
    {
      struct m68k_op *factor = &the_ins.operands[2];
      if (opsfound == 2)
	{
	  memset (factor, 0, sizeof (*factor));
	  factor->mode = IMMED;
	  factor->disp.exp.X_op = O_constant;
	  ++opsfound;
	}
      else if (factor->mode == ABSL && op (&factor->disp) == O_constant)
	factor->mode = IMMED;
    }
  if (amiga_mot && !pdot && opsfound == 2
      && !strncasecmp (instring, "fmovem", 6) && is_whitespace (instring[6])
      && (the_ins.operands[0].mode == DREG || the_ins.operands[1].mode == DREG))
    opcode = str_hash_find (op_hash, "fmovemx");
  /* A formatless FPU operation with an integer immediate defaults to
     word format.  Register arithmetic still uses extended precision.  */
  if (amiga_mot && !amiga_native_phx && !pdot && opsfound == 2
      && TOLOWER (*instring) == 'f' && the_ins.operands[0].mode == IMMED
      && op (&the_ins.operands[0].disp) == O_constant
      && the_ins.operands[1].mode == FPREG)
    {
      size_t len = strcspn (instring, " \t");
      char word[32];
      if (len + 2 <= sizeof (word))
	{
	  memcpy (word, instring, len);
	  strcpy (word + len, "w");
	  if (str_hash_find (op_hash, word))
	    opcode = str_hash_find (op_hash, word);
	}
    }
  /* The integrated 68030 MMU names the 68851 PSR register MMUSR.
     MOVEC uses a distinct MMUSR on later processors.  */
  if (amiga_mot && (current_architecture & m68030)
      && !strncasecmp (instring, "pmove", 5))
    for (int i = 0; i < opsfound; ++i)
      if (the_ins.operands[i].mode == CONTROL && the_ins.operands[i].reg == MMUSR)
	the_ins.operands[i].reg = PSR;
  /* Unsized FMOVE uses the long form for FPCR, FPSR and FPIAR.
     Keep the extended default for floating-point data registers.  */
  if (amiga_mot && !pdot && opsfound == 2
      && !strncasecmp (instring, "fmove", 5) && is_whitespace (instring[5]))
    for (int i = 0; i < 2; ++i)
      {
	struct m68k_op *operand = &the_ins.operands[i];
	if (operand->mode == CONTROL && (operand->reg == FPC
					 || operand->reg == FPS || operand->reg == FPI))
	  opcode = str_hash_find (op_hash, "fmovel");
      }
  /* Some legacy assemblers accept AND.W on the byte-sized CCR.
     Keep the immediate range check of the actual byte instruction.  */
  if (amiga_mot && opsfound == 2 && pdot && pdot - instring == 3
      && !strncasecmp (instring, "and.w", 5)
      && the_ins.operands[0].mode == IMMED
      && the_ins.operands[1].mode == CONTROL && the_ins.operands[1].reg == CCR)
    opcode = str_hash_find (op_hash, "andb");
  /* A forward EQU may already have all of its operands by the time
     an immediate uses it.  Only fold trees with absolute leaves.  */
  if (amiga_mot && amiga_optimize && !amiga_native_phx && opsfound == 2
      && the_ins.operands[0].mode == IMMED
      && (the_ins.operands[1].mode == DREG || the_ins.operands[1].mode == AREG))
    {
      expressionS *value = &the_ins.operands[0].disp.exp;
      if (value->X_op == O_symbol || value->X_op == O_multiply
	  || value->X_op == O_divide)
	{
	  int budget = 32;
	  symbolS *term = make_expr_symbol (value);
	  if (amiga_fixed_arithmetic (term, &budget))
	    {
	      value->X_add_number = resolve_symbol_value (term);
	      value->X_op = O_constant;
	      value->X_add_symbol = value->X_op_symbol = NULL;
	    }
	}
    }
  /* An explicit MOVEQ can spell its signed byte as an unsigned bit
     pattern.  Do not reinterpret a MOVE.L constant in the same range.  */
  if (amiga_mot && opsfound == 2 && !strncasecmp (instring, "moveq", 5)
      && the_ins.operands[0].mode == IMMED)
    {
      expressionS *v = &the_ins.operands[0].disp.exp;
      if (v->X_op == O_constant && v->X_add_number >= 128 && v->X_add_number <= 255)
	{
	  as_warn (_("interpreting unsigned MOVEQ immediate as a signed byte"));
	  v->X_add_number -= 256;
	}
    }
  /* An FP register source has no memory format field.  Storm C
     accepts .S and .D here but emits the same operation as .X.  */
  if (amiga_mot && pdot && pdot - instring < 30
      && TOLOWER (*instring) == 'f'
      && (opsfound == 1 || (opsfound == 2 && the_ins.operands[1].mode == FPREG))
      && the_ins.operands[0].mode == FPREG
      && (TOLOWER (pdot[1]) == 's' || TOLOWER (pdot[1]) == 'd'))
    {
      char extended[32];
      memcpy (extended, instring, pdot - instring);
      strcpy (extended + (pdot - instring), "x");
      if (str_hash_find (op_hash, extended))
	opcode = str_hash_find (op_hash, extended);
    }
  /* A lone data register means an immediate count of one.  The
     one-operand memory forms must still go through normal matching.  */
  if (amiga_mot && opsfound == 1 && the_ins.operands[0].mode == DREG
      && (getone (opcode) & 0xf000) == 0xe000
      && !strcmp (opcode->m_operands, "QdDs"))
    {
      the_ins.operands[1] = the_ins.operands[0];
      memset (&the_ins.operands[0], 0, sizeof (the_ins.operands[0]));
      the_ins.operands[0].mode = IMMED;
      the_ins.operands[0].disp.exp.X_op = O_constant;
      the_ins.operands[0].disp.exp.X_add_number = 1;
      opsfound = 2;
    }
  if ((amiga_opt_st || (amiga_native_phx && !amiga_phx_default))
      && amiga_optimize && opsfound == 2 && pdot
      && pdot - instring == 4 && !strncasecmp (instring, "move.b", 6)
      && the_ins.operands[0].mode == IMMED
      && the_ins.operands[0].disp.exp.X_op == O_constant
      && (the_ins.operands[0].disp.exp.X_add_number == 255
	  || the_ins.operands[0].disp.exp.X_add_number == -1)
      && (the_ins.operands[1].mode == DREG
	  || (the_ins.operands[1].mode >= AINDR && the_ins.operands[1].mode <= PRE)
	  || the_ins.operands[1].mode == ABSL))
    {
      opcode = str_hash_find (op_hash, "st");
      the_ins.operands[0] = the_ins.operands[1];
      opsfound = 1;
    }
  /* Loading one address register with MOVEM is MOVEA.  Neither changes
     the flags, and both extend a word.  MOVEM differs when it increments
     the register that it loads.  */
  if (amiga_mot && amiga_optimize && !amiga_devpac && !amiga_native_phx
      && !amiga_genam && opsfound == 2 && the_ins.movem_operand
      && (pdot ? pdot - instring == 5 : is_whitespace (instring[5]))
      && the_ins.operands[1].mode == AREG
      && the_ins.operands[0].mode != REGLST
      && the_ins.operands[0].mode != DREG
      && the_ins.operands[0].mode != AREG
      && the_ins.operands[0].mode != IMMED
      && the_ins.operands[0].mode != ADEC
      && !(the_ins.operands[0].mode == AINC
	   && the_ins.operands[0].reg == the_ins.operands[1].reg))
    {
      opcode = str_hash_find (op_hash, (pdot && TOLOWER (pdot[1]) == 'l'
					? "moveal" : "moveaw"));
      the_ins.movem_operand = false;
    }
  /* CLR reads the destination before writing on the 68000.  On
     010 and later use the usual CLR encoder so destination fixups
     are generated at the right offsets.  */
  if (amiga_mot && !amiga_devpac && amiga_optimize && opsfound == 2
      && (amiga_opt_clr || (amiga_native_phx && !amiga_phx_default)
	  || (current_architecture & (m68010 | m68020 | m68030 | m68040 | m68060)))
      && ((amiga_opt_size && pdot
	   && ((pdot - instring == 3 && !strncasecmp (instring, "ori", 3))
	       || (pdot - instring == 4 && !strncasecmp (instring, "eori", 4))))
	  || (!amiga_phx_default && !strncasecmp (instring, "move", 4)
	   && (pdot ? pdot - instring == 4 : is_whitespace (instring[4])))
	  || (!strncasecmp (instring, "cmp", 3)
	      && ((!pdot && is_whitespace (instring[3]))
		  || (pdot && (pdot - instring == 3
			       || (pdot - instring == 4 && TOLOWER (instring[3]) == 'i'))))
	      && (amiga_native_phx || the_ins.operands[1].mode == ABSL
		  || the_ins.operands[1].mode == DISP)))
      && the_ins.operands[0].mode == IMMED
      && the_ins.operands[0].disp.exp.X_op == O_constant
      && the_ins.operands[0].disp.exp.X_add_number == 0
      && (the_ins.operands[1].mode == DREG
	  || (the_ins.operands[1].mode >= AINDR && the_ins.operands[1].mode <= PRE)
	  || the_ins.operands[1].mode == ABSL))
    {
      char clear[] = "clrw";
      if (TOLOWER (*instring) != 'm')
	memcpy (clear, "tst", 3);
      clear[3] = pdot ? TOLOWER (pdot[1]) : 'w';
      if (clear[3] == 'b' || clear[3] == 'w' || clear[3] == 'l')
	{
	  opcode = str_hash_find (op_hash, clear);
	  the_ins.operands[0] = the_ins.operands[1];
	  opsfound = 1;
	}
    }
#endif

  /* This ugly hack is to support the floating pt opcodes in their
     standard form.  Essentially, we fake a first entry of type COP#1 */
  if (opcode->m_operands[0] == 'I')
    {
      int n;

      for (n = opsfound; n > 0; --n)
	the_ins.operands[n] = the_ins.operands[n - 1];

      memset (&the_ins.operands[0], '\0', sizeof (the_ins.operands[0]));
      the_ins.operands[0].mode = CONTROL;
      the_ins.operands[0].reg = m68k_float_copnum;
      opsfound++;
    }

  /* We've got the operands.  Find an opcode that'll accept them.  */
  for (losing = 0;;)
    {
      /* If we didn't get the right number of ops, or we have no
	 common model with this pattern then reject this pattern.  */

      ok_arch |= opcode->m_arch;
      if (opsfound != opcode->m_opnum
	  || ((opcode->m_arch & current_architecture) == 0))
	++losing;
      else
	{
	  int i;

	  /* Make a copy of the operands of this insn so that
	     we can modify them safely, should we want to.  */
	  gas_assert (opsfound <= (int) ARRAY_SIZE (operands_backup));
	  for (i = 0; i < opsfound; i++)
	    operands_backup[i] = the_ins.operands[i];

	  for (s = opcode->m_operands, opP = &operands_backup[0];
	       *s && !losing;
	       s += 2, opP++)
	    {
	      /* Warning: this switch is huge! */
	      /* I've tried to organize the cases into this order:
		 non-alpha first, then alpha by letter.  Lower-case
		 goes directly before uppercase counterpart.  */
	      /* Code with multiple case ...: gets sorted by the lowest
		 case ... it belongs to.  I hope this makes sense.  */
	      switch (*s)
		{
		case '!':
		  switch (opP->mode)
		    {
		    case IMMED:
		    case DREG:
		    case AREG:
		    case FPREG:
		    case CONTROL:
		    case AINC:
		    case ADEC:
		    case REGLST:
		      losing++;
		      break;
		    default:
		      break;
		    }
		  break;

		case '<':
		  switch (opP->mode)
		    {
		    case DREG:
		    case AREG:
		    case FPREG:
		    case CONTROL:
		    case IMMED:
		    case ADEC:
		    case REGLST:
		      losing++;
		      break;
		    default:
		      break;
		    }
		  break;

		case '>':
		  switch (opP->mode)
		    {
		    case DREG:
		    case AREG:
		    case FPREG:
		    case CONTROL:
		    case IMMED:
		    case AINC:
		    case REGLST:
		      losing++;
		      break;
		    case ABSL:
		      break;
		    default:
		      if (opP->reg == PC
			  || opP->reg == ZPC)
			losing++;
		      break;
		    }
		  break;

		case 'm':
		  switch (opP->mode)
		    {
		    case DREG:
		    case AREG:
		    case AINDR:
		    case AINC:
		    case ADEC:
		      break;
		    default:
		      losing++;
		    }
		  break;

		case 'n':
		  switch (opP->mode)
		    {
		    case DISP:
		      break;
		    default:
		      losing++;
		    }
		  break;

		case 'o':
		  switch (opP->mode)
		    {
		    case BASE:
		    case ABSL:
		    case IMMED:
		      break;
		    default:
		      losing++;
		    }
		  break;

		case 'p':
		  switch (opP->mode)
		    {
		    case DREG:
		    case AREG:
		    case AINDR:
		    case AINC:
		    case ADEC:
		      break;
		    case DISP:
		      if (opP->reg == PC || opP->reg == ZPC)
			losing++;
		      break;
		    default:
		      losing++;
		    }
		  break;

		case 'q':
		  switch (opP->mode)
		    {
		    case DREG:
		    case AINDR:
		    case AINC:
		    case ADEC:
		      break;
		    case DISP:
		      if (opP->reg == PC || opP->reg == ZPC)
			losing++;
		      break;
		    default:
		      losing++;
		      break;
		    }
		  break;

		case 'v':
		  switch (opP->mode)
		    {
		    case DREG:
		    case AINDR:
		    case AINC:
		    case ADEC:
		    case ABSL:
		      break;
		    case DISP:
		      if (opP->reg == PC || opP->reg == ZPC)
			losing++;
		      break;
		    default:
		      losing++;
		      break;
		    }
		  break;

		case '#':
		  if (opP->mode != IMMED)
		    losing++;
		  else if (s[1] == 'b'
			   && ! isvar (&opP->disp)
			   && (opP->disp.exp.X_op != O_constant
			       || ! isbyte (opP->disp.exp.X_add_number)))
		    losing++;
		  else if (s[1] == 'B'
			   && ! isvar (&opP->disp)
			   && (opP->disp.exp.X_op != O_constant
			       || ! issbyte (opP->disp.exp.X_add_number)))
		    losing++;
		  else if (s[1] == 'w'
			   && ! isvar (&opP->disp)
			   && (opP->disp.exp.X_op != O_constant
			       || ! isword (opP->disp.exp.X_add_number)))
		    losing++;
		  else if (s[1] == 'W'
			   && ! isvar (&opP->disp)
			   && (opP->disp.exp.X_op != O_constant
			       || ! issword (opP->disp.exp.X_add_number)))
		    losing++;
		  else if (s[1] == 'K'
			   && (opP->disp.exp.X_op != O_constant
			       || (valueT) opP->disp.exp.X_add_number > 0xfff))
		    losing++;
		  break;

		case '^':
		case 'T':
		  if (opP->mode != IMMED)
		    losing++;
		  break;

		case '$':
		  if (opP->mode == AREG
		      || opP->mode == CONTROL
		      || opP->mode == FPREG
		      || opP->mode == IMMED
		      || opP->mode == REGLST
		      || (opP->mode != ABSL
			  && (opP->reg == PC
			      || opP->reg == ZPC)))
		    losing++;
		  break;

		case '%':
		  if (opP->mode == CONTROL
		      || opP->mode == FPREG
		      || opP->mode == REGLST
		      || opP->mode == IMMED
		      || (opP->mode != ABSL
			  && (opP->reg == PC
			      || opP->reg == ZPC)))
		    losing++;
		  break;

		case '&':
		  switch (opP->mode)
		    {
		    case DREG:
		    case AREG:
		    case FPREG:
		    case CONTROL:
		    case IMMED:
		    case AINC:
		    case ADEC:
		    case REGLST:
		      losing++;
		      break;
		    case ABSL:
		      break;
		    default:
		      if (opP->reg == PC
			  || opP->reg == ZPC)
			losing++;
		      break;
		    }
		  break;

		case '*':
		  if (opP->mode == CONTROL
		      || opP->mode == FPREG
		      || opP->mode == REGLST)
		    losing++;
		  break;

		case '+':
		  if (opP->mode != AINC)
		    losing++;
		  break;

		case '-':
		  if (opP->mode != ADEC)
		    losing++;
		  break;

		case '/':
		  switch (opP->mode)
		    {
		    case AREG:
		    case CONTROL:
		    case FPREG:
		    case AINC:
		    case ADEC:
		    case IMMED:
		    case REGLST:
		      losing++;
		      break;
		    default:
		      break;
		    }
		  break;

		case ';':
		  switch (opP->mode)
		    {
		    case AREG:
		    case CONTROL:
		    case FPREG:
		    case REGLST:
		      losing++;
		      break;
		    default:
		      break;
		    }
		  break;

		case '?':
		  switch (opP->mode)
		    {
		    case AREG:
		    case CONTROL:
		    case FPREG:
		    case AINC:
		    case ADEC:
		    case IMMED:
		    case REGLST:
		      losing++;
		      break;
		    case ABSL:
		      break;
		    default:
		      if (opP->reg == PC || opP->reg == ZPC)
			losing++;
		      break;
		    }
		  break;

		case '@':
		  switch (opP->mode)
		    {
		    case AREG:
		    case CONTROL:
		    case FPREG:
		    case IMMED:
		    case REGLST:
		      losing++;
		      break;
		    default:
		      break;
		    }
		  break;

		case '~':	/* For now! (JF FOO is this right?) */
		  switch (opP->mode)
		    {
		    case DREG:
		    case AREG:
		    case CONTROL:
		    case FPREG:
		    case IMMED:
		    case REGLST:
		      losing++;
		      break;
		    case ABSL:
		      break;
		    default:
		      if (opP->reg == PC
			  || opP->reg == ZPC)
			losing++;
		      break;
		    }
		  break;

		case '3':
		  if (opP->mode != CONTROL
		      || (opP->reg != TT0 && opP->reg != TT1))
		    losing++;
		  break;

		case 'A':
		  if (opP->mode != AREG)
		    losing++;
		  break;

		case 'a':
		  if (opP->mode != AINDR)
		    ++losing;
		  break;

		case '4':
		  if (opP->mode != AINDR && opP->mode != AINC && opP->mode != ADEC
		      && (opP->mode != DISP
			   || (!(opP->reg >= ADDR0 && opP->reg <= ADDR7) &&
			       !(opP->reg >= ADDR8 && opP->reg <= ADDR15))))
		    ++losing;
		  break;

		case 'B':	/* FOO */
		  if (opP->mode != ABSL
		      || (flag_long_jumps
			  && startswith (instring, "jbsr")))
		    losing++;
		  break;

                case 'b':
                  switch (opP->mode)
                    {
                    case IMMED:
                    case ABSL:
                    case AREG:
                    case FPREG:
                    case CONTROL:
                    case POST:
                    case PRE:
                    case REGLST:
		      losing++;
		      break;
		    default:
		      break;
                    }
                  break;

		case 'C':
		  if (opP->mode != CONTROL || opP->reg != CCR)
		    losing++;
		  break;

		case 'd':
		  if (opP->mode != DISP
			   || (!(opP->reg >= ADDR0 && opP->reg <= ADDR7) &&
			       !(opP->reg >= ADDR8 && opP->reg <= ADDR15)))
		    losing++;
		  break;

		case 'D':
		  if (opP->mode != DREG)
		    losing++;
		  break;

		case 'E':
		  if (opP->reg != ACC)
		    losing++;
		  break;

		case 'e':
		  if (opP->reg != ACC && opP->reg != ACC1
		      && opP->reg != ACC2 && opP->reg != ACC3)
		    losing++;
		  break;

		case 'F':
		  if (opP->mode != FPREG)
		    losing++;
		  break;

		case 'G':
		  if (opP->reg != MACSR)
		    losing++;
		  break;

		case 'g':
		  if (opP->reg != ACCEXT01 && opP->reg != ACCEXT23)
		    losing++;
		  break;

		case 'H':
		  if (opP->reg != MASK)
		    losing++;
		  break;

		case 'I':
		  if (opP->mode != CONTROL
		      || opP->reg < COP0
		      || opP->reg > COP7)
		    losing++;
		  break;

		case 'i':
		  if (opP->mode != LSH && opP->mode != RSH)
		    losing++;
		  break;

		case 'J':
		  if (opP->mode != CONTROL
		      || opP->reg < USP
		      || opP->reg > last_movec_reg
		      || !control_regs)
		    losing++;
		  else
		    {
		      const enum m68k_register *rp;

		      for (rp = control_regs; *rp; rp++)
			{
			  if (*rp == opP->reg)
			    break;
			  /* In most CPUs RAMBAR refers to control reg
	     	 	     c05 (RAMBAR1), but a few CPUs have it
	     	 	     refer to c04 (RAMBAR0).  */
			  else if (*rp == RAMBAR_ALT && opP->reg == RAMBAR)
			    {
			      opP->reg = RAMBAR_ALT;
			      break;
			    }
			}
		      if (*rp == 0)
			losing++;
		    }
		  break;

		case 'k':
		  if (opP->mode != IMMED)
		    losing++;
		  break;

		case 'l':
		case 'L':
		  if (opP->mode == DREG
		      || opP->mode == AREG
		      || opP->mode == FPREG)
		    {
		      if (s[1] == '8')
			losing++;
		      else
			{
			  switch (opP->mode)
			    {
			    case DREG:
			      opP->mask = 1 << (opP->reg - DATA0);
			      break;
			    case AREG:
			      opP->mask = 1 << (opP->reg - ADDR0 + 8);
			      break;
			    case FPREG:
			      opP->mask = 1 << (opP->reg - FP0 + 16);
			      break;
			    default:
			      abort ();
			    }
			  opP->mode = REGLST;
			}
		    }
		  else if (opP->mode == CONTROL)
		    {
		      if (s[1] != '8')
			losing++;
		      else
			{
			  switch (opP->reg)
			    {
			    case FPI:
			      opP->mask = 1 << 24;
			      break;
			    case FPS:
			      opP->mask = 1 << 25;
			      break;
			    case FPC:
			      opP->mask = 1 << 26;
			      break;
			    default:
			      losing++;
			      break;
			    }
			  opP->mode = REGLST;
			}
		    }
		  else if (opP->mode != REGLST)
		    losing++;
		  else if (s[1] == '8' && (opP->mask & 0x0ffffff) != 0)
		    losing++;
		  else if (s[1] == '3' && (opP->mask & 0x7000000) != 0)
		    losing++;
		  break;

		case 'M':
		  if (opP->mode != IMMED)
		    losing++;
		  else if (opP->disp.exp.X_op != O_constant
			   || ! issbyte (opP->disp.exp.X_add_number))
		    losing++;
		  else if ((!m68k_quick
#ifdef TE_AMIGA
			    || amiga_no_moveq
#endif
			    )
			   && instring[3] != 'q'
			   && instring[4] != 'q')
		    losing++;
		  break;

		case 'O':
		  if (opP->mode != DREG
		      && opP->mode != IMMED
		      && opP->mode != ABSL)
		    losing++;
		  break;

		case 'Q':
		  if (opP->mode != IMMED)
		    losing++;
#ifdef TE_AMIGA
		  /* Only explicit quick arithmetic and shift/rotate counts
		     have a fixed encoding before a forward EQU or label
		     difference is known.  */
		  else if (amiga_mot && s[1] == 'd'
			   && (amiga_pending_count (opP->disp.exp.X_op)
			       || (opP->disp.exp.X_op == O_symbol
				   && !S_IS_DEFINED (opP->disp.exp.X_add_symbol)))
			   && (startswith (instring, "addq")
			       || startswith (instring, "subq")
			       || (!startswith (instring, "add")
				   && !startswith (instring, "sub"))))
		    break;
#endif
		  else if (opP->disp.exp.X_op != O_constant
			   || TRUNC (opP->disp.exp.X_add_number) - 1 > 7)
		    losing++;
		  else if ((!m68k_quick
#ifdef TE_AMIGA
			    || amiga_no_addq
#endif
			    )
			   && (startswith (instring, "add")
			       || startswith (instring, "sub"))
			   && instring[3] != 'q')
		    losing++;
		  break;

		case 'R':
		  if (opP->mode != DREG && opP->mode != AREG)
		    losing++;
		  break;

		case 'r':
		  if (opP->mode != AINDR
		      && (opP->mode != BASE
			  || (opP->reg != 0
			      && opP->reg != ZADDR0)
			  || opP->disp.exp.X_op != O_absent
			  || ((opP->index.reg < DATA0
			       || opP->index.reg > DATA7)
			      && (opP->index.reg < ADDR0
				  || opP->index.reg > ADDR7))
			  || opP->index.size != SIZE_UNSPEC
			  || opP->index.scale != 1))
		    losing++;
		  break;

		case 's':
		  if (opP->mode != CONTROL
		      || ! (opP->reg == FPI
			    || opP->reg == FPS
			    || opP->reg == FPC))
		    losing++;
		  break;

		case 'S':
		  if (opP->mode != CONTROL || opP->reg != SR)
		    losing++;
		  break;

		case 't':
		  if (opP->mode != IMMED)
		    losing++;
		  else if (opP->disp.exp.X_op != O_constant
			   || TRUNC (opP->disp.exp.X_add_number) > 7)
		    losing++;
		  break;

		case 'U':
		  if (opP->mode != CONTROL || opP->reg != USP)
		    losing++;
		  break;

		case 'x':
		  if (opP->mode != IMMED)
		    losing++;
		  else if (opP->disp.exp.X_op != O_constant
			   || (TRUNC (opP->disp.exp.X_add_number) != 0xffffffff
			       && TRUNC (opP->disp.exp.X_add_number) - 1 > 6))
		    losing++;
		  break;

		case 'j':
		  if (opP->mode != IMMED)
		    losing++;
		  else if (opP->disp.exp.X_op != O_constant
			   || TRUNC (opP->disp.exp.X_add_number) - 1 > 7)
		    losing++;
		  break;

		case 'K':
		  if (opP->mode != IMMED)
		    losing++;
		  else if (opP->disp.exp.X_op != O_constant
			   || TRUNC (opP->disp.exp.X_add_number) > 511)
		    losing++;
		  break;

		  /* JF these are out of order.  We could put them
		     in order if we were willing to put up with
		     bunches of #ifdef m68851s in the code.

		     Don't forget that you need these operands
		     to use 68030 MMU instructions.  */
#ifndef NO_68851
		  /* Memory addressing mode used by pflushr.  */
		case '|':
		  if (opP->mode == CONTROL
		      || opP->mode == FPREG
		      || opP->mode == DREG
		      || opP->mode == AREG
		      || opP->mode == REGLST)
		    losing++;
		  /* We should accept immediate operands, but they
                     supposedly have to be quad word, and we don't
                     handle that.  I would like to see what a Motorola
                     assembler does before doing something here.  */
		  if (opP->mode == IMMED)
		    losing++;
		  break;

		case 'f':
		  if (opP->mode != CONTROL
		      || (opP->reg != SFC && opP->reg != DFC))
		    losing++;
		  break;

		case '0':
		  if (opP->mode != CONTROL || opP->reg != TC)
		    losing++;
		  break;

		case '1':
		  if (opP->mode != CONTROL || opP->reg != AC)
		    losing++;
		  break;

		case '2':
		  if (opP->mode != CONTROL
		      || (opP->reg != CAL
			  && opP->reg != VAL
			  && opP->reg != SCC))
		    losing++;
		  break;

		case 'V':
		  if (opP->mode != CONTROL
		      || opP->reg != VAL)
		    losing++;
		  break;

		case 'W':
		  if (opP->mode != CONTROL
		      || (opP->reg != DRP
			  && opP->reg != SRP
			  && opP->reg != CRP))
		    losing++;
		  break;

		case 'w':
		  switch (opP->mode)
		    {
		      case IMMED:
		      case ABSL:
		      case AREG:
		      case DREG:
		      case FPREG:
		      case CONTROL:
		      case POST:
		      case PRE:
		      case REGLST:
			losing++;
			break;
		      default:
			break;
		    }
		  break;

		case 'X':
		  if (opP->mode != CONTROL
		      || (!(opP->reg >= BAD && opP->reg <= BAD + 7)
			  && !(opP->reg >= BAC && opP->reg <= BAC + 7)))
		    losing++;
		  break;

		case 'Y':
		  if (opP->mode != CONTROL || opP->reg != PSR)
		    losing++;
		  break;

		case 'Z':
		  if (opP->mode != CONTROL || opP->reg != PCSR)
		    losing++;
		  break;
#endif
		case 'c':
		  if (opP->mode != CONTROL
		      || (opP->reg != NC
			  && opP->reg != IC
			  && opP->reg != DC
			  && opP->reg != BC))
		    losing++;
		  break;

		case '_':
		  if (opP->mode != ABSL)
		    ++losing;
		  break;

		case 'u':
		  if (opP->reg < DATA0L || opP->reg > ADDR7U)
		    losing++;
		  /* FIXME: kludge instead of fixing parser:
                     upper/lower registers are *not* CONTROL
                     registers, but ordinary ones.  */
		  if ((opP->reg >= DATA0L && opP->reg <= DATA7L)
		      || (opP->reg >= DATA0U && opP->reg <= DATA7U))
		    opP->mode = DREG;
		  else
		    opP->mode = AREG;
		  break;

		 case 'y':
		   if (!(opP->mode == AINDR
			 || (opP->mode == DISP
			     && !(opP->reg == PC || opP->reg == ZPC))))
		     losing++;
		   break;

		 case 'z':
		   if (!(opP->mode == AINDR || opP->mode == DISP))
		     losing++;
		   break;

		default:
		  abort ();
		}

	      if (losing)
		break;
	    }

	  /* Since we have found the correct instruction, copy
	     in the modifications that we may have made.  */
	  if (!losing)
	    for (i = 0; i < opsfound; i++)
	      the_ins.operands[i] = operands_backup[i];
	}

      if (!losing)
	break;

      opcode = opcode->m_next;

      if (!opcode)
	{
	  if (ok_arch
	      && !(ok_arch & current_architecture))
	    {
	      const struct m68k_cpu *cpu;
	      int any = 0;
	      size_t space = 400;
	      char *buf = XNEWVEC (char, space + 1);
	      size_t len;
	      int paren = 1;

	      the_ins.error = buf;
	      /* Make sure there's a NUL at the end of the buffer -- strncpy
		 won't write one when it runs out of buffer.  */
	      buf[space] = 0;
#define APPEND(STRING) \
  (strncpy (buf, STRING, space), len = strlen (buf), buf += len, space -= len)

	      APPEND (_("invalid instruction for this architecture; needs "));
	      switch (ok_arch)
		{
		case mcfisa_a:
		  APPEND ("ColdFire ISA_A");
		  break;
		case mcfhwdiv:
		  APPEND ("ColdFire ");
		  APPEND (_("hardware divide"));
		  break;
		case mcfisa_aa:
		  APPEND ("ColdFire ISA_A+");
		  break;
		case mcfisa_b:
		  APPEND ("ColdFire ISA_B");
		  break;
		case mcfisa_c:
		  APPEND ("ColdFire ISA_C");
		  break;
		case cfloat:
		  APPEND ("ColdFire fpu");
		  break;
		case mfloat:
		  APPEND ("M68K fpu");
		  break;
		case mmmu:
		  APPEND ("M68K mmu");
		  break;
		case m68020up:
		  APPEND ("68020 ");
		  APPEND (_("or higher"));
		  break;
		case m68000up:
		  APPEND ("68000 ");
		  APPEND (_("or higher"));
		  break;
		case m68010up:
		  APPEND ("68010 ");
		  APPEND (_("or higher"));
		  break;
		default:
		  paren = 0;
		}
	      if (paren)
		APPEND (" (");

	      for (cpu = m68k_cpus; cpu->name; cpu++)
		if (!cpu->alias && (cpu->arch & ok_arch))
		  {
		    const struct m68k_cpu *alias;
		    int seen_master = 0;

		    if (any)
		      APPEND (", ");
		    any = 0;
		    APPEND (cpu->name);
		    for (alias = cpu; alias != m68k_cpus; alias--)
		      if (alias[-1].alias >= 0)
			break;
		    for (; !seen_master || alias->alias > 0; alias++)
			{
			  if (!alias->alias)
			    seen_master = 1;
			  else
			    {
			      if (any)
				APPEND (", ");
			      else
				APPEND (" [");
			      APPEND (alias->name);
			      any = 1;
			    }
			}
		    if (any)
		      APPEND ("]");
		    any = 1;
		  }
	      if (paren)
		APPEND (")");
#undef APPEND
	      if (!space)
		{
		  /* We ran out of space, so replace the end of the list
		     with ellipsis.  */
		  buf -= 4;
		  while (is_whitespace (*buf))
		    buf--;
		  strcpy (buf, " ...");
		}
	    }
	  else
	    the_ins.error = _("operands mismatch");
	  return;
	}

      losing = 0;
    }

  /* Now assemble it.  */
  the_ins.args = opcode->m_operands;
  the_ins.numargs = opcode->m_opnum;
  the_ins.numo = opcode->m_codenum;
  the_ins.opcode[0] = getone (opcode);
  the_ins.opcode[1] = gettwo (opcode);

#ifdef TE_AMIGA
  /* Pre-020 address registers only allow a signed word displacement.
     MOVEA and ADDA preserve the condition codes just like LEA.  */
  if (amiga_mot && amiga_optimize && !amiga_native_phx
      && (unsigned short) the_ins.opcode[0] == 0x41c0
      && cpu_of_arch (current_architecture) < m68020
      && !arch_coldfire_p (current_architecture)
      && the_ins.operands[0].mode == DISP
      && the_ins.operands[0].reg >= ADDR0
      && the_ins.operands[0].reg <= ADDR7
      && the_ins.operands[0].disp.size == SIZE_UNSPEC
      && the_ins.operands[0].disp.exp.X_op == O_constant
      && !issword (the_ins.operands[0].disp.exp.X_add_number))
    {
      unsigned int src = the_ins.operands[0].reg - ADDR0;
      unsigned int dest = the_ins.operands[1].reg - ADDR0;
      offsetT offset = the_ins.operands[0].disp.exp.X_add_number;
      uint32_t value = offset;

      if (offset < INT32_MIN || (offset > 0 && (valueT) offset > UINT32_MAX))
	{
	  the_ins.error = _("LEA displacement exceeds 32 bits");
	  return;
	}
      as_warn (_("LEA displacement out of range, expanding to address arithmetic"));
      the_ins.numo = 0;
      if (src != dest)
	addword (0x2048 | (dest << 9) | src);
      addword (0xd1fc | (dest << 9));
      addword (value >> 16);
      addword (value & 0xffff);
      return;
    }
#endif

  {
    // 68080 support
    int k;
    int bank = 0xf7100;
    for (k = 0, opP = &the_ins.operands[0]; k < opsfound; ++k, ++opP) {
	bank |= (int)opP->bank << (2 - k*2);
    }
    if (bank != 0xf7100)
      {
	/* For a single operand instruction, both AA and BB should be the same. */
	if (opsfound == 1)
	  bank |= (bank >> 2) & 3;
	the_ins.bank = bank;
      } else
	the_ins.bank = 0;

  for (s = the_ins.args, opP = &the_ins.operands[0]; *s; s += 2, opP++)
    {
      int have_disp = 0;
      int use_pl = 0;

      /* This switch is a doozy.
	 Watch the first step; it's a big one! */
#ifdef TE_AMIGA
      /* Save the logical register order before reversing a predecrement mask.  */
      if (amiga_movem_regs && (*s == 'l' || *s == 'L') && s[1] == 'w')
	{
	  S_SET_VALUE (amiga_movem_regs, opP->mask);
	  if (amiga_movem_bytes)
	    S_SET_VALUE (amiga_movem_bytes,
			 __builtin_popcount (opP->mask)
			 * ((the_ins.opcode[0] & 0x40) ? 4 : 2));
	}
#endif
      switch (s[0])
	{

	case '*':
	case '~':
	case '%':
	case ';':
	case '@':
	case '!':
	case '&':
	case '$':
	case '?':
	case '/':
	case '<':
	case '>':
	case 'b':
	case 'm':
	case 'n':
	case 'o':
	case 'p':
	case 'q':
	case 'v':
	case 'w':
	case 'y':
	case 'z':
	case '4':
#ifndef NO_68851
	case '|':
#endif
#ifdef TE_AMIGA
	  if (opP->reg == PC && (opP->mode == DISP || opP->mode == BASE
				 || opP->mode == PRE || opP->mode == POST))
	    the_ins.pc_operand = true;
#endif
	  switch (opP->mode)
	    {
	    case IMMED:
	      tmpreg = 0x3c;	/* 7.4 */
	      if (strchr ("bwl", s[1]))
		nextword = get_num (&opP->disp, 90);
	      else
		nextword = get_num (&opP->disp, 0);
	      if (isvar (&opP->disp))
		add_fix (s[1], &opP->disp, 0, 0, opP->disp.baserel);
	      switch (s[1])
		{
		case 'b':
		  if (!isbyte (nextword))
		    opP->error = _("operand out of range");
		  addword (nextword & 0xff); /* G.Nikl: clear upper byte */
		  baseo = 0;
		  break;
		case 'w':
		  if (!isword (nextword))
		    opP->error = _("operand out of range");
		  addword (nextword);
		  baseo = 0;
		  break;
		case 'W':
		  if (!issword (nextword))
		    opP->error = _("operand out of range");
		  addword (nextword);
		  baseo = 0;
		  break;
		case 'l':
		  addword (nextword >> 16);
		  addword (nextword);
		  baseo = 0;
		  break;

		case 'f':
		  baseo = 2;
		  outro = 8;
		  break;
		case 'F':
		  baseo = 4;
		  outro = 11;
		  break;
		case 'x':
		  baseo = 6;
		  outro = 15;
		  break;
		case 'p':
		  if (op (&opP->disp) == O_big && offs (&opP->disp) <= 0)
		    {
		      if (!gen_to_packed (words))
			opP->error = _("operand out of range");
		      for (wordp = words; wordp < words + 6; wordp++)
			addword (*wordp);
		      baseo = 0;
		      break;
		    }
		  baseo = 6;
		  outro = -1;
		  break;
		default:
		  abort ();
		}
	      if (!baseo)
		break;

	      /* We gotta put out some float.  */
#ifdef TE_AMIGA
	      /* Convert integer expressions to the requested FP
		 format, while radix-prefixed literals specify raw bits.  */
	      if (amiga_mot && !the_ins.raw_fp_immediate
		  && op (&opP->disp) == O_constant)
		{
		  char number[32], bytes[16];
		  int length;
		  char *saved = input_line_pointer;
		  snprintf (number, sizeof (number), "%" PRId64 ".0",
			    (int64_t) offs (&opP->disp));
		  input_line_pointer = number;
		  const char *error = md_atof (baseo == 2 ? 'f'
					       : baseo == 4 ? 'd'
					       : baseo == 6 ? 'p' : 'x',
					       bytes, &length);
		  input_line_pointer = saved;
		  if (error)
		    opP->error = error;
		  else
		    for (int i = 0; i < length; i += 2)
		      addword (bfd_getb16 (bytes + i));
		  break;
		}
#endif
	      if (op (&opP->disp) != O_big)
		{
		  valueT val;
		  int gencnt;

#ifdef TE_AMIGA
		  if (amiga_mot && op (&opP->disp) != O_constant)
		    {
		      opP->error = _("floating-point immediate must be constant");
		      break;
		    }
#endif
		  /* Can other cases happen here?  */
		  if (op (&opP->disp) != O_constant)
		    abort ();

		  val = (valueT) offs (&opP->disp);
		  gencnt = 0;
		  do
		    {
		      generic_bignum[gencnt] = (LITTLENUM_TYPE) val;
		      val >>= LITTLENUM_NUMBER_OF_BITS;
		      ++gencnt;
		    }
		  while (val != 0);
		  offs (&opP->disp) = gencnt;
		}
	      if (offs (&opP->disp) > 0)
		{
		  if (offs (&opP->disp) > baseo)
		    {
		      as_warn (_("Bignum too big for %c format; truncated"),
			       s[1]);
		      offs (&opP->disp) = baseo;
		    }
		  baseo -= offs (&opP->disp);
		  while (baseo--)
		    addword (0);
		  for (wordp = generic_bignum + offs (&opP->disp) - 1;
		       offs (&opP->disp)--;
		       --wordp)
		    addword (*wordp);
		  break;
		}
#ifdef TE_AMIGA
	      if (amiga_native_phx && outro == 15)
		{
		  char extended[12];
		  uint64_t bits = 0;
		  gen_to_words (words, 4, 11);
		  for (int i = 0; i < 4; ++i)
		    bits = (bits << 16) | words[i];
		  amiga_extend_double (bits, extended);
		  for (int i = 0; i < 12; i += 2)
		    addword (bfd_getb16 (extended + i));
		  break;
		}
#endif
	      /* The precision of an extended number doesn't count the gap
		 after its exponent.  */
	      gen_to_words (words, outro == 15 ? 5 : baseo, (long) outro);
	      for (wordp = words; baseo--; wordp++)
		addword (*wordp);
	      break;
	    case DREG:
	      tmpreg = opP->reg - DATA;	/* 0.dreg */
	      break;
	    case AREG:
	      tmpreg = 0x08 + opP->reg - ADDR;	/* 1.areg */
	      break;
	    case AINDR:
	      tmpreg = 0x10 + opP->reg - ADDR;	/* 2.areg */
	      break;
	    case ADEC:
	      tmpreg = 0x20 + opP->reg - ADDR;	/* 4.areg */
	      break;
	    case AINC:
	      tmpreg = 0x18 + opP->reg - ADDR;	/* 3.areg */
	      break;
	    case DISP:

	      nextword = get_num (&opP->disp, 90);
#ifdef TE_AMIGA
	      if (amiga_pc_target (opP))
		nextword = 0;
	      /* For label-base(An) let the fixup check the displacement.  */
	      else if (amiga_org && amiga_fixed_origin () && flag_short_refs
		       && opP->disp.size == SIZE_UNSPEC
		       && op (&opP->disp) == O_symbol && !issword (nextword))
		nextword = 0;
	      if (amiga_mot && amiga_optimize && !amiga_opt_zero
		  && (the_ins.nfrag == 0
		      || (the_ins.nfrag == 1
			  && (the_ins.source_disp
			      || (!amiga_devpac && !amiga_native_phx
				  && !amiga_genam
				  && (the_ins.fragb[0].fragty == TAB (AMIGA_ABS, SZ_UNDEF)
				      || the_ins.fragb[0].fragty == TAB (ABSTOPCREL, SZ_UNDEF)
				      || the_ins.fragb[0].fragty == TAB (PCREL1632, SZ_UNDEF))))
			  && s[1] == 'd' && opP == &the_ins.operands[1]))
		  && (s[1] == 'd'
		      || (amiga_low_ea_destination (the_ins.opcode[0])
			  && opP == &the_ins.operands[1])
		      /* All other instructions keep their only effective
			 address in the low bits of the first word.  */
		      || !amiga_native_phx
		      || (opP == the_ins.operands
			  && ((the_ins.opcode[0] >= 0x1000
			       && the_ins.opcode[0] < 0x4000)
			      || (the_ins.opcode[0] & 0xf100) == 0x9000
			      || (the_ins.opcode[0] & 0xf100) == 0xb000
			      || (the_ins.opcode[0] & 0xf100) == 0xd000
			      || (the_ins.opcode[0] & 0xf0c0) == 0xd0c0
			      || (the_ins.opcode[0] & 0xff80) == 0x4c80
			      || (the_ins.opcode[0] & 0xff80) == 0x4e80
			      || (the_ins.opcode[0] & 0xff00) == 0x4a00
			      || (the_ins.opcode[0] & 0xff00) == 0x4200
			      || (the_ins.opcode[0] & 0xf1c0) == 0x41c0
			      || (the_ins.opcode[0] & 0xf0c0) == 0x50c0)))
		  && opP->reg >= ADDR0 && opP->reg <= ADDR7
		  && opP->disp.size == SIZE_UNSPEC
		  && (op (&opP->disp) == O_subtract
		      || (flag_short_refs && (op (&opP->disp) == O_symbol
				      || op (&opP->disp) == O_add
				      || op (&opP->disp) == O_multiply)))
		  && (offs (&opP->disp) == 0
		      || (op (&opP->disp) == O_subtract && !amiga_devpac
			  && !amiga_native_phx && !amiga_genam)
		      || ((the_ins.opcode[0] & 0xf1c0) == 0x41c0
			  && op (&opP->disp) == O_symbol)))
		{
		  if (op (&opP->disp) == O_symbol && opP->reg == amiga_near_reg)
		    opP->disp.baserel = 1;
		  /* A zero EQU can remove the immediate as well as the
		     displacement. Keep a single word pending until layout.  */
		  if (opP == &the_ins.operands[1] && the_ins.nrel == 1
		      && the_ins.numo == 2 && the_ins.reloc[0].n == 2
		      && the_ins.reloc[0].wid == 'w'
		      && the_ins.reloc[0].exp.X_op == O_symbol
		      && !the_ins.reloc[0].exp.X_add_number
		      && !the_ins.reloc[0].baserel && !the_ins.reloc[0].pcrel
		      && (((current_architecture & m68020up)
			   && (the_ins.opcode[0] & 0xf03f) == 0x303c)
			  || (!amiga_devpac && (the_ins.opcode[0] & 0xffc0) == 0x0c40)))
		    {
		      the_ins.word_immediate = the_ins.reloc[0].exp.X_add_symbol;
		      the_ins.numo = 1;
		      the_ins.nrel = 0;
		    }
		  if (opP == the_ins.operands)
		    the_ins.source_disp = true;
		  the_ins.low_ea = s[1] != 'd';
		  the_ins.disp_operand[the_ins.nfrag] = &opP->disp;
		  tmpreg = 0x28 + opP->reg - ADDR;
		  add_frag (op (&opP->disp) == O_multiply
			    || op (&opP->disp) == O_add
			    ? make_expr_symbol (&opP->disp.exp) : adds (&opP->disp),
			    offs (&opP->disp), TAB (AMIGA_DISP, SHORT));
		  break;
		}
	      /* A forward EQU in a Devpac MOVE can require a full
		 extension even when ordinary references default to words.  */
	      if (amiga_devpac && flag_short_refs
		  && (!the_ins.nfrag
		      || (the_ins.nfrag == 1 && the_ins.source_disp
			  && the_ins.fragb[0].fragty == TAB (AMIGA_BASE, SHORT)
			  && s[1] == 'd'))
		  && (current_architecture & m68020up)
		  && opP->reg >= ADDR0 && opP->reg <= ADDR7
		  && opP->reg != amiga_near_reg && !opP->disp.baserel
		  && opP->disp.size == SIZE_UNSPEC
		  && (op (&opP->disp) == O_symbol || op (&opP->disp) == O_subtract)
		  && ((the_ins.opcode[0] >= 0x1000 && the_ins.opcode[0] < 0x4000)
		      || (the_ins.opcode[0] & 0xf1c0) == 0x41c0))
		{
		  if (opP == the_ins.operands)
		    the_ins.source_disp = true;
		  tmpreg = 0x28 + opP->reg - ADDR;
		  bool diff = op (&opP->disp) == O_subtract;
		  add_frag (diff ? make_expr_symbol (&opP->disp.exp) : adds (&opP->disp),
			    diff ? 0 : offs (&opP->disp), TAB (AMIGA_BASE, SHORT));
		  break;
		}
	      if (amiga_mot && amiga_near_reg && opP->reg == amiga_near_reg
		  && isvar (&opP->disp))
		{
		  opP->disp.baserel = 1;
		  if (opP->disp.size == SIZE_UNSPEC)
		    opP->disp.size = SIZE_WORD;
		}
#endif

	      /* Convert mode 5 addressing with a zero offset into
		 mode 2 addressing to reduce the instruction size by a
		 word.  */
	      if (! isvar (&opP->disp)
#ifdef TE_AMIGA
		  && !amiga_no_zero_disp
#endif
		  && (nextword == 0)
		  && (opP->disp.size == SIZE_UNSPEC)
		  && (opP->reg >= ADDR0)
		  && (opP->reg <= ADDR7))
		{
		  tmpreg = 0x10 + opP->reg - ADDR; /* 2.areg */
		  break;
		}

	      if (opP->reg == PC
		  && ! isvar (&opP->disp)
		  && m68k_abspcadd)
		{
		  opP->disp.exp.X_op = O_symbol;
		  opP->disp.exp.X_add_symbol =
		    section_symbol (absolute_section);
		}

	      /* Force into index mode.  Hope this works.  */

	      /* We do the first bit for 32-bit displacements, and the
		 second bit for 16 bit ones.  It is possible that we
		 should make the default be WORD instead of LONG, but
		 I think that'd break GCC, so we put up with a little
		 inefficiency for the sake of working output.  */

	      if (!issword (nextword)
		  || (isvar (&opP->disp)
		      && ((opP->disp.size == SIZE_UNSPEC
			   && (flag_short_refs == 0
#ifdef TE_AMIGA
			       /* Even with short base offsets a local PC
				  displacement can exceed a signed word.  */
			       || (amiga_mot && opP->reg == PC
				   && op (&opP->disp) == O_symbol
				   && !the_ins.nfrag && s[1] != 'd')
			       || (opP->reg != PC
				   && amiga_program_label (&opP->disp))
#endif
			       )
			   && cpu_of_arch (current_architecture) >= m68020
			   && ! arch_coldfire_p (current_architecture))
			  || opP->disp.size == SIZE_LONG)))
		{
		  if (cpu_of_arch (current_architecture) < m68020
		      || arch_coldfire_p (current_architecture))
		    opP->error =
		      _("displacement too large for this architecture; needs 68020 or higher");
		  if (opP->reg == PC)
		    tmpreg = 0x3B;	/* 7.3 */
		  else
		    tmpreg = 0x30 + opP->reg - ADDR;	/* 6.areg */
		  if (isvar (&opP->disp))
		    {
		      if (opP->reg == PC)
			{
			  if (opP->disp.size == SIZE_LONG
#ifdef OBJ_ELF
			      /* If the displacement needs pic
				 relocation it cannot be relaxed.  */
			      || opP->disp.pic_reloc != pic_none
#endif
			      )
			    {
			      addword (0x0170);
			      add_fix ('l', &opP->disp, 1, 2, opP->disp.baserel);
			    }
			  else
			    {
			      add_frag (adds (&opP->disp),
					SEXT (offs (&opP->disp)),
					TAB (PCREL1632, SZ_UNDEF));
			      break;
			    }
			}
		      else
			{
			  addword (0x0170);
			  add_fix ('l', &opP->disp, 0, 0, opP->disp.baserel);
			}
		    }
		  else
		    addword (0x0170);
		  addword (nextword >> 16);
		}
	      else
		{
		  if (opP->reg == PC)
		    tmpreg = 0x3A;	/* 7.2 */
		  else
		    tmpreg = 0x28 + opP->reg - ADDR;	/* 5.areg */

		  if (isvar (&opP->disp))
		    {
		      if (opP->reg == PC)
			{
			  add_fix ('w', &opP->disp, 1, 0, opP->disp.baserel);
			}
		      else
			add_disp_fix (&opP->disp);
		    }
		}
	      addword (nextword);
	      break;

	    case POST:
	    case PRE:
	    case BASE:
	      nextword = 0;
#ifdef TE_AMIGA
	      /* In unoptimized memory-indirect operands an explicit zero
		 has a word field.  An omitted displacement has none.  */
	      if (amiga_mot && amiga_no_opt
		  && (opP->mode == PRE || opP->mode == POST))
		{
		  if (opP->disp.size == SIZE_UNSPEC
		      && op (&opP->disp) == O_constant && !offs (&opP->disp))
		    opP->disp.size = SIZE_WORD;
		  if (opP->odisp.size == SIZE_UNSPEC
		      && op (&opP->odisp) == O_constant && !offs (&opP->odisp))
		    opP->odisp.size = SIZE_WORD;
		}
#endif
	      baseo = get_num (&opP->disp, 90);
#ifdef TE_AMIGA
	      if (amiga_pc_target (opP))
		baseo = 0;
	      if (amiga_mot && amiga_near_reg && opP->reg == amiga_near_reg
		  && isvar (&opP->disp))
		opP->disp.baserel = 1;
#endif
	      if (opP->mode == POST || opP->mode == PRE)
		outro = get_num (&opP->odisp, 90);
	      /* Figure out the `addressing mode'.
		 Also turn on the BASE_DISABLE bit, if needed.  */
	      if (opP->reg == PC || opP->reg == ZPC)
		{
		  tmpreg = 0x3b;	/* 7.3 */
		  if (opP->reg == ZPC)
		    nextword |= 0x80;
		}
	      else if (opP->reg == 0)
		{
		  nextword |= 0x80;
		  tmpreg = 0x30;	/* 6.garbage */
		}
	      else if (opP->reg >= ZADDR0 && opP->reg <= ZADDR7)
		{
		  nextword |= 0x80;
		  tmpreg = 0x30 + opP->reg - ZADDR0;
		}
	      else
		tmpreg = 0x30 + opP->reg - ADDR;	/* 6.areg */

	      siz1 = opP->disp.size;
#ifdef TE_AMIGA
	      /* With no base register a symbolic inner address needs a
		 full absolute relocation.  The outer offset is independent.  */
	      if (amiga_mot && !m68k_rel32_from_cmdline
		  && (!opP->reg || (opP->reg >= ZADDR0 && opP->reg <= ZADDR7))
		  && siz1 == SIZE_UNSPEC
		  && (op (&opP->disp) == O_symbol || op (&opP->disp) == O_add)
		  && (opP->mode == PRE || opP->mode == POST || opP->mode == BASE))
		siz1 = SIZE_LONG;
	      if (siz1 == SIZE_UNSPEC && !m68k_rel32_from_cmdline
		  && opP->reg != PC && opP->reg != ZPC
		  && cpu_of_arch (current_architecture) >= m68020
		  && !arch_coldfire_p (current_architecture)
		  && amiga_program_label (&opP->disp))
		siz1 = SIZE_LONG;
#endif
	      if (opP->mode == POST || opP->mode == PRE)
		siz2 = opP->odisp.size;
	      else
		siz2 = SIZE_UNSPEC;

	      /* Index register stuff.  */
	      if (opP->index.reg != 0
		  && opP->index.reg >= DATA
		  && opP->index.reg <= ADDR7)
		{
		  nextword |= (opP->index.reg - DATA) << 12;

		  if (opP->index.size == SIZE_LONG
		      || (opP->index.size == SIZE_UNSPEC
			  && m68k_index_width_default == SIZE_LONG))
		    nextword |= 0x800;

		  if ((opP->index.scale != 1
		       && cpu_of_arch (current_architecture) < m68020)
		      || (opP->index.scale == 8
			  && (arch_coldfire_p (current_architecture)
                              && !arch_coldfire_fpu (current_architecture))))
		    {
		      opP->error =
			_("scale factor invalid on this architecture; needs cpu32 or 68020 or higher");
		    }

		  if (arch_coldfire_p (current_architecture)
		      && opP->index.size == SIZE_WORD)
		    opP->error = _("invalid index size for coldfire");

		  switch (opP->index.scale)
		    {
		    case 1:
		      break;
		    case 2:
		      nextword |= 0x200;
		      break;
		    case 4:
		      nextword |= 0x400;
		      break;
		    case 8:
		      nextword |= 0x600;
		      break;
		    default:
		      abort ();
		    }
		  /* IF it's simple,
		     GET US OUT OF HERE! */

		  /* Must be INDEX, with an index register.  Address
		     register cannot be ZERO-PC, and either :b was
		     forced, or we know it will fit.  For a 68000 or
		     68010, force this mode anyways, because the
		     larger modes aren't supported.  */
		  if (opP->mode == BASE
		      && ((opP->reg >= ADDR0
			   && opP->reg <= ADDR7)
			  || opP->reg == PC))
		    {
		      if (siz1 == SIZE_BYTE
			  || cpu_of_arch (current_architecture) < m68020
			  || arch_coldfire_p (current_architecture)
			  || (siz1 == SIZE_UNSPEC
			      && ! isvar (&opP->disp)
			      && issbyte (baseo)))
			{
 			  nextword += baseo & 0xff;
 			  addword (nextword);
 			  if (isvar (&opP->disp))
			    {
			      /* Do a byte relocation.  If it doesn't
				 fit (possible on m68000) let the
				 fixup processing complain later.  */
			      if (opP->reg == PC)
				add_fix ('B', &opP->disp, 1, 1, opP->disp.baserel);
			      else
				add_fix ('B', &opP->disp, 0, 0, opP->disp.baserel);
			    }
			  else if (siz1 != SIZE_BYTE)
			    {
			      if (siz1 != SIZE_UNSPEC)
				as_warn (_("Forcing byte displacement"));
			      if (! issbyte (baseo))
				opP->error = _("byte displacement out of range");
			    }

			  break;
			}
		      else if (siz1 == SIZE_UNSPEC
			       && opP->reg == PC
			       && isvar (&opP->disp)
			       && subs (&opP->disp) == NULL
#ifdef OBJ_ELF
			       /* If the displacement needs pic
				  relocation it cannot be relaxed.  */
			       && opP->disp.pic_reloc == pic_none
#endif
			       )
			{
			  /* The code in md_convert_frag_1 needs to be
                             able to adjust nextword.  Call frag_grow
                             to ensure that we have enough space in
                             the frag obstack to make all the bytes
                             contiguous.  */
			  frag_grow (14);
			  nextword += baseo & 0xff;
			  addword (nextword);
			  add_frag (adds (&opP->disp),
				    SEXT (offs (&opP->disp)),
				    TAB (PCINDEX, SZ_UNDEF));

			  break;
			}
		    }
		}
	      else
		{
		  nextword |= 0x40;	/* No index reg.  */
		  if (opP->index.reg >= ZDATA0
		      && opP->index.reg <= ZDATA7)
		    nextword |= (opP->index.reg - ZDATA0) << 12;
		  else if (opP->index.reg >= ZADDR0
			   && opP->index.reg <= ZADDR7)
		    nextword |= (opP->index.reg - ZADDR0 + 8) << 12;
		}

	      /* It isn't simple.  */

	      if (cpu_of_arch (current_architecture) < m68020
		  || arch_coldfire_p (current_architecture))
		opP->error =
		  _("invalid operand mode for this architecture; needs 68020 or higher");

	      nextword |= 0x100;
	      /* If the guy specified a width, we assume that it is
		 wide enough.  Maybe it isn't.  If so, we lose.  */
	      switch (siz1)
		{
		case SIZE_UNSPEC:
		  if (isvar (&opP->disp)
		      ? m68k_rel32
		      : ! issword (baseo))
		    {
		      siz1 = SIZE_LONG;
		      nextword |= 0x30;
		    }
		  else if (! isvar (&opP->disp) && baseo == 0)
		    nextword |= 0x10;
		  else
		    {
		      nextword |= 0x20;
		      siz1 = SIZE_WORD;
		    }
		  break;
		case SIZE_BYTE:
		  as_warn (_(":b not permitted; defaulting to :w"));
		  /* Fall through.  */
		case SIZE_WORD:
		  nextword |= 0x20;
		  break;
		case SIZE_LONG:
		  nextword |= 0x30;
		  break;
		}

	      /* Figure out inner displacement stuff.  */
	      if (opP->mode == POST || opP->mode == PRE)
		{
		  if (cpu_of_arch (current_architecture) & cpu32)
		    opP->error = _("invalid operand mode for this architecture; needs 68020 or higher");
		  switch (siz2)
		    {
		    case SIZE_UNSPEC:
		      if (isvar (&opP->odisp)
			  ? m68k_rel32
			  : ! issword (outro))
			{
			  siz2 = SIZE_LONG;
			  nextword |= 0x3;
			}
		      else if (! isvar (&opP->odisp) && outro == 0)
			nextword |= 0x1;
		      else
			{
			  nextword |= 0x2;
			  siz2 = SIZE_WORD;
			}
		      break;
		    case 1:
		      as_warn (_(":b not permitted; defaulting to :w"));
		      /* Fall through.  */
		    case 2:
		      nextword |= 0x2;
		      break;
		    case 3:
		      nextword |= 0x3;
		      break;
		    }
		  if (opP->mode == POST
		      && (nextword & 0x40) == 0)
		    nextword |= 0x04;
		}
	      addword (nextword);

#ifdef TE_AMIGA
	      int ext_word = the_ins.numo - 1;
	      /* The brief format uses the low byte of the extension.
		 Keep the full form until a forward offset becomes absolute.  */
	      if (amiga_mot && (amiga_optimize || amiga_devpac) && !amiga_native_phx
		  && (!the_ins.nfrag || (!amiga_devpac && !amiga_genam)
		      || (the_ins.nfrag == 1
			  && the_ins.fragb[0].fragty == TAB (AMIGA_INDEX, SHORT)))
		  && (opP->mode == BASE ? !(nextword & 0x40)
		      : (!amiga_devpac && !amiga_genam
			 && (opP->mode == PRE || opP->mode == POST)))
		  && opP->reg >= ADDR0 && opP->reg <= ADDR7
		  && siz1 == SIZE_WORD
		  && opP->disp.size == SIZE_UNSPEC && !opP->disp.baserel
		  && ((op (&opP->disp) == O_symbol && !S_IS_DEFINED (adds (&opP->disp)))
		      || op (&opP->disp) == O_subtract))
		{
		  bool diff = op (&opP->disp) == O_subtract;
		  add_frag (diff ? make_expr_symbol (&opP->disp.exp) : adds (&opP->disp),
			    diff ? 0 : offs (&opP->disp),
			    TAB (AMIGA_INDEX, SHORT));
		  if (opP->mode == BASE)
		    break;
		  siz1 = SIZE_UNSPEC;
		}
#endif
	      if (siz1 != SIZE_UNSPEC && isvar (&opP->disp))
		{
		  if (opP->reg == PC || opP->reg == ZPC)
		    add_fix (siz1 == SIZE_LONG ? 'l' : 'w', &opP->disp, 1, 2, opP->disp.baserel);
		  else
		    {
		      if (siz1 == SIZE_LONG)
			add_fix ('l', &opP->disp, 0, 0, opP->disp.baserel);
		      else
			add_disp_fix (&opP->disp);
		    }
		}
	      if (siz1 == SIZE_LONG)
		addword (baseo >> 16);
	      if (siz1 != SIZE_UNSPEC)
		addword (baseo);

#ifdef TE_AMIGA
	      /* An outer word can grow when its symbol becomes known.  */
	      if (amiga_mot && !amiga_devpac && !amiga_native_phx
		  && !amiga_genam && siz2 == SIZE_WORD
		  && opP->odisp.size == SIZE_UNSPEC && !opP->odisp.baserel
		  && op (&opP->odisp) == O_symbol
		  && the_ins.nfrag < 5)
		{
		  the_ins.outer_ext[the_ins.nfrag] = ext_word;
		  add_frag (adds (&opP->odisp), offs (&opP->odisp),
			    TAB (AMIGA_OUTER, SHORT));
		  break;
		}
#endif
	      if (siz2 != SIZE_UNSPEC && isvar (&opP->odisp))
		add_fix (siz2 == SIZE_LONG ? 'l' : 'w', &opP->odisp, 0, 0, opP->odisp.baserel);
	      if (siz2 == SIZE_LONG)
		addword (outro >> 16);
	      if (siz2 != SIZE_UNSPEC)
		addword (outro);

	      break;

	    case ABSL:
	      nextword = get_num (&opP->disp, 90);
#ifdef TE_AMIGA
	      if (amiga_no_abs_short && opP->disp.size == SIZE_UNSPEC
		  && (amiga_no_pc || !isvar (&opP->disp)))
		opP->disp.size = SIZE_LONG;
#endif
	      switch (opP->disp.size)
		{
		default:
		  abort ();
		case SIZE_UNSPEC:
		  if (!isvar (&opP->disp) && issword (offs (&opP->disp)))
		    {
		      tmpreg = 0x38;	/* 7.0 */
		      addword (nextword);
		      break;
		    }
#ifdef TE_AMIGA
		  /* In a fixed-origin image even literal addresses can be
		     reached relative to PC.  Defer the range check to layout.  */
		  if ((amiga_org || (amiga_org_stream && op (&opP->disp) == O_constant))
		      && amiga_fixed_origin () && amiga_optimize && !flag_long_jumps
		      && (op (&opP->disp) == O_constant
			  || op (&opP->disp) == O_subtract)
		      && !strchr ("~%&$?", s[0]))
		    {
		      tmpreg = 0x3a;
		      bool literal = op (&opP->disp) == O_constant;
		      add_frag (literal ? &abs_symbol : make_expr_symbol (&opP->disp.exp),
				literal ? SEXT (offs (&opP->disp)) : 0,
				TAB (ABSTOPCREL, SZ_UNDEF));
		      break;
		    }
#endif
		  if (isvar (&opP->disp)
		      && (!subs (&opP->disp)
#ifdef TE_AMIGA
			  || (amiga_mot && op (&opP->disp) == O_add)
#endif
			  )
		      && adds (&opP->disp)
#ifdef OBJ_ELF
		      /* If the displacement needs pic relocation it
			 cannot be relaxed.  */
		      && opP->disp.pic_reloc == pic_none
#endif
		      && !flag_long_jumps
#ifdef TE_AMIGA
		      && !(amiga_native_phx && !strncasecmp (instring, "cmp", 3)
			   && TOLOWER (instring[3]) != 'i'
			   && (opsfound == 1 || the_ins.operands[0].mode == IMMED))
#endif
		      && !strchr ("~%&$?", s[0]))
		    {
		      tmpreg = 0x3A;	/* 7.2 */
		      add_frag (subs (&opP->disp)
				? make_expr_symbol (&opP->disp.exp)
				: adds (&opP->disp),
				subs (&opP->disp) ? 0 : SEXT (offs (&opP->disp)),
				TAB (ABSTOPCREL, SZ_UNDEF));
		      break;
		    }
		  /* Fall through.  */
		case SIZE_LONG:
#ifdef TE_AMIGA
		  if (amiga_mot && !amiga_no_abs_short
		      && opP->disp.size == SIZE_UNSPEC
		      && !opP->disp.baserel
		      && ((op (&opP->disp) == O_symbol
			   && ((amiga_org && amiga_fixed_origin ())
			       || (!amiga_native_phx
				   && !S_IS_DEFINED (adds (&opP->disp)))))
			  /* An absolute base plus a label difference.  */
			  || (op (&opP->disp) == O_subtract
			      && !amiga_native_phx && adds (&opP->disp)))
		      && !the_ins.nrel
		      && (!the_ins.nfrag
			  || (the_ins.nfrag == 1
			      && the_ins.fragb[0].fragty == TAB (ABSTOPCREL, SZ_UNDEF)
			      && the_ins.opcode[0] >= 0x1000
			      && the_ins.opcode[0] < 0x4000)))
		    {
		      tmpreg = 0x39;
		      if (op (&opP->disp) == O_subtract)
			add_frag (make_expr_symbol (&opP->disp.exp), 0,
				  TAB (AMIGA_ABS, SZ_UNDEF));
		      else
			add_frag (adds (&opP->disp), SEXT (offs (&opP->disp)),
				  TAB (AMIGA_ABS, SZ_UNDEF));
		      break;
		    }
#endif
		  if (isvar (&opP->disp))
		    add_fix ('l', &opP->disp, 0, 0, opP->disp.baserel);

		  tmpreg = 0x39;/* 7.1 mode */
		  addword (nextword >> 16);
		  addword (nextword);
		  break;

		case SIZE_BYTE:
		  as_bad (_("unsupported byte value; use a different suffix"));
		  /* Fall through.  */

		case SIZE_WORD:
		  if (isvar (&opP->disp))
		    add_fix ('w', &opP->disp, 0, 0, opP->disp.baserel);

		  tmpreg = 0x38;/* 7.0 mode */
		  addword (nextword);
		  break;
		}
	      break;
	    case CONTROL:
	    case FPREG:
	    default:
	      as_bad (_("unknown/incorrect operand"));
	      /* abort (); */
	    }

	  /* If s[0] is '4', then this is for the mac instructions
	     that can have a trailing_ampersand set.  If so, set 0x100
	     bit on tmpreg so install_gen_operand can check for it and
	     set the appropriate bit (word2, bit 5).  */
	  if (s[0] == '4')
	    {
	      if (opP->trailing_ampersand)
		tmpreg |= 0x100;
	    }
	  install_gen_operand (s[1], tmpreg);
	  break;

	case '#':
	case '^':
	  switch (s[1])
	    {			/* JF: I hate floating point! */
	    case 'j':
	      tmpreg = 70;
	      break;
	    case '8':
	      tmpreg = 20;
	      break;
	    case 'C':
	      tmpreg = 50;
	      break;
	    case '3':
	    default:
	      tmpreg = 90;
	      break;
	    }
	  tmpreg = get_num (&opP->disp, tmpreg);
	  if (isvar (&opP->disp))
	    add_fix (s[1], &opP->disp, 0, 0, opP->disp.baserel);
	  switch (s[1])
	    {
	    case 'b':		/* Danger:  These do no check for
				   certain types of overflow.
				   user beware! */
	      if (!isbyte (tmpreg))
		opP->error = _("out of range");
	      insop (tmpreg & 0xff, opcode); /* G.Nikl: clear upper byte */
	      if (isvar (&opP->disp))
		the_ins.reloc[the_ins.nrel - 1].n =
		  (opcode->m_codenum) * 2 + 1;
	      break;
	    case 'B':
	      if (!issbyte (tmpreg))
		opP->error = _("out of range");
	      the_ins.opcode[the_ins.numo - 1] |= tmpreg & 0xff;
	      if (isvar (&opP->disp))
		the_ins.reloc[the_ins.nrel - 1].n = opcode->m_codenum * 2 - 1;
	      break;
	    case 'w':
	      if (!isword (tmpreg))
		opP->error = _("out of range");
	      insop (tmpreg, opcode);
	      if (isvar (&opP->disp))
		the_ins.reloc[the_ins.nrel - 1].n = (opcode->m_codenum) * 2;
	      break;
	    case 'W':
	      if (!issword (tmpreg))
		opP->error = _("out of range");
	      insop (tmpreg, opcode);
	      if (isvar (&opP->disp))
		the_ins.reloc[the_ins.nrel - 1].n = (opcode->m_codenum) * 2;
	      break;
	    case 'l':
	      /* Because of the way insop works, we put these two out
		 backwards.  */
	      insop (tmpreg, opcode);
	      insop (tmpreg >> 16, opcode);
	      if (isvar (&opP->disp))
		the_ins.reloc[the_ins.nrel - 1].n = (opcode->m_codenum) * 2;
	      break;
	    case 'K':
	      the_ins.opcode[1] |= tmpreg;
	      break;
	    case '3':
	      tmpreg &= 0xFF;
	      /* Fall through.  */
	    case '8':
	    case 'C':
	    case 'j':
	      install_operand (s[1], tmpreg);
	      break;
	    default:
	      abort ();
	    }
	  break;

	case '+':
	case '-':
	case 'A':
	case 'a':
	  install_operand (s[1], opP->reg - ADDR);
	  break;

	case 'B':
#ifdef TE_AMIGA
	  /* In relocatable Motorola source a numeric branch destination
	     names an offset from the start of this section.  Keep the
	     subtraction PC-relative until instruction sizes settle.  */
	  if (amiga_org && amiga_fixed_origin ()
	      && op (&opP->disp) == O_constant)
	    {
	      /* The image starts at zero, so this is an ordinary target.  */
	      op (&opP->disp) = O_symbol;
	      adds (&opP->disp) = section_symbol (now_seg);
	    }
	  if (amiga_mot && !amiga_org && !amiga_org_stream
	      && op (&opP->disp) == O_constant)
	    {
	      op (&opP->disp) = O_symbol;
	      adds (&opP->disp) = section_symbol (now_seg);
	      /* Numeric targets have no label to move with relaxation.
		 Use the specified width or the default word displacement.  */
	      the_ins.numeric_branch = true;
	      if (s[1] == 'L')
		goto long_branch;
	      if (s[1] == 'B')
		{
		  add_fix ('B', &opP->disp, 1, -1, opP->disp.baserel);
		  break;
		}
	      if (strchr ("bgswW", s[1]))
		{
		  add_fix ('w', &opP->disp, 1, 0, opP->disp.baserel);
		  addword (0);
		  break;
		}
	    }
#endif
	  tmpreg = get_num (&opP->disp, 90);

	  switch (s[1])
	    {
	    case 'B':
#ifdef TE_AMIGA
	      /* PhxAss OPT 0 uses word displacements even for .S/.B.  */
	      if (amiga_opt_zero && !amiga_no_opt
		  && (the_ins.opcode[0] & 0xf000) == 0x6000)
		goto amiga_word_branch;
	      if ((amiga_relax_branches || amiga_native_phx)
		  && adds (&opP->disp) && !subs (&opP->disp))
		{
		  the_ins.explicit_byte_branch = true;
		  have_disp = HAVE_LONG_BRANCH (current_architecture);
		  use_pl = LONG_BRANCH_VIA_COND (current_architecture);
		  goto var_branch;
		}
#endif
	      add_fix ('B', &opP->disp, 1, -1, opP->disp.baserel);
	      break;
	    case 'W':
#ifdef TE_AMIGA
	    amiga_word_branch:
	      if ((amiga_phx_opt || amiga_relax_branches) && !amiga_opt_zero
		  && (the_ins.opcode[0] & 0xf000) == 0x6000
		  && adds (&opP->disp) && !subs (&opP->disp))
		{
		  have_disp = HAVE_LONG_BRANCH (current_architecture);
		  use_pl = LONG_BRANCH_VIA_COND (current_architecture);
		  goto var_branch;
		}
#endif
	      add_fix ('w', &opP->disp, 1, 0, opP->disp.baserel);
	      addword (0);
	      break;
	    case 'L':
#ifdef TE_AMIGA
	      if (amiga_relax_branches && !amiga_opt_zero
		  && (the_ins.opcode[0] & 0xf000) == 0x6000
		  && adds (&opP->disp) && !subs (&opP->disp))
		{
		  the_ins.opcode[0] &= 0xff00;
		  have_disp = HAVE_LONG_BRANCH (current_architecture);
		  use_pl = LONG_BRANCH_VIA_COND (current_architecture);
		  goto var_branch;
		}
#endif
	    long_branch:
	      the_ins.opcode[0] |= 0xff;
	      add_fix ('l', &opP->disp, 1, 0, opP->disp.baserel);
	      addword (0);
	      addword (0);
	      break;
	    case 'g': /* Conditional branch */
	      have_disp = HAVE_LONG_CALL (current_architecture);
	      goto var_branch;

	    case 'b': /* Unconditional branch */
	      have_disp = HAVE_LONG_BRANCH (current_architecture);
	      use_pl = LONG_BRANCH_VIA_COND (current_architecture);
	      goto var_branch;

	    case 's': /* Unconditional subroutine */
	      have_disp = HAVE_LONG_CALL (current_architecture);

	      var_branch:
#ifdef TE_AMIGA
	      if ((amiga_opt_zero || amiga_no_branch_opt) && adds (&opP->disp)
		  && (the_ins.opcode[0] & 0xf000) == 0x6000)
		{
		  add_fix ('w', &opP->disp, 1, 0, opP->disp.baserel);
		  addword (0);
		  break;
		}
#endif
	      if (subs (&opP->disp)	/* We can't relax it.  */
#ifdef OBJ_ELF
		  /* If the displacement needs pic relocation it cannot be
		     relaxed.  */
		  || opP->disp.pic_reloc != pic_none
#endif
		  || 0)
		{
		  if (!have_disp)
		    as_warn (_("Can't use long branches on this architecture"));
		  goto long_branch;
		}

	      /* This could either be a symbol, or an absolute
		 address.  If it's an absolute address, turn it into
		 an absolute jump right here and keep it out of the
		 relaxer.  */
	      if (adds (&opP->disp) == 0)
		{
		  if (the_ins.opcode[0] == 0x6000)	/* jbra */
		    the_ins.opcode[0] = 0x4EF9;
		  else if (the_ins.opcode[0] == 0x6100)	/* jbsr */
		    the_ins.opcode[0] = 0x4EB9;
		  else					/* jCC */
		    {
		      the_ins.opcode[0] ^= 0x0100;
		      the_ins.opcode[0] |= 0x0006;
		      addword (0x4EF9);
		    }
		  add_fix ('l', &opP->disp, 0, 0, opP->disp.baserel);
		  addword (0);
		  addword (0);
		  break;
		}

	      /* Now we know it's going into the relaxer.  Now figure
		 out which mode.  We try in this order of preference:
		 long branch, absolute jump, byte/word branches only.  */
	      if (have_disp)
		add_frag (adds (&opP->disp),
			  SEXT (offs (&opP->disp)),
			  TAB (BRANCHBWL, SZ_UNDEF));
	      else if (! flag_keep_pcrel)
		{
		  if ((the_ins.opcode[0] == 0x6000)
		      || (the_ins.opcode[0] == 0x6100))
		    add_frag (adds (&opP->disp),
			      SEXT (offs (&opP->disp)),
			      TAB (BRABSJUNC, SZ_UNDEF));
		  else
		    add_frag (adds (&opP->disp),
			      SEXT (offs (&opP->disp)),
			      TAB (BRABSJCOND, SZ_UNDEF));
		}
	      else
		add_frag (adds (&opP->disp),
			  SEXT (offs (&opP->disp)),
			  (use_pl ? TAB (BRANCHBWPL, SZ_UNDEF)
			   : TAB (BRANCHBW, SZ_UNDEF)));
	      break;
	    case 'w':
	      if (isvar (&opP->disp))
		{
		  /* Check for DBcc instructions.  We can relax them,
		     but only if we have long branches and/or absolute
		     jumps.  */
		  if (((the_ins.opcode[0] & 0xf0f8) == 0x50c8)
		      && (HAVE_LONG_BRANCH (current_architecture)
			  || ! flag_keep_pcrel))
		    {
		      if (HAVE_LONG_BRANCH (current_architecture))
			add_frag (adds (&opP->disp),
				  SEXT (offs (&opP->disp)),
				  TAB (DBCCLBR, SZ_UNDEF));
		      else
			add_frag (adds (&opP->disp),
				  SEXT (offs (&opP->disp)),
				  TAB (DBCCABSJ, SZ_UNDEF));
		      break;
		    }
		  add_fix ('w', &opP->disp, 1, 0, opP->disp.baserel);
		}
	      addword (0);
	      break;

      case '~':                                               // APOLLO 68080 DBRAL
        opP->disp.exp.X_add_number |=1;                       // APOLLO 68080 DBRAL
        add_fix ('w', &opP->disp, 1, 0, opP->disp.baserel);   // APOLLO 68080 DBRAL
        addword (0);                                          // APOLLO 68080 DBRAL
        break;                                                // APOLLO 68080 DBRAL

	    case 'C':		/* Fixed size LONG coproc branches.  */
	      add_fix ('l', &opP->disp, 1, 0, opP->disp.baserel);
	      addword (0);
	      addword (0);
	      break;
	    case 'c':		/* Var size Coprocesssor branches.  */
	      if (subs (&opP->disp) || (adds (&opP->disp) == 0))
		{
		  the_ins.opcode[the_ins.numo - 1] |= 0x40;
		  add_fix ('l', &opP->disp, 1, 0, opP->disp.baserel);
		  addword (0);
		  addword (0);
		}
	      else
		add_frag (adds (&opP->disp),
			  SEXT (offs (&opP->disp)),
			  TAB (FBRANCH, SZ_UNDEF));
	      break;
	    default:
	      abort ();
	    }
	  break;

	case 'C':		/* Ignore it.  */
	  break;

	case 'd':		/* JF this is a kludge.  */
	  install_operand ('s', opP->reg - ADDR);
	  tmpreg = get_num (&opP->disp, 90);
	  if (!issword (tmpreg))
	    {
	      as_warn (_("Expression out of range, using 0"));
	      tmpreg = 0;
	    }
	  if (isvar (&opP->disp))
	    add_disp_fix (&opP->disp);
	  addword (tmpreg);
	  break;

	case 'D':
	  install_operand (s[1], opP->reg - DATA);
	  break;

	case 'e':  /* EMAC ACCx, reg/reg.  */
	  install_operand (s[1], opP->reg - ACC);
	  break;

	case 'E':		/* Ignore it.  */
	  break;

	case 'F':
	  install_operand (s[1], opP->reg - FP0);
	  break;

	case 'g':  /* EMAC ACCEXTx.  */
	  install_operand (s[1], opP->reg - ACCEXT01);
	  break;

	case 'G':		/* Ignore it.  */
	case 'H':
	  break;

	case 'I':
	  tmpreg = opP->reg - COP0;
	  install_operand (s[1], tmpreg);
	  break;

	case 'i':  /* MAC/EMAC scale factor.  */
	  install_operand (s[1], opP->mode == LSH ? 0x1 : 0x3);
	  break;

	case 'J':		/* JF foo.  */
	  switch (opP->reg)
	    {
	    case SFC:
	      tmpreg = 0x000;
	      break;
	    case DFC:
	      tmpreg = 0x001;
	      break;
	    case CACR:
	      tmpreg = 0x002;
	      break;
	    case TC:
	    case ASID:
	      tmpreg = 0x003;
	      break;
	    case ACR0:
	    case ITT0:
	      tmpreg = 0x004;
	      break;
	    case ACR1:
	    case ITT1:
	      tmpreg = 0x005;
	      break;
	    case ACR2:
	    case DTT0:
	      tmpreg = 0x006;
	      break;
	    case ACR3:
	    case DTT1:
	      tmpreg = 0x007;
	      break;
	    case BUSCR:
	    case MMUBAR:
	      tmpreg = 0x008;
	      break;
	    case RGPIOBAR:
	      tmpreg = 0x009;
	      break;
	    case ACR4:
	    case ACR5:
	    case ACR6:
	    case ACR7:
	      tmpreg = 0x00c + (opP->reg - ACR4);
	      break;

	    case USP:
	      tmpreg = 0x800;
	      break;
	    case VBR:
	      tmpreg = 0x801;
	      break;
	    case CAAR:
	    case CPUCR:
	      tmpreg = 0x802;
	      break;
	    case MSP:
	      tmpreg = 0x803;
	      break;
	    case ISP:
	      tmpreg = 0x804;
	      break;
	    case MMUSR:
	      tmpreg = 0x805;
	      break;
	    case URP:
	      tmpreg = 0x806;
	      break;
	    case SRP:
	      tmpreg = 0x807;
	      break;
	    case PCR:
	      tmpreg = 0x808;
	      break;
            case ROMBAR:
            case ROMBAR0:
	      tmpreg = 0xC00;
	      break;
            case ROMBAR1:
              tmpreg = 0xC01;
              break;
	    case FLASHBAR:
	    case RAMBAR0:
	    case RAMBAR_ALT:
	      tmpreg = 0xC04;
	      break;
	    case RAMBAR:
	    case RAMBAR1:
	      tmpreg = 0xC05;
	      break;
            case MPCR:
              tmpreg = 0xC0C;
              break;
            case EDRAMBAR:
              tmpreg = 0xC0D;
              break;
            case MBAR0:
            case MBAR2:
            case SECMBAR:
              tmpreg = 0xC0E;
              break;
            case MBAR1:
	    case MBAR:
	      tmpreg = 0xC0F;
	      break;
            case PCR1U0:
              tmpreg = 0xD02;
              break;
            case PCR1L0:
              tmpreg = 0xD03;
              break;
            case PCR2U0:
              tmpreg = 0xD04;
              break;
            case PCR2L0:
              tmpreg = 0xD05;
              break;
            case PCR3U0:
              tmpreg = 0xD06;
              break;
            case PCR3L0:
              tmpreg = 0xD07;
              break;
            case PCR1L1:
              tmpreg = 0xD0A;
              break;
            case PCR1U1:
              tmpreg = 0xD0B;
              break;
            case PCR2L1:
              tmpreg = 0xD0C;
              break;
            case PCR2U1:
              tmpreg = 0xD0D;
              break;
            case PCR3L1:
              tmpreg = 0xD0E;
              break;
            case PCR3U1:
              tmpreg = 0xD0F;
              break;
            case CAC:
              tmpreg = 0xFFE;
              break;
            case MBO:
              tmpreg = 0xFFF;
              break;
	    default:
	      abort ();
	    }
	  install_operand (s[1], tmpreg);
	  break;

	case 'k':
	  tmpreg = get_num (&opP->disp, 55);
	  install_operand (s[1], tmpreg & 0x7f);
	  break;

	case 'l':
	  tmpreg = opP->mask;
	  if (s[1] == 'w')
	    {
	      if (tmpreg & 0x7FF0000)
		as_bad (_("Floating point register in register list"));
	      insop (reverse_16_bits (tmpreg), opcode);
	    }
	  else
	    {
	      if (tmpreg & 0x700FFFF)
		as_bad (_("Wrong register in floating-point reglist"));
	      install_operand (s[1], reverse_8_bits (tmpreg >> 16));
	    }
	  break;

	case 'L':
	  tmpreg = opP->mask;
	  if (s[1] == 'w')
	    {
	      if (tmpreg & 0x7FF0000)
		as_bad (_("Floating point register in register list"));
	      insop (tmpreg, opcode);
	    }
	  else if (s[1] == '8')
	    {
	      if (tmpreg & 0x0FFFFFF)
		as_bad (_("incorrect register in reglist"));
	      install_operand (s[1], tmpreg >> 24);
	    }
	  else
	    {
	      if (tmpreg & 0x700FFFF)
		as_bad (_("wrong register in floating-point reglist"));
	      else
		install_operand (s[1], tmpreg >> 16);
	    }
	  break;

	case 'M':
	  install_operand (s[1], get_num (&opP->disp, 60));
	  break;

	case 'O':
	  tmpreg = ((opP->mode == DREG)
		    ? 0x20 + (int) (opP->reg - DATA)
		    : (get_num (&opP->disp, 40) & 0x1F));
	  install_operand (s[1], tmpreg);
	  break;

	case 'Q':
#ifdef TE_AMIGA
	  if (amiga_mot && (opP->disp.exp.X_op == O_symbol
			    || amiga_pending_count (opP->disp.exp.X_op)))
	    {
	      the_ins.quick_count = &opP->disp.exp;
	      break;
	    }
#endif
	  tmpreg = get_num (&opP->disp, 10);
	  if (tmpreg == 8)
	    tmpreg = 0;
	  install_operand (s[1], tmpreg);
	  break;

	case 'R':
	  /* This depends on the fact that ADDR registers are eight
	     more than their corresponding DATA regs, so the result
	     will have the ADDR_REG bit set.  */
	  install_operand (s[1], opP->reg - DATA);
	  break;

	case 'r':
	  if (opP->mode == AINDR)
	    install_operand (s[1], opP->reg - DATA);
	  else
	    install_operand (s[1], opP->index.reg - DATA);
	  break;

	case 's':
	  if (opP->reg == FPI)
	    tmpreg = 0x1;
	  else if (opP->reg == FPS)
	    tmpreg = 0x2;
	  else if (opP->reg == FPC)
	    tmpreg = 0x4;
	  else
	    abort ();
	  install_operand (s[1], tmpreg);
	  break;

	case 'S':		/* Ignore it.  */
	  break;

	case 'T':
	  install_operand (s[1], get_num (&opP->disp, 30));
	  break;

	case 'U':		/* Ignore it.  */
	  break;

	case 'c':
	  switch (opP->reg)
	    {
	    case NC:
	      tmpreg = 0;
	      break;
	    case DC:
	      tmpreg = 1;
	      break;
	    case IC:
	      tmpreg = 2;
	      break;
	    case BC:
	      tmpreg = 3;
	      break;
	    default:
	      as_fatal (_("failed sanity check"));
	    }			/* switch on cache token.  */
	  install_operand (s[1], tmpreg);
	  break;
#ifndef NO_68851
	  /* JF: These are out of order, I fear.  */
	case 'f':
	  switch (opP->reg)
	    {
	    case SFC:
	      tmpreg = 0;
	      break;
	    case DFC:
	      tmpreg = 1;
	      break;
	    default:
	      abort ();
	    }
	  install_operand (s[1], tmpreg);
	  break;

	case '0':
	case '1':
	case '2':
	  switch (opP->reg)
	    {
	    case TC:
	      tmpreg = 0;
	      break;
	    case CAL:
	      tmpreg = 4;
	      break;
	    case VAL:
	      tmpreg = 5;
	      break;
	    case SCC:
	      tmpreg = 6;
	      break;
	    case AC:
	      tmpreg = 7;
	      break;
	    default:
	      abort ();
	    }
	  install_operand (s[1], tmpreg);
	  break;

	case 'V':
	  if (opP->reg == VAL)
	    break;
	  abort ();

	case 'W':
	  switch (opP->reg)
	    {
	    case DRP:
	      tmpreg = 1;
	      break;
	    case SRP:
	      tmpreg = 2;
	      break;
	    case CRP:
	      tmpreg = 3;
	      break;
	    default:
	      abort ();
	    }
	  install_operand (s[1], tmpreg);
	  break;

	case 'X':
	  switch (opP->reg)
	    {
	    case BAD:
	    case BAD + 1:
	    case BAD + 2:
	    case BAD + 3:
	    case BAD + 4:
	    case BAD + 5:
	    case BAD + 6:
	    case BAD + 7:
	      tmpreg = (4 << 10) | ((opP->reg - BAD) << 2);
	      break;

	    case BAC:
	    case BAC + 1:
	    case BAC + 2:
	    case BAC + 3:
	    case BAC + 4:
	    case BAC + 5:
	    case BAC + 6:
	    case BAC + 7:
	      tmpreg = (5 << 10) | ((opP->reg - BAC) << 2);
	      break;

	    default:
	      abort ();
	    }
	  install_operand (s[1], tmpreg);
	  break;
	case 'Y':
	  know (opP->reg == PSR);
	  break;
	case 'Z':
	  know (opP->reg == PCSR);
	  break;
#endif /* m68851 */
	case '3':
	  switch (opP->reg)
	    {
	    case TT0:
	      tmpreg = 2;
	      break;
	    case TT1:
	      tmpreg = 3;
	      break;
	    default:
	      abort ();
	    }
	  install_operand (s[1], tmpreg);
	  break;
	case 't':
	  tmpreg = get_num (&opP->disp, 20);
	  install_operand (s[1], tmpreg);
	  break;
	case '_':	/* used only for move16 absolute 32-bit address.  */
	  if (isvar (&opP->disp))
	    add_fix ('l', &opP->disp, 0, 0, opP->disp.baserel);
	  tmpreg = get_num (&opP->disp, 90);
	  addword (tmpreg >> 16);
	  addword (tmpreg & 0xFFFF);
	  break;
	case 'u':
	  install_operand (s[1], opP->reg - DATA0L);
	  opP->reg -= (DATA0L);
	  opP->reg &= 0x0F;	/* remove upper/lower bit.  */
	  break;
	case 'x':
	  tmpreg = get_num (&opP->disp, 80);
	  if (tmpreg == -1)
	    tmpreg = 0;
	  install_operand (s[1], tmpreg);
	  break;
	case 'j':
	  tmpreg = get_num (&opP->disp, 10);
	  install_operand (s[1], tmpreg - 1);
	  break;
	case 'K':
	  tmpreg = get_num (&opP->disp, 65);
	  install_operand (s[1], tmpreg);
	  break;
	default:
	  abort ();
	}
    }
  }
  /* By the time when get here (FINALLY) the_ins contains the complete
     instruction, ready to be emitted. . .  */
#ifdef TE_AMIGA
  if (amiga_mot && !the_ins.quick_count)
    {
      the_ins.fold_size = 0;
      amiga_select_encoding (instring);
      amiga_defer_immediate ();
    }
#endif
}

static int
reverse_16_bits (int in)
{
  int out = 0;
  int n;

  static int mask[16] =
  {
    0x0001, 0x0002, 0x0004, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080,
    0x0100, 0x0200, 0x0400, 0x0800, 0x1000, 0x2000, 0x4000, 0x8000
  };
  for (n = 0; n < 16; n++)
    {
      if (in & mask[n])
	out |= mask[15 - n];
    }
  return out;
}				/* reverse_16_bits() */

static int
reverse_8_bits (int in)
{
  int out = 0;
  int n;

  static int mask[8] =
  {
    0x0001, 0x0002, 0x0004, 0x0008, 0x0010, 0x0020, 0x0040, 0x0080,
  };

  for (n = 0; n < 8; n++)
    {
      if (in & mask[n])
	out |= mask[7 - n];
    }
  return out;
}				/* reverse_8_bits() */

/* Cause an extra frag to be generated here, inserting up to
   FRAG_VAR_SIZE bytes.  TYPE is the subtype of the frag to be
   generated; its primary type is rs_machine_dependent.

   The TYPE parameter is also used by md_convert_frag_1 and
   md_estimate_size_before_relax.  The appropriate type of fixup will
   be emitted by md_convert_frag_1.

   ADD becomes the FR_SYMBOL field of the frag, and OFF the FR_OFFSET.  */
static void
install_operand (int mode, int val)
{
  switch (mode)
    {
    case 's':
      the_ins.opcode[0] |= val & 0xFF;	/* JF FF is for M kludge.  */
      break;
    case 'd':
      the_ins.opcode[0] |= val << 9;
      break;
    case 'E':
      the_ins.opcode[1] |= val << 9;
      break;
    case '1':
      the_ins.opcode[1] |= val << 12;
      break;
    case '2':
      the_ins.opcode[1] |= val << 6;
      break;
    case '3':
      the_ins.opcode[1] |= val;
      break;
    case '4':
      the_ins.opcode[2] |= val << 12;
      break;
    case '5':
      the_ins.opcode[2] |= val << 6;
      break;
    case '6':
      /* DANGER!  This is a hack to force cas2l and cas2w cmds to be
	 three words long! */
      the_ins.numo++;
      the_ins.opcode[2] |= val;
      break;
    case '7':
      the_ins.opcode[1] |= val << 7;
      break;
    case '8':
      the_ins.opcode[1] |= val << 10;
      break;
#ifndef NO_68851
    case '9':
      the_ins.opcode[1] |= val << 5;
      break;
#endif

    case 't':
      the_ins.opcode[1] |= (val << 10) | (val << 7);
      break;
    case 'D':
      the_ins.opcode[1] |= (val << 12) | val;
      break;
    case 'g':
      the_ins.opcode[0] |= val = 0xff;
      break;
    case 'i':
      the_ins.opcode[0] |= val << 9;
      break;
    case 'C':
      the_ins.opcode[1] |= val;
      break;
    case 'j':
      the_ins.opcode[1] |= val;
      the_ins.numo++;		/* What a hack.  */
      break;
    case 'k':
      the_ins.opcode[1] |= val << 4;
      break;
    case 'b':
    case 'w':
    case 'W':
    case 'l':
      break;
    case 'e':
      the_ins.opcode[0] |= (val << 6);
      break;
    case 'L':
      the_ins.opcode[1] = (val >> 16);
      the_ins.opcode[2] = val & 0xffff;
      break;
    case 'm':
      the_ins.opcode[0] |= ((val & 0x8) << (6 - 3));
      the_ins.opcode[0] |= ((val & 0x7) << 9);
      the_ins.opcode[1] |= ((val & 0x10) << (7 - 4));
      break;
    case 'n': /* MAC/EMAC Rx on !load.  */
      the_ins.opcode[0] |= ((val & 0x8) << (6 - 3));
      the_ins.opcode[0] |= ((val & 0x7) << 9);
      the_ins.opcode[1] |= ((val & 0x10) << (7 - 4));
      break;
    case 'o': /* MAC/EMAC Rx on load.  */
      the_ins.opcode[1] |= val << 12;
      the_ins.opcode[1] |= ((val & 0x10) << (7 - 4));
      break;
    case 'M': /* MAC/EMAC Ry on !load.  */
      the_ins.opcode[0] |= (val & 0xF);
      the_ins.opcode[1] |= ((val & 0x10) << (6 - 4));
      break;
    case 'N': /* MAC/EMAC Ry on load.  */
      the_ins.opcode[1] |= (val & 0xF);
      the_ins.opcode[1] |= ((val & 0x10) << (6 - 4));
      break;
    case 'h':
      the_ins.opcode[1] |= ((val != 1) << 10);
      break;
    case 'F':
      the_ins.opcode[0] |= ((val & 0x3) << 9);
      break;
    case 'f':
      the_ins.opcode[0] |= ((val & 0x3) << 0);
      break;
    case 'G':  /* EMAC accumulator in a EMAC load instruction.  */
      the_ins.opcode[0] |= ((~val & 0x1) << 7);
      the_ins.opcode[1] |= ((val & 0x2) << (4 - 1));
      break;
    case 'H':  /* EMAC accumulator in a EMAC non-load instruction.  */
      the_ins.opcode[0] |= ((val & 0x1) << 7);
      the_ins.opcode[1] |= ((val & 0x2) << (4 - 1));
      break;
    case 'I':
      the_ins.opcode[1] |= ((val & 0x3) << 9);
      break;
    case ']':
      the_ins.opcode[0] |= (val & 0x1) <<10;
      break;
    case 'c':
    default:
      as_fatal (_("failed sanity check."));
    }
}

static void
install_gen_operand (int mode, int val)
{
  switch (mode)
    {
    case '/':  /* Special for mask loads for mac/msac insns with
		  possible mask; trailing_ampersand set in bit 8.  */
      the_ins.opcode[0] |= (val & 0x3f);
      the_ins.opcode[1] |= (((val & 0x100) >> 8) << 5);
      break;
    case 's':
      the_ins.opcode[0] |= val;
      break;
    case 'd':
      /* This is a kludge!!! */
      the_ins.opcode[0] |= (val & 0x07) << 9 | (val & 0x38) << 3;
      break;
    case 'b':
    case 'w':
    case 'l':
    case 'f':
    case 'F':
    case 'x':
    case 'p':
      the_ins.opcode[0] |= val;
      break;
      /* more stuff goes here.  */
    default:
      as_fatal (_("failed sanity check."));
    }
}

#ifdef TE_AMIGA
/* Normalize two Motorola operand spellings before the shared parser.
   Keep the original operand intact for diagnostics.  */
static int
amiga_parse_operand (char *s, struct m68k_op *operand)
{
  /* Accept the older size suffix in label\w.  */
  if (amiga_mot && !strpbrk (s, "\"'`"))
    for (char *p = s; (p = strchr (p, '\\')) != NULL; ++p)
      if (p > s && (is_part_of_name (p[-1]) || p[-1] == ')')
	  && p[1] && strchr ("bBwWlLsS", p[1]) && !is_part_of_name (p[2]))
	*p = '.';
  if (amiga_mot && *s == '(')
    {
      size_t n = strlen (s);
      char *copy = NULL;
      if (n >= 7 && s[n - 1] == ')' && s[n - 2] == ']')
	{
	  /* (outer,[base,An]) is ([base,An],outer).  */
	  char *comma = strchr (s, ',');
	  if (comma && comma > s + 1 && comma[1] == '['
	      && strchr (s, '[') == comma + 1 && strchr (s, ']') == s + n - 2)
	    {
	      size_t inner = s + n - 2 - comma;
	      copy = xstrdup (s);
	      memcpy (copy + 1, comma + 1, inner);
	      copy[1 + inner] = ',';
	      memcpy (copy + 2 + inner, s + 1, comma - s - 1);
	    }
	}
      /* Move the size on a numeric absolute operand outside the parens.
	 Avoid registers, index sizes and identifiers ending in .w or .l.  */
      else if (n >= 5 && s[n - 1] == ')' && s[n - 3] == '.'
	       && (TOLOWER (s[n - 2]) == 'w' || TOLOWER (s[n - 2]) == 'l')
	       && ISXDIGIT (s[n - 4]) && !strpbrk (s + 1, ",[("))
	{
	  char *p = s + n - 3;
	  while (p > s + 1 && ISXDIGIT (p[-1]))
	    --p;
	  if (p > s + 1 && p[-1] == '$')
	    --p;
	  else if (p + strspn (p, "0123456789") != s + n - 3)
	    return m68k_ip_op (s, operand);
	  if (p == s + 1 || strchr ("+-*/", p[-1]))
	    {
	      copy = xstrdup (s);
	      copy[n - 3] = ')';
	      copy[n - 2] = '.';
	      copy[n - 1] = s[n - 2];
	    }
	}
      if (copy)
	{
	  int result = m68k_ip_op (copy, operand);
	  free (copy);
	  return result;
	}
    }
  return m68k_ip_op (s, operand);
}
#endif

/* Verify that we have some number of paren pairs, do m68k_ip_op(), and
   then deal with the bitfield hack.  */

static char *
crack_operand (char *str, struct m68k_op *opP)
{
  int parens;
  int c;
  char *beg_str;
  int inquote = 0;

  if (!str)
    {
      return str;
    }
  beg_str = str;
  for (parens = 0; *str && (parens > 0 || inquote || notend (str)); str++)
    {
      if (! inquote)
	{
#ifdef TE_AMIGA
	  /* A bit-field width can start with an arbitrary symbol.  */
	  if (amiga_mot && !parens && *str == ':' && beg_str[-1] == '{')
	    break;
#endif
	  if (*str == '(')
	    parens++;
	  else if (*str == ')')
	    {
	      if (!parens)
		{			/* ERROR.  */
		  opP->error = _("Extra )");
		  return str;
		}
	      --parens;
	    }
	}
#ifdef TE_AMIGA
      if (amiga_mot)
	{
	  if (*str == inquote)
	    inquote = 0;
	  else if (!inquote && (*str == '\'' || *str == '"' || *str == '`'))
	    inquote = *str;
	}
      else
#endif
	if (flag_mri && *str == '\'')
	  inquote = ! inquote;
    }
  if (!*str && parens)
    {				/* ERROR.  */
      opP->error = _("Missing )");
      return str;
    }
  c = *str;
  *str = '\0';
#ifdef TE_AMIGA
  /* Storm C spells IEEE bits as #$.xxxxxxxx or #$.xxxxxxxx.xxxxxxxx.
     Parse a compact hexadecimal copy without changing the input line.  */
  char storm[19];
  if (the_ins.storm_fp_immediate && opP == the_ins.operands
      && (str - beg_str == 11 || (str - beg_str == 20 && beg_str[11] == '.'))
      && strspn (beg_str + 3, "0123456789abcdefABCDEF") == 8
      && (str - beg_str == 11 || strspn (beg_str + 12, "0123456789abcdefABCDEF") == 8))
    {
      memcpy (storm, "#$", 2);
      memcpy (storm + 2, beg_str + 3, 8);
      if (str - beg_str == 20)
	memcpy (storm + 10, beg_str + 12, 8);
      storm[str - beg_str == 11 ? 10 : 18] = 0;
      beg_str = storm;
    }
  if (the_ins.movem_operand && amiga_movem_regs
      && !strcmp (beg_str, "_MOVEMREGS"))
    {
      opP->mode = REGLST;
      opP->mask = S_GET_VALUE (amiga_movem_regs);
    }
  else if (the_ins.function_code_operand
	   && (!strcasecmp (beg_str, "dfc") || !strcasecmp (beg_str, "sfc")))
    {
      opP->mode = CONTROL;
      opP->reg = TOLOWER (*beg_str) == 'd' ? DFC : SFC;
    }
  else if (the_ins.control_operand
	   && (!strcasecmp (beg_str, "bc") || !strcasecmp (beg_str, "dc")))
    {
      opP->mode = CONTROL;
      opP->reg = TOLOWER (*beg_str) == 'b' ? BC : DC;
    }
  else if (the_ins.control_operand && !strcasecmp (beg_str, "scc"))
    {
      opP->mode = CONTROL;
      opP->reg = SCC;
    }
  else if (the_ins.control_operand && !strcasecmp (beg_str, "srp"))
    {
      opP->mode = CONTROL;
      opP->reg = SRP;
    }
  else if (the_ins.control_operand && !strcasecmp (beg_str, "tc"))
    {
      opP->mode = CONTROL;
      opP->reg = TC;
    }
  else if (the_ins.control_operand
	   && (!strcasecmp (beg_str, "val") || !strcasecmp (beg_str, "crp")))
    {
      opP->mode = CONTROL;
      opP->reg = TOLOWER (*beg_str) == 'v' ? VAL : CRP;
    }
  else if (the_ins.control_operand && !strncasecmp (beg_str, "bad", 3)
	   && beg_str[3] >= '0' && beg_str[3] <= '7' && !beg_str[4])
    {
      opP->mode = CONTROL;
      opP->reg = BAD0 + (beg_str[3] - '0');
    }
  else if (the_ins.fp_control_operand && !strcasecmp (beg_str, "control"))
    {
      opP->mode = CONTROL;
      opP->reg = FPC;
    }
  else if (amiga_parse_operand (beg_str, opP) != 0)
#else
  if (m68k_ip_op (beg_str, opP) != 0)
#endif
    {
      *str = c;
      return str;
    }
#ifdef TE_AMIGA
  /* BASEREG affects symbolic displacements only.  A numeric offset
     or an explicit difference is already relative to the register.  */
  if (amiga_mot && (opP->mode == DISP || opP->mode == BASE)
      && opP->reg >= ADDR0 && opP->reg <= ADDR7
      && amiga_bases[opP->reg - ADDR0].X_op == O_symbol
      && op (&opP->disp) == O_symbol)
    {
      const expressionS *base = &amiga_bases[opP->reg - ADDR0];
      offs (&opP->disp) -= (valueT) base->X_add_number;
      if (adds (&opP->disp) == base->X_add_symbol)
	{
	  op (&opP->disp) = O_constant;
	  adds (&opP->disp) = NULL;
	}
      else
	{
	  op (&opP->disp) = O_subtract;
	  subs (&opP->disp) = base->X_add_symbol;
	}
    }
#endif
  *str = c;
  if (c == '}')
    c = *++str;			/* JF bitfield hack.  */
  if (c)
    {
      c = *++str;
      if (!c)
	as_bad (_("Missing operand"));
    }

  /* Detect MRI REG symbols and convert them to REGLSTs.  */
  if (opP->mode == CONTROL && (int)opP->reg < 0)
    {
      opP->mode = REGLST;
      opP->mask = ~(int)opP->reg;
      opP->reg = 0;
    }

  return str;
}

#ifdef TE_AMIGA
/* In a MOVEM with one memory operand an undefined symbol must be a
   register list.  vbcc defines its lists at the end of each function.
   Match with any register and fill in the mask when all is known.  */
static void
amiga_later_list (bool fp)
{
  for (int i = 0; i < 2; ++i)
    {
      struct m68k_op *list = &the_ins.operands[i];
      struct m68k_op *memory = &the_ins.operands[1 - i];
      if (list->mode != ABSL || op (&list->disp) != O_symbol
	  || offs (&list->disp) || list->disp.size != SIZE_UNSPEC
	  || S_IS_DEFINED (adds (&list->disp))
	  || (memory->mode != AINDR && memory->mode != AINC
	      && memory->mode != ADEC && memory->mode != DISP))
	continue;
      the_ins.later_list = adds (&list->disp);
      memset (list, 0, sizeof (*list));
      list->mode = REGLST;
      list->mask = fp ? 1 << 16 : 1;
      return;
    }
}
#endif

/* This is the guts of the machine-dependent assembler.  STR points to a
   machine dependent instruction.  This function is supposed to emit
   the frags/bytes it assembles to.
   */

static void
insert_reg (const char *regname, int regnum)
{
  char buf[100];
  int i;

#ifdef REGISTER_PREFIX
  if (!flag_reg_prefix_optional)
    {
      buf[0] = REGISTER_PREFIX;
      strcpy (buf + 1, regname);
      regname = buf;
    }
#endif

  symbol_table_insert (symbol_new (regname, reg_section,
				   &zero_address_frag, regnum));

  for (i = 0; regname[i]; i++)
    buf[i] = TOUPPER (regname[i]);
  buf[i] = '\0';

  symbol_table_insert (symbol_new (buf, reg_section,
				   &zero_address_frag, regnum));
}

struct init_entry
  {
    const char *name;
    int number;
  };

#if TE_AMIGA
  /* The frame pointer of the Amiga GCC.  In Motorola syntax FP is A6.  */
  #define FRAME ADDR5
#else
  #define FRAME ADDR6
#endif

static const struct init_entry init_table[] =
{
  { "d0", DATA0 },
  { "d1", DATA1 },
  { "d2", DATA2 },
  { "d3", DATA3 },
  { "d4", DATA4 },
  { "d5", DATA5 },
  { "d6", DATA6 },
  { "d7", DATA7 },
  { "a0", ADDR0 },
  { "a1", ADDR1 },
  { "a2", ADDR2 },
  { "a3", ADDR3 },
  { "a4", ADDR4 },
  { "a5", ADDR5 },
  { "a6", ADDR6 },
  { "fp", FRAME },
  { "a7", ADDR7 },
  { "sp", ADDR7 },
  { "ssp", ADDR7 },
  { "fp0", FP0 },
  { "fp1", FP1 },
  { "fp2", FP2 },
  { "fp3", FP3 },
  { "fp4", FP4 },
  { "fp5", FP5 },
  { "fp6", FP6 },
  { "fp7", FP7 },
  { "fpi", FPI },
  { "fpiar", FPI },
  { "fpc", FPI },
  { "fps", FPS },
  { "fpsr", FPS },
  { "fpc", FPC },
  { "fpcr", FPC },
  { "control", FPC },
  { "status", FPS },
  { "iaddr", FPI },

  { "b0", ADDR8 },
  { "b1", ADDR9 },
  { "b2", ADDR10 },
  { "b3", ADDR11 },
  { "b4", ADDR12 },
  { "b5", ADDR13 },
  { "b6", ADDR14 },
  { "b7", ADDR15 },
  { "e0", DATA8 },
  { "e1", DATA9 },
  { "e2", DATA10 },
  { "e3", DATA11 },
  { "e4", DATA12 },
  { "e5", DATA13 },
  { "e6", DATA14 },
  { "e7", DATA15 },
  { "e8", DATA16 },
  { "e9", DATA17 },
  { "e10", DATA19 },
  { "e11", DATA19 },
  { "e12", DATA20 },
  { "e13", DATA21 },
  { "e14", DATA22 },
  { "e15", DATA23 },
  { "e16", DATA24 },
  { "e17", DATA25 },
  { "e18", DATA26 },
  { "e19", DATA27 },
  { "e20", DATA28 },
  { "e21", DATA29 },
  { "e22", DATA30 },
  { "e23", DATA31 },

  { "cop0", COP0 },
  { "cop1", COP1 },
  { "cop2", COP2 },
  { "cop3", COP3 },
  { "cop4", COP4 },
  { "cop5", COP5 },
  { "cop6", COP6 },
  { "cop7", COP7 },
  { "pc", PC },
  { "zpc", ZPC },
  { "sr", SR },

  { "ccr", CCR },
  { "cc", CCR },

  { "acc", ACC },
  { "acc0", ACC },
  { "acc1", ACC1 },
  { "acc2", ACC2 },
  { "acc3", ACC3 },
  { "accext01", ACCEXT01 },
  { "accext23", ACCEXT23 },
  { "macsr", MACSR },
  { "mask", MASK },

  /* Control registers.  */
  { "sfc", SFC },		/* Source Function Code.  */
  { "sfcr", SFC },
  { "dfc", DFC },		/* Destination Function Code.  */
  { "dfcr", DFC },
  { "cacr", CACR },		/* Cache Control Register.  */
  { "caar", CAAR },		/* Cache Address Register.  */
  { "cpucr", CPUCR },		/* CPU Control Register.  */

  { "usp", USP },		/* User Stack Pointer.  */
  { "vbr", VBR },		/* Vector Base Register.  */
  { "msp", MSP },		/* Master Stack Pointer.  */
  { "isp", ISP },		/* Interrupt Stack Pointer.  */

  { "itt0", ITT0 },		/* Instruction Transparent Translation Reg 0.  */
  { "itt1", ITT1 },		/* Instruction Transparent Translation Reg 1.  */
  { "dtt0", DTT0 },		/* Data Transparent Translation Register 0.  */
  { "dtt1", DTT1 },		/* Data Transparent Translation Register 1.  */

  /* 68ec040 versions of same */
  { "iacr0", ITT0 },		/* Instruction Access Control Register 0.  */
  { "iacr1", ITT1 },		/* Instruction Access Control Register 0.  */
  { "dacr0", DTT0 },		/* Data Access Control Register 0.  */
  { "dacr1", DTT1 },		/* Data Access Control Register 0.  */

  /* Coldfire versions of same.  The ColdFire programmer's reference
     manual indicated that the order is 2,3,0,1, but Ken Rose
     <rose@netcom.com> says that 0,1,2,3 is the correct order.  */
  { "acr0", ACR0 },		/* Access Control Unit 0.  */
  { "acr1", ACR1 },		/* Access Control Unit 1.  */
  { "acr2", ACR2 },		/* Access Control Unit 2.  */
  { "acr3", ACR3 },		/* Access Control Unit 3.  */
  { "acr4", ACR4 },		/* Access Control Unit 4.  */
  { "acr5", ACR5 },		/* Access Control Unit 5.  */
  { "acr6", ACR6 },		/* Access Control Unit 6.  */
  { "acr7", ACR7 },		/* Access Control Unit 7.  */

  { "tc", TC },			/* MMU Translation Control Register.  */
  { "tcr", TC },
  { "asid", ASID },

  { "mmusr", MMUSR },		/* MMU Status Register.  */
  { "srp", SRP },		/* User Root Pointer.  */
  { "urp", URP },		/* Supervisor Root Pointer.  */

  { "buscr", BUSCR },
  { "mmubar", MMUBAR },
  { "pcr", PCR },

  { "rombar", ROMBAR },		/* ROM Base Address Register.  */
  { "rambar0", RAMBAR0 },	/* ROM Base Address Register.  */
  { "rambar1", RAMBAR1 },	/* ROM Base Address Register.  */
  { "mbar", MBAR },		/* Module Base Address Register.  */

  { "mbar0",    MBAR0 },	/* mcfv4e registers.  */
  { "mbar1",    MBAR1 },	/* mcfv4e registers.  */
  { "rombar0",  ROMBAR0 },	/* mcfv4e registers.  */
  { "rombar1",  ROMBAR1 },	/* mcfv4e registers.  */
  { "mpcr",     MPCR },		/* mcfv4e registers.  */
  { "edrambar", EDRAMBAR },	/* mcfv4e registers.  */
  { "secmbar",  SECMBAR },	/* mcfv4e registers.  */
  { "asid",     TC },		/* mcfv4e registers.  */
  { "mmubar",   BUSCR },	/* mcfv4e registers.  */
  { "pcr1u0",   PCR1U0 },	/* mcfv4e registers.  */
  { "pcr1l0",   PCR1L0 },	/* mcfv4e registers.  */
  { "pcr2u0",   PCR2U0 },	/* mcfv4e registers.  */
  { "pcr2l0",   PCR2L0 },	/* mcfv4e registers.  */
  { "pcr3u0",   PCR3U0 },	/* mcfv4e registers.  */
  { "pcr3l0",   PCR3L0 },	/* mcfv4e registers.  */
  { "pcr1u1",   PCR1U1 },	/* mcfv4e registers.  */
  { "pcr1l1",   PCR1L1 },	/* mcfv4e registers.  */
  { "pcr2u1",   PCR2U1 },	/* mcfv4e registers.  */
  { "pcr2l1",   PCR2L1 },	/* mcfv4e registers.  */
  { "pcr3u1",   PCR3U1 },	/* mcfv4e registers.  */
  { "pcr3l1",   PCR3L1 },	/* mcfv4e registers.  */

  { "flashbar", FLASHBAR }, 	/* mcf528x registers.  */
  { "rambar",   RAMBAR },  	/* mcf528x registers.  */

  { "mbar2",    MBAR2 },  	/* mcf5249 registers.  */

  { "rgpiobar",	RGPIOBAR },	/* mcf54418 registers.  */

  { "cac",    CAC },  		/* fido registers.  */
  { "mbb",    MBO },  		/* fido registers (obsolete).  */
  { "mbo",    MBO },  		/* fido registers.  */
  /* End of control registers.  */

  { "ac", AC },
  { "bc", BC },
  { "cal", CAL },
  { "crp", CRP },
  { "drp", DRP },
  { "pcsr", PCSR },
  { "psr", PSR },
  { "scc", SCC },
  { "val", VAL },
  { "bad0", BAD0 },
  { "bad1", BAD1 },
  { "bad2", BAD2 },
  { "bad3", BAD3 },
  { "bad4", BAD4 },
  { "bad5", BAD5 },
  { "bad6", BAD6 },
  { "bad7", BAD7 },
  { "bac0", BAC0 },
  { "bac1", BAC1 },
  { "bac2", BAC2 },
  { "bac3", BAC3 },
  { "bac4", BAC4 },
  { "bac5", BAC5 },
  { "bac6", BAC6 },
  { "bac7", BAC7 },

  { "ic", IC },
  { "dc", DC },
  { "nc", NC },

  { "tt0", TT0 },
  { "tt1", TT1 },
  /* 68ec030 versions of same.  */
  { "ac0", TT0 },
  { "ac1", TT1 },
  /* 68ec030 access control unit, identical to 030 MMU status reg.  */
  { "acusr", PSR },

  /* Suppressed data and address registers.  */
  { "zd0", ZDATA0 },
  { "zd1", ZDATA1 },
  { "zd2", ZDATA2 },
  { "zd3", ZDATA3 },
  { "zd4", ZDATA4 },
  { "zd5", ZDATA5 },
  { "zd6", ZDATA6 },
  { "zd7", ZDATA7 },
  { "za0", ZADDR0 },
  { "za1", ZADDR1 },
  { "za2", ZADDR2 },
  { "za3", ZADDR3 },
  { "za4", ZADDR4 },
  { "za5", ZADDR5 },
  { "za6", ZADDR6 },
  { "za7", ZADDR7 },

  /* Upper and lower data and address registers, used by macw and msacw.  */
  { "d0l", DATA0L },
  { "d1l", DATA1L },
  { "d2l", DATA2L },
  { "d3l", DATA3L },
  { "d4l", DATA4L },
  { "d5l", DATA5L },
  { "d6l", DATA6L },
  { "d7l", DATA7L },

  { "a0l", ADDR0L },
  { "a1l", ADDR1L },
  { "a2l", ADDR2L },
  { "a3l", ADDR3L },
  { "a4l", ADDR4L },
  { "a5l", ADDR5L },
  { "a6l", ADDR6L },
  { "a7l", ADDR7L },

  { "d0u", DATA0U },
  { "d1u", DATA1U },
  { "d2u", DATA2U },
  { "d3u", DATA3U },
  { "d4u", DATA4U },
  { "d5u", DATA5U },
  { "d6u", DATA6U },
  { "d7u", DATA7U },

  { "a0u", ADDR0U },
  { "a1u", ADDR1U },
  { "a2u", ADDR2U },
  { "a3u", ADDR3U },
  { "a4u", ADDR4U },
  { "a5u", ADDR5U },
  { "a6u", ADDR6U },
  { "a7u", ADDR7U },

  { 0, 0 }
};

#ifdef TE_AMIGA
bool
amiga_devpac_fp_operand (void)
{
  return amiga_devpac && the_ins.fp_operand;
}

bool
amiga_apollo_registers (void)
{
  return (current_architecture & m68080) != 0;
}
#endif

#ifdef TE_AMIGA
/* Names such as VBR, PSR and FPSR are registers only in the operands of
   instructions that access them.  Elsewhere they can name labels.  */
static bool
amiga_context_only (int number)
{
  return (!arch_coldfire_p (current_architecture)
	  && ((number >= ISP && number <= TT1)));
}

int
amiga_context_register (const char *name)
{
  if (!the_ins.control_operand && !the_ins.fp_control_operand)
    return 0;
  for (int i = 0; init_table[i].name; i++)
    {
      int number = init_table[i].number;
      bool fp = number >= FPI && number <= FPC;
      /* The three-letter FP aliases belong to GNU syntax.  */
      if (amiga_context_only (number)
	  && (fp ? the_ins.fp_control_operand && strlen (init_table[i].name) > 3
	      : the_ins.control_operand)
	  && !strcasecmp (init_table[i].name, name))
	return number;
    }
  return 0;
}
#endif

#ifdef TE_AMIGA
/* Registers whose names the source also uses for labels.  */
static htab_t amiga_hidden_registers;

/* NAME is about to become a label.  If it is a register, keep the
   register for operands and free the symbol for the label.  */
void
amiga_label_register (const char *name)
{
  symbolS *sym = symbol_find (name);

  if (!sym || S_GET_SEGMENT (sym) != reg_section)
    return;
  for (const struct init_entry *r = init_table; r->name; ++r)
    if (!strcasecmp (r->name, name))
      {
	if (!amiga_hidden_registers)
	  amiga_hidden_registers = str_htab_create ();
	str_hash_insert_int (amiga_hidden_registers, notes_strdup (name),
			     S_GET_VALUE (sym), 0);
	S_SET_SEGMENT (sym, undefined_section);
	S_SET_VALUE (sym, 0);
	return;
      }
}

/* The register behind a label called NAME, or zero.  */
int
amiga_hidden_register (const char *name)
{
  int number = (amiga_hidden_registers
		? str_hash_find_int (amiga_hidden_registers, name) : 0);

  return number > 0 ? number : 0;
}
#endif

static void
init_regtable (void)
{
  int i;
  for (i = 0; init_table[i].name; i++)
    {
#ifdef TE_AMIGA
      /* Keep the CCR spelling, leaving CC available as a label.
	 MASK belongs to ColdFire.  Parse TC in control operands.  */
      if (amiga_mot && (amiga_context_only (init_table[i].number)
			|| strcmp (init_table[i].name, "tc") == 0
			|| init_table[i].number == VAL || init_table[i].number == CRP
			|| init_table[i].number == SRP
			|| init_table[i].number == SFC || init_table[i].number == DFC
			|| init_table[i].number == SCC || init_table[i].number == BC
			|| init_table[i].number == DC
			|| init_table[i].number == PC
			|| (amiga_devpac && strcmp (init_table[i].name, "sp") == 0)
			|| (amiga_devpac && init_table[i].number >= FP0
			    && init_table[i].number <= FP7)
			/* GAS supplies the coprocessor ID implicitly.  */
			|| (init_table[i].number >= COP0 && init_table[i].number <= COP7)
			|| strcmp (init_table[i].name, "control") == 0
			|| strcmp (init_table[i].name, "status") == 0
			|| (init_table[i].number >= BAD0 && init_table[i].number <= BAD7)
			|| strcmp (init_table[i].name, "cc") == 0
			|| (init_table[i].number == MASK
			    && !arch_coldfire_p (current_architecture))
			|| (init_table[i].number >= DATA0L
			    && init_table[i].number <= ADDR7U
			    && !arch_coldfire_p (current_architecture))
			|| (init_table[i].number >= DATA8
			    && init_table[i].number <= ADDR15)))
	continue;
#endif
      int number = init_table[i].number;
#ifdef TE_AMIGA
      if (amiga_mot && !strcmp (init_table[i].name, "fp"))
	number = ADDR6;
#endif
      insert_reg (init_table[i].name, number);
    }
}

/* Settle the architecture from the options and directives so far.  */

static void
m68k_finish_arch (void)
{
  if (!selected_cpu && !selected_arch)
    {
      /* We've not selected an architecture yet.  Set the default
	 now.  We do this lazily so that an initial .cpu or .arch directive
	 can specify.  */
      if (!m68k_set_cpu (TARGET_CPU, 1, 1))
	as_bad (_("unrecognized default cpu `%s'"), TARGET_CPU);
    }
  if (!initialized)
    m68k_init_arch ();
}

/* Return the number of bytes that a fixup of width WID patches.  */

static int
m68k_fix_size (int wid)
{
  switch (wid)
    {
    case 'B':
    case 'b':
    case '3':
      return 1;
    case 'w':
    case 'W':
      return 2;
    case 'l':
      return 4;
    default:
      as_fatal (_("Don't know how to figure out width of %c in md_assemble()"),
		wid);
    }
}

#ifdef TE_AMIGA
/* In spaced operands, a star after a register can start a comment.
   Do not truncate expressions such as #(rows + 1) * stride.  */
static bool
amiga_register_tail (const char *start, const char *end)
{
  while (end > start && is_whitespace (end[-1]))
    --end;
  if (end > start && end[-1] == '+')
    --end;
  if (end > start && end[-1] == ')')
    --end;
  return (end - start >= 3
	  && (strchr (",(-/", end[-3]) || is_whitespace (end[-3]))
	  && ((strchr ("dDaA", end[-2]) && end[-1] >= '0' && end[-1] <= '7')
	      || !strncasecmp (end - 2, "sp", 2)));
}

/* Track the parity of the runtime address across fragment boundaries.
   Instruction relaxation changes sizes by whole words.  Keep a cursor
   for sequential instructions so that a long section is scanned once.
   For an unknown gap defer the decision to an alignment fragment.  */
static bool
amiga_needs_even (void)
{
  static frchainS *chain;
  static fragS *cursor;
  static unsigned int parity; /* 0 even, 1 odd, higher values unknown.  */

  if (!frchain_now || frag_now != frchain_now->frch_last)
    return false;
  if (chain != frchain_now)
    {
      chain = frchain_now;
      cursor = chain->frch_root;
      parity = 0;
    }
  for (; cursor != frag_now; cursor = cursor->fr_next)
    {
      if (cursor->tc_frag_data.origin == cursor)
	parity = cursor->tc_frag_data.origin_address & 1;
      parity ^= cursor->fr_fix & 1;
      switch (cursor->fr_type)
	{
	case rs_fill:
	  parity ^= cursor->fr_offset & cursor->fr_var & 1;
	  break;
	case rs_align:
	case rs_align_code:
	  if (cursor->fr_offset && !cursor->fr_subtype)
	    parity = 0;
	  else if (cursor->fr_subtype)
	    parity = 2;
	  break;
	case rs_machine_dependent:
	  break;
	default:
	  parity = 2;
	  break;
	}
    }
  if (frag_now->tc_frag_data.origin == frag_now)
    parity = frag_now->tc_frag_data.origin_address & 1;
  return (parity ^ (frag_now_fix () & 1)) != 0;
}
#endif

void
md_assemble (char *str)
{
  const char *er;
  short *fromP;
  char *toP = NULL;
  int m, n = 0;
  char *to_beg_P = NULL;
  fixS *fixP;

  m68k_finish_arch ();

#ifdef TE_AMIGA
  /* NOP also arrives here via a pseudo-op.  A label attached to the
     instruction follows its padding, a preceding standalone label does
     not.  Leave packed data untouched.  */
  if (amiga_mot && amiga_opt_speed && amiga_needs_even ())
    {
      do_align (1, NULL, 0, 0);
      if (line_label)
	{
	  symbol_set_frag (line_label, frag_now);
	  S_SET_VALUE (line_label, frag_now_fix ());
	}
    }
#endif

  /* In MRI mode, the instruction and operands are separated by a
     space.  Anything following the operands is a comment.  The label
     has already been removed.  */
  if (flag_mri)
    {
      char *s;
      int fields = 0;
      int infield = 0;
      int inquote = 0;
#ifdef TE_AMIGA
      unsigned int depth = 0;
#endif

      for (s = str; *s != '\0'; s++)
	{
	  if (is_whitespace (*s) && ! inquote)
	    {
#ifdef TE_AMIGA
	      if (amiga_spaces && fields == 1 && !depth)
		{
		  char *next = s + 1;
		  while (is_whitespace (*next))
		    ++next;
		  if (!*next
		      || (*next == '*' && is_whitespace (next[1])
			  && (amiga_native_phx || amiga_phx_opt
			      || amiga_register_tail (str, s))))
		    {
		      *s = '\0';
		      break;
		    }
		  continue;
		}
	      if (amiga_mot && (depth || (s > str && s[-1] == ',')))
		continue;
#endif
	      if (infield)
		{
		  ++fields;
		  if (fields >= 2)
		    {
		      *s = '\0';
		      break;
		    }
		  infield = 0;
		}
	    }
	  else
	    {
	      if (! infield)
		infield = 1;
#ifdef TE_AMIGA
	      if (amiga_mot)
		{
		  /* GenAm accepts a comment adjacent to (An).  Keep
		     multiplication after parenthesized expressions.  */
		  if (!inquote && !depth && *s == '*' && s - str >= 4
		      && s[-4] == '(' && TOLOWER (s[-3]) == 'a'
		      && s[-2] >= '0' && s[-2] <= '7' && s[-1] == ')')
		    {
		      *s = '\0';
		      break;
		    }
		  if (!inquote && *s == '(')
		    ++depth;
		  else if (!inquote && *s == ')' && depth)
		    --depth;
		  if (*s == inquote)
		    inquote = 0;
		  else if (!inquote && (*s == '\'' || *s == '"' || *s == '`'))
		    inquote = *s;
		}
	      else
#endif
		if (*s == '\'')
		  inquote = ! inquote;
	    }
	}
    }

  memset (&the_ins, '\0', sizeof (the_ins));
  m68k_ip (str);
  er = the_ins.error;
  if (!er)
    {
      for (n = 0; n < the_ins.numargs; n++)
	if (the_ins.operands[n].error)
	  {
	    er = the_ins.operands[n].error;
	    break;
	  }
    }
  if (er)
    {
      as_bad (_("%s -- statement `%s' ignored"), er, str);
      return;
    }

  /* If there is a current label, record that it marks an instruction.  */
  if (current_label != NULL)
    {
      current_label->text = 1;
      current_label = NULL;
    }

#ifdef OBJ_ELF
  /* Tie dwarf2 debug info to the address at the start of the insn.  */
  dwarf2_emit_insn (0);
#endif

#ifdef TE_AMIGA
  if (the_ins.quick_count)
    {
      /* Keep the fixup on the opcode even with a relaxing destination.  */
      frag_grow (2 * the_ins.numo + FRAG_VAR_SIZE + 2);
      fixS *count = fix_new_exp (frag_now, frag_now_fix () + (the_ins.bank ? 2 : 0),
				 1, the_ins.quick_count, 0, BFD_RELOC_8, 0);
      count->fx_tcbit3 = 1;
    }
#endif
#ifdef TE_AMIGA
  if (the_ins.later_list)
    {
      if (the_ins.nfrag || the_ins.nrel || the_ins.bank)
	{
	  as_bad (_("register list `%s' must be defined before its use here"),
		  S_GET_NAME (the_ins.later_list));
	  return;
	}
      frag_grow (2 * the_ins.numo + FRAG_VAR_SIZE);
      toP = frag_more (2 * the_ins.numo);
      for (m = 0; m < the_ins.numo; ++m)
	md_number_to_chars (toP + 2 * m, (long) the_ins.opcode[m], 2);
      frag_now->tc_frag_data.displacement.keep_zero = !amiga_optimize;
      frag_var (rs_machine_dependent, FRAG_VAR_SIZE, 0,
		TAB (AMIGA_REGS, SZ_UNDEF), the_ins.later_list, 0, toP);
      return;
    }
#endif
  if (the_ins.nfrag == 0)
    {
      /* No frag hacking involved; just put it out.  */
      int numc = 2 * the_ins.numo;

      if (the_ins.bank)
        numc += 2;

      toP = frag_more (numc);

      if (the_ins.bank)
	{
  	  the_ins.bank |= (numc / 2 - 2) << 6;
	  md_number_to_chars (toP, (long) the_ins.bank, 2);
	  toP += 2;
	}

      fromP = &the_ins.opcode[0];
      for (m = the_ins.numo; m; --m)
	{
	  md_number_to_chars (toP, (long) (*fromP), 2);
	  toP += 2;
	  fromP++;
	}
      /* Put out symbol-dependent info.  */
      for (m = 0; m < the_ins.nrel; m++)
	{
	  n = m68k_fix_size (the_ins.reloc[m].wid);

	  fixP = fix_new_exp (frag_now,
			      ((toP - frag_now->fr_literal)
			       - the_ins.numo * 2 + the_ins.reloc[m].n),
			      n,
			      &the_ins.reloc[m].exp,
			      the_ins.reloc[m].pcrel,
			      get_reloc_code (n, the_ins.reloc[m].pcrel,
					      the_ins.reloc[m].pic_reloc),
			      the_ins.reloc[m].baserel);
	  fixP->fx_pcrel_adjust = the_ins.reloc[m].pcrel_fix;
	  if (the_ins.reloc[m].wid == 'B' || the_ins.reloc[m].signed_word)
	    fixP->fx_signed = 1;
#ifdef TE_AMIGA
	  if (the_ins.pc_operand && the_ins.reloc[m].pcrel)
	    fixP->tc_fix_data |= AMIGA_FIX_PC_OPERAND;
	  if (the_ins.numeric_branch && fixP->fx_pcrel)
	    {
	      fixP->fx_signed = 1;
	      fixP->tc_fix_data |= AMIGA_FIX_NUMERIC_BRANCH;
	    }
#endif
	  if (the_ins.reloc[m].wid == 'B'
#ifdef TE_AMIGA
	      /* MOVEQ accepts $80-$ff when the value is already known.  */
	      && !(amiga_mot && !the_ins.reloc[m].pcrel
		   && (the_ins.opcode[0] & 0xf100) == 0x7000)
#endif
	      )
	    fixP->fx_signed = 1;
	}
      return;
    }

  /* There's some frag hacking.  */
  {
    /* Calculate the max frag size.  */
    int wid;

    wid = 2 * the_ins.fragb[0].fragoff;
    for (n = 1; n < the_ins.nfrag; n++)
      wid += 2 * (the_ins.numo - the_ins.fragb[n - 1].fragoff);
    /* frag_var part.  */
    wid += FRAG_VAR_SIZE;

    if (the_ins.bank)
      wid += 2;

    /* Make sure the whole insn fits in one chunk, in particular that
       the var part is attached, as we access one byte before the
       variable frag for byte branches.  */
    frag_grow (wid);
  }

#ifdef TE_AMIGA
  char *outer_ptr[ARRAY_SIZE (the_ins.fragb)] = { NULL };
#endif
  for (n = 0, fromP = &the_ins.opcode[0]; n < the_ins.nfrag; n++)
    {
      int wid, size;
      int end = the_ins.fragb[n].fragoff;

      wid = 2 * (end - (n ? the_ins.fragb[n - 1].fragoff : 0));

      if (the_ins.bank)
        wid += 2;

      toP = frag_more (wid);

      if (the_ins.bank)
  	{
  	  the_ins.bank |= (wid / 2 - 2) << 6;
  	  md_number_to_chars (toP, (long) the_ins.bank, 2);
  	  toP += 2;
  	}

#ifdef TE_AMIGA
      /* Both variable displacements in MOVE share the opcode word, as
	 does an operand after a deferred immediate.  */
      if (n == 0 || (!the_ins.fold_size
		     && the_ins.fragb[n].fragty != TAB (AMIGA_DISP, SHORT)
		     && the_ins.fragb[n].fragty != TAB (AMIGA_BASE, SHORT)
		     && the_ins.fragb[n].fragty != TAB (AMIGA_ABS, SZ_UNDEF)))
#endif
	to_beg_P = toP;
      for (m = wid / 2; m; --m)
	{
	  md_number_to_chars (toP, (long) (*fromP), 2);
#ifdef TE_AMIGA
	  for (int k = n; k < the_ins.nfrag; ++k)
	    if (the_ins.fragb[k].fragty == TAB (AMIGA_OUTER, SHORT)
		&& fromP - the_ins.opcode == the_ins.outer_ext[k])
	      outer_ptr[k] = toP;
#endif
	  toP += 2;
	  fromP++;
	}
      for (m = 0; m < the_ins.nrel; m++)
	{
	  /* Leave the fields after this variable part for later.  */
	  if (the_ins.reloc[m].n >= 2 * end)
	    continue;
	  wid = the_ins.reloc[m].wid;
	  if (wid == 0)
	    continue;
	  the_ins.reloc[m].wid = 0;
	  size = m68k_fix_size (wid);

	  fixP = fix_new_exp (frag_now,
			      ((toP - frag_now->fr_literal)
			       - end * 2 + the_ins.reloc[m].n),
			      size,
			      &the_ins.reloc[m].exp,
			      the_ins.reloc[m].pcrel,
			      get_reloc_code (size, the_ins.reloc[m].pcrel,
					      the_ins.reloc[m].pic_reloc),
			      the_ins.reloc[m].baserel);
	  fixP->fx_pcrel_adjust = the_ins.reloc[m].pcrel_fix;
	  fixP->fx_signed = wid == 'B' || the_ins.reloc[m].signed_word;
#ifdef TE_AMIGA
	  if (the_ins.pc_operand && the_ins.reloc[m].pcrel)
	    fixP->tc_fix_data |= AMIGA_FIX_PC_OPERAND;
#endif
	}
#ifdef TE_AMIGA
      if (the_ins.fragb[n].fragty == TAB (AMIGA_IMM, SZ_UNDEF))
	{
	  frag_grow (FRAG_VAR_SIZE);
	  frag_now->tc_frag_data.displacement.subtract
	    = the_ins.immediate_base;
	  frag_now->tc_frag_data.displacement.no_lea = amiga_no_lea;
	  frag_now->tc_frag_data.displacement.fold_size = the_ins.fold_size;
	  frag_now->tc_frag_data.displacement.fold_zero = the_ins.fold_zero;
	  frag_now->tc_frag_data.displacement.fold_ones = the_ins.fold_ones;
	  frag_now->tc_frag_data.displacement.fold_quick = the_ins.fold_quick;
	  frag_now->tc_frag_data.displacement.tst_an
	    = (current_architecture & m68020up) != 0;
	  frag_now->tc_frag_data.displacement.no_swap
	    = cpu_of_arch (current_architecture) == m68040;
	  frag_now->tc_frag_data.displacement.baserel = false;
	}
      else if (the_ins.fragb[n].fragty == TAB (AMIGA_BASE, SHORT))
	{
	  frag_grow (FRAG_VAR_SIZE);
	  frag_now->tc_frag_data.displacement.source = the_ins.source_disp && n == 0;
	}
      else if (the_ins.fragb[n].fragty == TAB (AMIGA_DISP, SHORT))
	{
	  bool source = the_ins.source_disp && n == 0;
	  struct m68k_exp *disp = the_ins.disp_operand[n];
	  frag_grow (FRAG_VAR_SIZE);
	  frag_now->tc_frag_data.displacement.word_immediate = the_ins.word_immediate;
	  frag_now->tc_frag_data.displacement.keep_zero = amiga_no_zero_disp;
	  frag_now->tc_frag_data.displacement.can_grow
	    = (!amiga_native_phx && !arch_coldfire_p (current_architecture)
	       && cpu_of_arch (current_architecture) >= m68020);
	  frag_now->tc_frag_data.displacement.lea_quick = !amiga_no_lea_quick;
	  frag_now->tc_frag_data.displacement.source
	    = source || the_ins.low_ea;
	  frag_now->tc_frag_data.displacement.subtract
	    = op (disp) == O_subtract ? subs (disp) : NULL;
	  frag_now->tc_frag_data.displacement.baserel = disp->baserel;
	}
      else
	{
	  frag_grow (FRAG_VAR_SIZE);
	  frag_now->tc_frag_data.absolute.from_movea = the_ins.from_movea;
	  frag_now->tc_frag_data.absolute.near_reg = amiga_near_reg;
	  frag_now->tc_frag_data.absolute.no_pc = amiga_no_pc;
	  frag_now->tc_frag_data.absolute.no_abs_short = amiga_no_abs_short;
	  /* PhxAss widens a zero byte displacement to a word.  Only
	     higher optimisation levels remove unsized fall-throughs,
	     and even those retain an explicit .S or .B.  */
	  frag_now->tc_frag_data.absolute.explicit_byte_branch
	    = the_ins.explicit_byte_branch;
	  frag_now->tc_frag_data.absolute.relax_branches
	    = amiga_native_phx && (the_ins.opcode[0] & 0xf000) == 0x6000
	    ? !amiga_phx_default && !the_ins.explicit_byte_branch
	    : (amiga_phx_opt || amiga_relax_branches || (amiga_devpac && !amiga_no_pc)
	       || (amiga_mot && amiga_optimize && !amiga_opt_zero
		   && (amiga_opt_speed || !HAVE_LONG_BRANCH (current_architecture))));
	}
      frag_now->tc_frag_data.no_reloc = amiga_no_reloc;
#endif
      (void) frag_var (rs_machine_dependent, FRAG_VAR_SIZE, 0,
		       the_ins.fragb[n].fragty,
		       the_ins.fragb[n].fadd, the_ins.fragb[n].foff,
#ifdef TE_AMIGA
		       outer_ptr[n] ? outer_ptr[n] :
#endif
		       to_beg_P);
    }
  gas_assert (the_ins.nfrag >= 1);
  n = the_ins.numo - the_ins.fragb[the_ins.nfrag - 1].fragoff;
  if (n)
    {
      toP = frag_more (n * 2);
      while (n--)
	{
	  md_number_to_chars (toP, (long) (*fromP), 2);
	  toP += 2;
	  fromP++;
	}
    }
  for (m = 0; m < the_ins.nrel; m++)
    {
      int wid, size;

      wid = the_ins.reloc[m].wid;
      if (wid == 0)
	continue;
      the_ins.reloc[m].wid = 0;
      size = m68k_fix_size (wid);

      fixP = fix_new_exp (frag_now,
			  ((the_ins.reloc[m].n + toP - frag_now->fr_literal)
			   - the_ins.numo * 2),
			  size,
			  &the_ins.reloc[m].exp,
			  the_ins.reloc[m].pcrel,
			  get_reloc_code (size, the_ins.reloc[m].pcrel,
					  the_ins.reloc[m].pic_reloc),
			  the_ins.reloc[m].baserel);
      fixP->fx_pcrel_adjust = the_ins.reloc[m].pcrel_fix;
      fixP->fx_signed = wid == 'B' || the_ins.reloc[m].signed_word;
#ifdef TE_AMIGA
      if (the_ins.pc_operand && the_ins.reloc[m].pcrel)
	fixP->tc_fix_data |= AMIGA_FIX_PC_OPERAND;
#endif
    }
}

/* Comparison function used by qsort to rank the opcode entries by name.  */

static int
m68k_compare_opcode (const void * v1, const void * v2)
{
  struct m68k_opcode * op1, * op2;
  int ret;

  if (v1 == v2)
    return 0;

  op1 = *(struct m68k_opcode **) v1;
  op2 = *(struct m68k_opcode **) v2;

  /* Compare the two names.  If different, return the comparison.
     If the same, return the order they are in the opcode table.  */
  ret = strcmp (op1->name, op2->name);
  if (ret)
    return ret;
  if (op1 < op2)
    return -1;
  return 1;
}

void
md_begin (void)
{
  const struct m68k_opcode *ins;
  struct m68k_incant *hack, *slak;
  int i;

#ifdef TE_AMIGA
  if (amiga_vasm_19 && !amiga_mot)
    as_fatal (_("--amiga-vasm-19 requires --amiga-mot"));
  if (amiga_vasm_16 && !amiga_mot)
    as_fatal (_("--amiga-vasm-16 requires --amiga-mot"));
  if (amiga_case_macros && !amiga_mot)
    as_fatal (_("--amiga-case-macros requires --amiga-mot"));
  if (amiga_kick1_hunks && !amiga_mot)
    as_fatal (_("--amiga-kick1-hunks requires --amiga-mot"));
  if (amiga_no_opt)
    {
      if (!amiga_mot)
	as_fatal (_("--amiga-no-opt requires --amiga-mot"));
      if (amiga_phx_opt || amiga_opt_speed || amiga_opt_clr || amiga_relax_branches
	  || amiga_opt_movem || amiga_opt_st)
	as_fatal (_("--amiga-no-opt conflicts with optimization options"));
      amiga_opt_zero = true;
      amiga_no_pc = amiga_no_abs_short = true;
      amiga_optimize = false;
      amiga_no_zero_disp = amiga_no_addq = amiga_no_lea_quick = true;
      amiga_no_moveq = true;
      m68k_quick = 0;
    }
  if ((amiga_small_code || amiga_opt_speed || amiga_opt_clr
       || amiga_opt_movem || amiga_opt_st) && !amiga_mot)
    as_fatal (_("Amiga optimization options require --amiga-mot"));
  if (amiga_include_once && !amiga_mot)
    as_fatal (_("--amiga-include-once requires --amiga-mot"));
  if (amiga_assigns && !amiga_mot)
    as_fatal (_("--amiga-assign requires --amiga-mot"));
  if (amiga_org && !amiga_mot)
    as_fatal (_("--amiga-org requires --amiga-mot"));
  if (amiga_org_stream && ((!amiga_no_opt && !amiga_opt_speed) || amiga_org))
    as_fatal (_("--amiga-org-stream requires --amiga-no-opt or --amiga-opt-speed and conflicts with --amiga-org"));
  if (amiga_auto_align && !amiga_mot)
    as_fatal (_("--amiga-align requires --amiga-mot"));
  if (amiga_esc && !amiga_mot)
    as_fatal (_("--amiga-esc requires --amiga-mot"));
  if (amiga_phx_opt && !amiga_mot)
    as_fatal (_("--amiga-phx-opt requires --amiga-mot"));
  if (amiga_relax_branches && !amiga_mot)
    as_fatal (_("--amiga-phx-branches requires --amiga-mot"));
  if (amiga_spaces && !amiga_mot)
    as_fatal (_("--amiga-spaces requires --amiga-mot"));
  if (amiga_mot && !amiga_index_explicit)
    m68k_index_width_default = SIZE_WORD;
  amiga_tune_060 = cpu_of_arch (current_architecture) == m68060;
  if (amiga_near_reg && !amiga_mot)
    as_fatal (_("--amiga-sdreg requires --amiga-mot"));
  if (amiga_mot && !symbol_find ("__FO"))
    {
      amiga_fo_symbol = symbol_create ("__FO", absolute_section,
				       &zero_address_frag, 0);
      symbol_table_insert (amiga_fo_symbol);
    }
  if (amiga_mot && !symbol_find ("_MOVEMBYTES"))
    {
      amiga_movem_bytes = symbol_create ("_MOVEMBYTES", absolute_section,
					&zero_address_frag, 0);
      symbol_table_insert (amiga_movem_bytes);
    }
  if (amiga_mot && !symbol_find ("_MOVEMREGS"))
    {
      amiga_movem_regs = symbol_create ("_MOVEMREGS", absolute_section,
				       &zero_address_frag, 0);
      symbol_table_insert (amiga_movem_regs);
    }
  if (amiga_mot && !symbol_find ("__RS"))
    {
      amiga_rs_symbol = symbol_create ("__RS", absolute_section,
				       &zero_address_frag, 0);
      symbol_table_insert (amiga_rs_symbol);
    }
  if (amiga_mot && !symbol_find ("__SO"))
    {
      amiga_so_symbol = symbol_create ("__SO", absolute_section,
				       &zero_address_frag, 0);
      symbol_table_insert (amiga_so_symbol);
    }
  if (amiga_mot && !symbol_find ("__CPU"))
    {
      int cpu = 0;
      switch (cpu_of_arch (current_architecture))
	{
	case m68000: cpu = 68000; break;
	case m68010: cpu = 68010; break;
	case m68020: cpu = 68020; break;
	case m68030: cpu = 68030; break;
	case m68040: cpu = 68040; break;
	case m68060: cpu = 68060; break;
	case m68080: cpu = 68080; break;
	}
      if (cpu)
	{
	  amiga_cpu_symbol = symbol_create ("__CPU", absolute_section,
					    &zero_address_frag, cpu);
	  symbol_table_insert (amiga_cpu_symbol);
	}
    }
#endif

  /* Set up hash tables with 68000 instructions.
     similar to what the vax assembler does.  */
  /* RMS claims the thing to do is take the m68k-opcode.h table, and make
     a copy of it at runtime, adding in the information we want but isn't
     there.  I think it'd be better to have an awk script hack the table
     at compile time.  Or even just xstr the table and use it as-is.  But
     my lord ghod hath spoken, so we do it this way.  Excuse the ugly var
     names.  */

  if (flag_mri)
    {
      flag_reg_prefix_optional = 1;
#ifdef TE_AMIGA
      /* A literal d16(PC) is already a displacement.  MRI instead
	 requests a PC-relative relocation against the absolute section.  */
      m68k_abspcadd = !amiga_mot;
#else
      m68k_abspcadd = 1;
#endif
      if (! m68k_rel32_from_cmdline)
	m68k_rel32 = 0;
    }

  /* First sort the opcode table into alphabetical order to separate
     the order that the assembler wants to see the opcodes from the
     order that the disassembler wants to see them.  */
  m68k_sorted_opcodes = XNEWVEC (const struct m68k_opcode *, m68k_numopcodes);

  for (i = m68k_numopcodes; i--;)
    m68k_sorted_opcodes[i] = m68k_opcodes + i;

  qsort (m68k_sorted_opcodes, m68k_numopcodes,
	 sizeof (m68k_sorted_opcodes[0]), m68k_compare_opcode);

  op_hash = str_htab_create ();

  obstack_begin (&robyn, 4000);
  for (i = 0; i < m68k_numopcodes; i++)
    {
      hack = slak = XOBNEW (&robyn, struct m68k_incant);
      do
	{
	  ins = m68k_sorted_opcodes[i];

	  /* We must enter all insns into the table, because .arch and
	     .cpu directives can change things.  */
	  slak->m_operands = ins->args;
	  slak->m_arch = ins->arch;
	  slak->m_opcode = ins->opcode;

	  /* In most cases we can determine the number of opcode words
	     by checking the second word of the mask.  Unfortunately
	     some instructions have 2 opcode words, but no fixed bits
	     in the second word.  A leading dot in the operands
	     string also indicates 2 opcodes.  */
	  if (*slak->m_operands == '.')
	    {
	      slak->m_operands++;
	      slak->m_codenum = 2;
	    }
	  else if (ins->match & 0xffffL)
	    slak->m_codenum = 2;
	  else
	    slak->m_codenum = 1;
	  slak->m_opnum = strlen (slak->m_operands) / 2;

	  if (i + 1 != m68k_numopcodes
	      && !strcmp (ins->name, m68k_sorted_opcodes[i + 1]->name))
	    {
	      slak->m_next = XOBNEW (&robyn, struct m68k_incant);
	      i++;
	    }
	  else
	    slak->m_next = 0;
	  slak = slak->m_next;
	}
      while (slak);

      if (str_hash_insert (op_hash, ins->name, hack, 0) != NULL)
	as_fatal (_("duplicate %s"), ins->name);
    }

  for (i = 0; i < m68k_numaliases; i++)
    {
      const char *name = m68k_opcode_aliases[i].primary;
      const char *alias = m68k_opcode_aliases[i].alias;
      void *val = str_hash_find (op_hash, name);

      if (!val)
	as_fatal (_("Internal Error: Can't find %s in hash table"), name);
      if (str_hash_insert (op_hash, alias, val, 0) != NULL)
	as_fatal (_("duplicate %s"), alias);
    }

  /* In MRI mode, all unsized branches are variable sized.  Normally,
     they are word sized.  */
  if (flag_mri)
    {
      static struct m68k_opcode_alias mri_aliases[] =
	{
	  { "bhi",	"jhi", },
	  { "bls",	"jls", },
	  { "bcc",	"jcc", },
	  { "bcs",	"jcs", },
	  { "bne",	"jne", },
	  { "beq",	"jeq", },
	  { "bvc",	"jvc", },
	  { "bvs",	"jvs", },
	  { "bpl",	"jpl", },
	  { "bmi",	"jmi", },
	  { "bge",	"jge", },
	  { "blt",	"jlt", },
	  { "bgt",	"jgt", },
	  { "ble",	"jle", },
	  { "bra",	"jra", },
	  { "bsr",	"jbsr", },
	};

      for (i = 0;
	   i < (int) (sizeof mri_aliases / sizeof mri_aliases[0]);
	   i++)
	{
	  const char *name = mri_aliases[i].primary;
	  const char *alias = mri_aliases[i].alias;
	  void *val = str_hash_find (op_hash, name);

	  if (!val)
	    as_fatal (_("Internal Error: Can't find %s in hash table"), name);
	  str_hash_insert (op_hash, alias, val, 1);
	}
    }

#ifdef TE_AMIGA
  /* Unsized synonyms share the variable-length MRI branches.  */
  if (amiga_mot)
    {
      if (!symbol_find ("REPTN"))
	symbol_table_insert (symbol_new ("REPTN", absolute_section,
					    &zero_address_frag, -1));
      S_SET_VOLATILE (symbol_find ("REPTN"));
      if (!symbol_find ("CARG"))
	symbol_table_insert (symbol_new ("CARG", absolute_section,
					&zero_address_frag, 1));
      S_SET_VOLATILE (symbol_find ("CARG"));
      /* Motorola unsigned condition names, including explicit sizes.  */
      static const struct m68k_opcode_alias conditions[] =
	{
	  { "bhs", "bcc" }, { "blo", "bcs" },
	  { "shs", "scc" }, { "slo", "scs" },
	  { "shsb", "scc" }, { "slob", "scs" },
	  { "dblo", "dbcs" }, { "dblow", "dbcs" },
	  { "traphs", "trapcc" }, { "traplo", "trapcs" },
	  { "traphsw", "trapccw" }, { "traplow", "trapcsw" },
	  { "traphsl", "trapccl" }, { "traplol", "trapcsl" }
	};
      for (i = 0; i < (int) ARRAY_SIZE (conditions); i++)
	str_hash_insert (op_hash, conditions[i].alias,
			 str_hash_find (op_hash, conditions[i].primary), 1);
    }
#endif

  for (i = 0; i < (int) sizeof (notend_table); i++)
    {
      notend_table[i] = 0;
      alt_notend_table[i] = 0;
    }

  notend_table[','] = 1;
  notend_table['{'] = 1;
  notend_table['}'] = 1;
  alt_notend_table['a'] = 1;
  alt_notend_table['A'] = 1;
  alt_notend_table['d'] = 1;
  alt_notend_table['D'] = 1;
  alt_notend_table['#'] = 1;
  alt_notend_table['&'] = 1;
  alt_notend_table['f'] = 1;
  alt_notend_table['F'] = 1;
#ifdef REGISTER_PREFIX
  alt_notend_table[REGISTER_PREFIX] = 1;
#endif

  /* We need to put '(' in alt_notend_table to handle
       cas2 %d0:%d2,%d3:%d4,(%a0):(%a1)  */
  alt_notend_table['('] = 1;

  /* We need to put '@' in alt_notend_table to handle
       cas2 %d0:%d2,%d3:%d4,@(%d0):@(%d1)  */
  alt_notend_table['@'] = 1;

  /* We need to put digits in alt_notend_table to handle
       bfextu %d0{24:1},%d0  */
  alt_notend_table['0'] = 1;
  alt_notend_table['1'] = 1;
  alt_notend_table['2'] = 1;
  alt_notend_table['3'] = 1;
  alt_notend_table['4'] = 1;
  alt_notend_table['5'] = 1;
  alt_notend_table['6'] = 1;
  alt_notend_table['7'] = 1;
  alt_notend_table['8'] = 1;
  alt_notend_table['9'] = 1;

#ifndef MIT_SYNTAX_ONLY
  /* Insert pseudo ops, these have to go into the opcode table since
     gas expects pseudo ops to start with a dot.  */
  {
    int n = 0;

    while (mote_pseudo_table[n].poc_name)
      {
	hack = XOBNEW (&robyn, struct m68k_incant);
	str_hash_insert (op_hash,
			 mote_pseudo_table[n].poc_name, hack, 0);
	hack->m_operands = 0;
	hack->m_opnum = n;
	n++;
      }
  }
#endif

  init_regtable ();

#ifdef OBJ_ELF
  record_alignment (text_section, 2);
  record_alignment (data_section, 2);
  record_alignment (bss_section, 2);
#endif
}


/* This is called when a label is defined.  */

void
m68k_frob_label (symbolS *sym)
{
  struct m68k_tc_sy *n;

  n = symbol_get_tc (sym);
  n->file = as_where (&n->line);
  n->text = 0;
  current_label = n;

#ifdef OBJ_ELF
  dwarf2_emit_label (sym);
#endif
}

/* This is called when a value that is not an instruction is emitted.  */

void
m68k_flush_pending_output (void)
{
  current_label = NULL;
}

/* This is called at the end of the assembly, when the final value of
   the label is known.  We warn if this is a text symbol aligned at an
   odd location.  */

void
m68k_frob_symbol (symbolS *sym)
{
  if (S_GET_SEGMENT (sym) == reg_section
      && (int) S_GET_VALUE (sym) < 0)
    {
      S_SET_SEGMENT (sym, absolute_section);
      S_SET_VALUE (sym, ~(int)S_GET_VALUE (sym));
    }
  else if ((S_GET_VALUE (sym) & 1) != 0)
    {
      struct m68k_tc_sy *l;
      l = symbol_get_tc (sym);

      if (l->text
#ifdef TE_AMIGA
	  && !(amiga_mot && (S_GET_SEGMENT (sym) == reg_section
			     || S_GET_SEGMENT (sym) == absolute_section))
#endif
	  )
        as_warn_where (l->file, l->line,
		       _("text label `%s' aligned to odd boundary"),
		       S_GET_NAME (sym));
    }
}

/* This is called if we go in or out of MRI mode because of the .mri
   pseudo-op.  */

void
m68k_mri_mode_change (int on)
{
  if (on)
    {
      if (! flag_reg_prefix_optional)
	{
	  flag_reg_prefix_optional = 1;
#ifdef REGISTER_PREFIX
	  init_regtable ();
#endif
	}
      m68k_abspcadd = 1;
      if (! m68k_rel32_from_cmdline)
	m68k_rel32 = 0;
    }
  else
    {
      if (! reg_prefix_optional_seen)
	{
#ifdef REGISTER_PREFIX_OPTIONAL
	  flag_reg_prefix_optional = REGISTER_PREFIX_OPTIONAL;
#else
	  flag_reg_prefix_optional = 0;
#endif
#ifdef REGISTER_PREFIX
	  init_regtable ();
#endif
	}
      m68k_abspcadd = 0;
      if (! m68k_rel32_from_cmdline)
	m68k_rel32 = 1;
    }
}

const char *
md_atof (int type, char *litP, int *sizeP)
{
  if (TOLOWER (type) == 'p')
    {
      LITTLENUM_TYPE words[6];

      if (atof_generic (&input_line_pointer, ".", EXP_CHARS,
			&generic_floating_point_number) != 0
	  || !gen_to_packed (words))
	return _("cannot create floating-point number");
      for (int i = 0; i < 6; i++)
	md_number_to_chars (litP + 2 * i, words[i], 2);
      *sizeP = 12;
      return NULL;
    }
#ifdef TE_AMIGA
  if (amiga_native_phx && TOLOWER (type) == 'x')
    {
      const char *err = ieee_md_atof ('d', litP, sizeP, true);
      if (!err)
	{
	  amiga_extend_double (bfd_getb64 (litP), litP);
	  *sizeP = 12;
	}
      return err;
    }
#endif
  return ieee_md_atof (type, litP, sizeP, true);
}

void
md_number_to_chars (char *buf, valueT val, int n)
{
  number_to_chars_bigendian (buf, val, n);
}

void
md_apply_fix (fixS *fixP, valueT *valP, segT seg ATTRIBUTE_UNUSED)
{
  offsetT val = *valP;
  addressT upper_limit;
  offsetT lower_limit;

  /* This is unnecessary but it convinces the native rs6000 compiler
     to generate the code we want.  */
  char *buf = fixP->fx_frag->fr_literal;
  buf += fixP->fx_where;
  /* End ibm compiler workaround.  */

#ifdef TE_AMIGA
  if (fixP->fx_tcbit3)
    {
      if (fixP->fx_addsy || fixP->fx_subsy || *valP < 1 || *valP > 8)
	as_bad_where (fixP->fx_file, fixP->fx_line,
		      _("quick count must be a constant from 1 to 8"));
      else
	buf[0] = (buf[0] & 0xf1) | ((*valP & 7) << 1);
      fixP->fx_done = 1;
      return;
    }
#endif
  if (fixP->fx_size == 8)
    {
      /* There is no 64-bit relocation.  */
      if (fixP->fx_addsy || fixP->fx_subsy)
	as_bad_where (fixP->fx_file, fixP->fx_line,
		      _("a 64-bit value must be constant"));
      md_number_to_chars (buf, *valP, 8);
      fixP->fx_done = 1;
      return;
    }

  val = SEXT (val);

#ifdef TE_AMIGA
  if (amiga_org_stream && fixP->fx_frag->tc_frag_data.origin)
    {
      /* write.c inserts an absolute placeholder for a resolved PC
	 displacement.  A flat block has no linker to process it.  */
      if (fixP->fx_pcrel && fixP->fx_addsy
	  && S_GET_SEGMENT (fixP->fx_addsy) == absolute_section)
	{
	  fixP->fx_addsy = NULL;
	  fixP->fx_done = 1;
	}
      if ((fixP->fx_addsy || fixP->fx_subsy)
	  && !(amiga_opt_speed && !fixP->fx_pcrel && !fixP->fx_subsy
	       && fixP->fx_addsy && !S_IS_DEFINED (fixP->fx_addsy)))
	as_bad_where (fixP->fx_file, fixP->fx_line,
		      _("unresolved reference in ORG stream"));
    }
  /* A branch to the following instruction has no byte encoding.
     BSR must still push the return address.  */
  if (amiga_mot && val == 0 && fixP->fx_size == 1
      && !(fixP->tc_fix_data & AMIGA_FIX_NUMERIC_BRANCH)
      && !fixP->fx_addsy && !fixP->fx_subsy
      && (fixP->fx_pcrel_adjust & 0xff) == 0xff
      && fixP->fx_where > 0 && (buf[-1] & 0xf0) == 0x60 && buf[-1] != 0x61)
    {
      /* vasm 2 uses LEA (A6),A6 as a flag-preserving two-byte nop.  */
      bool lea = !amiga_native_phx && !amiga_vasm_16;
      buf[-1] = lea ? 0x4d : 0x4e;
      buf[0] = lea ? 0xd6 : 0x71;
      fixP->fx_done = 1;
      return;
    }
#endif

  if (fixP->fx_addsy == NULL && fixP->fx_pcrel == 0)
    fixP->fx_done = 1;

#ifdef OBJ_ELF
  if (fixP->fx_addsy)
    {
      memset (buf, 0, fixP->fx_size);
      fixP->fx_addnumber = val;	/* Remember value for emit_reloc.  */

      if (fixP->fx_r_type == BFD_RELOC_VTABLE_INHERIT
	  && !S_IS_DEFINED (fixP->fx_addsy)
	  && !S_IS_WEAK (fixP->fx_addsy))
	S_SET_WEAK (fixP->fx_addsy);

      switch (fixP->fx_r_type)
	{
	case BFD_RELOC_68K_TLS_GD32:
	case BFD_RELOC_68K_TLS_GD16:
	case BFD_RELOC_68K_TLS_GD8:
	case BFD_RELOC_68K_TLS_LDM32:
	case BFD_RELOC_68K_TLS_LDM16:
	case BFD_RELOC_68K_TLS_LDM8:
	case BFD_RELOC_68K_TLS_LDO32:
	case BFD_RELOC_68K_TLS_LDO16:
	case BFD_RELOC_68K_TLS_LDO8:
	case BFD_RELOC_68K_TLS_IE32:
	case BFD_RELOC_68K_TLS_IE16:
	case BFD_RELOC_68K_TLS_IE8:
	case BFD_RELOC_68K_TLS_LE32:
	case BFD_RELOC_68K_TLS_LE16:
	case BFD_RELOC_68K_TLS_LE8:
	  S_SET_THREAD_LOCAL (fixP->fx_addsy);
	  break;

	default:
	  break;
	}

      return;
    }
#elif defined(OBJ_AOUT)
  /* PR gas/3041 Do not fix frags referencing a weak symbol.  */
  if (fixP->fx_addsy && S_IS_WEAK (fixP->fx_addsy))
    {
      memset (buf, 0, fixP->fx_size);
      fixP->fx_addnumber = val;	/* Remember value for emit_reloc.  */
      return;
    }
#endif

  if (fixP->fx_r_type == BFD_RELOC_VTABLE_INHERIT
      || fixP->fx_r_type == BFD_RELOC_VTABLE_ENTRY)
    return;

  switch (fixP->fx_size)
    {
      /* The cast to offsetT below are necessary to make code
	 correct for machines where ints are smaller than offsetT.  */
    case 1:
      *buf++ = val;
      upper_limit = 0x7f;
      lower_limit = - (offsetT) 0x80;
      break;
    case 2:
      *buf++ = (val >> 8);
      *buf++ = val;
      upper_limit = 0x7fff;
      lower_limit = - (offsetT) 0x8000;
      break;
    case 4:
      *buf++ = (val >> 24);
      *buf++ = (val >> 16);
      *buf++ = (val >> 8);
      *buf++ = val;
      upper_limit = 0x7fffffff;
      lower_limit = - (offsetT) 0x7fffffff - 1;	/* Avoid constant overflow.  */
      break;
    case 8:
      /* No object format has a 64-bit relocation for this CPU.  */
      if (fixP->fx_addsy || fixP->fx_subsy)
	as_bad_where (fixP->fx_file, fixP->fx_line,
		      _("a 64-bit value must be constant"));
      /* VAL has been narrowed to 32 bits.  */
      md_number_to_chars (buf, *valP, 8);
      fixP->fx_done = 1;
      return;
    default:
      BAD_CASE (fixP->fx_size);
    }

  /* Fix up a negative reloc.  */
  if (fixP->fx_addsy == NULL && fixP->fx_subsy != NULL)
    {
      fixP->fx_addsy = fixP->fx_subsy;
      fixP->fx_subsy = NULL;
      fixP->fx_tcbit = 1;
    }

  /* For non-pc-relative values, it's conceivable we might get something
     like "0xff" for a byte field.  So extend the upper part of the range
     to accept such numbers.  We arbitrarily disallow "-0xff" or "0xff+0xff",
     so that we can do any range checking at all.  */
  if (! fixP->fx_pcrel && ! fixP->fx_signed)
    upper_limit = upper_limit * 2 + 1;

  if ((addressT) val > upper_limit
      && (val > 0 || val < lower_limit))
    as_bad_where (fixP->fx_file, fixP->fx_line,
		  _("value %ld out of range"), (long)val);

  /* A one byte PC-relative reloc means a short branch.  We can't use
     a short branch with a value of 0 or -1, because those indicate
     different opcodes (branches with longer offsets).  fixup_segment
     in write.c may have clobbered fx_pcrel, so we need to examine the
     reloc type.  */
  if ((fixP->fx_pcrel
       || fixP->fx_r_type == BFD_RELOC_8_PCREL
       || fixP->fx_r_type == BFD_RELOC_NONE)
#ifdef TE_AMIGA
      /* MOVEQ and data differences can also produce a byte fixup.
	 Only a branch has its PC one byte beyond the field.  */
      && (!amiga_mot || (fixP->fx_pcrel_adjust & 0xff) == 0xff
	  || fixP->fx_pcrel_adjust == 64)
#endif
      && fixP->fx_size == 1
      && (fixP->fx_addsy == NULL
	  || S_IS_DEFINED (fixP->fx_addsy))
      && (val == 0 || val == -1))
    as_bad_where (fixP->fx_file, fixP->fx_line,
		  _("invalid byte branch offset"));
}

/* *fragP has been relaxed to its final size, and now needs to have
   the bytes inside it modified to conform to the new size  There is UGLY
   MAGIC here. ..
   */
static void
md_convert_frag_1 (fragS *fragP)
{
  long disp;
  fixS *fixP = NULL;

  /* Address in object code of the displacement.  */
  int object_address = fragP->fr_fix + fragP->fr_address;

  /* Address in gas core of the place to store the displacement.  */
  /* This convinces the native rs6000 compiler to generate the code we
     want.  */
  char *buffer_address = fragP->fr_literal;
  buffer_address += fragP->fr_fix;
  /* End ibm compiler workaround.  */

  /* The displacement of the address, from current location.  */
#ifdef TE_AMIGA
  /* An external minus a local label needs a relocation, which an
     expression symbol cannot have.  */
  if (fragP->fr_symbol && fragP->tc_frag_data.displacement.fold_size
      && (fragP->fr_subtype == TAB (AMIGA_IMM, SHORT)
	  || fragP->fr_subtype == TAB (AMIGA_IMM, LONG))
      && !fragP->tc_frag_data.displacement.subtract)
    {
      expressionS *value = symbol_get_value_expression (fragP->fr_symbol);
      if (value->X_op == O_subtract && value->X_add_symbol
	  && !S_IS_DEFINED (value->X_add_symbol))
	{
	  fragP->tc_frag_data.displacement.subtract = value->X_op_symbol;
	  fragP->fr_offset += value->X_add_number;
	  fragP->fr_symbol = value->X_add_symbol;
	}
    }
#endif
  disp = fragP->fr_symbol ? S_GET_VALUE (fragP->fr_symbol) : 0;
#ifdef TE_AMIGA
  if (amiga_org_stream && fragP->tc_frag_data.origin && fragP->fr_symbol
      && S_GET_SEGMENT (fragP->fr_symbol) == absolute_section)
    object_address -= AMIGA_ORIGIN_BIAS (fragP);
#endif
  disp = (disp + fragP->fr_offset) - object_address;

  switch (fragP->fr_subtype)
    {
    case TAB (BRANCHBWL, BYTE):
    case TAB (BRABSJUNC, BYTE):
    case TAB (BRABSJCOND, BYTE):
    case TAB (BRANCHBW, BYTE):
    case TAB (BRANCHBWPL, BYTE):
      know (issbyte (disp));
#ifdef TE_AMIGA
      if (amiga_org && fragP->fr_symbol == &abs_symbol && disp)
	{
	  fragP->fr_opcode[1] = disp;
	  break;
	}
#endif
#ifdef TE_AMIGA
      if (disp == 0 && M68K_CAN_NOP_BRANCH (fragP))
	{
	  /* Intervening alignment ended up requiring no bytes.  */
	  fragP->fr_opcode[0] = 0x4e;
	  fragP->fr_opcode[1] = 0x71;
	  break;
	}
#endif
      if (disp == 0)
	as_bad_where (fragP->fr_file, fragP->fr_line,
		      _("short branch with zero offset: use :w"));
      fixP = fix_new (fragP, fragP->fr_fix - 1, 1, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC8, 0);
      fixP->fx_pcrel_adjust = -1;
      break;
    case TAB (BRANCHBWL, SHORT):
    case TAB (BRABSJUNC, SHORT):
    case TAB (BRABSJCOND, SHORT):
    case TAB (BRANCHBW, SHORT):
    case TAB (BRANCHBWPL, SHORT):
      fragP->fr_opcode[1] = 0x00;
#ifdef TE_AMIGA
      if (amiga_org && fragP->fr_symbol == &abs_symbol)
	{
	  md_number_to_chars (buffer_address, disp, 2);
	  fragP->fr_fix += 2;
	  break;
	}
#endif
      fixP = fix_new (fragP, fragP->fr_fix, 2, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC16, 0);
      fragP->fr_fix += 2;
      break;
    case TAB (BRANCHBWL, LONG):
      fragP->fr_opcode[1] = (char) 0xFF;
      fixP = fix_new (fragP, fragP->fr_fix, 4, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC32, 0);
      fragP->fr_fix += 4;
      break;
    case TAB (BRANCHBWPL, LONG):
      /* Here we are converting an unconditional branch into a pair of
	 conditional branches, in order to get the range.  */
      fragP->fr_opcode[0] = 0x66; /* bne */
      fragP->fr_opcode[1] = 0xFF;
      fixP = fix_new (fragP, fragP->fr_fix, 4, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC32, 0);
      fixP->fx_file = fragP->fr_file;
      fixP->fx_line = fragP->fr_line;
      fragP->fr_fix += 4;  /* Skip first offset */
      buffer_address += 4;
      *buffer_address++ = 0x67; /* beq */
      *buffer_address++ = 0xff;
      fragP->fr_fix += 2;  /* Skip second branch opcode */
      fixP = fix_new (fragP, fragP->fr_fix, 4, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC32, 0);
      fragP->fr_fix += 4;
      break;
    case TAB (BRABSJUNC, LONG):
      if (flag_small_code)
	{
	  as_bad (_("Long branch in small code model, not supported."));
	}
      if (fragP->fr_opcode[0] == 0x61)		/* jbsr */
	{
	  if (flag_keep_pcrel)
    	    as_bad_where (fragP->fr_file, fragP->fr_line,
			  _("Conversion of PC relative BSR to absolute JSR"));
	  fragP->fr_opcode[0] = 0x4E;
	  fragP->fr_opcode[1] = (char) 0xB9; /* JSR with ABSL LONG operand.  */
	  fixP = fix_new (fragP, fragP->fr_fix, 4, fragP->fr_symbol,
			  fragP->fr_offset, 0, RELAX_RELOC_ABS32, 0);
	  fragP->fr_fix += 4;
	}
      else if (fragP->fr_opcode[0] == 0x60)	/* jbra */
	{
	  if (flag_keep_pcrel)
	    as_bad_where (fragP->fr_file, fragP->fr_line,
		      _("Conversion of PC relative branch to absolute jump"));
	  fragP->fr_opcode[0] = 0x4E;
	  fragP->fr_opcode[1] = (char) 0xF9; /* JMP with ABSL LONG operand.  */
	  fixP = fix_new (fragP, fragP->fr_fix, 4, fragP->fr_symbol,
			  fragP->fr_offset, 0, RELAX_RELOC_ABS32, 0);
	  fragP->fr_fix += 4;
	}
      else
	{
	  /* This cannot happen, because jbsr and jbra are the only two
	     unconditional branches.  */
	  abort ();
	}
      break;
    case TAB (BRABSJCOND, LONG):
      if (flag_keep_pcrel)
    	as_bad_where (fragP->fr_file, fragP->fr_line,
		  _("Conversion of PC relative conditional branch to absolute jump"));

      /* Only Bcc 68000 instructions can come here
	 Change bcc into b!cc/jmp absl long.  */
      fragP->fr_opcode[0] ^= 0x01;	/* Invert bcc.  */
      fragP->fr_opcode[1]  = 0x06;	/* Branch offset = 6.  */

      /* JF: these used to be fr_opcode[2,3], but they may be in a
	   different frag, in which case referring to them is a no-no.
	   Only fr_opcode[0,1] are guaranteed to work.  */
      *buffer_address++ = 0x4e;	/* put in jmp long (0x4ef9) */
      *buffer_address++ = (char) 0xf9;
      fragP->fr_fix += 2;	/* Account for jmp instruction.  */
      fixP = fix_new (fragP, fragP->fr_fix, 4, fragP->fr_symbol,
		      fragP->fr_offset, 0, RELAX_RELOC_ABS32, 0);
      fragP->fr_fix += 4;
      break;
    case TAB (FBRANCH, SHORT):
      know ((fragP->fr_opcode[1] & 0x40) == 0);
      fixP = fix_new (fragP, fragP->fr_fix, 2, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC16, 0);
      fragP->fr_fix += 2;
      break;
    case TAB (FBRANCH, LONG):
      fragP->fr_opcode[1] |= 0x40;	/* Turn on LONG bit.  */
      fixP = fix_new (fragP, fragP->fr_fix, 4, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC32, 0);
      fragP->fr_fix += 4;
      break;
    case TAB (DBCCLBR, SHORT):
    case TAB (DBCCABSJ, SHORT):
      fixP = fix_new (fragP, fragP->fr_fix, 2, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC16, 0);
      fragP->fr_fix += 2;
      break;
    case TAB (DBCCLBR, LONG):
      /* Only DBcc instructions can come here.
	 Change dbcc into dbcc/bral.
	 JF: these used to be fr_opcode[2-7], but that's wrong.  */
      *buffer_address++ = 0x00;	/* Branch offset = 4.  */
      *buffer_address++ = 0x04;
      *buffer_address++ = 0x60;	/* Put in bra pc+6.  */
      *buffer_address++ = 0x06;
      *buffer_address++ = 0x60;     /* Put in bral (0x60ff).  */
      *buffer_address++ = (char) 0xff;

      fragP->fr_fix += 6;	/* Account for bra/jmp instructions.  */
      fixP = fix_new (fragP, fragP->fr_fix, 4, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC32, 0);
      fragP->fr_fix += 4;
      break;
    case TAB (DBCCABSJ, LONG):
      /* Only DBcc instructions can come here.
	 Change dbcc into dbcc/jmp.
	 JF: these used to be fr_opcode[2-7], but that's wrong.  */
      if (flag_keep_pcrel)
    	as_bad_where (fragP->fr_file, fragP->fr_line,
		      _("Conversion of PC relative conditional branch to absolute jump"));

      *buffer_address++ = 0x00;		/* Branch offset = 4.  */
      *buffer_address++ = 0x04;
      *buffer_address++ = 0x60;		/* Put in bra pc + 6.  */
      *buffer_address++ = 0x06;
      *buffer_address++ = 0x4e;		/* Put in jmp long (0x4ef9).  */
      *buffer_address++ = (char) 0xf9;

      fragP->fr_fix += 6;		/* Account for bra/jmp instructions.  */
      fixP = fix_new (fragP, fragP->fr_fix, 4, fragP->fr_symbol,
		      fragP->fr_offset, 0, RELAX_RELOC_ABS32, 0);
      fragP->fr_fix += 4;
      break;
    case TAB (PCREL1632, SHORT):
      fragP->fr_opcode[1] &= ~0x3F;
      fragP->fr_opcode[1] |= 0x3A; /* 072 - mode 7.2 */
      fixP = fix_new (fragP, (int) (fragP->fr_fix), 2, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC16, 0);
      fragP->fr_fix += 2;
      break;
    case TAB (PCREL1632, LONG):
      /* Already set to mode 7.3; this indicates: PC indirect with
	 suppressed index, 32-bit displacement.  */
      *buffer_address++ = 0x01;
      *buffer_address++ = 0x70;
      fragP->fr_fix += 2;
      fixP = fix_new (fragP, (int) (fragP->fr_fix), 4, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC32, 0);
      fixP->fx_pcrel_adjust = 2;
      fragP->fr_fix += 4;
      break;
    case TAB (PCINDEX, BYTE):
      gas_assert (fragP->fr_fix >= 2);
      buffer_address[-2] &= ~1;
      fixP = fix_new (fragP, fragP->fr_fix - 1, 1, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC8, 0);
      fixP->fx_pcrel_adjust = 1;
      break;
    case TAB (PCINDEX, SHORT):
      gas_assert (fragP->fr_fix >= 2);
      buffer_address[-2] |= 0x1;
      buffer_address[-1] = 0x20;
      fixP = fix_new (fragP, (int) (fragP->fr_fix), 2, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC16, 0);
      fixP->fx_pcrel_adjust = 2;
      fragP->fr_fix += 2;
      break;
    case TAB (PCINDEX, LONG):
      gas_assert (fragP->fr_fix >= 2);
      buffer_address[-2] |= 0x1;
      buffer_address[-1] = 0x30;
      fixP = fix_new (fragP, (int) (fragP->fr_fix), 4, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC32, 0);
      fixP->fx_pcrel_adjust = 2;
      fragP->fr_fix += 4;
      break;
#ifdef TE_AMIGA
    case TAB (AMIGA_OUTER, LONG):
    case TAB (AMIGA_INDEX, LONG):
      fix_new (fragP, fragP->fr_fix, 4, fragP->fr_symbol,
	       fragP->fr_offset, 0, BFD_RELOC_NONE, 0);
      fragP->fr_fix += 4;
      break;
    case TAB (AMIGA_BASE, LONG):
      md_number_to_chars (fragP->fr_literal + fragP->fr_fix, 0x0170, 2);
      fix_new (fragP, fragP->fr_fix + 2, 4, fragP->fr_symbol,
	       fragP->fr_offset, 0, BFD_RELOC_NONE, 0);
      fragP->fr_fix += 6;
      break;
    case TAB (AMIGA_BASE, SHORT):
    case TAB (AMIGA_INDEX, SHORT):
    case TAB (AMIGA_OUTER, SHORT):
      fix_new (fragP, fragP->fr_fix, 2, fragP->fr_symbol, fragP->fr_offset,
	       0, BFD_RELOC_NONE, 0);
      fragP->fr_fix += 2;
      break;
    case TAB (AMIGA_DISP, LONG):
      fix_new (fragP, fragP->fr_fix, 2,
	       fragP->tc_frag_data.displacement.word_immediate,
	       0, 0, BFD_RELOC_NONE, 0);
      fragP->fr_fix += 2;
      fragP->fr_subtype = TAB (AMIGA_DISP, SHORT);
      /* Fall through.  */
    case TAB (AMIGA_IMM, BYTE):
    case TAB (AMIGA_IMM, SHORT):
    case TAB (AMIGA_IMM, LONG):
    case TAB (AMIGA_DISP, SHORT):
      {
	expressionS diff = { 0 };
	int width = md_relax_table[fragP->fr_subtype].rlx_length;
	bool folding = (fragP->fr_subtype != TAB (AMIGA_DISP, SHORT)
			&& fragP->tc_frag_data.displacement.fold_size);
	if (folding && fragP->tc_frag_data.displacement.fold_size == 1)
	  {
	    /* A byte immediate occupies the low half of its word.  */
	    fragP->fr_literal[fragP->fr_fix++] = 0;
	    width = 1;
	  }
	if (!folding && fragP->fr_subtype == TAB (AMIGA_IMM, SHORT)
	    && (fragP->fr_opcode[0] & 0xf0) == 0x70)
	  {
	    if (fragP->tc_frag_data.displacement.late_half)
	      {
		valueT v = (S_GET_VALUE (fragP->fr_symbol) + fragP->fr_offset
			    - S_GET_VALUE (fragP->tc_frag_data.displacement.subtract));
		if ((v & 1) || v < 128 || v > 254)
		  as_bad_where (fragP->fr_file, fragP->fr_line,
				_("aligned MOVEQ pair out of range"));
		fragP->fr_opcode[1] = v / 2;
	      }
	    md_number_to_chars (fragP->fr_literal + fragP->fr_fix,
				fragP->tc_frag_data.displacement.extension, 2);
	    fragP->fr_fix += 2;
	    break;
	  }
	diff.X_add_symbol = fragP->fr_symbol;
	diff.X_add_number = fragP->fr_offset;
	diff.X_op_symbol = fragP->tc_frag_data.displacement.subtract;
	diff.X_op = diff.X_op_symbol ? O_subtract : O_symbol;
	/* MOVEQ stores the byte in the preceding opcode word.  */
	fixP = fix_new_exp (fragP, fragP->fr_fix - (width == 0),
			    width ? width : 1, &diff, 0,
			    BFD_RELOC_NONE, fragP->tc_frag_data.displacement.baserel);
	if (fragP->fr_subtype == TAB (AMIGA_DISP, SHORT)
	    && !fragP->tc_frag_data.displacement.baserel)
	  fixP->fx_signed = 1;
	fragP->fr_fix += width;
	break;
      }
    case TAB (ABSTOSD, SHORT):
      gas_assert ((fragP->fr_opcode[1] & 0x3f) == 0x3a);
      fragP->fr_opcode[1] = ((fragP->fr_opcode[1] & ~0x3f)
			     | (0x28 + fragP->tc_frag_data.absolute.near_reg - ADDR0));
      fixP = fix_new (fragP, fragP->fr_fix, 2, fragP->fr_symbol,
		      fragP->fr_offset, 0, BFD_RELOC_NONE, 1);
      fragP->fr_fix += 2;
      break;
#endif
    case TAB (ABSTOPCREL, SHORT):
#ifdef TE_AMIGA
      if ((amiga_org || (amiga_org_stream && fragP->tc_frag_data.origin))
	  && S_GET_SEGMENT (fragP->fr_symbol) == absolute_section)
	{
	  if (!issword (disp))
	    as_bad_where (fragP->fr_file, fragP->fr_line,
			  _("fixed PC displacement out of range"));
	  md_number_to_chars (fragP->fr_literal + fragP->fr_fix, disp, 2);
	  fragP->fr_fix += 2;
	  break;
	}
#endif
      fixP = fix_new (fragP, fragP->fr_fix, 2, fragP->fr_symbol,
		      fragP->fr_offset, 1, RELAX_RELOC_PC16, 0);
      fragP->fr_fix += 2;
      break;
    case TAB (ABSTOPCREL, LONG):
      if (flag_keep_pcrel)
	as_bad_where (fragP->fr_file, fragP->fr_line,
		      _("Conversion of PC relative displacement to absolute"));
      /* The thing to do here is force it to ABSOLUTE LONG, since
	 ABSTOPCREL is really trying to shorten an ABSOLUTE address anyway.  */
      if ((fragP->fr_opcode[1] & 0x3F) != 0x3A)
	abort ();
      fragP->fr_opcode[1] &= ~0x3F;
      fragP->fr_opcode[1] |= 0x39;	/* Mode 7.1 */
      fixP = fix_new (fragP, fragP->fr_fix, 4, fragP->fr_symbol,
		      fragP->fr_offset, 0, RELAX_RELOC_ABS32, 0);
      fragP->fr_fix += 4;
      break;
    }
  if (fixP)
    {
      fixP->fx_file = fragP->fr_file;
      fixP->fx_line = fragP->fr_line;
    }
}

void
md_convert_frag (bfd *abfd ATTRIBUTE_UNUSED,
		 segT sec ATTRIBUTE_UNUSED,
		 fragS *fragP)
{
  md_convert_frag_1 (fragP);
}

#ifdef TE_AMIGA
/* Only evaluate arithmetic on literal equates during layout.  Bound the
   entire walk, including cycles and repeated subexpressions.  */
static bool
amiga_fixed_arithmetic (symbolS *sym, int *budget)
{
  if (!sym || --*budget < 0 || S_IS_WEAK (sym))
    return false;
  if (symbol_constant_p (sym))
    return S_GET_SEGMENT (sym) == absolute_section;
  if (S_GET_SEGMENT (sym) != expr_section && S_GET_SEGMENT (sym) != absolute_section)
    return false;
  expressionS *e = symbol_get_value_expression (sym);
  if (e->X_op == O_symbol)
    return amiga_fixed_arithmetic (e->X_add_symbol, budget);
  return ((e->X_op == O_multiply || e->X_op == O_divide
	   || e->X_op == O_modulus || e->X_op == O_add || e->X_op == O_subtract)
	  && amiga_fixed_arithmetic (e->X_add_symbol, budget)
	  && amiga_fixed_arithmetic (e->X_op_symbol, budget));
}

/* Follow EQUs of the form label+constant to the label and add up the
   constants, which can be defined after the EQU.  */
static symbolS *
amiga_label_part (symbolS *sym, valueT *sum)
{
  for (int depth = 0; depth < 8; ++depth)
    {
      /* The EQU can already have the section of its label.  */
      if (!sym || S_IS_WEAK (sym) || symbol_constant_p (sym)
	  || S_GET_SEGMENT (sym) == reg_section)
	break;
      int budget = 32;
      expressionS *e = symbol_get_value_expression (sym);
      symbolS *next = e->X_add_symbol;
      if (e->X_op == O_add)
	{
	  symbolS *add = e->X_op_symbol;
	  if (!amiga_fixed_arithmetic (add, &budget))
	    {
	      add = e->X_add_symbol;
	      next = e->X_op_symbol;
	      if (!amiga_fixed_arithmetic (add, &budget))
		break;
	    }
	  *sum += resolve_symbol_value (add);
	}
      else if (e->X_op != O_symbol)
	break;
      *sum += e->X_add_number;
      sym = next;
    }
  return sym;
}

/* A difference of two fixed distances can itself be a quick immediate.
   Account for fragments whose addresses have yet to be assigned.  */
static bool
amiga_fixed_difference (symbolS *a, symbolS *b, valueT *result)
{
  offsetT adjust;
  valueT add = 0, less = 0;
  a = amiga_label_part (a, &add);
  b = amiga_label_part (b, &less);
  if (!a || !b || !SEG_NORMAL (S_GET_SEGMENT (a))
      || S_GET_SEGMENT (a) != S_GET_SEGMENT (b)
      || !relaxable_symbol (a) || !relaxable_symbol (b)
      || !frag_offset_fixed_p (symbol_get_frag (b), symbol_get_frag (a), &adjust))
    return false;
  *result = S_GET_VALUE (a) - S_GET_VALUE (b) + adjust + add - less;
  return true;
}

/* Word alignment can separate two strings of fixed length.  Track the
   parity at the first fragment, then count every byte in the span.
   M68k instruction relaxation only adds or removes complete words.  */
static bool
amiga_word_span (symbolS *base, symbolS *target, offsetT *adjustment,
		 valueT *extra)
{
  fragS *first = symbol_get_frag (base);
  fragS *last = symbol_get_frag (target);
  if (frag_offset_fixed_p (first, last, adjustment))
    return true;
  fragS *f = seg_info (S_GET_SEGMENT (base))->frchainP->frch_root;
  valueT pos = 0, start = 0;
  bool known = true, inside = false;
  for (; f; f = f->fr_next)
    {
      if (f == first)
	{
	  if (!known)
	    return false;
	  start = pos;
	  inside = true;
	}
      if (f == last)
	{
	  *adjustment = first->fr_address - last->fr_address + pos - start;
	  return inside;
	}
      pos += f->fr_fix;
      if (f->fr_type == rs_fill)
	pos += f->fr_offset * f->fr_var;
      else if ((f->fr_type == rs_align || f->fr_type == rs_align_code)
	       && f->fr_offset > 0 && !f->fr_subtype)
	{
	  if (inside && f->fr_offset > 1)
	    {
	      /* Beyond the known parity adjustment, CNOP can add any
		 even number of bytes up to the remaining boundary.  */
	      if (f->fr_offset > 8)
		return false;
	      *extra += ((valueT) 1 << f->fr_offset) - 2;
	    }
	  pos += pos & 1;
	  known = true;
	}
      else if (inside && f->fr_type == rs_machine_dependent
	       && (TABTYPE (f->fr_subtype) == DBCCLBR
		   || TABTYPE (f->fr_subtype) == DBCCABSJ))
	{
	  /* The opcode is in fr_fix.  Allow either the displacement
	     word or the expanded sequence and use the final distance
	     only after branch relaxation.  */
	  unsigned type = TABTYPE (f->fr_subtype);
	  unsigned min_size = md_relax_table[TAB (type, SHORT)].rlx_length;
	  pos += min_size;
	  *extra += md_relax_table[TAB (type, LONG)].rlx_length - min_size;
	}
      else if (inside)
	return false;
      else if (f->fr_type != rs_machine_dependent)
	known = false;
    }
  return false;
}

/* Evaluate (base + a) - b, where BASE is a constant and the distance
   from B to A cannot change.  */
static bool
amiga_fixed_absolute (const expressionS *e, valueT *result)
{
  int budget = 32;
  symbolS *a = e->X_add_symbol, *b = e->X_op_symbol;
  if (e->X_op != O_subtract || !a || !b)
    return false;
  offsetT adjust = 0;
  valueT extra = 0;
  if (symbol_constant_p (a))
    {
      /* A known base has already been added to the constant term.  */
      if (!SEG_NORMAL (S_GET_SEGMENT (a))
	  || S_GET_SEGMENT (a) != S_GET_SEGMENT (b)
	  || !relaxable_symbol (a) || !relaxable_symbol (b)
	  || !amiga_word_span (b, a, &adjust, &extra) || extra)
	return false;
      *result = S_GET_VALUE (a) - S_GET_VALUE (b) + adjust + e->X_add_number;
      return true;
    }
  expressionS *sum = symbol_get_value_expression (a);
  if (sum->X_op != O_add)
    return false;
  symbolS *base = sum->X_add_symbol, *label = sum->X_op_symbol;
  if (!amiga_fixed_arithmetic (base, &budget))
    {
      base = sum->X_op_symbol;
      label = sum->X_add_symbol;
      if (!amiga_fixed_arithmetic (base, &budget))
	return false;
    }
  if (!SEG_NORMAL (S_GET_SEGMENT (label))
      || S_GET_SEGMENT (label) != S_GET_SEGMENT (b)
      || !relaxable_symbol (label) || !relaxable_symbol (b)
      || !amiga_word_span (b, label, &adjust, &extra) || extra)
    return false;
  *result = (resolve_symbol_value (base) + S_GET_VALUE (label)
	     - S_GET_VALUE (b) + adjust + sum->X_add_number + e->X_add_number);
  return true;
}

static bool
amiga_fixed_term (symbolS *sym, valueT *result)
{
  if (S_IS_WEAK (sym))
    return false;
  if (S_GET_SEGMENT (sym) == absolute_section && symbol_constant_p (sym))
    {
      *result = S_GET_VALUE (sym);
      return true;
    }
  if (S_GET_SEGMENT (sym) != expr_section
      && S_GET_SEGMENT (sym) != absolute_section)
    return false;
  expressionS *e = symbol_get_value_expression (sym);
  if (e->X_op != O_subtract
      || !amiga_fixed_difference (e->X_add_symbol, e->X_op_symbol, result))
    return false;
  *result += e->X_add_number;
  return true;
}

/* The value of a difference across word alignment.  */
static bool
amiga_aligned_term (symbolS *sym, valueT *result)
{
  if (S_IS_WEAK (sym) || symbol_constant_p (sym)
      || (S_GET_SEGMENT (sym) != expr_section
	  && S_GET_SEGMENT (sym) != absolute_section))
    return false;
  expressionS *e = symbol_get_value_expression (sym);
  if (e->X_op != O_subtract)
    return false;
  valueT add = 0, less = 0, extra = 0;
  offsetT adjust = 0;
  symbolS *a = amiga_label_part (e->X_add_symbol, &add);
  symbolS *b = amiga_label_part (e->X_op_symbol, &less);
  if (!a || !b || !SEG_NORMAL (S_GET_SEGMENT (a))
      || S_GET_SEGMENT (a) != S_GET_SEGMENT (b)
      || !relaxable_symbol (a) || !relaxable_symbol (b)
      || !amiga_word_span (b, a, &adjust, &extra) || extra)
    return false;
  *result = (S_GET_VALUE (a) - S_GET_VALUE (b) + adjust + add - less
	     + e->X_add_number);
  return true;
}

/* Whether F holds only a relaxable branch to TARGET, so that it goes
   away when nothing else separates the two.  */
static bool
amiga_removable_branch (fragS *f, symbolS *target)
{
  if (f->fr_type != rs_machine_dependent || f->fr_fix != 2 || f->fr_offset
      || !f->fr_symbol || f->fr_opcode != f->fr_literal
      || !M68K_CAN_REMOVE_BRANCH (f)
      || symbol_get_frag (f->fr_symbol) != symbol_get_frag (target)
      || S_GET_VALUE (f->fr_symbol) != S_GET_VALUE (target))
    return false;
  switch (f->fr_subtype)
    {
    case TAB (BRANCHBWL, SZ_UNDEF): case TAB (BRANCHBWL, BYTE):
    case TAB (BRABSJUNC, SZ_UNDEF): case TAB (BRABSJUNC, BYTE):
    case TAB (BRABSJCOND, SZ_UNDEF): case TAB (BRABSJCOND, BYTE):
    case TAB (BRANCHBW, SZ_UNDEF): case TAB (BRANCHBW, BYTE):
      return true;
    default:
      return false;
    }
}

/* Prove that a forward distance fits even if every intervening branch
   grows to its maximum size.  Leave unknown layouts at full width.  */
static bool
amiga_distance_fits (symbolS *end, symbolS *start, valueT limit)
{
  /* The labels can both be in a separate data section.  */
  segT segment = S_GET_SEGMENT (start);
  if (!SEG_NORMAL (segment) || S_GET_SEGMENT (end) != segment
      || !relaxable_symbol (start) || !relaxable_symbol (end))
    return false;
  fragS *first = symbol_get_frag (start);
  fragS *last = symbol_get_frag (end);
  valueT from = S_GET_VALUE (start) - first->fr_address;
  valueT to = S_GET_VALUE (end) - last->fr_address;
  /* In an ORG block a resolved EQU may name storage beyond the last
     emitted byte.  Its full positive offset still counts against LIMIT.  */
  if (from > (valueT) first->fr_fix
      || (to > (valueT) last->fr_fix && !amiga_origin_section (segment)))
    return false;
  if (first == last)
    return to >= from && to - from <= limit;
  if (to > limit)
    return false;
  valueT left = limit - to;
  for (fragS *f = first; f && f != last; f = f->fr_next)
    {
      valueT size = f->fr_fix - (f == first ? from : 0);
      if (size > left)
	return false;
      left -= size;
      if (f->fr_type == rs_machine_dependent)
	{
	  if (left < FRAG_VAR_SIZE)
	    return false;
	  left -= FRAG_VAR_SIZE;
	}
      else if (f->fr_type == rs_align || f->fr_type == rs_align_code
	       || f->fr_type == rs_align_test)
	{
	  if (f->fr_offset < 0 || f->fr_offset >= 16)
	    return false;
	  valueT padding = ((valueT) 1 << f->fr_offset) - 1;
	  if (padding > left)
	    return false;
	  left -= padding;
	}
      else if (f->fr_type == rs_fill)
	{
	  if (f->fr_offset < 0 || f->fr_var < 0
	      || (f->fr_var && (valueT) f->fr_offset > left / f->fr_var))
	    return false;
	  left -= f->fr_offset * f->fr_var;
	}
      else
	return false;
      if (f->fr_next == last)
	return true;
    }
  return false;
}

/* Evaluate SYM if layout cannot change its value.  The addresses of
   later fragments are not known yet, so S_GET_VALUE is not enough.  */
static bool
amiga_eval_fixed (symbolS *sym, valueT *result, int *budget)
{
  valueT x, y;
  if (!sym || --*budget < 0 || S_IS_WEAK (sym))
    return false;
  if (symbol_constant_p (sym))
    {
      *result = S_GET_VALUE (sym);
      return S_GET_SEGMENT (sym) == absolute_section;
    }
  if (S_GET_SEGMENT (sym) != expr_section
      && S_GET_SEGMENT (sym) != absolute_section)
    return false;
  expressionS *e = symbol_get_value_expression (sym);
  symbolS *a = e->X_add_symbol, *b = e->X_op_symbol;
  if (e->X_op == O_symbol)
    {
      if (!amiga_eval_fixed (a, &x, budget))
	return false;
      *result = x + e->X_add_number;
      return true;
    }
  if (!a || !b)
    return false;
  if (!amiga_eval_fixed (a, &x, budget) || !amiga_eval_fixed (b, &y, budget))
    {
      offsetT adjust = 0;
      valueT extra = 0;
      if (e->X_op != O_subtract
	  || !symbol_constant_p (a) || !symbol_constant_p (b)
	  || !SEG_NORMAL (S_GET_SEGMENT (a))
	  || S_GET_SEGMENT (a) != S_GET_SEGMENT (b)
	  || !relaxable_symbol (a) || !relaxable_symbol (b)
	  || !amiga_word_span (b, a, &adjust, &extra) || extra)
	return false;
      *result = S_GET_VALUE (a) - S_GET_VALUE (b) + adjust + e->X_add_number;
      return true;
    }
  switch (e->X_op)
    {
    case O_add: x += y; break;
    case O_subtract: x -= y; break;
    case O_multiply: x *= y; break;
    case O_divide:
    case O_modulus:
      if (!y)
	return false;
      x = (e->X_op == O_divide ? (offsetT) x / (offsetT) y
	   : (offsetT) x % (offsetT) y);
      break;
    case O_left_shift:
      if (y > 31)
	return false;
      x <<= y;
      break;
    case O_right_shift:
      if (y > 31)
	return false;
      x = (uint32_t) x >> y;
      break;
    default:
      return false;
    }
  *result = x + e->X_add_number;
  return true;
}

/* Devpac and PhxAss rank operators differently from vasm.  */
bool
amiga_old_precedence (void)
{
  return amiga_devpac || amiga_genam || amiga_native_phx;
}

static bool amiga_symbol_range (symbolS *, int64_t *, int64_t *, int *);

/* Move [LO, HI] from the start of frag F, or from FROM bytes into it, to
   frag LAST.  With ABSOLUTE these are offsets from the section start.  */
static bool
amiga_frag_range (fragS *f, fragS *last, valueT from, bool absolute,
		  int64_t *lo, int64_t *hi, int *budget)
{
  for (; f && f != last; f = f->fr_next)
    {
      offsetT fix = (f == frag_now ? frag_now_fix () : (offsetT) f->fr_fix) - from;
      int64_t mask, x, y;

      from = 0;
      *lo += fix;
      *hi += fix;
      switch (f->fr_type)
	{
	case rs_fill:
	  if (f->fr_symbol)
	    return false;
	  *lo += f->fr_offset * f->fr_var;
	  *hi += f->fr_offset * f->fr_var;
	  break;
	case rs_machine_dependent:
	  /* A folded or removed instruction can lose its opcode words.  */
	  *lo -= fix < 4 ? fix : 4;
	  *hi += FRAG_VAR_SIZE;
	  break;
	case rs_align:
	case rs_align_code:
	  if (f->fr_offset < 0 || f->fr_offset > 16)
	    return false;
	  mask = ((int64_t) 1 << f->fr_offset) - 1;
	  *hi = absolute ? (*hi + mask) & ~mask : *hi + mask;
	  if (absolute && !f->fr_subtype)
	    *lo = (*lo + mask) & ~mask;
	  break;
	case rs_org:
	  if (!absolute)
	    return false;
	  x = y = 0;
	  if (f->fr_symbol
	      && !amiga_symbol_range (f->fr_symbol, &x, &y, budget))
	    return false;
	  *lo = x + f->fr_offset;
	  *hi = y + f->fr_offset;
	  break;
	case rs_space:
	  if (!f->fr_symbol
	      || !amiga_symbol_range (f->fr_symbol, &x, &y, budget) || y < 0)
	    return false;
	  *lo += x > 0 ? x : 0;
	  *hi += y;
	  break;
	default:
	  return false;
	}
    }
  return f != NULL;
}

/* Bounds on the distance from label B to label A in one section.  */
static bool
amiga_distance_range (symbolS *a, symbolS *b, int64_t *lo, int64_t *hi,
		      int *budget)
{
  fragS *first = symbol_get_frag (b), *last = symbol_get_frag (a);

  *lo = *hi = 0;
  if (first != last
      && !amiga_frag_range (first, last, S_GET_VALUE (b) - first->fr_address,
			    false, lo, hi, budget))
    return false;
  *lo += S_GET_VALUE (a) - last->fr_address;
  *hi += S_GET_VALUE (a) - last->fr_address;
  if (first == last)
    {
      *lo -= S_GET_VALUE (b) - first->fr_address;
      *hi = *lo;
    }
  return true;
}

static bool
amiga_label (symbolS *sym)
{
  return (!S_IS_WEAK (sym) && symbol_constant_p (sym)
	  && SEG_NORMAL (S_GET_SEGMENT (sym)));
}

/* Bounds on SYM before layout, whatever size its instructions get.  A
   label has a value only in a fixed image.  */
static bool
amiga_symbol_range (symbolS *sym, int64_t *lo, int64_t *hi, int *budget)
{
  segT segment = S_GET_SEGMENT (sym);

  if (--*budget < 0 || S_IS_WEAK (sym))
    return false;
  if (symbol_constant_p (sym))
    {
      if (segment == absolute_section)
	{
	  *lo = *hi = (int32_t) S_GET_VALUE (sym);
	  return true;
	}
      if (!amiga_org || !SEG_NORMAL (segment) || !amiga_origin_section (segment))
	return false;
      fragS *last = symbol_get_frag (sym);
      /* Each ORG block is a subsection that starts with its address.  */
      frchainS *chain = seg_info (segment)->frchainP;
      for (; chain; chain = chain->frch_next)
	{
	  *lo = *hi = 0;
	  if (amiga_frag_range (chain->frch_root, last, 0, true, lo, hi,
				budget))
	    break;
	}
      if (!chain)
	return false;
      *lo += S_GET_VALUE (sym) - last->fr_address;
      *hi += S_GET_VALUE (sym) - last->fr_address;
      return true;
    }
  if (segment != expr_section && segment != absolute_section
      && !symbol_equated_p (sym))
    return false;

  expressionS *e = symbol_get_value_expression (sym);
  symbolS *a = e->X_add_symbol, *b = e->X_op_symbol;
  int64_t x, y, v, w;
  if (e->X_op == O_symbol)
    {
      if (!amiga_symbol_range (a, &x, &y, budget))
	return false;
    }
  else if (e->X_op == O_subtract && amiga_label (a) && amiga_label (b)
	   && S_GET_SEGMENT (a) == S_GET_SEGMENT (b))
    {
      if (!amiga_distance_range (a, b, &x, &y, budget))
	{
	  if (!amiga_distance_range (b, a, &v, &w, budget))
	    return false;
	  x = -w;
	  y = -v;
	}
    }
  else
    {
      if (!a || !b || (e->X_op != O_add && e->X_op != O_subtract
		       && e->X_op != O_multiply && e->X_op != O_divide)
	  || !amiga_symbol_range (a, &x, &y, budget)
	  || !amiga_symbol_range (b, &v, &w, budget))
	return false;
      if (e->X_op == O_add)
	{
	  x += v;
	  y += w;
	}
      else if (e->X_op == O_subtract)
	{
	  x -= w;
	  y -= v;
	}
      else if (v != w || v <= 0 || v > 65536)
	return false;
      else if (e->X_op == O_multiply)
	{
	  x *= v;
	  y *= v;
	}
      else
	{
	  x /= v;
	  y /= v;
	}
    }
  *lo = x + e->X_add_number;
  *hi = y + e->X_add_number;
  return *lo >= INT32_MIN && *hi <= INT32_MAX;
}

/* Bounds on EXP while the source is still being read.  */
bool
amiga_expression_range (expressionS *exp, int64_t *lo, int64_t *hi)
{
  int budget = 32;

  if (exp->X_op == O_constant)
    {
      *lo = *hi = (int32_t) exp->X_add_number;
      return true;
    }
  if (exp->X_op == O_symbol && !exp->X_add_number)
    return amiga_symbol_range (exp->X_add_symbol, lo, hi, &budget);
  if (exp->X_op != O_symbol && exp->X_op != O_add && exp->X_op != O_subtract
      && exp->X_op != O_multiply && exp->X_op != O_divide)
    return false;
  return amiga_symbol_range (make_expr_symbol (exp), lo, hi, &budget);
}

/* Whether SYM is an immediate from -LIMIT - 1 to LIMIT, even if the code
   inside a label distance still grows.  */
static bool
amiga_value_fits (symbolS *sym, offsetT offset, valueT limit)
{
  int budget = 32;
  valueT v;
  if (amiga_eval_fixed (sym, &v, &budget))
    return v + offset + limit + 1 < 2 * limit + 2;
  if (offset || S_IS_WEAK (sym) || symbol_constant_p (sym)
      || (S_GET_SEGMENT (sym) != expr_section
	  && S_GET_SEGMENT (sym) != absolute_section))
    return false;
  expressionS *e = symbol_get_value_expression (sym);
  if (e->X_op == O_divide && !e->X_add_number
      && amiga_eval_fixed (e->X_op_symbol, &v, &budget) && v && v < 65536
      && !symbol_constant_p (e->X_add_symbol)
      && S_GET_SEGMENT (e->X_add_symbol) != undefined_section)
    {
      e = symbol_get_value_expression (e->X_add_symbol);
      limit *= v;
    }
  return (e->X_op == O_subtract && !e->X_add_number
	  && (amiga_distance_fits (e->X_add_symbol, e->X_op_symbol, limit)
	      || amiga_distance_fits (e->X_op_symbol, e->X_add_symbol, limit)));
}
#endif

#ifdef TE_AMIGA
/* A base displacement is independent of the instruction address.  Check
   resolved EQU differences on each layout pass, growing at most once.  */
long
amiga_relax_frag (segT segment, fragS *fragP, long stretch)
{
  bool indexed = fragP->fr_subtype == TAB (AMIGA_INDEX, SHORT);
  bool outer = fragP->fr_subtype == TAB (AMIGA_OUTER, SHORT);
  if (!indexed && !outer && fragP->fr_subtype != TAB (AMIGA_BASE, SHORT)
      && !(fragP->fr_subtype == TAB (AMIGA_DISP, SHORT)
	   && fragP->tc_frag_data.displacement.can_grow
	   && !fragP->tc_frag_data.displacement.subtract
	   && !fragP->tc_frag_data.displacement.word_immediate
	   && !fragP->tc_frag_data.displacement.baserel))
    return relax_frag (segment, fragP, stretch);

  symbolS *sym = fragP->fr_symbol;
  /* An external outer displacement may be an address.  */
  if (outer && !S_IS_DEFINED (sym))
    {
      fragP->fr_opcode[1] |= 1;
      fragP->fr_subtype = TAB (AMIGA_OUTER, LONG);
      return 2;
    }
  if (S_IS_DEFINED (sym) && !S_IS_WEAK (sym))
    {
      valueT value = resolve_symbol_value (sym) + fragP->fr_offset;
      bool program = (SEG_NORMAL (S_GET_SEGMENT (sym))
		      && !amiga_org && !amiga_org_stream);
      if (program
	  || (S_GET_SEGMENT (sym) == absolute_section && !issword (value)))
	{
	  if (indexed)
	    {
	      fragP->fr_literal[fragP->fr_fix - 1] |= 0x10;
	      fragP->fr_subtype = TAB (AMIGA_INDEX, LONG);
	      return 2;
	    }
	  if (outer)
	    {
	      fragP->fr_opcode[1] |= 1;
	      fragP->fr_subtype = TAB (AMIGA_OUTER, LONG);
	      return 2;
	    }
	  /* Mode 5 to mode 6, in either MOVE operand.  */
	  if (fragP->tc_frag_data.displacement.source)
	    fragP->fr_opcode[1] += 8;
	  else
	    fragP->fr_opcode[1] += 0x40;
	  fragP->fr_subtype = TAB (AMIGA_BASE, LONG);
	  return 4;
	}
    }
  return 0;
}
#endif

#ifdef TE_AMIGA
/* A constant in n(PC) is the displacement itself, whether it is defined
   before or after its use.  In a fixed image it is a target address.  */
static bool
amiga_pc_constant (symbolS *sym, valueT *value)
{
  return (amiga_mot && !amiga_org && !amiga_org_stream && sym
	  && amiga_fixed_term (sym, value));
}

void
amiga_validate_fix (fixS *fixP, segT segment)
{
  valueT value;

  if (!amiga_mot || !fixP->fx_pcrel || fixP->fx_subsy || !fixP->fx_addsy)
    return;
  if (!(fixP->tc_fix_data & AMIGA_FIX_PC_OPERAND))
    {
      /* A constant branch destination is an address in a fixed image and
	 otherwise an offset in this section, also when defined later.  */
      if (!amiga_org_stream && amiga_fixed_term (fixP->fx_addsy, &value))
	{
	  fixP->fx_offset += value;
	  fixP->fx_addsy = section_symbol (segment);
	  fixP->fx_signed = 1;
	}
      return;
    }
  if (!amiga_pc_constant (fixP->fx_addsy, &value))
    return;
  fixP->fx_offset += value;
  fixP->fx_addsy = NULL;
  fixP->fx_pcrel = 0;
  fixP->fx_pcrel_adjust = 0;
  fixP->fx_signed = 1;
  fixP->fx_r_type = (fixP->fx_size == 1 ? BFD_RELOC_8
		     : fixP->fx_size == 2 ? BFD_RELOC_16 : BFD_RELOC_32);
}

/* Finish a relaxable PC operand whose displacement is a constant.  */
static bool
amiga_fix_pc_constant (fragS *fragP)
{
  bool indexed = TABTYPE (fragP->fr_subtype) == PCINDEX;
  char *p = fragP->fr_literal + fragP->fr_fix;
  valueT value;

  if (!amiga_pc_constant (fragP->fr_symbol, &value))
    return false;
  value += fragP->fr_offset;
  bool wide = !issword (value);
  if (indexed && issbyte (value))
    {
      p[-2] &= ~1;
      p[-1] = value;
    }
  else if ((indexed || wide)
	   && (cpu_of_arch (current_architecture) < m68020
	       || arch_coldfire_p (current_architecture)))
    as_bad_where (fragP->fr_file, fragP->fr_line,
		  _("displacement out of range"));
  else
    {
      if (indexed)
	{
	  p[-2] |= 1;
	  p[-1] = wide ? 0x30 : 0x20;
	}
      else if (wide)
	{
	  /* Mode 7.3 is already set.  Suppress the index.  */
	  *p++ = 0x01;
	  *p++ = 0x70;
	  fragP->fr_fix += 2;
	}
      else
	fragP->fr_opcode[1] = (fragP->fr_opcode[1] & ~0x3f) | 0x3a;
      md_number_to_chars (p, value, wide ? 4 : 2);
      fragP->fr_fix += wide ? 4 : 2;
    }
  frag_wane (fragP);
  return true;
}
#endif

/* Force truly undefined symbols to their maximum size, and generally set up
   the frag list to be relaxed
   */
int
md_estimate_size_before_relax (fragS *fragP, segT segment)
{
#ifdef TE_AMIGA
  if (fragP->fr_subtype == TAB (PCREL1632, SZ_UNDEF)
      || fragP->fr_subtype == TAB (PCINDEX, SZ_UNDEF))
    {
      offsetT old_fix = fragP->fr_fix;
      if (amiga_fix_pc_constant (fragP))
	return fragP->fr_fix - old_fix;
    }
#endif
  /* Handle SZ_UNDEF first, it can be changed to BYTE or SHORT.  */
  switch (fragP->fr_subtype)
    {
    case TAB (BRANCHBWL, SZ_UNDEF):
    case TAB (BRANCHBWPL, SZ_UNDEF):
    case TAB (BRABSJUNC, SZ_UNDEF):
    case TAB (BRABSJCOND, SZ_UNDEF):
      {
	if (S_GET_SEGMENT (fragP->fr_symbol) == segment
	    && relaxable_symbol (fragP->fr_symbol))
	  {
	    fragP->fr_subtype = TAB (TABTYPE (fragP->fr_subtype), BYTE);
	  }
	else if (flag_short_refs || flag_small_code)
	  {
	    /* Symbol is undefined and we want short ref.  */
	    fragP->fr_subtype = TAB (TABTYPE (fragP->fr_subtype), SHORT);
	  }
	else
	  {
	    /* Symbol is still undefined.  Make it LONG.  */
	    fragP->fr_subtype = TAB (TABTYPE (fragP->fr_subtype), LONG);
	  }
	break;
      }

    case TAB (BRANCHBW, SZ_UNDEF):
      {
	if (S_GET_SEGMENT (fragP->fr_symbol) == segment
	    && relaxable_symbol (fragP->fr_symbol))
	  {
	    fragP->fr_subtype = TAB (TABTYPE (fragP->fr_subtype), BYTE);
	  }
	else
	  {
	    /* Symbol is undefined and we don't have long branches.  */
	    fragP->fr_subtype = TAB (TABTYPE (fragP->fr_subtype), SHORT);
	  }
	break;
      }

    case TAB (FBRANCH, SZ_UNDEF):
    case TAB (DBCCLBR, SZ_UNDEF):
    case TAB (DBCCABSJ, SZ_UNDEF):
    case TAB (PCREL1632, SZ_UNDEF):
      {
	if ((S_GET_SEGMENT (fragP->fr_symbol) == segment
	     && relaxable_symbol (fragP->fr_symbol))
	    || flag_short_refs)
	  {
	    fragP->fr_subtype = TAB (TABTYPE (fragP->fr_subtype), SHORT);
	  }
	else
	  {
	    fragP->fr_subtype = TAB (TABTYPE (fragP->fr_subtype), LONG);
	  }
	break;
      }

    case TAB (PCINDEX, SZ_UNDEF):
      if (
#ifdef TE_AMIGA
	  (amiga_org_stream && fragP->tc_frag_data.origin
	   && fragP->fr_symbol == &abs_symbol) ||
#endif
	  (S_GET_SEGMENT (fragP->fr_symbol) == segment
	   && relaxable_symbol (fragP->fr_symbol)))
	{
	  fragP->fr_subtype = TAB (PCINDEX, BYTE);
	}
      else
	{
	  fragP->fr_subtype = TAB (PCINDEX, LONG);
	}
      break;

#ifdef TE_AMIGA
    case TAB (AMIGA_BASE, SHORT):
    case TAB (AMIGA_OUTER, SHORT):
      break;
    case TAB (AMIGA_INDEX, SHORT):
      {
	valueT v;
	/* Memory indirect modes have no brief format.  */
	if (!(fragP->fr_literal[fragP->fr_fix - 1] & 0x47)
	    && (amiga_fixed_term (fragP->fr_symbol, &v)
		|| amiga_aligned_term (fragP->fr_symbol, &v)))
	  {
	    v += fragP->fr_offset;
	    if (v + 128 >= 256)
	      break;
	    fragP->fr_literal[fragP->fr_fix - 2] &= ~1;
	    fragP->fr_literal[fragP->fr_fix - 1] = v;
	    frag_wane (fragP);
	    return 0;
	  }
      }
      break;
    case TAB (AMIGA_REGS, SZ_UNDEF):
      {
	symbolS *list = fragP->fr_symbol;
	unsigned char *code = (unsigned char *) fragP->fr_opcode;
	bool fp = code[0] == 0xf2;
	int value = S_GET_VALUE (list);
	/* REG stores the complement of a mask, EQUR a register.  */
	int mask = (value < 0 ? ~value
		    : value >= DATA0 && value <= DATA7 ? 1 << (value - DATA0)
		    : value >= ADDR0 && value <= ADDR7 ? 1 << (value - ADDR0 + 8)
		    : value >= FP0 && value <= FP7 ? 1 << (value - FP0 + 16) : 0);
	if (S_GET_SEGMENT (list) != reg_section)
	  as_bad_where (fragP->fr_file, fragP->fr_line,
			_("register list `%s' is not defined"),
			S_GET_NAME (list));
	else if (mask & (fp ? 0x700ffff : 0x7ff0000))
	  as_bad_where (fragP->fr_file, fragP->fr_line,
			_("wrong register in register list `%s'"),
			S_GET_NAME (list));
	else if (!mask && !fragP->tc_frag_data.displacement.keep_zero)
	  {
	    int size = (fragP->fr_literal + fragP->fr_fix
			- (char *) fragP->fr_opcode);
	    fragP->fr_fix -= size;
	    frag_wane (fragP);
	    return -size;
	  }
	bool push = (code[1] & 0x38) == 0x20;
	if (fp)
	  code[3] = push ? mask >> 16 : reverse_8_bits (mask >> 16);
	else
	  md_number_to_chars (fragP->fr_opcode + 2,
			      push ? reverse_16_bits (mask) : mask, 2);
	frag_wane (fragP);
      }
      return 0;
    case TAB (AMIGA_IMM, SZ_UNDEF):
      {
	bool suba = (fragP->fr_opcode[0] & 0xf0) == 0x90;
	bool address_word = !(fragP->fr_opcode[0] & 1);
	bool adda = suba || (fragP->fr_opcode[0] & 0xf0) == 0xd0;
	bool movea = (fragP->fr_opcode[1] & 0x40) != 0;
	symbolS *base = fragP->tc_frag_data.displacement.subtract;
	symbolS *target = fragP->fr_symbol;
	bool cmp = (fragP->fr_opcode[0] & 0xf0) == 0xb0;
	unsigned first = (unsigned char) fragP->fr_opcode[0];
	unsigned size = fragP->fr_opcode[1] & 0xc0;
	unsigned bytes = fragP->tc_frag_data.displacement.fold_size;
	if (bytes)
	  {
	    int budget = 32;
	    valueT v;
	    if (amiga_eval_fixed (target, &v, &budget))
	      {
		valueT mask = 0xffffffffu >> (32 - 8 * bytes);
		unsigned op = 0;
		v += fragP->fr_offset;
		if (!(v & 0xffffffffu))
		  op = fragP->tc_frag_data.displacement.fold_zero;
		else if ((v & 0xffffffffu) == 0xffffffffu || v == mask)
		  op = fragP->tc_frag_data.displacement.fold_ones;
		else if (v <= 8 && fragP->tc_frag_data.displacement.fold_quick)
		  op = (fragP->tc_frag_data.displacement.fold_quick
			| ((v & 7) << 9));
		if (op)
		  {
		    md_number_to_chars (fragP->fr_opcode, op, 2);
		    frag_wane (fragP);
		    return 0;
		  }
	      }
	    fragP->fr_subtype = (bytes == 4 ? TAB (AMIGA_IMM, LONG)
				 : TAB (AMIGA_IMM, SHORT));
	    break;
	  }
	if ((adda && size != 0xc0) || first == 4 || first == 6)
	  {
	    int budget = 32;
	    valueT v;
	    if (amiga_eval_fixed (target, &v, &budget))
	      {
		v += fragP->fr_offset;
		if (v >= 1 && v <= 8)
		  {
		    unsigned reg = adda ? (first >> 1) & 7 : fragP->fr_opcode[1] & 7;
		    fragP->fr_opcode[0] = ((suba || first == 4 ? 0x51 : 0x50)
					    | ((v & 7) << 1));
		    fragP->fr_opcode[1] = size | reg;
		    frag_wane (fragP);
		    return 0;
		  }
	      }
	    fragP->fr_subtype = size == 0x80 ? TAB (AMIGA_IMM, LONG)
					     : TAB (AMIGA_IMM, SHORT);
	    break;
	  }
	if (cmp && size == 0xc0)
	  {
	    int budget = 32;
	    fragP->fr_subtype = TAB (AMIGA_IMM, LONG);
	    valueT v;
	    if (amiga_eval_fixed (target, &v, &budget))
	      {
		v += fragP->fr_offset;
		if (!v && fragP->tc_frag_data.displacement.tst_an)
		  {
		    fragP->fr_opcode[1] = 0x88 | ((first >> 1) & 7);
		    fragP->fr_opcode[0] = 0x4a;
		    frag_wane (fragP);
		    return 0;
		  }
		if (issword (v))
		  {
		    fragP->fr_opcode[0] &= ~1;
		    fragP->fr_subtype = TAB (AMIGA_IMM, SHORT);
		  }
	      }
	    break;
	  }
	if (cmp || (unsigned char) fragP->fr_opcode[0] == 0x0c)
	  {
	    int budget = 32;
	    valueT v;
	    if (amiga_eval_fixed (target, &v, &budget) && !v)
	      {
		if (cmp)
		  fragP->fr_opcode[1] = ((fragP->fr_opcode[1] & 0xc0)
					 | ((fragP->fr_opcode[0] >> 1) & 7));
		fragP->fr_opcode[0] = 0x4a;
		frag_wane (fragP);
		return 0;
	      }
	    fragP->fr_subtype = (fragP->fr_opcode[1] & 0x80)
	      ? TAB (AMIGA_IMM, LONG) : TAB (AMIGA_IMM, SHORT);
	    break;
	  }
	valueT lhs, rhs = 0;
	bool fixed_add = false;
	if (adda && !amiga_native_phx)
	  {
	    int arithmetic_budget = 32;
	    if (!base && amiga_eval_fixed (target, &lhs, &arithmetic_budget))
	      fixed_add = true;
	    else
	      fixed_add = ((base && amiga_fixed_difference (target, base, &lhs))
			   || (amiga_fixed_term (target, &lhs)
			       && (!base || amiga_fixed_term (base, &rhs))));
	  }
	if (fixed_add)
	  {
	    valueT v = lhs - rhs + fragP->fr_offset;
	    if (suba)
	      v = -v;
	    if (!v && !(base && !address_word)
		&& (!address_word || !amiga_devpac)
		&& !fragP->tc_frag_data.displacement.no_lea
		&& fragP->fr_fix >= 2
		&& fragP->fr_opcode == fragP->fr_literal + fragP->fr_fix - 2)
	      {
		fragP->fr_fix -= 2;
		frag_wane (fragP);
		return -2;
	      }
	    if (v && v + 8 <= 16)
	      {
		unsigned reg = (fragP->fr_opcode[0] >> 1) & 7;
		fragP->fr_opcode[0] = ((v > 8 ? 0x51 : 0x50)
				       | (((v > 8 ? -v : v) & 7) << 1));
		fragP->fr_opcode[1] = ((address_word
				       ? 0x48 : 0x88) | reg);
		frag_wane (fragP);
		return 0;
	      }
	    if ((suba || address_word
		 || (!base && !fragP->tc_frag_data.displacement.no_lea))
		&& v + 32768 < 65536
		&& !(suba && address_word && v == (valueT) -32768))
	      {
		unsigned reg = (fragP->fr_opcode[0] >> 1) & 7;
		fragP->fr_opcode[0] = 0x41 | (reg << 1);
		fragP->fr_opcode[1] = 0xe8 | reg;
		md_number_to_chars (fragP->fr_literal + fragP->fr_fix, v, 2);
		fragP->fr_fix += 2;
		frag_wane (fragP);
		return 2;
	      }
	  }
	if (suba || (adda && address_word))
	  {
	    /* ADDA.W and LEA sign-extend the same word.  Keep its
	       original fixup if a forward expression is still pending.  */
	    if (!suba && (base || amiga_devpac
			  || S_GET_SEGMENT (target) != undefined_section))
	      {
		unsigned reg = (fragP->fr_opcode[0] >> 1) & 7;
		fragP->fr_opcode[0] = 0x41 | (reg << 1);
		fragP->fr_opcode[1] = 0xe8 | reg;
	      }
	    fragP->fr_subtype = address_word ? TAB (AMIGA_IMM, SHORT) : TAB (AMIGA_IMM, LONG);
	    break;
	  }
	/* A forward EQU can become an absolute byte.  Ordinary addresses
	   still need the full longword and its relocation.  */
	if (!base && !adda && !movea && !S_IS_WEAK (target)
	    && (S_GET_SEGMENT (target) == absolute_section
		|| S_GET_SEGMENT (target) == expr_section))
	  {
	    /* An intervening EVEN can leave a temporary value of zero
	       for an absolute length.  Bound the actual distance instead.  */
	    expressionS *value = symbol_get_value_expression (target);
	    if (value->X_op == O_subtract && !value->X_add_number)
	      {
		base = value->X_op_symbol;
		target = value->X_add_symbol;
	      }
	  }
	offsetT adjustment = 0;
	valueT extra = 0;
	int budget = 32;
	if (!adda && !movea && !amiga_native_phx
	    && (base ? (amiga_distance_fits (target, base, 65535)
			&& amiga_word_span (base, target, &adjustment, &extra))
		     : amiga_fixed_arithmetic (target, &budget)))
	  {
	    valueT v = (resolve_symbol_value (target) + fragP->fr_offset + adjustment
			- (base ? S_GET_VALUE (base) : 0));
	    unsigned reg = (fragP->fr_opcode[0] >> 1) & 7;
	    unsigned byte;
	    unsigned second
	      = amiga_constant_pair (v, reg, &byte,
				     fragP->tc_frag_data.displacement.no_swap);
	    /* A MOVEQ followed by ADD.W is valid throughout this range.
	       Fill in the actual half-distance after alignment settles.  */
	    if (extra && ((second & 0xf000) != 0xd000 || v < 128
			  || v > 254 || extra > 254 - v))
	      second = 0;
	    if (second)
	      {
		fragP->tc_frag_data.displacement.late_half = extra != 0;
		if (extra)
		  {
		    fragP->fr_symbol = target;
		    fragP->tc_frag_data.displacement.subtract = base;
		  }
		fragP->tc_frag_data.displacement.extension = second;
		fragP->fr_opcode[0] = 0x70 | (reg << 1);
		fragP->fr_opcode[1] = byte;
		fragP->fr_subtype = TAB (AMIGA_IMM, SHORT);
		break;
	      }
	  }
	bool fits = base
	  ? (fragP->fr_offset >= -(movea || adda ? 32768 : 128)
	     && fragP->fr_offset <= (movea || adda ? 32767 : 127)
	     && (amiga_distance_fits (target, base,
				      (movea || adda ? 32767 : 127) - fragP->fr_offset)
		 || amiga_distance_fits (base, target,
					 (movea || adda ? 32767 : 127) + fragP->fr_offset)))
	  : amiga_value_fits (target, fragP->fr_offset, adda ? 32767 : 127);
	if (adda && !base && !fits && S_GET_SEGMENT (target) == expr_section)
	  {
	    expressionS *value = symbol_get_value_expression (target);
	    if (value->X_op == O_subtract && !value->X_add_number)
	      fits = (amiga_distance_fits (value->X_add_symbol,
					   value->X_op_symbol, 32767)
		      || amiga_distance_fits (value->X_op_symbol,
					      value->X_add_symbol, 32767));
	  }
	if (!fits)
	  fragP->fr_subtype = TAB (AMIGA_IMM, LONG);
	else if (adda && fragP->tc_frag_data.displacement.no_lea)
	  {
	    fragP->fr_opcode[0] &= ~1;
	    fragP->fr_subtype = TAB (AMIGA_IMM, SHORT);
	  }
	else if (adda)
	  {
	    unsigned reg = (fragP->fr_opcode[0] >> 1) & 7;
	    fragP->fr_opcode[0] = 0x41 | (reg << 1);
	    fragP->fr_opcode[1] = 0xe8 | reg;
	    fragP->fr_subtype = TAB (AMIGA_IMM, SHORT);
	  }
	else if (movea)
	  {
	    fragP->fr_opcode[0] |= 0x10;
	    fragP->fr_subtype = TAB (AMIGA_IMM, SHORT);
	  }
	else
	  {
	    fragP->fr_opcode[0] = 0x70 | (fragP->fr_opcode[0] & 0x0e);
	    fragP->fr_opcode[1] = 0;
	    fragP->fr_subtype = TAB (AMIGA_IMM, BYTE);
	  }
      }
      break;
    case TAB (AMIGA_DISP, SHORT):
      {
	symbolS *a = fragP->fr_symbol;
	symbolS *b = fragP->tc_frag_data.displacement.subtract;
	symbolS *imm = fragP->tc_frag_data.displacement.word_immediate;
	if (imm)
	  {
	    if (S_GET_SEGMENT (imm) == absolute_section
		&& !S_IS_WEAK (imm) && !S_GET_VALUE (imm))
	      {
		unsigned char *code = (unsigned char *) fragP->fr_opcode;
		if (code[0] == 0x0c)
		  code[0] = 0x4a;
		else
		  {
		    code[1] = 0x68 | ((code[0] >> 1) & 7);
		    code[0] = 0x42;
		    fragP->tc_frag_data.displacement.source = true;
		  }
		imm = NULL;
		fragP->tc_frag_data.displacement.word_immediate = NULL;
	      }
	  }
	int budget = 32;
	valueT displacement;
	bool fixed = amiga_fixed_arithmetic (a, &budget);
	/* The forward RS/EQU in LEA offset(An),An can be a quick
	   adjustment.  Retain the O11 setting at the instruction.  */
	unsigned char *code = (unsigned char *) fragP->fr_opcode;
	if ((code[0] & 0xf1) == 0x41
	    && code[1] == (0xe8 | ((code[0] >> 1) & 7))
	    && !b && amiga_fixed_term (a, &displacement))
	  {
	    displacement += fragP->fr_offset;
	    if (!displacement && !fragP->tc_frag_data.displacement.keep_zero
		&& fragP->fr_fix >= 2
		&& fragP->fr_opcode == fragP->fr_literal + fragP->fr_fix - 2)
	      {
		fragP->fr_fix -= 2;
		frag_wane (fragP);
		return -2;
	      }
	    if (fragP->tc_frag_data.displacement.lea_quick
		&& displacement && displacement + 8 <= 16)
	      {
		int delta = (offsetT) displacement;
		code[1] = 0x88 | (code[1] & 7);
		code[0] = 0x50 | (delta < 0) | ((abs (delta) & 7) << 1);
		frag_wane (fragP);
		return 0;
	      }
	  }
	/* Only fold labels at the same fixed position.  Coinciding
	   provisional addresses in different fragments can still move.  */
	if (!fragP->tc_frag_data.displacement.keep_zero
	    && S_IS_DEFINED (a) && !S_IS_WEAK (a)
	    && (b ? (S_IS_DEFINED (b) && !S_IS_WEAK (b)
		     && amiga_fixed_difference (a, b, &displacement)
		     && displacement + fragP->fr_offset == 0)
		  : (fixed ? resolve_symbol_value (a) + fragP->fr_offset == 0
			   : (amiga_fixed_term (a, &displacement)
			      && displacement + fragP->fr_offset == 0))))
	  {
	    if (fragP->tc_frag_data.displacement.source)
	      fragP->fr_opcode[1] = (fragP->fr_opcode[1] & 0xc7) | 0x10;
	    else
	      {
		fragP->fr_opcode[0] &= ~1;
		fragP->fr_opcode[1] = (fragP->fr_opcode[1] & 0x3f) | 0x80;
	      }
	    if (!imm)
	      {
		frag_wane (fragP);
		return 0;
	      }
	    fragP->fr_symbol = imm;
	    fragP->tc_frag_data.displacement.word_immediate = NULL;
	    fragP->tc_frag_data.displacement.subtract = NULL;
	    fragP->tc_frag_data.displacement.baserel = false;
	  }
	else if (imm)
	  fragP->fr_subtype = TAB (AMIGA_DISP, LONG);
	break;
      }
    case TAB (AMIGA_ABS, SZ_UNDEF):
#endif
    case TAB (ABSTOPCREL, SZ_UNDEF):
      {
#ifdef TE_AMIGA
	/* Never relax an absolute reference into a PC displacement
	   between a movable loader and a fixed block.  */
	fragS *origin = NULL;
	if (amiga_org_stream && S_GET_SEGMENT (fragP->fr_symbol) == segment)
	  {
	    origin = symbol_get_frag (fragP->fr_symbol)->tc_frag_data.origin;
	    if (origin)
	      {
		if (origin != fragP->tc_frag_data.origin)
		  fragP->tc_frag_data.absolute.no_pc = true;
		if (origin != fragP->tc_frag_data.origin
		    && fragP->tc_frag_data.absolute.from_movea)
		  {
		    /* Restore MOVEA.L before choosing an immediate width.  */
		    fragP->fr_opcode[0] = 0x20 | (fragP->fr_opcode[0] & 0x0e);
		    fragP->fr_opcode[1] = 0x7c;
		    fragP->fr_subtype = TAB (AMIGA_ABS, SZ_UNDEF);
		  }
	      }
	  }
	/* A low ORG and a bounded distance suffice even before layout.
	   Express the final word as a difference from that ORG so that
	   padding and branch relaxation are accounted for exactly.  */
	if ((origin || amiga_origin_section (segment)) && amiga_optimize
	    && !fragP->tc_frag_data.absolute.no_abs_short
	    && S_GET_SEGMENT (fragP->fr_symbol) == segment)
	  for (struct amiga_origin *o = amiga_low_origins; o; o = o->next)
	    {
	      if (origin && symbol_get_frag (o->base) != origin)
		continue;
	      offsetT start = o->address + fragP->fr_offset;
	      if (start < -32768 || start > 32767
		  || !amiga_distance_fits (fragP->fr_symbol, o->base, 32767 - start))
		continue;
	      unsigned char *code = (unsigned char *) fragP->fr_opcode;
	      if (origin && fragP->tc_frag_data.absolute.from_movea)
		{
		  /* Low fixed addresses fit MOVEA.W without changing flags.  */
		  code[0] = 0x30 | (code[0] & 0x0e);
		  code[1] = 0x7c;
		}
	      else if ((code[0] & 0xf1) == 0x20 && code[1] == 0x7c)
		code[0] |= 0x10;
	      else if (fragP->fr_subtype == TAB (AMIGA_ABS, SZ_UNDEF)
		  && (code[0] & 0xf0) >= 0x10 && (code[0] & 0xf0) <= 0x30
		  && (code[0] & 0xf) == 3 && (code[1] & 0xc0) == 0xc0)
		code[0] &= ~2;
	      else if ((code[1] & 0x3f) == 0x39 || (code[1] & 0x3f) == 0x3a)
		code[1] &= ~3;
	      else
		break;
	      expressionS diff = { .X_op = O_subtract, .X_add_symbol = fragP->fr_symbol,
				   .X_op_symbol = o->base, .X_add_number = start };
	      fix_new_exp (fragP, fragP->fr_fix, 2, &diff, 0, BFD_RELOC_NONE, 0);
	      fragP->fr_fix += 2;
	      frag_wane (fragP);
	      return 2;
	    }
	if (fragP->fr_subtype == TAB (AMIGA_ABS, SZ_UNDEF))
	  {
	    unsigned char *code = (unsigned char *) fragP->fr_opcode;
	    symbolS *sym = fragP->fr_symbol;
	    expressionS exp = { .X_op = O_symbol, .X_add_symbol = sym,
				.X_add_number = fragP->fr_offset };
	    bool fits = false;
	    if (symbol_constant_p (sym))
	      fits = (S_GET_SEGMENT (sym) == absolute_section && !S_IS_WEAK (sym)
		      && issword (S_GET_VALUE (sym) + fragP->fr_offset));
	    else if (S_GET_SEGMENT (sym) == expr_section
		     || S_GET_SEGMENT (sym) == absolute_section)
	      {
		valueT value;
		exp = *symbol_get_value_expression (sym);
		exp.X_add_number += fragP->fr_offset;
		fits = (!fragP->tc_frag_data.absolute.no_abs_short
			&& amiga_fixed_absolute (&exp, &value)
			&& issword ((offsetT) value));
	      }
	    if (fits)
	      {
		if ((code[0] & 0xf0) >= 0x10 && (code[0] & 0xf0) <= 0x30
		    && (code[0] & 0xf) == 3 && (code[1] & 0xc0) == 0xc0)
		  code[0] &= ~2;
		else
		  code[1] &= ~1;
		fix_new_exp (fragP, fragP->fr_fix, 2, &exp, 0, BFD_RELOC_16, 0);
		fragP->fr_fix += 2;
		frag_wane (fragP);
		return 2;
	      }
	    fix_new_exp (fragP, fragP->fr_fix, 4, &exp, 0, BFD_RELOC_32, 0);
	    fragP->fr_fix += 4;
	    frag_wane (fragP);
	    return 4;
	  }
	if (amiga_mot && S_GET_SEGMENT (fragP->fr_symbol) == expr_section)
	  {
	    expressionS *sum = symbol_get_value_expression (fragP->fr_symbol);
	    if (sum->X_op == O_add && sum->X_op_symbol && sum->X_add_symbol
		&& S_GET_SEGMENT (sum->X_op_symbol) == absolute_section
		&& !S_IS_WEAK (sum->X_op_symbol))
	      {
		fragP->fr_offset += sum->X_add_number + S_GET_VALUE (sum->X_op_symbol);
		fragP->fr_symbol = sum->X_add_symbol;
	      }
	  }
	if (amiga_mot && !fragP->tc_frag_data.absolute.no_abs_short
	    && S_GET_SEGMENT (fragP->fr_symbol) == absolute_section
	    && !S_IS_WEAK (fragP->fr_symbol)
	    && issword (S_GET_VALUE (fragP->fr_symbol) + fragP->fr_offset)
	    && (fragP->fr_opcode[1] & 0x3f) == 0x3a)
	  {
	    if (fragP->tc_frag_data.absolute.from_movea)
	      {
		/* Only a fixed zero may lose its immediate.  An expression
		   involving a distance can still change during relaxation.  */
		if (!amiga_native_phx && symbol_constant_p (fragP->fr_symbol)
		    && S_GET_VALUE (fragP->fr_symbol) + fragP->fr_offset == 0)
		  {
		    unsigned reg = (fragP->fr_opcode[0] >> 1) & 7;
		    fragP->fr_opcode[0] = 0x91 | (reg << 1);
		    fragP->fr_opcode[1] = 0xc8 | reg;
		    frag_wane (fragP);
		    return 0;
		  }
		/* A forward absolute equate uses MOVEA.W #imm,An.  */
		fragP->fr_opcode[0] = 0x30 | (fragP->fr_opcode[0] & 0x0e);
		fragP->fr_opcode[1] = 0x7c;
	      }
	    else
	      fragP->fr_opcode[1] &= ~2;
	    fix_new (fragP, fragP->fr_fix, 2, fragP->fr_symbol,
		     fragP->fr_offset, 0, BFD_RELOC_16, 0);
	    fragP->fr_fix += 2;
	    frag_wane (fragP);
	    return 2;
	  }
	if (amiga_mot && fragP->tc_frag_data.absolute.near_reg
	    && !strcmp (segment_name (S_GET_SEGMENT (fragP->fr_symbol)),
			"__MERGED"))
	  {
	    fragP->fr_subtype = TAB (ABSTOSD, SHORT);
	    break;
	  }
#endif
	if (
#ifdef TE_AMIGA
	    (amiga_org_stream && fragP->tc_frag_data.origin
	     && fragP->fr_symbol == &abs_symbol) ||
	    (amiga_org && (fragP->fr_symbol == &abs_symbol
			   || ((S_GET_SEGMENT (fragP->fr_symbol) == expr_section
				|| S_GET_SEGMENT (fragP->fr_symbol) == absolute_section)
			       && symbol_get_value_expression (fragP->fr_symbol)->X_op == O_subtract))) ||
#endif
	    (S_GET_SEGMENT (fragP->fr_symbol) == segment
#ifdef TE_AMIGA
	     && !fragP->tc_frag_data.absolute.no_pc
#endif
	     && relaxable_symbol (fragP->fr_symbol)))
	  {
#ifdef TE_AMIGA
	    /* Absolute local JMP/JSR can use BRA/BSR.  Explicit PC
	       addressing has its own fragment type and stays intact.  */
	    if (fragP->tc_frag_data.absolute.relax_branches
		&& (unsigned char) fragP->fr_opcode[0] == 0x4e
		&& ((unsigned char) fragP->fr_opcode[1] == 0xba
		    || (unsigned char) fragP->fr_opcode[1] == 0xfa))
	      {
		fragP->tc_frag_data.absolute.from_jump = true;
		fragP->fr_opcode[0] = ((unsigned char) fragP->fr_opcode[1] == 0xba
				       ? 0x61 : 0x60);
		fragP->fr_opcode[1] = 0;
		/* On a 68000, retain the absolute jump fallback when
		   a word displacement cannot reach the destination.  */
		fragP->fr_subtype = (HAVE_LONG_BRANCH (current_architecture)
				     && !amiga_opt_speed)
		  ? TAB (BRANCHBWL, BYTE) : TAB (BRABSJUNC, BYTE);
		break;
	      }
#endif
	    fragP->fr_subtype = TAB (ABSTOPCREL, SHORT);
	  }
#ifdef TE_AMIGA
	else if (amiga_small_code && !S_IS_DEFINED (fragP->fr_symbol)
		 && (unsigned char) fragP->fr_opcode[0] == 0x4e
		 && ((unsigned char) fragP->fr_opcode[1] == 0xba
		     || (unsigned char) fragP->fr_opcode[1] == 0xfa))
	  {
	    /* Leave external call reachability to the linker.  A known
	       target in a separate hunk keeps its absolute relocation.  */
	    fragP->fr_subtype = TAB (ABSTOPCREL, SHORT);
	    md_convert_frag_1 (fragP);
	    frag_wane (fragP);
	    return 2;
	  }
#endif
	else
	  {
	    fragP->fr_subtype = TAB (ABSTOPCREL, LONG);
	  }
	break;
      }

    default:
      break;
    }

  /* Now that SZ_UNDEF are taken care of, check others.  */
  switch (fragP->fr_subtype)
    {
    case TAB (BRANCHBWL, BYTE):
    case TAB (BRABSJUNC, BYTE):
    case TAB (BRABSJCOND, BYTE):
    case TAB (BRANCHBW, BYTE):
      /* We can't do a short jump to the next instruction, so in that
	 case we force word mode.  If the symbol is at the start of a
	 frag, and it is the next frag with any data in it (usually
	 this is just the next frag, but assembler listings may
	 introduce empty frags), we must use word mode.  */
      if (fragP->fr_symbol)
	{
	  fragS *sym_frag;

#ifdef TE_AMIGA
	  /* The next label is not a fall-through destination when the
	     operand includes an offset.  Let relaxation measure it.  */
	  if (amiga_mot && fragP->fr_offset)
	    break;
#endif
	  sym_frag = symbol_get_frag (fragP->fr_symbol);
	  if (S_GET_VALUE (fragP->fr_symbol) == sym_frag->fr_address)
	    {
	      fragS *l;

	      for (l = fragP->fr_next; l && l != sym_frag; l = l->fr_next)
#ifdef TE_AMIGA
		if (amiga_mot && l->fr_fix == 2
		    && M68K_CAN_REMOVE_BRANCH (fragP)
		    && amiga_removable_branch (l, fragP->fr_symbol))
		  /* This branch to the same label will be removed too.  */
		  continue;
		else
#endif
		if (l->fr_fix != 0)
		  break;
#ifdef TE_AMIGA
		else if (amiga_mot
			 && ((l->fr_type == rs_fill && l->fr_var && l->fr_offset)
			     || l->fr_type == rs_org))
		  /* DS and RORG can reserve bytes without a fixed prefix.  */
		  break;
	      if (M68K_CAN_REMOVE_BRANCH (fragP) && l == sym_frag
		  && !fragP->fr_offset)
		{
		  /* A branch directly to the next label has no effect.
		     Across an alignment fragment, leave the branch short
		     and let the final displacement decide.  */
		  /* Empty listing fragments add no bytes.  */
		  for (l = fragP->fr_next; l != sym_frag; l = l->fr_next)
		    if (amiga_removable_branch (l, fragP->fr_symbol))
		      continue;
		    else if (amiga_org && (l->fr_type == rs_align || l->fr_type == rs_align_code)
			&& l->fr_offset == 1 && !((fragP->fr_address + fragP->fr_fix) & 1))
		      continue;
		    else if (l->fr_type != rs_fill || (l->fr_var && l->fr_offset))
		      break;
		  if (l == sym_frag && fragP->fr_fix >= 2
		      && fragP->fr_opcode == fragP->fr_literal + fragP->fr_fix - 2)
		    {
		      fragP->fr_fix -= 2;
		      frag_wane (fragP);
		      return -2;
		    }
		  break;
		}
#endif
	      if (l == sym_frag)
		fragP->fr_subtype = TAB (TABTYPE (fragP->fr_subtype), SHORT);
	    }
	}
      break;
    default:
      break;
    }
  return md_relax_table[fragP->fr_subtype].rlx_length;
}

#ifndef WORKING_DOT_WORD
int md_short_jump_size = 4;
int md_long_jump_size = 6;

void
md_create_short_jump (char *ptr, addressT from_addr, addressT to_addr,
		      fragS *frag ATTRIBUTE_UNUSED,
		      symbolS *to_symbol ATTRIBUTE_UNUSED)
{
  valueT offset;

  offset = to_addr - (from_addr + 2);

  md_number_to_chars (ptr, (valueT) 0x6000, 2);
  md_number_to_chars (ptr + 2, (valueT) offset, 2);
}

void
md_create_long_jump (char *ptr, addressT from_addr, addressT to_addr,
		     fragS *frag, symbolS *to_symbol)
{
  valueT offset;

  if (!HAVE_LONG_BRANCH (current_architecture))
    {
      if (flag_keep_pcrel)
    	as_fatal (_("Tried to convert PC relative branch to absolute jump"));
      offset = to_addr - S_GET_VALUE (to_symbol);
      md_number_to_chars (ptr, (valueT) 0x4EF9, 2);
      md_number_to_chars (ptr + 2, (valueT) offset, 4);
      fix_new (frag, (ptr + 2) - frag->fr_literal, 4, to_symbol, (offsetT) 0,
	       0, NO_RELOC, 0);
    }
  else
    {
      offset = to_addr - (from_addr + 2);
      md_number_to_chars (ptr, (valueT) 0x60ff, 2);
      md_number_to_chars (ptr + 2, (valueT) offset, 4);
    }
}

#endif

/* Different values of OK tell what it's OK to return.  Things that
   aren't OK are an error (what a shock, no?)

   0:  Everything is OK
   10:  Absolute 1:8	   only
   20:  Absolute 0:7	   only
   30:  absolute 0:15	   only
   40:  Absolute 0:31	   only
   50:  absolute 0:127	   only
   55:  absolute -64:63    only
   60:  absolute -128:127  only
   65:  absolute 0:511     only
   70:  absolute 0:4095	   only
   80:  absolute -1, 1:7   only
   90:  No bignums.          */

static int
get_num (struct m68k_exp *exp, int ok)
{
  if (exp->exp.X_op == O_absent)
    {
      /* Do the same thing the VAX asm does.  */
      op (exp) = O_constant;
      adds (exp) = 0;
      subs (exp) = 0;
      offs (exp) = 0;
      if (ok == 10)
	{
	  as_warn (_("expression out of range: defaulting to 1"));
	  offs (exp) = 1;
	}
    }
  else if (exp->exp.X_op == O_constant)
    {
      switch (ok)
	{
	case 10:
	  if ((valueT) TRUNC (offs (exp)) - 1 > 7)
	    {
	      as_warn (_("expression out of range: defaulting to 1"));
	      offs (exp) = 1;
	    }
	  break;
	case 20:
	  if ((valueT) TRUNC (offs (exp)) > 7)
	    goto outrange;
	  break;
	case 30:
	  if ((valueT) TRUNC (offs (exp)) > 15)
	    goto outrange;
	  break;
	case 40:
	  if ((valueT) TRUNC (offs (exp)) > 32)
	    goto outrange;
	  break;
	case 50:
	  if ((valueT) TRUNC (offs (exp)) > 127)
	    goto outrange;
	  break;
	case 55:
	  if ((valueT) SEXT (offs (exp)) + 64 > 127)
	    goto outrange;
	  break;
	case 60:
	  if ((valueT) SEXT (offs (exp)) + 128 > 255)
	    goto outrange;
	  break;
	case 65:
	  if ((valueT) TRUNC (offs (exp)) > 511)
	    goto outrange;
	  break;
	case 70:
	  if ((valueT) TRUNC (offs (exp)) > 4095)
	    {
	    outrange:
	      as_warn (_("expression out of range: defaulting to 0"));
	      offs (exp) = 0;
	    }
	  break;
	case 80:
	  if ((valueT) TRUNC (offs (exp)) != 0xffffffff
              && (valueT) TRUNC (offs (exp)) - 1 > 6)
	    {
	      as_warn (_("expression out of range: defaulting to 1"));
	      offs (exp) = 1;
	    }
	  break;
	default:
	  break;
	}
    }
  else if (exp->exp.X_op == O_big)
    {
      if (offs (exp) <= 0	/* flonum.  */
	  && (ok == 90		/* no bignums */
	      || (ok > 10	/* Small-int ranges including 0 ok.  */
		  /* If we have a flonum zero, a zero integer should
		     do as well (e.g., in moveq).  */
		  && generic_floating_point_number.exponent == 0
		  && generic_floating_point_number.low[0] == 0)))
	{
	  /* HACK! Turn it into a long.  */
	  LITTLENUM_TYPE words[6];

	  gen_to_words (words, 2, 8L);	/* These numbers are magic!  */
	  op (exp) = O_constant;
	  adds (exp) = 0;
	  subs (exp) = 0;
	  offs (exp) = words[1] | (words[0] << 16);
	}
      else if (ok != 0)
	{
	  op (exp) = O_constant;
	  adds (exp) = 0;
	  subs (exp) = 0;
	  offs (exp) = (ok == 10) ? 1 : 0;
	  as_warn (_("Can't deal with expression; defaulting to %ld"),
		   (long) offs (exp));
	}
    }
  else
    {
      if (ok >= 10 && ok <= 80)
	{
	  op (exp) = O_constant;
	  adds (exp) = 0;
	  subs (exp) = 0;
	  offs (exp) = (ok == 10) ? 1 : 0;
	  as_warn (_("Can't deal with expression; defaulting to %ld"),
		   (long) offs (exp));
	}
    }

  if (exp->size != SIZE_UNSPEC)
    {
      switch (exp->size)
	{
	case SIZE_UNSPEC:
	case SIZE_LONG:
	  break;
	case SIZE_BYTE:
	  if (!isbyte (offs (exp)))
	    as_warn (_("expression doesn't fit in BYTE"));
	  break;
	case SIZE_WORD:
	  if (!isword (offs (exp)))
	    as_warn (_("expression doesn't fit in WORD"));
	  break;
	}
    }

  return offs (exp);
}

/* These are the back-ends for the various machine dependent pseudo-ops.  */

static void
s_data1 (int ignore ATTRIBUTE_UNUSED)
{
  subseg_set (data_section, 1);
  demand_empty_rest_of_line ();
}

static void
s_data2 (int ignore ATTRIBUTE_UNUSED)
{
  subseg_set (data_section, 2);
  demand_empty_rest_of_line ();
}

static void
s_bss (int ignore ATTRIBUTE_UNUSED)
{
#if defined (TE_AMIGA) && defined (OBJ_AMIGAHUNK)
  if (amiga_mot)
    {
      obj_amiga_short_section (2);
      return;
    }
#endif
  /* We don't support putting frags in the BSS segment, we fake it
     by marking in_bss, then looking at s_skip for clues.  */

  subseg_set (bss_section, 0);
  demand_empty_rest_of_line ();
}

static void
s_even (int ignore ATTRIBUTE_UNUSED)
{
  int temp;
  long temp_fill;

  temp = 1;			/* JF should be 2? */
  temp_fill = get_absolute_expression ();
  if (!need_pass_2)		/* Never make frag if expect extra pass.  */
    frag_align (temp, (int) temp_fill, 0);
#ifdef TE_AMIGA
  /* Like CNOP, a same-line label denotes the aligned location.  */
  if (amiga_mot && line_label && !amiga_native_phx && !need_pass_2)
    {
      symbol_set_frag (line_label, frag_now);
      S_SET_VALUE (line_label, frag_now_fix ());
    }
#endif
  demand_empty_rest_of_line ();
  record_alignment (now_seg, temp);
}

static void
s_proc (int ignore ATTRIBUTE_UNUSED)
{
  demand_empty_rest_of_line ();
}

/* Pseudo-ops handled for MRI compatibility.  */

/* This function returns non-zero if the argument is a conditional
   pseudo-op.  This is called when checking whether a pending
   alignment is needed.  */

int
m68k_conditional_pseudoop (const pseudo_typeS *pop)
{
  return (pop->poc_handler == s_mri_if
	  || pop->poc_handler == s_mri_else);
}

/* Handle an MRI style chip specification.  */

static void
mri_chip (void)
{
  char *s;
  char c;
  int i;

  s = input_line_pointer;
  /* We can't use get_symbol_name since the processor names are not proper
     symbols.  */
  while (is_part_of_name (c = *input_line_pointer++))
    ;
  *--input_line_pointer = 0;
#ifdef TE_AMIGA
  /* OPT P=68030,P=68882 lists the coprocessor separately.  */
  if (amiga_mot && (!strcmp (s, "68881") || !strcmp (s, "68882")
		    || !strcmp (s, "68851")))
    {
      current_architecture |= !strcmp (s, "68851") ? m68851 : m68881;
      *input_line_pointer = c;
      return;
    }
#endif
  for (i = 0; m68k_cpus[i].name; i++)
    if (strcasecmp (s, m68k_cpus[i].name) == 0)
      break;
  if (!m68k_cpus[i].name)
    {
      as_bad (_("%s: unrecognized processor name"), s);
      *input_line_pointer = c;
      ignore_rest_of_line ();
      return;
    }
  *input_line_pointer = c;

  /* The first instruction would add the architecture of the options to
     the one set here.  */
  m68k_finish_arch ();

  if (*input_line_pointer == '/')
    current_architecture = 0;
  else
    current_architecture &= m68881 | m68851;
  current_architecture |= m68k_cpus[i].arch & ~(m68881 | m68851);
  control_regs = m68k_cpus[i].control_regs;

  while (*input_line_pointer == '/')
    {
      ++input_line_pointer;
      s = input_line_pointer;
      /* We can't use get_symbol_name since the processor names are not
	 proper symbols.  */
      while (is_part_of_name (c = *input_line_pointer++))
	;
      *--input_line_pointer = 0;
      if (strcmp (s, "68881") == 0)
	current_architecture |= m68881;
      else if (strcmp (s, "68851") == 0)
	current_architecture |= m68851;
      *input_line_pointer = c;
    }
}

/* The MRI CHIP pseudo-op.  */

static void
s_chip (int ignore ATTRIBUTE_UNUSED)
{
  char *stop = NULL;
  char stopc;

  if (flag_mri)
    stop = mri_comment_field (&stopc);
  mri_chip ();
  if (flag_mri)
    mri_comment_end (stop, stopc);
  demand_empty_rest_of_line ();
}

/* The MRI FOPT pseudo-op.  */

static void
s_fopt (int ignore ATTRIBUTE_UNUSED)
{
  SKIP_WHITESPACE ();

  if (strncasecmp (input_line_pointer, "ID=", 3) == 0)
    {
      int temp;

      input_line_pointer += 3;
      temp = get_absolute_expression ();
      if (temp < 0 || temp > 7)
	as_bad (_("bad coprocessor id"));
      else
	m68k_float_copnum = COP0 + temp;
    }
  else
    {
      as_bad (_("unrecognized fopt option"));
      ignore_rest_of_line ();
      return;
    }

  demand_empty_rest_of_line ();
}

#ifdef TE_AMIGA
/* Preserve a snapshot of each field's offset, independent of subsequent
   RSRESET directives and changes to the public __RS symbol.  */
static void
amiga_set_offset (symbolS *sym, symbolS *pending, valueT offset)
{
  if (!sym)
    return;
  symbol_set_frag (sym, &zero_address_frag);
  if (pending)
    {
      expressionS exp = { .X_op = O_symbol, .X_add_symbol = pending,
			  .X_add_number = offset };
      S_SET_SEGMENT (sym, expr_section);
      symbol_set_value_expression (sym, &exp);
    }
  else
    {
      S_SET_SEGMENT (sym, absolute_section);
      S_SET_VALUE (sym, offset);
    }
}

static valueT amiga_counters[2];
static symbolS *amiga_rs_pending;

/* PENDING plus OFFSET, rounded up to an even value.  */
static symbolS *
amiga_even_offset (symbolS *pending, valueT offset)
{
  expressionS sum = { .X_op = O_symbol, .X_add_symbol = pending,
		      .X_add_number = offset + 1 };
  expressionS align = { .X_op = O_bit_and,
			.X_add_symbol = make_expr_symbol (&sum),
			.X_op_symbol = expr_build_uconstant (-2) };
  return make_expr_symbol (&align);
}

/* RS and FO move a structure counter without emitting any bytes.  */
static void
amiga_offset (int width, bool frame)
{
  if (!frame && width <= 0)
    amiga_rs_pending = NULL;
  symbolS *pending = frame ? NULL : amiga_rs_pending;
  valueT offset = amiga_counters[frame];
  symbolS *counter = frame ? amiga_fo_symbol : amiga_rs_symbol;
  char stopc, *stop = NULL;
  if (width)
    stop = mri_comment_field (&stopc);

  if (width == 0)
    offset = 0;
  else if (width < 0)
    {
      /* In a fixed image a structure can overlay a label.  */
      expressionS start;
      expression_and_evaluate (&start);
      offset = start.X_add_number;
      if (!frame && amiga_org && start.X_op != O_constant
	  && start.X_op != O_absent && start.X_op != O_illegal
	  && start.X_op != O_big)
	{
	  pending = make_expr_symbol (&start);
	  offset = 0;
	}
      else if (start.X_op != O_constant)
	{
	  if (start.X_op != O_absent)
	    as_bad (_("bad or irreducible absolute expression"));
	  offset = 0;
	}
    }
  else
    {
      /* FO pre-decrements the frame offset, RS post-increments.  */
      valueT size = 0;
      symbolS *term = NULL;
      expressionS count;
      expression_and_evaluate (&count);
      if (count.X_op == O_constant)
	size = (valueT) count.X_add_number * width;
      else if (!frame && (count.X_op == O_symbol || count.X_op == O_multiply
			  || count.X_op == O_add || count.X_op == O_subtract))
	{
	  struct amiga_count *check = XNEW (struct amiga_count);
	  check->exp = count;
	  check->file = as_where (&check->line);
	  check->next = amiga_counts;
	  amiga_counts = check;
	  term = make_expr_symbol (&count);
	  if (width > 1)
	    {
	      expressionS mul = { .X_op = O_multiply, .X_add_symbol = term,
				  .X_op_symbol = expr_build_uconstant (width) };
	      term = make_expr_symbol (&mul);
	    }
	}
      else if (count.X_op != O_absent)
	as_bad (_("bad or irreducible absolute expression"));
      if (amiga_auto_align && width > 1)
	{
	  /* FO steps to the preceding even boundary before allocating.  */
	  if (frame)
	    offset -= 2 - (offset & 1);
	  else if (pending)
	    {
	      pending = amiga_even_offset (pending, offset);
	      offset = 0;
	    }
	  else
	    offset += offset & 1;
	}
      if (frame)
	offset -= size;
      amiga_set_offset (line_label, pending, offset);
      if (term && pending)
	{
	  expressionS sum = { .X_op = O_add, .X_add_symbol = pending,
			      .X_op_symbol = term };
	  pending = make_expr_symbol (&sum);
	}
      else if (term)
	pending = term;
      if (!frame)
	offset += size;
    }
  amiga_counters[frame] = offset;
  amiga_set_offset (counter, pending, offset);
  if (!frame)
    {
      amiga_rs_pending = pending;
      amiga_set_offset (amiga_so_symbol, pending, offset);
    }
  if (width)
    {
      demand_empty_rest_of_line ();
      mri_comment_end (stop, stopc);
    }
  else
    ignore_rest_of_line ();
}

static void
amiga_rseven (int unused ATTRIBUTE_UNUSED)
{
  demand_empty_rest_of_line ();
  if (amiga_rs_pending)
    {
      amiga_rs_pending = amiga_even_offset (amiga_rs_pending, amiga_counters[0]);
      amiga_counters[0] = 0;
    }
  else
    amiga_counters[0] += amiga_counters[0] & 1;
  amiga_set_offset (amiga_rs_symbol, amiga_rs_pending, amiga_counters[0]);
  amiga_set_offset (amiga_so_symbol, amiga_rs_pending, amiga_counters[0]);
}

/* DR references are relative to the start of each field in the list.  */
static void
amiga_dr (int width)
{
  char stopc, *stop = mri_comment_field (&stopc);
  for (;;)
    {
      expressionS value;
      expression (&value);
      if (value.X_op == O_absent || value.X_op == O_illegal)
	{
	  as_bad (_("missing DR target"));
	  break;
	}
      if (value.X_op != O_symbol)
	{
	  value.X_add_symbol = make_expr_symbol (&value);
	  value.X_add_number = 0;
	}
      value.X_op = O_subtract;
      value.X_op_symbol = symbol_temp_new_now ();
      emit_expr (&value, width);
      if (*input_line_pointer != ',')
	break;
      ++input_line_pointer;
    }
  demand_empty_rest_of_line ();
  mri_comment_end (stop, stopc);
}

/* NOP has no operands.  The remainder is a Motorola comment, not a
   GNU repeat count.  */
static void
amiga_nop (int unused ATTRIBUTE_UNUSED)
{
  char insn[] = "nop";
  md_assemble (insn);
  ignore_rest_of_line ();
}

/* ILBM stores word-padded rows in bitplane order.  ByteRun1 restarts
   for each plane of each scan line.  Never read past the BODY chunk.  */
static bool
amiga_iff_row (FILE *fp, size_t *left, unsigned width, bool compressed)
{
  unsigned char row[8192];
  unsigned used = 0;
  while (used < width)
    {
      unsigned n = width;
      bool repeat = false;
      if (compressed)
	{
	  if (!*left)
	    return false;
	  int code = getc (fp);
	  --*left;
	  if (code == EOF)
	    return false;
	  if (code == 128)
	    continue;
	  repeat = code > 128;
	  n = repeat ? 257 - code : code + 1;
	}
      unsigned bytes = repeat ? 1 : n;
      if (n > width - used || bytes > *left
	  || fread (row + used, 1, bytes, fp) != bytes)
	return false;
      *left -= bytes;
      if (repeat)
	memset (row + used, row[used], n);
      used += n;
    }
  memcpy (frag_more (width), row, width);
  return true;
}

/* INCIFF emits the interleaved bitmap.  INCIFFP emits one big-endian
   RGB4 word per CMAP entry.  Other IFF forms require different layouts.  */
bool
amiga_inciff (FILE *fp, long length, bool palette)
{
  unsigned char head[12], bmhd[20];
  if (length < 12 || fread (head, 1, 12, fp) != 12
      || memcmp (head, "FORM", 4) || memcmp (head + 8, "ILBM", 4))
    return false;
  size_t left = bfd_getb32 (head + 4);
  if (left < 4 || left > (size_t) length - 8)
    return false;
  left -= 4;
  unsigned width = 0, rows = 0;
  while (left >= 8)
    {
      if (fread (head, 1, 8, fp) != 8)
	return false;
      left -= 8;
      size_t n = bfd_getb32 (head + 4);
      if (n > left || (n & 1) > left - n)
	return false;
      size_t padded = n + (n & 1);
      left -= padded;
      if (!memcmp (head, "BMHD", 4))
	{
	  if (n != sizeof (bmhd) || fread (bmhd, 1, n, fp) != n)
	    return false;
	  unsigned planes = bmhd[8];
	  if (!planes || planes > 8 || (bmhd[9] != 0 && bmhd[9] != 2)
	      || bmhd[10] > 1)
	    return false;
	  width = ((bfd_getb16 (bmhd) + 15) / 16) * 2;
	  rows = bfd_getb16 (bmhd + 2) * planes;
	  if (!width || !rows || rows > INT_MAX / width)
	    return false;
	  continue;
	}
      if (palette && !memcmp (head, "CMAP", 4))
	{
	  if (!n || n % 3 || n > 3 * 256)
	    return false;
	  for (size_t i = 0; i < n; i += 3)
	    {
	      unsigned char rgb[3];
	      if (fread (rgb, 1, 3, fp) != 3)
		return false;
	      char *out = frag_more (2);
	      out[0] = rgb[0] >> 4;
	      out[1] = (rgb[1] & 0xf0) | (rgb[2] >> 4);
	    }
	  return true;
	}
      if (!palette && !memcmp (head, "BODY", 4))
	{
	  if (!width)
	    return false;
	  for (unsigned i = 0; i < rows; ++i)
	    if (!amiga_iff_row (fp, &n, width, bmhd[10]))
	      return false;
	  return n == 0;
	}
      if (fseek (fp, padded, SEEK_CUR) != 0)
	return false;
    }
  return false;
}

/* Asm-One also accepts a backtick-delimited message.  */
static void
amiga_printt (int unused ATTRIBUTE_UNUSED)
{
  SKIP_WHITESPACE ();
  if (is_it_end_of_statement ())
    {
      puts ("");
      demand_empty_rest_of_line ();
      return;
    }
  if (ISDIGIT (*input_line_pointer))
    {
      offsetT ch = get_absolute_expression ();
      if (ch < 0 || ch > 255)
	as_bad (_("PRINTT character out of range"));
      else
	putchar (ch);
      demand_empty_rest_of_line ();
      return;
    }
  if (*input_line_pointer != '`')
    {
      s_print (0);
      return;
    }
  char *start = ++input_line_pointer;
  while (*input_line_pointer != '`' && *input_line_pointer
	 && *input_line_pointer != '\n')
    ++input_line_pointer;
  if (*input_line_pointer != '`')
    as_bad (_("unterminated PRINTT message"));
  else
    {
      *input_line_pointer++ = 0;
      puts (start);
    }
  ignore_rest_of_line ();
}

/* The MRI loop resumes at input_line_pointer without treating the
   remaining opcode as a new line or a label.  Leave it to that loop
   so instructions, pseudo-ops and macro invocations work normally.  */
static void
amiga_iif (int unused ATTRIBUTE_UNUSED)
{
  expressionS condition;
  expression_and_evaluate (&condition);
  if (condition.X_op != O_constant)
    as_bad (_("IIF requires an absolute condition"));
  else if (!is_end_of_stmt (*input_line_pointer)
	   && !is_whitespace (*input_line_pointer)
	   && !is_whitespace (input_line_pointer[-1]))
    as_bad (_("expected whitespace after IIF condition"));
  else if (condition.X_add_number)
    return;
  ignore_rest_of_line ();
}

/* Editor metadata carries no bytes in standalone assembler output.  */
static void
amiga_editor_address (int jump)
{
  as_warn (_("ignoring editor directive %s"), jump ? "JUMPPTR" : "LOAD");
  ignore_rest_of_line ();
}

/* Asm-One AUTO WB is an editor command.  Never execute host commands
   or create extra files as a side effect of assembly.  */
static void
amiga_auto (int unused ATTRIBUTE_UNUSED)
{
  if (!strncasecmp (input_line_pointer, "j\\wb\\", 5))
    as_warn (_("ignoring Asm-One AUTO J/WB request"));
  else if (!strncasecmp (input_line_pointer, "wb", 2) && input_line_pointer[2] == '\\')
    as_warn (_("ignoring Asm-One AUTO WB request"));
  else
    as_warn (_("ignoring Asm-One AUTO command"));
  ignore_rest_of_line ();
}

static void
amiga_rem (int unused ATTRIBUTE_UNUSED)
{
  while (!is_end_of_stmt (*input_line_pointer))
    ++input_line_pointer;
  do_repeat (0, "REM", "EREM", NULL);
}

static void
amiga_rs (int width)
{
  amiga_offset (width, false);
}

static void
amiga_fo (int width)
{
  amiga_offset (width, true);
}

/* CARGS describes stack arguments after the return address.  Even a
   byte argument occupies a word, independent of the RS counter.  */
static void
amiga_cargs (int unused ATTRIBUTE_UNUSED)
{
  char stopc, *stop = mri_comment_field (&stopc);
  valueT offset = 4;
  if (*input_line_pointer == '#')
    {
      ++input_line_pointer;
      offset = get_absolute_expression ();
      if (*input_line_pointer != ',')
	goto bad;
      ++input_line_pointer;
    }
  for (;;)
    {
      char *name;
      SKIP_WHITESPACE ();
      if (!is_name_beginner (*input_line_pointer))
	goto bad;
      char delim = get_symbol_name (&name);
      char *dot = strrchr (name, '.');
      int width = 2;
      if (dot && dot != name)
	{
	  if (!dot[1] || dot[2] || !strchr ("bBwWlL", dot[1]))
	    {
	      restore_line_pointer (delim);
	      goto bad;
	    }
	  if (TOLOWER (dot[1]) == 'l')
	    width = 4;
	  *dot = 0;
	}
      symbolS *sym = symbol_find_or_make (amiga_scope_label (name, 0));
      if (S_IS_DEFINED (sym))
	as_bad (_("symbol `%s' is already defined"), name);
      else
	{
	  S_SET_SEGMENT (sym, absolute_section);
	  S_SET_VALUE (sym, offset);
	  symbol_set_frag (sym, &zero_address_frag);
	}
      if (dot && dot != name)
	*dot = '.';
      restore_line_pointer (delim);
      offset += width;
      if (delim != ',')
	break;
      ++input_line_pointer;
    }
  demand_empty_rest_of_line ();
  mri_comment_end (stop, stopc);
  return;

 bad:
  as_bad (_("expected CARGS [#offset,]name[.b|.w|.l],..."));
  mri_comment_end (stop, stopc);
}

/* Restore the actual hunk, including duplicate names and memory flags.  */
static void
amiga_section_stack (int push)
{
  struct saved_section
  {
    struct saved_section *next;
    segT segment;
    subsegT subsegment;
  };
  static struct saved_section *top;
  struct saved_section *entry;

  demand_empty_rest_of_line ();
  if (push)
    {
      entry = XNEW (struct saved_section);
      entry->segment = now_seg;
      entry->subsegment = now_subseg;
      entry->next = top;
      top = entry;
    }
  else if (top)
    {
      entry = top;
      top = entry->next;
      subseg_set (entry->segment, entry->subsegment);
      free (entry);
    }
  else
    as_bad (_("POPSECTION without PUSHSECTION"));
}

static void
amiga_basereg (int enable)
{
  char stopc, *stop = mri_comment_field (&stopc);
  expressionS base = { 0 };
  if (enable)
    {
      expression (&base);
      if (*input_line_pointer != ',' || base.X_op != O_symbol)
	{
	  as_bad (_("expected BASEREG label,An"));
	  mri_comment_end (stop, stopc);
	  return;
	}
      ++input_line_pointer;
    }
  SKIP_WHITESPACE ();
  if (TOLOWER (*input_line_pointer) == 'a'
      && input_line_pointer[1] >= '0' && input_line_pointer[1] <= '7'
      && !input_line_pointer[2])
    amiga_bases[input_line_pointer[1] - '0'] = base;
  else
    as_bad (_("expected address register"));
  mri_comment_end (stop, stopc);
}

static void
amiga_near (int enable)
{
  if (!enable)
    amiga_near_reg = 0;
  else if (is_end_of_stmt (*input_line_pointer))
    amiga_near_reg = ADDR4;
  else if (TOLOWER (input_line_pointer[0]) == 'a'
	   && input_line_pointer[1] >= '0' && input_line_pointer[1] <= '7')
    {
      amiga_near_reg = ADDR0 + input_line_pointer[1] - '0';
      input_line_pointer += 2;
      /* For Hunk output the linker assigns the base.  The PhxAss
	 -2 qualifier does not alter DREL16 addends.  */
      if (*input_line_pointer == ',')
	{
	  ++input_line_pointer;
	  if (get_absolute_expression () != -2)
	    as_bad (_("unsupported NEAR qualifier"));
	}
    }
  else
    {
      as_bad (_("expected address register after NEAR"));
      ignore_rest_of_line ();
      return;
    }
  demand_empty_rest_of_line ();
}

static void
amiga_cnop (int unused ATTRIBUTE_UNUSED)
{
  char stopc, *stop = mri_comment_field (&stopc);
  offsetT offset = get_absolute_expression ();
  offsetT boundary;
  unsigned int power = 0;
  char nop[] = { 0x4e, 0x71 };

  if (*input_line_pointer != ',')
    {
      as_bad (_("expected CNOP offset,boundary"));
      ignore_rest_of_line ();
      mri_comment_end (stop, stopc);
      return;
    }
  ++input_line_pointer;
  boundary = get_absolute_expression ();
  demand_empty_rest_of_line ();
  mri_comment_end (stop, stopc);
  /* CNOP n,0 only adds zeros.  */
  if (boundary == 0 && offset >= 0 && offset <= INT_MAX)
    {
      if (offset)
	*frag_var (rs_fill, 1, 1, 0, NULL, offset, NULL) = 0;
      return;
    }
  /* The offset is additional padding, not a residue modulo boundary.
     Keep the fill count representable in a 32-bit Hunk.  */
  if (boundary < 1 || boundary > 65536 || offset < 0
      || offset > INT_MAX - boundary)
    {
      as_bad (_("invalid CNOP offset or boundary"));
      return;
    }
  if (((offset & 1) && !amiga_opt_speed) || (boundary & (boundary - 1)))
    {
      /* For non-binary boundaries a fixed prefix is sufficient to
	 compute the exact padding without a power-of-two alignment.  */
      offsetT prefix;
      if (now_seg == absolute_section || now_subseg != 0
	  || !frag_offset_fixed_p (frchain_now->frch_root, frag_now, &prefix))
	{
	  as_bad (_("CNOP requires a known section offset"));
	  return;
	}
      valueT pos = prefix + frag_now_fix ();
      valueT count = (boundary - pos % boundary) % boundary + offset;
      bool code = (!amiga_vasm_16 && !amiga_devpac
		   && (bfd_section_flags (now_seg) & SEC_CODE));
      if (code && count && ((amiga_opt_speed ? pos : count) & 1))
	{
	  FRAG_APPEND_1_CHAR (0);
	  --count;
	}
      if (count >= (code ? 2 : 1))
	{
	  int width = code ? 2 : 1;
	  char *fill = frag_var (rs_fill, width, width, 0, NULL,
				 count / width, NULL);
	  if (code)
	    memcpy (fill, nop, 2);
	  else
	    *fill = 0;
	}
      if (code && (count & 1))
	FRAG_APPEND_1_CHAR (0);
      return;
    }
  while (boundary > 1)
    {
      ++power;
      boundary >>= 1;
    }
  if (line_label && !amiga_native_phx)
    {
      /* A label on CNOP binds to the aligned address before the
	 explicit offset.  The implicit alignment uses zero fill.  */
      char zero = 0;
      do_align (power, &zero, 1, 0);
      symbol_set_frag (line_label, frag_now);
      S_SET_VALUE (line_label, frag_now_fix ());
    }
  else if (!amiga_vasm_16 && !amiga_devpac && (bfd_section_flags (now_seg) & SEC_CODE))
    {
      if (amiga_native_phx)
	{
	  frag_grow (2);
	  frag_now->tc_frag_data.phx_cnop = true;
	  do_align (power, NULL, 0, 0);
	}
      else
	{
	  do_align (1, NULL, 0, 0);
	  do_align (power, nop, 2, 0);
	}
    }
  else
    do_align (power, NULL, 0, 0);
  /* CNOP adds the requested offset after rounding up to the boundary.
     Keep it separate so the rounding can follow branch relaxation.  */
  if (offset)
    {
      bool code = (!amiga_vasm_16 && !amiga_devpac
		   && (bfd_section_flags (now_seg) & SEC_CODE));
      int width = code ? 2 : 1;
      if (offset >= width)
	{
	  char *fill = frag_var (rs_fill, width, width, 0, NULL, offset / width, NULL);
	  if (code)
	    memcpy (fill, nop, 2);
	  else
	    *fill = 0;
	}
      if (code && (offset & 1))
	FRAG_APPEND_1_CHAR (0);
    }
}

/* MACHINE and MC68xxx change the instruction set from this line on.
   Keep a caller-supplied __CPU untouched.  */
static void
amiga_machine (int cpu)
{
  const struct m68k_cpu *arch;

  m68k_finish_arch ();
  if (!cpu)
    {
      if (!strncasecmp (input_line_pointer, "mc", 2)
	  && ISDIGIT (input_line_pointer[2]))
	input_line_pointer += 2;
      offsetT n = get_absolute_expression ();
      if ((n >= 68000 && n <= 68080)
	  || n == 68851 || n == 68881 || n == 68882)
	cpu = n;
    }
  if (cpu == 68851 || cpu == 68881 || cpu == 68882)
    {
      current_architecture |= cpu == 68851 ? m68851 : m68881;
      demand_empty_rest_of_line ();
      return;
    }
  SKIP_WHITESPACE ();
  bool pmmu = (!strncasecmp (input_line_pointer, "pmmu", 4)
	       && !is_part_of_name (input_line_pointer[4]));
  if (pmmu)
    input_line_pointer += 4;
  demand_empty_rest_of_line ();
  for (arch = m68k_archs; arch->name; ++arch)
    if (cpu && atoi (arch->name) == cpu)
      {
	current_architecture = (arch->arch | (pmmu ? m68851 : 0)
				| (amiga_explicit_fpu ? m68881 : 0));
	control_regs = arch->control_regs;
	amiga_tune_060 = cpu == 68060;
	if (amiga_cpu_symbol)
	  S_SET_VALUE (amiga_cpu_symbol, cpu);
	return;
      }
  as_bad (_("unsupported Amiga processor"));
}

/* ECHO concatenates strings and decimal constants without separators.  */
static void
amiga_printv (int unused ATTRIBUTE_UNUSED)
{
  char stopc, *stop = mri_comment_field (&stopc);
  expressionS exp;
  expression_and_evaluate (&exp);
  if (exp.X_op == O_constant)
    {
      uint32_t value = exp.X_add_number;
      printf ("$%" PRIX32 " %" PRId32 " \"", value, (int32_t) value);
      for (int i = 24; i >= 0; i -= 8)
	{
	  unsigned char ch = value >> i;
	  putchar (ISPRINT (ch) ? ch : '.');
	}
      fputs ("\" %", stdout);
      for (int i = 31; i >= 0; --i)
	putchar ('0' + ((value >> i) & 1));
      putchar ('\n');
    }
  else
    as_warn (_("PRINTV value is not yet absolute"));
  mri_comment_end (stop, stopc);
}

/* ASSERT expression[,"message"].  */
static void
amiga_assert (int unused ATTRIBUTE_UNUSED)
{
  expressionS exp;
  int length;
  char *message = NULL;

  expression_and_evaluate (&exp);
  SKIP_WHITESPACE ();
  if (*input_line_pointer == ',')
    {
      ++input_line_pointer;
      SKIP_WHITESPACE ();
      message = demand_copy_C_string (&length);
    }
  if (exp.X_op != O_constant)
    as_warn (_("ASSERT is not yet constant and was not checked"));
  else if (!exp.X_add_number)
    as_bad (_("assertion failed: %s"), message ? message : "");
  demand_empty_rest_of_line ();
}

static void
amiga_echo (int unused ATTRIBUTE_UNUSED)
{
  while (!is_end_of_stmt (*input_line_pointer))
    {
      if (*input_line_pointer == '"')
	{
	  int length;
	  char *s = demand_copy_C_string (&length);
	  if (!s)
	    {
	      ignore_rest_of_line ();
	      return;
	    }
	  fputs (s, stdout);
	}
      else
	{
	  expressionS exp;
	  expression_and_evaluate (&exp);
	  if (exp.X_op == O_constant)
	    printf ("%" PRId64, (int64_t) exp.X_add_number);
	  else
	    fputs ("<undefined>", stdout);
	}
      SKIP_WHITESPACE ();
      if (*input_line_pointer != ',')
	break;
      ++input_line_pointer;
      SKIP_WHITESPACE ();
    }
  putchar ('\n');
  demand_empty_rest_of_line ();
}

static void
amiga_fpu (int unused ATTRIBUTE_UNUSED)
{
  /* The optional operand is the coprocessor ID.  Zero disables it.  */
  offsetT id = 1;
  char stopc, *stop = mri_comment_field (&stopc);
  if (!is_end_of_stmt (*input_line_pointer))
    id = get_absolute_expression ();
  demand_empty_rest_of_line ();
  mri_comment_end (stop, stopc);
  m68k_finish_arch ();
  if (id == 0)
    {
      amiga_explicit_fpu = false;
      current_architecture &= ~(uint64_t) m68881;
      return;
    }
  if (id != 1)
    {
      as_bad (_("unsupported coprocessor ID %ld"), (long) id);
      return;
    }
  amiga_explicit_fpu = true;
  current_architecture |= m68881;
}

void
amiga_m68k_pop_insert (void)
{
  static const pseudo_typeS extra[] =
    {
      {"echo", amiga_echo, 0},
      {"printv", amiga_printv, 0},
      {"public", s_globl, 0},
      {"export", s_globl, 0},
      {"import", s_globl, 0},
      {"ifd", s_ifdef, 0},
      {"iif", amiga_iif, 0},
      {"elif", s_elseif, (int) O_ne},
      {"assert", amiga_assert, 0},
      {"if1", s_if, -1},
      {"if2", s_if, -2},
      {"ifnd", s_ifdef, 1},
      {"align", s_align_ptwo, 0},
      {"ifmacrod", s_ifdef, 2},
      {"ifmacrond", s_ifdef, 3},
      {"machine", amiga_machine, 0},
      {"fpu", amiga_fpu, 0},
#ifdef OBJ_AMIGAHUNK
      {"text", obj_amiga_short_section, 0},
      {"code", obj_amiga_short_section, 0},
      {"data", obj_amiga_short_section, 1},
      {"cseg", obj_amiga_short_section, 0},
      {"dseg", obj_amiga_short_section, 1},
      {"code_c", obj_amiga_short_section, 3},
      {"data_c", obj_amiga_short_section, 4},
      {"bss_c", obj_amiga_short_section, 5},
      {"code_f", obj_amiga_short_section, 6},
      {"data_f", obj_amiga_short_section, 7},
      {"bss_f", obj_amiga_short_section, 8},
      {"idnt", obj_amiga_module_name, 0},
      {"output", obj_amiga_module_name, 1},
#endif
      {"equr", s_reg, 1},
      {"equrl", s_reg, 0},
      {"freg", s_reg, 0},
      {"fequrl", s_reg, 0},
      {"xref", s_globl, 0},
      {"mc68000", amiga_machine, 68000},
      {"mc68010", amiga_machine, 68010},
      {"mc68020", amiga_machine, 68020},
      {"mc68030", amiga_machine, 68030},
      {"mc68040", amiga_machine, 68040},
      {"mc68060", amiga_machine, 68060},
      {"mc68080", amiga_machine, 68080},
      {"mc68851", amiga_machine, 68851},
      {"mc68881", amiga_machine, 68881},
      {"mc68882", amiga_machine, 68882},
      {"blk.b", s_space, 1},
      {"blk.w", s_space, 2},
      {"blk.l", s_space, 4},
      {"near", amiga_near, 1},
      {"far", amiga_near, 0},
      {"cnop", amiga_cnop, 0},
      {"rorg", amiga_rorg, 0},
      {"nop", amiga_nop, 0},
      {"incdir", amiga_incdir, 0},
      {"inciff", s_incbin, 1},
      {"inciffp", s_incbin, 2},
      {"clrfo", amiga_fo, 0},
      {"setfo", amiga_fo, -1},
      {"fo.b", amiga_fo, 1},
      {"fo.w", amiga_fo, 2},
      {"fo.l", amiga_fo, 4},
      {"asciiz", stringer, 8 + 1},
      {"basereg", amiga_basereg, 1},
      {"endb", amiga_basereg, 0},
      {"printt", amiga_printt, 0},
      {"qrept", amiga_qrept, 0},
      {"endqr", amiga_qrept, 1},
      {"auto", amiga_auto, 0},
      {"load", amiga_editor_address, 0},
      {"jumpptr", amiga_editor_address, 1},
      {"inline", amiga_inline, 0},
      {"einline", amiga_inline, 1},
      {"rem", amiga_rem, 0},
      {"db", cons, 1},
      {"dw", cons, 2},
      {"dl", cons, 4},
      {"dc.p", float_cons, 'p'},
      {"dc.q", cons, 8},
      {"dcb.p", s_float_space, 'p'},
      {"dcb.q", s_space, 8},
      {"dx.b", s_space, 1},
      {"dx.w", s_space, 2},
      {"dx.l", s_space, 4},
      {"dr", amiga_dr, 2},
      {"dr.b", amiga_dr, 1},
      {"dr.w", amiga_dr, 2},
      {"dr.l", amiga_dr, 4},
      {"cargs", amiga_cargs, 0},
      {"pushsection", amiga_section_stack, 1},
      {"popsection", amiga_section_stack, 0},
      {"clrso", amiga_rs, 0},
      {"setso", amiga_rs, -1},
      {"so", amiga_rs, 2},
      {"so.b", amiga_rs, 1},
      {"so.w", amiga_rs, 2},
      {"so.l", amiga_rs, 4},
      {"rsreset", amiga_rs, 0},
      {"rsset", amiga_rs, -1},
      {"rseven", amiga_rseven, 0},
      {"rs", amiga_rs, 2},
      {"rs.b", amiga_rs, 1},
      {"rs.w", amiga_rs, 2},
      {"rs.l", amiga_rs, 4},
      {"rs.s", amiga_rs, 4},
      {"rs.d", amiga_rs, 8},
      {"rs.x", amiga_rs, 12},
      {"rs.p", amiga_rs, 12},
      {"rs.q", amiga_rs, 8},
      {NULL, NULL, 0}
    };

  pop_insert (md_pseudo_table);
  if (amiga_mot)
    pop_insert (extra);
}
#endif

/* The structure used to handle the MRI OPT pseudo-op.  */

struct opt_action
{
  /* The name of the option.  */
  const char *name;

  /* If this is not NULL, just call this function.  The first argument
     is the ARG field of this structure, the second argument is
     whether the option was negated.  */
  void (*pfn) (int arg, int on);

  /* If this is not NULL, and the PFN field is NULL, set the variable
     this points to.  Set it to the ARG field if the option was not
     negated, and the NOTARG field otherwise.  */
  int *pvar;

  /* The value to pass to PFN or to assign to *PVAR.  */
  int arg;

  /* The value to assign to *PVAR if the option is negated.  If PFN is
     NULL, and PVAR is not NULL, and ARG and NOTARG are the same, then
     the option may not be negated.  */
  int notarg;
};

/* The table used to handle the MRI OPT pseudo-op.  */

static void skip_to_comma (int, int);
static void opt_nest (int, int);
static void opt_chip (int, int);
static void opt_list (int, int);
static void opt_list_symbols (int, int);

static const struct opt_action opt_table[] =
{
  { "abspcadd", 0, &m68k_abspcadd, 1, 0 },

  /* We do relaxing, so there is little use for these options.  */
  { "b", 0, 0, 0, 0 },
  { "brs", 0, 0, 0, 0 },
  { "brb", 0, 0, 0, 0 },
  { "brl", 0, 0, 0, 0 },
  { "brw", 0, 0, 0, 0 },

  { "c", 0, 0, 0, 0 },
  { "cex", 0, 0, 0, 0 },
  { "case", 0, &symbols_case_sensitive, 1, 0 },
  { "cl", 0, 0, 0, 0 },
  { "cre", 0, 0, 0, 0 },
  { "d", 0, &flag_keep_locals, 1, 0 },
  { "e", 0, 0, 0, 0 },
  { "f", 0, &flag_short_refs, 1, 0 },
  { "frs", 0, &flag_short_refs, 1, 0 },
  { "frl", 0, &flag_short_refs, 0, 1 },
  { "g", 0, 0, 0, 0 },
  { "i", 0, 0, 0, 0 },
  { "m", 0, 0, 0, 0 },
  { "mex", 0, 0, 0, 0 },
  { "mc", 0, 0, 0, 0 },
  { "md", 0, 0, 0, 0 },
  { "nest", opt_nest, 0, 0, 0 },
  { "next", skip_to_comma, 0, 0, 0 },
  { "o", 0, 0, 0, 0 },
  { "old", 0, 0, 0, 0 },
  { "op", skip_to_comma, 0, 0, 0 },
  { "pco", 0, 0, 0, 0 },
  { "p", opt_chip, 0, 0, 0 },
  { "pcr", 0, 0, 0, 0 },
  { "pcs", 0, 0, 0, 0 },
  { "r", 0, 0, 0, 0 },
  { "quick", 0, &m68k_quick, 1, 0 },
  { "rel32", 0, &m68k_rel32, 1, 0 },
  { "s", opt_list, 0, 0, 0 },
  { "t", opt_list_symbols, 0, 0, 0 },
  { "w", 0, &flag_no_warnings, 0, 1 },
  { "x", 0, 0, 0, 0 }
};

#define OPTCOUNT ((int) (sizeof opt_table / sizeof opt_table[0]))

/* The MRI OPT pseudo-op.  */

static void
s_opt (int ignore ATTRIBUTE_UNUSED)
{
#ifdef TE_AMIGA
  if (amiga_mot)
    SKIP_WHITESPACE ();
  if (amiga_mot && *input_line_pointer == '0')
    {
      ++input_line_pointer;
      SKIP_WHITESPACE ();
      amiga_no_opt = false;
      amiga_opt_zero = true;
      amiga_no_pc = amiga_no_abs_short = true;
      amiga_optimize = amiga_relax_branches = false;
      amiga_no_zero_disp = amiga_no_addq = amiga_no_lea_quick = true;
      m68k_quick = 0;
      demand_empty_rest_of_line ();
      return;
    }
#endif
  do
    {
      int t;
      char *s;
      char c;
      int i;
      const struct opt_action *o;

      SKIP_WHITESPACE ();

      t = 1;
      if (*input_line_pointer == '-')
	{
	  ++input_line_pointer;
	  t = 0;
	}
      else if (strncasecmp (input_line_pointer, "NO", 2) == 0)
	{
	  input_line_pointer += 2;
	  t = 0;
	}

      c = get_symbol_name (&s);

#ifdef TE_AMIGA
      if (amiga_mot && !strcasecmp (s, "l1"))
	{
	  /* Accept the PhxAss listing option for object-only builds.  */
	  restore_line_pointer (c);
	  continue;
	}
      if (amiga_mot && (c == '+' || c == '-')
	  && (!strcasecmp (s, "a") || !strcasecmp (s, "all")
	      || !strcasecmp (s, "o3") || !strcasecmp (s, "l")))
	{
	  /* vasm reads only the first letter of ALL.  A controls PC-relative
	     addressing, O3 absolute word addressing.  GAS already emits
	     linkable objects.  */
	  if (TOLOWER (*s) == 'a')
	    amiga_no_pc = c == '-';
	  else if (TOLOWER (*s) == 'o')
	    amiga_no_abs_short = c == '-';
	  else if (c == '-')
	    as_warn (_("OPT L- ignored; GAS emits linkable objects"));
	  restore_line_pointer (c);
	  ++input_line_pointer;
	  continue;
	}
      if (amiga_mot && (c == '+' || c == '-')
	  && (!strcasecmp (s, "c") || !strcasecmp (s, "d")
	      || !strcasecmp (s, "p")))
	{
	  if (TOLOWER (*s) == 'p')
	    amiga_no_reloc = c == '+';
	  else if (TOLOWER (*s) == 'c')
	    symbols_case_sensitive = c == '+';
	  else
	    flag_keep_locals = c == '+';
	  restore_line_pointer (c);
	  ++input_line_pointer;
	  continue;
	}
      if (amiga_mot && (c == '+' || c == '-') && TOLOWER (*s) == 'o'
	  && s[1] && !s[2] && strchr ("bcdfgjlmpqstxz", TOLOWER (s[1])))
	{
	  bool on = c == '+';
	  switch (TOLOWER (s[1]))
	    {
	    case 'c': amiga_opt_clr = on; break;
	    case 'm': amiga_opt_movem = on; break;
	    case 't': amiga_opt_st = on; break;
	    default:
	      as_warn (_("Amiga OPT %s%c has no effect yet"), s, c);
	    }
	  restore_line_pointer (c);
	  ++input_line_pointer;
	  continue;
	}
      if (amiga_mot && (c == '+' || c == '-')
	  && ((*s && !s[1] && strchr ("eimstuwxy", TOLOWER (*s)))
	      || !strcasecmp (s, "ow")
	      || (!strncasecmp (s, "ow", 2) && s[2] >= '1' && s[2] <= '9' && !s[3])))
	{
	  /* S only asks for a symbol table in the listing.  */
	  if (TOLOWER (*s) != 's')
	    as_warn (_("Amiga OPT %s%c has no effect yet"), s, c);
	  restore_line_pointer (c);
	  ++input_line_pointer;
	  continue;
	}
      if (amiga_mot && !strcasecmp (s, "o10") && (c == '+' || c == '-'))
	{
	  restore_line_pointer (c);
	  ++input_line_pointer;
	  amiga_no_lea = c == '-';
	  continue;
	}
      if (amiga_mot && !strcasecmp (s, "o1") && (c == '+' || c == '-'))
	{
	  restore_line_pointer (c);
	  ++input_line_pointer;
	  amiga_no_branch_opt = c == '-';
	  amiga_relax_branches = c == '+';
	  continue;
	}
      if (amiga_mot && (c == '+' || c == '-')
	  && (!strcasecmp (s, "o2") || !strcasecmp (s, "o4")
	      || !strcasecmp (s, "o5") || !strcasecmp (s, "o11")))
	{
	  int option = atoi (s + 1);
	  restore_line_pointer (c);
	  ++input_line_pointer;
	  /* vasm 1.9 lets source options override -no-opt individually.  */
	  if (amiga_optimize || (amiga_vasm_19 && amiga_no_opt))
	    {
	      switch (option)
		{
		case 2: amiga_no_zero_disp = c == '-'; break;
		case 4: amiga_no_moveq = c == '-'; break;
		case 5: amiga_no_addq = c == '-'; break;
		case 11: amiga_no_lea_quick = c == '-'; break;
		}
	      if (amiga_no_opt && (option == 4 || option == 5))
		m68k_quick = !amiga_no_moveq || !amiga_no_addq;
	    }
	  continue;
	}
      if (amiga_mot && strcasecmp (s, "o") == 0 && (c == '+' || c == '-'))
	{
	  restore_line_pointer (c);
	  ++input_line_pointer;
	  /* OPT O+ enables speed rewrites but leaves explicit branch
	     widths intact unless -opt-allbra was also requested.  */
	  amiga_opt_o = c == '+' && !amiga_native_phx && !amiga_phx_opt;
	  if (amiga_opt_o)
	    amiga_opt_speed = true;
	  amiga_relax_branches = c == '+' && (!amiga_opt_o || amiga_all_branches);
	  amiga_no_moveq = amiga_no_branch_opt = amiga_no_lea = false;
	  /* PhxAss keeps local PC-relative references under OPT O-.  */
	  if (!amiga_phx_opt && !amiga_native_phx)
	    {
	      amiga_no_abs_short = c == '-';
	      if (!amiga_devpac)
		amiga_no_pc = c == '-';
	    }
	  amiga_no_zero_disp = amiga_no_addq = amiga_no_lea_quick = c == '-';
	  if (c == '-' && !amiga_phx_opt && !amiga_native_phx)
	    {
	      /* OPT O- preserves explicitly sized branches, unlike OPT 0.  */
	      amiga_no_opt = amiga_opt_zero = true;
	      m68k_quick = 0;
	    }
	  if (amiga_opt_zero && c == '+')
	    {
	      amiga_no_opt = amiga_opt_zero = false;
	      m68k_quick = 1;
	    }
	  amiga_optimize = amiga_phx_opt || c == '+';
	  continue;
	}
#endif
      for (i = 0, o = opt_table; i < OPTCOUNT; i++, o++)
	{
	  if (strcasecmp (s, o->name) == 0)
	    {
	      if (o->pfn)
		{
		  /* Restore input_line_pointer now in case the option
		     takes arguments.  */
		  (void) restore_line_pointer (c);
		  (*o->pfn) (o->arg, t);
		}
	      else if (o->pvar != NULL)
		{
		  if (! t && o->arg == o->notarg)
		    as_bad (_("option `%s' may not be negated"), s);
		  restore_line_pointer (c);
		  *o->pvar = t ? o->arg : o->notarg;
		}
	      else
		*input_line_pointer = c;
	      break;
	    }
	}
      if (i >= OPTCOUNT)
	{
#ifdef TE_AMIGA
	  /* These control the Amiga assembler's output, not the CPU.
	     Never silently promise metadata we do not yet emit.  */
	  if (amiga_mot && ((t && !strcasecmp (s, "alink"))
			    || !strcasecmp (s, "debug") || !strcasecmp (s, "line")
			    || !strcasecmp (s, "hcln") || !strcasecmp (s, "chkbit")
			    || !strcasecmp (s, "chkimm")))
	    as_warn (_("Amiga OPT %s%s has no effect yet"), t ? "" : "NO", s);
	  else
#endif
	  as_bad (_("option `%s' not recognized"), s);
	  restore_line_pointer (c);
	}
    }
  while (*input_line_pointer++ == ',');

  /* Move back to terminating character.  */
  --input_line_pointer;
#ifdef TE_AMIGA
  if (amiga_mot && !amiga_spaces && is_whitespace (*input_line_pointer))
    {
      ignore_rest_of_line ();
      return;
    }
#endif
  demand_empty_rest_of_line ();
}

/* Skip ahead to a comma.  This is used for OPT options which we do
   not support and which take arguments.  */

static void
skip_to_comma (int arg ATTRIBUTE_UNUSED, int on ATTRIBUTE_UNUSED)
{
  while (*input_line_pointer != ','
	 && ! is_end_of_stmt (*input_line_pointer))
    ++input_line_pointer;
}

/* Handle the OPT NEST=depth option.  */

static void
opt_nest (int arg ATTRIBUTE_UNUSED, int on ATTRIBUTE_UNUSED)
{
  if (*input_line_pointer != '=')
    {
      as_bad (_("bad format of OPT NEST=depth"));
      return;
    }

  ++input_line_pointer;
  max_macro_nest = get_absolute_expression ();
}

/* Handle the OPT P=chip option.  */

static void
opt_chip (int arg ATTRIBUTE_UNUSED, int on ATTRIBUTE_UNUSED)
{
  if (*input_line_pointer != '=')
    {
      /* This is just OPT P, which we do not support.  */
      return;
    }

  ++input_line_pointer;
  mri_chip ();
}

/* Handle the OPT S option.  */

static void
opt_list (int arg ATTRIBUTE_UNUSED, int on)
{
  listing_list (on);
}

/* Handle the OPT T option.  */

static void
opt_list_symbols (int arg ATTRIBUTE_UNUSED, int on)
{
  if (on)
    listing |= LISTING_SYMBOLS;
  else
    listing &= ~LISTING_SYMBOLS;
}

#ifdef TE_AMIGA
/* EQUR can reuse a data label.  Keep the register out of the symbol
   table in that case so expressions still refer to the original label.
   Only collisions need this side list.  */
symbolS *
amiga_equr_alias (symbolS *label, bool create)
{
  struct equr_entry
  {
    symbolS *label, *alias;
    struct equr_entry *next;
  };
  static struct equr_entry *head;

  for (struct equr_entry *p = head; p; p = p->next)
    if (p->label == label)
      return p->alias;
  if (!create)
    return NULL;

  struct equr_entry *p = notes_alloc (sizeof (*p));
  p->label = label;
  p->alias = symbol_create (S_GET_NAME (label), absolute_section,
			    &zero_address_frag, 0);
  p->next = head;
  head = p;
  return p->alias;
}
#endif

/* Handle the MRI REG pseudo-op.  */

static void
s_reg (int single)
{
  char *s;
  int c;
  struct m68k_op rop;
  int mask;
  char *stop = NULL;
  char stopc;

  if (line_label == NULL)
    {
      as_bad (_("missing label"));
      ignore_rest_of_line ();
      return;
    }

  if (flag_mri)
    stop = mri_comment_field (&stopc);

  SKIP_WHITESPACE ();

#ifdef TE_AMIGA
  /* vbcc writes an empty list for a function that saves nothing.  */
  if (amiga_mot && !single && is_end_of_stmt (*input_line_pointer))
    {
      S_SET_SEGMENT (line_label, reg_section);
      S_SET_VALUE (line_label, ~0);
      symbol_set_frag (line_label, &zero_address_frag);
      if (flag_mri)
	mri_comment_end (stop, stopc);
      demand_empty_rest_of_line ();
      return;
    }
#endif

  s = input_line_pointer;
  while (ISALNUM (*input_line_pointer)
	 || (single && *input_line_pointer == '_')
#ifdef TE_AMIGA
	 || (amiga_mot && (*input_line_pointer == '$'
			  || *input_line_pointer == '.'
			  || *input_line_pointer == '_'))
#endif
#ifdef REGISTER_PREFIX
	 || *input_line_pointer == REGISTER_PREFIX
#endif
	 || *input_line_pointer == '/'
	 || *input_line_pointer == '-')
    ++input_line_pointer;
  c = *input_line_pointer;
  *input_line_pointer = '\0';

  if (m68k_ip_op (s, &rop) != 0)
    {
      if (rop.error == NULL)
	as_bad (_("bad register list"));
      else
	as_bad (_("bad register list: %s"), rop.error);
      *input_line_pointer = c;
      ignore_rest_of_line ();
      return;
    }

  *input_line_pointer = c;

  /* EQUR aliases one register, including in addressing modes.  MRI
     REG instead uses a complemented mask for MOVEM register lists.  */
  if (single)
    {
      if (rop.mode != DREG && rop.mode != AREG && rop.mode != FPREG)
	{
	  as_bad (_("expected one register for EQUR"));
	  if (flag_mri)
	    mri_comment_end (stop, stopc);
	  ignore_rest_of_line ();
	  return;
	}
      mask = 0;
    }
  else if (rop.mode == REGLST)
    mask = rop.mask;
  else if (rop.mode == DREG)
    mask = 1 << (rop.reg - DATA0);
  else if (rop.mode == AREG)
    mask = 1 << (rop.reg - ADDR0 + 8);
  else if (rop.mode == FPREG)
    mask = 1 << (rop.reg - FP0 + 16);
  else if (rop.mode == CONTROL
	   && rop.reg == FPI)
    mask = 1 << 24;
  else if (rop.mode == CONTROL
	   && rop.reg == FPS)
    mask = 1 << 25;
  else if (rop.mode == CONTROL
	   && rop.reg == FPC)
    mask = 1 << 26;
  else
    {
      as_bad (_("bad register list"));
      ignore_rest_of_line ();
      return;
    }

  S_SET_SEGMENT (line_label, reg_section);
  S_SET_VALUE (line_label, single ? (int) rop.reg : ~mask);
  symbol_set_frag (line_label, &zero_address_frag);

  if (flag_mri)
    mri_comment_end (stop, stopc);

  demand_empty_rest_of_line ();
}

/* This structure is used for the MRI SAVE and RESTORE pseudo-ops.  */

struct save_opts
{
  struct save_opts *next;
  int abspcadd;
  int symbols_case_sensitive;
#ifdef TE_AMIGA
  bool no_reloc;
#endif
  int keep_locals;
  int short_refs;
  int architecture;
  const enum m68k_register *control_regs;
  int quick;
  int rel32;
  int listing;
  int no_warnings;
  /* FIXME: We don't save OPT S.  */
};

/* This variable holds the stack of saved options.  */

static struct save_opts *save_stack;

/* The MRI SAVE pseudo-op.  */

static void
s_save (int ignore ATTRIBUTE_UNUSED)
{
  struct save_opts *s;

  s = XNEW (struct save_opts);
  s->abspcadd = m68k_abspcadd;
  s->symbols_case_sensitive = symbols_case_sensitive;
#ifdef TE_AMIGA
  s->no_reloc = amiga_no_reloc;
#endif
  s->keep_locals = flag_keep_locals;
  s->short_refs = flag_short_refs;
  s->architecture = current_architecture;
  s->control_regs = control_regs;
  s->quick = m68k_quick;
  s->rel32 = m68k_rel32;
  s->listing = listing;
  s->no_warnings = flag_no_warnings;

  s->next = save_stack;
  save_stack = s;

  demand_empty_rest_of_line ();
}

/* The MRI RESTORE pseudo-op.  */

static void
s_restore (int ignore ATTRIBUTE_UNUSED)
{
  struct save_opts *s;

  if (save_stack == NULL)
    {
      as_bad (_("restore without save"));
      ignore_rest_of_line ();
      return;
    }

  s = save_stack;
  save_stack = s->next;

  m68k_abspcadd = s->abspcadd;
  symbols_case_sensitive = s->symbols_case_sensitive;
#ifdef TE_AMIGA
  amiga_no_reloc = s->no_reloc;
#endif
  flag_keep_locals = s->keep_locals;
  flag_short_refs = s->short_refs;
  current_architecture = s->architecture;
  control_regs = s->control_regs;
  m68k_quick = s->quick;
  m68k_rel32 = s->rel32;
  listing = s->listing;
  flag_no_warnings = s->no_warnings;

  free (s);

  demand_empty_rest_of_line ();
}

/* Types of MRI structured control directives.  */

enum mri_control_type
{
  mri_for,
  mri_if,
  mri_repeat,
  mri_while
};

/* This structure is used to stack the MRI structured control
   directives.  */

struct mri_control_info
{
  /* The directive within which this one is enclosed.  */
  struct mri_control_info *outer;

  /* The type of directive.  */
  enum mri_control_type type;

  /* Whether an ELSE has been in an IF.  */
  int else_seen;

  /* The add or sub statement at the end of a FOR.  */
  char *incr;

  /* The label of the top of a FOR or REPEAT loop.  */
  char *top;

  /* The label to jump to for the next iteration, or the else
     expression of a conditional.  */
  char *next;

  /* The label to jump to to break out of the loop, or the label past
     the end of a conditional.  */
  char *bottom;
};

/* The stack of MRI structured control directives.  */

static struct mri_control_info *mri_control_stack;

/* The current MRI structured control directive index number, used to
   generate label names.  */

static int mri_control_index;

/* Assemble an instruction for an MRI structured control directive.  */

static void
mri_assemble (char *str)
{
  char *s;

  /* md_assemble expects the opcode to be in lower case.  */
  for (s = str; !is_whitespace (*s) && !is_end_of_stmt (*s); s++)
    *s = TOLOWER (*s);

  md_assemble (str);
}

/* Generate a new MRI label structured control directive label name.  */

static char *
mri_control_label (void)
{
  char *n;

  n = XNEWVEC (char, 20);
  sprintf (n, "%smc%d", FAKE_LABEL_NAME, mri_control_index);
  ++mri_control_index;
  return n;
}

/* Create a new MRI structured control directive.  */

static struct mri_control_info *
push_mri_control (enum mri_control_type type)
{
  struct mri_control_info *n;

  n = XNEW (struct mri_control_info);

  n->type = type;
  n->else_seen = 0;
  if (type == mri_if || type == mri_while)
    n->top = NULL;
  else
    n->top = mri_control_label ();
  n->next = mri_control_label ();
  n->bottom = mri_control_label ();

  n->outer = mri_control_stack;
  mri_control_stack = n;

  return n;
}

/* Pop off the stack of MRI structured control directives.  */

static void
pop_mri_control (void)
{
  struct mri_control_info *n;

  n = mri_control_stack;
  mri_control_stack = n->outer;
  free (n->top);
  free (n->next);
  free (n->bottom);
  free (n);
}

/* Recognize a condition code in an MRI structured control expression.  */

static int
parse_mri_condition (int *pcc)
{
  char c1, c2;

  know (*input_line_pointer == '<');

  ++input_line_pointer;
  c1 = *input_line_pointer++;
  c2 = *input_line_pointer++;

  if (*input_line_pointer != '>')
    {
      as_bad (_("syntax error in structured control directive"));
      return 0;
    }

  ++input_line_pointer;
  SKIP_WHITESPACE ();

  c1 = TOLOWER (c1);
  c2 = TOLOWER (c2);

  *pcc = (c1 << 8) | c2;

  return 1;
}

/* Parse a single operand in an MRI structured control expression.  */

static int
parse_mri_control_operand (int *pcc, char **leftstart, char **leftstop,
			   char **rightstart, char **rightstop)
{
  char *s;

  SKIP_WHITESPACE ();

  *pcc = -1;
  *leftstart = NULL;
  *leftstop = NULL;
  *rightstart = NULL;
  *rightstop = NULL;

  if (*input_line_pointer == '<')
    {
      /* It's just a condition code.  */
      return parse_mri_condition (pcc);
    }

  /* Look ahead for the condition code.  */
  for (s = input_line_pointer; *s != '\0'; ++s)
    {
      if (*s == '<' && s[1] != '\0' && s[2] != '\0' && s[3] == '>')
	break;
    }
  if (*s == '\0')
    {
      as_bad (_("missing condition code in structured control directive"));
      return 0;
    }

  *leftstart = input_line_pointer;
  *leftstop = s;
  if (*leftstop > *leftstart
      && is_whitespace ((*leftstop)[-1]))
    --*leftstop;

  input_line_pointer = s;
  if (! parse_mri_condition (pcc))
    return 0;

  /* Look ahead for AND or OR or end of line.  */
  for (s = input_line_pointer; *s != '\0'; ++s)
    {
      /* We must make sure we don't misinterpret AND/OR at the end of labels!
         if d0 <eq> #FOOAND and d1 <ne> #BAROR then
                        ^^^                 ^^ */
      if ((s == input_line_pointer
	   || is_whitespace (*(s-1)))
	  && ((strncasecmp (s, "AND", 3) == 0
	       && (s[3] == '.' || ! is_part_of_name (s[3])))
	      || (strncasecmp (s, "OR", 2) == 0
		  && (s[2] == '.' || ! is_part_of_name (s[2])))))
	break;
    }

  *rightstart = input_line_pointer;
  *rightstop = s;
  if (*rightstop > *rightstart
      && is_whitespace ((*rightstop)[-1]))
    --*rightstop;

  input_line_pointer = s;

  return 1;
}

#define MCC(b1, b2) (((b1) << 8) | (b2))

/* Swap the sense of a condition.  This changes the condition so that
   it generates the same result when the operands are swapped.  */

static int
swap_mri_condition (int cc)
{
  switch (cc)
    {
    case MCC ('h', 'i'): return MCC ('c', 's');
    case MCC ('l', 's'): return MCC ('c', 'c');
    /* <HS> is an alias for <CC>.  */
    case MCC ('h', 's'):
    case MCC ('c', 'c'): return MCC ('l', 's');
    /* <LO> is an alias for <CS>.  */
    case MCC ('l', 'o'):
    case MCC ('c', 's'): return MCC ('h', 'i');
    case MCC ('p', 'l'): return MCC ('m', 'i');
    case MCC ('m', 'i'): return MCC ('p', 'l');
    case MCC ('g', 'e'): return MCC ('l', 'e');
    case MCC ('l', 't'): return MCC ('g', 't');
    case MCC ('g', 't'): return MCC ('l', 't');
    case MCC ('l', 'e'): return MCC ('g', 'e');
    /* Issue a warning for conditions we can not swap.  */
    case MCC ('n', 'e'): return MCC ('n', 'e'); /* no problem here */
    case MCC ('e', 'q'): return MCC ('e', 'q'); /* also no problem */
    case MCC ('v', 'c'):
    case MCC ('v', 's'):
    default :
	   as_warn (_("Condition <%c%c> in structured control directive can not be encoded correctly"),
		         (char) (cc >> 8), (char) (cc));
      break;
    }
  return cc;
}

/* Reverse the sense of a condition.  */

static int
reverse_mri_condition (int cc)
{
  switch (cc)
    {
    case MCC ('h', 'i'): return MCC ('l', 's');
    case MCC ('l', 's'): return MCC ('h', 'i');
    /* <HS> is an alias for <CC> */
    case MCC ('h', 's'): return MCC ('l', 'o');
    case MCC ('c', 'c'): return MCC ('c', 's');
    /* <LO> is an alias for <CS> */
    case MCC ('l', 'o'): return MCC ('h', 's');
    case MCC ('c', 's'): return MCC ('c', 'c');
    case MCC ('n', 'e'): return MCC ('e', 'q');
    case MCC ('e', 'q'): return MCC ('n', 'e');
    case MCC ('v', 'c'): return MCC ('v', 's');
    case MCC ('v', 's'): return MCC ('v', 'c');
    case MCC ('p', 'l'): return MCC ('m', 'i');
    case MCC ('m', 'i'): return MCC ('p', 'l');
    case MCC ('g', 'e'): return MCC ('l', 't');
    case MCC ('l', 't'): return MCC ('g', 'e');
    case MCC ('g', 't'): return MCC ('l', 'e');
    case MCC ('l', 'e'): return MCC ('g', 't');
    }
  return cc;
}

/* Build an MRI structured control expression.  This generates test
   and branch instructions.  It goes to TRUELAB if the condition is
   true, and to FALSELAB if the condition is false.  Exactly one of
   TRUELAB and FALSELAB will be NULL, meaning to fall through.  QUAL
   is the size qualifier for the expression.  EXTENT is the size to
   use for the branch.  */

static void
build_mri_control_operand (int qual, int cc, char *leftstart, char *leftstop,
			   char *rightstart, char *rightstop,
			   const char *truelab, const char *falselab,
			   int extent)
{
  char *buf;
  char *s;

  if (leftstart != NULL)
    {
      struct m68k_op leftop, rightop;
      char c;

      /* Swap the compare operands, if necessary, to produce a legal
	 m68k compare instruction.  Comparing a register operand with
	 a non-register operand requires the register to be on the
	 right (cmp, cmpa).  Comparing an immediate value with
	 anything requires the immediate value to be on the left
	 (cmpi).  */

      c = *leftstop;
      *leftstop = '\0';
      (void) m68k_ip_op (leftstart, &leftop);
      *leftstop = c;

      c = *rightstop;
      *rightstop = '\0';
      (void) m68k_ip_op (rightstart, &rightop);
      *rightstop = c;

      if (rightop.mode == IMMED
	  || ((leftop.mode == DREG || leftop.mode == AREG)
	      && (rightop.mode != DREG && rightop.mode != AREG)))
	{
	  char *temp;

	  /* Correct conditional handling:
	     if #1 <lt> d0 then  ;means if (1 < d0)
		...
	     endi

	     should assemble to:

		cmp #1,d0        if we do *not* swap the operands
		bgt true         we need the swapped condition!
		ble false
	     true:
		...
	     false:
	  */
	  temp = leftstart;
	  leftstart = rightstart;
	  rightstart = temp;
	  temp = leftstop;
	  leftstop = rightstop;
	  rightstop = temp;
	}
      else
	{
	  cc = swap_mri_condition (cc);
	}
    }

  if (truelab == NULL)
    {
      cc = reverse_mri_condition (cc);
      truelab = falselab;
    }

  if (leftstart != NULL)
    {
      buf = XNEWVEC (char, (20
			    + (leftstop - leftstart)
			    + (rightstop - rightstart)));
      s = buf;
      *s++ = 'c';
      *s++ = 'm';
      *s++ = 'p';
      if (qual != '\0')
	*s++ = TOLOWER (qual);
      *s++ = ' ';
      memcpy (s, leftstart, leftstop - leftstart);
      s += leftstop - leftstart;
      *s++ = ',';
      memcpy (s, rightstart, rightstop - rightstart);
      s += rightstop - rightstart;
      *s = '\0';
      mri_assemble (buf);
      free (buf);
    }

  buf = XNEWVEC (char, 20 + strlen (truelab));
  s = buf;
  *s++ = 'b';
  *s++ = cc >> 8;
  *s++ = cc & 0xff;
  if (extent != '\0')
    *s++ = TOLOWER (extent);
  *s++ = ' ';
  strcpy (s, truelab);
  mri_assemble (buf);
  free (buf);
}

/* Parse an MRI structured control expression.  This generates test
   and branch instructions.  STOP is where the expression ends.  It
   goes to TRUELAB if the condition is true, and to FALSELAB if the
   condition is false.  Exactly one of TRUELAB and FALSELAB will be
   NULL, meaning to fall through.  QUAL is the size qualifier for the
   expression.  EXTENT is the size to use for the branch.  */

static void
parse_mri_control_expression (char *stop, int qual, const char *truelab,
			      const char *falselab, int extent)
{
  int c;
  int cc;
  char *leftstart;
  char *leftstop;
  char *rightstart;
  char *rightstop;

  c = *stop;
  *stop = '\0';

  if (! parse_mri_control_operand (&cc, &leftstart, &leftstop,
				   &rightstart, &rightstop))
    {
      *stop = c;
      return;
    }

  if (strncasecmp (input_line_pointer, "AND", 3) == 0)
    {
      const char *flab;

      if (falselab != NULL)
	flab = falselab;
      else
	flab = mri_control_label ();

      build_mri_control_operand (qual, cc, leftstart, leftstop, rightstart,
				 rightstop, NULL, flab, extent);

      input_line_pointer += 3;
      if (*input_line_pointer != '.'
	  || input_line_pointer[1] == '\0')
	qual = '\0';
      else
	{
	  qual = input_line_pointer[1];
	  input_line_pointer += 2;
	}

      if (! parse_mri_control_operand (&cc, &leftstart, &leftstop,
				       &rightstart, &rightstop))
	{
	  *stop = c;
	  return;
	}

      build_mri_control_operand (qual, cc, leftstart, leftstop, rightstart,
				 rightstop, truelab, falselab, extent);

      if (falselab == NULL)
	colon (flab);
    }
  else if (strncasecmp (input_line_pointer, "OR", 2) == 0)
    {
      const char *tlab;

      if (truelab != NULL)
	tlab = truelab;
      else
	tlab = mri_control_label ();

      build_mri_control_operand (qual, cc, leftstart, leftstop, rightstart,
				 rightstop, tlab, NULL, extent);

      input_line_pointer += 2;
      if (*input_line_pointer != '.'
	  || input_line_pointer[1] == '\0')
	qual = '\0';
      else
	{
	  qual = input_line_pointer[1];
	  input_line_pointer += 2;
	}

      if (! parse_mri_control_operand (&cc, &leftstart, &leftstop,
				       &rightstart, &rightstop))
	{
	  *stop = c;
	  return;
	}

      build_mri_control_operand (qual, cc, leftstart, leftstop, rightstart,
				 rightstop, truelab, falselab, extent);

      if (truelab == NULL)
	colon (tlab);
    }
  else
    {
      build_mri_control_operand (qual, cc, leftstart, leftstop, rightstart,
				 rightstop, truelab, falselab, extent);
    }

  *stop = c;
  if (input_line_pointer != stop)
    as_bad (_("syntax error in structured control directive"));
}

/* Handle the MRI IF pseudo-op.  This may be a structured control
   directive, or it may be a regular assembler conditional, depending
   on its operands.  */

static void
s_mri_if (int qual)
{
  char *s;
  int c;
  struct mri_control_info *n;

  /* A structured control directive must end with THEN with an
     optional qualifier.  */
  s = input_line_pointer;
  /* We only accept '*' as introduction of comments if preceded by white space
     or at first column of a line (I think this can't actually happen here?)
     This is important when assembling:
       if d0 <ne> 12(a0,d0*2) then
       if d0 <ne> #CONST*20   then.  */
  while (! (is_end_of_stmt (*s)
            || (flag_mri
                && *s == '*'
                && (s == input_line_pointer
                    || is_whitespace (*(s-1))))))
    ++s;
  --s;
  while (s > input_line_pointer && is_whitespace (*s))
    --s;

  if (s - input_line_pointer > 1
      && s[-1] == '.')
    s -= 2;

  if (s - input_line_pointer < 3
      || strncasecmp (s - 3, "THEN", 4) != 0)
    {
      if (qual != '\0')
	{
	  as_bad (_("missing then"));
	  ignore_rest_of_line ();
	  return;
	}

      /* It's a conditional.  */
      s_if (O_ne);
      return;
    }

  /* Since this might be a conditional if, this pseudo-op will be
     called even if we are supported to be ignoring input.  Double
     check now.  Clobber *input_line_pointer so that ignore_input
     thinks that this is not a special pseudo-op.  */
  c = *input_line_pointer;
  *input_line_pointer = 0;
  if (ignore_input ())
    {
      *input_line_pointer = c;
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
      demand_empty_rest_of_line ();
      return;
    }
  *input_line_pointer = c;

  n = push_mri_control (mri_if);

  parse_mri_control_expression (s - 3, qual, NULL,
				n->next, s[1] == '.' ? s[2] : '\0');

  if (s[1] == '.')
    input_line_pointer = s + 3;
  else
    input_line_pointer = s + 1;

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

/* Handle the MRI else pseudo-op.  If we are currently doing an MRI
   structured IF, associate the ELSE with the IF.  Otherwise, assume
   it is a conditional else.  */

static void
s_mri_else (int qual)
{
  int c;
  char *buf;
  char q[2];

  if (qual == '\0'
      && (mri_control_stack == NULL
	  || mri_control_stack->type != mri_if
	  || mri_control_stack->else_seen))
    {
      s_else (0);
      return;
    }

  c = *input_line_pointer;
  *input_line_pointer = 0;
  if (ignore_input ())
    {
      *input_line_pointer = c;
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
      demand_empty_rest_of_line ();
      return;
    }
  *input_line_pointer = c;

  if (mri_control_stack == NULL
      || mri_control_stack->type != mri_if
      || mri_control_stack->else_seen)
    {
      as_bad (_("else without matching if"));
      ignore_rest_of_line ();
      return;
    }

  mri_control_stack->else_seen = 1;

  buf = XNEWVEC (char, 20 + strlen (mri_control_stack->bottom));
  q[0] = TOLOWER (qual);
  q[1] = '\0';
  sprintf (buf, "bra%s %s", q, mri_control_stack->bottom);
  mri_assemble (buf);
  free (buf);

  colon (mri_control_stack->next);

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

/* Handle the MRI ENDI pseudo-op.  */

static void
s_mri_endi (int ignore ATTRIBUTE_UNUSED)
{
  if (mri_control_stack == NULL
      || mri_control_stack->type != mri_if)
    {
      as_bad (_("endi without matching if"));
      ignore_rest_of_line ();
      return;
    }

  /* ignore_input will not return true for ENDI, so we don't need to
     worry about checking it again here.  */

  if (! mri_control_stack->else_seen)
    colon (mri_control_stack->next);
  colon (mri_control_stack->bottom);

  pop_mri_control ();

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

/* Handle the MRI BREAK pseudo-op.  */

static void
s_mri_break (int extent)
{
  struct mri_control_info *n;
  char *buf;
  char ex[2];

  n = mri_control_stack;
  while (n != NULL
	 && n->type != mri_for
	 && n->type != mri_repeat
	 && n->type != mri_while)
    n = n->outer;
  if (n == NULL)
    {
      as_bad (_("break outside of structured loop"));
      ignore_rest_of_line ();
      return;
    }

  buf = XNEWVEC (char, 20 + strlen (n->bottom));
  ex[0] = TOLOWER (extent);
  ex[1] = '\0';
  sprintf (buf, "bra%s %s", ex, n->bottom);
  mri_assemble (buf);
  free (buf);

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

/* Handle the MRI NEXT pseudo-op.  */

static void
s_mri_next (int extent)
{
  struct mri_control_info *n;
  char *buf;
  char ex[2];

  n = mri_control_stack;
  while (n != NULL
	 && n->type != mri_for
	 && n->type != mri_repeat
	 && n->type != mri_while)
    n = n->outer;
  if (n == NULL)
    {
      as_bad (_("next outside of structured loop"));
      ignore_rest_of_line ();
      return;
    }

  buf = XNEWVEC (char, 20 + strlen (n->next));
  ex[0] = TOLOWER (extent);
  ex[1] = '\0';
  sprintf (buf, "bra%s %s", ex, n->next);
  mri_assemble (buf);
  free (buf);

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

/* Handle the MRI FOR pseudo-op.  */

static void
s_mri_for (int qual)
{
  const char *varstart, *varstop;
  const char *initstart, *initstop;
  const char *endstart, *endstop;
  const char *bystart, *bystop;
  int up;
  int by;
  int extent;
  struct mri_control_info *n;
  char *buf;
  char *s;

  /* The syntax is
       FOR.q var = init { TO | DOWNTO } end [ BY by ] DO.e
     */

  SKIP_WHITESPACE ();
  varstart = input_line_pointer;

  /* Look for the '='.  */
  while (! is_end_of_stmt (*input_line_pointer)
	 && *input_line_pointer != '=')
    ++input_line_pointer;
  if (*input_line_pointer != '=')
    {
      as_bad (_("missing ="));
      ignore_rest_of_line ();
      return;
    }

  varstop = input_line_pointer;
  if (varstop > varstart
      && is_whitespace (varstop[-1]))
    --varstop;

  ++input_line_pointer;

  initstart = input_line_pointer;

  /* Look for TO or DOWNTO.  */
  up = 1;
  initstop = NULL;
  while (! is_end_of_stmt (*input_line_pointer))
    {
      if (strncasecmp (input_line_pointer, "TO", 2) == 0
	  && ! is_part_of_name (input_line_pointer[2]))
	{
	  initstop = input_line_pointer;
	  input_line_pointer += 2;
	  break;
	}
      if (strncasecmp (input_line_pointer, "DOWNTO", 6) == 0
	  && ! is_part_of_name (input_line_pointer[6]))
	{
	  initstop = input_line_pointer;
	  up = 0;
	  input_line_pointer += 6;
	  break;
	}
      ++input_line_pointer;
    }
  if (initstop == NULL)
    {
      as_bad (_("missing to or downto"));
      ignore_rest_of_line ();
      return;
    }
  if (initstop > initstart
      && is_whitespace (initstop[-1]))
    --initstop;

  SKIP_WHITESPACE ();
  endstart = input_line_pointer;

  /* Look for BY or DO.  */
  by = 0;
  endstop = NULL;
  while (! is_end_of_stmt (*input_line_pointer))
    {
      if (strncasecmp (input_line_pointer, "BY", 2) == 0
	  && ! is_part_of_name (input_line_pointer[2]))
	{
	  endstop = input_line_pointer;
	  by = 1;
	  input_line_pointer += 2;
	  break;
	}
      if (strncasecmp (input_line_pointer, "DO", 2) == 0
	  && (input_line_pointer[2] == '.'
	      || ! is_part_of_name (input_line_pointer[2])))
	{
	  endstop = input_line_pointer;
	  input_line_pointer += 2;
	  break;
	}
      ++input_line_pointer;
    }
  if (endstop == NULL)
    {
      as_bad (_("missing do"));
      ignore_rest_of_line ();
      return;
    }
  if (endstop > endstart
      && is_whitespace (endstop[-1]))
    --endstop;

  if (! by)
    {
      bystart = "#1";
      bystop = bystart + 2;
    }
  else
    {
      SKIP_WHITESPACE ();
      bystart = input_line_pointer;

      /* Look for DO.  */
      bystop = NULL;
      while (! is_end_of_stmt (*input_line_pointer))
	{
	  if (strncasecmp (input_line_pointer, "DO", 2) == 0
	      && (input_line_pointer[2] == '.'
		  || ! is_part_of_name (input_line_pointer[2])))
	    {
	      bystop = input_line_pointer;
	      input_line_pointer += 2;
	      break;
	    }
	  ++input_line_pointer;
	}
      if (bystop == NULL)
	{
	  as_bad (_("missing do"));
	  ignore_rest_of_line ();
	  return;
	}
      if (bystop > bystart
	  && is_whitespace (bystop[-1]))
	--bystop;
    }

  if (*input_line_pointer != '.')
    extent = '\0';
  else
    {
      extent = input_line_pointer[1];
      input_line_pointer += 2;
    }

  /* We have fully parsed the FOR operands.  Now build the loop.  */
  n = push_mri_control (mri_for);

  buf = XNEWVEC (char, 50 + (input_line_pointer - varstart));

  /* Move init,var.  */
  s = buf;
  *s++ = 'm';
  *s++ = 'o';
  *s++ = 'v';
  *s++ = 'e';
  if (qual != '\0')
    *s++ = TOLOWER (qual);
  *s++ = ' ';
  memcpy (s, initstart, initstop - initstart);
  s += initstop - initstart;
  *s++ = ',';
  memcpy (s, varstart, varstop - varstart);
  s += varstop - varstart;
  *s = '\0';
  mri_assemble (buf);

  colon (n->top);

  /* cmp end,var.  */
  s = buf;
  *s++ = 'c';
  *s++ = 'm';
  *s++ = 'p';
  if (qual != '\0')
    *s++ = TOLOWER (qual);
  *s++ = ' ';
  memcpy (s, endstart, endstop - endstart);
  s += endstop - endstart;
  *s++ = ',';
  memcpy (s, varstart, varstop - varstart);
  s += varstop - varstart;
  *s = '\0';
  mri_assemble (buf);

  /* bcc bottom.  */
  s = buf;
  *s++ = 'b';
  *s++ = up ? 'l' : 'g';
  *s++ = 't';
  if (extent != '\0')
    *s++ = TOLOWER (extent);
  *s++ = ' ';
  strcpy (s, n->bottom);
  mri_assemble (buf);

  /* Put together the add or sub instruction used by ENDF.  */
  s = buf;
  if (up)
    strcpy (s, "add");
  else
    strcpy (s, "sub");
  s += 3;
  if (qual != '\0')
    *s++ = TOLOWER (qual);
  *s++ = ' ';
  memcpy (s, bystart, bystop - bystart);
  s += bystop - bystart;
  *s++ = ',';
  memcpy (s, varstart, varstop - varstart);
  s += varstop - varstart;
  *s = '\0';
  n->incr = buf;

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

/* Handle the MRI ENDF pseudo-op.  */

static void
s_mri_endf (int ignore ATTRIBUTE_UNUSED)
{
  if (mri_control_stack == NULL
      || mri_control_stack->type != mri_for)
    {
      as_bad (_("endf without for"));
      ignore_rest_of_line ();
      return;
    }

  colon (mri_control_stack->next);

  mri_assemble (mri_control_stack->incr);

  sprintf (mri_control_stack->incr, "bra %s", mri_control_stack->top);
  mri_assemble (mri_control_stack->incr);

  free (mri_control_stack->incr);

  colon (mri_control_stack->bottom);

  pop_mri_control ();

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

/* Handle the MRI REPEAT pseudo-op.  */

static void
s_mri_repeat (int ignore ATTRIBUTE_UNUSED)
{
  struct mri_control_info *n;

  n = push_mri_control (mri_repeat);
  colon (n->top);
  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }
  demand_empty_rest_of_line ();
}

/* Handle the MRI UNTIL pseudo-op.  */

static void
s_mri_until (int qual)
{
  char *s;

  if (mri_control_stack == NULL
      || mri_control_stack->type != mri_repeat)
    {
      as_bad (_("until without repeat"));
      ignore_rest_of_line ();
      return;
    }

  colon (mri_control_stack->next);

  for (s = input_line_pointer; ! is_end_of_stmt (*s); s++)
    ;

  parse_mri_control_expression (s, qual, NULL,
				mri_control_stack->top, '\0');

  colon (mri_control_stack->bottom);

  input_line_pointer = s;

  pop_mri_control ();

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

/* Handle the MRI WHILE pseudo-op.  */

static void
s_mri_while (int qual)
{
  char *s;

  struct mri_control_info *n;

  s = input_line_pointer;
  /* We only accept '*' as introduction of comments if preceded by white space
     or at first column of a line (I think this can't actually happen here?)
     This is important when assembling:
       while d0 <ne> 12(a0,d0*2) do
       while d0 <ne> #CONST*20   do.  */
  while (! (is_end_of_stmt (*s)
	    || (flag_mri
		&& *s == '*'
		&& (s == input_line_pointer
		    || is_whitespace (*(s-1))))))
    s++;
  --s;
  while (is_whitespace (*s))
    --s;
  if (s - input_line_pointer > 1
      && s[-1] == '.')
    s -= 2;
  if (s - input_line_pointer < 2
      || strncasecmp (s - 1, "DO", 2) != 0)
    {
      as_bad (_("missing do"));
      ignore_rest_of_line ();
      return;
    }

  n = push_mri_control (mri_while);

  colon (n->next);

  parse_mri_control_expression (s - 1, qual, NULL, n->bottom,
				s[1] == '.' ? s[2] : '\0');

  input_line_pointer = s + 1;
  if (*input_line_pointer == '.')
    input_line_pointer += 2;

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

/* Handle the MRI ENDW pseudo-op.  */

static void
s_mri_endw (int ignore ATTRIBUTE_UNUSED)
{
  char *buf;

  if (mri_control_stack == NULL
      || mri_control_stack->type != mri_while)
    {
      as_bad (_("endw without while"));
      ignore_rest_of_line ();
      return;
    }

  buf = XNEWVEC (char, 20 + strlen (mri_control_stack->next));
  sprintf (buf, "bra %s", mri_control_stack->next);
  mri_assemble (buf);
  free (buf);

  colon (mri_control_stack->bottom);

  pop_mri_control ();

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

/* Parse a .cpu directive.  */

static void
s_m68k_cpu (int ignored ATTRIBUTE_UNUSED)
{
  char saved_char;
  char *name;

  if (initialized)
    {
      as_bad (_("already assembled instructions"));
      ignore_rest_of_line ();
      return;
    }

  name = input_line_pointer;
  while (!is_end_of_stmt (*input_line_pointer)
	 && !is_whitespace (*input_line_pointer))
    input_line_pointer++;
  saved_char = *input_line_pointer;
  *input_line_pointer = 0;

  m68k_set_cpu (name, 1, 0);

  *input_line_pointer = saved_char;
  demand_empty_rest_of_line ();
  return;
}

/* Parse a .arch directive.  */

static void
s_m68k_arch (int ignored ATTRIBUTE_UNUSED)
{
  char saved_char;
  char *name;

  current_architecture = 0;
  not_current_architecture = 0;

//  if (initialized)
//    {
//      as_bad (_("already assembled instructions"));
//      ignore_rest_of_line ();
//      return;
//    }

  name = input_line_pointer;
  while (!is_end_of_stmt (*input_line_pointer)
	 && *input_line_pointer != ','
	 && !is_whitespace (*input_line_pointer))
    input_line_pointer++;
  saved_char = *input_line_pointer;
  *input_line_pointer = 0;

  if (m68k_set_arch (name, 1, 0))
    {
      /* Scan extensions. */
      do
	{
	  *input_line_pointer++ = saved_char;
	  if (is_end_of_stmt (*input_line_pointer)
	      || is_whitespace (*input_line_pointer))
	    break;
	  name = input_line_pointer;
	  while (!is_end_of_stmt (*input_line_pointer)
		 && *input_line_pointer != ','
		 && !is_whitespace (*input_line_pointer))
	    input_line_pointer++;
	  saved_char = *input_line_pointer;
	  *input_line_pointer = 0;
	}
      while (m68k_set_extension (name, 1, 0));
    }

  *input_line_pointer = saved_char;
  demand_empty_rest_of_line ();

  m68k_init_arch();

  return;
}

/* Lookup a cpu name in TABLE and return the slot found.  Return NULL
   if none is found, the caller is responsible for emitting an error
   message.  If ALLOW_M is non-zero, we allow an initial 'm' on the
   cpu name, if it begins with a '6' (possibly skipping an intervening
   'c'.  We also allow a 'c' in the same place.  if NEGATED is
   non-zero, we accept a leading 'no-' and *NEGATED is set to true, if
   the option is indeed negated.  */

static const struct m68k_cpu *
m68k_lookup_cpu (const char *arg, const struct m68k_cpu *table,
		 int allow_m, int *negated)
{
  /* allow negated value? */
  if (negated)
    {
      *negated = 0;

      if (arg[0] == 'n' && arg[1] == 'o' && arg[2] == '-')
	{
	  arg += 3;
	  *negated = 1;
	}
    }

  /* Remove 'm' or 'mc' prefix from 68k variants.  */
  if (allow_m)
    {
      if (arg[0] == 'm')
	{
	  if (arg[1] == '6')
	    arg += 1;
	  else if (arg[1] == 'c'  && arg[2] == '6')
	    arg += 2;
	}
    }
  else if (arg[0] == 'c' && arg[1] == 'p' && arg[2] == 'u' && arg[3] == '=')
    arg += 4;
  else if (arg[0] == 'c' && arg[1] == '6')
    arg += 1;

  for (; table->name; table++)
    if (!strcmp (arg, table->name))
      {
	if (table->alias < -1 || table->alias > 1)
	  as_bad (_("`%s' is deprecated, use `%s'"),
		  table->name, table[table->alias < 0 ? 1 : -1].name);
	return table;
      }
  return 0;
}

/* Set the cpu, issuing errors if it is unrecognized.  */

static int
m68k_set_cpu (char const *name, int allow_m, int silent)
{
  const struct m68k_cpu *cpu;

  cpu = m68k_lookup_cpu (name, m68k_cpus, allow_m, NULL);

  if (!cpu)
    {
      if (!silent)
	as_bad (_("cpu `%s' unrecognized"), name);
      return 0;
    }
  selected_cpu = cpu;
  return 1;
}

/* Set the architecture, issuing errors if it is unrecognized.  */

static int
m68k_set_arch (char const *name, int allow_m, int silent)
{
  const struct m68k_cpu *arch;

  arch = m68k_lookup_cpu (name, m68k_archs, allow_m, NULL);

  if (!arch)
    {
      if (!silent)
	as_bad (_("architecture `%s' unrecognized"), name);
      return 0;
    }
  selected_arch = arch;
  return 1;
}

/* Set the architecture extension, issuing errors if it is
   unrecognized, or invalid */

static int
m68k_set_extension (char const *name, int allow_m, int silent)
{
  int negated;
  const struct m68k_cpu *ext;

  ext = m68k_lookup_cpu (name, m68k_extensions, allow_m, &negated);

  if (!ext)
    {
      if (!silent)
	as_bad (_("extension `%s' unrecognized"), name);
      return 0;
    }

  if (negated)
    not_current_architecture |= (ext->control_regs
				 ? *ext->control_regs: ext->arch);
  else
    current_architecture |= ext->arch;
  return 1;
}

/* md_parse_option
   Invocation line includes a switch not recognized by the base assembler.
 */

#ifdef OBJ_ELF
const char md_shortopts[] = "lSA:m:kQ:V";
#else
const char md_shortopts[] = "lSA:m:s:k";
#endif

const struct option md_longopts[] = {
#define OPTION_PIC (OPTION_MD_BASE)
  {"pic", no_argument, NULL, OPTION_PIC},
#define OPTION_REGISTER_PREFIX_OPTIONAL (OPTION_MD_BASE + 1)
  {"register-prefix-optional", no_argument, NULL,
     OPTION_REGISTER_PREFIX_OPTIONAL},
#define OPTION_BITWISE_OR (OPTION_MD_BASE + 2)
  {"bitwise-or", no_argument, NULL, OPTION_BITWISE_OR},
#define OPTION_BASE_SIZE_DEFAULT_16 (OPTION_MD_BASE + 3)
  {"base-size-default-16", no_argument, NULL, OPTION_BASE_SIZE_DEFAULT_16},
#define OPTION_BASE_SIZE_DEFAULT_32 (OPTION_MD_BASE + 4)
  {"base-size-default-32", no_argument, NULL, OPTION_BASE_SIZE_DEFAULT_32},
#define OPTION_DISP_SIZE_DEFAULT_16 (OPTION_MD_BASE + 5)
  {"disp-size-default-16", no_argument, NULL, OPTION_DISP_SIZE_DEFAULT_16},
#define OPTION_DISP_SIZE_DEFAULT_32 (OPTION_MD_BASE + 6)
  {"disp-size-default-32", no_argument, NULL, OPTION_DISP_SIZE_DEFAULT_32},
#define OPTION_PCREL (OPTION_MD_BASE + 7)
  {"pcrel", no_argument, NULL, OPTION_PCREL},
#ifdef TE_AMIGA
#define OPTION_AMIGA_MOT (OPTION_MD_BASE + 8)
  {"amiga-mot", no_argument, NULL, OPTION_AMIGA_MOT},
#define OPTION_AMIGA_SDREG (OPTION_MD_BASE + 9)
  {"amiga-sdreg", required_argument, NULL, OPTION_AMIGA_SDREG},
#define OPTION_AMIGA_OPT_MOVEM (OPTION_MD_BASE + 23)
  {"amiga-opt-movem", no_argument, NULL, OPTION_AMIGA_OPT_MOVEM},
#define OPTION_AMIGA_OPT_ST (OPTION_MD_BASE + 24)
  {"amiga-opt-st", no_argument, NULL, OPTION_AMIGA_OPT_ST},
#define OPTION_AMIGA_OPT_CLR (OPTION_MD_BASE + 22)
  {"amiga-opt-clr", no_argument, NULL, OPTION_AMIGA_OPT_CLR},
#define OPTION_AMIGA_OPT_SIZE (OPTION_MD_BASE + 21)
  {"amiga-opt-size", no_argument, NULL, OPTION_AMIGA_OPT_SIZE},
#define OPTION_AMIGA_VASM_16 (OPTION_MD_BASE + 20)
  {"amiga-vasm-16", no_argument, NULL, OPTION_AMIGA_VASM_16},
#define OPTION_AMIGA_CASE_MACROS (OPTION_MD_BASE + 19)
  {"amiga-case-macros", no_argument, NULL, OPTION_AMIGA_CASE_MACROS},
#define OPTION_AMIGA_KICK1 (OPTION_MD_BASE + 18)
  {"amiga-kick1-hunks", no_argument, NULL, OPTION_AMIGA_KICK1},
#define OPTION_AMIGA_NO_OPT (OPTION_MD_BASE + 17)
  {"amiga-no-opt", no_argument, NULL, OPTION_AMIGA_NO_OPT},
#define OPTION_AMIGA_PHXASS (OPTION_MD_BASE + 16)
  {"amiga-phxass", optional_argument, NULL, OPTION_AMIGA_PHXASS},
#define OPTION_AMIGA_PHX_OPT (OPTION_MD_BASE + 10)
  {"amiga-phx-opt", no_argument, NULL, OPTION_AMIGA_PHX_OPT},
#define OPTION_AMIGA_PHX_BRANCHES (OPTION_MD_BASE + 11)
  {"amiga-phx-branches", no_argument, NULL, OPTION_AMIGA_PHX_BRANCHES},
#define OPTION_AMIGA_SMALL_CODE (OPTION_MD_BASE + 14)
  {"amiga-small-code", no_argument, NULL, OPTION_AMIGA_SMALL_CODE},
#define OPTION_AMIGA_OPT_SPEED (OPTION_MD_BASE + 15)
  {"amiga-opt-speed", no_argument, NULL, OPTION_AMIGA_OPT_SPEED},
#define OPTION_AMIGA_VASM_19 (OPTION_MD_BASE + 27)
  {"amiga-vasm-19", no_argument, NULL, OPTION_AMIGA_VASM_19},
#define OPTION_AMIGA_ONCE (OPTION_MD_BASE + 31)
  {"amiga-include-once", no_argument, NULL, OPTION_AMIGA_ONCE},
#define OPTION_AMIGA_ASSIGN (OPTION_MD_BASE + 30)
  {"amiga-assign", required_argument, NULL, OPTION_AMIGA_ASSIGN},
#define OPTION_AMIGA_GENAM (OPTION_MD_BASE + 32)
  {"amiga-genam", no_argument, NULL, OPTION_AMIGA_GENAM},
#define OPTION_AMIGA_DEVPAC (OPTION_MD_BASE + 29)
  {"amiga-devpac", no_argument, NULL, OPTION_AMIGA_DEVPAC},
#define OPTION_AMIGA_ORG (OPTION_MD_BASE + 26)
  {"amiga-org", no_argument, NULL, OPTION_AMIGA_ORG},
#define OPTION_AMIGA_ORG_STREAM (OPTION_MD_BASE + 28)
  {"amiga-org-stream", no_argument, NULL, OPTION_AMIGA_ORG_STREAM},
#define OPTION_AMIGA_ALIGN (OPTION_MD_BASE + 25)
  {"amiga-align", no_argument, NULL, OPTION_AMIGA_ALIGN},
#define OPTION_AMIGA_ESC (OPTION_MD_BASE + 13)
  {"amiga-esc", no_argument, NULL, OPTION_AMIGA_ESC},
#define OPTION_AMIGA_SPACES (OPTION_MD_BASE + 12)
  {"amiga-spaces", no_argument, NULL, OPTION_AMIGA_SPACES},
#endif
  {NULL, no_argument, NULL, 0}
};
const size_t md_longopts_size = sizeof (md_longopts);

int
md_parse_option (int c, const char *arg)
{
  switch (c)
    {
#ifdef TE_AMIGA
    case OPTION_AMIGA_MOT:
#ifndef OBJ_AMIGAHUNK
      /* Its sections and relocations are those of Hunk objects.  */
      as_fatal (_("--amiga-mot is not supported for ELF objects"));
#endif
      amiga_mot = flag_mri = flag_m68k_mri = 1;
      m68k_comment_chars = "";
      break;
    case OPTION_AMIGA_ONCE:
      amiga_include_once = true;
      break;
    case OPTION_AMIGA_ASSIGN:
      {
	size_t n = strcspn (arg, "=:/\\");
	if (n == 0 || arg[n] != '=' || !arg[n + 1])
	  as_fatal (_("expected --amiga-assign=NAME=DIRECTORY"));
	struct amiga_assign *a = XNEW (struct amiga_assign);
	a->name = arg;
	a->length = n;
	a->next = amiga_assigns;
	amiga_assigns = a;
	break;
      }
    case OPTION_AMIGA_SDREG:
      if (!arg || arg[0] < '0' || arg[0] > '7' || arg[1])
	as_fatal (_("expected address register number 0 to 7"));
      amiga_near_reg = ADDR0 + arg[0] - '0';
      break;
    case OPTION_AMIGA_VASM_16:
      amiga_vasm_16 = true;
      break;
    case OPTION_AMIGA_CASE_MACROS:
      amiga_case_macros = true;
      break;
    case OPTION_AMIGA_KICK1:
      amiga_kick1_hunks = true;
      break;
    case OPTION_AMIGA_NO_OPT:
      amiga_no_opt = true;
      break;
    case OPTION_AMIGA_PHXASS:
      amiga_phx_nrqbpsmd = arg && !strcasecmp (arg, "nrqbpsmd");
      if (arg && strcmp (arg, "default") && strcmp (arg, "all") && !amiga_phx_nrqbpsmd)
	as_fatal (_("expected --amiga-phxass=default, all or nrqbpsmd"));
      amiga_phx_default = arg && !strcmp (arg, "default");
      amiga_native_phx = true;
      /* Fall through.  */
    case OPTION_AMIGA_PHX_OPT:
      amiga_phx_opt = true;
      amiga_esc = true;
      break;
    case OPTION_AMIGA_SMALL_CODE:
      amiga_small_code = true;
      break;
    case OPTION_AMIGA_OPT_ST:
      amiga_opt_st = true;
      break;
    case OPTION_AMIGA_OPT_MOVEM:
      amiga_opt_movem = true;
      break;
    case OPTION_AMIGA_OPT_CLR:
      amiga_opt_clr = true;
      break;
    case OPTION_AMIGA_OPT_SIZE:
      amiga_opt_size = true;
      /* Fall through.  */
    case OPTION_AMIGA_OPT_SPEED:
      amiga_opt_speed = true;
      break;
    case OPTION_AMIGA_VASM_19:
      amiga_vasm_19 = true;
      break;
    case OPTION_AMIGA_GENAM:
      amiga_genam = true;
      /* Fall through.  */
    case OPTION_AMIGA_DEVPAC:
      amiga_devpac = amiga_auto_align = amiga_no_opt = true;
      break;
    case OPTION_AMIGA_ORG:
      amiga_org = true;
      break;
    case OPTION_AMIGA_ORG_STREAM:
      amiga_org_stream = true;
      break;
    case OPTION_AMIGA_ALIGN:
      amiga_auto_align = true;
      break;
    case OPTION_AMIGA_ESC:
      amiga_esc = true;
      break;
    case OPTION_AMIGA_PHX_BRANCHES:
      amiga_all_branches = amiga_relax_branches = true;
      break;
    case OPTION_AMIGA_SPACES:
      amiga_spaces = true;
      break;
#endif
    case 'l':			/* -l means keep external to 2 bit offset
				   rather than 16 bit one.  */
      flag_short_refs = 1;
      break;

    case 'S':			/* -S means that jbsr's always turn into
				   jsr's.  */
      flag_long_jumps = 1;
      break;

    case OPTION_PCREL:		/* --pcrel means never turn PC-relative
				   branches into absolute jumps.  */
      flag_keep_pcrel = 1;
      break;

    case 's':
      if (!strcmp(arg, "c") || !strcmp(arg, "mallcode"))
	flag_small_code = 1;
      else
	return 0;
      break;

    case OPTION_PIC:
    case 'k':
      flag_want_pic = 1;
      break;			/* -pic, Position Independent Code.  */

    case OPTION_REGISTER_PREFIX_OPTIONAL:
      flag_reg_prefix_optional = 1;
      reg_prefix_optional_seen = 1;
      break;

      /* -V: SVR4 argument to print version ID.  */
    case 'V':
      print_version_id ();
      break;

      /* -Qy, -Qn: SVR4 arguments controlling whether a .comment section
	 should be emitted or not.  FIXME: Not implemented.  */
    case 'Q':
      break;

    case OPTION_BITWISE_OR:
      {
	char *n, *t;
	const char *s;

	n = XNEWVEC (char, strlen (m68k_comment_chars) + 1);
	t = n;
	for (s = m68k_comment_chars; *s != '\0'; s++)
	  if (*s != '|')
	    *t++ = *s;
	*t = '\0';
	m68k_comment_chars = n;
      }
      break;

    case OPTION_BASE_SIZE_DEFAULT_16:
    case OPTION_BASE_SIZE_DEFAULT_32:
#ifdef TE_AMIGA
      amiga_index_explicit = true;
#endif
      m68k_index_width_default = (c == OPTION_BASE_SIZE_DEFAULT_16
				  ? SIZE_WORD : SIZE_LONG);
      break;

    case OPTION_DISP_SIZE_DEFAULT_16:
      m68k_rel32 = 0;
      m68k_rel32_from_cmdline = 1;
      break;

    case OPTION_DISP_SIZE_DEFAULT_32:
      m68k_rel32 = 1;
      m68k_rel32_from_cmdline = 1;
      break;

    case 'A':
#if WARN_DEPRECATED
      as_tsktsk (_ ("option `-A%s' is deprecated: use `-%s'",
		    arg, arg));
#endif
      /* Intentional fall-through.  */
    case 'm':
      if (startswith (arg, "arch="))
	m68k_set_arch (arg + 5, 1, 0);
      else if (startswith (arg, "cpu="))
	m68k_set_cpu (arg + 4, 1, 0);
      else if (m68k_set_extension (arg, 0, 1))
	;
      else if (m68k_set_arch (arg, 0, 1))
	;
      else if (m68k_set_cpu (arg, 0, 1))
	;
      else
	return 0;
      break;

    default:
      return 0;
    }

  return 1;
}

/* Setup tables from the selected arch and/or cpu */

static void
m68k_init_arch (void)
{
  if (not_current_architecture & current_architecture)
    {
      as_bad (_("architecture features both enabled and disabled"));
      not_current_architecture &= ~current_architecture;
    }
  if (selected_arch)
    {
      current_architecture |= selected_arch->arch;
      control_regs = selected_arch->control_regs;
    }
  else
    current_architecture |= selected_cpu->arch;

  current_architecture &= ~not_current_architecture;

  if ((current_architecture & (cfloat | m68881)) == (cfloat | m68881))
    {
      /* Determine which float is really meant.  */
      if (current_architecture & (m68k_mask & ~m68881))
	current_architecture ^= cfloat;
      else
	current_architecture ^= m68881;
    }

  if (selected_cpu)
    {
      control_regs = selected_cpu->control_regs;
      if (current_architecture & ~selected_cpu->arch)
	{
	  as_bad (_("selected processor does not have all features of selected architecture"));
	  current_architecture
	    = selected_cpu->arch & ~not_current_architecture;
	}
    }

  if ((current_architecture & m68k_mask)
      && (current_architecture & ~m68k_mask))
    {
      as_bad (_ ("m68k and cf features both selected"));
      if (current_architecture & m68k_mask)
	current_architecture &= m68k_mask;
      else
	current_architecture &= ~m68k_mask;
    }

  /* Permit m68881 specification with all cpus; those that can't work
     with a coprocessor could be doing emulation.  */
  if (current_architecture & m68851)
    {
      if (current_architecture & (m68040|m68060|m68080))
	as_warn (_("68040/68060/68080 and 68851 specified; mmu instructions may assemble incorrectly"));
    }
  /* What other incompatibilities could we check for?  */

  if (cpu_of_arch (current_architecture) < m68020
      || arch_coldfire_p (current_architecture))
#ifdef TE_AMIGA
    /* MC68020 may enable full indexed addressing later.  The encoder
       already forces the brief form for pre-020 instructions.  */
    if (!amiga_mot)
#endif
      md_relax_table[TAB (PCINDEX, BYTE)].rlx_more = 0;

  initialized = 1;
}

void
md_show_usage (FILE *stream)
{
  const char *default_cpu = TARGET_CPU;
  int i;

#ifdef TE_AMIGA
  fprintf (stream, _("--amiga-mot\t\texperimental Amiga Motorola syntax (implies --mri)\n"));
  fprintf (stream, _("--amiga-include-once\tread each resolved INCLUDE file only once\n"));
  fprintf (stream, _("--amiga-assign=NAME=DIR\tmap an Amiga volume for INCLUDE and INCBIN\n"));
  fprintf (stream, _("--amiga-sdreg=N\t\tset initial small data register A0 to A7\n"));
  fprintf (stream, _("--amiga-vasm-16\tuse vasm 1.6 padding and instruction selection\n"));
  fprintf (stream, _("--amiga-case-macros\tmatch macro names case-sensitively\n"));
  fprintf (stream, _("--amiga-kick1-hunks\tlegacy external 8/16-bit Hunk references\n"));
  fprintf (stream, _("--amiga-no-opt\t\tdisable rewrites and retain explicit branch sizes\n"));
  fprintf (stream, _("--amiga-phxass[=default|all|nrqbpsmd] native PhxAss encodings (all if omitted)\n"));
  fprintf (stream, _("--amiga-phx-opt\t\tlegacy optimizations that may change flags\n"));
  fprintf (stream, _("--amiga-phx-branches\trelax explicit byte and word branches\n"));
  fprintf (stream, _("--amiga-small-code\tuse PC16 for external JSR/JMP targets\n"));
  fprintf (stream, _("--amiga-opt-st\treplace byte moves of -1 with ST (changes flags)\n"));
  fprintf (stream, _("--amiga-opt-movem\tsplit short MOVEM stack transfers (changes flags)\n"));
  fprintf (stream, _("--amiga-opt-clr\tallow CLR on 68000 (reads destination)\n"));
  fprintf (stream, _("--amiga-opt-size\tcompact constant loads and stack pushes (changes flags)\n"));
  fprintf (stream, _("--amiga-opt-speed\tbuild even constants with MOVEQ and ADD (changes flags)\n"));
  fprintf (stream, _("--amiga-vasm-19\tallow individual OPT switches after --amiga-no-opt\n"));
  fprintf (stream, _("--amiga-genam\tuse Devpac defaults with GenAm 2.14 encodings and padding\n"));
  fprintf (stream, _("--amiga-devpac\tuse Devpac optimization defaults and OPT O+ behavior\n"));
  fprintf (stream, _("--amiga-org\t\tplace fixed ORG blocks in a zero-based code hunk\n"));
  fprintf (stream, _("--amiga-org-stream\tappend ORG blocks in source order\n"));
  fprintf (stream, _("--amiga-align\t\talign multi-byte data directives to even addresses\n"));
  fprintf (stream, _("--amiga-esc\t\tinterpret escapes in DC.B strings\n"));
  fprintf (stream, _("--amiga-spaces\t\tallow spaces in instruction operands\n"));
#endif

  /* Get the canonical name for the default target CPU.  */
  if (*default_cpu == 'm')
    default_cpu++;
  for (i = 0; m68k_cpus[i].name; i++)
    {
      if (strcasecmp (default_cpu, m68k_cpus[i].name) == 0)
	{
	  while (m68k_cpus[i].alias > 0)
	    i--;
	  while (m68k_cpus[i].alias < 0)
	    i++;
	  default_cpu = m68k_cpus[i].name;
	}
    }

  fprintf (stream, _("\
-march=<arch>		set architecture\n\
-mcpu=<cpu>		set cpu [default %s]\n\
"), default_cpu);
  for (i = 0; m68k_extensions[i].name; i++)
    fprintf (stream, _("\
-m[no-]%-16s enable/disable %s architecture extension\n\
"), m68k_extensions[i].name,
	     m68k_extensions[i].alias > 0 ? " ColdFire"
	     : m68k_extensions[i].alias < 0 ? " m68k" : "");

  fprintf (stream, _("\
-l			use 1 word for refs to undefined symbols [default 2]\n\
-pic, -k		generate position independent code\n\
-S			turn jbsr into jsr and keeps jra for non local labels.\n\
-smallcode, -sc		small code model - does nothing atm\n\
--pcrel                 never turn PC-relative branches into absolute jumps\n\
--register-prefix-optional\n\
			recognize register names without prefix character\n\
--bitwise-or		do not treat `|' as a comment character\n\
--base-size-default-16	base reg without size is 16 bits\n\
--base-size-default-32	base reg without size is 32 bits (default)\n\
--disp-size-default-16	displacement with unknown size is 16 bits\n\
--disp-size-default-32	displacement with unknown size is 32 bits (default)\n\
"));

  fprintf (stream, _("Architecture variants are: "));
  for (i = 0; m68k_archs[i].name; i++)
    {
      if (i)
	fprintf (stream, " | ");
      fprintf (stream, "%s", m68k_archs[i].name);
    }
  fprintf (stream, "\n");

  fprintf (stream, _("Processor variants are: "));
  for (i = 0; m68k_cpus[i].name; i++)
    {
      if (i)
	fprintf (stream, " | ");
      fprintf (stream, "%s", m68k_cpus[i].name);
    }
  fprintf (stream, _("\n"));
}

#ifdef TEST2

/* TEST2:  Test md_assemble() */
/* Warning, this routine probably doesn't work anymore.  */
int
main (void)
{
  struct m68k_it the_ins;
  char buf[120];
  char *cp;
  int n;

  m68k_ip_begin ();
  for (;;)
    {
      if (!gets (buf) || !*buf)
	break;
      if (buf[0] == '|' || buf[1] == '.')
	continue;
      for (cp = buf; *cp; cp++)
	if (*cp == '\t')
	  *cp = ' ';
      if (is_label (buf))
	continue;
      memset (&the_ins, '\0', sizeof (the_ins));
      m68k_ip (&the_ins, buf);
      if (the_ins.error)
	{
	  printf (_("Error %s in %s\n"), the_ins.error, buf);
	}
      else
	{
	  printf (_("Opcode(%d.%s): "), the_ins.numo, the_ins.args);
	  for (n = 0; n < the_ins.numo; n++)
	    printf (" 0x%x", the_ins.opcode[n] & 0xffff);
	  printf ("    ");
	  print_the_insn (&the_ins.opcode[0], stdout);
	  (void) putchar ('\n');
	}
      for (n = 0; n < strlen (the_ins.args) / 2; n++)
	{
	  if (the_ins.operands[n].error)
	    {
	      printf ("op%d Error %s in %s\n", n, the_ins.operands[n].error, buf);
	      continue;
	    }
	  printf ("mode %d, reg %d, ", the_ins.operands[n].mode,
		  the_ins.operands[n].reg);
	  if (the_ins.operands[n].b_const)
	    printf ("Constant: '%.*s', ",
		    1 + the_ins.operands[n].e_const - the_ins.operands[n].b_const,
		    the_ins.operands[n].b_const);
	  printf ("ireg %d, isiz %d, imul %d, ", the_ins.operands[n].ireg,
		  the_ins.operands[n].isiz, the_ins.operands[n].imul);
	  if (the_ins.operands[n].b_iadd)
	    printf ("Iadd: '%.*s',",
		    1 + the_ins.operands[n].e_iadd - the_ins.operands[n].b_iadd,
		    the_ins.operands[n].b_iadd);
	  putchar ('\n');
	}
    }
  m68k_ip_end ();
  return 0;
}

int
is_label (char *str)
{
  while (is_whitespace (*str))
    str++;
  while (!is_end_of_stmt (*str) && !is_whitespace (*str))
    str++;
  if (str[-1] == ':' || str[1] == '=')
    return 1;
  return 0;
}

#endif

/* Possible states for relaxation:

   0 0	branch offset	byte	(bra, etc)
   0 1			word
   0 2			long

   1 0	indexed offsets	byte	a0@(32,d4:w:1) etc
   1 1			word
   1 2			long

   2 0	two-offset index word-word a0@(32,d4)@(45) etc
   2 1			word-long
   2 2			long-word
   2 3			long-long

   */

/* We have no need to default values of symbols.  */

symbolS *
md_undefined_symbol (char *name ATTRIBUTE_UNUSED)
{
  return 0;
}

/* Round up a section size to the appropriate boundary.  */
valueT
md_section_align (segT segment ATTRIBUTE_UNUSED, valueT size)
{
  return size;
}

/* Exactly what point is a PC-relative offset relative TO?
   On the 68k, it is relative to the address of the first extension
   word.  The difference between the addresses of the offset and the
   first extension word is stored in fx_pcrel_adjust.  */
long
md_pcrel_from_m68k (fixS *fixP, segT current_section)
{
  int adjust;

  adjust = fixP->fx_pcrel_adjust;
  if (adjust == 64)
    adjust = -1;

#ifndef OBJ_ELF
#ifdef TE_AMIGA
  /* Amiga Hunk adjusts to current address. */
  if (stdoutput->xvec == &amiga_vec)
    {
      if (amiga_org_stream && fixP->fx_frag->tc_frag_data.origin)
	return fixP->fx_where + fixP->fx_frag->fr_address
	  - AMIGA_ORIGIN_BIAS (fixP->fx_frag) - adjust;
      /* For an explicit difference, gas/write.c first adds the PC
	 base with the subtrahend present and then subtracts it after
	 clearing fx_subsy.  Include the field offset in the first step
	 so the linker can subtract the field address exactly once.  */
      if (amiga_mot && fixP->fx_subsy)
	return fixP->fx_where + fixP->fx_frag->fr_address - adjust;
      /*
       * A PC-relative relocation against another section or an
       * undefined symbol is deferred to the Amiga linker, which
       * subtracts the address of the relocated field itself.  The
       * field must then hold the target offset within its hunk: the
       * explicit addend plus, when GAS has already replaced the symbol
       * by its section, the offset of the symbol in that section.
       * Both are in fx_offset, which the generic code starts from
       * before subtracting MD_PCREL_FROM_SECTION, so return only the
       * PC base relative to the field, -adjust: +1 for the 8-bit
       * displacement of a branch, -1 for the 8-bit displacement in a
       * brief extension word, -2 for the base displacement in a full
       * extension word, 0 for a 16- or 32-bit branch or a 16-bit PC
       * displacement.
       */
      if (fixP->fx_addsy)
	{
	  asymbol *sym = symbol_get_bfdsym (fixP->fx_addsy);

	  /* Only relocations against other sections, undefined symbols
	     and symbols GAS must keep in the reloc (weak ones) are
	     deferred.  A fixup against an ordinary symbol in the current
	     section (e.g. a relaxed branch to a local label) is applied by
	     GAS itself and needs the normal PC base.  */
	  /* Distinct hunk sections may have the same name: the backend maps
	     .text.unlikely to .text, for example.  Their placement is still
	     left to the linker, so compare section identity, not names.  */
	  if (sym->section != current_section
	      || S_FORCE_RELOC (fixP->fx_addsy, 1))
	    return -adjust;

	  return fixP->fx_where + fixP->fx_frag->fr_address - adjust;
	}

      /* No symbol: the value was already resolved by GAS, only the
	 PC base is left to subtract (as before f96db0cf).  */
      return -adjust;
    }
#endif
#endif

  return fixP->fx_where + fixP->fx_frag->fr_address - adjust;
}

#ifdef OBJ_ELF
void
m68k_elf_final_processing (void)
{
  unsigned flags = 0;

  if (arch_coldfire_fpu (current_architecture))
    flags |= EF_M68K_CFV4E;
  /* Set file-specific flags if this is a cpu32 processor.  */
  if (cpu_of_arch (current_architecture) & cpu32)
    flags |= EF_M68K_CPU32;
  else if (cpu_of_arch (current_architecture) & fido_a)
    flags |= EF_M68K_FIDO;
  else if ((cpu_of_arch (current_architecture) & m68000up)
	   && !(cpu_of_arch (current_architecture) & m68020up))
    flags |= EF_M68K_M68000;

  if (current_architecture & mcfisa_a)
    {
      static const unsigned isa_features[][2] =
      {
	{EF_M68K_CF_ISA_A_NODIV,mcfisa_a},
	{EF_M68K_CF_ISA_A,	mcfisa_a|mcfhwdiv},
	{EF_M68K_CF_ISA_A_PLUS, mcfisa_a|mcfisa_aa|mcfhwdiv|mcfusp},
	{EF_M68K_CF_ISA_B_NOUSP,mcfisa_a|mcfisa_b|mcfhwdiv},
	{EF_M68K_CF_ISA_B,	mcfisa_a|mcfisa_b|mcfhwdiv|mcfusp},
	{EF_M68K_CF_ISA_C,	mcfisa_a|mcfisa_c|mcfhwdiv|mcfusp},
	{EF_M68K_CF_ISA_C_NODIV,mcfisa_a|mcfisa_c|mcfusp},
	{0,0},
      };
      static const unsigned mac_features[][2] =
      {
	{EF_M68K_CF_MAC, mcfmac},
	{EF_M68K_CF_EMAC, mcfemac},
	{0,0},
      };
      unsigned ix;
      unsigned pattern;

      pattern = (current_architecture
		 & (mcfisa_a|mcfisa_aa|mcfisa_b|mcfisa_c|mcfhwdiv|mcfusp));
      for (ix = 0; isa_features[ix][1]; ix++)
	{
	  if (pattern == isa_features[ix][1])
	    {
	      flags |= isa_features[ix][0];
	      break;
	    }
	}
      if (!isa_features[ix][1])
	{
	cf_bad:
	  as_warn (_("Not a defined coldfire architecture"));
	}
      else
	{
	  if (current_architecture & cfloat)
	    flags |= EF_M68K_CF_FLOAT | EF_M68K_CFV4E;

	  pattern = current_architecture & (mcfmac|mcfemac);
	  if (pattern)
	    {
	      for (ix = 0; mac_features[ix][1]; ix++)
		{
		  if (pattern == mac_features[ix][1])
		    {
		      flags |= mac_features[ix][0];
		      break;
		    }
		}
	      if (!mac_features[ix][1])
		goto cf_bad;
	    }
	}
    }
  elf_elfheader (stdoutput)->e_flags |= flags;
}

/* Parse @TLSLDO and return the desired relocation.  */
static bfd_reloc_code_real_type
m68k_elf_suffix (char **str_p, expressionS *exp_p)
{
  char ident[20];
  char *str = *str_p;
  char *str2;
  int ch;
  int len;

  if (*str++ != '@')
    return BFD_RELOC_UNUSED;

  for (ch = *str, str2 = ident;
       (str2 < ident + sizeof (ident) - 1
	&& (ISALNUM (ch) || ch == '@'));
       ch = *++str)
    {
      *str2++ = ch;
    }

  *str2 = '\0';
  len = str2 - ident;

  if (strncmp (ident, "TLSLDO", 6) == 0
      && len == 6)
    {
      /* Now check for identifier@suffix+constant.  */
      if (*str == '-' || *str == '+')
	{
	  char *orig_line = input_line_pointer;
	  expressionS new_exp;

	  input_line_pointer = str;
	  expression (&new_exp);
	  if (new_exp.X_op == O_constant)
	    {
	      exp_p->X_add_number += new_exp.X_add_number;
	      str = input_line_pointer;
	    }

	  if (&input_line_pointer != str_p)
	    input_line_pointer = orig_line;
	}
      *str_p = str;

      return BFD_RELOC_68K_TLS_LDO32;
      }

  return BFD_RELOC_UNUSED;
}

/* Handles .long <tls_symbol>+0x8000 debug info.
   Clobbers input_line_pointer, checks end-of-line.
   Adapted from tc-ppc.c:ppc_elf_cons.  */
static void
m68k_elf_cons (int nbytes /* 4=.long */)
{
  if (is_it_end_of_statement ())
    {
      demand_empty_rest_of_line ();
      return;
    }

  do
    {
      expressionS exp;
      bfd_reloc_code_real_type reloc;

      expression (&exp);
      if (exp.X_op == O_symbol
	  && *input_line_pointer == '@'
	  && (reloc = m68k_elf_suffix (&input_line_pointer,
				      &exp)) != BFD_RELOC_UNUSED)
	{
	  reloc_howto_type *reloc_howto;
	  int size;

	  reloc_howto = bfd_reloc_type_lookup (stdoutput, reloc);
	  size = bfd_get_reloc_size (reloc_howto);

	  if (size > nbytes)
	    {
	      as_bad (ngettext ("%s relocations do not fit in %u byte",
				"%s relocations do not fit in %u bytes",
				nbytes),
		      reloc_howto->name, nbytes);
	    }
	  else
	    {
	      char *p;
	      int offset;

	      p = frag_more (nbytes);
	      offset = 0;
	      if (target_big_endian)
		offset = nbytes - size;
	      fix_new_exp (frag_now, p - frag_now->fr_literal + offset, size,
			   &exp, 0, reloc, 0);
	    }
	}
      else
	emit_expr (&exp, nbytes);
    }
  while (*input_line_pointer++ == ',');

  /* Put terminator back into stream.  */
  input_line_pointer--;
  demand_empty_rest_of_line ();
}
#endif

#if defined (OBJ_ELF)
/* Parse a .gnu_attribute directive.  */
static void
m68k_elf_gnu_attribute (int ignored ATTRIBUTE_UNUSED)
{
  obj_attr_tag_t tag = obj_attr_process_attribute (OBJ_ATTR_GNU);

  /* Check validity of defined m68k tags.  */
  if (tag == Tag_GNU_M68K_ABI_FP)
    {
      unsigned int val;

      val = bfd_elf_get_obj_attr_int (stdoutput, OBJ_ATTR_GNU, tag);

      if (tag == Tag_GNU_M68K_ABI_FP && val > 2)
	as_warn (_("unknown .gnu_attribute value"));
    }
}
#endif

int
tc_m68k_regname_to_dw2regnum (const char *regname)
{
  unsigned int regnum;
  static const char *const regnames[] =
    {
      "d0", "d1", "d2", "d3", "d4", "d5", "d6", "d7",
      "a0", "a1", "a2", "a3", "a4", "a5", "a6", "sp",
      "fp0", "fp1", "fp2", "fp3", "fp4", "fp5", "fp6", "fp7",
      "pc"
    };

  for (regnum = 0; regnum < ARRAY_SIZE (regnames); regnum++)
    if (strcmp (regname, regnames[regnum]) == 0)
      return regnum;

  return -1;
}

void
tc_m68k_frame_initial_instructions (void)
{
  static int sp_regno = -1;

  if (sp_regno < 0)
    sp_regno = tc_m68k_regname_to_dw2regnum ("sp");

  cfi_add_CFA_def_cfa (sp_regno, -DWARF2_CIE_DATA_ALIGNMENT);
  cfi_add_CFA_offset (DWARF2_DEFAULT_RETURN_COLUMN, DWARF2_CIE_DATA_ALIGNMENT);
}

/* Check and emit error if broken-word handling has failed to fix up a
   case-table.	This is called from write.c, after doing everything it
   knows about how to handle broken words.  */

void
tc_m68k_check_adjusted_broken_word (offsetT new_offset, struct broken_word *brokwP)
{
  if (new_offset > 32767 || new_offset < -32768)
    as_bad_where (brokwP->frag->fr_file, brokwP->frag->fr_line,
		  _("Adjusted signed .word (%#lx) overflows: `switch'-statement too large."),
		  (long) new_offset);
}

