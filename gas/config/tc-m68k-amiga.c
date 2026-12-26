/* tc-m68k-amiga.c -- Motorola syntax of the Amiga assemblers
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

/* This file is included by tc-m68k.c.  */

/* PhxAss 4.40 and ASM-One evaluate decimal constants in double precision
   before storing the 96-bit extended format.  Use target bits rather than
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

/* Report local labels without a definition.  No other file can define them.
   Their names consist of ".L", the length of the scope, ".", the scope and
   the label.  */
static void
amiga_check_locals (void)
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
	as_bad (_("local label `%s' is not defined after `%.*s'"), local,
		(int) n, scope);
      else
	as_bad (_("local label `%s' is not defined"), local);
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
  amiga_check_locals ();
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
      bool total = amiga_relax_branches;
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
  return false;
}

/* Hunk code ends on a longword boundary.  Only a two-byte tail is
   filled with a NOP.  Odd tails are zero-filled.  */
void
amiga_mot_handle_align (fragS *frag)
{
  if (amiga_genam)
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
static char *
amiga_label_prefix (const char *name)
{
  char id[32];
  sprintf (id, ".L%lu.", (unsigned long) strlen (name));
  return notes_concat (id, name, NULL);
}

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

/* Find the name to use for NAME, which has the spelling of the source.
   After OPT C- all spellings of a name mean the first one.  Names from
   before that option stay usable.  */
static char *
amiga_spelling (char *name)
{
  static htab_t spellings;

  if (!amiga_nocase || symbol_find (name))
    return name;
  if (!spellings)
    spellings = str_htab_create ();
  char *key = notes_strdup (name);
  for (char *p = key; *p; ++p)
    *p = TOLOWER (*p);
  char *first = str_hash_find (spellings, key);
  if (!first)
    {
      first = notes_strdup (name);
      str_hash_insert (spellings, key, first, 0);
    }
  return first;
}

/* Return the symbol name for NAME in the source.  Names with a leading dot
   or a trailing dollar are local to the last global label.  Others start a
   new scope if this is a DEFINITION.  */
char *
amiga_scope_label (char *name, int definition)
{
  size_t len = strlen (name);

  if (*name != '.' && !(len > 1 && name[len - 1] == '$'))
    {
      name = amiga_spelling (name);
      if (definition)
	amiga_scope = amiga_label_prefix (name);
      return name;
    }
  if (!name[1])
    return name;
  return amiga_spelling (notes_concat (amiga_scope, name, NULL));
}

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

/* Whether the current CPU has an instruction NAME, in lower case.  A
   GNU name with a size letter such as moveb does not count.  */

static bool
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

/* An equals sign after a zero-operand opcode starts its comment.
   Column-one labels and unspaced assignments use the ordinary path.  */
static bool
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

/* Build a long constant from a sign-extended MOVEQ and SWAP, which leave
   the flags of MOVE.L.  Use the same selection for deferred equates.  */
static unsigned
amiga_constant_pair (int32_t value, unsigned reg, unsigned *byte, bool no_swap)
{
  if (amiga_no_moveq || amiga_native_phx || no_swap)
    return 0;
  /* SWAP leaves the sign extension of the quick byte in the low word.  */
  if ((value > 0 && value < 0x800000 && !(value & 0xffff))
      || (value < -1 && value >= -0x800000 && (value & 0xffff) == 0xffff))
    {
      *byte = ((uint32_t) value >> 16) & 255;
      return 0x4840 | reg;
    }
  return 0;
}

/* Use shorter or faster instructions with the same effect on the flags
   for the complete instruction OP.  */
static void
amiga_short_encoding (unsigned op)
{
  if ((op & 0xff38) == 0xe300 && (op & 0xc0) != 0xc0)
    {
      /* ASL by one becomes ADD Dn,Dn.  */
      if (!amiga_tune_060 && !amiga_devpac)
	the_ins.opcode[0] = 0xd000 | ((op & 7) << 9) | (op & 0xc7);
      return;
    }
  if (amiga_native_phx)
    return;
  if ((op & 0xf1ff) == 0x203c && the_ins.numo == 3)
    {
      unsigned reg = (op >> 9) & 7;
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
  else if ((op & 0xffb8) == 0x4c98 && the_ins.numo == 2
	   && !(the_ins.opcode[1] & 0xff))
    {
      /* MOVEM (An)+ of one or two address registers becomes MOVEA.
	 Never split a load of An itself.  */
      unsigned int mask = (unsigned short) the_ins.opcode[1];
      unsigned int count = 0;
      unsigned int words[2];
      for (unsigned int r = 0; r < 8; ++r)
	if (mask & (0x100u << r))
	  {
	    if (r == (op & 7) || count == 2)
	      return;
	    words[count++] = (((op & 0x40) ? 0x2058 : 0x3058) | (op & 7)
			      | (r << 9));
	  }
      if (count)
	{
	  the_ins.numo = count;
	  for (unsigned int i = 0; i < count; ++i)
	    the_ins.opcode[i] = words[i];
	}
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
  if (group == 0x0a00 && (imm == -1 || (valueT) imm == ones))
    return 0x4600 | (op & 0xff);
  /* TST and CLR drop a memory cycle, which device registers notice.  */
  if (memory)
    return 0;
  if (!imm && !amiga_genam && (group == 0 || group == 0x0a00))
    return 0x4a00 | (op & 0xff);
  if (!imm && group == 0x0200
      && (current_architecture & (m68010 | m68020up)))
    return 0x4200 | (op & 0xff);
  if (group == 0x0200 && (imm == -1 || (valueT) imm == ones))
    return 0x4a00 | (op & 0xff);
  return 0;
}

/* Whether E is an ordinary address in the program, which LoadSeg can
   place anywhere.  A word cannot hold it.  */
static bool
amiga_program_label (struct m68k_exp *e)
{
  return (amiga_mot && !amiga_native_phx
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
      if ((current_architecture & (m68010 | m68020up)))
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

  if (the_ins.bank || the_ins.error || the_ins.later_list
      || arch_coldfire_p (current_architecture))
    return;

  /* ASM-One always does this one.  */
  if (amiga_asmone && (op & 0xfff8) == 0x4280)
    {
      the_ins.opcode[0] = 0x7000 | ((op & 7) << 9);
      return;
    }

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
	  || ((op & 0x38)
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
      if ((!amiga_genam || base == 0xb000) && !amiga_asmone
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
	  return;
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
      else if ((op & 0xf1ff) != 0x207c || amiga_native_phx)
	return;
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
  amiga_short_encoding (op);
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

/* NAME is about to become a label.  If it is a register, keep the
   register for operands and free the symbol for the label.  */
static void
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
      || (to > (valueT) last->fr_fix))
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
static bool
amiga_old_precedence (void)
{
  return amiga_devpac || amiga_genam || amiga_native_phx;
}

/* Move [LO, HI] from the start of frag F, or from FROM bytes into it, to
   frag LAST.  With ABSOLUTE these are offsets from the section start.  */
static bool
amiga_frag_range (fragS *f, fragS *last, valueT from, bool absolute,
		  int64_t *lo, int64_t *hi, int *budget)
{
  for (; f && f != last; f = f->fr_next)
    {
      offsetT fix = (f == frag_now ? (offsetT) frag_now_fix () : (offsetT) f->fr_fix) - from;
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
      return false;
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
static bool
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

/* A base displacement is independent of the instruction address.  Check
   resolved EQU differences on each layout pass, growing at most once.  */
long
amiga_relax_frag (segT segment, fragS *fragP, long stretch)
{
  bool indexed = fragP->fr_subtype == TAB (AMIGA_INDEX, SHORT);
  bool outer = fragP->fr_subtype == TAB (AMIGA_OUTER, SHORT);
  symbolS *sym = fragP->fr_symbol;

  if (!indexed && !outer && fragP->fr_subtype != TAB (AMIGA_BASE, SHORT)
      && !(fragP->fr_subtype == TAB (AMIGA_DISP, SHORT)
	   && fragP->tc_frag_data.displacement.can_grow
	   && !fragP->tc_frag_data.displacement.subtract
	   && !fragP->tc_frag_data.displacement.word_immediate
	   && !fragP->tc_frag_data.displacement.baserel))
    {
      /* An alignment can make a forward target look adjacent for one pass.
	 Do not force that branch to a word displacement yet.  */
      if (sym && stretch > 0 && S_GET_SEGMENT (sym) == segment)
	{
	  fragS *target = symbol_get_frag (sym);
	  if (target->relax_marker != fragP->relax_marker
	      && target->region != fragP->region
	      && (S_GET_VALUE (sym) + fragP->fr_offset
		  == fragP->fr_address + fragP->fr_fix))
	    return 0;
	}
      return relax_frag (segment, fragP, stretch);
    }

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
      bool program = SEG_NORMAL (S_GET_SEGMENT (sym));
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

/* A constant in n(PC) is the displacement itself, whether it is defined
   before or after its use.  In a fixed image it is a target address.  */
static bool
amiga_pc_constant (symbolS *sym, valueT *value)
{
  return (amiga_mot && sym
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
      if (amiga_fixed_term (fixP->fx_addsy, &value))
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

  if (width == 0)
    offset = 0;
  else if (width < 0)
    {
      /* In a fixed image a structure can overlay a label.  */
      expressionS start;
      expression_and_evaluate (&start);
      offset = start.X_add_number;
      if (start.X_op != O_constant)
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
      if (amiga_devpac && width > 1)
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
    demand_empty_rest_of_line ();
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
static bool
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
  SKIP_ALL_WHITESPACE ();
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
  static const char *const names[] = { "LOAD", "JUMPPTR", "JUMPERR" };
  as_warn (_("ignoring editor directive %s"), names[jump]);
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
      SKIP_ALL_WHITESPACE ();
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
  return;

 bad:
  as_bad (_("expected CARGS [#offset,]name[.b|.w|.l],..."));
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
  expressionS base = { 0 };
  if (enable)
    {
      expression (&base);
      if (*input_line_pointer != ',' || base.X_op != O_symbol)
	{
	  as_bad (_("expected BASEREG label,An"));
	  ignore_rest_of_line ();
	  return;
	}
      ++input_line_pointer;
    }
  SKIP_ALL_WHITESPACE ();
  if (TOLOWER (*input_line_pointer) == 'a'
      && input_line_pointer[1] >= '0' && input_line_pointer[1] <= '7'
      && is_end_of_stmt (input_line_pointer[2]))
    amiga_bases[input_line_pointer[1] - '0'] = base;
  else
    as_bad (_("expected address register"));
  ignore_rest_of_line ();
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
  offsetT offset = get_absolute_expression ();
  offsetT boundary;
  unsigned int power = 0;
  char nop[] = { 0x4e, 0x71 };

  if (*input_line_pointer != ',')
    {
      as_bad (_("expected CNOP offset,boundary"));
      ignore_rest_of_line ();
      return;
    }
  ++input_line_pointer;
  boundary = get_absolute_expression ();
  demand_empty_rest_of_line ();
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
  if ((offset & 1) || (boundary & (boundary - 1)))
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
      bool code = (!amiga_devpac
		   && (bfd_section_flags (now_seg) & SEC_CODE));
      if (code && count && ((count) & 1))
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
  else if (!amiga_devpac && (bfd_section_flags (now_seg) & SEC_CODE))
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
      bool code = (!amiga_devpac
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
/* Assemble for the processor CPU, with its MMU if PMMU.  */
static void
amiga_set_processor (int cpu, bool pmmu)
{
  const struct m68k_cpu *arch;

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

static void
amiga_machine (int cpu)
{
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
  SKIP_ALL_WHITESPACE ();
  bool pmmu = (!strncasecmp (input_line_pointer, "pmmu", 4)
	       && !is_part_of_name (input_line_pointer[4]));
  if (pmmu)
    input_line_pointer += 4;
  demand_empty_rest_of_line ();
  amiga_set_processor (cpu, pmmu);
}

/* ECHO concatenates strings and decimal constants without separators.  */
static void
amiga_printv (int unused ATTRIBUTE_UNUSED)
{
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
}

/* ASSERT expression[,"message"].  */
static void
amiga_assert (int unused ATTRIBUTE_UNUSED)
{
  expressionS exp;
  int length;
  char *message = NULL;

  expression_and_evaluate (&exp);
  SKIP_ALL_WHITESPACE ();
  if (*input_line_pointer == ',')
    {
      ++input_line_pointer;
      SKIP_ALL_WHITESPACE ();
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
      SKIP_ALL_WHITESPACE ();
      if (*input_line_pointer != ',')
	break;
      ++input_line_pointer;
      SKIP_ALL_WHITESPACE ();
    }
  putchar ('\n');
  demand_empty_rest_of_line ();
}

static void
amiga_fpu (int unused ATTRIBUTE_UNUSED)
{
  /* The optional operand is the coprocessor ID.  Zero disables it.  */
  offsetT id = 1;
  if (!is_end_of_stmt (*input_line_pointer))
    id = get_absolute_expression ();
  demand_empty_rest_of_line ();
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

/* REG gives a name to a register list, as a complemented mask.  EQUR gives
   one to a single register, which can also be used in addressing modes.  */
static void
amiga_reg (int single)
{
  struct m68k_op op;
  int value = 0;
  bool ok = true;

  if (line_label == NULL)
    {
      as_bad (_("missing label"));
      ignore_rest_of_line ();
      return;
    }

  char *start = input_line_pointer;
  char *end = start + strcspn (start, "\n");
  /* vbcc writes an empty list for a function that saves nothing.  */
  if (start != end || single)
    {
      char saved = *end;
      *end = 0;
      /* A list can have the FPU's control registers, too.  */
      the_ins.fp_control_operand = !single;
      int failed = m68k_ip_op (start, &op);
      the_ins.fp_control_operand = false;
      if (failed)
	{
	  if (op.error == NULL)
	    as_bad (_("bad register list"));
	  else
	    as_bad (_("bad register list: %s"), op.error);
	  ok = false;
	}
      else if (single && op.mode != DREG && op.mode != AREG
	       && op.mode != FPREG)
	{
	  as_bad (_("expected one register for EQUR"));
	  ok = false;
	}
      else if (single)
	value = op.reg;
      else if (op.mode == REGLST)
	value = op.mask;
      else if (op.mode == DREG)
	value = 1 << (op.reg - DATA0);
      else if (op.mode == AREG)
	value = 1 << (op.reg - ADDR0 + 8);
      else if (op.mode == FPREG)
	value = 1 << (op.reg - FP0 + 16);
      else if (op.mode == CONTROL && op.reg == FPI)
	value = 1 << 24;
      else if (op.mode == CONTROL && op.reg == FPS)
	value = 1 << 25;
      else if (op.mode == CONTROL && op.reg == FPC)
	value = 1 << 26;
      else
	{
	  as_bad (_("bad register list"));
	  ok = false;
	}
      *end = saved;
      if (!ok)
	{
	  ignore_rest_of_line ();
	  return;
	}
    }

  S_SET_SEGMENT (line_label, reg_section);
  S_SET_VALUE (line_label, single ? value : ~value);
  symbol_set_frag (line_label, &zero_address_frag);
  ignore_rest_of_line ();
}

/* Find the directive NAME, in lower case.  Return NULL if there is none.  */
/* ODD: the next odd address.  */
static void
amiga_odd (int unused ATTRIBUTE_UNUSED)
{
  valueT parity = now_seg == absolute_section ? abs_section_offset : 0;

  demand_empty_rest_of_line ();
  if (now_seg != absolute_section)
    for (fragS *f = frchain_now->frch_root; f; f = f->fr_next)
      {
	if (f == frag_now)
	  {
	    parity += frag_now_fix_octets ();
	    break;
	  }
	parity += f->fr_fix;
	/* Instructions have an even size, whatever becomes of them.  */
	if (f->fr_type == rs_fill)
	  parity += f->fr_offset * f->fr_var;
	else if (f->fr_type == rs_align || f->fr_type == rs_align_code)
	  parity = f->fr_offset ? 0 : parity;
	else if (f->fr_type != rs_machine_dependent)
	  {
	    as_bad (_("ODD requires a known section offset"));
	    return;
	  }
      }
  if (parity & 1)
    return;
  if (now_seg == absolute_section)
    ++abs_section_offset;
  else
    FRAG_APPEND_1_CHAR (0);
}

/* LINE_A #N and LINE_F #N: an opcode of the line whose first word is
   LINE.  */
static void
amiga_line_word (int line)
{
  if (*input_line_pointer != '#')
    {
      as_bad (_("expected an immediate operand"));
      ignore_rest_of_line ();
      return;
    }
  ++input_line_pointer;
  offsetT value = get_absolute_expression ();
  demand_empty_rest_of_line ();
  md_number_to_chars (frag_more (2), line | (value & 0xfff), 2);
}

/* Whether the operand of a directive is the word NAME.  Skip it.  */
static bool
amiga_word_operand (const char *name)
{
  size_t len = strlen (name);

  if (strncasecmp (input_line_pointer, name, len)
      || is_part_of_name (input_line_pointer[len]))
    return false;
  input_line_pointer += len;
  demand_empty_rest_of_line ();
  return true;
}

/* SETCPU 000 to 060, SETFPU ON or OFF and SETMMU ON or OFF.  UNIT is 0
   for the CPU, 1 for the FPU and 2 for the MMU.  Each has a stack of its
   own for PUSH and PULL.  */
static void
amiga_set_unit (int unit)
{
  struct amiga_unit
  {
    int value;
    struct amiga_unit *next;
  };
  static struct amiga_unit *stacks[3];
  static const uint64_t bits[] = { 0, m68881, m68851 };
  struct amiga_unit *top = stacks[unit];
  int value;

  m68k_finish_arch ();
  if (amiga_word_operand ("push"))
    {
      top = XNEW (struct amiga_unit);
      if (unit)
	top->value = (current_architecture & bits[unit]) != 0;
      else
	top->value = S_GET_VALUE (amiga_cpu_symbol);
      top->next = stacks[unit];
      stacks[unit] = top;
      return;
    }
  if (amiga_word_operand ("pull"))
    {
      if (!top)
	{
	  as_bad (_("PULL without PUSH"));
	  return;
	}
      value = top->value;
      stacks[unit] = top->next;
      free (top);
    }
  else if (unit)
    {
      if (amiga_word_operand ("on"))
	value = 1;
      else if (amiga_word_operand ("off"))
	value = 0;
      else
	{
	  as_bad (_("expected ON, OFF, PUSH or PULL"));
	  ignore_rest_of_line ();
	  return;
	}
    }
  else
    {
      const char *p = input_line_pointer;
      if (p[0] != '0' || !ISDIGIT (p[1]) || p[2] != '0' || ISALNUM (p[3]))
	{
	  as_bad (_("expected 000 to 060, PUSH or PULL"));
	  ignore_rest_of_line ();
	  return;
	}
      value = 68000 + (p[1] - '0') * 10;
      input_line_pointer += 3;
      demand_empty_rest_of_line ();
    }

  if (unit)
    {
      if (unit == 1)
	amiga_explicit_fpu = value;
      if (value)
	current_architecture |= bits[unit];
      else
	current_architecture &= ~bits[unit];
      return;
    }
  uint64_t units = current_architecture & (m68881 | m68851);
  amiga_set_processor (value, false);
  current_architecture |= units;
}

/* OFFSET ends with ENDOFF, which goes back to the section before it.  */
static segT amiga_offset_segment;
static subsegT amiga_offset_subsegment;

static void
amiga_asmone_offset (int end)
{
  if (!end)
    {
      if (now_seg != absolute_section)
	{
	  amiga_offset_segment = now_seg;
	  amiga_offset_subsegment = now_subseg;
	}
      amiga_offset_section (0);
      return;
    }
  if (now_seg != absolute_section || !amiga_offset_segment)
    as_bad (_("ENDOFF without OFFSET"));
  else
    subseg_set (amiga_offset_segment, amiga_offset_subsegment);
  demand_empty_rest_of_line ();
}

/* The directives of ASM-One that the others don't have, or that they
   use for something else.  */
static const pseudo_typeS *
amiga_find_asmone_directive (const char *name)
{
  static const pseudo_typeS table[] =
    {
      {"align", amiga_cnop, 0},
      {"blk", amiga_dcb, 2},
      {"blk.d", amiga_dcb_float, 'd'},
      {"blk.p", amiga_dcb_float, 'p'},
      {"blk.s", amiga_dcb_float, 'f'},
      {"blk.x", amiga_dcb_float, 'x'},
      {"cmexit", amiga_cmexit, 0},
      {"endoff", amiga_asmone_offset, 1},
      {"entry", amiga_globl, 0},
      {"extrn", amiga_globl, 0},
      {"jumperr", amiga_editor_address, 2},
      {"line_a", amiga_line_word, 0xa000},
      {"line_f", amiga_line_word, 0xf000},
      {"linea", amiga_line_word, 0xa000},
      {"linef", amiga_line_word, 0xf000},
      {"odd", amiga_odd, 0},
      {"offset", amiga_asmone_offset, 0},
      {"regf", amiga_reg, 0},
      {"setcpu", amiga_set_unit, 0},
      {"setfpu", amiga_set_unit, 1},
      {"setmmu", amiga_set_unit, 2},
      {"text", amiga_text_block, 0},
      {NULL, NULL, 0}
    };

  for (const pseudo_typeS *op = table; op->poc_name; ++op)
    if (!strcmp (op->poc_name, name))
      return op;
  return NULL;
}

static const pseudo_typeS *
amiga_find_directive (const char *name)
{
  if (amiga_asmone)
    {
      const pseudo_typeS *op = amiga_find_asmone_directive (name);
      if (op)
	return op;
    }

  static const pseudo_typeS table[] =
    {
      {"echo", amiga_echo, 0},
      {"printv", amiga_printv, 0},
      {"public", amiga_globl, 0},
      {"export", amiga_globl, 0},
      {"import", amiga_globl, 0},
      {"if", amiga_if, O_ne},
      {"ifne", amiga_if, O_ne},
      {"ifeq", amiga_if, O_eq},
      {"iflt", amiga_if, O_lt},
      {"ifle", amiga_if, O_le},
      {"ifge", amiga_if, O_ge},
      {"ifgt", amiga_if, O_gt},
      {"if1", amiga_if_pass, 1},
      {"if2", amiga_if_pass, 2},
      {"ifd", amiga_ifd, 0},
      {"ifdef", amiga_ifd, 0},
      {"ifnd", amiga_ifd, 1},
      {"ifndef", amiga_ifd, 1},
      {"ifb", amiga_ifb, 0},
      {"ifnb", amiga_ifb, 1},
      {"ifc", amiga_ifc, 0},
      {"ifnc", amiga_ifc, 1},
      {"ifmacrod", amiga_ifmacro, 0},
      {"ifmacrond", amiga_ifmacro, 1},
      {"else", amiga_else, 0},
      {"elseif", amiga_elseif, 0},
      {"elif", amiga_elseif, 0},
      {"endc", amiga_endc, 0},
      {"endif", amiga_endc, 0},
      {"macro", amiga_macro, 0},
      {"mexit", amiga_mexit, 0},
      {"exitm", amiga_mexit, 0},
      {"purgem", amiga_purgem, 0},
      {"rept", amiga_rept, 0},
      {"fail", amiga_fail, 0},
      {"iif", amiga_iif, 0},
      {"assert", amiga_assert, 0},
      {"align", amiga_align, 0},
      {"even", amiga_even, 0},
      {"org", amiga_org, 0},
      {"offset", amiga_offset_section, 0},
      {"struct", amiga_offset_section, 0},
      {"include", amiga_include, 0},
      {"incbin", amiga_incbin, 0},
      {"machine", amiga_machine, 0},
      {"fpu", amiga_fpu, 0},
      {"text", amiga_short_section, 0},
      {"code", amiga_short_section, 0},
      {"data", amiga_short_section, 1},
      {"cseg", amiga_short_section, 0},
      {"dseg", amiga_short_section, 1},
      {"code_c", amiga_short_section, 3},
      {"data_c", amiga_short_section, 4},
      {"bss", amiga_short_section, 2},
      {"bss_c", amiga_short_section, 5},
      {"section", amiga_section, 0},
      {"sect", amiga_section, 0},
      {"opt", amiga_opt, 0},
      {"save", amiga_save, 1},
      {"restore", amiga_save, 0},
      {"code_f", amiga_short_section, 6},
      {"data_f", amiga_short_section, 7},
      {"bss_f", amiga_short_section, 8},
      {"idnt", amiga_module_name, 0},
      {"output", amiga_module_name, 1},
      {"equr", amiga_reg, 1},
      {"equrl", amiga_reg, 0},
      {"freg", amiga_reg, 0},
      {"fequrl", amiga_reg, 0},
      {"reg", amiga_reg, 0},
      {"xref", amiga_globl, 0},
      {"xdef", amiga_globl, 0},
      {"globl", amiga_globl, 0},
      {"global", amiga_globl, 0},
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
      {"blk.b", amiga_dcb, 1},
      {"blk.w", amiga_dcb, 2},
      {"blk.l", amiga_dcb, 4},
      {"dcb", amiga_dcb, 2},
      {"dcb.b", amiga_dcb, 1},
      {"dcb.w", amiga_dcb, 2},
      {"dcb.l", amiga_dcb, 4},
      {"ds", amiga_ds, 2},
      {"ds.b", amiga_ds, 1},
      {"ds.w", amiga_ds, 2},
      {"ds.l", amiga_ds, 4},
      {"ds.s", amiga_ds, 4},
      {"ds.d", amiga_ds, 8},
      {"ds.q", amiga_ds, 8},
      {"ds.x", amiga_ds, 12},
      {"ds.p", amiga_ds, 12},
      {"near", amiga_near, 1},
      {"far", amiga_near, 0},
      {"cnop", amiga_cnop, 0},
      {"nop", amiga_nop, 0},
      {"incdir", amiga_incdir, 0},
      {"inciff", amiga_incbin, 1},
      {"inciffp", amiga_incbin, 2},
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
      {"db", amiga_dc, 1},
      {"dw", amiga_dc, 2},
      {"dl", amiga_dc, 4},
      {"dc", amiga_dc, 2},
      {"dc.b", amiga_dc, 1},
      {"dc.w", amiga_dc, 2},
      {"dc.l", amiga_dc, 4},
      {"dc.q", amiga_dc, 8},
      {"dc.s", amiga_dc_float, 'f'},
      {"dc.d", amiga_dc_float, 'd'},
      {"dc.x", amiga_dc_float, 'x'},
      {"dc.p", amiga_dc_float, 'p'},
      {"dcb.s", amiga_dcb_float, 'f'},
      {"dcb.d", amiga_dcb_float, 'd'},
      {"dcb.x", amiga_dcb_float, 'x'},
      {"dcb.p", amiga_dcb_float, 'p'},
      {"dcb.q", amiga_dcb, 8},
      {"dx.b", amiga_dcb, 1},
      {"dx.w", amiga_dcb, 2},
      {"dx.l", amiga_dcb, 4},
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

  static htab_t directives;
  if (!directives)
    {
      directives = str_htab_create ();
      for (const pseudo_typeS *op = table; op->poc_name; ++op)
	str_hash_insert (directives, op->poc_name, op, 0);
    }
  const pseudo_typeS *op = str_hash_find (directives, name);
  return op ? op : find_pseudo_op (name);
}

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

/* Accept Motorola syntax as the assembler NAME does.  */
static void
amiga_select_profile (const char *name)
{
  amiga_genam = !strcmp (name, "genam");
  amiga_devpac = amiga_genam || !strcmp (name, "devpac");
  amiga_native_phx = !strcmp (name, "phxass");
  amiga_asmone = !strcmp (name, "asmone");
  if (!amiga_devpac && !amiga_native_phx && !amiga_asmone
      && strcmp (name, "vasm"))
    as_fatal (_("expected --amiga-compat="
		"asmone, devpac, genam, phxass or vasm"));
  amiga_mot = flag_mri = flag_m68k_mri = 1;
  /* d(An) has a 16-bit displacement on all processors.  */
  flag_short_refs = 1;
  m68k_comment_chars = "";
}

/* Return the opcode table entry for the mnemonic INSTRING, whose size
   starts at PDOT and which ends at P before the character C.  OPCODE is
   the entry that the spelling itself found, if any.  */
static const struct m68k_incant *
amiga_find_opcode (const struct m68k_incant *opcode, char *instring, char *pdot,
		   char *p, char c)
{
  /* The directives in the opcode table have spellings that no Amiga
     assembler knows, such as "dc." and "dcl".  */
  if (amiga_mot && opcode && !opcode->m_operands)
    return NULL;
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
  return opcode;
}

/* Note how the operands P of INSTRING are to be read.  */
static void
amiga_begin_operands (const char *instring, char *p)
{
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
  const char *suffix = instring + strcspn (instring, ". \t\n");
  the_ins.fp_immediate = (the_ins.fp_operand && amiga_mot
			  && !(*suffix == '.' && suffix[1]
			       && strchr ("bwlBWL", suffix[1])));
  the_ins.storm_fp_immediate = (amiga_mot && TOLOWER (*instring) == 'f'
			       && !strncmp (p, "#$.", 3));
}

/* Adjust the operands of INSTRING, and the choice of OPCODE for them.  */
static const struct m68k_incant *
amiga_adjust_operands (const struct m68k_incant *opcode, const char *instring,
		       const char *pdot, int *opsfoundp)
{
  int opsfound = *opsfoundp;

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
  if (amiga_mot && !amiga_native_phx && !amiga_asmone
      && !pdot && opsfound == 2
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
      && (current_architecture & (m68010 | m68020 | m68030 | m68040 | m68060))
      && ((!amiga_native_phx && !strncasecmp (instring, "move", 4)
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
  *opsfoundp = opsfound;
  return opcode;
}

/* Expand a LEA with a displacement that the 68000 cannot encode.
   Return false if the instruction is not one.  */
static bool
amiga_expand_lea (void)
{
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
	  return true;
	}
      as_warn (_("LEA displacement out of range, expanding to address arithmetic"));
      the_ins.numo = 0;
      if (src != dest)
	addword (0x2048 | (dest << 9) | src);
      addword (0xd1fc | (dest << 9));
      addword (value >> 16);
      addword (value & 0xffff);
      return true;
    }
  return false;
}

/* Save the logical order of the MOVEM register list MASK before a
   predecrement reverses it.  */
static void
amiga_note_movem (unsigned int mask)
{
  /* Save the logical register order before reversing a predecrement mask.  */
  if (amiga_movem_regs)
    {
      S_SET_VALUE (amiga_movem_regs, mask);
      if (amiga_movem_bytes)
	S_SET_VALUE (amiga_movem_bytes,
		     __builtin_popcount (mask)
		     * ((the_ins.opcode[0] & 0x40) ? 4 : 2));
    }
}

/* Convert the integer immediate of OPP to a floating-point format of
   WORDS words.  A literal with a radix prefix specifies raw bits.
   Return false if the operand is something else.  */
static bool
amiga_fp_integer (struct m68k_op *opP, int words, bool packed)
{
  if (amiga_mot && !the_ins.raw_fp_immediate
      && op (&opP->disp) == O_constant)
    {
      char number[32], bytes[16];
      int length;
      char *saved = input_line_pointer;
      snprintf (number, sizeof (number), "%" PRId64 ".0",
		(int64_t) offs (&opP->disp));
      input_line_pointer = number;
      const char *error = md_atof (words == 2 ? 'f'
				   : words == 4 ? 'd'
				   : packed ? 'p' : 'x',
				   bytes, &length);
      input_line_pointer = saved;
      if (error)
	opP->error = error;
      else
	for (int i = 0; i < length; i += 2)
	  addword (bfd_getb16 (bytes + i));
      return true;
    }
  return false;
}

/* Add the current floating-point number to the instruction in the
   extended format, with the precision of PhxAss.  */
static void
amiga_add_extended (void)
{
  LITTLENUM_TYPE words[4];
  char extended[12];
  uint64_t bits = 0;
  gen_to_words (words, 4, 11);
  for (int i = 0; i < 4; ++i)
    bits = (bits << 16) | words[i];
  amiga_extend_double (bits, extended);
  for (int i = 0; i < 12; i += 2)
    addword (bfd_getb16 (extended + i));
}

/* Leave the displacement of OPP to relaxation and set the addressing
   MODE if the size of the instruction may depend on it.  DESTINATION is
   true for the second operand of MOVE.  */
static bool
amiga_defer_displacement (struct m68k_op *opP, bool destination, int *mode)
{
  if (amiga_mot && amiga_optimize && !amiga_opt_zero
      && (the_ins.nfrag == 0
	  || (the_ins.nfrag == 1
	      && (the_ins.source_disp
		  || (!amiga_devpac && !amiga_native_phx
		      && !amiga_genam
		      && (the_ins.fragb[0].fragty == TAB (AMIGA_ABS, SZ_UNDEF)
			  || the_ins.fragb[0].fragty == TAB (ABSTOPCREL, SZ_UNDEF)
			  || the_ins.fragb[0].fragty == TAB (PCREL1632, SZ_UNDEF))))
	      && destination && opP == &the_ins.operands[1]))
      && (destination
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
      the_ins.low_ea = !destination;
      the_ins.disp_operand[the_ins.nfrag] = &opP->disp;
      *mode = 0x28 + opP->reg - ADDR;
      add_frag (op (&opP->disp) == O_multiply
		|| op (&opP->disp) == O_add
		? make_expr_symbol (&opP->disp.exp) : adds (&opP->disp),
		offs (&opP->disp), TAB (AMIGA_DISP, SHORT));
      return true;
    }
  /* A forward EQU in a Devpac MOVE can require a full
     extension even when ordinary references default to words.  */
  if (amiga_devpac && flag_short_refs
      && (!the_ins.nfrag
	  || (the_ins.nfrag == 1 && the_ins.source_disp
	      && the_ins.fragb[0].fragty == TAB (AMIGA_BASE, SHORT)
	      && destination))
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
      *mode = 0x28 + opP->reg - ADDR;
      bool diff = op (&opP->disp) == O_subtract;
      add_frag (diff ? make_expr_symbol (&opP->disp.exp) : adds (&opP->disp),
		diff ? 0 : offs (&opP->disp), TAB (AMIGA_BASE, SHORT));
      return true;
    }
  if (amiga_mot && amiga_near_reg && opP->reg == amiga_near_reg
      && isvar (&opP->disp))
    {
      opP->disp.baserel = 1;
      if (opP->disp.size == SIZE_UNSPEC)
	opP->disp.size = SIZE_WORD;
    }
  return false;
}

/* ASM-One counts the constant in 4(PC) from the instruction, like *+4(PC),
   but takes (4,PC) as the displacement itself.  S is the text of OPP.  */
static void
amiga_asmone_pc_operand (const char *s, struct m68k_op *opP)
{
  const char *p = s + strlen (s);
  int depth = 0;

  if (!amiga_asmone || opP->reg != PC
      || (opP->mode != DISP && opP->mode != BASE)
      || (op (&opP->disp) != O_constant && op (&opP->disp) != O_subtract))
    return;
  /* Find the parenthesis that the last one closes.  */
  while (p > s)
    if (*--p == ')')
      ++depth;
    else if (*p == '(' && --depth == 0)
      break;
  while (*s == ' ' || *s == '\t')
    ++s;
  if (p > s)
    offs (&opP->disp) -= 2;
}

/* Without optimization an explicit zero in a memory indirect operand
   has a word field.  An omitted displacement has none.  ASM-One uses
   longwords for all of them.  */
static void
amiga_keep_zero_fields (struct m68k_op *opP)
{
  if (amiga_asmone && (opP->mode == PRE || opP->mode == POST))
    {
      if (opP->disp.size == SIZE_UNSPEC && op (&opP->disp) != O_absent)
	opP->disp.size = SIZE_LONG;
      if (opP->odisp.size == SIZE_UNSPEC && op (&opP->odisp) != O_absent)
	opP->odisp.size = SIZE_LONG;
    }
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
}

/* Return the width of the base displacement of OPP, given SIZ1.  */
static enum m68k_size
amiga_base_size (struct m68k_op *opP, enum m68k_size siz1)
{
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
  return siz1;
}

/* Leave the size of an indexed extension to relaxation while the
   displacement of OPP is not known.  NEXTWORD is the extension, and SIZ1
   the width of the displacement.  */
static bool
amiga_defer_index (struct m68k_op *opP, int nextword, enum m68k_size siz1)
{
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
      return true;
    }
  return false;
}

/* Leave the size of the outer displacement of OPP to relaxation.  An
   outer word can grow when its symbol becomes known.  EXT_WORD is the
   index of the extension word.  */
static bool
amiga_defer_outer (struct m68k_op *opP, enum m68k_size siz2, int ext_word)
{
  if (amiga_mot && !amiga_devpac && !amiga_native_phx
      && !amiga_genam && siz2 == SIZE_WORD
      && opP->odisp.size == SIZE_UNSPEC && !opP->odisp.baserel
      && op (&opP->odisp) == O_symbol
      && the_ins.nfrag < 5)
    {
      the_ins.outer_ext[the_ins.nfrag] = ext_word;
      add_frag (adds (&opP->odisp), offs (&opP->odisp),
		TAB (AMIGA_OUTER, SHORT));
      return true;
    }
  return false;
}

/* Leave the width of the absolute address in OPP to relaxation.  */
static bool
amiga_defer_absolute (struct m68k_op *opP)
{
  if (amiga_mot && !amiga_no_abs_short
      && opP->disp.size == SIZE_UNSPEC
      && !opP->disp.baserel
      && ((op (&opP->disp) == O_symbol
	   && (!amiga_native_phx
		   && !S_IS_DEFINED (adds (&opP->disp))))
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
      if (op (&opP->disp) == O_subtract)
	add_frag (make_expr_symbol (&opP->disp.exp), 0,
		  TAB (AMIGA_ABS, SZ_UNDEF));
      else
	add_frag (adds (&opP->disp), SEXT (offs (&opP->disp)),
		  TAB (AMIGA_ABS, SZ_UNDEF));
      return true;
    }
  return false;
}

/* Parse STR as an operand that only this instruction accepts, or else
   as any other.  Return the value of m68k_ip_op.  */
static int
amiga_crack_operand (char *beg_str, char *str, struct m68k_op *opP)
{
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
  char number[65];
  if (the_ins.fp_immediate && *beg_str == '#')
    {
      int known = amiga_float_expression (beg_str + 1,
					  AMIGA_FLOAT_IMMEDIATE, number + 1);
      if (known < 0)
	{
	  opP->error = _("floating-point immediate must be constant");
	  return 1;
	}
      if (known)
	{
	  number[0] = '#';
	  beg_str = number;
	}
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
  else
    {
      int failed = amiga_parse_operand (beg_str, opP);
      if (!failed)
	amiga_asmone_pc_operand (beg_str, opP);
      return failed;
    }
  return 0;
}

/* Apply BASEREG to a symbolic displacement in OPP.  A numeric offset
   or an explicit difference is already relative to the register.  */
static void
amiga_apply_basereg (struct m68k_op *opP)
{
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
}

/* Whether the source can use the register name E for a label.  */
static bool
amiga_skip_register (const struct init_entry *e)
{
  if (!strcmp (e->name, "fp"))
    {
      insert_reg ("fp", ADDR6);
      return true;
    }
  /* Keep the CCR spelling, leaving CC available as a label.
     MASK belongs to ColdFire.  Parse TC in control operands.  */
  return (amiga_context_only (e->number)
	  || strcmp (e->name, "tc") == 0
	  || e->number == VAL || e->number == CRP
	  || e->number == SRP
	  || e->number == SFC || e->number == DFC
	  || e->number == SCC || e->number == BC
	  || e->number == DC
	  || e->number == PC
	  || (amiga_devpac && strcmp (e->name, "sp") == 0)
	  || (amiga_devpac && e->number >= FP0
	      && e->number <= FP7)
	  /* GAS supplies the coprocessor ID implicitly.  */
	  || (e->number >= COP0 && e->number <= COP7)
	  || strcmp (e->name, "control") == 0
	  || strcmp (e->name, "status") == 0
	  || (e->number >= BAD0 && e->number <= BAD7)
	  || strcmp (e->name, "cc") == 0
	  || (e->number == MASK
	      && !arch_coldfire_p (current_architecture))
	  || (e->number >= DATA0L
	      && e->number <= ADDR7U
	      && !arch_coldfire_p (current_architecture))
	  || (e->number >= DATA8
	      && e->number <= ADDR15));
}

/* Emit the fixup for a quick count that is not known yet.  */
static void
amiga_emit_quick_count (void)
{
  /* Keep the fixup on the opcode even with a relaxing destination.  */
  frag_grow (2 * the_ins.numo + FRAG_VAR_SIZE + 2);
  fixS *count = fix_new_exp (frag_now, frag_now_fix () + (the_ins.bank ? 2 : 0),
			     1, the_ins.quick_count, 0, BFD_RELOC_8, 0);
  count->fx_tcbit3 = 1;
}

/* Emit MOVEM with a register list that is defined later.  */
static void
amiga_emit_later_list (void)
{
  char *to;

  if (the_ins.nfrag || the_ins.nrel || the_ins.bank)
    {
      as_bad (_("register list `%s' must be defined before its use here"),
	      S_GET_NAME (the_ins.later_list));
      return;
    }
  frag_grow (2 * the_ins.numo + FRAG_VAR_SIZE);
  to = frag_more (2 * the_ins.numo);
  for (int m = 0; m < the_ins.numo; ++m)
    md_number_to_chars (to + 2 * m, (long) the_ins.opcode[m], 2);
  frag_now->tc_frag_data.displacement.keep_zero = !amiga_optimize;
  frag_var (rs_machine_dependent, FRAG_VAR_SIZE, 0,
	    TAB (AMIGA_REGS, SZ_UNDEF), the_ins.later_list, 0, to);
}

/* Record in the current fragment what relaxation needs to know about
   variable part N of the instruction.  */
static void
amiga_init_frag (int n)
{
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
	? false
	: (amiga_native_phx || amiga_relax_branches || (amiga_devpac && !amiga_no_pc)
	   || (amiga_mot && amiga_optimize && !amiga_opt_zero
	       && !HAVE_LONG_BRANCH (current_architecture)));
    }
  frag_now->tc_frag_data.no_reloc = amiga_no_reloc;
}

/* Set up the mode once the options are known.  */
static void
amiga_begin (void)
{
  if (amiga_no_opt && !amiga_mot)
    as_fatal (_("--amiga-no-opt requires --amiga-compat"));
  if (amiga_no_opt || amiga_devpac || amiga_asmone)
    {
      amiga_no_opt = true;
      amiga_opt_zero = true;
      amiga_no_pc = amiga_no_abs_short = true;
      amiga_optimize = false;
      amiga_no_zero_disp = amiga_no_addq = amiga_no_lea_quick = true;
      amiga_no_moveq = true;
      m68k_quick = 0;
    }
  if (amiga_mot)
    {
      /* A semicolon only starts comments.  */
      lex_type[';'] = 0;
      /* Allow @Open without swallowing the @ in GNU a0@ addressing.  */
      lex_type['@'] |= LEX_BEGIN_NAME;

      /* The source can test __CPU at once.  */
      m68k_finish_arch ();
      if (!amiga_index_explicit)
	m68k_index_width_default = SIZE_WORD;
    }
  if (amiga_mot)
    amiga_set_precedence ();
  amiga_tune_060 = cpu_of_arch (current_architecture) == m68060;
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
}

/* Add the mnemonics and symbols of Motorola sources.  */
static void
amiga_begin_symbols (void)
{
  /* Unsized synonyms share the variable-length MRI branches.  */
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
  for (int i = 0; i < (int) ARRAY_SIZE (conditions); i++)
    str_hash_insert (op_hash, conditions[i].alias,
		     str_hash_find (op_hash, conditions[i].primary), 1);
}

/* Apply the fixups that the mode treats differently.  VALUE is as passed
   to md_apply_fix and VAL its low 32 bits.  Return false for others.  */
static bool
amiga_apply_fix (fixS *fixP, valueT value, valueT val, unsigned char *buf)
{
  if (fixP->fx_tcbit3)
    {
      if (fixP->fx_addsy || fixP->fx_subsy || value < 1 || value > 8)
	as_bad_where (fixP->fx_file, fixP->fx_line,
		      _("quick count must be a constant from 1 to 8"));
      else
	buf[0] = (buf[0] & 0xf1) | ((value & 7) << 1);
      fixP->fx_done = 1;
      return true;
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
      bool lea = !amiga_native_phx;
      buf[-1] = lea ? 0x4d : 0x4e;
      buf[0] = lea ? 0xd6 : 0x71;
      fixP->fx_done = 1;
      return true;
    }
  return false;
}

/* Convert the fragment FRAGP if it is one of the variable parts of this
   mode.  Return false for others.  */
static bool
amiga_convert_frag (fragS *fragP)
{
  fixS *fixP = NULL;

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

  switch (fragP->fr_subtype)
    {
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
    default:
      return false;
    }
  if (fixP)
    {
      fixP->fx_file = fragP->fr_file;
      fixP->fx_line = fragP->fr_line;
    }
  return true;
}

/* Estimate the size of the fragment FRAGP, whose subtype may change.
   Return true if that settles it, with the size in *SIZEP.  */
static bool
amiga_estimate_size (fragS *fragP, int *sizep)
{
  if (fragP->fr_subtype == TAB (PCREL1632, SZ_UNDEF)
      || fragP->fr_subtype == TAB (PCINDEX, SZ_UNDEF))
    {
      offsetT old_fix = fragP->fr_fix;
      if (amiga_fix_pc_constant (fragP))
	{
	  *sizep = fragP->fr_fix - old_fix;
	  return true;
	}
    }

  switch (fragP->fr_subtype)
    {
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
	    *sizep = 0;
	    return true;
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
	    *sizep = -size;
	    return true;
	  }
	bool push = (code[1] & 0x38) == 0x20;
	if (fp)
	  code[3] = push ? mask >> 16 : reverse_8_bits (mask >> 16);
	else
	  md_number_to_chars (fragP->fr_opcode + 2,
			      push ? reverse_16_bits (mask) : mask, 2);
	frag_wane (fragP);
      }
      *sizep = 0;
      return true;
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
		    *sizep = 0;
		    return true;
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
		    *sizep = 0;
		    return true;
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
		    *sizep = 0;
		    return true;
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
		*sizep = 0;
		return true;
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
		*sizep = -2;
		return true;
	      }
	    if (v && v + 8 <= 16)
	      {
		unsigned reg = (fragP->fr_opcode[0] >> 1) & 7;
		fragP->fr_opcode[0] = ((v > 8 ? 0x51 : 0x50)
				       | (((v > 8 ? -v : v) & 7) << 1));
		fragP->fr_opcode[1] = ((address_word
				       ? 0x48 : 0x88) | reg);
		frag_wane (fragP);
		*sizep = 0;
		return true;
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
		*sizep = 2;
		return true;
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
		*sizep = -2;
		return true;
	      }
	    if (fragP->tc_frag_data.displacement.lea_quick
		&& displacement && displacement + 8 <= 16)
	      {
		int delta = (offsetT) displacement;
		code[1] = 0x88 | (code[1] & 7);
		code[0] = 0x50 | (delta < 0) | ((abs (delta) & 7) << 1);
		frag_wane (fragP);
		*sizep = 0;
		return true;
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
		*sizep = 0;
		return true;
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
    default:
      break;
    }
  return false;
}

/* The same for a fragment that holds an absolute address.  */
static bool
amiga_estimate_absolute (fragS *fragP, int *sizep)
{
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
	  *sizep = 2;
	  return true;
	}
      fix_new_exp (fragP, fragP->fr_fix, 4, &exp, 0, BFD_RELOC_32, 0);
      fragP->fr_fix += 4;
      frag_wane (fragP);
      *sizep = 4;
      return true;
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
	      *sizep = 0;
	      return true;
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
      *sizep = 2;
      return true;
    }
  if (amiga_mot && fragP->tc_frag_data.absolute.near_reg
      && !strcmp (segment_name (S_GET_SEGMENT (fragP->fr_symbol)),
		  "__MERGED"))
    {
      fragP->fr_subtype = TAB (ABSTOSD, SHORT);
      return false;
    }
  return false;
}

/* Handle the option S of OPT, followed by the character C.  Return false
   if it is not one of the options of the Amiga assemblers.  */
static bool
amiga_option (const char *s, char c, bool on)
{
  if (!strcasecmp (s, "case"))
    {
      amiga_nocase = !on;
      restore_line_pointer (c);
      return true;
    }
  /* OPT P=68030,P=68882 lists the coprocessor separately.  */
  if (c == '=' && !strcasecmp (s, "p"))
    {
      const char *chip = s + 2;
      int fpu = (amiga_word (chip, "68881") || amiga_word (chip, "68882")
		 || startswith (chip, "68881,") || startswith (chip, "68882,"));
      if (!fpu && !amiga_word (chip, "68851")
	  && !startswith (chip, "68851,"))
	return false;
      current_architecture |= fpu ? m68881 : m68851;
      restore_line_pointer (c);
      input_line_pointer += 6;
      return true;
    }
  if (!strcasecmp (s, "l1"))
    {
      /* Accept the PhxAss listing option for object-only builds.  */
      restore_line_pointer (c);
      return true;
    }
  if ((c == '+' || c == '-')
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
      return true;
    }
  if ((c == '+' || c == '-')
      && (!strcasecmp (s, "c") || !strcasecmp (s, "d")
	  || !strcasecmp (s, "p")))
    {
      if (TOLOWER (*s) == 'p')
	amiga_no_reloc = c == '+';
      else if (TOLOWER (*s) == 'c')
	amiga_nocase = c == '-';
      else
	flag_keep_locals = c == '+';
      restore_line_pointer (c);
      ++input_line_pointer;
      return true;
    }
  if ((c == '+' || c == '-') && TOLOWER (*s) == 'o'
      && s[1] && !s[2] && strchr ("bcdfgjlmpqstxz", TOLOWER (s[1])))
    {
      as_warn (_("Amiga OPT %s%c has no effect yet"), s, c);
      restore_line_pointer (c);
      ++input_line_pointer;
      return true;
    }
  if ((c == '+' || c == '-')
      && ((*s && !s[1] && strchr ("eimstuwxy", TOLOWER (*s)))
	  || !strcasecmp (s, "ow")
	  || (!strncasecmp (s, "ow", 2) && s[2] >= '1' && s[2] <= '9' && !s[3])))
    {
      /* S only asks for a symbol table in the listing.  */
      if (TOLOWER (*s) != 's')
	as_warn (_("Amiga OPT %s%c has no effect yet"), s, c);
      restore_line_pointer (c);
      ++input_line_pointer;
      return true;
    }
  if (!strcasecmp (s, "o10") && (c == '+' || c == '-'))
    {
      restore_line_pointer (c);
      ++input_line_pointer;
      amiga_no_lea = c == '-';
      return true;
    }
  if (!strcasecmp (s, "o1") && (c == '+' || c == '-'))
    {
      restore_line_pointer (c);
      ++input_line_pointer;
      amiga_no_branch_opt = c == '-';
      amiga_relax_branches = c == '+';
      return true;
    }
  if ((c == '+' || c == '-')
      && (!strcasecmp (s, "o2") || !strcasecmp (s, "o4")
	  || !strcasecmp (s, "o5") || !strcasecmp (s, "o11")))
    {
      int option = atoi (s + 1);
      restore_line_pointer (c);
      ++input_line_pointer;
      /* vasm 1.9 lets source options override -no-opt individually.  */
      if (amiga_optimize)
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
      return true;
    }
  if (strcasecmp (s, "o") == 0 && (c == '+' || c == '-'))
    {
      restore_line_pointer (c);
      ++input_line_pointer;
      /* Explicit branch widths stay as they are, except in PhxAss.  */
      amiga_relax_branches = c == '+' && amiga_native_phx;
      amiga_no_moveq = amiga_no_branch_opt = amiga_no_lea = false;
      /* PhxAss keeps local PC-relative references under OPT O-.  */
      if (!amiga_native_phx)
	{
	  amiga_no_abs_short = c == '-';
	  if (!amiga_devpac)
	    amiga_no_pc = c == '-';
	}
      amiga_no_zero_disp = amiga_no_addq = amiga_no_lea_quick = c == '-';
      if (c == '-' && !amiga_native_phx)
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
      amiga_optimize = amiga_native_phx || c == '+';
      return true;
    }
  return false;
}

/* Let an absolute JMP or JSR to the current section use BRA or BSR.
   Explicit PC addressing has its own fragment type and stays intact.  */
static bool
amiga_jump_to_branch (fragS *fragP)
{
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
      fragP->fr_subtype = HAVE_LONG_BRANCH (current_architecture)
	? TAB (BRANCHBWL, BYTE) : TAB (BRABSJUNC, BYTE);
      return true;
    }
  return false;
}

/* The byte branch FRAGP cannot go to the next instruction.  Remove it if
   it has no effect, or else make it a word.  Return true if removed.  */
static bool
amiga_estimate_branch (fragS *fragP)
{
  fragS *sym_frag = symbol_get_frag (fragP->fr_symbol);
  bool can_remove = M68K_CAN_REMOVE_BRANCH (fragP);
  fragS *l;

  /* The next label is not a fall-through destination when the operand
     includes an offset.  Let relaxation measure it.  */
  if (fragP->fr_offset
      || S_GET_VALUE (fragP->fr_symbol) != sym_frag->fr_address)
    return false;

  for (l = fragP->fr_next; l && l != sym_frag; l = l->fr_next)
    {
      /* A branch to the same label will be removed too.  */
      if (l->fr_fix == 2 && can_remove
	  && amiga_removable_branch (l, fragP->fr_symbol))
	continue;
      /* DS and ORG can reserve bytes without a fixed prefix.  */
      if (l->fr_fix != 0
	  || (l->fr_type == rs_fill && l->fr_var && l->fr_offset)
	  || l->fr_type == rs_org)
	return false;
    }
  if (l != sym_frag)
    return false;
  if (!can_remove)
    {
      fragP->fr_subtype = TAB (TABTYPE (fragP->fr_subtype), SHORT);
      return false;
    }

  /* Across an alignment fragment, leave the branch short and let the
     final displacement decide.  Empty listing fragments add no bytes.  */
  for (l = fragP->fr_next; l != sym_frag; l = l->fr_next)
    if (!amiga_removable_branch (l, fragP->fr_symbol)
	&& (l->fr_type != rs_fill || (l->fr_var && l->fr_offset)))
      return false;
  if (fragP->fr_fix < 2
      || fragP->fr_opcode != fragP->fr_literal + fragP->fr_fix - 2)
    return false;
  fragP->fr_fix -= 2;
  frag_wane (fragP);
  return true;
}

/* Handle OPT.  */
static void
amiga_opt (int unused ATTRIBUTE_UNUSED)
{
  /* These control the listing, checks or debug data of other assemblers.  */
  static const char *const ignored[] =
    { "alink", "chkbit", "chkimm", "debug", "hcln", "line" };

  if (*input_line_pointer == '0')
    {
      amiga_no_opt = false;
      amiga_opt_zero = true;
      amiga_no_pc = amiga_no_abs_short = true;
      amiga_optimize = amiga_relax_branches = false;
      amiga_no_zero_disp = amiga_no_addq = amiga_no_lea_quick = true;
      m68k_quick = 0;
      ++input_line_pointer;
      SKIP_ALL_WHITESPACE ();
      demand_empty_rest_of_line ();
      return;
    }

  for (;; ++input_line_pointer)
    {
      bool on = true;
      char *name;

      SKIP_ALL_WHITESPACE ();
      if (*input_line_pointer == '-')
	{
	  ++input_line_pointer;
	  on = false;
	}
      else if (!strncasecmp (input_line_pointer, "no", 2))
	{
	  input_line_pointer += 2;
	  on = false;
	}
      char c = get_symbol_name (&name);
      if (!amiga_option (name, c, on) && !set_option (name, c, on))
	{
	  bool known = false;
	  for (size_t i = 0; i < ARRAY_SIZE (ignored); ++i)
	    known |= !strcasecmp (name, ignored[i]);
	  if (known)
	    as_warn (_("Amiga OPT %s%s has no effect yet"),
		     on ? "" : "NO", name);
	  else
	    as_bad (_("option `%s' not recognized"), name);
	  restore_line_pointer (c);
	}
      if (*input_line_pointer != ',')
	break;
    }
  if (is_whitespace (*input_line_pointer))
    ignore_rest_of_line ();
  else
    demand_empty_rest_of_line ();
}

/* SAVE and RESTORE.  */
static void
amiga_save (int save)
{
  static struct amiga_saved
  {
    bool no_reloc, nocase;
    struct amiga_saved *next;
  } *top;
  struct amiga_saved *entry = top;

  if (save)
    {
      entry = XNEW (struct amiga_saved);
      entry->no_reloc = amiga_no_reloc;
      entry->nocase = amiga_nocase;
      entry->next = top;
      top = entry;
      s_save (0);
      return;
    }
  if (entry)
    {
      amiga_no_reloc = entry->no_reloc;
      amiga_nocase = entry->nocase;
      top = entry->next;
      free (entry);
    }
  s_restore (0);
}
