/* tc-m68k-amiga.h -- Motorola syntax of the Amiga assemblers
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

/* Only tc-m68k.c includes this file.  The definitions of the functions
   are in tc-m68k-amiga.c, which it includes at its end.  */

/* Variable parts of an instruction, after those of tc-m68k.c.  */
#define ABSTOSD		11	/* Absolute to small data displacement.  */
#define AMIGA_DISP	12	/* Forward word displacement in MOVE.  */
#define AMIGA_INDEX	14	/* Indexed extension with a forward EQU.  */
#define AMIGA_BASE	16	/* Forward Devpac displacement on 68020+.  */
#define AMIGA_ABS	15	/* Fixed-origin absolute destination.  */
#define AMIGA_IMM	13	/* MOVE or MOVEA label difference.  */
#define AMIGA_OUTER	17	/* Outer displacement, memory indirect.  */
#define AMIGA_REGS	18	/* MOVEM register list defined later.  */

int amiga_mot;
static enum m68k_register amiga_near_reg;
static expressionS amiga_bases[8];
static bool amiga_relax_branches;
static bool amiga_optimize = true;
static bool amiga_opt_zero;
static bool amiga_nocase;	/* OPT C-.  */
static bool amiga_no_opt;
static bool amiga_no_moveq;
static bool amiga_no_zero_disp, amiga_no_addq, amiga_no_lea_quick;
static bool amiga_no_lea;
static bool amiga_no_pc, amiga_no_abs_short;
bool amiga_genam;
static bool amiga_asmone;
bool amiga_devpac, amiga_native_phx, amiga_no_reloc;
static bool amiga_no_branch_opt;
static symbolS *amiga_movem_regs;
static symbolS *amiga_movem_bytes;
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

/* Relaxation appends fixups after earlier passes.  Restore source
   address order, grouping external references by first use so the
   Hunk writer need not swap unrelated records to group them.  */
struct amiga_ref
{
  arelent *reloc;
  bfd_vma first;
  unsigned int ordinal;
};

static const char *amiga_scope = ".L0.";

/* Registers whose names the source also uses for labels.  */
static htab_t amiga_hidden_registers;

static valueT amiga_counters[2];
static symbolS *amiga_rs_pending;

struct m68k_incant;
struct init_entry;

static void amiga_extend_double (uint64_t bits, char *dest);
static bool amiga_pending_count (operatorT op);
static bool amiga_program_label (struct m68k_exp *e);
static void amiga_defer_immediate (void);
static void amiga_select_encoding (const char *mnemonic);
static bool amiga_symbol_range
  (symbolS *sym, int64_t *lo, int64_t *hi, int *budget);
static void amiga_select_profile (const char *name);
static const struct m68k_incant *amiga_find_opcode
  (const struct m68k_incant *opcode, char *instring, char *pdot, char *p, char c);
static void amiga_begin_operands (const char *instring, char *p);
static const struct m68k_incant *amiga_adjust_operands
  (const struct m68k_incant *opcode, const char *instring, const char *pdot, int *opsfoundp);
static bool amiga_expand_lea (void);
static void amiga_note_movem (unsigned int mask);
static bool amiga_fp_integer (struct m68k_op *opP, int words, bool packed);
static void amiga_add_extended (void);
static bool amiga_defer_displacement
  (struct m68k_op *opP, bool destination, int *mode);
static void amiga_asmone_pc_operand (const char *, struct m68k_op *);
static void amiga_keep_zero_fields (struct m68k_op *opP);
static enum m68k_size amiga_base_size
  (struct m68k_op *opP, enum m68k_size siz1);
static bool amiga_defer_index
  (struct m68k_op *opP, int nextword, enum m68k_size siz1);
static bool amiga_defer_outer
  (struct m68k_op *opP, enum m68k_size siz2, int ext_word);
static bool amiga_defer_absolute (struct m68k_op *opP);
static int amiga_crack_operand
  (char *beg_str, char *str, struct m68k_op *opP);
static void amiga_apply_basereg (struct m68k_op *opP);
static bool amiga_skip_register (const struct init_entry *e);
static void amiga_emit_quick_count (void);
static void amiga_emit_later_list (void);
static void amiga_init_frag (int n);
static void amiga_begin (void);
static void amiga_begin_symbols (void);
static bool amiga_apply_fix
  (fixS *fixP, valueT value, valueT val, unsigned char *buf);
static bool amiga_convert_frag (fragS *fragP);
static bool amiga_estimate_size (fragS *fragP, int *sizep);
static bool amiga_estimate_absolute (fragS *fragP, int *sizep);
static bool amiga_option (const char *s, char c, bool on);
static bool amiga_jump_to_branch (fragS *fragP);
static bool amiga_estimate_branch (fragS *fragP);
static void amiga_opt (int);
static void amiga_save (int);
static bool amiga_atof (int, char *, int *, const char **);
static char *amiga_label_prefix (const char *name);
static void amiga_label_register (const char *name);
static bool amiga_is_instruction (const char *name);
static bool amiga_no_operand_opcode (const char *name);
static bool amiga_old_precedence (void);
static bool amiga_expression_range (expressionS *, int64_t *, int64_t *);
static const char *amiga_float_literal (const char *name);
