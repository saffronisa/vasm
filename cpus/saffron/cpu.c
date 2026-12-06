/*
** cpu.c  Saffron ISA 2026.6.2 cpu-description file for vasm
**
** Saffron is a VLIW architecture with 256-bit instruction bundles:
**   [  0: 55]  Slot 0  (56-bit, control)
**   [ 56:111]  Slot 1  (56-bit, ALU/memory)
**   [112:167]  Slot 2  (56-bit, ALU/memory)
**   [168:223]  Slot 3  (56-bit, ALU/memory)
**   [224:255]  Bundle Header (32-bit)
**
** Assembly model: each instruction line assembles to one full 32-byte bundle.
** The instruction occupies the appropriate slot (slot 0 for control ops,
** other slots for all other ops). Unused slots are NOP'd and masked via SLOT_EN.
**
** Execution slot encoding (56 bits):
**   [55:48]  OPCODE  (8-bit)
**   [47:43]  RD      (5-bit destination)
**   [42:38]  RS1     (5-bit source 1)
**   [37:33]  RS2     (5-bit source 2)
**   [32:28]  RF_SEL  (5-bit register file selector)
**   [27: 4]  IMM24   (24-bit signed immediate)
**   [ 3: 0]  FLAGS   (4-bit: [1:0]=size, [3:2]=rsvd)
**
** Control slot (Slot 0) encoding (56 bits):
**   [55:48] CTRL OPCODE
**   [47:43] REG (5-bit register relative, always IRF)
**   [42:32] RESERVED
**   [31: 0] TARGET  (32-bit PC-relative, or REG in [47:43] for Register-relative)
*/

#include <strings.h>

#include "vasm.h"
#include "bundle.h"

mnemonic mnemonics[] = {
#include "opcodes.h"
};
const int mnemonic_cnt = sizeof(mnemonics) / sizeof(mnemonics[0]);

const char *cpu_copyright =
    "vasm Saffron cpu backend 2026.6.2 (c) 2026";
const char *cpuname = "saffron";
int bytespertaddr = 8;

/* -------------------------------------------------------------------------
 * Register name tables
 * ------------------------------------------------------------------------- */

/* Integer register ABI names (r0..r31) — Saffron ABI, docs/abi.md:
 * r0=zero, r1=ra, r2=sp, r3-r10=a0-a7, r11-r17=t0-t6, r18-r29=s0-s11
 * (s0 doubles as fp), r30=tp, r31=at (assembler/linker temporary). */
static const char *ireg_names[32] = {
    "zero","ra","sp",
    "a0","a1","a2","a3","a4","a5","a6","a7",
    "t0","t1","t2","t3","t4","t5","t6",
    "s0","s1","s2","s3","s4","s5","s6","s7","s8","s9","s10","s11",
    "tp","at"
};

/* -------------------------------------------------------------------------
 * Helper: parse an integer register name at *p, advance *p, return 0..31 or -1
 * Accepts:  r0..r31, ABI names from ireg_names[], or fp (= s0 = r18)
 * ------------------------------------------------------------------------- */
static int parse_reg_name(char **p)
{
    char *s = skip(*p);
    int reg = -1;

    /* r<n> or R<n> */
    if ((s[0] == 'r' || s[0] == 'R') && isdigit((unsigned char)s[1])) {
        int n = 0;
        char *q = s + 1;
        while (isdigit((unsigned char)*q))
            n = n * 10 + (*q++ - '0');
        if (n >= 0 && n <= 31 && (q == s + 2 || q == s + 3)) {
            /* make sure no extra alnum follows */
            if (!isalnum((unsigned char)*q) && *q != '_') {
                reg = n;
                *p = q;
                return reg;
            }
        }
    }

    /* fp is an alias for s0 (r18) */
    if (strncasecmp(s, "fp", 2) == 0 && !isalnum((unsigned char)s[2]) && s[2] != '_') {
        *p = s + 2;
        return 18;
    }

    /* ABI names */
    {
        int i;
        for (i = 0; i < 32; i++) {
            size_t len = strlen(ireg_names[i]);
            if (strncasecmp(s, ireg_names[i], len) == 0 &&
                !isalnum((unsigned char)s[len]) && s[len] != '_') {
                *p = s + len;
                return i;
            }
        }
    }

    return -1;
}

/* -------------------------------------------------------------------------
 * Helper: parse a float register name at *p, advance *p, return 0..31 or -1
 * Accepts:  f0..f31  (no ABI aliases for float registers)
 * ------------------------------------------------------------------------- */
