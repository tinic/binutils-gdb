/* AmigaOS object file format
   Copyright (C) 1992, 1993, 1994, 1995 Free Software Foundation, Inc.

This file is part of GAS, the GNU Assembler.

GAS is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2,
or (at your option) any later version.

GAS is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See
the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with GAS; see the file COPYING.  If not, write to the Free
Software Foundation, 59 Temple Place - Suite 330, Boston, MA
02111-1307, USA.  */

#include "as.h"
#include "subsegs.h"

enum {
  N_UNDF=0,
/*N_ABS=2,*/
/*N_TEXT=4,*/
/*N_DATA=6,*/
/*N_BSS=8,*/
  N_INDR=0xa,
/*N_COMM=0x12,*/
  N_SETA=0x14,
  N_SETT=0x16,
  N_SETD=0x18,
  N_SETB=0x1a,
/*N_SETV=0x1c,*/
  N_WARNING=0x1e,
/*N_FN=0x1f*/
  N_EXT=1,
  N_TYPE=0x1e,
/*N_STAB=0xe0,*/
};

static void obj_amiga_line (int);
static void obj_amiga_weak (int);
static void obj_amiga_section (int);
static char * obj_amiga_section_name (void);
static void s_custom_section(char const * secname);

const pseudo_typeS obj_pseudo_table[] =
{
  {"line", obj_amiga_line, 0},	/* source code line number */
  {"weak", obj_amiga_weak, 0},	/* mark symbol as weak.  */

  {"2byte", cons, 2},
  {"4byte", cons, 4},
  {"8byte", cons, 8},
  {"hidden", s_ignore, 0},
  {"local", s_ignore, 0},
  {"section", obj_amiga_section, 0},
  {"section.s", obj_amiga_section, 0},
  {"sect", obj_amiga_section, 0},
  {"sect.s", obj_amiga_section, 0},
  {"swbeg", s_ignore, 0},
  {"type", s_ignore, 0},

  /* other stuff */
  {"ABORT", s_abort, 0},

  {NULL, NULL, 0}		/* end sentinel */
};

static void s_custom_section(char const * secname)
{
  segT seg = subseg_new(secname, 0);

  if (!seg_info (seg)->stab_seen)
    {
      int flags;
      if (0 == strncmp(secname, ".gnu.lto", 8))
	flags = SEC_DEBUGGING | SEC_HAS_CONTENTS;
      else if (strncmp(secname, ".gnu.", 5) == 0 || strncmp(secname, ".text", 5) == 0 || strncmp(secname, ".rodata", 7) == 0)
	flags = SEC_ALLOC | SEC_LOAD | SEC_RELOC | SEC_CODE;
      else if (strncmp(secname, ".bss", 4) == 0)
	flags = SEC_ALLOC;
      else
	flags = SEC_ALLOC | SEC_LOAD | SEC_RELOC | SEC_DATA;
      bfd_set_section_flags (seg, flags);
      seg_info (seg)->stab_seen = 1;
      if (0 == strcmp(secname, ".text.main") || 0 == strcmp(secname, ".text.unlikely"))
	seg->name = xstrdup(".text");
      else
	seg->name = xstrdup(secname);
    }
}

