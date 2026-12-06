/*
** opcodes.h  Saffron ISA 2026.6.2 instruction set
**
** Format: "mnemonic", {op0_type, op1_type, op2_type [, op3_type]}, {opcode, flags}
**
** Operand order in assembly matches ISA reference:
**   ALU reg:   MNEM.sz  rd, rs1, rs2
**   ALU imm:   MNEM.sz  rd, rs1, #imm
**   Load:      LD.sz    rd, [rs1]          or  LD.sz  rd, [rs1 + off]
**   Store:     ST.sz    [rs1], rs2         or  ST.sz  [rs1 + off], rs2
**   MOV:       MOV      rd, rs1
**   LDI:       LDI      rd, #imm24         — sign-extend imm24 into [63:0]
**   LDIH:      LDIH     rd, #imm24         — rd[47:24]=imm, sign-extend bit47→[63:48]
**   LDIU:      LDIU     rd, #imm24         — zero-extend into [63:0] (unsigned)
**   LDIUH:     LDIUH    rd, #imm24         — rd[47:24]=imm, rd[63:48] unchanged (unsigned)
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
**   ICFLUSH/DCFLUSH/TLBI/DMASTART/DMAWAIT
**   RSR/WSR (2026.12.0)
**   IRET/SYSCALL/SYSRET
**   FLD/FST/FMOVI/FADD/FSUB/FMUL/FDIV/FCMP/FCVTI/FCVTF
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

/* LDIH rd, #imm24      opcode 0x08 — rd[47:24]=imm, sign-extend bit47→rd[63:48] */
  "ldih",  {OP_REG, OP_IMM,    0},       {0x08, MF_NOSIZE},

/* LDIU rd, #imm24      opcode 0x09 — zero-extend imm24 into rd[63:0] */
  "ldiu",  {OP_REG, OP_IMM,    0},       {0x09, MF_NOSIZE},

/* LDIUH rd, #imm24     opcode 0x0A — rd[47:24]=imm, rd[63:48] unchanged (unsigned) */
  "ldiuh", {OP_REG, OP_IMM,    0},       {0x0A, MF_NOSIZE},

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

/* --- Arithmetic 2026.6.2 --- */

/* MULH rd, rs1, rs2    opcode 0x1A — signed high half multiply */
  "mulh",  {OP_REG, OP_REG, OP_REG},     {0x1A, MF_SIZE},
/* MULHU rd, rs1, rs2   opcode 0x1B — unsigned high half multiply */
  "mulhu", {OP_REG, OP_REG, OP_REG},     {0x1B, MF_SIZE},
/* ADDC rd, rs1, rs2    opcode 0x1C — add with carry (reads CF from FLAGS) */
  "addc",  {OP_REG, OP_REG, OP_REG},     {0x1C, MF_SIZE},
/* SUBB rd, rs1, rs2    opcode 0x1D — subtract with borrow (reads CF from FLAGS) */
  "subb",  {OP_REG, OP_REG, OP_REG},     {0x1D, MF_SIZE},
/* CLZ rd, rs1          opcode 0x1E — count leading zeros */
  "clz",   {OP_REG, OP_REG, 0},          {0x1E, MF_SIZE},
/* CTZ rd, rs1          opcode 0x1F — count trailing zeros */
  "ctz",   {OP_REG, OP_REG, 0},          {0x1F, MF_SIZE},

/* --- Rotate 2026.6.2 --- */

/* ROL rd, rs1, rs2     opcode 0x2D */
  "rol",  {OP_REG, OP_REG, OP_REG},      {0x2D, MF_SIZE},
/* ROL rd, rs1, #imm    opcode 0x2E */
  "rol",  {OP_REG, OP_REG, OP_IMM},      {0x2E, MF_SIZE|MF_IMM_RD},
/* ROR rd, rs1, rs2     opcode 0x2F */
  "ror",  {OP_REG, OP_REG, OP_REG},      {0x2F, MF_SIZE},
/* ROR rd, rs1, #imm    opcode 0x32 */
  "ror",  {OP_REG, OP_REG, OP_IMM},      {0x32, MF_SIZE|MF_IMM_RD},