static int parse_freg_name(char **p)
{
    char *s = skip(*p);

    if ((s[0] == 'f' || s[0] == 'F') && isdigit((unsigned char)s[1])) {
        int n = 0;
        char *q = s + 1;
        while (isdigit((unsigned char)*q))
            n = n * 10 + (*q++ - '0');
        if (n >= 0 && n <= 31) {
            if (!isalnum((unsigned char)*q) && *q != '_') {
                *p = q;
                return n;
            }
        }
    }

    return -1;
}

/* -------------------------------------------------------------------------
 * parse_instruction - parse mnemonic and optional .sz qualifier
 * ------------------------------------------------------------------------- */
char *parse_instruction(char *s, int *inst_len, char **ext, int *ext_len,
                        int *ext_cnt)
{
    char *inst = s;

    while (*s && *s != '.' && !isspace((unsigned char)*s))
        s++;
    *inst_len = s - inst;

    if (*s == '.') {
        ext[*ext_cnt] = ++s;
        while (*s && *s != '.' && !isspace((unsigned char)*s))
            s++;
        ext_len[*ext_cnt] = s - ext[*ext_cnt];
        (*ext_cnt)++;
    }
    return s;
}

/* -------------------------------------------------------------------------
 * set_default_qualifiers - no default qualifier (plain mnemonic = .64)
 * ------------------------------------------------------------------------- */
int set_default_qualifiers(char **q, int *q_len)
{
    /* No default suffix — size defaults to 64-bit in eval_instruction */
    return 0;
}

/* -------------------------------------------------------------------------
 * parse_operand
 *
 * Called once per operand slot, with `required` = the expected OP_ type
 * from the mnemonic table.  We fill in op->type, op->reg, op->reg2, and
 * op->value.
 *
 * Returns PO_MATCH or PO_NOMATCH.
 * ------------------------------------------------------------------------- */
int parse_operand(char *p, int len, operand *op, int required)
{
    char *start = p;
    char *end   = p + len;

    p = skip(p);

    /* data pseudo-operand (for .db/.dw/etc.) */
    if (required == DATAOP) {
        op->type  = DATAOP;
        op->value = parse_expr(&p);
        return PO_MATCH;
    }

    /* --- Immediate: #expr --- */
    if (*p == '#') {
        p++;
        p = skip(p);
        op->type  = OP_IMM;
        op->value = parse_expr(&p);
        op->reg   = -1;
        op->reg2  = -1;
        if (required == OP_IMM)
            return PO_MATCH;
        return PO_NOMATCH;
    }

    /* --- Memory operand: [rs1] or [rs1 + off] or [rs1 + rs2] --- */
    if (*p == '[') {
        p++;
        p = skip(p);
        int base = parse_reg_name(&p);
        if (base < 0) {
            cpu_error(1);  /* invalid register */
            return PO_NOMATCH;
        }
        op->reg = base;
        p = skip(p);

        if (*p == '+') {
            p++;
            p = skip(p);
            /* Try register first */
            char *q = p;
            int idx = parse_reg_name(&q);
            if (idx >= 0) {
                /* [rs1 + rs2] */
                op->type  = OP_MEM_REG;
                op->reg2  = idx;
                op->value = NULL;
                p = q;
            } else {
                /* [rs1 + imm] */
                op->type  = OP_MEM_OFF;
                op->reg2  = -1;
                op->value = parse_expr(&p);
            }
        } else {
            op->type  = OP_MEM;
            op->reg2  = -1;
            op->value = NULL;
        }

        p = skip(p);
        if (*p == ']')
            p++;
        else
            cpu_error(0);  /* trailing garbage */

        if (required == op->type ||
            (required == OP_MEM && op->type == OP_MEM) ||
            (required == OP_MEM_OFF && op->type == OP_MEM_OFF) ||
            (required == OP_MEM_REG && op->type == OP_MEM_REG))
            return PO_MATCH;
        return PO_NOMATCH;
    }

    /* --- Float Register (f0..f31) — must be checked before integer registers
     *     to avoid 'f' prefix being consumed by a label parse path --- */
    {
        char *q = p;
        int freg = parse_freg_name(&q);
        if (freg >= 0) {
            op->type  = OP_FREG;
            op->reg   = freg;
            op->reg2  = -1;
            op->value = NULL;
            p = q;
            if (required == OP_FREG)
                return PO_MATCH;
            return PO_NOMATCH;
        }
    }

    /* --- Integer Register (r0..r31 or ABI names) --- */
    {
        char *q = p;
        int reg = parse_reg_name(&q);
        if (reg >= 0) {
            op->type  = OP_REG;
            op->reg   = reg;
            op->reg2  = -1;
            op->value = NULL;
            p = q;
            /* A bare register does NOT match OP_REL or OP_ABS —
               those forms expect a label/expression, not rN */
            if (required == OP_REG)
                return PO_MATCH;
            return PO_NOMATCH;
        }
    }

    /* --- Label / expression (branch target or absolute address) --- */
    if (required == OP_REL || required == OP_ABS) {
        op->type  = required;
        op->reg   = -1;
        op->reg2  = -1;
        op->value = parse_expr(&p);
        if (op->value)
            return PO_MATCH;
        return PO_NOMATCH;
    }

    /* Try parsing as expression for immediate-like contexts */
    {
        op->type  = OP_IMM;
        op->reg   = -1;
        op->reg2  = -1;
        op->value = parse_expr(&p);
        if (op->value && required == OP_IMM)
            return PO_MATCH;
    }

    return PO_NOMATCH;
}

