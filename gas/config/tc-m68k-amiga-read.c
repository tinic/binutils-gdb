/* tc-m68k-amiga-read.c -- reader for the Motorola syntax of the Amiga
   Copyright (C) 2026 Free Software Foundation, Inc.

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

/* This file is included by tc-m68k.c.

   read.c calls amiga_parse_statement at the start of each statement.
   Labels, equates, macros, conditionals and data directives of the Amiga
   assemblers are parsed here.  Other directives keep their generic
   handlers.  */

#include <float.h>
#include "sb.h"
#include "macro.h"
#include "filenames.h"

static bool amiga_inciff (FILE *, long, bool);
static char *amiga_spelling (char *);
static const pseudo_typeS *amiga_find_directive (const char *);

/* Bind the label of this line to the current location, after a directive
   has aligned it.  */
static void
amiga_move_label (void)
{
  if (line_label == NULL)
    return;
  symbol_set_frag (line_label, frag_now);
  S_SET_VALUE (line_label, frag_now_fix ());
}

/* Drop the comment behind the operands, and the blanks that may follow a
   comma.  The operands then end at the end of the line, where the generic
   directives expect them to.  */
static void
amiga_trim_operands (void)
{
  char quote = 0;

  SKIP_ALL_WHITESPACE ();
  char *start = input_line_pointer, *out = start, *s;
  for (s = start; *s && *s != '\n'; ++s)
    {
      if (quote)
	{
	  if (amiga_native_phx && *s == '\\' && s[1] && s[1] != '\n')
	    *out++ = *s++;
	  else if (*s == quote)
	    quote = 0;
	}
      else if (*s == '\'' || *s == '"' || *s == '`')
	quote = *s;
      else if (is_whitespace (*s))
	{
	  if (out > start
	      && (out[-1] == ','
		  || ((out[-1] == '\'' || out[-1] == '"') && s[1] == ',')))
	    continue;
	  break;
	}
      *out++ = *s;
    }
  char *end = s + strcspn (s, "\n");
  if (end != out)
    {
      input_line_pointer = end - (out - start);
      memmove (input_line_pointer, start, out - start);
      input_line_pointer[-1] = ' ';
    }
}

/* Return the end of the name at P.  */
static char *
amiga_name_end (char *p)
{
  if (is_name_beginner (*p))
    ++p;
  while (is_part_of_name (*p))
    ++p;
  return p;
}

/* Find the text of the line at LINE.  Return its start, which is behind the
   header that some files have, and set *END behind the last character that
   is not part of a comment.  */
static char *
amiga_line_text (char *line, char **end)
{
  static const char bom[] = "\xef\xbb\xbf", editor[] = "\xf9\xfa\xf9\xfa";

  if (startswith (line, bom))
    line += strlen (bom);
  else if (startswith (line, editor))
    {
      /* Asm-One saves ten editor positions behind its signature.  Some text
	 exports keep only the signature.  */
      line += strlen (editor);
      if (*line == 0 || *line == '\xff')
	line += 40;
    }

  char *stop = line + strcspn (line, "\n");
  char *p = line;
  while (is_whitespace (*p))
    ++p;
  if (*p == '*' || *p == '#')
    stop = line;
  for (; p < stop; ++p)
    {
      char close = 0;
      if (*p == ';')
	{
	  stop = p;
	  break;
	}
      if (*p == '"' || *p == '\'' || *p == '`')
	close = *p;
      else if (*p == '<' && p > line
	       && (p[-1] == ',' || is_whitespace (p[-1]))
	       && !strchr ("<\"'", p[1]))
	/* A macro argument.  */
	close = '>';
      if (!close)
	continue;
      /* A quote without a partner is plain text.  */
      char *q = p + 1;
      while (q < stop && *q != close)
	q += amiga_native_phx && *q == '\\' && q + 1 < stop ? 2 : 1;
      if (q < stop)
	p = q;
    }
  /* Old text files can end with a SUB character.  */
  while (stop > line && (is_whitespace (stop[-1]) || stop[-1] == '\032'))
    --stop;
  *end = stop;
  return line;
}

/* Remove the comment of the next line of the input.  The text moves up to
   the end of the line, since the characters behind it must stay in
   place.  */
static void
amiga_clean_line (void)
{
  char *end;
  char *line = amiga_line_text (input_line_pointer, &end);
  char *stop = line + strcspn (line, "\n");

  if (stop != end)
    memmove (stop - (end - line), line, end - line);
  line = stop - (end - line);
  if (line != input_line_pointer)
    {
      input_line_pointer = line;
      line[-1] = '\n';
    }
}

/* Append the next line of the input to LINE without its comment.  */
static size_t
amiga_get_line (sb *line)
{
  size_t start = line->len;
  size_t more = get_macro_line_sb (line);
  char *text = sb_terminate (line) + start, *end;

  amiga_line_text (text, &end);
  line->len = end - line->ptr;
  sb_terminate (line);
  return more;
}

/* Conditional assembly.  */

struct amiga_cond
{
  struct amiga_cond *outer;
  const char *file, *else_file;
  unsigned int line, else_line;
  bool skip;			/* Not assembling this arm.  */
  bool dead;			/* No other arm can be assembled.  */
  bool else_seen;
  int nest;			/* The macro depth it belongs to.  */

  /* A condition that is only known after layout.  Its arms can hold an
     assertion, or one scalar of the same size each.  */
  bool pending;
  operatorT test;
  expressionS guard;
  expressionS first_value;
  int width;
  bool guard_used;
};

static struct amiga_cond *amiga_conds;

static bool
amiga_skipping (void)
{
  return amiga_conds && amiga_conds->skip;
}

static bool
amiga_test (operatorT test, offsetT value)
{
  switch (test)
    {
    case O_eq: return value == 0;
    case O_ne: return value != 0;
    case O_lt: return value < 0;
    case O_le: return value <= 0;
    case O_ge: return value >= 0;
    case O_gt: return value > 0;
    default: abort ();
    }
}

/* Switch the listing off for a skipped arm, or on again.  */
static void
amiga_list_cond (bool on)
{
#ifndef NO_LISTING
  if (LISTING_SKIP_COND ()
      && (!amiga_conds->outer || !amiga_conds->outer->skip))
    listing_list (on ? 1 : 2);
#endif
}

static struct amiga_cond *
amiga_open_cond (bool taken)
{
  struct amiga_cond *cond = XCNEW (struct amiga_cond);

  cond->outer = amiga_conds;
  cond->dead = amiga_skipping ();
  cond->skip = cond->dead || !taken;
  cond->file = as_where (&cond->line);
  cond->nest = macro_nest;
  amiga_conds = cond;
  if (cond->skip)
    amiga_list_cond (false);
  return cond;
}

static void
amiga_close_cond (void)
{
  struct amiga_cond *cond = amiga_conds;

  if (cond->skip)
    amiga_list_cond (true);
  amiga_conds = cond->outer;
  free (cond);
}

/* IF, IFEQ, IFNE, IFLT, IFLE, IFGE and IFGT.  */
static void
amiga_if (int test)
{
  expressionS value;
  int64_t low, high;
  bool pending = false;

  if (amiga_skipping ())
    {
      amiga_open_cond (false);
      ignore_rest_of_line ();
      return;
    }

  expression_and_evaluate (&value);
  if (value.X_op == O_absent || value.X_op == O_illegal)
    as_bad (_("non-constant expression in \".if\" statement"));
  else if (value.X_op != O_constant)
    {
      /* Decide now if every layout gives the same answer.  */
      if (amiga_expression_range (&value, &low, &high)
	  && (test == O_eq || test == O_ne
	      ? low > 0 || high < 0 || low == high
	      : amiga_test (test, low) == amiga_test (test, high)))
	value.X_add_number = low;
      else
	pending = true;
    }

  struct amiga_cond *cond
    = amiga_open_cond (pending || amiga_test (test, value.X_add_number));
  if (pending)
    {
      cond->pending = true;
      cond->guard = value;
      cond->test = test;
    }
  if (!is_end_of_stmt (*input_line_pointer))
    as_warn (_("ignoring text after the condition"));
  ignore_rest_of_line ();
}

/* IF1 and IF2.  Like vasm, model a single source pass and warn about the
   choice.  */
static void
amiga_if_pass (int pass)
{
  /* What ASM-One writes comes from its second pass.  */
  int assumed = amiga_asmone ? 2 : 1;
  if (!amiga_skipping ())
    as_warn (_("assuming pass %d for IF%d"), assumed, pass);
  amiga_open_cond (pass == assumed);
  ignore_rest_of_line ();
}

/* IFD and IFND.  */
static void
amiga_ifd (int negate)
{
  char *name;

  if (!is_name_beginner (*input_line_pointer))
    {
      as_bad (_("invalid identifier for \".ifdef\""));
      amiga_open_cond (false);
      ignore_rest_of_line ();
      return;
    }
  char c = get_symbol_name (&name);
  char *scoped = amiga_scope_label (name, 0);
  symbolS *sym = symbol_find (scoped);
  bool defined = (amiga_float_literal (scoped) != NULL
		  || (sym
		      && (S_IS_DEFINED (sym) || symbol_equated_p (sym))
		      && S_GET_SEGMENT (sym) != reg_section));
  restore_line_pointer (c);
  amiga_open_cond (defined != negate);
  demand_empty_rest_of_line ();
}

/* IFB and IFNB.  */
static void
amiga_ifb (int negate)
{
  amiga_open_cond ((is_end_of_stmt (*input_line_pointer) != 0) != negate);
  ignore_rest_of_line ();
}

