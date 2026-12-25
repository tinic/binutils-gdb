/* cond.c - conditional assembly pseudo-ops, and .include
   Copyright (C) 1990-2026 Free Software Foundation, Inc.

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
#ifdef TE_AMIGA
#include "safe-ctype.h"
#include "subsegs.h"
#endif
#include "sb.h"
#include "macro.h"

#include "obstack.h"

/* This is allocated to grow and shrink as .ifdef/.endif pairs are
   scanned.  */
struct obstack cond_obstack;

struct file_line
{
  const char *file;
  unsigned int line;
};

/* We push one of these structures for each .if, and pop it at the
   .endif.  */

struct conditional_frame
{
  /* The source file & line number of the "if".  */
  struct file_line if_file_line;
  /* The source file & line of the "else".  */
  struct file_line else_file_line;
  /* The previous conditional.  */
  struct conditional_frame *previous_cframe;
  /* Have we seen an else yet?  */
  int else_seen;
  /* Whether we are currently ignoring input.  */
  int ignoring;
  /* Whether a conditional at a higher level is ignoring input.
     Set also when a branch of an "if .. elseif .." tree has matched
     to prevent further matches.  */
  int dead_tree;
  /* Macro nesting level at which this conditional was created.  */
  int macro_nest;
#ifdef TE_AMIGA
  /* An assertion or two equal-width scalar alternatives can wait for
     layout without changing the length of a section.  */
  operatorT test;
  expressionS guard;
  expressionS first_value;
  int width;
  bool guard_used;
#endif
};

static void initialize_cframe (struct conditional_frame *cframe);
static char *get_mri_string (int, int *);

static struct conditional_frame *current_cframe = NULL;

/* Bit 0 negates the test.  Bit 1 selects the Amiga macro namespace.  */

void
s_ifdef (int test_defined)
{
  /* Points to name of symbol.  */
  char *name;
  /* Points to symbol.  */
  symbolS *symbolP = NULL;
  bool extra_defined = false;
  struct conditional_frame cframe;
  char c;

  /* Leading whitespace is part of operand.  */
  SKIP_WHITESPACE ();
  name = input_line_pointer;

  if (!is_name_beginner (*name) && *name != '"')
    {
      as_bad (_("invalid identifier for \".ifdef\""));
      obstack_1grow (&cond_obstack, 0);
      ignore_rest_of_line ();
      return;
    }

  c = get_symbol_name (& name);
#ifdef TE_AMIGA
  if (test_defined & 2)
    {
      extra_defined = amiga_find_macro (name, true) != NULL;
    }
  else if (amiga_mot)
    {
      char *scoped = amiga_scope_label (name, 0);
      extra_defined = amiga_float_literal (scoped) != NULL;
      symbolP = symbol_find (scoped);
    }
  else
#endif
    symbolP = symbol_find (name);
  (void) restore_line_pointer (c);

  initialize_cframe (&cframe);

  if (cframe.dead_tree)
    cframe.ignoring = 1;
  else
    {
      int is_defined;

      /* Use the same definition of 'defined' as .equiv so that a symbol
	 which has been referenced but not yet given a value/address is
	 considered to be undefined.  */
      is_defined =
	symbolP != NULL
	&& (S_IS_DEFINED (symbolP) || symbol_equated_p (symbolP))
	&& S_GET_SEGMENT (symbolP) != reg_section;

      cframe.ignoring = ! ((test_defined & 1) ^ (extra_defined || is_defined));
    }

  current_cframe = obstack_alloc (&cond_obstack, sizeof cframe);
  memcpy (current_cframe, &cframe, sizeof cframe);

  if (LISTING_SKIP_COND ()
      && cframe.ignoring
      && (cframe.previous_cframe == NULL
	  || ! cframe.previous_cframe->ignoring))
    listing_list (2);

  demand_empty_rest_of_line ();
}