/* -------------------------------------------------------------------------
 * Helper: decode size qualifier string → SZ_* constant
 * Returns SZ_64 if qualifier is NULL or empty.
 * ------------------------------------------------------------------------- */
static int decode_size(const char *qual)
{
    if (!qual || qual[0] == '\0')
        return SZ_64;
    if (qual[0] == '6' && qual[1] == '4')
        return SZ_64;
    if (qual[0] == '3' && qual[1] == '2')
        return SZ_32;
    if (qual[0] == '1' && qual[1] == '6')
        return SZ_16;
    if (qual[0] == '8')
        return SZ_8;
    cpu_error(9);  /* invalid size qualifier */
    return SZ_64;
}

/* -------------------------------------------------------------------------
 * Helper: write a 56-bit slot value into buf[0..6] little-endian
 * ------------------------------------------------------------------------- */
static void write_slot(unsigned char *buf, uint64_t val)
{
    int i;
    for (i = 0; i < 7; i++) {
        buf[i] = (unsigned char)(val & 0xFF);
        val >>= 8;
    }
}

/* -------------------------------------------------------------------------
 * Helper: build a 56-bit NOP slot (opcode=0x60, all other fields=0)
 * ------------------------------------------------------------------------- */
static uint64_t make_nop_slot(void)
{
    /* opcode 0x60 in bits [55:48] */
    return ((uint64_t)0x60 << 48);
}

/* -------------------------------------------------------------------------
 * Helper: build an execution slot (Slots 1-3) 56-bit encoding
 *   [55:48] OPCODE
 *   [47:43] RD
 *   [42:38] RS1
 *   [37:33] RS2
 *   [32:28] RF_SEL  (0 = all integer)
 *   [27: 4] IMM24
 *   [ 3: 0] FLAGS (size in [1:0])
 * ------------------------------------------------------------------------- */
/* rf_sel: RF_INT for integer ops, RF_FRD/RF_FMOVI_I2F/RF_F* for float ops */
static uint64_t make_alu_slot(uint8_t opcode, int rd, int rs1, int rs2,
                               int rf_sel, int imm24, int flags)
{
    uint64_t v = 0;
    v |= ((uint64_t)(opcode & 0xFF))   << 48;
    v |= ((uint64_t)(rd     & 0x1F))   << 43;
    v |= ((uint64_t)(rs1    & 0x1F))   << 38;
    v |= ((uint64_t)(rs2    & 0x1F))   << 33;
    v |= ((uint64_t)(rf_sel & 0x1F))   << 28;
    v |= ((uint64_t)(imm24 & 0xFFFFFF)) << 4;
    v |= ((uint64_t)(flags & 0x0F));
    return v;
}

/* -------------------------------------------------------------------------
 * Helper: build a control slot (Slot 0) 56-bit encoding
 *   [55:48] CTRL OPCODE
 *   [47:43] REG (register relative, always IRF)
 *   [42:32] RESERVED
 *   [31: 0] TARGET  (32-bit PC-relative, or register in [47:43] for reg rel)
 * ------------------------------------------------------------------------- */
static uint64_t make_ctrl_slot(uint8_t ctrl_op, int reg, int32_t target)
{
    uint64_t v = 0;
    v |= ((uint64_t)(ctrl_op & 0xFF)) << 48;
    v |= ((uint64_t)(reg & 0x1F))     << 43;
    v |=  (uint64_t)((uint32_t)target);
    return v;
}

/* Predicate register to apply to the next solo (non-bundled) bundle header.
 * Set by eval_instruction when processing a PRED annotation atom; cleared
 * after the following real instruction consumes it. */
static int g_current_pred = 0;

/* -------------------------------------------------------------------------
 * instruction_size
 * PRED annotations and bundle members collapse to 0; heads are BUNDLE_SIZE.
 * ------------------------------------------------------------------------- */