/* Read one string of IFC, without its delimiters.  */
static char *
amiga_cond_string (int terminator, size_t *len)
{
  char *start = input_line_pointer, *out = start;

  if (*start == '\'' || *start == '"' || *start == '<')
    {
      char end = *start == '<' ? '>' : *start;
      ++start;
      ++out;
      ++input_line_pointer;
      while (!is_end_of_stmt (*input_line_pointer))
	{
	  if (*input_line_pointer == end)
	    {
	      ++input_line_pointer;
	      if (end == '>' || *input_line_pointer != end)
		break;
	    }
	  *out++ = *input_line_pointer++;
	}
      SKIP_ALL_WHITESPACE ();
    }
  else
    {
      while (*input_line_pointer != terminator
	     && !is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
      out = input_line_pointer;
      while (out > start && is_whitespace (out[-1]))
	--out;
    }
  *len = out - start;
  return start;
}

/* IFC and IFNC.  */
static void
amiga_ifc (int negate)
{
  size_t len1, len2;
  char *s1 = amiga_cond_string (',', &len1);

  if (*input_line_pointer != ',')
    as_bad (_("bad format for ifc or ifnc"));
  else
    ++input_line_pointer;
  char *s2 = amiga_cond_string (0, &len2);
  amiga_open_cond ((len1 == len2 && !memcmp (s1, s2, len1)) != negate);
  demand_empty_rest_of_line ();
}

static void
amiga_else (int unused ATTRIBUTE_UNUSED)
{
  struct amiga_cond *cond = amiga_conds;

  if (!cond)
    as_bad (_("\".else\" without matching \".if\""));
  else if (cond->else_seen)
    {
      as_bad (_("duplicate \".else\""));
      as_bad_where (cond->else_file, cond->else_line,
		    _("here is the previous \".else\""));
      as_bad_where (cond->file, cond->line,
		    _("here is the previous \".if\""));
    }
  else
    {
      cond->else_file = as_where (&cond->else_line);
      cond->skip = !cond->width && (cond->dead || !cond->skip);
      cond->else_seen = true;
      amiga_list_cond (!cond->skip);
    }
  ignore_rest_of_line ();
}

/* ELSEIF and ELIF.  Without a condition they are the same as ELSE.  */
static void
amiga_elseif (int unused ATTRIBUTE_UNUSED)
{
  struct amiga_cond *cond = amiga_conds;
  expressionS value;

  if (!cond || cond->else_seen || is_end_of_stmt (*input_line_pointer))
    {
      amiga_else (0);
      return;
    }
  cond->else_file = as_where (&cond->else_line);
  cond->dead |= !cond->skip;
  cond->skip = cond->dead;
  if (!cond->skip)
    {
      expression_and_evaluate (&value);
      if (value.X_op != O_constant)
	as_bad (_("non-constant expression in \".elseif\" statement"));
      cond->skip = value.X_add_number == 0;
    }
  amiga_list_cond (!cond->skip);
  ignore_rest_of_line ();
}

static void
amiga_endc (int unused ATTRIBUTE_UNUSED)
{
  if (!amiga_conds)
    as_bad (_("\".endif\" without \".if\""));
  else
    amiga_close_cond ();
  ignore_rest_of_line ();
}

/* Report a conditional that the source does not close.  */
static void
amiga_finish_conds (void)
{
  struct amiga_cond *cond = amiga_conds;

  if (!cond)
    return;
  as_bad (_("end of file inside conditional"));
  as_bad_where (cond->file, cond->line,
		_("here is the start of the unterminated conditional"));
  if (cond->else_seen)
    as_bad_where (cond->else_file, cond->else_line,
		  _("here is the \"else\" of the unterminated conditional"));
}

/* While a condition is pending, check that the statement at S does not
   affect the layout.  WORD is false if the line starts with a label or
   anything else that is not a directive or an instruction.  */
static void
amiga_check_pending (const char *s, bool word)
{
  struct amiga_cond *cond = amiga_conds;
  size_t len = word ? strcspn (s, " \t\r\n") : 0;
  bool allowed;
#define IS(NAME) (len == sizeof (NAME) - 1 && !strncasecmp (s, NAME, len))

  if (!cond || !cond->pending)
    return;
  bool other = IS ("else") || IS ("elif") || IS ("elseif");
  bool end = IS ("endif") || IS ("endc");
  if (cond->guard_used)
    allowed = end;
  else if (cond->width && !cond->else_seen)
    allowed = other;
  else
    allowed = ((!cond->width && IS ("fail"))
	       || (len == 4 && !strncasecmp (s, "dc.", 3)
		   && strchr ("bBwWlL", s[3])));
#undef IS
  if (allowed)
    return;
  /* An ELSE or another ending with nothing usable before it is a fault of
     the condition, a directive is one of the arm.  */
  if (other || end || !word)
    as_bad_where (cond->file, cond->line,
		  _("non-constant expression in \".if\" statement"));
  else
    as_bad (_("`%.*s' cannot depend on an \".if\" condition that is"
	      " not known yet"), (int) len, s);
  cond->pending = false;
  cond->width = 0;
}

/* Assertions and data that wait for the layout.  */

struct amiga_late
{
  struct amiga_late *next;
  const char *file;
  unsigned int line;
  operatorT test;
  expressionS condition;
  char *message;		/* For FAIL.  */
  expressionS yes, no;		/* For data.  */
  char *where;
  int width;
};

static struct amiga_late *amiga_lates;

static struct amiga_late *
amiga_defer (struct amiga_cond *cond)
{
  struct amiga_late *late = XCNEW (struct amiga_late);

  late->file = as_where (&late->line);
  late->test = cond->test;
  late->condition = cond->guard;
  late->next = amiga_lates;
  amiga_lates = late;
  cond->guard_used = true;
  return late;
}

static void
amiga_fail (int unused ATTRIBUTE_UNUSED)
{
  int len = strcspn (input_line_pointer, "\n");

  if (amiga_conds && amiga_conds->pending)
    amiga_defer (amiga_conds)->message = xstrndup (input_line_pointer, len);
  else
    as_bad (_("FAIL: %.*s"), len, input_line_pointer);
  ignore_rest_of_line ();
}

/* Take the operand of DC in an arm of a pending condition.  Reserve the
   bytes only after both alternatives have been checked.  */
static bool
amiga_pending_data (int width)
{
  struct amiga_cond *cond = amiga_conds;
  expressionS value;

  if (!cond || !cond->pending)
    return false;
  if (now_seg == absolute_section || seg_info (now_seg)->bss
      || (cond->width && cond->width != width))
    {
      as_bad (_("conditional data requires equal widths in an initialized section"));
      ignore_rest_of_line ();
      return true;
    }
  char *start = input_line_pointer;
  expression (&value);
  if (width == 1 && (*start == '\'' || *start == '"')
      && (input_line_pointer - start < 3 || start[2] != *start))
    as_bad (_("conditional DC.B requires a single byte"));
  demand_empty_rest_of_line ();
  if (!cond->else_seen)
    {
      cond->first_value = value;
      cond->width = width;
      return true;
    }
  struct amiga_late *late = amiga_defer (cond);
  late->file = cond->file;
  late->line = cond->line;
  late->yes = cond->first_value;
  late->no = value;
  late->width = width;
  late->where = frag_more (width);
  memset (late->where, 0, width);
  return true;
}

/* Finish the deferred assertions and data once addresses are known.  */
void
amiga_resolve_late (void)
{
  while (amiga_lates)
    {
      struct amiga_late *late = amiga_lates;
      amiga_lates = late->next;
      if (!resolve_expression (&late->condition)
	  || late->condition.X_op != O_constant)
	as_bad_where (late->file, late->line, late->message
		      ? _("unresolved condition guarding FAIL")
		      : _("unresolved conditional data expression"));
      else
	{
	  bool taken = amiga_test (late->test, late->condition.X_add_number);
	  expressionS *value = taken ? &late->yes : &late->no;
	  if (late->message)
	    {
	      if (taken)
		as_bad_where (late->file, late->line, "%s", late->message);
	    }
	  else if (!resolve_expression (value) || value->X_op != O_constant)
	    as_bad_where (late->file, late->line,
			  _("conditional data must be absolute"));
	  else if ((int64_t) value->X_add_number
		   < -(INT64_C (1) << (8 * late->width - 1))
		   || (int64_t) value->X_add_number
		   >= (INT64_C (1) << (8 * late->width)))
	    as_bad_where (late->file, late->line,
			  _("conditional data value out of range"));
	  else
	    md_number_to_chars (late->where, value->X_add_number, late->width);
	}
      free (late->message);
      free (late);
    }
}

/* Macros.  Arguments are positional, \1 to \9 and \a to \z, and \0 is the
   size qualifier of the call.  */

struct amiga_macro
{
  char *name;
  struct amiga_macro *other;	/* The same name in another case.  */
  sb body;
};

struct amiga_call
{
  struct amiga_call *outer;
  valueT saved_carg;
  char *size;
  char **args;
  size_t count;
};

/* The keys are in lower case.  */
static htab_t amiga_macros;
static struct amiga_call *amiga_calls;

static char *
amiga_lower (const char *name)
{
  char *key = xstrdup (name);

  for (char *p = key; *p; ++p)
    *p = TOLOWER (*p);
  return key;
}

/* Find the macro that NAME calls.  Names that differ only in case can be
   separate macros.  The exact spelling comes first.  Unless EXACT, another
   spelling finds the latest of them, but does not hide a machine
   instruction, as with a macro Move that uses MOVE.  */
static struct amiga_macro *
amiga_find_macro (const char *name, bool exact)
{
  if (!amiga_macros)
    return NULL;
  char *key = amiga_lower (name);
  struct amiga_macro *head = str_hash_find (amiga_macros, key);
  struct amiga_macro *found = head;
  while (found && strcmp (found->name, name))
    found = found->other;
  if (!found && head && !exact && !amiga_is_instruction (key))
    found = head;
  free (key);
  return found;
}

static void
amiga_remove_macro (struct amiga_macro *macro)
{
  char *key = amiga_lower (macro->name);
  struct amiga_macro *head = str_hash_find (amiga_macros, key);

  if (head != macro)
    {
      while (head->other != macro)
	head = head->other;
      head->other = macro->other;
    }
  else if (macro->other)
    str_hash_insert (amiga_macros, notes_strdup (key), macro->other, 1);
  else
    str_hash_delete (amiga_macros, key);
  free (key);
  sb_kill (&macro->body);
  free (macro->name);
  free (macro);
}

/* Read a line of a macro.  Asm-One permits a column-one label on ENDM.
   vasm discards it with the directive, so flag the lost label.  */
static size_t
amiga_macro_line (sb *line)
{
  size_t start = line->len;
  size_t more = amiga_get_line (line);
  char *s = line->ptr + start, *p = s;

  if (is_name_beginner (*p))
    {
      char *end = p = amiga_name_end (p);
      while (is_whitespace (*p))
	++p;
      if (p != end && !strncasecmp (p, "endm", 4)
	  && (!p[4] || is_whitespace (p[4])))
	{
	  as_warn (_("ignoring label on %s"), "ENDM");
	  memset (s, ' ', end - s);
	}
    }
  return more;
}

/* Read the body of the macro NAME.  */
static void
amiga_define_macro (const char *name)
{
  const char *file;
  unsigned int line;
  struct amiga_macro *macro = XCNEW (struct amiga_macro);

  file = as_where (&line);
  macro->name = xstrdup (name);
  sb_new (&macro->body);
  input_line_pointer += strcspn (input_line_pointer, "\n");
  if (!buffer_and_nest ("MACRO", "ENDM", &macro->body, amiga_macro_line))
    {
      as_bad_where (file, line,
		    _("unexpected end of file in macro `%s' definition"), name);
      return;
    }
  if (!*name)
    {
      as_bad_where (file, line, _("Missing macro name"));
      return;
    }
  if (!amiga_macros)
    amiga_macros = str_htab_create ();
  struct amiga_macro *same = amiga_find_macro (name, true);
  if (same)
    {
      as_warn (_("redefining macro `%s'"), name);
      amiga_remove_macro (same);
    }
  char *key = amiga_lower (name);
  macro->other = str_hash_find (amiga_macros, key);
  str_hash_insert (amiga_macros, notes_strdup (key), macro, 1);
  free (key);
}

/* The form "MACRO name".  Older PhxAss sources also have MACRO<name>.  */
static void
amiga_macro (int unused ATTRIBUTE_UNUSED)
{
  bool angle = *input_line_pointer == '<';

  if (angle)
    ++input_line_pointer;
  char *end = amiga_name_end (input_line_pointer);
  if (angle && *end != '>')
    as_bad (_("missing `>' after macro name"));
  char *name = xmemdup0 (input_line_pointer, end - input_line_pointer);
  amiga_define_macro (name);
  free (name);
}

static void
amiga_purgem (int unused ATTRIBUTE_UNUSED)
{
  while (is_name_beginner (*input_line_pointer))
    {
      char *name;
      char c = get_symbol_name (&name);
      struct amiga_macro *macro = amiga_find_macro (name, false);
      if (macro)
	amiga_remove_macro (macro);
      else
	as_warn (_("Attempt to purge non-existing macro `%s'"), name);
      restore_line_pointer (c);
      if (*input_line_pointer != ',')
	break;
      ++input_line_pointer;
    }
  demand_empty_rest_of_line ();
}

/* IFMACROD and IFMACROND test the original spelling.  */
static void
amiga_ifmacro (int negate)
{
  char *name;
  char c = get_symbol_name (&name);
  bool defined = amiga_find_macro (name, true) != NULL;

  restore_line_pointer (c);
  amiga_open_cond (defined != negate);
  demand_empty_rest_of_line ();
}

/* Read the macro argument at P into OUT and return its end.  */
static const char *
amiga_macro_argument (const char *p, sb *out)
{
  if (*p == '<')
    {
      char quote = 0;
      ++p;
      while (*p && *p != '\n')
	{
	  char ch = *p++;
	  /* A quoted string may itself contain > characters.  An unmatched
	     apostrophe can be literal text.  */
	  if (quote)
	    quote = ch == quote ? 0 : quote;
	  else if ((ch == '"' || ch == '\'' || ch == '`')
		   && memchr (p, ch, strcspn (p, "\n")))
	    quote = ch;
	  else if (ch == '>')
	    {
	      if (*p != '>')
		{
		  /* Text after the closing bracket is dropped by Devpac and
		     joined to the argument by PhxAss.  */
		  for (; *p && *p != '\n' && *p != ','
		       && !is_whitespace (*p); ++p)
		    if (amiga_native_phx)
		      sb_add_char (out, *p);
		  return p;
		}
	      /* A doubled > is part of the argument.  Devpac stores one
		 character for it and PhxAss stores both.  */
	      ++p;
	      if (amiga_native_phx)
		sb_add_char (out, '>');
	    }
	  sb_add_char (out, ch);
	}
      /* The line end closes the argument.  Drop the blank that a carriage
	 return leaves there.  */
      while (out->len && is_whitespace (out->ptr[out->len - 1]))
	--out->len;
      return p;
    }

  /* Commas and blanks inside brackets belong to the argument.  */
  sb open;
  sb_new (&open);
  while (*p && *p != '\n' && (open.len || (!is_whitespace (*p) && *p != ',')))
    {
      char ch = *p++;
      sb_add_char (out, ch);
      if (ch == '"' || ch == '\'')
	{
	  while (*p && *p != '\n' && *p != ch)
	    sb_add_char (out, *p++);
	  if (*p == ch)
	    sb_add_char (out, *p++);
	}
      else if (ch == '(' || ch == '[')
	sb_add_char (&open, ch == '(' ? ')' : ']');
      else if (open.len && ch == open.ptr[open.len - 1])
	--open.len;
    }
  sb_kill (&open);
  return p;
}

/* Expand the body of MACRO for the arguments in CALL.  */
static void
amiga_expand_macro (const struct amiga_macro *macro,
		    const struct amiga_call *call, sb *out)
{
  static unsigned int serial;
  const char *p = macro->body.ptr, *end = p + macro->body.len;
  char number[32];
  char quote = 0;

  while (p < end)
    {
      if (is_name_beginner (*p) && !quote)
	{
	  const char *name = p++;
	  while (p < end && is_part_of_name (*p))
	    ++p;
	  if (p - name == 4 && !memcmp (name, "NARG", 4))
	    {
	      sprintf (number, "%lu", (unsigned long) call->count);
	      sb_add_string (out, number);
	    }
	  else
	    sb_add_buffer (out, name, p - name);
	  continue;
	}
      if (*p == '\n')
	quote = 0;
      else if (quote ? *p == quote : *p == '"' || *p == '\'')
	quote = quote ? 0 : *p;
      if (*p != '\\' || p + 1 == end)
	{
	  sb_add_char (out, *p++);
	  continue;
	}

      char ch = *++p;
      if (ch == '@')
	{
	  /* A unique suffix can also start a symbol.  */
	  sprintf (number, "_%u", serial);
	  sb_add_string (out, number);
	  ++p;
	}
      else if (ch == '#')
	{
	  sprintf (number, "%lu", (unsigned long) call->count);
	  sb_add_string (out, number);
	  ++p;
	}
      else if (ch == '?' && p + 1 < end && ISDIGIT (p[1]))
	{
	  /* \?1 is the length of the first argument as written, with its
	     quotes.  The size qualifier always counts as one.  */
	  size_t n = p[1] - '0';
	  sprintf (number, "%lu", (unsigned long)
		   (n == 0 ? 1 : n <= call->count
		    ? strlen (call->args[n - 1]) : 0));
	  sb_add_string (out, number);
	  p += 2;
	}
      else if (end - p >= 7 && !memcmp (p, "<REPTN>", 7))
	{
	  sprintf (number, "%" PRId64,
		   (int64_t) S_GET_VALUE (symbol_find ("REPTN")));
	  sb_add_string (out, number);
	  p += 7;
	}
      else if (ISALNUM (ch))
	{
	  size_t n = ISDIGIT (ch) ? ch - '0' : TOLOWER (ch) - 'a' + 10;
	  ++p;
	  if (n == 0)
	    sb_add_string (out, call->size);
	  else if (n <= call->count)
	    sb_add_string (out, call->args[n - 1]);
	  else if (n >= 10 && quote && !amiga_native_phx)
	    sb_add_char (out, ch);
	}
      else
	/* The selectors \. \+ \- and \<symbol> are expanded when the line
	   is read.  */
	sb_add_char (out, '\\');
    }
  if (out->len == 0 || out->ptr[out->len - 1] != '\n')
    sb_add_char (out, '\n');
  ++serial;
}

/* Call MACRO.  P points behind its name.  */
static void
amiga_call_macro (const struct amiga_macro *macro, const char *p)
{
  struct amiga_call *call = XCNEW (struct amiga_call);
  symbolS *carg = symbol_find ("CARG");
  size_t room = 0;
  sb text;

  sb_new (&text);
  call->outer = amiga_calls;
  call->saved_carg = S_GET_VALUE (carg);
  S_SET_VALUE (carg, 1);

  if (*p == '.')
    p = amiga_macro_argument (p + 1, &text);
  /* A missing size qualifier defaults to word.  */
  call->size = xstrdup (text.len ? sb_terminate (&text)
			: amiga_native_phx || amiga_genam ? "W" : "w");
  if (amiga_native_phx && text.len == 1)
    *call->size = TOUPPER (*call->size);

  while (is_whitespace (*p))
    ++p;
  /* An empty argument still counts.  */
  while (*p && *p != '\n')
    {
      sb_reset (&text);
      p = amiga_macro_argument (p, &text);
      if (call->count == room)
	call->args = XRESIZEVEC (char *, call->args, room += 16);
      call->args[call->count++] = xstrdup (sb_terminate (&text));
      if (*p != ',')
	break;
      ++p;
      while (is_whitespace (*p))
	++p;
    }

  sb_reset (&text);
  amiga_expand_macro (macro, call, &text);
  amiga_calls = call;
  ignore_rest_of_line ();
  input_scrub_insert_sb (&text, expanding_macro);
  sb_kill (&text);
}

/* The end of a macro expansion.  */
void
amiga_macro_end (void)
{
  struct amiga_call *call = amiga_calls;

  if (!call)
    return;
  /* A macro can open a conditional that its caller closes.  */
  for (struct amiga_cond *cond = amiga_conds;
       cond && cond->nest >= macro_nest; cond = cond->outer)
    cond->nest = macro_nest - 1;
  S_SET_VALUE (symbol_find ("CARG"), call->saved_carg);
  amiga_calls = call->outer;
  for (size_t i = 0; i < call->count; ++i)
    free (call->args[i]);
  free (call->args);
  free (call->size);
  free (call);
}

static void
amiga_mexit (int unused ATTRIBUTE_UNUSED)
{
  while (macro_nest && amiga_conds && amiga_conds->nest >= macro_nest)
    amiga_close_cond ();
  s_mexit (0);
}

/* CMEXIT N: leave the macro if at least N macros are open.  */
static void
amiga_cmexit (int unused ATTRIBUTE_UNUSED)
{
  offsetT limit = get_absolute_expression (), depth = 0;

  demand_empty_rest_of_line ();
  for (struct amiga_call *call = amiga_calls; call; call = call->outer)
    ++depth;
  if (!depth)
    as_bad (_("CMEXIT outside of a macro"));
  else if (depth >= limit)
    amiga_mexit (0);
}

/* TEXT: the lines up to ETEXT, each with a zero byte at the end.  Between
   two | the characters are digits, stored as their values.  */
static void
amiga_text_block (int unused ATTRIBUTE_UNUSED)
{
  bool digits = false;
  sb line;

  ignore_rest_of_line ();
  sb_new (&line);
  while (get_macro_line_sb (&line))
    {
      const char *p = sb_terminate (&line), *end = p + line.len;
      const char *word = p + strspn (p, " \t");
      while (end > p && (end[-1] == '\n' || end[-1] == '\r'))
	--end;
      if (!strncasecmp (word, "etext", 5)
	  && (is_end_of_stmt (word[5]) || is_whitespace (word[5])))
	{
	  sb_kill (&line);
	  return;
	}
      for (; p < end; ++p)
	if (*p == '|')
	  digits = !digits;
	else
	  FRAG_APPEND_1_CHAR (digits ? *p - '0' : *p);
      FRAG_APPEND_1_CHAR (0);
      sb_reset (&line);
    }
  sb_kill (&line);
  as_bad (_("%s without %s"), "TEXT", "ETEXT");
}

/* The argument that CARG selects.  \+ and \- also step CARG.  */
static const char *
amiga_current_argument (char selector)
{
  symbolS *carg = symbol_find ("CARG");
  valueT n = S_GET_VALUE (carg);

  if (selector != '.')
    S_SET_VALUE (carg, selector == '+' ? n + 1 : n - 1);
  return n && n <= amiga_calls->count ? amiga_calls->args[n - 1] : "";
}

/* Expand the selectors of the current argument and \<symbol> in a line of
   a macro.  SET can change them between two uses in one macro, so this
   waits until the line is read.  Return true if the line was replaced.  */
static bool
amiga_expand_line (void)
{
  char *line = input_line_pointer;
  char *end = line + strcspn (line, "\n");
  char *start = line;
  sb out;

  if (*end != '\n' || !memchr (line, '\\', end - line))
    return false;

  sb_new (&out);
  for (char *p = line; p + 1 < end; ++p)
    if (*p == '\\' && amiga_calls
	&& (p[1] == '.' || p[1] == '+' || p[1] == '-'))
      {
	sb_add_buffer (&out, start, p - start);
	sb_add_string (&out, amiga_current_argument (p[1]));
	start = p + 2;
	++p;
      }
    else if (*p == '\\' && p[1] == '<' && !amiga_skipping ())
      {
	char *name = p + 2;
	bool hex = *name == '$';
	if (hex)
	  ++name;
	char *close = memchr (name, '>', end - name);
	if (!close)
	  {
	    as_bad (_("unterminated numeric macro substitution"));
	    break;
	  }
	*close = 0;
	symbolS *sym = symbol_find (amiga_scope_label (name, 0));
	*close = '>';
	if (!sym || S_GET_SEGMENT (sym) != absolute_section)
	  {
	    as_bad (_("expected absolute symbol in numeric macro substitution"));
	    break;
	  }
	char number[16];
	snprintf (number, sizeof number, hex ? "%X" : "%u",
		  (unsigned int) S_GET_VALUE (sym));
	sb_add_buffer (&out, start, p - start);
	sb_add_string (&out, number);
	start = close + 1;
	p = close;
      }

  bool changed = start != line;
  if (changed)
    {
      unsigned int number;
      const char *file = as_where (&number);
      sb_add_buffer (&out, start, end + 1 - start);
      input_line_pointer = end + 1;
      input_scrub_insert_sb (&out, expanding_none);
      /* The new text is read as another line.  */
      new_logical_line (file, number - 1);
    }
  sb_kill (&out);
  return changed;
}

/* REPT sets REPTN to the number of the repetition.  */
static void
amiga_rept (int unused ATTRIBUTE_UNUSED)
{
  size_t count = get_absolute_expression ();
  int64_t outer = S_GET_VALUE (symbol_find ("REPTN"));
  char number[48];
  unsigned int line;
  const char *file = as_where_top (&line);
  sb body, text;

  demand_empty_rest_of_line ();
  --input_line_pointer;
  sb_new (&body);
  if (!buffer_and_nest ("REPT", "ENDR", &body, amiga_get_line))
    {
      as_bad (_("%s without %s"), "REPT", "ENDR");
      sb_kill (&body);
      return;
    }
  sb_terminate (&body);
  if (count > 0x7fffffff / (body.len + sizeof number))
    {
      as_bad_where (file, line, _("excessive count %zu for %s - ignored"),
		    count, "REPT");
      count = 1;
    }

  sb_build (&text, count * (body.len + 16));
  for (size_t n = 0; n < count; ++n)
    {
      /* A SET also reaches the macros that the body calls.  */
      sprintf (number, "REPTN SET %zu\n", n);
      sb_add_string (&text, number);
      /* Inside a macro \+ selects an argument.  Elsewhere it is the number
	 of the repetition.  */
      sprintf (number, "%zu", n);
      const char *p = body.ptr, *plus;
      while (!amiga_calls && (plus = strstr (p, "\\+")) != NULL)
	{
	  sb_add_buffer (&text, p, plus - p);
	  sb_add_string (&text, number);
	  p = plus + 2;
	}
      sb_add_string (&text, p);
    }
  if (count)
    {
      sprintf (number, "REPTN SET %" PRId64 "\n", outer);
      sb_add_string (&text, number);
    }
  sb_kill (&body);
  input_scrub_insert_sb (&text, expanding_repeat);
  sb_kill (&text);
}

#define HEX_DIGITS "0123456789abcdefABCDEF"

/* Equates.  */

/* Decimal literals of equates, for conversion at the precision of each use.
   Integer symbol values cannot hold an extended precision operand.  */
static htab_t amiga_floats;

static const char *
amiga_float_literal (const char *name)
{
  return amiga_floats ? str_hash_find (amiga_floats, name) : NULL;
}

/* Floating-point expressions.  The other expressions of gas are integers.
   Like the Amiga assemblers, calculate in double precision.  */
struct amiga_float_parser
{
  const char *p;
  int depth;
  /* Whether there was an operator, a parenthesis or a symbol, whether there
     was a floating-point number, whether a quotient isn't an integer, and
     whether something has no value yet.  */
  bool compound, floating, inexact, unknown;
};

/* Where a floating-point expression is.  */
enum amiga_float_use
{
  /* In data.  All but plain numbers need amiga_float_expression.  */
  AMIGA_FLOAT_DATA,
  /* In an instruction, where gas can deal with integers itself.  */
  AMIGA_FLOAT_IMMEDIATE,
  /* In an equate, where 7/2 is an integer.  */
  AMIGA_FLOAT_EQU
};

static bool amiga_float_sum (struct amiga_float_parser *, double *);

static void
amiga_float_blanks (struct amiga_float_parser *f)
{
  while (is_whitespace (*f->p))
    ++f->p;
}

/* A number, a symbol, or an expression in parentheses.  */
static bool
amiga_float_operand (struct amiga_float_parser *f, double *value)
{
  char c = *f->p;
  int base = c == '$' ? 16 : c == '%' ? 2 : c == '@' ? 8 : 0;
  char *end;

  if (c == '(')
    {
      f->compound = true;
      ++f->p;
      if (!amiga_float_sum (f, value) || *f->p != ')')
	return false;
      ++f->p;
    }
  else if (base)
    {
      if (hex_value (f->p[1]) >= (unsigned) base)
	return false;
      *value = strtoull (f->p + 1, &end, base);
      f->p = end;
    }
  else if (ISDIGIT (c) || c == '.')
    {
      const char *digits = f->p + strspn (f->p, "0123456789");
      if (c == '0' && TOLOWER (f->p[1]) == 'x')
	return false;
      *value = strtod (f->p, &end);
      if (end == f->p)
	return false;
      if (end != digits)
	f->floating = true;
      f->p = end;
    }
  else if (is_name_beginner (c))
    {
      const char *start = f->p;
      while (is_part_of_name (*f->p))
	++f->p;
      f->compound = true;
      char *name = xmemdup0 (start, f->p - start);
      const char *scoped = amiga_scope_label (name, 0);
      const char *literal = amiga_float_literal (scoped);
      symbolS *sym = literal ? NULL : symbol_find (scoped);
      free (name);
      if (literal)
	{
	  *value = strtod (literal, NULL);
	  f->floating = true;
	}
      else if (sym && S_GET_SEGMENT (sym) == absolute_section
	       && symbol_constant_p (sym))
	*value = (offsetT) S_GET_VALUE (sym);
      else
	{
	  *value = 1;
	  f->unknown = true;
	}
    }
  else
    return false;
  amiga_float_blanks (f);
  return !is_part_of_name (*f->p);
}

static bool
amiga_float_unary (struct amiga_float_parser *f, double *value)
{
  bool negative = false;

  /* Each parenthesis is a recursion.  */
  if (++f->depth > 100)
    return false;
  for (amiga_float_blanks (f); *f->p == '-' || *f->p == '+';
       amiga_float_blanks (f))
    negative ^= *f->p++ == '-';
  if (!amiga_float_operand (f, value))
    return false;
  if (negative)
    *value = -*value;
  --f->depth;
  return true;
}

/* ASM-One's power, with an integer as the exponent.  */
static bool
amiga_float_power (struct amiga_float_parser *f, double *value)
{
  double right;

  if (!amiga_float_unary (f, value))
    return false;
  while (amiga_asmone && *f->p == '^')
    {
      ++f->p;
      f->compound = true;
      if (!amiga_float_unary (f, &right)
	  || !(right > -INT_MAX && right < INT_MAX)
	  || right != (int) right)
	return false;
      double power = 1, base = *value;
      for (int n = abs ((int) right); n; n >>= 1, base *= base)
	if (n & 1)
	  power *= base;
      *value = right < 0 ? 1 / power : power;
    }
  return true;
}

static bool
amiga_float_product (struct amiga_float_parser *f, double *value)
{
  double right;

  if (!amiga_float_power (f, value))
    return false;
  while (*f->p == '*' || *f->p == '/')
    {
      char operator = *f->p++;
      f->compound = true;
      if (!amiga_float_power (f, &right))
	return false;
      if (operator == '*')
	*value *= right;
      else if (right == 0)
	f->unknown = true;
      else
	{
	  *value /= right;
	  /* Larger values have no fraction.  */
	  if (*value > -0x1p53 && *value < 0x1p53
	      && *value != (int64_t) *value)
	    f->inexact = true;
	}
    }
  return true;
}

static bool
amiga_float_sum (struct amiga_float_parser *f, double *value)
{
  double right;

  if (!amiga_float_product (f, value))
    return false;
  while (*f->p == '+' || *f->p == '-')
    {
      char operator = *f->p++;
      f->compound = true;
      if (!amiga_float_product (f, &right))
	return false;
      *value += operator == '-' ? -right : right;
    }
  return true;
}

/* If TEXT is a floating-point expression, write its value to LITERAL as a
   decimal number with more digits than an extended number has.  Return -1
   if the value isn't known.  */
static int
amiga_float_expression (const char *text, enum amiga_float_use use,
			char literal[64])
{
  struct amiga_float_parser f = { .p = text };
  double value;

  if (!amiga_float_sum (&f, &value) || *f.p || f.unknown)
    return f.compound && f.floating ? -1 : 0;
  if (use == AMIGA_FLOAT_EQU
      ? !f.floating
      : (!f.compound
	 || (use == AMIGA_FLOAT_IMMEDIATE && !f.floating && !f.inexact)))
    return 0;
  /* Too large, or not a number.  */
  if (!(value >= -DBL_MAX && value <= DBL_MAX))
    return -1;
  snprintf (literal, 64, "%.30e", value);
  return 1;
}

/* Define NAME as the number that follows.  SET allows another value
   later.  */
static void
amiga_float_equ (const char *name, bool set)
{
  char bytes[16], literal[64];
  char *start = input_line_pointer;
  int len;

  /* The operand ends the line.  */
  char *stop = start + strcspn (start, "\n");
  char saved = *stop;
  *stop = 0;
  bool compound = (amiga_float_expression (start, AMIGA_FLOAT_DATA, literal)
		   > 0);
  *stop = saved;
  if (compound)
    start = input_line_pointer = literal;
  if (md_atof ('x', bytes, &len) || input_line_pointer == start
      || !(*input_line_pointer == 0
	   || is_end_of_stmt (*input_line_pointer)))
    as_bad (_("expected a floating-point constant"));
  else
    {
      if (!amiga_floats)
	amiga_floats = str_htab_create ();
      char *text = notes_memdup0 (start, input_line_pointer - start);
      if (symbol_find (name)
	  || (str_hash_insert (amiga_floats, notes_strdup (name), text, set)
	      && !set))
	as_bad (_("symbol '%s' already defined"), name);
    }
  if (compound)
    input_line_pointer = stop;
  ignore_rest_of_line ();
}

/* Registers that an EQU used before their names were defined as labels.  */
static symbolS *amiga_equ_regs[32];

/* EQU is numeric, whereas EQUR names a register.  A symbol named A0 to A7
   or D0 to D7 may be defined later.  Retain that symbol in an EQU instead
   of taking the number of the register.  */
static bool
amiga_equ_register (symbolS *sym)
{
  const char *p = input_line_pointer;
  bool address = TOLOWER (*p) == 'a';

  if (amiga_native_phx || (!address && TOLOWER (*p) != 'd')
      || p[1] < '0' || p[1] > '7' || !is_end_of_stmt (p[2]))
    return false;
  char name[] = { p[0], p[1], 0 };
  symbolS *target = symbol_find (name);
  if (!target || target == sym || S_GET_SEGMENT (target) != reg_section)
    return false;
  expressionS exp = { .X_op = O_symbol, .X_add_symbol = target };
  S_SET_SEGMENT (sym, expr_section);
  symbol_set_value_expression (sym, &exp);
  symbol_set_frag (sym, &zero_address_frag);
  amiga_equ_regs[p[1] - '0' + (address ? 8 : 0) + (ISUPPER (*p) ? 16 : 0)]
    = target;
  input_line_pointer += 2;
  return true;
}

/* Whether the value of SYM has at most *BUDGET terms, none of them SELF.
   A variable that depends on itself twice, for example in both arms of a
   condition that is not known yet, doubles its terms with every SET.  */
static bool
amiga_simple_value (symbolS *sym, symbolS *self, int *budget)
{
  if (sym == self || --*budget < 0)
    return false;
  if (symbol_constant_p (sym)
      || (S_GET_SEGMENT (sym) != expr_section && !symbol_equated_p (sym)))
    return true;

  expressionS *e = symbol_get_value_expression (sym);
  switch (e->X_op)
    {
    case O_illegal:
    case O_absent:
    case O_constant:
    case O_register:
    case O_big:
      return true;
    case O_symbol:
    case O_uminus:
    case O_bit_not:
    case O_logical_not:
      return amiga_simple_value (e->X_add_symbol, self, budget);
    default:
      return (amiga_simple_value (e->X_add_symbol, self, budget)
	      && (!e->X_op_symbol
		  || amiga_simple_value (e->X_op_symbol, self, budget)));
    }
}

/* SYM has got the value of an expression.  Replace a value that cannot be
   evaluated later.  */
static void
amiga_check_value (symbolS *sym, const char *name)
{
  int budget = 20000;
  if (symbol_constant_p (sym)
      || (S_GET_SEGMENT (sym) != expr_section && !symbol_equated_p (sym)))
    return;
  expressionS value = *symbol_get_value_expression (sym);
  if (amiga_simple_value (make_expr_symbol (&value), sym, &budget))
    return;
  if (budget < 0)
    as_bad (_("the value of `%s' depends on too many unknown terms"), name);
  else
    as_bad (_("the value of `%s' depends on itself"), name);
  S_SET_SEGMENT (sym, absolute_section);
  S_SET_VALUE (sym, 0);
}

/* Give NAME the value of the operand.  SET can change it again.  */
static void
amiga_assign (char *name, bool set)
{
  amiga_trim_operands ();
  char *start = input_line_pointer;
  size_t len = strcspn (start, "\n");
  if (!len)
    {
      as_bad (_("missing value for `%s'"), name);
      ignore_rest_of_line ();
      return;
    }
  size_t drop = 0;
  if (len > 3 && start[len - 3] == ')' && start[len - 2] == '.'
      && strchr ("wWlL", start[len - 1]))
    /* A parenthesized equate may carry an address-size suffix.  */
    drop = 2;
  else if (amiga_native_phx && len > 4 && start[len - 4] == '('
	   && TOLOWER (start[len - 3]) == 'a' && start[len - 2] >= '0'
	   && start[len - 2] <= '7' && start[len - 1] == ')')
    {
      /* PhxAss 4.40 accepts offset(An) but stores only the offset.  */
      as_warn (_("PhxAss EQU discards the address register"));
      drop = 4;
    }
  if (drop)
    {
      memmove (start + drop, start, len - drop);
      input_line_pointer += drop;
    }

  name = amiga_scope_label (name, 0);
  char literal[64], saved = start[len];
  start[len] = 0;
  int floating = amiga_float_expression (start, AMIGA_FLOAT_EQU, literal);
  start[len] = saved;
  if (floating)
    {
      amiga_float_equ (name, set);
      return;
    }
  if (amiga_float_literal (name))
    {
      as_bad (_("symbol '%s' already defined"), name);
      ignore_rest_of_line ();
      return;
    }

  symbolS *sym = symbol_find_or_make (name);
  if (!S_IS_DEFINED (sym) && !symbol_equated_p (sym))
    {
      if (set)
	S_SET_VOLATILE (sym);
      if (!amiga_equ_register (sym))
	{
	  pseudo_set (sym);
	  amiga_check_value (sym, name);
	}
    }
  else if (S_CAN_BE_REDEFINED (sym))
    {
      S_CLEAR_WEAKREFR (sym);
      if (set)
	S_SET_VOLATILE (sym);
      if (!amiga_equ_register (sym))
	{
	  pseudo_set (sym);
	  amiga_check_value (sym, name);
	}
    }
  else if (set && S_IS_VOLATILE (sym))
    {
      /* The operand can use the previous value, and earlier uses keep it.
	 So evaluate the operand first and then replace the symbol.  */
      symbolS *value = symbol_create (name, undefined_section,
				      &zero_address_frag, 0);
      if (!amiga_equ_register (value))
	pseudo_set (value);
      sym = symbol_clone (sym, 1);
      S_CLEAR_WEAKREFR (sym);
      S_SET_SEGMENT (sym, S_GET_SEGMENT (value));
      symbol_set_value_expression (sym, symbol_get_value_expression (value));
      symbol_set_frag (sym, symbol_get_frag (value));
      copy_symbol_attributes (sym, value);
      amiga_check_value (sym, name);
    }
  else
    {
      as_bad (_("symbol `%s' is already defined"), name);
      ignore_rest_of_line ();
      return;
    }
  demand_empty_rest_of_line ();
}

/* Expressions.  */

/* Decode the character behind a backslash.  PREVIOUS is the byte before it,
   or -1.  Return -1 at the end of the line.  */
static int
amiga_escape_char (int previous)
{
  unsigned char ch;
  int escape = (unsigned char) *input_line_pointer;

  if (!escape || escape == '\n')
    return -1;
  ++input_line_pointer;
  switch (escape)
    {
    case '\\': case '\'': case '"': ch = escape; break;
    case 'b': ch = '\b'; break;
    case 'f': ch = '\f'; break;
    case 'n': ch = '\n'; break;
    case 'r': ch = '\r'; break;
    case 't': ch = '\t'; break;
    case 'x':
      if (!ISXDIGIT (*input_line_pointer))
	{
	  as_bad (_("missing hexadecimal escape digits"));
	  ch = 0;
	  break;
	}
      ch = hex_value (*input_line_pointer++);
      if (ISXDIGIT (*input_line_pointer))
	ch = 16 * ch + hex_value (*input_line_pointer++);
      break;
    default:
      if (escape >= '0' && escape <= '7')
	{
	  ch = escape - '0';
	  for (int n = 1; n < 3 && *input_line_pointer >= '0'
	       && *input_line_pointer <= '7'; ++n)
	    ch = 8 * ch + *input_line_pointer++ - '0';
	}
      else
	{
	  /* PhxAss repeats the preceding byte and processes the unknown
	     escape letter as normal text.  */
	  as_warn (_("unknown escape sequence \\%c"), escape);
	  ch = previous < 0 ? '\\' : previous;
	  --input_line_pointer;
	}
      break;
    }
  return ch;
}

/* Numeric constants pack the bytes of a string from the right.  */
static void
amiga_string_constant (expressionS *exp)
{
  char quote = *input_line_pointer++;
  valueT value = 0;
  unsigned int length = 0;

  exp->X_op = O_constant;
  while (*input_line_pointer && *input_line_pointer != '\n')
    {
      unsigned char ch = *input_line_pointer++;
      if (ch == quote)
	{
	  if (*input_line_pointer != quote)
	    {
	      /* PhxAss retains the final four bytes.  */
	      if (amiga_native_phx)
		value = (uint32_t) value;
	      else if (length > sizeof (value))
		as_bad (_("character constant too large"));
	      exp->X_add_number = value;
	      return;
	    }
	  ++input_line_pointer;
	}
      else if (amiga_native_phx && ch == '\\')
	{
	  int decoded = amiga_escape_char (length ? (int) (value & 255) : -1);
	  if (decoded < 0)
	    break;
	  ch = decoded;
	}
      value = (value << 8) | ch;
      ++length;
    }
  as_bad (_("unterminated character constant"));
}

/* Parse strings, names and local labels such as 1$.  Return false for all
   other operands.  */
bool
amiga_expr_operand (expressionS *exp, enum expr_mode mode)
{
  char *p = input_line_pointer;
  char *name;
  symbolS *sym;

  if (!amiga_mot)
    return false;
  if (*p == '\'' || *p == '"' || *p == '`')
    {
      amiga_string_constant (exp);
      return true;
    }
  if (ISDIGIT (*p))
    {
      while (ISDIGIT (*p))
	++p;
      if (*p != '$')
	return false;
      name = xmemdup0 (input_line_pointer, p + 1 - input_line_pointer);
      sym = symbol_find_or_make (amiga_scope_label (name, 0));
      free (name);
      input_line_pointer = p + 1;
      exp->X_op = O_symbol;
      exp->X_add_symbol = sym;
      return true;
    }
  /* A dollar starts a hexadecimal number, @ can start an octal one, and a
     single dot is the current location.  */
  if (!is_name_beginner (*p) || *p == '$'
      || (*p == '@' && !is_name_beginner (p[1]))
      || (*p == '.' && !is_part_of_name (p[1])))
    return false;

  char c = get_symbol_name (&name);
  if (c == '\\' && input_line_pointer[1] == '.')
    {
      char *prefix = amiga_label_prefix (name);
      restore_line_pointer (c);
      ++input_line_pointer;
      c = get_symbol_name (&name);
      name = amiga_spelling (notes_concat (prefix, name, NULL));
    }
  else
    name = amiga_scope_label (name, 0);

  const char *literal = amiga_float_literal (name);
  if (literal)
    {
      restore_line_pointer (c);
      char *end = input_line_pointer;
      input_line_pointer = (char *) literal;
      if (atof_generic (&input_line_pointer, ".", EXP_CHARS,
			&generic_floating_point_number) != 0)
	as_bad (_("bad floating-point constant"));
      exp->X_op = O_big;
      exp->X_add_number = -1;
      input_line_pointer = end;
      return true;
    }

  sym = symbol_find_or_make (name);
  segT segment = S_GET_SEGMENT (sym);
  exp->X_op = O_symbol;
  exp->X_add_symbol = sym;
  if (segment == expr_section
      && (!strcmp (name, "__RS") || !strcmp (name, "__SO")))
    /* A forward field size leaves the structure counter symbolic.  Capture
       its current expression before another RS or RSRESET.  */
    *exp = *symbol_get_value_expression (sym);
  else if (!expr_defer_p (mode)
	   && (segment == reg_section
	       || (segment == absolute_section && !S_FORCE_RELOC (sym, 0))))
    {
      exp->X_op = segment == reg_section ? O_register : O_constant;
      exp->X_add_symbol = NULL;
      exp->X_add_number = S_GET_VALUE (sym);
    }
  restore_line_pointer (c);
  return true;
}

/* ASM-One's 2^3 is 8.  Nothing else uses this operator here.  */
#define O_power O_bit_or_not

/* Parse the operators that differ from MRI syntax.  */
operatorT
amiga_expr_operator (int *len)
{
  if (!amiga_mot)
    return O_absent;
  *len = 1;
  if (*input_line_pointer == '=' && input_line_pointer[1] != '=')
    return O_eq;
  if (amiga_asmone && *input_line_pointer == '^')
    return O_power;
  /* Between two operands vasm reads this as exclusive or.  */
  if (*input_line_pointer == '~')
    return O_bit_exclusive_or;
  if (*input_line_pointer == '/' && input_line_pointer[1] == '/')
    {
      *len = 2;
      return O_modulus;
    }
  return O_absent;
}

/* vasm separates &, ^ and |, and compares before testing equality.  Devpac
   and PhxAss give each group one rank.  PhxAss alone multiplies before the
   bitwise operators.  */
static void
amiga_set_precedence (void)
{
  bool old = amiga_old_precedence () || amiga_asmone;
  int multiply = amiga_native_phx ? 11 : 7;
  const struct { operatorT op; int rank; } ranks[] =
    {
      { O_uminus, 13 }, { O_bit_not, 13 }, { O_logical_not, 13 },
      { O_left_shift, 12 }, { O_right_shift, 12 },
      { O_multiply, multiply }, { O_divide, multiply },
      { O_modulus, multiply },
      { O_bit_and, 10 }, { O_bit_exclusive_or, old ? 10 : 9 },
      { O_bit_inclusive_or, old ? 10 : 8 },
      { O_bit_or_not, amiga_asmone ? 12 : old ? 10 : 8 },
      { O_add, 6 }, { O_subtract, 6 },
      { O_lt, 5 }, { O_le, 5 }, { O_ge, 5 }, { O_gt, 5 },
      { O_eq, old ? 5 : 4 }, { O_ne, old ? 5 : 4 }
    };

  for (size_t i = 0; i < ARRAY_SIZE (ranks); ++i)
    expr_set_rank (ranks[i].op, ranks[i].rank);
}

/* Compute "*RESULT OP RIGHT".  Division, right shifts and ordered comparisons are
   signed and use 32 bits.  A true logical expression is -1.  */
static bool
amiga_fold (operatorT op, valueT *result, valueT operand)
{
  int32_t left = *result, right = operand;

  switch (op)
    {
    case O_power:
      {
	uint32_t power = right >= 0, base = left;
	for (uint32_t n = right < 0 ? 0 : right; n; n >>= 1, base *= base)
	  if (n & 1)
	    power *= base;
	*result = (offsetT) (int32_t) power;
	return true;
      }
    case O_divide:
    case O_modulus:
      /* Leave the diagnostic to the caller.  */
      if (right == 0)
	return false;
      if (op == O_modulus)
	*result = right == -1 ? 0 : (offsetT) (left % right);
      else
	*result = (offsetT) left / right;
      return true;
    case O_right_shift:
      if (operand >= sizeof (valueT) * CHAR_BIT)
	return false;
      {
	unsigned int count = operand > 31 ? 31 : operand;
	uint32_t bits = left;
	*result = (offsetT) (int32_t) (left < 0 ? ~(~bits >> count)
				       : bits >> count);
      }
      return true;
    case O_lt: *result = -(valueT) (left < right); return true;
    case O_le: *result = -(valueT) (left <= right); return true;
    case O_ge: *result = -(valueT) (left >= right); return true;
    case O_gt: *result = -(valueT) (left > right); return true;
    case O_logical_and: *result = -(valueT) (*result && operand); return true;
    case O_logical_or: *result = -(valueT) (*result || operand); return true;
    default: return false;
    }
}

bool
amiga_fold_operator (operatorT op, valueT *left, valueT right)
{
  return amiga_mot && amiga_fold (op, left, right);
}

bool
amiga_optimize_expr (expressionS *left, operatorT op, expressionS *right)
{
  if (!amiga_mot || !left)
    return false;
  if (amiga_asmone && op == O_power
      && (left->X_op != O_constant || right->X_op != O_constant))
    {
      as_bad (_("the operands of ^ must be constants"));
      left->X_op = right->X_op = O_constant;
    }
  if (left->X_op != O_constant || right->X_op != O_constant)
    return false;
  valueT value = left->X_add_number;
  if (!amiga_fold (op, &value, right->X_add_number))
    return false;
  left->X_add_number = value;
  if (op == O_divide || op == O_modulus)
    left->X_unsigned &= right->X_unsigned;
  else if (op != O_right_shift)
    left->X_unsigned = 0;
  return true;
}

/* Convert the floating-point number at input_line_pointer for md_atof.
   Return false to leave it to the generic code.  */
static bool
amiga_atof (int type, char *lit, int *size, const char **err)
{
  *err = NULL;
  if (TOLOWER (type) == 'p')
    {
      LITTLENUM_TYPE words[6];

      if (atof_generic (&input_line_pointer, ".", EXP_CHARS,
			&generic_floating_point_number) != 0
	  || !gen_to_packed (words))
	*err = _("cannot create floating-point number");
      else
	for (int i = 0; i < 6; i++)
	  md_number_to_chars (lit + 2 * i, words[i], 2);
    }
  else if ((amiga_native_phx || amiga_asmone) && TOLOWER (type) == 'x')
    {
      *err = ieee_md_atof ('d', lit, size, true);
      if (!*err)
	amiga_extend_double (bfd_getb64 (lit), lit);
    }
  else
    return false;
  *size = 12;
  return true;
}

/* Data directives.  */

static void
amiga_emit_string (void)
{
  char quote = *input_line_pointer++;
  int previous = -1;

  while (*input_line_pointer && *input_line_pointer != '\n')
    {
      unsigned char ch = *input_line_pointer++;
      if (ch == quote)
	{
	  if (*input_line_pointer != quote)
	    return;
	  ++input_line_pointer;
	}
      else if (amiga_native_phx && ch == '\\')
	{
	  int decoded = amiga_escape_char (previous);
	  if (decoded < 0)
	    break;
	  ch = decoded;
	}
      expressionS exp = { .X_op = O_constant, .X_add_number = ch };
      emit_expr (&exp, 1);
      previous = ch;
    }
  as_bad (_("unterminated string constant"));
}

static void
amiga_emit_value (expressionS *exp, int width)
{
  bool bss = now_seg != absolute_section && seg_info (now_seg)->bss;

  if (bss && exp->X_op == O_constant && exp->X_add_number != 0)
    {
      /* A Hunk BSS carries only an allocation size.  Keep the storage, but
	 diagnose the discarded value.  */
      as_warn (_("ignoring initializer in BSS section `%s'"),
	       segment_name (now_seg));
      memset (frag_more (width), 0, width);
    }
  else if (exp->X_op == O_subtract && width == 2 && !bss
	   && now_seg != absolute_section)
    {
      /* Word tables store unsigned offsets too.  Do not let write.c add a
	 branch island to reach them.  */
      frag_grow (width);
      symbol_set_value_now (&dot_symbol);
      char *p = frag_more (width);
      emit_expr_fix (exp, width, frag_now, p, TC_PARSE_CONS_RETURN_NONE);
    }
  else
    emit_expr (exp, width);
}

/* Whether the quotes at P hold a DC.B string and not an operand such as
   ':' & $df.  */
static bool
amiga_string_item (const char *p)
{
  return !(p[1] && p[1] != '\n' && p[1] != *p && p[2] == *p
	   && p[3] && strchr ("+-*/&|!^<>%", p[3]));
}

/* DC.B, DC.W, DC.L and DC.Q.  */
static void
amiga_dc (int width)
{
  if (is_end_of_stmt (*input_line_pointer))
    {
      demand_empty_rest_of_line ();
      return;
    }
  if (amiga_pending_data (width))
    return;
  for (;;)
    {
      const char *p = input_line_pointer;
      if (width == 1 && (*p == '\'' || *p == '"' || *p == '`')
	  && (*p == '`' || amiga_string_item (p)))
	{
	  if (*p != '`' && p[1] == *p && p[2] != *p)
	    {
	      /* An empty string has no bytes.  */
	      input_line_pointer += 2;
	      if (*input_line_pointer != ','
		  && !is_end_of_stmt (*input_line_pointer))
		{
		  as_warn (_("ignoring trailing text after empty DC.B string"));
		  break;
		}
	    }
	  else
	    amiga_emit_string ();
	}
      else
	{
	  expressionS exp;
	  expression (&exp);
	  amiga_emit_value (&exp, width);
	}
      if (*input_line_pointer != ',')
	{
	  demand_empty_rest_of_line ();
	  return;
	}
      ++input_line_pointer;
    }
  ignore_rest_of_line ();
}

/* Replace names and expressions in the operands with literals of the
   floating-point format TYPE and leave the rest to the generic DIRECTIVE.
   The first operand is an integer if COUNTED.  */
static void
amiga_float_operands (int type, void (*directive) (int), bool counted)
{
  const char *p = input_line_pointer;
  sb text;

  sb_new (&text);
  while (*p && *p != '\n')
    {
      const char *start = p;
      while (*p && *p != '\n' && *p != ',')
	++p;
      char *item = xmemdup0 (start, p - start);
      const char *literal
	= (is_name_beginner (*item)
	   ? amiga_float_literal (amiga_scope_label (item, 0)) : NULL);
      char number[64];
      size_t digits = *item == '$' ? strspn (item + 1, HEX_DIGITS) : 0;
      if (counted && start == input_line_pointer)
	sb_add_string (&text, item);
      else if (literal)
	sb_add_string (&text, literal);
      else if (digits && !item[digits + 1])
	{
	  /* The bits of the number.  */
	  size_t size = type == 'f' ? 8 : type == 'd' ? 16 : 24;
	  sb_add_char (&text, ':');
	  for (size_t i = digits; i < size; ++i)
	    sb_add_char (&text, '0');
	  sb_add_string (&text, item + 1);
	}
      else
	{
	  int known = amiga_float_expression (item, AMIGA_FLOAT_DATA, number);
	  if (known < 0)
	    as_bad (_("expected a floating-point constant"));
	  sb_add_string (&text, known < 0 ? "0" : known ? number : item);
	}
      free (item);
      if (*p == ',')
	sb_add_char (&text, *p++);
    }
  sb_add_char (&text, '\n');
  temp_ilp (sb_terminate (&text));
  directive (type);
  restore_ilp ();
  sb_kill (&text);
  ignore_rest_of_line ();
}

/* DC.S, DC.D, DC.X and DC.P.  */
static void
amiga_dc_float (int type)
{
  amiga_float_operands (type, float_cons, false);
}

/* DCB.S, DCB.D, DCB.X and DCB.P.  */
static void
amiga_dcb_float (int type)
{
  amiga_float_operands (type, s_float_space, true);
}

/* The BSS section that ORG was used in.  */
static segT amiga_org_bss;

/* Reserve COUNT elements of SIZE bytes with the value FILL.  */
static void
amiga_space (int size, expressionS *count, expressionS *fill)
{
  bool absolute = now_seg == absolute_section;
  bool bss = !absolute && seg_info (now_seg)->bss;
  int64_t low, high;
  addressT total;
  char *p;

  if (count->X_op != O_constant && count->X_op != O_absent
      && count->X_op != O_illegal && count->X_op != O_big
      && amiga_expression_range (count, &low, &high) && low == high)
    {
      count->X_op = O_constant;
      count->X_add_symbol = count->X_op_symbol = NULL;
      count->X_add_number = low;
    }
  if ((absolute || bss)
      && (fill->X_op != O_constant || fill->X_add_number != 0))
    {
      as_warn (_("ignoring fill value in section `%s'"),
	       segment_name (now_seg));
      fill->X_op = O_constant;
      fill->X_add_number = 0;
    }
  if (absolute || fill->X_op != O_constant)
    resolve_expression (count);

  if (count->X_op != O_constant)
    {
      if (absolute)
	{
	  as_bad (_("space allocation too complex in absolute section"));
	  subseg_set (text_section, 0);
	  return;
	}
      if (fill->X_op != O_constant)
	{
	  as_bad (_("unsupported variable size or fill value"));
	  return;
	}
      /* The number of bytes depends on the instructions before it.  */
      if (size > 1)
	{
	  expressionS bytes = { .X_op = O_multiply,
				.X_add_symbol = make_expr_symbol (count),
				.X_op_symbol = expr_build_uconstant (size) };
	  *count = bytes;
	}
      int unit = fill->X_add_number ? size : 1;
      p = frag_var (rs_space, unit, unit, 0, make_expr_symbol (count), 0,
		    NULL);
      md_number_to_chars (p, fill->X_add_number, unit);
      return;
    }

  if (count->X_add_number < 0)
    {
      as_warn (_("negative repeat count ignored"));
      return;
    }
  if (count->X_add_number == 0)
    return;
  if (_bfd_mul_overflow ((addressT) count->X_add_number, (addressT) size,
			 &total)
      || total > INT32_MAX)
    {
      as_bad (_("repeat count overflow"));
      return;
    }
  if (absolute)
    {
      /* An ORG in a Hunk BSS changes symbol values, but DS still reserves
	 the requested number of bytes there.  */
      if (amiga_org_bss)
	{
	  subseg_set (amiga_org_bss, 0);
	  *frag_var (rs_fill, 1, 1, 0, NULL, total, NULL) = 0;
	  subseg_set (absolute_section, 0);
	}
      abs_section_offset += total;
    }
  else if (fill->X_op == O_constant
	   && (fill->X_add_number == 0
	       || (size <= 4
		   && (size == 4
		       || (fill->X_add_number >= -(1 << (8 * size - 1))
			   && fill->X_add_number < 1 << (8 * size))))))
    {
      int unit = fill->X_add_number ? size : 1;
      p = frag_var (rs_fill, unit, unit, 0, NULL, total / unit, NULL);
      md_number_to_chars (p, fill->X_add_number, unit);
    }
  else if (count->X_add_number > 1 << 10)
    as_bad (_("size value for space directive too large: %lx"),
	    (long) count->X_add_number);
  else
    for (offsetT i = count->X_add_number; i > 0; --i)
      emit_expr (fill, size);
}

/* DCB and BLK repeat a value.  */
static void
amiga_dcb (int size)
{
  expressionS count, fill = { .X_op = O_constant };

  expression (&count);
  if (*input_line_pointer == ',')
    {
      ++input_line_pointer;
      expression (&fill);
    }
  amiga_space (size, &count, &fill);
  demand_empty_rest_of_line ();
}

/* DS reserves zeroed space.  Only PhxAss uses a second operand.  */
static void
amiga_ds (int size)
{
  expressionS count, fill = { .X_op = O_constant };

  expression (&count);
  if (*input_line_pointer == ',')
    {
      ++input_line_pointer;
      expression (&fill);
      if (!amiga_native_phx)
	{
	  fill.X_op = O_constant;
	  fill.X_add_number = 0;
	}
    }
  amiga_space (size, &count, &fill);
  demand_empty_rest_of_line ();
}

/* ALIGN uses a 32-bit shift count.  In particular ALIGN 64 does not reserve
   two gigabytes of chip memory.  */
static void
amiga_align (int unused ATTRIBUTE_UNUSED)
{
  char *start = input_line_pointer;
  addressT align = 0;

  if (!amiga_native_phx && !is_end_of_stmt (*start))
    align = get_absolute_expression ();
  if (align < 32 || align > INT_MAX)
    {
      input_line_pointer = start;
      s_align_ptwo (0);
      return;
    }
  align &= 31;
  as_warn (_("Motorola alignment exponent reduced to %u"), (unsigned) align);
  do_align (align, NULL, 0, 0);
  demand_empty_rest_of_line ();
}

/* Like CNOP, a label on the line of EVEN denotes the aligned location.  */
static void
amiga_even (int unused ATTRIBUTE_UNUSED)
{
  s_even (0);
  if (!amiga_native_phx)
    amiga_move_label ();
}

/* OFFSET.  */
static void
amiga_offset_section (int unused ATTRIBUTE_UNUSED)
{
  amiga_org_bss = NULL;
  s_struct (0);
}

/* ORG only gives addresses to the variables of a BSS section.  */
static void
amiga_org (int unused ATTRIBUTE_UNUSED)
{
  segT bss = now_seg;

  if (bss == absolute_section || !seg_info (bss)->bss || seg_not_empty_p (bss)
      || (bfd_section_flags (bss) & (SEC_CODE | SEC_LOAD)))
    {
      s_org (0);
      return;
    }
  s_struct (0);
  amiga_org_bss = bss;
}

/* QREPT evaluates the body once and copies the resulting fixed bytes.  A
   fixup or a variable fragment would require evaluating each copy.  */
struct amiga_qblock
{
  struct amiga_qblock *outer;
  fragS *first;
  frchainS *chain;
  fixS *last_fix;
  offsetT count;
};

static struct amiga_qblock *amiga_qtop;

static void
amiga_qrept (int end)
{
  struct amiga_qblock *block = amiga_qtop;
  if (!end)
    {
      offsetT count = get_absolute_expression ();
      if (!SEG_NORMAL (now_seg) || seg_info (now_seg)->bss)
	{
	  as_bad (_("QREPT requires an initialized section"));
	  count = 0;
	}
      if (count <= 0)
	{
	  if (count < 0)
	    as_bad (_("negative QREPT count"));
	  do_repeat (0, "QREPT", "ENDQR", NULL);
	  return;
	}
      demand_empty_rest_of_line ();
      frag_wane (frag_now);
      frag_new (0);
      amiga_qtop = notes_alloc (sizeof (*block));
      amiga_qtop->outer = block;
      amiga_qtop->first = frag_now;
      amiga_qtop->chain = frchain_now;
      amiga_qtop->last_fix = frchain_now->fix_tail;
      amiga_qtop->count = count;
      return;
    }

  demand_empty_rest_of_line ();
  if (!block)
    {
      as_bad (_("ENDQR without QREPT"));
      return;
    }
  amiga_qtop = block->outer;
  if (frchain_now != block->chain || frchain_now->fix_tail != block->last_fix)
    {
      as_bad (_("QREPT requires fixed bytes without relocations"));
      return;
    }
  frag_wane (frag_now);
  frag_new (0);
  fragS *limit = frag_now;
  size_t size = 0;
  for (fragS *f = block->first; f != limit; f = f->fr_next)
    {
      if (!f || f->fr_type != rs_fill || f->fr_var)
	{
	  as_bad (_("QREPT requires a fixed instruction layout"));
	  return;
	}
      if (f->fr_fix > INT_MAX - size)
	{
	  as_bad (_("QREPT block too large"));
	  return;
	}
      size += f->fr_fix;
    }
  if (!size || block->count == 1)
    return;
  if ((valueT) block->count > INT_MAX / size)
    {
      as_bad (_("QREPT output too large"));
      return;
    }
  char *out = frag_more (size * (block->count - 1));
  for (offsetT i = 1; i < block->count; ++i)
    for (fragS *f = block->first; f != limit; f = f->fr_next)
      {
	memcpy (out, f->fr_literal, f->fr_fix);
	out += f->fr_fix;
      }
}

/* XDEF, XREF and their synonyms.  */
static void
amiga_globl (int unused ATTRIBUTE_UNUSED)
{
  while (is_name_beginner (*input_line_pointer))
    {
      char *name;
      char c = get_symbol_name (&name);
      S_SET_EXTERNAL (symbol_find_or_make (amiga_scope_label (name, 0)));
      restore_line_pointer (c);
      if (*input_line_pointer != ',')
	break;
      ++input_line_pointer;
    }
  demand_empty_rest_of_line ();
}

/* Sections.  */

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
  /* Sources commonly name a section after a routine.  Create the section
     symbol here, or section_symbol turns an undefined reference to that
     routine into one to the section.  */
  if (!seg_info (seg)->sym)
    {
      symbolS *sym = symbol_create (name, seg, &zero_address_frag, 0);
      S_CLEAR_EXTERNAL (sym);
      symbol_set_bfdsym (sym, seg->symbol);
      seg_info (seg)->sym = sym;
    }
  if (!bfd_set_section_flags (seg, flags))
    as_bad (_("cannot set flags for section '%s'"), name);
  if (memory != MEMF_ANY)
    amiga_per_section (seg)->attribute = memory;
  seg_info (seg)->bss = flags == SEC_ALLOC;
  seg_info (seg)->stab_seen = 1;
}

