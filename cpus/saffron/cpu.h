/*
** cpu.h saffron cpu-description header-file
** Saffron ISA 2026.12.0 - VLIW 256-bit bundle architecture
** 4 x 56-bit execution slots + 32-bit bundle header
*/

#define BIGENDIAN 0
#define LITTLEENDIAN 1
#define BITSPERBYTE 8
#define VASM_CPU_SAFFRON 1

/* maximum number of operands for one mnemonic */
#define MAX_OPERANDS 4

/* maximum number of mnemonic-qualifiers per mnemonic */
#define MAX_QUALIFIERS 1
/* but no qualifiers for macros */
#define NO_MACRO_QUALIFIERS

/* data type to represent a target-address */
typedef int64_t taddr;
typedef uint64_t utaddr;

/* we do not use OPTS atoms */
#define HAVE_CPU_OPTS 0

/*
 * Bundle layout (256 bits, little-endian):
 *   bits [  0: 55] = Slot 0  (control slot)
 *   bits [ 56:111] = Slot 1
 *   bits [112:167] = Slot 2
 *   bits [168:223] = Slot 3
 *   bits [224:255] = Bundle Header (32-bit)
 *
 * Each instruction emits one full 32-byte (256-bit) bundle.
 * Unused slots are filled with NOP, SLOT_EN masks them off.
 */
#define BUNDLE_SIZE     32      /* bytes per bundle */
#define SLOT_BITS       56      /* bits per slot */
#define SLOT_BYTES      7       /* bytes per slot */
#define HDR_BYTES       4       /* bytes for bundle header */

/* Size suffix encoding in slot FLAGS[1:0] */
#define SZ_64   0   /* .64 - default */
#define SZ_32   1   /* .32 */
#define SZ_16   2   /* .16 */
#define SZ_8    3   /* .8  */

/* minimum instruction alignment: 32-byte bundles */
#define INST_ALIGN 32

/* default alignment for n-bit data definitions */
#define DATA_ALIGN(n) 1

/* operand class for n-bit data definitions */
#define DATA_OPERAND(n) DATAOP

/* make sure operands are cleared when parsing a new mnemonic */
#define CLEAR_OPERANDS_ON_MNEMO 1

typedef struct {
  int type;       /* operand type */
  int reg;        /* primary register (rd, rs1, or base) */
  int reg2;       /* secondary register (rs2 or index) */
  expr *value;    /* immediate / branch target expression */
} operand;

/* Operand types */
enum {
  DATAOP = 0,
  OP_REG,         /* integer register r0..r31 */
  OP_FREG,        /* float register f0..f31 */
  OP_IMM,         /* immediate: #expr  */
  OP_MEM,         /* [rs1]             */
  OP_MEM_OFF,     /* [rs1 + imm24]     */
  OP_MEM_REG,     /* [rs1 + rs2]       */
  OP_REL,         /* branch label (PC-relative) */
  OP_ABS,         /* absolute address for JMP/CALL */
  NUM_OPTYPES
};

/* RF_SEL field encoding (bits [32:28] of 56-bit slot)
** Tells the emulator/hardware which register files the operands address.
*/
#define RF_INT        0   /* all operands in integer RF (default) */
#define RF_FRD        1   /* rd/rs1/rs2 all in float RF */
#define RF_FMOVI_I2F  0   /* rd=float RF, rs1=integer RF (int→float reinterpret; docs/isa.md §4.9) */
#define RF_FMOVI_F2I  1   /* rd=integer RF, rs1=float RF (float→int reinterpret) */
#define RF_FCVTI      4   /* rd=float RF, rs1=integer RF (int→float convert) */
#define RF_FCVTF      5   /* rd=integer RF, rs1=float RF (float→int convert) */
#define RF_FLD        6   /* rd=float RF, rs1=integer RF (float load; base addr in int RF) */
#define RF_FST        7   /* rs2=float RF, rs1=integer RF (float store; base addr in int RF) */

/* additional mnemonic data */
typedef struct {
  uint8_t  opcode;    /* 8-bit ALU/memory opcode */
  uint16_t flags;     /* MF_* flags (widened to hold MF_PRED) */
} mnemonic_extension;

/* mnemonic flags */
#define MF_SIZE     (1<<0)  /* supports .8/.16/.32/.64 size suffix */
#define MF_CTRL     (1<<1)  /* control instruction (slot 0 only) */
#define MF_BRANCH   (1<<2)  /* has TARGET/branch-offset field */
#define MF_NOSIZE   (1<<3)  /* no size suffix allowed */
#define MF_IMM_RD   (1<<4)  /* immediate form: rd, rs1, #imm */
#define MF_SYS      (1<<5)  /* system instruction (any slot) */
#define MF_STACK    (1<<6)
#define MF_FREG     (1<<7)  /* uses float register file; RF_SEL set by encoder */
#define MF_PRED     (1<<8)  /* synthetic: pred-register annotation; emits no bytes */

/* exported by cpu.c */
int cpu_available(int);
