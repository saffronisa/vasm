/*
** opcodes.h  Saffron ISA v0.2 integer instruction set
**
** Format: "mnemonic", {op0_type, op1_type, op2_type}, {opcode, flags}
**
** Operand order in assembly matches ISA reference:
**   ALU reg:   MNEM.sz  rd, rs1, rs2
**   ALU imm:   MNEM.sz  rd, rs1, #imm
**   Load:      LD.sz    rd, [rs1]          or  LD.sz  rd, [rs1 + off]
**   Store:     ST.sz    [rs1], rs2         or  ST.sz  [rs1 + off], rs2
**   MOV:       MOV      rd, rs1
**   LDI:       LDI      rd, #imm24
**   LDIH:      LDIH     rd, #imm24
**   CMP:       CMP.sz   rs1, rs2           or  CMP.sz rs1, #imm
**   Branch:    BEQ      label
**   JMP:       JMP      label  (PC-relative, slot 0 TARGET field)
**   JMP reg:   JMP      rs1    (register indirect)
**   CALL:      CALL     label
**   CALL reg:  CALL     rs1
**   RET:       RET
**   PUSH:      PUSH     rs1
**   POP:       POP      rd
**   NOP/HLT/TRAP/FENCE/RFLAGS/WFLAGS
*/

/* --- Data Movement --- */

/* LD rd, [rs1]         opcode 0x00 */
  "ld",   {OP_REG, OP_MEM,     0},       {0x00, MF_SIZE},
/* LD rd, [rs1+off]     opcode 0x01 */
  "ld",   {OP_REG, OP_MEM_OFF, 0},       {0x01, MF_SIZE},

/* LDS rd, [rs1]        opcode 0x02 */
  "lds",  {OP_REG, OP_MEM,     0},       {0x02, MF_SIZE},
/* LDS rd, [rs1+off]    opcode 0x03 */
  "lds",  {OP_REG, OP_MEM_OFF, 0},       {0x03, MF_SIZE},

/* ST [rs1], rs2        opcode 0x04 */
  "st",   {OP_MEM,     OP_REG, 0},       {0x04, MF_SIZE},
/* ST [rs1+off], rs2    opcode 0x05 */
  "st",   {OP_MEM_OFF, OP_REG, 0},       {0x05, MF_SIZE},

/* MOV rd, rs1          opcode 0x06 */
  "mov",  {OP_REG, OP_REG,     0},       {0x06, MF_NOSIZE},

/* LDI rd, #imm24       opcode 0x07 */
  "ldi",  {OP_REG, OP_IMM,     0},       {0x07, MF_NOSIZE},

/* LDIH rd, #imm24      opcode 0x08 */
  "ldih", {OP_REG, OP_IMM,     0},       {0x08, MF_NOSIZE},

/* --- Arithmetic --- */

/* ADD rd, rs1, rs2     opcode 0x10 */
  "add",  {OP_REG, OP_REG, OP_REG},      {0x10, MF_SIZE},
/* ADD rd, rs1, #imm    opcode 0x11 */
  "add",  {OP_REG, OP_REG, OP_IMM},      {0x11, MF_SIZE|MF_IMM_RD},

/* SUB rd, rs1, rs2     opcode 0x12 */
  "sub",  {OP_REG, OP_REG, OP_REG},      {0x12, MF_SIZE},
/* SUB rd, rs1, #imm    opcode 0x13 */
  "sub",  {OP_REG, OP_REG, OP_IMM},      {0x13, MF_SIZE|MF_IMM_RD},

/* MUL rd, rs1, rs2     opcode 0x14 */
  "mul",  {OP_REG, OP_REG, OP_REG},      {0x14, MF_SIZE},

/* MULU rd, rs1, rs2    opcode 0x15 */
  "mulu", {OP_REG, OP_REG, OP_REG},      {0x15, MF_SIZE},

/* DIV rd, rs1, rs2     opcode 0x16 */
  "div",  {OP_REG, OP_REG, OP_REG},      {0x16, MF_SIZE},

/* DIVU rd, rs1, rs2    opcode 0x17 */
  "divu", {OP_REG, OP_REG, OP_REG},      {0x17, MF_SIZE},

/* MOD rd, rs1, rs2     opcode 0x18 */
  "mod",  {OP_REG, OP_REG, OP_REG},      {0x18, MF_SIZE},

/* MODU rd, rs1, rs2    opcode 0x19 */
  "modu", {OP_REG, OP_REG, OP_REG},      {0x19, MF_SIZE},

/* --- Logical & Shift --- */

/* AND rd, rs1, rs2     opcode 0x20 */
  "and",  {OP_REG, OP_REG, OP_REG},      {0x20, MF_SIZE},
/* AND rd, rs1, #imm    opcode 0x21 */
  "and",  {OP_REG, OP_REG, OP_IMM},      {0x21, MF_SIZE|MF_IMM_RD},

/* OR rd, rs1, rs2      opcode 0x22 */
  "or",   {OP_REG, OP_REG, OP_REG},      {0x22, MF_SIZE},
/* OR rd, rs1, #imm     opcode 0x23 */
  "or",   {OP_REG, OP_REG, OP_IMM},      {0x23, MF_SIZE|MF_IMM_RD},

/* XOR rd, rs1, rs2     opcode 0x24 */
  "xor",  {OP_REG, OP_REG, OP_REG},      {0x24, MF_SIZE},
/* XOR rd, rs1, #imm    opcode 0x25 */
  "xor",  {OP_REG, OP_REG, OP_IMM},      {0x25, MF_SIZE|MF_IMM_RD},