bool
conditional_test (operatorT test, offsetT value)
{
  switch (test)
    {
    case O_eq: return value == 0;
    case O_ne: return value != 0;
    case O_lt: return value < 0;
    case O_le: return value <= 0;
    case O_ge: return value >= 0;
    case O_gt: return value > 0;
    default:
      abort ();
    }
}

void
s_if (int arg)
{
  expressionS operand;
#ifdef TE_AMIGA
  bool defer = false;
#endif
  struct conditional_frame cframe;
  int t;
  char *stop = NULL;
  char stopc = 0;

  if (flag_mri)
    stop = mri_comment_field (&stopc);

  /* Leading whitespace is part of operand.  */
  SKIP_WHITESPACE ();

#ifdef TE_AMIGA
  /* Like vasm, model a single source pass and warn about the choice.  */
  if (amiga_mot && (arg == -1 || arg == -2))
    {
      operand.X_op = O_constant;
      operand.X_add_number = arg == -1;
      if (!current_cframe || !current_cframe->ignoring)
	as_warn (_("assuming pass 1 for IF%d"), -arg);
      arg = O_ne;
    }
  else
#endif
  if (current_cframe != NULL && current_cframe->ignoring)
    {
      operand.X_add_number = 0;
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }
  else
    {
      expression_and_evaluate (&operand);
#ifdef TE_AMIGA
      if (amiga_mot && operand.X_op != O_constant
	  && operand.X_op != O_absent && operand.X_op != O_illegal)
	{
	  /* Decide now if every layout gives the same answer.  */
	  int64_t lo, hi;
	  operatorT test = (operatorT) arg;
	  if (amiga_expression_range (&operand, &lo, &hi)
	      && ((test == O_eq || test == O_ne) ? lo > 0 || hi < 0 || lo == hi
		  : conditional_test (test, lo) == conditional_test (test, hi)))
	    operand.X_add_number = lo;
	  else
	    defer = true;
	}
      else
#endif
      if (operand.X_op != O_constant)
	as_bad (_("non-constant expression in \".if\" statement"));
    }

  t = conditional_test ((operatorT) arg, operand.X_add_number);

  /* If the above error is signaled, this will dispatch
     using an undefined result.  No big deal.  */
  initialize_cframe (&cframe);
#ifdef TE_AMIGA
  if (defer)
    {
      cframe.guard = operand;
      cframe.test = (operatorT) arg;
      t = 1;
    }
#endif
  cframe.ignoring = cframe.dead_tree || ! t;
  current_cframe = obstack_alloc (&cond_obstack, sizeof cframe);
  memcpy (current_cframe, & cframe, sizeof cframe);

  if (LISTING_SKIP_COND ()
      && cframe.ignoring
      && (cframe.previous_cframe == NULL
	  || ! cframe.previous_cframe->ignoring))
    listing_list (2);

  if (flag_mri)
    mri_comment_end (stop, stopc);

  demand_empty_rest_of_line ();
}

/* Performs the .ifb (test_blank == 1) and
   the .ifnb (test_blank == 0) pseudo op.  */

void
s_ifb (int test_blank)
{
  struct conditional_frame cframe;

  initialize_cframe (&cframe);

  if (cframe.dead_tree)
    cframe.ignoring = 1;
  else
    {
      int is_eol;

      SKIP_WHITESPACE ();
      is_eol = is_end_of_stmt (*input_line_pointer);
      cframe.ignoring = (test_blank == !is_eol);
    }

  current_cframe = obstack_alloc (&cond_obstack, sizeof cframe);
  memcpy (current_cframe, &cframe, sizeof cframe);

  if (LISTING_SKIP_COND ()
      && cframe.ignoring
      && (cframe.previous_cframe == NULL
	  || ! cframe.previous_cframe->ignoring))
    listing_list (2);

  ignore_rest_of_line ();
}

/* Get a string for the MRI IFC or IFNC pseudo-ops.  */