/* CODE, DATA_C and so on.  */
static void
amiga_short_section (int index)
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
  if (index < 3)
    {
      size_t len = strlen (types[index]);
      if (!strncasecmp (input_line_pointer, types[index], len))
	input_line_pointer += len;
    }
  demand_empty_rest_of_line ();
  amiga_select_section (names[index], flags[index % 3], memory[index / 3]);
}

/* Read a name that may be in quotes.  */
static char *
amiga_module_text (void)
{
  char *start = input_line_pointer, *end;

  if (*start == '"' || *start == '\'')
    {
      char quote = *start++;
      end = start + strcspn (start, quote == '"' ? "\"\n" : "'\n");
      input_line_pointer = end + (*end == quote);
    }
  else
    end = input_line_pointer = start + strcspn (start, ", \t\n");
  SKIP_ALL_WHITESPACE ();
  return notes_memdup (start, end - start, end - start + 1);
}

/* SECTION name[,type[_memory]][,memory].  Text after a blank is a
   comment.  */
static void
amiga_section (int unused ATTRIBUTE_UNUSED)
{
  static const char *const memories[] = { "chip", "fast" };
  char *name = amiga_module_text ();
  flagword flags = SEC_ALLOC | SEC_LOAD | SEC_RELOC | SEC_CODE;
  int memory = MEMF_ANY;

  if (!*name)
    {
      as_warn (_("missing name"));
      ignore_rest_of_line ();
      return;
    }
  if (*input_line_pointer == ',')
    {
      ++input_line_pointer;
      SKIP_ALL_WHITESPACE ();
      char *kind = amiga_module_text ();
      size_t len = strlen (kind);
      if (len > 2 && kind[len - 2] == '_')
	switch (TOLOWER (kind[len - 1]))
	  {
	  case 'c': memory = MEMF_CHIP; len -= 2; break;
	  case 'f': memory = MEMF_FAST; len -= 2; break;
	  case 'p': len -= 2; break;
	  }
      if (len == 4 && !strncasecmp (kind, "data", len))
	flags ^= SEC_CODE | SEC_DATA;
      else if (len == 3 && !strncasecmp (kind, "bss", len))
	flags = SEC_ALLOC;
      else if (len != 4 || strncasecmp (kind, "code", len))
	{
	  as_bad (_("unsupported Amiga section type '%s'"), kind);
	  ignore_rest_of_line ();
	  return;
	}
    }
  if (*input_line_pointer == ',')
    {
      ++input_line_pointer;
      SKIP_ALL_WHITESPACE ();
      char *kind = amiga_module_text ();
      if (!strcasecmp (kind, memories[0]))
	memory = MEMF_CHIP;
      else if (!strcasecmp (kind, memories[1]))
	memory = MEMF_FAST;
      else
	{
	  as_bad (_("unsupported Amiga memory type '%s'"), kind);
	  ignore_rest_of_line ();
	  return;
	}
    }
  ignore_rest_of_line ();
  amiga_select_section (name, flags, memory);
}