size_t instruction_size(instruction *ip, section *sec, taddr pc)
{
    if (mnemonics[ip->code].ext.flags & MF_PRED)
        return 0;
    if (saffron_is_member(ip))
        return 0;
    return BUNDLE_SIZE;
}

/* -------------------------------------------------------------------------
 * imm24_field - evaluate an imm24 operand.
 * Resolved: range-check (signed fields) and return the 24-bit field.
 * Unresolved: emit a relocation on the imm24 field of the ALU slot and return
 * 0.  The raw encoder always builds ALU ops in slot 1 (bundle bytes 7..13);
 * imm24 is slot bits [27:4], i.e. bundle byte 7, bit 4 (little-endian bit
 * numbering, see vasm interface docs).  The bundler never packs instructions
 * with unresolved operands, so the relocation stays valid.
 * ------------------------------------------------------------------------- */
#define IMM24_BYTEOFF  SLOT_BYTES   /* slot 1 starts at bundle byte 7 */
#define IMM24_BITOFF   4

static int imm24_field(expr *e, dblock *db, section *sec, taddr pc,
                       int range_check)
{
    taddr val = 0;
    symbol *base;

    if (eval_expr(e, &val, sec, pc)) {
        if (range_check && (val < -(1<<23) || val >= (1<<23)))
            cpu_error(5);
        return (int)(val & 0xFFFFFF);
    }
    if (find_base(e, &base, sec, pc) == BASE_OK)
        add_extnreloc_masked(&db->relocs, base, val, REL_ABS,
                             IMM24_BITOFF, 24, IMM24_BYTEOFF, (taddr)0xFFFFFF);
    else
        cpu_error(12);
    return 0;
}

/* -------------------------------------------------------------------------
 * eval_instruction_raw - encode one instruction into a full 32-byte bundle
 * (bundle-unaware: places control/system ops in slot 0 using ctrl encoding;
 * places ALU/memory ops in slot 0 using ALU encoding. Slot 0 is the only
 * active slot; slots 1-3 are NOP. The bundler then redistributes ops across
 * all four slots when packing.)
 * ------------------------------------------------------------------------- */