/* --- Comparison --- */

/* CMP rs1, rs2         opcode 0x30 */
  "cmp",  {OP_REG, OP_REG, 0},           {0x30, MF_SIZE},
/* CMP rs1, #imm        opcode 0x31 */
  "cmp",  {OP_REG, OP_IMM, 0},           {0x31, MF_SIZE},

/* --- Bit operations 2026.6.2 --- */

/* BSWAP rd, rs1        opcode 0x33 — byte-reverse */
  "bswap", {OP_REG, OP_REG, 0},          {0x33, MF_SIZE},
/* BT rd, rs1, rs2      opcode 0x34 — bit test: rd = bit; CF = bit */
  "bt",    {OP_REG, OP_REG, OP_REG},     {0x34, MF_NOSIZE},
/* BTS rd, rs1, rs2     opcode 0x35 — bit test and set */
  "bts",   {OP_REG, OP_REG, OP_REG},     {0x35, MF_NOSIZE},
/* BTR rd, rs1, rs2     opcode 0x36 — bit test and reset */
  "btr",   {OP_REG, OP_REG, OP_REG},     {0x36, MF_NOSIZE},
/* BTC rd, rs1, rs2     opcode 0x37 — bit test and complement */
  "btc",   {OP_REG, OP_REG, OP_REG},     {0x37, MF_NOSIZE},
/* BMOV rd, rs1, rs2    opcode 0x38 — forward block copy (rs2 bytes from [rs1] to [rd]) */
  "bmov",  {OP_REG, OP_REG, OP_REG},     {0x38, MF_NOSIZE},
/* BMOVR rd, rs1, rs2   opcode 0x39 — reverse block copy */
  "bmovr", {OP_REG, OP_REG, OP_REG},     {0x39, MF_NOSIZE},
/* CAS rd, rs1, rs2     opcode 0x3A — compare-and-swap (*rs1 cmp rd → swap rs2) */
  "cas",   {OP_REG, OP_REG, OP_REG},     {0x3A, MF_NOSIZE},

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
  "push", {OP_REG, 0, 0},  {0x50, MF_NOSIZE|MF_STACK},

/* POP rd     0x51 */
  "pop",  {OP_REG, 0, 0},  {0x51, MF_NOSIZE|MF_STACK},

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

/* --- Cache / TLB / DMA (2026.6.1) --- */

/* ICFLUSH              opcode 0x66 — invalidate all I-cache entries; ctrl slot singleton */
  "icflush", {0, 0, 0, 0},                        {0x66, MF_SYS|MF_NOSIZE},

/* ICFLUSH rs1          opcode 0x6E — 2026.6.2: invalidate single I-cache line at [rs1] */
  "icflush", {OP_REG, 0, 0, 0},                   {0x6E, MF_SYS|MF_NOSIZE},

/* DCFLUSH [rs1], #len  opcode 0x67 — clean D-cache lines in [rs1, rs1+len); len 0 = whole cache */
  "dcflush", {OP_MEM, OP_IMM, 0, 0},              {0x67, MF_NOSIZE},

/* TLBI rs1             opcode 0x68 — TLB invalidate ASID in rs1; rs1 field r0 = flush all */
  "tlbi",    {OP_REG, 0, 0, 0},                   {0x68, MF_NOSIZE},

/* DMASTART rd,rs1,rs2,#len  opcode 0x69 — start DMA: rd=channel, rs1=src PA, rs2=dst PA */
  "dmastart",{OP_REG, OP_REG, OP_REG, OP_IMM},    {0x69, MF_NOSIZE},

/* DMAWAIT rd           opcode 0x6A — block until DMA channel rd idle; ZF=1 on done */
  "dmawait", {OP_REG, 0, 0, 0},                   {0x6A, MF_NOSIZE},

/* --- System registers (2026.12.0, privileged) --- */

/* RSR rd, #sr          opcode 0x74 — rd = system register sr (imm24) */
  "rsr",     {OP_REG, OP_IMM, 0, 0},              {0x74, MF_NOSIZE},