/* IDNT and OUTPUT.  */
static void
amiga_module_name (int output)
{
  const char *name = amiga_module_text ();

  if (!*name)
    as_bad (_("missing %s name"), output ? "OUTPUT" : "IDNT");
  else if (output)
    /* The output stream is already open.  */
    as_warn (_("ignoring OUTPUT name, use -o to choose the object file"));
  else
    AMIGA_DATA (stdoutput)->unit_name = name;
  ignore_rest_of_line ();
}

/* Files.  */

/* Open NAME in the include directories.  Set PATH to a copy of the name
   that was found, or of NAME.  */
static FILE *
amiga_search (const char *name, char **path)
{
  FILE *f = fopen (name, FOPEN_RB);

  *path = notes_strdup (name);
  for (size_t i = 0; !f && !IS_ABSOLUTE_PATH (name)
       && i < include_dir_count; ++i)
    {
      char *file = concat (include_dirs[i], "/", name, NULL);
      f = fopen (file, FOPEN_RB);
      if (f)
	*path = notes_strdup (file);
      free (file);
    }
  return f;
}

static FILE *
amiga_open_file (const char *name, char **path)
{
  FILE *f = amiga_search (name, path);
  if (f)
    return f;

  /* Look beside the file that asks for it.  */
  const char *from = as_where_physical (NULL);
  size_t dir = from ? lbasename (from) - from : 0;
  if (dir && !IS_ABSOLUTE_PATH (name))
    {
      char *beside = notes_alloc (dir + strlen (name) + 1);
      memcpy (beside, from, dir);
      strcpy (beside + dir, name);
      f = fopen (beside, FOPEN_RB);
      if (f)
	{
	  *path = beside;
	  return f;
	}
    }

  /* Amiga sources often carry ISO-8859-1 file names.  Retry with UTF-8 only
     if the host could not find the exact spelling.  */
  const unsigned char *s = (const unsigned char *) name;
  while (*s && *s < 128)
    ++s;
  if (!*s)
    return NULL;
  char *utf8 = xmalloc (2 * strlen (name) + 1);
  char *out = utf8;
  for (s = (const unsigned char *) name; *s; ++s)
    if (*s < 128)
      *out++ = *s;
    else
      {
	*out++ = 0xc0 | (*s >> 6);
	*out++ = 0x80 | (*s & 63);
      }
  *out = 0;
  f = amiga_search (utf8, path);
  free (utf8);
  if (!f)
    *path = notes_strdup (name);
  return f;
}

