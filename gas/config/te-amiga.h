/*
 * te-amiga.h -- Amiga target environment declarations.
 */

#define TE_AMIGA 1
/* Preserve the small data register across forward references and FAR.  */
struct symbol;
struct amiga_frag_data
{
  struct frag *origin;
  unsigned int origin_address;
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
/* Bytes emitted before an embedded program are outside its address space.  */
#define AMIGA_ORIGIN_BIAS(F) ((F)->tc_frag_data.origin->fr_address \
			      - (F)->tc_frag_data.origin->tc_frag_data.origin_address)
extern bool amiga_org_stream, amiga_no_reloc;
#define SUB_SEGMENT_ALIGN(SEG, CHAIN)				\
  (amiga_mot && !(CHAIN)->frch_next && subseg_text_p (SEG)	\
   && !do_not_pad_sections_to_alignment ? 2 : 0)
#define MAX_MEM_FOR_RS_ALIGN_CODE(ALIGN, MAX) 2
#define HANDLE_ALIGN(SEC, FRAG) amiga_mot_handle_align (FRAG)
struct frag;
extern void amiga_mot_handle_align (struct frag *);
#define tc_frob_file_after_relocs() amiga_mot_finish_sections ()
extern void amiga_mot_finish_sections (void);

/* Only the opt-in Amiga Motorola dialect accepts quoted MRI filenames.  */
extern int amiga_mot;
extern bool amiga_devpac, amiga_include_once;
#define TC_LOGICAL_TRUE (amiga_mot ? -1 : 1)
/* Motorola expressions use signed target words for division and ordered
   comparisons, even when the assembler's offsetT is wider.  */
#define AMIGA_SIGNED_OP(op) (amiga_mot && ((op) == O_divide || (op) == O_modulus \
					   || (op) == O_lt || (op) == O_le \
					   || (op) == O_gt || (op) == O_ge))

static inline int32_t
amiga_shift_right (uint32_t value, unsigned int count)
{
  if (count > 31)
    count = 31;
  return value & 0x80000000u ? ~(~value >> count) : value >> count;
}
extern bool amiga_spaces;
extern bool amiga_apollo_registers (void);
extern bool amiga_no_operand_opcode (const char *);
#define TC_EQUAL_IN_INSN(C, S) \
  (amiga_mot && is_whitespace (C) && amiga_no_operand_opcode (S))
extern bool amiga_devpac_fp_operand (void);
extern int amiga_context_register (const char *);
extern int amiga_hidden_register (const char *);
extern bool amiga_phx_opt, amiga_native_phx, amiga_genam;
extern bool amiga_esc, amiga_auto_align, amiga_org;
extern bool amiga_fixed_origin (void);
extern void amiga_rorg (int);
extern bool amiga_origin_section (segT);
extern bool amiga_old_precedence (void);
extern bool amiga_expression_range (expressionS *, int64_t *, int64_t *);
extern symbolS *amiga_zero_origin;
struct amiga_origin
{
  symbolS *base;
  valueT address;
  struct amiga_origin *next;
};
extern struct amiga_origin *amiga_low_origins;
extern void amiga_mot_finish (void);
#define md_finish amiga_mot_finish
extern void amiga_macro_end (void);
extern const char *amiga_current_argument (char);
#define md_macro_end amiga_macro_end
extern int amiga_escape_char (int);
extern bool amiga_opt_speed, amiga_case_macros;
extern void amiga_label_register (const char *);
extern bool amiga_is_instruction (const char *);
extern bool amiga_keep_word_branch (struct frag *, offsetT);
/* An adjacent label permits removal. Across alignment the speed
   profile keeps a branch and widens a final zero displacement.  */
#define M68K_CAN_NOP_BRANCH(F) \
  (M68K_CAN_REMOVE_BRANCH (F) && !amiga_opt_speed)
#define M68K_CAN_REMOVE_BRANCH(F) \
  ((F)->fr_opcode && ((F)->fr_opcode[0] & 0xf0) == 0x60 \
   && (F)->fr_opcode[0] != 0x61 && (F)->tc_frag_data.absolute.relax_branches)
extern char *amiga_label_prefix (const char *);
extern char *amiga_scope_label (char *, int);
extern char *amiga_padded_label (int);
extern symbolS *amiga_equr_alias (symbolS *, bool);
extern void amiga_incdir (int);
extern bool amiga_inciff (FILE *, long, bool);
extern void amiga_qrept (int);
extern const char *amiga_volume (const char *, size_t);
#define TC_MRI_QUOTED_INCLUDES amiga_mot
#define TC_MRI_COMMA_SPACE amiga_mot
#define TC_MRI_AUTO_ALIGN (!amiga_mot)
#define TC_MRI_POSITIONAL_MACROS amiga_mot
extern void amiga_m68k_pop_insert (void);
#define md_pop_insert() amiga_m68k_pop_insert ()

#define LOCAL_LABELS_DOLLAR 1
#define LOCAL_LABELS_FB 1

#ifdef OBJ_HEADER
#include OBJ_HEADER
#else
#include "obj-format.h"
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