dblock *eval_instruction_raw(instruction *ip, section *sec, taddr pc)
{
    dblock *db = new_dblock();
    mnemonic *mn = &mnemonics[ip->code];
    uint8_t  opcode  = mn->ext.opcode;
    uint8_t  mflags  = mn->ext.flags;
    operand *op0 = ip->op[0];
    operand *op1 = ip->op[1];
    operand *op2 = ip->op[2];
    operand *op3 = ip->op[3];
    int is_ctrl  = (mflags & MF_CTRL) != 0;
    int is_sys   = (mflags & MF_SYS)  != 0;
    int is_freg  = (mflags & MF_FREG) != 0;

    /* Decode size qualifier */
    const char *qual = ip->qualifiers[0];
    int sz = decode_size(qual);

    /* Allocate 32 bytes and zero them */
    db->size = BUNDLE_SIZE;
    db->data = mymalloc(BUNDLE_SIZE);
    memset(db->data, 0, BUNDLE_SIZE);

    uint64_t slot0 = make_nop_slot();
    uint64_t slot1 = make_nop_slot();
    uint64_t slot2 = make_nop_slot();
    uint64_t slot3 = make_nop_slot();

    /* SLOT_EN: which slots are active (bit 0 = slot 0, etc.) */
    uint8_t slot_en = 0;

    /* ------------------------------------------------------------------ */
    if (is_ctrl || is_sys) {
        /* --- Control / system instruction → Slot 0 --- */
        slot_en |= 0x01;

        if (opcode == 0x60) {
            /* NOP — already a NOP slot, nothing extra */
            slot0 = make_ctrl_slot(opcode, 0, 0);
        }
        else if (opcode == 0x61) {
            /* HLT */
            slot0 = make_ctrl_slot(opcode, 0, 0);
        }
        else if (opcode == 0x63) {
            /* FENCE */
            slot0 = make_ctrl_slot(opcode, 0, 0);
        }
        else if (opcode == 0x62) {
            /* TRAP #imm — imm in lower bits of TARGET */
            taddr val = 0;
            if (op0 && op0->value) {
                if (!eval_expr(op0->value, &val, sec, pc))
                    cpu_error(12);
                else if (val < 0 || val > 0xFF)
                    cpu_error(13);          /* CPU keeps target[7:0] only */
            }
            slot0 = make_ctrl_slot(opcode, 0, (int32_t)(val & 0xFF));
        }
        else if (opcode == 0x4F) {
            /* RET */
            slot0 = make_ctrl_slot(opcode, 0, 0);
        }
        else if (opcode >= 0x40 && opcode <= 0x4A) {
            /* Conditional branches + BRA: TARGET = pc-relative label */
            taddr val = 0;
            if (op0 && op0->value) {
                if (!eval_expr(op0->value, &val, sec, pc)) {
                    symbol *base;
                    int btype = find_base(op0->value, &base, sec, pc);
                    if (btype == BASE_OK && !is_pc_reloc(base, sec)) {
                        /* forward ref — reloc needed */
                        add_extnreloc_masked(&db->relocs, base,
                            val - pc, REL_PC, 0, 32, 0, (taddr)-1);
                        val = 0;
                    } else if (btype == BASE_PCREL) {
                        val = val - pc;
                    }
                } else {
                    val = val - pc;
                }
            }
            /* Range check: 32-bit signed */
            if (val < -(taddr)0x80000000 || val > (taddr)0x7FFFFFFF)
                cpu_error(4);
            slot0 = make_ctrl_slot(opcode, 0, (int32_t)val);
        }
        else if (opcode == 0x4B) {
            /* JMP label (PC-relative) */
            taddr val = 0;
            if (op0 && op0->value) {
                if (!eval_expr(op0->value, &val, sec, pc)) {
                    symbol *base;
                    int btype = find_base(op0->value, &base, sec, pc);
                    if (btype == BASE_OK && !is_pc_reloc(base, sec)) {
                        add_extnreloc_masked(&db->relocs, base,
                            val - pc, REL_PC, 0, 32, 0, (taddr)-1);
                        val = 0;
                    } else {
                        val = val - pc;
                    }
                } else {
                    val = val - pc;
                }
            }
            slot0 = make_ctrl_slot(opcode, 0, (int32_t)val);
        }
        else if (opcode == 0x4C) {
            /* JMP rs1 (register indirect) — register encoded in TARGET[4:0] */
            int rs1 = 0;
            if (op0 && op0->type == OP_REG && op0->reg >= 0)
                rs1 = op0->reg;
            slot0 = make_ctrl_slot(opcode, rs1, 0);
        }
        else if (opcode == 0x4D) {
            /* CALL label */
            taddr val = 0;
            if (op0 && op0->value) {
                if (!eval_expr(op0->value, &val, sec, pc)) {
                    symbol *base;
                    int btype = find_base(op0->value, &base, sec, pc);
                    if (btype == BASE_OK && !is_pc_reloc(base, sec)) {
                        add_extnreloc_masked(&db->relocs, base,
                            val - pc, REL_PC, 0, 32, 0, (taddr)-1);
                        val = 0;
                    } else {
                        val = val - pc;
                    }
                } else {
                    val = val - pc;
                }
            }
            slot0 = make_ctrl_slot(opcode, 0, (int32_t)val);
        }
        else if (opcode == 0x4E) {
            /* CALL rs1 (register indirect) */
            int rs1 = (op0 && op0->reg >= 0) ? op0->reg : 0;
            slot0 = make_ctrl_slot(opcode, rs1, 0);
        }
        else if (opcode == 0x66) {
            /* ICFLUSH — no operands; ctrl singleton */
            slot0 = make_ctrl_slot(opcode, 0, 0);
        }
        else if (opcode == 0x6E) {
            /* ICFLUSH rs1 — invalidate single I-cache line at address in rs1 */
            int rs1 = (op0 && op0->reg >= 0) ? op0->reg : 0;
            slot0 = make_ctrl_slot(opcode, rs1, 0);
        }
        else if (opcode == 0x6B || opcode == 0x6D) {
            /* IRET / SYSRET — no operands */
            slot0 = make_ctrl_slot(opcode, 0, 0);
        }
        else if (opcode == 0x6C) {
            /* SYSCALL #num — syscall number in TARGET[23:0] */
            taddr val = 0;
            if (op0 && op0->value && !eval_expr(op0->value, &val, sec, pc))
                cpu_error(12);
            slot0 = make_ctrl_slot(opcode, 0, (int32_t)(val & 0xFFFFFF));
        }
        else {
            /* Generic control — treat as NOP-ctrl */
            slot0 = make_ctrl_slot(opcode, 0, 0);
        }
    }
    else {
        /* --- ALU / memory instruction → Slot 1 --- */
        slot_en |= 0x02;

        int rd  = 0, rs1 = 0, rs2 = 0, imm24 = 0;
        int rf_sel = RF_INT;
        int flags = sz & 0x03;

        switch (opcode) {
        /* LD rd, [rs1]          0x00 */
        case 0x00:
            rd  = op0 ? op0->reg : 0;
            rs1 = op1 ? op1->reg : 0;
            imm24 = 0;
            break;

        /* LD rd, [rs1 + off]    0x01 */
        case 0x01:
            rd  = op0 ? op0->reg : 0;
            rs1 = op1 ? op1->reg : 0;
            if (op1 && op1->value) {
                imm24 = imm24_field(op1->value, db, sec, pc, 1);
            }
            break;

        /* LDS rd, [rs1]         0x02 */
        case 0x02:
            rd  = op0 ? op0->reg : 0;
            rs1 = op1 ? op1->reg : 0;
            break;

        /* LDS rd, [rs1 + off]   0x03 */
        case 0x03:
            rd  = op0 ? op0->reg : 0;
            rs1 = op1 ? op1->reg : 0;
            if (op1 && op1->value)
                imm24 = imm24_field(op1->value, db, sec, pc, 1);
            break;

        /* ST [rs1], rs2         0x04 */
        case 0x04:
            rs1 = op0 ? op0->reg : 0;
            rs2 = op1 ? op1->reg : 0;
            rd  = 0;
            break;

        /* ST [rs1 + off], rs2   0x05 */
        case 0x05:
            rs1 = op0 ? op0->reg : 0;
            rs2 = op1 ? op1->reg : 0;
            rd  = 0;
            if (op0 && op0->value)
                imm24 = imm24_field(op0->value, db, sec, pc, 1);
            break;

        /* MOV rd, rs1           0x06 */
        case 0x06:
            rd  = op0 ? op0->reg : 0;
            rs1 = op1 ? op1->reg : 0;
            break;

        /* LDI rd, #imm24        0x07 — sign-extends imm24 into 64 bits */
        case 0x07: {
            taddr val = 0;
            rd = op0 ? op0->reg : 0;
            if (op1 && op1->value) {
                imm24 = imm24_field(op1->value, db, sec, pc, 1);
            }
            break;
        }

        /* LDIH rd, #imm24       0x08 */
        case 0x08: {
            taddr val = 0;
            rd = op0 ? op0->reg : 0;
            if (op1 && op1->value)
                imm24 = imm24_field(op1->value, db, sec, pc, 1);
            break;
        }

        /* CMP rs1, rs2          0x30  (rd=0, no dest) */
        case 0x30:
            rs1 = op0 ? op0->reg : 0;
            rs2 = op1 ? op1->reg : 0;
            rd  = 0;
            break;

        /* CMP rs1, #imm         0x31 */
        case 0x31: {
            taddr val = 0;
            rs1 = op0 ? op0->reg : 0;
            rd  = 0;
            if (op1 && op1->value)
                imm24 = imm24_field(op1->value, db, sec, pc, 1);
            break;
        }

        /* PUSH rs1              0x50 */
        case 0x50:
            rs1 = op0 ? op0->reg : 0;
            rd  = 0;
            break;

        /* POP rd                0x51 */
        case 0x51:
            rd  = op0 ? op0->reg : 0;
            break;

        /* RFLAGS rd             0x64 */
        case 0x64:
            rd  = op0 ? op0->reg : 0;
            break;

        /* WFLAGS rs1            0x65 */
        case 0x65:
            rs1 = op0 ? op0->reg : 0;
            rd  = 0;
            break;

        /* LDIU rd, #imm24       0x09 — zero-extend */
        /* LDIUH rd, #imm24      0x0A — upper 24 bits unsigned */
        case 0x09:
        case 0x0A: {
            taddr val = 0;
            rd = op0 ? op0->reg : 0;
            if (op1 && op1->value) {
                imm24 = imm24_field(op1->value, db, sec, pc, 0);
            }
            break;
        }

        /* DCFLUSH [rs1], #len   0x67 — base addr in rs1, length in imm24 */
        case 0x67: {
            taddr val = 0;
            rs1 = op0 ? op0->reg : 0;
            if (op1 && op1->value)
                imm24 = imm24_field(op1->value, db, sec, pc, 0);
            break;
        }

        /* TLBI rs1              0x68 — rs1=ASID (0=global flush) */
        case 0x68:
            rs1 = op0 ? op0->reg : 0;
            break;

        /* DMASTART rd,rs1,rs2,#len  0x69 — 4 operands */
        case 0x69: {
            taddr val = 0;
            rd  = op0 ? op0->reg : 0;
            rs1 = op1 ? op1->reg : 0;
            rs2 = op2 ? op2->reg : 0;
            if (op3 && op3->value)
                imm24 = imm24_field(op3->value, db, sec, pc, 0);
            break;
        }

        /* DMAWAIT rd            0x6A */
        case 0x6A:
            rd = op0 ? op0->reg : 0;
            break;

        /* RSR rd, #sr           0x74 (2026.12.0) — SR number in imm24 */
        case 0x74:
            rd = op0 ? op0->reg : 0;
            if (op1 && op1->value)
                imm24 = imm24_field(op1->value, db, sec, pc, 0);
            break;

        /* WSR #sr, rs1          0x75 (2026.12.0) — SR number in imm24 */
        case 0x75:
            rs1 = op1 ? op1->reg : 0;
            if (op0 && op0->value)
                imm24 = imm24_field(op0->value, db, sec, pc, 0);
            break;

        /* FLD frd, [rs1]        0x80 */
        case 0x80:
            rd  = op0 ? op0->reg : 0;  /* float dest */
            rs1 = op1 ? op1->reg : 0;  /* integer base */
            if (op1 && op1->value)
                imm24 = imm24_field(op1->value, db, sec, pc, 1);
            rf_sel = RF_FLD;
            break;

        /* FST [rs1], frs2       0x81 */
        case 0x81:
            rs1 = op0 ? op0->reg : 0;  /* integer base */
            rs2 = op1 ? op1->reg : 0;  /* float source */
            if (op0 && op0->value)
                imm24 = imm24_field(op0->value, db, sec, pc, 1);
            rf_sel = RF_FST;
            break;

        /* FMOVI frd, irs1  (0x82, OP_FREG dst) — int→float reinterpret */
        /* FMOVI ird, frs1  (0x82, OP_REG  dst) — float→int reinterpret */
        case 0x82:
            rd  = op0 ? op0->reg : 0;
            rs1 = op1 ? op1->reg : 0;
            if (op0 && op0->type == OP_FREG)
                rf_sel = RF_FMOVI_I2F;  /* int rs1 → float rd */
            else
                rf_sel = RF_FMOVI_F2I;  /* float rs1 → int rd */
            break;

        /* FADD/FSUB/FMUL/FDIV frd, frs1, frs2  0x83–0x86 */
        case 0x83: case 0x84: case 0x85: case 0x86:
            rd  = op0 ? op0->reg : 0;
            rs1 = op1 ? op1->reg : 0;
            rs2 = op2 ? op2->reg : 0;
            rf_sel = RF_FRD;
            break;

        /* FCMP frs1, frs2       0x87 */
        case 0x87:
            rs1 = op0 ? op0->reg : 0;
            rs2 = op1 ? op1->reg : 0;
            rd  = 0;
            rf_sel = RF_FRD;
            break;

        /* FCVTI frd, irs1       0x88 — int→float convert */
        case 0x88:
            rd  = op0 ? op0->reg : 0;
            rs1 = op1 ? op1->reg : 0;
            rf_sel = RF_FCVTI;
            break;

        /* FCVTF ird, frs1       0x89 — float→int convert */
        case 0x89:
            rd  = op0 ? op0->reg : 0;
            rs1 = op1 ? op1->reg : 0;
            rf_sel = RF_FCVTF;
            break;

        default:
            /* Generic 3-operand ALU: rd, rs1, rs2  or  rd, rs1, #imm */
            if (op0) rd  = op0->reg >= 0 ? op0->reg : 0;
            if (op1) rs1 = op1->reg >= 0 ? op1->reg : 0;
            if (op2) {
                if (op2->type == OP_IMM) {
                    taddr val = 0;
                    if (op2->value) {
                        imm24 = imm24_field(op2->value, db, sec, pc, 1);
                    }
                } else {
                    rs2 = op2->reg >= 0 ? op2->reg : 0;
                }
            }
            break;
        }

        slot1 = make_alu_slot(opcode, rd, rs1, rs2, rf_sel, imm24, flags);
    }

    /* ------------------------------------------------------------------ */
    /* Assemble the 32-byte bundle:
     *   bytes  0.. 6 = slot 0
     *   bytes  7..13 = slot 1
     *   bytes 14..20 = slot 2
     *   bytes 21..27 = slot 3
     *   bytes 28..31 = bundle header (little-endian 32-bit)
     */
    write_slot(db->data +  0, slot0);
    write_slot(db->data +  7, slot1);
    write_slot(db->data + 14, slot2);
    write_slot(db->data + 21, slot3);

    /* Bundle header: DEP=0, SLOT_EN, PRED=g_current_pred, XFLAGS=0 */
    uint32_t hdr = ((uint32_t)(slot_en      & 0x0F) << 12)
                 | ((uint32_t)(g_current_pred & 0x0F) <<  8);
    g_current_pred = 0;   /* consumed — clear for next bundle */
    db->data[28] = (unsigned char)(hdr & 0xFF);
    db->data[29] = (unsigned char)((hdr >>  8) & 0xFF);
    db->data[30] = (unsigned char)((hdr >> 16) & 0xFF);
    db->data[31] = (unsigned char)((hdr >> 24) & 0xFF);

    return db;
}