/* Read a file name.  STOP is a character that ends it, if it has no
   quotes.  Return NULL after an error.  */
static char *
amiga_filename (char stop)
{
  char quote = 0;

  SKIP_ALL_WHITESPACE ();
  if (*input_line_pointer == '\'' || *input_line_pointer == '"'
      || *input_line_pointer == '`' || *input_line_pointer == '<')
    quote = *input_line_pointer++;
  if (quote == '<')
    quote = '>';
  char *start = input_line_pointer;
  while (!is_end_of_stmt (*input_line_pointer)
	 && (quote ? *input_line_pointer != quote
	     : (!is_whitespace (*input_line_pointer)
		&& *input_line_pointer != stop)))
    ++input_line_pointer;
  size_t len = input_line_pointer - start;
  bool closed = !quote || *input_line_pointer == quote;
  if (quote && closed)
    ++input_line_pointer;
  if (len && !closed && quote == '"')
    {
      as_warn (_("missing closing quote on filename"));
      /* The scrubber preserves a carriage return in an open string.  */
      if (start[len - 1] == '\r')
	--len;
    }
  else if (!len || !closed)
    {
      as_bad (_("missing or unterminated filename"));
      return NULL;
    }
  /* Use the include directories for the current Amiga volume.  */
  if (len > 1 && *start == ':')
    {
      ++start;
      --len;
    }
  return notes_memdup0 (start, len);
}