void
obj_amiga_frob_symbol (
     symbolS *sym,
     int *punt ATTRIBUTE_UNUSED)
{
  sec_ptr sec = S_GET_SEGMENT (sym);
  unsigned int type = amiga_symbol (symbol_get_bfdsym (sym))->type;

#ifdef TE_AMIGA
  /* Hunk absolute definitions are public.  Keep private EQU, SET and
     structure offsets out of the file unless a relocation needs them.  */
  if (amiga_mot && sec == bfd_abs_section_ptr && !S_IS_EXTERNAL (sym)
      && !symbol_used_in_reloc_p (sym))
    {
#ifndef NO_LISTING
      if (listing & LISTING_SYMBOLS)
	listing_amiga_equate (sym);
#endif
      *punt = 1;
      return;
    }
#endif

  /* Only frob simple symbols this way right now.  */
  if (! (type & ~ (N_TYPE | N_EXT)))
    {
      if (type == (N_UNDF | N_EXT)
	  && sec == bfd_abs_section_ptr)
	{
	  sec = bfd_und_section_ptr;
	  S_SET_SEGMENT (sym, sec);
	}

      if ((type & N_TYPE) != N_INDR
	  && (type & N_TYPE) != N_SETA
	  && (type & N_TYPE) != N_SETT
	  && (type & N_TYPE) != N_SETD
	  && (type & N_TYPE) != N_SETB
	  && type != N_WARNING
	  && (sec == bfd_abs_section_ptr
	      || sec == bfd_und_section_ptr))
	return;
      if (symbol_get_bfdsym (sym)->flags & BSF_EXPORT)
	type |= N_EXT;

      switch (type & N_TYPE)
	{
	case N_SETA:
	case N_SETT:
	case N_SETD:
	case N_SETB:
	  /* Set the debugging flag for constructor symbols so that
	     BFD leaves them alone.  */
	  symbol_get_bfdsym (sym)->flags |= BSF_DEBUGGING;

	  /* You can't put a common symbol in a set.  The way a set
	     element works is that the symbol has a definition and a
	     name, and the linker adds the definition to the set of
	     that name.  That does not work for a common symbol,
	     because the linker can't tell which common symbol the
	     user means.  FIXME: Using as_bad here may be
	     inappropriate, since the user may want to force a
	     particular type without regard to the semantics of sets;
	     on the other hand, we certainly don't want anybody to be
	     mislead into thinking that their code will work.  */
	  if (S_IS_COMMON (sym))
	    as_bad (_("Attempt to put a common symbol into set %s"),
		    S_GET_NAME (sym));
	  /* Similarly, you can't put an undefined symbol in a set.  */
	  else if (! S_IS_DEFINED (sym))
	    as_bad (_("Attempt to put an undefined symbol into set %s"),
		    S_GET_NAME (sym));

	  break;
	case N_INDR:
	  /* Put indirect symbols in the indirect section.  */
	  S_SET_SEGMENT (sym, bfd_ind_section_ptr);
	  symbol_get_bfdsym (sym)->flags |= BSF_INDIRECT;
	  if (type & N_EXT)
	    {
	      symbol_get_bfdsym (sym)->flags |= BSF_EXPORT;
	      // symbol_get_bfdsym (sym)->flags &=~ BSF_LOCAL;
	    }
	  break;
	case N_WARNING:
	  /* Mark warning symbols.  */
	  symbol_get_bfdsym (sym)->flags |= BSF_WARNING;
	  break;
	}
    }
  else
    {
      symbol_get_bfdsym (sym)->flags |= BSF_DEBUGGING;
    }

  amiga_symbol (symbol_get_bfdsym (sym))->type = type;

  /* Double check weak symbols.  */
  if (S_IS_WEAK (sym))
    {
      if (S_IS_COMMON (sym))
	as_bad (_("Symbol `%s' can not be both weak and common"),
		S_GET_NAME (sym));
    }
}

void
obj_amiga_frob_file_before_fix ()
{
  /* Relocation processing may require knowing the VMAs of the sections.
     Since writing to a section will cause the BFD back end to compute the
     VMAs, fake it out here....  */
  bfd_byte b = 0;
  bool x = true;
  if (bfd_section_size (text_section) != 0)
    {
      x = bfd_set_section_contents (stdoutput, text_section, &b, (file_ptr) 0,
				    (bfd_size_type) 1);
    }
  else if (bfd_section_size (data_section) != 0)
    {
      x = bfd_set_section_contents (stdoutput, data_section, &b, (file_ptr) 0,
				    (bfd_size_type) 1);
    }
  gas_assert (x);
}