/* -------------------------------------------------------------------------
 * eval_instruction - public entry point for vasm's assemble() pass.
 *
 * Dispatches to the bundle encoder when 'ip' is a bundle head with members,
 * returns an empty dblock for bundle members (they were folded into the head),
 * and falls through to the raw encoder for solo instructions.
 * ------------------------------------------------------------------------- */
dblock *eval_instruction(instruction *ip, section *sec, taddr pc)
{
    /* PRED annotation: record the predicate register for the next bundle. */
    if (mnemonics[ip->code].ext.flags & MF_PRED) {
        g_current_pred = (ip->op[0] && ip->op[0]->type == OP_REG)
                         ? ip->op[0]->reg : 0;
        if (g_current_pred > 15) {          /* PRED field is 4 bits wide */
            cpu_error(11);
            g_current_pred = 0;
        }
        dblock *db = new_dblock();
        db->size   = 0;
        db->data   = NULL;
        db->relocs = NULL;
        return db;
    }

    /* Bundle member: already encoded inside the head's bundle. */
    if (saffron_is_member(ip)) {
        dblock *db = new_dblock();
        db->size   = 0;
        db->data   = NULL;
        db->relocs = NULL;
        return db;
    }

    /* Bundle head with packed members: emit a multi-slot bundle.
     * The pred_reg is already embedded in 'be' by the planner; clear the
     * global so a stale value doesn't affect the next solo instruction. */
    bundle_entry *be = saffron_find_bundle(ip);
    if (be) {
        g_current_pred = 0;
        return saffron_encode_bundle(be, sec, pc);
    }

    /* Solo instruction (no bundling): eval_instruction_raw reads & clears
     * g_current_pred when building the bundle header. */
    return eval_instruction_raw(ip, sec, pc);
}