static void
amiga_include (int unused ATTRIBUTE_UNUSED)
{
  char *name = amiga_filename (0), *path;

  ignore_rest_of_line ();
  if (!name)
    return;
  FILE *f = amiga_open_file (name, &path);
  if (f)
    fclose (f);
  register_dependency (path);
  input_scrub_insert_file (path);
}

static void
amiga_incdir (int unused ATTRIBUTE_UNUSED)
{
  /* An empty name requests the current directory, already first in the
     search order.  */
  SKIP_ALL_WHITESPACE ();
  char *p = input_line_pointer;
  if (is_end_of_stmt (*p)
      || ((*p == '"' || *p == '\'' || *p == '`') && p[1] == *p))
    {
      ignore_rest_of_line ();
      return;
    }

  char *path = amiga_filename (',');
  if (path)
    {
      add_include_dir (path);
      /* Nested projects use INCDIR "../include" relative to the file with
	 the directive.  Keep command-line paths and the working directory
	 ahead of this fallback.  */
      const char *file = as_where_physical (NULL);
      if (file && !IS_ABSOLUTE_PATH (path) && !strchr (path, ':'))
	{
	  /* Cross-host builds can receive DOS spellings even when
	     libiberty defaults to Unix path separators.  */
	  const char *base = (ISALPHA (file[0]) && file[1] == ':'
			      ? dos_lbasename (file) : lbasename (file));
	  size_t prefix = base - file;
	  if (prefix)
	    {
	      char *dir = notes_alloc (prefix + strlen (path) + 1);
	      memcpy (dir, file, prefix);
	      strcpy (dir + prefix, path);
	      add_include_dir (dir);
	    }
	}
    }
  ignore_rest_of_line ();
}