static char *
get_mri_string (int terminator, int *len)
{
  char *ret;
  char *s;

  SKIP_WHITESPACE ();
  s = ret = input_line_pointer;
#ifdef TE_AMIGA
  /* Motorola IFC compares the characters inside string delimiters.  */
  if (amiga_mot && (*s == '\'' || *s == '"' || *s == '<'))
    {
      char end = *s == '<' ? '>' : *s;
      ret = s = ++input_line_pointer;
      while (!is_end_of_stmt (*input_line_pointer))
	{
	  if (*input_line_pointer == end)
	    {
	      ++input_line_pointer;
	      if (end == '>' || *input_line_pointer != end)
		break;
	    }
	  *s++ = *input_line_pointer++;
	}
      SKIP_WHITESPACE ();
    }
  else
#endif
  if (*input_line_pointer == '\'')
    {
      ++s;
      ++input_line_pointer;
      while (! is_end_of_stmt (*input_line_pointer))
	{
	  *s++ = *input_line_pointer++;
	  if (s[-1] == '\'')
	    {
	      if (*input_line_pointer != '\'')
		break;
	      ++input_line_pointer;
	    }
	}
      SKIP_WHITESPACE ();
    }
  else
    {
      while (*input_line_pointer != terminator
	     && ! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
      s = input_line_pointer;
      while (s > ret && is_whitespace (s[-1]))
	--s;
    }

  *len = s - ret;
  return ret;
}

/* The MRI IFC and IFNC pseudo-ops.  */

void
s_ifc (int arg)
{
  char *stop = NULL;
  char stopc = 0;
  char *s1, *s2;
  int len1, len2;
  int res;
  struct conditional_frame cframe;

  if (flag_mri)
    stop = mri_comment_field (&stopc);

  s1 = get_mri_string (',', &len1);

  if (*input_line_pointer != ',')
    as_bad (_("bad format for ifc or ifnc"));
  else
    ++input_line_pointer;

  s2 = get_mri_string (';', &len2);

  res = len1 == len2 && strncmp (s1, s2, len1) == 0;

  initialize_cframe (&cframe);
  cframe.ignoring = cframe.dead_tree || ! (res ^ arg);
  current_cframe = obstack_alloc (&cond_obstack, sizeof cframe);
  memcpy (current_cframe, &cframe, sizeof cframe);
  
 if (LISTING_SKIP_COND ()
      && cframe.ignoring
      && (cframe.previous_cframe == NULL
	  || ! cframe.previous_cframe->ignoring))
    listing_list (2);

  if (flag_mri)
    mri_comment_end (stop, stopc);

  demand_empty_rest_of_line ();
}

void
s_elseif (int arg)
{
#ifdef TE_AMIGA
  if (amiga_mot && is_end_of_stmt (*input_line_pointer))
    {
      s_else (0);
      return;
    }
#endif
  if (current_cframe == NULL)
    {
      as_bad (_("\".elseif\" without matching \".if\""));
    }
  else if (current_cframe->else_seen)
    {
      as_bad (_("\".elseif\" after \".else\""));
      as_bad_where (current_cframe->else_file_line.file,
		    current_cframe->else_file_line.line,
		    _("here is the previous \".else\""));
      as_bad_where (current_cframe->if_file_line.file,
		    current_cframe->if_file_line.line,
		    _("here is the previous \".if\""));
    }
  else
    {
      current_cframe->else_file_line.file
       	= as_where (&current_cframe->else_file_line.line);

      current_cframe->dead_tree |= !current_cframe->ignoring;
      current_cframe->ignoring = current_cframe->dead_tree;
    }

  if (current_cframe == NULL || current_cframe->ignoring)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;

      if (current_cframe == NULL)
	return;
    }
  else
    {
      expressionS operand;
      int t;

      /* Leading whitespace is part of operand.  */
      SKIP_WHITESPACE ();

      expression_and_evaluate (&operand);
      if (operand.X_op != O_constant)
	as_bad (_("non-constant expression in \".elseif\" statement"));

      switch (arg)
	{
	case O_eq: t = operand.X_add_number == 0; break;
	case O_ne: t = operand.X_add_number != 0; break;
	case O_lt: t = operand.X_add_number < 0; break;
	case O_le: t = operand.X_add_number <= 0; break;
	case O_ge: t = operand.X_add_number >= 0; break;
	case O_gt: t = operand.X_add_number > 0; break;
	default:
	  abort ();
	  return;
	}

      current_cframe->ignoring = current_cframe->dead_tree || ! t;
    }

  if (LISTING_SKIP_COND ()
      && (current_cframe->previous_cframe == NULL
	  || ! current_cframe->previous_cframe->ignoring))
    {
      if (! current_cframe->ignoring)
	listing_list (1);
      else
	listing_list (2);
    }

  demand_empty_rest_of_line ();
}

