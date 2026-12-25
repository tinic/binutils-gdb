/*
 * te-amiga.h -- Amiga target environment declarations.
 */

#define TE_AMIGA 1

#define LOCAL_LABELS_DOLLAR 1
#define LOCAL_LABELS_FB 1

#ifdef OBJ_HEADER
#include OBJ_HEADER
#else
#include "obj-format.h"
#endif

#ifdef OBJ_AMIGAHUNK
/* The hooks of the Motorola syntax, which --amiga-compat selects.  Its
   sections and relocations are those of Hunk objects.  */
#define AMIGA_MOT 1

/* Preserve the small data register across forward references and FAR.  */
struct symbol;
struct amiga_frag_data
{
  bool no_reloc;
  union
    {
      bool phx_cnop;
      struct
      {
	unsigned char near_reg;
	bool relax_branches;
	bool explicit_byte_branch;
	bool from_jump;
	bool from_movea;
	bool no_pc;
	bool no_abs_short;
      } absolute;
      struct
      {
	struct symbol *subtract;
	struct symbol *word_immediate;
	unsigned short extension;
	bool late_half;
	bool baserel;
	bool source;
	bool keep_zero;
	bool can_grow;
	bool lea_quick;
	bool no_swap;
	bool no_lea;
	bool tst_an;
	unsigned char fold_size;
	unsigned short fold_zero, fold_ones, fold_quick;
      } displacement;
    };
};
#define TC_FRAG_TYPE struct amiga_frag_data
extern bool amiga_no_reloc;
#define SUB_SEGMENT_ALIGN(SEG, CHAIN)				\
  (amiga_mot && !(CHAIN)->frch_next && subseg_text_p (SEG)	\
   && !do_not_pad_sections_to_alignment ? 2 : 0)
#define MAX_MEM_FOR_RS_ALIGN_CODE(ALIGN, MAX) 2
#define HANDLE_ALIGN(SEC, FRAG) amiga_mot_handle_align (FRAG)
struct frag;
extern void amiga_mot_handle_align (struct frag *);
#define tc_frob_file_after_relocs() amiga_mot_finish_sections ()
extern void amiga_mot_finish_sections (void);

extern int amiga_mot;
extern bool amiga_devpac, amiga_native_phx, amiga_genam;
extern bool amiga_apollo_registers (void);
extern bool amiga_devpac_fp_operand (void);
extern int amiga_context_register (const char *);
extern int amiga_hidden_register (const char *);
extern bool amiga_parse_statement (void);
#define md_parse_statement() amiga_parse_statement ()
/* The statement parser removes the comments itself.  */
#define TC_RAW_INPUT amiga_mot
extern bool amiga_expr_operand (expressionS *, enum expr_mode);
#define md_parse_operand(EXP, MODE) amiga_expr_operand (EXP, MODE)
extern operatorT amiga_expr_operator (int *);
#define md_parse_operator(LEN) amiga_expr_operator (LEN)
extern bool amiga_optimize_expr (expressionS *, operatorT, expressionS *);
#define md_optimize_expr(LEFT, OP, RIGHT) amiga_optimize_expr (LEFT, OP, RIGHT)
extern bool amiga_fold_operator (operatorT, valueT *, valueT);
#define md_fold_operator(OP, LEFT, RIGHT) \
  amiga_fold_operator (OP, (valueT *) (LEFT), RIGHT)
extern void amiga_resolve_late (void);
#define tc_frob_file_before_fix() amiga_resolve_late ()
extern void amiga_mot_finish (void);
#define md_finish amiga_mot_finish
extern void amiga_macro_end (void);
#define md_macro_end amiga_macro_end
#define md_generic_table_relax_frag amiga_relax_frag
extern long amiga_relax_frag (asection *, struct frag *, long);

/* Preserve the issuing instruction's OPT P state across relaxation.  */
#define AMIGA_FIX_NO_RELOC 2
#define AMIGA_FIX_NUMERIC_BRANCH 4
#define AMIGA_FIX_PC_OPERAND 8
#undef TC_INIT_FIX_DATA
#define TC_INIT_FIX_DATA(p) \
  do { \
    if ((p)->fx_frag->fr_type == rs_machine_dependent \
	? (p)->fx_frag->tc_frag_data.no_reloc : amiga_no_reloc) \
      (p)->tc_fix_data |= AMIGA_FIX_NO_RELOC; \
  } while (0)
/* Give constants used as PC displacements their literal value.  */
struct fix;
extern void amiga_validate_fix (struct fix *, asection *);
#define TC_VALIDATE_FIX(FIX, SEG, SKIP) \
  do { if (0) goto SKIP; amiga_validate_fix (FIX, SEG); } while (0)
/* Some branches also have to keep a word displacement that is not zero.  */
#undef md_prepare_relax_scan
#define md_prepare_relax_scan(fragP, address, aim, this_state, this_type) \
  do									  \
    {									  \
      if (this_type->rlx_forward == 127					  \
	  && (aim == 0							  \
	      || (aim > 0 && aim <= 127					  \
		  && amiga_keep_word_branch (fragP, aim))))		  \
	aim = 128;							  \
    }									  \
  while (0)
extern bool amiga_keep_word_branch (struct frag *, offsetT);
#define M68K_CAN_REMOVE_BRANCH(F) \
  ((F)->fr_opcode && ((F)->fr_opcode[0] & 0xf0) == 0x60 \
   && (F)->fr_opcode[0] != 0x61 && (F)->tc_frag_data.absolute.relax_branches)
extern char *amiga_scope_label (char *, int);
extern symbolS *amiga_equr_alias (symbolS *, bool);
#endif

#define TC_IMPLICIT_LCOMM_ALIGNMENT(SIZE, P2VAR)	\
  do {							\
    if ((SIZE) >= 4)                                 	\
      (P2VAR) = 2;					\
    else if ((SIZE) >= 2)				\
      (P2VAR) = 1;					\
    else						\
      (P2VAR) = 0;					\
  } while (0)

#define MD_PCREL_FROM_SECTION(FIX, SEC) md_pcrel_from_m68k (FIX, SEC)

#include "write.h"
extern long md_pcrel_from_m68k (fixS *fixP, segT current_section);