/* Get name of section.  */
static char *
obj_amiga_section_name ()
{
  char *name;

  SKIP_WHITESPACE ();
#ifdef TE_AMIGA
  if (amiga_mot && *input_line_pointer == '\'')
    {
      char *start = ++input_line_pointer;

      while (*input_line_pointer != '\''
	     && !is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
      name = xmemdup0 (start, input_line_pointer - start);
      if (*input_line_pointer == '\'')
	++input_line_pointer;
    }
  else
#endif
  if (*input_line_pointer == '"')
    {
      int dummy;

      name = demand_copy_C_string (&dummy);
      if (name == NULL)
	{
	  ignore_rest_of_line ();
	  return NULL;
	}
    }
  else
    {
      char *end = input_line_pointer;

      while (0 == strchr ("\n\t,; ", *end))
	end++;
      if (end == input_line_pointer)
	{
	  as_warn (_("missing name"));
	  ignore_rest_of_line ();
	  return NULL;
	}

      name = xmalloc (end - input_line_pointer + 1);
      memcpy (name, input_line_pointer, end - input_line_pointer);
      name[end - input_line_pointer] = '\0';
      input_line_pointer = end;
    }
  SKIP_WHITESPACE ();
  return name;
}


#ifdef TE_AMIGA
static void
amiga_select_section (const char *name, flagword flags, int memory)
{
  segT seg;

  /* Code preceding SECTION belongs to CODE.  Split it from an
     explicit .text before looking up the requested section.  */
  if ((!strcmp (name, ".text") || !strcmp (name, "CODE"))
      && !seg_info (text_section)->stab_seen
      && !bfd_get_section_by_name (stdoutput, "CODE")
      && seg_not_empty_p (text_section))
    bfd_rename_section (text_section, "CODE");
  seg = subseg_new (name, 0);
  if (seg_info (seg)->stab_seen)
    {
      flagword mask = SEC_CODE | SEC_DATA | SEC_LOAD;
      /* Hunk names need not be unique.  Reopen by name and type so
	 a DATA hunk and its BSS companion can use the same name.  */
      for (segT s = stdoutput->sections; s; s = s->next)
	if (!strcmp (name, segment_name (s)) && seg_info (s)
	    && seg_info (s)->stab_seen
	    && (bfd_section_flags (s) & mask) == (flags & mask))
	  {
	    /* A later declaration can constrain an unqualified hunk.
	       The attribute applies to all contributions to this hunk.  */
	    if (amiga_per_section (s)->attribute == MEMF_ANY)
	      amiga_per_section (s)->attribute = memory;
	    else if (memory != MEMF_ANY
		     && amiga_per_section (s)->attribute != memory)
	      as_bad (_("conflicting memory attributes for section '%s'"), name);
	    subseg_set (s, 0);
	    return;
	  }
      seg = subseg_force_new (name, 0);
    }
  /* Move a GNU placeholder only if a later section already has
     material.  Preserve the first hunk for absolute exports.  */
  if ((seg == text_section || seg == data_section || seg == bss_section)
      && !seg_not_empty_p (seg))
    for (segT next = seg->next; next; next = next->next)
      if (seg_info (next)
	  && (seg_info (next)->stab_seen || seg_not_empty_p (next)))
	{
	  bfd_section_list_remove (stdoutput, seg);
	  bfd_section_list_append (stdoutput, seg);
	  break;
	}
  if (!bfd_set_section_flags (seg, flags))
    as_bad (_("cannot set flags for section '%s'"), name);
  if (memory != MEMF_ANY)
    amiga_per_section (seg)->attribute = memory;
  seg_info (seg)->bss = flags == SEC_ALLOC;
  seg_info (seg)->stab_seen = 1;
}

void
obj_amiga_short_section (int index)
{
  static const char *const names[] =
    { "CODE", "DATA", "BSS", "CODE_C", "DATA_C", "BSS_C",
      "CODE_F", "DATA_F", "BSS_F" };
  static const flagword flags[] =
    { SEC_ALLOC | SEC_LOAD | SEC_RELOC | SEC_CODE,
      SEC_ALLOC | SEC_LOAD | SEC_RELOC | SEC_DATA, SEC_ALLOC };
  static const int memory[] = { MEMF_ANY, MEMF_CHIP, MEMF_FAST };

  /* Manx BSS name,size reserves bytes without changing the section
     used by the next statement.  Bare BSS remains a section switch.  */
  if (index == 2 && is_name_beginner (*input_line_pointer))
    {
      char *name;
      char delim = get_symbol_name (&name);
      if (delim == ',')
	{
	  segT saved = now_seg;
	  subsegT sub = now_subseg;
	  amiga_select_section (names[index], SEC_ALLOC, MEMF_ANY);
	  colon (name);
	  restore_line_pointer (delim);
	  ++input_line_pointer;
	  s_space (1);
	  subseg_set (saved, sub);
	  return;
	}
      restore_line_pointer (delim);
    }
  /* TEXT,TEXT repeats the type that the name implies.  */
  static const char *const types[] = { ",text", ",data", ",bss" };
  if (amiga_mot && index < 3)
    {
      size_t len = strlen (types[index]);
      if (!strncasecmp (input_line_pointer, types[index], len))
	input_line_pointer += len;
    }
  demand_empty_rest_of_line ();
  amiga_select_section (names[index], flags[index % 3], memory[index / 3]);
}

void
obj_amiga_module_name (int output)
{
  const char *name = obj_amiga_section_name ();

  if (!name || !*name)
    as_bad (_("missing %s name"), output ? "OUTPUT" : "IDNT");
  else
    {
      /* The output stream is already open.  Never redirect it.  */
      if (output)
	as_warn (_("ignoring OUTPUT name, use -o to choose the object file"));
      else
	AMIGA_DATA (stdoutput)->unit_name = name;
      demand_empty_rest_of_line ();
    }
}
#endif

static void obj_amiga_section(int push) {
	char const * name = obj_amiga_section_name();
	if (name == NULL)
		return;
#ifdef TE_AMIGA
	if (amiga_mot && *input_line_pointer != ',')
	  {
	    /* SECTION without a type still names an explicit code hunk.  */
	    demand_empty_rest_of_line ();
	    amiga_select_section (name, SEC_ALLOC | SEC_LOAD | SEC_RELOC
				  | SEC_CODE, MEMF_ANY);
	    return;
	  }
	if (amiga_mot)
	  {
	    char *kind;
	    char delim;
	    flagword flags = SEC_ALLOC;
	    int memory = MEMF_ANY;
	    size_t len;

	    ++input_line_pointer;
	    SKIP_WHITESPACE ();
	    delim = get_symbol_name (&kind);
	    len = strlen (kind);
	    if (len > 2 && kind[len - 2] == '_')
	      {
		switch (kind[len - 1])
		  {
		  case 'P': case 'p': len -= 2; break;
		  case 'C': case 'c': memory = MEMF_CHIP; break;
		  case 'F': case 'f': memory = MEMF_FAST; break;
		  }
		if (memory != MEMF_ANY)
		  len -= 2;
	      }
	    if (len == 4 && strncasecmp (kind, "code", len) == 0)
	      flags |= SEC_LOAD | SEC_RELOC | SEC_CODE;
	    else if (len == 4 && strncasecmp (kind, "data", len) == 0)
	      flags |= SEC_LOAD | SEC_RELOC | SEC_DATA;
	    else if (len != 3 || strncasecmp (kind, "bss", len) != 0)
	      {
		as_bad (_("unsupported Amiga section type '%s'"), kind);
		restore_line_pointer (delim);
		ignore_rest_of_line ();
		return;
	      }
	    restore_line_pointer (delim);
	    SKIP_WHITESPACE ();
	    if (*input_line_pointer == ',')
	      {
		++input_line_pointer;
		SKIP_WHITESPACE ();
		delim = get_symbol_name (&kind);
		if (!strcasecmp (kind, "chip"))
		  memory = MEMF_CHIP;
		else if (!strcasecmp (kind, "fast"))
		  memory = MEMF_FAST;
		else
		  {
		    as_bad (_("unsupported Amiga memory type '%s'"), kind);
		    restore_line_pointer (delim);
		    ignore_rest_of_line ();
		    return;
		  }
		restore_line_pointer (delim);
		SKIP_WHITESPACE ();
	      }
	    /* Text after a blank is a comment.  */
	    if (is_whitespace (input_line_pointer[-1]))
	      ignore_rest_of_line ();
	    else
	      demand_empty_rest_of_line ();
	    amiga_select_section (name, flags, memory);
	    return;
	  }
#endif
	ignore_rest_of_line ();
	--input_line_pointer;

	if (0 == strcmp(".rodata", name) || 0 == strcmp(".text", name) || 0 == strcmp(".text.startup", name))
	  s_text(push);
	else if (0 == strcmp(".data", name) || 0 == strcmp(".bss", name))
	  s_data(push);
	else
	  s_custom_section(name);

}

static void
obj_amiga_line (
     int ignore ATTRIBUTE_UNUSED)
{
  /* Assume delimiter is part of expression.
     BSD4.2 as fails with delightful bug, so we
     are not being incompatible here.  */
  new_logical_line ((char *) NULL, (int) (get_absolute_expression ()));
  demand_empty_rest_of_line ();
}				/* obj_amiga_line() */

/* Handle .weak.  This is a GNU extension.  */

static void
obj_amiga_weak (
     int ignore ATTRIBUTE_UNUSED)
{
  char *name;
  int c;
  symbolS *symbolP;

  do
    {
      c = get_symbol_name (&name);
      symbolP = symbol_find_or_make (name);
      restore_line_pointer (c);
      SKIP_WHITESPACE ();
      c = *input_line_pointer;
      S_SET_WEAK (symbolP);
      if (c == ',')
	{
	  input_line_pointer++;
	  SKIP_WHITESPACE ();
	  if (*input_line_pointer == '\n')
	    c = '\n';
	}
    }
  while (c == ',');
  demand_empty_rest_of_line ();
}