/* -------------------------------------------------------------------------
 * eval_data - handle data directives (.db, .dw, .dd, .dq)
 * ------------------------------------------------------------------------- */
dblock *eval_data(operand *op, size_t bitsize, section *sec, taddr pc)
{
    dblock *db = new_dblock();
    taddr val = 0;

    if (bitsize > 64 || (bitsize & 7))
        cpu_error(2, (int)bitsize);

    db->size = bitsize >> 3;
    db->data = mymalloc(db->size);

    if (!eval_expr(op->value, &val, sec, pc)) {
        symbol *base;
        int btype = find_base(op->value, &base, sec, pc);
        if (btype == BASE_OK || btype == BASE_PCREL) {
            int rtype = (btype == BASE_PCREL) ? REL_PC : REL_ABS;
            add_extnreloc(&db->relocs, base, val, rtype, 0, (int)bitsize, 0);
        } else {
            general_error(38);
        }
    }

    switch (bitsize) {
    case 8:
        if (val < -0x80 || val > 0xFF) cpu_error(3, 8);
        break;
    case 16:
        if (val < -0x8000 || val > 0xFFFF) cpu_error(3, 16);
        break;
    case 32:
        if (val < -0x80000000LL || val > 0xFFFFFFFFLL) cpu_error(3, 32);
        break;
    case 64:
        break;
    }

    setval(0, db->data, db->size, val);
    return db;
}

/* -------------------------------------------------------------------------
 * new_operand
 * ------------------------------------------------------------------------- */
operand *new_operand(void)
{
    operand *new = mymalloc(sizeof(*new));
    new->type  = DATAOP;
    new->reg   = -1;
    new->reg2  = -1;
    new->value = NULL;
    return new;
}

/* -------------------------------------------------------------------------
 * cpu_available
 * ------------------------------------------------------------------------- */
int cpu_available(int idx)
{
    return mnemonics[idx].ext.opcode != 0 ||
           (mnemonics[idx].ext.flags & MF_SYS);
}

/* -------------------------------------------------------------------------
 * parse_cpu_special - no cpu-specific directives
 * ------------------------------------------------------------------------- */
char *parse_cpu_special(char *start)
{
    return start;
}

/* -------------------------------------------------------------------------
 * init_cpu
 * ------------------------------------------------------------------------- */
int init_cpu(void)
{
    return 1;
}

/* -------------------------------------------------------------------------
 * cpu_args
 * ------------------------------------------------------------------------- */
int cpu_args(char *p)
{
    return (*p != '-') ? 0 : 1;
}