/* WSR #sr, rs1         opcode 0x75 — system register sr (imm24) = rs1 */
  "wsr",     {OP_IMM, OP_REG, 0, 0},              {0x75, MF_NOSIZE},

/* --- System Returns (2026.6.1) --- */

/* IRET                 opcode 0x6B — return from interrupt/exception, restore context */
  "iret",    {0, 0, 0, 0},                        {0x6B, MF_SYS|MF_CTRL|MF_NOSIZE},

/* SYSCALL #num         opcode 0x6C — synchronous kernel call; num saved in r1 */
  "syscall", {OP_IMM, 0, 0, 0},                   {0x6C, MF_SYS|MF_CTRL|MF_NOSIZE},

/* SYSRET               opcode 0x6D — return from syscall (same as IRET) */
  "sysret",  {0, 0, 0, 0},                        {0x6D, MF_SYS|MF_CTRL|MF_NOSIZE},

/* --- Floating-Point (2026.6.1) --- */

/* FLD frd, [rs1]       opcode 0x80 — load 64-bit double into float register */
  "fld",   {OP_FREG, OP_MEM,     0, 0},           {0x80, MF_NOSIZE|MF_FREG},
/* FLD frd, [rs1+off]   opcode 0x80 */
  "fld",   {OP_FREG, OP_MEM_OFF, 0, 0},           {0x80, MF_NOSIZE|MF_FREG},

/* FST [rs1], frs2      opcode 0x81 — store 64-bit double from float register */
  "fst",   {OP_MEM,     OP_FREG, 0, 0},           {0x81, MF_NOSIZE|MF_FREG},
/* FST [rs1+off], frs2  opcode 0x81 */
  "fst",   {OP_MEM_OFF, OP_FREG, 0, 0},           {0x81, MF_NOSIZE|MF_FREG},

/* FMOVI frd, irs1      opcode 0x82 — bit-reinterpret: integer→float (no conversion) */
  "fmovi", {OP_FREG, OP_REG,  0, 0},              {0x82, MF_NOSIZE|MF_FREG},
/* FMOVI ird, frs1      opcode 0x82 — bit-reinterpret: float→integer (no conversion) */
  "fmovi", {OP_REG,  OP_FREG, 0, 0},              {0x82, MF_NOSIZE|MF_FREG},

/* FADD frd, frs1, frs2 opcode 0x83 — IEEE 754 double add */
  "fadd",  {OP_FREG, OP_FREG, OP_FREG, 0},        {0x83, MF_NOSIZE|MF_FREG},
/* FSUB frd, frs1, frs2 opcode 0x84 */
  "fsub",  {OP_FREG, OP_FREG, OP_FREG, 0},        {0x84, MF_NOSIZE|MF_FREG},
/* FMUL frd, frs1, frs2 opcode 0x85 */
  "fmul",  {OP_FREG, OP_FREG, OP_FREG, 0},        {0x85, MF_NOSIZE|MF_FREG},
/* FDIV frd, frs1, frs2 opcode 0x86 */
  "fdiv",  {OP_FREG, OP_FREG, OP_FREG, 0},        {0x86, MF_NOSIZE|MF_FREG},

/* FCMP frs1, frs2      opcode 0x87 — ZF=1 if equal, SF=1 if frs1<frs2 */
  "fcmp",  {OP_FREG, OP_FREG, 0, 0},              {0x87, MF_NOSIZE|MF_FREG},

/* FCVTI frd, irs1      opcode 0x88 — frd = (double)(int64_t)irs1 */
  "fcvti", {OP_FREG, OP_REG,  0, 0},              {0x88, MF_NOSIZE|MF_FREG},

/* FCVTF ird, frs1      opcode 0x89 — ird = (int64_t)frs1, truncate toward zero */
  "fcvtf", {OP_REG,  OP_FREG, 0, 0},              {0x89, MF_NOSIZE|MF_FREG},

/* PRED rN  — pseudo: sets PRED field of the next bundle's header to rN.
 * Emits no bytes. If irf[rN]==0 at runtime, the bundle is suppressed (all NOPs). */
  "pred",  {OP_REG, 0, 0, 0},                     {0x00, MF_PRED|MF_NOSIZE},