/* Copy COUNT bytes from offset SKIP of F, or all bytes behind SKIP if
   COUNT is zero.  */
static void
amiga_copy_file (FILE *f, const char *path, long length, offsetT skip,
		 offsetT count)
{
  if (count == 0)
    count = length - skip;
  if (skip < 0 || count < 0 || skip > length || count > length - skip)
    as_bad (_("skip (%ld) or count (%ld) invalid for file size (%ld)"),
	    (long) skip, (long) count, length);
  else if (fseek (f, skip, SEEK_SET) != 0)
    as_bad (_("could not skip to %ld in file `%s'"), (long) skip, path);
  else
    {
      size_t bytes = fread (frag_more (count), 1, count, f);
      if (bytes < (size_t) count)
	as_warn (_("truncated file `%s', %ld of %ld bytes read"), path,
		 (long) bytes, (long) count);
    }
}

/* INCBIN name[,skip[,count]].  KIND is 1 for INCIFF, which copies the bitmap
   of an ILBM file, and 2 for INCIFFP, which copies its palette.  */
static void
amiga_incbin (int kind)
{
  char *name = amiga_filename (','), *path;
  offsetT skip = 0, count = 0;
  struct stat status;

  if (name && *input_line_pointer == '"')
    {
      as_warn (_("ignoring a second closing quote"));
      ++input_line_pointer;
    }
  if (is_whitespace (*input_line_pointer) && input_line_pointer[1] == ',')
    ++input_line_pointer;
  if (!name || *input_line_pointer != ',')
    ignore_rest_of_line ();
  else if (kind)
    {
      as_bad (_("INCIFF does not take an offset or count"));
      ignore_rest_of_line ();
      return;
    }
  else
    {
      ++input_line_pointer;
      amiga_trim_operands ();
      if (*input_line_pointer != ',')
	skip = get_absolute_expression ();
      if (*input_line_pointer == ',')
	{
	  ++input_line_pointer;
	  count = get_absolute_expression ();
	  if (count == 0)
	    as_warn (_(".incbin count zero, ignoring `%s'"), name);
	}
      demand_empty_rest_of_line ();
    }
  if (!name)
    return;

  FILE *f = amiga_open_file (name, &path);
  if (!f)
    {
      as_bad (_("file not found: %s"), name);
      return;
    }
  if (fstat (fileno (f), &status) != 0 || !S_ISREG (status.st_mode))
    as_bad (_("unable to include `%s'"), path);
  else
    {
      register_dependency (path);
      if (!kind)
	amiga_copy_file (f, path, status.st_size, skip, count);
      else if (!amiga_inciff (f, status.st_size, kind == 2))
	as_bad (_("invalid or unsupported ILBM file '%s'"), path);
    }
  fclose (f);
}

/* Statements.  */

/* Move the operands between P and END up to P behind one blank.  A blank
   outside of brackets ends them, except behind a comma.  */
static void
amiga_pack_operands (char *p, char *end)
{
  char *out = p, *start;
  unsigned int depth = 0;
  char quote = 0;

  while (p < end && is_whitespace (*p))
    ++p;
  if (p < end)
    *out++ = ' ';
  for (start = out; p < end; ++p)
    {
      if (quote)
	quote = *p == quote ? 0 : quote;
      else if (*p == '"' || *p == '\'' || *p == '`')
	quote = *p;
      else if (*p == '(')
	++depth;
      else if (*p == ')' && depth)
	--depth;
      else if (is_whitespace (*p))
	{
	  if (!depth && out > start && out[-1] != ',')
	    break;
	  continue;
	}
      /* GenAm accepts a comment behind (An).  Keep multiplication after
	 other expressions in brackets.  */
      else if (*p == '*' && !depth && out - start >= 4 && out[-4] == '('
	       && TOLOWER (out[-3]) == 'a' && out[-2] >= '0'
	       && out[-2] <= '7' && out[-1] == ')')
	break;
      *out++ = *p;
    }
  *out = 0;
}