void
s_endif (int arg ATTRIBUTE_UNUSED)
{
  struct conditional_frame *hold;

  if (current_cframe == NULL)
    {
      as_bad (_("\".endif\" without \".if\""));
    }
  else
    {
      if (LISTING_SKIP_COND ()
	  && current_cframe->ignoring
	  && (current_cframe->previous_cframe == NULL
	      || ! current_cframe->previous_cframe->ignoring))
	listing_list (1);

      hold = current_cframe;
      current_cframe = current_cframe->previous_cframe;
      obstack_free (&cond_obstack, hold);
    }				/* if one pop too many */

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

void
s_else (int arg ATTRIBUTE_UNUSED)
{
  if (current_cframe == NULL)
    {
      as_bad (_("\".else\" without matching \".if\""));
    }
  else if (current_cframe->else_seen)
    {
      as_bad (_("duplicate \".else\""));
      as_bad_where (current_cframe->else_file_line.file,
		    current_cframe->else_file_line.line,
		    _("here is the previous \".else\""));
      as_bad_where (current_cframe->if_file_line.file,
		    current_cframe->if_file_line.line,
		    _("here is the previous \".if\""));
    }
  else
    {
      current_cframe->else_file_line.file
       	= as_where (&current_cframe->else_file_line.line);

      current_cframe->ignoring =
	current_cframe->dead_tree | !current_cframe->ignoring;
#ifdef TE_AMIGA
      if (current_cframe->width)
	current_cframe->ignoring = 0;
#endif

      if (LISTING_SKIP_COND ()
	  && (current_cframe->previous_cframe == NULL
	      || ! current_cframe->previous_cframe->ignoring))
	{
	  if (! current_cframe->ignoring)
	    listing_list (1);
	  else
	    listing_list (2);
	}

      current_cframe->else_seen = 1;
    }

  if (flag_mri)
    {
      while (! is_end_of_stmt (*input_line_pointer))
	++input_line_pointer;
    }

  demand_empty_rest_of_line ();
}

void
s_ifeqs (int arg)
{
  char *s1, *s2;
  int len1, len2;
  int res;
  struct conditional_frame cframe;

  s1 = demand_copy_C_string (&len1);
  if (s1 == NULL)
    {
      ignore_rest_of_line ();
      return;
    }

  SKIP_WHITESPACE ();
  if (*input_line_pointer != ',')
    {
      as_bad (_(".ifeqs syntax error"));
      ignore_rest_of_line ();
      return;
    }

  ++input_line_pointer;

  s2 = demand_copy_C_string (&len2);
  if (s2 == NULL)
    {
      ignore_rest_of_line ();
      return;
    }

  res = len1 == len2 && strncmp (s1, s2, len1) == 0;

  initialize_cframe (&cframe);
  cframe.ignoring = cframe.dead_tree || ! (res ^ arg);
  current_cframe = obstack_alloc (&cond_obstack, sizeof cframe);
  memcpy (current_cframe, &cframe, sizeof cframe);

  if (LISTING_SKIP_COND ()
      && cframe.ignoring
      && (cframe.previous_cframe == NULL
	  || ! cframe.previous_cframe->ignoring))
    listing_list (2);

  demand_empty_rest_of_line ();
}

int
ignore_input (void)
{
  char *s;

  s = input_line_pointer;

  if (NO_PSEUDO_DOT || flag_m68k_mri)
    {
      if (s[-1] != '.')
	--s;
    }
  else
    {
      if (s[-1] != '.')
	return current_cframe != NULL && current_cframe->ignoring;
    }

#ifdef TE_AMIGA
  if (current_cframe && current_cframe->guard.X_op != O_illegal)
    {
      bool allowed;
      if (current_cframe->guard_used)
	allowed = ((!strncasecmp (s, "endif", 5) && !is_part_of_name (s[5]))
		   || (!strncasecmp (s, "endc", 4) && !is_part_of_name (s[4])));
      else if (current_cframe->width && !current_cframe->else_seen)
	allowed = ((!strncasecmp (s, "else", 4) || !strncasecmp (s, "elif", 4))
		   && !is_part_of_name (s[4]));
      else
	allowed = ((!current_cframe->width && !strncasecmp (s, "fail", 4)
		    && (is_whitespace (s[4]) || is_end_of_stmt (s[4])))
		   || (!strncasecmp (s, "dc.", 3) && s[3]
		       && strchr ("bBwWlL", s[3]) && is_whitespace (s[4])));
      if (!allowed)
	{
	  /* An ELSE or another ending with nothing usable before it is a
	     fault of the condition, a directive is one of the arm.  */
	  if (!strncasecmp (s, "else", 4) || !strncasecmp (s, "elif", 4)
	      || !strncasecmp (s, "end", 3) || !ISALPHA (*s))
	    as_bad_where (current_cframe->if_file_line.file,
			  current_cframe->if_file_line.line,
			  _("non-constant expression in \".if\" statement"));
	  else
	    as_bad (_("`%.*s' cannot depend on an \".if\" condition that is"
		      " not known yet"), (int) strcspn (s, " \t\r\n;"), s);
	  current_cframe->guard.X_op = O_illegal;
	  current_cframe->width = 0;
	}
    }
#endif
  /* We cannot ignore certain pseudo ops.  */
  switch (s[0])
    {
    case 'i': case  'I':
      if (s[1] == 'f' || s[1] == 'F')
	return 0;
      break;
    case 'e': case 'E':
      if (!strncasecmp (s, "else", 4)
#ifdef TE_AMIGA
	  || (amiga_mot && !strncasecmp (s, "elif", 4)
	      && !is_part_of_name (s[4]))
#endif
	  || !strncasecmp (s, "endif", 5)
	  || !strncasecmp (s, "endc", 4))
	return 0;
      break;
    case 'l': case 'L':
      if (!strncasecmp (s, "linefile", 8))
	return 0;
      break;
    }

  return current_cframe != NULL && current_cframe->ignoring;
}

#ifdef TE_AMIGA
struct amiga_choice
{
  struct amiga_choice *next;
  struct file_line where;
  operatorT test;
  expressionS condition, yes, no;
  char *slot;
  int width;
};

static struct amiga_choice *choices;

/* Accept exactly one scalar DC per branch.  Reserve the bytes only
   after both alternatives have been checked.  No speculative labels,
   macro definitions or variable-sized fragments are permitted.  */
bool
amiga_conditional_data (int width)
{
  struct conditional_frame *f = current_cframe;
  expressionS value;
  if (!f || f->guard.X_op == O_illegal)
    return false;
  if (now_seg == absolute_section || seg_info (now_seg)->bss
      || (f->width && f->width != width))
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
  if (!f->else_seen)
    {
      f->first_value = value;
      f->width = width;
    }
  else
    {
      struct amiga_choice *choice = XNEW (struct amiga_choice);
      choice->where = f->if_file_line;
      choice->test = f->test;
      choice->condition = f->guard;
      choice->yes = f->first_value;
      choice->no = value;
      choice->width = width;
      choice->slot = frag_more (width);
      memset (choice->slot, 0, width);
      choice->next = choices;
      choices = choice;
      f->guard_used = true;
    }
  return true;
}

void
amiga_resolve_data (void)
{
  while (choices)
    {
      struct amiga_choice *c = choices;
      choices = c->next;
      if (!resolve_expression (&c->condition) || c->condition.X_op != O_constant)
	as_bad_where (c->where.file, c->where.line,
		      _("unresolved conditional data expression"));
      else
	{
	  expressionS *v = conditional_test (c->test, c->condition.X_add_number)
	    ? &c->yes : &c->no;
	  if (!resolve_expression (v) || v->X_op != O_constant)
	    as_bad_where (c->where.file, c->where.line,
			  _("conditional data must be absolute"));
	  else if ((int64_t) v->X_add_number < -(INT64_C (1) << (8 * c->width - 1))
		   || (int64_t) v->X_add_number >= (INT64_C (1) << (8 * c->width)))
	    as_bad_where (c->where.file, c->where.line,
			  _("conditional data value out of range"));
	  else
	    md_number_to_chars (c->slot, v->X_add_number, c->width);
	}
      free (c);
    }
}

/* The macro line hook runs before the next token is scanned.  Calling
   ignore_input there would validate a pending guard against whitespace.  */
bool
amiga_ignoring_input (void)
{
  return current_cframe && current_cframe->ignoring;
}

expressionS *
amiga_fail_guard (operatorT *test)
{
  if (!current_cframe || current_cframe->guard.X_op == O_illegal)
    return NULL;
  *test = current_cframe->test;
  current_cframe->guard_used = true;
  return &current_cframe->guard;
}
#endif

static void
initialize_cframe (struct conditional_frame *cframe)
{
  memset (cframe, 0, sizeof (*cframe));
  cframe->if_file_line.file = as_where (&cframe->if_file_line.line);
  cframe->previous_cframe = current_cframe;
  cframe->dead_tree = current_cframe != NULL && current_cframe->ignoring;
  cframe->macro_nest = macro_nest;
}

/* Give an error if a conditional is unterminated inside a macro or
   the assembly as a whole.  If NEST is non negative, we are being
   called because of the end of a macro expansion.  If NEST is
   negative, we are being called at the of the input files.  */

void
cond_finish_check (int nest)
{
#ifdef TE_AMIGA
  /* A macro can open a conditional that its caller closes.  An
     unterminated one is still found at the end of the file.  */
  if (amiga_mot && nest > 0)
    {
      for (struct conditional_frame *f = current_cframe;
	   f != NULL && f->macro_nest >= nest; f = f->previous_cframe)
	f->macro_nest = nest - 1;
      return;
    }
#endif
  if (current_cframe != NULL && current_cframe->macro_nest >= nest)
    {
      if (nest >= 0)
	as_bad (_("end of macro inside conditional"));
      else
	as_bad (_("end of file inside conditional"));

      as_bad_where (current_cframe->if_file_line.file,
		    current_cframe->if_file_line.line,
		    _("here is the start of the unterminated conditional"));
      if (current_cframe->else_seen)
	as_bad_where (current_cframe->else_file_line.file,
		      current_cframe->else_file_line.line,
		      _("here is the \"else\" of the unterminated conditional"));
      cond_exit_macro (nest);
    }
}

/* This function is called when we exit out of a macro.  We assume
   that any conditionals which began within the macro are correctly
   nested, and just pop them off the stack.  */

void
cond_exit_macro (int nest)
{
  while (current_cframe != NULL && current_cframe->macro_nest >= nest)
    {
      struct conditional_frame *hold;

      hold = current_cframe;
      current_cframe = current_cframe->previous_cframe;
      obstack_free (&cond_obstack, hold);
    }
}