/* NOT rd, rs1          opcode 0x26 */
  "not",  {OP_REG, OP_REG, 0},           {0x26, MF_SIZE},

/* SHL rd, rs1, rs2     opcode 0x27 */
  "shl",  {OP_REG, OP_REG, OP_REG},      {0x27, MF_SIZE},
/* SHL rd, rs1, #imm    opcode 0x28 */
  "shl",  {OP_REG, OP_REG, OP_IMM},      {0x28, MF_SIZE|MF_IMM_RD},

/* SHR rd, rs1, rs2     opcode 0x29 */
  "shr",  {OP_REG, OP_REG, OP_REG},      {0x29, MF_SIZE},
/* SHR rd, rs1, #imm    opcode 0x2A */
  "shr",  {OP_REG, OP_REG, OP_IMM},      {0x2A, MF_SIZE|MF_IMM_RD},

/* SAR rd, rs1, rs2     opcode 0x2B */
  "sar",  {OP_REG, OP_REG, OP_REG},      {0x2B, MF_SIZE},
/* SAR rd, rs1, #imm    opcode 0x2C */
  "sar",  {OP_REG, OP_REG, OP_IMM},      {0x2C, MF_SIZE|MF_IMM_RD},

/* --- Comparison --- */

/* CMP rs1, rs2         opcode 0x30 */
  "cmp",  {OP_REG, OP_REG, 0},           {0x30, MF_SIZE},
/* CMP rs1, #imm        opcode 0x31 */
  "cmp",  {OP_REG, OP_IMM, 0},           {0x31, MF_SIZE},

/* --- Branch & Control (Slot 0) --- */

/* BEQ label  0x40 */
  "beq",  {OP_REL, 0, 0},  {0x40, MF_CTRL|MF_BRANCH|MF_NOSIZE},
/* BNE label  0x41 */
  "bne",  {OP_REL, 0, 0},  {0x41, MF_CTRL|MF_BRANCH|MF_NOSIZE},
/* BLT label  0x42 */
  "blt",  {OP_REL, 0, 0},  {0x42, MF_CTRL|MF_BRANCH|MF_NOSIZE},
/* BGE label  0x43 */
  "bge",  {OP_REL, 0, 0},  {0x43, MF_CTRL|MF_BRANCH|MF_NOSIZE},
/* BLTU label 0x44 */
  "bltu", {OP_REL, 0, 0},  {0x44, MF_CTRL|MF_BRANCH|MF_NOSIZE},
/* BGEU label 0x45 */
  "bgeu", {OP_REL, 0, 0},  {0x45, MF_CTRL|MF_BRANCH|MF_NOSIZE},
/* BMI label  0x46 */
  "bmi",  {OP_REL, 0, 0},  {0x46, MF_CTRL|MF_BRANCH|MF_NOSIZE},
/* BPL label  0x47 */
  "bpl",  {OP_REL, 0, 0},  {0x47, MF_CTRL|MF_BRANCH|MF_NOSIZE},
/* BVS label  0x48 */
  "bvs",  {OP_REL, 0, 0},  {0x48, MF_CTRL|MF_BRANCH|MF_NOSIZE},
/* BVC label  0x49 */
  "bvc",  {OP_REL, 0, 0},  {0x49, MF_CTRL|MF_BRANCH|MF_NOSIZE},
/* BRA label  0x4A */
  "bra",  {OP_REL, 0, 0},  {0x4A, MF_CTRL|MF_BRANCH|MF_NOSIZE},

/* JMP rs1    0x4C (register indirect) — try register form FIRST */
  "jmp",  {OP_REG, 0, 0},  {0x4C, MF_CTRL|MF_NOSIZE},
/* JMP label  0x4B (PC-relative) */
  "jmp",  {OP_REL, 0, 0},  {0x4B, MF_CTRL|MF_BRANCH|MF_NOSIZE},

/* CALL rs1   0x4E (register indirect) — try register form FIRST */
  "call", {OP_REG, 0, 0},  {0x4E, MF_CTRL|MF_NOSIZE},
/* CALL label 0x4D (PC-relative) */
  "call", {OP_REL, 0, 0},  {0x4D, MF_CTRL|MF_BRANCH|MF_NOSIZE},

/* RET        0x4F */
  "ret",  {0, 0, 0},       {0x4F, MF_CTRL|MF_NOSIZE},

/* --- Stack --- */

/* PUSH rs1   0x50 */
  "push", {OP_REG, 0, 0},  {0x50, MF_NOSIZE},

/* POP rd     0x51 */
  "pop",  {OP_REG, 0, 0},  {0x51, MF_NOSIZE},

/* --- System --- */

/* NOP        0x60 */
  "nop",  {0, 0, 0},       {0x60, MF_SYS|MF_NOSIZE},

/* HLT        0x61 */
  "hlt",  {0, 0, 0},       {0x61, MF_SYS|MF_NOSIZE},

/* TRAP #imm  0x62 */
  "trap", {OP_IMM, 0, 0},  {0x62, MF_SYS|MF_NOSIZE},

/* FENCE      0x63 */
  "fence",{0, 0, 0},       {0x63, MF_SYS|MF_NOSIZE},

/* RFLAGS rd  0x64 */
  "rflags",{OP_REG, 0, 0}, {0x64, MF_NOSIZE},

/* WFLAGS rs1 0x65 */
  "wflags",{OP_REG, 0, 0}, {0x65, MF_NOSIZE},