/* Directives whose operand is not a list of expressions, so that blanks and
   quotes can have another meaning.  */
static bool
amiga_takes_text (const char *name)
{
  static const char *const names[] =
    {
      "auto", "echo", "fail", "idnt", "iif", "incbin", "incdir", "inciff",
      "inciffp", "include", "irp", "irpc", "jumpptr", "linefile", "load",
      "macro", "opt", "output", "print", "printt", "rem", "sect", "section",
      "subttl", "title", "ttl"
    };

  for (size_t i = 0; i < ARRAY_SIZE (names); ++i)
    if (!strcmp (name, names[i]))
      return true;
  return false;
}

/* Whether P starts the directive NAME.  */
static bool
amiga_word (const char *p, const char *name)
{
  size_t len = strlen (name);

  return (!strncasecmp (p, name, len)
	  && (is_whitespace (p[len]) || is_end_of_stmt (p[len])));
}

/* The length of the directive at P if it is one for a floating-point
   constant.  */
static size_t
amiga_float_equate (const char *p)
{
  static const char *const names[] =
    { "fequ", "fequ.s", "fequ.d", "fequ.x", "fequ.p",
      "equ.s", "equ.d", "equ.x", "equ.p",
      /* Only of ASM-One.  */
      "equs", "equd", "equx", "equp" };

  for (size_t i = 0; i < ARRAY_SIZE (names) - (amiga_asmone ? 0 : 4); ++i)
    if (amiga_word (p, names[i]))
      return strlen (names[i]);
  return 0;
}

/* Whether P starts a structure offset such as RS.W.  */
static bool
amiga_offset_field (const char *p)
{
  if (strncasecmp (p, "rs", 2) && strncasecmp (p, "so", 2)
      && strncasecmp (p, "fo", 2))
    return false;
  p += 2;
  if (*p == '.' && p[1] && strchr ("bBwWlL", p[1]))
    p += 2;
  return is_whitespace (*p) || is_end_of_stmt (*p);
}

/* Define the label NAME for the directive at REST.  SCOPED is true if NAME
   already includes its scope.  */
static void
amiga_define_label (char *name, bool scoped, const char *rest)
{
  bool equr = amiga_word (rest, "equr");
  bool field = amiga_offset_field (rest);
  symbolS *sym;

  if (!scoped)
    name = amiga_scope_label (name, !equr && !field);
  sym = equr || field ? symbol_find (name) : NULL;
  if (field && sym && S_GET_SEGMENT (sym) == reg_section)
    {
      /* Preserve the register for instruction operands.  The directive
	 assigns the numeric field.  */
      symbolS *reg = amiga_equr_alias (sym, true);
      S_SET_SEGMENT (reg, reg_section);
      S_SET_VALUE (reg, S_GET_VALUE (sym));
      line_label = sym;
    }
  else if (equr && sym && S_IS_DEFINED (sym)
	   && S_GET_SEGMENT (sym) != reg_section)
    line_label = amiga_equr_alias (sym, true);
  else
    {
      amiga_label_register (name);
      line_label = colon (name);
      /* A label in OFFSET has a fixed value.  */
      if (line_label && S_GET_SEGMENT (line_label) == absolute_section)
	symbol_set_frag (line_label, &zero_address_frag);
    }
}

/* Parse the labels of a new line, and the directives that define a symbol.
   Return true if that was the whole statement.  */
static bool
amiga_parse_labels (void)
{
  for (bool first = true;; first = false)
    {
      char *start = input_line_pointer, *p = start;
      while (is_whitespace (*p))
	++p;
      /* A name in the first column is a label.  Others need a colon.  */
      bool column_one = first && p == start;
      bool scoped = false;
      char *name = p;

      if (ISDIGIT (*p))
	{
	  /* A local label such as 1$.  */
	  while (ISDIGIT (*p))
	    ++p;
	  if (*p != '$')
	    return false;
	  ++p;
	  if (*p != ':' && !is_whitespace (*p) && !is_end_of_stmt (*p))
	    return false;
	  column_one = true;
	}
      else if (is_name_beginner (*p))
	{
	  p = amiga_name_end (p);
	  /* Global\.local defines a label of another scope.  */
	  if (column_one && *p == '\\' && p[1] == '.')
	    {
	      scoped = true;
	      p = amiga_name_end (p + 1);
	    }
	}
      else
	return false;

      if (amiga_skipping ())
	{
	  /* The label is part of the skipped arm.  The directive behind it
	     can still end the arm.  */
	  if (column_one)
	    input_line_pointer = p + strspn (p, ":");
	  return false;
	}

      /* Find the operation behind the name.  */
      char *rest = p;
      while (is_whitespace (*rest))
	++rest;
      if (*rest != ':')
	rest = p;
      bool colon_seen = *rest == ':';
      /* A bare path on the current volume starts with a colon too.  */
      if (colon_seen && rest != p && !column_one && rest[1]
	  && !is_whitespace (rest[1]) && !is_end_of_stmt (rest[1])
	  && !strncasecmp (name, "inc", 3))
	return false;
      bool exported = colon_seen && rest[1] == ':';
      rest += colon_seen + exported;
      char *after = rest;
      while (is_whitespace (*rest))
	++rest;

      name = xmemdup0 (name, p - name);
      bool equal = *rest == '=';
      if (!column_one && !colon_seen
	  && !(equal && !(rest != p && amiga_no_operand_opcode (name))))
	{
	  free (name);
	  return false;
	}
      if (column_one || colon_seen)
	amiga_check_pending (name, false);

      bool set = amiga_word (rest, "set");
      bool equ = amiga_word (rest, "equ");
      if (equal || set || equ)
	{
	  if (exported && !set)
	    S_SET_EXTERNAL (symbol_find_or_make (amiga_scope_label (name, 0)));
	  input_line_pointer = rest + (equal ? 1 : 3);
	  if (equal && *input_line_pointer == '=')
	    ++input_line_pointer;
	  amiga_assign (name, set || !column_one);
	  free (name);
	  return true;
	}
      size_t float_equ = amiga_float_equate (rest);
      if (float_equ)
	{
	  input_line_pointer = rest + float_equ;
	  amiga_trim_operands ();
	  amiga_float_equ (amiga_scope_label (name, 0), false);
	  free (name);
	  return true;
	}
      if (amiga_word (rest, "macro"))
	{
	  input_line_pointer = rest + 5;
	  amiga_define_macro (name);
	  free (name);
	  return true;
	}

      input_line_pointer = after;
      if (scoped)
	{
	  char *local = strchr (name, '\\');
	  *local = 0;
	  amiga_define_label (notes_concat (amiga_label_prefix (name),
					    local + 1, NULL), true, rest);
	}
      else
	amiga_define_label (name, false, rest);
      free (name);
      if (exported && line_label)
	S_SET_EXTERNAL (line_label);
    }
}

/* Devpac aligns instructions, and data that is wider than a byte.  */
static void
amiga_auto_align (void)
{
  if (now_seg == absolute_section)
    {
      if (abs_section_offset & 1)
	{
	  ++abs_section_offset;
	  if (line_label)
	    S_SET_VALUE (line_label, abs_section_offset);
	}
      return;
    }
  do_align (1, NULL, 0, 0);
  amiga_move_label ();
}

/* Parse the directive, macro call or instruction of a statement.  Return
   false to let read.c parse it.  */
static bool
amiga_parse_operation (void)
{
  while (is_whitespace (*input_line_pointer))
    ++input_line_pointer;
  char *name = input_line_pointer, *end = name;
  if (is_end_of_stmt (*name))
    {
      ++input_line_pointer;
      return true;
    }
  if (is_name_beginner (*name))
    end = amiga_name_end (name);

  char saved = *end;
  *end = 0;
  char *key = amiga_lower (name);
  *end = saved;
  const pseudo_typeS *op = *key ? amiga_find_directive (key) : NULL;
  bool result = true;

  if (amiga_skipping ())
    {
      /* Only conditionals matter, and the line numbers of macros.  */
      if (!op || !(op->poc_handler == amiga_if
		   || op->poc_handler == amiga_if_pass
		   || op->poc_handler == amiga_ifd
		   || op->poc_handler == amiga_ifb
		   || op->poc_handler == amiga_ifc
		   || op->poc_handler == amiga_ifmacro
		   || op->poc_handler == amiga_else
		   || op->poc_handler == amiga_elseif
		   || op->poc_handler == amiga_endc
		   || op->poc_handler == s_linefile))
	{
	  ignore_rest_of_line ();
	  goto done;
	}
    }
  else if (*name != '*' && (!op || op->poc_handler != s_linefile))
    amiga_check_pending (name, ISALPHA (*name));

  if (!*key)
    {
      result = false;
      goto done;
    }

  /* NDK headers define macros named BYTE, WORD, etc.  A68k sources can
     supply a fallback EVEN macro, but the directive takes priority.  */
  if (!amiga_skipping () && (!op || op->poc_handler != amiga_even))
    {
      *end = 0;
      struct amiga_macro *macro = amiga_find_macro (name, false);
      *end = saved;
      const char *args = end;
      char *dot = strrchr (key, '.');
      if (!macro && !op && dot && dot != key && dot[1])
	{
	  /* Pass the suffix of an unknown name as argument zero.  */
	  char *base = xmemdup0 (name, dot - key);
	  macro = amiga_find_macro (base, false);
	  args = name + (dot - key);
	  free (base);
	}
      if (macro)
	{
	  amiga_call_macro (macro, args);
	  goto done;
	}
    }

  if (op && op->poc_handler == s_end)
    {
      /* read.c has to stop.  Do not let it see a label.  */
      name[-1] = ' ';
      input_line_pointer = name - 1;
      result = false;
    }
  else if (op)
    {
      input_line_pointer = end;
      if (amiga_devpac && op->poc_val > 1
	  && (op->poc_handler == amiga_dc || op->poc_handler == amiga_ds
	      || op->poc_handler == amiga_dcb
	      || op->poc_handler == amiga_dc_float
	      || op->poc_handler == amiga_dcb_float))
	amiga_auto_align ();
      if (!amiga_takes_text (key))
	amiga_trim_operands ();
      else
	SKIP_ALL_WHITESPACE ();
      (*op->poc_handler) (op->poc_val);
    }
  else
    {
      memcpy (name, key, end - name);
      input_line_pointer = end + strcspn (end, "\n");
      saved = *input_line_pointer;
      amiga_pack_operands (end, input_line_pointer);
      generate_lineno_debug ();
      if (amiga_devpac && (frag_now_fix () & 1))
	amiga_auto_align ();
      md_assemble (name);
      *input_line_pointer++ = saved;
    }

 done:
  free (key);
  return result;
}

/* Parse the statement at input_line_pointer.  Return false to let read.c
   parse the rest of it.  */
bool
amiga_parse_statement (void)
{
  if (!amiga_mot)
    return false;
  /* IIF continues behind its condition with an operation.  */
  if (is_end_of_stmt (input_line_pointer[-1]))
    {
      /* A marker of the C preprocessor.  */
      if (*input_line_pointer == '#' && input_line_pointer[1] == ' '
	  && ISDIGIT (input_line_pointer[2]))
	{
	  ++input_line_pointer;
	  s_linefile (0);
	  return true;
	}
      amiga_clean_line ();
      if (macro_nest && amiga_expand_line ())
	return true;
      if (amiga_parse_labels ())
	return true;
    }
  return amiga_parse_operation ();
}

void
amiga_mot_finish (void)
{
  if (!amiga_mot)
    return;
  amiga_finish_conds ();
  if (amiga_qtop)
    as_bad (_("QREPT without ENDQR"));
  /* An EQU naming an otherwise undefined register-like symbol refers to an
     external, never to the number of the register.  */
  for (unsigned int i = 0; i < ARRAY_SIZE (amiga_equ_regs); ++i)
    {
      symbolS *sym = amiga_equ_regs[i];
      if (sym && S_GET_SEGMENT (sym) == reg_section)
	{
	  S_SET_SEGMENT (sym, undefined_section);
	  S_SET_VALUE (sym, 0);
	}
    }
}
